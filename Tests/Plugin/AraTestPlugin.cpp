// Kalibre ARA Test Plugin: an ARA plug-in for the tests only (decision 0192,
// layer 7), built with them and never installed. It does, in small, what an
// ARA plug-in such as Melodyne does across the line between Kalibre and it:
//
// - reads each audio source's samples from Kalibre (on a thread of its own,
//   as Melodyne analyses), and tells Kalibre when it has;
// - reads Kalibre's tempo, and puts a click on every beat a region covers;
// - keeps an edit of its own (a gain for each audio modification) in Kalibre's
//   song, as an ARA archive, and finds it there again;
// - plays its regions itself: the source's samples where Kalibre placed them,
//   times the modification's gain, plus the clicks.
//
// Its one parameter, Edit, sets every modification's gain (as an edit made in
// its window would); a timer on the message thread applies it. Only a move of
// the knob is applied, never its value as it stands: a document opened again
// keeps the edit it was given back (corrected 14 December 2026, 0199: the
// timer copied an untouched knob over a restored edit whenever it fired, and
// in a helper, whose message loop runs all the time, that was now and then in
// the middle of a test's playing).
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>

#include <ARA_Library/PlugIn/ARAPlug.h>

#include <atomic>
#include <cstdint>
#include <cstring>
#include <map>
#include <mutex>
#include <thread>

using namespace juce;

namespace
{
// The Edit knob's last move, by any copy in this program: its value and a count
// of moves, in one word, so a document applies only moves made in its lifetime.
std::atomic<std::uint64_t> editMoved { 0 };
std::uint64_t moveOf (float value, std::uint32_t count)
{
    std::uint32_t bits;
    std::memcpy (&bits, &value, sizeof (bits));
    return ((std::uint64_t) count << 32) | bits;
}
float valueOf (std::uint64_t move)
{
    const auto bits = (std::uint32_t) (move & 0xffffffffu);
    float value;
    std::memcpy (&value, &bits, sizeof (value));
    return value;
}

class Modification final : public ARAAudioModification
{
public:
    using ARAAudioModification::ARAAudioModification;
    float gain = 0.5f;
};

// What it read of each source: its samples, kept for playing.
struct Samples
{
    std::vector<std::vector<float>> channels;
    bool read = false;
};

class Controller;

class Renderer final : public ARAPlaybackRenderer
{
public:
    Renderer (ARA::PlugIn::DocumentController* dc, Controller& c) : ARAPlaybackRenderer (dc), owner (c) {}

    void prepareToPlay (double r, int, int channels, AudioProcessor::ProcessingPrecision, AlwaysNonRealtime) override
    {
        rate = r;
        outChannels = channels;
    }

    bool processBlock (AudioBuffer<float>& buffer, AudioProcessor::Realtime, const AudioPlayHead::PositionInfo& position) noexcept override;

    using ARAPlaybackRenderer::processBlock;

private:
    Controller& owner;
    double rate = 44100.0;
    int outChannels = 2;
};

class Controller final : public ARADocumentControllerSpecialisation, private Timer
{
public:
    using ARADocumentControllerSpecialisation::ARADocumentControllerSpecialisation;
    ~Controller() override { stopTimer(); }
    std::uint64_t applied = editMoved.load();   // moves before it was made aren't its own

    // Read by the renderer while the document isn't being edited.
    std::map<const ARAAudioSource*, Samples> samples;
    std::map<const ARAMusicalContext*, std::vector<double>> beats;   // seconds of every beat
    ReadWriteLock lock;

protected:
    void willBeginEditing (ARADocument*) override { lock.enterWrite(); }

    void didEndEditing (ARADocument* document) override
    {
        // The tempo, read from Kalibre as the edit ends (a callback within Kalibre's call).
        beats.clear();
        for (auto* context : document->getMusicalContexts())
        {
            ARA::PlugIn::HostContentReader<ARA::kARAContentTypeTempoEntries> tempos (context);
            std::vector<double> at;
            const auto n = tempos.getEventCount();
            for (ARA::ARAInt32 i = 0; i + 1 < n; ++i)
            {
                const auto* a = tempos.getDataPtrForEvent (i);
                const auto* b = tempos.getDataPtrForEvent (i + 1);
                for (double q = std::ceil (a->quarterPosition); q < b->quarterPosition; q += 1.0)
                    at.push_back (a->timePosition + (q - a->quarterPosition) / (b->quarterPosition - a->quarterPosition) * (b->timePosition - a->timePosition));
            }
            beats[context] = std::move (at);
        }
        lock.exitWrite();
        if (! isTimerRunning()) startTimer (20);
    }

    ARAAudioModification* doCreateAudioModification (ARAAudioSource* source, ARA::ARAAudioModificationHostRef hostRef,
                                                     const ARAAudioModification* toClone) noexcept override
    {
        auto* m = new Modification (source, hostRef, toClone);
        if (auto* from = dynamic_cast<const Modification*> (toClone)) m->gain = from->gain;
        return m;
    }

    ARAPlaybackRenderer* doCreatePlaybackRenderer() noexcept override { return new Renderer (getDocumentController(), *this); }

    // Analysis: on a thread of its own, as Melodyne's; waited for here, so it's
    // done when Kalibre's call returns. Kalibre is told the source's content changed.
    void didEnableAudioSourceSamplesAccess (ARAAudioSource* source, bool enable) override
    {
        if (! enable) return;
        Samples got;
        std::thread reader ([&]
        {
            ARA::PlugIn::HostAudioReader host (source);
            const auto count = (int) source->getSampleCount();
            got.channels.assign ((size_t) source->getChannelCount(), std::vector<float> ((size_t) count));
            std::vector<void*> pointers;
            for (auto& c : got.channels) pointers.push_back (c.data());
            got.read = count > 0 && host.readAudioSamples (0, count, pointers.data());
        });
        reader.join();
        {
            const ScopedWriteLock hold (lock);
            samples[source] = std::move (got);
        }
        source->notifyContentChanged (ARAContentUpdateScopes::notesAreAffected(), true);   // what it found in them
        // Later, as an analysis finishing would (heard by Kalibre outside any call of its own).
        MessageManager::callAsync ([doc = getDocumentController(), ref = source->getHostRef()]
        {
            if (auto* controller = doc->getHostModelUpdateController())
                controller->notifyAudioSourceAnalysisProgress (ref, ARA::kARAAnalysisProgressCompleted, 1.0f);
        });
    }

    void willDestroyAudioSource (ARAAudioSource* source) override
    {
        const ScopedWriteLock hold (lock);
        samples.erase (source);
    }

    bool doRestoreObjectsFromStream (ARAInputStream& in, const ARARestoreObjectsFilter* filter) noexcept override
    {
        const auto count = in.readInt64();
        for (int64 i = 0; i < count && ! in.failed(); ++i)
        {
            const String id = in.readString();
            const float gain = in.readFloat();
            if (auto* m = filter->getAudioModificationToRestoreStateWithID<Modification> (id.getCharPointer()))
                m->gain = gain;
        }
        return ! in.failed();
    }

    bool doStoreObjectsToStream (ARAOutputStream& out, const ARAStoreObjectsFilter* filter) noexcept override
    {
        const auto& mods = filter->getAudioModificationsToStore<Modification>();
        if (! out.writeInt64 ((int64) mods.size())) return false;
        for (auto* m : mods)
            if (! out.writeString (m->getPersistentID()) || ! out.writeFloat (m->gain)) return false;
        return true;
    }

private:
    void timerCallback() override
    {
        const auto move = editMoved.load();
        if (move == applied) return;
        applied = move;
        const float asked = valueOf (move);
        auto* document = getDocumentController()->getDocument<ARADocument>();
        {
            const ScopedWriteLock hold (lock);
            for (auto* source : document->getAudioSources())
                for (auto* m : source->getAudioModifications<Modification>())
                    m->gain = asked;
        }
        for (auto* source : document->getAudioSources())
            for (auto* m : source->getAudioModifications<Modification>())
                m->notifyContentChanged (ARAContentUpdateScopes::samplesAreAffected(), true);
    }
};

bool Renderer::processBlock (AudioBuffer<float>& buffer, AudioProcessor::Realtime, const AudioPlayHead::PositionInfo& position) noexcept
{
    buffer.clear();
    const ScopedTryReadLock hold (owner.lock);
    if (! hold.isLocked() || ! position.getIsPlaying()) return true;
    const auto start = position.getTimeInSamples().orFallback (0);
    const auto n = buffer.getNumSamples();
    const auto block = Range<int64>::withStartAndLength (start, n);
    for (auto* region : getPlaybackRegions())
    {
        const auto placed = region->getSampleRange (rate, ARAPlaybackRegion::IncludeHeadAndTail::no);
        const auto range = block.getIntersectionWith (placed);
        if (range.isEmpty()) continue;
        auto* source = region->getAudioModification()->getAudioSource();
        const auto found = owner.samples.find (source);
        if (found == owner.samples.end() || ! found->second.read) continue;
        const auto& from = found->second.channels;
        const float gain = region->getAudioModification<Modification>()->gain;
        const auto offset = region->getStartInAudioModificationSamples() - placed.getStart();
        for (int c = 0; c < buffer.getNumChannels(); ++c)
        {
            const auto& channel = from[(size_t) jmin (c, (int) from.size() - 1)];
            auto* out = buffer.getWritePointer (c);
            for (auto s = range.getStart(); s < range.getEnd(); ++s)
            {
                const auto at = s + offset;
                if (at >= 0 && at < (int64) channel.size()) out[s - start] += gain * channel[(size_t) at];
            }
        }
        // A click on every beat the region covers.
        if (auto* sequence = region->getRegionSequence())
            if (auto beat = owner.beats.find (sequence->getMusicalContext()); beat != owner.beats.end())
                for (double t : beat->second)
                {
                    const auto s = (int64) std::llround (t * rate);
                    if (range.contains (s))
                        for (int c = 0; c < buffer.getNumChannels(); ++c) buffer.getWritePointer (c)[s - start] += 0.25f;
                }
    }
    return true;
}

class Processor final : public AudioProcessor, private AudioProcessorARAExtension
{
public:
    Processor()
        : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                           .withOutput ("Output", AudioChannelSet::stereo(), true))
    {
        addParameter (edit = new AudioParameterFloat (ParameterID { "edit", 1 }, "Edit", 0.0f, 1.0f, 0.5f));
    }

    const String getName() const override { return "Kalibre ARA Test Plugin"; }
    AudioProcessorARAExtension* getARAClientExtensions() override { return this; }
    void prepareToPlay (double r, int block) override
    {
        prepareToPlayForARA (r, block, getMainBusNumOutputChannels(), getProcessingPrecision());
    }
    void releaseResources() override { releaseResourcesForARA(); }
    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        return l.getMainOutputChannelSet() == AudioChannelSet::stereo() || l.getMainOutputChannelSet() == AudioChannelSet::mono();
    }
    void processBlock (AudioBuffer<float>& buffer, MidiBuffer&) override
    {
        // A move of the knob since the last block: told to every document.
        if (const float now = edit->get(); now != lastPlayed)
        {
            lastPlayed = now;
            const auto was = editMoved.load();
            editMoved = moveOf (now, (std::uint32_t) (was >> 32) + 1);
        }
        if (! processBlockForARA (buffer, isRealtime(), getPlayHead())) buffer.clear();
    }
    using AudioProcessor::processBlock;

    double getTailLengthSeconds() const override { return 0.0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    AudioProcessorEditor* createEditor() override { return nullptr; }
    bool hasEditor() const override { return false; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const String&) override {}
    void getStateInformation (MemoryBlock& d) override { MemoryOutputStream (d, false).writeFloat (edit->get()); }
    void setStateInformation (const void* data, int size) override
    {
        if (size >= 4) edit->setValueNotifyingHost (edit->convertTo0to1 (MemoryInputStream (data, (size_t) size, false).readFloat()));
    }

private:
    AudioParameterFloat* edit = nullptr;
    float lastPlayed = 0.5f;   // the knob's first value
};
} // namespace

const ARA::ARAFactory* JUCE_CALLTYPE createARAFactory()
{
    return ARADocumentControllerSpecialisation::createARAFactory<Controller>();
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
