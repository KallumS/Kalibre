/*
    kf::ui::Window - a window of Kalibre's own: what carries its views on
    screen in place of JUCE's Component (stage 5b, layer 6, decision 0197).
    docs/framework/ui.md explains it in full.

    The window is in two halves. This one, the same on every system, carries
    a tree of kf::ui views: it is every view's Peer, draws them onto any
    canvas, finds what's under the mouse, sends the mouse, the keys and the
    keys' focus where JUCE sent them (JUCE's MouseInputSource and Component
    rules, line for line where Kalibre's views rely on them: a click's count,
    a drag, enter and exit, focus on a click, Tab), and shows the box typed
    into over a view. The other half is the system's (WindowSystem): an
    NSWindow, a Win32 window, an X11 one; it tells this half of the mouse
    and keys and draws what this half paints. The core tests drive this
    half with no screen at all.

    No JUCE. The message thread only.
*/

#pragma once

#include "Ui.h"

#include <map>
#include <memory>
#include <set>
#include <tuple>
#include <vector>

namespace kf::ui
{
class TextBox;

// What a window of Kalibre's own asks of the system showing it. Places are in
// the window's points, from its top left.
class WindowSystem
{
public:
    virtual ~WindowSystem() = default;
    virtual void redraw (draw::Rect) = 0;
    virtual void cursorChanged (const Cursor&) {}
    virtual bool onScreen() const { return true; }
    // The view taking typing changed (or whether it takes it); what's being
    // composed is dropped.
    virtual void typingChanged() {}
    virtual void endComposing() {}
    // A menu beside an area (or at the pointer), answered once.
    virtual void showMenu (const Menu&, draw::Rect beside, const MenuShape&, std::function<void (int)> answer) { if (answer) answer (0); }
    virtual void dismissMenus() {}
    // What a screen reader should hear of a view.
    enum class Heard { described, value, text, textChosen, rowsChosen, structure, focus, shown };
    virtual void heard (View&, Heard) {}
    virtual void viewGone (View&) {}   // taken out of the window (a screen reader's element for it goes)
    virtual void framesWanted (bool) {}
    virtual void setPointerUnbounded (bool) {}
    virtual bool pointerUnbounded() const { return false; }
    virtual void movePointerTo (draw::Point) {}
    virtual draw::Point screenOrigin() const { return {}; }   // the window's top left on the screen
    virtual float pixelScale() const { return 1.0f; }         // the screen's pixels a point
    virtual void* nativeParent() const { return nullptr; }    // what a Hosted view's native child goes in
    // The tip shown when the pointer rests on a view (JUCE's TooltipWindow): these
    // words beside the pointer (the window's place), until hideTip.
    virtual void showTip (const String&, draw::Point pointer) { (void) pointer; }
    virtual void hideTip() {}
    // Whether the pointer is over this window now, as the system sees it: not over
    // another window above it (a Save panel, another app's) nor a Hosted view's
    // native child. A tip goes when it isn't, told or not (JUCE's TooltipWindow
    // asked where the pointer was; UAT 16 December). A window not on screen
    // can't say: true, going by what it's told.
    virtual bool pointerHere() const { return true; }
    // What's waiting drawn now, not at the next refresh (JUCE's performAnyPendingRepaintsNow).
    virtual void drawNow() {}
};

class Window
{
public:
    explicit Window (View& content);
    ~Window();
    Window (const Window&) = delete;
    Window& operator= (const Window&) = delete;

    void setSystem (WindowSystem*);
    WindowSystem* getSystem() const { return system; }
    View& content() const { return root; }
    // The content fills the window.
    void setSize (float width, float height);
    float width() const { return root.bounds().w; }
    float height() const { return root.bounds().h; }

    // Drawn: everything showing in `area`, onto a canvas whose places are the window's.
    void paint (draw::Canvas&, draw::Rect area);

    // The mouse, as the system says it: where, the buttons and keys held (buttons
    // only while down), when (seconds). As JUCE's MouseInputSource: a press
    // stays with the view it began on until let go; a click's count is JUCE's
    // (400 ms, within 8 points, the same buttons).
    void mouseMove (draw::Point, Modifiers, double time);
    void mouseDown (draw::Point, Modifiers, double time);
    void mouseDrag (draw::Point, Modifiers, double time);
    void mouseUp (draw::Point, Modifiers, double time);
    void mouseLeft (double time);   // the pointer left the window
    void wheel (draw::Point, const Wheel&, Modifiers, double time);
    void magnify (draw::Point, float scale, Modifiers, double time);
    // A key: to the view with the keys, then to its parents, then Tab moves the
    // keys on, then keysLeft (the app's own keys). True if used.
    bool key (const Key&);
    std::function<bool (const Key&)> keysLeft;
    // A key went down or up (JUCE's handleKeyUpOrDown): keyStateChanged to the view
    // with the keys, then its parents. Each system notes the key held first.
    bool keyState (bool isKeyDown);
    // The window took the keys from other windows, or gave them up.
    void activeChanged (bool active);
    bool isActive() const { return active; }
    // Each refresh of the screen: the views' eachFrame.
    void eachFrame();

    View* focused() const { return focus; }
    View* underMouse() const { return under; }
    View* pressed() const { return held; }
    // The view the system's typing goes to (accents held, other languages' input).
    TextInput* typingTarget() const;
    // What's under a point (the window's), by JUCE's getComponentAt.
    View* viewAt (draw::Point) const;
    // A view's place in the window, and back.
    // Where a view is in the window, the part of that every view holding it leaves
    // showing, and how much it's shrunk by the transforms over it (0199 layer 7, piece 6).
    struct Shown { draw::Rect area, part; float scale = 1.0f; };
    Shown shownOf (const View&) const;
    static draw::Point toWindow (const View&, draw::Point);
    static draw::Point fromWindow (const View&, draw::Point);
    draw::Rect areaOf (const View&) const;   // its bounds in the window
    // The window carrying a view, if one of Kalibre's own does (nullptr if
    // JUCE's does, or none); and the view's place on the screen there.
    static Window* holding (const View&);
    // The one of Kalibre's own given the keys last and holding them (JUCE's
    // TopLevelWindow::getActiveTopLevelWindow, which sees only JUCE's), and where
    // its views are on the screen (0199 layer 7, piece 6, step 11).
    static Window* activeWindow();
    draw::Rect screenArea() const { return screenAreaOf (root); }
    draw::Rect screenAreaOf (const View&) const;

    // While the app has something open that takes all the input (JUCE's modal
    // components: a question, the toolbox, a menu), a press, the wheel or a key
    // in any window of Kalibre's own goes to it instead, as JUCE's
    // ComponentPeer sends them (Component::internalModalInputAttempt): `held`
    // says whether that's so now; `attempted` is told of a press or the wheel
    // (the toolbox closes, a menu goes); `key` is given a key (true if used).
    // The pointer's moves aren't told to the views meanwhile, as JUCE's.
    struct Gate
    {
        std::function<bool()> held;
        std::function<void()> attempted;
        std::function<bool (const Key&)> key;
    };
    static void setGate (Gate);
    // A small window of Kalibre's own that takes all the input while it's open,
    // as JUCE's modal components do (the toolbox): a press or the wheel in any
    // other window of Kalibre's own closes it (`close`) and goes no further, a
    // key there is the pop-up's, the pointer's moves there aren't told; and it
    // closes when it gives up the keys (a click in another app), a moment
    // later. It's addModal's, closing when inactive; nullptr takes the top one
    // off. `close` should set none. popup() is the top one (modal()).
    static void setPopup (Window*, std::function<void()> close);
    static Window* popup();
    // Windows that take all the input while they're open, as JUCE's modal
    // components, one over another (the last added on top, taking it): a press
    // or the wheel in any other window of Kalibre's own goes no further and the
    // top one is told (`attempted`: a question comes to the front, the toolbox
    // closes); a key there is the top one's; and if `closesWhenInactive`, its
    // giving up the keys tells it too, a moment later. A pop-up is one that
    // closes (setPopup, popup: the top one).
    struct Modal
    {
        std::function<void()> attempted;
        bool closesWhenInactive = false;
        // A menu's, as JUCE's PopupMenu: the wheel elsewhere isn't an attempt (it
        // goes to what watches the pointer, Window::setPointerWatch, and scrolls it).
        bool asMenu = false;
    };
    static void addModal (Window&, Modal);
    static void removeModal (Window&);
    static Window* modal();   // the one on top, if one is open
    // Told of every move, press, drag and wheel in any window of Kalibre's own,
    // held back or not (JUCE's global mouse listeners: the top bar's timer, 0091).
    static void setInputWatch (std::function<void()>);
    // How many presses every window of Kalibre's own has had so far, held back or
    // not (0199 layer 7, piece 6, step 11): what a JUCE global mouse listener heard
    // as mouseDown. A plug-in apart's window goes back over Kalibre's on each.
    static uint32_t pressesSoFar();
    // A press elsewhere counted with them (JUCE's windows, where JUCE carries a view: the tests').
    static void notePressElsewhere();
    // The same, with where on the screen and what's held: a drawn menu follows the
    // pointer wherever it is, as JUCE's PopupMenu listened to every window (0199
    // layer 5). A press held back is told after the window on top is.
    struct Pointer
    {
        enum class Kind { move, down, drag, up, wheel };
        Kind kind = Kind::move;
        draw::Point screen;
        Modifiers mods;
        Wheel wheel;
    };
    static void setPointerWatch (std::function<void (const Pointer&)>);
    // The box typed into over a view, while there is one (startTyping).
    TextBox* typingBox() const;
    // Tab: the keys to the next view that wants them (or the one before).
    bool moveFocus (bool forward);
    // What a screen reader finds in the window, in order, as JUCE's
    // AccessibilityHandler::getChildren for a window: one list, the content
    // first, then each showing view (greyed ones too) by its place, top to
    // bottom and left to right, followed by its own; those not heard left out.
    std::vector<View*> heardInOrder() const;
    static bool isHeard (const View&);

    // The tip (JUCE's TooltipWindow, as Kalibre had it: 600 ms; 0, none). It's
    // looked at every 123 ms, as JUCE's: the view under the pointer's tip,
    // shown once the pointer has rested that long (and not where it was
    // pressed); hidden when the pointer leaves or a press or the wheel comes;
    // while one shows (or for half a second after), the next view's at once.
    void setTipDelay (int milliseconds);
    // What the tips' timer does (a test calls it with its own clock).
    void tipCheck (uint32_t nowMs);
    const String& tipShowing() const { return tip.showing; }

    // A drag within the window (JUCE's DragAndDropContainer::startDragging):
    // begun while a press is held, from `source`, its picture these calls (in
    // the source's places) drawn see-through with `offset` from the pointer.
    // It follows the pointer; the first interested DropTarget under it, or
    // among that one's parents, is told it entered, moved, left, and of the
    // drop where the press is let go. Escape, or the source gone, ends it.
    void startDrag (const String& description, View& source, std::shared_ptr<const draw::List> picture,
                    draw::Rect pictureArea, draw::Point offset, float opacity = 1.0f);
    bool isDragging() const { return drag != nullptr; }
    View* dragTarget() const;
    // Files dragged in from the system (JUCE's ComponentPeer::handleDragMove,
    // handleDragExit and handleDragDrop): true if a view takes them. The drop is
    // told a moment later (a message), as JUCE's.
    bool filesDragMove (const std::vector<String>&, draw::Point);
    bool filesDragExit (const std::vector<String>&);
    bool filesDropped (const std::vector<String>&, draw::Point);

private:
    bool blocked() const;   // the gate holds, or a pop-up other than this is open
    void attempted();       // a press or the wheel here while blocked
    void tellPointer (Pointer::Kind, draw::Point, Modifiers, const Wheel* = nullptr);
    struct Carrier;
    struct Typing;
    friend struct Carrier;

    void attach (View&);
    void detach (View&);
    Carrier* carrierOf (const View&) const;
    void invalidate (const View&, draw::Rect local);
    void paintView (View&, draw::Canvas&, draw::Rect area);
    View* viewAtIn (View&, draw::Point local) const;
    bool hits (View&, draw::Point local) const;
    void setUnder (View*, draw::Point, double time);
    Mouse eventFor (View&, draw::Point at, Modifiers, double time, int clicks, bool moved) const;
    void grabFocus (View&, View::Focus cause, bool canTryParent);
    void takeFocus (View*, View::Focus cause);
    bool focusable (const View&) const;
    std::vector<View*> focusOrder (View& in) const;
    bool showing (const View&) const;
    void placeHosted();
    bool within (const View* v, const View& top) const;
    void forgetIn (View&);
    void updateCursor();
    void framesChanged();
    bool modalAttempt (draw::Point);
    void pointerTo (draw::Point, Modifiers, double time, bool force);
    void fakeMoveSoon();
    void hideTip (uint32_t now);
    struct Drag;
    struct DragPicture;
    void dragTo (draw::Point, bool dropping);
    void endDrag (bool cancelled);
    std::tuple<DropTarget*, View*, draw::Point> dropTargetAt (draw::Point) const;
    View* fileTargetFor (View*, const std::vector<String>&, View* last) const;
    struct TipTimer;

    View& root;
    WindowSystem* system = nullptr;
    std::map<const View*, std::unique_ptr<Carrier>> carriers;
    struct HostedPlace { void* parent = nullptr; draw::Rect at, part; float scale = 1.0f; bool showing = false; };
    std::map<Hosted*, HostedPlace> hosted;   // what each was last told
    bool placingHosted = false, placeHostedAgain = false;   // placeHosted's round under way, and asked for again in it
    View* focus = nullptr;
    View* under = nullptr;
    View* held = nullptr;
    View* wheelTarget = nullptr;
    bool active = true;
    bool toldActive = false;   // its system said it has the keys (activeWindow: Build 907)
    Modifiers buttons;
    draw::Point last;
    // JUCE's recent presses, for a click's count.
    struct Press { draw::Point at; double time = -1; int buttons = 0; };
    Press presses[4];
    bool movedFar = false;
    int clickCount = 1;
    double lastTime = 0;
    uint64_t events = 0;   // each thing the pointer did, so a fake move a moment later knows if it's stale
    bool pointerKnown = false;
    std::set<View*> framed;
    std::unique_ptr<Typing> typing;
    std::unique_ptr<View> overlay;   // over the content: the box typed into
    struct Tip
    {
        int delay = 600;
        String showing, lastUnder;
        View* lastView = nullptr;
        draw::Point lastPos { -1.0e6f, -1.0e6f }, lastDown { -1.0e6f, -1.0e6f };
        uint32_t changed = 0, hidden = 0;
        bool dismissed = false;
    } tip;
    std::unique_ptr<TipTimer> tipTimer;
    std::unique_ptr<Drag> drag;
    View* fileTarget = nullptr;
    View* fileUnder = nullptr;
    bool fileUnderKnown = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

} // namespace kf::ui
