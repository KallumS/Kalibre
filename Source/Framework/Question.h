/*
    Question.h: a question Kalibre asks, Kalibre's own (stage 5b, layer 3, 0197).

    What a question holds: its title and words, the fields the musician fills
    in (words to type, a list to choose from, a tick, a panel of Kalibre's own,
    a list of lines read through), and its buttons, each answering a number,
    one taking Return and one Escape. Asked (Source/App/Uikf.h, uikf::ask),
    the answer is the button's number and the question as it was left: what
    was typed, chosen and ticked.

    It's only what the question holds; it's shown by the window's side, inside
    the main window (no extra windows, 0002): in Kalibre's own question window,
    kf::ui::QuestionView (QuestionView.h, layer 6). Its fields keep this
    order: the words typed, the lists, then the rest, as added.

    The message thread only.
*/

#pragma once

#include "Text.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::ui
{

class View;

class Question
{
public:
    Question() = default;
    Question (const String& title, const String& message) : title (title), message (message) {}

    String title, message;

    struct Field
    {
        enum class Kind { text, choice, tick, view, lines, words, ticks };
        Kind kind = Kind::text;
        String name;                     // found by it (a tick's is its words)
        String label;                    // written beside or under it
        String text;                     // the words typed (text), or shown (words)
        std::vector<String> items;       // the choices (choice), the lines (lines), the ticks' words (ticks)
        std::vector<bool> ons;           // which are ticked (ticks)
        int chosen = 0;                  // which choice, from 0 (choice)
        bool on = false;                 // ticked (tick)
        int width = 0, rows = 0;         // a tick's or lines' width, the lines shown at once
        bool wrapped = false;            // lines too long go on under themselves (lines); `rows` is then the most shown
        std::shared_ptr<View> view;      // a panel of Kalibre's own (view)
    };

    enum class Key { none, returnKey, escapeKey };

    struct Button
    {
        String text;
        int result = 0;
        Key key = Key::none;
        bool enabled = true;
    };

    Question& addText (const String& name, const String& initial, const String& label = {});
    Question& addChoice (const String& name, const std::vector<String>& items, const String& label = {}, int chosen = 0);
    Question& addTick (const String& name, bool on, int width = 320);
    Question& addView (std::shared_ptr<View> panel);
    Question& addLines (const std::vector<String>& lines, int rows, int width, bool wrapped = false);
    Question& addWords (const String& block);   // more words, under the fields above
    // A list of ticks that scrolls when there are many (a template's hundreds of tracks).
    Question& addTicks (const String& name, const std::vector<String>& items, int rows, int width);
    Question& addButton (const String& text, int result, Key key = Key::none);
    void setEnabled (int result, bool enabled);

    const std::vector<Field>& fields() const { return list; }
    std::vector<Field>& fields() { return list; }
    const std::vector<Button>& buttons() const { return buttonList; }

    // What was typed, chosen (from 0) and ticked; empty, -1 and false for no such field.
    String text (const String& name) const;
    int chosen (const String& name) const;
    bool ticked (const String& name) const;
    std::vector<bool> tickedIn (const String& name) const;   // a list of ticks
    void setText (const String& name, const String& t);
    void choose (const String& name, int index);
    void tick (const String& name, bool on);

    // Closes the question once it's asked, as if a button answering r were
    // clicked (a panel's own buttons). Nothing before it's asked or after.
    std::function<void (int)> closer() const;
    void setCloser (std::function<void (int)> f) const { *closing = std::move (f); }

    // One line each (tests): "Title: words", "text Name = typed (label)",
    // "choice Name: a|b|c = 1", "tick Name [on]", "view", "lines 3",
    // "words ...", "ticks Name 2 of 5", "button Text =1 (return) [greyed]".
    std::vector<String> describe() const;

private:
    Field* find (const String& name, Field::Kind kind);
    const Field* find (const String& name, Field::Kind kind) const;
    std::vector<Field> list;
    std::vector<Button> buttonList;
    std::shared_ptr<std::function<void (int)>> closing = std::make_shared<std::function<void (int)>>();
};

} // namespace kf::ui
