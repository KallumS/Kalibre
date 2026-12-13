#include "Menu.h"

namespace kf::ui
{

void Menu::addItem (Item i) { list.push_back (std::move (i)); }

void Menu::addItem (const String& text, std::function<void()> action) { addItem (text, true, false, std::move (action)); }

void Menu::addItem (const String& text, bool enabled, bool ticked, std::function<void()> action)
{
    Item i (text);
    i.action = std::move (action);
    i.enabled = enabled;
    i.ticked = ticked;
    addItem (std::move (i));
}

void Menu::addItem (int id, const String& text, bool enabled, bool ticked)
{
    Item i (text);
    i.id = id;
    i.enabled = enabled;
    i.ticked = ticked;
    addItem (std::move (i));
}

void Menu::addSubMenu (const String& text, Menu sub, bool enabled, bool ticked, int id)
{
    Item i (text);
    i.id = id;
    i.enabled = enabled && (id != 0 || sub.getNumItems() > 0);   // JUCE's rule
    i.ticked = ticked;
    i.sub = std::make_shared<const Menu> (std::move (sub));
    addItem (std::move (i));
}

void Menu::addSeparator()
{
    if (! list.empty() && ! list.back().isSeparator())
    {
        Item i;
        i.kind = Item::Kind::separator;
        addItem (std::move (i));
    }
}

void Menu::addSectionHeader (const String& text)
{
    Item i (text);
    i.id = 0;
    i.kind = Item::Kind::header;
    addItem (std::move (i));
}

int Menu::getNumItems() const
{
    int n = 0;
    for (auto& i : list) n += i.isSeparator() ? 0 : 1;
    return n;
}

const Menu::Item* Menu::find (int id) const
{
    if (id <= 0) return nullptr;
    for (auto& i : list)
    {
        if (i.kind == Item::Kind::item && i.id == id) return &i;
        if (i.sub != nullptr)
            if (auto* inside = i.sub->find (id)) return inside;
    }
    return nullptr;
}

std::vector<String> Menu::describe() const
{
    std::vector<String> out;
    for (auto& i : list)
    {
        if (i.isSeparator()) { out.push_back ("-"); continue; }
        String line = i.isHeader() ? "# " + i.text : i.text;
        if (i.ticked) line = line + " [ticked]";
        if (! i.enabled && ! i.isHeader()) line = line + " [greyed]";
        if (i.keys.isNotEmpty()) line = line + " (" + i.keys + ")";
        if (i.id > 0) line = line + " =" + String (i.id);
        out.push_back (line);
        if (i.sub != nullptr)
            for (auto& s : i.sub->describe()) out.push_back (i.text + " > " + s);
    }
    return out;
}

} // namespace kf::ui
