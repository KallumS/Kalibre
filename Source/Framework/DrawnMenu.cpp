#include "DrawnMenu.h"

#include "Clock.h"
#include "Controls.h"
#include "Maths.h"
#include "Messages.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <optional>

namespace kf::ui
{
namespace
{
// A box of whole points on the screen or in a window, and the sums the layout takes.
struct Box
{
    int x = 0, y = 0, w = 0, h = 0;
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    int centreX() const { return x + w / 2; }
    int centreY() const { return y + h / 2; }
    bool isEmpty() const { return w <= 0 || h <= 0; }
    bool contains (int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    bool intersects (Box o) const
    {
        return x + w > o.x && y + h > o.y && x < o.x + o.w && y < o.y + o.h && w > 0 && h > 0 && o.w > 0 && o.h > 0;
    }
    Box expanded (int dx, int dy) const { return { x - dx, y - dy, std::max (0, w + dx * 2), std::max (0, h + dy * 2) }; }
    Box withY (int ny) const { return { x, ny, w, h }; }
    Box withHeight (int nh) const { return { x, y, w, std::max (0, nh) }; }
    Box withTop (int top) const { return { x, top, w, std::max (0, y + h - top) }; }
    Box withSize (int nw, int nh) const { return { x, y, std::max (0, nw), std::max (0, nh) }; }
    static int limit (int lo, int hi, int v) { return v < lo ? lo : (hi < v ? hi : v); }   // kept from lo to hi (hi wins if they cross)
    // Moved inside a, and no bigger than it.
    Box constrainedWithin (Box a) const
    {
        const Box room = a.withSize (a.w - w, a.h - h);
        return { limit (room.x, room.x + room.w, x), limit (room.y, room.y + room.h, y), std::min (w, a.w), std::min (h, a.h) };
    }
};

struct Spot { int x = 0, y = 0; bool operator== (const Spot&) const = default; };

Box boxOf (draw::Rect r) { return { (int) std::lround (r.x), (int) std::lround (r.y), (int) std::lround (r.w), (int) std::lround (r.h) }; }
draw::Rect rectOf (Box r) { return { (float) r.x, (float) r.y, (float) r.w, (float) r.h }; }
Spot spotOf (draw::Point p) { return { roundToInt (p.x), roundToInt (p.y) }; }

constexpr int arrowZone = 24;   // how tall a scroll arrow's strip is, at the top or bottom

// An item that can be chosen (and so lit by the keys): usable, with an id, not a heading.
bool choosable (const Menu::Item& i) { return i.enabled && i.id != 0 && ! i.isHeader(); }
// An item that opens a submenu: usable, with something in it.
bool opensSub (const Menu::Item& i) { return i.enabled && i.sub != nullptr && ! i.sub->items().empty(); }

// The menus' plain look, where the app has none (the core's tests).
struct PlainLook : Look
{
    void drawButton (draw::Canvas&, const Button&, bool, bool) override {}
    float buttonWidth (const Button&, float h) override { return h; }
    void drawTickBox (draw::Canvas&, const TickBox&, bool, bool) override {}
    void drawLinearSlider (draw::Canvas&, const Slider&, draw::Rect, float) override {}
    void drawRotarySlider (draw::Canvas&, const Slider&, draw::Rect, float, float, float) override {}
    void drawSliderValue (draw::Canvas&, const Slider&, draw::Rect, const String&) override {}
    TextEditStyle sliderTyping (const Slider&) override { return {}; }
    void drawComboBox (draw::Canvas&, const ComboBox&, bool) override {}
    void drawComboBoxText (draw::Canvas&, const ComboBox&, draw::Rect, const String&, bool) override {}
    void drawLabel (draw::Canvas&, const Label&) override {}
    void drawScrollbar (draw::Canvas&, const ScrollBar&, draw::Rect, bool, int, int, bool, bool) override {}
};
Look& lookNow() { static PlainLook plain; return look() != nullptr ? *look() : plain; }

// A window with no screen (where the system gives none: the core's tests).
struct Headless : DrawnMenu::System::Holder
{
    explicit Headless (View& v) : own (v) {}
    Window& window() override { return own; }
    void setFrame (draw::Rect r) override { own.setSize (r.w, r.h); }
    void show() override {}
    void hide() override {}
    Window own;
};

uint32_t nowMs() { auto& s = DrawnMenu::system(); return s.now ? s.now() : time::msCounter(); }
} // namespace

DrawnMenu::System& DrawnMenu::system() { static System s; return s; }
void DrawnMenu::setSystem (System s) { system() = std::move (s); }

// ---- one window of it: the menu, or a submenu opened from one of its items ----

// A Level is shown in its own small window, follows the pointer (told by every window, and
// looking itself 20 times a second), lights the item under it, opens a submenu after 100 ms
// on its item, scrolls when it's taller than the screen, and answers when an item is chosen
// or it's closed.

struct DrawnMenu::Level : private Timer
{
    struct Entry
    {
        const Menu::Item* item = nullptr;
        Box bounds;                 // its place in the window, scrolled
        bool lit = false;         // drawn lit
        bool breakAfter = false;  // the last of a column
    };

    // What its window shows: the background, the items, the scroll arrows.
    struct Picture : View
    {
        Level* level = nullptr;
        Picture() { setInterceptsMouseClicks (false, false); }
        void paint (draw::Canvas& c) override { if (level != nullptr) level->paint (c); }
    };

    Level (std::shared_ptr<const Menu> m, Level* opener, Options o, bool underTarget)
        : menu (std::move (m)), parent (opener), options (std::move (o))
    {
        openedAt = lastInFront = litSince = nowMs();
        letGoChooses = ! buttonsHeld();
        auto& look = lookNow();
        const auto& all = menu->items();
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto& item = all[i];
            if (i + 1 < all.size() || ! item.isSeparator())
            {
                Entry b;
                b.item = &item;
                // As big as the look wants it, its keys' words measured with its own; 1 to 600 high.
                draw::Point ideal;
                if (item.isHeader()) ideal = look.menuHeaderSize (item.text);
                else
                {
                    const String measured = item.keys.isNotEmpty() ? item.text + "   " + item.keys : item.text;
                    ideal = look.menuItemSize (item.isSeparator() ? String() : measured, item.isSeparator(), options.itemHeight);
                }
                b.bounds = { 0, 0, (int) ideal.x, Box::limit (1, 600, (int) ideal.y) };
                items.push_back (b);
                if (options.selectedId != 0 && item.id == options.selectedId) lightItem ((int) items.size() - 1);
            }
        }
        place (boxOf (options.target), underTarget);
        bounds = { placed.x, placed.y, 0, 0 };
        if (const int visibleId = options.visibleId)
        {
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i].item->id == visibleId)
                {
                    const Box target = boxOf (options.target);
                    showItem ((int) i, target.y - placed.y);
                    break;
                }
        }
        picture.level = this;
        auto& s = system();
        holder = s.makeWindow ? s.makeWindow (picture, rectOf (placed)) : nullptr;
        if (holder == nullptr) holder = std::make_unique<Headless> (picture);
        holder->window().keysLeft = [this] (const Key& k) { return keyPressed (k); };
        fitFrame();
        startTimerHz (20);   // the pointer looked for, 20 times a second
    }

    ~Level() override
    {
        stopTimer();
        *alive = false;
        subMenu.reset();
        leaveModal();
        // Its window goes a moment later (it may be telling of the event that
        // closed it), before the view it shows.
        picture.level = nullptr;
        holder->window().keysLeft = nullptr;
        holder->hide();
        struct Gone
        {
            std::unique_ptr<Picture> view;            // the last to go
            std::unique_ptr<System::Holder> window;
        };
        auto gone = std::make_shared<Gone>();
        gone->view = std::move (pictureOwner);
        gone->window = std::move (holder);
        messages::post ([gone] { gone->window.reset(); });
    }

    // ---- shown, hidden, modal ----

    void setVisible (bool shouldBe)
    {
        if (visible == shouldBe) return;
        visible = shouldBe;
        if (visible) holder->show(); else holder->hide();
    }

    void enterModal()
    {
        if (inModal) return;
        inModal = true;
        auto me = alive;
        Window::addModal (holder->window(), { [this, me] { if (*me) pressedElsewhere(); }, false, true });
    }

    void leaveModal()
    {
        if (! inModal) return;
        inModal = false;
        if (holder != nullptr) Window::removeModal (holder->window());
    }

    // No longer over the others; the menu's answer, for the menu itself (a submenu has none).
    void closeWith (int result)
    {
        if (! inModal) return;
        leaveModal();
        if (parent == nullptr) answered (this, result);
    }
    static void answered (Level*, int result);   // below, with what's open

    void hide (const Menu::Item* item, bool hideNow)
    {
        if (! visible) return;
        auto me = alive;
        subMenu.reset();
        currentItem = -1;
        const int chosenId = item != nullptr ? item->id : 0;
        // The answer comes first, then the item's action, a message each.
        std::function<void()> action = chosenId != 0 && item != nullptr ? item->action : nullptr;
        closeWith (chosenId);
        if (*me)
        {
            closed = true;
            if (hideNow) setVisible (false);
        }
        if (action) messages::post (std::move (action));
    }

    void closeAll (const Menu::Item* item)
    {
        if (parent != nullptr) { parent->closeAll (item); return; }
        if (item != nullptr)
        {
            const Menu::Item copy = *item;   // what it points into may go meanwhile
            hide (&copy, false);
        }
        else
            hide (nullptr, true);
    }

    bool stillUsable()
    {
        if (! visible) return false;
        if (options.targetGone && options.targetGone()) { closeAll (nullptr); return false; }
        if (closed) return false;
        return true;
    }

    // ---- the keys ----

    // Down and Up to the next item that can be chosen; Left back out of a submenu (on the
    // menu, to what it opened for), Right into one (else to what it opened for); Return or
    // Space chooses; Escape closes it all. The pointer's ignored until it moves again.

    bool keyPressed (const Key& key)
    {
        const int code = key.code();
        auto me = alive;
        if (code == Key::down) step (Direction::forwards);
        else if (code == Key::up) step (Direction::backwards);
        else if (code == Key::left)
        {
            if (parent != nullptr)
            {
                auto* opener = parent;
                auto openerHere = parent->alive;
                const int openerCurrent = parent->currentItem;
                hide (nullptr, true);
                if (*openerHere) opener->lightItem (openerCurrent);
                if (*me) ignorePointerUpward();
            }
            else if (options.targetKey)
                options.targetKey (key);
        }
        else if (code == Key::right)
        {
            ignorePointerUpward();
            if (openSub (currentItem))
            {
                if (subShown()) subMenu->step (Direction::current);
            }
            else if (options.targetKey)
                options.targetKey (key);
        }
        else if (code == Key::enter || code == Key::space)
            chooseCurrent();
        else if (code == Key::escape)
            closeAll (nullptr);
        else
            return false;
        return true;
    }

    // ---- a press elsewhere: the menu closed ----

    void pressedElsewhere()
    {
        auto me = alive;
        follow (pointerNow());
        if (! *me) return;
        if (! overAny())
        {
            // On what it opened for: closed a moment later, so that press doesn't open it again.
            if (parent == nullptr && options.overTarget && options.overTarget (pointOf (pointerNow())))
            {
                messages::post ([me, this] { if (*me) closeAll (nullptr); });
                return;
            }
            closeAll (nullptr);
        }
    }

    // ---- the pointer, told of every event wherever it is ----

    // The wheel scrolls it; a move or drag means a let go can choose.

    void pointerEvent (const Window::Pointer& e)
    {
        using K = Window::Pointer::Kind;
        auto me = alive;
        const auto at = spotOf (e.screen);
        if (e.kind == K::wheel)
        {
            scrollBy (roundToInt (-10.0f * e.wheel.deltaY * (float) arrowZone));
            return;
        }
        if (e.kind == K::move || e.kind == K::drag) letGoChooses = true;
        pointerAt (at);
        if (*me && e.kind == K::up) letGoChooses = true;
    }

    void pointerAt (Spot screen)
    {
        pointerWasOver = pointerWasOver || holds (local (screen));
        follow (screen);
    }

    void timerCallback() override { follow (pointerNow()); }

    void follow (Spot screen)
    {
        if (! stillUsable()) return;
        startTimerHz (20);
        followTo (screen);
    }

    void followTo (Spot screenAt)
    {
        auto me = alive;
        const auto here = local (screenAt);
        const auto nowTime = nowMs();
        if (nowTime > litSince + 100 && holds (here) && currentItem >= 0
            && ! (pointerIgnored || subShown()))
            openSub (currentItem);
        if (! *me) return;
        lightUnder (screenAt, here, nowTime);
        if (! *me) return;
        const bool onArrow = scrollNearEdges (here, nowTime);
        const bool overSome = overAny();
        if (hidesOnLeaving && pointerWasOver && ! overSome) hide (nullptr, true);
        else checkButtons (here, nowTime, buttonHeld, onArrow, overSome);
    }

    // The app no longer in front, and the pointer outside: closed (after 10 ms). A button let
    // go a quarter of a second or more after it opened: on it, the item chosen (if a let go
    // can choose); off every menu, closed.
    void checkButtons (Spot here, uint32_t nowTime, bool wasHeld, bool onArrow, bool overSome)
    {
        buttonHeld = pointerWasOver && buttonsHeld();
        const bool inside = holds (here);
        if (! appInFront() && ! inside)
        {
            if (nowTime > lastInFront + 10) closeAll (nullptr);
        }
        else if (wasHeld && nowTime > openedAt + 250 && ! buttonHeld && ! onArrow)
        {
            if (inside && letGoChooses) chooseCurrent();
            else if ((pointerWasOver || ! letGoChooses) && ! overSome) closeAll (nullptr);
        }
        else
            lastInFront = nowTime;
    }

    // The item under the pointer lit, once it's moved more than 2 points (or a third of a
    // second has gone): not while the keys have it, while it's over the open submenu or on
    // its way there; a submenu closed when the pointer's on another item of this one.
    void lightUnder (Spot screenAt, Spot here, uint32_t nowTime)
    {
        const bool stale = lastMoved != 0 && 350 < (nowTime - lastMoved);
        const auto dx = (float) (lastPointer.x - screenAt.x), dy = (float) (lastPointer.y - screenAt.y);
        const bool moved = 2.0f < std::sqrt (dx * dx + dy * dy);
        const bool over = holds (here);
        if (moved && over)
        {
            pointerIgnored = false;
            lastMoved = nowTime;
        }
        if (! moved && ! stale) return;
        if (pointerIgnored) return;
        if (subMenu != nullptr && subMenu->overThisOrSub()) return;
        const bool towardsSub = over && ! (screenAt == lastPointer) && headingForSub (screenAt);
        lastPointer = screenAt;
        if (towardsSub) return;
        bool onItem = false;
        const int under = itemAt (here, onItem);
        if (under == currentItem) return;
        if (! over && subMenu != nullptr && subMenu->visible) return;
        if (over && onItem && subMenu != nullptr) subMenu->hide (nullptr, true);
        if (! over && ! pointerWasOver) return;
        lightItem (over ? under : -1);
    }

    // Whether the pointer is on its way to the open submenu: within the triangle from where
    // it was (2 back from the submenu) to the submenu's near edge, so crossing other items on
    // the way doesn't close it.
    bool headingForSub (Spot now) const
    {
        if (subMenu == nullptr) return false;
        const Box sub = subMenu->bounds;
        float subX = (float) sub.x;
        Spot old = lastPointer;
        if (sub.x > bounds.x) old.x -= 2;
        else
        {
            old.x += 2;
            subX += (float) sub.w;
        }
        return inTriangle ((float) now.x, (float) now.y, (float) old.x, (float) old.y, subX, (float) sub.y, subX, (float) sub.bottom());
    }

    static bool inTriangle (float px, float py, float ax, float ay, float bx, float by, float cx, float cy)
    {
        const auto side = [] (float x1, float y1, float x2, float y2, float x3, float y3) { return (x1 - x3) * (y2 - y3) - (x2 - x3) * (y1 - y3); };
        const float d1 = side (px, py, ax, ay, bx, by), d2 = side (px, py, bx, by, cx, cy), d3 = side (px, py, cx, cy, ax, ay);
        const bool negative = d1 < 0 || d2 < 0 || d3 < 0, positive = d1 > 0 || d2 > 0 || d3 > 0;
        return ! (negative && positive);
    }

    // Over a scroll arrow's strip (or held below or above it): scrolled, every 20 ms, an
    // item's height times a speed that grows by 4% each time up to 4.
    bool scrollNearEdges (Spot here, uint32_t nowTime)
    {
        if (scrolls() && here.x >= 0 && here.x < bounds.w
            && ((here.y >= 0 && here.y < bounds.h) || buttonsHeld()))
        {
            if (arrowAbove() && here.y < arrowZone) return scroll (nowTime, -1);
            if (arrowBelow() && here.y > bounds.h - arrowZone) return scroll (nowTime, 1);
        }
        scrollSpeed = 1.0;
        return false;
    }

    bool scroll (uint32_t nowTime, int direction)
    {
        if (nowTime > lastScrolled + 20)
        {
            scrollSpeed = std::min (4.0, scrollSpeed * 1.04);
            int amount = 0;
            for (size_t i = 0; i < items.size() && amount == 0; ++i) amount = ((int) scrollSpeed) * items[i].bounds.h;
            scrollBy (amount * direction);
            lastScrolled = nowTime;
        }
        return true;
    }

    // ---- what's lit, and submenus ----

    void setLit (int index, bool shouldBe)
    {
        auto& b = items[(size_t) index];
        shouldBe = shouldBe && b.item->enabled;
        if (b.lit == shouldBe) return;
        b.lit = shouldBe;
        repaint();
    }

    void lightItem (int child)
    {
        if (currentItem >= 0 && currentItem < (int) items.size()) setLit (currentItem, false);
        currentItem = child >= 0 && child < (int) items.size() ? child : -1;
        if (currentItem >= 0)
        {
            setLit (currentItem, true);
            litSince = nowMs();
        }
    }

    bool subShown() const { return subMenu != nullptr && subMenu->visible; }

    bool openSub (int child)
    {
        subMenu.reset();
        if (child < 0 || child >= (int) items.size() || ! opensSub (*items[(size_t) child].item)) return false;
        Options sub = options;   // a submenu's: beside its item, nothing to tell, no least width
        sub.targetGone = nullptr;
        sub.overTarget = nullptr;
        sub.targetKey = nullptr;
        const Box at = items[(size_t) child].bounds;
        sub.target = rectOf ({ at.x + bounds.x, at.y + bounds.y, at.w, at.h });
        sub.minimumWidth = 0;
        subMenu = std::make_unique<Level> (items[(size_t) child].item->sub, this, sub, false);
        subMenu->setVisible (true);
        subMenu->enterModal();
        return true;
    }

    void chooseCurrent()
    {
        if (currentItem >= 0 && choosable (*items[(size_t) currentItem].item)) closeAll (items[(size_t) currentItem].item);
    }

    enum class Direction { forwards, backwards, current };

    // The next item round that can be chosen or opens a submenu (Direction::current: this one, if it can).
    void step (Direction direction)
    {
        ignorePointerUpward();
        const int n = (int) items.size();
        if (n == 0) return;
        int start = currentItem >= 0 ? currentItem : (direction == Direction::backwards ? n - 1 : 0);
        bool moveFirst = direction != Direction::current && currentItem >= 0;
        for (int i = n; --i >= 0;)
        {
            if (moveFirst) start += direction == Direction::backwards ? -1 : 1;
            const auto& item = *items[(size_t) (((start % n) + n) % n)].item;
            if (choosable (item) || opensSub (item))
            {
                lightItem (((start % n) + n) % n);
                return;
            }
            if (! moveFirst) moveFirst = true;
        }
    }

    void ignorePointerUpward()
    {
        pointerIgnored = true;
        if (parent != nullptr) parent->ignorePointerUpward();
    }

    // ---- where the pointer is ----

    bool overAny() const { return parent != nullptr ? parent->overAny() : overThisOrSub(); }
    bool overThisOrSub() const { return visible && (pointerOver() || (subMenu != nullptr && subMenu->overThisOrSub())); }
    bool pointerOver() const { return holds (local (pointerNow())); }
    bool overAt (Spot screen) const
    {
        return visible && (holds (local (screen)) || (subMenu != nullptr && subMenu->overAt (screen)));
    }

    Spot local (Spot screen) const { return { screen.x - bounds.x, screen.y - bounds.y }; }
    bool holds (Spot p) const { return p.x >= 0 && p.y >= 0 && p.x < bounds.w && p.y < bounds.h; }
    static Spot pointerNow() { auto& s = system(); return s.pointer ? spotOf (s.pointer()) : Spot {}; }
    static draw::Point pointOf (Spot p) { return { (float) p.x, (float) p.y }; }

    // What's under a point in the window: an item (the last that holds it), or none.
    int itemAt (Spot p, bool& onItem) const
    {
        onItem = false;
        if (! holds (p)) return -1;
        for (int i = (int) items.size(); --i >= 0;)
            if (items[(size_t) i].bounds.contains (p.x, p.y)) { onItem = true; return i; }
        return -1;
    }

    // A button held: as the last event said, or the system now.
    static bool& buttonsTold() { static bool b = false; return b; }
    static bool buttonsHeld() { auto& s = system(); return buttonsTold() || (s.buttonsDown && s.buttonsDown()); }

    bool appInFront()
    {
        auto& s = system();
        return ! s.inFront || s.inFront();
    }

    // ---- laid out ----

    // Where it opens. Under a target (a menu bar's name, a box): below it, or above if
    // there's more room there and it doesn't fit below. Beside an item (a submenu): toward
    // the screen's wider side, carrying on the way its opener went, the columns narrowed if
    // neither side has room. Kept 1 in from the screen's edges (and 6 from its far ones).

    Box screenAround (Spot point) const
    {
        auto& s = system();
        if (s.screenArea) return boxOf (s.screenArea (pointOf (point)));
        return { 0, 0, 1920, 1080 };
    }

    void place (Box target, bool underTarget)
    {
        const Box screen = screenAround ({ target.centreX(), target.centreY() });
        const int maxMenuHeight = screen.h - 24;
        int x = 0, y = 0, width = 0, height = 0;
        layOutItems (screen.w - 24, maxMenuHeight, width, height);
        if (underTarget)
        {
            x = target.x;
            const int below = screen.bottom() - target.bottom();
            const int above = target.y - screen.y;
            const int margin = 30;
            y = (height < below - margin || below >= above) ? target.bottom() : target.y - height;
        }
        else
        {
            bool rightward = target.centreX() < screen.centreX();
            if (parent != nullptr)
            {
                if (parent->parent != nullptr)
                {
                    const bool openerRightward = parent->bounds.x + parent->bounds.w / 2 > parent->parent->bounds.x + parent->parent->bounds.w / 2;
                    if (openerRightward && target.right() + width < screen.right() - 4) rightward = true;
                    else if ((! openerRightward) && target.x > width + 4) rightward = false;
                }
                else if (target.right() + width < screen.right() - 32)
                    rightward = true;
            }
            const int room = std::max (screen.right() - target.right(), target.x - screen.x) - 32;
            if (room < width)
            {
                layOutItems (room + target.w / 3, maxMenuHeight, width, height);
                if (columns > 1) layOutItems (room - 4, maxMenuHeight, width, height);
                rightward = (screen.right() - target.right()) >= (target.x - screen.x);
            }
            x = rightward ? std::min (screen.right() - width - 4, target.right()) : std::max (screen.x + 4, target.x - width);
            const int border = lookNow().menuBorder();
            if (border == 0) x += rightward ? 1 : -1;
            y = target.centreY() > screen.centreY() ? std::max (screen.y, target.bottom() - height) + border : target.y - border;
        }
        x = std::max (screen.x + 1, std::min (screen.right() - (width + 6), x));
        y = std::max (screen.y + 1, std::min (screen.bottom() - (height + 6), y));
        placed = { x, y, width, height };
        hidesOnLeaving = parent != nullptr && parent->placed.intersects (placed.expanded (-4, -4));
    }

    // Its columns (as given by breaks, else as few as fit) and its size: as tall as the
    // tallest column, at most the screen less 24; scrolled if that's shorter.
    void layOutItems (int widest, int tallest, int& width, int& height)
    {
        if (! items.empty()) items.back().breakAfter = false;
        const int numBreaks = (int) std::count_if (items.begin(), items.end(), [] (const Entry& b) { return b.breakAfter; });
        columns = numBreaks + 1;
        if (numBreaks == 0) breakIntoColumns (widest, tallest);
        measureColumns (widest);
        height = std::min (fullHeight, tallest);
        tooTall = fullHeight > height;
        width = placeItems();
    }

    // More columns, from the fewest asked for, while it's too tall for the screen, narrower
    // than half of it, and under the most (7 unless asked); one fewer if it got too wide.
    // Then as many items in each as fit evenly.
    void breakIntoColumns (int widest, int tallest)
    {
        columns = options.minimumColumns;
        fullHeight = 0;
        const int mostColumns = options.maximumColumns > 0 ? options.maximumColumns : 7;
        for (;;)
        {
            const int totalW = measureEvenColumns (widest);
            if (totalW > widest)
            {
                columns = std::max (1, columns - 1);
                measureEvenColumns (widest);
                break;
            }
            if (totalW > widest / 2 || fullHeight < tallest || columns >= mostColumns) break;
            ++columns;
        }
        const int n = (int) items.size();
        const int perColumn = (n + columns - 1) / columns;
        for (int i = 0;; i += perColumn)
        {
            const int lastInColumn = i + perColumn - 1;
            if (lastInColumn >= n) break;
            items[(size_t) lastInColumn].breakAfter = true;
        }
        if (! items.empty()) items.back().breakAfter = false;
    }

    // Widened to the least width asked for (no wider than allowed), shared evenly.
    int widenToMinimum (int widest)
    {
        int totalW = std::accumulate (columnWidths.begin(), columnWidths.end(), 0);
        const int minWidth = std::min (widest, options.minimumWidth);
        if (totalW < minWidth)
        {
            totalW = minWidth;
            for (auto& column : columnWidths) column = totalW / columns;
        }
        return totalW;
    }

    // Each column's width (its widest item, with the border either side) and the tallest's height.
    void measureColumns (int widest)
    {
        fullHeight = 0;
        columnWidths.clear();
        const int border = lookNow().menuBorder();
        for (size_t it = 0; it < items.size();)
        {
            size_t columnEnd = it;
            while (columnEnd < items.size() && ! items[columnEnd].breakAfter) ++columnEnd;
            if (columnEnd < items.size()) ++columnEnd;   // the break is the column's last
            int colW = options.itemHeight, colH = 0;
            for (size_t i = it; i < columnEnd; ++i)
            {
                colW = std::max (colW, items[i].bounds.w);
                colH += items[i].bounds.h;
            }
            const int widthWithBorder = std::min (widest / std::max (1, columns - 2), colW + border * 2);
            fullHeight = std::max (fullHeight, colH);
            columnWidths.push_back (widthWithBorder);
            it = columnEnd;
        }
        fullHeight += border * 2;
        widenToMinimum (widest);
    }

    int measureEvenColumns (int widest)
    {
        fullHeight = 0;
        int firstInColumn = 0;
        const int n = (int) items.size();
        const int border = lookNow().menuBorder();
        for (int col = 0; col < columns; ++col)
        {
            int colW = options.itemHeight, colH = 0;
            const int inColumn = std::min (n - firstInColumn, (n + columns - 1) / columns);
            for (int i = inColumn; --i >= 0;)
            {
                colW = std::max (colW, items[(size_t) (firstInColumn + i)].bounds.w);
                colH += items[(size_t) (firstInColumn + i)].bounds.h;
            }
            colW = std::min (widest / std::max (1, columns - 2), colW + border * 2);
            if ((int) columnWidths.size() <= col) columnWidths.resize ((size_t) col + 1);
            columnWidths[(size_t) col] = colW;
            fullHeight = std::max (fullHeight, colH);
            firstInColumn += inColumn;
        }
        return widenToMinimum (widest);
    }

    // An item brought into sight; asked for at a height (a list's chosen item over its box),
    // the menu moved to put it there if the scroll strips fit above and below it.
    void showItem (int index, std::optional<int> wantedY)
    {
        const Box screen = screenAround ({ placed.x, placed.y });
        const Box itemArea = items[(size_t) index].bounds;
        // Already seen and nowhere asked for: nothing to do.
        if (! wantedY.has_value() && 0 <= itemArea.y && itemArea.bottom() <= placed.h) return;
        const int needAbove = std::min (arrowZone, itemArea.y);
        const int needBelow = std::min (arrowZone, fullHeight - itemArea.bottom());
        const int targetOnScreen = placed.y + wantedY.value_or (itemArea.y);
        // Over the target, if there's room for the scroll zones above and below it.
        const bool roomOver = needAbove <= (targetOnScreen - screen.y)
                                   && needBelow <= (screen.bottom() - (targetOnScreen + itemArea.h));
        if (wantedY.has_value() && roomOver)
        {
            placed = placed.withY (targetOnScreen - itemArea.y).withHeight (fullHeight).constrainedWithin (screen);
            const int targetInMenu = targetOnScreen - placed.y;
            scrolledBy = itemArea.y - targetInMenu;
        }
        else
        {
            // Else in the menu where it is, as near the target as the scroll zones allow.
            const int targetInMenu = Box::limit (needAbove, placed.h - needBelow - itemArea.h, targetOnScreen - placed.y);
            scrolledBy = itemArea.y - targetInMenu;
        }
        placeItems();
    }

    // Its window where it was placed, shortened by what's scrolled past either end.
    void fitFrame()
    {
        Box r = placed;
        if (scrolledBy < 0) r = r.withTop (r.y - scrolledBy);
        else if (scrolledBy > 0)
        {
            const int spaceAtBottom = r.h - (fullHeight - scrolledBy);
            if (spaceAtBottom > 0) r = { r.x, r.y, r.w, r.h - spaceAtBottom };
        }
        setBounds (r);
        placeItems();
    }

    void setBounds (Box r)
    {
        const bool moved = ! (r.x == bounds.x && r.y == bounds.y && r.w == bounds.w && r.h == bounds.h);
        bounds = r;
        picture.setBounds (draw::Rect { 0, 0, (float) r.w, (float) r.h });
        if (moved && holder != nullptr) holder->setFrame (rectOf (r));
        repaint();
    }

    // Scrolled by delta, no further than its ends.
    void scrollBy (int delta)
    {
        if (scrolls())
        {
            scrolledBy += delta;
            if (delta < 0) scrolledBy = std::max (scrolledBy, 0);
            else if (delta > 0)
            {
                const int limit = fullHeight - placed.h + lookNow().menuBorder();
                scrolledBy = std::min (scrolledBy, limit);
            }
            placeItems();
        }
        else
            scrolledBy = 0;
        fitFrame();
        repaint();
    }

    // Each item placed down its column from the border, less what's scrolled; the width in all.
    int placeItems()
    {
        auto& look = lookNow();
        const int gap = look.menuColumnGap();
        const int top = look.menuBorder() - (scrolledBy + (bounds.y - placed.y));
        size_t col = 0;
        int x = 0, y = top;
        for (auto& b : items)
        {
            const int columnWidth = col < columnWidths.size() ? columnWidths[col] : 0;
            b.bounds = { x, y, columnWidth, b.bounds.h };
            y += b.bounds.h;
            if (b.breakAfter)
            {
                col += 1;
                x += columnWidth + gap;
                y = top;
            }
        }
        return std::accumulate (columnWidths.begin(), columnWidths.end(), 0) + gap * ((int) columnWidths.size() - 1);
    }

    bool scrolls() const { return scrolledBy != 0 || tooTall; }
    bool arrowAbove() const { return scrolls() && scrolledBy > 0; }
    bool arrowBelow() const { return scrolls() && scrolledBy < fullHeight - placed.h; }

    // ---- drawn: the ground, the gaps between columns, each item in sight, the arrows ----

    void repaint() { picture.repaint(); }

    void paint (draw::Canvas& c)
    {
        auto& look = lookNow();
        const Box area { 0, 0, bounds.w, bounds.h };
        look.drawMenuBackground (c, (float) bounds.w, (float) bounds.h);
        const int border = look.menuBorder();
        if (! columnWidths.empty())
        {
            int currentX = 0;
            for (size_t i = 0; i + 1 < columnWidths.size(); ++i)
            {
                look.drawMenuColumnGap (c, rectOf ({ currentX + columnWidths[i], border, look.menuColumnGap(), bounds.h - border * 2 }));
                currentX += columnWidths[i] + look.menuColumnGap();
            }
        }
        for (auto& b : items)
        {
            if (! b.bounds.intersects (area)) continue;
            c.save();
            c.clipTo (rectOf (b.bounds));
            const auto& item = *b.item;
            if (item.isHeader())
                look.drawMenuHeader (c, rectOf ({ b.bounds.x + border, b.bounds.y, b.bounds.w - border * 2, b.bounds.h }), item.text);
            else
            {
                const bool hasSub = item.sub != nullptr && (item.id == 0 || item.sub->getNumItems() > 0);
                look.drawMenuItem (c, rectOf (b.bounds), item, b.lit, hasSub);
            }
            c.restore();
        }
        if (scrolls())
        {
            if (arrowAbove()) look.drawMenuScrollArrow (c, rectOf ({ 0, 0, bounds.w, arrowZone }), true);
            if (arrowBelow()) look.drawMenuScrollArrow (c, rectOf ({ 0, bounds.h - arrowZone, bounds.w, arrowZone }), false);
        }
    }

    // ---- what it holds ----

    std::shared_ptr<const Menu> menu;
    Level* parent = nullptr;
    Options options;
    std::vector<Entry> items;
    Box placed, bounds;
    bool visible = false, inModal = false;
    bool tooTall = false, hidesOnLeaving = false, pointerIgnored = false;
    int columns = 0, fullHeight = 0, scrolledBy = 0;
    int currentItem = -1;
    std::unique_ptr<Level> subMenu;
    std::vector<int> columnWidths;
    uint32_t openedAt = 0, lastInFront = 0, litSince = 0;
    bool closed = false, pointerWasOver = false, letGoChooses = true;
    // Following the pointer.
    Spot lastPointer;
    double scrollSpeed = 0;
    uint32_t lastScrolled = nowMs(), lastMoved = 0;
    bool buttonHeld = false;
    // Its window, and what it shows.
    std::unique_ptr<Picture> pictureOwner = std::make_unique<Picture>();
    Picture& picture = *pictureOwner;
    std::unique_ptr<System::Holder> holder;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::function<void (int)> answer;   // the menu's own (not a submenu's)
};

// ---- what's open ----

namespace
{
std::unique_ptr<DrawnMenu::Level>& shownMenu() { static std::unique_ptr<DrawnMenu::Level> m; return m; }
std::vector<std::unique_ptr<DrawnMenu::Level>>& goingMenus() { static std::vector<std::unique_ptr<DrawnMenu::Level>> c; return c; }

std::vector<DrawnMenu::Level*> openLevels()
{
    std::vector<DrawnMenu::Level*> out;
    for (auto* l = shownMenu().get(); l != nullptr && l->visible; l = l->subMenu.get())
    {
        out.push_back (l);
        if (! l->subShown()) break;
    }
    return out;
}

void watchPointer (bool on);
} // namespace

// The menu's answer: its windows gone first, then the answer, a message later.
void DrawnMenu::Level::answered (Level* root, int result)
{
    auto& open = shownMenu();
    if (open.get() != root) return;
    goingMenus().push_back (std::move (open));
    watchPointer (false);
    messages::post ([root, result]
    {
        auto& closing = goingMenus();
        const auto at = std::find_if (closing.begin(), closing.end(), [root] (const auto& l) { return l.get() == root; });
        if (at == closing.end()) return;
        auto answer = std::move ((*at)->answer);
        closing.erase (at);
        if (answer) answer (result);
    });
}

namespace
{
void watchPointer (bool on)
{
    if (on) Window::setPointerWatch ([] (const Window::Pointer& p) { DrawnMenu::pointerEvent (p); });
    else Window::setPointerWatch (nullptr);
    if (auto& others = DrawnMenu::system().watchOthers) others (on);
}
} // namespace

void DrawnMenu::show (const Menu& menu, Options options, std::function<void (int)> answer)
{
    // One at a time: the one open is let go of first, answering 0.
    dismissAll();
    if (menu.items().empty()) { if (answer) messages::post ([answer] { answer (0); }); return; }
    // What the last event said of the buttons is the system's from here on (a let go
    // after the last menu went isn't told).
    Level::buttonsTold() = false;
    const bool align = ! options.target.empty();
    auto level = std::make_unique<Level> (std::make_shared<const Menu> (menu), nullptr, std::move (options), align);
    level->answer = std::move (answer);
    auto* shown = level.get();
    shownMenu() = std::move (level);
    watchPointer (true);
    shown->setVisible (true);
    shown->enterModal();
}

bool DrawnMenu::isOpen() { return shownMenu() != nullptr || ! goingMenus().empty(); }

void DrawnMenu::dismissAll()
{
    if (auto& open = shownMenu()) open->closeAll (nullptr);
}

void DrawnMenu::pointerEvent (const Window::Pointer& e)
{
    // Each window, the menu's first, then each submenu's, in the order they opened; those
    // gone meanwhile skipped.
    if (e.kind != Window::Pointer::Kind::wheel) Level::buttonsTold() = e.mods.isAnyButtonDown();
    // What it was opened for, first (it listened before the menu showed).
    if (auto& open = shownMenu(); open != nullptr && open->options.heardToo)
        if (auto heard = open->options.heardToo) heard (e);
    std::vector<std::pair<Level*, std::shared_ptr<bool>>> now;
    for (auto* l = shownMenu().get(); l != nullptr; l = l->subMenu.get()) now.push_back ({ l, l->alive });
    if (e.kind == Window::Pointer::Kind::wheel)
    {
        // The wheel over the window on top moves it more than once: once for the window
        // under it, once more for an item under it (but a heading), then once as every
        // window is told.
        auto levels = openLevels();
        if (! levels.empty())
        {
            auto* top = levels.back();
            const auto at = top->local (spotOf (e.screen));
            if (top->holds (at))
            {
                bool onItem = false;
                const int under = top->itemAt (at, onItem);
                const int extra = 1 + (under >= 0 && ! top->items[(size_t) under].item->isHeader() ? 1 : 0);
                for (int i = 0; i < extra; ++i) top->pointerEvent (e);
            }
        }
    }
    for (auto& [l, alive] : now)
        if (*alive) l->pointerEvent (e);
}

void DrawnMenu::pressElsewhere()
{
    auto levels = openLevels();
    if (! levels.empty()) levels.back()->pressedElsewhere();
}

bool DrawnMenu::overAnyMenu (draw::Point screen)
{
    auto& open = shownMenu();
    return open != nullptr && open->overAt (spotOf (screen));
}

int DrawnMenu::levels() { return (int) openLevels().size(); }

namespace
{
DrawnMenu::Level* levelAt (int i)
{
    auto all = openLevels();
    return i >= 0 && i < (int) all.size() ? all[(size_t) i] : nullptr;
}
} // namespace

draw::Rect DrawnMenu::frameOf (int i) { auto* l = levelAt (i); return l != nullptr ? rectOf (l->bounds) : draw::Rect {}; }

std::vector<draw::Rect> DrawnMenu::itemsOf (int i)
{
    std::vector<draw::Rect> out;
    if (auto* l = levelAt (i))
        for (auto& b : l->items) out.push_back (rectOf (b.bounds));
    return out;
}

int DrawnMenu::litOf (int i)
{
    if (auto* l = levelAt (i))
        for (size_t k = 0; k < l->items.size(); ++k)
            if (l->items[k].lit && ! l->items[k].item->isHeader() && ! l->items[k].item->isSeparator()) return (int) k;
    return -1;
}

int DrawnMenu::currentOf (int i) { auto* l = levelAt (i); return l != nullptr ? l->currentItem : -1; }
int DrawnMenu::scrolledOf (int i) { auto* l = levelAt (i); return l != nullptr ? l->scrolledBy : 0; }
Window* DrawnMenu::windowOf (int i) { auto* l = levelAt (i); return l != nullptr ? &l->holder->window() : nullptr; }

} // namespace kf::ui
