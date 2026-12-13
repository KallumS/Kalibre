/*
    kf::ui::Window - see Window.h. JUCE's rules it follows are named where
    they're kept: MouseInputSourceImpl (what's under the mouse, a press kept
    by its view, a click's count, a drag), Component::getComponentAt and
    hitTest (clicks let through), grabKeyboardFocusInternal and
    FocusHelpers (focus on a click, Tab's order), ComponentPeer::handleKeyPress
    (a key to the focus, then its parents, then Tab).
*/

#include "Window.h"
#include "Messages.h"
#include "TextBox.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <tuple>

namespace kf::ui
{
namespace
{
// JUCE's Component bounds are whole points: a view's, as its carrier placed it (the smallest whole container).
draw::Rect whole (draw::Rect r)
{
    const float x = std::floor (r.x), y = std::floor (r.y);
    return { x, y, std::ceil (r.right()) - x, std::ceil (r.bottom()) - y };
}

draw::Rect intersect (draw::Rect a, draw::Rect b)
{
    const float x = std::max (a.x, b.x), y = std::max (a.y, b.y);
    const float r = std::min (a.right(), b.right()), bo = std::min (a.bottom(), b.bottom());
    if (r <= x || bo <= y) return {};
    return { x, y, r - x, bo - y };
}

bool containsWhole (draw::Rect size, draw::Point p)
{
    const auto x = (int) std::lround (p.x), y = (int) std::lround (p.y);
    return x >= 0 && y >= 0 && x < (int) size.w && y < (int) size.h;
}

constexpr double doubleClickSeconds = 0.4;   // JUCE's MouseEvent::getDoubleClickTimeout
constexpr float clickTolerance = 8.0f;       // JUCE's, for a mouse (25 for touch)
constexpr float dragDistance = 4.0f;         // JUCE's registerMouseDrag
constexpr double longPressSeconds = 0.3;     // JUCE's isLongPressOrDrag
} // namespace

// The box typed into over a view: JUCE's Label's editor's rules (see JuceView's).
struct Window::Typing
{
    View* over = nullptr;
    TextBox box;
    String original;
    std::function<void (const String&)> done;
    bool closing = false;
};

// Each view's carrier in this window.
struct Window::Carrier : Peer
{
    Carrier (Window& w, View& v) : window (w), view (v), was (whole (v.bounds())) {}
    Window& window;
    View& view;
    draw::Rect was;

    void placed() override
    {
        const auto now = whole (view.bounds());
        if (auto* p = view.parent()) { window.invalidate (*p, was); window.invalidate (*p, now); }
        was = now;
    }
    void shown() override
    {
        if (auto* p = view.parent()) window.invalidate (*p, whole (view.bounds()));
        // JUCE's setVisible (false) and setEnabled (false): the keys go to the parent, or nowhere.
        if (! view.isVisible()) keysAway();
        if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::shown);
    }
    void keysAway()
    {
        if (window.focus == nullptr || ! window.within (window.focus, view)) return;
        if (auto* p = view.parent()) window.grabFocus (*p, View::Focus::asked, true);
        if (window.focus != nullptr && window.within (window.focus, view)) window.takeFocus (nullptr, View::Focus::asked);
    }
    void redraw (draw::Rect r) override { window.invalidate (view, r); }
    void childAdded (View& child, int) override
    {
        window.attach (child);
        window.invalidate (view, whole (child.bounds()));
    }
    void childRemoved (View& child) override
    {
        window.forgetIn (child);
        window.detach (child);
        window.invalidate (view, whole (child.bounds()));
    }
    void giveKeys() override { window.grabFocus (view, View::Focus::asked, true); }
    bool holdsKeys() const override { return window.focus == &view; }
    void dropKeys() override
    {
        if (window.focus != nullptr && window.within (window.focus, view)) window.takeFocus (nullptr, View::Focus::asked);
    }
    bool mouseHeld() const override { return window.held == &view && window.buttons.isAnyButtonDown(); }
    void described() override { if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::described); }
    void flagsChanged() override
    {
        if (! view.isEnabled()) keysAway();
        window.invalidate (view, view.localBounds());
    }
    void framesWanted() override
    {
        if (view.eachFrame()) window.framed.insert (&view); else window.framed.erase (&view);
        window.framesChanged();
    }
    void cursorChanged() override { window.updateCursor(); }
    bool onScreen() const override { return window.system != nullptr && window.system->onScreen(); }

    void startTyping (const String& text, const TextEditStyle& style, std::function<void (const String&)> done) override;
    void endTyping (bool discard) override;
    bool typing() const override { return window.typing != nullptr && window.typing->over == &view && ! window.typing->closing; }

    void setPointerUnbounded (bool on) override { if (window.system != nullptr) window.system->setPointerUnbounded (on); }
    bool pointerUnbounded() const override { return window.system != nullptr && window.system->pointerUnbounded(); }
    void movePointerTo (draw::Point p) override { if (window.system != nullptr) window.system->movePointerTo (toWindow (view, p)); }

    void showMenu (const Menu& menu, const MenuShape& shape, std::function<void (int)> answer) override
    {
        if (window.system == nullptr) { if (answer) answer (0); return; }
        // Never answered after the view (or the window) is gone.
        auto gone = window.alive;
        auto* w = &window;
        const View* v = &view;
        const auto beside = shape.atPointer ? draw::Rect { window.last.x, window.last.y, 0, 0 } : window.areaOf (view);
        window.system->showMenu (menu, beside, shape, [gone, w, v, answer = std::move (answer)] (int id)
        {
            if (! *gone || w->carriers.count (v) == 0) return;
            if (answer) answer (id);
        });
    }
    void dismissMenus() override { if (window.system != nullptr) window.system->dismissMenus(); }
    void valueSaid() override { if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::value); }
    void rowsChosenSaid() override { if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::rowsChosen); }
    void structureSaid() override { if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::structure); }
    void textSaid() override { if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::text); }
    void textChosenSaid() override { if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::textChosen); }
    void typingChanged() override { if (window.system != nullptr && window.focus == &view) window.system->typingChanged(); }
    void endComposing() override { if (window.system != nullptr && window.focus == &view) window.system->endComposing(); }
};

// ---- the tree ----

// The overlay holds what's shown over the content (the box typed into): only
// its children take the mouse.
namespace
{
struct Overlay : View
{
    Overlay() { setInterceptsMouseClicks (false, true); }
};
} // namespace

struct Window::TipTimer : kf::Timer
{
    explicit TipTimer (Window& w) : window (w) {}
    void timerCallback() override
    {
        using namespace std::chrono;
        window.tipCheck ((uint32_t) duration_cast<milliseconds> (steady_clock::now().time_since_epoch()).count());
    }
    Window& window;
};

Window::Window (View& content) : root (content)
{
    overlay = std::make_unique<Overlay>();
    attach (root);
    attach (*overlay);
}

Window::~Window()
{
    tipTimer.reset();
    *alive = false;
    if (typing != nullptr)
    {
        overlay->remove (typing->box);
        typing.reset();
    }
    detach (*overlay);
    detach (root);
}

void Window::setSize (float w, float h)
{
    root.setBounds ({ 0, 0, w, h });
    overlay->setBounds ({ 0, 0, w, h });
}

void Window::attach (View& v)
{
    auto carrier = std::make_unique<Carrier> (*this, v);
    v.setPeer (carrier.get());
    carriers[&v] = std::move (carrier);
    if (v.eachFrame()) framed.insert (&v);
    for (auto* k : v.children()) attach (*k);
    framesChanged();
}

void Window::detach (View& v)
{
    for (auto* k : v.children()) detach (*k);
    framed.erase (&v);
    if (v.peer() == carrierOf (v)) v.setPeer (nullptr);
    carriers.erase (&v);
    framesChanged();
}

Window::Carrier* Window::carrierOf (const View& v) const
{
    const auto it = carriers.find (&v);
    return it == carriers.end() ? nullptr : it->second.get();
}

bool Window::within (const View* v, const View& top) const
{
    for (auto* p = v; p != nullptr; p = p->parent())
        if (p == &top) return true;
    return false;
}

bool Window::showing (const View& v) const
{
    const View* p = &v;
    for (; p->parent() != nullptr; p = p->parent())
        if (! p->isVisible()) return false;
    return p->isVisible() && (p == &root || p == overlay.get());
}

void Window::setSystem (WindowSystem* s)
{
    if (system != nullptr && tip.showing.isNotEmpty()) system->hideTip();
    tip.showing = {};
    system = s;
    setTipDelay (tip.delay);
}

void Window::setTipDelay (int ms)
{
    tip.delay = ms;
    if (system == nullptr || ms <= 0) { tipTimer.reset(); return; }
    if (tipTimer == nullptr) tipTimer = std::make_unique<TipTimer> (*this);
    if (! tipTimer->isTimerRunning()) tipTimer->startTimer (123);
}

// JUCE's TooltipWindow::timerCallback, for the one pointer in this window.
void Window::tipCheck (uint32_t now)
{
    if (system == nullptr) return;
    auto* view = pointerKnown ? under : nullptr;
    // JUCE's getTipFor: none while a button's held, or while a box is typed into elsewhere (its modal).
    String newTip;
    if (view != nullptr && ! buttons.isAnyButtonDown() && (typing == nullptr || within (view, typing->box)))
        newTip = view->getTooltip();
    const bool movedQuickly = std::hypot (last.x - tip.lastPos.x, last.y - tip.lastPos.y) > 12.0f;
    tip.lastPos = last;
    const bool changed = newTip != tip.lastUnder || view != tip.lastView;
    tip.lastView = view;
    tip.lastUnder = newTip;
    if (changed || tip.dismissed || movedQuickly) tip.changed = now;
    auto show = [&]
    {
        if (tip.lastDown.x == tip.lastPos.x && tip.lastDown.y == tip.lastPos.y) return;   // not where it was pressed
        tip.showing = newTip;
        tip.dismissed = false;
        system->showTip (newTip, last);
    };
    if (tip.showing.isNotEmpty() || now < tip.hidden + 500)
    {
        if (view == nullptr || tip.dismissed || newTip.isEmpty()) hideTip (now);
        else if (changed) show();
    }
    else if (newTip.isNotEmpty() && newTip != tip.showing && now > tip.changed + (uint32_t) tip.delay)
        show();
}

void Window::hideTip (uint32_t now)
{
    if (tip.showing.isEmpty()) return;
    tip.showing = {};
    tip.dismissed = false;
    tip.hidden = now;
    if (system != nullptr) system->hideTip();
}

void Window::forgetIn (View& top)
{
    if (tip.lastView != nullptr && within (tip.lastView, top)) tip.lastView = nullptr;
    if (focus != nullptr && within (focus, top))
    {
        auto* was = focus;
        focus = nullptr;
        was->focusLost();
        if (system != nullptr) system->typingChanged();
    }
    if (under != nullptr && within (under, top)) under = nullptr;
    if (held != nullptr && within (held, top)) held = nullptr;
    if (wheelTarget != nullptr && within (wheelTarget, top)) wheelTarget = nullptr;
}

draw::Point Window::toWindow (const View& v, draw::Point p)
{
    for (auto* at = &v; at != nullptr; at = at->parent())
    {
        const auto b = whole (at->bounds());
        if (at->parent() != nullptr) { p.x += b.x; p.y += b.y; }
    }
    return p;
}

draw::Point Window::fromWindow (const View& v, draw::Point p)
{
    const auto o = toWindow (v, {});
    return { p.x - o.x, p.y - o.y };
}

draw::Rect Window::areaOf (const View& v) const
{
    const auto o = toWindow (v, {});
    const auto b = whole (v.bounds());
    return { o.x, o.y, b.w, b.h };
}

void Window::invalidate (const View& v, draw::Rect local)
{
    if (system == nullptr || ! showing (v)) return;
    // Clipped by the view and each that holds it, as JUCE's repaint.
    auto r = intersect (local, { 0, 0, whole (v.bounds()).w, whole (v.bounds()).h });
    for (auto* at = &v; at->parent() != nullptr && ! r.empty(); at = at->parent())
    {
        const auto b = whole (at->bounds());
        r.x += b.x;
        r.y += b.y;
        const auto pb = whole (at->parent()->bounds());
        r = intersect (r, { 0, 0, pb.w, pb.h });
    }
    if (! r.empty()) system->redraw (r);
}

// ---- drawing ----

void Window::paint (draw::Canvas& c, draw::Rect area)
{
    if (root.isVisible()) paintView (root, c, area);
    auto& over = *overlay;
    if (! over.children().empty()) paintView (over, c, area);
}

void Window::paintView (View& v, draw::Canvas& c, draw::Rect area)
{
    const auto size = whole (v.bounds());
    const auto inside = intersect (area, { 0, 0, size.w, size.h });
    if (inside.empty()) return;
    c.save();
    c.clipTo ({ 0, 0, size.w, size.h });
    v.paint (c);
    for (auto* k : v.children())
    {
        if (! k->isVisible()) continue;
        const auto kb = whole (k->bounds());
        if (intersect (kb, inside).empty()) continue;
        c.save();
        c.clipTo (kb);
        draw::Moved moved (c, -kb.x, -kb.y);
        paintView (*k, moved, { inside.x - kb.x, inside.y - kb.y, inside.w, inside.h });
        c.restore();
    }
    v.paintOver (c);
    c.restore();
}

// ---- the mouse ----

// JUCE's Component::hitTest, after the view's own test: one that lets clicks
// through takes them only where a child of it would.
bool Window::hits (View& v, draw::Point local) const
{
    if (! containsWhole (whole (v.bounds()), local)) return false;
    const draw::Point p { (float) std::lround (local.x), (float) std::lround (local.y) };
    if (! v.hitTest (p)) return false;
    if (v.takesMouse()) return true;
    if (v.childrenTakeMouse())
        for (auto it = v.children().rbegin(); it != v.children().rend(); ++it)
        {
            auto& k = **it;
            const auto kb = whole (k.bounds());
            if (k.isVisible() && hits (k, { p.x - kb.x, p.y - kb.y })) return true;
        }
    return false;
}

// JUCE's getComponentAt: the front-most child that's hit, else the view itself.
View* Window::viewAtIn (View& v, draw::Point local) const
{
    if (! v.isVisible() || ! hits (v, local)) return nullptr;
    for (auto it = v.children().rbegin(); it != v.children().rend(); ++it)
    {
        const auto kb = whole ((*it)->bounds());
        if (auto* found = viewAtIn (**it, { local.x - kb.x, local.y - kb.y })) return found;
    }
    return &v;
}

View* Window::viewAt (draw::Point p) const
{
    auto& over = *overlay;
    if (! over.children().empty())
        if (auto* v = viewAtIn (over, p)) return v;
    return viewAtIn (root, p);
}

Mouse Window::eventFor (View& v, draw::Point at, Modifiers mods, double time, int clicks, bool moved) const
{
    Mouse m;
    m.position = fromWindow (v, at);
    const auto o = system != nullptr ? system->screenOrigin() : draw::Point {};
    m.screenPosition = { at.x + o.x, at.y + o.y };
    m.downPosition = presses[0].time >= 0 ? fromWindow (v, presses[0].at) : m.position;
    m.mods = mods;
    m.clicks = clicks;
    m.time = time;
    m.downTime = presses[0].time >= 0 ? presses[0].time : time;
    m.movedSinceDown = moved;
    return m;
}

// JUCE's setComponentUnderMouse: the one left told, then the one come to.
void Window::setUnder (View* now, draw::Point at, double time)
{
    if (now == under) return;
    if (auto* was = under)
    {
        under = now;
        was->mouseExit (eventFor (*was, at, buttons, time, 0, false));
    }
    under = now;
    if (under != nullptr && carrierOf (*under) != nullptr)
        under->mouseEnter (eventFor (*under, at, buttons, time, 0, false));
    updateCursor();
}

void Window::updateCursor()
{
    if (system == nullptr) return;
    auto* v = held != nullptr ? held : under;
    system->cursorChanged (v != nullptr ? v->getMouseCursor() : Cursor {});
}

// While the box typed into shows, a press elsewhere closes it, words kept,
// and is then let through (JUCE's inputAttemptWhenModal, as Label's editor).
bool Window::modalAttempt (draw::Point p)
{
    if (typing == nullptr || typing->closing) return false;
    auto* v = viewAt (p);
    if (v != nullptr && within (v, typing->box)) return false;
    if (auto* c = carrierOf (*typing->over)) c->endTyping (false);
    return true;
}

// JUCE's setPointerState, the buttons up: what's under the pointer found again,
// and a move told only if it moved (or when forced: JUCE's fake move).
void Window::pointerTo (draw::Point p, Modifiers mods, double time, bool force)
{
    lastTime = time;
    auto* now = viewAt (p);
    if (typing != nullptr && now != nullptr && ! within (now, typing->box)) now = nullptr;   // JUCE: blocked by what's modal
    setUnder (now, p, time);
    if (pointerKnown && p == last && ! force) return;
    pointerKnown = true;
    last = p;
    ++events;
    if (under != nullptr) under->mouseMove (eventFor (*under, p, mods.withoutButtons(), time, 0, false));
}

void Window::mouseMove (draw::Point p, Modifiers mods, double time)
{
    buttons = mods.withOnlyButtons();
    pointerTo (p, mods, time, false);
}

// JUCE's triggerFakeMove: after a wheel or a pinch, the view under the pointer is
// told of it again a moment later (unless the pointer did something since).
void Window::fakeMoveSoon()
{
    const auto now = ++events;
    auto gone = alive;
    messages::post ([this, gone, now]
    {
        if (! *gone || events != now || buttons.isAnyButtonDown()) return;
        pointerTo (last, {}, lastTime, true);
    });
}

void Window::mouseDown (draw::Point p, Modifiers mods, double time)
{
    modalAttempt (p);
    pointerTo (p, mods, time, false);   // moved there first, as JUCE's setButtons
    ++events;
    buttons = mods.withOnlyButtons();
    // JUCE's registerMouseDown.
    for (int i = 3; i > 0; --i) presses[i] = presses[i - 1];
    presses[0] = { p, time, mods.withOnlyButtons().flags };
    tip.lastDown = p;
    if (tip.showing.isNotEmpty()) tip.dismissed = true;
    movedFar = false;
    wheelTarget = nullptr;
    held = under;
    if (held == nullptr) return;
    auto* target = held;
    // JUCE's grabKeyboardFocusInternal, by a click.
    if (target->getMouseClickGrabsKeyboardFocus()) grabFocus (*target, View::Focus::mouse, true);
    if (carrierOf (*target) == nullptr) return;   // gone, giving it the keys
    int clicks = 1;
    for (int i = 1; i < 4; ++i)
    {
        const auto& a = presses[0];
        const auto& b = presses[i];
        if (b.time >= 0 && a.time - b.time < doubleClickSeconds * std::min (i, 2)
            && std::abs (a.at.x - b.at.x) < clickTolerance && std::abs (a.at.y - b.at.y) < clickTolerance
            && a.buttons == b.buttons)
            ++clicks;
        else
            break;
    }
    clickCount = clicks;
    target->mouseDown (eventFor (*target, p, mods, time, clicks, false));
    updateCursor();
}

void Window::mouseDrag (draw::Point p, Modifiers mods, double time)
{
    if (held == nullptr || ! buttons.isAnyButtonDown()) { mouseMove (p, mods, time); return; }
    if (p == last) return;   // JUCE tells a drag only when it moved
    last = p;
    lastTime = time;
    ++events;
    const float dx = p.x - presses[0].at.x, dy = p.y - presses[0].at.y;
    movedFar = movedFar || std::sqrt (dx * dx + dy * dy) >= dragDistance;
    const bool moved = movedFar || time > presses[0].time + longPressSeconds;
    held->mouseDrag (eventFor (*held, p, mods, time, moved ? 1 : clickCount, moved));
}

void Window::mouseUp (draw::Point p, Modifiers mods, double time)
{
    if (held == nullptr) pointerTo (p, mods, time, false);
    last = p;
    lastTime = time;
    ++events;
    const auto oldMods = Modifiers (mods.withoutButtons().flags | buttons.flags);
    buttons = {};
    if (auto* target = held)
    {
        const bool moved = movedFar || time > presses[0].time + longPressSeconds;
        const int clicks = moved ? 1 : clickCount;
        held = nullptr;
        target->mouseUp (eventFor (*target, p, oldMods, time, clicks, moved));
        // JUCE's double-click: told after the second let go, to the view it began on.
        if (clicks >= 2 && carrierOf (*target) != nullptr)
            target->mouseDoubleClick (eventFor (*target, p, oldMods, time, clicks, moved));
    }
    // What's under the pointer now, as JUCE looks again once the buttons are up.
    pointerTo (p, mods.withoutButtons(), time, false);
    updateCursor();
}

void Window::mouseLeft (double time)
{
    if (held != nullptr) return;   // a press keeps its view until let go
    setUnder (nullptr, last, time);
}

void Window::wheel (draw::Point p, const Wheel& w, Modifiers mods, double time)
{
    // JUCE's handleWheel: the pointer moved there first; an inertial spin keeps
    // going to the view the fingers left.
    if (wheelTarget == nullptr || ! w.inertial)
    {
        if (! buttons.isAnyButtonDown()) pointerTo (p, mods, time, false);
        wheelTarget = viewAt (p);
    }
    fakeMoveSoon();
    if (tip.showing.isNotEmpty()) tip.dismissed = true;
    if (typing != nullptr && wheelTarget != nullptr && ! within (wheelTarget, typing->box)) return;
    // A wheel a view doesn't use goes on to its parent (View::passWheelOn).
    for (auto* v = wheelTarget; v != nullptr; v = v->parent())
    {
        v->wheelPassedOn (true);
        v->mouseWheel (eventFor (*v, p, mods, time, 0, false), w);
        if (carrierOf (*v) == nullptr || ! v->wheelPassedOn (true)) break;
    }
}

void Window::magnify (draw::Point p, float scale, Modifiers mods, double time)
{
    if (! buttons.isAnyButtonDown()) pointerTo (p, mods, time, false);
    fakeMoveSoon();
    if (auto* v = viewAt (p)) v->mouseMagnify (eventFor (*v, p, mods, time, 0, false), scale);
}

// ---- the keys ----

bool Window::focusable (const View& v) const
{
    return v.getWantsKeyboardFocus() && v.isEnabled() && showing (v);
}

// JUCE's FocusHelpers::findAllComponents: visible, enabled children in order
// of their place (top, then left), each followed by its own.
std::vector<View*> Window::focusOrder (View& in) const
{
    std::vector<View*> all;
    std::function<void (View&)> gather = [&] (View& parent)
    {
        std::vector<View*> here;
        for (auto* c : parent.children())
            if (c->isVisible() && c->isEnabled()) here.push_back (c);
        std::stable_sort (here.begin(), here.end(), [] (const View* a, const View* b)
        {
            const auto ab = whole (a->bounds()), bb = whole (b->bounds());
            return std::make_tuple (ab.y, ab.x) < std::make_tuple (bb.y, bb.x);
        });
        for (auto* c : here) { all.push_back (c); gather (*c); }
    };
    gather (in);
    return all;
}

void Window::takeFocus (View* v, View::Focus cause)
{
    if (v == focus) return;
    auto* was = focus;
    focus = v;
    if (was != nullptr) was->focusLost();
    if (focus != nullptr && focus == v)
    {
        focus->setFocusCause (cause);
        focus->focusGained();
        if (system != nullptr) system->heard (*focus, WindowSystem::Heard::focus);
    }
    if (system != nullptr) system->typingChanged();
}

// JUCE's grabKeyboardFocusInternal.
void Window::grabFocus (View& v, View::Focus cause, bool canTryParent)
{
    if (cause == View::Focus::mouse && ! v.getMouseClickGrabsKeyboardFocus()) return;
    if (! showing (v)) return;
    if (v.getWantsKeyboardFocus() && (v.isEnabled() || v.parent() == nullptr))
    {
        takeFocus (&v, cause);
        return;
    }
    if (focus != nullptr && focus != &v && within (focus, v) && showing (*focus)) return;
    for (auto* c : focusOrder (v))
        if (focusable (*c)) { grabFocus (*c, cause, false); return; }
    if (canTryParent && v.parent() != nullptr) grabFocus (*v.parent(), cause, true);
}

bool Window::moveFocus (bool forward)
{
    if (focus == nullptr) return false;
    auto all = focusOrder (root);
    std::vector<View*> able;
    for (auto* c : all) if (focusable (*c) || c == focus) able.push_back (c);
    auto it = std::find (able.begin(), able.end(), focus);
    View* next = nullptr;
    if (it != able.end())
    {
        if (forward && std::next (it) != able.end()) next = *std::next (it);
        if (! forward && it != able.begin()) next = *std::prev (it);
    }
    // Past the end, round to the start (JUCE's moveKeyboardFocusToSibling).
    if (next == nullptr)
        for (auto* c : forward ? able : std::vector<View*> (able.rbegin(), able.rend()))
            if (focusable (*c)) { next = c; break; }
    if (next == nullptr || next == focus) return next != nullptr;
    grabFocus (*next, View::Focus::tab, true);
    return true;
}

bool Window::key (const Key& k)
{
    for (auto* v = focus; v != nullptr; v = v->parent())
    {
        if (v->keyPressed (k)) return true;
        if (carrierOf (*v) == nullptr) return true;   // gone with the key
    }
    if (k.code() == Key::tab && ! k.modifiers().isCommandDown() && ! k.modifiers().isAltDown() && ! k.modifiers().isCtrlDown())
        if (focus != nullptr) { moveFocus (! k.modifiers().isShiftDown()); return true; }
    return keysLeft ? keysLeft (k) : false;
}

void Window::activeChanged (bool now)
{
    if (now == active) return;
    active = now;
    if (focus != nullptr) focus->repaint();
}

TextInput* Window::typingTarget() const
{
    auto* t = dynamic_cast<TextInput*> (focus);
    return t != nullptr && t->takesTyping() ? t : nullptr;
}

// ---- frames ----

void Window::eachFrame()
{
    const std::vector<View*> now (framed.begin(), framed.end());
    for (auto* v : now)
        if (framed.count (v) != 0 && v->eachFrame() && showing (*v)) v->eachFrame()();
}

void Window::framesChanged()
{
    if (system != nullptr) system->framesWanted (! framed.empty());
}

// ---- the box typed into ----

TextBox* Window::typingBox() const { return typing != nullptr && ! typing->closing ? &typing->box : nullptr; }

void Window::Carrier::startTyping (const String& text, const TextEditStyle& style, std::function<void (const String&)> done)
{
    if (window.typing != nullptr && ! window.typing->closing) return;
    auto& over = *window.overlay;
    if (window.typing != nullptr) over.remove (window.typing->box);
    window.typing = std::make_unique<Typing>();
    auto& t = *window.typing;
    t.over = &view;
    t.original = text;
    t.done = std::move (done);
    t.box.setFont (style.font);
    TextBox::Colours c;
    c.text = style.text;
    c.background = style.background;
    c.outline = style.outline;
    c.highlight = style.highlight;
    t.box.setColours (c);
    t.box.setKeyboardType (style.numbers);
    t.box.setText (text, false);
    t.box.setBounds (window.areaOf (view));
    over.add (t.box);
    auto gone = window.alive;
    auto* w = &window;
    const View* v = &view;
    const auto finish = [gone, w, v] (bool discard)
    {
        if (! *gone) return;
        if (auto* c = w->carrierOf (*v)) c->endTyping (discard);
    };
    t.box.onReturnKey = [finish] { finish (false); };
    t.box.onEscapeKey = [finish] { finish (true); };
    t.box.onFocusLost = [finish] { finish (false); };
    window.grabFocus (t.box, View::Focus::asked, false);
    t.box.setHighlightedRegion ({ 0, t.box.getTotalNumChars() });
    view.repaint();
}

void Window::Carrier::endTyping (bool discard)
{
    auto& w = window;
    if (w.typing == nullptr || w.typing->closing || w.typing->over != &view) return;
    auto& t = *w.typing;
    t.closing = true;
    const auto words = t.box.getText();
    const bool changed = ! discard && words != t.original;
    auto done = std::move (t.done);
    w.overlay->remove (t.box);
    // Gone a moment later: this may be its own key or focus being told.
    std::shared_ptr<Typing> gone (std::move (w.typing));
    messages::post ([gone] { (void) gone; });
    view.repaint();
    if (changed && done) done (words);
}

} // namespace kf::ui
