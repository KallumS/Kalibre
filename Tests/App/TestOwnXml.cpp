// kf::XmlElement, parseXML, kf::ValueTree and kf::json against JUCE's (decision 0194, layer 5 of
// stage 3): trees made by chance, built in both and written in every format, the same bytes;
// what JUCE wrote, read by both, and the same text spoilt by chance (characters changed, added
// and taken away), read by both, the same answer; a device's state in JUCE's binary wrapper and
// as a ValueTree's bytes, cut short anywhere, read the same. Nothing written to disk.
#include "Base64.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Check.h"
#include "Json.h"
#include "Tree.h"
#include "XmlElement.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <random>

namespace
{
int failures = 0;
void same (bool ok, const char* what, const std::string& a, const std::string& b = {})
{
    if (ok) return;
    if (++failures <= 20)
        std::printf ("  differs: %s\n    JUCE: %s\n    kf:   %s\n", what, a.substr (0, 600).c_str(), b.substr (0, 600).c_str());
}

std::string bytesOf (const juce::String& s) { return s.toStdString(); }
std::string bytesOf (const kf::String& s) { return s.toStdString(); }

// Pieces of text: plain, the characters XML and JSON escape, controls, accents, emoji, CJK.
const char* const pieces[] = {
    "a", "Z", "7", " ", "  ", "Kalibre", "&", "<", ">", "\"", "'", "\\", "/", "\t", "\n", "\r", "\r\n", "\x01", "\x1f", "\x7f",
    ";", "=", "?", "!", "-", "--", "]]>", "%", "{", "}", "[", "]", ":", ",", ".", "e", "1.5",
    "caf\xc3\xa9", "cafe\xcc\x81", "\xc3\x9f", "\xe2\x99\xab", "\xf0\x9f\x8e\xb9", "\xe4\xb8\xad\xe6\x96\x87", "\xef\xbf\xbd", "\xc2\xa0",
};

std::string randomText (std::mt19937& rng, int maxPieces = 8)
{
    std::string s;
    const int n = (int) (rng() % (unsigned) (maxPieces + 1));
    for (int i = 0; i < n; ++i) s += pieces[rng() % std::size (pieces)];
    return s;
}

const char* const tagNames[] = { "a", "B", "TRACK", "Plugin", "x:y", "a-b.c", "_1", "caf\xc3\xa9", "VALUE", "item", "PLUGIN", "track" };

double randomDouble (std::mt19937& rng)
{
    switch (rng() % 8)
    {
        case 0: return (double) (int) (rng() % 2000) - 1000.0;   // whole
        case 1: return std::ldexp ((double) rng() / 4294967296.0, (int) (rng() % 80) - 40) * (rng() % 2 ? 1 : -1);
        case 2: return (double) (rng() % 1000) / 8.0;
        case 3: return std::pow (10.0, (double) ((int) (rng() % 40) - 20)) * (rng() % 2 ? 1 : -1);
        case 4: return 1.0 / (double) (1 + rng() % 1000);
        case 5: return (double) rng() * 1000.0;
        case 6: return rng() % 2 ? 0.0 : -0.0;
        default: return std::uniform_real_distribution<double> (-1.0e7, 1.0e7) (rng);
    }
}

//==============================================================================
void build (juce::XmlElement& j, kf::XmlElement& k, std::mt19937& rng, int depth)
{
    const int numAttributes = (int) (rng() % 6);
    for (int i = 0; i < numAttributes; ++i)
    {
        const char* name = tagNames[rng() % std::size (tagNames)];
        switch (rng() % 4)
        {
            case 0: { const auto v = (int) (rng() % 200000) - 100000; j.setAttribute (juce::String::fromUTF8 (name), v); k.setAttribute (name, v); break; }
            case 1: { const auto v = randomDouble (rng); j.setAttribute (juce::String::fromUTF8 (name), v); k.setAttribute (name, v); break; }
            default:
            {
                const auto v = randomText (rng);
                j.setAttribute (juce::String::fromUTF8 (name), juce::String::fromUTF8 (v.data(), (int) v.size()));
                k.setAttribute (name, kf::String (v));
            }
        }
    }
    if (depth >= 4) return;
    const int numChildren = (int) (rng() % 5);
    for (int i = 0; i < numChildren; ++i)
    {
        if (rng() % 3 == 0)
        {
            const auto t = randomText (rng);
            j.addTextElement (juce::String::fromUTF8 (t.data(), (int) t.size()));
            k.addTextElement (kf::String (t));
        }
        else
        {
            const char* tag = tagNames[rng() % std::size (tagNames)];
            build (*j.createNewChildElement (juce::String::fromUTF8 (tag)), *k.createNewChildElement (tag), rng, depth + 1);
        }
    }
}

struct Formats { juce::XmlElement::TextFormat j; kf::XmlTextFormat k; };

Formats randomFormat (std::mt19937& rng)
{
    Formats f;
    if (rng() % 3 == 0) { f.j = f.j.singleLine(); f.k = f.k.singleLine(); }
    else if (rng() % 3 == 0) { f.j.newLineChars = "\n"; f.k.newLineChars = "\n"; }
    if (rng() % 3 == 0) { f.j = f.j.withoutHeader(); f.k = f.k.withoutHeader(); }
    const int wraps[] = { 60, 0, 10, 200 };
    f.j.lineWrapLength = f.k.lineWrapLength = wraps[rng() % 4];
    if (rng() % 6 == 0) { f.j.dtd = "<!DOCTYPE thing>"; f.k.dtd = "<!DOCTYPE thing>"; }
    if (rng() % 8 == 0) { f.j.customHeader = "<?xml version=\"1.0\"?>"; f.k.customHeader = "<?xml version=\"1.0\"?>"; }
    if (rng() % 8 == 0) { f.j.customEncoding = "ISO-8859-1"; f.k.customEncoding = "ISO-8859-1"; }
    return f;
}

// Characters changed, added and taken away; JUCE's own reader is left out of the one
// place it reads past the end (a "&#x" with no ";" after it), which Kalibre's doesn't.
const char* const spoilers[] = {
    "<", ">", "/", "&", ";", "\"", "'", "=", "!", "-", "?", "[", "]", " ", "\r", "\n", "a", "Z", "1", "\xc3\xa9",
    "<!-- c -->", "<![CDATA[ <x> & ]]>", "&amp;", "&quot;", "&LT;", "&unknown;", "&#65;", "&#233;", "&#0;", "&#99999999;", "<?pi x?>", "\r\n", "<b/>", "</b>",
};

std::string spoil (std::string s, std::mt19937& rng, const char* const* with, size_t numWith)
{
    const int n = 1 + (int) (rng() % 4);
    for (int i = 0; i < n; ++i)
    {
        if (s.empty()) { s = with[rng() % numWith]; continue; }
        // only between whole characters, so the text stays UTF-8
        size_t at = rng() % s.size();
        while (at > 0 && ((unsigned char) s[at] & 0xc0) == 0x80) --at;
        size_t len = 1;
        while (at + len < s.size() && ((unsigned char) s[at + len] & 0xc0) == 0x80) ++len;
        switch (rng() % 3)
        {
            case 0: s.replace (at, len, with[rng() % numWith]); break;
            case 1: s.insert (at, with[rng() % numWith]); break;
            default: s.erase (at, len); break;
        }
    }
    if (rng() % 4 == 0) s.resize (rng() % (s.size() + 1));   // cut short
    while (! s.empty() && ((unsigned char) s.back() & 0xc0) == 0x80) s.pop_back();
    if (! s.empty() && ((unsigned char) s.back() & 0x80) != 0) s.pop_back();
    return s;
}

bool juceReadsPastTheEnd (const std::string& s)
{
    for (size_t p = s.find ("&#"); p != std::string::npos; p = s.find ("&#", p + 1))
        if (p + 2 < s.size() && (s[p + 2] == 'x' || s[p + 2] == 'X') && s.find (';', p) == std::string::npos)
            return true;
    return false;
}

void compareParsed (const std::string& text, const char* what)
{
    auto j = juce::parseXML (juce::String::fromUTF8 (text.data(), (int) text.size()));
    auto k = kf::parseXML (kf::String (text));
    same ((j == nullptr) == (k == nullptr), what, text, j == nullptr ? "(JUCE: none)" : "(kf: none)");
    if (j != nullptr && k != nullptr)
    {
        const auto a = bytesOf (j->toString()), b = bytesOf (k->toString());
        same (a == b, what, a, b);
    }
}
} // namespace

TEST ("xml (0194, layer 5): trees made by chance, written by kf and by JUCE in every format, byte for byte")
{
    failures = 0;
    std::mt19937 rng (5150);
    int written = 0, binaries = 0, readBack = 0;
    for (int i = 0; i < 4000; ++i)
    {
        const char* tag = tagNames[rng() % std::size (tagNames)];
        juce::XmlElement j (juce::String::fromUTF8 (tag));
        kf::XmlElement k (tag);
        build (j, k, rng, 0);
        for (int f = 0; f < 3; ++f)
        {
            const auto formats = randomFormat (rng);
            const auto a = bytesOf (j.toString (formats.j)), b = bytesOf (k.toString (formats.k));
            same (a == b, "written", a, b);
            ++written;
        }
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (j, mb);
        const auto kb = kf::xml::toBinary (k);
        same (std::string (static_cast<const char*> (mb.getData()), mb.getSize()) == kb, "binary state", bytesOf (j.toString()), bytesOf (k.toString()));
        auto jb = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        auto kbk = kf::xml::fromBinary (mb.getData(), mb.getSize());
        // (JUCE can't read back an accented name: the system's iswalnum says "\xc3\xa9" isn't a letter. Nor can kf.)
        same ((jb == nullptr) == (kbk == nullptr) && (jb == nullptr || bytesOf (jb->toString()) == bytesOf (kbk->toString())), "binary state read back",
              jb != nullptr ? bytesOf (jb->toString()) : std::string ("(none)"), kbk != nullptr ? bytesOf (kbk->toString()) : std::string ("(none)"));
        if (jb != nullptr) ++readBack;
        ++binaries;
    }
    std::printf ("    %d trees written, %d device states (%d readable by JUCE), %d differences\n", written, binaries, readBack, failures);
    CHECK_EQ (failures, 0);
}

TEST ("xml (0194, layer 5): what JUCE wrote, and that spoilt by chance, read by kf and by JUCE the same")
{
    failures = 0;
    std::mt19937 rng (1984);
    int read = 0, spoilt = 0, skipped = 0, accepted = 0;
    for (int i = 0; i < 3000; ++i)
    {
        juce::XmlElement j ("ROOT");
        kf::XmlElement k ("ROOT");
        build (j, k, rng, 0);
        const auto formats = randomFormat (rng);
        const auto text = bytesOf (j.toString (formats.j));
        compareParsed (text, "read");
        ++read;
        for (int s = 0; s < 8; ++s)
        {
            const auto bad = spoil (text, rng, spoilers, std::size (spoilers));
            if (juceReadsPastTheEnd (bad)) { ++skipped; continue; }
            compareParsed (bad, "read, spoilt");
            ++spoilt;
            if (juce::parseXML (juce::String::fromUTF8 (bad.data(), (int) bad.size())) != nullptr) ++accepted;
        }
    }
    std::printf ("    %d documents read, %d spoilt ones (%d still XML to both), %d left out, %d differences\n", read, spoilt, accepted, skipped, failures);
    CHECK_EQ (failures, 0);
}

//==============================================================================
namespace
{
std::pair<juce::var, kf::var> randomVar (std::mt19937& rng, int depth)
{
    switch (rng() % (depth < 2 ? 10 : 9))
    {
        case 0: { const auto v = (int) rng(); return { juce::var (v), kf::var (v) }; }
        case 1: { const auto v = (juce::int64) (((uint64_t) rng() << 32) | rng()); return { juce::var (v), kf::var ((int64_t) v) }; }
        case 2: { const bool v = rng() % 2; return { juce::var (v), kf::var (v) }; }
        case 3: { const auto v = randomDouble (rng); return { juce::var (v), kf::var (v) }; }
        case 4: case 5: { const auto t = randomText (rng); return { juce::var (juce::String::fromUTF8 (t.data(), (int) t.size())), kf::var (kf::String (t)) }; }
        case 6: return { juce::var(), kf::var() };
        case 7: return { juce::var::undefined(), kf::var::undefined() };
        case 8:
        {
            std::string b (rng() % 20, '\0');
            for (auto& c : b) c = (char) rng();
            return { juce::var (juce::MemoryBlock (b.data(), b.size())), kf::var (kf::var::Binary { b }) };
        }
        default:
        {
            juce::Array<juce::var> ja;
            std::vector<kf::var> ka;
            for (int i = (int) (rng() % 4); --i >= 0;)
            {
                auto [a, b] = randomVar (rng, depth + 1);
                ja.add (a);
                ka.push_back (b);
            }
            return { juce::var (ja), kf::var (ka) };
        }
    }
}

void buildTree (juce::ValueTree& j, kf::ValueTree& k, std::mt19937& rng, int depth)
{
    for (int i = (int) (rng() % 6); --i >= 0;)
    {
        auto name = randomText (rng, 3);
        if (name.empty() || name.find ('\0') != std::string::npos) name = "p";
        auto [a, b] = randomVar (rng, 0);
        j.setProperty (juce::Identifier (juce::String::fromUTF8 (name.data(), (int) name.size())), a, nullptr);
        k.setProperty (kf::String (name), b, nullptr);
    }
    if (depth >= 3) return;
    for (int i = (int) (rng() % 4); --i >= 0;)
    {
        const char* type = tagNames[rng() % std::size (tagNames)];
        juce::ValueTree jc { juce::Identifier (juce::String::fromUTF8 (type)) };
        kf::ValueTree kc (type);
        buildTree (jc, kc, rng, depth + 1);
        j.addChild (jc, -1, nullptr);
        k.addChild (kc, -1, nullptr);
    }
}

std::string juceBytes (const juce::ValueTree& t)
{
    juce::MemoryOutputStream out;
    t.writeToStream (out);
    return std::string (static_cast<const char*> (out.getData()), out.getDataSize());
}

void compareValues (const juce::ValueTree& j, const kf::ValueTree& k)
{
    same (j.getNumProperties() == k.getNumProperties(), "number of properties", j.getType().toString().toStdString());
    for (int i = 0; i < j.getNumProperties() && i < k.getNumProperties(); ++i)
    {
        const auto& a = j.getProperty (j.getPropertyName (i));
        const auto& b = k.getProperty (k.getPropertyName (i));
        same ((int) a == (int) b, "as an int", a.toString().toStdString(), b.toString().toStdString());
        same ((juce::int64) a == (int64_t) b, "as an int64", a.toString().toStdString(), b.toString().toStdString());
        const double da = a, db = b;
        same (da == db || (std::isnan (da) && std::isnan (db)), "as a double", a.toString().toStdString(), b.toString().toStdString());
        same ((bool) a == (bool) b, "as a bool", a.toString().toStdString(), b.toString().toStdString());
        if (! a.isBinaryData()) same (a.toString().toStdString() == b.toString().toStdString(), "as text", a.toString().toStdString(), b.toString().toStdString());
    }
    for (int i = 0; i < j.getNumChildren() && i < k.getNumChildren(); ++i)
        compareValues (j.getChild (i), k.getChild (i));
}
} // namespace

TEST ("tree (0194, layer 5): ValueTrees made by chance, the same bytes from kf and JUCE, read back by both, cut short anywhere")
{
    failures = 0;
    std::mt19937 rng (2112);
    int trees = 0, cuts = 0, splitCuts = 0;
    for (int i = 0; i < 3000; ++i)
    {
        const char* type = tagNames[rng() % std::size (tagNames)];
        juce::ValueTree j { juce::Identifier (juce::String::fromUTF8 (type)) };
        kf::ValueTree k (type);
        buildTree (j, k, rng, 0);
        const auto a = juceBytes (j), b = k.toBytes();
        same (a == b, "written", juce::String::toHexString (a.data(), (int) a.size()).toStdString(), juce::String::toHexString (b.data(), (int) b.size()).toStdString());
        // Read back by both (JUCE's reads an undefined value as nothing, so kf's does too).
        const auto jback = juce::ValueTree::readFromData (a.data(), a.size());
        const auto back = kf::ValueTree::readFromData (a.data(), a.size());
        same (back.toBytes() == juceBytes (jback), "read back and written again", "");
        compareValues (jback, back);
        ++trees;
        for (int c = 0; c < 6; ++c)
        {
            const auto at = rng() % (a.size() + 1);
            // Not in the middle of a character: there JUCE's own String reads past its end
            // ("Z\\\xc2" counts 5 bytes in 4), which kf doesn't copy.
            if ((at < a.size() && ((unsigned char) a[at] & 0xc0) == 0x80) || (at > 0 && (unsigned char) a[at - 1] >= 0xc0)) { ++splitCuts; continue; }
            const auto cut = a.substr (0, at);
            const auto jt = juce::ValueTree::readFromData (cut.data(), cut.size());
            const auto kt = kf::ValueTree::readFromData (cut.data(), cut.size());
            const auto hex = [] (const std::string& x) { return juce::String::toHexString (x.data(), (int) x.size()).toStdString(); };
            same (jt.isValid() == kt.isValid() && juceBytes (jt) == kt.toBytes(), "cut short", hex (juceBytes (jt)), hex (kt.toBytes()) + " from " + hex (cut));
            ++cuts;
        }
    }
    std::printf ("    %d trees, %d cut short (%d more left out, cut inside a character), %d differences\n", trees, cuts, splitCuts, failures);
    CHECK_EQ (failures, 0);
}

//==============================================================================
namespace
{
std::pair<juce::var, kf::json::Value> randomJson (std::mt19937& rng, int depth)
{
    switch (rng() % (depth < 3 ? 9 : 7))
    {
        case 0: return { juce::var(), kf::json::Value() };
        case 1: { const bool v = rng() % 2; return { juce::var (v), kf::json::Value (v) }; }
        case 2: { const auto v = (int) rng(); return { juce::var (v), kf::json::Value (v) }; }
        case 3: { const auto v = (juce::int64) (((uint64_t) rng() << 32) | rng()); return { juce::var (v), kf::json::Value ((int64_t) v) }; }
        case 4:
        {
            double v = randomDouble (rng);
            if (rng() % 40 == 0) v = rng() % 2 ? std::numeric_limits<double>::infinity() : std::numeric_limits<double>::quiet_NaN();
            return { juce::var (v), kf::json::Value (v) };
        }
        case 5: case 6: { const auto t = randomText (rng); return { juce::var (juce::String::fromUTF8 (t.data(), (int) t.size())), kf::json::Value (t) }; }
        case 7:
        {
            juce::Array<juce::var> ja;
            auto ka = kf::json::Value::array();
            for (int i = (int) (rng() % 5); --i >= 0;)
            {
                auto [a, b] = randomJson (rng, depth + 1);
                ja.add (a);
                ka.push_back (b);
            }
            return { juce::var (ja), ka };
        }
        default:
        {
            juce::DynamicObject::Ptr jo = new juce::DynamicObject();
            auto ko = kf::json::Value::object();
            for (int i = (int) (rng() % 5); --i >= 0;)
            {
                auto key = randomText (rng, 3);
                if (key.empty()) key = "k";
                auto [a, b] = randomJson (rng, depth + 1);
                jo->setProperty (juce::Identifier (juce::String::fromUTF8 (key.data(), (int) key.size())), a);
                ko[key] = b;
            }
            return { juce::var (jo.get()), ko };
        }
    }
}

const char* const jsonSpoilers[] = {
    "{", "}", "[", "]", ",", ":", "\"", "'", "\\", "\\u", "\\ud83d", "\\u00e9", "0", "9", ".", "e", "E", "-", "+", " ", "\n", "t", "n", "a", "x",
    "true", "null", "1e999", "-0", "12345678901234567890",
};

int unsignedOnWindows = 0;

// A minus followed by what isn't a digit ("-+3", "--5"): JUCE's readers
// take that character as a digit, its code less '0', which on Windows
// (where JUCE's characters are unsigned) wraps to about 4 billion and
// elsewhere is a small negative number. Kalibre's reads it the one way on
// every system, as JUCE does on the Mac and Linux, so a file reads the
// same everywhere. Only where JUCE's answer differs on Windows is it let be.
bool minusBeforeNonDigit (const std::string& text)
{
    for (size_t i = 0; i + 1 < text.size(); ++i)
        if (text[i] == '-')
        {
            size_t n = i + 1;
            while (n < text.size() && juce::CharacterFunctions::isWhitespace ((juce::juce_wchar) (unsigned char) text[n])) ++n;
            if (n < text.size() && (text[n] < '0' || text[n] > '9')) return true;
        }
    return false;
}

void compareJsonParsed (const std::string& text, const char* what)
{
    juce::var jv;
    const auto jr = juce::JSON::parse (juce::String::fromUTF8 (text.data(), (int) text.size()), jv);
    kf::json::Value kv;
    kf::String error;
    const bool ok = kf::json::parse (kf::String (text), kv, &error);
    same (jr.wasOk() == ok, what, text, jr.getErrorMessage().toStdString() + " / " + error.toStdString());
    if (! ok) same (jr.getErrorMessage().toStdString() == error.toStdString(), "error message", jr.getErrorMessage().toStdString(), error.toStdString());
    else
    {
        const auto a = bytesOf (juce::JSON::toString (jv)), b = bytesOf (kf::json::toString (kv));
       #if KF_WINDOWS
        if (a != b && minusBeforeNonDigit (text)) { ++unsignedOnWindows; return; }
       #endif
        same (a == b, what, a, b);
    }
    const auto ja = juce::JSON::fromString (juce::String::fromUTF8 (text.data(), (int) text.size()));
    const auto ka = kf::json::fromString (kf::String (text));
    const auto a = bytesOf (juce::JSON::toString (ja, true)), b = bytesOf (kf::json::toString (ka, true));
   #if KF_WINDOWS
    if (a != b && minusBeforeNonDigit (text)) { ++unsignedOnWindows; return; }
   #endif
    if (a != b && failures < 20)   // the text read, its bytes shown, so a difference on another system can be tried here
    {
        std::string shown;
        for (unsigned char ch : text.substr (0, 200)) { char hex[8]; std::snprintf (hex, sizeof hex, ch < 32 || ch > 126 ? "\\x%02x" : "%c", ch); shown += hex; }
        std::printf ("  fromString of: %s\n", shown.c_str());
    }
    same (a == b, "fromString", a, b);
}
} // namespace

TEST ("json (0194, layer 5): values made by chance, written by kf and by JUCE in every format, read back by both, spoilt by chance")
{
    failures = 0;
    unsignedOnWindows = 0;
    std::mt19937 rng (3001);
    int written = 0, spoilt = 0;
    for (int i = 0; i < 3000; ++i)
    {
        auto [j, k] = randomJson (rng, rng() % 2 ? 2 : 0);
        for (int f = 0; f < 3; ++f)
        {
            const juce::JSON::Spacing spacings[] = { juce::JSON::Spacing::none, juce::JSON::Spacing::singleLine, juce::JSON::Spacing::multiLine };
            const int which = (int) (rng() % 3), places[] = { 15, 0, 1, 5, 17, 20 };
            const int place = places[rng() % 6], indent = (int) (rng() % 3) * 2;
            const bool ascii = rng() % 4 == 0;
            const auto jf = juce::JSON::FormatOptions().withSpacing (spacings[which]).withMaxDecimalPlaces (place).withIndentLevel (indent)
                                .withEncoding (ascii ? juce::JSON::Encoding::ascii : juce::JSON::Encoding::utf8);
            kf::json::Format kfmt;
            kfmt.spacing = (kf::json::Spacing) which;
            kfmt.maxDecimalPlaces = place;
            kfmt.indent = indent;
            kfmt.asciiOnly = ascii;
            const auto a = bytesOf (juce::JSON::toString (j, jf)), b = bytesOf (kf::json::toString (k, kfmt));
            same (a == b, "written", a, b);
            ++written;
        }
        const auto text = bytesOf (juce::JSON::toString (j, rng() % 2 == 0));
        compareJsonParsed (text, "read");
        for (int s = 0; s < 6; ++s)
        {
            compareJsonParsed (spoil (text, rng, jsonSpoilers, std::size (jsonSpoilers)) + " 1", "read, spoilt");
            ++spoilt;
        }
    }
    std::printf ("    %d values written, %d spoilt texts read, %d differences (%d only where JUCE's characters are unsigned on Windows)\n", written, spoilt, failures, unsignedOnWindows);
    CHECK_EQ (failures, 0);
}

//==============================================================================
TEST ("base64 (0194, layer 6): bytes as text, JUCE's two ways, by kf and by JUCE: the same text, the same bytes back, from spoilt text too")
{
    failures = 0;
    std::mt19937 rng (64);
    const char* const junk[] = { "=", ".", "+", "/", " ", "\n", "-", "_", "#", "\xc3\xa9", "A", "z", "9", "==", "12." };
    int blocks = 0;
    for (int i = 0; i < 4000; ++i)
    {
        std::string bytes (rng() % (i % 10 == 0 ? 3000 : 40), '\0');
        for (auto& c : bytes) c = (char) rng();
        const juce::MemoryBlock mb (bytes.data(), bytes.size());
        const auto jt = bytesOf (mb.toBase64Encoding()), kt = bytesOf (kf::base64::blockToText (bytes));
        same (jt == kt, "a block as text", jt, kt);
        const auto js = bytesOf (juce::Base64::toBase64 (bytes.data(), bytes.size())), ks = bytesOf (kf::base64::toBase64 (bytes.data(), bytes.size()));
        same (js == ks, "base 64", js, ks);
        for (int s = 0; s < 4; ++s)
        {
            // The length before the dot as written: a spoilt one can ask both for gigabytes.
            const auto lengthPart = jt.substr (0, jt.find ('.') + 1);
            auto text = s == 0 ? jt : lengthPart + spoil (jt.substr (lengthPart.size()), rng, junk, std::size (junk));
            juce::MemoryBlock back;
            const bool jok = back.fromBase64Encoding (juce::String::fromUTF8 (text.data(), (int) text.size()));
            std::string kback;
            const bool kok = kf::base64::blockFromText (kf::String (text), kback);
            const auto jb = std::string (static_cast<const char*> (back.getData()), back.getSize());
            same (jok == kok && jb == kback, "a block read back", text, "");
            auto t64 = s == 0 ? js : spoil (js, rng, junk, std::size (junk));
            juce::MemoryOutputStream out;
            const bool j64 = juce::Base64::convertFromBase64 (out, juce::String::fromUTF8 (t64.data(), (int) t64.size()));
            std::string k64;
            const bool k64ok = kf::base64::fromBase64 (kf::String (t64), k64);
            same (j64 == k64ok && std::string (static_cast<const char*> (out.getData()), out.getDataSize()) == k64, "base 64 read back", t64, "");
        }
        ++blocks;
    }
    std::printf ("    %d blocks, each written both ways and read back from itself and 3 spoilt copies, %d differences\n", blocks, failures);
    CHECK_EQ (failures, 0);
}
