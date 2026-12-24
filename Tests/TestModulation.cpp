#include "Check.h"
#include "Modulation.h"

#include <cmath>
#include <set>

using namespace kal;
using namespace kal::modulation;

TEST ("lfo: shapes at known phases")
{
    CHECK (std::abs (lfoShape (LfoShape::Sine, 0.25) - 1.0) < 1e-9);
    CHECK (std::abs (lfoShape (LfoShape::Triangle, 0.5)) < 1e-9);
    CHECK_EQ (lfoShape (LfoShape::Square, 0.75), -1.0);
    CHECK (std::abs (lfoShape (LfoShape::SawUp, 0.75) - 0.5) < 1e-9);
}

TEST ("lfo: synced to the song gives the same value at the same place")
{
    Modulator m;
    m.kind = ModKind::Lfo;
    m.sync = true;
    m.syncBeats = 4;
    m.shape = LfoShape::SawUp;
    Runner r;
    r.prepare (48000);
    Clock c { 48000, 512, true, 2.0, 120 };
    const double a = r.advance (m, c, 0);
    Runner r2;
    r2.prepare (48000);
    CHECK_EQ (r2.advance (m, c, 0), a);
    CHECK (std::abs (a - 0.0) < 1e-9);   // halfway through a 4-beat cycle
}

TEST ("adsr: rises on a note, holds at sustain, falls after release")
{
    Modulator m;
    m.kind = ModKind::Adsr;
    m.attack = 0.01; m.decay = 0.01; m.sustain = 0.5; m.release = 0.01;
    Runner r;
    r.prepare (48000);
    Clock c { 48000, 4800, false, 0, 120 };   // 0.1 s blocks
    CHECK_EQ (r.advance (m, c, 0), 0.0);
    r.noteOn();
    CHECK (std::abs (r.advance (m, c, 0) - 0.5) < 1e-9);
    CHECK (std::abs (r.advance (m, c, 0) - 0.5) < 1e-9);
    r.noteOff();
    CHECK_EQ (r.advance (m, c, 0), 0.0);
}

TEST ("adsr: a note that starts as the one before it ends is held, not let go (0228)")
{
    Modulator m;
    m.kind = ModKind::Adsr;
    m.attack = 0.0001; m.decay = 0.0001; m.sustain = 0.5; m.release = 0.0001;
    modulation::Runner r;
    r.prepare (48000);
    modulation::Clock c { 48000, 480, true, 0, 120 };
    r.noteOn();
    r.advance (m, c, 0);
    r.noteOff();
    r.noteOn();
    r.advance (m, c, 0);
    CHECK (std::abs (r.advance (m, c, 0) - 0.5) < 1e-9);
    // Begun and ended in one block, it's let go.
    r.noteOff();
    r.noteOn();
    r.noteOff();
    r.advance (m, c, 0);
    CHECK_EQ (r.advance (m, c, 0), 0.0);
}

TEST ("adr: falls to nothing without waiting for the note to end")
{
    Modulator m;
    m.kind = ModKind::Adr;
    m.attack = 0.01; m.decay = 0.05;
    Runner r;
    r.prepare (48000);
    r.noteOn();
    Clock c { 48000, 4800, false, 0, 120 };
    CHECK_EQ (r.advance (m, c, 0), 0.0);
}

TEST ("follower: follows a level up and back down")
{
    Modulator m;
    m.kind = ModKind::EnvelopeFollower;
    m.followAttack = 0.001; m.followRelease = 0.01;
    Runner r;
    r.prepare (48000);
    Clock c { 48000, 4800, false, 0, 120 };
    CHECK (r.advance (m, c, 0.8) > 0.79);
    CHECK (r.advance (m, c, 0.0) < 0.01);
}

TEST ("wavetable: a sample becomes a curve")
{
    std::vector<float> s (1000, 0.0f);
    for (int i = 500; i < 1000; ++i) s[static_cast<size_t> (i)] = (i % 2) ? 0.5f : -0.5f;
    const auto t = tableFromSamples (s.data(), 1000, 10);
    CHECK_EQ (t.size(), size_t (10));
    CHECK (std::abs (t[0]) < 1e-6);
    CHECK (std::abs (t[9]) > 0.99f);
    CHECK (std::abs (tableAt (t, 0.95) - t[9]) < 0.6);
}

//==============================================================================
// Printing a modulator onto automation lanes (decision 0148)

#include "Edit.h"

namespace
{
Project printSong (ModKind kind)
{
    Project p;   // 120 BPM: a quarter note is half a second
    const Id t = edit::addTrack (p, TrackKind::Track, "Synth");
    auto* track = p.track (t);
    Device d;
    d.id = p.newId();
    d.plugin.name = "Synth";
    track->devices.push_back (d);
    Clip c;
    c.id = p.newId();
    c.start = PPQ * 4;
    c.length = PPQ * 4;
    Note n;
    n.id = p.newId();
    n.start = 0;
    n.length = PPQ;   // half a second, held from the clip's start
    c.midi.notes.push_back (n);
    track->clips().push_back (c);
    Modulator m;
    m.id = p.newId();
    m.kind = kind;
    m.targets.push_back ({ d.id, 3, 0.5, "Cutoff" });
    track->modulators.push_back (m);
    return p;
}
} // namespace

TEST ("print: a synced LFO played through a span, as the engine would play it")
{
    Modulator m;
    m.kind = ModKind::Lfo;
    m.shape = LfoShape::SawUp;
    m.sync = true;
    m.syncBeats = 4;
    TempoMap tempo;
    const auto pts = played (m, tempo, 0, PPQ * 4, {});
    CHECK (pts.size() > 10);
    CHECK_EQ (pts.front().tick, Tick (0));
    CHECK (std::abs (pts.front().value + 1.0) < 1e-6);                // a saw starts at the bottom
    CHECK (pts.back().tick <= PPQ * 4);
    for (auto& x : pts)                                               // and climbs to the top, in step with the song
        CHECK (std::abs (x.value - (x.tick / double (PPQ * 4) * 2.0 - 1.0)) < 0.02);
}

TEST ("print: an envelope is started by the notes it hears")
{
    Modulator m;
    m.kind = ModKind::Adsr;
    m.attack = 0.01; m.decay = 0.01; m.sustain = 0.5; m.release = 0.05;
    TempoMap tempo;
    // A note from 0.5 s to 1 s, in a span of 2 s (four beats at 120).
    const auto pts = played (m, tempo, 0, PPQ * 4, { { 0.5, true }, { 1.0, false } });
    auto at = [&] (double seconds)
    {
        const Tick t = tempo.tickAt (seconds);
        double v = 0;
        for (auto& x : pts) if (x.tick <= t) v = x.value;
        return v;
    };
    CHECK (at (0.25) < 1e-9);
    CHECK (std::abs (at (0.8) - 0.5) < 1e-6);
    CHECK (at (1.5) < 1e-9);
}

TEST ("print: fewer points where the line is straight, every corner kept")
{
    std::vector<Point> pts;
    for (int i = 0; i <= 100; ++i) pts.push_back ({ Tick (i * 10), i < 50 ? i / 50.0 : 1.0 });
    const auto s = simplified (pts, 0.001);
    CHECK_EQ (s.size(), size_t (3));
    CHECK_EQ (s[1].tick, Tick (500));
}

TEST ("print: the modulation written into a lane over the clip, the modulator switched off")
{
    auto p = printSong (ModKind::Lfo);
    auto& track = p.tracks.back();
    auto& m = track.modulators.front();
    m.shape = LfoShape::Square;
    m.sync = true;
    m.syncBeats = 2;
    const auto& clip = track.clips().front();
    const int lanes = print (p, track.id, m.id, clip.start, clip.end(), { 0.5 });
    CHECK_EQ (lanes, 1);
    auto& t = p.tracks.back();
    CHECK (! t.modulators.front().on);
    CHECK_EQ (t.automation.size(), size_t (1));
    if (t.automation.empty()) return;
    const auto& lane = t.automation.front();
    CHECK (lane.target.kind == AutoTarget::Kind::DeviceParam);
    CHECK_EQ (lane.target.param, 3);
    CHECK (lane.shown);
    CHECK (lane.id != 0);
    // Square at amount 0.5 from 0.5: 1 for the first beat of each two, 0 for the second.
    CHECK (std::abs (edit::valueAt (lane, PPQ * 4 + PPQ / 2, 0) - 1.0) < 1e-6);
    CHECK (std::abs (edit::valueAt (lane, PPQ * 5 + PPQ / 2, 0) - 0.0) < 1e-6);
    CHECK (std::abs (edit::valueAt (lane, PPQ * 6 + PPQ / 2, 0) - 1.0) < 1e-6);
    // Outside the clip, the lane is where the parameter sat.
    CHECK (std::abs (edit::valueAt (lane, PPQ * 2, 0) - 0.5) < 1e-6);
    CHECK (std::abs (edit::valueAt (lane, PPQ * 10, 0) - 0.5) < 1e-6);
}

TEST ("print: on top of automation already there, which stays outside the span")
{
    auto p = printSong (ModKind::Adsr);
    auto& track = p.tracks.back();
    auto& m = track.modulators.front();
    m.attack = 0.001; m.decay = 0.001; m.sustain = 1.0; m.release = 0.001;
    AutomationLane lane;
    lane.id = p.newId();
    lane.target.kind = AutoTarget::Kind::DeviceParam;
    lane.target.device = m.targets.front().device;
    lane.target.param = 3;
    lane.points = { { 0, 0.2 }, { PPQ * 16, 0.2 } };
    track.automation.push_back (lane);
    const auto& clip = track.clips().front();
    CHECK_EQ (print (p, track.id, m.id, clip.start, clip.end(), { 0.9 }), 1);
    const auto& out = p.tracks.back().automation.front();
    CHECK_EQ (p.tracks.back().automation.size(), size_t (1));
    // The note held for the clip's first beat: 0.2 + 1 * 0.5; then back to 0.2.
    CHECK (std::abs (edit::valueAt (out, PPQ * 4 + PPQ / 2, 0) - 0.7) < 1e-3);
    CHECK (std::abs (edit::valueAt (out, PPQ * 6, 0) - 0.2) < 1e-3);
    CHECK (std::abs (edit::valueAt (out, PPQ * 2, 0) - 0.2) < 1e-6);
    CHECK (std::abs (edit::valueAt (out, PPQ * 12, 0) - 0.2) < 1e-6);
}

TEST ("print: a follower can't be, and nothing changes")
{
    auto p = printSong (ModKind::EnvelopeFollower);
    const auto before = p;
    auto& track = p.tracks.back();
    CHECK (! printable (ModKind::EnvelopeFollower));
    CHECK_EQ (print (p, track.id, track.modulators.front().id, PPQ * 4, PPQ * 8, { 0.5 }), 0);
    CHECK (p == before);
}

//==============================================================================
// Drawing a wavetable's shape with the mouse (decision 0149)

TEST ("draw: a line drawn across a stretch of the table sets each point under it, the rest untouched")
{
    std::vector<float> t (100, 0.0f);
    drawLine (t, 0.2, -1.0, 0.4, 1.0);
    CHECK (std::abs (t[20] + 1.0f) < 1e-6f);
    CHECK (std::abs (t[30] - 0.0f) < 0.06f);
    CHECK (std::abs (t[40] - 1.0f) < 1e-6f);
    CHECK_EQ (t[19], 0.0f);
    CHECK_EQ (t[41], 0.0f);
    // Backwards (dragged right to left) is the same line.
    std::vector<float> u (100, 0.0f);
    drawLine (u, 0.4, 1.0, 0.2, -1.0);
    CHECK (t == u);
    // Values past the top and bottom are held to -1..1.
    drawLine (t, 0.9, 3.0, 0.9, 3.0);
    CHECK_EQ (t[90], 1.0f);
}

TEST ("draw: a line past the end goes on from the start (the shape is a cycle)")
{
    std::vector<float> t (10, 0.0f);
    drawLine (t, 0.85, 0.5, 1.15, 0.5);
    CHECK_EQ (t[9], 0.5f);
    CHECK_EQ (t[0], 0.5f);
    CHECK_EQ (t[1], 0.5f);
    CHECK_EQ (t[5], 0.0f);
}

TEST ("draw: smoothing rounds a step, and a smooth shape keeps its place")
{
    std::vector<float> t (64);
    for (size_t i = 0; i < t.size(); ++i) t[i] = i < 32 ? -1.0f : 1.0f;
    const auto s = smoothed (t);
    CHECK_EQ (s.size(), t.size());
    CHECK (s[31] > -1.0f && s[32] < 1.0f);
    CHECK (s[16] < -0.99f && s[48] > 0.99f);
}

TEST ("draw: a table too coarse to draw on is made finer, the same shape")
{
    std::vector<float> t (64);
    for (size_t i = 0; i < t.size(); ++i) t[i] = (float) std::sin (i / 64.0 * 6.283185307179586);
    const auto f = drawable (t);
    CHECK (f.size() >= 256);
    for (int i = 0; i < 16; ++i)
        CHECK (std::abs (tableAt (f, i / 16.0) - tableAt (t, i / 16.0)) < 1e-3);
    const auto same = drawable (f);
    CHECK (same == f);
}

//==============================================================================
// A random shape (decision 0150)

TEST ("random shape: a new shape for each roll, the same for the same roll, using the whole range")
{
    std::set<std::vector<float>> seen;
    int stepped = 0, flowing = 0;
    for (std::uint32_t seed = 1; seed <= 60; ++seed)
    {
        const auto t = randomShape (seed);
        CHECK_EQ (t.size(), size_t (256));
        float peak = 0;
        for (auto v : t) { CHECK (v >= -1.0f && v <= 1.0f); peak = std::max (peak, std::abs (v)); }
        CHECK (peak > 0.999f);
        CHECK (randomShape (seed) == t);
        seen.insert (t);
        std::set<float> levels (t.begin(), t.end());
        if (levels.size() <= 16) ++stepped; else ++flowing;
    }
    CHECK_EQ (seen.size(), size_t (60));
    // Several characters: some in steps, most flowing.
    CHECK (stepped >= 5);
    CHECK (flowing >= 20);
}
