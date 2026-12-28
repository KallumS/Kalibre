#include "Patches.h"
#include "JsonText.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>
#include <sstream>
#include <tuple>

namespace kal::patches
{

namespace
{
std::uint32_t be32 (const std::string& b, size_t at)
{
    if (at + 4 > b.size()) return 0;
    return (std::uint32_t) (unsigned char) b[at] << 24 | (std::uint32_t) (unsigned char) b[at + 1] << 16
         | (std::uint32_t) (unsigned char) b[at + 2] << 8 | (std::uint32_t) (unsigned char) b[at + 3];
}

std::uint32_t le32 (const std::string& b, size_t at)
{
    if (at + 4 > b.size()) return 0;
    return (std::uint32_t) (unsigned char) b[at] | (std::uint32_t) (unsigned char) b[at + 1] << 8
         | (std::uint32_t) (unsigned char) b[at + 2] << 16 | (std::uint32_t) (unsigned char) b[at + 3] << 24;
}

std::string be (std::uint32_t v)
{
    std::string s;
    for (int i = 3; i >= 0; --i) s += (char) ((v >> (8 * i)) & 0xff);
    return s;
}

std::string le (std::uint32_t v)
{
    std::string s;
    for (int i = 0; i < 4; ++i) s += (char) ((v >> (8 * i)) & 0xff);
    return s;
}

std::string lower (std::string s)
{
    for (auto& ch : s) ch = (char) std::tolower ((unsigned char) ch);
    return s;
}

// Engine's blocks: a four-letter tag, the size (little-endian), then that many bytes.
struct Block { std::string tag; size_t from = 0, size = 0; };

std::vector<Block> blocks (const std::string& b, size_t from, size_t end)
{
    std::vector<Block> out;
    while (from + 8 <= end)
    {
        const size_t size = le32 (b, from + 4);
        if (from + 8 + size > end) break;
        out.push_back ({ b.substr (from, 4), from, 8 + size });
        from += 8 + size;
    }
    return out;
}

// Engine's string block: "strn", its size, a number, the length, the text.
std::string strn (const std::string& text, std::uint32_t number)
{
    const std::string body = le (number) + le ((std::uint32_t) text.size()) + text;
    return "strn" + le ((std::uint32_t) body.size()) + body;
}

std::string strnText (const std::string& b, size_t at)
{
    if (b.compare (at, 4, "strn") != 0) return {};
    const auto size = le32 (b, at + 4), length = le32 (b, at + 12);
    if (length + 8 > size || at + 16 + length > b.size()) return {};
    return b.substr (at + 16, length);
}

const std::string engineId = "Engt";
constexpr unsigned engineVersion = 0x00010600;   // as Engine Player 2 writes it
const std::string eaepHeader = std::string ("\xe8\x03\0\0", 4) + std::string (8, '\0');
} // namespace

const char* playerName (Player p)
{
    switch (p)
    {
        case Player::Sine: return "SINE Player";
        case Player::Kontakt: return "Kontakt";
        case Player::Engine: return "Engine Player";
        case Player::Uvi: return "UVI";
    }
    return "";
}

bool matches (const Patch& p, const std::string& search)
{
    const auto all = lower (p.name + " " + p.library + " " + p.group + " " + playerName (p.player) + " " + p.developer);
    std::istringstream words (lower (search));
    std::string w;
    while (words >> w)
        if (all.find (w) == std::string::npos) return false;
    return true;
}

// Letters and numbers alone, a space for whatever's between them; bytes past ASCII as they are.
static std::string bareName (const std::string& name)
{
    std::string out;
    for (const char ch : lower (name))
    {
        const auto u = (unsigned char) ch;
        if (u >= 0x80 || (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9')) out += ch;
        else if (! out.empty() && out.back() != ' ') out += ' ';
    }
    while (! out.empty() && out.back() == ' ') out.pop_back();
    return out;
}

InstrumentNames::InstrumentNames (std::vector<Patch> all, Player player)
{
    for (auto& p : all)
    {
        if (p.player != player || (p.file.empty() && p.sineId.empty())) continue;
        auto& same = byName[bareName (p.name)];
        if (std::none_of (same.begin(), same.end(), [&] (const Patch& o) { return o.file == p.file && o.sineId == p.sineId; })) same.push_back (std::move (p));
    }
}

std::vector<Patch> InstrumentNames::named (const std::string& track, const std::vector<std::string>& folders) const
{
    const auto name = bareName (track);
    const auto it = byName.find (name);
    if (name.empty() || it == byName.end()) return {};
    if (it->second.size() > 1)
        for (auto& folder : folders)
        {
            std::vector<Patch> there;
            for (auto& p : it->second) if (bareName (p.library) == bareName (folder)) there.push_back (p);
            if (there.size() == 1) return there;
            if (! there.empty()) break;
        }
    return it->second;
}

std::string developerFromPath (const std::string& path)
{
    std::vector<std::string> parts;
    std::string part;
    for (char ch : path)
    {
        if (ch == '/' || ch == '\\') { if (! part.empty()) parts.push_back (part); part.clear(); }
        else part += ch;
    }
    if (! part.empty()) parts.push_back (part);
    // The folder at the top of the drive, with at least the library's own folder and the file under it.
    size_t at = 0;
    if (parts.size() >= 2 && parts[0] == "Volumes") at = 2;                              // a Mac's other drives
    else if (! parts.empty() && parts[0].size() == 2 && parts[0][1] == ':'
             && std::tolower ((unsigned char) parts[0][0]) != 'c') at = 1;              // a Windows drive, not the system's
    else return {};
    if (parts.size() < at + 3) return {};
    // Not a maker's name when every word of it only says it holds libraries ("Kontakt Libraries").
    static const std::set<std::string> place { "kontakt", "library", "libraries", "sample", "samples", "content", "instruments",
                                               "sounds", "sound", "music", "vst", "vsti", "plugins", "plug-ins", "my", "all",
                                               "sampler", "engine", "sine", "uvi", "falcon", "player", "players", "audio", "data", "&", "and" };
    const auto& folder = parts[at];
    std::istringstream words (lower (folder));
    std::string w;
    bool someName = false;
    while (words >> w) someName |= place.count (w) == 0;
    return someName ? folder : std::string();
}

std::vector<std::string> engineLibraries (const std::string& text)
{
    std::vector<std::string> out;
    try
    {
        const auto j = nlohmann::json::parse (text);
        if (! j.is_object() || ! j.contains ("content") || ! j["content"].is_array()) return {};
        for (auto& c : j["content"])
        {
            if (! c.is_object() || c.value ("type", std::string()) != "product") continue;
            if (c.contains ("active") && c["active"].is_boolean() && ! c["active"].get<bool>()) continue;
            if (! c.contains ("location") || ! c["location"].is_string()) continue;
            const auto where = c["location"].get<std::string>();
            if (! where.empty() && std::find (out.begin(), out.end(), where) == out.end()) out.push_back (where);
        }
    }
    catch (...) { return {}; }
    return out;
}

std::string developerOf (const Patch& p)
{
    if (! p.developer.empty()) return p.developer;
    if (p.player == Player::Sine) return "Orchestral Tools";
    if (p.player == Player::Uvi) return "UVI";
    if (auto d = developerFromPath (p.file); ! d.empty()) return d;
    if (p.player == Player::Engine) return "Best Service";
    return {};
}

void sort (std::vector<Patch>& list)
{
    // Within a group the order given is kept: SINE's own (Violins I, Violins II, Violas...).
    auto key = [] (const Patch& p) { return std::tuple ((int) p.player, lower (p.library), lower (p.group)); };
    std::stable_sort (list.begin(), list.end(), [&] (const Patch& a, const Patch& b) { return key (a) < key (b); });
}

//==============================================================================
std::string fxbChunk (const std::string& b)
{
    size_t at = 0;
    if (b.compare (0, 4, "VstW") == 0) at = 8 + be32 (b, 4);
    if (b.size() < at + 160 || b.compare (at, 4, "CcnK") != 0 || b.compare (at + 8, 4, "FBCh") != 0) return {};
    const size_t size = be32 (b, at + 156);
    if (at + 160 + size > b.size()) return {};
    return b.substr (at + 160, size);
}

std::string fxbAround (const std::string& chunk, const std::string& fxId, unsigned fxVersion, unsigned programs)
{
    std::string fxb = "FBCh" + be (2) + (fxId + "    ").substr (0, 4) + be (fxVersion) + be (programs)
                    + std::string (128, '\0') + be ((std::uint32_t) chunk.size()) + chunk;
    fxb = "CcnK" + be ((std::uint32_t) fxb.size()) + fxb;
    return "VstW" + be (8) + be (1) + be (0) + fxb;
}

std::string sineState (const std::string& sineId, const std::string& title)
{
    // SINE writes every value as text; an instrument named by its id is all it needs to load it,
    // with the player's own settings around it. Without its renderer's or preloader's, SINE 1.4.5
    // crashes (Build 489's crash report; tried with SINE alone on the musician's Mac): these are
    // what a new SINE writes, in its order.
    nlohmann::ordered_json j;
    j["fileFormatVersion"] = "1.0";
    j["instanceName"] = "SINE Player";
    j["dynamicXFadeCC"] = "11";
    j["velCCXFade"] = "1";
    j["disableExpressionCC"] = "false";
    j["masterTune"] = "440";
    j["masterTempo"] = "120";
    j["syncToHost"] = "true";
    j["keyswitchOptions"] = { { "ksAreaStartHighInstrument", "24" }, { "ksAreaStartLowInstrument", "96" },
                              { "ksAltRelease", "23" }, { "ksAutoSustainMute", "21" } };
    nlohmann::ordered_json renderer;
    renderer["prefetchPageCount"] = "256";
    renderer["latencyBufferCount"] = "1";
    renderer["readerCachePageCount"] = "256";
    renderer["readerCachePageSize"] = "4096";
    renderer["sampleCachePageCount"] = "8192";
    // Each controller passed through as it comes (a straight curve), CC3 to CC4 as SINE does.
    nlohmann::ordered_json straight = nlohmann::ordered_json::array();
    for (int v = 0; v < 128; ++v) straight.push_back (std::to_string (v));
    nlohmann::ordered_json rules = nlohmann::ordered_json::array();
    for (auto [in, out] : { std::pair (1, 1), { 3, 4 }, { 7, 7 }, { 10, 10 }, { 11, 11 }, { 14, 14 }, { 20, 20 },
                            { 30, 30 }, { 64, 64 }, { 66, 66 }, { 70, 70 }, { 93, 93 }, { 123, 123 } })
    {
        nlohmann::ordered_json rule;
        rule["inController"] = std::to_string (in);
        rule["outController"] = std::to_string (out);
        rule["useCustomCurve"] = "true";
        rule["curve"] = straight;
        rules.push_back (rule);
    }
    renderer["controllerMappingRules"] = rules;
    j["renderer"] = renderer;
    j["preloader"] = { { "preloadTime", "0.25" }, { "lockPreloadedPages", "true" } };
    j["selectedEntry"] = { { "instrumentIndex", "0" }, { "articulationIndex", "0" } };
    nlohmann::ordered_json inst;
    inst["id"] = sineId;
    inst["title"] = title;
    inst["midiChannel"] = "1";
    j["instruments"] = nlohmann::ordered_json::array ({ inst });
    return fxbAround (jsonText (j) + "\n", "D355", 0x100, 1);
}

//==============================================================================
std::string engineLibraryId (const std::string& epi)
{
    if (epi.compare (0, 4, "inst") != 0) return {};
    // The first text in the instrument is its configuration: "engine.audio.dark.era.2/config/…".
    const auto at = epi.find ("strn");
    if (at == std::string::npos) return {};
    const auto text = strnText (epi, at);
    const auto slash = text.find ('/');
    return slash == std::string::npos ? std::string() : text.substr (0, slash);
}

std::string engineState (const std::string& epi, const std::string& path, const std::string& from)
{
    if (epi.size() < 8 || epi.compare (0, 4, "inst") != 0 || le32 (epi, 4) + 8 != epi.size()) return {};

    // From another Engine state: its header, its blocks other than the instrument and its
    // path (the player's own: its settings, each key's), and what follows (JUCE's).
    std::string header = eaepHeader, others, after;
    const auto chunk = fxbChunk (from);
    if (chunk.compare (0, 4, "eaep") == 0 && chunk.size() >= 20)
    {
        const size_t end = std::min (chunk.size(), (size_t) 8 + le32 (chunk, 4));
        header = chunk.substr (8, 12);
        bool afterInst = false;
        for (const auto& b : blocks (chunk, 20, end))
        {
            if (b.tag == "inst") { afterInst = true; continue; }
            if (b.tag == "strn" && afterInst) { afterInst = false; continue; }   // the old patch's path
            afterInst = false;
            others += chunk.substr (b.from, b.size);
        }
        after = chunk.substr (end);
    }
    const std::string body = header + epi + strn (path, 0) + others;
    return fxbAround ("eaep" + le ((std::uint32_t) body.size()) + body + after, engineId, engineVersion, 0);
}

std::string enginePatchPath (const std::string& component)
{
    const auto chunk = fxbChunk (component);
    if (chunk.compare (0, 4, "eaep") != 0 || chunk.size() < 20) return {};
    const size_t end = std::min (chunk.size(), (size_t) 8 + le32 (chunk, 4));
    bool afterInst = false;
    for (const auto& b : blocks (chunk, 20, end))
    {
        if (b.tag == "inst") { afterInst = true; continue; }
        if (b.tag == "strn" && afterInst) return strnText (chunk, b.from);
        afterInst = false;
    }
    return {};
}

//==============================================================================
namespace
{
std::string xmlText (const std::string& s)
{
    std::string out;
    for (char ch : s)
        switch (ch)
        {
            case '&': out += "&amp;"; break;
            case '<': out += "&lt;"; break;
            case '>': out += "&gt;"; break;
            case '"': out += "&quot;"; break;
            default: out += ch;
        }
    return out;
}
} // namespace

std::string uviPresetPath (const std::string& soundbank)
{
    return "$" + soundbank + ".ufs/Presets/" + soundbank + ".uvip";
}

std::string uviXml (const std::string& soundbank, const std::string& file)
{
    // As Falcon writes its own (the musician's song), with only what names the program: one
    // part on every channel, its program by path; Falcon reads the rest from the soundbank.
    const auto bank = xmlText (soundbank);
    return "<UVI4><Engine Name=\"\" Bypass=\"0\" GlobalTune=\"440\" Tempo=\"120\" AutoPlay=\"1\" DisplayName=\"" + bank
         + "\" MeterNumerator=\"4\" MeterDenominator=\"4\" SyncToHost=\"1\">"
           "<Synth Name=\"uvi\" Bypass=\"0\" BypassInsertFX=\"0\" Gain=\"1\" Pan=\"0\" PanLaw=\"1\" DisplayName=\"Master\" OutputName=\"\" SynthVersion=\"1\">"
           "<Children><Part Name=\"Part 0\" Bypass=\"0\" BypassInsertFX=\"0\" Gain=\"1\" Pan=\"0\" PanLaw=\"1\" Mute=\"0\" MidiMute=\"0\" Solo=\"0\" "
           "DisplayName=\"Part 1\" CoarseTune=\"0\" FineTune=\"0\" TransposeOctaves=\"0\" TransposeSemiTones=\"0\" OutputName=\"\" ExclusiveGroup=\"0\" "
           "MidiInput=\"0\" MidiChannel=\"0\" LowKey=\"0\" HighKey=\"127\" LowVelocity=\"1\" HighVelocity=\"127\" Streaming=\"1\" PartVersion=\"1\">"
           "<Program Name=\"Program\" Bypass=\"0\" DisplayName=\"" + bank + "\" ProgramPath=\"" + xmlText (uviPresetPath (soundbank))
         + "\" Streaming=\"1\" ProgramVersion=\"1\"/></Part></Children></Synth></Engine>"
           "<NeededFS Source=\"" + xmlText (file) + "\"/>"
           "<Options><Entry Name=\"browser.lastRoot\" Value=\"$" + bank + ".ufs/Presets/\"/></Options></UVI4>";
}

std::string uviState (const std::string& xml, const std::string& zlibbed)
{
    return fxbAround ("UVI4" + le (1) + le ((std::uint32_t) xml.size()) + zlibbed, "Flcn", 0x001a0007, 1);
}

std::string uviCompressed (const std::string& component, unsigned& size)
{
    const auto chunk = fxbChunk (component);
    if (chunk.size() < 12 || chunk.compare (0, 4, "UVI4") != 0) return {};
    size = le32 (chunk, 8);
    return chunk.substr (12);
}

bool uviPlayable (const std::string& fileName)
{
    const auto f = lower (fileName);
    return f.size() > 4 && f.compare (f.size() - 4, 4, ".ufs") == 0 && f.find ("falconresources") == std::string::npos
        && f.find ("taglibrary") == std::string::npos;
}

} // namespace kal::patches
