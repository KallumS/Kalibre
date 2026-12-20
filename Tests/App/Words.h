/*
    Words - a list of words for the tests, shaped as JUCE's StringArray was (add, contains,
    indexOf, joinIntoString, an int size), on Kalibre's own text and kf's StringArray calls
    (Source/Framework/Text.h: kf::contains, kf::indexOf, kf::join, kf::sort and the rest,
    each with JUCE's answers). JUCE's StringArray goes with JUCE (0199 layer 7, piece 8,
    step d): the tests that listed words in one list them in this, an API move.
*/
#pragma once

#include "Text.h"

#include <utility>
#include <vector>

namespace kal::testing
{
struct Words : std::vector<kf::String>
{
    Words() = default;
    Words (std::vector<kf::String> v) : std::vector<kf::String> (std::move (v)) {}
    Words (std::initializer_list<kf::String> l) : std::vector<kf::String> (l) {}

    static Words fromLines (const kf::String& text) { return kf::fromLines (text); }
    static Words fromTokens (const kf::String& text, bool preserveQuoted) { return kf::fromTokens (text, preserveQuoted); }
    static Words fromTokens (const kf::String& text, const kf::String& breaks, const kf::String& quotes) { return kf::fromTokens (text, breaks, quotes); }

    int size() const noexcept { return (int) std::vector<kf::String>::size(); }
    bool isEmpty() const noexcept { return empty(); }
    void add (const kf::String& s) { push_back (s); }
    bool addIfNotAlreadyThere (const kf::String& s, bool ignoreCase = false) { return kf::addIfNotAlreadyThere (*this, s, ignoreCase); }
    bool contains (const kf::String& s, bool ignoreCase = false) const { return kf::contains (*this, s, ignoreCase); }
    int indexOf (const kf::String& s, bool ignoreCase = false, int start = 0) const { return kf::indexOf (*this, s, ignoreCase, start); }
    kf::String joinIntoString (const kf::String& separator) const { return kf::join (*this, separator); }
    void sort (bool ignoreCase) { kf::sort (*this, ignoreCase); }
    void sortNatural() { kf::sortNatural (*this); }
    void removeDuplicates (bool ignoreCase) { kf::removeDuplicates (*this, ignoreCase); }
    void removeEmptyStrings (bool whitespaceToo = true) { kf::removeEmptyStrings (*this, whitespaceToo); }
    void removeString (const kf::String& s, bool ignoreCase = false) { kf::removeString (*this, s, ignoreCase); }
};
} // namespace kal::testing
