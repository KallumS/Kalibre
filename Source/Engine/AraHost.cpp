#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "AraHost.h"
#include "AudioFiles.h"
#include "Base64.h"
#include "Messages.h"
#include "PluginApart.h"
#include "OwnProcessor.h"

namespace kal
{
using namespace juce;

//==============================================================================
// The layout, worked out from the song in Kalibre (and sent as it is to a helper).
AraLayout araLayoutOf (const Project& project, const Track& track, const kf::File& folder)
{
    AraLayout l;
    const auto& tempo = project.tempo;
    // A ramp is given as an entry every beat; held tempos at their points.
    const auto& points = tempo.tempos();
    for (size_t i = 0; i < points.size(); ++i)
    {
        const Tick end = i + 1 < points.size() ? points[i + 1].tick : points[i].tick + PPQ;
        const Tick step = points[i].rampToNext ? PPQ : std::max<Tick> (1, end - points[i].tick);
        for (Tick t = points[i].tick; t < end; t += step)
            l.tempos.push_back ({ tempo.secondsAt (t), (double) t / PPQ });
    }
    if (! points.empty())
    {
        const Tick last = points.back().tick + PPQ * 4;
        l.tempos.push_back ({ tempo.secondsAt (last), (double) last / PPQ });
    }
    for (auto& m : tempo.meters())
        l.bars.push_back ({ m.numerator, m.denominator, (double) tempo.barStart (m.bar) / PPQ });
    l.trackName = track.name;
    for (auto& c : track.clips())
    {
        if (c.isMidi() || c.muted) continue;
        const kf::File f = kf::File::isAbsolutePath (c.audio.file) ? kf::File (c.audio.file) : folder.getChildFile (c.audio.file);
        AraLayout::Region r;
        r.clip = (int64) c.id;
        r.file = f.getFullPathName();
        const double start = tempo.secondsAt (c.start);
        const double seconds = tempo.secondsAt (c.end()) - start;
        r.startInModification = c.audio.sourceStart + (start - tempo.secondsAt (c.start - c.offset));
        r.durationInModification = seconds;
        r.startInPlayback = start + track.delayMs / 1000.0;
        r.duration = seconds;
        l.regions.push_back (std::move (r));
    }
    return l;
}

void AraLayout::write (kf::OutputStream& o) const
{
    o.writeInt ((int) tempos.size());
    for (auto& t : tempos) { o.writeDouble (t.seconds); o.writeDouble (t.quarters); }
    o.writeInt ((int) bars.size());
    for (auto& b : bars) { o.writeInt (b.numerator); o.writeInt (b.denominator); o.writeDouble (b.quarters); }
    o.writeString (kf::String::fromUTF8 (trackName.c_str()));
    o.writeInt ((int) regions.size());
    for (auto& r : regions)
    {
        o.writeInt64 (r.clip);
        o.writeString (kf::String::fromUTF8 (r.file.c_str()));
        o.writeDouble (r.startInModification); o.writeDouble (r.durationInModification);
        o.writeDouble (r.startInPlayback); o.writeDouble (r.duration);
    }
}

AraLayout AraLayout::read (kf::InputStream& in)
{
    AraLayout l;
    const auto count = [&in] { return kf::limit (0, 1 << 20, in.readInt()); };
    for (int i = count(); --i >= 0 && ! in.isExhausted();) { Tempo t; t.seconds = in.readDouble(); t.quarters = in.readDouble(); l.tempos.push_back (t); }
    for (int i = count(); --i >= 0 && ! in.isExhausted();) { Bar b; b.numerator = in.readInt(); b.denominator = in.readInt(); b.quarters = in.readDouble(); l.bars.push_back (b); }
    l.trackName = in.readString();
    for (int i = count(); --i >= 0 && ! in.isExhausted();)
    {
        Region r;
        r.clip = in.readInt64();
        r.file = in.readString();
        r.startInModification = in.readDouble(); r.durationInModification = in.readDouble();
        r.startInPlayback = in.readDouble(); r.duration = in.readDouble();
        l.regions.push_back (std::move (r));
    }
    return l;
}

void AraSession::update (const Project& project, const Track& track, const kf::File& folder, const WhilePluginStopped& whilePluginStopped)
{
    if (! ready()) return;
    const auto layout = araLayoutOf (project, track, folder);
    kf::MemoryOutputStream bytes;
    layout.write (bytes);
    if (bytes.bytes() == applied) return;   // only rebuilt when it changes
    applied = bytes.bytes();
    apply (layout, whilePluginStopped);
}

std::unique_ptr<AraSession> startAra (DeviceInstance& device, const std::string& archive, std::function<void()> onReady,
                                      WhilePluginStopped whilePluginStopped)
{
    if (auto* apart = kfOf<PluginApart> (&device))
        return apart->startAra (archive, std::move (onReady));
    if (auto* own = device.asPlugin())
        return startAraHere (*own, archive, std::move (onReady), std::move (whilePluginStopped));
    return nullptr;   // a device of Kalibre's own: no ARA
}

std::unique_ptr<AraSession> startAra (AudioPluginInstance& plugin, const std::string& archive, std::function<void()> onReady,
                                      WhilePluginStopped whilePluginStopped)
{
    if (auto* face = dynamic_cast<OwnProcessor*> (&plugin))
        return startAra (face->device(), archive, std::move (onReady), std::move (whilePluginStopped));
    return startAraHere (plugin, archive, std::move (onReady), std::move (whilePluginStopped));
}
} // namespace kal

#if JUCE_PLUGINHOST_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)

#include <juce_audio_formats/juce_audio_formats.h>

#include <ARA_API/ARAInterface.h>
#include <ARA_Library/Dispatch/ARAHostDispatch.h>

#include "OwnProcessor.h"
#include "Plugin.h"

#include <map>
#include <mutex>

namespace kal
{
using namespace juce;

bool araAvailable() { return true; }

namespace
{
//==============================================================================
// A plug-in in Kalibre's own hosting (0199, layer 4): its ARA factory and its
// binding asked of it (kf::plugins::Plugin), not of JUCE's hosting.
kf::plugins::Plugin* ownPlugin (AudioPluginInstance& p) { return kfOf<kf::plugins::Plugin> (&p); }

// ARA set up once for each factory while anything uses it, and let go after, as
// JUCE's hosting does (getOrCreateARAFactory): two documents of one plug-in share it.
std::shared_ptr<const ARA::ARAFactory> sharedFactory (const ARA::ARAFactory* f)
{
    static std::map<const ARA::ARAFactory*, std::weak_ptr<const ARA::ARAFactory>> inUse;
    auto& slot = inUse[f];
    if (auto alive = slot.lock()) return alive;
    static ARA::ARAAssertFunction assertFunction = [] (ARA::ARAAssertCategory, const void*, const char*) {};
    ARA::ARAInterfaceConfiguration config {};
    config.structSize = ARA::kARAInterfaceConfigurationMinSize;
    config.desiredApiGeneration = kf::smallest (f->highestSupportedApiGeneration, (ARA::ARAAPIGeneration) ARA::kARAAPIGeneration_2_X_Draft);
    config.assertFunctionAddress = &assertFunction;
    f->initializeARAWithConfiguration (&config);
    std::shared_ptr<const ARA::ARAFactory> made (f, [] (const ARA::ARAFactory* g) { g->uninitializeARA(); });
    slot = made;
    return made;
}

// The factory, from whichever hosting holds it: Kalibre's own (its plug-in), or JUCE's.
void araFactoryOf (kf::plugins::Plugin* own, AudioPluginInstance* hosted, std::function<void (ARAFactoryWrapper)> then)
{
    if (own != nullptr)
    {
        const auto* f = static_cast<const ARA::ARAFactory*> (own->araFactory());
        then (f != nullptr ? ARAFactoryWrapper (sharedFactory (f)) : ARAFactoryWrapper {});
        return;
    }
    createARAFactoryAsync (*hosted, std::move (then));
}
//==============================================================================
// What the musical context answers: tempo and bar signatures.
struct Timeline
{
    std::vector<ARA::ARAContentTempoEntry> tempos;
    std::vector<ARA::ARAContentBarSignature> bars;
};

struct Source
{
    Source (ARA::Host::DocumentController& dc, const kf::File& f, const kf::String& id)
        : file (f), persistentId (id)
    {
        reader = audiofile::open (f);
        auto props = ARAHostModel::AudioSource::getEmptyProperties();
        props.name = name.c_str();
        props.persistentID = persistentId.c_str();
        props.sampleCount = reader ? reader->lengthInSamples : 0;
        props.sampleRate = reader ? reader->sampleRate : 48000.0;
        props.channelCount = reader ? (int) reader->numChannels : 1;
        props.merits64BitSamples = false;
        source = std::make_unique<ARAHostModel::AudioSource> (Converter::toHostRef (this), dc, props);
        source->enableAudioSourceSamplesAccess (true);
    }

    bool read (float* const* buffers, int64 start, int64 count)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        if (! reader || count > std::numeric_limits<int>::max()) return false;
        return reader->read (buffers, (int) reader->numChannels, start, (int) count);
    }

    using Converter = ARAHostModel::ConversionFunctions<Source*, ARA::ARAAudioSourceHostRef>;

    kf::File file;
    std::string persistentId, name { "audio" };
    std::unique_ptr<kf::audio::Reader> reader;
    std::mutex mutex;
    std::unique_ptr<ARAHostModel::AudioSource> source;
};

struct AudioAccess final : public ARA::Host::AudioAccessControllerInterface
{
    struct Reader { ARA::ARAAudioSourceHostRef source; bool use64; };
    using Converter = ARAHostModel::ConversionFunctions<Reader*, ARA::ARAAudioReaderHostRef>;

    ARA::ARAAudioReaderHostRef createAudioReaderForSource (ARA::ARAAudioSourceHostRef s, bool use64) noexcept override
    {
        auto r = std::make_unique<Reader> (Reader { s, use64 });
        auto ref = Converter::toHostRef (r.get());
        const std::lock_guard<std::mutex> lock (mutex);
        readers[r.get()] = std::move (r);
        return ref;
    }

    bool readAudioSamples (ARA::ARAAudioReaderHostRef ref, ARA::ARASamplePosition pos, ARA::ARASampleCount count,
                           void* const* buffers) noexcept override
    {
        auto* r = Converter::fromHostRef (ref);
        if (r->use64) return false;
        return Source::Converter::fromHostRef (r->source)->read (reinterpret_cast<float* const*> (buffers), pos, count);
    }

    void destroyAudioReader (ARA::ARAAudioReaderHostRef ref) noexcept override
    {
        const std::lock_guard<std::mutex> lock (mutex);
        readers.erase (Converter::fromHostRef (ref));
    }

    std::mutex mutex;
    std::map<Reader*, std::unique_ptr<Reader>> readers;
};

struct Archiving final : public ARA::Host::ArchivingControllerInterface
{
    using ReaderConverter = ARAHostModel::ConversionFunctions<const std::string*, ARA::ARAArchiveReaderHostRef>;
    using WriterConverter = ARAHostModel::ConversionFunctions<kf::MemoryOutputStream*, ARA::ARAArchiveWriterHostRef>;

    ARA::ARASize getArchiveSize (ARA::ARAArchiveReaderHostRef r) noexcept override
    {
        return (ARA::ARASize) ReaderConverter::fromHostRef (r)->size();
    }

    bool readBytesFromArchive (ARA::ARAArchiveReaderHostRef r, ARA::ARASize pos, ARA::ARASize length, ARA::ARAByte* buffer) noexcept override
    {
        auto* block = ReaderConverter::fromHostRef (r);
        if (pos + length > block->size()) return false;
        std::memcpy (buffer, block->data() + pos, length);
        return true;
    }

    bool writeBytesToArchive (ARA::ARAArchiveWriterHostRef w, ARA::ARASize pos, ARA::ARASize length, const ARA::ARAByte* buffer) noexcept override
    {
        auto* out = WriterConverter::fromHostRef (w);
        return out->setPosition ((int64) pos) && out->write (buffer, length);
    }

    void notifyDocumentArchivingProgress (float) noexcept override {}
    void notifyDocumentUnarchivingProgress (float) noexcept override {}
    // The archive is the plug-in's own, kept as it gave it: its kind is the plug-in's
    // (a plug-in may refuse to open an archive of another kind).
    explicit Archiving (const char* archiveId) : id (archiveId != nullptr ? archiveId : "") {}
    ARA::ARAPersistentID getDocumentArchiveID (ARA::ARAArchiveReaderHostRef) noexcept override { return id.c_str(); }
    const std::string id;
};

struct ContentAccess final : public ARA::Host::ContentAccessControllerInterface
{
    explicit ContentAccess (const Timeline& t) : timeline (t) {}

    using Converter = ARAHostModel::ConversionFunctions<intptr_t, ARA::ARAContentReaderHostRef>;

    bool isMusicalContextContentAvailable (ARA::ARAMusicalContextHostRef, ARA::ARAContentType type) noexcept override
    {
        return type == ARA::kARAContentTypeTempoEntries || type == ARA::kARAContentTypeBarSignatures;
    }
    ARA::ARAContentGrade getMusicalContextContentGrade (ARA::ARAMusicalContextHostRef, ARA::ARAContentType) noexcept override
    {
        return ARA::kARAContentGradeAdjusted;
    }
    ARA::ARAContentReaderHostRef createMusicalContextContentReader (ARA::ARAMusicalContextHostRef, ARA::ARAContentType type,
                                                                    const ARA::ARAContentTimeRange*) noexcept override
    {
        return Converter::toHostRef ((intptr_t) type);
    }
    bool isAudioSourceContentAvailable (ARA::ARAAudioSourceHostRef, ARA::ARAContentType) noexcept override { return false; }
    ARA::ARAContentGrade getAudioSourceContentGrade (ARA::ARAAudioSourceHostRef, ARA::ARAContentType) noexcept override { return 0; }
    ARA::ARAContentReaderHostRef createAudioSourceContentReader (ARA::ARAAudioSourceHostRef, ARA::ARAContentType,
                                                                 const ARA::ARAContentTimeRange*) noexcept override { return nullptr; }
    ARA::ARAInt32 getContentReaderEventCount (ARA::ARAContentReaderHostRef r) noexcept override
    {
        const auto type = (ARA::ARAContentType) Converter::fromHostRef (r);
        if (type == ARA::kARAContentTypeTempoEntries) return (ARA::ARAInt32) timeline.tempos.size();
        if (type == ARA::kARAContentTypeBarSignatures) return (ARA::ARAInt32) timeline.bars.size();
        return 0;
    }
    const void* getContentReaderDataForEvent (ARA::ARAContentReaderHostRef r, ARA::ARAInt32 i) noexcept override
    {
        const auto type = (ARA::ARAContentType) Converter::fromHostRef (r);
        if (type == ARA::kARAContentTypeTempoEntries) return &timeline.tempos[(size_t) i];
        if (type == ARA::kARAContentTypeBarSignatures) return &timeline.bars[(size_t) i];
        return nullptr;
    }
    void destroyContentReader (ARA::ARAContentReaderHostRef) noexcept override {}

    const Timeline& timeline;
};

// What the plug-in tells Kalibre has changed: counted (nothing in Kalibre needs more yet).
struct ModelUpdates final : public ARA::Host::ModelUpdateControllerInterface
{
    explicit ModelUpdates (std::atomic<int>& h) : heard (h) {}
    void notifyAudioSourceAnalysisProgress (ARA::ARAAudioSourceHostRef, ARA::ARAAnalysisProgressState, float) noexcept override { ++heard; }
    void notifyAudioSourceContentChanged (ARA::ARAAudioSourceHostRef, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override { ++heard; }
    void notifyAudioModificationContentChanged (ARA::ARAAudioModificationHostRef, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override { ++heard; }
    void notifyPlaybackRegionContentChanged (ARA::ARAPlaybackRegionHostRef, const ARA::ARAContentTimeRange*, ARA::ContentUpdateScopes) noexcept override { ++heard; }
    void notifyDocumentDataChanged() noexcept override { ++heard; }
    std::atomic<int>& heard;
};

struct Playback final : public ARA::Host::PlaybackControllerInterface
{
    void requestStartPlayback() noexcept override {}
    void requestStopPlayback() noexcept override {}
    void requestSetPlaybackPosition (ARA::ARATimePosition) noexcept override {}
    void requestSetCycleRange (ARA::ARATimePosition, ARA::ARATimeDuration) noexcept override {}
    void requestEnableCycle (bool) noexcept override {}
};

//==============================================================================
class Session final : public AraSession, private kf::Timer
{
public:
    Session (kf::plugins::Plugin* o, AudioPluginInstance* p, const std::string& archiveText, std::function<void()> ready, WhilePluginStopped stopped)
        : own (o), hosted (p), onReady (std::move (ready))
    {
        if (! archiveText.empty()) { std::string bytes; if (kf::base64::blockFromText (kf::String (archiveText), bytes)) pendingArchive = std::move (bytes); }
        araFactoryOf (own, hosted, [this, alive = std::weak_ptr<int> (token), stopped = std::move (stopped)] (ARAFactoryWrapper factory)
        {
            if (alive.expired() || factory.get() == nullptr) return;
            const char* archiveId = factory.get()->documentArchiveID;
            document = ARAHostDocumentController::create (std::move (factory), "Kalibre",
                                                          std::make_unique<AudioAccess>(), std::make_unique<Archiving> (archiveId),
                                                          std::make_unique<ContentAccess> (timeline), std::make_unique<ModelUpdates> (news),
                                                          std::make_unique<Playback>());
            if (! document) return;
            // Joined while it's stopped: ARA forbids binding a plug-in that's ready to play.
            const auto bind = [this]
            {
                const auto roles = ARA::kARAPlaybackRendererRole | ARA::kARAEditorRendererRole | ARA::kARAEditorViewRole;
                auto extension = [&]
                {
                    if (own != nullptr)
                        return ARAHostModel::PlugInExtensionInstance { static_cast<const ARA::ARAPlugInExtensionInstance*> (
                            own->joinAraDocument (document->getDocumentController().getRef(), roles, roles)) };
                    return document->bindDocumentToPluginInstance (*hosted, roles, roles);
                }();
                playbackRenderer = extension.getPlaybackRendererInterface();
                editorRenderer = extension.getEditorRendererInterface();
            };
            if (stopped) stopped (bind); else bind();
            // The plug-in's news (analysis done, content changed) only comes when asked for (ARA).
            startTimer (100);
            if (onReady) kf::messages::post (onReady);
        });
    }

    ~Session() override
    {
        stopTimer();
        token.reset();
        clearRegions();
    }

    bool ready() const override { return document != nullptr; }
    int heard() const override { return news.load(); }

    void apply (const AraLayout& layout, const WhilePluginStopped& whilePluginStopped) override
    {
        if (! document) return;
        const auto change = [&]
        {
            auto& dc = document->getDocumentController();
            const ARAEditGuard guard (dc);
            clearRegions();
            timeline.tempos.clear();
            timeline.bars.clear();
            for (auto& t : layout.tempos) timeline.tempos.push_back ({ t.seconds, t.quarters });
            for (auto& b : layout.bars) timeline.bars.push_back ({ b.numerator, b.denominator, b.quarters });

            auto contextProps = ARAHostModel::MusicalContext::getEmptyProperties();
            contextProps.name = "Song";
            contextProps.orderIndex = 0;
            context = std::make_unique<ARAHostModel::MusicalContext> (ARAHostModel::ConversionFunctions<Session*, ARA::ARAMusicalContextHostRef>::toHostRef (this), dc, contextProps);

            auto sequenceProps = ARAHostModel::RegionSequence::getEmptyProperties();
            trackName = layout.trackName;
            sequenceProps.name = trackName.c_str();
            sequenceProps.orderIndex = 0;
            sequenceProps.musicalContextRef = context->getPluginRef();
            sequence = std::make_unique<ARAHostModel::RegionSequence> (ARAHostModel::ConversionFunctions<Session*, ARA::ARARegionSequenceHostRef>::toHostRef (this), dc, sequenceProps);

            for (auto& r : layout.regions)
            {
                const kf::File f (kf::String::fromUTF8 (r.file.c_str()));
                // One audio source per file, shared by every clip made from it.
                auto& src = sources[f.getFullPathName()];
                if (! src) src = std::make_unique<Source> (dc, f, "src:" + f.getFullPathName());
                auto entry = std::make_unique<Region>();
                entry->modificationId = "mod:" + kf::String (r.clip);
                auto modProps = ARAHostModel::AudioModification::getEmptyProperties();
                modProps.persistentID = entry->modificationId.c_str();
                entry->modification = std::make_unique<ARAHostModel::AudioModification> (ARAHostModel::ConversionFunctions<Region*, ARA::ARAAudioModificationHostRef>::toHostRef (entry.get()), dc, *src->source, modProps);

                auto regionProps = ARAHostModel::PlaybackRegion::getEmptyProperties();
                regionProps.transformationFlags = ARA::kARAPlaybackTransformationNoChanges;
                regionProps.startInModificationTime = r.startInModification;
                regionProps.durationInModificationTime = r.durationInModification;
                regionProps.startInPlaybackTime = r.startInPlayback;
                regionProps.durationInPlaybackTime = r.duration;
                regionProps.musicalContextRef = context->getPluginRef();
                regionProps.regionSequenceRef = sequence->getPluginRef();
                entry->region = std::make_unique<ARAHostModel::PlaybackRegion> (ARAHostModel::ConversionFunctions<Region*, ARA::ARAPlaybackRegionHostRef>::toHostRef (entry.get()), dc, *entry->modification, regionProps);
                regions.push_back (std::move (entry));
            }

            // The plug-in's edits, put back on the objects with the same ids.
            if (! pendingArchive.empty())
            {
                dc.restoreObjectsFromArchive (Archiving::ReaderConverter::toHostRef (&pendingArchive), nullptr);
                pendingArchive.clear();
            }

            for (auto& r : regions)
            {
                playbackRenderer.add (*r->region);
                editorRenderer.add (*r->region);
            }
        };
        if (whilePluginStopped) whilePluginStopped (change); else change();
    }

    std::string archive() override
    {
        if (! document) return ! pendingArchive.empty() ? std::string (kf::base64::blockToText (pendingArchive)) : std::string();
        kf::MemoryOutputStream out;
        if (! document->getDocumentController().storeObjectsToArchive (Archiving::WriterConverter::toHostRef (&out), nullptr))
            return {};
        return kf::base64::blockToText (out.getData(), out.getDataSize());
    }

private:
    struct Region
    {
        std::string modificationId;
        std::unique_ptr<ARAHostModel::AudioModification> modification;
        std::unique_ptr<ARAHostModel::PlaybackRegion> region;
    };

    void clearRegions()
    {
        for (auto& r : regions)
        {
            if (! r->region) continue;
            playbackRenderer.remove (*r->region);
            editorRenderer.remove (*r->region);
        }
        regions.clear();
        sequence.reset();
        context.reset();
    }

    void timerCallback() override
    {
        if (document) document->getDocumentController().notifyModelUpdates();
    }

    kf::plugins::Plugin* own = nullptr;       // Kalibre's own hosting's plug-in
    AudioPluginInstance* hosted = nullptr;    // or JUCE's
    std::function<void()> onReady;
    std::atomic<int> news { 0 };
    std::shared_ptr<int> token = std::make_shared<int> (0);
    std::unique_ptr<ARAHostDocumentController> document;
    ARAHostModel::PlaybackRendererInterface playbackRenderer;
    ARAHostModel::EditorRendererInterface editorRenderer;
    Timeline timeline;
    std::unique_ptr<ARAHostModel::MusicalContext> context;
    std::unique_ptr<ARAHostModel::RegionSequence> sequence;
    std::map<kf::String, std::unique_ptr<Source>> sources;
    std::vector<std::unique_ptr<Region>> regions;
    std::string trackName;
    std::string pendingArchive;
};
} // namespace

std::unique_ptr<AraSession> startAraHere (kf::plugins::Plugin& plugin, const std::string& archive, std::function<void()> onReady,
                                          WhilePluginStopped whilePluginStopped)
{
    if (! plugin.describePlugin().hasARAExtension) return nullptr;
    return std::make_unique<Session> (&plugin, nullptr, archive, std::move (onReady), std::move (whilePluginStopped));
}

std::unique_ptr<AraSession> startAraHere (AudioPluginInstance& plugin, const std::string& archive, std::function<void()> onReady,
                                          WhilePluginStopped whilePluginStopped)
{
    // Kalibre's own hosting seen through JUCE's face (a helper's, until part 4).
    if (auto* own = ownPlugin (plugin)) return startAraHere (*own, archive, std::move (onReady), std::move (whilePluginStopped));
    PluginDescription d;
    plugin.fillInPluginDescription (d);
    if (! d.hasARAExtension) return nullptr;
    return std::make_unique<Session> (nullptr, &plugin, archive, std::move (onReady), std::move (whilePluginStopped));
}

} // namespace kal

#else

namespace kal
{
bool araAvailable() { return false; }
std::unique_ptr<AraSession> startAraHere (juce::AudioPluginInstance&, const std::string&, std::function<void()>, WhilePluginStopped) { return nullptr; }
std::unique_ptr<AraSession> startAraHere (kf::plugins::Plugin&, const std::string&, std::function<void()>, WhilePluginStopped) { return nullptr; }
} // namespace kal

#endif
