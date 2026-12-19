// Kalibre's own ARA document model, as a host keeps it (0199 layer 7, piece 5c,
// step 8): JUCE's ARA host model (juce_ARAHosting, JUCE 9.0.5: ARAEditGuard,
// ARAHostModel, ARAHostDocumentController), ported rule for rule onto ARA's own
// host library (AGPLv3, as JUCE's). TestAraModel.cpp holds it to JUCE's, call for
// call, on a document that writes down what it's asked.
//
// Each object here is made in the plug-in's document as it's made, and taken out
// of it as it goes. Each change puts the document in its editable state, and only
// once however deeply changes are nested (EditGuard): put a guard round several to
// make them one edit. A region given to a renderer is taken from that renderer
// when either goes first.
#pragma once

#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX

#if KALIBRE_HOSTS_ARA && (KF_MAC || KF_WINDOWS || KF_LINUX)

#include <ARA_API/ARAInterface.h>
#include <ARA_Library/Dispatch/ARAHostDispatch.h>

#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_set>
#include <utility>

namespace kal::ara
{
//==============================================================================
// An ARA struct sized as this SDK has it up to and including `member` (ARA's
// structSize, which tells a plug-in which fields it was given), the fields after
// structSize given in order (JUCE's makeARASizedStruct).
#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
template <typename Obj, typename Member, typename... Ts>
Obj sizedStruct (Member Obj::* member, Ts&&... ts)
{
    const Obj measured {};
    const auto upTo = (std::uintptr_t) (reinterpret_cast<const char*> (&(measured.*member)) - reinterpret_cast<const char*> (&measured));
    return { (ARA::ARASize) (upTo + sizeof (Member)), std::forward<Ts> (ts)... };
}
#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic pop
#endif

//==============================================================================
// Between something of Kalibre's (a pointer, a number) and an ARA host reference of
// the same size, both ways, by its bytes (JUCE's ConversionFunctions). Add
// `using Converter = ConversionFunctions<ThisType*, ARA::ARAxxxHostRef>;` to a type.
template <typename A, typename B>
struct ConversionFunctions
{
    static_assert (sizeof (A) <= sizeof (B), "It is only possible to convert between types of the same size");
    static B toHostRef (A value) { B b {}; std::memcpy (&b, &value, sizeof (A)); return b; }
    static A fromHostRef (B value) { A a {}; std::memcpy (&a, &value, sizeof (A)); return a; }
};

//==============================================================================
// The document in its editable state for as long as any guard of it lives: the
// first guard begins editing, the last one ends it (JUCE's ARAEditGuard; counted
// for every document at once, under one lock, as JUCE's is).
class EditGuard
{
public:
    explicit EditGuard (ARA::Host::DocumentController&);
    ~EditGuard();
    EditGuard (const EditGuard&) = delete;
    EditGuard& operator= (const EditGuard&) = delete;

private:
    ARA::Host::DocumentController& dc;
};

//==============================================================================
// One object in the plug-in's document, taken out of it (in an edit) when this
// goes (JUCE's ManagedARAHandle). Used through the classes below.
template <typename Base, typename PtrIn>
class ManagedHandle
{
public:
    using Ptr = PtrIn;

    ManagedHandle (ARA::Host::DocumentController& dc, Ptr ptr) noexcept
        : handle (ptr, Deleter { dc }) {}

    auto& getDocumentController() const { return handle.get_deleter().documentController; }
    Ptr getPluginRef() const { return handle.get(); }

private:
    struct Deleter
    {
        void operator() (Ptr ptr) const noexcept
        {
            const EditGuard guard (documentController);
            Base::destroy (documentController, ptr);
        }

        ARA::Host::DocumentController& documentController;
    };

    std::unique_ptr<std::remove_pointer_t<Ptr>, Deleter> handle;
};

//==============================================================================
// A recording (ARA's audio source), made in an edit.
class AudioSource : public ManagedHandle<AudioSource, ARA::ARAAudioSourceRef>
{
public:
    static auto getEmptyProperties() { return sizedStruct (&ARA::ARAAudioSourceProperties::merits64BitSamples); }

    AudioSource (ARA::ARAAudioSourceHostRef, ARA::Host::DocumentController&, const ARA::ARAAudioSourceProperties&);

    void update (const ARA::ARAAudioSourceProperties&);
    void enableAudioSourceSamplesAccess (bool);

    static void destroy (ARA::Host::DocumentController&, Ptr);
};

// What the plug-in does to a recording (ARA's audio modification), made in an edit.
class AudioModification : public ManagedHandle<AudioModification, ARA::ARAAudioModificationRef>
{
public:
    static auto getEmptyProperties() { return sizedStruct (&ARA::ARAAudioModificationProperties::persistentID); }

    AudioModification (ARA::ARAAudioModificationHostRef, ARA::Host::DocumentController&, AudioSource&,
                       const ARA::ARAAudioModificationProperties&);

    void update (const ARA::ARAAudioModificationProperties&);
    auto& getAudioSource() const { return source; }

    static void destroy (ARA::Host::DocumentController&, Ptr);

private:
    AudioSource& source;
};

// Told when a region goes (JUCE's DeletionListener): how a renderer's list of
// regions hears of it.
struct DeletionListener
{
    virtual ~DeletionListener() = default;
    virtual void removeListener (DeletionListener& other) noexcept = 0;
};

// A stretch of a modification played on the timeline (ARA's playback region), made
// in an edit. When it goes, every renderer it was given takes it out first.
class PlaybackRegion
{
public:
    static auto getEmptyProperties() { return sizedStruct (&ARA::ARAPlaybackRegionProperties::color); }

    PlaybackRegion (ARA::ARAPlaybackRegionHostRef, ARA::Host::DocumentController&, AudioModification&,
                    const ARA::ARAPlaybackRegionProperties&);
    ~PlaybackRegion();

    void update (const ARA::ARAPlaybackRegionProperties&);
    void addListener (DeletionListener&);
    AudioModification& getAudioModification() const;
    ARA::ARAPlaybackRegionRef getPluginRef() const noexcept;
    DeletionListener& getDeletionListener() const noexcept;

private:
    class Impl;
    std::unique_ptr<Impl> impl;
};

// The song's tempo and bars (ARA's musical context), made in an edit.
class MusicalContext : public ManagedHandle<MusicalContext, ARA::ARAMusicalContextRef>
{
public:
    static auto getEmptyProperties() { return sizedStruct (&ARA::ARAMusicalContextProperties::color); }

    MusicalContext (ARA::ARAMusicalContextHostRef, ARA::Host::DocumentController&, const ARA::ARAMusicalContextProperties&);

    void update (const ARA::ARAMusicalContextProperties&);

    static void destroy (ARA::Host::DocumentController&, Ptr);
};

// A track's regions (ARA's region sequence), made in an edit.
class RegionSequence : public ManagedHandle<RegionSequence, ARA::ARARegionSequenceRef>
{
public:
    static auto getEmptyProperties() { return sizedStruct (&ARA::ARARegionSequenceProperties::color); }

    RegionSequence (ARA::ARARegionSequenceHostRef, ARA::Host::DocumentController&, const ARA::ARARegionSequenceProperties&);

    void update (const ARA::ARARegionSequenceProperties&);

    static void destroy (ARA::Host::DocumentController&, Ptr);
};

//==============================================================================
// The regions given to one of a plug-in's renderers (JUCE's PlaybackRegionRegistry).
// A region added is given to the renderer (when there is one); taken out by
// remove, by the region going, or by this going, whichever is first. Regions are
// added and removed while the plug-in is stopped, as ARA asks.
template <typename RendererRef, typename Interface>
class PlaybackRegionRegistry
{
public:
    PlaybackRegionRegistry() = default;

    PlaybackRegionRegistry (RendererRef rendererRefIn, const Interface* interfaceIn)
        : registry (std::make_unique<Registry> (rendererRefIn, interfaceIn)) {}

    void add    (PlaybackRegion& region) { registry->add    (region); }
    void remove (PlaybackRegion& region) { registry->remove (region); }
    bool isValid() { return registry->isValid(); }

private:
    class Registry : private DeletionListener
    {
    public:
        Registry (RendererRef rendererRefIn, const Interface* interfaceIn)
            : rendererRef (rendererRefIn), rendererInterface (interfaceIn) {}

        Registry (const Registry&) = delete;
        Registry (Registry&&) noexcept = delete;
        Registry& operator= (const Registry&) = delete;
        Registry& operator= (Registry&&) noexcept = delete;

        // Each region still held is taken out, from the front until none are left. (JUCE's
        // walked its list while taking them off it, which breaks the walk: a crash with two
        // or more. TestAraModel.cpp.)
        ~Registry() override
        {
            while (! regions.empty())
                doRemoveListener (*regions.begin()->first);
        }

        bool isValid() { return rendererRef != nullptr && rendererInterface != nullptr; }

        void add (PlaybackRegion& region)
        {
            if (isValid())
                rendererInterface->addPlaybackRegion (rendererRef, region.getPluginRef());

            regions.emplace (&region.getDeletionListener(), region.getPluginRef());
            region.addListener (*this);
        }

        void remove (PlaybackRegion& region) { doRemoveListener (region.getDeletionListener()); }

    private:
        void doRemoveListener (DeletionListener& listener) noexcept
        {
            listener.removeListener (*this);
            removeListener (listener);
        }

        void removeListener (DeletionListener& listener) noexcept override
        {
            const auto it = regions.find (&listener);
            if (it == regions.end()) return;

            if (isValid())
                rendererInterface->removePlaybackRegion (rendererRef, it->second);

            regions.erase (it);
        }

        RendererRef rendererRef = nullptr;
        const Interface* rendererInterface = nullptr;
        std::map<DeletionListener*, ARA::ARAPlaybackRegionRef> regions;
    };

    std::unique_ptr<Registry> registry;
};

using PlaybackRendererInterface = PlaybackRegionRegistry<ARA::ARAPlaybackRendererRef, ARA::ARAPlaybackRendererInterface>;
using EditorRendererInterface   = PlaybackRegionRegistry<ARA::ARAEditorRendererRef,   ARA::ARAEditorRendererInterface>;

// A plug-in joined to a document (ARA's plug-in extension instance), and its
// renderers (JUCE's PlugInExtensionInstance).
class PlugInExtensionInstance final
{
public:
    PlugInExtensionInstance() = default;
    explicit PlugInExtensionInstance (const ARA::ARAPlugInExtensionInstance* instanceIn) : instance (instanceIn) {}

    PlaybackRendererInterface getPlaybackRendererInterface() const;
    EditorRendererInterface   getEditorRendererInterface() const;
    bool isValid() const noexcept { return instance != nullptr; }

private:
    const ARA::ARAPlugInExtensionInstance* instance = nullptr;
};

//==============================================================================
// The document, made by a plug-in's ARA factory, and Kalibre's side of it: how
// the plug-in reads the audio, keeps its archive, reads the tempo, tells Kalibre
// what changed and asks it to play (JUCE's ARAHostDocumentController). The factory
// is held as long as the document; a plug-in joins it with the document's ref
// (getDocumentController().getRef()).
class Document final
{
public:
    // Null when the plug-in made no document.
    static std::unique_ptr<Document> create (std::shared_ptr<const ARA::ARAFactory> factory,
                                             const std::string& documentName,
                                             std::unique_ptr<ARA::Host::AudioAccessControllerInterface> audioAccessController,
                                             std::unique_ptr<ARA::Host::ArchivingControllerInterface> archivingController,
                                             std::unique_ptr<ARA::Host::ContentAccessControllerInterface> contentAccessController = nullptr,
                                             std::unique_ptr<ARA::Host::ModelUpdateControllerInterface> modelUpdateController = nullptr,
                                             std::unique_ptr<ARA::Host::PlaybackControllerInterface> playbackController = nullptr);
    ~Document();

    ARA::Host::DocumentController& getDocumentController() const;

private:
    class Impl;
    std::unique_ptr<Impl> impl;
    explicit Document (std::unique_ptr<Impl>&&);
};
} // namespace kal::ara

#endif
