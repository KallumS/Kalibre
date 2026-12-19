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
#include "References.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <random>

namespace
{
namespace refs = kal::testing::references;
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
// Each side's XML, so one piece of code builds, writes and reads either (piece 8): JUCE's
// answers are kept (Tests/App/References/xml/), asked live only while JUCE is here.
struct KfXml
{
    using Element = kf::XmlElement;
    using Format = kf::XmlTextFormat;
    static void attribute (Element& e, const char* n, int v) { e.setAttribute (n, v); }
    static void attribute (Element& e, const char* n, double v) { e.setAttribute (n, v); }
    static void attribute (Element& e, const char* n, const std::string& v) { e.setAttribute (n, kf::String (v)); }
    static void text (Element& e, const std::string& t) { e.addTextElement (kf::String (t)); }
    static Element& child (Element& e, const char* tag) { return *e.createNewChildElement (tag); }
    static std::string written (const Element& e, const Format& f) { return e.toString (f).toStdString(); }
    static std::string binary (const Element& e) { return kf::xml::toBinary (e); }
    static std::string fromBinary (const std::string& b)
    {
        auto back = kf::xml::fromBinary (b.data(), b.size());
        return back != nullptr ? back->toString().toStdString() : std::string ("(none)");
    }
    static std::string parsed (const std::string& text)
    {
        auto e = kf::parseXML (kf::String (text));
        return e != nullptr ? e->toString().toStdString() : std::string ("(none)");
    }
};
#if KALIBRE_TESTS_ASK_JUCE
struct JuceXml
{
    using Element = juce::XmlElement;
    using Format = juce::XmlElement::TextFormat;
    static juce::String utf8 (const std::string& s) { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
    static void attribute (Element& e, const char* n, int v) { e.setAttribute (juce::String::fromUTF8 (n), v); }
    static void attribute (Element& e, const char* n, double v) { e.setAttribute (juce::String::fromUTF8 (n), v); }
    static void attribute (Element& e, const char* n, const std::string& v) { e.setAttribute (juce::String::fromUTF8 (n), utf8 (v)); }
    static void text (Element& e, const std::string& t) { e.addTextElement (utf8 (t)); }
    static Element& child (Element& e, const char* tag) { return *e.createNewChildElement (juce::String::fromUTF8 (tag)); }
    static std::string written (const Element& e, const Format& f) { return e.toString (f).toStdString(); }
    static std::string binary (const Element& e)
    {
        juce::MemoryBlock mb;
        juce::AudioProcessor::copyXmlToBinary (e, mb);
        return std::string (static_cast<const char*> (mb.getData()), mb.getSize());
    }
    static std::string fromBinary (const std::string& b)
    {
        auto back = juce::AudioProcessor::getXmlFromBinary (b.data(), (int) b.size());
        return back != nullptr ? back->toString().toStdString() : std::string ("(none)");
    }
    static std::string parsed (const std::string& text)
    {
        auto e = juce::parseXML (utf8 (text));
        return e != nullptr ? e->toString().toStdString() : std::string ("(none)");
    }
};
#endif

template <typename X>
void build (typename X::Element& e, std::mt19937& rng, int depth)
{
    const int numAttributes = (int) (rng() % 6);
    for (int i = 0; i < numAttributes; ++i)
    {
        const char* name = tagNames[rng() % std::size (tagNames)];
        switch (rng() % 4)
        {
            case 0: X::attribute (e, name, (int) (rng() % 200000) - 100000); break;
            case 1: X::attribute (e, name, randomDouble (rng)); break;
            default: X::attribute (e, name, randomText (rng));
        }
    }
    if (depth >= 4) return;
    const int numChildren = (int) (rng() % 5);
    for (int i = 0; i < numChildren; ++i)
    {
        if (rng() % 3 == 0) X::text (e, randomText (rng));
        else
        {
            const char* tag = tagNames[rng() % std::size (tagNames)];
            build<X> (X::child (e, tag), rng, depth + 1);
        }
    }
}

template <typename X>
typename X::Format randomFormat (std::mt19937& rng)
{
    typename X::Format f;
    if (rng() % 3 == 0) f = f.singleLine();
    else if (rng() % 3 == 0) f.newLineChars = "\n";
    if (rng() % 3 == 0) f = f.withoutHeader();
    const int wraps[] = { 60, 0, 10, 200 };
    f.lineWrapLength = wraps[rng() % 4];
    if (rng() % 6 == 0) f.dtd = "<!DOCTYPE thing>";
    if (rng() % 8 == 0) f.customHeader = "<?xml version=\"1.0\"?>";
    if (rng() % 8 == 0) f.customEncoding = "ISO-8859-1";
    return f;
}

// A round's answers as one line (as the text tests' are).
std::string line (const std::vector<std::string>& answers)
{
    std::string s;
    for (auto& a : answers) { s += a; s += '\x1f'; }
    return s;
}

// A tree made by chance from its own seed, written in three formats, as a device's state,
// and that read back.
template <typename X>
std::string writtenTree (std::uint32_t seed)
{
    std::mt19937 rng (seed);
    const char* tag = tagNames[rng() % std::size (tagNames)];
    typename X::Element e (tag);
    build<X> (e, rng, 0);
    std::vector<std::string> said;
    for (int f = 0; f < 3; ++f) said.push_back (X::written (e, randomFormat<X> (rng)));
    const auto b = X::binary (e);
    said.push_back (b);
    // (JUCE can't read back an accented name: the system's iswalnum says "\xc3\xa9" isn't a letter. Nor can kf.)
    said.push_back (X::fromBinary (b));
    return line (said);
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

// A document made by chance from its own seed, written, read, and spoilt eight times
// and read: what each reading gave, as one line; how many spoilt ones were still XML.
template <typename X>
std::string readDocument (std::uint32_t seed, int& spoilt, int& accepted, int& skipped)
{
    std::mt19937 rng (seed);
    typename X::Element e ("ROOT");
    build<X> (e, rng, 0);
    const auto text = X::written (e, randomFormat<X> (rng));
    std::vector<std::string> said { X::parsed (text) };
    for (int s = 0; s < 8; ++s)
    {
        const auto bad = spoil (text, rng, spoilers, std::size (spoilers));
        if (juceReadsPastTheEnd (bad)) { ++skipped; said.push_back ("(left out)"); continue; }
        said.push_back (X::parsed (bad));
        ++spoilt;
        if (said.back() != "(none)") ++accepted;
    }
    return line (said);
}

std::vector<std::uint32_t> seeds (std::uint32_t first, int n)
{
    std::mt19937 rng (first);
    std::vector<std::uint32_t> all;
    for (int i = 0; i < n; ++i) all.push_back ((std::uint32_t) rng());
    return all;
}
} // namespace

TEST ("xml (0194, layer 5): trees made by chance, written by kf and by JUCE in every format, byte for byte")
{
    const auto all = seeds (5150, 4000);
    std::vector<std::string> ours;
    for (auto seed : all) ours.push_back (writtenTree<KfXml> (seed));
   #if KALIBRE_TESTS_ASK_JUCE
    {
        std::vector<std::string> juces;
        for (auto seed : all) juces.push_back (writtenTree<JuceXml> (seed));
        refs::keepLines ("xml/trees-written.txt", juces);
    }
   #endif
    const int apart = refs::differingLines ("xml/trees-written.txt", ours);
    std::printf ("    4000 trees, each written three ways and as a device's state, read back: %d differences\n", apart);
    CHECK_EQ (apart, 0);
}

TEST ("xml (0194, layer 5): what JUCE wrote, and that spoilt by chance, read by kf and by JUCE the same")
{
    const auto all = seeds (1984, 3000);
    int spoilt = 0, accepted = 0, skipped = 0;
    std::vector<std::string> ours;
    for (auto seed : all) ours.push_back (readDocument<KfXml> (seed, spoilt, accepted, skipped));
   #if KALIBRE_TESTS_ASK_JUCE
    {
        int a = 0, b = 0, c = 0;
        std::vector<std::string> juces;
        for (auto seed : all) juces.push_back (readDocument<JuceXml> (seed, a, b, c));
        refs::keepLines ("xml/documents-read.txt", juces);
    }
   #endif
    const int apart = refs::differingLines ("xml/documents-read.txt", ours);
    std::printf ("    3000 documents read, %d spoilt ones (%d still XML), %d left out, %d differences\n", spoilt, accepted, skipped, apart);
    CHECK_EQ (apart, 0);
}

namespace
{
//==============================================================================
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
