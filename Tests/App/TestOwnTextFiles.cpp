// Layer 6, piece 7 (decision 0199): what the engine needed from kf::String and kf::File
// to leave JUCE's text and files, each proved against JUCE's on input made by chance.
#include "Check.h"
#include "Text.h"

#include <juce_core/juce_core.h>

#include <cstring>
#include <random>

namespace
{
const char* const pieces[] = {
    "a", "b", "B", "z", "Z", "e", "E", "0", "1", "9", " ", "\t", "\n", "\r", "\r\n", ",", ";", "|", ":", "\"", "'",
    "\xc3\xa9", "\xc3\x89", "\xce\xa3", "\xcf\x83", "\xe2\x82\xac", "\xf0\x9f\x8e\xb9", "\xc2\xa0", "\xff", "\xe2\x82",
    "Track ", "track ", "10", "2", "02", "Strings", "STRINGS",
};

std::string randomText (std::mt19937& rng, int most)
{
    std::string s;
    const int n = (int) (rng() % (unsigned) (most + 1));
    for (int i = 0; i < n; ++i) s += pieces[rng() % std::size (pieces)];
    return s;
}

int failures = 0;
void same (bool ok, const char* what, const std::string& a)
{
    if (ok) return;
    if (++failures <= 20)
        std::printf ("  differs: %s on \"%s\"\n", what, juce::String (a).replace ("\n", "\\n").replace ("\r", "\\r").toRawUTF8());
}

bool sameList (const std::vector<kf::String>& k, const juce::StringArray& j)
{
    if ((int) k.size() != j.size()) return false;
    for (int i = 0; i < j.size(); ++i)
        if (juce::String (k[(size_t) i].toStdString()) != j[i]) return false;
    return true;
}

// The same list, in kf's and in JUCE's.
std::vector<kf::String> listOf (std::mt19937& rng, juce::StringArray& j)
{
    std::vector<kf::String> k;
    const int n = (int) (rng() % 7);
    for (int i = 0; i < n; ++i)
    {
        const auto s = rng() % 3 == 0 && ! k.empty() ? k[rng() % k.size()].toStdString() : randomText (rng, 3);
        k.emplace_back (s);
        j.add (juce::String (s));
    }
    return k;
}
}

TEST ("stage 6 (0199, layer 6): a list of text is cut, searched, cleaned and sorted as JUCE's StringArray does, on 20,000 made by chance")
{
    failures = 0;
    std::mt19937 rng (1997);
    const char* const breaks[] = { ",", ";", " ", ":", "|", " \t", ",;", "\xc3\xa9", "" };
    const char* const quotes[] = { "", "\"", "\"'" };
    for (int round = 0; round < 20000; ++round)
    {
        const std::string a = randomText (rng, 10);
        const auto br = breaks[rng() % std::size (breaks)], qu = quotes[rng() % std::size (quotes)];
        same (sameList (kf::fromTokens (a, br, qu), juce::StringArray::fromTokens (juce::String (a), br, qu)), "fromTokens", a);
        const bool keepQuoted = rng() % 2 == 0;
        same (sameList (kf::fromTokens (a, keepQuoted), juce::StringArray::fromTokens (juce::String (a), keepQuoted)), "fromTokens (spaces)", a);
        same (sameList (kf::fromLines (a), juce::StringArray::fromLines (juce::String (a))), "fromLines", a);

        juce::StringArray j;
        auto k = listOf (rng, j);
        const std::string s = rng() % 2 == 0 && ! k.empty() ? k[rng() % k.size()].toStdString() : randomText (rng, 2);
        const bool ic = rng() % 2 == 0;
        const int start = (int) (rng() % 5) - 1;
        same (kf::indexOf (k, s, ic, start) == j.indexOf (juce::String (s), ic, start), "indexOf", s);
        same (kf::contains (k, s, ic) == j.contains (juce::String (s), ic), "contains", s);
        switch (rng() % 7)
        {
            case 0: same (kf::addIfNotAlreadyThere (k, s, ic) == j.addIfNotAlreadyThere (juce::String (s), ic), "addIfNotAlreadyThere", s); break;
            case 1: kf::removeDuplicates (k, ic); j.removeDuplicates (ic); break;
            case 2: kf::removeEmptyStrings (k, ic); j.removeEmptyStrings (ic); break;
            case 3: kf::removeString (k, s, ic); j.removeString (juce::String (s), ic); break;
            case 4: kf::sort (k, ic); j.sort (ic); break;
            case 5: kf::sortNatural (k); j.sortNatural(); break;
            default: same (juce::String (kf::join (k, s).toStdString()) == j.joinIntoString (juce::String (s)), "join", s); break;
        }
        same (sameList (k, j), "the list after", a);
    }
    std::printf ("  %d differences in 20,000 rounds\n", failures);
    CHECK_EQ (failures, 0);
}

TEST ("stage 6 (0199, layer 6): text is copied into a buffer of a given size as JUCE's String::copyToUTF8 copies it, on 20,000 made by chance")
{
    failures = 0;
    std::mt19937 rng (2026);
    for (int round = 0; round < 20000; ++round)
    {
        std::string a = randomText (rng, 12);
        if (rng() % 8 == 0) a.insert ((size_t) (rng() % (a.size() + 1)), 1, '\0');
        const kf::String k (a);
        const auto j = juce::String::fromUTF8 (a.data(), (int) a.size());
        const auto need = j.copyToUTF8 (nullptr, 0);
        same (k.copyToUTF8 (nullptr, 0) == need, "bytes needed", a);
        const auto size = (std::size_t) (rng() % (need + 3));
        char kb[512], jb[512];
        std::memset (kb, 0x55, sizeof kb);
        std::memset (jb, 0x55, sizeof jb);
        const auto kn = k.copyToUTF8 (kb, size);
        const auto jn = j.copyToUTF8 (jb, size);
        same (kn == jn && std::memcmp (kb, jb, sizeof kb) == 0, "copied", a);
    }
    std::printf ("  %d differences in 20,000 rounds\n", failures);
    CHECK_EQ (failures, 0);
}
