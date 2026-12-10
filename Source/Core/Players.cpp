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
std::string sineJson (const std::string& stateBytes)
{
    const auto component = vst3Component (stateBytes);
    std::string json;
    if (size_t from = 0, size = 0; fxChunk (component, from, size)) json = component.substr (from, size);
    else json = component;
    // The JSON, then perhaps JUCE's own trailer ("JUCEPrivateData") in the same chunk.
    const auto open = json.find ('{');
    if (open == std::string::npos) return {};
    auto end = json.find ("JUCEPrivateData", open);
    const auto close = json.rfind ('}', end == std::string::npos ? std::string::npos : end);
    if (close == std::string::npos || close < open) return {};
    json = json.substr (open, close - open + 1);
    if (json.find ("\"instruments\"") == std::string::npos) return {};
    return json;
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
