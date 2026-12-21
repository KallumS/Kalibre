// Kalibre's own ARA document model (0199 layer 7, piece 5c, step 8). AraModel.h says
// what it does.
#include "AraModel.h"

#if KALIBRE_HOSTS_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)

// ARA's host library, compiled here.
#include <ARA_Library/Dispatch/ARAHostDispatch.cpp>

#include <mutex>

namespace kal::ara
{
namespace
{
// How many guards each document has open, under one lock for them all.
class Editing
{
public:
    // True if it's the document's first.
    bool open (ARA::Host::DocumentController& dc)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return ++guards[&dc] == 1;
    }
    // True if it was the document's last.
    bool close (ARA::Host::DocumentController& dc)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return --guards[&dc] == 0;
    }

private:
    std::map<ARA::Host::DocumentController*, int> guards;
    std::mutex mutex;
};

Editing& editing()
{
    static Editing e;
    return e;
}

// What `make` makes in the document (the plug-in's ref of it), made in an edit.
template <typename Make>
auto madeInAnEdit (ARA::Host::DocumentController& dc, Make&& make)
{
    const EditGuard guard (dc);
    return make();
}
} // namespace

EditGuard::EditGuard (ARA::Host::DocumentController& d) : dc (d)
{
    if (editing().open (dc)) dc.beginEditing();
}

EditGuard::~EditGuard()
{
    if (editing().close (dc)) dc.endEditing();
}

//==============================================================================
AudioSource::AudioSource (ARA::ARAAudioSourceHostRef hostRef, ARA::Host::DocumentController& dc,
                          const ARA::ARAAudioSourceProperties& props)
    : InDocument (dc, madeInAnEdit (dc, [&] { return dc.createAudioSource (hostRef, &props); }))
{
}

void AudioSource::update (const ARA::ARAAudioSourceProperties& props)
{
    auto& dc = getDocumentController();
    const EditGuard guard (dc);
    dc.updateAudioSourceProperties (getPluginRef(), &props);
}

void AudioSource::enableAudioSourceSamplesAccess (bool on)
{
    auto& dc = getDocumentController();
    const EditGuard guard (dc);
    dc.enableAudioSourceSamplesAccess (getPluginRef(), on);
}

void AudioSource::destroy (ARA::Host::DocumentController& dc, Ptr ptr) { dc.destroyAudioSource (ptr); }

//==============================================================================
AudioModification::AudioModification (ARA::ARAAudioModificationHostRef hostRef, ARA::Host::DocumentController& dc,
                                      AudioSource& s, const ARA::ARAAudioModificationProperties& props)
    : InDocument (dc, madeInAnEdit (dc, [&] { return dc.createAudioModification (s.getPluginRef(), hostRef, &props); })),
      source (s)
{
}

void AudioModification::update (const ARA::ARAAudioModificationProperties& props)
{
    auto& dc = getDocumentController();
    const EditGuard guard (dc);
    dc.updateAudioModificationProperties (getPluginRef(), &props);
}

void AudioModification::destroy (ARA::Host::DocumentController& dc, Ptr ptr) { dc.destroyAudioModification (ptr); }

//==============================================================================
// The region in the document, and the lists of regions it's in. As it goes, each list
// forgets it (and its renderer is told) before it leaves the document: that's in the
// body of its destructor, and its hold on the document goes after, with its bases.
class PlaybackRegion::Kept : public InDocument<Kept, ARA::ARAPlaybackRegionRef>, public GoneListener
{
public:
    Kept (ARA::ARAPlaybackRegionHostRef hostRef, ARA::Host::DocumentController& dc, AudioModification& m,
          const ARA::ARAPlaybackRegionProperties& props)
        : InDocument (dc, madeInAnEdit (dc, [&] { return dc.createPlaybackRegion (m.getPluginRef(), hostRef, &props); })),
          modification (&m)
    {
    }

    ~Kept() override
    {
        for (auto* list : lists) list->forget (*this);
    }

    void update (const ARA::ARAPlaybackRegionProperties& props)
    {
        auto& dc = getDocumentController();
        const EditGuard guard (dc);
        dc.updatePlaybackRegionProperties (getPluginRef(), &props);
    }

    AudioModification& getAudioModification() const { return *modification; }
    static void destroy (ARA::Host::DocumentController& dc, Ptr ptr) { dc.destroyPlaybackRegion (ptr); }

    void addListener (GoneListener& list) { lists.insert (&list); }
    void forget (GoneListener& list) noexcept override { lists.erase (&list); }

private:
    AudioModification* modification = nullptr;
    std::unordered_set<GoneListener*> lists;
};

PlaybackRegion::PlaybackRegion (ARA::ARAPlaybackRegionHostRef hostRef, ARA::Host::DocumentController& dc,
                                AudioModification& m, const ARA::ARAPlaybackRegionProperties& props)
    : kept (std::make_unique<Kept> (hostRef, dc, m, props))
{
}

PlaybackRegion::~PlaybackRegion() = default;

void PlaybackRegion::update (const ARA::ARAPlaybackRegionProperties& props) { kept->update (props); }
void PlaybackRegion::addListener (GoneListener& list) { kept->addListener (list); }
AudioModification& PlaybackRegion::getAudioModification() const { return kept->getAudioModification(); }
ARA::ARAPlaybackRegionRef PlaybackRegion::getPluginRef() const noexcept { return kept->getPluginRef(); }
GoneListener& PlaybackRegion::goneListener() const noexcept { return *kept; }

//==============================================================================
MusicalContext::MusicalContext (ARA::ARAMusicalContextHostRef hostRef, ARA::Host::DocumentController& dc,
                                const ARA::ARAMusicalContextProperties& props)
    : InDocument (dc, madeInAnEdit (dc, [&] { return dc.createMusicalContext (hostRef, &props); }))
{
}

void MusicalContext::update (const ARA::ARAMusicalContextProperties& props)
{
    auto& dc = getDocumentController();
    const EditGuard guard (dc);
    dc.updateMusicalContextProperties (getPluginRef(), &props);
}

void MusicalContext::destroy (ARA::Host::DocumentController& dc, Ptr ptr) { dc.destroyMusicalContext (ptr); }

//==============================================================================
RegionSequence::RegionSequence (ARA::ARARegionSequenceHostRef hostRef, ARA::Host::DocumentController& dc,
                                const ARA::ARARegionSequenceProperties& props)
    : InDocument (dc, madeInAnEdit (dc, [&] { return dc.createRegionSequence (hostRef, &props); }))
{
}

void RegionSequence::update (const ARA::ARARegionSequenceProperties& props)
{
    auto& dc = getDocumentController();
    const EditGuard guard (dc);
    dc.updateRegionSequenceProperties (getPluginRef(), &props);
}

void RegionSequence::destroy (ARA::Host::DocumentController& dc, Ptr ptr) { dc.destroyRegionSequence (ptr); }

//==============================================================================
PlaybackRendererInterface PlugInExtensionInstance::getPlaybackRendererInterface() const
{
    if (instance == nullptr) return {};
    return { instance->playbackRendererRef, instance->playbackRendererInterface };
}

EditorRendererInterface PlugInExtensionInstance::getEditorRendererInterface() const
{
    if (instance == nullptr) return {};
    return { instance->editorRendererRef, instance->editorRendererInterface };
}

//==============================================================================
// What the document holds, in the order that lets it go right: the plug-in's document
// first (in the destructor's body), then Kalibre's side of it, the factory last (its
// members go in the reverse of the order they're listed).
class Document::Parts
{
public:
    std::shared_ptr<const ARA::ARAFactory> factory;
    std::unique_ptr<ARA::Host::AudioAccessControllerInterface> audioAccess;
    std::unique_ptr<ARA::Host::ArchivingControllerInterface> archiving;
    std::unique_ptr<ARA::Host::ContentAccessControllerInterface> contentAccess;
    std::unique_ptr<ARA::Host::ModelUpdateControllerInterface> modelUpdates;
    std::unique_ptr<ARA::Host::PlaybackControllerInterface> playback;
    std::unique_ptr<ARA::Host::DocumentControllerHostInstance> hostSide;
    ARA::Host::DocumentController controller;

    Parts (std::shared_ptr<const ARA::ARAFactory> f,
           std::unique_ptr<ARA::Host::AudioAccessControllerInterface>&& a,
           std::unique_ptr<ARA::Host::ArchivingControllerInterface>&& ar,
           std::unique_ptr<ARA::Host::ContentAccessControllerInterface>&& c,
           std::unique_ptr<ARA::Host::ModelUpdateControllerInterface>&& m,
           std::unique_ptr<ARA::Host::PlaybackControllerInterface>&& p,
           std::unique_ptr<ARA::Host::DocumentControllerHostInstance>&& h,
           const ARA::ARADocumentControllerInstance* instance)
        : factory (std::move (f)), audioAccess (std::move (a)), archiving (std::move (ar)), contentAccess (std::move (c)),
          modelUpdates (std::move (m)), playback (std::move (p)), hostSide (std::move (h)), controller (instance)
    {
    }

    ~Parts() { controller.destroyDocumentController(); }
};

Document::Document (std::unique_ptr<Parts>&& p) : parts (std::move (p)) {}

// Kalibre's side made first, then the plug-in's document with this name; none if it
// makes none.
std::unique_ptr<Document> Document::create (std::shared_ptr<const ARA::ARAFactory> factory,
                                            const std::string& documentName,
                                            std::unique_ptr<ARA::Host::AudioAccessControllerInterface> audioAccess,
                                            std::unique_ptr<ARA::Host::ArchivingControllerInterface> archiving,
                                            std::unique_ptr<ARA::Host::ContentAccessControllerInterface> contentAccess,
                                            std::unique_ptr<ARA::Host::ModelUpdateControllerInterface> modelUpdates,
                                            std::unique_ptr<ARA::Host::PlaybackControllerInterface> playback)
{
    if (factory == nullptr) return {};
    auto hostSide = std::make_unique<ARA::Host::DocumentControllerHostInstance> (audioAccess.get(), archiving.get(), contentAccess.get(),
                                                                                 modelUpdates.get(), playback.get());
    const auto properties = sizedUpTo (&ARA::ARADocumentProperties::name, documentName.c_str());
    auto* instance = factory->createDocumentControllerWithDocument (hostSide.get(), &properties);
    if (instance == nullptr) return {};
    return std::unique_ptr<Document> (new Document (std::make_unique<Parts> (std::move (factory), std::move (audioAccess), std::move (archiving),
                                                                             std::move (contentAccess), std::move (modelUpdates),
                                                                             std::move (playback), std::move (hostSide), instance)));
}

Document::~Document() = default;

ARA::Host::DocumentController& Document::getDocumentController() const { return parts->controller; }
} // namespace kal::ara

#endif
