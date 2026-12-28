#include "Players.h"
#include "Xml.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>

namespace kal::players
{

namespace
{
const char* const table = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";

std::uint32_t le32 (const std::string& b, size_t at)
{
    if (at + 4 > b.size()) return 0;
    return (std::uint32_t) (unsigned char) b[at] | (std::uint32_t) (unsigned char) b[at + 1] << 8
         | (std::uint32_t) (unsigned char) b[at + 2] << 16 | (std::uint32_t) (unsigned char) b[at + 3] << 24;
}

std::uint32_t be32 (const std::string& b, size_t at)
{
    if (at + 4 > b.size()) return 0;
    return (std::uint32_t) (unsigned char) b[at] << 24 | (std::uint32_t) (unsigned char) b[at + 1] << 16
         | (std::uint32_t) (unsigned char) b[at + 2] << 8 | (std::uint32_t) (unsigned char) b[at + 3];
}

bool startsWith (const std::string& b, size_t at, const char* tag)
{
    const auto n = std::strlen (tag);
    return at + n <= b.size() && b.compare (at, n, tag) == 0;
}

int number (const nlohmann::json& j, const char* key, int fallback)
{
    if (! j.is_object() || ! j.contains (key)) return fallback;
    const auto& v = j.at (key);
    if (v.is_number_integer()) return v.get<int>();
    if (v.is_string())
    {
        try { return std::stoi (v.get<std::string>()); } catch (...) { return fallback; }
    }
    return fallback;
}

std::string text (const nlohmann::json& j, const char* key)
{
    if (! j.is_object() || ! j.contains (key)) return {};
    const auto& v = j.at (key);
    return v.is_string() ? v.get<std::string>() : v.dump();
}

// SINE's JSON inside a VST2-style preset: an FXB bank ("FBCh") or program ("FPCh") chunk,
// itself perhaps after the VST3 wrapper's "VstW" header. The chunk's bounds when found.
bool fxChunk (const std::string& b, size_t& from, size_t& size)
{
    size_t at = 0;
    if (startsWith (b, 0, "VstW")) at = 8 + be32 (b, 4);   // "VstW", its header's size, then the header
    if (! startsWith (b, at, "CcnK")) return false;
    size_t sizeAt = 0;
    if (startsWith (b, at + 8, "FBCh")) sizeAt = at + 156;        // magic, size, kind, version, id, fx version, programs, 128 spare
    else if (startsWith (b, at + 8, "FPCh")) sizeAt = at + 56;    // ... parameters, a 28-byte name
    else return false;
    size = be32 (b, sizeAt);
    from = sizeAt + 4;
    return from + size <= b.size() && size > 0;
}
} // namespace

std::string fromJuceBase64 (const std::string& s)
{
    const auto dot = s.find ('.');
    if (dot == std::string::npos || dot == 0 || dot > 10) return {};
    size_t size = 0;
    for (size_t i = 0; i < dot; ++i)
    {
        if (! std::isdigit ((unsigned char) s[i])) return {};
        size = size * 10 + (size_t) (s[i] - '0');
    }
    int decode[256];
    std::fill (std::begin (decode), std::end (decode), -1);
    for (int i = 0; i < 64; ++i) decode[(unsigned char) table[i]] = i;
    std::string out (size, '\0');
    size_t bit = 0;
    for (size_t i = dot + 1; i < s.size(); ++i)
    {
        const int v = decode[(unsigned char) s[i]];
        if (v < 0) return {};
        for (int b = 0; b < 6; ++b, ++bit)
            if ((v >> b) & 1 && bit / 8 < size) out[bit / 8] = (char) ((unsigned char) out[bit / 8] | (1u << (bit % 8)));
    }
    return out;
}

std::string toJuceBase64 (const std::string& bytes)
{
    const size_t chars = (bytes.size() * 8 + 5) / 6;
    std::string out = std::to_string (bytes.size()) + ".";
    out.reserve (out.size() + chars);
    for (size_t i = 0; i < chars; ++i)
    {
        int v = 0;
        for (int b = 0; b < 6; ++b)
        {
            const size_t bit = i * 6 + (size_t) b;
            if (bit / 8 < bytes.size() && ((unsigned char) bytes[bit / 8] >> (bit % 8)) & 1) v |= 1 << b;
        }
        out += table[v];
    }
    return out;
}

std::string vst3Component (const std::string& bytes)
{
    // JUCE's copyXmlToBinary: "VC2!", the XML's length, the XML.
    if (! startsWith (bytes, 0, "VC2!")) return bytes;
    const auto length = std::min<size_t> (le32 (bytes, 4), bytes.size() - 8);
    auto xmlText = bytes.substr (8, length);
    if (auto nul = xmlText.find ('\0'); nul != std::string::npos) xmlText.resize (nul);
    const auto parsed = xml::parse (xmlText);
    if (! parsed.root || parsed.root->name != "VST3PluginState") return {};
    return fromJuceBase64 (parsed.root->childText ("IComponent"));
}

std::string wrapVst3Component (const std::string& component)
{
    const std::string xmlText = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n\n<VST3PluginState><IComponent>"
                              + toJuceBase64 (component) + "</IComponent></VST3PluginState>";
    const auto length = (std::uint32_t) xmlText.size() + 1;
    std::string out = "VC2!";
    for (int i = 0; i < 4; ++i) out += (char) ((length >> (8 * i)) & 0xff);
    out += xmlText;
    out += '\0';
    return out;
}

//==============================================================================
namespace
{
// Where the JSON is in SINE's own part of the state.
bool sineJsonAt (const std::string& component, size_t& from, size_t& size)
{
    if (! fxChunk (component, from, size)) { from = 0; size = component.size(); }
    // The JSON, then perhaps JUCE's own trailer ("JUCEPrivateData") in the same chunk.
    const auto chunk = std::string_view (component).substr (from, size);
    const auto open = chunk.find ('{');
    if (open == std::string_view::npos) return false;
    const auto end = chunk.find ("JUCEPrivateData", open);
    const auto close = chunk.rfind ('}', end);
    if (close == std::string_view::npos || close < open) return false;
    from += open;
    size = close - open + 1;
    return true;
}

void setBe32 (std::string& s, size_t at, size_t v)
{
    for (size_t i = 0; i < 4; ++i) s[at + i] = (char) ((v >> (8 * (3 - i))) & 0xff);
}
} // namespace

std::string sineJson (const std::string& stateBytes)
{
    const auto component = vst3Component (stateBytes);
    size_t from = 0, size = 0;
    if (! sineJsonAt (component, from, size)) return {};
    auto json = component.substr (from, size);
    if (json.find ("\"instruments\"") == std::string::npos) return {};
    return json;
}

bool sineEmpty (const std::string& stateBytes)
{
    const auto component = vst3Component (stateBytes);
    size_t from = 0, size = 0;
    if (! sineJsonAt (component, from, size)) return false;
    const auto j = nlohmann::json::parse (component.substr (from, size), nullptr, false);
    if (! j.is_object() || text (j, "instanceName").rfind ("SINE", 0) != 0) return false;
    return ! j.contains ("instruments") || (j.at ("instruments").is_array() && j.at ("instruments").empty());
}

std::string sineMended (const std::string& stateBytes)
{
    auto component = vst3Component (stateBytes);
    size_t from = 0, size = 0;
    if (! sineJsonAt (component, from, size)) return {};
    auto j = nlohmann::ordered_json::parse (component.substr (from, size), nullptr, false);
    if (! j.is_object() || ! j.contains ("instruments") || ! j["instruments"].is_array()) return {};
    bool changed = false;
    for (auto& in : j["instruments"])
    {
        if (! in.is_object() || ! in.contains ("articulations") || ! in["articulations"].is_array()) continue;
        auto& arts = in["articulations"];
        nlohmann::ordered_json* hollow = nullptr;   // the chosen one, when it's made of others and says none
        nlohmann::ordered_json* sampled = nullptr;  // the first with samples of its own
        for (auto& art : arts)
        {
            if (! art.is_object()) continue;
            const auto is = [&art] (const char* key, const char* value) { return art.contains (key) && art[key] == value; };
            const bool chosen = is ("active", "true");
            const bool named = art.contains ("subArticulations") && ! is ("subArticulations", "") && ! art["subArticulations"].empty();
            const bool says = art.contains ("dynamicsOptions") && art["dynamicsOptions"].is_object();
            if (says && art["dynamicsOptions"].contains ("dynamicLayers") && ! art["dynamicsOptions"]["dynamicLayers"].empty())
            {
                if (sampled == nullptr && ! is ("enabled", "false")) sampled = &art;
                continue;
            }
            // One made of others has no samples, so no layers of loudness of its own.
            if (says && (! art.contains ("tag") || is ("tag", "single")))
            {
                nlohmann::ordered_json made;
                made["tag"] = "poly";   // first, as SINE writes it
                for (auto& [key, value] : art.items()) if (key != "tag") made[key] = value;
                art = std::move (made);
                changed = true;
                if (chosen && ! named) hollow = &art;
            }
            else if (chosen && ! named && is ("tag", "poly") && art.contains ("subArticulations"))
                hollow = &art;   // as SINE saves it afterwards
        }
        // Left on it, the track would be silent (0242).
        if (hollow != nullptr && sampled != nullptr)
        {
            (*hollow)["active"] = "false";
            (*sampled)["active"] = "true";
            changed = true;
        }
    }
    if (! changed) return {};
    const auto json = j.dump (4, ' ', false, nlohmann::ordered_json::error_handler_t::replace);
    size_t chunkFrom = 0, chunkSize = 0;
    const bool inBank = fxChunk (component, chunkFrom, chunkSize);
    const size_t bank = inBank ? component.find ("CcnK") : 0;
    component.replace (from, size, json);
    if (inBank)
    {
        setBe32 (component, chunkFrom - 4, chunkSize - size + json.size());
        setBe32 (component, bank + 4, be32 (component, bank + 4) - size + json.size());
    }
    if (! startsWith (stateBytes, 0, "VC2!")) return component;
    // Back in its wrapping, the rest of that as it was.
    const std::string open = "<IComponent>", close = "</IComponent>";
    const auto at = stateBytes.find (open), end = stateBytes.find (close);
    if (at == std::string::npos || end == std::string::npos || end < at) return {};
    auto out = stateBytes.substr (0, at + open.size()) + toJuceBase64 (component) + stateBytes.substr (end);
    const auto length = le32 (stateBytes, 4) + (out.size() - stateBytes.size());
    for (size_t i = 0; i < 4; ++i) out[4 + i] = (char) ((length >> (8 * i)) & 0xff);
    return out;
}

std::vector<SineInstrument> sineInstruments (const std::string& stateBytes)
{
    std::vector<SineInstrument> out;
    const auto text_ = sineJson (stateBytes);
    if (text_.empty()) return out;
    const auto j = nlohmann::json::parse (text_, nullptr, false);
    if (j.is_discarded() || ! j.is_object() || ! j.contains ("instruments") || ! j.at ("instruments").is_array()) return out;
    for (auto& ji : j.at ("instruments"))
    {
        SineInstrument in;
        in.id = text (ji, "id");
        in.title = text (ji, "title");
        in.channel = std::clamp (number (ji, "midiChannel", 1), 1, 16);
        in.keyLow = number (ji, "keyRangeLow", -1);
        in.keyHigh = number (ji, "keyRangeHigh", -1);
        in.switchType = text (ji, "switchType");
        const int shift = number (ji, "ksshift", 0);
        if (ji.contains ("articulations") && ji.at ("articulations").is_array())
            for (auto& ja : ji.at ("articulations"))
            {
                SineArticulation a;
                a.id = text (ja, "id");
                a.title = text (ja, "title");
                a.poly = text (ja, "tag") == "poly";
                if (ja.contains ("mainOptions"))
                {
                    const int key = number (ja.at ("mainOptions"), "switchValue", -1);
                    if (key >= 0) a.keyswitch = std::clamp (key + shift, 0, 127);
                }
                if (! a.title.empty()) in.articulations.push_back (a);
            }
        if (! in.id.empty() || ! in.title.empty()) out.push_back (in);
    }
    return out;
}

std::optional<ArticulationMap> sineMap (const std::vector<SineInstrument>& instruments)
{
    ArticulationMap m;
    const bool several = instruments.size() > 1;
    for (auto& in : instruments)
    {
        if (in.switchType != "KEYSWITCH" && ! in.switchType.empty()) continue;   // switched another way: not read yet
        for (auto& sa : in.articulations)
        {
            if (sa.keyswitch < 0) continue;
            Articulation a;
            a.name = several ? in.title + ": " + sa.title : sa.title;
            a.keyswitch = sa.keyswitch;
            if (several) a.channel = in.channel - 1;
            m.articulations.push_back (a);
        }
        m.name += (m.name.empty() ? "" : " + ") + in.title;
    }
    if (m.articulations.empty()) return std::nullopt;
    m.name += " (SINE)";
    return m;
}

bool madeBySine (const ArticulationMap& m)
{
    const std::string tail = " (SINE)";
    return m.name.size() > tail.size() && m.name.compare (m.name.size() - tail.size(), tail.size(), tail) == 0;
}

bool isSine (const PluginRef& p)
{
    return p.name.find ("SINE Player") != std::string::npos;
}

std::string followSine (Project& p, Id trackId, const std::string& savedState)
{
    auto* t = p.track (trackId);
    if (! t) return {};
    if (const auto* now = p.articulationMap (t->articulationMap); now && ! madeBySine (*now)) return {};   // the musician's own
    const auto made = sineMap (sineInstruments (fromJuceBase64 (savedState)));
    if (! made) return {};
    // The song's map of this name, when it's the same; otherwise a new one (a SINE map of the
    // same name that differs, its keyswitches moved in SINE, is left for the tracks using it).
    Id id = 0;
    for (auto& m : p.articulationMaps)
        if (m.name == made->name && m.articulations == made->articulations) { id = m.id; break; }
    if (id != 0 && t->articulationMap == id) return {};
    if (id == 0)
    {
        auto m = *made;
        m.id = p.newId();
        id = m.id;
        p.articulationMaps.push_back (m);
        t = p.track (trackId);
    }
    t->articulationMap = id;
    return made->name.substr (0, made->name.size() - 7) + "'s " + std::to_string (made->articulations.size()) + " articulations from SINE";
}

} // namespace kal::players
