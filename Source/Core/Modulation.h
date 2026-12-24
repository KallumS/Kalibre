/*
    Modulation - the modulators' running state (decision 0012).

    A modulator makes a value that moves - an LFO, an ADSR or ADR envelope
    started by the track's notes, an envelope follower riding a track's
    level, or a wavetable: any one-cycle shape, drawn or read from a sample,
    played like an LFO. Each has targets: device parameters it pushes up and
    down by an amount, on top of where the parameter (or its automation) sits.

    The engine runs one of these per modulator, a few samples at a time, on
    the audio thread: nothing here allocates once prepared. One in time with
    the song is read at a place in it (`valueAt`), the same there each time;
    the rest move on as they're played (`advance`), the same from each start.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace kal::modulation
{

// One cycle of an LFO shape at phase 0-1, from -1 to 1. Sample-and-hold
// takes the value it is given (a fresh random number each cycle).
double lfoShape (LfoShape, double phase, double held = 0.0);

// A value read from a one-cycle table at phase 0-1, interpolated.
double tableAt (const std::vector<float>&, double phase);

// A table read from audio: `frames` samples squeezed (or stretched) to `size`
// points, normalised to -1..1. This is how a sample becomes a modulation curve.
std::vector<float> tableFromSamples (const float* samples, int frames, int size = 512);

// Drawing a wavetable with the mouse (decision 0149). Phases are 0-1 across
// the cycle (past 1 goes on from the start), values -1..1.
// A straight line from (phaseA, valueA) to (phaseB, valueB), each point under it set.
void drawLine (std::vector<float>& table, double phaseA, double valueA, double phaseB, double valueB);
// The shape smoothed a little, around the cycle.
std::vector<float> smoothed (const std::vector<float>&);
// A table fine enough to draw on (256 points or more), the same shape.
std::vector<float> drawable (const std::vector<float>&);

// A shape made by chance (decision 0150): each roll one of several kinds,
// smooth waves, steps, ramps and holds, or ramps with steps, at `size` points
// using the whole range (its highest point at 1 or -1). The same roll is
// always the same shape.
std::vector<float> randomShape (std::uint32_t roll, int size = 256);

struct Clock
{
    double sampleRate = 48000;
    int samples = 512;        // in this block
    bool playing = false;
    double ppq = 0;           // the playhead in quarter notes, at the block's start
    double bpm = 120;
};

// Whether its value is its place in the song's and nothing else's: an LFO or a wavetable, synced.
inline bool inTime (const Modulator& m) { return m.sync && (m.kind == ModKind::Lfo || m.kind == ModKind::Wavetable); }

// The value of one of those at `ppq` (quarter notes). Sample and Hold's by chance, but the same
// each time a cycle's played, so two exports are the same (0228).
double valueAt (const Modulator&, double ppq);

class Runner
{
public:
    void prepare (double sampleRate);
    void reset();

    // Notes that start and end now, in order: heard by the next advance(). A note starting where
    // the last one ends keeps the envelope going (0228).
    void noteOn()  { ++pendingOn; ++held; pendingOff = false; }
    void noteOff() { if (held > 0) --held; if (held == 0) pendingOff = true; }

    // The modulator's value once `clock.samples` have gone by (synced to a song that's playing, its
    // value at `clock.ppq`): 0-1 for envelopes and followers, -1..1 for bipolar LFOs and tables
    // (0-1 when not bipolar). `inputLevel` is what the envelope follower hears (peak, linear).
    double advance (const Modulator&, const Clock&, double inputLevel);

    double value() const { return current; }

private:
    double sampleRate = 48000;
    double phase = 0;   // in cycles since it was reset
    double current = 0;

    // Envelopes
    enum class Stage { Idle, Attack, Decay, Sustain, Release };
    Stage stage = Stage::Idle;
    double env = 0;
    int pendingOn = 0;
    int held = 0;
    bool pendingOff = false;

    // Follower
    double follow = 0;

    double runEnvelope (const Modulator&, double seconds, bool sustainStage);
};

//==============================================================================
// Printing (decision 0148): a modulator played through a stretch of the song
// off the audio thread, as the engine would play it, and written into its
// targets' automation lanes.

struct Point
{
    Tick tick = 0;
    double value = 0;
};

// Whether a kind can be printed: the follower hears sound only as it plays.
inline bool printable (ModKind k) { return k != ModKind::EnvelopeFollower; }

// The modulator's value from `from` to `to`, a point every few milliseconds
// (the engine's own steps are a block, about 10 ms), its envelopes started by
// `notes` (seconds, true for a note-on, in time order).
std::vector<Point> played (const Modulator&, const TempoMap&, Tick from, Tick to,
                           const std::vector<std::pair<double, bool>>& notes, double stepSeconds = 0.004);

// The same line in fewer points: a point is left out where the line through
// its neighbours passes within `tolerance` of it. The first and last stay.
std::vector<Point> simplified (const std::vector<Point>&, double tolerance = 0.002);

// Writes modulator `mod` of track `track` into a lane for each of its
// targets from `from` to `to`, and switches it off so it isn't heard twice.
// Each target's lane keeps its points outside the span; inside, it's the
// lane's own value (or `bases[i]`, where the parameter sat, for a target
// with no lane yet) moved by the modulator. The track's notes start its
// envelopes. Returns the lanes written; 0 (nothing changed) for a follower,
// a modulator with no targets, or an empty span.
int print (Project&, Id track, Id mod, Tick from, Tick to, const std::vector<double>& bases);

// A parameter's value with its modulators applied, clamped to 0-1.
inline double applied (double base, double modulatorValue, double amount)
{
    const double v = base + modulatorValue * amount;
    return v < 0 ? 0 : (v > 1 ? 1 : v);
}

} // namespace kal::modulation
