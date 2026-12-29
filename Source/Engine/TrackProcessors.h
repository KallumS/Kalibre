/*
    TrackProcessors - the engine's own nodes in the audio graph.

    Every track is a chain of nodes (docs/ARCHITECTURE.md):

        input ──► Source ──► MIDI effects ──► instruments ─┐
                    └──────── audio from clips ────────────┴─► audio effects ─► Fader ─► folder / master
                                                                                 └─► Sends ─► returns

    The Source plays the track's clips (MIDI and audio on one track,
    decision 0003), passes on what comes in live when the track is armed or
    chosen, records, applies automation and modulators to the track's
    plug-ins, and keeps the last minute of input for Capture Audio. The Fader
    does volume, pan, mute and solo, polarity and mono, and meters.

    The audio thread never allocates or locks here: new data arrives through
    Swap.
*/

#pragma once

#include "AudioBuffer.h"
#include "Locks.h"
#include "PanLaw.h"
#include "AudioWriting.h"
#include "Capture.h"
#include "Loudness.h"
#include "Modulation.h"
#include "Playback.h"
#include "Swap.h"
#include "FxTracks.h"
#include "SongClock.h"
#include "TimedPlugin.h"
#include "Gain.h"

#include <array>
#include "Warp.h"


namespace kal
{

//==============================================================================
struct Shared
{
    Clock clock;                                  // audio thread
    // The time for whoever's playing on this thread: the block's, or a track's own when it's
    // played ahead of it (0204).
    const Clock& now() const noexcept { return Clock::here != nullptr ? *Clock::here : clock; }
    std::atomic<bool> anySolo { false };
    capture::Ring<16384> midiCapture;             // every MIDI message from a keyboard
    std::atomic<double> songTicks { -1 };         // for Capture: where the playhead is, -1 stopped
};

//==============================================================================
// Eight channels, for up to 7.1 (decision 0040); a stereo mix uses the first two.
// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class Fader : public kf::audio::Processor
{
public:
    Layout layout() const override { return { 8, 8 }; }

    std::atomic<float> volumeDb { 0 }, pan { 0 };
    std::atomic<float> automatedVolume { std::numeric_limits<float>::quiet_NaN() };
    // How late the sound reaching it is after the song position the track's lanes
    // are drawn for: its plug-ins' delay (0096). Set by the engine.
    std::atomic<int> automationDelay { 0 };
    // Volume automation for this block, a level in dB for every sample (the
    // audio engine's document: curves followed sample by sample). Written by
    // the track's Source, which plays before the fader, and used once.
    std::vector<float> volumeCurve;
    std::atomic<int> volumeCurveSamples { 0 };
    std::vector<float> panCurve;               // the same for the pan lane, -1..1
    std::atomic<int> panCurveSamples { 0 };
    std::vector<std::uint8_t> muteCurve;       // and the mute lane, 1 muted (decision 0089)
    std::atomic<int> muteCurveSamples { 0 };
    std::atomic<float> automatedPan { std::numeric_limits<float>::quiet_NaN() };
    std::atomic<bool> audible { true }, phaseInvert { false }, mono { false };
    std::atomic<int> automatedMute { -1 };          // -1: not automated; 0 or 1 from a mute lane
    // Surround (decision 0040): the mix's format; a bus (folder, master) passes every
    // channel on, a track is placed among the speakers by its pan and front-back.
    std::atomic<int> format { 0 };
    std::atomic<bool> bus { false };
    std::atomic<float> frontBack { 1.0f };
    float currentGain() const { return lastGain.load(); }
    // The next block starts at the level set, not faded to it (a render's start).
    std::atomic<bool> snap { false };

    // The analysers' tap (decision 0044): the last 8192 samples out, for the window to read.
    static constexpr int tapSize = 8192;
    std::atomic<bool> tap { false };
    std::atomic<int> tapWrite { 0 };
    // Copies the newest `n` samples (n <= tapSize) into l and r.
    void recent (float* l, float* r, int n) const
    {
        const int end = tapWrite.load();
        for (int i = 0; i < n; ++i)
        {
            const int k = (end - n + i + tapSize * 2) % tapSize;
            l[i] = tapL[(size_t) k].load (std::memory_order_relaxed);
            r[i] = tapR[(size_t) k].load (std::memory_order_relaxed);
        }
    }
    std::atomic<float> peakL { 0 }, peakR { 0 };   // since the window last read them
    std::atomic<float> rmsL { 0 }, rmsR { 0 };     // average level over the last 300 ms (decision 0038)
    std::atomic<float> level { 0 };                 // for envelope followers

    float takePeak (int channel) { return (channel == 0 ? peakL : peakR).exchange (0.0f); }

    // Loudness (decision 0033): measured on the master.
    std::atomic<bool> measureLoudness { false }, resetLoudness { false };
    loudness::Meter loudnessMeter;
    double meteredAt = 0;   // the rate it was last made ready for
    // Fed by what's played; by an export only while there's no reading of the song's own to
    // lose, and gone once the song plays on (UAT 23 December).
    void measure (kf::audio::Buffer<float>& b, int channels, int n)
    {
        const bool exporting = isNonRealtime();
        if (exporting && exportStarts)
        {
            exportStarts = false;
            if (metersExport || loudnessMeter.integrated() <= loudness::silence) { metersExport = true; loudnessMeter.reset(); }
        }
        if (exporting && ! metersExport) return;
        const bool again = resetLoudness.exchange (false);
        if (again || (! exporting && metersExport)) loudnessMeter.reset();
        if (! exporting) metersExport = false;
        if (channels <= 2) loudnessMeter.process (b.getReadPointer (0), b.getReadPointer (1), n);
        else loudnessMeter.process (b.getArrayOfReadPointers(), loudnessWeights.data(), channels, n);   // a surround mix's every speaker (0228)
    }
    bool metersExport = false, exportStarts = true;   // whoever plays the fader's

    kf::String getName() const override { return "Fader"; }
    void prepareToPlay (double rate, int block) override
    {
        sampleRate = rate;
        averagedOver = 0;
        volumeCurveSamples = 0;
        fresh = true;
        volumeCurve.assign ((size_t) std::max (block, 8192), 0.0f);
        panCurve.assign ((size_t) std::max (block, 8192), 0.0f);
        panCurveSamples = 0;
        muteCurve.assign ((size_t) std::max (block, 8192), 0);
        muteCurveSamples = 0;
        smoothedGain.reset (rate, 0.02);
        for (auto* set : { &speaker, &speakerL, &speakerR }) for (auto& sp : *set) sp.reset (rate, 0.02);
        exportStarts = true;
        // Kept when it's made ready again at the same rate, as adding a track does (UAT 23 December).
        if (rate != meteredAt) { meteredAt = rate; loudnessMeter.prepare (rate); }
    }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;

private:
    // Worked out again only when what they're made from changes (0203): the level's gain, the
    // pan's two, and how much of the average a block this long is.
    float gainOf (float db) { if (! (db == gainDbWas)) { gainDbWas = db; gainWas = kf::audio::decibelsToGain (db, -100.0f); } return gainWas; }
    float gainDbWas = std::numeric_limits<float>::quiet_NaN(), gainWas = 0;
    float panWas = std::numeric_limits<float>::quiet_NaN();
    std::pair<float, float> pansWere {};
    int averagedOver = 0;
    double averageShare = 0;
    kf::audio::Smoothed<float> smoothedGain { 1.0f }, smoothedL { 1.0f }, smoothedR { 1.0f };
    double meanL = 0, meanR = 0;   // mean squares, smoothed
    double sampleRate = 0;
    // In a surround mix: where the sound goes when it's the same on both sides (a point), and
    // where its left and its right do when it isn't (0228).
    std::array<kf::audio::Smoothed<float>, 8> speaker, speakerL, speakerR;
    void place (SurroundFormat, float pan, bool atOnce);
    void placeSides (kf::audio::Buffer<float>&, int channels, int n);
    int sidesWanted = 0;                                     // 1: its two sides are apart
    float sidesNow = 0;                                      // on the way there
    int sameFor = 0, quietFor = std::numeric_limits<int>::max() / 2;   // samples
    int placedFormat = -1;
    float placedPan = 0, placedFront = 0;
    std::array<double, 8> loudnessWeights {};
    std::atomic<float> lastGain { 1.0f };
    bool fresh = true;   // the first block after preparing starts at the level set, not a fade to it

    // Last, as they're big (64 KB): what's used every block stays together in memory (0203).
public:   // KalibreRender draws a sound of its own in them
    std::array<std::atomic<float>, tapSize> tapL {}, tapR {};
};

//==============================================================================
// An FX track's two nodes (decision 0172), on the master bus:
//
//   master's sound ─► FxGate ─(0,1)─► the track's effects ─► Fader ─► FxBlend (0,1: wet) ─► next / master
//                       ├─(0,1)───────────────────────────────────► FxBlend (2,3: dry)
//                       └─(2: how much of the effect)──────────────► FxBlend (4)
//
// The gate passes the sound on and says, sample by sample, how much of the
// effect is heard there (its clips and their fades); the blend crossfades
// the dry sound into the wet by it. Delay compensation lines all three up
// at the blend, so an effect's latency never smears the crossfade.
// Kalibre's own processors (stage 6, 0199 layer 3), held by its DeviceInstance.
class FxGate : public kf::audio::Processor
{
public:
    explicit FxGate (Shared& s) : shared (s) {}
    Layout layout() const override { return { 2, 3 }; }
    Swap<std::vector<fxtracks::Span>> spans;     // the track's clips, in seconds
    std::atomic<bool> on { true };               // the track not muted
    // How late the sound reaching it is after the song position (the tracks' effects
    // before the master, 0096): the clips are read for the sound passing.
    std::atomic<int> automationDelay { 0 };

    kf::String getName() const override { return "FX Track's Gate"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        m.clear();
        if (b.getNumChannels() < 3) return;
        const auto* now = spans.take();
        const auto& clock = shared.clock;
        const double late = automationDelay.load() / std::max (1.0, clock.rate);
        const bool active = on.load() && now != nullptr && ! now->empty();
        auto* amount = b.getWritePointer (2);
        for (int i = 0; i < b.getNumSamples(); ++i)
            amount[i] = active ? (float) fxtracks::amountAt (*now, clock.secondsAt (i) - late) : 0.0f;
    }

private:
    Shared& shared;
};

class FxBlend : public kf::audio::Processor
{
public:
    Layout layout() const override { return { 5, 2 }; }
    kf::String getName() const override { return "FX Track's Blend"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        m.clear();
        if (b.getNumChannels() < 5) return;
        const float* amount = b.getReadPointer (4);
        for (int ch = 0; ch < 2; ++ch)
        {
            auto* wet = b.getWritePointer (ch);
            const float* dry = b.getReadPointer (ch + 2);
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                // Where there's no effect the dry sound passes exactly as it came (TestNeutral).
                const double g = amount[i];
                wet[i] = g <= 0.0 ? dry[i] : g >= 1.0 ? wet[i] : (float) ((double) dry[i] * (1.0 - g) + (double) wet[i] * g);
            }
        }
    }
};

//==============================================================================
// Stands in for a switched-off plug-in (decision 0086): the sound delayed as
// long as the plug-in delayed it, and saying so, so delay compensation still
// lines everything up.
class HeldDelay : public kf::audio::Processor
{
public:
    explicit HeldDelay (int samples) : length (std::max (0, samples))
    {
        setLatencySamples (length);
    }
    const int length;
    kf::String getName() const override { return "Switched-off Plug-in's Delay"; }
    void prepareToPlay (double, int) override { ring.setSize (2, length + 1); ring.clear(); at = 0; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        m.clear();
        const int size = ring.getNumSamples();
        if (size < 2) return;
        int w = at;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < std::min (2, b.getNumChannels()); ++ch)
            {
                ring.setSample (ch, w, b.getSample (ch, i));
                b.setSample (ch, i, ring.getSample (ch, (w + 1) % size));
            }
            w = (w + 1) % size;
        }
        at = w;
    }

private:
    kf::audio::Buffer<float> ring;
    int at = 0;
};

//==============================================================================
class SendGain : public kf::audio::Processor
{
public:
    std::atomic<float> gainDb { -6 };
    std::atomic<float> automatedDb { std::numeric_limits<float>::quiet_NaN() };   // from a send lane
    std::atomic<int> automationDelay { 0 };    // as the fader's (0096)
    std::atomic<bool> on { true };
    std::atomic<Fader*> follow { nullptr };   // in a surround mix, a post-fader send follows this fader's level
    std::atomic<bool> snap { false };          // the next block starts at the level set
    std::vector<float> curve;                  // its lane, dB at every sample of the block (0089)
    std::atomic<int> curveSamples { 0 };

    kf::String getName() const override { return "Send"; }
    void prepareToPlay (double, int block) override
    {
        last = std::numeric_limits<float>::quiet_NaN();
        curve.assign ((size_t) std::max (block, 8192), 0.0f);
        curveSamples = 0;
    }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        m.clear();
        const float autoDb = automatedDb.load();
        const float db = std::isnan (autoDb) ? gainDb.load() : autoDb;
        if (snap.exchange (false)) last = std::numeric_limits<float>::quiet_NaN();
        const float followed = follow.load() != nullptr ? std::abs (follow.load()->currentGain()) : 1.0f;
        const int n = b.getNumSamples();
        if (curveSamples.exchange (0) == n && ! std::isnan (autoDb) && n <= (int) curve.size())
        {
            // Its lane, sample by sample (0089).
            for (int i = 0; i < n; ++i)
            {
                const float gi = on ? kf::audio::decibelsToGain (curve[(size_t) i], -100.0f) * followed : 0.0f;
                for (int ch = 0; ch < b.getNumChannels(); ++ch) b.getWritePointer (ch)[i] *= gi;
            }
            last = on ? kf::audio::decibelsToGain (curve[(size_t) n - 1], -100.0f) * followed : 0.0f;
            return;
        }
        float g = on ? kf::audio::decibelsToGain (db, -100.0f) : 0.0f;
        g *= followed;
        if (std::isnan (last)) last = g;   // the first block starts where it is: no fade in from elsewhere
        if (last == g) { if (g != 1.0f) b.applyGain (g); }
        else b.applyGainRamp (0, b.getNumSamples(), last, g);
        last = g;
    }

private:
    float last = std::numeric_limits<float>::quiet_NaN();
};

//==============================================================================
// One audio region's samples added (at 64 bits) to l and r, which hold the
// timeline's samples first .. first + length. Each sample of the timeline
// belongs to one region at most: the one whose edges, each rounded to its
// nearest sample, hold it, so two halves of a split meet on one sample.
void mixRegion (const playback::AudioRegion&, const kf::audio::Buffer<float>&, double rate,
                long long first, int length, double* l, double* r);

// Where the song was, block by block, so a lane can be read for sound that arrives later than it
// was played (0096): one for each that reads lanes, as a track's plug-ins may be played ahead of
// its fader and sends (0204). Used by whoever plays them, one thread at a time.
class LanePlace
{
public:
    void prepare (int block);
    // The block's: spans noted, then (for lanes drawn sample by sample) its ticks.
    void begin (const Clock& c, int n);
    void draw (const TempoMap&, int n);
    bool fits (int n) const { return n <= (int) blockTicks.size(); }
    // The song's ticks at each sample of the block for sound arriving `delay` samples after it
    // was played here: the block's own when there's no delay.
    const std::vector<double>& ticksFor (const TempoMap&, int delay, int n);
    // Whether those go on without a break: no loop's wrap or jump among them.
    bool goesOn (int delay) const { return delay > 0 && lateFor == delay ? lateGoesOn : blockGoesOn; }
    // The same at the block's first sample.
    Tick tickAt (const TempoMap& t, int delay) const { return t.tickAt (delay > 0 ? secondsAt (played - delay) : clock.start); }
    void end (int n) { played += n; }

private:
    // From sample `from` (counted since the start) the song is at `seconds`, moving on in real
    // time. A new span only where the song jumped or looped; kept in a fixed ring.
    struct Span { std::int64_t from = 0; double seconds = 0; };
    double secondsAt (std::int64_t sample) const;
    Clock clock;
    std::vector<double> blockTicks;   // the song's ticks at each sample of the block (0089)
    std::vector<double> lateTicks;    // a lane's ticks for sound arriving late
    int lateFor = -1;                 // the delay lateTicks was made for, this block
    bool blockGoesOn = false, lateGoesOn = false;
    int spanOf (std::int64_t sample) const;
    int spanCount = 0, spanNewest = -1;
    std::int64_t played = 0;
    std::array<Span, 64> spans {};
};

// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class TrackSource : public kf::audio::Processor, public MidiTap
{
public:
    TrackSource (Shared&, Id track);
    ~TrackSource() override;

    struct ParamLane
    {
        AutomationLane lane;
        kf::audio::Parameter* param = nullptr;   // the device's own (0199 layer 7, piece 5c)
        TimedPlugin* host = nullptr;   // the plug-in's wrapper, which cuts its blocks where the lane says (0089)
        mutable size_t hint = 0;       // where it was last read: the audio thread's own (layer 4)
        mutable int curve = -1;        // which of its host's curves it drew this block
    };

    // A send's level lane, and the send it moves.
    struct SendLane
    {
        AutomationLane lane;
        SendGain* send = nullptr;
        mutable size_t hint = 0;
    };

    struct ModulatorRun
    {
        Modulator mod;
        std::vector<kf::audio::Parameter*> params;   // one per target, the device's own
        std::vector<TimedPlugin*> hosts;                      // each target's plug-in's wrapper: it is cut where they change
        std::vector<float> bases;                             // where each sat before modulation
        std::atomic<float>* followLevel = nullptr;            // the followed track's level
        bool changed = false;                                 // new, or its settings are: it goes there, not jumps
    };

    struct Data
    {
        playback::CompiledTrack compiled;
        std::vector<std::shared_ptr<const CachedAudio>> regionAudio;
        std::vector<ParamLane> params;
        std::vector<ModulatorRun> modulators;
        bool hasEnvelopes = false;    // one of those starts on a note
        TempoMap tempo;
        bool audible = true;          // false when muted: notes still stop cleanly
        bool monitor = false;         // pass the live input on
        bool armed = false;
        bool armedMidi = false;       // armed for MIDI (decision 0064)
        bool readAutomation = true;
        // Frozen: where its clips end, in seconds; past it its render's only the tail, which is heard
        // when an export records the tail, as its plug-ins' would be (0221). -1: not frozen.
        double frozenEnds = -1;
        bool summing = false;         // a Summing track: silent while it records the master (decision 0052)
        Fader* fader = nullptr;
        // Which this is: another's list of notes is looked through afresh for where it's playing (0221).
        const std::uint64_t made = ++everMade;
        static inline std::atomic<std::uint64_t> everMade { 0 };
    };

    // The lanes of what comes after its plug-ins: its fader and its sends. Apart from the rest,
    // as they're always played with the block, its plug-ins maybe ahead of it (0204).
    struct Mix
    {
        bool hasVolume = false, hasPan = false, hasMute = false;
        AutomationLane volume, pan, mute;
        // Where each was last read (stage 2, layer 4): read on from there, block after
        // block, not searched for again each sample. Only the audio thread touches them.
        mutable size_t volumeHint = 0, panHint = 0, muteHint = 0;
        std::vector<SendLane> sends;   // send levels, automated
        TempoMap tempo;
        bool readAutomation = true;
        Fader* fader = nullptr;
    };

    Swap<Data> data;
    Swap<Mix> mix;
    // Its fader's and sends' lanes for the block at `c`: played by itself, or with its plug-ins
    // ahead by who plays those, before the fader (0204).
    void playMix (const Clock& c, int n);
    // The next block starts afresh, as after a jump: what it played last isn't where it is (0204).
    std::atomic<bool> startOver { false };
    // One of its modulators follows a sound: that's heard only as it plays, so it can't be ahead.
    std::atomic<bool> follows { false };
    std::atomic<bool> steps { false };   // it has modulators: each block of theirs starts where the song says
    bool keepsInput() const { return keeping.load() || writing.load(); }
    // The MIDI room this track's source needs in a block, in bytes, from the busiest
    // stretch of its song (stage 2, layer 5): set with its data, read by the graph.
    std::atomic<int> midiRoom { 0 };
    std::atomic<int> midiDropped { 0 };   // messages left out for want of room (tests, the window)

    // Recording (message thread starts and stops; audio thread writes).
    // Its writing thread runs only once it records (thousands of tracks, 0175): none idle.
    bool writerRunning() const { return writer != nullptr; }   // the writer's thread lives as long as it
    // False if the file couldn't be made: nothing is recorded.
    bool startRecording (const kf::File&, double rate);
    bool startRecording (std::unique_ptr<kf::audio::Writer>, const kf::File&);
    kf::File stopRecording();
    // What went wrong with the take being recorded, or the last one (0220).
    struct RecordingTrouble { bool disk = false; double lostSeconds = 0; };
    RecordingTrouble recordingTrouble() const;
    bool isRecording() const { return writer != nullptr; }
    double recordStartSeconds() const { return recordStart; }
    // How much of the file's start came before where recording began: what was on its way in then.
    double recordLeadSeconds() const { return recordLead; }
    // Whether anything was written: a take can start before zero (decision 0133).
    bool recordBegan() const { return recordBegun.load(); }
    // What reaches this source arrives this late after the song position it
    // belongs to: a Summing track's recorder hears the master after the
    // graph's delay compensation (decision 0052); any other track, a player
    // playing along with what comes out of the interface (0228).
    std::atomic<double> recordLatencySeconds { 0 };

    // The last minute of the live input, for Capture Audio.
    void keepInput (bool);
    kf::audio::Buffer<float> recentInput (double seconds) const;

    // MIDI played in while recording: (song ticks, message) pairs, read by the window.
    struct Played { double ticks; std::uint8_t bytes[3]; };
    kf::AbstractFifo playedFifo { 8192 };
    // `played`, their list, is with the big ones at the end.

    // Armed for MIDI (decision 0064): what the track's instrument is played
    // (or, if it sends MIDI of its own, what it sends), caught on the device
    // the engine taps, with its place in the song in seconds; read by the window.
    struct Tapped { double seconds; std::uint8_t bytes[3]; bool fromOutput; };
    kf::AbstractFifo tappedFifo { 16384 };
    // The window empties both lists as the take goes on (0248); what came while one was full, counted.
    std::atomic<int> midiLost { 0 };
    std::atomic<bool> recordOutput { false };
    void caught (const kf::midi::Buffer&, bool fromOutput) override;

    // Last-touched: a parameter of this track's plug-ins being written by a hand.
    Id trackId;

    kf::String getName() const override { return "Source"; }
    Layout layout() const override { return { 2, 2 }; }
    void prepareToPlay (double, int) override;
    void reset() override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }

private:
    Shared& shared;
    size_t nextMidi = 0;
    double lastEnd = -1;
    std::uint64_t playingFrom = 0;    // the Data `nextMidi` is a place in
    void letGoOfGone (const Data&, int at, kf::midi::Buffer&);
    // Note chance, velocity and timing (decision 0061): rolled as each note
    // comes up; a note played late waits here, in a list that never grows.
    playback::Dice dice;
    struct Waiting { double seconds; std::uint8_t bytes[3]; };
    int waitingCount = 0;
    void emit (const Data&, const std::uint8_t* bytes, int size, int at, kf::midi::Buffer&);
    double rate = 48000;   // set in prepareToPlay
    kf::audio::Buffer<float> live;
    std::vector<double> mixL, mixR;   // the clips mixed at 64 bits, a block long
    LanePlace place, mixPlace;        // its plug-ins' lanes', and its fader's and sends'
    std::uint32_t drawn = 0;
    void drawAutomation (const Data&, const kf::midi::Buffer&, int samples);

    std::unique_ptr<kf::audio::ThreadedWriter> writer;
    std::atomic<bool> inWriter { false };   // the audio thread is using it now
    void letGoOfWriter();                   // ...and once this returns it won't again
    double writerRate = 48000;
    RecordingTrouble lastTrouble;
    double recordStart = 0, recordLead = 0;
    std::atomic<bool> recordBegun { false };
    kf::File recordFile;
    std::atomic<bool> writing { false };

    kf::audio::Buffer<float> history;
    std::atomic<int> historyWrite { 0 };
    std::atomic<bool> keeping { false };

    void playSegment (const Data&, double from, double to, int offset, int length,
                      kf::audio::Buffer<float>&, kf::midi::Buffer&);
    void stopAll (kf::midi::Buffer&, int at);
    void applyAutomation (const Data&);
    // Its modulators for this block (0228).
    void startModulatorsAfresh();
    void modulate (const Data&, const kf::midi::Buffer&, int n);
    bool claim (TimedPlugin&, const Data&, const kf::midi::Buffer&, int n);
    std::vector<float> modValues;                      // one's value where each piece of the block starts
    std::vector<std::uint8_t> modCuts;                 // where one starts besides every sixteen samples
    std::uint64_t modulatedFrom = 0;                   // the data the last block's were
    bool modulatorsFresh = true;                       // nothing's been played since it was made ready

    // The big ones last (0203): what every block uses stays together above, a line or two of
    // the processor's memory; spread over half a megabyte a track, hundreds of tracks waited
    // on the Mac's memory at every block.
    std::array<modulation::Runner, 32> runners;
    std::array<Id, 32> runnerIds {};
    std::array<Waiting, 256> waiting {};
    std::array<bool, 16> pedalDown {};                 // the sustain pedal, as last sent: let up when playing stops (0220)
    std::array<std::uint16_t, 16 * 128> sounding {};   // notes we started and haven't ended
    std::array<std::uint16_t, 16 * 128> skipped {};    // note-ons not played this time, whose note-offs are dropped too
public:
    std::array<Played, 8192> played {};
    std::array<Tapped, 16384> tapped {};
};

//==============================================================================
class Metronome : public kf::audio::Processor
{
public:
    explicit Metronome (Shared& s) : shared (s) {}
    Layout layout() const override { return { 0, 2 }; }

    struct Settings { MetronomeSettings m; TempoMap tempo; bool countingIn = false; };
    Swap<Settings> settings;

    kf::String getName() const override { return "Metronome"; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;

    // Clicks are forced before this many seconds (a count-in).
    std::atomic<double> countInUntil { -1.0e9 };

private:
    Shared& shared;
    double phase = 0;
    int clickLeft = 0;
    bool accent = false;
};

} // namespace kal
