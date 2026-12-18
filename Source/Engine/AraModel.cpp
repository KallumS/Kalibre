// Kalibre's own ARA document model (0199 layer 7, piece 5c, step 8): JUCE's
// juce_ARAHosting.cpp (JUCE 9.0.5), ported rule for rule (AGPLv3, as JUCE's).
// AraModel.h says what it does.
#include "AraModel.h"

#if KALIBRE_HOSTS_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)

// ARA's host library, compiled once: by JUCE's ARA hosting while that's still
// built (JUCE_PLUGINHOST_ARA, for the tests until piece 8), otherwise here.
#if ! JUCE_PLUGINHOST_ARA
 #include <ARA_Library/Dispatch/ARAHostDispatch.cpp>
#endif

#include <mutex>

namespace kal::ara
{
namespace
{
// How many guards each document has: the first begins editing, the last ends it.
struct EditGuardState
{
    // True if this document had none.
    bool add (ARA::Host::DocumentController& dc)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return ++counts[&dc] == 1;
    }

    // True if this document has none left.
    bool remove (ARA::Host::DocumentController& dc)
    {
        const std::lock_guard<std::mutex> lock (mutex);
        return --counts[&dc] == 0;
    }

private:
    std::map<ARA::Host::DocumentController*, int> counts;
    std::mutex mutex;
};

EditGuardState& editGuardState()
{
    static EditGuardState state;
    return state;
}
} // namespace

EditGuard::EditGuard (ARA::Host::DocumentController& dcIn) : dc (dcIn)
{
    if (editGuardState().add (dc))
        dc.beginEditing();
}

EditGuard::~EditGuard()
{
    if (editGuardState().remove (dc))
        dc.endEditing();
}

//==============================================================================
AudioSource::AudioSource (ARA::ARAAudioSourceHostRef hostRef, ARA::Host::DocumentController& dc,
                          const ARA::ARAAudioSourceProperties& props)
    : ManagedHandle (dc, [&]
                     {
                         const EditGuard guard (dc);
                         return dc.createAudioSource (hostRef, &props);
                     }())
{
}

void AudioSource::update (const ARA::ARAAudioSourceProperties& props)
{
    const EditGuard guard (getDocumentController());
    getDocumentController().updateAudioSourceProperties (getPluginRef(), &props);
}

void AudioSource::enableAudioSourceSamplesAccess (bool x)
{
    const EditGuard guard (getDocumentController());
    getDocumentController().enableAudioSourceSamplesAccess (getPluginRef(), x);
}

void AudioSource::destroy (ARA::Host::DocumentController& dc, Ptr ptr)
{
    dc.destroyAudioSource (ptr);
}

//==============================================================================
AudioModification::AudioModification (ARA::ARAAudioModificationHostRef hostRef, ARA::Host::DocumentController& dc,
                                      AudioSource& s, const ARA::ARAAudioModificationProperties& props)
    : ManagedHandle (dc, [&]
                     {
                         const EditGuard guard (dc);
                         return dc.createAudioModification (s.getPluginRef(), hostRef, &props);
                     }()),
      source (s)
{
}

void AudioModification::update (const ARA::ARAAudioModificationProperties& props)
{
    const EditGuard guard (getDocumentController());
    getDocumentController().updateAudioModificationProperties (getPluginRef(), &props);
}

void AudioModification::destroy (ARA::Host::DocumentController& dc, Ptr ptr)
{
    dc.destroyAudioModification (ptr);
}

//==============================================================================
// The region itself, and who to tell when it goes. Its renderers are told (and
// take it out) before it leaves the document: the listeners are told in the body
// of the destructor, the handle goes after, with the bases.
class PlaybackRegion::Impl : public ManagedHandle<Impl, ARA::ARAPlaybackRegionRef>,
                             public DeletionListener
{
public:
    Impl (ARA::ARAPlaybackRegionHostRef hostRef, ARA::Host::DocumentController& dc, AudioModification& m,
          const ARA::ARAPlaybackRegionProperties& props)
        : ManagedHandle (dc, [&]
                         {
                             const EditGuard guard (dc);
                             return dc.createPlaybackRegion (m.getPluginRef(), hostRef, &props);
                         }()),
          modification (&m)
    {
    }

    ~Impl() override
    {
        for (const auto& l : listeners)
            l->removeListener (*this);
    }

    void update (const ARA::ARAPlaybackRegionProperties& props)
    {
        const EditGuard guard (getDocumentController());
        getDocumentController().updatePlaybackRegionProperties (getPluginRef(), &props);
    }

    AudioModification& getAudioModification() const { return *modification; }

    static void destroy (ARA::Host::DocumentController& dc, Ptr ptr) { dc.destroyPlaybackRegion (ptr); }

    void addListener    (DeletionListener& l)                   { listeners.insert (&l); }
    void removeListener (DeletionListener& l) noexcept override { listeners.erase (&l); }

private:
    AudioModification* modification = nullptr;
    std::unordered_set<DeletionListener*> listeners;
};

PlaybackRegion::PlaybackRegion (ARA::ARAPlaybackRegionHostRef hostRef, ARA::Host::DocumentController& dc,
                                AudioModification& m, const ARA::ARAPlaybackRegionProperties& props)
    : impl (std::make_unique<Impl> (hostRef, dc, m, props))
{
}

PlaybackRegion::~PlaybackRegion() = default;

void PlaybackRegion::update (const ARA::ARAPlaybackRegionProperties& props) { impl->update (props); }
void PlaybackRegion::addListener (DeletionListener& x) { impl->addListener (x); }
AudioModification& PlaybackRegion::getAudioModification() const { return impl->getAudioModification(); }
ARA::ARAPlaybackRegionRef PlaybackRegion::getPluginRef() const noexcept { return impl->getPluginRef(); }
DeletionListener& PlaybackRegion::getDeletionListener() const noexcept { return *impl.get(); }

//==============================================================================
MusicalContext::MusicalContext (ARA::ARAMusicalContextHostRef hostRef, ARA::Host::DocumentController& dc,
                                const ARA::ARAMusicalContextProperties& props)
    : ManagedHandle (dc, [&]
                     {
                         const EditGuard guard (dc);
                         return dc.createMusicalContext (hostRef, &props);
                     }())
{
}

void MusicalContext::update (const ARA::ARAMusicalContextProperties& props)
{
    const EditGuard guard (getDocumentController());
    getDocumentController().updateMusicalContextProperties (getPluginRef(), &props);
}

void MusicalContext::destroy (ARA::Host::DocumentController& dc, Ptr ptr)
{
    dc.destroyMusicalContext (ptr);
}

//==============================================================================
RegionSequence::RegionSequence (ARA::ARARegionSequenceHostRef hostRef, ARA::Host::DocumentController& dc,
                                const ARA::ARARegionSequenceProperties& props)
    : ManagedHandle (dc, [&]
                     {
                         const EditGuard guard (dc);
                         return dc.createRegionSequence (hostRef, &props);
                     }())
{
}

void RegionSequence::update (const ARA::ARARegionSequenceProperties& props)
{
    const EditGuard guard (getDocumentController());
    getDocumentController().updateRegionSequenceProperties (getPluginRef(), &props);
}

void RegionSequence::destroy (ARA::Host::DocumentController& dc, Ptr ptr)
{
    dc.destroyRegionSequence (ptr);
}

//==============================================================================
PlaybackRendererInterface PlugInExtensionInstance::getPlaybackRendererInterface() const
{
    if (instance != nullptr)
        return PlaybackRendererInterface (instance->playbackRendererRef, instance->playbackRendererInterface);
    return {};
}

EditorRendererInterface PlugInExtensionInstance::getEditorRendererInterface() const
{
    if (instance != nullptr)
        return EditorRendererInterface (instance->editorRendererRef, instance->editorRendererInterface);
    return {};
}

//==============================================================================
// What the document holds, in JUCE's order, so it's let go of in JUCE's order:
// the plug-in's document first, then Kalibre's side of it, the factory last.
class Document::Impl
{
public:
    Impl (std::shared_ptr<const ARA::ARAFactory> araFactoryIn,
          std::unique_ptr<ARA::Host::DocumentControllerHostInstance>&& dcHostInstanceIn,
          const ARA::ARADocumentControllerInstance* documentControllerInstance,
          std::unique_ptr<ARA::Host::AudioAccessControllerInterface>&& audioAccessControllerIn,
          std::unique_ptr<ARA::Host::ArchivingControllerInterface>&& archivingControllerIn,
          std::unique_ptr<ARA::Host::ContentAccessControllerInterface>&& contentAccessControllerIn,
          std::unique_ptr<ARA::Host::ModelUpdateControllerInterface>&& modelUpdateControllerIn,
          std::unique_ptr<ARA::Host::PlaybackControllerInterface>&& playbackControllerIn)
        : araFactory (std::move (araFactoryIn)),
          audioAccessController (std::move (audioAccessControllerIn)),
          archivingController (std::move (archivingControllerIn)),
          contentAccessController (std::move (contentAccessControllerIn)),
          modelUpdateController (std::move (modelUpdateControllerIn)),
          playbackController (std::move (playbackControllerIn)),
          dcHostInstance (std::move (dcHostInstanceIn)),
          documentController (documentControllerInstance)
    {
    }

    ~Impl()
    {
        documentController.destroyDocumentController();
    }

    static std::unique_ptr<Impl> createImpl (std::shared_ptr<const ARA::ARAFactory> araFactory,
                                             const std::string& documentName,
                                             std::unique_ptr<ARA::Host::AudioAccessControllerInterface>&& audioAccessController,
                                             std::unique_ptr<ARA::Host::ArchivingControllerInterface>&& archivingController,
                                             std::unique_ptr<ARA::Host::ContentAccessControllerInterface>&& contentAccessController,
                                             std::unique_ptr<ARA::Host::ModelUpdateControllerInterface>&& modelUpdateController,
                                             std::unique_ptr<ARA::Host::PlaybackControllerInterface>&& playbackController)
    {
        auto dcHostInstance = std::make_unique<ARA::Host::DocumentControllerHostInstance> (audioAccessController.get(),
                                                                                           archivingController.get(),
                                                                                           contentAccessController.get(),
                                                                                           modelUpdateController.get(),
                                                                                           playbackController.get());

        const auto documentProperties = sizedStruct (&ARA::ARADocumentProperties::name, documentName.c_str());

        if (auto* dci = araFactory->createDocumentControllerWithDocument (dcHostInstance.get(), &documentProperties))
            return std::make_unique<Impl> (std::move (araFactory), std::move (dcHostInstance), dci,
                                           std::move (audioAccessController), std::move (archivingController),
                                           std::move (contentAccessController), std::move (modelUpdateController),
                                           std::move (playbackController));

        return {};
    }

    ARA::Host::DocumentController& getDocumentController() { return documentController; }

private:
    std::shared_ptr<const ARA::ARAFactory> araFactory;
    std::unique_ptr<ARA::Host::AudioAccessControllerInterface>   audioAccessController;
    std::unique_ptr<ARA::Host::ArchivingControllerInterface>     archivingController;
    std::unique_ptr<ARA::Host::ContentAccessControllerInterface> contentAccessController;
    std::unique_ptr<ARA::Host::ModelUpdateControllerInterface>   modelUpdateController;
    std::unique_ptr<ARA::Host::PlaybackControllerInterface>      playbackController;
    std::unique_ptr<ARA::Host::DocumentControllerHostInstance>   dcHostInstance;
    ARA::Host::DocumentController documentController;
};

Document::Document (std::unique_ptr<Impl>&& implIn) : impl (std::move (implIn)) {}

std::unique_ptr<Document> Document::create (std::shared_ptr<const ARA::ARAFactory> factory,
                                            const std::string& documentName,
                                            std::unique_ptr<ARA::Host::AudioAccessControllerInterface> audioAccessController,
                                            std::unique_ptr<ARA::Host::ArchivingControllerInterface> archivingController,
                                            std::unique_ptr<ARA::Host::ContentAccessControllerInterface> contentAccessController,
                                            std::unique_ptr<ARA::Host::ModelUpdateControllerInterface> modelUpdateController,
                                            std::unique_ptr<ARA::Host::PlaybackControllerInterface> playbackController)
{
    if (factory == nullptr) return {};

    if (auto impl = Impl::createImpl (std::move (factory), documentName, std::move (audioAccessController),
                                      std::move (archivingController), std::move (contentAccessController),
                                      std::move (modelUpdateController), std::move (playbackController)))
        return std::unique_ptr<Document> (new Document (std::move (impl)));

    return {};
}

Document::~Document() = default;

ARA::Host::DocumentController& Document::getDocumentController() const
{
    return impl->getDocumentController();
}
} // namespace kal::ara

#endif
