/*
    kf::ui::Window - see Window.h. In order: each view's carrier, the tree,
    what takes all the input, the tips, drawing, the mouse (what's under it,
    a press kept by its view, a click's count, a drag), the keys (focus on a
    click, Tab's order, a key to the focus then its parents then Tab), the
    box typed into, and drag and drop.
*/

#include "Window.h"
#include "GpuView.h"

#include <atomic>
#include "Screens.h"
#include "Maths.h"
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
// A view's place in whole points, as its carrier keeps it: the smallest whole rectangle round it.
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

// Its place in its parent through its transform, in whole points (a transformed
// rectangle's smallest whole one round it).
draw::Rect inParent (const View& v)
{
    const auto b = whole (v.bounds());
    return v.isTransformed() ? whole (v.getTransform().apply (b)) : b;
}

// A point in a parent's place, in its child's: its transform undone, then moved by its place.
draw::Point intoChild (const View& k, draw::Point p)
{
    const auto b = whole (k.bounds());
    if (k.isTransformed()) p = k.getTransform().undo (p);
    return { p.x - b.x, p.y - b.y };
}

bool containsWhole (draw::Rect size, draw::Point p)
{
    // A half to the even whole point (-0.5 is 0), not away from 0.
    const auto x = kf::roundToInt (p.x), y = kf::roundToInt (p.y);
    return x >= 0 && y >= 0 && x < (int) size.w && y < (int) size.h;
}

constexpr double doubleClickSeconds = 0.4;   // a second click within this is a double click
constexpr float clickTolerance = 8.0f;       // and this near the first
constexpr float dragDistance = 4.0f;         // a press moved this far is a drag
constexpr double longPressSeconds = 0.3;     // as is one held this long
} // namespace

// The box typed into over a view (View::startTyping): Return or a click elsewhere keeps its words, Escape drops them.
struct Window::Typing
{
    View* over = nullptr;
    TextBox box;
    String original;
    std::function<void (const String&)> done;
    bool closing = false;
};

// Each view's carrier in this window.
namespace
{
draw::Rect unite (draw::Rect a, draw::Rect b)
{
    const float x = std::min (a.x, b.x), y = std::min (a.y, b.y);
    return { x, y, std::max (a.x + a.w, b.x + b.w) - x, std::max (a.y + a.h, b.y + b.h) - y };
}
} // namespace

struct Window::Carrier : Peer
{
    Carrier (Window& w, View& v) : window (w), view (v), was (inParent (v)) {}
    Window& window;
    View& view;
    draw::Rect was;

    void placed() override
    {
        const auto now = inParent (view);
        if (auto* p = view.parent()) { window.invalidate (*p, was); window.invalidate (*p, now); }
        was = now;
        window.placeHosted();
    }
    void shown() override
    {
        if (auto* p = view.parent()) window.invalidate (*p, inParent (view));
        // Hidden (or greyed, below), it gives up the keys: to its parent, or to none.
        if (! view.isVisible()) keysAway();
        if (window.system != nullptr) window.system->heard (view, WindowSystem::Heard::shown);
        window.placeHosted();
    }
    void keysAway()
    {
        if (window.focus == nullptr || ! window.within (window.focus, view)) return;
        if (auto* p = view.parent()) window.giveKeysTo (*p, View::Focus::asked, true);
        if (window.focus != nullptr && window.within (window.focus, view)) window.setFocus (nullptr, View::Focus::asked);
    }
    void redraw (draw::Rect r) override { window.invalidate (view, r); }
    void childAdded (View& child, int) override
    {
        window.attach (child);
        window.invalidate (view, inParent (child));
    }
    void childRemoved (View& child) override
    {
        window.forgetWithin (child);
        window.detach (child);
        window.invalidate (view, inParent (child));
    }
    void giveKeys() override { window.giveKeysTo (view, View::Focus::asked, true); }
    bool holdsKeys() const override { return window.focus == &view; }
    void dropKeys() override
    {
        if (window.focus != nullptr && window.within (window.focus, view)) window.setFocus (nullptr, View::Focus::asked);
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
        if (view.wantsFrames()) window.framed.insert (&view); else window.framed.erase (&view);
        window.framesChanged();
    }
    void cursorChanged() override { window.updateCursor(); }
    bool onScreen() const override { return window.system != nullptr && window.system->onScreen(); }
    float pixelScale() const override { return window.system != nullptr ? window.system->pixelScale() : 1.0f; }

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
        auto stillHere = window.alive;
        auto* w = &window;
        const View* v = &view;
        const auto beside = shape.atPointer ? draw::Rect { window.last.x, window.last.y, 0, 0 } : window.areaOf (view);
        window.system->showMenu (menu, beside, shape, [stillHere, w, v, answer = std::move (answer)] (int id)
        {
            if (! *stillHere || w->carriers.count (v) == 0) return;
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

    void startDragOf (const String& description, std::shared_ptr<const draw::List> picture, draw::Point size, draw::Point offset) override
    {
        window.startDrag (description, view, std::move (picture), { 0, 0, size.x, size.y }, offset, 1.0f);
    }

    // A list's rows dragged: their picture see-through (60%), held where the pointer
    // grabbed them.
    void startDrag (const String& description, const std::vector<const View*>& pictured, draw::Point grabbedAt) override
    {
        auto picture = std::make_shared<draw::List>();
        draw::Rect area;
        bool first = true;
        for (auto* v : pictured)
        {
            if (window.carriers.count (v) == 0) continue;
            const auto at = toWindow (*v, {}), mine = toWindow (view, {});
            const auto b = whole (v->bounds());
            const draw::Rect r { at.x - mine.x, at.y - mine.y, b.w, b.h };
            area = first ? r : unite (area, r);
            first = false;
            picture->save();
            picture->clipTo (r);
            draw::Moved moved (*picture, -r.x, -r.y);
            window.paintView (const_cast<View&> (*v), moved, { 0, 0, b.w, b.h });
            picture->restore();
        }
        area = intersect (area, { 0, 0, view.bounds().w, view.bounds().h });
        window.startDrag (description, view, picture, area, { area.x - grabbedAt.x, area.y - grabbedAt.y }, 0.6f);
    }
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

// What's dragged: its picture over everything, never taking the mouse.
struct Window::DragPicture : View
{
    DragPicture (std::shared_ptr<const draw::List> p, draw::Rect a, float o) : picture (std::move (p)), area (a), opacity (o)
    {
        setInterceptsMouseClicks (false, false);
    }
    void paint (draw::Canvas& c) override
    {
        draw::Moved moved (c, area.x, area.y);
        picture->playTo (moved, opacity);
    }
    std::shared_ptr<const draw::List> picture;
    draw::Rect area;
    float opacity;
};

struct Window::Drag
{
    String description;
    View* source = nullptr;
    View* over = nullptr;   // the target it's over, told it entered
    draw::Point offset;     // the picture's top left from the pointer
    std::unique_ptr<DragPicture> picture;
};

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

namespace
{
std::vector<Window*>& allWindows() { static std::vector<Window*> all; return all; }   // the message thread's
Window::Gate& gate() { static Window::Gate g; return g; }
std::function<void()>& inputWatch() { static std::function<void()> w; return w; }
std::function<void (const Window::Pointer&)>& pointerWatch() { static std::function<void (const Window::Pointer&)> w; return w; }
bool heldBack() { return gate().held && gate().held(); }
void watched() { if (inputWatch()) inputWatch()(); }
struct Taking { Window* window = nullptr; Window::Modal modal; };
std::vector<Taking>& modals() { static std::vector<Taking> m; return m; }   // the message thread's; the last on top
const Taking* top() { return modals().empty() ? nullptr : &modals().back(); }
} // namespace

void Window::setGate (Gate g) { gate() = std::move (g); }
void Window::addModal (Window& w, Modal m)
{
    removeModal (w);
    modals().push_back ({ &w, std::move (m) });
}

void Window::removeModal (Window& w)
{
    auto& all = modals();
    all.erase (std::remove_if (all.begin(), all.end(), [&w] (const Taking& t) { return t.window == &w; }), all.end());
}

Window* Window::modal() { return top() != nullptr ? top()->window : nullptr; }

void Window::setPopup (Window* w, std::function<void()> close)
{
    if (w != nullptr) addModal (*w, { std::move (close), true });
    else if (auto* t = modal()) removeModal (*t);
}

Window* Window::popup() { return modal(); }

bool Window::blocked() const
{
    return heldBack() || (top() != nullptr && top()->window != this);
}

void Window::attempted()
{
    if (heldBack()) { if (gate().attempted) gate().attempted(); return; }
    // The one on top is told: a question comes to the front, the toolbox closes. A copy:
    // telling it may remove it.
    if (top() != nullptr) if (auto told = top()->modal.attempted) told();
}
void Window::setInputWatch (std::function<void()> w) { inputWatch() = std::move (w); }
namespace { std::atomic<uint32_t> pressesInAll { 0 }; }
uint32_t Window::pressesSoFar() { return pressesInAll.load (std::memory_order_relaxed); }
void Window::notePressElsewhere() { pressesInAll.fetch_add (1, std::memory_order_relaxed); }
void Window::setPointerWatch (std::function<void (const Pointer&)> w) { pointerWatch() = std::move (w); }

// What watches every window's pointer told, on the screen; false if this window went
// meanwhile.
bool Window::toldPointer (Pointer::Kind kind, draw::Point p, Modifiers mods, const Wheel* w)
{
    if (! pointerWatch()) return true;
    const auto o = system != nullptr ? system->screenOrigin() : draw::Point {};
    Pointer told;
    told.kind = kind;
    told.screen = { o.x + p.x, o.y + p.y };
    told.mods = mods;
    if (w != nullptr) told.wheel = *w;
    auto stillHere = alive;
    const auto watch = pointerWatch();   // a copy: what it does may set another
    watch (told);
    return *stillHere;
}

Window* Window::activeWindow()
{
    // Told so by its system: a window starts able to take keys, but one the system never
    // gave them (Linux with no window manager, the pointer never over it) isn't in front.
    // Shown, too: one hidden never is, its word that it lost the keys come or not.
    for (auto* w : allWindows())
        if (w->isActive() && w->toldActive && w->getSystem() != nullptr && w->getSystem()->onScreen()) return w;
    return nullptr;
}

Window* Window::holding (const View& v)
{
    const View* top = &v;
    while (top->parent() != nullptr) top = top->parent();
    for (auto* w : allWindows())
        if (top == &w->root || top == w->overlay.get()) return w->carriers.count (&v) != 0 ? w : nullptr;
    return nullptr;
}

draw::Rect Window::screenAreaOf (const View& v) const
{
    const auto o = system != nullptr ? system->screenOrigin() : draw::Point {};
    const auto a = areaOf (v);
    return { o.x + a.x, o.y + a.y, a.w, a.h };
}

Window::Window (View& content) : root (content)
{
    overlay = std::make_unique<Overlay>();
    attach (root);
    attach (*overlay);
    allWindows().push_back (this);
    root.hierarchyChanged();   // in a window now
}

Window::~Window()
{
    allWindows().erase (std::remove (allWindows().begin(), allWindows().end(), this), allWindows().end());
    removeModal (*this);   // gone: it takes nothing
    tipTimer.reset();
    if (drag != nullptr) { overlay->remove (*drag->picture); drag.reset(); }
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
    if (v.wantsFrames()) framed.insert (&v);
    if (auto* h = dynamic_cast<Hosted*> (&v)) hosted[h] = {};
    for (auto* k : v.children()) attach (*k);
    framesChanged();
    placeHosted();
}

void Window::detach (View& v)
{
    for (auto* k : v.children()) detach (*k);
    if (auto* h = dynamic_cast<Hosted*> (&v))
        if (const auto it = hosted.find (h); it != hosted.end())
        {
            const bool held = it->second.parent != nullptr;
            hosted.erase (it);
            if (held) h->hostIn (nullptr, {}, false);
        }
    if (system != nullptr) system->viewGone (v);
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
    framesAsked = false;
    setTipDelay (tip.delay);
    placeHosted();
}

// Each Hosted view told where it is now, if that's changed: its native child
// goes in the system's native parent, over where the view is in the window.
// Telling one can place views again before it returns (uikf::Foreign: putting it in
// the window tells what holds it, which lays it out): that's told after this round, once its own telling is done, or the older place it was being told
// would be the last it took (UAT 16 December: every plug-in blank in the rack).
void Window::placeHosted()
{
    if (hosted.empty()) return;
    if (placingHosted) { placeHostedAgain = true; return; }
    placingHosted = true;
    for (int round = 0; round < 8; ++round)
    {
        placeHostedAgain = false;
        void* parent = system != nullptr ? system->nativeParent() : nullptr;
        std::vector<Hosted*> each;
        each.reserve (hosted.size());
        for (auto& [h, told] : hosted) each.push_back (h);
        for (auto* h : each)
        {
            const auto it = hosted.find (h);
            if (it == hosted.end()) continue;   // taken out of the window meanwhile
            HostedPlace now;
            if (parent != nullptr && carrierOf (*h) != nullptr)
            {
                const auto s = shownOf (*h);
                now = { parent, s.area, s.part, s.scale, showing (*h) };
            }
            auto& told = it->second;
            if (now.parent == told.parent && now.at == told.at && now.part == told.part && now.scale == told.scale && now.showing == told.showing) continue;
            const bool cut = now.part != told.part || now.scale != told.scale;
            told = now;
            if (cut && now.parent != nullptr) h->cutTo (now.part, now.scale);
            h->hostIn (now.parent, now.at, now.showing);
        }
        if (! placeHostedAgain) break;
    }
    placingHosted = false;
}

void Window::setTipDelay (int ms)
{
    tip.delay = ms;
    if (system == nullptr || ms <= 0) { tipTimer.reset(); return; }
    if (tipTimer == nullptr) tipTimer = std::make_unique<TipTimer> (*this);
    if (! tipTimer->isTimerRunning()) tipTimer->startTimer (123);
}

// The tips, looked at every 123 ms (Window.h says when one shows and goes). The pointer
// must rest (not move 12 points between looks), and a tip never shows where a press was.
void Window::tipCheck (uint32_t now)
{
    if (system == nullptr) return;
    // Over another window, or a view the system draws, the window's not told the
    // pointer left: none (UAT 16 December). Asked only while there's a view to tip.
    auto* view = pointerSeen && under != nullptr && system->pointerHere() ? under : nullptr;
    // None while a button's held, or while a box is typed into somewhere else.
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

void Window::forgetWithin (View& top)
{
    // A drag whose source goes ends (a moment later), telling no one; a target gone isn't told.
    if (drag != nullptr && drag->over != nullptr && within (drag->over, top)) drag->over = nullptr;
    if (drag != nullptr && drag->source != nullptr && within (drag->source, top) && &top != drag->picture.get())
    {
        drag->over = nullptr;
        drag->source = nullptr;
        auto stillHere = alive;
        messages::post ([this, stillHere] { if (*stillHere && drag != nullptr && drag->source == nullptr) endDrag (true); });
    }
    if (fileTarget != nullptr && within (fileTarget, top)) fileTarget = nullptr;
    if (fileUnder != nullptr && within (fileUnder, top)) fileUnder = nullptr;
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

// Up to the window: moved by each place on the way, and through each transform.
draw::Point Window::toWindow (const View& v, draw::Point p)
{
    for (auto* at = &v; at->parent() != nullptr; at = at->parent())
    {
        const auto b = whole (at->bounds());
        p = { p.x + b.x, p.y + b.y };
        if (at->isTransformed()) p = at->getTransform().apply (p);
    }
    return p;
}

draw::Point Window::fromWindow (const View& v, draw::Point p)
{
    std::vector<const View*> way;
    for (auto* at = &v; at->parent() != nullptr; at = at->parent()) way.push_back (at);
    for (auto it = way.rbegin(); it != way.rend(); ++it) p = intoChild (**it, p);
    return p;
}

Window::Shown Window::shownOf (const View& v) const
{
    Shown s;
    s.area = areaOf (v);
    s.part = s.area;
    for (auto* at = v.parent(); at != nullptr && ! s.part.empty(); at = at->parent())
        s.part = intersect (s.part, areaOf (*at));
    for (auto* at = &v; at->parent() != nullptr; at = at->parent()) s.scale *= at->getTransform().scale;
    return s;
}

// Its corners in the window: a transform only scales and moves.
draw::Rect Window::areaOf (const View& v) const
{
    const auto b = whole (v.bounds());
    const auto o = toWindow (v, {});
    const auto e = toWindow (v, { b.w, b.h });
    return { o.x, o.y, e.x - o.x, e.y - o.y };
}

void Window::invalidate (const View& v, draw::Rect local)
{
    if (system == nullptr || ! showing (v)) return;
    // Cut to the view and to each that holds it, up to the window.
    auto r = intersect (local, { 0, 0, whole (v.bounds()).w, whole (v.bounds()).h });
    for (auto* at = &v; at->parent() != nullptr && ! r.empty(); at = at->parent())
    {
        const auto b = whole (at->bounds());
        r.x += b.x;
        r.y += b.y;
        if (at->isTransformed()) r = whole (at->getTransform().apply (r));   // into its parent's places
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
    // A transformed view: its own drawing cut to its place, what it holds cut only to
    // their own (drawn past its edge, where they can't be clicked; each cut of an exact
    // edge shades it again, so one more would draw its edges fainter than the kept
    // pictures).
    const bool turned = v.isTransformed();
    if (! turned && inside.empty()) return;
    const auto forChildren = turned ? area : inside;
    c.save();
    c.clipTo ({ 0, 0, size.w, size.h });
    // A heavy view on the graphics card when that's the quicker (0196, layer 6); one
    // scaled by a transform, by the software.
    const bool onCard = v.isDrawnOnCard() && ! turned && gpu::cardDrawing();
    const float scale = system != nullptr ? system->pixelScale() : 1.0f;
    if (! onCard || ! v.cardDrawing (false).paint (c, inside, size.w, size.h, scale, [&v] (draw::Canvas& k) { v.paint (k); }))
        v.paint (c);
    if (turned) c.restore();
    for (auto* k : v.children())
    {
        if (! k->isVisible()) continue;
        const auto kb = whole (k->bounds());
        if (k->isTransformed())
        {
            // Drawn through its transform, and not cut to its place here.
            if (intersect (inParent (*k), forChildren).empty()) continue;
            const auto t = k->getTransform();
            const draw::Transform toParent { t.scale, kb.x * t.scale + t.x, kb.y * t.scale + t.y };
            c.save();
            draw::Transformed through (c, toParent);
            paintView (*k, through, whole (toParent.undo (forChildren)));
            c.restore();
            continue;
        }
        if (intersect (kb, forChildren).empty()) continue;
        c.save();
        c.clipTo (kb);
        draw::Moved moved (c, -kb.x, -kb.y);
        paintView (*k, moved, { forChildren.x - kb.x, forChildren.y - kb.y, forChildren.w, forChildren.h });
        c.restore();
    }
    if (turned)
    {
        c.save();
        c.clipTo ({ 0, 0, size.w, size.h });
    }
    if (! onCard || ! v.cardDrawing (true).paint (c, inside, size.w, size.h, scale, [&v] (draw::Canvas& k) { v.paintOver (k); }))
        v.paintOver (c);
    c.restore();
}

// ---- the mouse ----

// Whether a view takes a press at a point: within it (in whole points), its own test
// passed, and either it takes the mouse or a child of it would there.
bool Window::takesPress (View& v, draw::Point local) const
{
    if (! containsWhole (whole (v.bounds()), local)) return false;
    const draw::Point p { (float) kf::roundToInt (local.x), (float) kf::roundToInt (local.y) };
    if (! v.hitTest (p)) return false;
    if (v.takesMouse()) return true;
    if (v.childrenTakeMouse())
        for (auto it = v.children().rbegin(); it != v.children().rend(); ++it)
        {
            auto& k = **it;
            if (k.isVisible() && takesPress (k, intoChild (k, p))) return true;
        }
    return false;
}

// The front-most view that takes a press there: a child (the last added first), else the view.
View* Window::frontmostIn (View& v, draw::Point local) const
{
    if (! v.isVisible() || ! takesPress (v, local)) return nullptr;
    for (auto it = v.children().rbegin(); it != v.children().rend(); ++it)
        if (auto* found = frontmostIn (**it, intoChild (**it, local))) return found;
    return &v;
}

View* Window::viewAt (draw::Point p) const
{
    auto& over = *overlay;
    if (! over.children().empty())
        if (auto* v = frontmostIn (over, p)) return v;
    return frontmostIn (root, p);
}

Mouse Window::mouseFor (View& v, draw::Point at, Modifiers mods, double time, int clicks, bool moved) const
{
    Mouse m;
    m.position = fromWindow (v, at);
    const auto o = system != nullptr ? system->screenOrigin() : draw::Point {};
    m.screenPosition = { at.x + o.x, at.y + o.y };
    m.downPosition = recentPresses[0].time >= 0 ? fromWindow (v, recentPresses[0].at) : m.position;
    m.mods = mods;
    m.clicks = clicks;
    m.time = time;
    m.downTime = recentPresses[0].time >= 0 ? recentPresses[0].time : time;
    m.movedSinceDown = moved;
    return m;
}

// Another view under the pointer: the one left told, then the one come to.
void Window::changeUnder (View* now, draw::Point at, double time)
{
    if (now == under) return;
    if (auto* was = under)
    {
        under = now;
        was->mouseExit (mouseFor (*was, at, buttons, time, 0, false));
    }
    under = now;
    if (under != nullptr && carrierOf (*under) != nullptr)
        under->mouseEnter (mouseFor (*under, at, buttons, time, 0, false));
    updateCursor();
}

void Window::updateCursor()
{
    if (system == nullptr) return;
    auto* v = held != nullptr ? held : under;
    system->cursorChanged (v != nullptr ? v->getMouseCursor() : Cursor {});
}

// While the box typed into shows, a press elsewhere closes it, words kept, and is then
// let through.
bool Window::closeTypingFor (draw::Point p)
{
    if (typing == nullptr || typing->closing) return false;
    auto* v = viewAt (p);
    if (v != nullptr && within (v, typing->box)) return false;
    if (auto* c = carrierOf (*typing->over)) c->endTyping (false);
    return true;
}

// The pointer at a point, the buttons up: what's under it found again, and a move told
// only if it moved (or when forced, a look again after the wheel).
void Window::movedTo (draw::Point p, Modifiers mods, double time, bool force)
{
    pointerTime = time;
    auto* now = viewAt (p);
    if (typing != nullptr && now != nullptr && ! within (now, typing->box)) now = nullptr;   // only the box, while it shows
    changeUnder (now, p, time);
    if (pointerSeen && p == last && ! force) return;
    pointerSeen = true;
    last = p;
    ++pointerSteps;
    if (under != nullptr) under->mouseMove (mouseFor (*under, p, mods.withoutButtons(), time, 0, false));
}

void Window::mouseMove (draw::Point p, Modifiers mods, double time)
{
    noteModifiers (mods);
    watched();
    if (! toldPointer (Pointer::Kind::move, p, mods)) return;
    buttons = mods.withOnlyButtons();
    if (held == nullptr && blocked()) { last = p; pointerTime = time; return; }   // not to views while blocked
    movedTo (p, mods, time, false);
}

// After a wheel or a pinch, the view under the pointer is told of it again a moment later
// (unless the pointer did something since): what scrolled under it is found.
void Window::lookAgainSoon()
{
    const auto now = ++pointerSteps;
    auto stillHere = alive;
    messages::post ([this, stillHere, now]
    {
        if (! *stillHere || pointerSteps != now || buttons.isAnyButtonDown()) return;
        movedTo (last, {}, pointerTime, true);
    });
}

void Window::mouseDown (draw::Point p, Modifiers mods, double time)
{
    noteModifiers (mods);
    pressesInAll.fetch_add (1, std::memory_order_relaxed);
    watched();
    if (blocked())
    {
        // The press goes to what takes all the input, not to the views, then to what
        // watches every window.
        last = p;
        pointerTime = time;
        auto stillHere = alive;
        attempted();
        if (*stillHere) toldPointer (Pointer::Kind::down, p, mods);
        return;
    }
    if (! toldPointer (Pointer::Kind::down, p, mods)) return;
    closeTypingFor (p);
    movedTo (p, mods, time, false);   // moved there first
    ++pointerSteps;
    buttons = mods.withOnlyButtons();
    // Kept with the three before it, for a click's count.
    for (int i = 3; i > 0; --i) recentPresses[i] = recentPresses[i - 1];
    recentPresses[0] = { p, time, mods.withOnlyButtons().flags };
    tip.lastDown = p;
    if (tip.showing.isNotEmpty()) tip.dismissed = true;
    wentFar = false;
    wheelTarget = nullptr;
    held = under;
    if (held == nullptr) return;
    auto* target = held;
    // The keys to it, by a click (if it takes them so).
    auto* had = focus;
    if (target->getMouseClickGrabsKeyboardFocus()) giveKeysTo (*target, View::Focus::mouse, true);
    if (carrierOf (*target) == nullptr) return;   // gone, giving it the keys
    // Nothing took them, and what has them gives them up to a click outside it: the content's, or no one's (0251).
    if (focus != nullptr && focus == had && focus->getClickOutsideTakesKeys() && target != focus && ! within (target, *focus))
    {
        setFocus (root.getWantsKeyboardFocus() ? &root : nullptr, View::Focus::mouse);
        if (carrierOf (*target) == nullptr) return;
    }
    clicksNow = clicksSoFar();
    target->mouseDown (mouseFor (*target, p, mods, time, clicksNow, false));
    updateCursor();
}

// The press just made and those before it, one after another, each soon enough after
// the last (0.4 s; 0.8 s for the third and fourth), near it (within 8 points) and with
// the same buttons: a double click is 2, a triple 3, at most 4.
int Window::clicksSoFar() const
{
    int clicks = 1;
    const auto& now = recentPresses[0];
    for (int i = 1; i < 4; ++i)
    {
        const auto& before = recentPresses[i];
        const bool soon = before.time >= 0 && now.time - before.time < doubleClickSeconds * std::min (i, 2);
        const bool near = std::abs (now.at.x - before.at.x) < clickTolerance && std::abs (now.at.y - before.at.y) < clickTolerance;
        if (! soon || ! near || now.buttons != before.buttons) break;
        ++clicks;
    }
    return clicks;
}

// A press is a drag once it's gone 4 points from where it began, or been held 0.3 s.
bool Window::draggedBy (double time) const
{
    return wentFar || time > recentPresses[0].time + longPressSeconds;
}

void Window::mouseDrag (draw::Point p, Modifiers mods, double time)
{
    noteModifiers (mods);
    watched();
    if (held == nullptr || ! buttons.isAnyButtonDown()) { mouseMove (p, mods, time); return; }
    if (p == last) return;   // a drag told only when it moved
    if (! toldPointer (Pointer::Kind::drag, p, mods)) return;
    last = p;
    pointerTime = time;
    ++pointerSteps;
    const float dx = p.x - recentPresses[0].at.x, dy = p.y - recentPresses[0].at.y;
    wentFar = wentFar || std::sqrt (dx * dx + dy * dy) >= dragDistance;
    const bool moved = draggedBy (time);
    held->mouseDrag (mouseFor (*held, p, mods, time, moved ? 1 : clicksNow, moved));
    // A drag's picture follows, after its source is told.
    if (drag != nullptr) dragAt (p, false);
}

void Window::mouseUp (draw::Point p, Modifiers mods, double time)
{
    noteModifiers (mods.withoutButtons());   // the button let go
    if (! toldPointer (Pointer::Kind::up, p, mods.withoutButtons())) return;
    if (held == nullptr && blocked()) { buttons = {}; last = p; pointerTime = time; return; }   // pressed while held back
    if (held == nullptr) movedTo (p, mods, time, false);
    last = p;
    pointerTime = time;
    ++pointerSteps;
    const auto oldMods = Modifiers (mods.withoutButtons().flags | buttons.flags);
    buttons = {};
    if (auto* target = held)
    {
        const bool moved = draggedBy (time);
        const int clicks = moved ? 1 : clicksNow;
        held = nullptr;
        target->mouseUp (mouseFor (*target, p, oldMods, time, clicks, moved));
        // A double click: told after the second let go, to the view it began on.
        if (clicks >= 2 && carrierOf (*target) != nullptr)
            target->mouseDoubleClick (mouseFor (*target, p, oldMods, time, clicks, moved));
        if (drag != nullptr) dragAt (p, true);
    }
    // What's under the pointer now, looked for again once the buttons are up.
    movedTo (p, mods.withoutButtons(), time, false);
    updateCursor();
}

void Window::mouseLeft (double time)
{
    if (held != nullptr) return;   // a press keeps its view until let go
    changeUnder (nullptr, last, time);
}

void Window::wheel (draw::Point p, const Wheel& w, Modifiers mods, double time)
{
    noteModifiers (mods);
    watched();
    if (blocked())
    {
        auto stillHere = alive;
        if (heldBack() || top() == nullptr || ! top()->modal.asMenu) attempted();
        if (*stillHere) toldPointer (Pointer::Kind::wheel, p, mods, &w);
        return;
    }
    if (! toldPointer (Pointer::Kind::wheel, p, mods, &w)) return;
    // The pointer moved there first; an inertial spin keeps going to the view the
    // fingers left.
    if (wheelTarget == nullptr || ! w.inertial)
    {
        if (! buttons.isAnyButtonDown()) movedTo (p, mods, time, false);
        wheelTarget = viewAt (p);
    }
    lookAgainSoon();
    if (tip.showing.isNotEmpty()) tip.dismissed = true;
    if (typing != nullptr && wheelTarget != nullptr && ! within (wheelTarget, typing->box)) return;
    // A wheel a view doesn't use goes on to its parent (View::passWheelOn).
    for (auto* v = wheelTarget; v != nullptr; v = v->parent())
    {
        v->wheelPassedOn (true);
        v->mouseWheel (mouseFor (*v, p, mods, time, 0, false), w);
        if (carrierOf (*v) == nullptr || ! v->wheelPassedOn (true)) break;
    }
}

void Window::magnify (draw::Point p, float scale, Modifiers mods, double time)
{
    if (blocked()) { attempted(); return; }
    if (! buttons.isAnyButtonDown()) movedTo (p, mods, time, false);
    lookAgainSoon();
    if (auto* v = viewAt (p)) v->mouseMagnify (mouseFor (*v, p, mods, time, 0, false), scale);
}

// ---- the keys ----

bool Window::focusable (const View& v) const
{
    return v.getWantsKeyboardFocus() && v.isEnabled() && showing (v);
}

namespace
{
// Every view held in `parent` that `keep` keeps (and those its kept ones hold), by place:
// each one's children top to bottom, then left to right (a tie as they were added), each
// followed by its own.
void byPlace (View& parent, bool (*keep) (const View&), std::vector<View*>& all)
{
    std::vector<View*> here;
    for (auto* c : parent.children())
        if (keep (*c)) here.push_back (c);
    std::stable_sort (here.begin(), here.end(), [] (const View* a, const View* b)
    {
        const auto ab = whole (a->bounds()), bb = whole (b->bounds());
        return std::make_tuple (ab.y, ab.x) < std::make_tuple (bb.y, bb.x);
    });
    for (auto* c : here)
    {
        all.push_back (c);
        byPlace (*c, keep, all);
    }
}
} // namespace

// Tab's order: the shown, enabled views, by place.
std::vector<View*> Window::tabOrder (View& in) const
{
    std::vector<View*> all;
    byPlace (in, [] (const View& v) { return v.isVisible() && v.isEnabled(); }, all);
    return all;
}

bool Window::isHeard (const View& v)
{
    // A view marked unheard is left out, its own children still heard (a list's holder
    // of rows); a list's spare row past its end too. It had been kept as a row, so a
    // screen reader heard an empty list item for each (0199 layer 7, piece 8, step c).
    return ! v.unheard();
}

std::vector<View*> Window::heardInOrder() const
{
    std::vector<View*> all;
    if (! root.isVisible()) return all;
    all.push_back (&root);
    byPlace (root, [] (const View& v) { return v.isVisible(); }, all);
    if (typing != nullptr) { all.push_back (&typing->box); }
    all.erase (std::remove_if (all.begin(), all.end(), [] (View* v) { return ! isHeard (*v); }), all.end());
    return all;
}

void Window::setFocus (View* v, View::Focus cause)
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

// The keys to a view: itself if it takes them (or it's the content); else, unless what
// has them is inside it, the first in it by Tab's order that does; else its parent, if
// asked.
void Window::giveKeysTo (View& v, View::Focus cause, bool canTryParent)
{
    if (cause == View::Focus::mouse && ! v.getMouseClickGrabsKeyboardFocus()) return;
    if (! showing (v)) return;
    if (v.getWantsKeyboardFocus() && (v.isEnabled() || v.parent() == nullptr))
    {
        setFocus (&v, cause);
        return;
    }
    if (focus != nullptr && focus != &v && within (focus, v) && showing (*focus)) return;
    for (auto* c : tabOrder (v))
        if (focusable (*c)) { giveKeysTo (*c, cause, false); return; }
    if (canTryParent && v.parent() != nullptr) giveKeysTo (*v.parent(), cause, true);
}

bool Window::moveFocus (bool forward)
{
    if (focus == nullptr) return false;
    auto all = tabOrder (root);
    std::vector<View*> able;
    for (auto* c : all) if (focusable (*c) || c == focus) able.push_back (c);
    auto it = std::find (able.begin(), able.end(), focus);
    View* next = nullptr;
    if (it != able.end())
    {
        if (forward && std::next (it) != able.end()) next = *std::next (it);
        if (! forward && it != able.begin()) next = *std::prev (it);
    }
    // Past the end, round to the start (or past the start, to the end).
    if (next == nullptr)
        for (auto* c : forward ? able : std::vector<View*> (able.rbegin(), able.rend()))
            if (focusable (*c)) { next = c; break; }
    if (next == nullptr || next == focus) return next != nullptr;
    giveKeysTo (*next, View::Focus::tab, true);
    return true;
}

bool Window::key (const Key& k)
{
    noteModifiers (Modifiers (k.modifiers().flags | (modifiersNow().flags & Modifiers::allButtons)));
    // Escape ends a drag, dropping nothing.
    if (drag != nullptr && k.code() == Key::escape) { endDrag (true); return true; }
    // A key in a window that's blocked goes to what blocks it.
    if (heldBack()) return gate().key ? gate().key (k) : true;
    if (auto* t = top(); t != nullptr && t->window != this) { t->window->key (k); return true; }   // the one on top's, used either way
    for (auto* v = focus; v != nullptr; v = v->parent())
    {
        if (v->keyPressed (k)) return true;
        if (carrierOf (*v) == nullptr) return true;   // gone with the key
    }
    if (k.code() == Key::tab && ! k.modifiers().isCommandDown() && ! k.modifiers().isAltDown() && ! k.modifiers().isCtrlDown())
        if (focus != nullptr) { moveFocus (! k.modifiers().isShiftDown()); return true; }
    return keysLeft ? keysLeft (k) : false;
}

bool Window::keyState (bool isKeyDown)
{
    keysToldBy (false);
    if (heldBack()) return true;
    if (auto* t = top(); t != nullptr && t->window != this) { t->window->keyState (isKeyDown); return true; }
    for (auto* v = focus; v != nullptr; v = v->parent())
    {
        if (v->keyStateChanged (isKeyDown)) return true;
        if (carrierOf (*v) == nullptr) return false;   // gone with the key
    }
    return false;
}

void Window::activeChanged (bool now)
{
    noteActive (now);   // kf::ui::inFront on Linux
    // The system gives the keys to one window at a time: another of Kalibre's it told had
    // them lost them, its word late or never come (Linux with no window manager, the keys
    // following the pointer: Build 907).
    if (now)
        for (auto* w : std::vector<Window*> (allWindows()))
            if (w != this && w->active && w->toldActive) w->activeChanged (false);
    toldActive = now;
    if (now == active) return;
    active = now;
    // Keys held while it had them are forgotten: what plays while a key is held stops.
    if (! now)
    {
        forgetKeysHeld ({});
        keyState (false);
    }
    // A pop-up gives up the keys (a click in another app, or another window): it
    // closes, once this is told (it may go with it).
    if (! now && top() != nullptr && top()->window == this && top()->modal.closesWhenInactive)
    {
        auto stillHere = alive;
        messages::post ([this, stillHere]
        {
            if (! *stillHere || top() == nullptr || top()->window != this || ! top()->modal.closesWhenInactive) return;
            if (auto told = top()->modal.attempted) told();
        });
    }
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
        if (framed.count (v) != 0 && v->wantsFrames() && showing (*v)) v->frameNow();
}

void Window::framesChanged()
{
    // Told only when it changes: a timer started again and again never comes round.
    const bool wanted = ! framed.empty();
    if (system == nullptr || wanted == framesAsked) return;
    framesAsked = wanted;
    system->framesWanted (wanted);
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
    auto stillHere = window.alive;
    auto* w = &window;
    const View* v = &view;
    const auto finish = [stillHere, w, v] (bool discard)
    {
        if (! *stillHere) return;
        if (auto* c = w->carrierOf (*v)) c->endTyping (discard);
    };
    t.box.onReturnKey = [finish] { finish (false); };
    t.box.onEscapeKey = [finish] { finish (true); };
    t.box.onFocusLost = [finish] { finish (false); };
    window.giveKeysTo (t.box, View::Focus::asked, false);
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
    std::shared_ptr<Typing> kept (std::move (w.typing));
    messages::post ([kept] { (void) kept; });
    view.repaint();
    if (changed && done) done (words);
}

// ---- drag and drop ----

View* Window::dragTarget() const { return drag != nullptr ? drag->over : nullptr; }

void Window::startDrag (const String& description, View& source, std::shared_ptr<const draw::List> picture,
                        draw::Rect area, draw::Point offset, float opacity)
{
    // One at a time, and only while a press is held.
    if (drag != nullptr || held == nullptr || ! buttons.isAnyButtonDown()) return;
    drag = std::make_unique<Drag>();
    drag->description = description;
    drag->source = &source;
    // The pointer stays on the picture.
    drag->offset = { -std::clamp (-offset.x, 0.0f, area.w), -std::clamp (-offset.y, 0.0f, area.h) };
    drag->picture = std::make_unique<DragPicture> (std::move (picture), area, opacity);
    drag->picture->setBounds ({ 0, 0, area.w, area.h });
    overlay->add (*drag->picture);
    dragAt (recentPresses[0].at, false);   // from where the press was
}

std::tuple<DropTarget*, View*, draw::Point> Window::dropTargetUnder (draw::Point p) const
{
    if (drag == nullptr) return {};
    for (auto* v = frontmostIn (root, p); v != nullptr; v = v->parent())
        if (auto* t = dynamic_cast<DropTarget*> (v))
        {
            const DragItem item { drag->description, drag->source, fromWindow (*v, p) };
            if (t->interestedInDrag (item)) return { t, v, item.at };
        }
    return {};
}

// The drag's picture moved to the pointer, and the target under it told (left, entered,
// moved over); or, let go, dropped on.
void Window::dragAt (draw::Point p, bool dropping)
{
    auto stillHere = alive;
    auto& pic = *drag->picture;
    pic.setBounds ({ std::round (p.x + drag->offset.x), std::round (p.y + drag->offset.y), pic.area.w, pic.area.h });
    if (dropping)
    {
        pic.setVisible (false);
        const auto [target, targetView, at] = dropTargetUnder (p);
        const DragItem item { drag->description, drag->source, at };
        drag->over = nullptr;
        endDrag (false);
        if (target != nullptr && *stillHere) target->dropped (item);
        return;
    }
    const auto [target, targetView, at] = dropTargetUnder (p);
    const DragItem item { drag->description, drag->source, at };
    pic.setVisible (target == nullptr || target->drawDragPictureOver());
    if (targetView != drag->over)
    {
        if (auto* last = dynamic_cast<DropTarget*> (drag->over))
            if (drag->source != nullptr && last->interestedInDrag (item)) last->dragExit (item);
        if (! *stillHere || drag == nullptr) return;
        drag->over = targetView;
        if (target != nullptr && target->interestedInDrag (item)) target->dragEnter (item);
        if (! *stillHere || drag == nullptr) return;
    }
    if (auto* now = dynamic_cast<DropTarget*> (drag->over))
        if (now->interestedInDrag (item)) now->dragMove (item);
}

void Window::endDrag (bool cancelled)
{
    if (drag == nullptr) return;
    auto d = std::move (drag);
    overlay->remove (*d->picture);
    // The one it's over told it left (not after a drop: dragTo let it go first).
    if (auto* t = dynamic_cast<DropTarget*> (d->over))
    {
        const DragItem item { d->description, d->source, {} };
        if (d->source != nullptr && t->interestedInDrag (item)) t->dragExit (item);
    }
    (void) cancelled;
}

// The first file target up from the view that wants the files (or the one already told).
View* Window::fileTargetFrom (View* v, const std::vector<String>& files, View* lastOne) const
{
    for (; v != nullptr; v = v->parent())
        if (auto* t = dynamic_cast<FileDropTarget*> (v))
            if (v == lastOne || t->interestedInFiles (files)) return v;
    return nullptr;
}

// Files dragged over: when what's under them changes, the target for it found again,
// the old one told they left and the new one they came; it's told each move.
bool Window::filesDragMove (const std::vector<String>& files, draw::Point p)
{
    auto* underNow = (p.x < 0 && p.y < 0) ? nullptr : frontmostIn (root, p);
    auto* lastTarget = fileTarget;
    View* newTarget = nullptr;
    if (! fileUnderKnown || underNow != fileUnder)
    {
        fileUnder = underNow;
        fileUnderKnown = true;
        newTarget = fileTargetFrom (underNow, files, lastTarget);
        if (newTarget != lastTarget)
        {
            if (lastTarget != nullptr) dynamic_cast<FileDropTarget*> (lastTarget)->fileDragExit (files);
            fileTarget = nullptr;
            if (newTarget != nullptr && carrierOf (*newTarget) != nullptr)
            {
                fileTarget = newTarget;
                dynamic_cast<FileDropTarget*> (newTarget)->fileDragEnter (files, fromWindow (*newTarget, p));
            }
        }
    }
    else
        newTarget = lastTarget;
    if (newTarget == nullptr || newTarget != fileTarget) return false;
    dynamic_cast<FileDropTarget*> (newTarget)->fileDragMove (files, fromWindow (*newTarget, p));
    return true;
}

bool Window::filesDragExit (const std::vector<String>& files)
{
    const bool used = filesDragMove (files, { -1, -1 });
    fileUnder = nullptr;
    fileUnderKnown = false;
    return used;
}

bool Window::filesDropped (const std::vector<String>& files, draw::Point p)
{
    filesDragMove (files, p);
    auto* target = fileTarget;
    fileTarget = nullptr;
    fileUnder = nullptr;
    fileUnderKnown = false;
    if (target == nullptr) return false;
    // Told a moment later (a drop that asks a question mustn't hold up the system's drag).
    const auto at = fromWindow (*target, p);
    auto stillHere = alive;
    messages::post ([this, stillHere, target, files, at]
    {
        if (! *stillHere || carriers.count (target) == 0) return;
        dynamic_cast<FileDropTarget*> (target)->filesDropped (files, at);
    });
    return true;
}

} // namespace kf::ui
