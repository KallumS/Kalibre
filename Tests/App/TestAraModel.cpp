// Kalibre's own ARA document model (AraModel.h, 0199 layer 7, piece 5c, step 8)
// against JUCE's (juce_ARAHosting): the same story told to each, on a plug-in's
// document that writes down every call it's given (made here, no plug-in), must
// give the same calls, in the same order, with the same struct sizes and refs:
// the document made and let go, each object made, changed and taken out, edits
// begun and ended only round the outermost guard, regions given to renderers and
// taken from them however that ends (by hand, or the region first); and, in
// Kalibre's alone, a renderer that goes first (JUCE's crashes there).
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX
#include "AraModel.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#if KALIBRE_HOSTS_ARA && JUCE_PLUGINHOST_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)

namespace
{
//==============================================================================
// The pretend plug-in: its document writes down what it's asked, and numbers what it makes.
std::vector<std::string>& calls() { static std::vector<std::string> c; return c; }
std::intptr_t& lastMade() { static std::intptr_t n = 0; return n; }
void note (const std::string& s) { calls().push_back (s); }
template <typename T> T made() { return reinterpret_cast<T> (++lastMade() * 16); }
std::string name (const void* p) { return std::to_string ((std::intptr_t) p); }
template <typename Props> std::string sized (const Props* p) { return " (" + std::to_string (p->structSize) + " bytes)"; }

const ARA::ARADocumentControllerInterface* pretendDocument()
{
    static const ARA::ARADocumentControllerInterface d = []
    {
        ARA::ARADocumentControllerInterface i {};
        i.structSize = sizeof (i);
        i.destroyDocumentController = [] (ARA::ARADocumentControllerRef dc) { note ("destroy document " + name (dc)); };
        i.beginEditing = [] (ARA::ARADocumentControllerRef) { note ("begin editing"); };
        i.endEditing = [] (ARA::ARADocumentControllerRef) { note ("end editing"); };
        i.createAudioSource = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioSourceHostRef h, const ARA::ARAAudioSourceProperties* p)
        {
            auto r = made<ARA::ARAAudioSourceRef>();
            note ("create audio source " + name (r) + " for " + name (h) + sized (p) + " " + p->name + " " + p->persistentID
                  + " " + std::to_string (p->sampleCount) + " " + std::to_string (p->sampleRate) + " " + std::to_string (p->channelCount)
                  + " " + std::to_string (p->merits64BitSamples));
            return r;
        };
        i.updateAudioSourceProperties = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioSourceRef r, const ARA::ARAAudioSourceProperties* p)
        { note ("update audio source " + name (r) + sized (p) + " " + p->name); };
        i.enableAudioSourceSamplesAccess = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioSourceRef r, ARA::ARABool on)
        { note ("samples access " + name (r) + " " + std::to_string (on)); };
        i.destroyAudioSource = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioSourceRef r) { note ("destroy audio source " + name (r)); };
        i.createAudioModification = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioSourceRef s, ARA::ARAAudioModificationHostRef h,
                                        const ARA::ARAAudioModificationProperties* p)
        {
            auto r = made<ARA::ARAAudioModificationRef>();
            note ("create modification " + name (r) + " of " + name (s) + " for " + name (h) + sized (p) + " " + p->persistentID);
            return r;
        };
        i.updateAudioModificationProperties = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioModificationRef r, const ARA::ARAAudioModificationProperties* p)
        { note ("update modification " + name (r) + sized (p) + " " + p->persistentID); };
        i.destroyAudioModification = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioModificationRef r) { note ("destroy modification " + name (r)); };
        i.createPlaybackRegion = [] (ARA::ARADocumentControllerRef, ARA::ARAAudioModificationRef m, ARA::ARAPlaybackRegionHostRef h,
                                     const ARA::ARAPlaybackRegionProperties* p)
        {
            auto r = made<ARA::ARAPlaybackRegionRef>();
            note ("create region " + name (r) + " of " + name (m) + " for " + name (h) + sized (p) + " " + std::to_string (p->startInPlaybackTime)
                  + " " + std::to_string (p->durationInPlaybackTime) + " " + name (p->musicalContextRef) + " " + name (p->regionSequenceRef));
            return r;
        };
        i.updatePlaybackRegionProperties = [] (ARA::ARADocumentControllerRef, ARA::ARAPlaybackRegionRef r, const ARA::ARAPlaybackRegionProperties* p)
        { note ("update region " + name (r) + sized (p) + " " + std::to_string (p->startInPlaybackTime)); };
        i.destroyPlaybackRegion = [] (ARA::ARADocumentControllerRef, ARA::ARAPlaybackRegionRef r) { note ("destroy region " + name (r)); };
        i.createMusicalContext = [] (ARA::ARADocumentControllerRef, ARA::ARAMusicalContextHostRef h, const ARA::ARAMusicalContextProperties* p)
        {
            auto r = made<ARA::ARAMusicalContextRef>();
            note ("create context " + name (r) + " for " + name (h) + sized (p) + " " + p->name + " " + std::to_string (p->orderIndex));
            return r;
        };
        i.updateMusicalContextProperties = [] (ARA::ARADocumentControllerRef, ARA::ARAMusicalContextRef r, const ARA::ARAMusicalContextProperties* p)
        { note ("update context " + name (r) + sized (p) + " " + p->name); };
        i.destroyMusicalContext = [] (ARA::ARADocumentControllerRef, ARA::ARAMusicalContextRef r) { note ("destroy context " + name (r)); };
        i.createRegionSequence = [] (ARA::ARADocumentControllerRef, ARA::ARARegionSequenceHostRef h, const ARA::ARARegionSequenceProperties* p)
        {
            auto r = made<ARA::ARARegionSequenceRef>();
            note ("create sequence " + name (r) + " for " + name (h) + sized (p) + " " + p->name + " " + name (p->musicalContextRef));
            return r;
        };
        i.updateRegionSequenceProperties = [] (ARA::ARADocumentControllerRef, ARA::ARARegionSequenceRef r, const ARA::ARARegionSequenceProperties* p)
        { note ("update sequence " + name (r) + sized (p) + " " + p->name); };
        i.destroyRegionSequence = [] (ARA::ARADocumentControllerRef, ARA::ARARegionSequenceRef r) { note ("destroy sequence " + name (r)); };
        return i;
    }();
    return &d;
}

bool pretendMakesNoDocument = false;

const ARA::ARAFactory* pretendFactory()
{
    static const ARA::ARAFactory f = []
    {
        ARA::ARAFactory a {};
        a.structSize = sizeof (a);
        a.lowestSupportedApiGeneration = ARA::kARAAPIGeneration_2_0_Final;
        a.highestSupportedApiGeneration = ARA::kARAAPIGeneration_2_0_Final;
        a.factoryID = "com.kalibre.pretend";
        a.plugInName = "Pretend";
        a.documentArchiveID = "com.kalibre.pretend.archive";
        a.createDocumentControllerWithDocument = [] (const ARA::ARADocumentControllerHostInstance* host,
                                                     const ARA::ARADocumentProperties* p) -> const ARA::ARADocumentControllerInstance*
        {
            note ("create document" + sized (p) + " \"" + p->name + "\" audio " + std::to_string (host->audioAccessControllerInterface != nullptr)
                  + " archive " + std::to_string (host->archivingControllerInterface != nullptr)
                  + " content " + std::to_string (host->contentAccessControllerInterface != nullptr)
                  + " news " + std::to_string (host->modelUpdateControllerInterface != nullptr)
                  + " playback " + std::to_string (host->playbackControllerInterface != nullptr));
            if (pretendMakesNoDocument) return nullptr;
            static const ARA::ARADocumentControllerInstance made { sizeof (made), (ARA::ARADocumentControllerRef) 4096, pretendDocument() };
            return &made;
        };
        return a;
    }();
    return &f;
}

// The pretend plug-in joined: a playback renderer and an editor renderer that write down their regions.
const ARA::ARAPlaybackRendererInterface* pretendPlayback()
{
    static const ARA::ARAPlaybackRendererInterface p { sizeof (p),
        [] (ARA::ARAPlaybackRendererRef r, ARA::ARAPlaybackRegionRef g) { note ("playback " + name (r) + " add " + name (g)); },
        [] (ARA::ARAPlaybackRendererRef r, ARA::ARAPlaybackRegionRef g) { note ("playback " + name (r) + " remove " + name (g)); } };
    return &p;
}

const ARA::ARAEditorRendererInterface* pretendEditor()
{
    static const ARA::ARAEditorRendererInterface e { sizeof (e),
        [] (ARA::ARAEditorRendererRef r, ARA::ARAPlaybackRegionRef g) { note ("editor " + name (r) + " add " + name (g)); },
        [] (ARA::ARAEditorRendererRef r, ARA::ARAPlaybackRegionRef g) { note ("editor " + name (r) + " remove " + name (g)); },
        nullptr, nullptr };
    return &e;
}

// Kalibre's side of the document: never asked in this story.
struct Audio final : ARA::Host::AudioAccessControllerInterface
{
    ARA::ARAAudioReaderHostRef createAudioReaderForSource (ARA::ARAAudioSourceHostRef, bool) noexcept override { return nullptr; }
    bool readAudioSamples (ARA::ARAAudioReaderHostRef, ARA::ARASamplePosition, ARA::ARASampleCount, void* const*) noexcept override { return false; }
    void destroyAudioReader (ARA::ARAAudioReaderHostRef) noexcept override {}
};

struct Archive final : ARA::Host::ArchivingControllerInterface
{
    ARA::ARASize getArchiveSize (ARA::ARAArchiveReaderHostRef) noexcept override { return 0; }
    bool readBytesFromArchive (ARA::ARAArchiveReaderHostRef, ARA::ARASize, ARA::ARASize, ARA::ARAByte*) noexcept override { return false; }
    bool writeBytesToArchive (ARA::ARAArchiveWriterHostRef, ARA::ARASize, ARA::ARASize, const ARA::ARAByte*) noexcept override { return false; }
    void notifyDocumentArchivingProgress (float) noexcept override {}
    void notifyDocumentUnarchivingProgress (float) noexcept override {}
    ARA::ARAPersistentID getDocumentArchiveID (ARA::ARAArchiveReaderHostRef) noexcept override { return "com.kalibre.pretend.archive"; }
};

struct Playback final : ARA::Host::PlaybackControllerInterface
{
    void requestStartPlayback() noexcept override {}
    void requestStopPlayback() noexcept override {}
    void requestSetPlaybackPosition (ARA::ARATimePosition) noexcept override {}
    void requestSetCycleRange (ARA::ARATimePosition, ARA::ARATimeDuration) noexcept override {}
    void requestEnableCycle (bool) noexcept override {}
};

//==============================================================================
// Each model's names for the same things.
struct JuceModel
{
    using EditGuard = juce::ARAEditGuard;
    using AudioSource = juce::ARAHostModel::AudioSource;
    using AudioModification = juce::ARAHostModel::AudioModification;
    using PlaybackRegion = juce::ARAHostModel::PlaybackRegion;
    using MusicalContext = juce::ARAHostModel::MusicalContext;
    using RegionSequence = juce::ARAHostModel::RegionSequence;
    using Extension = juce::ARAHostModel::PlugInExtensionInstance;
    using EditorRenderer = juce::ARAHostModel::EditorRendererInterface;
    template <typename A, typename B> using Conversion = juce::ARAHostModel::ConversionFunctions<A, B>;

    static auto document (std::shared_ptr<const ARA::ARAFactory> f, const char* documentName)
    {
        return juce::ARAHostDocumentController::create (juce::ARAFactoryWrapper (std::move (f)), documentName,
                                                        std::make_unique<Audio>(), std::make_unique<Archive>(),
                                                        nullptr, nullptr, std::make_unique<Playback>());
    }
};

struct OwnModel
{
    using EditGuard = kal::ara::EditGuard;
    using AudioSource = kal::ara::AudioSource;
    using AudioModification = kal::ara::AudioModification;
    using PlaybackRegion = kal::ara::PlaybackRegion;
    using MusicalContext = kal::ara::MusicalContext;
    using RegionSequence = kal::ara::RegionSequence;
    using Extension = kal::ara::PlugInExtensionInstance;
    using EditorRenderer = kal::ara::EditorRendererInterface;
    template <typename A, typename B> using Conversion = kal::ara::ConversionFunctions<A, B>;

    static auto document (std::shared_ptr<const ARA::ARAFactory> f, const char* documentName)
    {
        return kal::ara::Document::create (std::move (f), documentName, std::make_unique<Audio>(), std::make_unique<Archive>(),
                                           nullptr, nullptr, std::make_unique<Playback>());
    }
};

// The story, told to one model: what the pretend plug-in was asked, in order.
template <typename M>
std::vector<std::string> araStory()
{
    calls().clear();
    lastMade() = 0;
    pretendMakesNoDocument = false;

    std::shared_ptr<const ARA::ARAFactory> factory (pretendFactory(), [] (const ARA::ARAFactory*) { note ("factory let go"); });

    {
        note ("-- a plug-in that makes no document");
        pretendMakesNoDocument = true;
        auto none = M::document (factory, "Kalibre");
        note (none == nullptr ? "none" : "one");
        pretendMakesNoDocument = false;
    }
    {
        note ("-- the document");
        auto doc = M::document (factory, "Kalibre");
        factory.reset();   // the document holds it now
        CHECK (doc != nullptr);
        if (doc == nullptr) return calls();
        auto& dc = doc->getDocumentController();

        note ("-- one object, an edit each");
        auto sourceProps = M::AudioSource::getEmptyProperties();
        sourceProps.name = "audio";
        sourceProps.persistentID = "src:take.wav";
        sourceProps.sampleCount = 72000;
        sourceProps.sampleRate = 48000;
        sourceProps.channelCount = 2;
        sourceProps.merits64BitSamples = false;
        auto source = std::make_unique<typename M::AudioSource> ((ARA::ARAAudioSourceHostRef) 0x11, dc, sourceProps);
        source->enableAudioSourceSamplesAccess (true);
        sourceProps.name = "audio, renamed";
        source->update (sourceProps);

        note ("-- several in one edit, a guard inside a guard");
        std::unique_ptr<typename M::MusicalContext> context;
        std::unique_ptr<typename M::RegionSequence> sequence;
        std::unique_ptr<typename M::AudioModification> modification;
        std::unique_ptr<typename M::PlaybackRegion> first, second, third;
        auto regionProps = M::PlaybackRegion::getEmptyProperties();
        {
            const typename M::EditGuard outer (dc);
            {
                const typename M::EditGuard inner (dc);
                auto contextProps = M::MusicalContext::getEmptyProperties();
                contextProps.name = "Song";
                contextProps.orderIndex = 0;
                context = std::make_unique<typename M::MusicalContext> ((ARA::ARAMusicalContextHostRef) 0x21, dc, contextProps);
            }
            auto sequenceProps = M::RegionSequence::getEmptyProperties();
            sequenceProps.name = "Vocal";
            sequenceProps.orderIndex = 0;
            sequenceProps.musicalContextRef = context->getPluginRef();
            sequence = std::make_unique<typename M::RegionSequence> ((ARA::ARARegionSequenceHostRef) 0x31, dc, sequenceProps);

            auto modificationProps = M::AudioModification::getEmptyProperties();
            modificationProps.persistentID = "mod:7";
            modification = std::make_unique<typename M::AudioModification> ((ARA::ARAAudioModificationHostRef) 0x41, dc, *source, modificationProps);
            CHECK (&modification->getAudioSource() == source.get());

            regionProps.transformationFlags = ARA::kARAPlaybackTransformationNoChanges;
            regionProps.musicalContextRef = context->getPluginRef();
            regionProps.regionSequenceRef = sequence->getPluginRef();
            for (int i = 0; i < 3; ++i)
            {
                regionProps.startInModificationTime = 0.5 * i;
                regionProps.durationInModificationTime = 1.0;
                regionProps.startInPlaybackTime = 2.0 * i;
                regionProps.durationInPlaybackTime = 1.0;
                auto& r = i == 0 ? first : i == 1 ? second : third;
                r = std::make_unique<typename M::PlaybackRegion> ((ARA::ARAPlaybackRegionHostRef) (0x51 + i), dc, *modification, regionProps);
            }
        }

        note ("-- given to renderers");
        ARA::ARAPlugInExtensionInstance joined {};
        joined.structSize = sizeof (joined);
        joined.playbackRendererRef = (ARA::ARAPlaybackRendererRef) 0x61;
        joined.playbackRendererInterface = pretendPlayback();
        joined.editorRendererRef = (ARA::ARAEditorRendererRef) 0x71;
        joined.editorRendererInterface = pretendEditor();
        const typename M::Extension extension { &joined };
        CHECK (extension.isValid());
        CHECK (! (typename M::Extension {}).isValid());
        auto playback = extension.getPlaybackRendererInterface();
        auto editor = extension.getEditorRendererInterface();
        CHECK (playback.isValid());
        CHECK (editor.isValid());
        playback.add (*first);
        playback.add (*second);
        editor.add (*first);
        editor.add (*third);

        // A plug-in joined without an editor renderer: its regions are kept, and nothing's said to it.
        ARA::ARAPlugInExtensionInstance halfJoined = joined;
        halfJoined.editorRendererRef = nullptr;
        halfJoined.editorRendererInterface = nullptr;
        auto noEditor = typename M::Extension { &halfJoined }.getEditorRendererInterface();
        CHECK (! noEditor.isValid());
        noEditor.add (*second);

        note ("-- taken out by hand");
        playback.remove (*first);

        note ("-- a region goes first");
        second.reset();

        note ("-- changes, an edit each");
        regionProps.startInPlaybackTime = 9.0;
        first->update (regionProps);
        auto modificationProps = M::AudioModification::getEmptyProperties();
        modificationProps.persistentID = "mod:8";
        modification->update (modificationProps);
        auto contextProps = M::MusicalContext::getEmptyProperties();
        contextProps.name = "Song, renamed";
        context->update (contextProps);
        auto sequenceProps = M::RegionSequence::getEmptyProperties();
        sequenceProps.name = "Vocal, renamed";
        sequenceProps.musicalContextRef = context->getPluginRef();
        sequence->update (sequenceProps);

        // (A renderer that goes while it still holds two or more regions crashes JUCE's: its list
        // of them is changed while it's walked. Kalibre's takes each out: the test after this.)
        note ("-- a renderer goes, emptied first");
        editor.remove (*first);
        editor.remove (*third);
        editor = typename M::EditorRenderer {};

        note ("-- the rest go, in one edit");
        {
            const typename M::EditGuard all (dc);
            third.reset();
            first.reset();
            modification.reset();
            sequence.reset();
            context.reset();
            source.reset();
        }
        note ("-- the document goes");
    }
    note ("-- done");

    // A pointer or a number as a host ref and back, by its bytes.
    int x = 0;
    using Pointer = typename M::template Conversion<int*, ARA::ARAAudioSourceHostRef>;
    CHECK (Pointer::fromHostRef (Pointer::toHostRef (&x)) == &x);
    using Number = typename M::template Conversion<std::intptr_t, ARA::ARAContentReaderHostRef>;
    CHECK (Number::fromHostRef (Number::toHostRef (12345)) == 12345);
    return calls();
}
} // namespace

TEST ("ARA (0199, layer 7, piece 5c, step 8): Kalibre's own ARA document model asks a plug-in's document what JUCE's does, call for call, in the same order, with the same sizes")
{
    const auto juce = araStory<JuceModel>();
    const auto own = araStory<OwnModel>();
    CHECK (juce.size() > 40);
    CHECK (own == juce);
    if (own != juce)
        for (size_t i = 0; i < std::max (own.size(), juce.size()); ++i)
        {
            const auto j = i < juce.size() ? juce[i] : "(nothing)";
            const auto o = i < own.size() ? own[i] : "(nothing)";
            std::printf ("    %s %s\n      Kalibre's: %s\n", j == o ? "  " : "!!", j.c_str(), o.c_str());
        }

    // Each model's empty properties are sized alike (to the last field each sets).
    CHECK (kal::ara::AudioSource::getEmptyProperties().structSize == juce::ARAHostModel::AudioSource::getEmptyProperties().structSize);
    CHECK (kal::ara::AudioModification::getEmptyProperties().structSize == juce::ARAHostModel::AudioModification::getEmptyProperties().structSize);
    CHECK (kal::ara::PlaybackRegion::getEmptyProperties().structSize == juce::ARAHostModel::PlaybackRegion::getEmptyProperties().structSize);
    CHECK (kal::ara::MusicalContext::getEmptyProperties().structSize == juce::ARAHostModel::MusicalContext::getEmptyProperties().structSize);
    CHECK (kal::ara::RegionSequence::getEmptyProperties().structSize == juce::ARAHostModel::RegionSequence::getEmptyProperties().structSize);
}


TEST ("ARA (0199, layer 7, piece 5c, step 8): a plug-in's renderer let go while it still holds regions takes each out of it once, where JUCE's crashes")
{
    calls().clear();
    lastMade() = 0;
    std::shared_ptr<const ARA::ARAFactory> factory (pretendFactory(), [] (const ARA::ARAFactory*) {});
    auto doc = OwnModel::document (factory, "Kalibre");
    CHECK (doc != nullptr);
    if (doc == nullptr) return;
    auto& dc = doc->getDocumentController();

    auto sourceProps = kal::ara::AudioSource::getEmptyProperties();
    sourceProps.name = "audio";
    sourceProps.persistentID = "src";
    kal::ara::AudioSource source ((ARA::ARAAudioSourceHostRef) 0x11, dc, sourceProps);
    auto modificationProps = kal::ara::AudioModification::getEmptyProperties();
    modificationProps.persistentID = "mod";
    kal::ara::AudioModification modification ((ARA::ARAAudioModificationHostRef) 0x41, dc, source, modificationProps);
    auto regionProps = kal::ara::PlaybackRegion::getEmptyProperties();
    std::vector<std::unique_ptr<kal::ara::PlaybackRegion>> regions;
    for (int i = 0; i < 3; ++i)
        regions.push_back (std::make_unique<kal::ara::PlaybackRegion> ((ARA::ARAPlaybackRegionHostRef) (0x51 + i), dc, modification, regionProps));

    ARA::ARAPlugInExtensionInstance joined {};
    joined.structSize = sizeof (joined);
    joined.editorRendererRef = (ARA::ARAEditorRendererRef) 0x71;
    joined.editorRendererInterface = pretendEditor();
    auto editor = kal::ara::PlugInExtensionInstance { &joined }.getEditorRendererInterface();
    for (auto& r : regions) editor.add (*r);

    calls().clear();
    editor = kal::ara::EditorRendererInterface {};   // the renderer goes first
    auto removed = calls();
    std::sort (removed.begin(), removed.end());   // in the order of its list, which is by address
    std::vector<std::string> wanted;
    for (auto& r : regions) wanted.push_back ("editor " + name ((const void*) 0x71) + " remove " + name (r->getPluginRef()));
    std::sort (wanted.begin(), wanted.end());
    CHECK (removed == wanted);

    // The regions going after it tell it nothing more: they're only taken out of the document.
    calls().clear();
    regions.clear();
    for (auto& c : calls()) CHECK (c.rfind ("editor", 0) != 0);
    CHECK (std::count_if (calls().begin(), calls().end(), [] (auto& c) { return c.rfind ("destroy region", 0) == 0; }) == 3);
}

#endif
