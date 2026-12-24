/*
    kf::ui controls - Kalibre's own buttons, toggles, sliders, lists and the
    rest (stage 5b, layer 4, decision 0197). docs/framework/ui.md explains them.

    Each is a kf::ui::View with the rules musicians' software has long had
    for the same control (when a click counts, what Return and Space do, what
    a radio group turns off), so what Kalibre's code and the musician's hands
    expect stays the same; a screen reader hears each by its role.

    How each looks is the app's (its theme), through a Look: kf doesn't know
    Kalibre's colours. With no Look set, controls draw plainly (tests).

    The message thread only.
*/

#pragma once

#include "Draw.h"
#include "Menu.h"
#include "Messages.h"
#include "Ui.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace kf::ui
{
class Button;
class TickBox;
class Slider;
class ComboBox;
class Label;
class ScrollBar;
class TextBox;

// How controls look and measure: the app's theme.
// How a question's window looks (kf::ui::QuestionView, 0197 layer 6): its sizes, the
// look's colours. The fonts' heights two ways: as the sizing sums take them, and as
// points (to draw).
struct QuestionStyle
{
    draw::Font title { 15.3f, true }, message { 13.6f }, label { 10.2f };
    float titleHeight = 18, messageHeight = 16, labelHeight = 12;
    draw::Colour background { 0xff323e44u }, text { 0xffffffffu }, outline { 0xff66737au }, fieldOutline { 0xff66737au };
    float buttonHeight = 40;
};

class Look
{
public:
    virtual ~Look() = default;
    // A button, over: the pointer over it; down: held (or flashed by triggerClick).
    virtual void drawButton (draw::Canvas&, const Button&, bool over, bool down) = 0;
    // The width a button's words need at this height.
    virtual float buttonWidth (const Button&, float height) = 0;
    // A tick box and its words.
    virtual void drawTickBox (draw::Canvas&, const TickBox&, bool over, bool down) = 0;
    // A slider's track and thumb, pos the thumb's place in points along the
    // area (across for a horizontal one, down for a vertical); or a knob, pos
    // 0 to 1 from its start angle to its end (radians, clockwise from 12).
    virtual void drawLinearSlider (draw::Canvas&, const Slider&, draw::Rect area, float pos) = 0;
    virtual void drawRotarySlider (draw::Canvas&, const Slider&, draw::Rect area, float pos, float startAngle, float endAngle) = 0;
    // A slider's value, in its box (the box's own canvas), and how it looks typed into.
    virtual void drawSliderValue (draw::Canvas&, const Slider&, draw::Rect box, const String&) = 0;
    virtual TextEditStyle sliderTyping (const Slider&) = 0;
    // How far a linear slider's track stops short of its ends (the thumb's radius).
    virtual int sliderThumbRadius (const Slider&);
    // A combo box, down: held; its words' place in it and its words there (as a
    // label draws them), faint when nothing is chosen (its words for that). Its list's items are
    // as high as that place.
    virtual void drawComboBox (draw::Canvas&, const ComboBox&, bool down) = 0;
    virtual draw::Rect comboBoxTextArea (const ComboBox& b) { return comboBoxTextAreaPlain (b); }
    static draw::Rect comboBoxTextAreaPlain (const ComboBox&);
    virtual void drawComboBoxText (draw::Canvas&, const ComboBox&, draw::Rect area, const String&, bool nothingChosen) = 0;
    // A label's words, its colours where it has none of its own.
    virtual void drawLabel (draw::Canvas&, const Label&) = 0;
    // A scroll bar: its track (area) and its thumb (start and size along it, 0: none).
    virtual void drawScrollbar (draw::Canvas&, const ScrollBar&, draw::Rect area, bool vertical, int thumbStart, int thumbSize, bool over, bool down) = 0;
    // A thumb at least twice the bar's width; a scroll view's bars 18 wide.
    virtual int minimumScrollbarThumbSize (const ScrollBar&);
    virtual int defaultScrollbarWidth() { return 18; }
    // A list's ground and outline where it has none of its own: white, black.
    virtual draw::Colour listBackground() { return draw::Colour (0xffffffffu); }
    virtual draw::Colour listOutline() { return draw::Colour (0xff000000u); }
    // A text box's ground and outline (plain ones at first), and its font and
    // colours where it has none of its own.
    virtual void drawTextBoxBackground (draw::Canvas&, const TextBox&);
    virtual void drawTextBoxOutline (draw::Canvas&, const TextBox&);
    virtual draw::Font textBoxFont() { return draw::Font { 10.5f }; }
    struct TextBoxColours
    {
        draw::Colour background { 0xffffffffu }, text { 0xff000000u }, outline { 0x00000000u }, focusedOutline { 0x00000000u },
                     highlight { 0x401111eeu }, highlightedText { 0xff000000u }, caret { 0xff000000u }, shadow { 0x38000000u };
    };
    virtual TextBoxColours textBoxColours() { return {}; }
    // The tip shown when the pointer rests on a view (a window of Kalibre's own,
    // 0197 layer 6): its size for these words (each line its own), and drawn.
    virtual QuestionStyle questionStyle() { return {}; }
    virtual draw::Point tipSize (const String&);
    virtual void drawTip (draw::Canvas&, const String&, draw::Rect area);
    // A menu Kalibre draws itself (0199 layer 5): an item's size for its words (with its keys, "words   keys"),
    // a separator's, at this standard height (0: its own); a heading's; the
    // border inside the window and the gap between columns; and each drawn, its
    // area in the menu's window (plainly by default).
    virtual draw::Point menuItemSize (const String& measured, bool separator, int standardHeight);
    virtual draw::Point menuHeaderSize (const String&);
    virtual int menuBorder() { return 2; }
    virtual int menuColumnGap() { return 0; }
    virtual void drawMenuBackground (draw::Canvas&, float width, float height);
    virtual void drawMenuItem (draw::Canvas&, draw::Rect area, const Menu::Item&, bool highlighted, bool hasSubMenu);
    virtual void drawMenuHeader (draw::Canvas&, draw::Rect area, const String&);
    virtual void drawMenuColumnGap (draw::Canvas&, draw::Rect) {}
    virtual void drawMenuScrollArrow (draw::Canvas&, draw::Rect area, bool up);
    // The menu bar along a window's top (Windows' and Linux's; the Mac's is its
    // own): a name's width at the bar's height (its words' width and the bar's
    // height, plainly), the bar
    // behind the names (the pointer over it, or a menu open), and each name, the
    // one under the pointer and the one whose menu is open.
    virtual int menuBarItemWidth (const String& name, int barHeight);
    virtual void drawMenuBarBackground (draw::Canvas&, float width, float height, bool overBar);
    virtual void drawMenuBarItem (draw::Canvas&, float width, float height, int index, const String& name, bool over, bool open, bool overBar);
    // Kalibre's drawn Open and Save panel (FileBrowser.h; Linux with neither kdialog
    // nor zenity, 0199 layer 7): a row of the folder's list (its name, and for a file its size
    // and when it changed, beside them when the row's wide enough), the up
    // button's arrow, and the panel's title and instructions at its top, with
    // their height at a width.
    virtual void drawFileBrowserRow (draw::Canvas& c, float width, float height, const String& filename, const String& size,
                                     const String& time, bool isDirectory, bool chosen)
    {
        drawFileBrowserRowPlain (c, width, height, filename, size, time, isDirectory, chosen);
    }
    static void drawFileBrowserRowPlain (draw::Canvas&, float width, float height, const String& filename, const String& size,
                                         const String& time, bool isDirectory, bool chosen, draw::Colour highlight = draw::Colour (0x401111eeu),
                                         draw::Colour text = draw::Colour (0xff000000u), draw::Colour dim = draw::Colour (0xff555555u),
                                         draw::Colour icon = draw::Colour (0xff000000u));
    virtual draw::Colour fileBrowserArrow() { return draw::Colour (0x66000000u); }
    virtual void drawFileChooserHeader (draw::Canvas& c, draw::Rect area, const String& title, const String& instructions)
    {
        drawFileChooserHeaderPlain (c, area, title, instructions);
    }
    static void drawFileChooserHeaderPlain (draw::Canvas&, draw::Rect area, const String& title, const String& instructions,
                                            draw::Colour text = draw::Colour (0xff000000u));
    // The panel's ground: a question's.
    virtual draw::Colour fileChooserBackground() { return questionStyle().background; }
    virtual float fileChooserHeaderHeight (const String& title, const String& instructions, float width)
    {
        return fileChooserHeaderHeightPlain (title, instructions, width);
    }
    static float fileChooserHeaderHeightPlain (const String& title, const String& instructions, float width);
    // The corner a panel is resized by (kf::ui::ResizableCorner), plainly light and
    // dark grey stripes.
    virtual void drawCornerResizer (draw::Canvas& c, float w, float h, bool over, bool dragging)
    {
        drawCornerResizerPlain (c, w, h, over, dragging);
    }
    static void drawCornerResizerPlain (draw::Canvas&, float w, float h, bool over, bool dragging);
    // A tree (TreeView.h): how far a row's indented for each level (plainly 20),
    // whether lines join the rows (no), its colours (all clear), and a group's open
    // button, the pointer over it or not (a triangle, pointing down when open).
    virtual int treeIndent() { return 20; }
    virtual bool treeLinesDrawn() { return false; }
    struct TreeColours
    {
        draw::Colour background { 0u }, selected { 0u }, lines { 0u }, odd { 0u }, even { 0u };
    };
    virtual TreeColours treeColours() { return {}; }
    virtual void drawTreeOpenButton (draw::Canvas& c, draw::Rect area, draw::Colour background, bool open, bool over)
    {
        drawTreeOpenButtonPlain (c, area, background, open, over);
    }
    static void drawTreeOpenButtonPlain (draw::Canvas&, draw::Rect area, draw::Colour background, bool open, bool over);
};
void setLook (Look*);   // the app's; nullptr: plain
Look* look();
// The look a view is drawn with: its own (View::setLook), else the nearest
// view's up from it that has one, else the app's.
Look* lookFor (const View&);

// A button: words, clicked by the mouse, Return, or a screen reader. It can
// stay on when clicked (a toggle) or be one of a group of which only one is
// on (a radio group: its siblings with the same number).
class Button : public View
{
public:
    explicit Button (const String& text = {});
    ~Button() override;

    void setButtonText (const String&);
    const String& getButtonText() const { return words; }

    // Clicked: what it does. onStateChange: it went on or off.
    std::function<void()> onClick, onStateChange;
    // What's tied to it (a device's setting) hears a click first.
    std::function<void()> clickHeard;

    // Clicking turns it on and off (or, in a group, on).
    void setClickingTogglesState (bool);
    bool getClickingTogglesState() const { return clickToggles; }
    // Its siblings with the same number: one on at a time. 0: none.
    void setRadioGroupId (int, bool notify = false);
    int getRadioGroupId() const { return group; }
    bool isToggleable() const { return clickToggles || group != 0; }

    // On or off; notify: as though clicked (onClick, then onStateChange).
    void setToggleState (bool on, bool notify);
    bool getToggleState() const { return on; }

    // Clicked soon after (on the message thread, after what's already queued),
    // shown held for a moment; nothing if greyed.
    void triggerClick();
    // Clicked now, as the mouse does it.
    void click();

    // The pointer over it; held down.
    bool isOver() const { return over; }
    bool isDown() const { return down || flashing; }
    // How far into each state it's drawn, 0 to 1 (0207): on its way there in a lively view
    // (View::setLively), else there already.
    struct Shown { float over = 0, down = 0, on = 0; };
    Shown shown() const;
    // Drawn without a ground of its own: what's behind it shows which of its group is on.
    bool flat = false;

    // The edges it shares with a button beside it, which a look may draw square
    // (these flags, together).
    enum ConnectedEdgeFlags { ConnectedOnLeft = 1, ConnectedOnRight = 2, ConnectedOnTop = 4, ConnectedOnBottom = 8 };
    void setConnectedEdges (int flags) { if (connected != flags) { connected = flags; repaint(); } }
    int getConnectedEdgeFlags() const noexcept { return connected; }
    bool isConnectedOnLeft() const noexcept { return (connected & ConnectedOnLeft) != 0; }
    bool isConnectedOnRight() const noexcept { return (connected & ConnectedOnRight) != 0; }
    bool isConnectedOnTop() const noexcept { return (connected & ConnectedOnTop) != 0; }
    bool isConnectedOnBottom() const noexcept { return (connected & ConnectedOnBottom) != 0; }

    // Its own colours, for the Look: when on (an armed track's), and a second
    // "on" filling its right half (armed for audio and MIDI).
    std::optional<draw::Colour> onFill, onFillRight;
    void setOnColours (std::optional<draw::Colour> left, std::optional<draw::Colour> right = {});

    // Keys: Return clicks it; Kalibre's own buttons add their own.
    bool keyPressed (const Key&) override;

    void paint (draw::Canvas&) override;
    void mouseEnter (const Mouse&) override;
    void mouseExit (const Mouse&) override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }
    void enablementChanged() override;
    void visibilityChanged() override;
    bool activate() override;
    int tickState() const override { return isToggleable() ? (on ? 1 : 0) : -1; }
    bool toggle() override;

    // What a screen reader says: its name (its words if none given) and what it is.
    void setTitle (const String&);
    void setDescription (const String&);

    // The width its words need at this height (the Look's measure).
    float idealWidth (float height);

protected:
    Role ownRole = Role::button;   // what a screen reader calls it outside a radio group
    void describeAgain();

private:
    struct Fades;
    std::unique_ptr<Fades> fades;   // once it's been drawn in a lively view
    void fade();                    // a state changed: on its way, and drawn again
    String words, givenTitle, givenDescription;
    bool on = false, clickToggles = false, over = false, down = false, flashing = false;
    int group = 0;
    std::shared_ptr<bool> alive;   // for what's posted (triggerClick, the flash)
    int connected = 0;

    void clicked();   // toggled if it toggles, else sendClick
    void sendClick();
    void turnOffOthers (bool notify);
};

// A tick and its words beside it: a click ticks it and
// unticks it; a screen reader hears a toggle.
class TickBox : public Button
{
public:
    explicit TickBox (const String& text = {});
    void paint (draw::Canvas&) override;
};

// Words in a box: in its font, placed by its justification inside its border
// (1, 5, 1, 5), squeezed to fit (draw::fitText); greyed with what holds it.
// A screen reader hears a label, its words as its name and value; an
// editable one a text box, pressed to type into it.
class Label : public View
{
public:
    explicit Label (const String& text = {});

    void setText (const String&);
    const String& getText() const { return words; }
    void setFont (draw::Font f) { font = f; repaint(); }
    draw::Font getFont() const { return font; }
    void setJustificationType (int j) { justify = j; repaint(); }
    int getJustificationType() const { return justify; }
    struct Border { int top = 1, left = 5, bottom = 1, right = 5; };
    void setBorderSize (Border b) { border = b; repaint(); }
    Border getBorderSize() const { return border; }
    void setMinimumHorizontalScale (float s) { minScale = s; repaint(); }
    float getMinimumHorizontalScale() const { return minScale; }
    // Its own colours; none: the look's.
    void setTextColour (std::optional<draw::Colour> c) { textColour = c; repaint(); }
    void setBackgroundColour (std::optional<draw::Colour> c) { backColour = c; repaint(); }
    void setOutlineColour (std::optional<draw::Colour> c) { lineColour = c; repaint(); }
    std::optional<draw::Colour> getTextColour() const { return textColour; }
    std::optional<draw::Colour> getBackgroundColour() const { return backColour; }
    std::optional<draw::Colour> getOutlineColour() const { return lineColour; }
    // The words' place, inside its border.
    draw::Rect textArea() const;

    // Typed into, when editable: on a click or a double-click as
    // asked, or showEditor(); a text box over it, its words all chosen; its
    // words changed (and onTextChange told, if they differ) on Return or when
    // the keys go elsewhere, not on Escape (0197 layer 5).
    void setEditable (bool onSingleClick, bool onDoubleClick = false);
    bool isEditable() const { return editSingle || editDouble; }
    bool activate() override;   // a screen reader's press: its box, if editable
    void showEditor();
    void hideEditor (bool discard);
    bool isBeingEdited() const;
    std::function<void()> onTextChange;

    void paint (draw::Canvas&) override;
    void enablementChanged() override { repaint(); }
    void mouseUp (const Mouse&) override;
    void mouseDoubleClick (const Mouse&) override;
    std::optional<String> spokenValue() const override { return words; }

private:
    void describeAgain();
    String words;
    bool editSingle = false, editDouble = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    draw::Font font { 15.0f };   // a label's own
    int justify = draw::Justify::centredLeft;
    Border border;
    float minScale = 0;
    std::optional<draw::Colour> textColour, backColour, lineColour;

public:
    ~Label() override { *alive = false; }
};

// A scroll bar (without arrow buttons, which Kalibre's look never shows): a range and the part of it seen; the
// thumb dragged, a click beside it a page that way (again and again while
// held), the wheel ten steps a notch, the arrow, page, Home and End keys.
// Hidden while all of the range is seen (unless asked not to). A move is
// told a moment later (once, however many), at once, or not. A screen
// reader hears a scroll bar and can move it.
class ScrollBar : public View, private AsyncUpdater, private Timer
{
public:
    enum class Notify { none, sync, async };
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void scrollBarMoved (ScrollBar*, double newRangeStart) = 0;
    };

    explicit ScrollBar (bool vertical);
    ~ScrollBar() override;

    bool isVertical() const { return vertical; }
    void setOrientation (bool vertical);
    void setRangeLimits (double minimum, double maximum, Notify = Notify::async);
    double getMinimumRangeLimit() const { return totalStart; }
    double getMaximumRangeLimit() const { return totalEnd; }
    bool setCurrentRange (double start, double size, Notify = Notify::async);
    void setCurrentRangeStart (double, Notify = Notify::async);
    double getCurrentRangeStart() const { return seenStart; }
    double getCurrentRangeSize() const { return seenEnd - seenStart; }
    void setSingleStepSize (double s) { singleStep = s; }
    double getSingleStepSize() const { return singleStep; }
    bool moveScrollbarInSteps (int, Notify = Notify::async);
    bool moveScrollbarInPages (int, Notify = Notify::async);
    bool scrollToTop (Notify = Notify::async);
    bool scrollToBottom (Notify = Notify::async);
    void setAutoHide (bool);
    bool autoHides() const { return autohides; }
    // Asked to show (shown only when there's somewhere to go, unless it doesn't hide).
    void setVisible (bool) override;
    void addListener (Listener* l) { listeners.push_back (l); }
    void removeListener (Listener*);
    // A move not yet told, told now.
    void tellNow() { handleUpdateNowIfNeeded(); }
    int thumbStartPosition() const { return thumbStart; }
    int thumbLength() const { return thumbSize; }
    bool isOver() const { return over; }

    void paint (draw::Canvas&) override;
    void resized() override;
    void mouseEnter (const Mouse&) override { over = true; repaint(); }
    void mouseExit (const Mouse&) override { over = false; repaint(); }
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseWheel (const Mouse&, const Wheel&) override;
    bool keyPressed (const Key&) override;
    std::optional<Number> number() const override;
    void setNumber (double v) override { setCurrentRangeStart (v); }

private:
    bool vertical, isDraggingThumb = false, autohides = true, userVisible = false, over = false, held = false;
    double totalStart = 0, totalEnd = 1, seenStart = 0, seenEnd = 1, singleStep = 0.1, dragStartRange = 0;
    int thumbAreaStart = 0, thumbAreaSize = 0, thumbStart = 0, thumbSize = 0, dragStartMousePos = 0, lastMousePos = 0;
    std::vector<Listener*> listeners;

    bool setRange (double start, double end, Notify);
    bool shouldShow() const;
    void updateThumbPosition();
    void handleAsyncUpdate() override;
    void timerCallback() override;
};

// A view seen through a window onto it, scrolled: its scroll bars shown when needed, the wheel (14 points a notch
// times its step; Shift sideways; not with Option, Ctrl or Command held),
// the arrow, page, Home and End keys it's passed; told when what's seen
// changes. It doesn't take clicks itself; what it holds does.
class Viewport : public View, private ScrollBar::Listener
{
public:
    Viewport();
    ~Viewport() override;

    // What it shows (not owned), or none.
    void setViewedComponent (View*);
    View* getViewedComponent() const { return content; }
    void setViewPosition (int x, int y);
    int getViewPositionX() const;
    int getViewPositionY() const;
    // What's seen of it, in its own place.
    draw::Rect getViewArea() const { return seen; }
    int getViewWidth() const { return (int) seen.w; }
    int getViewHeight() const { return (int) seen.h; }
    int getMaximumVisibleWidth() const { return holder.getWidth(); }
    int getMaximumVisibleHeight() const { return holder.getHeight(); }
    void setScrollBarsShown (bool vertical, bool horizontal, bool allowVerticalWithout = false, bool allowHorizontalWithout = false);
    void setScrollBarThickness (int);   // 0: the look's
    int getScrollBarThickness() const;
    void setSingleStepSizes (int x, int y);
    ScrollBar& getVerticalScrollBar() { return vbar; }
    ScrollBar& getHorizontalScrollBar() { return hbar; }
    const ScrollBar& getVerticalScrollBar() const { return vbar; }
    const ScrollBar& getHorizontalScrollBar() const { return hbar; }
    // Called when what's seen changes.
    std::function<void (draw::Rect)> onVisibleAreaChanged;

    void resized() override { updateVisibleArea(); }
    void themeChanged() override { if (thickness <= 0) updateVisibleArea(); }
    void mouseWheel (const Mouse&, const Wheel&) override;
    bool keyPressed (const Key&) override;
    // Uses the wheel if it can scroll that way (true if it did).
    bool useWheel (const Mouse&, const Wheel&);
    // Whether there's more of it to the side than's seen, and a wheel may go there.
    bool canScrollAcross() const { return content != nullptr && (showH || allowH) && content->bounds().w > (float) holder.getWidth(); }

private:
    struct Holder final : View
    {
        Viewport& owner;
        explicit Holder (Viewport& o) : owner (o) { setInterceptsMouseClicks (false, true); }
        void childBoundsChanged (View&) override { owner.updateVisibleArea(); }
    };
    Holder holder;
    ScrollBar vbar { true }, hbar { false };
    View* content = nullptr;
    int thickness = 0, stepX = 16, stepY = 16;
    bool showV = true, showH = true, allowV = false, allowH = false;
    draw::Rect seen;   // what was last seen: none at first

    draw::Point toContentPosition (int x, int y) const;
    void updateVisibleArea();
    void scrollBarMoved (ScrollBar*, double) override;
};

// One of a list, chosen from a menu shown beside it: a click shows the list, its choice ticked and under the keys; the
// arrow keys move to the next one that can be chosen, Return shows the list;
// the wheel only when asked. Each item has an id (not 0, which is "none") and
// its words; a change is told a moment later (once, however many), at once
// if asked, or not at all. A screen reader hears a combo box, its choice, and
// can open it. Kalibre's never let words be typed in.
class ComboBox : public View, private AsyncUpdater
{
public:
    enum class Notify { none, sync, async };   // told later, now, or not

    explicit ComboBox (const String& title = {});
    ~ComboBox() override;

    void addItem (const String& text, int id);
    void addItemList (const std::vector<String>& texts, int firstId);
    void addSeparator();
    void addSectionHeading (const String&);
    void setItemEnabled (int id, bool);
    bool isItemEnabled (int id) const;
    void changeItemText (int id, const String&);
    void clear (Notify = Notify::async);

    int getNumItems() const;
    String getItemText (int index) const;
    int getItemId (int index) const;
    int indexOfItemId (int id) const;

    int getSelectedId() const;
    void setSelectedId (int id, Notify = Notify::async);
    int getSelectedItemIndex() const;
    void setSelectedItemIndex (int index, Notify = Notify::async);
    String getText() const { return words; }
    void setText (const String&, Notify = Notify::async);
    void setTextWhenNothingSelected (const String&);
    const String& getTextWhenNothingSelected() const { return nothingWords; }
    void setTextWhenNoChoicesAvailable (const String& t) { noChoicesWords = t; }
    void setScrollWheelEnabled (bool e) { wheelEnabled = e; }
    // Its words typed into: a click on them (or a
    // double-click) gives a box to type in; Return or the keys going elsewhere
    // sets them, onChange told a message later; the arrow beside them still
    // opens its list. getSelectedId is then 0 unless they're an item's.
    void setEditableText (bool);
    bool isTextEditable() const { return typed != nullptr; }
    void setTitle (const String&);
    const String& getTitle() const { return titleText; }

    void showPopup();
    void hidePopup();
    bool isPopupActive() const { return menuActive; }
    bool isButtonDown() const { return buttonDown; }
    bool isOver() const { return over; }
    // The menu shown: its items, the chosen one ticked.
    Menu popupMenu() const;

    std::function<void()> onChange;

    void paint (draw::Canvas&) override;
    void resized() override;
    void mouseEnter (const Mouse&) override;
    void mouseExit (const Mouse&) override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseWheel (const Mouse&, const Wheel&) override;
    bool keyPressed (const Key&) override;
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }
    void enablementChanged() override;
    std::optional<String> spokenValue() const override { return words; }
    int expandedState() const override { return menuActive ? 1 : 0; }
    bool activate() override { showPopup(); return true; }

private:
    enum class Kind { item, separator, heading };
    struct Entry { int id = 0; String text; bool enabled = true; Kind kind = Kind::item; };
    draw::Rect textArea();
    std::vector<Entry> entries;
    class Typed;
    std::unique_ptr<Typed> typed;
    int currentId = 0;
    String words, nothingWords, noChoicesWords, titleText;
    bool buttonDown = false, menuActive = false, wheelEnabled = false, over = false;
    float wheelSum = 0;
    std::shared_ptr<bool> alive;

    const Entry* entryFor (int id) const;
    Entry* entryFor (int id);
    const Entry* entryAt (int index) const;
    bool selectIfEnabled (int index);
    bool nudge (int delta);
    void showPopupIfNotActive();
    void sendChange (Notify);
    void handleAsyncUpdate() override;
};

// A range of values and how they spread along a slider: an interval to snap to, a skew, or the app's
// own mapping (a device setting's).
struct ValueRange
{
    double start = 0, end = 10, interval = 0, skew = 1;
    bool symmetricSkew = false;
    using Map = std::function<double (double start, double end, double value)>;
    Map from0to1, to0to1, snap;   // when set, used in place of the above

    double convertTo0to1 (double) const;
    double convertFrom0to1 (double) const;
    double snapToLegalValue (double) const;
    void setSkewForCentre (double centre);   // convertFrom0to1 (0.5) gives it
};

// A slider or a knob: dragged (a linear one
// jumps to the pointer; a knob follows up and right), the wheel, the arrow
// keys when it has them, double-click (or Option-click) to its default, and
// its value typed into its box. Ctrl, Option or Command dragged: by speed, the
// faster the further.
class Slider : public View
{
public:
    enum class Style { linearHorizontal, linearVertical, rotary, rotaryHorizontalDrag, rotaryVerticalDrag, rotaryHorizontalVerticalDrag };
    enum class TextBox { none, left, right, above, below };
    enum class Notify { none, sync, async };   // told later, now, or not
    enum class DragMode { notDragging, absoluteDrag, velocityDrag };

    explicit Slider (Style = Style::linearHorizontal, TextBox = TextBox::left);
    ~Slider() override;

    void setSliderStyle (Style);
    Style getSliderStyle() const { return style; }
    bool isHorizontal() const { return style == Style::linearHorizontal; }
    bool isVertical() const { return style == Style::linearVertical; }
    bool isRotary() const { return ! isHorizontal() && ! isVertical(); }

    void setRange (double minimum, double maximum, double interval = 0);
    void setNormalisableRange (ValueRange);
    const ValueRange& getNormalisableRange() const { return range; }
    double getMinimum() const { return range.start; }
    double getMaximum() const { return range.end; }
    double getInterval() const { return range.interval; }
    void setSkewFactor (double, bool symmetric = false);
    void setSkewFactorFromMidPoint (double);

    // Its value, snapped into its range; told (onValueChange) only when it changes.
    void setValue (double, Notify = Notify::async);
    double getValue() const { return value; }
    std::function<void()> onValueChange, onDragStart, onDragEnd;
    // What's tied to it (a device's setting) hears first.
    std::function<void()> valueHeard, dragStartHeard, dragEndHeard;

    // Double-click (or a click with these keys) for this value.
    void setDoubleClickReturnValue (bool enabled, double, Modifiers singleClick = Modifiers (Modifiers::alt));
    double getDoubleClickReturnValue() const { return doubleClickValue; }
    bool isDoubleClickReturnEnabled() const { return doubleClickToValue; }

    // Its box: where, typed into or not, how big.
    void setTextBoxStyle (TextBox, bool readOnly, int width, int height);
    TextBox getTextBoxPosition() const { return boxPlace; }
    void setTextBoxIsEditable (bool);
    bool isTextBoxEditable() const { return editable; }
    void showTextBox();                      // typed into now
    void hideTextBox (bool discard);
    void setTextValueSuffix (const String&);
    const String& getTextValueSuffix() const { return suffix; }
    void setNumDecimalPlacesToDisplay (int);
    int getNumDecimalPlacesToDisplay() const { return fixedPlaces == -1 ? places : fixedPlaces; }
    std::function<String (double)> textFromValueFunction;
    std::function<double (const String&)> valueFromTextFunction;
    String getTextFromValue (double) const;
    double getValueFromText (const String&) const;
    String boxText() const;   // what its box shows now

    void setMouseDragSensitivity (int pixelsForFullRange);
    int getMouseDragSensitivity() const { return pixelsForFull; }
    void setVelocityBasedMode (bool v) { velocityBased = v; }
    void setVelocityModeParameters (double sensitivity = 1.0, int threshold = 1, double offset = 0.0,
                                    bool userCanPressKeyToSwapMode = true,
                                    int modifiersToSwapModes = Modifiers::ctrl | Modifiers::alt | Modifiers::command);
    void setRotaryParameters (float startAngle, float endAngle, bool stopAtEnd);
    void setScrollWheelEnabled (bool e) { wheelEnabled = e; }
    void setSliderSnapsToMousePosition (bool s) { snapsToMouse = s; }
    void setChangeNotificationOnlyOnRelease (bool r) { onlyOnRelease = r; }

    double proportionOfLengthToValue (double p) const { return range.convertFrom0to1 (p); }
    double valueToProportionOfLength (double v) const { return range.convertTo0to1 (v); }
    float getPositionOfValue (double) const;   // a linear one's: its place along it, in points
    // The track or knob's area, and its box's.
    draw::Rect sliderArea() const { return area; }
    draw::Rect boxArea() const;
    bool isDragging() const { return dragging; }
    bool isMouseOverOrDragging() const { return over || dragging; }
    bool isOver() const { return over; }

    void paint (draw::Canvas&) override;
    void resized() override;
    void mouseEnter (const Mouse&) override;
    void mouseExit (const Mouse&) override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void mouseDoubleClick (const Mouse&) override;
    void mouseWheel (const Mouse&, const Wheel&) override;
    bool keyPressed (const Key&) override;
    void enablementChanged() override;
    std::optional<Number> number() const override;
    void setNumber (double) override;
    void setNumberText (const String&) override;

    void setTitle (const String& t) { titleText = t; describeAgain(); }
    void setDescription (const String& d) { descriptionText = d; describeAgain(); }
    const String& getTitle() const { return titleText; }

    class ValueBox;

private:
    Style style;
    TextBox boxPlace;
    ValueRange range;
    double value = 0, doubleClickValue = 0, valueWhenLastDragged = 0, valueOnMouseDown = 0, lastAngle = 0;
    double velocitySensitivity = 1.0, velocityOffset = 0;
    int velocityThreshold = 1, swapModifiers = Modifiers::ctrl | Modifiers::alt | Modifiers::command;
    float startAngle, endAngle;
    bool stopAtEnd = true;
    draw::Point dragStart, lastDragged;
    float regionStart = 0, regionSize = 1;
    int pixelsForFull = 250, places = 7, fixedPlaces = -1, boxWidth = 80, boxHeight = 20;
    double lastWheelTime = -1;
    draw::Rect area;
    String suffix, titleText, descriptionText;
    Modifiers singleClickMods;
    bool doubleClickToValue = false, velocityBased = false, userKeySwaps = true, onlyOnRelease = false;
    bool wheelEnabled = true, snapsToMouse = true, editable = true, useDragEvents = false, dragging = false, over = false;
    std::unique_ptr<ValueBox> box;
    std::shared_ptr<bool> alive;

    void updateRange();
    void updateText();
    void tell (Notify);
    void sendValueChanged();
    void sendDragStart();
    void sendDragEnd();
    void makeBox();
    double constrained (double v) const { return range.snapToLegalValue (v); }
    float linearPos (double) const;
    void handleRotaryDrag (const Mouse&);
    void handleAbsoluteDrag (const Mouse&);
    void handleVelocityDrag (const Mouse&);
    bool isAbsoluteDragMode (Modifiers) const;
    double keyStep() const;
    bool canDoubleClickToValue() const;
    void returnToDefault();
    void restoreMouseIfHidden();
    void textTyped (const String&);
    void describeAgain();
    struct DragNote;   // a drag's start and end told around a change
};

// Rows chosen in a list: whole numbers kept as runs.
class RowSet
{
public:
    void clear() { runs.clear(); }
    bool isEmpty() const { return runs.empty(); }
    int size() const;                    // how many numbers
    int operator[] (int index) const;    // the index'th, smallest first; 0 if none
    bool contains (int) const;
    void addRange (int start, int end);      // start to end, not end
    void removeRange (int start, int end);
    int first() const { return runs.empty() ? 0 : runs.front().first; }
    int last() const { return runs.empty() ? 0 : runs.back().second - 1; }
    const std::vector<std::pair<int, int>>& ranges() const { return runs; }
    bool operator== (const RowSet& o) const { return runs == o.runs; }
    bool operator!= (const RowSet& o) const { return runs != o.runs; }

private:
    std::vector<std::pair<int, int>> runs;   // sorted, apart: start, end (not in it)
};

// What a list shows: its rows, each drawn by it.
class ListBoxModel
{
public:
    virtual ~ListBoxModel() = default;
    virtual int getNumRows() = 0;
    virtual void paintListBoxItem (int row, draw::Canvas&, int width, int height, bool chosen) = 0;
    virtual void listBoxItemClicked (int, const Mouse&) {}
    virtual void listBoxItemDoubleClicked (int, const Mouse&) {}
    virtual void backgroundClicked (const Mouse&) {}
    virtual void selectedRowsChanged (int /*lastRowSelected*/) {}
    virtual void deleteKeyPressed (int) {}
    virtual void returnKeyPressed (int) {}
    virtual void listWasScrolled() {}
    // Words for a drag of these rows (empty: they aren't dragged).
    virtual String getDragSourceDescription (const RowSet&) { return {}; }
    virtual String getTooltipForRow (int) { return {}; }
    // What a screen reader calls the row.
    virtual String getNameForRow (int row) { return "Row " + String (row + 1); }
    // What the row is, wherever it is in the list (0: the model doesn't say): ListBox::rowsChanged.
    virtual std::uint64_t rowKey (int) { return 0; }
};

// A list of rows, chosen by clicks and keys, scrolled, dragged from. Its rows are
// views made only for those on screen, used again as it scrolls.
class ListBox : public View
{
public:
    explicit ListBox (const String& name = {}, ListBoxModel* = nullptr);
    ~ListBox() override;

    void setModel (ListBoxModel*);
    ListBoxModel* getListBoxModel() const { return model; }
    const String& getName() const { return listName; }
    // The model's rows changed: asked again.
    void updateContent();
    // The same, for rows added, taken away or moved: in a lively view those that are new fade in,
    // and the rest slide from where they were (0207). Known by the model's rowKey.
    void rowsChanged();

    void setMultipleSelectionEnabled (bool b) { multipleSelection = b; }
    void setClickingTogglesRowSelection (bool b) { alwaysFlipSelection = b; }
    void setRowSelectedOnMouseDown (bool b) { selectOnMouseDown = b; }
    bool getRowSelectedOnMouseDown() const { return selectOnMouseDown; }

    void selectRow (int row, bool dontScroll = false, bool deselectOthersFirst = true);
    void selectRangeOfRows (int firstRow, int lastRow, bool dontScrollToShowThisRange = false);
    void deselectRow (int);
    void deselectAllRows();
    void flipRowSelection (int);
    RowSet getSelectedRows() const { return selected; }
    void setSelectedRows (const RowSet&, bool tellModel = true);
    bool isRowSelected (int row) const { return selected.contains (row); }
    int getNumSelectedRows() const { return selected.size(); }
    int getSelectedRow (int index = 0) const;
    int getLastRowSelected() const { return isRowSelected (lastRowSelected) ? lastRowSelected : -1; }
    void selectRowsBasedOnModifierKeys (int row, Modifiers, bool isMouseUpEvent);

    void setVerticalPosition (double proportion);
    double getVerticalPosition() const;
    void scrollToEnsureRowIsOnscreen (int row);
    ScrollBar& getVerticalScrollBar();
    ScrollBar& getHorizontalScrollBar();
    int getRowContainingPosition (int x, int y) const;
    int getInsertionIndexForPosition (int x, int y) const;
    // A row's place, in the list's own (relative: where it's scrolled to).
    draw::Rect getRowPosition (int row, bool relativeToComponentTopLeft) const;
    int getVisibleRowWidth() const;
    int getVisibleContentWidth() const;
    void setRowHeight (int);
    int getRowHeight() const { return rowHeight; }
    int getNumRowsOnScreen() const;
    void setOutlineThickness (int);
    int getOutlineThickness() const { return outlineThickness; }
    void setMinimumContentWidth (int);
    void repaintRow (int);
    Viewport& getViewport();
    // How much a row shows the pointer over it, and being chosen, 0 to 1 (0207): passing from one
    // row to the next in a lively view; else 0, and chosen or not.
    float overness (int row) const;
    float chosenness (int row) const;
    // These rows have just come (a heading opened): in a lively view they slide and fade in.
    void rowsArrive (int first, int count);
    // Its own ground and outline (else the look's).
    void setBackgroundColour (std::optional<draw::Colour> c) { background = c; repaint(); }
    void setOutlineColour (std::optional<draw::Colour> c) { outline = c; repaint(); }
    draw::Colour backgroundColour() const;
    draw::Colour outlineColour() const;
    void setCorner (float c) { corner = c; repaint(); }   // its ground's corners rounded

    void paint (draw::Canvas&) override;
    void paintOver (draw::Canvas&) override;
    void resized() override;
    void visibilityChanged() override;
    bool keyPressed (const Key&) override;
    void mouseWheel (const Mouse&, const Wheel&) override;
    void mouseUp (const Mouse&) override;
    int listRowCount() const override;
    View* listRowView (int) const override;
    int listRowOf (const View&) const override;
    void showListRow (int row) override { scrollToEnsureRowIsOnscreen (row); }

    class Row;

private:
    class Rows;
    friend class Row;
    friend class Rows;
    std::unique_ptr<Rows> rows;
    ListBoxModel* model = nullptr;
    RowSet selected;
    int totalItems = 0, rowHeight = 22, minimumRowWidth = 0, outlineThickness = 0, lastRowSelected = -1;
    bool multipleSelection = false, alwaysFlipSelection = false, hasDoneInitialUpdate = false, selectOnMouseDown = true;
    std::optional<draw::Colour> background, outline;
    float corner = 0;
    String listName;
    struct Moving;
    std::unique_ptr<Moving> passing;   // once it's lively
    Moving* moving();
    void pointedAt (int row);          // -1: none
    void chosenNow (int row);
    std::vector<std::uint64_t> rowKeys;   // as last told, for rowsChanged; none in a list of thousands
    std::vector<std::uint64_t> keysNow() const;

    void selectRowInternal (int row, bool dontScroll, bool deselectOthersFirst, bool isMouseClick);
    void tellChosen (int last);
    void startDragAndDrop (const View& from, const Mouse&, const RowSet&, const String& description);
};

} // namespace kf::ui
