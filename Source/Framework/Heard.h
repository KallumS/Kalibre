/*
    kf::ui::heard - what a screen reader is told of a view, the same on every
    system (stage 5b, layer 6, decision 0197; written again, 0201): which of the
    things a screen reader asks of a view it answers (its tick, its press, its
    number and steps, its words), from the view's own role and state, so the
    Mac's VoiceOver, Windows' UI Automation and Linux's AT-SPI each hear the same
    of it; and how a screen reader moves through a text box's words.
    docs/framework/ui.md explains it.
*/

#pragma once

#include "Ui.h"

#include <algorithm>
#include <optional>
#include <string>

namespace kf::ui::heard
{
inline TextInput* textOf (const View& v) { return dynamic_cast<TextInput*> (const_cast<View*> (&v)); }

// It has a tick, on or off.
inline bool checkable (const View& v) { return v.tickState() >= 0; }
// A screen reader can toggle it: a tick, or a choice among others.
inline bool togglable (const View& v) { return v.tickState() >= 0 || v.chosenState() >= 0; }

// A screen reader can press it: a button, a menu's, list's or tree's item, a combo box.
inline bool pressable (const View& v)
{
    const auto r = v.role();
    return r == Role::button || r == Role::toggle || r == Role::radio || r == Role::menuItem || r == Role::listItem
        || r == Role::treeItem || r == Role::comboBox;
}

// A number between two ends a screen reader can step: not a list, a choice, words or a text box.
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

// It has a value to tell: a text box's words, or (not being a list or a choice) words or a number.
inline bool hasValueInterface (const View& v)
{
    return textOf (v) != nullptr || (v.listRowCount() < 0 && v.chosenState() < 0 && (v.spokenValue() || v.number()));
}

// Its role as a screen reader hears it: a read-only box is plain text.
inline Role roleOf (const View& v)
{
    if (auto* t = textOf (v); t != nullptr && t->readOnly()) return Role::text;
    return v.role();
}

// What its value says, its ticks left to each system's own: a text box's words (stars for a password's),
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

// A screen reader's step up or down: the number's own step, held to its ends.
inline bool step (View& v, double sign)
{
    if (! ranged (v)) return false;
    const auto n = *v.number();
    v.setNumber (std::clamp (n.value + sign * n.step, n.minimum, n.maximum));
    return true;
}

// Pressed: a tick box toggled first; else, or if it won't toggle, pressed.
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

namespace detail
{
inline bool isSpace (char32_t c) { return c == ' ' || (c >= 9 && c <= 13); }

// How far a word boundary is along one direction. `at` is how far along that direction the
// place is, `count` the characters, `charAt (k)` the k-th of them that way. Words end at the
// first space after them, or (spaceAfterWords) at the first character after those spaces.
template <typename CharAt>
int wordAlong (CharAt charAt, int at, int count, bool includeThis, bool spaceAfterWords)
{
    // The first place from `from` whose character is a space, or isn't.
    const auto firstWhere = [&] (int from, bool space)
    {
        while (from < count && isSpace (charAt (from)) != space) ++from;
        return from;
    };
    // Past what's before the word (the place itself counted when includeThis) ...
    int from = 0;
    if (! (at == 0 && includeThis)) from = firstWhere (includeThis ? at - 1 : at, spaceAfterWords);
    // ... then to its end.
    return firstWhere (from, ! spaceAfterWords) - at;
}
} // namespace detail

// The next boundary of a character, word, line or the whole text from a place, forwards or
// back. includeThis: the place itself, if it's one. spaceAfterWords: a word ends after the
// spaces that follow it (Windows' way). Held to the answers kept for every place.
inline int textBoundary (const std::u32string& t, int at, Boundary b, bool forwards, bool includeThis, bool spaceAfterWords)
{
    const int n = (int) t.size();
    const int p = std::clamp (at, 0, n);
    switch (b)
    {
        case Boundary::character:
            return std::clamp (at + (includeThis ? 0 : (forwards ? 1 : -1)), 0, n);

        case Boundary::word:
            if (forwards)
                return p + detail::wordAlong ([&] (int k) { return t[(size_t) k]; }, p, n, includeThis, spaceAfterWords);
            return p - detail::wordAlong ([&] (int k) { return t[(size_t) (n - 1 - k)]; }, n - p, n, includeThis, spaceAfterWords);

        case Boundary::line:
            if (forwards)
            {
                // Already at a line's start, if that counts; else just past the next line feed, or the end.
                if (p != 0 && includeThis && t[(size_t) p - 1] == '\n') return p;
                int feed = p;
                while (feed < n && t[(size_t) feed] != '\n') ++feed;
                return feed == n ? n : feed + 1;
            }
            else
            {
                // Back to the start of the line the place is in (the one before it, unless the
                // place counts), just after its line feed, or the text's start.
                int from = (p == 0 || includeThis) ? p : p - 1;
                while (from > 0 && t[(size_t) from - 1] != '\n') --from;
                return from;
            }

        case Boundary::document:
            return forwards ? n : 0;
    }
    return p;
}
} // namespace kf::ui::heard
