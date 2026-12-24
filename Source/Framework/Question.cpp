#include "Question.h"

namespace kf::ui
{

Question& Question::addText (const String& name, const String& initial, const String& label)
{
    Field f;
    f.kind = Field::Kind::text;
    f.name = name;
    f.text = initial;
    f.label = label;
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addChoice (const String& name, const std::vector<String>& items, const String& label, int chosen)
{
    Field f;
    f.kind = Field::Kind::choice;
    f.name = name;
    f.items = items;
    f.label = label;
    f.chosen = chosen;
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addTick (const String& name, bool on, int width)
{
    Field f;
    f.kind = Field::Kind::tick;
    f.name = name;
    f.on = on;
    f.width = width;
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addView (std::shared_ptr<View> panel)
{
    Field f;
    f.kind = Field::Kind::view;
    f.view = std::move (panel);
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addLines (const std::vector<String>& lines, int rows, int width, bool wrapped)
{
    Field f;
    f.kind = Field::Kind::lines;
    f.wrapped = wrapped;
    f.items = lines;
    f.rows = rows;
    f.width = width;
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addWords (const String& block)
{
    Field f;
    f.kind = Field::Kind::words;
    f.text = block;
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addTicks (const String& name, const std::vector<String>& items, int rows, int width)
{
    Field f;
    f.kind = Field::Kind::ticks;
    f.name = name;
    f.items = items;
    f.ons.assign (items.size(), false);
    f.rows = rows;
    f.width = width;
    list.push_back (std::move (f));
    return *this;
}

Question& Question::addButton (const String& text, int result, Key key)
{
    buttonList.push_back ({ text, result, key, true });
    return *this;
}

void Question::setEnabled (int result, bool enabled)
{
    for (auto& b : buttonList)
        if (b.result == result) b.enabled = enabled;
}

Question::Field* Question::find (const String& name, Field::Kind kind)
{
    for (auto& f : list)
        if (f.kind == kind && f.name == name) return &f;
    return nullptr;
}

const Question::Field* Question::find (const String& name, Field::Kind kind) const
{
    return const_cast<Question*> (this)->find (name, kind);
}

String Question::text (const String& name) const { auto* f = find (name, Field::Kind::text); return f ? f->text : String(); }
int Question::chosen (const String& name) const { auto* f = find (name, Field::Kind::choice); return f ? f->chosen : -1; }
bool Question::ticked (const String& name) const { auto* f = find (name, Field::Kind::tick); return f != nullptr && f->on; }
std::vector<bool> Question::tickedIn (const String& name) const { auto* f = find (name, Field::Kind::ticks); return f ? f->ons : std::vector<bool>(); }
void Question::setText (const String& name, const String& t) { if (auto* f = find (name, Field::Kind::text)) f->text = t; }
void Question::choose (const String& name, int index) { if (auto* f = find (name, Field::Kind::choice)) f->chosen = index; }
void Question::tick (const String& name, bool on) { if (auto* f = find (name, Field::Kind::tick)) f->on = on; }

std::function<void (int)> Question::closer() const
{
    return [c = closing] (int r) { if (*c) (*c) (r); };
}

std::vector<String> Question::describe() const
{
    std::vector<String> out;
    out.push_back (message.isEmpty() ? title : title + ": " + message);
    for (auto& f : list)
    {
        switch (f.kind)
        {
            case Field::Kind::text:
                out.push_back ("text " + f.name + " = " + f.text + (f.label.isEmpty() ? String() : " (" + f.label + ")"));
                break;
            case Field::Kind::choice:
            {
                String items;
                for (size_t i = 0; i < f.items.size(); ++i) items = items + (i > 0 ? "|" : "") + f.items[i];
                out.push_back ("choice " + f.name + ": " + items + " = " + String (f.chosen) + (f.label.isEmpty() ? String() : " (" + f.label + ")"));
                break;
            }
            case Field::Kind::tick: out.push_back ("tick " + f.name + (f.on ? " [on]" : "")); break;
            case Field::Kind::view: out.push_back ("view"); break;
            case Field::Kind::lines: out.push_back ("lines " + String ((int) f.items.size())); break;
            case Field::Kind::words: out.push_back ("words " + f.text); break;
            case Field::Kind::ticks:
            {
                int on = 0;
                for (bool b : f.ons) on += b ? 1 : 0;
                out.push_back ("ticks " + f.name + " " + String (on) + " of " + String ((int) f.ons.size()));
                break;
            }
        }
    }
    for (auto& b : buttonList)
        out.push_back ("button " + b.text + " =" + String (b.result)
                       + (b.key == Key::returnKey ? " (return)" : b.key == Key::escapeKey ? " (escape)" : "")
                       + (b.enabled ? "" : " [greyed]"));
    return out;
}

} // namespace kf::ui
