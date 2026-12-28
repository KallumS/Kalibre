/*
    Players - what sampler players keep in their saved state, read and
    written without the player (decision 0182).

    A device's state is kept in the song as JUCE writes it ("525505.VMjL…",
    its own base64). A VST3 plug-in's is JUCE's host wrapper ("VC2!", then
    XML with the plug-in's part, IComponent, in the same base64).

    SINE Player (Orchestral Tools) is a VST2-style preset ("VstW", then an
    FXB, "CcnK"/"FBCh", made by its VST3 wrapper) holding JSON: each
    instrument loaded, by SINE id and title, with its articulations in order,
    each with the key that switches to it (`mainOptions.switchValue`, moved by
    the instrument's `ksshift`). That list is the track's articulation map,
    made with no file to import, as the orchestral DAW does (docs/research/ORCHESTRAL-DAW.md).

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <optional>
#include <string>
#include <vector>

namespace kal::players
{

// JUCE's base64 (MemoryBlock::toBase64Encoding: "<size>.<chars>"). Empty when it isn't one.
std::string fromJuceBase64 (const std::string& text);
std::string toJuceBase64 (const std::string& bytes);

// A VST3 plug-in's own state out of JUCE's host wrapper; the bytes as they are when not wrapped.
std::string vst3Component (const std::string& bytes);
// The other way: the plug-in's own state wrapped as JUCE's VST3 host keeps it.
std::string wrapVst3Component (const std::string& component);

//==============================================================================
// SINE Player

struct SineArticulation
{
    std::string id;        // "staccato", "sustainsL__E__G"
    std::string title;     // "Staccato", "Sustains + LEG"
    int keyswitch = -1;    // the note that switches to it, the instrument's shift included
    bool poly = false;     // a poly map (several articulations by velocity or a controller)
    bool operator== (const SineArticulation&) const = default;
};

struct SineInstrument
{
    std::string id;        // SINE's id: "744" (Berlin Symphonic Strings Violins I)
    std::string title;     // "Violins I"
    int channel = 1;       // the MIDI channel it listens on, 1-16
    int keyLow = -1, keyHigh = -1;   // the notes it plays
    std::string switchType;          // "KEYSWITCH" (every instrument seen so far)
    std::vector<SineArticulation> articulations;
    bool operator== (const SineInstrument&) const = default;
};

// SINE's JSON in its plug-in state (as the plug-in gives it, or wrapped as JUCE's VST3 host
// keeps it). Empty when it isn't SINE's.
std::string sineJson (const std::string& stateBytes);

// The instruments a SINE state holds, in order. Empty when it holds none or isn't SINE's.
std::vector<SineInstrument> sineInstruments (const std::string& stateBytes);

// A SINE state whose combined articulations ("Shorts length CC") have lost SINE's word for them,
// "poly", with it put back (0241): without it SINE takes them for ones with samples of their own,
// finds none, and the whole instrument is silent. One left on a combined articulation that says none
// of the others it's made of starts on its first with samples instead (0242). In the shape it came; empty when nothing's wrong.
std::string sineMended (const std::string& stateBytes);

// Whether it's SINE's own state, with no instrument in it.
bool sineEmpty (const std::string& stateBytes);

// The articulation map those instruments make: every articulation, in SINE's order, with its
// keyswitch; with more than one instrument, each on its own channel. Named after them, ending
// " (SINE)", which is how Kalibre knows a map SINE made. Nothing when they have no keyswitches.
std::optional<ArticulationMap> sineMap (const std::vector<SineInstrument>&);
bool madeBySine (const ArticulationMap&);

// A track whose instrument is SINE (its state as kept in the song, JUCE's base64) given the
// map SINE's state makes: the song's map of that name if it's the same, else a new one. A map
// the musician chose (one SINE didn't make) is left as it is. Says what changed, in words;
// empty when nothing did.
std::string followSine (Project&, Id track, const std::string& savedState);

// Whether a plug-in is SINE Player.
bool isSine (const PluginRef&);

} // namespace kal::players
