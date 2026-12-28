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

    Themes (View > Theme Manager, decisions 0132, 0244): the colours below are the first
    theme's; choosing another sets every one of them, the window's look with
    them, and everything is drawn again. Each theme keeps the same roles and
    the same contrast (every word 7:1); its greys lean towards its own hue.
*/

#pragma once

#include "Maths.h"

#include <array>
#include <cassert>
#include <vector>

#include "Platform.h"
#include "Controls.h"
#include "Motion.h"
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

// Text beyond ASCII (the ellipsis, dashes, key symbols) goes through here, read
// as UTF-8.
inline kf::String u8 (const char* utf8) { return kf::String::fromUTF8 (utf8); }
// A number with so many decimals; none is rounded to a whole number (0 never means every
// decimal there is: the UAT once read "502.246 Hz" and "27.9536%").
inline kf::String number (double v, int places)
{
    return places <= 0 ? kf::String (kf::roundToInt (v)) : kf::String (v, places);
}

// A sample rate as it's said: "48 kHz", "44.1 kHz", "11.025 kHz".
inline kf::String kiloHertz (double rate)
{
    int places = 0;
    for (double k = rate / 1000.0; places < 3 && std::abs (k - std::round (k)) > 1.0e-6; ++places) k *= 10.0;
    return number (rate / 1000.0, places) + " kHz";
}
} // namespace kal::ui

namespace kal { class Pen; }
namespace kal::uikf { struct Event; }

namespace kal::theme
{
// Kalibre's own colours (0199, layer 5).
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
// Kalibre's own, then those the user made (0244), in their places from builtIn() on.
const std::vector<Palette>& palettes();
int builtIn();
int currentPalette();

// A theme as it's made in the Theme Creator (0244): the colours chosen, each a role; every other
// one follows from them, and what's too close to read is moved until it does (7:1, 0023).
struct Making
{
    enum Role { window, editors, menus, lines, buttons, highlight, words, quietWords, warnings, line, recording, armAudio, armMidi, meter, loud, count };
    struct Said { const char* key; const char* name; const char* tip; };
    static const Said& said (int role);
    kf::String name;
    std::array<Colour, (size_t) count> colours {};
    bool operator== (const Making&) const = default;
};
Palette made (const Making&);
Making makingOf (const Palette&);              // to begin one from another
const std::vector<Making>& ownThemes();
void setOwnThemes (std::vector<Making>);       // up to mostOwn; the one in use is then to be used again
inline constexpr int mostOwn = 200;
// The one a settings file keeps: by its name, or, from before names were kept (0243), its place among the first eleven.
int paletteKept (const kf::String& name, int place);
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
// The same for a script whose other yellows and oranges mean something (DAW Battle Pass's coins and
// rarities): only Kalibre's yellow itself, and its shades, is the theme's accent.
Colour deviceColourKeepingGolds (Colour);
// The scripts have these themes, and Kalibre's fades, of their own, for REAPER (0210). In Kalibre
// they leave both to it, unless a test says to look at theirs: then nothing here turns a colour.
bool scriptsOwnLook();
void setScriptsOwnLook (bool);
// The same for a picture of Kalibre's own (0199 layer 7, piece 6, step 9): the same colours, pixel for pixel.
void deviceColours (kf::draw::Image&);

// Track colours offered: the grey, then fifteen strong ones, which the musician chose from a picture of them
// (0215). What a song keeps, whatever the theme, and what a dark theme shows; a light one shows a deeper one in each
// one's place: trackColour, below. Content, so not from the theme's ramp; away from the accent's yellow.
inline const std::vector<Colour>& trackColours()
{
    static const std::vector<Colour> c {
        Colour (0xffA9AFBA), Colour (0xff4C9AFF), Colour (0xff00CDB0), Colour (0xff78DC14),   // grey, blue, turquoise, lime
        Colour (0xffFFBE00), Colour (0xffFF7F1A), Colour (0xffFF6694), Colour (0xffDB66FF),   // gold, orange, rose, magenta
        Colour (0xff8590FF), Colour (0xff12C4FF), Colour (0xff14C93C), Colour (0xffBEDC00),   // indigo, sky, green, chartreuse
        Colour (0xffFF5CC4), Colour (0xffFF6652), Colour (0xffA97FFF), Colour (0xffCB8E62),   // pink, red, purple, rust
    };
    return c;
}
// A saved song's track colour: one of the paler sixteen before those (0212) is the one in its place now, any other itself.
std::uint32_t savedTrackColour (std::uint32_t);
// The browser's maps' galaxies (0213), by number: the theme's own, from its ground's hue toward its
// accent's, never quite there (the accent is what's chosen), each 4.5:1 on the darkest ground.
Colour galaxyColour (int which);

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
inline constexpr int   margin        = 16;
inline constexpr int   buttonPadding = 12;
inline constexpr float cornerRadius  = 6.0f;
inline constexpr int   focusRingWidth = 2;
inline constexpr int   tooltipColumns = 64;

// How a panel is set out and how it moves (0207), all from here, as its colours are. A panel at
// a time takes it: one that's lively (kf::ui::View::setLively).
namespace style
{
inline constexpr int   tight = 4, gap = 8, roomy = 12;             // the spaces between things
inline constexpr float cornerSmall = 4.0f, cornerPanel = 8.0f;     // a row, a panel (a button: cornerRadius)
inline constexpr kf::ui::Timing slide { 180, kf::ui::Timing::Curve::settle };    // something going to another place
inline constexpr kf::ui::Timing arrive { 200, kf::ui::Timing::Curve::settle };   // a page coming in
inline constexpr kf::ui::Timing pass { 160, kf::ui::Timing::Curve::both };         // a device's picture after a click
inline constexpr float arriveFrom = 14.0f;                          // how far a page comes, in points
}
// A set of tabs (flat buttons): the sunken strip they're on; and over them, wherever it is on its
// way to the one that's on, the accent, with the names it's over in the ink.
void drawTabGround (Pen&, kf::draw::Rect, float corner = cornerRadius, bool onSunken = false);   // onSunken: darker still
void drawTabPill (Pen&, kf::draw::Rect, const std::vector<const kf::ui::Button*>&, float corner = cornerRadius);
// A list's row, chosen or under the pointer, by how much of each it is (0 to 1): a rounded wash
// inside the row's edges.
void drawRowWash (Pen&, int width, int height, float over, float chosen);
// The chevron beside a heading that folds: right when shut, down when open, turned between.
void drawFold (Pen&, kf::draw::Point centre, float size, float open, Colour);

// One heading folding or opening in a lively list: how far its chevron has turned.
class Folding
{
public:
    explicit Folding (kf::ui::View& v) : turn (v, 1.0f) {}
    // `what` (a heading's number, a folder's path) is now open, or shut.
    void toggled (const kf::String& what, bool open) { which = what; turn.jump (open ? 0.0f : 1.0f); turn.to (open ? 1.0f : 0.0f, style::slide); }
    float openness (const kf::String& what, bool open) const { return turn.isMoving() && what == which ? turn.now() : open ? 1.0f : 0.0f; }
private:
    kf::String which;
    kf::ui::Motion turn;
};

// A favourite's star, `on` (0 to 1) of the way to filled in: it swells a little on its way.
void drawFavouriteStar (Pen&, kf::draw::Rect, float on);
// The star just clicked in a lively list, filling in or emptying.
class Starring
{
public:
    explicit Starring (kf::ui::View& v) : fill (v, 1.0f) {}
    void toggled (const kf::String& what, bool on) { which = what; fill.jump (on ? 0.0f : 1.0f); fill.to (on ? 1.0f : 0.0f, style::arrive); }
    float filled (const kf::String& what, bool on) const { return fill.isMoving() && what == which ? fill.now() : on ? 1.0f : 0.0f; }
private:
    kf::String which;
    kf::ui::Motion fill;
};

double luminance (Colour);
double contrast (Colour, Colour);
// What's written in a track's colour (0215): a clip's notes and waveform, a note's name, a hit's marks. All black in a
// dark theme, all white in a light one, the musician's choice; so a track's colour is a light one in a dark theme and
// a deep one in a light, 7:1 from them (one from elsewhere, an import's, 4.5:1). `trackColour`: what a track, clip or section that keeps this one wears now.
Colour marks();
bool whiteMarks();
Colour trackColour (Colour kept);
inline Colour trackColour (std::uint32_t kept) { return trackColour (Colour (kept)); }
// These take a colour as it's worn. A note or a hit, `shade` by its velocity: the full colour, and a softer one greyer.
Colour noteBody (Colour worn, float shade = 1.0f);
// A clip in the arrangement: the full colour, solid, and 20% see-through when it's chosen (the
// musician's numbers, 0215); a muted one nearly grey.
constexpr float clipOpacity (bool chosen) { return chosen ? 0.8f : 1.0f; }
Colour clipBody (Colour worn, bool muted);
Colour clearOf (Colour, Colour behind, double ratio = 4.5);   // a shape's colour, its hue kept, as far from what's behind it as it needs to be seen
// The slight shade over a clip, a note and a waveform (0212): a picture, clear at one end,
// stretched to whatever wears it, lighter at the top. clipShade and noteShade whiten to the top under black marks and darken to the foot under white,
// so those read as well all the way down; waveShade
// goes toward the ground it's on.
const kf::draw::PictureRef& clipShade (bool words = false);   // words: an FX clip's, in the text's colour
const kf::draw::PictureRef& noteShade();
kf::draw::PictureRef waveShade (Colour ground);
Colour lit (Colour, float howMuch);   // a note or a sample as the playhead's on it (0207): so much lighter, 0 to 1

float scale();                 // the Text Size, 1.0 = 100%
// View > Text Size's choices, in percent, smallest first (50% to 200%).
inline const std::vector<int>& textSizes() { static const std::vector<int> s { 50, 75, 90, 100, 110, 125, 150, 200 }; return s; }
void setScale (float);
inline int px (int points) { return kf::roundToInt ((float) points * scale()); }

// The theme's font, at the Text Size (0199 layer 7, piece 6, step 11): what it's measured
// and drawn in.
kf::draw::Font font (float points = bodyPoints, bool bold = false);
// The tick before a menu item that's ticked, `height` high and twice as wide.
kf::draw::Shape tickShape (float height);
inline kf::draw::Font drawFont (float points = bodyPoints, bool bold = false) { return font (points, bold); }

// A control reached with Tab is ringed in focusRing, inside its bounds.
void drawFocusRing (Pen&, kf::draw::Rect, float radius = cornerRadius);   // the same, in Kalibre's own view

// Tooltips broken into lines of about 64 characters.
kf::String wrapTip (const kf::String&);

// A tip's lines as laid out: each line's words and where they go (from the top left),
// and the size of the whole.
struct TipLayout
{
    struct Line { kf::String words; kf::draw::Rect area; };
    std::vector<Line> lines;
    float width = 0, height = 0;
};
TipLayout layOutTip (const kf::String&);

// The theme's look for Kalibre's own controls, menus, tips and questions (kf::ui::Look,
// 0197 layer 4): made, it's the look of Kalibre's own controls until it goes.
class LookAndFeel : public kf::ui::Look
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
    int defaultScrollbarWidth() override { return 8; }
    kf::draw::Colour listBackground() override;
    kf::draw::Colour listOutline() override;
    TreeColours treeColours() override;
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
    // Kalibre's own menu bar (Windows and Linux, 0199 layer 7).
    int menuBarItemWidth (const kf::String&, int barHeight) override;
    void drawMenuBarBackground (kf::draw::Canvas&, float width, float height, bool overBar) override;
    void drawMenuBarItem (kf::draw::Canvas&, float width, float height, int index, const kf::String&, bool over, bool open, bool overBar) override;
    // Kalibre's drawn Open and Save panel (Linux with neither kdialog nor zenity, 0199
    // layer 7): the plain rows in Kalibre's colours, the size and date readable.
    void drawFileBrowserRow (kf::draw::Canvas&, float width, float height, const kf::String& filename, const kf::String& size,
                             const kf::String& time, bool isDirectory, bool chosen) override;
    kf::draw::Colour fileBrowserArrow() override;
    void drawFileChooserHeader (kf::draw::Canvas&, kf::draw::Rect, const kf::String& title, const kf::String& instructions) override;
    void drawMenuItem (kf::draw::Canvas&, kf::draw::Rect, const kf::ui::Menu::Item&, bool highlighted, bool hasSubMenu) override;
    void drawMenuHeader (kf::draw::Canvas&, kf::draw::Rect, const kf::String&) override;
    void drawMenuScrollArrow (kf::draw::Canvas&, kf::draw::Rect, bool up) override;
};

//==============================================================================
// One of Kalibre's own controls (0197 layer 4) with the names the app's views call (its
// place in whole numbers, its words, its tip). A child like any other (add (it), or
// jucePart.add (it)); hidden until added.
template <typename Control>
class AppControl : public Control
{
public:
    template <typename... Args>
    explicit AppControl (Args&&... args) : Control (std::forward<Args> (args)...) { this->setVisible (false); }

    void setButtonText (const kf::String& t) { Control::setButtonText (t); }
    kf::String getButtonText() const { return Control::getButtonText(); }
    kf::String getTitle() const { return this->title(); }
    void setTooltip (const kf::String& t)
    {
        kf::ui::View::setTooltip (t);
        this->setHelp (t);   // a screen reader's help is the tip
    }
    template <typename C = Control> void setToggleState (bool on, bool notify) { C::setToggleState (on, notify); }
    using kf::ui::View::setBounds;
    void setBounds (kf::draw::IntRect r) { kf::ui::View::setBounds (r.toFloat()); }
    void setBounds (int x, int y, int w, int h) { setBounds (kf::draw::IntRect (x, y, w, h)); }
    kf::draw::IntRect getBounds() const { return { getX(), getY(), this->getWidth(), this->getHeight() }; }
    kf::draw::IntRect getLocalBounds() const { return { 0, 0, this->getWidth(), this->getHeight() }; }
    int getX() const { return (int) this->bounds().x; }
    int getY() const { return (int) this->bounds().y; }
    int getRight() const { return getX() + this->getWidth(); }
    int getBottom() const { return getY() + this->getHeight(); }
};

//==============================================================================
// A house button: dark ink on light grey, yellow when on, a title for
// VoiceOver, its tip shown when the pointer rests on it. Space presses it
// only when the keyboard brought it the focus (Tab, as with the Mac's
// keyboard navigation): a button that was just given the focus back by the
// window lets Space play (the musician's report: Space pressed Devices).
// Kalibre's own (kf::ui::Button, 0197 layer 4), drawn by the theme.
class HouseButton : public AppControl<kf::ui::Button>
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

// A tick and its words: Kalibre's own, drawn by the theme.
using TickBox = AppControl<kf::ui::TickBox>;

// A slider or a knob: Kalibre's own, drawn by the theme, with the app's names for its
// kinds and its box.
class Slider : public AppControl<kf::ui::Slider>
{
public:
    using Style = kf::ui::Slider::Style;
    using Box = kf::ui::Slider::TextBox;
    static constexpr Style LinearHorizontal = Style::linearHorizontal, LinearVertical = Style::linearVertical,
                           Rotary = Style::rotary, RotaryHorizontalDrag = Style::rotaryHorizontalDrag,
                           RotaryVerticalDrag = Style::rotaryVerticalDrag, RotaryHorizontalVerticalDrag = Style::rotaryHorizontalVerticalDrag;
    static constexpr Box NoTextBox = Box::none, TextBoxLeft = Box::left, TextBoxRight = Box::right,
                         TextBoxAbove = Box::above, TextBoxBelow = Box::below;

    explicit Slider (Style s = LinearHorizontal, Box b = TextBoxLeft) : AppControl (s, b) {}

    void setTitle (const kf::String& t) { kf::ui::Slider::setTitle (t); }
    void setTextValueSuffix (const kf::String& s) { kf::ui::Slider::setTextValueSuffix (s); }
};

// Words in a box, Kalibre's own (kf::ui::Label, 0197 layer 4), in a label's font (15
// high) and with the app's names.
class Label : public AppControl<kf::ui::Label>
{
public:
    explicit Label (const kf::String& name = {}, const kf::String& text = {}) : AppControl (text)
    {
        (void) name;
        setFont (kf::draw::ofHeight (15.0f));   // 15 high, not 15 points
    }
    kf::String getText() const { return kf::ui::Label::getText(); }
    void setFont (const kf::draw::Font& f) { kf::ui::Label::setFont (f); }
    void setJustificationType (int justify) { kf::ui::Label::setJustificationType (justify); }   // kf::draw::Justify
};

// A box to type a line into, Kalibre's own (kf::ui::TextBox, 0197 layer 5), with the
// app's names.
class TextBox : public AppControl<kf::ui::TextBox>
{
public:
    TextBox() = default;
    void setText (const kf::String& t, bool sendTextChangeMessage = true) { kf::ui::TextBox::setText (t, sendTextChangeMessage); }
    kf::String getText() const { return kf::ui::TextBox::getText(); }
    kf::String getHighlightedText() const { return kf::ui::TextBox::getHighlightedText(); }
    // In the theme's second grey, whichever theme it is now; or a colour that stays.
    void setTextToShowWhenEmpty (const kf::String& t) { hintOfTheme = true; kf::ui::TextBox::setTextToShowWhenEmpty (t, textSecondary); }
    void setTextToShowWhenEmpty (const kf::String& t, Colour c) { hintOfTheme = false; kf::ui::TextBox::setTextToShowWhenEmpty (t, c); }
    void themeChanged() override
    {
        if (hintOfTheme) setTextToShowWhenEmpty (getTextToShowWhenEmpty());
        kf::ui::TextBox::themeChanged();
    }
    void setInputRestrictions (int maxLength, const kf::String& allowed = {}) { kf::ui::TextBox::setInputRestrictions (maxLength, allowed); }
    void setJustification (int justify) { kf::ui::TextBox::setJustification (justify); }   // kf::draw::Justify
    void setFont (const kf::draw::Font& f) { kf::ui::TextBox::setFont (f); }
    void setTitle (const kf::String& t) { describe (isReadOnly() ? kf::ui::Role::text : kf::ui::Role::textBox, t, description()); }
    void insertTextAtCaret (const kf::String& t) { kf::ui::TextBox::insertTextAtCaret (t); }
    bool hasKeyboardFocus (bool) const { return kf::ui::View::hasKeyboardFocus(); }
    // A tip: shown when the pointer rests on it, and a screen reader's help.
    void setTooltip (const kf::String& t) { kf::ui::View::setTooltip (t); }

private:
    bool hintOfTheme = false;
};

// A scroll bar and a scroll view, Kalibre's own (kf::ui::ScrollBar and
// kf::ui::Viewport, 0197 layer 4), with the app's names.
class ScrollBar : public AppControl<kf::ui::ScrollBar>
{
public:
    explicit ScrollBar (bool vertical) : AppControl (vertical) {}
};

// A list, Kalibre's own (kf::ui::ListBox, 0197 layer 4), with the app's names:
// its model draws with a Pen and hears clicks as the app's events; a
// drag is described as Kalibre's list's are (its words, from the rows chosen).
class ListBoxModel : public kf::ui::ListBoxModel
{
public:
    virtual void paintListBoxItem (int row, Pen&, int width, int height, bool selected) = 0;
    virtual void listBoxItemClicked (int, const uikf::Event&) {}
    virtual void listBoxItemDoubleClicked (int, const uikf::Event&) {}

    void paintListBoxItem (int, kf::draw::Canvas&, int, int, bool) final;
    void listBoxItemClicked (int, const kf::ui::Mouse&) final;
    void listBoxItemDoubleClicked (int, const kf::ui::Mouse&) final;
};

// A row's key (ListBoxModel::rowKey), from words only that row has; never 0.
inline std::uint64_t keyFor (const std::string& words) { return (std::uint64_t) std::hash<std::string>() (words) | 1u; }

class ListBox : public AppControl<kf::ui::ListBox>
{
public:
    explicit ListBox (const kf::String& name = {}, ListBoxModel* m = nullptr) : AppControl (name, m) {}
    using kf::ui::ListBox::selectRangeOfRows;
    void setTitle (const kf::String& t) { describe (kf::ui::Role::list, t); }
    ListBoxModel* getListBoxModel() const { return dynamic_cast<ListBoxModel*> (kf::ui::ListBox::getListBoxModel()); }
};

class Viewport : public AppControl<kf::ui::Viewport>
{
public:
    Viewport() = default;
    // Not owned: what it shows is never its to delete.
    void setViewedComponent (kf::ui::View* v, bool owned = false) { assert (! owned); (void) owned; kf::ui::Viewport::setViewedComponent (v); }
    kf::draw::IntRect getViewArea() const
    {
        const auto r = kf::ui::Viewport::getViewArea();
        return { (int) r.x, (int) r.y, (int) r.w, (int) r.h };
    }
    using kf::ui::Viewport::setViewPosition;
    void setViewPosition (kf::draw::IntPoint p) { setViewPosition (p.x, p.y); }
};

// One of a list, Kalibre's own (kf::ui::ComboBox, 0197 layer 4), with the app's names.
class ComboBox : public AppControl<kf::ui::ComboBox>
{
public:
    explicit ComboBox (const kf::String& title = {}) : AppControl (title) {}

    using kf::ui::ComboBox::addItem;
    void addItem (const kf::String& t, int id) { kf::ui::ComboBox::addItem (t, id); }
    void addItem (const char* t, int id) { addItem (kf::String (t), id); }
    using kf::ui::ComboBox::addItemList;
    void setTitle (const kf::String& t) { kf::ui::ComboBox::setTitle (t); }
    kf::String getTitle() const { return kf::ui::ComboBox::getTitle(); }
    kf::String getText() const { return kf::ui::ComboBox::getText(); }
    kf::String getItemText (int i) const { return kf::ui::ComboBox::getItemText (i); }
};

} // namespace kal::theme

namespace kal::ui
{
// Small questions (a tempo, a name) are asked over the main window, never in a
// window of their own inside it (decision 0002). The main window when it's
// Kalibre's own (0197 layer 7): its view, and the view questions sit below. A
// question is a small window of its own over it, near the top, just under the
// top bar, across the middle, and Kalibre's own windows wait while it's asked
// (their gate).
void setHostView (kf::ui::View* host, kf::ui::View* questionsBelow);
kf::ui::View* hostView();
kf::draw::IntRect questionBounds (kf::draw::IntRect host, kf::draw::IntRect above, kf::draw::IntRect question);
// Over Kalibre's own main window (0199 layer 5): where on the screen a question
// of this size goes (nothing if there's no own main window on the screen), and
// plug-ins' windows, in the rack and their own, stepping aside while it's
// asked: the answer brings them back.
std::optional<kf::draw::IntRect> ownQuestionPlace (int width, int height);
std::function<void()> pluginsAside();
} // namespace kal::ui
