// kf::ui::MenuBar: JUCE's MenuBarComponent (JUCE 9.0.5, AGPLv3), ported rule for
// rule onto Kalibre's own views and drawn menu. MenuBar.h says what it does.

#include "MenuBar.h"

#include "Controls.h"
#include "DrawnMenu.h"
#include "Messages.h"
#include "Window.h"

#include <cmath>

namespace kf::ui
{

// A name, for a screen reader (JUCE's AccessibleItemComponent): heard as a menu
// item, pressed to open its menu; the mouse goes through it to the bar.
struct MenuBar::Item : public View
{
    Item (MenuBar& bar, const String& name) : owner (bar)
    {
        setInterceptsMouseClicks (false, false);
        describe (Role::menuItem, name);
    }
    bool activate() override
    {
        for (int i = 0; i < (int) owner.items.size(); ++i)
            if (owner.items[(size_t) i].get() == this) { owner.showMenu (i); return true; }
        return false;
    }
    MenuBar& owner;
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
// With no look set (the core tests): drawn plainly, measured as JUCE's V2 look measures.
int plainWidth (const String& name, int barHeight)
{
    return (int) std::lround (draw::measurer().layOut (name, draw::Font { (float) barHeight * 0.7f }).width) + barHeight;
}
} // namespace

void MenuBar::paint (draw::Canvas& c)
{
    const bool isMouseOverBar = currentPopupIndex >= 0 || itemUnderMouse >= 0 || pointerOver;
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
    look->drawMenuBarBackground (c, (float) getWidth(), (float) getHeight(), isMouseOverBar);
    for (int i = 0; i < (int) places.size(); ++i)
    {
        const auto r = places[(size_t) i];
        c.save();
        c.clipTo ({ (float) r.x, 0, (float) r.w, (float) r.h });
        draw::Moved moved (c, (float) -r.x, 0.0f);   // Moved moves by (-dx, -dy): the name drawn at its place
        look->drawMenuBarItem (moved, (float) r.w, (float) r.h, i, names[(size_t) i], i == itemUnderMouse, i == currentPopupIndex, isMouseOverBar);
        c.restore();
    }
}

void MenuBar::resized()
{
    auto* look = lookFor (*this);
    places.clear();
    int x = 0;
    for (int i = 0; i < (int) names.size(); ++i)
    {
        const int w = look != nullptr ? look->menuBarItemWidth (names[(size_t) i], getHeight()) : plainWidth (names[(size_t) i], getHeight());
        places.push_back ({ x, 0, w, getHeight() });
        items[(size_t) i]->setBounds (draw::Rect { (float) x, 0, (float) w, (float) getHeight() });
        x += w;
    }
}

draw::IntRect MenuBar::itemBounds (int i) const
{
    return i >= 0 && i < (int) places.size() ? places[(size_t) i] : draw::IntRect();
}

int MenuBar::itemAt (draw::IntPoint p) const
{
    for (int i = 0; i < (int) places.size(); ++i)
        if (places[(size_t) i].contains (p) && p.x >= 0 && p.y >= 0 && p.x < getWidth() && p.y < getHeight())
            return i;
    return -1;
}

void MenuBar::repaintMenuItem (int index)
{
    if (index >= 0 && index < (int) places.size())
    {
        const auto r = places[(size_t) index];
        repaint (r.x - 2, 0, r.w + 4, r.h);
    }
}

void MenuBar::setItemUnderMouse (int index)
{
    if (itemUnderMouse == index) return;
    repaintMenuItem (itemUnderMouse);
    itemUnderMouse = index;
    repaintMenuItem (itemUnderMouse);
}

void MenuBar::setOpenItem (int index)
{
    if (currentPopupIndex == index) return;
    if (currentPopupIndex < 0 && index >= 0) { if (model.activated) model.activated (true); }
    else if (currentPopupIndex >= 0 && index < 0) { if (model.activated) model.activated (false); }
    repaintMenuItem (currentPopupIndex);
    currentPopupIndex = index;
    repaintMenuItem (currentPopupIndex);
    // JUCE listens to every window while it's open (its global mouse listener):
    // here the open menu tells it (DrawnMenu::Options::heardToo).
}

void MenuBar::updateItemUnderMouse (draw::IntPoint p) { setItemUnderMouse (itemAt (p)); }

void MenuBar::showMenu (int index)
{
    if (index == currentPopupIndex) return;
    const bool needToOpenNewSubMenu = index >= 0 && index < (int) items.size();
    if (needToOpenNewSubMenu) ++numActiveMenus;
    DrawnMenu::dismissAll();
    itemsChanged();
    setOpenItem (index);
    setItemUnderMouse (index);
    if (! needToOpenNewSubMenu) return;

    const auto m = model.menu ? model.menu (itemUnderMouse) : Menu();
    const auto r = places[(size_t) index];
    DrawnMenu::Options o;
    if (auto* w = Window::holding (*this))
    {
        const auto bar = w->screenAreaOf (*this);
        o.target = { bar.x + (float) r.x, bar.y + (float) r.y, (float) r.w, (float) r.h };
    }
    o.minimumWidth = r.w;
    std::weak_ptr<bool> here = alive;
    o.targetGone = [here] { return here.expired(); };
    o.overTarget = [this, here] (draw::Point p)
    {
        if (here.expired()) return false;
        auto* w = Window::holding (*this);
        return w != nullptr && w->screenAreaOf (*this).contains (p);
    };
    o.targetKey = [this, here] (const Key& k) { return ! here.expired() && keyPressed (k); };
    o.heardToo = [this, here] (const Window::Pointer& p) { if (! here.expired()) pointerElsewhere (p); };
    DrawnMenu::show (m, std::move (o), [this, here, index] (int result) { if (! here.expired()) menuDismissed (index, result); });
}

void MenuBar::menuDismissed (int topLevelIndex, int itemId)
{
    topLevelIndexDismissed = topLevelIndex;
    --numActiveMenus;
    std::weak_ptr<bool> here = alive;
    messages::post ([this, here, itemId] { if (! here.expired()) handleCommandMessage (itemId); });
}

void MenuBar::handleCommandMessage (int)
{
    updateItemUnderMouse (pointerHere());
    if (numActiveMenus == 0) setOpenItem (-1);
}

draw::IntPoint MenuBar::pointerHere() const
{
    auto* w = Window::holding (*this);
    if (w == nullptr || ! DrawnMenu::system().pointer) return { -1, -1 };
    const auto at = DrawnMenu::system().pointer();
    const auto bar = w->screenAreaOf (*this);
    return draw::Point { at.x - bar.x, at.y - bar.y }.roundToInt();
}

// ---- the mouse: its own, and (while a menu's open) every window's ----

void MenuBar::mouseEnter (const Mouse& e)
{
    pointerOver = true;
    updateItemUnderMouse (e.position.roundToInt());
    repaint();
}

void MenuBar::mouseExit (const Mouse& e)
{
    pointerOver = false;
    updateItemUnderMouse (e.position.roundToInt());
    repaint();
}

void MenuBar::mouseDown (const Mouse& e)
{
    if (currentPopupIndex < 0)
    {
        updateItemUnderMouse (e.position.roundToInt());
        currentPopupIndex = -2;
        showMenu (itemUnderMouse);
    }
}

void MenuBar::mouseDrag (const Mouse& e)
{
    const auto item = itemAt (e.position.roundToInt());
    if (item >= 0) showMenu (item);
}

void MenuBar::mouseUp (const Mouse& e)
{
    const auto p = e.position.roundToInt();
    updateItemUnderMouse (p);
    if (itemUnderMouse < 0 && p.x >= 0 && p.y >= 0 && p.x < getWidth() && p.y < getHeight())
    {
        setOpenItem (-1);
        DrawnMenu::dismissAll();
    }
}

void MenuBar::mouseMove (const Mouse& e)
{
    const auto p = e.position.roundToInt();
    if (lastMousePos != p)
    {
        if (currentPopupIndex >= 0)
        {
            const auto item = itemAt (p);
            if (item >= 0) showMenu (item);
        }
        else updateItemUnderMouse (p);
        lastMousePos = p;
    }
}

// Every window's pointer while a menu's open, as the bar's own (JUCE's global listener).
void MenuBar::pointerElsewhere (const Window::Pointer& p)
{
    if (currentPopupIndex < 0 && currentPopupIndex != -2) return;
    auto* w = Window::holding (*this);
    if (w == nullptr) return;
    const auto bar = w->screenAreaOf (*this);
    Mouse e;
    e.screenPosition = p.screen;
    e.position = { p.screen.x - bar.x, p.screen.y - bar.y };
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

bool MenuBar::keyPressed (const Key& key)
{
    const auto numMenus = (int) items.size();
    if (numMenus > 0)
    {
        const auto currentIndex = currentPopupIndex < 0 ? 0 : (currentPopupIndex >= numMenus ? numMenus - 1 : currentPopupIndex);
        if (key.code() == Key::left) { showMenu ((currentIndex + numMenus - 1) % numMenus); return true; }
        if (key.code() == Key::right) { showMenu ((currentIndex + 1) % numMenus); return true; }
    }
    return false;
}

void MenuBar::itemsChanged()
{
    const auto now = model.names ? model.names() : std::vector<String>();
    if (now == names) return;
    for (auto& i : items) remove (*i);
    items.clear();
    names = now;
    for (auto& n : names)
    {
        items.push_back (std::make_unique<Item> (*this, n));
        add (*items.back());
    }
    repaint();
    resized();
}

} // namespace kf::ui
