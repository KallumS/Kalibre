#include "Playback.h"
#include "ByLength.h"

#include "Mpe.h"

#include <map>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace kal::playback
{

namespace
{
void eraseIfRegion (std::vector<AudioRegion>& regions, double from)
{
    regions.erase (std::remove_if (regions.begin(), regions.end(), [from] (const AudioRegion& r) { return r.startSeconds >= from; }), regions.end());
    for (auto& r : regions)
        if (r.endSeconds > from) { r.endSeconds = from; r.fadeOut = std::min (0.005, from - r.startSeconds); }
}

std::uint8_t b7 (int v) { return static_cast<std::uint8_t> (std::clamp (v, 0, 127)); }

const Articulation* articulationOf (const Project& p, const Track& t, const Note& n)
{
    if (n.articulation < 0) return nullptr;
    const auto* map = p.articulationMap (t.articulationMap);
    if (! map || n.articulation >= static_cast<int> (map->articulations.size())) return nullptr;
    return &map->articulations[static_cast<size_t> (n.articulation)];
}

MidiMessage message (double seconds, int order, int status, int d1, int d2, std::uint8_t size = 3)
{
    MidiMessage m;
    m.seconds = seconds;
    m.order = order;
    m.bytes[0] = static_cast<std::uint8_t> (status);
    m.bytes[1] = b7 (d1);
    m.bytes[2] = b7 (d2);
    m.size = size;
    return m;
}
} // namespace

Rolled roll (const MidiMessage& m, Dice& dice)
{
    Rolled r;
    r.velocity = m.bytes[2];
    if (m.chance < 100 && dice.next() * 100.0 >= m.chance) { r.plays = false; return r; }
    if (m.velocityRange > 0)
    {
        const int span = m.velocityRange;
        const int v = (int) m.bytes[2] + (int) std::floor (dice.next() * (2 * span + 1)) - span;
        r.velocity = (std::uint8_t) std::clamp (v, 1, 127);
    }
    if (m.jitter > 0) r.delay = dice.next() * m.jitter;
    return r;
}

double noteDelaySeconds (const Project& p, const Track& t, const Note& n)
{
    double ms = t.delayMs + n.delayMs;
    if (const auto* a = articulationOf (p, t, n)) ms += a->delayMs;
    return ms / 1000.0;
}

CompiledTrack compile (const Project& p, const Track& t)
{
    CompiledTrack out;
    out.track = t.id;
    if (! t.holdsClips() || t.isFx()) return out;   // an FX track's clips play nothing (0172)
    const double trackDelay = t.delayMs / 1000.0;
    const auto& tempo = p.tempo;
    std::array<double, 16> mpeBusy {};   // when each member channel is free again
    mpeBusy[0] = 1.0e300;                // channel 1 is the zone's master
    if (t.mpe)
    {
        // The MPE zone: channel 1 the master, 15 member channels (MCM, RPN 6).
        for (auto [cc, v] : { std::pair { 101, 0 }, std::pair { 100, 6 }, std::pair { 6, 15 } })
            out.midi.push_back (message (0.0, 0, 0xB0, cc, v));
    }

    for (const auto& c : t.clips())
    {
        if (c.muted) continue;
        if (c.isMidi())
        {
            const Tick content = c.loopLength > 0 ? c.loopLength : std::numeric_limits<Tick>::max() / 4;
            // Articulations by length (0179): picked for the notes with none of their own.
            const auto picked = bylength::picks (p, t, c);
            for (Tick base = c.start - c.offset; base < c.end(); base += content)
            {
                for (const auto& played : c.midi.notes)
                {
                    Note n = played;
                    if (n.articulation < 0)
                        if (auto it = picked.find (n.id); it != picked.end()) n.articulation = it->second;
                    if (n.muted) continue;
                    if (c.loopLength > 0 && n.start >= c.loopLength) continue;
                    Tick a = base + n.start, b = a + n.length;
                    if (a < c.start || a >= c.end()) continue;
                    b = std::min (b, c.end());
                    if (c.loopLength > 0) b = std::min (b, base + c.loopLength);
                    if (b <= a) continue;

                    const auto* art = articulationOf (p, t, n);
                    const double delay = noteDelaySeconds (p, t, n);
                    const double on = tempo.secondsAt (a) + delay;
                    const double off = tempo.secondsAt (b) + delay;
                    int channel = n.channel & 15;
                    // A timing range is at most a quarter of the note, so it never starts after it ends;
                    // what's told before the note is before the earliest it can start.
                    const double range = std::min (std::max (0.0, n.timingMs) / 1000.0, (off - on) / 4.0);
                    const double starts = range > 0 ? on - range : on;
                    const auto before = [&out, starts] (double at, MidiMessage m)
                    {
                        m.seconds = at;
                        m.lead = (float) (starts - at);
                        out.midi.push_back (m);
                    };
                    if (art)
                    {
                        if (art->channel >= 0) channel = art->channel & 15;
                        // What switches the articulation goes a moment before the note.
                        const double pre = starts - 0.001;
                        if (art->program >= 0) before (pre, message (0, 1, 0xC0 | channel, art->program, 0, 2));
                        if (art->cc >= 0) before (pre, message (0, 1, 0xB0 | channel, art->cc, art->ccValue));
                        if (art->keyswitch >= 0)
                        {
                            before (pre, message (0, 1, 0x90 | channel, art->keyswitch, art->keyswitchVelocity));
                            before (pre + 0.0005, message (0, 0, 0x80 | channel, art->keyswitch, 0));
                        }
                        // An imported map's further outputs: more keys held together, controllers, programs (0072).
                        for (const auto& o : art->more)
                        {
                            if (o.kind == ArtOutput::Program) before (pre, message (0, 1, 0xC0 | channel, o.number & 127, 0, 2));
                            else if (o.kind == ArtOutput::Controller) before (pre, message (0, 1, 0xB0 | channel, o.number & 127, o.value & 127));
                            else
                            {
                                before (pre, message (0, 1, 0x90 | channel, o.number & 127, std::clamp (o.value, 1, 127)));
                                before (pre + 0.0005, message (0, 0, 0x80 | channel, o.number & 127, 0));
                            }
                        }
                    }
                    if (t.mpe)
                    {
                        // MPE (decision 0042): a channel of its own, 2-16, the one free longest.
                        int best = 1;
                        for (int ch = 1; ch < 16; ++ch)
                            if (mpeBusy[(size_t) ch] < mpeBusy[(size_t) best]) best = ch;
                        channel = best;
                        mpeBusy[(size_t) channel] = off;
                        const auto first = mpe::expressionAt (n, 0);
                        const int bend = mpe::bendValue (first.bend);
                        before (starts - 0.0005, message (0, 1, 0xE0 | channel, bend & 127, bend >> 7));
                        before (starts - 0.0005, message (0, 1, 0xB0 | channel, 74, (int) std::lround (first.timbre * 127)));
                        before (starts - 0.0005, message (0, 1, 0xD0 | channel, (int) std::lround (first.pressure * 127), 0, 2));
                        for (auto& e : n.expression)
                        {
                            if (e.tick <= 0 || a + e.tick >= b) continue;
                            const double s = tempo.secondsAt (a + e.tick) + delay;
                            const int v = mpe::bendValue (e.bend);
                            out.midi.push_back (message (s, 1, 0xE0 | channel, v & 127, v >> 7));
                            out.midi.push_back (message (s, 1, 0xD0 | channel, (int) std::lround (e.pressure * 127), 0, 2));
                            out.midi.push_back (message (s, 1, 0xB0 | channel, 74, (int) std::lround (e.timbre * 127)));
                        }
                    }
                    auto noteOn = message (on, 2, 0x90 | channel, n.pitch, std::max (1, n.velocity));
                    // Played differently each time (decision 0061).
                    noteOn.chance = (std::uint8_t) std::clamp (n.chance, 0, 100);
                    noteOn.velocityRange = (std::uint8_t) std::clamp (n.velocityRange, 0, 127);
                    if (range > 0)
                    {
                        noteOn.seconds -= range;
                        noteOn.jitter = (float) (2.0 * range);
                    }
                    out.midi.push_back (noteOn);
                    out.midi.push_back (message (off, 0, 0x80 | channel, n.pitch, 0));
                }
                for (const auto& e : c.midi.events)
                {
                    if (c.loopLength > 0 && e.tick >= c.loopLength) continue;
                    const Tick a = base + e.tick;
                    if (a < c.start || a >= c.end()) continue;
                    const double s = tempo.secondsAt (a) + trackDelay;
                    const int ch = e.channel & 15;
                    switch (e.type)
                    {
                        case EventType::Controller:      out.midi.push_back (message (s, 1, 0xB0 | ch, e.number, e.value)); break;
                        case EventType::PitchBend:       out.midi.push_back (message (s, 1, 0xE0 | ch, e.value & 127, (e.value >> 7) & 127)); break;
                        case EventType::ChannelPressure: out.midi.push_back (message (s, 1, 0xD0 | ch, e.value, 0, 2)); break;
                        case EventType::PolyPressure:    out.midi.push_back (message (s, 1, 0xA0 | ch, e.number, e.value)); break;
                        case EventType::ProgramChange:   out.midi.push_back (message (s, 1, 0xC0 | ch, e.value, 0, 2)); break;
                    }
                }
                if (c.loopLength <= 0) break;
            }
        }
        else
        {
            // A plain clip reads the file itself; a warped, reversed or transposed one
            // reads its own render, which starts where the clip's content starts.
            const bool plain = c.audio.warp == WarpMode::Off && ! c.audio.reversed && std::abs (c.audio.transpose) < 1e-6;
            // A looped clip plays its content again each pass: a region a pass.
            const Tick contentStart = c.start - c.offset;
            const Tick content = c.loopLength > 0 ? c.loopLength : std::numeric_limits<Tick>::max() / 4;
            Tick base = contentStart;
            if (c.loopLength > 0) base += (c.start - contentStart) / content * content;
            for (; base < c.end(); base += content)
            {
                const Tick a = std::max (c.start, base), b = std::min (c.end(), c.loopLength > 0 ? base + content : c.end());
                if (b <= a) continue;
                AudioRegion r;
                r.clip = c.id;
                // The edges' fine part puts them between ticks, on a zero crossing (decision 0054).
                const double startFine = a == c.start ? c.audio.startFine : 0.0;
                const double endFine = b == c.end() ? c.audio.endFine : 0.0;
                r.startSeconds = tempo.secondsAt (a) + startFine + trackDelay;
                r.endSeconds = tempo.secondsAt (b) + endFine + trackDelay;
                const double into = tempo.secondsAt (a) - tempo.secondsAt (base);
                r.sourceSeconds = (plain ? c.audio.sourceStart + into : into) + startFine;
                r.gain = std::pow (10.0, c.audio.gainDb / 20.0) * (c.audio.inverted ? -1.0 : 1.0);
                // Fades at the clip's own ends, not at every pass.
                r.fadeIn = a == c.start ? c.audio.fadeIn : 0.0;
                r.fadeOut = b == c.end() ? c.audio.fadeOut : 0.0;
                r.file = c.audio.renderedFile.empty() ? c.audio.file : c.audio.renderedFile;
                out.audio.push_back (r);
                if (c.loopLength <= 0) break;
            }
        }
    }
    std::stable_sort (out.midi.begin(), out.midi.end(), [] (const MidiMessage& a, const MidiMessage& b)
    {
        return a.seconds != b.seconds ? a.seconds < b.seconds : a.order < b.order;
    });
    std::stable_sort (out.audio.begin(), out.audio.end(), [] (const AudioRegion& a, const AudioRegion& b)
    {
        return a.startSeconds < b.startSeconds;
    });
    // Where audio clips overlap, they crossfade over the overlap (decision 0030).
    for (size_t i = 0; i + 1 < out.audio.size(); ++i)
        for (size_t j = i + 1; j < out.audio.size() && out.audio[j].startSeconds < out.audio[i].endSeconds; ++j)
        {
            const double overlap = std::min (out.audio[i].endSeconds, out.audio[j].endSeconds) - out.audio[j].startSeconds;
            if (overlap <= 0) continue;
            out.audio[i].fadeOut = std::max (out.audio[i].fadeOut, out.audio[i].endSeconds - out.audio[j].startSeconds);
            out.audio[j].fadeIn = std::max (out.audio[j].fadeIn, overlap);
        }
    return out;
}

std::vector<CompiledTrack> compileAll (const Project& p)
{
    std::vector<CompiledTrack> out;
    for (auto& t : p.tracks) out.push_back (compile (p, t));
    return out;
}

bool owedAt (const MidiMessage& m, double from) { return m.lead > 0 && m.seconds < from && m.seconds + (double) m.lead >= from - 1.0e-6; }

size_t firstAtOrAfter (const std::vector<MidiMessage>& list, double seconds)
{
    auto it = std::lower_bound (list.begin(), list.end(), seconds,
                                [] (const MidiMessage& m, double s) { return m.seconds < s; });
    return static_cast<size_t> (it - list.begin());
}

std::set<Id> silentTracks (const Project& p)
{
    std::map<Id, const Track*> byId;
    std::set<Id> soloed, around;   // those soloed, and every folder round one
    for (auto& t : p.tracks) byId[t.id] = &t;
    const auto parentOf = [&byId] (const Track* t) -> const Track* { const auto it = byId.find (t->parent); return it == byId.end() ? nullptr : it->second; };
    for (auto& t : p.tracks)
        if (t.solo)
        {
            soloed.insert (t.id);
            for (auto* f = parentOf (&t); f != nullptr && around.insert (f->id).second;) f = parentOf (f);
        }
    std::set<Id> silent;
    for (auto& t : p.tracks)
    {
        bool muted = false, heard = soloed.empty() || t.kind == TrackKind::Master || t.kind == TrackKind::Return || t.isCue() || t.isFx() || around.count (t.id) > 0;
        int deep = 0;
        for (const Track* f = &t; f != nullptr && deep < 100; f = parentOf (f), ++deep)
        {
            muted = muted || f->mute;
            heard = heard || soloed.count (f->id) > 0;
        }
        if (muted || ! heard || ! t.enabled) silent.insert (t.id);
    }
    return silent;
}

} // namespace kal::playback
