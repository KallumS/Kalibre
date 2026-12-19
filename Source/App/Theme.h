/*
    Theme - the house colour scheme (docs/COLOUR.md) and the sizes from
    Apple's Human Interface Guidelines (docs/apple-hig-review.md).

    Three colours carry it: a dark cool-grey ground, a light grey for the
    controls raised off it, and one yellow (#FFF200) for whatever is switched
    on - a chosen button, chosen notes and clips, an armed state, the tune
    being played. Every grey is blue-shifted (R < G < B), and every button
    takes the dark ink, chosen or not. Colours are named by role; nothing
    else in the code writes a colour value. If you change one here, change
    COLOUR.md too.

    Text is at least 7:1 on what it sits on. Red is for marking (the record
    button, clipping) and never for words, which take warnText.

    Themes (View > Themes, decision 0132): the colours below are the first
    theme's; choosing another sets every one of them, the window's look with
    them, and everything is drawn again. Each theme keeps the same roles and
    the same contrast (every word 7:1); its greys lean towards its own hue.
*/

#pragma once

#include "Maths.h"
#include <juce_gui_basics/juce_gui_basics.h>

#include <vector>

#include "Platform.h"
#include "Controls.h"
#include "TextBox.h"
#include "Image.h"
#include "Shape.h"
#include "OwnTypes.h"

namespace kal::ui
{
// The words of the system Kalibre runs on (decision 0129): Option-click or
// Alt+click, the Finder or File Explorer, this Mac or this PC.
inline const platform::Words& words() { return platform::words(); }
inline kf::String optionClick (const char* what = "click") { return kf::String (platform::optionClick (what)); }
inline kf::String commandKey (const char* what) { return kf::String (platform::commandKey (what)); }

// Text beyond ASCII (the ellipsis, dashes, key symbols) goes through here, so
// juce::String reads it as UTF-8.
inline kf::String u8 (const char* utf8) { return kf::String::fromUTF8 (utf8); }
// A number with so many decimals; none is rounded to a whole number. (juce::String's
// own takes 0 to mean every decimal there is: the UAT read "502.246 Hz" and "27.9536%".)
inline kf::String number (double v, int places)
{
    return places <= 0 ? kf::String (kf::roundToInt (v)) : kf::String (v, places);
}
} // namespace kal::ui

namespace kal { class Pen; }
namespace kal::uikf { class JuceView; struct Event; }

namespace kal::theme
{
// Kalibre's own colours (0199, layer 5): a JUCE part takes one through juceColour (DrawJuce.h).
using kf::draw::Colour;

// The four that carry it.
inline Colour accent  { 0xffFFF200 };
inline Colour control { 0xffA9AFBA };
inline Colour ground  { 0xff23272E };
inline Colour ink     { 0xff14171C };

inline Colour controlHover { 0xffC0C6CF };
inline Colour controlHeld  { 0xff8F96A2 };
inline Colour accentHover  { 0xffFFF42E };
inline Colour accentHeld   { 0xffD1C600 };

// A track armed (decision 0064): for audio, red, as every DAW has it; for
// MIDI, blue. Light enough that the button's dark ink reads at 7:1 (7.6, 8.2).
inline Colour armAudio { 0xffFF8577 };
inline Colour armMidi  { 0xff7DB4E6 };

// The ramp.
inline Colour roll        { 0xff111419 };   // piano roll and arrangement ground
inline Colour sunken      { 0xff1A1D23 };   // frames, lanes, the lower zone's ground
inline Colour lane        { 0xff1E2228 };   // beat lines, alternate rows
inline Colour frameHover  { 0xff22262D };
inline Colour raised      { 0xff2A2F37 };   // menus, tooltips, panels raised off the window
inline Colour rule        { 0xff3A404A };   // separators, bar lines
inline Colour scrollGrab  { 0xff6D7581 };
inline Colour edge        { 0xff8A919C };   // edges of things to see and grab: 4.7:1
inline Colour playhead    { 0xffF2F4F7 };

// Words.
inline Colour text          { 0xffDDE1E7 };   // body text, 11.4:1 on the ground
inline Colour textSecondary { 0xffB0B6C0 };   // 7.4:1 on the ground
inline Colour textOnRaised  { 0xffBFC5CE };   // secondary words on menus: 7.8:1
inline Colour warnText      { 0xffFF9E96 };   // 7.6:1; never the accent's hue
inline Colour focusRing     { 0xffF2F4F7 };   // near white, never the accent

// Marks, never words.
inline Colour warn   { 0xffD2483F };          // record, clipping
inline Colour meterGreen { 0xff7FD29A };      // a meter below -6 dB
inline Colour meterAmber { 0xffF2C46D };      // -6 to 0 dB

// The piano roll's rows: in-scale rows lighter, the root's row lighter still.
inline Colour rowWhite   { 0xff181B21 };
inline Colour rowBlack   { 0xff14171C };
inline Colour rowInScale { 0xff1F2A2E };   // a cool teal wash: ScaleView's highlight, darkened for a ground
inline Colour rowRoot    { 0xff24343A };

//==============================================================================
// Themes (decision 0132): every colour above, set together.
struct Palette
{
    const char* name;
    Colour accent, control, ground, ink, controlHover, controlHeld, accentHover, accentHeld, armAudio, armMidi,
           roll, sunken, lane, frameHover, raised, rule, scrollGrab, edge, playhead,
           text, textSecondary, textOnRaised, warnText, focusRing, warn, meterGreen, meterAmber,
           rowWhite, rowBlack, rowInScale, rowRoot;
    bool light = false;   // dark words on a light ground
};
const std::vector<Palette>& palettes();
int currentPalette();
// Sets every colour, the window's look, and draws everything again. Not kept: the window keeps it.
void usePalette (int index);
// A track or section colour as a fill that `text` reads on at 7:1: `depth` of its brightness in dark
// themes, as far toward the ground in light ones (lower: further from the colour itself).
Colour underWords (Colour, float depth = 0.5f, Colour words = text);
// Laid over what's out of reach (outside a clip): it dims, darker in dark themes, greyer in light ones.
Colour veil();
// A colour faded by `depth` (1: itself): toward black in dark themes, toward the ground in light ones.
Colour fade (Colour, float depth);

// The family's devices draw with colours of their own (a JSFX's @gfx, a Lua
// tool's ImGui): each such colour as it is in the theme now. Greys follow the
// theme's ramp from its darkest ground to its brightest words (in a light theme
// their dark grounds come out light, their light words dark); a colour keeps its
// hue, light or dark enough to read on the theme's ground; their yellow, Kalibre's
// first accent, is the theme's accent. In Midnight Yellow, very nearly as they were.
Colour deviceColour (Colour);
// The same for each pixel of a picture a device drew (JUCE's premultiplied ARGB).
void deviceColours (juce::Image&);
// The same for a picture of Kalibre's own (0199 layer 7, piece 6, step 9): the same colours, pixel for pixel.
void deviceColours (kf::draw::Image&);

// Track colours offered (all R < G < B except the warm ones, which are content).
inline const juce::Array<Colour>& trackColours()
{
    static const juce::Array<Colour> c {
        Colour (0xffA9AFBA), Colour (0xff6FA8DC), Colour (0xff7FC8B6), Colour (0xff9DCB7A),
        Colour (0xffE3C26F), Colour (0xffE89A6B), Colour (0xffE07A86), Colour (0xffB892D9),
    };
    return c;
}

// The piano roll's notes coloured by velocity (decision 0157): the track colours' blue when
// soft, through teal, green and amber, to their red when hard. Content, like a track's
// colour: words go on them through underWords.
Colour velocityColour (int velocity);
// By pitch class: twelve hues round the circle, every C alike.
Colour pitchColour (int pitch);

//==============================================================================
// Sizes in points at 100%. View > Text Size scales all of them.
inline constexpr float bodyPoints    = 13.0f;
inline constexpr float smallPoints   = 11.0f;   // dense labels (bar numbers): Apple's Subheadline
inline constexpr int   controlHeight = 28;      // the Mac's default control
inline constexpr int   smallControl  = 20;      // the Mac's smallest: track headers, dense rows
inline constexpr int   controlGap    = 12;
inline constexpr int   margin        = 16;
inline constexpr int   buttonPadding = 12;
inline constexpr float cornerRadius  = 6.0f;
inline constexpr int   focusRingWidth = 2;
inline constexpr int   tooltipColumns = 64;

double luminance (Colour);
double contrast (Colour, Colour);

float scale();                 // the Text Size, 1.0 = 100%
// View > Text Size's choices, in percent, smallest first (50% to 200%).
inline const std::vector<int>& textSizes() { static const std::vector<int> s { 50, 75, 90, 100, 110, 125, 150, 200 }; return s; }
void setScale (float);
inline int px (int points) { return kf::roundToInt ((float) points * scale()); }

// The theme's font, at the Text Size: Kalibre's own (0199 layer 7, piece 6, step 11; JUCE's
// FontOptions().withPointHeight before), what it's measured and drawn in.
kf::draw::Font font (float points = bodyPoints, bool bold = false);
// JUCE's tick (LookAndFeel_V4::getTickShape), a menu item's when it's chosen.
kf::draw::Shape tickShape (float height);
inline kf::draw::Font drawFont (float points = bodyPoints, bool bold = false) { return font (points, bold); }

// A control reached with Tab is ringed in focusRing, inside its bounds.
void drawFocusRing (juce::Graphics&, juce::Rectangle<float>, float radius = cornerRadius);
void drawFocusRing (Pen&, kf::draw::Rect, float radius = cornerRadius);   // the same, in Kalibre's own view

// Tooltips broken into lines of about 64 characters.
kf::String wrapTip (const kf::String&);

// JUCE's look for what JUCE still draws, and Kalibre's own controls' (kf::ui::Look,
// 0197 layer 4): made, it's the look of Kalibre's own controls until it goes.
class LookAndFeel : public juce::LookAndFeel_V4, public kf::ui::Look
{
public:
    LookAndFeel();
    ~LookAndFeel() override;
    void drawButton (kf::draw::Canvas&, const kf::ui::Button&, bool over, bool down) override;
    float buttonWidth (const kf::ui::Button&, float height) override;
    void drawTickBox (kf::draw::Canvas&, const kf::ui::TickBox&, bool over, bool down) override;
    void drawLinearSlider (kf::draw::Canvas&, const kf::ui::Slider&, kf::draw::Rect, float pos) override;
    void drawRotarySlider (kf::draw::Canvas&, const kf::ui::Slider&, kf::draw::Rect, float pos, float start, float end) override;
    void drawSliderValue (kf::draw::Canvas&, const kf::ui::Slider&, kf::draw::Rect, const kf::String&) override;
    kf::ui::TextEditStyle sliderTyping (const kf::ui::Slider&) override;
    int sliderThumbRadius (const kf::ui::Slider&) override;
    void drawComboBox (kf::draw::Canvas&, const kf::ui::ComboBox&, bool down) override;
    kf::draw::Rect comboBoxTextArea (const kf::ui::ComboBox&) override;
    void drawComboBoxText (kf::draw::Canvas&, const kf::ui::ComboBox&, kf::draw::Rect, const kf::String&, bool nothingChosen) override;
    void drawLabel (kf::draw::Canvas&, const kf::ui::Label&) override;
    void drawScrollbar (kf::draw::Canvas&, const kf::ui::ScrollBar&, kf::draw::Rect, bool vertical, int thumbStart, int thumbSize, bool over, bool down) override;
    int defaultScrollbarWidth() override { return 8; }   // JUCE's LookAndFeel_V4's
    kf::draw::Colour listBackground() override;
    kf::draw::Colour listOutline() override;
    TreeColours treeColours() override;   // JUCE's TreeView colours in this look
    void drawTextBoxBackground (kf::draw::Canvas&, const kf::ui::TextBox&) override;
    void drawTextBoxOutline (kf::draw::Canvas&, const kf::ui::TextBox&) override;
    kf::draw::Font textBoxFont() override;
    TextBoxColours textBoxColours() override;
    kf::draw::Point tipSize (const kf::String&) override;
    kf::ui::QuestionStyle questionStyle() override;
    void drawTip (kf::draw::Canvas&, const kf::String&, kf::draw::Rect) override;
    kf::draw::Point menuItemSize (const kf::String& measured, bool separator, int standardHeight) override;
    kf::draw::Point menuHeaderSize (const kf::String&) override;
    int menuBorder() override;
    int menuColumnGap() override;
    void drawMenuBackground (kf::draw::Canvas&, float width, float height) override;
    // Kalibre's own menu bar (Windows and Linux, 0199 layer 7), as JUCE's MenuBarComponent asked this look.
    int menuBarItemWidth (const kf::String&, int barHeight) override;
    void drawMenuBarBackground (kf::draw::Canvas&, float width, float height, bool overBar) override;
    void drawMenuBarItem (kf::draw::Canvas&, float width, float height, int index, const kf::String&, bool over, bool open, bool overBar) override;
    // Kalibre's drawn Open and Save panel (Linux with neither kdialog nor zenity, 0199
    // layer 7): JUCE's rows with Kalibre's colours, the size and date readable
    // (JUCE drew them dark grey on its dark panel).
    void drawFileBrowserRow (kf::draw::Canvas&, float width, float height, const kf::String& filename, const kf::String& size,
                             const kf::String& time, bool isDirectory, bool chosen) override;
    kf::draw::Colour fileBrowserArrow() override;
    void drawFileChooserHeader (kf::draw::Canvas&, kf::draw::Rect, const kf::String& title, const kf::String& instructions) override;
    void drawMenuItem (kf::draw::Canvas&, kf::draw::Rect, const kf::ui::Menu::Item&, bool highlighted, bool hasSubMenu) override;
    void drawMenuHeader (kf::draw::Canvas&, kf::draw::Rect, const kf::String&) override;
    void drawMenuScrollArrow (kf::draw::Canvas&, kf::draw::Rect, bool up) override;
    void useThemeColours();   // the theme's colours for everything JUCE draws (0132)

    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    int getTextButtonWidthToFitText (juce::TextButton&, int buttonHeight) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float w, float h, bool ticked, bool enabled,
                      bool highlighted, bool down) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int w, int h, const juce::PopupMenu::Options&) override;
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override;
    void drawMenuBarBackground (juce::Graphics&, int w, int h, bool, juce::MenuBarComponent&) override;
    void drawMenuBarItem (juce::Graphics&, int w, int h, int, const juce::String&, bool over, bool open, bool,
                          juce::MenuBarComponent&) override;

    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;

    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
    void drawStretchableLayoutResizerBar (juce::Graphics&, int w, int h, bool vertical, bool over, bool dragging) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                           juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;

    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;

    juce::Font getLabelFont (juce::Label&) override;
};

//==============================================================================
// What carries one of Kalibre's own controls in a JUCE Component (made once).
class Carrier
{
public:
    Carrier();
    ~Carrier();
    juce::Component& of (kf::ui::View&);
private:
    std::unique_ptr<uikf::JuceView> held;
};

// One of Kalibre's own controls (0197 layer 4) with JUCE's names, taking JUCE's
// strings and rectangles while the code around it is JUCE's. In a Kalibre view
// it's a child like any other (add (it), or jucePart.add (it) beside JUCE's
// children); in a JUCE Component, addAndMakeVisible (it.onScreen()). Like
// JUCE's, it's hidden until added.
template <typename Control>
class JuceNamed : public Control
{
public:
    template <typename... Args>
    explicit JuceNamed (Args&&... args) : Control (std::forward<Args> (args)...) { this->setVisible (false); }

    juce::Component& onScreen() { return carrier.of (*this); }

    void setButtonText (const kf::String& t) { Control::setButtonText (t); }
    kf::String getButtonText() const { return Control::getButtonText(); }
    kf::String getTitle() const { return this->title(); }
    void setTooltip (const kf::String& t)
    {
        kf::ui::View::setTooltip (t);
        this->setHelp (t);   // a screen reader's help is the tip, as JUCE's buttons'
    }
    template <typename C = Control> void setToggleState (bool on, juce::NotificationType n) { C::setToggleState (on, n != juce::dontSendNotification); }
    template <typename C = Control> void setToggleState (bool on, bool notify) { C::setToggleState (on, notify); }
    using kf::ui::View::setBounds;
    void setBounds (juce::Rectangle<int> r) { kf::ui::View::setBounds (kf::draw::Rect { (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() }); }
    void setBounds (kf::draw::IntRect r) { kf::ui::View::setBounds (r.toFloat()); }
    void setBounds (int x, int y, int w, int h) { setBounds (kf::draw::IntRect (x, y, w, h)); }
    kf::draw::IntRect getBounds() const { return { getX(), getY(), this->getWidth(), this->getHeight() }; }
    kf::draw::IntRect getLocalBounds() const { return { 0, 0, this->getWidth(), this->getHeight() }; }
    int getX() const { return (int) this->bounds().x; }
    int getY() const { return (int) this->bounds().y; }
    int getRight() const { return getX() + this->getWidth(); }
    int getBottom() const { return getY() + this->getHeight(); }

private:
    Carrier carrier;   // goes before the control it carries
};

//==============================================================================
// A house button: dark ink on light grey, yellow when on, a title for
// VoiceOver, its tip shown when the pointer rests on it. Space presses it
// only when the keyboard brought it the focus (Tab, as with the Mac's
// keyboard navigation): a button that was just given the focus back by the
// window lets Space play (the musician's report: Space pressed Devices).
// Kalibre's own (kf::ui::Button, 0197 layer 4), drawn by the theme.
class HouseButton : public JuceNamed<kf::ui::Button>
{
public:
    HouseButton (const kf::String& label, const kf::String& tip = {}, bool toggles = false);
    ~HouseButton() override;
    void setTip (const kf::String&);
    int idealWidth (int height = controlHeight);
    bool keyPressed (const kf::ui::Key&) override;
    // A right-click calls this instead of pressing the button (a pad's name
    // opens the pad's menu, 0133).
    std::function<void()> onRightClick;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void focusGained() override;
    void focusLost() override;
    void setOnColour (std::optional<Colour> left, std::optional<Colour> right = {});

private:
    bool byKeyboard = false;   // the focus came by Tab
};

// A tick and its words (JUCE's ToggleButton's place): Kalibre's own, drawn by the theme.
using TickBox = JuceNamed<kf::ui::TickBox>;

// A slider or a knob (JUCE's Slider's place): Kalibre's own, drawn by the
// theme, with JUCE's names for its kinds and its box.
class Slider : public JuceNamed<kf::ui::Slider>
{
public:
    using Style = kf::ui::Slider::Style;
    using Box = kf::ui::Slider::TextBox;
    static constexpr Style LinearHorizontal = Style::linearHorizontal, LinearVertical = Style::linearVertical,
                           Rotary = Style::rotary, RotaryHorizontalDrag = Style::rotaryHorizontalDrag,
                           RotaryVerticalDrag = Style::rotaryVerticalDrag, RotaryHorizontalVerticalDrag = Style::rotaryHorizontalVerticalDrag;
    static constexpr Box NoTextBox = Box::none, TextBoxLeft = Box::left, TextBoxRight = Box::right,
                         TextBoxAbove = Box::above, TextBoxBelow = Box::below;

    explicit Slider (Style s = LinearHorizontal, Box b = TextBoxLeft) : JuceNamed (s, b) {}

    using kf::ui::Slider::setValue;
    void setValue (double v, juce::NotificationType n)
    {
        kf::ui::Slider::setValue (v, n == juce::dontSendNotification ? Notify::none : n == juce::sendNotificationAsync ? Notify::async : Notify::sync);
    }
    void setTitle (const kf::String& t) { kf::ui::Slider::setTitle (t); }
    void setTextValueSuffix (const kf::String& s) { kf::ui::Slider::setTextValueSuffix (s); }
};

// Words in a box, Kalibre's own (kf::ui::Label, 0197 layer 4), with JUCE's
// names: JUCE's Label's colour ids, its fonts and justification.
class Label : public JuceNamed<kf::ui::Label>
{
public:
    explicit Label (const kf::String& name = {}, const kf::String& text = {}) : JuceNamed (text)
    {
        (void) name;
        setFont (kf::draw::ofHeight (15.0f));   // JUCE's Label's own: 15 high, not 15 points
    }
    void setText (const kf::String& t, juce::NotificationType) { kf::ui::Label::setText (t); }
    kf::String getText() const { return kf::ui::Label::getText(); }
    void setFont (const kf::draw::Font& f) { kf::ui::Label::setFont (f); }
    void setJustificationType (int justify) { kf::ui::Label::setJustificationType (justify); }   // kf::draw::Justify
    // JUCE's colour ids, by their JUCE names.
    enum ColourIds { backgroundColourId = juce::Label::backgroundColourId, textColourId = juce::Label::textColourId,
                     outlineColourId = juce::Label::outlineColourId };
    void setColour (int id, juce::Colour c) { setColour (id, Colour (c.getARGB())); }
    void setColour (int id, Colour k)
    {
        if (id == juce::Label::textColourId) setTextColour (k);
        else if (id == juce::Label::backgroundColourId) setBackgroundColour (k);
        else if (id == juce::Label::outlineColourId) setOutlineColour (k);
    }
};

// A box to type a line into, Kalibre's own (kf::ui::TextBox, 0197 layer 5),
// with JUCE's TextEditor's names.
class TextBox : public JuceNamed<kf::ui::TextBox>
{
public:
    TextBox() = default;
    void setText (const kf::String& t, bool sendTextChangeMessage = true) { kf::ui::TextBox::setText (t, sendTextChangeMessage); }
    void setText (const kf::String& t, juce::NotificationType n) { setText (t, n != juce::dontSendNotification); }
    kf::String getText() const { return kf::ui::TextBox::getText(); }
    kf::String getHighlightedText() const { return kf::ui::TextBox::getHighlightedText(); }
    void setTextToShowWhenEmpty (const kf::String& t, Colour c) { kf::ui::TextBox::setTextToShowWhenEmpty (t, c); }
    void setInputRestrictions (int maxLength, const kf::String& allowed = {}) { kf::ui::TextBox::setInputRestrictions (maxLength, allowed); }
    void setJustification (int justify) { kf::ui::TextBox::setJustification (justify); }   // kf::draw::Justify
    void setFont (const kf::draw::Font& f) { kf::ui::TextBox::setFont (f); }
    void setTitle (const kf::String& t) { describe (isReadOnly() ? kf::ui::Role::text : kf::ui::Role::textBox, t, description()); }
    void insertTextAtCaret (const kf::String& t) { kf::ui::TextBox::insertTextAtCaret (t); }
    bool hasKeyboardFocus (bool) const { return kf::ui::View::hasKeyboardFocus(); }
    // A tip: shown when the pointer rests on it, and a screen reader's help (JUCE's editor's).
    void setTooltip (const kf::String& t) { kf::ui::View::setTooltip (t); }
    // JUCE's colour ids, by their JUCE names.
    void setColour (int id, juce::Colour c) { setColour (id, Colour (c.getARGB())); }
    void setColour (int id, Colour k)
    {
        auto own = getColours();
        if (id == juce::TextEditor::backgroundColourId) own.background = k;
        else if (id == juce::TextEditor::textColourId) own.text = k;
        else if (id == juce::TextEditor::outlineColourId) own.outline = k;
        else if (id == juce::TextEditor::focusedOutlineColourId) own.focusedOutline = k;
        else if (id == juce::TextEditor::highlightColourId) own.highlight = k;
        else if (id == juce::TextEditor::highlightedTextColourId) own.highlightedText = k;
        else if (id == juce::CaretComponent::caretColourId) own.caret = k;
        setColours (own);
    }
};

// A scroll bar and a scroll view, Kalibre's own (kf::ui::ScrollBar and
// kf::ui::Viewport, 0197 layer 4), with JUCE's names.
inline kf::ui::ScrollBar::Notify notifyOf (juce::NotificationType n)
{
    using N = kf::ui::ScrollBar::Notify;
    return n == juce::dontSendNotification ? N::none : n == juce::sendNotificationSync ? N::sync : N::async;
}

class ScrollBar : public JuceNamed<kf::ui::ScrollBar>
{
public:
    explicit ScrollBar (bool vertical) : JuceNamed (vertical) {}
    void setRangeLimits (double lo, double hi, juce::NotificationType n = juce::sendNotificationAsync) { kf::ui::ScrollBar::setRangeLimits (lo, hi, notifyOf (n)); }
    bool setCurrentRange (double start, double size, juce::NotificationType n = juce::sendNotificationAsync) { return kf::ui::ScrollBar::setCurrentRange (start, size, notifyOf (n)); }
    void setCurrentRangeStart (double s, juce::NotificationType n = juce::sendNotificationAsync) { kf::ui::ScrollBar::setCurrentRangeStart (s, notifyOf (n)); }
};

// A list, Kalibre's own (kf::ui::ListBox, 0197 layer 4), with JUCE's names:
// its model draws with a Pen, hears clicks as JUCE's MouseEvent's names, and
// gives a drag JUCE's var and SparseSet.
class ListBoxModel : public kf::ui::ListBoxModel
{
public:
    virtual void paintListBoxItem (int row, Pen&, int width, int height, bool selected) = 0;
    virtual void listBoxItemClicked (int, const uikf::Event&) {}
    virtual void listBoxItemDoubleClicked (int, const uikf::Event&) {}
    virtual juce::var getDragSourceDescription (const juce::SparseSet<int>&) { return {}; }

    void paintListBoxItem (int, kf::draw::Canvas&, int, int, bool) final;
    void listBoxItemClicked (int, const kf::ui::Mouse&) final;
    void listBoxItemDoubleClicked (int, const kf::ui::Mouse&) final;
    kf::String getDragSourceDescription (const kf::ui::RowSet&) final;
};

class ListBox : public JuceNamed<kf::ui::ListBox>
{
public:
    explicit ListBox (const kf::String& name = {}, ListBoxModel* m = nullptr) : JuceNamed (name, m) {}
    using kf::ui::ListBox::keyPressed;
    bool keyPressed (const juce::KeyPress&);
    using kf::ui::ListBox::setSelectedRows;
    void setSelectedRows (const juce::SparseSet<int>&, juce::NotificationType = juce::sendNotification);
    juce::SparseSet<int> getSelectedRows() const;
    using kf::ui::ListBox::selectRangeOfRows;
    void setTitle (const kf::String& t) { describe (kf::ui::Role::list, t); }
    ListBoxModel* getListBoxModel() const { return dynamic_cast<ListBoxModel*> (kf::ui::ListBox::getListBoxModel()); }
};

class Viewport : public JuceNamed<kf::ui::Viewport>
{
public:
    Viewport() = default;
    // Not owned: Kalibre never handed JUCE's its content to delete.
    void setViewedComponent (kf::ui::View* v, bool owned = false) { jassert (! owned); (void) owned; kf::ui::Viewport::setViewedComponent (v); }
    kf::draw::IntRect getViewArea() const
    {
        const auto r = kf::ui::Viewport::getViewArea();
        return { (int) r.x, (int) r.y, (int) r.w, (int) r.h };
    }
    kf::draw::IntPoint getViewPosition() const { return { getViewPositionX(), getViewPositionY() }; }
    using kf::ui::Viewport::setViewPosition;
    void setViewPosition (kf::draw::IntPoint p) { setViewPosition (p.x, p.y); }
};

// One of a list, Kalibre's own (kf::ui::ComboBox, 0197 layer 4), with JUCE's
// names so a view's code moves across unchanged.
class ComboBox : public JuceNamed<kf::ui::ComboBox>
{
public:
    explicit ComboBox (const kf::String& title = {}) : JuceNamed (title) {}

    static Notify notify (juce::NotificationType n)
    {
        return n == juce::dontSendNotification ? Notify::none : n == juce::sendNotificationAsync || n == juce::sendNotification ? Notify::async : Notify::sync;
    }
    using kf::ui::ComboBox::addItem;
    void addItem (const kf::String& t, int id) { kf::ui::ComboBox::addItem (t, id); }
    void addItem (const char* t, int id) { addItem (kf::String (t), id); }
    using kf::ui::ComboBox::addItemList;
    void clear (juce::NotificationType n = juce::sendNotificationAsync) { kf::ui::ComboBox::clear (notify (n)); }
    void setSelectedId (int id, juce::NotificationType n = juce::sendNotificationAsync) { kf::ui::ComboBox::setSelectedId (id, notify (n)); }
    void setSelectedItemIndex (int i, juce::NotificationType n = juce::sendNotificationAsync) { kf::ui::ComboBox::setSelectedItemIndex (i, notify (n)); }
    void setTitle (const kf::String& t) { kf::ui::ComboBox::setTitle (t); }
    kf::String getTitle() const { return kf::ui::ComboBox::getTitle(); }
    kf::String getText() const { return kf::ui::ComboBox::getText(); }
    kf::String getItemText (int i) const { return kf::ui::ComboBox::getItemText (i); }
};

} // namespace kal::theme

namespace kal::ui
{
// Small questions (a tempo, a name) are asked inside the main window, over
// it, never in a window of their own (decision 0002). The main component
// registers itself as the host.
void setHost (juce::Component*);
juce::Component* host();
// Questions are shown near the top, just under this (the top bar), across the
// middle; plug-ins' windows step aside meanwhile, in the rack and their own.
void present (juce::Component*, juce::ModalComponentManager::Callback*, bool deleteWhenDismissed);
void setQuestionsBelow (juce::Component*);
// The main window when it's Kalibre's own (0197 layer 7): its view, and the view
// questions sit below. A question is then a small window of its own over it,
// placed the same way, and Kalibre's own windows wait while it's asked (their gate).
void setHostView (kf::ui::View* host, kf::ui::View* questionsBelow);
kf::ui::View* hostView();
juce::Rectangle<int> questionBounds (juce::Rectangle<int> host, juce::Rectangle<int> above, juce::Rectangle<int> question);
// Over Kalibre's own main window (0199 layer 5): where on the screen a question
// of this size goes (nothing if there's no own main window on the screen), and
// plug-ins' windows stepping aside while it's asked: the answer brings them back.
std::optional<juce::Rectangle<int>> ownQuestionPlace (juce::Rectangle<int> size);
std::function<void()> pluginsAside();
} // namespace kal::ui
