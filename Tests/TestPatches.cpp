// Sampler players' patches (decision 0183): the list, and the states that load one.
#include "Check.h"
#include "Patches.h"
#include "Players.h"

#include <string>

using namespace kal;
using namespace kal::patches;

namespace
{
std::string le (std::uint32_t v)
{
    std::string s;
    for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 0xff);
    return s;
}

std::string block (const std::string& tag, const std::string& body) { return tag + le ((std::uint32_t) body.size()) + body; }
std::string strnBlock (const std::string& text, std::uint32_t n) { return block ("strn", le (n) + le ((std::uint32_t) text.size()) + text); }

// An .epi as Engine's libraries hold one: an "inst" block whose first text is its configuration.
std::string epi (const std::string& config, const std::string& more)
{
    return block ("inst", std::string ("\xf5\x03", 2) + std::string (18, '\0') + strnBlock (config, 2) + more);
}

// Engine's state as its VST3 gives it, shaped as the one in the musician's song.
std::string engineFrom (const std::string& inst, const std::string& path)
{
    const std::string keys = block ("e3ed", std::string (16, '\x01')) + block ("e3hp", std::string (32, '\x02')) + block ("e3hp", std::string (32, '\x03'));
    const std::string body = std::string ("\xe8\x03\0\0", 4) + std::string (8, '\0') + inst + strnBlock (path, 0) + keys;
    const std::string trailer = std::string (8, '\0') + "JUCEPrivateData";
    return fxbAround (block ("eaep", body) + trailer, "Engt", 0x00010600, 0);
}
} // namespace

TEST ("patches: a search finds every word, anywhere, case ignored")
{
    const Patch p { Player::Kontakt, "a - GUT - Main Techniques", "Albion Solstice", "The Solstice Orchestra > The Gut Circle", "/x.nki", "" };
    CHECK (matches (p, ""));
    CHECK (matches (p, "gut albion"));
    CHECK (matches (p, "ORCHESTRA techniques"));
    CHECK (matches (p, "kontakt"));
    CHECK (! matches (p, "gut sine"));
}

TEST ("patches: a Kontakt instrument found by its track's name; several of that name told apart by the folders it's in, never guessed (0240)")
{
    auto made = [] (const char* library, const char* name, const char* file, Player who = Player::Kontakt)
    {
        Patch p;
        p.player = who;
        p.library = library;
        p.name = name;
        p.file = file;
        return p;
    };
    const std::vector<Patch> list ({ made ("Nucleus", "Nucleus - 02 Strings - Full Ens - Spiccato", "/n/spic.nki"),
                                made ("Nucleus", "00 Nucleus Designer", "/n/designer.nki"),
                                made ("LASS 3", "Basses A", "/l/a.nki"), made ("LASS 3", "Basses A", "/l/a.nki"),
                                made ("MSS", "Basses A", "/m/a.nki"),
                                made ("Twice", "Oboe", "/t/1.nki"), made ("Twice", "Oboe", "/t/2.nki"),
                                made ("Engine", "Harp", "/e/harp.epi", Player::Engine), made ("Odd", " - ", "/o/dash.nki") });
    const InstrumentNames names (list, Player::Kontakt);
    auto files = [&] (const char* track, std::vector<std::string> folders = {})
    {
        std::string out;
        for (auto& p : names.named (track, folders)) out += (out.empty() ? "" : " ") + p.file;
        return out;
    };
    CHECK_EQ (files ("Nucleus - 02 Strings - Full Ens - Spiccato"), std::string ("/n/spic.nki"));
    CHECK_EQ (files ("nucleus 02 strings  full ens. SPICCATO "), std::string ("/n/spic.nki"));
    CHECK_EQ (files ("Nucleus - 02 Strings - Full Ens"), std::string());   // part of a name isn't it
    CHECK_EQ (files ("Basses A"), std::string ("/l/a.nki /m/a.nki"));      // each file once
    CHECK_EQ (files ("Basses A", { "Basses", "mss" }), std::string ("/m/a.nki"));
    CHECK_EQ (files ("Basses A", { "Strings" }), std::string ("/l/a.nki /m/a.nki"));
    CHECK_EQ (files ("Oboe", { "Twice" }), std::string ("/t/1.nki /t/2.nki"));
    CHECK_EQ (files ("Harp"), std::string());   // another player's
    CHECK_EQ (files ("..."), std::string());
    CHECK_EQ (files (""), std::string());
}

TEST ("patches: a SINE instrument found by its track's name, by its id: two of one name are told apart by the folder, or not at all (0241)")
{
    auto made = [] (const char* library, const char* name, const char* id)
    {
        Patch p;
        p.player = Player::Sine;
        p.library = library;
        p.name = name;
        p.sineId = id;
        return p;
    };
    Patch kontakt;
    kontakt.player = Player::Kontakt;
    kontakt.name = "Timpani";
    kontakt.file = "/k/timpani.nki";
    const InstrumentNames names ({ made ("Inspire 1", "Concert Harp", "455"), made ("Inspire 1", "Strings", "1"), made ("Inspire 2", "Strings", "2"), kontakt }, Player::Sine);
    CHECK_EQ (names.named ("concert harp", {}).size(), size_t (1));
    CHECK_EQ (names.named ("concert harp", {}).front().sineId, std::string ("455"));
    CHECK_EQ (names.named ("Strings", { "Berlin" }).size(), size_t (2));
    CHECK_EQ (names.named ("Strings", { "Inspire 2" }).front().sineId, std::string ("2"));
    CHECK (names.named ("Timpani", {}).empty());   // Kontakt's
}

TEST ("patches: listed by player, library and group, each group in the order it came")
{
    std::vector<Patch> list {
        { Player::Engine, "Anvil", "Dark Era 2", "Percussion", "/a.epi", "" },
        { Player::Kontakt, "b", "Albion", "", "/b.nki", "" },
        { Player::Sine, "Violins I", "Berlin Symphonic Strings", "", "", "744" },
        { Player::Sine, "Celli", "Berlin Symphonic Strings", "", "", "747" },
        { Player::Sine, "Horn", "Berlin Brass", "", "", "1" },
    };
    sort (list);
    CHECK_EQ (list[0].name, std::string ("Horn"));
    CHECK_EQ (list[1].name, std::string ("Violins I"));   // SINE's order, not A to Z
    CHECK_EQ (list[2].name, std::string ("Celli"));
    CHECK_EQ (list[3].name, std::string ("b"));
    CHECK_EQ (list[4].name, std::string ("Anvil"));
}

TEST ("patches: Engine's libraries from its own list, contents.json, so no folders are searched (0187)")
{
    // As Engine Player keeps it on the musician's Mac (Preferences/Engine Audio/Engine Player).
    const std::string json = R"({
	"content": [
{ "type": "product", "name": "Wooden Melodica", "location": "\/Volumes\/Music\/ET\/Accordions 2 - Wooden Melodica Library", "active": true, "missing": true },
{ "type": "package", "name": "Wooden Melodica", "location": "\/Volumes\/Music\/ET\/Accordions 2 - Wooden Melodica Library\/contents\/Wooden Melodica Audio.data", "active": true },
{ "type": "product", "name": "Dark Era 2", "location": "\/Volumes\/Music\/ET\/Dark Era 2 Library", "active": true, "missing": false },
{ "type": "product", "name": "Turned Off", "location": "\/Volumes\/Music\/ET\/Off Library", "active": false },
{ "type": "product", "name": "Nowhere", "location": null, "active": true }
	]
})";
    const auto found = engineLibraries (json);
    CHECK_EQ (found.size(), (size_t) 2);
    if (found.size() == 2)
    {
        CHECK_EQ (found[0], std::string ("/Volumes/Music/ET/Accordions 2 - Wooden Melodica Library"));
        CHECK_EQ (found[1], std::string ("/Volumes/Music/ET/Dark Era 2 Library"));
    }
    CHECK (engineLibraries ("not json").empty());
    CHECK (engineLibraries ("{\"content\": 3}").empty());
}

TEST ("patches: SINE's state names the instrument by its id, in SINE's own shape")
{
    const auto state = sineState ("744", "Violins \"I\"");
    CHECK_EQ (state.substr (0, 4), std::string ("VstW"));
    CHECK_EQ (state.substr (16, 4), std::string ("CcnK"));
    CHECK_EQ (state.substr (24, 4), std::string ("FBCh"));
    CHECK_EQ (state.substr (32, 4), std::string ("D355"));
    // Read back as Kalibre reads SINE's own states (0182).
    const auto ins = players::sineInstruments (state);
    CHECK_EQ (ins.size(), size_t (1));
    CHECK_EQ (ins[0].id, std::string ("744"));
    CHECK_EQ (ins[0].title, std::string ("Violins \"I\""));
    CHECK_EQ (ins[0].channel, 1);
    CHECK (players::sineJson (players::wrapVst3Component (state)).find ("\"744\"") != std::string::npos);
    const auto chunk = fxbChunk (state);
    CHECK (! chunk.empty() && chunk.back() == '\n' && chunk.front() == '{');
}

TEST ("patches: SINE's state holds the player's own settings, which SINE can't load without (Build 489's crash)")
{
    // SINE Player 1.4.5 crashed reading a state without its renderer or preloader settings
    // (tried on the musician's Mac, SINE alone in a small host): these are what a new SINE
    // writes, and with them it loaded Violins I, its 16 articulations and 7 mics.
    const auto json = fxbChunk (sineState ("744", "Violins I"));
    auto has = [&json] (const char* text) { return json.find (text) != std::string::npos; };
    CHECK (has ("\"renderer\":{\"prefetchPageCount\":\"256\""));
    CHECK (has ("\"sampleCachePageCount\":\"8192\""));
    CHECK (has ("\"controllerMappingRules\":[{\"inController\":\"1\",\"outController\":\"1\",\"useCustomCurve\":\"true\",\"curve\":[\"0\",\"1\","));
    CHECK (has ("{\"inController\":\"123\",\"outController\":\"123\""));
    CHECK (has ("\"preloader\":{\"preloadTime\":\"0.25\",\"lockPreloadedPages\":\"true\"}"));
    CHECK (has ("\"keyswitchOptions\":{\"ksAreaStartHighInstrument\":\"24\""));
    CHECK (has ("\"masterTune\":\"440\""));
    // Its order as SINE writes it: its own settings, then the instrument.
    CHECK (json.find ("\"preloader\"") < json.find ("\"instruments\""));
    // The instrument still read back as before.
    const auto ins = players::sineInstruments (sineState ("744", "Violins I"));
    CHECK (ins.size() == 1 && ins[0].id == "744");
}

TEST ("patches: Engine's state holds the .epi itself, its path, and the player's own settings kept")
{
    const auto anvil = epi ("engine.audio.dark.era.2/config/de2_perc_anvil.json", "anvil's zones");
    const auto bell = epi ("engine.audio.dark.era.2/config/de2_perc_bell.json", "a bell's zones, longer");
    CHECK_EQ (engineLibraryId (anvil), std::string ("engine.audio.dark.era.2"));
    CHECK (engineLibraryId ("not one").empty());

    const auto song = engineFrom (anvil, "engine.audio.dark.era.2/instruments/Percussion/Anvil.epi");
    CHECK_EQ (enginePatchPath (song), std::string ("engine.audio.dark.era.2/instruments/Percussion/Anvil.epi"));
    // The same patch again, from the song's own state, comes out as it was: nothing lost or added.
    CHECK (engineState (anvil, "engine.audio.dark.era.2/instruments/Percussion/Anvil.epi", song) == song);

    const auto made = engineState (bell, "engine.audio.dark.era.2/instruments/Percussion/Bell.epi", song);
    CHECK_EQ (enginePatchPath (made), std::string ("engine.audio.dark.era.2/instruments/Percussion/Bell.epi"));
    CHECK (made.find ("a bell's zones, longer") != std::string::npos);
    CHECK (made.find ("anvil's zones") == std::string::npos);
    CHECK (made.find (std::string (32, '\x03')) != std::string::npos);   // each key's settings kept
    CHECK (made.find ("JUCEPrivateData") != std::string::npos);
    CHECK_EQ (made.substr (0, 4), std::string ("VstW"));

    // With no other Engine state to take its settings from: the instrument and its path alone.
    const auto alone = engineState (bell, "lib/instruments/Bell.epi");
    CHECK_EQ (enginePatchPath (alone), std::string ("lib/instruments/Bell.epi"));
    CHECK (engineState ("not an epi", "x").empty());
}

TEST ("patches: a UVI soundbank's state names its preset of the same name, and Falcon's browser opens there")
{
    CHECK (uviPlayable ("BeatBox Anthology 2.ufs"));
    CHECK (! uviPlayable ("FalconResources.ufs"));
    CHECK (! uviPlayable ("TagLibrary.ufs"));
    CHECK (! uviPlayable ("notes.txt"));
    // As in the musician's song, from Falcon itself.
    CHECK_EQ (uviPresetPath ("BeatBox Anthology 2"), std::string ("$BeatBox Anthology 2.ufs/Presets/BeatBox Anthology 2.uvip"));
    const auto xml = uviXml ("Quadra - Metal & Wood", "/Volumes/Music/UVI/Quadra - Metal & Wood.ufs");
    CHECK (xml.find ("ProgramPath=\"$Quadra - Metal &amp; Wood.ufs/Presets/Quadra - Metal &amp; Wood.uvip\"") != std::string::npos);
    CHECK (xml.find ("<NeededFS Source=\"/Volumes/Music/UVI/Quadra - Metal &amp; Wood.ufs\"/>") != std::string::npos);
    CHECK (xml.find ("Value=\"$Quadra - Metal &amp; Wood.ufs/Presets/\"") != std::string::npos);
    CHECK_EQ (xml.substr (0, 6), std::string ("<UVI4>"));
    CHECK_EQ (xml.substr (xml.size() - 7), std::string ("</UVI4>"));

    const auto state = uviState (xml, "zlib bytes");
    CHECK_EQ (state.substr (32, 4), std::string ("Flcn"));
    unsigned size = 0;
    CHECK_EQ (uviCompressed (state, size), std::string ("zlib bytes"));
    CHECK_EQ (size, (unsigned) xml.size());
    CHECK (uviCompressed (sineState ("1", "x"), size).empty());
}
