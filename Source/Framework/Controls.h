/*
    kf::ui controls - Kalibre's own buttons, toggles, sliders, lists and the
    rest (stage 5b, layer 4, decision 0197). docs/framework/ui.md explains them.

    Each is a kf::ui::View: it takes the mouse and the keys by JUCE's rules
    for the same control (when a click counts, what Return and Space do, what
    a radio group turns off), so what Kalibre's code and the musician's hands
    expect stays the same, and a screen reader hears it as JUCE's.

    How each looks is the app's (its theme), through a Look, as JUCE's
    LookAndFeel was: kf doesn't know Kalibre's colours. With no Look set,
    controls draw plainly (tests).

    No JUCE. The message thread only.
*/

#pragma once

#include "Draw.h"
#include "Menu.h"
#include "Messages.h"
#include "Ui.h"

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

// How controls look and measure: the app's theme.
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
    // How far a linear slider's track stops short of its ends (JUCE's thumb radius).
    virtual int sliderThumbRadius (const Slider&);
    // A combo box, down: held; its words' place in it (JUCE's
    // positionComboBoxText) and its words there (as JUCE's Label drew them),
    // faint when nothing is chosen (its words for that). Its list's items are
    // as high as that place.
    virtual void drawComboBox (draw::Canvas&, const ComboBox&, bool down) = 0;
    virtual draw::Rect comboBoxTextArea (const ComboBox& b) { return comboBoxTextAreaPlain (b); }
    static draw::Rect comboBoxTextAreaPlain (const ComboBox&);
    virtual void drawComboBoxText (draw::Canvas&, const ComboBox&, draw::Rect area, const String&, bool nothingChosen) = 0;
    // A label's words (JUCE's drawLabel), its colours where it has none of its own.
    virtual void drawLabel (draw::Canvas&, const Label&) = 0;
};
void setLook (Look*);   // the app's; nullptr: plain
Look* look();

// A button: words, clicked by the mouse, Return, or a screen reader. It can
// stay on when clicked (a toggle) or be one of a group of which only one is
// on (a radio group: its siblings with the same number), as JUCE's Button.
class Button : public View
{
public:
    explicit Button (const String& text = {});
    ~Button() override;

    void setButtonText (const String&);
    const String& getButtonText() const { return words; }

    // Clicked: what it does. onStateChange: it went on or off (JUCE's also told
    // of the pointer coming over it and pressing; nothing in Kalibre used that).
    std::function<void()> onClick, onStateChange;
    // What's tied to it (a device's setting) hears a click first, as JUCE's listeners.
    std::function<void()> clickHeard;

    // Clicking turns it on and off (or, in a group, on).
    void setClickingTogglesState (bool);
    bool getClickingTogglesState() const { return clickToggles; }
    // Its siblings with the same number: one on at a time. 0: none.
    void setRadioGroupId (int, bool notify = false);
    int getRadioGroupId() const { return group; }
    bool isToggleable() const { return clickToggles || group != 0; }

    // On or off; notify: as though clicked (onClick, then onStateChange), as
    // JUCE's sendNotification.
    void setToggleState (bool on, bool notify);
    bool getToggleState() const { return on; }

    // Clicked soon after (JUCE's triggerClick: on the message thread, after
    // what's already queued), shown held for a moment; nothing if greyed.
    void triggerClick();
    // Clicked now, as the mouse does it.
    void click();

    // The pointer over it; held down.
    bool isOver() const { return over; }
    bool isDown() const { return down || flashing; }

    // Its own colours, for the Look: when on (an armed track's), and a second
    // "on" filling its right half (armed for audio and MIDI).
    std::optional<draw::Colour> onFill, onFillRight;
    void setOnColours (std::optional<draw::Colour> left, std::optional<draw::Colour> right = {});

    // Keys: Return clicks it (JUCE's); Kalibre's own buttons add their own.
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
    String words, givenTitle, givenDescription;
    bool on = false, clickToggles = false, over = false, down = false, flashing = false;
    int group = 0;
    std::shared_ptr<bool> alive;   // for what's posted (triggerClick, the flash)

    void clicked();   // toggled if it toggles, else sendClick
    void sendClick();
    void turnOffOthers (bool notify);
};

// A tick and its words beside it (JUCE's ToggleButton): a click ticks it and
// unticks it; a screen reader hears a toggle.
class TickBox : public Button
{
public:
    explicit TickBox (const String& text = {});
    void paint (draw::Canvas&) override;
};

// Words in a box (JUCE's Label, not typed into: layer 5 brings that): in
// its font, placed by its justification inside its border (1, 5, 1, 5),
// squeezed to fit as JUCE's drawFittedText does; greyed with what holds it.
// A screen reader hears a label, its words as its name and value.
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

    void paint (draw::Canvas&) override;
    void enablementChanged() override { repaint(); }
    std::optional<String> spokenValue() const override { return words; }

private:
    String words;
    draw::Font font { 15.0f };   // JUCE's Label's own
    int justify = draw::Justify::centredLeft;
    Border border;
    float minScale = 0;
    std::optional<draw::Colour> textColour, backColour, lineColour;
};

// One of a list, chosen from a menu shown beside it (JUCE's ComboBox, by its
// rules): a click shows the list, its choice ticked and under the keys; the
// arrow keys move to the next one that can be chosen, Return shows the list;
// the wheel only when asked. Each item has an id (not 0, which is "none") and
// its words; a change is told a moment later (once, however many), at once
// if asked, or not at all. A screen reader hears a combo box, its choice, and
// can open it. Kalibre's never let words be typed in.
class ComboBox : public View, private AsyncUpdater
{
public:
    enum class Notify { none, sync, async };   // JUCE's NotificationType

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
    void resized() override {}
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
    struct Entry { int id = 0; String text; bool enabled = true; int kind = 0; };   // kind: 0 item, 1 separator, 2 heading
    std::vector<Entry> entries;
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

// A range of values and how they spread along a slider (JUCE's
// NormalisableRange<double>): an interval to snap to, a skew, or the app's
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

// A slider or a knob (JUCE's Slider, by its rules): dragged (a linear one
// jumps to the pointer; a knob follows up and right), the wheel, the arrow
// keys when it has them, double-click (or Option-click) to its default, and
// its value typed into its box. Ctrl, Option or Command dragged: by speed
// (JUCE's velocity mode).
class Slider : public View
{
public:
    enum class Style { linearHorizontal, linearVertical, rotary, rotaryHorizontalDrag, rotaryVerticalDrag, rotaryHorizontalVerticalDrag };
    enum class TextBox { none, left, right, above, below };
    enum class Notify { none, sync, async };   // JUCE's NotificationType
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
    // What's tied to it (a device's setting) hears first, as JUCE's listeners.
    std::function<void()> valueHeard, dragStartHeard, dragEndHeard;

    // Double-click (or a click with these keys) for this value.
    void setDoubleClickReturnValue (bool enabled, double, Modifiers singleClick = Modifiers (Modifiers::alt));
    double getDoubleClickReturnValue() const { return doubleClickValue; }
    bool isDoubleClickReturnEnabled() const { return doubleClickToValue; }

    // Its box: where, typed into or not, how big (JUCE's setTextBoxStyle).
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
    // The track or knob's area, and its box's (JUCE's LookAndFeel_V2::getSliderLayout).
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
    bool canDoubleClickToValue() const;
    void returnToDefault();
    void restoreMouseIfHidden();
    void textTyped (const String&);
    void describeAgain();
    struct DragNote;   // JUCE's ScopedDragNotification
};

} // namespace kf::ui
