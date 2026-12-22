/*
    Parts - the theme's controls as a panel says them (kf::ui::Declared, 0209):
    words, a tick, a choice, a box to type in, a button.
*/

#pragma once

#include "Declared.h"
#include "Theme.h"

#include <functional>
#include <string>
#include <vector>

namespace kal::parts
{

using kf::ui::Part;
using kf::ui::column;
using kf::ui::row;
using kf::ui::gap;
using kf::ui::held;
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
struct Field
{
    kf::String text, title, tip, hint;
    int most = 0;            // letters; 0: any number
    kf::String only;         // these alone; empty: any
    int justify = kf::draw::topLeft;
    bool enabled = true;
    std::function<void (kf::String)> onDone, onType;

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

    using Made = theme::HouseButton;
    static std::unique_ptr<Made> make();
    static void join (Made&, kf::ui::Link<Press>);
    static void bring (Made&, const Press&, const Press*);
    static int width (Made&, const Press&, int height);
};
Part button (Press);
inline Part space() { return gap (0).rest(); }   // what's left, empty

} // namespace kal::parts
