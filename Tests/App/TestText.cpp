// kf::String against JUCE's String (decision 0194, layer 2 of stage 3): every call Kalibre
// uses, on the same text, the same answers. Thousands of strings made by chance, with
// accents, emoji, Greek, unusual spaces, broken bytes and number-like text.
//
// JUCE's String turns broken bytes into U+FFFD when it's made; kf::String keeps the bytes
// it's given (they're Core's) and reads them as U+FFFD. So text kf gives back is compared
// as JUCE would hold it: juce::String made from its bytes.
#include "Check.h"
#include "Text.h"

#include <juce_core/juce_core.h>

#include <cmath>
#include <cstring>
#include <random>

namespace
{
const char* const pieces[] = {
    "a", "b", "B", "z", "Z", "e", "E", "x", "0", "1", "5", "9", " ", " ", "\t", "\n", ".", "/", "-", "+", "_",
    "\"", "'", "\xc3\xa9", "\xc3\x89", "\xc3\x9f", "\xc4\xb0", "\xc4\xb1", "\xce\xa3", "\xcf\x83", "\xcf\x82",
    "\xe2\x82\xac", "\xf0\x9f\x8e\xb9", "\xc2\xa0", "\xe3\x80\x80", "\xe2\x80\x83", "\xe2\x85\xab", "\xd9\xa1",
    "\xff", "\xe2\x82", "\x80", "nan", "inf", "Track ", "10", "02", "1.5e3", ".25",
};

std::string randomText (std::mt19937& rng, int most)
{
    std::string s;
    const int n = (int) (rng() % (unsigned) (most + 1));
    for (int i = 0; i < n; ++i) s += pieces[rng() % std::size (pieces)];
    return s;
}

// Some text from inside `s`, so searches find something.
std::string pieceOf (std::mt19937& rng, const std::string& s)
{
    const juce::String j (s);
    const int len = j.length();
    if (len == 0 || rng() % 4 == 0) return randomText (rng, 2);
    const int a = (int) (rng() % (unsigned) len), b = a + 1 + (int) (rng() % 3);
    return j.substring (a, b).toStdString();
}

juce::String asJuce (const kf::String& k) { return juce::String (k.toStdString()); }

int sign (int v) { return v < 0 ? -1 : (v > 0 ? 1 : 0); }

bool sameDouble (double a, double b) { return (std::isnan (a) && std::isnan (b)) || std::memcmp (&a, &b, sizeof a) == 0; }

int failures = 0;
void same (bool ok, const char* what, const std::string& a, const std::string& b = {})
{
    if (ok) return;
    if (++failures <= 20)
        std::printf ("  differs: %s on \"%s\" \"%s\"\n", what, juce::String (a).replace ("\n", "\\n").toRawUTF8(), juce::String (b).replace ("\n", "\\n").toRawUTF8());
}
#define SAME_STR(call) same (asJuce (k.call) == j.call, #call, a, b)
#define SAME_INT(call) same ((long long) (k.call) == (long long) (j.call), #call, a, b)
#define SAME_SIGN(call) same (sign (k.call) == sign (j.call), #call, a, b)
}

TEST ("text (0194, layer 2): kf::String answers every call Kalibre uses as JUCE's String does, on 20,000 strings made by chance")
{
    failures = 0;
    std::mt19937 rng (194);
    for (int round = 0; round < 20000; ++round)
    {
        const std::string a = randomText (rng, 8), b = pieceOf (rng, a), x = randomText (rng, 2);
        const kf::String k (a), kb (b), kx (x);
        const juce::String j (a), jb (b), jx (x);
        const int len = j.length();
        const int i = len == 0 ? 0 : (int) (rng() % (unsigned) (len + 1));
        const int n = (int) (rng() % 5);
        const bool ic = rng() % 2 == 0, inc = rng() % 2 == 0;
        const juce::juce_wchar c = jb.isEmpty() ? (juce::juce_wchar) 'a' : jb[0];

        same (k.length() == len, "length", a);
        same ((juce::juce_wchar) k[i] == (i < len ? j[i] : 0), "operator[]", a);
        same ((juce::juce_wchar) k.getLastCharacter() == j.getLastCharacter(), "getLastCharacter", a);
        same (k.isEmpty() == j.isEmpty(), "isEmpty", a);
        same (k.hashCode() == j.hashCode() && k.hashCode64() == j.hashCode64(), "hashCode", a);
        same ((k == kb) == (j == jb) && (k < kb) == (j < jb), "== and <", a, b);
        SAME_SIGN (compare (kb.toStdString()));
        same (sign (k.compare (kb)) == sign (j.compare (jb)), "compare", a, b);
        same (sign (k.compareIgnoreCase (kb)) == sign (j.compareIgnoreCase (jb)), "compareIgnoreCase", a, b);
        same (sign (k.compareNatural (kb)) == sign (j.compareNatural (jb)), "compareNatural", a, b);
        same (sign (k.compareNatural (kb, true)) == sign (j.compareNatural (jb, true)), "compareNatural (case)", a, b);
        same (k.equalsIgnoreCase (kb) == j.equalsIgnoreCase (jb), "equalsIgnoreCase", a, b);

        same (k.contains (kb) == j.contains (jb), "contains", a, b);
        same (k.containsIgnoreCase (kb) == j.containsIgnoreCase (jb), "containsIgnoreCase", a, b);
        same (k.containsChar ((char32_t) c) == j.containsChar (c), "containsChar", a, b);
        same (k.containsAnyOf (kb) == j.containsAnyOf (jb), "containsAnyOf", a, b);
        same (k.containsOnly (kb) == j.containsOnly (jb), "containsOnly", a, b);
        same (k.containsNonWhitespaceChars() == j.containsNonWhitespaceChars(), "containsNonWhitespaceChars", a);
        same (k.startsWith (kb) == j.startsWith (jb), "startsWith", a, b);
        same (k.startsWithIgnoreCase (kb) == j.startsWithIgnoreCase (jb), "startsWithIgnoreCase", a, b);
        same (k.startsWithChar ((char32_t) c) == j.startsWithChar (c), "startsWithChar", a, b);
        same (k.endsWith (kb) == j.endsWith (jb), "endsWith", a, b);
        same (k.endsWithIgnoreCase (kb) == j.endsWithIgnoreCase (jb), "endsWithIgnoreCase", a, b);
        same (k.endsWithChar ((char32_t) c) == j.endsWithChar (c), "endsWithChar", a, b);
        same (k.indexOf (kb) == j.indexOf (jb), "indexOf", a, b);
        same (k.indexOf (i, kb) == j.indexOf (i, jb), "indexOf (start)", a, b);
        same (k.indexOfIgnoreCase (kb) == j.indexOfIgnoreCase (jb), "indexOfIgnoreCase", a, b);
        same (k.indexOfIgnoreCase (i, kb) == j.indexOfIgnoreCase (i, jb), "indexOfIgnoreCase (start)", a, b);
        same (k.indexOfChar ((char32_t) c) == j.indexOfChar (c), "indexOfChar", a, b);
        same (k.indexOfChar (i, (char32_t) c) == j.indexOfChar (i, c), "indexOfChar (start)", a, b);
        same (k.lastIndexOf (kb) == j.lastIndexOf (jb), "lastIndexOf", a, b);
        same (k.lastIndexOfIgnoreCase (kb) == j.lastIndexOfIgnoreCase (jb), "lastIndexOfIgnoreCase", a, b);
        same (k.lastIndexOfChar ((char32_t) c) == j.lastIndexOfChar (c), "lastIndexOfChar", a, b);
        same (k.indexOfAnyOf (kb, i, ic) == j.indexOfAnyOf (jb, i, ic), "indexOfAnyOf", a, b);
        same (k.lastIndexOfAnyOf (kb, ic) == j.lastIndexOfAnyOf (jb, ic), "lastIndexOfAnyOf", a, b);

        same (asJuce (k.substring (i)) == j.substring (i), "substring", a);
        same (asJuce (k.substring (i, i + n)) == j.substring (i, i + n), "substring (end)", a);
        same (asJuce (k.substring (n, i)) == j.substring (n, i), "substring (end before start)", a);
        same (asJuce (k.dropLastCharacters (n)) == j.dropLastCharacters (n), "dropLastCharacters", a);
        same (asJuce (k.getLastCharacters (n)) == j.getLastCharacters (n), "getLastCharacters", a);
        same (asJuce (k.upToFirstOccurrenceOf (kb, inc, ic)) == j.upToFirstOccurrenceOf (jb, inc, ic), "upToFirstOccurrenceOf", a, b);
        same (asJuce (k.fromFirstOccurrenceOf (kb, inc, ic)) == j.fromFirstOccurrenceOf (jb, inc, ic), "fromFirstOccurrenceOf", a, b);
        same (asJuce (k.upToLastOccurrenceOf (kb, inc, ic)) == j.upToLastOccurrenceOf (jb, inc, ic), "upToLastOccurrenceOf", a, b);
        same (asJuce (k.fromLastOccurrenceOf (kb, inc, ic)) == j.fromLastOccurrenceOf (jb, inc, ic), "fromLastOccurrenceOf", a, b);
        same (asJuce (k.initialSectionContainingOnly (kb)) == j.initialSectionContainingOnly (jb), "initialSectionContainingOnly", a, b);
        same (asJuce (k.initialSectionNotContaining (kb)) == j.initialSectionNotContaining (jb), "initialSectionNotContaining", a, b);

        same (asJuce (k.trim()) == j.trim(), "trim", a);
        same (asJuce (k.trimStart()) == j.trimStart(), "trimStart", a);
        same (asJuce (k.trimEnd()) == j.trimEnd(), "trimEnd", a);
        same (asJuce (k.trimCharactersAtStart (kb)) == j.trimCharactersAtStart (jb), "trimCharactersAtStart", a, b);
        same (asJuce (k.trimCharactersAtEnd (kb)) == j.trimCharactersAtEnd (jb), "trimCharactersAtEnd", a, b);
        same (asJuce (k.toLowerCase()) == j.toLowerCase(), "toLowerCase", a);
        same (asJuce (k.toUpperCase()) == j.toUpperCase(), "toUpperCase", a);
        same (asJuce (k.replace (kb, kx, ic)) == j.replace (jb, jx, ic), "replace", a, b);
        same (asJuce (k.replaceFirstOccurrenceOf (kb, kx, ic)) == j.replaceFirstOccurrenceOf (jb, jx, ic), "replaceFirstOccurrenceOf", a, b);
        same (asJuce (k.replaceSection (i, n, kx)) == j.replaceSection (i, n, jx), "replaceSection", a, x);
        same (asJuce (k.replaceCharacter ((char32_t) c, U'#')) == j.replaceCharacter (c, '#'), "replaceCharacter", a, b);
        {
            // As many characters to put in as to take out, as JUCE asks.
            const juce::String with = juce::String::repeatedString ("#", jb.length());
            same (asJuce (k.replaceCharacters (kb, kf::String (with.toStdString()))) == j.replaceCharacters (jb, with), "replaceCharacters", a, b);
        }
        same (asJuce (k.removeCharacters (kb)) == j.removeCharacters (jb), "removeCharacters", a, b);
        same (asJuce (k.retainCharacters (kb)) == j.retainCharacters (jb), "retainCharacters", a, b);
        same (asJuce (k.quoted()) == j.quoted() && asJuce (k.quoted ('\'')) == j.quoted ('\''), "quoted", a);
        same (asJuce (k.unquoted()) == j.unquoted(), "unquoted", a);
        same (k.isQuotedString() == j.isQuotedString(), "isQuotedString", a);
        same (asJuce (k.paddedLeft ((char32_t) c, i + n)) == j.paddedLeft (c, i + n), "paddedLeft", a, b);
        same (asJuce (k.paddedRight ((char32_t) c, i + n)) == j.paddedRight (c, i + n), "paddedRight", a, b);

        same (k.getIntValue() == j.getIntValue(), "getIntValue", a);
        same (k.getLargeIntValue() == j.getLargeIntValue(), "getLargeIntValue", a);
        same (sameDouble (k.getDoubleValue(), j.getDoubleValue()), "getDoubleValue", a);
        same (k.getTrailingIntValue() == j.getTrailingIntValue(), "getTrailingIntValue", a);
        same (k.getHexValue32() == j.getHexValue32(), "getHexValue32", a);
        same (asJuce (kf::String::charToString ((char32_t) c)) == juce::String::charToString (c), "charToString", b);
        same (asJuce (kf::String::repeatedString (kb, n)) == juce::String::repeatedString (jb, n), "repeatedString", b);
        same (asJuce (k + kb) == j + jb, "+", a, b);
    }
    std::printf ("  %d differences in 20,000 strings\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("text (0194, layer 2): numbers written as JUCE writes them, and read back the same")
{
    failures = 0;
    std::mt19937 rng (1940);
    std::uniform_real_distribution<double> unit (-1.0, 1.0);
    const double special[] = { 0.0, -0.0, 1.0, -1.0, 0.5, 1e6, 1e-5, 123456789.0, 1e20, 1e-20, 3.14159265358979,
                               std::numeric_limits<double>::infinity(), std::numeric_limits<double>::max(), 1.0 / 3.0 };
    for (int round = 0; round < 20000; ++round)
    {
        const double v = round < (int) std::size (special) ? special[round] : unit (rng) * std::pow (10.0, (double) (int) (rng() % 30) - 12);
        const int places = (int) (rng() % 9);
        const bool sci = rng() % 3 == 0;
        const std::string a = std::to_string (v), b;
        same (asJuce (kf::String (v)) == juce::String (v), "String (double)", a);
        same (asJuce (kf::String ((float) v)) == juce::String ((float) v), "String (float)", a);
        {
            // The one difference meant: JUCE's stops writing at 48 characters (1.8e308 with
            // places comes out cut short); Kalibre's writes the number whole.
            const auto mine = asJuce (kf::String (v, places, sci)), theirs = juce::String (v, places, sci);
            same (mine == theirs || (theirs.length() == 48 && mine.startsWith (theirs)), "String (double, places)", a);
        }
        const auto n = (long long) (unit (rng) * 1e15);
        same (asJuce (kf::String (n)) == juce::String ((juce::int64) n), "String (int64)", a);
        same (asJuce (kf::String ((int) n)) == juce::String ((int) n), "String (int)", a);
        same (asJuce (kf::String::toHexString (n)) == juce::String::toHexString ((juce::int64) n), "toHexString", a);
        const auto written = juce::String (v, places, sci);
        same (sameDouble (kf::String (written.toStdString()).getDoubleValue(), written.getDoubleValue()), "read back", written.toStdString());
    }
    std::printf ("  %d differences in 20,000 numbers\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("text (0194, layer 6): << appends as JUCE's does, text, characters and every kind of number")
{
    juce::String j;
    kf::String k;
    const double d = 0.1 + 0.2;
    j << "Took " << 3 << " of " << (juce::int64) 9000000000LL << ", " << 2.5f << " and " << d << " s" << (unsigned char) 7 << (short) -4
      << (unsigned long) 12 << 'x' << juce::String ("caf\xc3\xa9");
    k << "Took " << 3 << " of " << (long long) 9000000000LL << ", " << 2.5f << " and " << d << " s" << (unsigned char) 7 << (short) -4
      << (unsigned long) 12 << 'x' << juce::String ("caf\xc3\xa9");
    CHECK_EQ (k.toStdString(), j.toStdString());
}
