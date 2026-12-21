// Kalibre's own ARA document model, as a host keeps it (0199 layer 7, piece 5c,
// step 8), on ARA's own host library. TestAraModel.cpp holds it to the kept
// answers, call for call, on a document that writes down what it's asked.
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
// structSize given in order.
#if defined (__clang__) || defined (__GNUC__)
 #pragma GCC diagnostic push
 #pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
template <typename Obj, typename Member, typename... Ts>
Obj sizedUpTo (Member Obj::* member, Ts&&... ts)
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
// the same size, both ways, by its bytes. Add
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
// first guard begins editing, the last one ends it (counted for every document
// at once, under one lock).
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
// Kalibre's hold on one object in the plug-in's document: the plug-in's ref of it, taken
// out of the document (in an edit) when this goes. Each kind below is one, its own
// `destroy` the call that takes it out.
template <typename Kind, typename Ref>
class InDocument
{
public:
    using Ptr = Ref;

    InDocument (ARA::Host::DocumentController& dc, Ptr ptr) noexcept : ref (ptr, TakeOut { dc }) {}

    auto& getDocumentController() const { return ref.get_deleter().document; }
    Ptr getPluginRef() const { return ref.get(); }

private:
    struct TakeOut
    {
        void operator() (Ptr ptr) const noexcept
        {
            const EditGuard guard (document);
            Kind::destroy (document, ptr);
        }
        ARA::Host::DocumentController& document;
    };
    std::unique_ptr<std::remove_pointer_t<Ptr>, TakeOut> ref;
};

//==============================================================================
// A recording (ARA's audio source), made in an edit.
class AudioSource : public InDocument<AudioSource, ARA::ARAAudioSourceRef>
{
public:
    static auto getEmptyProperties() { return sizedUpTo (&ARA::ARAAudioSourceProperties::merits64BitSamples); }

    AudioSource (ARA::ARAAudioSourceHostRef, ARA::Host::DocumentController&, const ARA::ARAAudioSourceProperties&);

    void update (const ARA::ARAAudioSourceProperties&);
    void enableAudioSourceSamplesAccess (bool);

    static void destroy (ARA::Host::DocumentController&, Ptr);
};

// What the plug-in does to a recording (ARA's audio modification), made in an edit.
class AudioModification : public InDocument<AudioModification, ARA::ARAAudioModificationRef>
{
public:
    static auto getEmptyProperties() { return sizedUpTo (&ARA::ARAAudioModificationProperties::persistentID); }

    AudioModification (ARA::ARAAudioModificationHostRef, ARA::Host::DocumentController&, AudioSource&,
                       const ARA::ARAAudioModificationProperties&);

    void update (const ARA::ARAAudioModificationProperties&);
    auto& getAudioSource() const { return source; }

    static void destroy (ARA::Host::DocumentController&, Ptr);

private:
    AudioSource& source;
};

// A region and the lists of regions given to renderers each keep the other, and each is
// told to forget the other when it goes first.
struct GoneListener
{
    virtual ~GoneListener() = default;
    virtual void forget (GoneListener& other) noexcept = 0;
};

// A stretch of a modification played on the timeline (ARA's playback region), made
// in an edit. When it goes, every renderer it was given takes it out first.
class PlaybackRegion
{
public:
    static auto getEmptyProperties() { return sizedUpTo (&ARA::ARAPlaybackRegionProperties::color); }

    PlaybackRegion (ARA::ARAPlaybackRegionHostRef, ARA::Host::DocumentController&, AudioModification&,
                    const ARA::ARAPlaybackRegionProperties&);
    ~PlaybackRegion();

    void update (const ARA::ARAPlaybackRegionProperties&);
    void addListener (GoneListener&);
    AudioModification& getAudioModification() const;
    ARA::ARAPlaybackRegionRef getPluginRef() const noexcept;
    GoneListener& goneListener() const noexcept;

private:
    class Kept;
    std::unique_ptr<Kept> kept;
};

// The song's tempo and bars (ARA's musical context), made in an edit.
class MusicalContext : public InDocument<MusicalContext, ARA::ARAMusicalContextRef>
{
public:
    static auto getEmptyProperties() { return sizedUpTo (&ARA::ARAMusicalContextProperties::color); }

    MusicalContext (ARA::ARAMusicalContextHostRef, ARA::Host::DocumentController&, const ARA::ARAMusicalContextProperties&);

    void update (const ARA::ARAMusicalContextProperties&);

    static void destroy (ARA::Host::DocumentController&, Ptr);
};

// A track's regions (ARA's region sequence), made in an edit.
class RegionSequence : public InDocument<RegionSequence, ARA::ARARegionSequenceRef>
{
public:
    static auto getEmptyProperties() { return sizedUpTo (&ARA::ARARegionSequenceProperties::color); }

    RegionSequence (ARA::ARARegionSequenceHostRef, ARA::Host::DocumentController&, const ARA::ARARegionSequenceProperties&);

    void update (const ARA::ARARegionSequenceProperties&);

    static void destroy (ARA::Host::DocumentController&, Ptr);
};

//==============================================================================
// The regions given to one of a plug-in's renderers. A region added is given to the
// renderer (when there is one); taken out by remove, by the region going, or by this
// going, whichever is first. Regions are added and removed while the plug-in is stopped,
// as ARA asks.
template <typename RendererRef, typename Interface>
class RegionsGiven
{
public:
    RegionsGiven() = default;
    RegionsGiven (RendererRef renderer, const Interface* calls) : held (std::make_unique<Held> (renderer, calls)) {}

    void add (PlaybackRegion& region) { held->add (region); }
    void remove (PlaybackRegion& region) { held->takeOut (region.goneListener()); }
    bool isValid() { return held->isValid(); }

private:
    class Held : private GoneListener
    {
    public:
        Held (RendererRef r, const Interface* c) : renderer (r), calls (c) {}
        Held (const Held&) = delete;
        Held& operator= (const Held&) = delete;

        // Every region still held taken out, the first in the list each time until none
        // are left (a walk along the list would break as it's taken from: two or more
        // crashed, TestAraModel.cpp).
        ~Held() override
        {
            while (! regions.empty())
                takeOut (*regions.begin()->first);
        }

        bool isValid() { return renderer != nullptr && calls != nullptr; }

        void add (PlaybackRegion& region)
        {
            if (isValid()) calls->addPlaybackRegion (renderer, region.getPluginRef());
            regions.emplace (&region.goneListener(), region.getPluginRef());
            region.addListener (*this);
        }

        // The region forgets this list, then this list it.
        void takeOut (GoneListener& region) noexcept
        {
            region.forget (*this);
            forget (region);
        }

    private:
        // A region gone (or taken out): the renderer told, if it has it.
        void forget (GoneListener& region) noexcept override
        {
            const auto it = regions.find (&region);
            if (it == regions.end()) return;
            if (isValid()) calls->removePlaybackRegion (renderer, it->second);
            regions.erase (it);
        }

        RendererRef renderer = nullptr;
        const Interface* calls = nullptr;
        std::map<GoneListener*, ARA::ARAPlaybackRegionRef> regions;
    };

    std::unique_ptr<Held> held;
};

using PlaybackRendererInterface = RegionsGiven<ARA::ARAPlaybackRendererRef, ARA::ARAPlaybackRendererInterface>;
using EditorRendererInterface   = RegionsGiven<ARA::ARAEditorRendererRef,   ARA::ARAEditorRendererInterface>;

// A plug-in joined to a document (ARA's plug-in extension instance), and its renderers.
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
// what changed and asks it to play. The factory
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
    class Parts;
    std::unique_ptr<Parts> parts;
    explicit Document (std::unique_ptr<Parts>&&);
};
} // namespace kal::ara

#endif
