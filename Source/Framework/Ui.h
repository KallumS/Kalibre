/*
    kf::ui - Kalibre's own views: keys, the mouse, and a view's place, its
    children, its drawing and what a screen reader says of it (stage 5b,
    layer 2, decision 0197). docs/framework/ui.md explains it in full.

    A View is carried by a Peer: JUCE's Component today (Source/App/UiJuce.h,
    JuceView), Kalibre's own window later (layer 6). The view doesn't know
    which: it asks its peer to draw it again, to take the keys, and is told of
    the mouse and keys in Kalibre's own types, Key and Mouse.

    Key keeps JUCE's text for a key ("command + shift + Z", "cursor left",
    "F5", "numpad 3"), written and read as JUCE's KeyPress writes and reads
    it, so the keys the musician chose (Keys.json) read the same; and it
    matches another key as JUCE's does (letters whatever their case, a
    character typed matching a key with none). Its codes are Kalibre's own,
    the same on every system; the bridge turns JUCE's into them.

    No JUCE. The message thread only.
*/

#pragma once

#include "Draw.h"
#include "Text.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <optional>
#include <memory>
#include <vector>

namespace kf::gpu { class ViewDrawing; }

namespace kf::ui
{
// The modifier keys and mouse buttons down, as JUCE's ModifierKeys' flags (so
// they turn into each other unchanged). `command` is the Mac's Command key;
// on Windows and Linux it is Ctrl, as JUCE has it.
struct Modifiers
{
    enum : int
    {
        none = 0, shift = 1, ctrl = 2, alt = 4,
        leftButton = 16, rightButton = 32, middleButton = 64, back = 128, forward = 256,
       #if defined (__APPLE__)
        command = 8,
       #else
        command = ctrl,
       #endif
        allKeys = shift | ctrl | alt | command,
        allButtons = leftButton | rightButton | middleButton | back | forward,
    };
    int flags = 0;

    constexpr Modifiers() = default;
    constexpr Modifiers (int f) : flags (f) {}   // from the flags, as JUCE's ModifierKeys
    bool isShiftDown() const { return (flags & shift) != 0; }
    bool isCtrlDown() const { return (flags & ctrl) != 0; }
    bool isAltDown() const { return (flags & alt) != 0; }
    bool isCommandDown() const { return (flags & command) != 0; }
    bool isAnyKeyDown() const { return (flags & allKeys) != 0; }
    bool isAnyButtonDown() const { return (flags & allButtons) != 0; }
    bool isLeftButtonDown() const { return (flags & leftButton) != 0; }
    bool isRightButtonDown() const { return (flags & rightButton) != 0; }
    bool isMiddleButtonDown() const { return (flags & middleButton) != 0; }
    // A right-click, or on the Mac a Ctrl-click too: what opens a menu.
    bool isPopupMenu() const;
    Modifiers withoutButtons() const { return Modifiers (flags & ~allButtons); }
    Modifiers withOnlyButtons() const { return Modifiers (flags & allButtons); }
    bool operator== (const Modifiers&) const = default;
};

// A key pressed, with the modifiers held and the character it typed (if any).
class Key
{
public:
    // Kalibre's codes for the keys that type nothing. A key that types a
    // character has that character as its code (a letter in upper case).
    enum : int
    {
        space = ' ', escape = 0x1b, enter = 0x0d, tab = 9, backspace = 8, deleteForward = 0x7f,
        named = 0x110000,   // past Unicode: these are no character
        insert = named, up, down, left, right, pageUp, pageDown, home, end,
        play, stop, fastForward, rewind,
        F1 = named + 0x100,   // F1 to F35, one after another
        numberPad0 = named + 0x200,   // to numberPad9
        numberPadAdd = numberPad0 + 10, numberPadSubtract, numberPadMultiply, numberPadDivide,
        numberPadSeparator, numberPadDecimalPoint, numberPadEquals, numberPadDelete,
    };

    Key() = default;
    explicit Key (int code, Modifiers m = {}, char32_t character = 0) : keyCode (code), mods (m), text (character) {}

    int code() const { return keyCode; }
    Modifiers modifiers() const { return mods; }
    char32_t character() const { return text; }
    bool isValid() const { return keyCode != 0; }
    Key withoutCharacter() const { return Key (keyCode, mods.withoutButtons(), 0); }

    // As JUCE's KeyPress::operator==: the same modifiers; the same character,
    // or one of them without; the same code, or letters whatever their case.
    bool operator== (const Key&) const;
    bool operator!= (const Key& other) const { return ! (*this == other); }
    // A key with no modifiers held.
    bool operator== (int otherCode) const { return keyCode == otherCode && ! mods.isAnyKeyDown(); }

    // JUCE's text for it ("ctrl + shift + Z", "cursor up", "spacebar", "F5",
    // "numpad 3"), as JUCE's KeyPress::getTextDescription writes it on this
    // system ("option + command + " on the Mac, "alt + " elsewhere).
    String description() const;
    // Read back, as JUCE's KeyPress::createFromDescription reads it.
    static Key fromDescription (const String&);

private:
    int keyCode = 0;
    Modifiers mods;
    char32_t text = 0;
};

// The mouse, as a view is told of it: where, in the view's own place, and what's held.
struct Mouse
{
    draw::Point position;          // in the view, from its top left
    draw::Point screenPosition;    // on the screen
    draw::Point downPosition;      // where the button went down, in the view
    Modifiers mods;
    int clicks = 1;                // 2 for a double-click's second
    double time = 0;               // seconds, the system's clock
    double downTime = 0;
    bool movedSinceDown = false;   // dragged further than a click's few pixels
    enum class Source { mouse, touch, pen } source = Source::mouse;
    float pressure = 0;            // a pen's, 0 to 1; 0 when not known

    float x() const { return position.x; }
    float y() const { return position.y; }
    draw::Point offsetFromDown() const { return { position.x - downPosition.x, position.y - downPosition.y }; }
    bool isPopupMenu() const { return mods.isPopupMenu(); }
};

// A wheel or a trackpad's swipe.
struct Wheel
{
    float deltaX = 0, deltaY = 0;   // as JUCE's MouseWheelDetails: about 1 for a notch's worth
    bool reversed = false;          // the system's "natural" scrolling
    bool smooth = false;            // a trackpad's, not a wheel's notches
    bool inertial = false;          // still moving after the fingers left
};

// The mouse pointer over a view: one of the system's own, or a picture of
// Kalibre's (the tools' pencil, scissors...), its hot spot where it points.
struct Cursor
{
    enum class Kind { normal, crosshair, draggingHand, iBeam, leftRightResize, upDownResize, pointingHand, picture, bottomRightCornerResize };
    struct Picture
    {
        int width = 0, height = 0;          // in pixels
        std::vector<uint32_t> argb;         // premultiplied, as kf::gpu::Pixels
        float scale = 1;                    // pixels to a point
        int hotX = 0, hotY = 0;             // in points
    };
    Kind kind = Kind::normal;
    std::shared_ptr<const Picture> picture;   // for Kind::picture; the same picture is the same cursor

    Cursor() = default;
    Cursor (Kind k) : kind (k) {}
    explicit Cursor (std::shared_ptr<const Picture> p) : kind (Kind::picture), picture (std::move (p)) {}
    bool operator== (const Cursor& o) const { return kind == o.kind && picture == o.picture; }
};

// What a screen reader calls a view.
enum class Role
{
    none,           // nothing to say: a picture, a box of other things
    group, button, toggle, radio, slider, comboBox, text, textBox, list, listItem,
    tree, treeItem, table, scrollBar, menu, menuItem, image, window, dialog, label,
};

class View;
class Menu;
class Look;   // Controls.h

// How a list shown beside a view is laid out (a combo box's, JUCE's
// getOptionsForComboBoxPopupMenu): at least as wide, its items this high,
// one column, its chosen item seen and first under the keys.
struct MenuShape
{
    int minimumWidth = 0, itemHeight = 0, chosen = 0;
    bool oneColumn = false;
    bool atPointer = false;   // where the pointer is, not beside the view (a text box's menu)
};

// What carries a view on screen: JUCE's Component today, Kalibre's window later.
// How a box being typed into looks (a slider's value, a track's name): a
// text box of Kalibre's own shown by the carrier over the view, as JUCE's
// Label showed its editor (0197 layer 5).
struct TextEditStyle
{
    draw::Font font;
    std::optional<draw::Colour> text, background, outline, highlight;   // none: the look's for a text box
    int justify = 0;   // draw::Justify; 0: centred
    bool numbers = false;   // a keyboard for numbers, where the system has one
};

class Peer
{
public:
    virtual ~Peer() = default;
    // Named apart from a view's own (and JUCE's Component's), so one class can be both.
    virtual void placed() = 0;                          // its bounds changed
    virtual void shown() = 0;                           // shown or hidden
    virtual void redraw (draw::Rect) = 0;
    virtual void childAdded (View&, int index) = 0;
    virtual void childRemoved (View&) = 0;
    virtual void giveKeys() = 0;
    virtual bool holdsKeys() const = 0;
    virtual void dropKeys() {}
    virtual bool mouseHeld() const { return false; }   // a button down on the view (not its children)
    virtual void described() {}                         // its role, title or help changed
    virtual void flagsChanged() {}                      // opaque, wants keys, takes the mouse
    virtual void framesWanted() {}                      // the view's eachFrame was set or cleared
    virtual void cursorChanged() {}
    virtual bool onScreen() const { return true; }      // it and what holds it are showing (JUCE's isShowing)
    virtual float pixelScale() const { return 1.0f; }   // the screen's pixels a point where it shows (JUCE's peer's scale)
    // A box to type into over the whole view, its words all chosen (JUCE's
    // Label's editor): done with the words on Return or when the keys go
    // elsewhere, not on Escape. endTyping: closed, its words kept or not.
    virtual void startTyping (const String&, const TextEditStyle&, std::function<void (const String&)> done) { (void) done; }
    virtual void endTyping (bool discard) { (void) discard; }
    virtual bool typing() const { return false; }
    // A velocity drag's: the pointer hidden and free of the screen's edges
    // (JUCE's enableUnboundedMouseMovement); put back at a point in the view.
    virtual void setPointerUnbounded (bool) {}
    virtual bool pointerUnbounded() const { return false; }
    virtual void movePointerTo (draw::Point) {}
    // A menu beside the view, answered with the id chosen (0: none), never
    // after the view is gone; dismissMenus closes any menu showing.
    virtual void showMenu (const Menu&, const MenuShape&, std::function<void (int)> answer) { if (answer) answer (0); }
    virtual void dismissMenus() {}
    // What a screen reader says of the view's value changed (JUCE's valueChanged event).
    virtual void valueSaid() {}
    // A list's chosen rows changed, or what's in it (JUCE's rowSelectionChanged
    // and structureChanged events).
    virtual void rowsChosenSaid() {}
    virtual void structureSaid() {}
    // A text box's words, or what's chosen in them and its caret, changed;
    // and (typingChanged) whether it takes typing, so the system's typing
    // (accents held, other languages' input) knows where it goes. endComposing:
    // what the system was composing is dropped (the caret moved).
    virtual void textSaid() {}
    virtual void textChosenSaid() {}
    virtual void typingChanged() {}
    virtual void endComposing() {}
    // A drag begun from the view, carrying words, its picture these children's
    // (a list's rows) as JUCE's ListBox makes it, held at grabbedAt (in the
    // view). JUCE's DragAndDropContainer carries it, or a window of Kalibre's own.
    virtual void startDrag (const String& description, const std::vector<const View*>& pictured, draw::Point grabbedAt)
    {
        (void) description; (void) pictured; (void) grabbedAt;
    }
    // A drag carrying a picture drawn for it (`size` big: a clip's name on a
    // chip), held `offset` from the pointer, as JUCE's startDragging with an image.
    virtual void startDragOf (const String& description, std::shared_ptr<const draw::List> picture, draw::Point size, draw::Point offset)
    {
        (void) description; (void) picture; (void) size; (void) offset;
    }
};

// Something dragged within Kalibre's windows (JUCE's DragAndDropTarget::SourceDetails):
// its words, the view it came from, and where it is in the view it's over.
struct DragItem
{
    String description;
    View* source = nullptr;
    draw::Point at;
};

// A view that takes things dragged within Kalibre (JUCE's DragAndDropTarget):
// found under the pointer or among its parents, the first interested.
class DropTarget
{
public:
    virtual ~DropTarget() = default;
    virtual bool interestedInDrag (const DragItem&) = 0;
    virtual void dragEnter (const DragItem&) {}
    virtual void dragMove (const DragItem&) {}
    virtual void dragExit (const DragItem&) {}
    virtual void dropped (const DragItem&) = 0;
    // Whether the dragged thing's picture still shows over it.
    virtual bool drawDragPictureOver() { return true; }
};

// A view that takes files dragged in from the system (JUCE's FileDragAndDropTarget).
class FileDropTarget
{
public:
    virtual ~FileDropTarget() = default;
    virtual bool interestedInFiles (const std::vector<String>&) = 0;
    virtual void fileDragEnter (const std::vector<String>&, draw::Point) {}
    virtual void fileDragMove (const std::vector<String>&, draw::Point) {}
    virtual void fileDragExit (const std::vector<String>&) {}
    virtual void filesDropped (const std::vector<String>&, draw::Point) = 0;
};

class Motion;

class View
{
public:
    View();
    virtual ~View();
    View (const View&) = delete;
    View& operator= (const View&) = delete;

    // Its place in its parent, in points.
    void setBounds (draw::Rect);
    void setBounds (float x, float y, float w, float h) { setBounds (draw::Rect { x, y, w, h }); }
    draw::Rect bounds() const { return box; }
    draw::Rect localBounds() const { return { 0, 0, box.w, box.h }; }
    // JUCE's names, and JUCE's whole points, so a view's code moves across unchanged.
    int getWidth() const { return (int) box.w; }
    int getHeight() const { return (int) box.h; }
    void setSize (int w, int h) { setBounds (draw::Rect { box.x, box.y, (float) w, (float) h }); }
    // Drawn scaled and moved in its parent beyond its place (JUCE's setTransform,
    // 0199 layer 7, piece 6): drawn, found under the pointer, its points, its area in
    // the window and a native child in it all through it. Told as a move (JUCE's
    // sendMovedResizedMessages (false, false)): its watchers, and its parent's
    // childBoundsChanged.
    void setTransform (draw::Transform);
    draw::Transform getTransform() const { return turned; }
    bool isTransformed() const { return ! turned.isIdentity(); }
    // Its place in its parent through its transform (JUCE's getBoundsInParent: a
    // transformed place is the smallest whole one around it).
    draw::Rect boundsInParent() const
    {
        if (turned.isIdentity()) return box;
        const auto r = turned.apply (box);
        const float x = std::floor (r.x), y = std::floor (r.y);
        return { x, y, std::ceil (r.right()) - x, std::ceil (r.bottom()) - y };
    }

    // Virtual, as JUCE's: a scroll bar keeps its own say (asked for, and only when there's somewhere to go).
    virtual void setVisible (bool);
    bool isVisible() const { return visible; }
    // Visible, its parents too, and carried on screen (JUCE's isShowing): what's hidden needn't keep up.
    bool isShowing() const;
    // The screen's pixels a point where it's shown (2 on a Retina screen): 1 where it isn't.
    float pixelScale() const;
    // Every point of it drawn, nothing behind seen through.
    void setOpaque (bool o) { opaque = o; if (carrier != nullptr) carrier->flagsChanged(); }
    bool isOpaque() const { return opaque; }
    // Takes the keys when clicked, and Tab comes to it.
    void setWantsKeyboardFocus (bool w) { wantsKeys = w; if (carrier != nullptr) carrier->flagsChanged(); }
    bool getWantsKeyboardFocus() const { return wantsKeys; }
    // Mouse over it goes to it (and its children), or passes through to what's behind.
    void setInterceptsMouseClicks (bool self, bool children)
    {
        mouseSelf = self;
        mouseChildren = children;
        if (carrier != nullptr) carrier->flagsChanged();
    }
    bool takesMouse() const { return mouseSelf; }
    bool childrenTakeMouse() const { return mouseChildren; }
    // A click takes the keys (when it wants them); a button's doesn't (Tab still comes to it).
    void setMouseClickGrabsKeyboardFocus (bool g) { clickKeys = g; if (carrier != nullptr) carrier->flagsChanged(); }
    bool getMouseClickGrabsKeyboardFocus() const { return clickKeys; }
    // A click outside the view takes the keys from it even when nothing clicked takes them: for
    // a view that keeps keys the window has a use for too (a JSFX's own Command+Z, 0251).
    void setClickOutsideTakesKeys (bool t) { outsideTakesKeys = t; }
    bool getClickOutsideTakesKeys() const { return outsideTakesKeys; }
    // Greyed: it, and what it holds, takes no clicks or keys (JUCE's setEnabled).
    void setEnabled (bool);
    bool isEnabled() const;   // its own and every parent's
    bool isEnabledItself() const { return enabled; }
    // How the keys last came to it (in focusGained): Tab, a click, or asked for.
    enum class Focus { asked, mouse, tab };
    Focus focusCause() const { return cause; }
    void setFocusCause (Focus f) { cause = f; }   // by what carries it, before focusGained

    void add (View&, int index = -1);   // a child, in front of those before it
    // Kept in front of its brothers and sisters that aren't (JUCE's setAlwaysOnTop): one
    // added later goes behind it. Turned on, it comes to the front.
    void setAlwaysOnTop (bool);
    bool isAlwaysOnTop() const { return onTop; }
    // Told when it's moved or resized, after it and its parent are (JUCE's
    // ComponentListener::componentMovedOrResized), and as it's deleted, while it's still
    // in its parent (componentBeingDeleted: what's its own is gone by then, as in JUCE's).
    // Not owned; removed before the watcher goes.
    struct Watcher
    {
        virtual ~Watcher() = default;
        virtual void viewMovedOrResized (View&, bool wasMoved, bool wasResized) = 0;
        virtual void viewBeingDeleted (View&) {}
    };
    void addWatcher (Watcher*);
    void removeWatcher (Watcher*);
    void remove (View&);
    View* parent() const { return up; }
    const std::vector<View*>& children() const { return kids; }

    // Drawn again, soon, on the message thread: all of it, or a part.
    void repaint();
    void repaint (draw::Rect);
    void repaint (int x, int y, int w, int h) { repaint (draw::Rect { (float) x, (float) y, (float) w, (float) h }); }
    void grabKeyboardFocus();
    bool isMouseButtonDown() const { return carrier != nullptr && carrier->mouseHeld(); }
    void giveAwayKeyboardFocus() { if (carrier != nullptr) carrier->dropKeys(); }
    bool hasKeyboardFocus() const;

    // What a screen reader says: its role, its name, what it is (its description),
    // and a tip (help), as JUCE's title, description and help text.
    void describe (Role r, const String& title, const String& description = {});
    void setHelp (const String&);
    Role role() const { return what; }
    const String& title() const { return name; }
    const String& description() const { return about; }
    const String& help() const { return more; }
    // How it and what it holds look, in place of the app's (JUCE's
    // Component::setLookAndFeel): controls ask the nearest view up from them
    // that has one (kf::ui::lookFor), else the app's. Not owned; none: its
    // parent's. Each view it holds is told (themeChanged) and drawn again.
    void setLook (Look*);
    Look* getLook() const { return ownLook; }
    // The tip shown when the pointer rests on it (JUCE's tooltip; its own, not its children's).
    void setTooltip (const String& t) { tip = t; }
    virtual String getTooltip() const { return tip; }
    // The name and tip a screen reader says now (a list's row asks its list each time).
    virtual String heardTitle() const { return name; }
    virtual String heardHelp() const { return more; }

    // Heavy to draw (a piano roll full of notes, the meters): drawn on the graphics
    // card when that's quicker than by the processor (0196). What carries it decides.
    void setDrawnOnCard (bool on) { card = on; }
    bool isDrawnOnCard() const { return card; }
    // Its drawing on the card, kept by the window that draws it: under its children,
    // and over them (paintOver). Made when first asked (0199 layer 7, piece 8).
    gpu::ViewDrawing& cardDrawing (bool over = false);

    // The pointer over it (JUCE's names).
    void setMouseCursor (const Cursor&);
    const Cursor& getMouseCursor() const { return pointer; }

    // Called on each refresh of the screen while the view is on one (JUCE's
    // VBlankAttachment): a playhead drawn where it is. Empty: none.
    void onEachFrame (std::function<void()>);
    const std::function<void()>& eachFrame() const { return frame; }
    // A number of its that's moving (Motion.h, 0207): on the same frames, only while it moves.
    void moves (Motion&, bool);
    bool wantsFrames() const { return frame != nullptr || ! moving.empty(); }
    void frameNow();   // a refresh of the screen: eachFrame, and each number on its way

    // Whether its controls fade from one state to another (0207): its own say, or its nearest
    // parent's that has one. Off until asked for: a panel at a time.
    void setLively (bool on) { lively = on ? 1 : 0; }
    bool isLively() const { for (auto* v = this; v != nullptr; v = v->up) if (v->lively >= 0) return v->lively == 1; return false; }

    // Drawn, onto any canvas: the view's own place, its top left at 0, 0.
    virtual void paint (draw::Canvas&) {}
    // What's drawn over its children.
    virtual void paintOver (draw::Canvas&) {}
    virtual void resized() {}
    virtual void visibilityChanged() {}
    // It, or a view holding it, was added to a parent or taken out (JUCE's
    // parentHierarchyChanged, told to it and then to each it holds, the last first),
    // or its window was made: what waits to be in a window can look now
    // (kf::ui::Window::holding). Told once when it's kept on top or not, as JUCE's
    // setAlwaysOnTop tells it (brought to the front isn't told apart).
    virtual void parentHierarchyChanged() {}
    // A child moved or was resized (JUCE's childBoundsChanged): a scroll view's content.
    virtual void childBoundsChanged (View&) {}
    // The colours changed (another theme): what keeps a colour of its own takes the new one.
    virtual void themeChanged() {}

    virtual void mouseMove (const Mouse&) {}
    virtual void mouseEnter (const Mouse&) {}
    virtual void mouseExit (const Mouse&) {}
    virtual void mouseDown (const Mouse&) {}
    virtual void mouseDrag (const Mouse&) {}
    virtual void mouseUp (const Mouse&) {}
    virtual void mouseDoubleClick (const Mouse&) {}
    // A wheel the view doesn't use goes on to its parent, as JUCE's (what scrolls
    // it, a view or JUCE's Viewport): one that uses only some calls passWheelOn().
    virtual void mouseWheel (const Mouse&, const Wheel&) { passWheelOn(); }
    void passWheelOn() { wheelPassed = true; }
    bool wheelPassedOn (bool reset) { const bool was = wheelPassed; if (reset) wheelPassed = false; return was; }
    virtual void mouseMagnify (const Mouse&, float scale) { (void) scale; }   // a trackpad's pinch
    // True if the key was this view's; false passes it to the parent.
    virtual bool keyPressed (const Key&) { return false; }
    // A key went down or up (a modifier too), as JUCE's keyStateChanged: to the view
    // with the keys, then its parents, until one says it was its. Ask isHeldNow which.
    virtual bool keyStateChanged (bool isKeyDown) { (void) isKeyDown; return false; }
    virtual void focusGained() {}
    virtual void focusLost() {}
    virtual void enablementChanged() {}
    // A screen reader's tick: none (it can't be ticked), or ticked or not (a toggle).
    // A number a screen reader reads and sets (a slider's): none for most views.
    struct Number { double value = 0, minimum = 0, maximum = 1, step = 0; String text; };
    virtual std::optional<Number> number() const { return std::nullopt; }
    virtual void setNumber (double) {}
    virtual void setNumberText (const String&) {}
    virtual int tickState() const { return -1; }   // -1 none, 0 not, 1 ticked
    // Words a screen reader reads as the value and can't change (a combo box's choice).
    virtual std::optional<String> spokenValue() const { return std::nullopt; }
    // Opens to show more (a combo box's list): -1 not, 0 shut, 1 open.
    virtual int expandedState() const { return -1; }
    // What a screen reader's "toggle" does; false if nothing.
    virtual bool toggle() { return false; }
    // What a screen reader's "press" does (a button's click); false if nothing.
    virtual bool activate() { return false; }
    // A list, as a screen reader finds its rows (JUCE's table interface): how
    // many (-1: not a list), a row's view while it's on screen, a view's row,
    // and a row scrolled to.
    virtual int listRowCount() const { return -1; }
    virtual View* listRowView (int) const { return nullptr; }
    virtual int listRowOf (const View&) const { return -1; }
    virtual void showListRow (int) {}
    // One of a list's rows: -1 not one; 0 can be chosen, 1 chosen; whether
    // several can be; not heard at all (a spare row past the end); what a
    // screen reader's "focus" does (chooses it).
    virtual int chosenState() const { return -1; }
    virtual bool choosesSeveral() const { return false; }
    virtual bool unheard() const { return false; }
    virtual bool focusAction() { return false; }

    // Whether a point (in its own place) is part of it, for the mouse.
    virtual bool hitTest (draw::Point p) const { return p.x >= 0 && p.y >= 0 && p.x < box.w && p.y < box.h; }

    // The carrier. Set by whoever puts the view on screen; a child's is made
    // by its parent's peer when it's added.
    Peer* peer() const { return carrier; }
    void setPeer (Peer* p) { carrier = p; }

private:
    draw::Rect box;
    draw::Transform turned;
    bool visible = true, opaque = false, wantsKeys = false, mouseSelf = true, mouseChildren = true, card = false, onTop = false;
    std::shared_ptr<gpu::ViewDrawing> onCard[2];   // cardDrawing's, under and over
    bool reordering = false;   // brought to the front: taken out and put back, not told
    friend class Window;
public:
    // Tells it and each it holds that its parents changed (parentHierarchyChanged), for
    // what carries a view (JUCE's carrier, put on the desktop or in a JUCE part) to say so.
    void hierarchyChanged();
private:
    std::vector<Watcher*> watchers;
    bool wheelPassed = false;
    bool enabled = true, clickKeys = true;
    bool outsideTakesKeys = false;
    Focus cause = Focus::asked;
    View* up = nullptr;
    std::vector<View*> kids;
    Peer* carrier = nullptr;
    Look* ownLook = nullptr;
    Role what = Role::none;
    String name, about, more, tip;
    std::function<void()> frame;
    std::vector<Motion*> moving;
    int lively = -1;   // -1: as its parent
    Cursor pointer;
};

// What a box typed into says to the system's typing (accents held, other
// languages' input, dictation) and to a screen reader: JUCE's TextInputTarget
// and AccessibilityTextInterface, in Kalibre's words (0197, layer 5). Places
// count characters; areas are in the view's own place.
class TextInput
{
public:
    virtual ~TextInput() = default;
    struct Range
    {
        int start = 0, end = 0;
        int length() const { return end - start; }
        bool isEmpty() const { return end <= start; }
        bool operator== (const Range&) const = default;
    };
    virtual bool takesTyping() const = 0;   // not read-only: the system's typing comes here (JUCE's isTextInputActive)
    virtual bool readOnly() const = 0;
    virtual bool hidesText() const { return false; }   // a password's
    virtual bool numbersKeyboard() const { return false; }
    virtual Range chosenText() const = 0;
    virtual void chooseText (Range) = 0;
    virtual String textIn (Range) const = 0;
    virtual void type (const String&) = 0;   // in place of what's chosen, at the caret
    virtual void setAllText (const String&) = 0;   // a screen reader's
    virtual int caretIndex() const = 0;
    virtual int characterCount() const = 0;
    virtual draw::Rect caretArea (int index) const = 0;
    virtual int indexAt (draw::Point) const = 0;
    virtual std::vector<draw::Rect> textAreas (Range) const = 0;
    virtual void underline (std::vector<Range>) = 0;   // what the system is composing
};

// The clipboard's words: the one the app set, or without one a clipboard of
// Kalibre's own, in the program alone (the framework's tests).
struct Clipboard
{
    virtual ~Clipboard() = default;
    virtual void copyText (const String&) = 0;
    virtual String text() = 0;
};
void setClipboard (Clipboard*);   // the app's; nullptr: Kalibre's own
Clipboard& clipboard();
// The system's own (0199 layer 7, piece 6, step 11), as JUCE's SystemClipboard
// used it: the Mac's general pasteboard (ClipboardMac.mm), Windows' clipboard
// as UTF-16, X11's CLIPBOARD selection then PRIMARY (WindowLinux.cpp: a window
// of no size holds both, and answers other programs' asking while Kalibre's
// messages are read; another's read waits up to 200 ms). Not used by itself:
// the app sets it (setClipboard (&systemClipboard())). Where a system has none
// (Linux without X11's headers), a clipboard of Kalibre's own.
Clipboard& systemClipboard();

// A view the system draws itself: a native child (a plug-in's own view, or
// JUCE's part while there are some) placed by a window of Kalibre's own over
// where the view is (0197 layer 7). Told its native parent (an NSView, an
// HWND, an X11 window), its place in the window and whether it shows, each
// time one of them changes; a null parent when it's taken out of the window
// or the window has no system. In JUCE's windows JUCE places it as before.
class Hosted : public View
{
public:
    virtual void hostIn (void* nativeParent, draw::Rect inWindow, bool showing) = 0;
    // The part of it that shows, in the window's places (every view holding it cuts
    // it, as it cuts what's drawn: the rack's edge), and how much it's shrunk (every
    // transform over it): told before hostIn, whenever either changes (0199 layer 7,
    // piece 6, as the rack's PluginClip did for a plug-in's window, 0058).
    virtual void cutTo (draw::Rect shown, float scale) { (void) shown; (void) scale; }
};

// The modifier keys and mouse buttons held now: what a window of Kalibre's
// own was last told with an event, or a source set from outside when it was
// the one told last (0199 layer 7, piece 6, step 11: a window knows only its
// own events, so a Shift-click had read another's stale answer). Kalibre sets
// no source now; the tests do.
Modifiers modifiersNow();
void setModifiersSource (std::function<Modifiers()>);   // none: Kalibre's own windows'
void noteModifiers (Modifiers);   // from a window of Kalibre's own
void modifiersToldBy (bool source);   // true: the source's view was told of the mouse or a key

// Whether a key is held now with just its modifiers (0199 layer 4), as the
// window that last told of a key knows it: one of Kalibre's own (its system's
// key events: a letter whatever its case; every key forgotten when a modifier
// changes on the Mac or the window gives up the keys), or a source set from
// outside (its own answer).
bool isHeldNow (const Key&);
void setKeysHeldSource (std::function<bool (const Key&)>);   // for windows not Kalibre's own
void noteKeyHeld (int code, bool down, Modifiers);   // from a window of Kalibre's own (a code of 0: modifiers only)
void forgetKeysHeld (Modifiers);
void keysToldBy (bool source);

} // namespace kf::ui
