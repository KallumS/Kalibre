/*
    TimedPlugin - a plug-in in the graph, with a stopwatch round it (decision 0038).

    The graph holds this, not the plug-in itself, so each plug-in's time in
    the audio thread can be added up per track: the mixer's CPU readings.
    Everything else passes straight through: its buses (copied from the
    plug-in, sidechain included, so channel numbers are the same), latency,
    tail, MIDI, bypass, the play head, offline rendering and extensions
    (ARA, VST3). Engine::instance() hands out the plug-in inside, so editors,
    parameters and state never see the wrapper.

    A block is played on Kalibre's own buffers (stage 6, 0199, layer 3):
    Kalibre's graph hands them straight to playOwn, and a plug-in of Kalibre's
    own hosting (an OwnProcessor) is played on them with no JUCE buffer
    between; one through JUCE's hosting, or apart, gets JUCE's views of the
    same samples and a JUCE copy of the same MIDI bytes. JUCE's graph
    (KALIBRE_JUCE_GRAPH=on) comes in through processBlock, its buffers seen
    as Kalibre's the same way.
*/

#pragma once

#include "Maths.h"
#include "AudioBuffer.h"
#include "CrashContext.h"
#include "LoudnessMatch.h"
#include "MidiBuffer.h"
#include "OwnProcessor.h"
#include "PluginApart.h"
#include "ParallelGraph.h"
#include "Swap.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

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

class TimedPlugin : public juce::AudioPluginInstance
{
public:
    explicit TimedPlugin (std::unique_ptr<juce::AudioPluginInstance> p)
        : AudioPluginInstance (busesOf (*p)), inner (std::move (p))
    {
        crashName = inner->getName().toStdString();
        setLatencySamples (inner->getLatencySamples());
        apart = dynamic_cast<PluginApart*> (inner.get());
        own = dynamic_cast<OwnProcessor*> (inner.get());
        makeMidiRoom (8192);
    }

    juce::AudioPluginInstance& plugin() { return *inner; }

    // Audio-thread time spent in the plug-in, in high-resolution ticks.
    std::atomic<juce::int64> busyTicks { 0 };

    // The track's tap, on the device whose MIDI is recorded when armed for MIDI (decision 0064).
    std::atomic<MidiTap*> tap { nullptr };

    // Match Loudness (decision 0056): what comes out kept as loud as what went in.
    std::atomic<bool> matchLoudness { false };
    LoudnessMatch match;

    // Its parameters' automation for this block (decision 0089), drawn by the track's
    // Source, which plays before it: each value at every sample, and where a lane's
    // point falls. The block is played in pieces, cut at every point and every 16
    // samples along a ramp, each piece with the values at its start: plug-ins take
    // a parameter's value once a call, so this is how a change lands on its sample.
    struct AutoCurve { juce::AudioProcessorParameter* param = nullptr; std::vector<float> values; };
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
        setLatencySamples (inner->getLatencySamples());
        makeBypassDelay();
    }

    //==========================================================================
    const juce::String getName() const override { return inner->getName(); }
    void fillInPluginDescription (juce::PluginDescription& d) const override { inner->fillInPluginDescription (d); }
    juce::AudioPluginExtensions::ARAClient* getARAClient() override { return inner->getARAClient(); }
    const juce::AudioPluginExtensions::ARAClient* getARAClient() const override { return inner->getARAClient(); }
    juce::AudioPluginExtensions::AudioUnitClient* getAudioUnitClient() override { return inner->getAudioUnitClient(); }
    const juce::AudioPluginExtensions::AudioUnitClient* getAudioUnitClient() const override { return inner->getAudioUnitClient(); }
    juce::AudioPluginExtensions::VSTClient* getVSTClient() override { return inner->getVSTClient(); }
    const juce::AudioPluginExtensions::VSTClient* getVSTClient() const override { return inner->getVSTClient(); }
    juce::AudioPluginExtensions::VST3Client* getVST3Client() override { return inner->getVST3Client(); }
    const juce::AudioPluginExtensions::VST3Client* getVST3Client() const override { return inner->getVST3Client(); }

    void prepareToPlay (double rate, int block) override
    {
        inner->setRateAndBufferSizeDetails (rate, block);
        inner->prepareToPlay (rate, block);
        setLatencySamples (inner->getLatencySamples());
        makeBypassDelay();
        match.prepare (rate, block);
        const int chans = kf::largest (1, getTotalNumInputChannels(), getTotalNumOutputChannels());
        juceView.setSize (chans, 1);    // their lists of channels made now, not while playing
        pieceView.setSize (chans, 1);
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
    void releaseResources() override { inner->releaseResources(); }
    // Everything it holds from what it last played let go: an export starts clean (0097).
    void reset() override
    {
        inner->reset();
        if (auto* ring = bypassRing.load()) ring->clear();
        bypassAt = 0;
    }

    // JUCE's graph (KALIBRE_JUCE_GRAPH=on): its buffers seen as Kalibre's, the very
    // same samples (not copied) and MIDI bytes, then played as Kalibre's graph plays it.
    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override { playJuce (audio, midi, false); }

    // Bypassed, the plug-in is out of the signal flow (the audio engine's document):
    // it isn't called, its own bypass isn't trusted, and what comes in goes out
    // unchanged, MIDI too; only held back as long as the plug-in would hold it,
    // so delay compensation still lines everything up.
    void processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override { playJuce (audio, midi, true); }

    // Kalibre's own graph (0199, layer 3): the block on Kalibre's own buffers. Its
    // MIDI may grow as far as the room the graph made for it (midiRoomHere).
    void playOwn (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi, bool bypassed)
    {
        if (bypassed) { playBypassed (audio, midi); return; }
        const auto start = juce::Time::getHighResolutionTicks();
        const auto lent = kf::apart::lentMicros;   // a plug-in apart lends its wait to others (0192): not its time
        const bool matching = matchLoudness.load (std::memory_order_relaxed);
        const int n = audio.getNumSamples();
        if (matching) match.keepInput (audio, n);
        auto* t = tap.load (std::memory_order_relaxed);
        if (t != nullptr) t->caught (midi, false);
        auto* pieces = midiPieces.take();
        {
            const juce::ScopedLock lock (inner->getCallbackLock());
            if (inner->isSuspended()) { audio.clear(); midi.clear(); }
            else
            {
                // Named for the crash report while it runs (decision 0073); put back after,
                // as a plug-in apart can run others while it waits (0192).
                const char* outer = crashcontext::audioPlugin;
                crashcontext::audioPlugin = crashName.c_str();
                if (pieces != nullptr && curveSamples.exchange (0) == n && curveCount > 0 && n <= curveCapacity()) playInPieces (audio, midi, *pieces);
                else playInner (audio, midi, pieces);
                crashcontext::audioPlugin = outer;
            }
        }
        if (t != nullptr) t->caught (midi, true);
        if (matching || match.appliedDb.load() != 0.0f) match.apply (audio, n, matching);
        busyTicks.fetch_add (juce::Time::getHighResolutionTicks() - start
                             - juce::Time::secondsToHighResolutionTicks ((double) (kf::apart::lentMicros - lent) * 1.0e-6),
                             std::memory_order_relaxed);
    }

    juce::AudioProcessorParameter* getBypassParameter() const override { return nullptr; }
    void setPlayHead (juce::AudioPlayHead* h) override { AudioPluginInstance::setPlayHead (h); inner->setPlayHead (h); }
    void setNonRealtime (bool offline) noexcept override { AudioPluginInstance::setNonRealtime (offline); inner->setNonRealtime (offline); }

    double getTailLengthSeconds() const override { return inner->getTailLengthSeconds(); }
    bool acceptsMidi() const override { return inner->acceptsMidi(); }
    bool producesMidi() const override { return inner->producesMidi(); }
    bool isMidiEffect() const override { return inner->isMidiEffect(); }
    bool supportsDoublePrecisionProcessing() const override { return false; }

    // The graph never shows editors; the window asks the plug-in itself.
    juce::AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }

    int getNumPrograms() override { return inner->getNumPrograms(); }
    int getCurrentProgram() override { return inner->getCurrentProgram(); }
    void setCurrentProgram (int i) override { inner->setCurrentProgram (i); }
    const juce::String getProgramName (int i) override { return inner->getProgramName (i); }
    void changeProgramName (int i, const juce::String& n) override { inner->changeProgramName (i, n); }
    void getStateInformation (juce::MemoryBlock& m) override { inner->getStateInformation (m); }
    void setStateInformation (const void* d, int n) override { inner->setStateInformation (d, n); }

    // The layout is the plug-in's, fixed when it was wrapped.
    bool isBusesLayoutSupported (const BusesLayout& l) const override { return l == inner->getBusesLayout(); }

private:
    // The block's MIDI in pieces and joined again, made as big as the graph says this
    // plug-in may be handed (stage 2, layer 5), on the message thread, and taken by
    // the audio thread at its next block: never grown there. With them, JUCE's copy
    // of the MIDI for a plug-in through JUCE's hosting, and Kalibre's of JUCE's
    // graph's MIDI (0199, layer 3).
    struct MidiPieces { kf::midi::Buffer piece, joined, outer; juce::MidiBuffer forJuce; int room = 0; };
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
        m->outer.ensureSize ((size_t) bytes);
        m->forJuce.ensureSize ((size_t) bytes);
        m->room = bytes;
        midiRoomMade = bytes;
        midiPieces.post (std::move (m));
    }
private:
    PluginApart* apart = nullptr;   // a plug-in in its helper (0192): its pieces go in one call
    OwnProcessor* own = nullptr;    // a plug-in of Kalibre's own hosting: played on Kalibre's buffers (0199)
    kf::audio::Buffer<float> juceView, pieceView;   // JUCE's graph's block, and a piece of a block, seen as Kalibre's
    std::vector<int> changeSamples, changeParams;
    std::vector<float> changeValues;

    void playJuce (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, bool bypassed)
    {
        auto* pieces = midiPieces.take();   // the same one playOwn takes this block
        if (pieces == nullptr) return;      // never: room is made when it's wrapped
        // JUCE's samples, not copied; read without unmarking them cleared (as OwnProcessor).
        const bool wasClear = audio.hasBeenCleared();
        juceView.setDataToReferTo (const_cast<float* const*> (audio.getArrayOfReadPointers()), audio.getNumChannels(), audio.getNumSamples());
        if (wasClear) juceView.clear();
        pieces->outer.setBytes (midi.data.begin(), (std::size_t) midi.data.size());
        playOwn (juceView, pieces->outer, bypassed);
        if (! juceView.hasBeenCleared()) audio.setNotClear();
        else if (! wasClear) audio.clear();
        midi.data.clearQuick();
        midi.data.addArray (pieces->outer.bytes().data(), (int) pieces->outer.bytes().size());
    }

    // The plug-in itself, called: one of Kalibre's own hosting on Kalibre's buffers; one
    // through JUCE's, on JUCE's views of the same samples and a JUCE copy of the bytes.
    void playInner (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi, MidiPieces* pieces)
    {
        if (own != nullptr) { own->playOwn (audio, midi, false); return; }
        juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), audio.getNumChannels(), audio.getNumSamples());
        if (pieces == nullptr) { juce::MidiBuffer none; inner->processBlock (view, none); midi.clear(); return; }   // never: room is made when it's wrapped
        auto& m = pieces->forJuce;
        m.data.clearQuick();
        m.data.addArray (midi.bytes().data(), (int) midi.bytes().size());
        inner->processBlock (view, m);
        midi.setBytes (m.data.begin(), (std::size_t) m.data.size());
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
                if (c.param && std::abs (c.param->getValue() - v) > 1.0e-7f) c.param->setValue (v);
            }
            int to = kf::smallest (n, from + rampPiece);
            for (int i = from + 1; i < to; ++i) if (breaks[(size_t) i] != 0) { to = i; break; }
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
        std::array<float, 16> last {};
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
                if (c.param == nullptr || std::abs (last[(size_t) k] - v) <= 1.0e-7f) continue;
                if (count >= room) return false;
                last[(size_t) k] = v;
                changeSamples[(size_t) count] = from; changeParams[(size_t) count] = c.param->getParameterIndex(); changeValues[(size_t) count] = v; ++count;
            }
            int to = kf::smallest (n, from + rampPiece);
            for (int i = from + 1; i < to; ++i) if (breaks[(size_t) i] != 0) { to = i; break; }
            from = to;
        }
        // The helper takes JUCE's buffers still (PluginApart): views of the same samples and bytes.
        juce::AudioBuffer<float> view (audio.getArrayOfWritePointers(), audio.getNumChannels(), n);
        auto& m = pieces.forJuce;
        m.data.clearQuick();
        m.data.addArray (midi.bytes().data(), (int) midi.bytes().size());
        apart->processBlockWithChanges (view, m, changeSamples.data(), changeParams.data(), changeValues.data(), count);
        midi.setBytes (m.data.begin(), (std::size_t) m.data.size());
        return true;
    }

    // Bypassed: what comes in goes out, held back by its latency (see processBlockBypassed).
    void playBypassed (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
    {
        if (auto* t = tap.load (std::memory_order_relaxed)) t->caught (midi, false);   // bypassed: what it would have played
        const int n = audio.getNumSamples();
        const int passing = kf::smallest (getMainBusNumInputChannels(), getMainBusNumOutputChannels(), audio.getNumChannels());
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
        const int chans = kf::largest (1, getMainBusNumInputChannels());
        if (want <= 1 || (bypassOwned && bypassOwned->getNumSamples() >= want && bypassOwned->getNumChannels() >= chans)) return;
        auto next = std::make_unique<kf::audio::Buffer<float>>();
        next->setSize (chans, kf::nextPowerOfTwo (want));
        next->clear();
        bypassRing.store (next.get(), std::memory_order_release);
        bypassRetired = std::move (bypassOwned);
        bypassOwned = std::move (next);
    }


    std::unique_ptr<juce::AudioPluginInstance> inner;
    std::string crashName;

    static BusesProperties busesOf (const juce::AudioProcessor& p)
    {
        BusesProperties b;
        for (int i = 0; i < p.getBusCount (true); ++i)
            if (auto* bus = p.getBus (true, i)) b.addBus (true, bus->getName(), bus->getLastEnabledLayout(), bus->isEnabled());
        for (int i = 0; i < p.getBusCount (false); ++i)
            if (auto* bus = p.getBus (false, i)) b.addBus (false, bus->getName(), bus->getLastEnabledLayout(), bus->isEnabled());
        return b;
    }
};

} // namespace kal
