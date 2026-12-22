/*
    AraHost - ARA plug-ins such as Melodyne (decision 0028).

    An ARA plug-in doesn't wait for sound to be played into it: it reads the
    track's audio itself, analyses it, and plays it back edited. So when an
    ARA plug-in is on a track (and its ARA switch is on), Kalibre tells it
    about every audio clip on the track - the file (an audio source), the
    stretch of it the clip uses (a playback region) and where that lands on
    the timeline - and stops playing those clips itself; the plug-in plays
    them. Kalibre's tempo and time signatures are given to it too, so it can
    show bars and beats.

    What the plug-in keeps about its edits (Melodyne's notes) is stored in
    the project with the plug-in's own state, as an ARA archive.

    A plug-in played apart (decision 0192, layer 7) has its session in its
    helper: Kalibre works out the layout (AraLayout) and sends it; the
    helper reads the recordings itself and answers the plug-in's ARA calls
    there, so nothing in Kalibre waits on a plug-in's analysis or its crash.

    Built only when Kalibre is configured with KALIBRE_ARA (the ARA SDK is
    fetched then); otherwise every ARA plug-in works as an ordinary effect.
*/

#pragma once

#include "Streams.h"
#include "Model.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::plugins { class Plugin; }

namespace kal
{
class DeviceInstance;

// What an ARA document holds for one track, worked out from the song: plain
// data, so the same document can be made in a plug-in's helper (0192, layer 7).
struct AraLayout
{
    struct Tempo { double seconds = 0, quarters = 0; };
    struct Bar { int numerator = 4, denominator = 4; double quarters = 0; };
    struct Region
    {
        std::int64_t clip = 0;
        std::string file;   // the recording's whole path
        double startInModification = 0, durationInModification = 0, startInPlayback = 0, duration = 0;
    };
    std::vector<Tempo> tempos;
    std::vector<Bar> bars;
    std::string trackName;
    std::vector<Region> regions;

    void write (kf::OutputStream&) const;
    static AraLayout read (kf::InputStream&);
};

AraLayout araLayoutOf (const Project&, const Track&, const kf::File& projectFolder);

using WhilePluginStopped = std::function<void (std::function<void()>)>;

class AraSession
{
public:
    virtual ~AraSession() = default;

    // True once the plug-in has agreed to ARA and the document is made.
    virtual bool ready() const = 0;

    // Makes the document match the track's audio clips (message thread), when they've changed.
    // `whilePluginStopped` runs a change with the plug-in unprepared, as ARA asks.
    void update (const Project&, const Track&, const kf::File& projectFolder, const WhilePluginStopped&);

    // The document made to hold `layout` (what update does once it has worked it out).
    virtual void apply (const AraLayout&, const WhilePluginStopped&) = 0;

    // The plug-in's ARA archive (base64), for saving with the project.
    virtual std::string archive() = 0;

    // How many times the plug-in has told Kalibre something changed (its analysis,
    // its content): it tells Kalibre when Kalibre asks for its news, several times a second.
    virtual int heard() const = 0;

    // Its plug-in is about to go for good (stopped just before): what it holds of the song is
    // taken out of it, and nothing's asked of it again. True when the document can wait until the
    // plug-in's gone, as it should: ARA lets a document go first, but Dreamtonics' two crash in a
    // message of their own if it does (UAT 22 December). False (a plug-in apart's, in its helper):
    // to be ended now, before it.
    virtual bool leavePlugin() { return false; }

private:
    std::string applied;   // the layout last applied, as bytes
};

bool araAvailable();

// Starts ARA with a device whose plug-in offers it. `archive` restores its edits;
// `onReady` is called on the message thread when the document exists. The plug-in
// is joined to it while stopped (`whilePluginStopped`, if it's playing), as ARA asks.
// A plug-in apart (PluginApart) gets its session in its helper (0192, layer 7); one
// Kalibre hosts itself, from its own ARA factory (0199 layer 7, piece 5c, step 5).
std::unique_ptr<AraSession> startAra (DeviceInstance&, const std::string& archive, std::function<void()> onReady,
                                      WhilePluginStopped whilePluginStopped = {});
// What a plug-in gives ARA (0199 layer 7, piece 5c, step 8): its ARA factory, set up
// for use and kept for as long as it's held (given to `then`, now or later; null when
// it has none), and its joining a document with roles (ARA's plug-in extension
// instance, or null). Kalibre's own hosting's plug-in gives its own; the tests give
// JUCE's hosting's this way (Tests/App/JuceAra.h), so Kalibre needs no JUCE for it.
struct AraPlugin
{
    std::function<void (std::function<void (std::shared_ptr<const void> factory)> then)> factory;
    std::function<const void* (const void* documentController, std::uint32_t knownRoles, std::uint32_t assignedRoles)> join;
};

// The session in the plug-in's own process (the helper's, or Kalibre's): what startAra
// gives a plug-in that isn't apart.
std::unique_ptr<AraSession> startAraHere (kf::plugins::Plugin&, const std::string& archive, std::function<void()> onReady,
                                          WhilePluginStopped whilePluginStopped = {});
std::unique_ptr<AraSession> startAraHere (AraPlugin, const std::string& archive, std::function<void()> onReady,
                                          WhilePluginStopped whilePluginStopped = {});

} // namespace kal
