/*
    TimedPlugin - a plug-in in the graph, with a stopwatch round it (decision 0038).

    The graph holds this, not the plug-in itself, so each plug-in's time in
    the audio thread can be added up per track: the mixer's CPU readings.
    Everything else passes straight through: its buses (copied from the
    plug-in, sidechain included, so channel numbers are the same), latency,
    tail, MIDI, bypass, the play head, offline rendering and extensions
    (ARA, VST3). Engine::instance() hands out the plug-in inside, so editors,
    parameters and state never see the wrapper.

    It's one of Kalibre's own processors around Kalibre's own device (0199
    layer 7, piece 5c, step 4, part 4): the graph holds it in a device of its
    own, and plays it on Kalibre's own buffers, which it hands straight on.
*/

#pragma once

#include "Locks.h"
#include "Clock.h"
#include "Maths.h"
#include "AudioBuffer.h"
#include "CrashContext.h"
#include "LoudnessMatch.h"
#include "MidiBuffer.h"
#include "DeviceInstance.h"
#include "PluginApart.h"
#include "Resting.h"
#include "ParallelGraph.h"
#include "Swap.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <string>

namespace kal
{

// Where the MIDI going into a plug-in, and coming out of it, is caught while
// a track is armed for MIDI (decision 0064): a track's Source is one. Called
// on the audio thread, once with the plug-in's input and once with its output.
struct MidiTap
{
    virtual ~MidiTap() = default;
    virtual void caught (const kf::midi::Buffer&, bool fromOutput) = 0;   // Kalibre's own (0199, layer 3)
};

class TimedPlugin : public kf::audio::Processor
{
public:
    // Kalibre's own device (0199 layer 7, piece 5c, step 4), played straight.
    explicit TimedPlugin (std::unique_ptr<DeviceInstance> d)
        : device (std::move (d)), made (layoutOf (*device))
    {
        crashName = device->getName().toStdString();
        setLatencySamples (device->getLatencySamples());
        apart = dynamic_cast<PluginApart*> (&device->get());
        makeMidiRoom (8192);
    }

    DeviceInstance& deviceInstance() { return *device; }
    const DeviceInstance& deviceInstance() const { return *device; }

    bool isApart() const noexcept { return apart != nullptr; }
    std::atomic<bool> stayWithBlock { false };   // never played ahead of it (0204): ARA's

    // Audio-thread time spent in the plug-in, in high-resolution ticks.
    std::atomic<std::int64_t> busyTicks { 0 };

    // Blocks in which it put out what isn't a number (infinite, or NaN, as a filter blown up
    // does): silenced here, since a single one would stay in every filter, fader and meter
    // after it for good (0220). Counted for the app, which resets it and says so; `anyBroken`
    // is all of them together, so it needn't look at each.
    // So are blocks with numbers far too big to be sound (0239): SINE Player's first can be
    // whatever its memory held, 183,586 to 10 to the 33rd. The limit is 60 dB over full scale:
    // well past what gains one after another come to, and under any of those.
    static constexpr float mostThatIsSound = 1000.0f;
    std::atomic<int> brokenBlocks { 0 };
    std::atomic<bool> brokeByLoudness { false };   // the last of them: numbers, but too big
    static inline std::atomic<std::uint32_t> anyBroken { 0 };

    // The track's tap, on the device whose MIDI is recorded when armed for MIDI (decision 0064).
    std::atomic<MidiTap*> tap { nullptr };

    // Match Loudness (decision 0056): what comes out kept as loud as what went in.
    std::atomic<bool> matchLoudness { false };
    LoudnessMatch match;

    // Its parameters' automation for this block (decision 0089), drawn by the track's
    // Source, which plays before it: each value at every sample, and where a lane's
    // point falls. The block is played in pieces, cut at every point and every 16
    // samples along a ramp, wherever a value changes there, each piece with the values
    // at its start: plug-ins take a parameter's value once a call, so this is how a
    // change lands on its sample.
    struct AutoCurve { kf::audio::Parameter* param = nullptr; std::vector<float> values; };   // the device's own parameter
    std::array<AutoCurve, 16> curves;
    std::vector<std::uint8_t> breaks;
    int curveCount = 0;
    const void* curveOwner = nullptr;
    std::uint32_t curveSerial = 0;
    std::atomic<int> curveSamples { 0 };
    int curveCapacity() const { return (int) breaks.size(); }
    static constexpr int rampPiece = 16;

    // Kept in step when the plug-in's latency changes (the engine is told), message thread.
    // How late the sound reaching it is after the song position its track's
    // automation is drawn for: the plug-ins before it (0096). Set by the engine.
    std::atomic<int> automationDelay { 0 };

    void latencyChanged()
    {
        setLatencySamples (device->getLatencySamples());
        makeBypassDelay();
        readTail();
    }

    // Left out of blocks while it has nothing to play (0202). Its tail as it says it now:
    // read when it's made ready, and by the engine now and then (a reverb's follows its
    // Decay). Message thread.
    void readTail() { resting.setTail (device->getTailLengthSeconds(), device->tailNeverEnds(), getLatencySamples(), device->getSampleRate()); }
    bool isResting() const noexcept { return restingNow.load (std::memory_order_relaxed); }

    //==========================================================================
    kf::String getName() const override { return device->getName(); }
    Description describe() const override { return device->get().describe(); }
    // The layout is the plug-in's, fixed when it was wrapped (sidechain included, so the
    // channel numbers are the same).
    Layout layout() const override { return made; }
    bool supportsBuses (const std::vector<int>& ins, const std::vector<int>& outs) const override
    {
        const auto l = device->getBusesLayout();
        return ins == l.inputs && outs == l.outputs;
    }

    void prepareToPlay (double rate, int block) override
    {
        device->setRateAndBufferSizeDetails (rate, block);
        device->prepareToPlay (rate, block);
        setLatencySamples (device->getLatencySamples());
        makeBypassDelay();
        readTail();
        if (auto* p = device->asPlugin()) resting.setKind (p->describePlugin().isInstrument, rate);
        startResting = true;
        match.prepare (rate, block);
        const int chans = kf::largest (1, totalChannels (true), totalChannels (false));
        pieceView.setSize (chans, 1);   // its list of channels made now, not while playing
        const int most = kf::largest (block, 8192);
        for (auto& c : curves) c.values.assign ((size_t) most, 0.0f);
        breaks.assign ((size_t) most, 0);
        curveSamples = 0;
        midiRoomMade = 0;
        makeMidiRoom (8192);
        changeSamples.assign ((size_t) PluginApart::maxChangesPerCall, 0);
        changeParams.assign ((size_t) PluginApart::maxChangesPerCall, 0);
        changeValues.assign ((size_t) PluginApart::maxChangesPerCall, 0.0f);
    }
    void releaseResources() override { device->releaseResources(); }
    // Everything it holds from what it last played let go: an export starts clean (0097).
    void reset() override
    {
        device->reset();
        startResting = true;
        if (auto* ring = bypassRing.load()) ring->clear();
        bypassAt = 0;
    }

    // The block on Kalibre's own buffers. Its MIDI may grow as far as the room the graph
    // made for it (midiRoomHere).
    void processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi) override { playOwn (audio, midi, false); }

    // Bypassed, the plug-in is out of the signal flow (the audio engine's document):
    // it isn't called, its own bypass isn't trusted, and what comes in goes out
    // unchanged, MIDI too; only held back as long as the plug-in would hold it,
    // so delay compensation still lines everything up.
    bool processBlockBypassed (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi) override { playOwn (audio, midi, true); return true; }

    void playOwn (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi, bool bypassed)
    {
        if (bypassed) { startResting = true; playBypassed (audio, midi); return; }
        const auto start = kf::time::ticks();
        const auto lent = kf::apart::lentMicros;   // a plug-in apart lends its wait to others (0192): not its time
        const bool matching = matchLoudness.load (std::memory_order_relaxed);
        const int n = audio.getNumSamples();
        if (matching) match.keepInput (audio, n);
        auto* t = tap.load (std::memory_order_relaxed);
        if (t != nullptr) t->caught (midi, false);
        auto* pieces = midiPieces.take();
        device->setPlayHead (getPlayHead());   // the graph's, lent on (as JUCE's TimedPlugin passed it)
        const bool automated = pieces != nullptr && curveSamples.exchange (0) == n && curveCount > 0 && n <= curveCapacity();
        const bool canRest = device->get().mayRest() && ! device->isNonRealtime();
        if (canRest && restsNow (audio, midi, n, automated)) { resting.handOn (audio, totalChannels (false), n); midi.clear(); }
        else
        {
            const kf::ScopedLock lock (device->getCallbackLock());
            if (device->isSuspended()) { audio.clear(); midi.clear(); }
            else
            {
                // Named for the crash report while it runs (decision 0073); put back after,
                // as a plug-in apart can run others while it waits (0192).
                const char* outer = crashcontext::audioPlugin;
                crashcontext::audioPlugin = crashName.c_str();
                if (automated) playInPieces (audio, midi, *pieces);
                else playInner (audio, midi, pieces);
                crashcontext::audioPlugin = outer;
                silenceIfBroken (audio, n);
                if (canRest) resting.gave (audio, totalChannels (false), midi, n, device->get().saysItSleeps());
            }
        }
        if (t != nullptr) t->caught (midi, true);
        if (matching || match.appliedDb.load() != 0.0f) match.apply (audio, n, matching);
        busyTicks.fetch_add (kf::time::ticks() - start
                             - kf::time::secondsToTicks ((double) (kf::apart::lentMicros - lent) * 1.0e-6),
                             std::memory_order_relaxed);
    }

    void setNonRealtime (bool offline) noexcept override { Processor::setNonRealtime (offline); device->setNonRealtime (offline); }
    void setPerNote (bool on) noexcept override { Processor::setPerNote (on); device->setPerNote (on); }

    double getTailLengthSeconds() const override { return device->getTailLengthSeconds(); }
    bool acceptsMidi() const override { return device->acceptsMidi(); }
    bool producesMidi() const override { return device->producesMidi(); }
    bool isMidiEffect() const override { return device->isMidiEffect(); }

    int getNumPrograms() const override { return device->getNumPrograms(); }
    int getCurrentProgram() const override { return device->getCurrentProgram(); }
    void setCurrentProgram (int i) override { device->setCurrentProgram (i); }
    kf::String getProgramName (int i) const override { return device->getProgramName (i); }
    std::vector<std::uint8_t> getState() const override { return device->getStateInformation(); }
    void setState (const std::uint8_t* d, std::size_t n) override { device->setStateInformation (d, (int) n); }

private:
    void silenceIfBroken (kf::audio::Buffer<float>& audio, int n)
    {
        bool fine = true;
        for (int ch = 0; ch < audio.getNumChannels(); ++ch) fine = fine && kf::audio::vec::allWithin (audio.getReadPointer (ch), n, mostThatIsSound);
        if (fine) return;
        bool numbers = true;
        for (int ch = 0; ch < audio.getNumChannels(); ++ch) numbers = numbers && kf::audio::vec::allFinite (audio.getReadPointer (ch), n);
        audio.clear();
        brokeByLoudness.store (numbers, std::memory_order_relaxed);
        brokenBlocks.fetch_add (1, std::memory_order_relaxed);
        anyBroken.fetch_add (1, std::memory_order_release);
        // An export doesn't wait for the app: put right here, and it goes on.
        if (device->isNonRealtime()) device->reset();
    }

    Resting resting;                                                  // the audio thread's
    std::atomic<bool> startResting { true }, restingNow { false };    // to be listened to afresh; resting (for the app and tests)
    std::uint32_t wokenSeen = 0;
    bool restsNow (const kf::audio::Buffer<float>& audio, const kf::midi::Buffer& midi, int n, bool automated)
    {
        if (startResting.exchange (false, std::memory_order_relaxed)) resting.start();
        const auto woken = device->get().timesWoken();
        bool stirred = woken != wokenSeen || device->getActiveEditor() != nullptr;
        wokenSeen = woken;
        // Automation that stands still asks for nothing.
        for (int k = 0; automated && ! stirred && k < curveCount; ++k)
        {
            auto& c = curves[(size_t) k];
            if (c.param == nullptr) continue;
            const float now = c.param->getValue();
            // Only where a piece starts: the rest hold whatever an earlier block left there.
            for (int i = 0; i < n && ! stirred; i = cutAfter (i, n)) stirred = std::abs (c.values[(size_t) i] - now) > sameValue;
        }
        const bool rests = resting.rests (audio, totalChannels (true), midi, n, stirred, getPlayHead());
        restingNow.store (rests, std::memory_order_relaxed);
        return rests;
    }

    // The block's MIDI in pieces and joined again, made as big as the graph says this
    // plug-in may be handed (stage 2, layer 5), on the message thread, and taken by
    // the audio thread at its next block: never grown there.
    struct MidiPieces { kf::midi::Buffer piece, joined; int room = 0; };
    Swap<MidiPieces> midiPieces;
    int midiRoomMade = 0;   // message thread
public:
    // Message thread: room for `bytes` of MIDI in a block, if it hasn't that much.
    void makeMidiRoom (int bytes)
    {
        if (bytes <= midiRoomMade) return;
        auto m = std::make_unique<MidiPieces>();
        m->piece.ensureSize ((size_t) bytes);
        m->joined.ensureSize ((size_t) bytes);
        m->room = bytes;
        midiRoomMade = bytes;
        midiPieces.post (std::move (m));
    }
private:
    PluginApart* apart = nullptr;   // a plug-in in its helper (0192): its pieces go in one call
    kf::audio::Buffer<float> pieceView;   // a piece of a block
    std::vector<int> changeSamples, changeParams;
    std::vector<float> changeValues;

    // The plug-in itself, called on Kalibre's buffers.
    void playInner (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi, MidiPieces*)
    {
        device->processBlock (audio, midi);
    }

    static constexpr float sameValue = 1.0e-7f;
    // Where the lanes were next read after `from`: sixteen samples on, or at a point before that.
    int cutAfter (int from, int n) const
    {
        const int to = kf::smallest (n, from + rampPiece);
        for (int i = from + 1; i < to; ++i) if (breaks[(size_t) i] != 0) return i;
        return to;
    }
    // Where the plug-in is next to be called afresh: the first place a value isn't the one it was
    // last given (`given`). Lanes standing still, or all of them for now, cut nothing: called every
    // sixteen samples whatever its lanes did, a plug-in cost several times what it does.
    std::array<float, 16> given {};
    int pieceEnd (int from, int n) const
    {
        for (int to = cutAfter (from, n); ; to = cutAfter (to, n))
        {
            if (to >= n) return n;
            for (int k = 0; k < curveCount; ++k)
                if (curves[(size_t) k].param != nullptr && std::abs (curves[(size_t) k].values[(size_t) to] - given[(size_t) k]) > sameValue) return to;
        }
    }

    // The block in pieces, each with its parameters' values at its start (0089).
    // A plug-in apart is called once, with where each piece starts and what changes
    // there: its helper cuts the block in the same places (layer 5: a call per piece
    // was a round trip per 16 samples).
    void playInPieces (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi, MidiPieces& pieces)
    {
        const int n = audio.getNumSamples();
        if (apart != nullptr && playApartInOneCall (audio, midi, pieces)) return;
        auto& pieceMidi = pieces.piece;
        auto& joinedMidi = pieces.joined;
        const int room = pieces.room;
        // Within the room made (layer 5): what doesn't fit is left out, not made room for here.
        auto fits = [room] (const kf::midi::Buffer& b, int size) { return (int) b.bytes().size() + 6 + size <= room; };
        joinedMidi.clear();
        auto* const* channels = audio.getArrayOfWritePointers();
        int from = 0;
        while (from < n)
        {
            for (int k = 0; k < curveCount; ++k)
            {
                auto& c = curves[(size_t) k];
                const float v = c.values[(size_t) from];
                if (c.param == nullptr) continue;
                // What it has is asked at the block's start alone: after that, it's what it was last
                // given (not what it was nearly given, or a slow fade would never arrive).
                if (from == 0) given[(size_t) k] = c.param->getValue();
                if (std::abs (given[(size_t) k] - v) > sameValue) { c.param->setValue (v); given[(size_t) k] = v; }
            }
            const int to = pieceEnd (from, n);
            if (from == 0 && to == n) { playInner (audio, midi, &pieces); return; }   // nothing changes in it
            pieceMidi.clear();
            for (const auto m : midi)
                if (m.samplePosition >= from && m.samplePosition < to && fits (pieceMidi, m.numBytes)) pieceMidi.addEvent (m.data, m.numBytes, m.samplePosition - from);
            pieceView.setDataToReferTo (channels, audio.getNumChannels(), from, to - from);
            playInner (pieceView, pieceMidi, &pieces);
            for (const auto m : pieceMidi) if (fits (joinedMidi, m.numBytes)) joinedMidi.addEvent (m.data, m.numBytes, m.samplePosition + from);
            from = to;
        }
        // Copied back, not swapped: the graph's buffer keeps the room it was made with.
        midi.clear();
        for (const auto m : joinedMidi) if (midiFits (midi, m.numBytes)) midi.addEvent (m.data, m.numBytes, m.samplePosition);
    }

    bool playApartInOneCall (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi, MidiPieces& pieces)
    {
        const int n = audio.getNumSamples();
        const int room = (int) changeSamples.size();
        auto& last = given;
        for (int k = 0; k < curveCount; ++k) last[(size_t) k] = curves[(size_t) k].param ? curves[(size_t) k].param->getValue() : 0.0f;
        int count = 0;
        int from = 0;
        while (from < n)
        {
            if (from > 0)   // a cut where a piece starts, changes or not, as the pieces are
            {
                if (count >= room) return false;
                changeSamples[(size_t) count] = from; changeParams[(size_t) count] = -1; changeValues[(size_t) count] = 0.0f; ++count;
            }
            for (int k = 0; k < curveCount; ++k)
            {
                auto& c = curves[(size_t) k];
                const float v = c.values[(size_t) from];
                if (c.param == nullptr || std::abs (last[(size_t) k] - v) <= sameValue) continue;
                if (count >= room) return false;
                last[(size_t) k] = v;
                changeSamples[(size_t) count] = from; changeParams[(size_t) count] = c.param->getParameterIndex(); changeValues[(size_t) count] = v; ++count;
            }
            from = pieceEnd (from, n);
        }
        apart->processBlockWithChanges (audio, midi, changeSamples.data(), changeParams.data(), changeValues.data(), count);
        return true;
    }

    // Bypassed: what comes in goes out, held back by its latency (see processBlockBypassed).
    void playBypassed (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
    {
        if (auto* t = tap.load (std::memory_order_relaxed)) t->caught (midi, false);   // bypassed: what it would have played
        const int n = audio.getNumSamples();
        const int passing = kf::smallest (busChannels (true, 0), busChannels (false, 0), audio.getNumChannels());
        for (int ch = passing; ch < audio.getNumChannels(); ++ch) audio.clear (ch, 0, n);
        auto* ring = bypassRing.load (std::memory_order_acquire);
        const int delay = getLatencySamples();
        if (delay <= 0 || ring == nullptr || passing == 0) return;
        const int size = ring->getNumSamples();
        const int d = kf::smallest (delay, size - 1);
        for (int ch = 0; ch < kf::smallest (passing, ring->getNumChannels()); ++ch)
        {
            auto* x = audio.getWritePointer (ch);
            auto* r = ring->getWritePointer (ch);
            int w = bypassAt;
            for (int i = 0; i < n; ++i)
            {
                r[w] = x[i];
                x[i] = r[(w - d + size) % size];
                if (++w == size) w = 0;
            }
        }
        bypassAt = (bypassAt + n) % size;
    }

    // The delay a bypassed plug-in keeps (its latency): made on the message thread,
    // swapped in whole; the one before is kept until the next is made.
    std::unique_ptr<kf::audio::Buffer<float>> bypassOwned, bypassRetired;
    std::atomic<kf::audio::Buffer<float>*> bypassRing { nullptr };
    int bypassAt = 0;
    void makeBypassDelay()
    {
        const int want = getLatencySamples() + 1;
        const int chans = kf::largest (1, busChannels (true, 0));
        if (want <= 1 || (bypassOwned && bypassOwned->getNumSamples() >= want && bypassOwned->getNumChannels() >= chans)) return;
        auto next = std::make_unique<kf::audio::Buffer<float>>();
        next->setSize (chans, kf::nextPowerOfTwo (want));
        next->clear();
        bypassRing.store (next.get(), std::memory_order_release);
        bypassRetired = std::move (bypassOwned);
        bypassOwned = std::move (next);
    }


    std::unique_ptr<DeviceInstance> device;
    const Layout made;
    std::string crashName;

    int totalChannels (bool input) const
    {
        int n = 0;
        for (int c : input ? inputBuses() : outputBuses()) n += c;
        return n;
    }

    // The device's sets as they are now, as its own layout: each set's channels when on
    // (its last when off), whether it's on (JUCE's BusesProperties from its buses).
    static Layout layoutOf (const DeviceInstance& d)
    {
        Layout l;
        l.inputs = l.outputs = 0;
        for (int dir = 0; dir < 2; ++dir)
        {
            const bool input = dir == 0;
            for (int i = 0; i < d.getBusCount (input); ++i)
            {
                const auto* b = d.getBus (input, i);
                if (b == nullptr) continue;
                const int channels = b->isEnabled() ? b->getNumberOfChannels() : b->getLastEnabledChannels();
                if (i == 0)
                {
                    (input ? l.inputs : l.outputs) = channels;
                    (input ? l.inputName : l.outputName) = b->getName();
                    (input ? l.inputOnAtFirst : l.outputOnAtFirst) = b->isEnabled();
                }
                else (input ? l.moreInputs : l.moreOutputs).push_back ({ b->getName(), channels, b->isEnabled() });
            }
        }
        return l;
    }
};

} // namespace kal
