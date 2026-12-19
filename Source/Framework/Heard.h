/*
    kf::ui::heard - what a screen reader is told of a view, the same on every
    system (stage 5b, layer 6, decision 0197): JUCE's rules for which of its
    accessibility interfaces a view has (AccessibilityHandler, as Kalibre's
    JUCE carrier, JuceView::createAccessibilityHandler, builds one), so the
    Mac's VoiceOver, Windows' UI Automation and Linux's AT-SPI each answer
    as JUCE's did there. No JUCE. docs/framework/ui.md explains it.
*/

#pragma once

#include "Ui.h"

#include <algorithm>
#include <optional>
#include <string>

namespace kf::ui::heard
{
inline TextInput* textOf (const View& v) { return dynamic_cast<TextInput*> (const_cast<View*> (&v)); }

// Ticked or not (JUCE's isCheckable).
inline bool checkable (const View& v) { return v.tickState() >= 0; }
// Toggled by a screen reader (JUCE's toggle action).
inline bool togglable (const View& v) { return v.tickState() >= 0 || v.chosenState() >= 0; }

// Pressed by a screen reader (JUCE's press action).
inline bool pressable (const View& v)
{
    const auto r = v.role();
    return r == Role::button || r == Role::toggle || r == Role::radio || r == Role::menuItem || r == Role::listItem
        || r == Role::treeItem || r == Role::comboBox;
}

// A number between two ends, stepped (JUCE's value interface with a range).
inline bool ranged (const View& v)
{
    if (v.listRowCount() >= 0 || v.chosenState() >= 0 || v.spokenValue() || textOf (v) != nullptr) return false;
    const auto n = v.number();
    return n && n->minimum < n->maximum;
}

// Words a screen reader can set (an editable text box's).
inline bool editableText (const View& v)
{
    auto* t = textOf (v);
    return t != nullptr && ! t->readOnly() && v.role() == Role::textBox;
}

// Its value interface (JUCE's getValueInterface): words, a number, or a text box's.
inline bool hasValueInterface (const View& v)
{
    return textOf (v) != nullptr || (v.listRowCount() < 0 && v.chosenState() < 0 && (v.spokenValue() || v.number()));
}

// Its role as JUCE's carrier gives it: a read-only box is static text.
inline Role roleOf (const View& v)
{
    if (auto* t = textOf (v); t != nullptr && t->readOnly()) return Role::text;
    return v.role();
}

// What its value says (JUCE's getAccessibilityValueFromInterfaces), its ticks
// left to each system's own: a text box's words (stars for a password's),
// the words it speaks, or its number's.
inline std::optional<String> valueWords (const View& v)
{
    if (auto* t = textOf (v))
    {
        const int n = t->characterCount();
        if (t->hidesText()) return String (std::string ((size_t) n, '*'));
        return t->textIn ({ 0, n });
    }
    if (v.listRowCount() >= 0 || v.chosenState() >= 0) return std::nullopt;
    if (auto words = v.spokenValue()) return *words;
    if (auto n = v.number()) return n->text;
    return std::nullopt;
}

// A screen reader setting its value: a text box's words, or a number typed.
inline bool setValueWords (View& v, const String& s)
{
    if (editableText (v)) { textOf (v)->setAllText (s); return true; }
    if (v.number() && ! v.spokenValue() && v.listRowCount() < 0 && v.chosenState() < 0 && textOf (v) == nullptr) { v.setNumberText (s); return true; }
    return false;
}

// A screen reader's step up or down (JUCE's range: its interval).
inline bool step (View& v, double sign)
{
    if (! ranged (v)) return false;
    const auto n = *v.number();
    v.setNumber (std::clamp (n.value + sign * n.step, n.minimum, n.maximum));
    return true;
}

// Pressed: a tick box toggled, else its press (JUCE's order: toggle, then press).
inline bool press (View& v)
{
    if (checkable (v) && togglable (v) && v.toggle()) return true;
    return pressable (v) && v.activate();
}
// ---- a text box's words, moved through by a screen reader ----

// The words as characters (places in a TextInput count characters).
inline std::u32string charactersOf (const String& s)
{
    std::u32string out;
    const auto& u = s.toStdString();
    for (size_t i = 0; i < u.size();)
    {
        const auto c = (unsigned char) u[i];
        const int n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        char32_t x = n == 1 ? c : n == 2 ? (c & 0x1f) : n == 3 ? (c & 0x0f) : (c & 0x07);
        for (int k = 1; k < n && i + (size_t) k < u.size(); ++k) x = (x << 6) | ((unsigned char) u[i + (size_t) k] & 0x3f);
        out.push_back (x);
        i += (size_t) n;
    }
    return out;
}

inline String wordsOf (const std::u32string& t)
{
    std::string u;
    for (char32_t c : t)
    {
        if (c < 0x80) u += (char) c;
        else if (c < 0x800) { u += (char) (0xc0 | (c >> 6)); u += (char) (0x80 | (c & 0x3f)); }
        else if (c < 0x10000) { u += (char) (0xe0 | (c >> 12)); u += (char) (0x80 | ((c >> 6) & 0x3f)); u += (char) (0x80 | (c & 0x3f)); }
        else { u += (char) (0xf0 | (c >> 18)); u += (char) (0x80 | ((c >> 12) & 0x3f)); u += (char) (0x80 | ((c >> 6) & 0x3f)); u += (char) (0x80 | (c & 0x3f)); }
    }
    return String (std::move (u));
}

enum class Boundary { character, word, line, document };

// JUCE's AccessibilityTextHelpers::findTextBoundary: the next boundary of a
// letter, word, line or the whole from a place, forwards or back; includeThis:
// the place itself if it's one; spaceAfterWords: a word ends after the spaces
// that follow it (Windows' way). Proved against JUCE's own, place for place.
inline int textBoundary (const std::u32string& t, int at, Boundary b, bool forwards, bool includeThis, bool spaceAfterWords)
{
    const int n = (int) t.size();
    const int p = std::clamp (at, 0, n);
    const auto isSpace = [] (char32_t c) { return c == ' ' || (c >= 9 && c <= 13); };
    switch (b)
    {
        case Boundary::character:
            return std::clamp (at + (includeThis ? 0 : (forwards ? 1 : -1)), 0, n);
        case Boundary::word:
        {
            // In one direction: k-th character from the start of that direction.
            const auto move = [&] (auto charAt, int i)
            {
                const auto findIf = [&] (int from, bool space) { while (from < n && isSpace (charAt (from)) != space) ++from; return from; };
                int start = 0;
                if (! (i == 0 && includeThis))
                {
                    const int nudged = i - (i != 0 && includeThis ? 1 : 0);
                    start = findIf (nudged, spaceAfterWords);
                }
                return findIf (start, ! spaceAfterWords) - i;
            };
            if (forwards) return p + move ([&] (int k) { return t[(size_t) k]; }, p);
            return p - move ([&] (int k) { return t[(size_t) (n - 1 - k)]; }, n - p);
        }
        case Boundary::line:
        {
            if (forwards)
            {
                if (p != 0 && includeThis && t[(size_t) p - 1] == '\n') return p;
                int nl = p;
                while (nl < n && t[(size_t) nl] != '\n') ++nl;
                return nl + (nl == n ? 0 : 1);
            }
            int k = (p == 0 || includeThis) ? 0 : 1;   // back from the place: k-th character before it
            while (k < p && t[(size_t) (p - 1 - k)] != '\n') ++k;
            return p - k;
        }
        case Boundary::document:
            return forwards ? n : 0;
    }
    return p;
}
} // namespace kf::ui::heard
