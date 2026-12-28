// Sampler players' saved states (decision 0182): SINE's articulations read from its own state.
#include "Check.h"
#include "Players.h"
#include "Edit.h"

#include <nlohmann/json.hpp>
#include <string>

using namespace kal;
using namespace kal::players;

namespace
{
std::string be (std::uint32_t v)
{
    std::string s;
    for (int i = 3; i >= 0; --i) s += (char) ((v >> (8 * i)) & 0xff);
    return s;
}

// SINE's state as its VST3 gives it: "VstW", an FXB bank chunk holding the JSON, then JUCE's trailer.
std::string sineComponent (const std::string& json)
{
    const std::string trailer = std::string (8, '\0') + "JUCEPrivateData" + std::string ("\0\x01\x01", 3) + "Bypass}";
    const std::string chunk = json + trailer;
    std::string fxb = "FBCh" + be (2) + "Y355" + be (1) + be (1) + std::string (128, '\0') + be ((std::uint32_t) chunk.size()) + chunk;
    fxb = "CcnK" + be ((std::uint32_t) fxb.size()) + fxb;
    return "VstW" + be (8) + be (1) + be (0) + fxb;
}

std::string articulation (const char* id, const char* title, int key, bool poly = false)
{
    return std::string ("{") + (poly ? "\"tag\": \"poly\", " : "") + "\"id\": \"" + id + "\", \"title\": \"" + title
         + "\", \"mainOptions\": {\"switchValue\": \"" + std::to_string (key) + "\", \"switchIsRange\": \"false\"}}";
}

std::string instrument (const char* id, const char* title, int channel, int shift, const std::string& arts)
{
    return std::string ("{\"id\": \"") + id + "\", \"title\": \"" + title + "\", \"midiChannel\": \"" + std::to_string (channel)
         + "\", \"keyRangeLow\": \"36\", \"keyRangeHigh\": \"79\", \"switchType\": \"KEYSWITCH\", \"switchMode\": \"MONO\", \"ksshift\": \""
         + std::to_string (shift) + "\", \"articulations\": [" + arts + "]}";
}

std::string sineState (const std::string& instruments)
{
    const std::string json = "{\n    \"fileFormatVersion\": \"1.0\",\n    \"instanceName\": \"SINE Player\",\n    \"instruments\": [" + instruments + "]\n}\n";
    return toJuceBase64 (wrapVst3Component (sineComponent (json)));
}

const std::string celli = instrument ("747", "Celli", 1, 0,
    articulation ("sustainsL__E__G", "Sustains + LEG", 96) + "," + articulation ("staccato", "Staccato", 103) + ","
    + articulation ("legato_attack_vel", "Legato attack VEL", 112, true));

PluginRef sine()
{
    PluginRef r;
    r.format = "VST3";
    r.name = "SINE Player";
    r.manufacturer = "Orchestral Tools";
    r.isInstrument = true;
    return r;
}
} // namespace

TEST ("players: JUCE's base64 there and back, as the song keeps a plug-in's state")
{
    const std::string bytes = std::string ("VC2!\xb8\x04\x08\x00<?xml", 13) + std::string (1, '\0') + "\xff\x80 end";
    const auto text = toJuceBase64 (bytes);
    CHECK_EQ (text.substr (0, text.find ('.')), std::to_string (bytes.size()));
    CHECK_EQ (fromJuceBase64 (text), bytes);
    CHECK_EQ (fromJuceBase64 (toJuceBase64 ("")), std::string());
    CHECK (fromJuceBase64 ("not one").empty());
    CHECK (fromJuceBase64 ("12.!!").empty());
    // JUCE's own spelling (MemoryBlock::toBase64Encoding), from a song saved on the Mac:
    // a SINE state's first eight bytes.
    CHECK_EQ (toJuceBase64 (std::string ("VC2!\xb8\x04\x08\x00", 8)).substr (0, 12), std::string ("8.VMjLgfKAH."));
}

TEST ("players: a VST3 plug-in's own state out of JUCE's host wrapper, and back")
{
    const std::string mine = std::string ("plug-in bytes\0with a nul", 24);
    const auto wrapped = wrapVst3Component (mine);
    CHECK_EQ (wrapped.substr (0, 4), std::string ("VC2!"));
    CHECK_EQ (vst3Component (wrapped), mine);
    CHECK_EQ (vst3Component ("not wrapped"), std::string ("not wrapped"));
}

TEST ("players: SINE's instruments and articulations, keyswitches in its order")
{
    const auto ins = sineInstruments (fromJuceBase64 (sineState (celli)));
    CHECK_EQ (ins.size(), size_t (1));
    if (ins.empty()) return;
    CHECK_EQ (ins[0].id, std::string ("747"));
    CHECK_EQ (ins[0].title, std::string ("Celli"));
    CHECK_EQ (ins[0].keyLow, 36);
    CHECK_EQ (ins[0].articulations.size(), size_t (3));
    CHECK_EQ (ins[0].articulations[0].title, std::string ("Sustains + LEG"));
    CHECK_EQ (ins[0].articulations[0].keyswitch, 96);
    CHECK (! ins[0].articulations[0].poly);
    CHECK (ins[0].articulations[2].poly);

    // Read from the plug-in's own bytes too (as the orchestral DAW keeps them, no JUCE wrapper).
    CHECK_EQ (sineInstruments (vst3Component (fromJuceBase64 (sineState (celli)))), ins);
    CHECK (sineInstruments ("{\"something\": \"else\"}").empty());
    CHECK (sineInstruments ("").empty());
}

TEST ("players: SINE's map: one instrument plainly, several each on its channel, the shift kept")
{
    auto m = sineMap (sineInstruments (fromJuceBase64 (sineState (celli))));
    CHECK (m.has_value());
    if (! m) return;
    CHECK_EQ (m->name, std::string ("Celli (SINE)"));
    CHECK (madeBySine (*m));
    CHECK_EQ (m->articulations.size(), size_t (3));
    CHECK_EQ (m->articulations[1].name, std::string ("Staccato"));
    CHECK_EQ (m->articulations[1].keyswitch, 103);
    CHECK_EQ (m->articulations[1].channel, -1);

    const auto two = instrument ("744", "Violins I", 2, 12, articulation ("staccato", "Staccato", 31)) + "," + celli;
    m = sineMap (sineInstruments (fromJuceBase64 (sineState (two))));
    CHECK (m.has_value());
    if (! m) return;
    CHECK_EQ (m->name, std::string ("Violins I + Celli (SINE)"));
    CHECK_EQ (m->articulations[0].name, std::string ("Violins I: Staccato"));
    CHECK_EQ (m->articulations[0].keyswitch, 43);   // 31, moved an octave by the instrument's shift
    CHECK_EQ (m->articulations[0].channel, 1);      // SINE's channel 2
    CHECK_EQ (m->articulations[1].channel, 0);

    ArticulationMap mine;
    mine.name = "My Celli";
    CHECK (! madeBySine (mine));
}

TEST ("players: a SINE track's map follows its state, and leaves the musician's own alone")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Celli");
    edit::addDevice (p, t, sine(), DeviceRole::Instrument);
    CHECK (isSine (p.track (t)->devices[0].plugin));

    const auto said = followSine (p, t, sineState (celli));
    CHECK_EQ (said, std::string ("Celli's 3 articulations from SINE"));
    const auto* m = p.articulationMap (p.track (t)->articulationMap);
    CHECK (m != nullptr);
    if (m) CHECK_EQ (m->name, std::string ("Celli (SINE)"));
    CHECK (followSine (p, t, sineState (celli)).empty());   // nothing new

    // Another track with the same instrument shares the map.
    const Id t2 = edit::addTrack (p, TrackKind::Track, "Celli 2");
    followSine (p, t2, sineState (celli));
    CHECK_EQ (p.track (t2)->articulationMap, p.track (t)->articulationMap);
    CHECK_EQ (p.articulationMaps.size(), size_t (1));

    // A change of instrument in SINE: the map follows.
    const auto violins = instrument ("744", "Violins I", 1, 0, articulation ("staccato", "Staccato", 31));
    CHECK_EQ (followSine (p, t, sineState (violins)), std::string ("Violins I's 1 articulations from SINE"));
    m = p.articulationMap (p.track (t)->articulationMap);
    if (m) CHECK_EQ (m->name, std::string ("Violins I (SINE)"));

    // The musician's own map stays.
    ArticulationMap mine;
    mine.id = p.newId();
    mine.name = "My Strings";
    p.articulationMaps.push_back (mine);
    p.track (t)->articulationMap = mine.id;
    CHECK (followSine (p, t, sineState (celli)).empty());
    CHECK_EQ (p.track (t)->articulationMap, mine.id);

    // Not SINE's state: nothing.
    const Id t3 = edit::addTrack (p, TrackKind::Track, "Other");
    CHECK (followSine (p, t3, toJuceBase64 ("hsin...")).empty());
    CHECK_EQ (p.track (t3)->articulationMap, Id (0));
}

TEST ("players: a SINE state whose combined articulations lost their kind has it put back, all else as it was; one that's right is left alone (0241)")
{
    const auto art = [] (const char* tag, const char* id, bool samples)
    {
        return std::string ("{") + tag + "\"id\": \"" + id + "\", \"title\": \"T\\u00e9\", \"mainOptions\": {\"switchValue\": \"24\"}, \"dynamicsOptions\": {\"niente\": \"false\""
             + (samples ? ", \"dynamicLayers\": [{\"title\": \"pp\"}]" : "") + "}}";
    };
    const auto json = [&] (const std::string& arts) { return "{\"instanceName\": \"SINE Player\", \"instruments\": [" + instrument ("5105", "Harp", 1, 0, arts) + "]}"; };
    // As the orchestral DAW writes it (no kinds), and as SINE writes it once it's loaded that (all "single").
    for (const char* tag : { "", "\"tag\": \"single\", " })
    {
        const auto component = sineComponent (json (art (tag, "sustains", true) + ", " + art (tag, "shorts_length_cc", false)));
        for (const bool wrapped : { false, true })
        {
            const auto mended = sineMended (wrapped ? wrapVst3Component (component) : component);
            CHECK (! mended.empty());
            CHECK_EQ (mended.compare (0, 4, "VC2!") == 0, wrapped);
            const auto own = vst3Component (mended);
            const auto text = sineJson (mended);
            const auto poly = text.find ("poly");
            CHECK (poly != std::string::npos && text.find ("poly", poly + 1) == std::string::npos);   // the one alone
            CHECK (poly > text.find ("sustains"));
            auto wanted = sineInstruments (component);
            CHECK (wanted.size() == 1 && wanted.front().articulations.size() == 2);
            wanted.front().articulations.back().poly = true;   // the kind it lost, nothing else
            CHECK (sineInstruments (mended) == wanted);
            // Its bank's own sizes, and what follows the JSON.
            const auto size = [&own] (size_t at) { std::uint32_t v = 0; for (size_t i = 0; i < 4; ++i) v = v << 8 | (unsigned char) own[at + i]; return (size_t) v; };
            CHECK_EQ (size (20), own.size() - 24);
            CHECK_EQ (size (172), own.size() - 176);
            CHECK (own.ends_with (component.substr (component.find (std::string (8, '\0') + "JUCEPrivateData"))));
            CHECK (sineMended (mended).empty());   // right now
            if (wrapped) CHECK (vst3Component (mended).size() > component.size());
        }
    }
    CHECK (sineMended (sineComponent (json (art ("", "sustains", true)))).empty());
    CHECK (sineMended (sineComponent (json (articulation ("legato", "Legato", 24)))).empty());   // says nothing of its samples: not judged
    CHECK (sineMended ("").empty());
    CHECK (sineMended ("anything else").empty());
}

TEST ("players: a SINE left on a combined articulation that names no others starts on its first with samples; one that does stays (0242)")
{
    // As the orchestral DAW writes it, then as SINE saves it once 1.0.4 has put its kind back.
    const auto art = [] (const char* id, bool active, bool samples, const char* more = "")
    {
        return std::string ("{") + more + "\"id\": \"" + id + "\", \"title\": \"" + id + "\", \"active\": \"" + (active ? "true" : "false") + "\""
             + (samples ? ", \"dynamicsOptions\": {\"dynamicLayers\": [{\"title\": \"p\"}]}" : "") + "}";
    };
    const char* const bare = "\"dynamicsOptions\": {\"niente\": \"false\"}, ";
    const char* const saved = "\"tag\": \"poly\", \"subArticulations\": \"\", ";
    const char* const whole = "\"tag\": \"poly\", \"subArticulations\": [{\"id\": \"vib\"}], ";
    const char* const unsaid = "\"tag\": \"poly\", ";
    const auto state = [] (const std::string& arts) { return sineComponent ("{\"instanceName\": \"SINE Player\", \"instruments\": [" + instrument ("5520", "Flutes a2", 1, 0, arts) + "]}"); };
    const auto active = [] (const std::string& bytes)
    {
        std::string on;
        const auto j = nlohmann::json::parse (sineJson (bytes), nullptr, false);
        if (j.is_object()) for (auto& a : j["instruments"][0]["articulations"]) if (a["active"] == "true") on += a["id"].get<std::string>() + " ";
        return on;
    };
    for (const char* kind : { bare, saved })
    {
        const auto mended = sineMended (state (art ("leg", true, false, kind) + ", " + art ("soft", false, false, kind) + ", " + art ("vib", false, true) + ", " + art ("novib", false, true)));
        CHECK_EQ (active (mended), std::string ("vib "));
        CHECK (sineMended (mended).empty());   // right now
    }
    CHECK (sineMended (state (art ("leg", true, false, whole) + ", " + art ("vib", false, true))).empty());    // made of others: the musician's choice
    CHECK_EQ (active (sineMended (state (art ("leg", true, false, "\"subArticulations\": [{\"id\": \"vib\"}], \"dynamicsOptions\": {}, ") + ", " + art ("vib", false, true)))), std::string ("leg "));   // its kind lost, not what it's made of
    CHECK (sineMended (state (art ("leg", true, false, unsaid) + ", " + art ("vib", false, true))).empty());   // not known to be empty
    CHECK (sineMended (state (art ("leg", false, false, saved) + ", " + art ("vib", true, true))).empty());    // on one with samples
    CHECK (sineMended (state (art ("leg", true, false, saved))).empty());                                      // nothing to go to
    // Its first with samples switched off in SINE: the next.
    CHECK_EQ (active (sineMended (state (art ("leg", true, false, saved) + ", " + art ("vib", false, true, "\"enabled\": \"false\", ") + ", " + art ("novib", false, true)))), std::string ("novib "));
}

TEST ("players: a SINE with no instrument is told from one that has some, and from what isn't SINE's (0241)")
{
    CHECK (sineEmpty (wrapVst3Component (sineComponent ("{\"fileFormatVersion\": \"1.0\", \"instanceName\": \"SINE Player\", \"preloader\": {}}"))));
    CHECK (sineEmpty (sineComponent ("{\"instanceName\": \"SINE Player\", \"instruments\": []}")));
    CHECK (! sineEmpty (sineComponent ("{\"instanceName\": \"SINE Player\", \"instruments\": [" + instrument ("1", "Harp", 1, 0, articulation ("a", "A", 24)) + "]}")));
    CHECK (! sineEmpty ("anything else"));
    CHECK (! sineEmpty (""));
}
