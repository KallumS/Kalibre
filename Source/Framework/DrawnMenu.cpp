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
// JUCE's Rectangle<int>, with its sums as JUCE does them.
struct R
{
    int x = 0, y = 0, w = 0, h = 0;
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    int centreX() const { return x + w / 2; }
    int centreY() const { return y + h / 2; }
    bool isEmpty() const { return w <= 0 || h <= 0; }
    bool contains (int px, int py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    bool intersects (R o) const
    {
        return x + w > o.x && y + h > o.y && x < o.x + o.w && y < o.y + o.h && w > 0 && h > 0 && o.w > 0 && o.h > 0;
    }
    R expanded (int dx, int dy) const { return { x - dx, y - dy, std::max (0, w + dx * 2), std::max (0, h + dy * 2) }; }
    R withY (int ny) const { return { x, ny, w, h }; }
    R withHeight (int nh) const { return { x, y, w, std::max (0, nh) }; }
    R withTop (int top) const { return { x, top, w, std::max (0, y + h - top) }; }
    R withSize (int nw, int nh) const { return { x, y, std::max (0, nw), std::max (0, nh) }; }
    static int limit (int lo, int hi, int v) { return v < lo ? lo : (hi < v ? hi : v); }   // JUCE's jlimit
    R constrainedWithin (R a) const
    {
        const R room = a.withSize (a.w - w, a.h - h);
        return { limit (room.x, room.x + room.w, x), limit (room.y, room.y + room.h, y), std::min (w, a.w), std::min (h, a.h) };
    }
};

struct P { int x = 0, y = 0; bool operator== (const P&) const = default; };

R toR (draw::Rect r) { return { (int) std::lround (r.x), (int) std::lround (r.y), (int) std::lround (r.w), (int) std::lround (r.h) }; }
draw::Rect toRect (R r) { return { (float) r.x, (float) r.y, (float) r.w, (float) r.h }; }
P toP (draw::Point p) { return { roundToInt (p.x), roundToInt (p.y) }; }

constexpr int scrollZone = 24;   // JUCE's PopupMenuSettings::scrollZone

bool canBeTriggered (const Menu::Item& i) { return i.enabled && i.id != 0 && ! i.isHeader(); }
bool canBeHighlightedByKeyboard (const Menu::Item& i) { return i.enabled && i.id != 0 && ! i.isHeader(); }
bool hasActiveSubMenu (const Menu::Item& i) { return i.enabled && i.sub != nullptr && ! i.sub->items().empty(); }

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

// ---- one window of it: JUCE's MenuWindow and its MouseSourceState ----

struct DrawnMenu::Level : private Timer
{
    struct Box
    {
        const Menu::Item* item = nullptr;
        R bounds;                 // in the window, as JUCE's ItemComponent's
        bool lit = false;         // its isHighlighted
        bool breakAfter = false;  // the last of a column
    };

    // What its window shows: the background, the items, the scroll arrows.
    struct Picture : View
    {
        Level* level = nullptr;
        Picture() { setInterceptsMouseClicks (false, false); }
        void paint (draw::Canvas& c) override { if (level != nullptr) level->paint (c); }
    };

    Level (std::shared_ptr<const Menu> m, Level* parentWindow, Options o, bool alignToRectangle)
        : menu (std::move (m)), parent (parentWindow), options (std::move (o))
    {
        windowCreationTime = lastFocusedTime = timeEnteredCurrentChildComp = nowMs();
        mouseUpCanTrigger = ! buttonsHeld();
        auto& look = lookNow();
        const auto& all = menu->items();
        for (size_t i = 0; i < all.size(); ++i)
        {
            const auto& item = all[i];
            if (i + 1 < all.size() || ! item.isSeparator())
            {
                Box b;
                b.item = &item;
                // JUCE's ItemComponent: its ideal size, the keys' words measured with its own.
                draw::Point ideal;
                if (item.isHeader()) ideal = look.menuHeaderSize (item.text);
                else
                {
                    const String measured = item.keys.isNotEmpty() ? item.text + "   " + item.keys : item.text;
                    ideal = look.menuItemSize (item.isSeparator() ? String() : measured, item.isSeparator(), options.itemHeight);
                }
                b.bounds = { 0, 0, (int) ideal.x, R::limit (1, 600, (int) ideal.y) };
                items.push_back (b);
                if (options.selectedId != 0 && item.id == options.selectedId) setCurrentlyHighlightedChild ((int) items.size() - 1);
            }
        }
        calculateWindowPos (toR (options.target), alignToRectangle);
        bounds = { windowPos.x, windowPos.y, 0, 0 };
        if (const int visibleId = options.visibleId)
        {
            for (size_t i = 0; i < items.size(); ++i)
                if (items[i].item->id == visibleId)
                {
                    const R target = toR (options.target);
                    ensureItemComponentIsVisible ((int) i, target.y - windowPos.y);
                    break;
                }
        }
        picture.level = this;
        auto& s = system();
        holder = s.makeWindow ? s.makeWindow (picture, toRect (windowPos)) : nullptr;
        if (holder == nullptr) holder = std::make_unique<Headless> (picture);
        holder->window().keysLeft = [this] (const Key& k) { return keyPressed (k); };
        resizeToBestWindowPos();
        startTimerHz (20);   // its MouseSourceState's
    }

    ~Level() override
    {
        stopTimer();
        *alive = false;
        activeSubMenu.reset();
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
        Window::addModal (holder->window(), { [this, me] { if (*me) inputAttemptWhenModal(); }, false, true });
    }

    void leaveModal()
    {
        if (! inModal) return;
        inModal = false;
        if (holder != nullptr) Window::removeModal (holder->window());
    }

    // JUCE's exitModalState: the menu's answer, for the menu itself (a submenu has none).
    void exitModalState (int result)
    {
        if (! inModal) return;
        leaveModal();
        if (parent == nullptr) finished (this, result);
    }
    static void finished (Level*, int result);   // below, with what's open

    void hide (const Menu::Item* item, bool makeInvisible)
    {
        if (! visible) return;
        auto me = alive;
        activeSubMenu.reset();
        currentChild = -1;
        const int resultID = item != nullptr ? item->id : 0;
        // The answer comes first, then the item's action, a message each, as JUCE's.
        std::function<void()> action = resultID != 0 && item != nullptr ? item->action : nullptr;
        exitModalState (resultID);
        if (*me)
        {
            exitingModalState = true;
            if (makeInvisible) setVisible (false);
        }
        if (action) messages::post (std::move (action));
    }

    void dismissMenu (const Menu::Item* item)
    {
        if (parent != nullptr) { parent->dismissMenu (item); return; }
        if (item != nullptr)
        {
            const Menu::Item copy = *item;   // what it points into may go meanwhile
            hide (&copy, false);
        }
        else
            hide (nullptr, true);
    }

    bool windowIsStillValid()
    {
        if (! visible) return false;
        if (options.targetGone && options.targetGone()) { dismissMenu (nullptr); return false; }
        if (exitingModalState) return false;
        return true;
    }

    // ---- the keys (JUCE's MenuWindow::keyPressed) ----

    bool keyPressed (const Key& key)
    {
        const int code = key.code();
        auto me = alive;
        if (code == Key::down) selectNextItem (Direction::forwards);
        else if (code == Key::up) selectNextItem (Direction::backwards);
        else if (code == Key::left)
        {
            if (parent != nullptr)
            {
                auto* parentWindow = parent;
                auto parentAlive = parent->alive;
                const int currentChildOfParent = parent->currentChild;
                hide (nullptr, true);
                if (*parentAlive) parentWindow->setCurrentlyHighlightedChild (currentChildOfParent);
                if (*me) disableMouseMovesOnMenuAndAncestors();
            }
            else if (options.targetKey)
                options.targetKey (key);
        }
        else if (code == Key::right)
        {
            disableMouseMovesOnMenuAndAncestors();
            if (showSubMenuFor (currentChild))
            {
                if (isSubMenuVisible()) activeSubMenu->selectNextItem (Direction::current);
            }
            else if (options.targetKey)
                options.targetKey (key);
        }
        else if (code == Key::enter || code == Key::space)
            triggerCurrentlyHighlightedItem();
        else if (code == Key::escape)
            dismissMenu (nullptr);
        else
            return false;
        return true;
    }

    // ---- a press elsewhere (JUCE's inputAttemptWhenModal) ----

    void inputAttemptWhenModal()
    {
        auto me = alive;
        handleMouseEventWithPosition (pointerNow());
        if (! *me) return;
        if (! isOverAnyMenu())
        {
            // On what it opened for: closed a moment later, so that press doesn't open it again.
            if (parent == nullptr && options.overTarget && options.overTarget (toPoint (pointerNow())))
            {
                messages::post ([me, this] { if (*me) dismissMenu (nullptr); });
                return;
            }
            dismissMenu (nullptr);
        }
    }

    // ---- the pointer, told of every event wherever it is (JUCE's global mouse listener) ----

    void pointerEvent (const Window::Pointer& e)
    {
        using K = Window::Pointer::Kind;
        auto me = alive;
        const auto at = toP (e.screen);
        if (e.kind == K::wheel)
        {
            alterChildYPos (roundToInt (-10.0f * e.wheel.deltaY * (float) scrollZone));
            return;
        }
        if (e.kind == K::move || e.kind == K::drag) mouseUpCanTrigger = true;
        handleMouseEvent (at);
        if (*me && e.kind == K::up) mouseUpCanTrigger = true;
    }

    void handleMouseEvent (P screen)
    {
        mouseWasOver = mouseWasOver || reallyContains (local (screen));
        handleMouseEventWithPosition (screen);
    }

    void timerCallback() override { handleMouseEventWithPosition (pointerNow()); }

    void handleMouseEventWithPosition (P screen)
    {
        if (! windowIsStillValid()) return;
        startTimerHz (20);
        handleMousePosition (screen);
    }

    void handleMousePosition (P globalMousePos)
    {
        auto me = alive;
        const auto localMousePos = local (globalMousePos);
        const auto timeNow = nowMs();
        if (timeNow > timeEnteredCurrentChildComp + 100 && reallyContains (localMousePos) && currentChild >= 0
            && ! (disableMouseMoves || isSubMenuVisible()))
            showSubMenuFor (currentChild);
        if (! *me) return;
        highlightItemUnderMouse (globalMousePos, localMousePos, timeNow);
        if (! *me) return;
        const bool overScrollArea = scrollIfNecessary (localMousePos, timeNow);
        const bool isOverAny = isOverAnyMenu();
        if (hideOnExit && mouseWasOver && ! isOverAny) hide (nullptr, true);
        else checkButtonState (localMousePos, timeNow, isDown, overScrollArea, isOverAny);
    }

    void checkButtonState (P localMousePos, uint32_t timeNow, bool wasDown, bool overScrollArea, bool isOverAny)
    {
        isDown = mouseWasOver && buttonsHeld();
        const bool reallyContained = reallyContains (localMousePos);
        if (! doesAnyWindowHaveFocus() && ! reallyContained)
        {
            if (timeNow > lastFocusedTime + 10) dismissMenu (nullptr);
        }
        else if (wasDown && timeNow > windowCreationTime + 250 && ! isDown && ! overScrollArea)
        {
            if (reallyContained && mouseUpCanTrigger) triggerCurrentlyHighlightedItem();
            else if ((mouseWasOver || ! mouseUpCanTrigger) && ! isOverAny) dismissMenu (nullptr);
        }
        else
            lastFocusedTime = timeNow;
    }

    void highlightItemUnderMouse (P globalMousePos, P localMousePos, uint32_t timeNow)
    {
        const bool mouseTimedOut = lastMoveTime != 0 && 350 < (timeNow - lastMoveTime);
        const auto dx = (float) (lastMousePos.x - globalMousePos.x), dy = (float) (lastMousePos.y - globalMousePos.y);
        const bool mouseHasMoved = 2.0f < std::sqrt (dx * dx + dy * dy);
        const bool isMouseOver = reallyContains (localMousePos);
        if (mouseHasMoved && isMouseOver)
        {
            disableMouseMoves = false;
            lastMoveTime = timeNow;
        }
        if (! mouseHasMoved && ! mouseTimedOut) return;
        if (disableMouseMoves) return;
        if (activeSubMenu != nullptr && activeSubMenu->isOverChildren()) return;
        const bool isMovingTowardsMenu = isMouseOver && ! (globalMousePos == lastMousePos) && isMovingTowardsSubmenu (globalMousePos);
        lastMousePos = globalMousePos;
        if (isMovingTowardsMenu) return;
        bool overAChild = false;
        const int itemUnderMouse = itemAt (localMousePos, overAChild);
        if (itemUnderMouse == currentChild) return;
        if (! isMouseOver && activeSubMenu != nullptr && activeSubMenu->visible) return;
        if (isMouseOver && overAChild && activeSubMenu != nullptr) activeSubMenu->hide (nullptr, true);
        if (! isMouseOver && ! mouseWasOver) return;
        setCurrentlyHighlightedChild (isMouseOver ? itemUnderMouse : -1);
    }

    // JUCE's guess that the pointer is on its way to the open submenu: within the
    // triangle from where it was to the submenu's near edge.
    bool isMovingTowardsSubmenu (P newGlobalPos) const
    {
        if (activeSubMenu == nullptr) return false;
        const R sub = activeSubMenu->bounds;
        float subX = (float) sub.x;
        P old = lastMousePos;
        if (sub.x > bounds.x) old.x -= 2;
        else
        {
            old.x += 2;
            subX += (float) sub.w;
        }
        return inTriangle ((float) newGlobalPos.x, (float) newGlobalPos.y, (float) old.x, (float) old.y, subX, (float) sub.y, subX, (float) sub.bottom());
    }

    static bool inTriangle (float px, float py, float ax, float ay, float bx, float by, float cx, float cy)
    {
        const auto side = [] (float x1, float y1, float x2, float y2, float x3, float y3) { return (x1 - x3) * (y2 - y3) - (x2 - x3) * (y1 - y3); };
        const float d1 = side (px, py, ax, ay, bx, by), d2 = side (px, py, bx, by, cx, cy), d3 = side (px, py, cx, cy, ax, ay);
        const bool negative = d1 < 0 || d2 < 0 || d3 < 0, positive = d1 > 0 || d2 > 0 || d3 > 0;
        return ! (negative && positive);
    }

    bool scrollIfNecessary (P localMousePos, uint32_t timeNow)
    {
        if (canScroll() && localMousePos.x >= 0 && localMousePos.x < bounds.w
            && ((localMousePos.y >= 0 && localMousePos.y < bounds.h) || buttonsHeld()))
        {
            if (isTopScrollZoneActive() && localMousePos.y < scrollZone) return scroll (timeNow, -1);
            if (isBottomScrollZoneActive() && localMousePos.y > bounds.h - scrollZone) return scroll (timeNow, 1);
        }
        scrollAcceleration = 1.0;
        return false;
    }

    bool scroll (uint32_t timeNow, int direction)
    {
        if (timeNow > lastScrollTime + 20)
        {
            scrollAcceleration = std::min (4.0, scrollAcceleration * 1.04);
            int amount = 0;
            for (size_t i = 0; i < items.size() && amount == 0; ++i) amount = ((int) scrollAcceleration) * items[i].bounds.h;
            alterChildYPos (amount * direction);
            lastScrollTime = timeNow;
        }
        return true;
    }

    // ---- what's lit, and submenus ----

    void setHighlighted (int index, bool shouldBe)
    {
        auto& b = items[(size_t) index];
        shouldBe = shouldBe && b.item->enabled;
        if (b.lit == shouldBe) return;
        b.lit = shouldBe;
        repaint();
    }

    void setCurrentlyHighlightedChild (int child)
    {
        if (currentChild >= 0 && currentChild < (int) items.size()) setHighlighted (currentChild, false);
        currentChild = child >= 0 && child < (int) items.size() ? child : -1;
        if (currentChild >= 0)
        {
            setHighlighted (currentChild, true);
            timeEnteredCurrentChildComp = nowMs();
        }
    }

    bool isSubMenuVisible() const { return activeSubMenu != nullptr && activeSubMenu->visible; }

    bool showSubMenuFor (int child)
    {
        activeSubMenu.reset();
        if (child < 0 || child >= (int) items.size() || ! hasActiveSubMenu (*items[(size_t) child].item)) return false;
        Options sub = options;   // JUCE's forSubmenu: no target part, no minimum width
        sub.targetGone = nullptr;
        sub.overTarget = nullptr;
        sub.targetKey = nullptr;
        const R at = items[(size_t) child].bounds;
        sub.target = toRect ({ at.x + bounds.x, at.y + bounds.y, at.w, at.h });
        sub.minimumWidth = 0;
        activeSubMenu = std::make_unique<Level> (items[(size_t) child].item->sub, this, sub, false);
        activeSubMenu->setVisible (true);
        activeSubMenu->enterModal();
        return true;
    }

    void triggerCurrentlyHighlightedItem()
    {
        if (currentChild >= 0 && canBeTriggered (*items[(size_t) currentChild].item)) dismissMenu (items[(size_t) currentChild].item);
    }

    enum class Direction { forwards, backwards, current };

    void selectNextItem (Direction direction)
    {
        disableMouseMovesOnMenuAndAncestors();
        const int n = (int) items.size();
        if (n == 0) return;
        int start = currentChild >= 0 ? currentChild : (direction == Direction::backwards ? n - 1 : 0);
        bool preIncrement = direction != Direction::current && currentChild >= 0;
        for (int i = n; --i >= 0;)
        {
            if (preIncrement) start += direction == Direction::backwards ? -1 : 1;
            const auto& item = *items[(size_t) (((start % n) + n) % n)].item;
            if (canBeHighlightedByKeyboard (item) || hasActiveSubMenu (item))
            {
                setCurrentlyHighlightedChild (((start % n) + n) % n);
                return;
            }
            if (! preIncrement) preIncrement = true;
        }
    }

    void disableMouseMovesOnMenuAndAncestors()
    {
        disableMouseMoves = true;
        if (parent != nullptr) parent->disableMouseMovesOnMenuAndAncestors();
    }

    // ---- where the pointer is ----

    bool isOverAnyMenu() const { return parent != nullptr ? parent->isOverAnyMenu() : isOverChildren(); }
    bool isOverChildren() const { return visible && (isAnyMouseOver() || (activeSubMenu != nullptr && activeSubMenu->isOverChildren())); }
    bool isAnyMouseOver() const { return reallyContains (local (pointerNow())); }
    bool overAt (P screen) const
    {
        return visible && (reallyContains (local (screen)) || (activeSubMenu != nullptr && activeSubMenu->overAt (screen)));
    }

    P local (P screen) const { return { screen.x - bounds.x, screen.y - bounds.y }; }
    bool reallyContains (P p) const { return p.x >= 0 && p.y >= 0 && p.x < bounds.w && p.y < bounds.h; }
    static P pointerNow() { auto& s = system(); return s.pointer ? toP (s.pointer()) : P {}; }
    static draw::Point toPoint (P p) { return { (float) p.x, (float) p.y }; }

    // What's under a point in the window (JUCE's getComponentAt): an item, or none.
    int itemAt (P p, bool& overAChild) const
    {
        overAChild = false;
        if (! reallyContains (p)) return -1;
        for (int i = (int) items.size(); --i >= 0;)
            if (items[(size_t) i].bounds.contains (p.x, p.y)) { overAChild = true; return i; }
        return -1;
    }

    // A button held: as the last event said, or the system now.
    static bool& buttonsTold() { static bool b = false; return b; }
    static bool buttonsHeld() { auto& s = system(); return buttonsTold() || (s.buttonsDown && s.buttonsDown()); }

    bool doesAnyWindowHaveFocus()
    {
        auto& s = system();
        return ! s.inFront || s.inFront();
    }

    // ---- laid out (JUCE's calculateWindowPos and the sums after it) ----

    R getParentArea (P point) const
    {
        auto& s = system();
        if (s.screenArea) return toR (s.screenArea (toPoint (point)));
        return { 0, 0, 1920, 1080 };
    }

    void calculateWindowPos (R target, bool alignToRectangle)
    {
        const R parentArea = getParentArea ({ target.centreX(), target.centreY() });
        const int maxMenuHeight = parentArea.h - 24;
        int x = 0, y = 0, widthToUse = 0, heightToUse = 0;
        layoutMenuItems (parentArea.w - 24, maxMenuHeight, widthToUse, heightToUse);
        if (alignToRectangle)
        {
            x = target.x;
            const int spaceUnder = parentArea.bottom() - target.bottom();
            const int spaceOver = target.y - parentArea.y;
            const int bufferHeight = 30;
            y = (heightToUse < spaceUnder - bufferHeight || spaceUnder >= spaceOver) ? target.bottom() : target.y - heightToUse;
        }
        else
        {
            bool tendTowardsRight = target.centreX() < parentArea.centreX();
            if (parent != nullptr)
            {
                if (parent->parent != nullptr)
                {
                    const bool parentGoingRight = parent->bounds.x + parent->bounds.w / 2 > parent->parent->bounds.x + parent->parent->bounds.w / 2;
                    if (parentGoingRight && target.right() + widthToUse < parentArea.right() - 4) tendTowardsRight = true;
                    else if ((! parentGoingRight) && target.x > widthToUse + 4) tendTowardsRight = false;
                }
                else if (target.right() + widthToUse < parentArea.right() - 32)
                    tendTowardsRight = true;
            }
            const int biggestSpace = std::max (parentArea.right() - target.right(), target.x - parentArea.x) - 32;
            if (biggestSpace < widthToUse)
            {
                layoutMenuItems (biggestSpace + target.w / 3, maxMenuHeight, widthToUse, heightToUse);
                if (numColumns > 1) layoutMenuItems (biggestSpace - 4, maxMenuHeight, widthToUse, heightToUse);
                tendTowardsRight = (parentArea.right() - target.right()) >= (target.x - parentArea.x);
            }
            x = tendTowardsRight ? std::min (parentArea.right() - widthToUse - 4, target.right()) : std::max (parentArea.x + 4, target.x - widthToUse);
            const int border = lookNow().menuBorder();
            if (border == 0) x += tendTowardsRight ? 1 : -1;
            y = target.centreY() > parentArea.centreY() ? std::max (parentArea.y, target.bottom() - heightToUse) + border : target.y - border;
        }
        x = std::max (parentArea.x + 1, std::min (parentArea.right() - (widthToUse + 6), x));
        y = std::max (parentArea.y + 1, std::min (parentArea.bottom() - (heightToUse + 6), y));
        windowPos = { x, y, widthToUse, heightToUse };
        hideOnExit = parent != nullptr && parent->windowPos.intersects (windowPos.expanded (-4, -4));
    }

    void layoutMenuItems (int maxMenuW, int maxMenuH, int& width, int& height)
    {
        if (! items.empty()) items.back().breakAfter = false;
        const int numBreaks = (int) std::count_if (items.begin(), items.end(), [] (const Box& b) { return b.breakAfter; });
        numColumns = numBreaks + 1;
        if (numBreaks == 0) insertColumnBreaks (maxMenuW, maxMenuH);
        workOutManualSize (maxMenuW);
        height = std::min (contentHeight, maxMenuH);
        needsToScroll = contentHeight > height;
        width = updateYPositions();
    }

    void insertColumnBreaks (int maxMenuW, int maxMenuH)
    {
        numColumns = options.minimumColumns;
        contentHeight = 0;
        const int maximumNumColumns = options.maximumColumns > 0 ? options.maximumColumns : 7;
        for (;;)
        {
            const int totalW = workOutBestSize (maxMenuW);
            if (totalW > maxMenuW)
            {
                numColumns = std::max (1, numColumns - 1);
                workOutBestSize (maxMenuW);
                break;
            }
            if (totalW > maxMenuW / 2 || contentHeight < maxMenuH || numColumns >= maximumNumColumns) break;
            ++numColumns;
        }
        const int n = (int) items.size();
        const int itemsPerColumn = (n + numColumns - 1) / numColumns;
        for (int i = 0;; i += itemsPerColumn)
        {
            const int breakIndex = i + itemsPerColumn - 1;
            if (breakIndex >= n) break;
            items[(size_t) breakIndex].breakAfter = true;
        }
        if (! items.empty()) items.back().breakAfter = false;
    }

    int correctColumnWidths (int maxMenuW)
    {
        int totalW = std::accumulate (columnWidths.begin(), columnWidths.end(), 0);
        const int minWidth = std::min (maxMenuW, options.minimumWidth);
        if (totalW < minWidth)
        {
            totalW = minWidth;
            for (auto& column : columnWidths) column = totalW / numColumns;
        }
        return totalW;
    }

    void workOutManualSize (int maxMenuW)
    {
        contentHeight = 0;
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
            const int adjustedColW = std::min (maxMenuW / std::max (1, numColumns - 2), colW + border * 2);
            contentHeight = std::max (contentHeight, colH);
            columnWidths.push_back (adjustedColW);
            it = columnEnd;
        }
        contentHeight += border * 2;
        correctColumnWidths (maxMenuW);
    }

    int workOutBestSize (int maxMenuW)
    {
        contentHeight = 0;
        int childNum = 0;
        const int n = (int) items.size();
        const int border = lookNow().menuBorder();
        for (int col = 0; col < numColumns; ++col)
        {
            int colW = options.itemHeight, colH = 0;
            const int numChildren = std::min (n - childNum, (n + numColumns - 1) / numColumns);
            for (int i = numChildren; --i >= 0;)
            {
                colW = std::max (colW, items[(size_t) (childNum + i)].bounds.w);
                colH += items[(size_t) (childNum + i)].bounds.h;
            }
            colW = std::min (maxMenuW / std::max (1, numColumns - 2), colW + border * 2);
            if ((int) columnWidths.size() <= col) columnWidths.resize ((size_t) col + 1);
            columnWidths[(size_t) col] = colW;
            contentHeight = std::max (contentHeight, colH);
            childNum += numChildren;
        }
        return correctColumnWidths (maxMenuW);
    }

    void ensureItemComponentIsVisible (int index, std::optional<int> wantedY)
    {
        const R parentArea = getParentArea ({ windowPos.x, windowPos.y });
        const R itemBounds = items[(size_t) index].bounds;
        // Already seen and nowhere asked for: nothing to do.
        if (! wantedY.has_value() && 0 <= itemBounds.y && itemBounds.bottom() <= windowPos.h) return;
        const int spaceNeededAboveItem = std::min (scrollZone, itemBounds.y);
        const int spaceNeededBelowItem = std::min (scrollZone, contentHeight - itemBounds.bottom());
        const int parentSpaceTargetY = windowPos.y + wantedY.value_or (itemBounds.y);
        // Over the target, if there's room for the scroll zones above and below it.
        const bool isSpaceToOverlay = spaceNeededAboveItem <= (parentSpaceTargetY - parentArea.y)
                                   && spaceNeededBelowItem <= (parentArea.bottom() - (parentSpaceTargetY + itemBounds.h));
        if (wantedY.has_value() && isSpaceToOverlay)
        {
            windowPos = windowPos.withY (parentSpaceTargetY - itemBounds.y).withHeight (contentHeight).constrainedWithin (parentArea);
            const int menuSpaceTargetY = parentSpaceTargetY - windowPos.y;
            childYOffset = itemBounds.y - menuSpaceTargetY;
        }
        else
        {
            // Else in the menu where it is, as near the target as the scroll zones allow.
            const int menuSpaceTargetY = R::limit (spaceNeededAboveItem, windowPos.h - spaceNeededBelowItem - itemBounds.h, parentSpaceTargetY - windowPos.y);
            childYOffset = itemBounds.y - menuSpaceTargetY;
        }
        updateYPositions();
    }

    void resizeToBestWindowPos()
    {
        R r = windowPos;
        if (childYOffset < 0) r = r.withTop (r.y - childYOffset);
        else if (childYOffset > 0)
        {
            const int spaceAtBottom = r.h - (contentHeight - childYOffset);
            if (spaceAtBottom > 0) r = { r.x, r.y, r.w, r.h - spaceAtBottom };
        }
        setBounds (r);
        updateYPositions();
    }

    void setBounds (R r)
    {
        const bool moved = ! (r.x == bounds.x && r.y == bounds.y && r.w == bounds.w && r.h == bounds.h);
        bounds = r;
        picture.setBounds (draw::Rect { 0, 0, (float) r.w, (float) r.h });
        if (moved && holder != nullptr) holder->setFrame (toRect (r));
        repaint();
    }

    void alterChildYPos (int delta)
    {
        if (canScroll())
        {
            childYOffset += delta;
            if (delta < 0) childYOffset = std::max (childYOffset, 0);
            else if (delta > 0)
            {
                const int limit = contentHeight - windowPos.h + lookNow().menuBorder();
                childYOffset = std::min (childYOffset, limit);
            }
            updateYPositions();
        }
        else
            childYOffset = 0;
        resizeToBestWindowPos();
        repaint();
    }

    int updateYPositions()
    {
        auto& look = lookNow();
        const int separatorWidth = look.menuColumnGap();
        const int initialY = look.menuBorder() - (childYOffset + (bounds.y - windowPos.y));
        size_t col = 0;
        int x = 0, y = initialY;
        for (auto& b : items)
        {
            const int columnWidth = col < columnWidths.size() ? columnWidths[col] : 0;
            b.bounds = { x, y, columnWidth, b.bounds.h };
            y += b.bounds.h;
            if (b.breakAfter)
            {
                col += 1;
                x += columnWidth + separatorWidth;
                y = initialY;
            }
        }
        return std::accumulate (columnWidths.begin(), columnWidths.end(), 0) + separatorWidth * ((int) columnWidths.size() - 1);
    }

    bool canScroll() const { return childYOffset != 0 || needsToScroll; }
    bool isTopScrollZoneActive() const { return canScroll() && childYOffset > 0; }
    bool isBottomScrollZoneActive() const { return canScroll() && childYOffset < contentHeight - windowPos.h; }

    // ---- drawn (JUCE's MenuWindow's paint, its items', paintOverChildren) ----

    void repaint() { picture.repaint(); }

    void paint (draw::Canvas& c)
    {
        auto& look = lookNow();
        const R area { 0, 0, bounds.w, bounds.h };
        look.drawMenuBackground (c, (float) bounds.w, (float) bounds.h);
        const int border = look.menuBorder();
        if (! columnWidths.empty())
        {
            int currentX = 0;
            for (size_t i = 0; i + 1 < columnWidths.size(); ++i)
            {
                look.drawMenuColumnGap (c, toRect ({ currentX + columnWidths[i], border, look.menuColumnGap(), bounds.h - border * 2 }));
                currentX += columnWidths[i] + look.menuColumnGap();
            }
        }
        for (auto& b : items)
        {
            if (! b.bounds.intersects (area)) continue;
            c.save();
            c.clipTo (toRect (b.bounds));
            const auto& item = *b.item;
            if (item.isHeader())
                look.drawMenuHeader (c, toRect ({ b.bounds.x + border, b.bounds.y, b.bounds.w - border * 2, b.bounds.h }), item.text);
            else
            {
                const bool hasSub = item.sub != nullptr && (item.id == 0 || item.sub->getNumItems() > 0);
                look.drawMenuItem (c, toRect (b.bounds), item, b.lit, hasSub);
            }
            c.restore();
        }
        if (canScroll())
        {
            if (isTopScrollZoneActive()) look.drawMenuScrollArrow (c, toRect ({ 0, 0, bounds.w, scrollZone }), true);
            if (isBottomScrollZoneActive()) look.drawMenuScrollArrow (c, toRect ({ 0, bounds.h - scrollZone, bounds.w, scrollZone }), false);
        }
    }

    // ---- what it holds ----

    std::shared_ptr<const Menu> menu;
    Level* parent = nullptr;
    Options options;
    std::vector<Box> items;
    R windowPos, bounds;
    bool visible = false, inModal = false;
    bool needsToScroll = false, hideOnExit = false, disableMouseMoves = false;
    int numColumns = 0, contentHeight = 0, childYOffset = 0;
    int currentChild = -1;
    std::unique_ptr<Level> activeSubMenu;
    std::vector<int> columnWidths;
    uint32_t windowCreationTime = 0, lastFocusedTime = 0, timeEnteredCurrentChildComp = 0;
    bool exitingModalState = false, mouseWasOver = false, mouseUpCanTrigger = true;
    // Its MouseSourceState's.
    P lastMousePos;
    double scrollAcceleration = 0;
    uint32_t lastScrollTime = nowMs(), lastMoveTime = 0;
    bool isDown = false;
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
std::unique_ptr<DrawnMenu::Level>& openMenu() { static std::unique_ptr<DrawnMenu::Level> m; return m; }
std::vector<std::unique_ptr<DrawnMenu::Level>>& closingMenus() { static std::vector<std::unique_ptr<DrawnMenu::Level>> c; return c; }

std::vector<DrawnMenu::Level*> openLevels()
{
    std::vector<DrawnMenu::Level*> out;
    for (auto* l = openMenu().get(); l != nullptr && l->visible; l = l->activeSubMenu.get())
    {
        out.push_back (l);
        if (! l->isSubMenuVisible()) break;
    }
    return out;
}

void watchPointer (bool on);
} // namespace

// The menu's answer: its windows gone first, then the answer, a message later,
// as JUCE's modal callbacks are (its window deleted, then the menu's callback).
void DrawnMenu::Level::finished (Level* root, int result)
{
    auto& open = openMenu();
    if (open.get() != root) return;
    closingMenus().push_back (std::move (open));
    watchPointer (false);
    messages::post ([root, result]
    {
        auto& closing = closingMenus();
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
    openMenu() = std::move (level);
    watchPointer (true);
    shown->setVisible (true);
    shown->enterModal();
}

bool DrawnMenu::isOpen() { return openMenu() != nullptr || ! closingMenus().empty(); }

void DrawnMenu::dismissAll()
{
    if (auto& open = openMenu()) open->dismissMenu (nullptr);
}

void DrawnMenu::pointerEvent (const Window::Pointer& e)
{
    // Each window, the menu's first, then each submenu's, as JUCE's global
    // listeners are told in the order they were added; those gone meanwhile skipped.
    if (e.kind != Window::Pointer::Kind::wheel) Level::buttonsTold() = e.mods.isAnyButtonDown();
    // What it was opened for, first (it listened before the menu showed).
    if (auto& open = openMenu(); open != nullptr && open->options.heardToo)
        if (auto heard = open->options.heardToo) heard (e);
    std::vector<std::pair<Level*, std::shared_ptr<bool>>> now;
    for (auto* l = openMenu().get(); l != nullptr; l = l->activeSubMenu.get()) now.push_back ({ l, l->alive });
    if (e.kind == Window::Pointer::Kind::wheel)
    {
        // JUCE's wheel over the window on top is told it more than once: passed up
        // from the item under it, then as every window is, then as the item's
        // listener (an item's but a heading's), each moving it as far again.
        auto levels = openLevels();
        if (! levels.empty())
        {
            auto* top = levels.back();
            const auto at = top->local (toP (e.screen));
            if (top->reallyContains (at))
            {
                bool overAChild = false;
                const int under = top->itemAt (at, overAChild);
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
    if (! levels.empty()) levels.back()->inputAttemptWhenModal();
}

bool DrawnMenu::overAnyMenu (draw::Point screen)
{
    auto& open = openMenu();
    return open != nullptr && open->overAt (toP (screen));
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

draw::Rect DrawnMenu::frameOf (int i) { auto* l = levelAt (i); return l != nullptr ? toRect (l->bounds) : draw::Rect {}; }

std::vector<draw::Rect> DrawnMenu::itemsOf (int i)
{
    std::vector<draw::Rect> out;
    if (auto* l = levelAt (i))
        for (auto& b : l->items) out.push_back (toRect (b.bounds));
    return out;
}

int DrawnMenu::litOf (int i)
{
    if (auto* l = levelAt (i))
        for (size_t k = 0; k < l->items.size(); ++k)
            if (l->items[k].lit && ! l->items[k].item->isHeader() && ! l->items[k].item->isSeparator()) return (int) k;
    return -1;
}

int DrawnMenu::currentOf (int i) { auto* l = levelAt (i); return l != nullptr ? l->currentChild : -1; }
int DrawnMenu::scrolledOf (int i) { auto* l = levelAt (i); return l != nullptr ? l->childYOffset : 0; }
Window* DrawnMenu::windowOf (int i) { auto* l = levelAt (i); return l != nullptr ? &l->holder->window() : nullptr; }

} // namespace kf::ui
