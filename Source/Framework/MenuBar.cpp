// kf::ui::MenuBar: the menu names along a window's top on Windows and Linux, each
// opening a drawn menu. MenuBar.h says what it does.

#include "MenuBar.h"

#include "Controls.h"
#include "DrawnMenu.h"
#include "Messages.h"
#include "Window.h"

#include <algorithm>
#include <cmath>

namespace kf::ui
{

// A name, for a screen reader: heard as a menu item, pressed to open its menu; the mouse
// goes through it to the bar.
struct MenuBar::Item : public View
{
    Item (MenuBar& b, const String& name) : bar (b)
    {
        setInterceptsMouseClicks (false, false);
        describe (Role::menuItem, name);
    }
    bool activate() override
    {
        for (int i = 0; i < (int) bar.items.size(); ++i)
            if (bar.items[(size_t) i].get() == this)
            {
                bar.showMenu (i);
                return true;
            }
        return false;
    }
    MenuBar& bar;
};

MenuBar::MenuBar (Model m) : model (std::move (m))
{
    setWantsKeyboardFocus (false);
    describe (Role::none, {});
    itemsChanged();
}

MenuBar::~MenuBar()
{
    *alive = false;
    for (auto& i : items) remove (*i);
}

namespace
{
// With no look set (the core tests): its words at 0.7 of the bar's height, and the bar's height.
int plainWidth (const String& name, int barHeight)
{
    return (int) std::lround (draw::measurer().layOut (name, draw::Font { (float) barHeight * 0.7f }).width) + barHeight;
}
} // namespace

// The bar, then each name in its own place (clipped to it, drawn from its left).
void MenuBar::paint (draw::Canvas& c)
{
    const bool overBar = open >= 0 || lit >= 0 || pointerOver;
    auto* look = lookFor (*this);
    if (look == nullptr)
    {
        c.setColour (draw::Colour (0xffeeeeeeu));
        c.fillAll();
        c.setColour (draw::Colour (0xff000000u));
        for (int i = 0; i < (int) places.size(); ++i)
            c.drawText (names[(size_t) i], places[(size_t) i].toFloat(), draw::centred, true);
        return;
    }
    look->drawMenuBarBackground (c, (float) getWidth(), (float) getHeight(), overBar);
    for (int i = 0; i < (int) places.size(); ++i)
    {
        const auto r = places[(size_t) i];
        c.save();
        c.clipTo ({ (float) r.x, 0, (float) r.w, (float) r.h });
        draw::Moved moved (c, (float) -r.x, 0.0f);   // Moved moves by (-dx, -dy): the name drawn at its place
        look->drawMenuBarItem (moved, (float) r.w, (float) r.h, i, names[(size_t) i], i == lit, i == open, overBar);
        c.restore();
    }
}

void MenuBar::resized()
{
    auto* look = lookFor (*this);
    const int h = getHeight();
    places.clear();
    int x = 0;
    for (size_t i = 0; i < names.size(); ++i)
    {
        const int w = look != nullptr ? look->menuBarItemWidth (names[i], h) : plainWidth (names[i], h);
        places.push_back ({ x, 0, w, h });
        items[i]->setBounds (draw::Rect { (float) x, 0, (float) w, (float) h });
        x += w;
    }
}

draw::IntRect MenuBar::itemBounds (int i) const
{
    return i >= 0 && i < (int) places.size() ? places[(size_t) i] : draw::IntRect();
}

bool MenuBar::inside (draw::IntPoint p) const { return p.x >= 0 && p.y >= 0 && p.x < getWidth() && p.y < getHeight(); }

int MenuBar::itemAt (draw::IntPoint p) const
{
    for (int i = 0; i < (int) places.size(); ++i)
        if (places[(size_t) i].contains (p) && inside (p)) return i;
    return -1;
}

// A name drawn again, 2 points either side for what the look draws past it.
void MenuBar::repaintName (int index)
{
    if (index < 0 || index >= (int) places.size()) return;
    const auto r = places[(size_t) index];
    repaint (r.x - 2, 0, r.w + 4, r.h);
}

void MenuBar::light (int index)
{
    if (lit == index) return;
    repaintName (lit);
    lit = index;
    repaintName (lit);
}

// The name whose menu is open; what holds it told when the first opens and the last goes.
void MenuBar::markOpen (int index)
{
    if (open == index) return;
    const bool opened = open < 0 && index >= 0, closed = open >= 0 && index < 0;
    if ((opened || closed) && model.activated) model.activated (opened);
    repaintName (open);
    open = index;
    repaintName (open);
}

void MenuBar::lightAt (draw::IntPoint p) { light (itemAt (p)); }

// How a name's menu is shown: under the name, at least as wide; the bar still hearing the
// pointer over it and every window's while it's open, and its keys.
struct MenuBar::MenuOptions
{
    static DrawnMenu::Options under (MenuBar& bar, draw::IntRect name)
    {
        DrawnMenu::Options o;
        if (auto* w = Window::holding (bar))
        {
            const auto area = w->screenAreaOf (bar);
            o.target = { area.x + (float) name.x, area.y + (float) name.y, (float) name.w, (float) name.h };
        }
        o.minimumWidth = name.w;
        std::weak_ptr<bool> here = bar.alive;
        o.targetGone = [here] { return here.expired(); };
        o.overTarget = [&bar, here] (draw::Point p)
        {
            if (here.expired()) return false;
            auto* w = Window::holding (bar);
            return w != nullptr && w->screenAreaOf (bar).contains (p);
        };
        o.targetKey = [&bar, here] (const Key& k) { return ! here.expired() && bar.keyPressed (k); };
        o.heardToo = [&bar, here] (const Window::Pointer& p) { if (! here.expired()) bar.pointerElsewhere (p); };
        return o;
    }
};

// Any menu open closed, the names asked for again, and this one's menu opened (or none,
// for an index past the names).
void MenuBar::showMenu (int index)
{
    if (index == open) return;
    const bool opens = index >= 0 && index < (int) items.size();
    if (opens) ++menusOpen;
    DrawnMenu::dismissAll();
    itemsChanged();
    markOpen (index);
    light (index);
    if (! opens) return;

    const auto m = model.menu ? model.menu (lit) : Menu();
    std::weak_ptr<bool> here = alive;
    DrawnMenu::show (m, MenuOptions::under (*this, places[(size_t) index]), [this, here] (int)
    {
        if (! here.expired()) menuClosed();
    });
}

// A menu gone: a message later, the name under the pointer lit, and the bar no longer
// open once no menu is.
void MenuBar::menuClosed()
{
    --menusOpen;
    std::weak_ptr<bool> here = alive;
    messages::post ([this, here]
    {
        if (here.expired()) return;
        lightAt (pointerHere());
        if (menusOpen == 0) markOpen (-1);
    });
}

draw::IntPoint MenuBar::pointerHere() const
{
    auto* w = Window::holding (*this);
    if (w == nullptr || ! DrawnMenu::system().pointer) return { -1, -1 };
    const auto at = DrawnMenu::system().pointer();
    const auto area = w->screenAreaOf (*this);
    return draw::Point { at.x - area.x, at.y - area.y }.roundToInt();
}

// ---- the mouse: its own, and (while a menu's open) every window's ----

void MenuBar::mouseEnter (const Mouse& e)
{
    pointerOver = true;
    lightAt (e.position.roundToInt());
    repaint();
}

void MenuBar::mouseExit (const Mouse& e)
{
    pointerOver = false;
    lightAt (e.position.roundToInt());
    repaint();
}

void MenuBar::mouseDown (const Mouse& e)
{
    if (open >= 0) return;
    lightAt (e.position.roundToInt());
    open = opening;
    showMenu (lit);
}

void MenuBar::mouseDrag (const Mouse& e)
{
    const auto item = itemAt (e.position.roundToInt());
    if (item >= 0) showMenu (item);
}

// Let go on the bar where there's no name: the menu closed.
void MenuBar::mouseUp (const Mouse& e)
{
    const auto p = e.position.roundToInt();
    lightAt (p);
    if (lit < 0 && inside (p))
    {
        markOpen (-1);
        DrawnMenu::dismissAll();
    }
}

// Moved (by a whole point at least): with a menu open, another name's opened; else lit.
void MenuBar::mouseMove (const Mouse& e)
{
    const auto p = e.position.roundToInt();
    if (lastPointer == p) return;
    if (open >= 0)
    {
        const auto item = itemAt (p);
        if (item >= 0) showMenu (item);
    }
    else
        lightAt (p);
    lastPointer = p;
}

// Every window's pointer while a menu's open (or opening), as the bar's own.
void MenuBar::pointerElsewhere (const Window::Pointer& p)
{
    if (open < 0 && open != opening) return;
    auto* w = Window::holding (*this);
    if (w == nullptr) return;
    const auto area = w->screenAreaOf (*this);
    Mouse e;
    e.screenPosition = p.screen;
    e.position = { p.screen.x - area.x, p.screen.y - area.y };
    e.mods = p.mods;
    using K = Window::Pointer::Kind;
    switch (p.kind)
    {
        case K::move: mouseMove (e); break;
        case K::down: mouseDown (e); break;
        case K::drag: mouseDrag (e); break;
        case K::up:   mouseUp (e); break;
        case K::wheel: break;
    }
}

// Left and Right: the next menu round, from the open one (or the first).
bool MenuBar::keyPressed (const Key& key)
{
    const auto n = (int) items.size();
    if (n == 0) return false;
    const auto from = std::clamp (open, 0, n - 1);
    if (key.code() == Key::left) { showMenu ((from + n - 1) % n); return true; }
    if (key.code() == Key::right) { showMenu ((from + 1) % n); return true; }
    return false;
}

void MenuBar::itemsChanged()
{
    auto now = model.names ? model.names() : std::vector<String>();
    if (now == names) return;
    for (auto& i : items) remove (*i);
    items.clear();
    names = std::move (now);
    for (auto& n : names)
    {
        items.push_back (std::make_unique<Item> (*this, n));
        add (*items.back());
    }
    repaint();
    resized();
}

} // namespace kf::ui
