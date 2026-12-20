// kf::String (decision 0194, layer 2 of stage 3): Kalibre's own text, on its own.
// Against JUCE's String on the same text: Tests/App/TestText.cpp.
#include "Check.h"
#include "Text.h"

#include <cmath>
#include <cstdio>
#include <string>

using kf::String;

namespace
{
std::string s (const String& t) { return t.toStdString(); }
}

TEST ("text: a kf::String is Core's std::string, nothing copied or changed")
{
    const std::string core = "Caf\xc3\xa9 \xf0\x9f\x8e\xb9";   // "Café 🎹"
    const String t (core);
    const std::string& back = t;
    CHECK_EQ (back, core);
    CHECK (&static_cast<const std::string&> (t) == &t.toStdString());
    CHECK_EQ (t.getNumBytesAsUTF8(), (int) core.size());
    CHECK_EQ (t.length(), 6);   // characters, not bytes
}

TEST ("text: counting, cutting and searching go by characters")
{
    const String t ("\xc3\xa9t\xc3\xa9 \xe2\x82\xac" "5");   // "été €5"
    CHECK_EQ (t.length(), 6);
    CHECK_EQ ((std::uint32_t) t[0], (std::uint32_t) 0xe9);
    CHECK_EQ ((std::uint32_t) t[4], (std::uint32_t) 0x20ac);
    CHECK_EQ ((std::uint32_t) t[9], (std::uint32_t) 0);
    CHECK_EQ (s (t.substring (1, 3)), std::string ("t\xc3\xa9"));
    CHECK_EQ (t.indexOf ("\xe2\x82\xac"), 4);
    CHECK_EQ (t.indexOfChar (U'5'), 5);
    CHECK_EQ (t.lastIndexOf ("\xc3\xa9"), 2);
    CHECK_EQ (s (t.dropLastCharacters (2)), std::string ("\xc3\xa9t\xc3\xa9 "));
    CHECK_EQ (s (t.getLastCharacters (2)), std::string ("\xe2\x82\xac" "5"));
    CHECK_EQ (s (t.substring (40)), std::string());
    CHECK_EQ (s (t.substring (-3, 1)), std::string ("\xc3\xa9"));
}

TEST ("text: broken bytes read as U+FFFD, as JUCE reads them")
{
    const String t (std::string ("a\xff" "b\xe2\x82" "c"));
    CHECK_EQ (t.length(), 5);   // a, U+FFFD, b, U+FFFD (the two bytes of a cut-off euro), c
    CHECK_EQ ((std::uint32_t) t[1], (std::uint32_t) 0xfffd);
    CHECK_EQ ((std::uint32_t) t[3], (std::uint32_t) 0xfffd);
    CHECK_EQ ((std::uint32_t) t[4], (std::uint32_t) 'c');
}

TEST ("text: JUCE's calls, by hand")
{
    CHECK_EQ (s (String ("  Lead Vox \t").trim()), std::string ("Lead Vox"));
    CHECK_EQ (s (String ("Piano.wav").upToLastOccurrenceOf (".", false, false)), std::string ("Piano"));
    CHECK_EQ (s (String ("a/b/c").fromLastOccurrenceOf ("/", false, false)), std::string ("c"));
    CHECK_EQ (s (String ("a/b/c").fromFirstOccurrenceOf ("x", false, false)), std::string());
    CHECK_EQ (s (String ("a/b/c").upToFirstOccurrenceOf ("x", false, false)), std::string ("a/b/c"));
    CHECK_EQ (s (String ("kick").quoted()), std::string ("\"kick\""));
    CHECK_EQ (s (String ("\"kick\"").unquoted()), std::string ("kick"));
    CHECK_EQ (s (String ("7").paddedLeft ('0', 3)), std::string ("007"));
    CHECK_EQ (s (String ("aXbx").replace ("x", "-", true)), std::string ("a-b-"));
    CHECK (String ("Strings").containsIgnoreCase ("RING"));
    CHECK (String ("Strings").startsWithIgnoreCase ("str"));
    CHECK (String ("Strings.nki").endsWithIgnoreCase (".NKI"));
    CHECK_EQ (String ("  -42 bars").getIntValue(), -42);
    CHECK_EQ (String ("Track 12").getTrailingIntValue(), 12);
    CHECK_EQ (String ("1.5e3").getDoubleValue(), 1500.0);
    CHECK_EQ (String ("+.25").getDoubleValue(), 0.25);
    CHECK (std::isnan (String ("nan").getDoubleValue()));
    CHECK_EQ (String ("x").getDoubleValue(), 0.0);
    CHECK_EQ (String ("ff").getHexValue32(), 255);
    CHECK_EQ (s (String::toHexString (255)), std::string ("ff"));
    CHECK_EQ (s (String (2.5)), std::string ("2.5"));
    CHECK_EQ (s (String (1.0 / 3.0, 2)), std::string ("0.33"));
    CHECK_EQ (s (String (-7)), std::string ("-7"));
}

TEST ("text: an exponent too long for an int wraps round as JUCE's does, the same on every system")
{
    // JUCE's readDoubleValue gathers an exponent's digits in an int and lets
    // it overflow, which C++ leaves undefined: each compiler may do as it
    // likes. In practice it wraps round, modulo 2^32, and JUCE's JSON reader
    // has given that on Linux's GCC (where Kalibre's copy gave something
    // else). So Kalibre wraps on purpose, in arithmetic C++ defines.
    CHECK_EQ (String ("1e4294967297").getDoubleValue(), 10.0);       // 2^32 + 1 wraps to 1
    CHECK_EQ (String ("2e4294967296").getDoubleValue(), 2.0);        // 2^32 wraps to 0
    CHECK_EQ (String ("3e2147483648").getDoubleValue(), 0.0);        // 2^31 wraps below zero
    const auto negative = String ("-35821693E3360636690").getDoubleValue();
    CHECK_EQ (negative, 0.0);
    CHECK (std::signbit (negative));
    CHECK_EQ (String ("5e-4294967295").getDoubleValue(), 50.0);      // -(2^32 - 1) wraps to 1
    CHECK_EQ (String ("7e-2147483648").getDoubleValue(), 0.0);       // -(2^31) stays below zero
}

TEST ("text: a number written with many decimals stops at 48 characters, as JUCE's does (its stream's room)")
{
    // JUCE writes a number through a stream into 48 characters of room: what doesn't fit
    // is left off (found by the settings files' readings of 1.0e300, piece 8 of layer 7).
    auto full = [] (const char* format, double n, int places)
    {
        char buffer[400];
        std::snprintf (buffer, sizeof buffer, format, places, n);
        return std::string (buffer);
    };
    CHECK_EQ (s (String (1.0e300, 17)), full ("%.*f", 1.0e300, 17).substr (0, 48));
    CHECK_EQ (s (String (1.0e300, 17)).size(), (size_t) 48);
    CHECK_EQ (s (String (-123456789.0, 45)), full ("%.*f", -123456789.0, 45).substr (0, 48));
    CHECK_EQ (s (String (1.0e300, 60, true)), full ("%.*e", 1.0e300, 60).substr (0, 48));
    // What fits is whole.
    CHECK_EQ (s (String (1500.0, 17)), std::string ("1500.00000000000000000"));
    CHECK_EQ (s (String (1.0e300, 17, true)), full ("%.*e", 1.0e300, 17));
}

TEST ("text: natural order puts Track 2 before Track 10, and ignores case unless asked")
{
    CHECK (String ("Track 2").compareNatural ("Track 10") < 0);
    CHECK (String ("Track 10").compareNatural ("Track 2") > 0);
    CHECK (String ("strings").compareNatural ("Strings") == 0);
    CHECK (String ("strings").compareNatural ("Strings", true) != 0);
    CHECK (String ("a01").compareNatural ("a1") != 0);
}

TEST ("text: half a character joined to the other half stays two broken ones, as JUCE's joining does")
{
    const String a (std::string ("a\xe2\x82")), b (std::string ("\x80" "b"));
    CHECK_EQ ((a + b).length(), 4);   // a, U+FFFD, U+FFFD, b: never the U+2080 the bytes would make
    String c (a);
    c += b;
    CHECK_EQ (c.length(), 4);
    CHECK (String (std::string ("\xff")) == String (std::string ("\xe2\x82")));   // both read as U+FFFD
}

namespace
{
// Another program's text type, as JUCE's String is to kf: its UTF-8 from toStdString().
struct TheirText
{
    std::string s;
    std::string toStdString() const { return s; }
};
bool takesOurs (const kf::String& t) { return t == "caf\xc3\xa9"; }
}

TEST ("text: another program's text (JUCE's, until the views move) is taken where kf's is asked for, as it is")
{
    const TheirText theirs { "caf\xc3\xa9" };
    CHECK (takesOurs (theirs));
    const kf::String ours = theirs;
    CHECK_EQ (ours.length(), 4);
    CHECK (ours == kf::String (theirs));
    CHECK (TheirText {} .s.empty() && kf::String (TheirText {}).isEmpty());
    // kf's own is copied as itself, not through the bridge.
    const kf::String again (ours);
    CHECK (again == ours);
}

TEST ("text: << builds a message as JUCE's does, text and numbers and another program's text")
{
    kf::String m = "Found ";
    m << 3 << " of " << 12LL << ": " << 'x' << " " << std::string ("ok") << " " << TheirText { "caf\xc3\xa9" } << " " << 0.5;
    CHECK_EQ (m.toStdString(), std::string ("Found 3 of 12: x ok caf\xc3\xa9 ") + kf::String (0.5).toStdString());
}

TEST ("text: another program's text added to kf's, either side, is kf's")
{
    const kf::String ours = " and ";
    const TheirText theirs { "caf\xc3\xa9" };
    const kf::String a = theirs + ours, b = ours + theirs;
    CHECK_EQ (a.toStdString(), std::string ("caf\xc3\xa9 and "));
    CHECK_EQ (b.toStdString(), std::string (" and caf\xc3\xa9"));
}
