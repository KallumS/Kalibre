// Chords and keys found in notes and in recordings (decision 0232).
#include "Check.h"
#include "Edit.h"
#include "Harmony.h"
#include "NoteHearing.h"
#include "NoteMoving.h"
#include "PlayedChords.h"
#include "ScaleModel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace kal;

namespace
{
constexpr double pi = 3.14159265358979323846;

struct Song
{
    Project p;
    Id clip = 0;
    explicit Song (Tick length)
    {
        p.tracks.clear();
        const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
        clip = edit::addMidiClip (p, t, 0, length);
    }
    void put (int pitch, double beat, double beats) { edit::addNote (p, clip, { 0, (Tick) (beat * PPQ), (Tick) (beats * PPQ), pitch, 90 }); }
    std::string chords() const
    {
        std::string out;
        for (auto& s : harmony::chordsAlong (p, 0, p.endTick())) out += (out.empty() ? "" : " | ") + s.name;
        return out;
    }
    std::string scale() const
    {
        const auto k = harmony::findScale (p);
        ScaleChoice s;
        if (k) { s.root = k->root; s.scale = k->scale; }
        return k ? harmony::scaleName (s) : "";
    }
};

// Notes as sound: twelve harmonics each, dying away, at 44.1 kHz.
struct Tone { int pitch; double start, length; };
std::vector<float> played (const std::vector<Tone>& tones, double seconds, double cents = 0)
{
    std::vector<float> out ((size_t) (seconds * 44100), 0.0f);
    for (auto& t : tones)
    {
        const double hz = 440.0 * std::pow (2.0, (t.pitch - 69 + cents / 100) / 12.0);
        for (int h = 1; h <= 12 && hz * h < 15000; ++h)
            for (int i = 0; i < (int) (t.length * 44100); ++i)
            {
                const size_t at = (size_t) (t.start * 44100) + (size_t) i;
                if (at >= out.size()) break;
                const double s = i / 44100.0;
                out[at] += (float) (0.1 * std::pow (h, -1.3) * std::exp (-s * (0.6 + 0.3 * h)) * std::min (1.0, s / 0.005) * std::sin (2 * pi * hz * h * s));
            }
    }
    return out;
}
// C, Am, F, G: two seconds each (a bar at 120), a bass under each.
std::vector<Tone> fourChords()
{
    std::vector<Tone> t;
    const int chords[4][4] { { 36, 60, 64, 67 }, { 45, 57, 60, 64 }, { 41, 57, 60, 65 }, { 43, 59, 62, 67 } };
    for (int c = 0; c < 4; ++c) for (int n : chords[c]) t.push_back ({ n, c * 2.0, 1.95 });
    return t;
}
Project withAudio (Id& clip, Tick start = 0)
{
    Project p;
    p.tracks.clear();
    const Id t = edit::addTrack (p, TrackKind::Track, "Guitar");
    Clip c;
    c.id = clip = p.newId();
    c.kind = Clip::Kind::Audio;
    c.start = start;
    c.length = PPQ * 16;
    p.track (t)->clips().push_back (c);
    return p;
}
std::string namesOf (const std::vector<harmony::ChordSpan>& spans)
{
    std::string out;
    for (auto& s : spans) out += (out.empty() ? "" : " | ") + s.name;
    return out;
}
} // namespace

TEST ("detection: a tune's passing notes over broken chords and a walking bass don't make chords of their own (0232)")
{
    Song s (PPQ * 16);
    const int broken[4][3] { { 60, 64, 67 }, { 57, 60, 64 }, { 57, 60, 65 }, { 59, 62, 67 } };
    const int bass[4][4] { { 36, 38, 40, 43 }, { 45, 47, 48, 45 }, { 41, 43, 45, 41 }, { 43, 45, 47, 43 } };
    const int tune[4][8] { { 76, 77, 79, 77, 76, 74, 72, 74 }, { 76, 74, 72, 71, 72, 74, 76, 77 }, { 77, 76, 74, 72, 74, 76, 77, 79 }, { 79, 77, 76, 74, 71, 72, 74, 71 } };
    for (int bar = 0; bar < 4; ++bar)
    {
        for (int i = 0; i < 8; ++i) { s.put (broken[bar][i % 4 == 3 ? 1 : i % 4], bar * 4 + i * 0.5, 0.48); s.put (tune[bar][i], bar * 4 + i * 0.5, 0.45); }
        for (int i = 0; i < 4; ++i) s.put (bass[bar][i], bar * 4 + i, 0.9);
    }
    CHECK_EQ (s.chords(), std::string ("C | Amin | F | G"));
}

TEST ("detection: two, five, one, four is in the key of its one, not its four (0232)")
{
    Song s (PPQ * 32);
    for (int turn = 0; turn < 2; ++turn)
    {
        const double at = turn * 16;
        for (int n : { 45, 57, 60, 64, 67 }) s.put (n, at, 3.9);        // Am7
        for (int n : { 38, 57, 60, 62, 66 }) s.put (n, at + 4, 3.9);    // D7
        for (int n : { 43, 55, 59, 62, 66 }) s.put (n, at + 8, 3.9);    // Gmaj7
        for (int n : { 36, 55, 60, 64, 67 }) s.put (n, at + 12, 3.9);   // C
    }
    CHECK_EQ (s.scale(), std::string ("G Major"));
}

TEST ("detection: a held chord keeps its whole name, and a slash its bass (0232)")
{
    Song s (PPQ * 16);
    for (int n : { 48, 52, 55, 58, 62, 69 }) s.put (n, 0, 3.9);   // C13
    for (int n : { 45, 53, 60, 65 }) s.put (n, 4, 3.9);           // F over A
    for (int n : { 43, 50 }) s.put (n, 8, 3.9);                   // a fifth
    for (int n : { 45, 52, 60, 67 }) s.put (n, 12, 3.9);          // A minor seventh, not C with a sixth
    CHECK_EQ (s.chords(), std::string ("C13 | F/A | G5 | Amin7"));
}

TEST ("detection: a scale that's plainly Dorian, Mixolydian, Phrygian or Lydian is called so (0232)")
{
    const auto of = [] (std::vector<int> steps, int root)
    {
        Song s (PPQ * 24);
        for (int i = 0; i < 16; ++i) s.put (root + (i < 8 ? (i == 7 ? 12 : steps[(size_t) i]) : (i == 8 ? 12 : steps[(size_t) (15 - i)])), i, 0.95);
        for (int k : { 0, 2, 4 }) s.put (root - 12 + steps[(size_t) k], 16, 7.9);
        return s.scale();
    };
    CHECK_EQ (of ({ 0, 2, 4, 5, 7, 9, 11 }, 60), std::string ("C Major"));
    CHECK_EQ (of ({ 0, 2, 3, 5, 7, 9, 10 }, 62), std::string ("D Dorian"));
    CHECK_EQ (of ({ 0, 2, 4, 5, 7, 9, 10 }, 67), std::string ("G Mixolydian"));
    CHECK_EQ (of ({ 0, 1, 3, 5, 7, 8, 10 }, 64), std::string ("E Phrygian"));
    CHECK_EQ (of ({ 0, 2, 4, 6, 7, 9, 11 }, 65), std::string ("F Lydian"));
}

TEST ("detection: a recording's chords and key are heard, whatever its tuning (0232)")
{
    for (const double cents : { 0.0, 32.0, -28.0 })
    {
        Id clip = 0;
        const auto p = withAudio (clip);
        const auto sound = played (fourChords(), 8.0, cents);
        auto heard = std::make_shared<harmony::HeardSound> (harmony::hearNotes (sound.data(), (int) sound.size(), 44100));
        CHECK (std::abs (heard->tuning - cents / 100) < 0.06);
        const harmony::HeardClips clips { { clip, { heard, 0 } } };
        CHECK_EQ (namesOf (harmony::chordsAlong (p, 0, p.endTick(), false, &clips)), std::string ("C | Amin | F | G"));
        const auto key = harmony::findScale (p, &clips);
        CHECK (key && key->root == 0 && key->scale == 0);
    }
}

TEST ("detection: a recording's chords are where its clip plays them: moved, trimmed and looped (0232)")
{
    const auto sound = played (fourChords(), 8.0);
    auto heard = std::make_shared<harmony::HeardSound> (harmony::hearNotes (sound.data(), (int) sound.size(), 44100));
    Id clip = 0;
    auto p = withAudio (clip, PPQ * 8);
    auto* c = p.clip (clip);
    // From its second bar on, going round its first two: Am F Am F, from bar 3.
    c->loopLength = PPQ * 8;
    const harmony::HeardClips clips { { clip, { heard, 2.0 } } };
    const auto spans = harmony::chordsAlong (p, 0, p.endTick(), false, &clips);
    CHECK_EQ (namesOf (spans), std::string ("Amin | F | Amin | F"));
    if (spans.size() == 4) { CHECK_EQ (spans[0].start, Tick (PPQ * 8)); CHECK_EQ (spans[2].start, Tick (PPQ * 16)); }
    // Only when asked for, and nothing before it's been listened to.
    CHECK (harmony::chordsAlong (p, 0, p.endTick(), true, &clips).empty());
    c->detectChords = true;
    CHECK_EQ (harmony::chordsAlong (p, 0, p.endTick(), true, &clips).size(), size_t (4));
    CHECK (harmony::chordsAlong (p, 0, p.endTick(), true).empty());
}

TEST ("detection: silence, and nothing at all, have no chords and no key (0232)")
{
    std::vector<float> quiet (44100, 0.0f);
    auto heard = std::make_shared<harmony::HeardSound> (harmony::hearNotes (quiet.data(), 44100, 44100));
    Id clip = 0;
    const auto p = withAudio (clip);
    const harmony::HeardClips clips { { clip, { heard, 0 } } };
    CHECK (harmony::chordsAlong (p, 0, p.endTick(), false, &clips).empty());
    CHECK (! harmony::findScale (p, &clips));
    CHECK (! harmony::findScale (p));
    CHECK (harmony::hearNotes (nullptr, 0, 44100).frames.empty());
    CHECK (harmony::hearNotes (quiet.data(), 44100, 44100, [] { return true; }).frames.empty());
}

TEST ("detection: a long song's chord lane is read quickly (0232)")
{
    Song s (PPQ * 4 * 400);
    const int roots[] { 48, 45, 41, 43 };
    // Sorted once, not after each.
    auto& midi = s.p.clip (s.clip)->midi;
    const auto add = [&] (int pitch, double beat, double beats) { Note n; n.id = s.p.newId(); n.start = (Tick) (beat * PPQ); n.length = (Tick) (beats * PPQ); n.pitch = pitch; n.velocity = 90; midi.notes.push_back (n); };
    for (int bar = 0; bar < 400; ++bar)
        for (int i = 0; i < 16; ++i) for (int n : { 0, 7, 12, 16 }) add (roots[bar % 4] + n, bar * 4 + i * 0.25, 0.24);
    edit::sortNotes (midi);
    const auto began = std::chrono::steady_clock::now();
    const auto spans = harmony::chordsAlong (s.p, 0, s.p.endTick());
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - began).count();
    std::printf ("    %d chords in 400 bars, 25600 notes: %.0f ms\n", (int) spans.size(), ms);
    CHECK_EQ (spans.size(), size_t (400));
    CHECK (ms < 3000);
}

//==============================================================================
namespace
{
std::vector<int> pitchesAt (const Project& p, Tick t) { return harmony::soundingAt (p, t); }
}

TEST ("detection: a sixth chord on its own root is a sixth, not a minor seventh turned over (0232)")
{
    Song s (PPQ * 4);
    for (int n : { 48, 64, 67, 69 }) s.put (n, 0, 3.9);
    CHECK_EQ (namesOf (harmony::chordsAlong (s.p, 0, PPQ * 4, false)), std::string ("C6"));
}

TEST ("detection: a walking bass's passing notes don't name the chord; the one it starts on does (0232)")
{
    Song s (PPQ * 12);
    for (int n : { 62, 65, 69, 72 }) s.put (n, 0, 4);
    for (int n : { 59, 62, 65, 67 }) s.put (n, 4, 4);
    for (int n : { 60, 64, 67, 71 }) s.put (n, 8, 4);
    int beat = 0;
    for (int n : { 38, 40, 41, 43, 43, 41, 40, 38, 36, 36, 36, 36 }) s.put (n, beat++, 1);
    CHECK_EQ (namesOf (harmony::chordsAlong (s.p, 0, PPQ * 12, false)), std::string ("Dmin7 | G7 | Cmaj7"));
}

TEST ("detection: a tune by itself, no chords under it, is in the key it's at home in (0232)")
{
    const auto keyOf = [] (std::vector<std::pair<int, double>> tune)
    {
        std::vector<harmony::TimedPitch> notes;
        double at = 0;
        for (auto [pitch, beats] : tune) { notes.push_back ({ pitch, (Tick) (at * PPQ), (Tick) (beats * PPQ) }); at += beats; }
        return harmony::rankKeys (notes).front();
    };
    const auto is = [] (const harmony::KeyGuess& k, int pc, int scale) { return scaleview::roots[(size_t) k.root].pitchClass() == pc && k.scale == scale; };
    CHECK (is (keyOf ({ { 62, 1 }, { 62, 1 }, { 69, 1 }, { 69, 1 }, { 71, 1 }, { 71, 1 }, { 69, 2 } }), 2, 0));                                  // Twinkle, in D
    CHECK (is (keyOf ({ { 64, 1 }, { 65, 1 }, { 67, 1 }, { 65, 1 }, { 64, 1 }, { 62, 1 }, { 60, 1 }, { 62, 1 }, { 64, 1 }, { 62, 1 }, { 60, 1 }, { 59, 1 }, { 57, 1 } }), 9, 1));   // falls to A
    CHECK (is (keyOf ({ { 62, 1 }, { 64, 1 }, { 65, 1 }, { 67, 1 }, { 69, 2 }, { 65, 1 }, { 69, 1 }, { 67, 1 }, { 64, 1 }, { 67, 1 }, { 64, 1 }, { 65, 1 }, { 62, 1 }, { 64, 1 }, { 61, 1 }, { 62, 4 } }), 2, 1));
}

TEST ("change a chord: each note takes its part in the chord typed over it, and the rest stay (0233)")
{
    Song s (PPQ * 12);
    for (double bar : { 0.0, 4.0, 8.0 }) for (int n : { 48, 60, 64, 67 }) s.put (n, bar, 3.9);
    s.put (74, 6, 1);   // a passing D
    const auto with = [&] (const char* to) { auto p = s.p; const auto r = playchords::change (p, { s.clip }, { PPQ * 4, PPQ * 8 }, "C", to); CHECK (r.midiNotes > 0 || std::string (to) == "C"); return p; };
    using Pitches = std::vector<int>;
    CHECK (pitchesAt (with ("Cm"), PPQ * 5) == (Pitches { 48, 60, 63, 67 }));
    CHECK (pitchesAt (with ("F"), PPQ * 5) == (Pitches { 53, 65, 69, 72 }));
    CHECK (pitchesAt (with ("Am"), PPQ * 5) == (Pitches { 45, 57, 60, 64 }));
    CHECK (pitchesAt (with ("Csus4"), PPQ * 5) == (Pitches { 48, 60, 65, 67 }));
    CHECK (pitchesAt (with ("C7"), PPQ * 5) == (Pitches { 48, 60, 64, 67, 70 }));
    CHECK (pitchesAt (with ("C/E"), PPQ * 5) == (Pitches { 52, 60, 64, 67 }));
    const auto p = with ("Cm");
    CHECK (pitchesAt (p, PPQ * 6 + 10) == (Pitches { 48, 60, 63, 67, 74 }));
    CHECK (pitchesAt (p, PPQ) == (Pitches { 48, 60, 64, 67 }));
    CHECK (pitchesAt (p, PPQ * 9) == (Pitches { 48, 60, 64, 67 }));
    CHECK_EQ (p.chords.size(), size_t (1));
    CHECK (! playchords::movesBetween ("C", "nothing"));
}

TEST ("change a chord: in a looping clip only that time round changes (0233)")
{
    Song s (PPQ * 16);
    for (int n : { 48, 60, 64, 67 }) s.put (n, 0, 3.9);
    s.p.clip (s.clip)->loopLength = PPQ * 4;
    playchords::change (s.p, { s.clip }, { PPQ * 8, PPQ * 12 }, "C", "Cm");
    CHECK (pitchesAt (s.p, PPQ * 5) == (std::vector<int> { 48, 60, 64, 67 }));
    CHECK (pitchesAt (s.p, PPQ * 9) == (std::vector<int> { 48, 60, 63, 67 }));
    CHECK (pitchesAt (s.p, PPQ * 13) == (std::vector<int> { 48, 60, 64, 67 }));
}

TEST ("change a chord: a recording's third moved is a minor chord, its other notes as they were to a tenth of a dB (0233)")
{
    const auto level = [] (const std::vector<float>& x, int pitch)
    {
        const double hz = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
        double re = 0, im = 0;
        const int from = 22050, n = 44100;
        for (int i = 0; i < n; ++i) { const double w = 0.5 - 0.5 * std::cos (2 * pi * i / n), t = 2 * pi * hz * i / 44100; re += w * x[(size_t) (from + i)] * std::cos (t); im += w * x[(size_t) (from + i)] * std::sin (t); }
        return 20 * std::log10 (std::hypot (re, im) + 1e-9);
    };
    const auto before = played ({ { 48, 0, 2 }, { 60, 0, 2 }, { 64, 0, 2 }, { 67, 0, 2 } }, 2.0);
    const auto wanted = played ({ { 48, 0, 2 }, { 60, 0, 2 }, { 63, 0, 2 }, { 67, 0, 2 } }, 2.0);
    auto after = before;
    std::array<int, 12> by {};
    by[4] = -1;
    float* channels[] { after.data() };
    harmony::moveNotes (channels, 1, (int) after.size(), 44100, by);
    for (int n : { 48, 60, 67 }) CHECK (std::abs (level (after, n) - level (before, n)) < 0.1);
    CHECK (std::abs (level (after, 63) - level (wanted, 63)) < 1.5);
    CHECK (level (after, 64) < level (before, 64) - 40);
    // Nothing to move: not a sample changed.
    auto same = before;
    float* sameChannels[] { same.data() };
    by[4] = 0;
    by[1] = 2;   // a note that isn't there
    harmony::moveNotes (sameChannels, 1, (int) same.size(), 44100, by);
    double most = 0;
    for (size_t i = 0; i < same.size(); ++i) most = std::max (most, (double) std::abs (same[i] - before[i]));
    std::printf ("    a note that isn't there: %.5f at most\n", most);
    CHECK (most < 0.002);
}
