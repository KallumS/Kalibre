// kf::String against JUCE's String (decision 0194, layer 2 of stage 3): every call Kalibre
// uses, on the same text, the same answers. Thousands of strings made by chance, with
// accents, emoji, Greek, unusual spaces, broken bytes and number-like text.
//
// JUCE's String turns broken bytes into U+FFFD when it's made; kf::String keeps the bytes
// it's given (they're Core's) and reads them as U+FFFD. So text kf gives back is compared
// as JUCE would hold it: each character as kf reads it, written again.
//
// JUCE's answers are kept (0199 layer 7, piece 8): the same scene is run on both kinds of
// text, each round's answers a line; JUCE's lines are kept as fingerprints in
// Tests/App/References/text/, and Kalibre's are checked against them. While JUCE is
// there, the kept ones are checked to be still its answers.
#include "Check.h"
#include "Chance.h"
#include "References.h"
#include "Text.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_core/juce_core.h>
#endif

#include <cmath>
#include <cstring>
#include <random>
#include <string>
#include <vector>

namespace
{
namespace refs = kal::testing::references;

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

// A character as UTF-8.
std::string utf8 (char32_t c)
{
    std::string s;
    if (c < 0x80) s += (char) c;
    else if (c < 0x800) { s += (char) (0xc0 | (c >> 6)); s += (char) (0x80 | (c & 0x3f)); }
    else if (c < 0x10000) { s += (char) (0xe0 | (c >> 12)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
    else { s += (char) (0xf0 | (c >> 18)); s += (char) (0x80 | ((c >> 12) & 0x3f)); s += (char) (0x80 | ((c >> 6) & 0x3f)); s += (char) (0x80 | (c & 0x3f)); }
    return s;
}

// Text as JUCE holds it: each character as read, written again (broken bytes U+FFFD).
std::string held (const kf::String& k)
{
    std::string s;
    for (int i = 0; i < k.length(); ++i) s += utf8 ((char32_t) k[i]);
    return s;
}
#if KALIBRE_TESTS_ASK_JUCE
std::string held (const juce::String& j) { return j.toStdString(); }
#endif

// Some text from inside `s`, so searches find something.
std::string pieceOf (std::mt19937& rng, const std::string& s)
{
    const kf::String k (s);
    const int len = k.length();
    if (len == 0 || rng() % 4 == 0) return randomText (rng, 2);
    const int a = (int) (rng() % (unsigned) len), b = a + 1 + (int) (rng() % 3);
    return held (k.substring (a, b));
}

int sign (int v) { return v < 0 ? -1 : (v > 0 ? 1 : 0); }

std::string bitsOf (double d)
{
    if (std::isnan (d)) return "nan";
    std::uint64_t u;
    std::memcpy (&u, &d, sizeof u);
    return std::to_string (u);
}

// A round's answers, written into one line.
struct Line
{
    std::string s;
    Line& operator<< (const std::string& t) { s += t; s += '\x1f'; return *this; }
    Line& operator<< (long long v) { return *this << std::to_string (v); }
    Line& operator<< (bool v) { return *this << std::string (v ? "1" : "0"); }
};

// One round of calls on one kind of text, its inputs given.
struct Round
{
    std::string a, b, x;
    int i = 0, n = 0;
    bool ic = false, inc = false;
};

template <typename S>
std::string answers (const Round& r)
{
    const S k (r.a), kb (r.b), kx (r.x);
    const int i = r.i, n = r.n;
    const bool ic = r.ic, inc = r.inc;
    const auto c = kb.isEmpty() ? (decltype (kb[0])) 'a' : kb[0];
    const int len = k.length();
    Line l;
    l << (long long) len << (long long) (i < len ? (std::uint32_t) k[i] : 0u) << (long long) (std::uint32_t) k.getLastCharacter()
      << k.isEmpty() << (long long) k.hashCode() << (long long) k.hashCode64() << (k == kb) << (k < kb)
      << (long long) sign (k.compare (kb)) << (long long) sign (k.compareIgnoreCase (kb)) << (long long) sign (k.compareNatural (kb))
      << (long long) sign (k.compareNatural (kb, true)) << k.equalsIgnoreCase (kb)
      << k.contains (kb) << k.containsIgnoreCase (kb) << k.containsChar (c) << k.containsAnyOf (kb) << k.containsOnly (kb)
      << k.containsNonWhitespaceChars() << k.startsWith (kb) << k.startsWithIgnoreCase (kb) << k.startsWithChar (c)
      << k.endsWith (kb) << k.endsWithIgnoreCase (kb) << k.endsWithChar (c)
      << (long long) k.indexOf (kb) << (long long) k.indexOf (i, kb) << (long long) k.indexOfIgnoreCase (kb) << (long long) k.indexOfIgnoreCase (i, kb)
      << (long long) k.indexOfChar (c) << (long long) k.indexOfChar (i, c) << (long long) k.lastIndexOf (kb) << (long long) k.lastIndexOfIgnoreCase (kb)
      << (long long) k.lastIndexOfChar (c) << (long long) k.indexOfAnyOf (kb, i, ic) << (long long) k.lastIndexOfAnyOf (kb, ic)
      << held (k.substring (i)) << held (k.substring (i, i + n)) << held (k.substring (n, i)) << held (k.dropLastCharacters (n))
      << held (k.getLastCharacters (n)) << held (k.upToFirstOccurrenceOf (kb, inc, ic)) << held (k.fromFirstOccurrenceOf (kb, inc, ic))
      << held (k.upToLastOccurrenceOf (kb, inc, ic)) << held (k.fromLastOccurrenceOf (kb, inc, ic))
      << held (k.initialSectionContainingOnly (kb)) << held (k.initialSectionNotContaining (kb))
      << held (k.trim()) << held (k.trimStart()) << held (k.trimEnd()) << held (k.trimCharactersAtStart (kb)) << held (k.trimCharactersAtEnd (kb))
      << held (k.toLowerCase()) << held (k.toUpperCase()) << held (k.replace (kb, kx, ic)) << held (k.replaceFirstOccurrenceOf (kb, kx, ic))
      << held (k.replaceSection (i, n, kx)) << held (k.replaceCharacter (c, '#'));
    // As many characters to put in as to take out, as JUCE asks.
    l << held (k.replaceCharacters (kb, S::repeatedString ("#", kb.length())))
      << held (k.removeCharacters (kb)) << held (k.retainCharacters (kb)) << held (k.quoted()) << held (k.quoted ('\''))
      << held (k.unquoted()) << k.isQuotedString() << held (k.paddedLeft (c, i + n)) << held (k.paddedRight (c, i + n))
      << (long long) k.getIntValue() << (long long) k.getLargeIntValue() << bitsOf (k.getDoubleValue()) << (long long) k.getTrailingIntValue()
      << (long long) k.getHexValue32() << held (S::charToString (c)) << held (S::repeatedString (kb, n)) << held (k + kb);
    return l.s;
}

std::vector<Round> rounds()
{
    std::vector<Round> all;
    std::mt19937 rng (194);
    for (int round = 0; round < 20000; ++round)
    {
        Round r;
        r.a = randomText (rng, 8);
        r.b = pieceOf (rng, r.a);
        r.x = randomText (rng, 2);
        const int len = kf::String (r.a).length();
        r.i = len == 0 ? 0 : (int) (rng() % (unsigned) (len + 1));
        r.n = (int) (rng() % 5);
        r.ic = rng() % 2 == 0;
        r.inc = rng() % 2 == 0;
        all.push_back (r);
    }
    return all;
}
}

TEST ("text (0194, layer 2): kf::String answers every call Kalibre uses as JUCE's String does, on 20,000 strings made by chance")
{
    const auto all = rounds();
    std::vector<std::string> ours;
    for (auto& r : all) ours.push_back (answers<kf::String> (r));
    // Kept a file per system: the system's own library answers here (a letter's case on
    // Windows, a number written), and Kalibre answers as JUCE did on each (Build 907).
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto& r : all) juces.push_back (answers<juce::String> (r));
    refs::keepOnThisSystem ("text/strings-by-chance", juces);
   #endif
    const int apart = refs::differingOnThisSystem ("text/strings-by-chance", ours, juces);
    std::printf ("  %d differences in 20,000 strings\n", apart);
    CHECK_EQ (apart, 0);
}

namespace
{
struct Number { double v = 0; int places = 0; bool sci = false; long long n = 0; };

// The one difference meant: JUCE's stops writing at 48 characters (1.8e308 with places
// comes out cut short); Kalibre's writes the number whole. Compared as JUCE wrote it.
std::string asJuceWrites (const std::string& s) { return s.substr (0, 48); }

template <typename S>
std::string answers (const Number& x)
{
    Line l;
    const auto written = asJuceWrites (held (S (x.v, x.places, x.sci)));
    l << held (S (x.v)) << held (S ((float) x.v)) << written << held (S (x.n)) << held (S ((int) x.n))
      << held (S::toHexString (x.n)) << bitsOf (S (written).getDoubleValue());
    return l.s;
}

std::vector<Number> numbers()
{
    std::vector<Number> all;
    std::mt19937 rng (1940);
    kal::testing::Uniform<double> unit (-1.0, 1.0);
    const double special[] = { 0.0, -0.0, 1.0, -1.0, 0.5, 1e6, 1e-5, 123456789.0, 1e20, 1e-20, 3.14159265358979,
                               std::numeric_limits<double>::infinity(), std::numeric_limits<double>::max(), 1.0 / 3.0 };
    for (int round = 0; round < 20000; ++round)
    {
        Number x;
        // Each draw a statement of its own: C++ leaves the order of a call's arguments, and of
        // + * |'s two sides, to the compiler, and Windows' and Linux's draw them the other
        // way round from the Mac's (Build 908).
        if (round < (int) std::size (special)) x.v = special[round];
        else { const double u = unit (rng); x.v = u * std::pow (10.0, (double) (int) (rng() % 30) - 12); }
        x.places = (int) (rng() % 9);
        x.sci = rng() % 3 == 0;
        x.n = (long long) (unit (rng) * 1e15);
        all.push_back (x);
    }
    return all;
}
}

TEST ("text (0194, layer 2): numbers written as JUCE writes them, and read back the same")
{
    const auto all = numbers();
    std::vector<std::string> ours;
    for (auto& x : all) ours.push_back (answers<kf::String> (x));
    // Kept a file per system: the system's own library answers here (a letter's case on
    // Windows, a number written), and Kalibre answers as JUCE did on each (Build 907).
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    for (auto& x : all) juces.push_back (answers<juce::String> (x));
    refs::keepOnThisSystem ("text/numbers-by-chance", juces);
   #endif
    const int apart = refs::differingOnThisSystem ("text/numbers-by-chance", ours, juces);
    std::printf ("  %d differences in 20,000 numbers\n", apart);
    CHECK_EQ (apart, 0);
}

TEST ("text (0194, layer 6): << appends as JUCE's does, text, characters and every kind of number")
{
    kf::String k;
    const double d = 0.1 + 0.2;
    k << "Took " << 3 << " of " << (long long) 9000000000LL << ", " << 2.5f << " and " << d << " s" << (unsigned char) 7 << (short) -4
      << (unsigned long) 12 << 'x' << kf::String ("caf\xc3\xa9");
   #if KALIBRE_TESTS_ASK_JUCE
    {
        juce::String j;
        j << "Took " << 3 << " of " << (juce::int64) 9000000000LL << ", " << 2.5f << " and " << d << " s" << (unsigned char) 7 << (short) -4
          << (unsigned long) 12 << 'x' << juce::String::fromUTF8 ("caf\xc3\xa9");   // the same characters (JUCE reads plain bytes as Latin-1)
        refs::keepText ("text/appended.txt", kf::String (j.toStdString()));
    }
   #endif
    CHECK_EQ (k.toStdString(), refs::kept ("text/appended.txt").toStdString());
}
