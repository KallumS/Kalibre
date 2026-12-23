/*
    Parts - the theme's controls as a panel says them (kf::ui::Declared, 0209):
    words, a tick, a choice, a box to type in, a button, a slider or a knob.
*/

#pragma once

#include "Declared.h"
#include "Theme.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace kal::parts
{

using kf::ui::Part;
using kf::ui::column;
using kf::ui::row;
using kf::ui::gap;
using kf::ui::held;
using kf::ui::over;
using kf::ui::when;

// Words to read: in the theme's main or second colour, up to so many lines, squeezed to fit.
struct Words
{
    enum class Ink { main, second };
    kf::String text;
    Ink ink = Ink::second;
    float points = theme::smallPoints;
    bool bold = false;
    int justify = kf::draw::centredLeft, lines = 2;
    // One line that ends in an ellipsis when it doesn't fit, not squeezed.
    bool cut = false;
    // The name of a control beside it, which a screen reader says with that.
    bool unheard = false;
    bool operator== (const Words&) const = default;

    class Made;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Words>) {}
    static void bring (Made&, const Words&, const Words*);
    static int width (Made&, const Words&, int height);
};
Part words (Words);
Part small (const kf::String&);     // in the second colour, small
Part heading (const kf::String&);   // bold

struct Tick
{
    kf::String text, tip;
    bool on = false, enabled = true;
    std::function<void (bool)> onChange;

    using Made = theme::TickBox;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Tick>);
    static void bring (Made&, const Tick&, const Tick*);
    static int width (Made&, const Tick&, int height);
};
Part tick (Tick);

// One of a list: `chosen` its place in it (-1: none); told the place chosen.
struct Choice
{
    std::vector<kf::String> items;
    int chosen = -1;
    kf::String tip, title;
    bool enabled = true;
    std::function<void (int)> onChange;

    using Made = theme::ComboBox;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Choice>);
    static void bring (Made&, const Choice&, const Choice*);
    static int width (Made&, const Choice&, int height);
};
Part choice (Choice);

// A line to type in. What's being typed is left alone until it's done: onDone, on Return and
// when the keys go elsewhere, told the words; then they're what's said again. onType: at each letter.
// onReturn: Return alone, in place of onDone.
struct Field
{
    kf::String text, title, tip, hint;
    int most = 0;            // letters; 0: any number
    kf::String only;         // these alone; empty: any
    int justify = kf::draw::topLeft;
    bool enabled = true;
    std::function<void (kf::String)> onDone, onType, onReturn;

    using Made = theme::TextBox;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Field>);
    static void bring (Made&, const Field&, const Field*);
    static int width (Made&, const Field&, int height);
};
Part field (Field);

struct Press
{
    kf::String text, tip;    // the tip never empty: what a screen reader says it does
    std::function<void()> onClick;
    bool enabled = true, on = false;
    int size = theme::smallControl;   // its own width is what its words need at this height
    bool switches = false;            // on or off (`on`), as a screen reader says it
    int group = 0;                    // one of a few, one on at a time: the same number for each
    kf::String title;                 // what a screen reader calls it; empty: its words

    using Made = theme::HouseButton;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Press>);
    static void bring (Made&, const Press&, const Press*);
    static int width (Made&, const Press&, int height);
};
Part button (Press);

// A slider or a knob. While it's held it's the hand's: onStart, onMove (its value, and whether
// it's held: not, when it's typed, scrolled or double-clicked), onEnd.
struct Knob
{
    double value = 0;
    double least = 0, most = 1, step = 0.01;
    std::optional<double> middle;    // the value halfway along, when it isn't the one in the middle
    double home = 0;                 // a double-click's
    kf::String title, tip, unit;
    theme::Slider::Style style = theme::Slider::RotaryHorizontalVerticalDrag;
    int boxWide = 0, boxHigh = 0;    // its value in a box below it; 0: none
    bool goesHome = true;            // whether a double-click does
    std::function<void()> onStart, onEnd;
    std::function<void (double, bool)> onMove;

    using Made = theme::Slider;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Knob>);
    static void bring (Made&, const Knob&, const Knob*);
    static int width (Made&, const Knob&, int height) { return height; }
};
Part knob (Knob);
inline Part space() { return gap (0).rest(); }   // what's left, empty
// Buttons along a row so wide, each as wide as its own words and the same to spare: when there
// isn't the room, all as much too narrow (UAT 23 December: "By Ty…", "All Ite…").
Part byWords (std::vector<std::pair<kf::String, Part>>, int across, int between, int high);
// So wide and so high, in the middle of a place so high.
inline Part centred (Part p, int width, int height, int room)
{
    return column ({ gap ((room - height) / 2), row ({ space(), std::move (p).wide (width), space() }).high (height) });
}

} // namespace kal::parts
