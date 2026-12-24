#include "Harmony.h"
#include "ChordFinder.h"
#include "NoteNames.h"

#include "ScaleModel.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <limits>
#include <map>

namespace kal::harmony
{

namespace
{
size_t pcIndex (int pc) { return static_cast<size_t> (((pc % 12) + 12) % 12); }

scaleview::Key keyOf (const ScaleChoice& s)
{
    const int root = std::clamp (s.root, 0, static_cast<int> (scaleview::roots.size()) - 1);
    const int scale = std::clamp (s.scale, 0, static_cast<int> (scaleview::scales.size()) - 1);
    return scaleview::buildKey (root, scale);
}

std::string lower (std::string s)
{
    for (auto& c : s) c = static_cast<char> (std::tolower (static_cast<unsigned char> (c)));
    return s;
}
} // namespace

bool isDrumTrack (const Track& t)
{
    const auto n = lower (t.name);
    return n.find ("drum") != std::string::npos || n.find ("perc") != std::string::npos
        || n.find ("kit") != std::string::npos;
}

namespace
{
// Only a solo of a track with notes, or of a folder holding some, says
// which are heard: soloing a return left the chord lane empty (the UAT).
std::function<bool (const Track&)> heardOf (const Project& p)
{
    bool anySolo = false;
    for (auto& t : p.tracks) anySolo = anySolo || (t.solo && (t.holdsClips() || t.isFolder()));
    return [&p, anySolo] (const Track& t)
    {
        if (! t.holdsClips() || t.mute || isDrumTrack (t)) return false;
        if (! anySolo || t.solo) return true;
        for (auto& f : p.tracks)
            if (f.solo && f.isFolder() && p.isInside (t.id, f.id)) return true;
        return false;
    };
}
} // namespace

std::vector<TimedPitch> collect (const Project& p, Tick from, Tick to, bool detectedOnly)
{
    std::vector<TimedPitch> out;
    const auto isHeard = heardOf (p);
    for (auto& t : p.tracks)
    {
        if (! isHeard (t)) continue;
        for (auto& c : t.clips())
        {
            if (! c.isMidi() || c.muted || c.end() <= from || c.start >= to || (detectedOnly && ! c.detectChords)) continue;
            const Tick content = c.loopLength > 0 ? c.loopLength : std::numeric_limits<Tick>::max() / 4;
            for (Tick base = c.start - c.offset; base < c.end(); base += content)
            {
                for (auto& n : c.midi.notes)
                {
                    if (n.channel == 9 || n.from == NoteFrom::Drums || n.from == NoteFrom::Euclid) continue;   // drums, not harmony
                    if (c.loopLength > 0 && n.start >= c.loopLength) continue;
                    Tick a = base + n.start, b = a + n.length;
                    a = std::max (a, c.start);
                    b = std::min (b, c.end());
                    if (b <= a || b <= from || a >= to) continue;
                    out.push_back ({ n.pitch, a, b - a });
                }
                if (c.loopLength <= 0) break;
            }
        }
    }
    std::sort (out.begin(), out.end(), [] (const TimedPitch& a, const TimedPitch& b)
    {
        return a.start != b.start ? a.start < b.start : a.pitch < b.pitch;
    });
    return out;
}

std::vector<int> soundingAt (const Project& p, Tick t)
{
    std::vector<int> out;
    for (auto& n : collect (p, t, t + 1))
        if (n.start <= t && n.start + n.length > t) out.push_back (n.pitch);
    std::sort (out.begin(), out.end());
    out.erase (std::unique (out.begin(), out.end()), out.end());
    return out;
}

std::string chordName (const std::vector<int>& pitches, const ScaleChoice& s)
{
    std::vector<int> held (pitches);
    std::sort (held.begin(), held.end());
    held.erase (std::unique (held.begin(), held.end()), held.end());
    std::array<bool, 12> classes {};
    int count = 0;
    for (int p : held) if (! classes[pcIndex (p)]) { classes[pcIndex (p)] = true; ++count; }
    if (count < 2) return {};
    return scaleview::chordName (held, keyOf (s));
}

//==============================================================================
// The chord lane and the key: each beat's notes, for ChordFinder.

namespace
{
struct Beat { Tick a, b; int inBar, ofBar; };

std::vector<Beat> beatsOf (const Project& p, Tick from, Tick to)
{
    std::vector<Beat> beats;
    for (int bar = p.tempo.barAt (from); p.tempo.barStart (bar) < to; ++bar)
    {
        const auto& m = p.tempo.meterAtBar (bar);
        const Tick start = p.tempo.barStart (bar), len = m.barTicks(), beat = m.beatTicks();
        const int count = (int) (len / beat);
        for (int i = 0; i < count; ++i)
            if (const Tick t = start + i * beat; t + beat > from && t < to) beats.push_back ({ std::max (t, from), std::min (t + beat, to), i, count });
    }
    return beats;
}

// How much each note tells of the harmony. The tune tells least: the highest thing sounding,
// struck by itself or well above what's struck with it. A short note off the beat tells more
// than its length: that's where a broken chord's other notes are, a strum's and a comp's.
std::vector<double> says (const std::vector<TimedPitch>& notes)
{
    constexpr Tick together = PPQ / 16;
    constexpr double offBeat = 2.6;
    std::vector<double> out (notes.size(), 1.0);
    Tick longest = 0;
    for (auto& n : notes) longest = std::max (longest, n.length);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        const auto& n = notes[i];
        if (n.length < PPQ * 3 / 5 && (n.start + PPQ / 16) % PPQ > PPQ / 5) out[i] = offBeat;
        if (n.pitch < 60) continue;
        const Tick end = n.start + n.length;
        Tick covered = 0;
        bool under = false, ofChord = false;
        int with = 0;
        const auto look = [&] (const TimedPitch& o)
        {
            const Tick shared = std::min (end, o.start + o.length) - std::max (n.start, o.start);
            if (shared <= PPQ / 50) return;
            if (o.pitch > n.pitch) { covered += shared; return; }
            under = true;
            const int apart = n.pitch - o.pitch;
            if (std::abs (o.start - n.start) >= together) return;
            // Close above another, or the top of a chord of three or more struck and let go together.
            if (apart <= 3 || (apart <= 16 && std::abs (o.start + o.length - end) < together && ++with >= 2)) ofChord = true;
        };
        for (size_t j = i + 1; j < notes.size() && notes[j].start < end; ++j) look (notes[j]);
        for (size_t j = i; j-- > 0 && notes[j].start + longest > n.start;) look (notes[j]);
        if (under && ! ofChord && covered * 5 < n.length) out[i] *= 0.15;
    }
    return out;
}

std::vector<double> asLong (std::vector<double> tells)
{
    for (auto& t : tells) t = std::min (1.0, t);
    return tells;
}

void add (std::vector<BeatHeard>& heard, const std::vector<Beat>& beats, const std::vector<TimedPitch>& notes, const std::vector<double>& tells)
{
    // Which beat a note is in: they're in order.
    const auto firstAt = [&] (Tick t) { return (size_t) (std::partition_point (beats.begin(), beats.end(), [t] (const Beat& b) { return b.b <= t; }) - beats.begin()); };
    std::vector<int> lowest (beats.size(), 200);
    const auto each = [&] (const TimedPitch& n, auto&& f)
    {
        for (size_t b = firstAt (n.start); b < beats.size() && beats[b].a < n.start + n.length; ++b)
            f (b, (double) (std::min (beats[b].b, n.start + n.length) - std::max (beats[b].a, n.start)) / (double) (beats[b].b - beats[b].a));
    };
    for (auto& n : notes) each (n, [&] (size_t b, double much) { if (much > 0.1) lowest[b] = std::min (lowest[b], n.pitch); });
    for (size_t i = 0; i < notes.size(); ++i)
        each (notes[i], [&] (size_t b, double much)
        {
            const double w = much * tells[i];
            heard[b].notes[pcIndex (notes[i].pitch)] += w;
            if (notes[i].pitch < 60 && notes[i].pitch < lowest[b] + 3) heard[b].low[pcIndex (notes[i].pitch)] += w;
        });
}

// What's been listened to of the audio clips, a beat at a time. Whether there was any.
bool add (std::vector<BeatHeard>& heard, const std::vector<Beat>& beats, const Project& p, bool detectedOnly, const HeardClips& clips)
{
    bool any = false;
    for (Id id : audioToHear (p, detectedOnly))
    {
        const auto found = clips.find (id);
        const auto* c = p.clip (id);
        if (found == clips.end() || ! found->second.sound || ! c) continue;
        const auto& sound = *found->second.sound;
        double usual = 0;
        for (auto& f : sound.frames) for (float x : f.notes) usual += x;
        if (usual <= 0 || sound.hop <= 0) continue;
        usual /= (double) sound.frames.size();
        const Tick content = c->start - c->offset, loop = c->loopLength;
        const double t0 = p.tempo.secondsAt (content);
        for (size_t b = 0; b < beats.size(); ++b)
        {
            const Tick from = std::max (beats[b].a, c->start), to = std::min (beats[b].b, c->end());
            if (to - from <= (beats[b].b - beats[b].a) / 8) continue;
            const double s0 = p.tempo.secondsAt (from), s1 = p.tempo.secondsAt (to);
            const int steps = std::max (1, (int) std::lround ((s1 - s0) / sound.hop));
            std::array<double, 12> all {}, low {};
            for (int i = 0; i < steps; ++i)
            {
                double at = s0 + (s1 - s0) * (i + 0.5) / steps;
                if (loop > 0)
                {
                    const Tick t = (Tick) p.tempo.ticksAt (at) - content;
                    at = t0 + p.tempo.secondsAt (content + t % loop) - t0;
                }
                const double frame = (found->second.start + at - t0) / sound.hop;
                if (frame < 0 || frame >= (double) sound.frames.size()) continue;
                const auto& f = sound.frames[(size_t) frame];
                for (size_t pc = 0; pc < 12; ++pc) { all[pc] += f.notes[pc]; low[pc] += f.low[pc]; }
            }
            double sum = 0;
            for (double x : all) sum += x;
            if (sum / steps < usual * 0.05) continue;   // next to nothing sounding
            const double much = (double) (to - from) / (double) (beats[b].b - beats[b].a);
            const auto share = [much] (std::array<double, 12>& x, double under, double total, std::array<double, 12>& into)
            {
                const double top = *std::max_element (x.begin(), x.end());
                if (top <= 0) return;
                double left = 0;
                for (auto& v : x) { v = std::max (0.0, v / top - under); left += v; }
                for (size_t pc = 0; pc < 12; ++pc) into[pc] += much * total * x[pc] / left;
            };
            share (all, 0.18, 1.5, heard[b].notes);
            share (low, 0.3, 0.5, heard[b].low);
            any = true;
        }
    }
    return any;
}

struct Gathered
{
    std::vector<Beat> beats;
    std::vector<BeatHeard> heard;    // for chords
    std::vector<BeatHeard> forKey;   // for the key: notes off the beat as long as they are
    std::vector<TimedPitch> notes;
    std::vector<double> tells;
    bool sound = false;
};

Gathered gather (const Project& p, Tick from, Tick to, bool detectedOnly, const HeardClips* clips)
{
    Gathered g;
    g.notes = collect (p, from, to, detectedOnly);
    if (g.notes.empty() && (! clips || clips->empty())) return g;
    g.beats = beatsOf (p, from, to);
    g.heard.resize (g.beats.size());
    for (size_t b = 0; b < g.beats.size(); ++b) { g.heard[b].beatInBar = g.beats[b].inBar; g.heard[b].beatsInBar = g.beats[b].ofBar; }
    g.tells = says (g.notes);
    g.forKey = g.heard;
    add (g.heard, g.beats, g.notes, g.tells);
    add (g.forKey, g.beats, g.notes, asLong (g.tells));
    if (clips)
    {
        g.sound = add (g.heard, g.beats, p, detectedOnly, *clips);
        add (g.forKey, g.beats, p, detectedOnly, *clips);
    }
    return g;
}

// A chord's name from the pitches that make it. The finder's root is kept where the same notes have two names (C6, Am7).
std::string nameOf (const std::vector<int>& pitches, int root, const std::vector<int>& chord, const ScaleChoice& scale)
{
    const auto asPlayed = chordName (pitches, scale);
    std::vector<int> plain;
    for (int iv : chord) plain.push_back (48 + root + iv);
    const auto rooted = chordName (plain, scale);
    const auto letterOf = [] (const std::string& n) { size_t e = n.empty() ? 0 : 1; while (e < n.size() && (n[e] == '#' || n[e] == 'b')) ++e; return n.substr (0, e); };
    if (asPlayed.empty() || rooted.empty() || letterOf (asPlayed) == letterOf (rooted)) return asPlayed;
    // Only for the very same notes: more of them is another chord, and named as it's played.
    std::array<bool, 12> a {}, b {};
    for (int x : pitches) a[pcIndex (x)] = true;
    for (int x : plain) b[pcIndex (x)] = true;
    if (a != b) return asPlayed;
    const int bass = *std::min_element (pitches.begin(), pitches.end());
    // C E G A over C is a C6, not an A minor seventh turned over.
    if (chord == std::vector<int> { 0, 3, 7, 10 } && pcIndex (bass) == pcIndex (root + 3)) return asPlayed;
    return pcIndex (bass) == pcIndex (root) ? rooted : rooted + "/" + scaleview::chordNoteName ((int) pcIndex (bass), keyOf (scale));
}
} // namespace

std::vector<Id> audioToHear (const Project& p, bool detectedOnly)
{
    std::vector<Id> out;
    const auto isHeard = heardOf (p);
    for (auto& t : p.tracks)
        if (isHeard (t))
            for (auto& c : t.clips())
                if (! c.isMidi() && ! c.muted && (! detectedOnly || c.detectChords)) out.push_back (c.id);
    return out;
}

std::vector<ChordSpan> chordsAlong (const Project& p, Tick from, Tick to, bool detectedOnly, const HeardClips* clips)
{
    std::vector<ChordSpan> out;
    from = std::max<Tick> (0, from);
    if (to <= from) return out;
    const auto g = gather (p, from, to, detectedOnly, clips);
    if (g.beats.empty()) return out;
    for (const auto& f : findChords (g.heard, g.sound ? FromWhat::Sound : FromWhat::Notes))
    {
        const auto& chord = qualities()[(size_t) f.quality].notes;
        std::array<bool, 12> member {};
        for (int iv : chord) member[pcIndex (f.root + iv)] = true;
        ChordSpan span;
        span.start = g.beats[(size_t) f.from].a;
        span.end = g.beats[(size_t) f.to - 1].b;

        // The notes that make it: the chord's own, and others that sound through most of it.
        std::array<double, 12> much {}, low {};
        for (int b = f.from; b < f.to; ++b)
            for (size_t pc = 0; pc < 12; ++pc) low[pc] += g.heard[(size_t) b].low[pc];
        const double beat = (double) std::max<Tick> (1, g.beats[(size_t) f.from].b - g.beats[(size_t) f.from].a);
        std::array<int, 12> lowestOf;
        lowestOf.fill (200);
        double sounding = 0;
        int together = 0, most = 0;
        std::vector<std::pair<Tick, int>> edges;
        for (size_t i = 0; i < g.notes.size() && g.notes[i].start < span.end; ++i)
        {
            const auto& n = g.notes[i];
            const Tick a = std::max (span.start, n.start), b = std::min (span.end, n.start + n.length);
            if (b <= a) continue;
            lowestOf[pcIndex (n.pitch)] = std::min (lowestOf[pcIndex (n.pitch)], n.pitch);
            much[pcIndex (n.pitch)] += (double) (b - a) / beat * std::min (1.0, g.tells[i]);
            edges.push_back ({ a, 1 });
            edges.push_back ({ b, -1 });
        }
        std::sort (edges.begin(), edges.end());   // one ending where another starts isn't with it
        Tick since = span.start;
        for (const auto& e : edges)
        {
            if (together > 0) sounding += (double) (e.first - since);
            since = e.first;
            together += e.second;
            most = std::max (most, together);
        }
        const double beatsSounding = sounding / beat;
        const bool fromSound = g.sound && edges.empty();
        if (fromSound)
            for (int iv : chord) span.pitches.push_back (48 + f.root + iv);
        else
            for (size_t pc = 0; pc < 12; ++pc)
                if (lowestOf[pc] < 200 && (member[pc] || much[pc] >= 0.6 * beatsSounding)) span.pitches.push_back (lowestOf[pc]);

        // A seventh whose third nobody plays is still that seventh here: the key says which.
        if (! fromSound && chord.size() > 3 && chordName (span.pitches, p.scale).find ("(no3)") != std::string::npos)
            for (int iv : chord)
                if ((iv == 3 || iv == 4) && lowestOf[pcIndex (f.root + iv)] == 200) span.pitches.push_back (60 + (int) pcIndex (f.root + iv));

        // The bass: what's lowest for most of it, when that's one of them; else, under notes, what it
        // starts on (a walking bass comes from there).
        size_t bass = (size_t) (std::max_element (low.begin(), low.end()) - low.begin());
        double lowAll = 0;
        for (double x : low) lowAll += x;
        bool plain = lowAll > 0 && member[bass] && low[bass] > lowAll * (fromSound ? 0.7 : 0.5);
        if (! plain && ! fromSound && lowAll > 0)
        {
            const auto& first = g.heard[(size_t) f.from].low;
            bass = (size_t) (std::max_element (first.begin(), first.end()) - first.begin());
            plain = first[bass] > 0 && member[bass];
        }
        if (plain)
        {
            for (auto& x : span.pitches) while (pcIndex (x) != bass && x < 36 + (int) bass + 12) x += 12;
            for (auto& x : span.pitches) if (pcIndex (x) == bass) x = 36 + (int) bass;
        }
        std::sort (span.pitches.begin(), span.pitches.end());

        // One note at a time is a tune, unless it plays the chord's own notes and nothing else.
        bool outlined = span.pitches.size() >= 3;
        for (size_t pc = 0; pc < 12; ++pc) outlined = outlined && (member[pc] || much[pc] <= 0);
        if ((most >= 2 || outlined || fromSound) && span.pitches.size() >= 2) span.name = nameOf (span.pitches, f.root, chord, p.scale);
        if (! out.empty())
        {
            // Through a silence the chord before is still the harmony.
            if (out.back().end < span.start) out.back().end = span.start;
            if (out.back().name == span.name) { out.back().end = span.end; continue; }
        }
        out.push_back (std::move (span));
    }
    return out;
}

//==============================================================================
// Keys.

namespace
{
int rootIndexOf (const char* name)
{
    for (size_t i = 0; i < scaleview::roots.size(); ++i)
        if (std::string (scaleview::roots[i].name) == name) return static_cast<int> (i);
    return 0;
}

KeyGuess guessOf (const KeyFound& k)
{
    static constexpr std::array<const char*, 12> majorRoot { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    static constexpr std::array<const char*, 12> minorRoot { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
    return { rootIndexOf ((k.minor ? minorRoot : majorRoot)[static_cast<size_t> (k.tonic)]), k.minor ? 1 : 0, k.score };
}
} // namespace

std::vector<KeyGuess> rankKeys (const std::vector<TimedPitch>& notes)
{
    std::vector<KeyGuess> ranked;
    if (notes.empty()) return ranked;
    Tick first = std::numeric_limits<Tick>::max(), last = 0;
    for (auto& n : notes) { first = std::min (first, n.start); last = std::max (last, n.start + n.length); }
    first -= first % (PPQ * 4);
    std::vector<Beat> beats;
    for (Tick t = first; t < last; t += PPQ) beats.push_back ({ t, t + PPQ, (int) (((t - first) / PPQ) % 4), 4 });
    std::vector<BeatHeard> heard (beats.size());
    for (size_t b = 0; b < beats.size(); ++b) heard[b].beatInBar = beats[b].inBar;
    auto inOrder = notes;
    std::sort (inOrder.begin(), inOrder.end(), [] (const TimedPitch& a, const TimedPitch& b) { return a.start != b.start ? a.start < b.start : a.pitch < b.pitch; });
    auto forKey = heard;
    const auto tells = says (inOrder);
    add (heard, beats, inOrder, tells);
    add (forKey, beats, inOrder, asLong (tells));
    for (auto& k : findKeys (forKey, findChords (heard))) ranked.push_back (guessOf (k));
    return ranked;
}

std::optional<KeyGuess> findScale (const Project& p, const HeardClips* clips)
{
    const auto g = gather (p, 0, p.endTick(), false, clips);
    const auto keys = g.beats.empty() ? std::vector<KeyFound> {} : findKeys (g.forKey, findChords (g.heard, g.sound ? FromWhat::Sound : FromWhat::Notes));
    if (keys.empty()) return std::nullopt;
    auto best = guessOf (keys[0]);
    // The degrees that tell the other scales apart: which of each pair is plainly the one played.
    std::array<double, 12> much {};
    double total = 0;
    for (auto& b : g.forKey) for (size_t pc = 0; pc < 12; ++pc) { much[pc] += b.notes[pc]; total += b.notes[pc]; }
    const auto at = [&] (int degree) { return much[pcIndex (keys[0].tonic + degree)] / total; };
    const auto plainly = [&] (int one, int notOther) { return at (one) > 0.03 && at (one) > 6 * at (notOther); };
    const char* name = nullptr;
    if (keys[0].minor)
    {
        if (plainly (1, 2)) name = "Phrygian";
        else if (plainly (9, 8)) name = "Dorian";
        else if (plainly (11, 10) && at (8) > 0.03) name = "Harmonic Minor";
    }
    else if (plainly (10, 11)) name = "Mixolydian";
    else if (plainly (6, 5)) name = "Lydian";
    if (name)
        for (size_t i = 0; i < scaleview::scales.size(); ++i)
            if (std::string (scaleview::scales[i].name) == name) best.scale = (int) i;
    return best;
}

//==============================================================================
bool inScale (const ScaleChoice& s, int pitch)
{
    const int root = scaleview::roots[static_cast<size_t> (std::clamp (s.root, 0, static_cast<int> (scaleview::roots.size()) - 1))].pitchClass();
    const auto& scale = scaleview::scales[static_cast<size_t> (std::clamp (s.scale, 0, static_cast<int> (scaleview::scales.size()) - 1))];
    for (int iv : scale.intervals)
        if (pcIndex (root + iv) == pcIndex (pitch)) return true;
    return false;
}

bool isRoot (const ScaleChoice& s, int pitch)
{
    const int root = scaleview::roots[static_cast<size_t> (std::clamp (s.root, 0, static_cast<int> (scaleview::roots.size()) - 1))].pitchClass();
    return pcIndex (root) == pcIndex (pitch);
}

std::string scaleName (const ScaleChoice& s)
{
    const auto& root = scaleview::roots[static_cast<size_t> (std::clamp (s.root, 0, static_cast<int> (scaleview::roots.size()) - 1))];
    const auto& scale = scaleview::scales[static_cast<size_t> (std::clamp (s.scale, 0, static_cast<int> (scaleview::scales.size()) - 1))];
    return std::string (root.name) + " " + scale.name;
}

std::string noteName (const ScaleChoice& s, int pitch)
{
    const int octave = notes::octaveOf (pitch);
    return scaleview::chordNoteName (static_cast<int> (pcIndex (pitch)), keyOf (s)) + std::to_string (octave);
}

} // namespace kal::harmony
