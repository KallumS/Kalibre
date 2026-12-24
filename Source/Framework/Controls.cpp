#include "Controls.h"
#include "Motion.h"

#include "Maths.h"
#include "Messages.h"

#include <unordered_map>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace kf::ui
{
namespace
{
Look* current = nullptr;
}

void setLook (Look* l) { current = l; }
Look* look() { return current; }
Look* lookFor (const View& v)
{
    for (auto* at = &v; at != nullptr; at = at->parent())
        if (auto* own = at->getLook()) return own;
    return current;
}

// ---- Button ----

Button::Button (const String& text) : words (text), alive (std::make_shared<bool> (true))
{
    setWantsKeyboardFocus (true);
    describeAgain();
}

Button::~Button() { *alive = false; }

// ---- its fades (0207) ----

struct Button::Fades
{
    explicit Fades (Button& b) : over (b, b.over ? 1.0f : 0.0f), down (b, b.isDown() ? 1.0f : 0.0f), on (b, b.on ? 1.0f : 0.0f) {}
    Motion over, down, on;
};

void Button::fade()
{
    // Made as it's first drawn, so it's always from what was seen (Button::paint).
    if (fades != nullptr)
    {
        // Quicker to answer than to let go.
        fades->over.to (over ? 1.0f : 0.0f, { over ? 90.0 : 160.0 });
        fades->down.to (isDown() ? 1.0f : 0.0f, { isDown() ? 40.0 : 160.0 });
        fades->on.to (on ? 1.0f : 0.0f, { 160.0 });
    }
    repaint();
}

Button::Shown Button::shown() const
{
    if (fades != nullptr) return { fades->over.now(), fades->down.now(), fades->on.now() };
    return { over ? 1.0f : 0.0f, isDown() ? 1.0f : 0.0f, on ? 1.0f : 0.0f };
}

void Button::setButtonText (const String& t)
{
    if (t == words) return;
    words = t;
    describeAgain();
    repaint();
}

void Button::setTitle (const String& t) { givenTitle = t; describeAgain(); }
void Button::setDescription (const String& d) { givenDescription = d; describeAgain(); }

void Button::describeAgain()
{
    // Heard as a radio button when it's in a group, else as itself; its title, else its words.
    describe (group != 0 ? Role::radio : ownRole, givenTitle.isEmpty() ? words : givenTitle, givenDescription);
}

void Button::setClickingTogglesState (bool t)
{
    clickToggles = t;
    describeAgain();
    if (peer() != nullptr) peer()->described();   // a tick now, or none: heard again
}

void Button::setRadioGroupId (int id, bool notify)
{
    if (id == group) return;
    group = id;
    if (on) turnOffOthers (notify);
    describeAgain();
}

void Button::setOnColours (std::optional<draw::Colour> left, std::optional<draw::Colour> right)
{
    onFill = left;
    onFillRight = right;
    repaint();
}

// Its group's other buttons (its siblings with the same number) turned off, in their
// order; stopping if one's being turned off takes this away.
void Button::turnOffOthers (bool notify)
{
    if (group == 0 || parent() == nullptr) return;
    const auto stillHere = alive;
    const std::vector<View*> siblings (parent()->children());
    for (auto* v : siblings)
    {
        auto* other = dynamic_cast<Button*> (v);
        if (other == nullptr || other == this || other->group != group) continue;
        other->setToggleState (false, notify);
        if (! *stillHere) return;
    }
}

// On or off: the group's others off first; then, if told, its click and its change are
// sent (any of which may take it away); then a screen reader is told.
void Button::setToggleState (bool shouldBeOn, bool notify)
{
    if (shouldBeOn == on) return;
    const auto stillHere = alive;
    if (shouldBeOn)
    {
        turnOffOthers (notify);
        if (! *stillHere) return;
    }
    on = shouldBeOn;
    fade();
    if (notify)
    {
        sendClick();
        if (! *stillHere) return;
        if (onStateChange) onStateChange();
        if (! *stillHere) return;
    }
    if (auto* p = peer()) p->valueSaid();
}

// A click: one that toggles turns it over (a radio button only ever on), which sends the
// click itself; one that changes nothing just sends it.
void Button::clicked()
{
    const bool turnsTo = group != 0 || ! on;
    if (clickToggles && turnsTo != on)
    {
        setToggleState (turnsTo, true);
        return;
    }
    sendClick();
}

void Button::sendClick()
{
    const auto stillHere = alive;
    if (clickHeard) clickHeard();
    if (*stillHere && onClick) onClick();
}

void Button::click()
{
    if (isEnabled()) clicked();
}

// A click from a key or a screen reader: a moment later, shown held for a tenth of a second.
void Button::triggerClick()
{
    messages::post ([stillHere = alive, this]
    {
        if (! *stillHere || ! isEnabled()) return;
        flashing = true;
        fade();
        Timer::callAfterDelay (100, [stillHere, this]
        {
            if (! *stillHere) return;
            flashing = false;
            fade();
        });
        clicked();
    });
}

bool Button::activate()
{
    triggerClick();
    return true;
}

bool Button::toggle()
{
    if (! isToggleable()) return false;
    if (isEnabled()) setToggleState (! on, true);
    return true;
}

bool Button::keyPressed (const Key& k)
{
    if (isEnabled() && k.code() == Key::enter)
    {
        triggerClick();
        return true;
    }
    return false;
}

void Button::mouseEnter (const Mouse&) { over = true; fade(); }
void Button::mouseExit (const Mouse&) { over = false; down = false; fade(); }

void Button::mouseDown (const Mouse&)
{
    over = true;
    down = isEnabled() && isVisible();
    fade();
}

void Button::mouseDrag (const Mouse& m)
{
    const bool now = hitTest (m.position);
    if (now != over) { over = now; fade(); }
}

// A click counts when it was pressed here and let go over it (as it was last seen by a drag).
void Button::mouseUp (const Mouse& m)
{
    const bool counts = down && over && isEnabled();
    over = hitTest (m.position);
    down = false;
    fade();
    if (counts) clicked();
}

void Button::enablementChanged()
{
    if (! isEnabled()) down = false;
    fade();
}

void Button::visibilityChanged()
{
    flashing = false;
    down = false;
    if (fades != nullptr) fade();
}

void Button::paint (draw::Canvas& c)
{
    if (isLively() != (fades != nullptr)) { if (fades != nullptr) fades.reset(); else fades = std::make_unique<Fades> (*this); }
    if (auto* l = lookFor (*this)) { l->drawButton (c, *this, over, isDown()); return; }
    // Plain: a box and its words.
    c.setColour (draw::Colour (on ? 0xff4a7bd0u : 0xff3a3a3au));
    c.fillRect (localBounds());
    c.setColour (draw::Colour (0xffffffffu));
    c.drawText (words, localBounds(), draw::centred, true);
}

float Button::idealWidth (float height)
{
    if (auto* l = lookFor (*this)) return l->buttonWidth (*this, height);
    return height;
}

// ---- TickBox ----

TickBox::TickBox (const String& text) : Button (text)
{
    setClickingTogglesState (true);
    ownRole = Role::toggle;   // heard as a tick box
    describeAgain();
}

void TickBox::paint (draw::Canvas& c)
{
    if (auto* l = lookFor (*this)) { l->drawTickBox (c, *this, isOver(), isDown()); return; }
    const float s = std::min (16.0f, localBounds().h - 4.0f);
    c.setColour (draw::Colour (getToggleState() ? 0xff4a7bd0u : 0xff3a3a3au));
    c.fillRect ({ 2.0f, (localBounds().h - s) * 0.5f, s, s });
    c.setColour (draw::Colour (0xffffffffu));
    c.drawText (getButtonText(), { s + 10.0f, 0.0f, localBounds().w - s - 10.0f, localBounds().h }, draw::centredLeft, true);
}

} // namespace kf::ui

namespace kf::ui
{
// ---- ValueRange: a value's place from 0 to 1 along its range, skewed or not ----

namespace
{
double clamp01 (double v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
double signOf (double v) { return v < 0 ? -1.0 : 1.0; }
}

// Along the range, then skewed: raised to the skew; or, skewed from the middle, the
// distance from the middle raised to it, the same each way.
double ValueRange::convertTo0to1 (double v) const
{
    if (to0to1) return clamp01 (to0to1 (start, end, v));
    const auto along = clamp01 ((v - start) / (end - start));
    if (skew == 1.0) return along;
    if (! symmetricSkew) return std::pow (along, skew);
    const auto fromMiddle = 2.0 * along - 1.0;
    return (1.0 + std::pow (std::abs (fromMiddle), skew) * signOf (fromMiddle)) / 2.0;
}

// The other way: the skew's root (by its logarithm), then across the range.
double ValueRange::convertFrom0to1 (double along) const
{
    along = clamp01 (along);
    if (from0to1) return from0to1 (start, end, along);
    if (! symmetricSkew)
    {
        if (skew != 1.0 && along > 0) along = std::exp (std::log (along) / skew);
        return start + (end - start) * along;
    }
    auto fromMiddle = 2.0 * along - 1.0;
    if (skew != 1.0 && fromMiddle != 0) fromMiddle = std::exp (std::log (std::abs (fromMiddle)) / skew) * signOf (fromMiddle);
    return start + (end - start) / 2.0 * (1.0 + fromMiddle);
}

double ValueRange::snapToLegalValue (double v) const
{
    if (snap) return snap (start, end, v);
    if (interval > 0) v = start + interval * std::floor ((v - start) / interval + 0.5);
    return (v <= start || end <= start) ? start : (v >= end ? end : v);
}

// The skew that puts `centre` halfway along.
void ValueRange::setSkewForCentre (double centre)
{
    symmetricSkew = false;
    skew = std::log (0.5) / std::log ((centre - start) / (end - start));
}

namespace
{
std::vector<String> tipLines (const String& t)
{
    std::vector<String> lines;
    std::string line;
    for (char c : t.toStdString())
    {
        if (c == '\n') { lines.push_back (String (line)); line.clear(); }
        else if (c != '\r') line += c;
    }
    lines.push_back (String (line));
    return lines;
}
}

// The plain tip: its words, a line each at 13, and 14 by 6 points round them.
draw::Point Look::tipSize (const String& t)
{
    float w = 0, h = 0;
    for (auto& line : tipLines (t))
    {
        const auto l = draw::measurer().layOut (line, draw::Font { 13.0f });
        w = std::max (w, l.width);
        h += l.height();
    }
    return { std::ceil (w) + 14.0f, std::ceil (h) + 6.0f };
}

void Look::drawTip (draw::Canvas& c, const String& t, draw::Rect area)
{
    c.setColour (draw::Colour (0xffeeeebbu));
    c.fillRect (area);
    c.setColour (draw::Colour (0xff000000u));
    c.drawRect (area, 1.0f);
    float y = area.y + 3.0f;
    for (auto& line : tipLines (t))
    {
        const auto l = draw::measurer().layOut (line, draw::Font { 13.0f });
        c.setFont (draw::Font { 13.0f });
        c.drawText (line, { area.x + 7.0f, y, area.w - 14.0f, l.height() }, draw::Justify::centredLeft, false);
        y += l.height();
    }
}

// A drawn menu's plain look (0199 layer 5): its font 17 high (less, to fit the items'
// height), black on white; the app's look draws Kalibre's.
draw::Point Look::menuItemSize (const String& measured, bool separator, int standardHeight)
{
    if (separator) return { 50.0f, (float) (standardHeight > 0 ? standardHeight / 10 : 10) };
    float fontHeight = 17.0f;
    if (standardHeight > 0 && fontHeight > (float) standardHeight / 1.3f) fontHeight = (float) standardHeight / 1.3f;
    const int h = standardHeight > 0 ? standardHeight : (int) std::lround (fontHeight * 1.3f);
    const auto w = draw::measurer().layOut (measured, draw::Font { fontHeight }).width;
    return { (float) ((int) std::lround (w) + h * 2), (float) h };
}

// A file panel's row, plainly: lit when chosen; an icon in the
// first 32 points (a folder's or a page's); the name, and for a file in a row
// wider than 450 its size and when it changed, smaller, at its right.
void Look::drawFileBrowserRowPlain (draw::Canvas& c, float width, float height, const String& filename, const String& size,
                                    const String& time, bool isDirectory, bool chosen, draw::Colour highlight, draw::Colour text,
                                    draw::Colour dim, draw::Colour icon)
{
    if (chosen) { c.setColour (highlight); c.fillAll(); }
    const int x = 32;
    {
        // The icon, within 2, 2, 28 wide, the row less 4 high, kept to its shape and centred.
        const float boxW = (float) x - 4.0f, boxH = height - 4.0f;
        const float aspect = isDirectory ? 0.8f : 1.25f;   // height over width
        float w = std::min (boxW, boxH / aspect), h = w * aspect;
        w = std::min (w, 18.0f);
        h = w * aspect;
        const float ix = 2.0f + (boxW - w) * 0.5f, iy = 2.0f + (boxH - h) * 0.5f;
        draw::Path p;
        if (isDirectory)
        {
            p.startNewSubPath (ix, iy + h * 0.15f);
            p.lineTo (ix + w * 0.4f, iy + h * 0.15f);
            p.lineTo (ix + w * 0.5f, iy + h * 0.3f);
            p.lineTo (ix + w, iy + h * 0.3f);
            p.lineTo (ix + w, iy + h);
            p.lineTo (ix, iy + h);
            p.closeSubPath();
        }
        else
        {
            p.startNewSubPath (ix, iy);
            p.lineTo (ix + w * 0.65f, iy);
            p.lineTo (ix + w, iy + h * 0.28f);
            p.lineTo (ix + w, iy + h);
            p.lineTo (ix, iy + h);
            p.closeSubPath();
        }
        c.setColour (icon.withMultipliedAlpha (isDirectory ? 0.55f : 0.35f));
        c.fillPath (p);
    }
    c.setColour (text);
    c.setFont (draw::Font { height * 0.7f });
    if (width > 450 && ! isDirectory)
    {
        const auto sizeX = (int) std::lround (width * 0.7f);
        const auto dateX = (int) std::lround (width * 0.8f);
        c.drawFittedText (filename, { (float) x, 0, (float) (sizeX - x), height }, draw::Justify::centredLeft, 1, 0.7f);
        c.setFont (draw::Font { height * 0.5f });
        c.setColour (dim);
        c.drawFittedText (size, { (float) sizeX, 0, (float) (dateX - sizeX - 8), height }, draw::Justify::centredRight, 1, 0.7f);
        c.drawFittedText (time, { (float) dateX, 0, width - 8.0f - (float) dateX, height }, draw::Justify::centredRight, 1, 0.7f);
    }
    else
        c.drawFittedText (filename, { (float) x, 0, width - (float) x, height }, draw::Justify::centredLeft, 1, 0.7f);
}

// A file panel's heading, plainly: the title bold at 17, then (when there are any) a line
// left empty and the instructions at 14, centred, each line as tall as its font (no line
// made of the line breaks at the end).
namespace
{
int wrappedLines (const String& words, draw::Font f, float width)
{
    if (words.isEmpty()) return 0;
    int lines = 1;
    float x = 0;
    const auto space = draw::measurer().layOut (" ", f).width;
    String word;
    auto place = [&]
    {
        if (word.isEmpty()) return;
        const auto w = draw::measurer().layOut (word, f).width;
        if (x > 0 && x + w > width) { ++lines; x = 0; }
        x += w + space;
        word = {};
    };
    for (auto ch : words.toStdString())
    {
        if (ch == '\n') { place(); ++lines; x = 0; continue; }
        if (ch == ' ') { place(); continue; }
        word += String (std::string (1, ch));
    }
    place();
    return lines;
}
} // namespace

float Look::fileChooserHeaderHeightPlain (const String& title, const String& instructions, float width)
{
    const draw::Font titleFont { 17.0f, true }, words { 14.0f };
    const int lines = wrappedLines (instructions, words, width);
    return titleFont.height + (lines > 0 ? titleFont.height + (float) lines * words.height : 0.0f);
}

void Look::drawFileChooserHeaderPlain (draw::Canvas& c, draw::Rect area, const String& title, const String& instructions, draw::Colour text)
{
    const draw::Font titleFont { 17.0f, true }, words { 14.0f };
    c.setColour (text);
    c.setFont (titleFont);
    c.drawText (title, area.withHeight (titleFont.height), draw::Justify::centred, true);
    if (instructions.isEmpty()) return;
    c.setFont (words);
    const auto rest = area.withTrimmedTop (2.0f * titleFont.height);
    c.drawFittedText (instructions, rest, draw::Justify::centredTop, std::max (1, (int) (rest.h / words.height)), 1.0f);
}

// A menu bar name's width, plainly: its words at 0.7 of the bar's height, and the bar's height.
int Look::menuBarItemWidth (const String& name, int barHeight)
{
    const auto w = draw::measurer().layOut (name, draw::Font { (float) barHeight * 0.7f }).width;
    return (int) std::lround (w) + barHeight;
}

void Look::drawMenuBarBackground (draw::Canvas& c, float w, float h, bool)
{
    c.setColour (draw::Colour (0xffeeeeeeu));
    c.fillAll();
    c.setColour (draw::Colour (0x33000000u));
    c.fillRect ({ 0, h - 1, w, 1 });
}

void Look::drawMenuBarItem (draw::Canvas& c, float w, float h, int, const String& name, bool over, bool open, bool)
{
    if (over || open)
    {
        c.setColour (draw::Colour (0x22000000u));
        c.fillRect ({ 0, 0, w, h });
    }
    c.setColour (draw::Colour (0xff000000u));
    c.setFont (draw::Font { h * 0.7f });
    c.drawFittedText (name, { 0, 0, w, h }, draw::centred, 1, 0.0f);
}

draw::Point Look::menuHeaderSize (const String& t)
{
    const auto s = menuItemSize (t, false, 0);
    const int w = (int) s.x, h = (int) s.y;
    return { (float) (w + w / 4), (float) (h + h / 2) };
}

void Look::drawMenuBackground (draw::Canvas& c, float w, float h)
{
    c.setColour (draw::Colour (0xffffffffu));
    c.fillAll();
    c.setColour (draw::Colour (0x99000000u));
    c.drawRect ({ 0, 0, w, h }, 1.0f);
}

void Look::drawMenuItem (draw::Canvas& c, draw::Rect a, const Menu::Item& item, bool highlighted, bool hasSubMenu)
{
    if (item.isSeparator())
    {
        c.setColour (draw::Colour (0x4d000000u));
        c.fillRect ({ a.x + 5.0f, a.y + std::round (a.h * 0.5f - 0.5f), a.w - 10.0f, 1.0f });
        return;
    }
    const draw::Rect r { a.x + 1.0f, a.y + 1.0f, a.w - 2.0f, a.h - 2.0f };
    if (highlighted && item.enabled)
    {
        c.setColour (draw::Colour (0x991111aau));
        c.fillRect (r);
        c.setColour (draw::Colour (0xffffffffu));
    }
    else
        c.setColour (draw::Colour (item.coloured ? item.colour : 0xff000000u).withMultipliedAlpha (item.enabled ? 1.0f : 0.5f));
    const float font = std::min (17.0f, r.h / 1.3f);
    c.setFont (draw::Font { font });
    const float left = r.x + std::min (5.0f, a.w / 20.0f) + font;
    if (item.ticked) c.fillEllipse ({ r.x + 5.0f + font * 0.3f, r.y + r.h * 0.5f - font * 0.2f, font * 0.4f, font * 0.4f });
    const float right = r.right() - 5.0f - (hasSubMenu ? 10.0f : 0.0f) - 3.0f;
    if (hasSubMenu) c.drawText (">", { right, r.y, 10.0f, r.h }, draw::Justify::centred, false);
    c.drawFittedText (item.text, { left, r.y, right - left, r.h }, draw::Justify::centredLeft, 1, 0.0f);
    if (item.keys.isNotEmpty())
    {
        c.setFont (draw::Font { font * 0.75f });
        c.drawText (item.keys, { left, r.y, right - left, r.h }, draw::Justify::centredRight, true);
    }
}

void Look::drawMenuHeader (draw::Canvas& c, draw::Rect a, const String& t)
{
    c.setColour (draw::Colour (0xff000000u));
    c.setFont (draw::Font { 17.0f, true });
    c.drawFittedText (t, { a.x + 12.0f, a.y, a.w - 16.0f, (float) (int) (a.h * 0.8f) }, draw::Justify::bottomLeft, 1, 0.0f);
}

void Look::drawMenuScrollArrow (draw::Canvas& c, draw::Rect a, bool up)
{
    const float h = a.h, hw = a.x + a.w * 0.5f, arrowW = h * 0.3f, y1 = a.y + h * (up ? 0.6f : 0.3f), y2 = a.y + h * (up ? 0.3f : 0.6f);
    draw::Path p;
    p.moveTo (hw - arrowW, y1);
    p.lineTo (hw + arrowW, y1);
    p.lineTo (hw, y2);
    p.close();
    c.setColour (draw::Colour (0x80000000u));
    c.fillPath (p);
}

int Look::sliderThumbRadius (const Slider& s)
{
    return std::min ({ 7, s.getHeight() / 2, s.getWidth() / 2 }) + 2;   // at most 9, less in a small slider
}

// ---- Slider ----

namespace
{
constexpr double pi = 3.14159265358979323846;
// Equal, or apart by less than a double's own step at their size (or than the least double).
bool nearly (double a, double b)
{
    if (a == b) return true;
    const auto diff = std::abs (a - b);
    return diff < std::numeric_limits<double>::min() || diff < std::numeric_limits<double>::epsilon() * std::max (std::abs (a), std::abs (b));
}
double smallestAngleBetween (double a1, double a2)
{
    return std::min ({ std::abs (a1 - a2), std::abs (a1 + 2 * pi - a2), std::abs (a2 + 2 * pi - a1) });
}

// The decimal places that show every value at this interval: 7, less one for each zero
// the interval ends with in ten-millionths; 7 with none.
int placesFor (double interval)
{
    if (nearly (interval, 0.0)) return 7;
    int places = 7;
    for (int tenMillionths = std::abs ((int) std::lround (interval * 10000000)); tenMillionths % 10 == 0 && places > 0; tenMillionths /= 10)
        --places;
    return places;
}

// A drag's or the wheel's new place along: a knob that goes round wraps, anything else stops at its ends.
double keptAlong (double along, bool wraps) { return wraps ? along - std::floor (along) : clamp01 (along); }
}

// Its value in words, typed into on a click: the screen reader passes over it (the
// slider says its value), and the wheel over it does nothing.
class Slider::ValueBox : public View
{
public:
    explicit ValueBox (Slider& s) : slider (s) { setWantsKeyboardFocus (false); }
    void paint (draw::Canvas& c) override
    {
        if (peer() != nullptr && peer()->typing()) return;   // the box typed into covers it
        if (auto* l = lookFor (*this)) { l->drawSliderValue (c, slider, localBounds(), slider.boxText()); return; }
        c.setColour (draw::Colour (slider.isEnabled() ? 0xffffffffu : 0x80ffffffu));
        c.drawFittedText (slider.boxText(), localBounds(), draw::centred, 1, 0.0f);
    }
    void mouseWheel (const Mouse&, const Wheel&) override {}
    void mouseUp (const Mouse& m) override
    {
        if (slider.editable && isEnabled() && hitTest (m.position) && ! (m.movedSinceDown || m.isPopupMenu()))
            startTyping();
    }
    void startTyping()
    {
        if (peer() == nullptr || peer()->typing()) return;
        const auto style = lookFor (*this) != nullptr ? lookFor (*this)->sliderTyping (slider) : TextEditStyle {};
        peer()->startTyping (slider.boxText(), style, [stillHere = slider.alive, this] (const String& t)
        {
            if (*stillHere) slider.textTyped (t);
        });
    }
    void endTyping (bool discard) { if (peer() != nullptr && peer()->typing()) peer()->endTyping (discard); }
    Slider& slider;
};

// A change that isn't a drag told as one: its start now, its end when this goes.
struct Slider::DragNote
{
    explicit DragNote (Slider& s) : slider (s), stillHere (s.alive) { slider.sendDragStart(); }
    ~DragNote() { if (*stillHere) slider.sendDragEnd(); }
    Slider& slider;
    std::shared_ptr<bool> stillHere;
};

// A knob turns from 1.2 pi to 2.8 pi (in floats: the same angles as always, to the bit).
Slider::Slider (Style s, TextBox t)
    : style (s), boxPlace (t), startAngle ((float) pi * 1.2f), endAngle ((float) pi * 2.8f), alive (std::make_shared<bool> (true))
{
    setWantsKeyboardFocus (false);
    makeBox();
    updateText();
    describeAgain();
}

Slider::~Slider()
{
    *alive = false;
    if (box != nullptr) remove (*box);
}

void Slider::describeAgain() { describe (Role::slider, titleText, descriptionText); }

void Slider::makeBox()
{
    if (box != nullptr) { remove (*box); box.reset(); }
    if (boxPlace != TextBox::none)
    {
        box = std::make_unique<ValueBox> (*this);
        add (*box);
    }
    resized();
    repaint();
}

void Slider::setSliderStyle (Style s)
{
    if (style == s) return;
    style = s;
    makeBox();
}

void Slider::setRange (double minimum, double maximum, double interval)
{
    auto r = range;
    r.start = minimum;
    r.end = maximum;
    r.interval = interval;
    r.from0to1 = r.to0to1 = r.snap = nullptr;
    range = r;
    updateRange();
}

void Slider::setNormalisableRange (ValueRange r) { range = std::move (r); updateRange(); }
void Slider::setSkewFactor (double f, bool symmetric) { range.skew = f; range.symmetricSkew = symmetric; }
void Slider::setSkewFactorFromMidPoint (double v) { range.setSkewForCentre (v); }

void Slider::updateRange()
{
    if (fixedPlaces == -1) places = placesFor (range.interval);
    setValue (getValue(), Notify::none);
    updateText();
}

void Slider::setValue (double v, Notify n)
{
    v = constrained (v);
    if (nearly (v, value)) return;
    if (box != nullptr) box->endTyping (true);
    value = v;
    updateText();
    repaint();
    tell (n);
}

void Slider::tell (Notify n)
{
    if (n == Notify::none) return;
    if (n == Notify::sync) { sendValueChanged(); return; }
    messages::post ([stillHere = alive, this] { if (*stillHere) sendValueChanged(); });
}

// Told in this order, stopping if one takes the slider away: Kalibre's own listener, the
// view's callback, then a screen reader.
void Slider::sendValueChanged()
{
    const auto stillHere = alive;
    if (valueHeard) valueHeard();
    if (! *stillHere) return;
    if (onValueChange) onValueChange();
    if (! *stillHere) return;
    if (auto* p = peer()) p->valueSaid();
}

void Slider::sendDragStart()
{
    const auto stillHere = alive;
    if (dragStartHeard) dragStartHeard();
    if (! *stillHere) return;
    if (onDragStart) onDragStart();
}

void Slider::sendDragEnd()
{
    dragging = false;
    const auto stillHere = alive;
    if (dragEndHeard) dragEndHeard();
    if (! *stillHere) return;
    if (onDragEnd) onDragEnd();
}

void Slider::setDoubleClickReturnValue (bool enabled, double v, Modifiers singleClick)
{
    doubleClickToValue = enabled;
    doubleClickValue = v;
    singleClickMods = singleClick;
}

void Slider::setTextBoxStyle (TextBox place, bool readOnly, int width, int height)
{
    if (boxPlace == place && editable == ! readOnly && boxWidth == width && boxHeight == height) return;
    boxPlace = place;
    editable = ! readOnly;
    boxWidth = width;
    boxHeight = height;
    makeBox();
}

void Slider::setTextBoxIsEditable (bool e) { editable = e; }
void Slider::showTextBox() { if (box != nullptr) box->startTyping(); }
void Slider::hideTextBox (bool discard) { if (box != nullptr) { box->endTyping (discard); if (discard) updateText(); } }

void Slider::setTextValueSuffix (const String& s)
{
    if (suffix == s) return;
    suffix = s;
    updateText();
}

void Slider::setNumDecimalPlacesToDisplay (int p)
{
    fixedPlaces = std::max (0, p);
    places = fixedPlaces;
    updateText();
}

String Slider::getTextFromValue (double v) const
{
    if (textFromValueFunction) return textFromValueFunction (v) + suffix;
    const int dp = getNumDecimalPlacesToDisplay();
    if (dp > 0) return String (v, dp) + suffix;
    return String (kf::roundToInt (v)) + suffix;   // a whole number, halves to even
}

double Slider::getValueFromText (const String& text) const
{
    auto t = text.trimStart();
    if (t.endsWith (suffix)) t = t.substring (0, t.length() - suffix.length());
    if (valueFromTextFunction) return valueFromTextFunction (t);
    while (t.startsWithChar ('+')) t = t.substring (1).trimStart();
    return t.initialSectionContainingOnly ("0123456789.,-").getDoubleValue();
}

String Slider::boxText() const { return getTextFromValue (value); }
void Slider::updateText() { if (box != nullptr) box->repaint(); }

void Slider::textTyped (const String& t)
{
    // A value typed is a gesture of its own, from its start to its end.
    const auto v = getValueFromText (t);
    if (! nearly (v, value))
    {
        DragNote note (*this);
        setValue (v, Notify::sync);
    }
    updateText();
}

void Slider::setMouseDragSensitivity (int p) { pixelsForFull = std::max (1, p); }

void Slider::setVelocityModeParameters (double sensitivity, int threshold, double offset, bool userCanPressKeyToSwapMode, int modifiers)
{
    velocitySensitivity = sensitivity;
    velocityThreshold = threshold;
    velocityOffset = offset;
    userKeySwaps = userCanPressKeyToSwapMode;
    swapModifiers = modifiers;
}

void Slider::setRotaryParameters (float start, float end, bool stop)
{
    startAngle = start;
    endAngle = end;
    stopAtEnd = stop;
}

draw::Rect Slider::boxArea() const { return box != nullptr ? box->bounds() : draw::Rect {}; }

// The value's box on its side (at most its size, leaving 30 beside it or 15 above or
// below), centred along that side; the rest the slider's, a linear one's track short of
// its ends by the thumb's radius, never less than nothing.
void Slider::resized()
{
    const int w = getWidth(), h = getHeight();
    const bool sideways = boxPlace == TextBox::left || boxPlace == TextBox::right;
    const int boxW = std::max (0, std::min (boxWidth, w - (sideways ? 30 : 0)));
    const int boxH = std::max (0, std::min (boxHeight, h - (sideways ? 0 : 15)));
    if (box != nullptr)
    {
        const int x = boxPlace == TextBox::left ? 0 : boxPlace == TextBox::right ? w - boxW : (w - boxW) / 2;
        const int y = boxPlace == TextBox::above ? 0 : boxPlace == TextBox::below ? h - boxH : (h - boxH) / 2;
        box->setBounds ((float) x, (float) y, (float) boxW, (float) boxH);
    }
    draw::IntRect rest { 0, 0, w, h };
    switch (boxPlace)
    {
        case TextBox::left:  rest.x += boxW; rest.w -= boxW; break;
        case TextBox::right: rest.w -= boxW; break;
        case TextBox::above: rest.y += boxH; rest.h -= boxH; break;
        case TextBox::below: rest.h -= boxH; break;
        default: break;
    }
    auto* l = lookFor (*this);
    const int indent = l != nullptr ? l->sliderThumbRadius (*this) : std::min ({ 7, h / 2, w / 2 }) + 2;
    if (isHorizontal()) { rest.x += indent; rest.w -= 2 * indent; }
    else if (isVertical()) { rest.y += indent; rest.h -= 2 * indent; }
    rest.w = std::max (0, rest.w);
    rest.h = std::max (0, rest.h);
    area = { (float) rest.x, (float) rest.y, (float) rest.w, (float) rest.h };
    if (isHorizontal()) { regionStart = (float) rest.x; regionSize = (float) rest.w; }
    else if (isVertical()) { regionStart = (float) rest.y; regionSize = (float) rest.h; }
}

float Slider::linearPos (double v) const
{
    double pos;
    if (range.end <= range.start) pos = 0.5;
    else if (v < range.start) pos = 0.0;
    else if (v > range.end) pos = 1.0;
    else pos = valueToProportionOfLength (v);
    if (isVertical()) pos = 1.0 - pos;
    return (float) (regionStart + pos * regionSize);
}

float Slider::getPositionOfValue (double v) const { return linearPos (v); }

void Slider::paint (draw::Canvas& c)
{
    if (isRotary())
    {
        const auto pos = (float) valueToProportionOfLength (value);
        if (auto* l = lookFor (*this)) { l->drawRotarySlider (c, *this, area, pos, startAngle, endAngle); return; }
        c.setColour (draw::Colour (0xff3a3a3au));
        c.fillEllipse (area);
        return;
    }
    if (auto* l = lookFor (*this)) { l->drawLinearSlider (c, *this, area, linearPos (value)); return; }
    c.setColour (draw::Colour (0xff3a3a3au));
    c.fillRect (area);
}

void Slider::mouseEnter (const Mouse&) { over = true; repaint(); }
void Slider::mouseExit (const Mouse&) { over = false; repaint(); }

bool Slider::isAbsoluteDragMode (Modifiers m) const
{
    return velocityBased == (userKeySwaps && (m.flags & swapModifiers) != 0);
}

bool Slider::canDoubleClickToValue() const
{
    return doubleClickToValue && range.start <= doubleClickValue && range.end >= doubleClickValue;
}

void Slider::returnToDefault()
{
    if (! canDoubleClickToValue()) return;
    DragNote note (*this);
    setValue (doubleClickValue, Notify::sync);
}

void Slider::mouseDown (const Mouse& m)
{
    useDragEvents = false;
    dragStart = lastDragged = m.position;
    if (dragging) sendDragEnd();   // a drag never let go of ends now
    if (! isEnabled()) return;
    if (canDoubleClickToValue() && singleClickMods.flags != 0 && m.mods.withoutButtons().flags == singleClickMods.flags)
    {
        returnToDefault();
        return;
    }
    if (range.end > range.start)
    {
        useDragEvents = true;
        if (box != nullptr) box->endTyping (true);
        lastAngle = startAngle + (endAngle - startAngle) * valueToProportionOfLength (value);
        valueWhenLastDragged = value;
        valueOnMouseDown = valueWhenLastDragged;
        dragging = true;
        sendDragStart();
        repaint();
        mouseDrag (m);
    }
}

void Slider::handleRotaryDrag (const Mouse& m)
{
    const auto dx = m.position.x - (area.x + std::floor (area.w / 2));
    const auto dy = m.position.y - (area.y + std::floor (area.h / 2));
    if (dx * dx + dy * dy <= 25.0f) return;
    auto angle = std::atan2 ((double) dx, (double) -dy);
    while (angle < 0.0) angle += 2 * pi;
    if (stopAtEnd && m.movedSinceDown)
    {
        if (std::abs (angle - lastAngle) > pi) angle += angle >= lastAngle ? -2 * pi : 2 * pi;
        if (angle >= lastAngle) angle = std::min (angle, (double) std::max (startAngle, endAngle));
        else angle = std::max (angle, (double) std::min (startAngle, endAngle));
    }
    else
    {
        while (angle < startAngle) angle += 2 * pi;
        if (angle > endAngle)
            angle = smallestAngleBetween (angle, startAngle) <= smallestAngleBetween (angle, endAngle) ? startAngle : endAngle;
    }
    const auto proportion = (angle - startAngle) / (endAngle - startAngle);
    valueWhenLastDragged = proportionOfLengthToValue (clamp01 (proportion));
    lastAngle = angle;
}

void Slider::handleAbsoluteDrag (const Mouse& m)
{
    const auto mousePos = (isHorizontal() || style == Style::rotaryHorizontalDrag) ? m.position.x : m.position.y;
    double newPos = 0;
    if (style == Style::rotaryHorizontalDrag || style == Style::rotaryVerticalDrag || ((isHorizontal() || isVertical()) && ! snapsToMouse))
    {
        const auto diff = (style == Style::rotaryHorizontalDrag || isHorizontal()) ? m.position.x - dragStart.x : dragStart.y - m.position.y;
        newPos = valueToProportionOfLength (valueOnMouseDown) + diff * (1.0 / pixelsForFull);
    }
    else if (style == Style::rotaryHorizontalVerticalDrag)
    {
        const auto diff = (m.position.x - dragStart.x) + (dragStart.y - m.position.y);
        newPos = valueToProportionOfLength (valueOnMouseDown) + diff * (1.0 / pixelsForFull);
    }
    else
    {
        newPos = (mousePos - regionStart) / (double) regionSize;
        if (isVertical()) newPos = 1.0 - newPos;
    }
    valueWhenLastDragged = proportionOfLengthToValue (keptAlong (newPos, isRotary() && ! stopAtEnd));
}

// The faster the pointer moves (beyond the threshold, at most the track's length or 200 a
// step), the further along the value goes, on a half sine's curve.
void Slider::handleVelocityDrag (const Mouse& m)
{
    const bool horizontal = isHorizontal() || style == Style::rotaryHorizontalDrag;
    const auto diff = style == Style::rotaryHorizontalVerticalDrag
                          ? (m.position.x - lastDragged.x) + (lastDragged.y - m.position.y)
                          : (horizontal ? m.position.x - lastDragged.x : m.position.y - lastDragged.y);
    const auto maxSpeed = std::max (200.0, (double) regionSize);
    auto speed = std::clamp ((double) std::abs (diff), 0.0, maxSpeed);
    if (nearly (speed, 0.0)) return;
    speed = 0.2 * velocitySensitivity
              * (1.0 + std::sin (pi * (1.5 + std::min (0.5, velocityOffset + std::max (0.0, speed - velocityThreshold) / maxSpeed))));
    if (diff < 0) speed = -speed;
    if (isVertical() || style == Style::rotaryVerticalDrag) speed = -speed;
    const auto newPos = valueToProportionOfLength (valueWhenLastDragged) + speed;
    valueWhenLastDragged = proportionOfLengthToValue (keptAlong (newPos, isRotary() && ! stopAtEnd));
    if (peer() != nullptr) peer()->setPointerUnbounded (true);
}

// A knob turned round; else dragged to a place (as asked, or when a pixel is more than
// a step); else by speed.
void Slider::mouseDrag (const Mouse& m)
{
    if (! isEnabled() || ! useDragEvents || ! (range.end > range.start)) return;
    if (style == Style::rotary) handleRotaryDrag (m);
    else if (isAbsoluteDragMode (m.mods) || (range.end - range.start) / regionSize < range.interval) handleAbsoluteDrag (m);
    else handleVelocityDrag (m);
    valueWhenLastDragged = std::clamp (valueWhenLastDragged, range.start, range.end);
    setValue (valueWhenLastDragged, onlyOnRelease ? Notify::none : Notify::sync);
    lastDragged = m.position;
}

void Slider::restoreMouseIfHidden()
{
    auto* p = peer();
    if (p == nullptr || ! p->pointerUnbounded()) return;
    p->setPointerUnbounded (false);
    if (isRotary())
    {
        const auto delta = (float) (pixelsForFull * (valueToProportionOfLength (valueOnMouseDown) - valueToProportionOfLength (value)));
        auto at = dragStart;
        if (style == Style::rotaryHorizontalDrag) at.x -= delta;
        else if (style == Style::rotaryVerticalDrag) at.y += delta;
        else { at.x += delta / -2.0f; at.y += delta / 2.0f; }
        at.x = std::clamp (at.x, 4.0f, std::max (4.0f, (float) getWidth() - 4.0f));
        at.y = std::clamp (at.y, 4.0f, std::max (4.0f, (float) getHeight() - 4.0f));
        dragStart = lastDragged = at;
        valueOnMouseDown = valueWhenLastDragged;
        p->movePointerTo (at);
    }
    else
    {
        const auto pos = linearPos (value);
        p->movePointerTo ({ isHorizontal() ? pos : (float) getWidth() / 2.0f, isVertical() ? pos : (float) getHeight() / 2.0f });
    }
}

void Slider::mouseUp (const Mouse&)
{
    if (isEnabled() && useDragEvents && range.end > range.start)
    {
        restoreMouseIfHidden();
        if (onlyOnRelease && ! nearly (valueOnMouseDown, value)) tell (Notify::async);
    }
    if (dragging) sendDragEnd();
    repaint();
}

void Slider::mouseDoubleClick (const Mouse&)
{
    if (isEnabled()) returnToDefault();
}

namespace
{
// A swipe going sideways over a slider in a view that scrolls that way is the view's (UAT 23
// December: the mixer's faders moved): until this time, its small ups and downs too.
double sidewaysUntil = 0;   // message thread

bool scrollsAcross (const View& v)
{
    for (auto* p = v.parent(); p != nullptr; p = p->parent())
        if (auto* port = dynamic_cast<const Viewport*> (p))
            if (port->canScrollAcross()) return true;
    return false;
}
}

void Slider::mouseWheel (const Mouse& m, const Wheel& w)
{
    if (! isEnabled() || ! wheelEnabled) { passWheelOn(); return; }
    const bool across = std::abs (w.deltaX) > std::abs (w.deltaY);
    if ((across || (m.time < sidewaysUntil && m.time > sidewaysUntil - 1.0)) && scrollsAcross (*this))
    {
        if (across) sidewaysUntil = m.time + 0.3;
        passWheelOn();
        return;
    }
    // Some systems send a wheel twice: one a moment.
    if (m.time == lastWheelTime) return;
    lastWheelTime = m.time;
    if (! (range.end > range.start) || m.mods.isAnyButtonDown()) return;
    if (box != nullptr) box->endTyping (false);
    // The wheel's larger way, 0.15 of the length a whole notch, at least a step.
    const auto amount = (std::abs (w.deltaX) > std::abs (w.deltaY) ? -w.deltaX : w.deltaY) * (w.reversed ? -1.0f : 1.0f);
    const auto newPos = valueToProportionOfLength (value) + amount * 0.15;
    const auto delta = proportionOfLengthToValue (keptAlong (newPos, isRotary() && ! stopAtEnd)) - value;
    if (nearly (delta, 0.0)) return;
    const auto v = value + std::max (range.interval, std::abs (delta)) * (delta < 0 ? -1.0 : 1.0);
    DragNote note (*this);
    setValue (v, Notify::sync);
}

// A key's or a screen reader's step: the interval, else a hundredth of the range.
double Slider::keyStep() const { return ! nearly (range.interval, 0.0) ? range.interval : (range.end - range.start) * 0.01; }

bool Slider::keyPressed (const Key& k)
{
    if (k.modifiers().isAnyKeyDown()) return false;
    const auto step = keyStep();
    double change = 0;
    if (k.code() == Key::right || k.code() == Key::up) change = step;
    else if (k.code() == Key::left || k.code() == Key::down) change = -step;
    if (nearly (change, 0.0)) return false;
    setValue (value + change, Notify::sync);
    return true;
}

void Slider::enablementChanged() { repaint(); }

std::optional<View::Number> Slider::number() const
{
    Number n;
    n.value = value;
    n.minimum = range.start;
    n.maximum = range.end;
    n.step = keyStep();
    n.text = getTextFromValue (value);
    return n;
}

void Slider::setNumber (double v)
{
    DragNote note (*this);
    setValue (v, Notify::sync);
}

void Slider::setNumberText (const String& t) { setNumber (getValueFromText (t)); }

} // namespace kf::ui


// ---- ComboBox: a choice from a list, shown in a menu of its own ----

namespace kf::ui
{

draw::Rect Look::comboBoxTextAreaPlain (const ComboBox& b)
{
    // Inside its edge, short of the arrow at its right (as wide as it's high, less 3).
    return { 1.0f, 1.0f, (float) (b.getWidth() + 3 - b.getHeight()), (float) (b.getHeight() - 2) };
}

// Its words when they can be typed into: a label in the box, drawn as the box draws its
// words, typed into after a click or a double-click.
class ComboBox::Typed : public Label
{
public:
    explicit Typed (ComboBox& b) : box (b)
    {
        setEditable (true, true);
        describe (Role::none, {});
        onTextChange = [this]
        {
            if (box.words == getText()) return;
            box.words = getText();
            box.repaint();
            box.sendChange (Notify::async);
        };
    }
    void paint (draw::Canvas& c) override
    {
        if (isBeingEdited()) return;
        const auto area = localBounds();
        if (auto* l = lookFor (box))
        {
            if (! box.nothingWords.isEmpty() && box.words.isEmpty()) l->drawComboBoxText (c, box, area, box.nothingWords, true);
            if (! box.words.isEmpty()) l->drawComboBoxText (c, box, area, box.words, false);
            return;
        }
        c.setColour (draw::Colour (0xffffffffu));
        c.drawText (box.words.isEmpty() ? box.nothingWords : box.words, area, draw::Justify::centredLeft, true);
    }
    void mouseUp (const Mouse& m) override { setText (box.words); Label::mouseUp (m); }
    void mouseDoubleClick (const Mouse& m) override { setText (box.words); Label::mouseDoubleClick (m); }
    ComboBox& box;
};

ComboBox::ComboBox (const String& title)
    : noChoicesWords ("(no choices)"), titleText (title), alive (std::make_shared<bool> (true))
{
    setWantsKeyboardFocus (true);   // its words can't be typed in
    describe (Role::comboBox, titleText);
}

ComboBox::~ComboBox()
{
    *alive = false;
    hidePopup();
    if (typed != nullptr) remove (*typed);
}

void ComboBox::setTitle (const String& t)
{
    titleText = t;
    describe (Role::comboBox, titleText, description());
}

void ComboBox::addItem (const String& text, int id)
{
    if (! text.isEmpty() && id != 0)
        entries.push_back ({ id, text, true, Kind::item });
}

void ComboBox::addItemList (const std::vector<String>& texts, int firstId)
{
    for (auto& t : texts) entries.push_back ({ firstId++, t, true, Kind::item });
}

void ComboBox::addSeparator() { entries.push_back ({ 0, {}, true, Kind::separator }); }

void ComboBox::addSectionHeading (const String& t)
{
    if (! t.isEmpty()) entries.push_back ({ 0, t, true, Kind::heading });
}

ComboBox::Entry* ComboBox::entryFor (int id)
{
    if (id != 0)
        for (auto& e : entries)
            if (e.kind == Kind::item && e.id == id) return &e;
    return nullptr;
}

const ComboBox::Entry* ComboBox::entryFor (int id) const { return const_cast<ComboBox*> (this)->entryFor (id); }

const ComboBox::Entry* ComboBox::entryAt (int index) const
{
    int n = 0;
    for (auto& e : entries)
        if (e.kind == Kind::item && n++ == index) return &e;
    return nullptr;
}

void ComboBox::setItemEnabled (int id, bool on)
{
    if (auto* e = entryFor (id)) e->enabled = on;
}

bool ComboBox::isItemEnabled (int id) const
{
    auto* e = entryFor (id);
    return e != nullptr && e->enabled;
}

void ComboBox::changeItemText (int id, const String& t)
{
    if (auto* e = entryFor (id)) e->text = t;
}

void ComboBox::clear (Notify n)
{
    entries.clear();
    setSelectedItemIndex (-1, n);
}

int ComboBox::getNumItems() const
{
    int n = 0;
    for (auto& e : entries) n += e.kind == Kind::item ? 1 : 0;
    return n;
}

String ComboBox::getItemText (int index) const
{
    auto* e = entryAt (index);
    return e != nullptr ? e->text : String();
}

int ComboBox::getItemId (int index) const
{
    auto* e = entryAt (index);
    return e != nullptr ? e->id : 0;
}

int ComboBox::indexOfItemId (int id) const
{
    if (id == 0) return -1;
    int n = 0;
    for (auto& e : entries)
    {
        if (e.kind != Kind::item) continue;
        if (e.id == id) return n;
        ++n;
    }
    return -1;
}

int ComboBox::getSelectedId() const
{
    if (auto* e = entryFor (currentId))
        if (words == e->text) return e->id;
    return 0;
}

int ComboBox::getSelectedItemIndex() const
{
    auto index = indexOfItemId (currentId);
    if (words != getItemText (index)) index = -1;
    return index;
}

void ComboBox::setSelectedItemIndex (int index, Notify n) { setSelectedId (getItemId (index), n); }

void ComboBox::setSelectedId (int id, Notify n)
{
    auto* e = entryFor (id);
    const auto newWords = e != nullptr ? e->text : String();
    if (currentId != id || words != newWords)
    {
        words = newWords;
        currentId = id;
        repaint();
        sendChange (n);
    }
}

bool ComboBox::selectIfEnabled (int index)
{
    if (auto* e = entryAt (index); e != nullptr && e->enabled)
    {
        setSelectedItemIndex (index);
        return true;
    }
    return false;
}

bool ComboBox::nudge (int delta)
{
    for (int i = getSelectedItemIndex() + delta; i >= 0 && i < getNumItems(); i += delta)
        if (selectIfEnabled (i)) return true;
    return false;
}

void ComboBox::setText (const String& t, Notify n)
{
    for (auto& e : entries)
        if (e.kind == Kind::item && e.text == t) { setSelectedId (e.id, n); return; }
    currentId = 0;
    repaint();
    if (words != t)
    {
        words = t;
        sendChange (n);
    }
}

void ComboBox::setTextWhenNothingSelected (const String& t)
{
    if (nothingWords != t) { nothingWords = t; repaint(); }
}

Menu ComboBox::popupMenu() const
{
    Menu m;
    const auto chosen = getSelectedId();
    for (auto& e : entries)
    {
        switch (e.kind)
        {
            case Kind::separator: m.addSeparator(); break;
            case Kind::heading:   m.addSectionHeader (e.text); break;
            case Kind::item:      m.addItem (e.id, e.text, e.enabled, e.id == chosen); break;
        }
    }
    if (m.getNumItems() == 0) m.addItem (1, noChoicesWords, false, false);
    return m;
}

void ComboBox::showPopupIfNotActive()
{
    if (menuActive) return;
    menuActive = true;
    // A moment later: the click that asked may be closing another menu.
    messages::post ([stillHere = alive, this] { if (*stillHere) showPopup(); });
    repaint();
}

void ComboBox::showPopup()
{
    if (! isEnabled()) return;
    menuActive = true;
    auto* p = peer();
    if (p == nullptr) { menuActive = false; return; }
    MenuShape shape;
    shape.minimumWidth = getWidth();
    shape.itemHeight = (int) textArea().h;   // each item as high as its words' place
    shape.chosen = getSelectedId();
    shape.oneColumn = true;
    p->showMenu (popupMenu(), shape, [stillHere = alive, this] (int result)
    {
        if (! *stillHere) return;
        hidePopup();
        if (result != 0) setSelectedId (result);
        if (*stillHere && getWantsKeyboardFocus() && ! hasKeyboardFocus()) grabKeyboardFocus();
    });
}

void ComboBox::hidePopup()
{
    if (! menuActive) return;
    menuActive = false;
    if (auto* p = peer()) p->dismissMenus();
    repaint();
}

// Its change told once however many come before it's sent: now, or a moment later.
void ComboBox::sendChange (Notify n)
{
    if (n != Notify::none) triggerAsyncUpdate();
    if (n == Notify::sync) handleUpdateNowIfNeeded();
}

void ComboBox::handleAsyncUpdate()
{
    const auto stillHere = alive;
    if (onChange) onChange();
    if (! *stillHere) return;
    if (auto* p = peer()) p->valueSaid();
}

void ComboBox::setEditableText (bool on)
{
    if (on == (typed != nullptr)) return;
    if (on)
    {
        typed = std::make_unique<Typed> (*this);
        add (*typed);
        resized();
    }
    else
    {
        remove (*typed);
        typed.reset();
    }
    repaint();
}

// Where its words go: the look's place, or the plain one.
draw::Rect ComboBox::textArea()
{
    auto* l = lookFor (*this);
    return l != nullptr ? l->comboBoxTextArea (*this) : Look::comboBoxTextAreaPlain (*this);
}

void ComboBox::resized()
{
    if (typed != nullptr) typed->setBounds (textArea());
}

void ComboBox::paint (draw::Canvas& c)
{
    const auto area = textArea();
    if (auto* l = lookFor (*this))
    {
        l->drawComboBox (c, *this, buttonDown);
        if (typed != nullptr) return;   // its words are drawn by what's typed into
        if (! nothingWords.isEmpty() && words.isEmpty()) l->drawComboBoxText (c, *this, area, nothingWords, true);
        if (! words.isEmpty()) l->drawComboBoxText (c, *this, area, words, false);
        return;
    }
    c.setColour (draw::Colour (buttonDown ? 0xff4a4a4au : 0xff3a3a3au));
    c.fillRect (localBounds());
    c.setColour (draw::Colour (0xffffffffu));
    c.drawText (words.isEmpty() ? nothingWords : words, area, draw::Justify::centredLeft, true);
}

void ComboBox::mouseEnter (const Mouse&) { over = true; repaint(); }
void ComboBox::mouseExit (const Mouse&) { over = false; repaint(); }

void ComboBox::mouseDown (const Mouse& m)
{
    buttonDown = isEnabled() && ! m.isPopupMenu();
    repaint();
    if (buttonDown) showPopupIfNotActive();
}

void ComboBox::mouseDrag (const Mouse& m)
{
    if (buttonDown && m.movedSinceDown) showPopupIfNotActive();
}

void ComboBox::mouseUp (const Mouse& m)
{
    if (! buttonDown) { repaint(); return; }
    buttonDown = false;
    repaint();
    if (hitTest (m.position)) showPopupIfNotActive();
}

// The wheel steps through the choices, a fifth of a notch at a time (enabled ones only).
void ComboBox::mouseWheel (const Mouse&, const Wheel& w)
{
    if (menuActive || ! wheelEnabled || w.deltaY == 0.0f) { passWheelOn(); return; }
    wheelSum += w.deltaY * 5.0f;
    while (wheelSum > 1.0f) { wheelSum -= 1.0f; nudge (-1); }
    while (wheelSum < -1.0f) { wheelSum += 1.0f; nudge (1); }
}

bool ComboBox::keyPressed (const Key& k)
{
    // The arrows step through the choices and Return opens them, with no modifier held.
    if (k.modifiers().isAnyKeyDown()) return false;
    if (k.code() == Key::up || k.code() == Key::left) { nudge (-1); return true; }
    if (k.code() == Key::down || k.code() == Key::right) { nudge (1); return true; }
    if (k.code() == Key::enter) { showPopupIfNotActive(); return true; }
    return false;
}

void ComboBox::enablementChanged()
{
    if (! isEnabled()) hidePopup();
    repaint();
}

} // namespace kf::ui


// ---- Label: words in a box, typed into when it's editable ----

namespace kf::ui
{

Label::Label (const String& text) : words (text)
{
    describe (Role::label, words);
}

// A screen reader hears an editable label as a text box, any other as a label, by its words.
void Label::describeAgain() { describe (isEditable() ? Role::textBox : Role::label, words, description()); }

void Label::setText (const String& t)
{
    if (t == words) return;
    words = t;
    describeAgain();
    repaint();
}

void Label::setEditable (bool onSingleClick, bool onDoubleClick)
{
    editSingle = onSingleClick;
    editDouble = onDoubleClick;
    describeAgain();
}

bool Label::activate()
{
    if (! isEditable()) return false;
    showEditor();
    return true;
}

draw::Rect Label::textArea() const
{
    return { (float) border.left, (float) border.top,
             (float) (getWidth() - border.left - border.right), (float) (getHeight() - border.top - border.bottom) };
}

bool Label::isBeingEdited() const { return peer() != nullptr && peer()->typing(); }

void Label::showEditor()
{
    if (peer() == nullptr || isBeingEdited()) return;
    TextEditStyle style;
    style.font = font;
    peer()->startTyping (words, style, [stillHere = alive, this] (const String& t)
    {
        if (! *stillHere) return;
        setText (t);
        if (onTextChange) onTextChange();
    });
    repaint();
}

void Label::hideEditor (bool discard)
{
    if (isBeingEdited()) peer()->endTyping (discard);
    repaint();
}

void Label::mouseUp (const Mouse& m)
{
    // Typed into after a click on it (not a drag, not a right-click), when a click edits it.
    if (editSingle && isEnabled() && hitTest (m.position) && ! (m.movedSinceDown || m.isPopupMenu()))
        showEditor();
}

void Label::mouseDoubleClick (const Mouse& m)
{
    if (editDouble && isEnabled() && ! m.isPopupMenu()) showEditor();
}

void Label::paint (draw::Canvas& c)
{
    if (auto* l = lookFor (*this)) { l->drawLabel (c, *this); return; }
    if (backColour) { c.setColour (*backColour); c.fillRect (localBounds()); }
    if (isBeingEdited()) return;
    c.setColour (textColour.value_or (draw::Colour (0xff000000u)).withMultipliedAlpha (isEnabled() ? 1.0f : 0.5f));
    c.setFont (font);
    const auto area = textArea();
    c.drawFittedText (words, area, justify, std::max (1, (int) (area.h / font.height)), minScale);   // as many lines as fit
}

} // namespace kf::ui

// ---- ScrollBar and Viewport: a range seen a part at a time, and a view scrolled by two ----

namespace kf::ui
{

int Look::minimumScrollbarThumbSize (const ScrollBar& s) { return std::min (s.getWidth(), s.getHeight()) * 2; }

namespace
{
int minimumThumb (const ScrollBar& s)
{
    auto* l = lookFor (s);
    return l != nullptr ? l->minimumScrollbarThumbSize (s) : std::min (s.getWidth(), s.getHeight()) * 2;
}

// A stretch `length` long kept inside the whole: moved in at whichever end it's past; the
// whole itself if it's shorter than the stretch.
std::pair<double, double> keptInside (double start, double length, double wholeStart, double wholeEnd)
{
    if (wholeEnd - wholeStart <= length) return { wholeStart, wholeEnd };
    const double latest = wholeEnd - length;
    const double kept = start < wholeStart ? wholeStart : (latest < start ? latest : start);
    return { kept, kept + length };
}

// Whether the pointer's button is held on it: as the window says, else as it was last told.
bool buttonHeld (const ScrollBar& s, bool held) { return s.peer() != nullptr ? s.peer()->mouseHeld() : held; }
} // namespace

ScrollBar::ScrollBar (bool v) : vertical (v)
{
    describe (Role::scrollBar, {});
    View::setVisible (false);   // shown once asked for
}

ScrollBar::~ScrollBar() = default;

void ScrollBar::removeListener (Listener* l)
{
    listeners.erase (std::remove (listeners.begin(), listeners.end(), l), listeners.end());
}

void ScrollBar::setOrientation (bool v)
{
    if (vertical == v) return;
    vertical = v;
    updateThumbPosition();
}

void ScrollBar::setRangeLimits (double mn, double mx, Notify n)
{
    const double e = std::max (mn, mx);
    if (totalStart != mn || totalEnd != e)
    {
        totalStart = mn;
        totalEnd = e;
        setRange (seenStart, seenEnd, n);
        updateThumbPosition();
    }
}

// The part seen, kept inside the range; told as asked when it moves.
bool ScrollBar::setRange (double start, double end, Notify n)
{
    end = std::max (start, end);
    const auto [from, to] = keptInside (start, end - start, totalStart, totalEnd);
    if (seenStart == from && seenEnd == to) return false;
    seenStart = from;
    seenEnd = to;
    updateThumbPosition();
    if (n != Notify::none) triggerAsyncUpdate();
    if (n == Notify::sync) handleUpdateNowIfNeeded();
    return true;
}

bool ScrollBar::setCurrentRange (double start, double size, Notify n) { return setRange (start, start + size, n); }
void ScrollBar::setCurrentRangeStart (double s, Notify n) { setRange (s, s + (seenEnd - seenStart), n); }
bool ScrollBar::moveScrollbarInSteps (int k, Notify n) { return setRange (seenStart + k * singleStep, seenEnd + k * singleStep, n); }

bool ScrollBar::moveScrollbarInPages (int k, Notify n)
{
    const double len = seenEnd - seenStart;
    return setRange (seenStart + k * len, seenEnd + k * len, n);
}

bool ScrollBar::scrollToTop (Notify n) { return setRange (totalStart, totalStart + (seenEnd - seenStart), n); }
bool ScrollBar::scrollToBottom (Notify n) { return setRange (totalEnd - (seenEnd - seenStart), totalEnd, n); }

void ScrollBar::setAutoHide (bool h)
{
    autohides = h;
    updateThumbPosition();
}

void ScrollBar::setVisible (bool v)
{
    if (userVisible == v) return;
    userVisible = v;
    View::setVisible (shouldShow());
}

bool ScrollBar::shouldShow() const
{
    if (! userVisible) return false;
    const double seenLen = seenEnd - seenStart;
    return ! autohides || (totalEnd - totalStart > seenLen && seenLen > 0.0);
}

// The thumb as long as the part seen is of the range (at least the look's least, short of
// the whole track), placed along it as the part is.
void ScrollBar::updateThumbPosition()
{
    const int minThumb = minimumThumb (*this);
    const double total = totalEnd - totalStart, seenLen = seenEnd - seenStart;
    int newSize = kf::roundToInt (total > 0 ? (seenLen * thumbAreaSize) / total : thumbAreaSize);
    if (newSize < minThumb) newSize = std::min (minThumb, thumbAreaSize - 1);
    if (newSize > thumbAreaSize) newSize = thumbAreaSize;
    int newStart = thumbAreaStart;
    if (total > seenLen)
        newStart += kf::roundToInt (((seenStart - totalStart) * (thumbAreaSize - newSize)) / (total - seenLen));
    View::setVisible (shouldShow());
    if (thumbStart != newStart || thumbSize != newSize)
    {
        thumbStart = newStart;
        thumbSize = newSize;
        repaint();
    }
}

void ScrollBar::resized()
{
    // No arrow buttons; a track too short for 32 and a thumb has none.
    const int length = vertical ? getHeight() : getWidth();
    if (length < 32 + minimumThumb (*this)) { thumbAreaStart = length / 2; thumbAreaSize = 0; }
    else { thumbAreaStart = 0; thumbAreaSize = length; }
    updateThumbPosition();
}

void ScrollBar::paint (draw::Canvas& c)
{
    if (thumbAreaSize <= 0) return;
    const int thumb = thumbAreaSize > minimumThumb (*this) ? thumbSize : 0;
    const draw::Rect area = vertical ? draw::Rect { 0.0f, (float) thumbAreaStart, (float) getWidth(), (float) thumbAreaSize }
                                     : draw::Rect { (float) thumbAreaStart, 0.0f, (float) thumbAreaSize, (float) getHeight() };
    const bool down = buttonHeld (*this, held);
    if (auto* l = lookFor (*this)) { l->drawScrollbar (c, *this, area, vertical, thumbStart, thumb, over, down); return; }
    c.setColour (draw::Colour (0xff202020u));
    c.fillRect (area);
    c.setColour (draw::Colour (0xff808080u));
    if (thumb > 0)
        c.fillRect (vertical ? draw::Rect { 0.0f, (float) thumbStart, (float) getWidth(), (float) thumb }
                             : draw::Rect { (float) thumbStart, 0.0f, (float) thumb, (float) getHeight() });
}

// A press on the thumb drags it; beside it, a page that way, and again while it's held.
void ScrollBar::mouseDown (const Mouse& m)
{
    held = true;
    repaint();
    isDraggingThumb = false;
    lastMousePos = kf::roundToInt (vertical ? m.position.y : m.position.x);   // in whole points
    dragStartMousePos = lastMousePos;
    dragStartRange = seenStart;
    if (dragStartMousePos < thumbStart) { moveScrollbarInPages (-1); startTimer (400); }
    else if (dragStartMousePos >= thumbStart + thumbSize) { moveScrollbarInPages (1); startTimer (400); }
    else isDraggingThumb = thumbAreaSize > minimumThumb (*this) && thumbAreaSize > thumbSize;
}

void ScrollBar::mouseDrag (const Mouse& m)
{
    const int pos = kf::roundToInt (vertical ? m.position.y : m.position.x);
    if (isDraggingThumb && lastMousePos != pos && thumbAreaSize > thumbSize)
    {
        const int delta = pos - dragStartMousePos;
        setCurrentRangeStart (dragStartRange + delta * ((totalEnd - totalStart) - (seenEnd - seenStart)) / (thumbAreaSize - thumbSize));
    }
    lastMousePos = pos;
}

void ScrollBar::mouseUp (const Mouse&)
{
    isDraggingThumb = false;
    held = false;
    stopTimer();
    repaint();
}

// Ten steps a notch, at least one.
void ScrollBar::mouseWheel (const Mouse&, const Wheel& w)
{
    float increment = 10.0f * (vertical ? w.deltaY : w.deltaX);
    if (increment < 0) increment = std::min (increment, -1.0f);
    else if (increment > 0) increment = std::max (increment, 1.0f);
    setRange (seenStart - singleStep * increment, seenEnd - singleStep * increment, Notify::async);
}

void ScrollBar::timerCallback()
{
    // Held beside the thumb: a page that way every 40 ms, once the first 400 have gone.
    if (! buttonHeld (*this, held)) { stopTimer(); return; }
    startTimer (40);
    const double len = seenEnd - seenStart;
    if (lastMousePos < thumbStart) setRange (seenStart - len, seenEnd - len, Notify::async);
    else if (lastMousePos > thumbStart + thumbSize) setCurrentRangeStart (seenEnd);
}

bool ScrollBar::keyPressed (const Key& k)
{
    if (! isVisible() || k.modifiers().isAnyKeyDown()) return false;
    switch (k.code())
    {
        case Key::up: case Key::left: return moveScrollbarInSteps (-1);
        case Key::down: case Key::right: return moveScrollbarInSteps (1);
        case Key::pageUp: return moveScrollbarInPages (-1);
        case Key::pageDown: return moveScrollbarInPages (1);
        case Key::home: return scrollToTop();
        case Key::end: return scrollToBottom();
        default: return false;
    }
}

std::optional<View::Number> ScrollBar::number() const
{
    Number n;
    n.value = seenStart;
    n.minimum = totalStart;
    n.maximum = totalEnd;
    n.step = singleStep;
    n.text = String (seenStart);
    return n;
}

// Its listeners told where it starts, each still listening when its turn comes.
void ScrollBar::handleAsyncUpdate()
{
    const double start = seenStart;
    for (auto* l : std::vector<Listener*> (listeners))
        if (std::find (listeners.begin(), listeners.end(), l) != listeners.end()) l->scrollBarMoved (this, start);
}

// ---- Viewport ----

namespace
{
bool inside (draw::Rect outer, draw::Rect inner)
{
    return inner.x >= outer.x && inner.y >= outer.y && inner.x + inner.w <= outer.x + outer.w && inner.y + inner.h <= outer.y + outer.h;
}

// Which scroll bars show, and the area left for what's scrolled: a bar shows where it's
// always to, or where the content goes past the area; the other bar's room taken may
// make one needed that wasn't.
struct BarsFit
{
    draw::Rect area;
    bool across = false, down = false;
};

BarsFit barsFor (const View* content, int w, int h, int bar, bool canAcross, bool canDown, bool acrossAlways, bool downAlways)
{
    BarsFit f;
    f.across = canAcross && acrossAlways;
    f.down = canDown && downAlways;
    f.area = { 0.0f, 0.0f, (float) w, (float) h };
    if (content != nullptr && ! inside (f.area, content->bounds()))
    {
        const auto c = content->bounds();
        f.across = canAcross && (f.across || c.x < 0 || c.x + c.w > f.area.w);
        f.down = canDown && (f.down || c.y < 0 || c.y + c.h > f.area.h);
        if (f.down) f.area.w = (float) (w - bar);
        if (f.across) f.area.h = (float) (h - bar);
        if (! inside (f.area, c))
        {
            f.across = canAcross && (f.across || c.x + c.w > f.area.w);
            f.down = canDown && (f.down || c.y + c.h > f.area.h);
        }
    }
    if (f.down) f.area.w = (float) (w - bar);
    if (f.across) f.area.h = (float) (h - bar);
    return f;
}

// A wheel's move in points: 14 a notch times the step, at least one.
int wheelPoints (float distance, int step)
{
    if (std::abs (distance) <= std::numeric_limits<float>::min()) return 0;
    distance *= 14.0f * (float) step;
    return kf::roundToInt ((double) (distance < 0 ? std::min (distance, -1.0f) : std::max (distance, 1.0f)));
}
} // namespace

Viewport::Viewport() : holder (*this)
{
    add (holder);
    add (vbar);
    add (hbar);
    setInterceptsMouseClicks (false, true);
    setWantsKeyboardFocus (true);
    vbar.addListener (this);
    hbar.addListener (this);
    updateVisibleArea();
}

Viewport::~Viewport()
{
    if (content != nullptr) holder.remove (*content);
}

void Viewport::setViewedComponent (View* v)
{
    if (content == v) return;
    if (content != nullptr) holder.remove (*content);
    content = v;
    if (content != nullptr)
    {
        holder.add (*content);
        content->setVisible (true);
        setViewPosition (0, 0);
    }
    updateVisibleArea();
}

int Viewport::getScrollBarThickness() const
{
    if (thickness > 0) return thickness;
    return lookFor (*this) != nullptr ? lookFor (*this)->defaultScrollbarWidth() : 18;
}

void Viewport::setScrollBarThickness (int t)
{
    const int before = getScrollBarThickness();
    thickness = std::max (0, t);
    if (getScrollBarThickness() != before) updateVisibleArea();
}

int Viewport::getViewPositionX() const { return (int) seen.x; }
int Viewport::getViewPositionY() const { return (int) seen.y; }

// Where the content goes for the view to start at x, y: never past its start, nor so far
// that space shows past its end.
draw::Point Viewport::toContentPosition (int x, int y) const
{
    const auto cb = content->bounds();
    return { (float) std::max (std::min (0, holder.getWidth() - (int) cb.w), std::min (0, -x)),
             (float) std::max (std::min (0, holder.getHeight() - (int) cb.h), std::min (0, -y)) };
}

void Viewport::setViewPosition (int x, int y)
{
    if (content == nullptr) return;
    const auto p = toContentPosition (x, y);
    const auto b = content->bounds();
    content->setBounds ({ p.x, p.y, b.w, b.h });
}

void Viewport::setScrollBarsShown (bool v, bool h, bool av, bool ah)
{
    allowV = av;
    allowH = ah;
    if (showV != v || showH != h)
    {
        showV = v;
        showH = h;
        updateVisibleArea();
    }
}

void Viewport::setSingleStepSizes (int x, int y)
{
    if (stepX != x || stepY != y)
    {
        stepX = x;
        stepY = y;
        updateVisibleArea();
    }
}

// The bars and the content's area worked out (again, up to three times, while the content
// changes its size on being given the area), the bars set to what's seen, and the view
// moved back inside the content if it's now past it.
void Viewport::updateVisibleArea()
{
    const int bar = getScrollBarThickness();
    const int w = getWidth(), h = getHeight();
    const bool canShowAny = w > bar && h > bar;
    const bool canShowH = showH && canShowAny, canShowV = showV && canShowAny;
    BarsFit fit;
    for (int tries = 3; --tries >= 0;)
    {
        fit = barsFor (content, w, h, bar, canShowH, canShowV, ! hbar.autoHides(), ! vbar.autoHides());
        if (content == nullptr) { holder.setBounds (fit.area); break; }
        const auto before = content->bounds();
        holder.setBounds (fit.area);
        if (before == content->bounds()) break;
    }
    const auto area = fit.area;
    const bool hVisible = fit.across, vVisible = fit.down;
    const auto cb = content != nullptr ? content->bounds() : draw::Rect {};
    int originX = -(int) cb.x, originY = -(int) cb.y;
    hbar.setBounds ({ area.x, area.h, area.w, (float) bar });
    hbar.setRangeLimits (0.0, cb.w);
    hbar.setCurrentRange (originX, area.w);
    hbar.setSingleStepSize (stepX);
    if (canShowH && ! hVisible) originX = 0;
    vbar.setBounds ({ area.w, area.y, (float) bar, area.h });
    vbar.setRangeLimits (0.0, cb.h);
    vbar.setCurrentRange (originY, area.h);
    vbar.setSingleStepSize (stepY);
    if (canShowV && ! vVisible) originY = 0;
    // Shown after their ranges are set, so a bar never shows a moment at the wrong place.
    hbar.setVisible (hVisible);
    vbar.setVisible (vVisible);
    if (content != nullptr)
    {
        const auto p = toContentPosition (originX, originY);
        if (p.x != cb.x || p.y != cb.y)
        {
            content->setBounds ({ p.x, p.y, cb.w, cb.h });   // comes back here
            return;
        }
    }
    const draw::Rect visible { (float) originX, (float) originY,
                               std::min (cb.w - (float) originX, area.w), std::min (cb.h - (float) originY, area.h) };
    if (! (visible == seen))
    {
        seen = visible;
        if (onVisibleAreaChanged) onVisibleAreaChanged (visible);
    }
    hbar.tellNow();
    vbar.tellNow();
}

void Viewport::scrollBarMoved (ScrollBar* moved, double start)
{
    const auto cb = content != nullptr ? content->bounds() : draw::Rect {};
    const int n = kf::roundToInt (start);
    if (moved == &hbar)
    {
        if (-(int) cb.x == n) return;
        setViewPosition (n, getViewPositionY());
    }
    else if (moved == &vbar)
    {
        if (-(int) cb.y == n) return;
        setViewPosition (getViewPositionX(), n);
    }
}

// The wheel scrolls both ways at once where both can; else across (with Shift, or when
// that's the only way), else down; never with Alt, Ctrl or Command held.
bool Viewport::useWheel (const Mouse& m, const Wheel& w)
{
    if (m.mods.isAltDown() || m.mods.isCtrlDown() || m.mods.isCommandDown()) return false;
    const bool canV = allowV || vbar.isVisible(), canH = allowH || hbar.isVisible();
    if (! canH && ! canV) return false;
    const int dx = wheelPoints (w.deltaX, stepX), dy = wheelPoints (w.deltaY, stepY);
    int x = getViewPositionX(), y = getViewPositionY();
    if (dx != 0 && dy != 0 && canH && canV) { x -= dx; y -= dy; }
    else if (canH && (dx != 0 || m.mods.isShiftDown() || ! canV)) x -= dx != 0 ? dx : dy;
    else if (canV && dy != 0) y -= dy;
    if (x == getViewPositionX() && y == getViewPositionY()) return false;
    setViewPosition (x, y);
    return true;
}

void Viewport::mouseWheel (const Mouse& m, const Wheel& w)
{
    if (! useWheel (m, w)) passWheelOn();
}

// The keys go to the bar down the side, else (the arrows across too) to the one along the bottom.
bool Viewport::keyPressed (const Key& k)
{
    if (k.modifiers().isAnyKeyDown()) return false;
    const int c = k.code();
    const bool upDown = c == Key::up || c == Key::down || c == Key::pageUp || c == Key::pageDown || c == Key::home || c == Key::end;
    if (vbar.isVisible() && upDown) return vbar.keyPressed (k);
    const bool leftRight = c == Key::left || c == Key::right;
    if (hbar.isVisible() && (upDown || leftRight)) return hbar.keyPressed (k);
    return false;
}

} // namespace kf::ui

// ---- ListBox: rows chosen by clicks and keys, scrolled, dragged from ----

namespace kf::ui
{

int RowSet::size() const
{
    int n = 0;
    for (auto& [start, end] : runs) n += end - start;
    return n;
}

int RowSet::operator[] (int index) const
{
    if (index < 0) return 0;
    for (auto& [start, end] : runs)
    {
        if (index < end - start) return start + index;
        index -= end - start;
    }
    return 0;
}

bool RowSet::contains (int v) const
{
    // The last run starting at or before v.
    auto after = std::upper_bound (runs.begin(), runs.end(), v, [] (int x, const std::pair<int, int>& r) { return x < r.first; });
    return after != runs.begin() && v < std::prev (after)->second;
}

void RowSet::addRange (int start, int end)
{
    if (end <= start) return;
    // Runs wholly before or after stay; any it touches or overlaps join it.
    std::vector<std::pair<int, int>> kept;
    kept.reserve (runs.size() + 1);
    bool added = false;
    for (auto& r : runs)
    {
        if (r.second < start) kept.push_back (r);
        else if (end < r.first)
        {
            if (! added) { kept.push_back ({ start, end }); added = true; }
            kept.push_back (r);
        }
        else
        {
            start = std::min (start, r.first);
            end = std::max (end, r.second);
        }
    }
    if (! added) kept.push_back ({ start, end });
    runs = std::move (kept);
}

void RowSet::removeRange (int start, int end)
{
    if (end <= start) return;
    // What's left of each run either side of the stretch taken out.
    std::vector<std::pair<int, int>> kept;
    kept.reserve (runs.size() + 1);
    for (auto& r : runs)
    {
        if (r.second <= start || r.first >= end) { kept.push_back (r); continue; }
        if (r.first < start) kept.push_back ({ r.first, start });
        if (r.second > end) kept.push_back ({ end, r.second });
    }
    runs = std::move (kept);
}

// What's moving in a lively list (0207): the pointer's row and the chosen one each passing from
// the last to the next, and rows that have just come.
struct ListBox::Moving
{
    struct Pass
    {
        explicit Pass (ListBox& l) : list (l), in (l, 1.0f, [this] { drawn(); }), out (l, 0.0f, [this] { drawn(); }) {}
        void drawn() { if (now >= 0) list.repaintRow (now); if (was >= 0) list.repaintRow (was); }
        void to (int row, double ms)
        {
            if (row == now) return;
            // Back to the one just left: from as much of it as is still there.
            const float left = in.now(), back = row >= 0 && row == was ? out.now() : 0.0f;
            const int before = was;
            was = now;
            now = row;
            out.jump (was >= 0 ? left : 0.0f);
            in.jump (back);
            out.to (0.0f, { ms * 1.6 });
            in.to (1.0f, { ms });
            if (before >= 0) list.repaintRow (before);
            drawn();
        }
        float of (int row) const { return row < 0 ? 0.0f : row == now ? in.now() : row == was ? out.now() : 0.0f; }
        ListBox& list;
        int now = -1, was = -1;
        Motion in, out;
    };
    explicit Moving (ListBox& l) : over (l), chosen (l), coming (l, 1.0f, [this, &l] { step (l); }) { chosen.now = l.getLastRowSelected(); }
    void step (ListBox&);
    float arrived (int row) const
    {
        const bool isNew = (row >= first && row < end) || (row >= 0 && row < (int) fresh.size() && fresh[(size_t) row]);
        return isNew ? coming.now() : 1.0f;
    }
    // How far a row is from its place, in rows.
    float away (int row) const { return row >= 0 && row < (int) from.size() ? from[(size_t) row] * (1.0f - coming.now()) : 0.0f; }
    Pass over, chosen;
    Motion coming;
    int first = 0, end = 0;
    std::vector<bool> fresh;    // those rowsChanged found new,
    std::vector<float> from;    // and how far each of the rest had to come
};

// A row on screen, showing whichever row it's given. A press on a row not chosen chooses it
// at once (when the list says so), else on letting go, unless it became a drag.
class ListBox::Row final : public View
{
public:
    explicit Row (ListBox& lb) : list (lb) { describe (Role::listItem, {}); }

    // Shown for this row, chosen or not; drawn again only if either changed.
    void show (int newRow, bool nowChosen)
    {
        const bool changed = std::exchange (row, newRow) != newRow;
        if (changed && pointer) list.pointedAt (row);   // scrolled under a pointer that's still
        const bool choiceChanged = std::exchange (chosen, nowChosen) != nowChosen;
        if (changed || choiceChanged) repaint();
    }

    void paint (draw::Canvas& c) override
    {
        auto* m = list.model;
        if (m == nullptr) return;
        const float here = list.passing != nullptr ? list.passing->arrived (row) : 1.0f;
        if (here >= 1.0f) { m->paintListBoxItem (row, c, getWidth(), getHeight(), chosen); return; }
        // On its way in: down from a little above, out of the list's own ground.
        c.save();
        draw::Transformed moved (c, draw::Transform().translated (0.0f, (here - 1.0f) * (float) getHeight() * 0.3f));
        m->paintListBoxItem (row, moved, getWidth(), getHeight(), chosen);
        c.restore();
        c.setColour (list.backgroundColour().withAlpha (1.0f - here));
        c.fillRect (localBounds());
    }

    void mouseEnter (const Mouse&) override { pointer = true; list.pointedAt (row); }
    void mouseExit (const Mouse&) override { pointer = false; list.pointedAt (-1); }

    void mouseDown (const Mouse& e) override
    {
        dragging = false;
        chooseOnUp = false;
        if (! isEnabled()) return;
        if (list.getRowSelectedOnMouseDown() && ! chosen) choose (e, false);
        else chooseOnUp = true;
    }

    void mouseUp (const Mouse& e) override
    {
        if (isEnabled() && chooseOnUp && ! dragging) choose (e, true);
    }

    // Dragged: the rows chosen (or this one, if it isn't and a press doesn't choose), if the
    // model gives words for them.
    void mouseDrag (const Mouse& e) override
    {
        auto* m = list.model;
        if (m == nullptr || ! isEnabled() || ! e.movedSinceDown || dragging) return;
        RowSet dragged;
        if (list.getRowSelectedOnMouseDown() || list.isRowSelected (row)) dragged = list.getSelectedRows();
        else dragged.addRange (row, row + 1);
        if (dragged.isEmpty()) return;
        const auto words = m->getDragSourceDescription (dragged);
        if (words.isEmpty()) return;
        dragging = true;
        list.startDragAndDrop (*this, e, dragged, words);
    }

    void mouseDoubleClick (const Mouse& e) override
    {
        if (isEnabled())
            if (auto* m = list.model) m->listBoxItemDoubleClicked (row, e);
    }

    String getTooltip() const override { return list.model != nullptr ? list.model->getTooltipForRow (row) : String(); }
    String heardTitle() const override { return list.model != nullptr ? list.model->getNameForRow (row) : String(); }
    String heardHelp() const override { return getTooltip(); }
    int chosenState() const override { return chosen ? 1 : 0; }
    bool choosesSeveral() const override { return list.multipleSelection; }
    bool unheard() const override { return list.model != nullptr && row >= list.model->getNumRows(); }

    // A screen reader's: moved to (shown and chosen), pressed (as Return), toggled.
    bool focusAction() override
    {
        list.scrollToEnsureRowIsOnscreen (row);
        list.selectRow (row);
        return true;
    }
    bool activate() override
    {
        focusAction();
        list.keyPressed (Key (Key::enter));
        return true;
    }
    bool toggle() override
    {
        list.flipRowSelection (row);
        return true;
    }

private:
    ListBox& list;
    int row = -1;
    bool chosen = false, dragging = false, chooseOnUp = false, pointer = false;

    void choose (const Mouse& e, bool onUp)
    {
        list.selectRowsBasedOnModifierKeys (row, e.mods, onUp);
        if (auto* m = list.model) m->listBoxItemClicked (row, e);
    }
};

// The rows' scroll view. It holds a ring of row views, enough for what's seen and a few
// more: row r is always shown by the view at r mod their count, so a scroll of one row
// moves one view to the other end instead of every view taking a new row.
class ListBox::Rows final : public Viewport, private Timer
{
public:
    explicit Rows (ListBox& lb) : list (lb)
    {
        setWantsKeyboardFocus (false);
        content.setWantsKeyboardFocus (false);
        setViewedComponent (&content);
        onVisibleAreaChanged = [this] (draw::Rect)
        {
            fitContent (true);
            if (auto* m = list.model) m->listWasScrolled();
            startTimer (50);   // a screen reader told of the rows once they've settled
        };
    }

    ~Rows() override
    {
        stopTimer();
        ring.clear();
        setViewedComponent (nullptr);
    }

    // The first row with a view: one above the top row, for one partly in sight.
    int firstShown() const { return std::max (0, topRow - 1); }
    int ringSize() const { return std::max (1, (int) ring.size()); }

    Row* viewFor (int row) const
    {
        const int first = firstShown();
        if (row < first || row >= first + (int) ring.size()) return nullptr;
        return ring[(size_t) (row % ringSize())].get();
    }

    // The row a view shows: of the rows with views, the one whose place in the ring it is.
    int rowOf (const View* v) const
    {
        const auto found = std::find_if (ring.begin(), ring.end(), [=] (auto& r) { return r.get() == v; });
        if (found == ring.end()) return -1;
        const int place = (int) std::distance (ring.begin(), found), n = ringSize(), first = firstShown();
        return place + n * ((first / n) + (place < (first % n) ? 1 : 0));
    }

    // The content as wide as what's seen (at least the list's least) and as tall as every
    // row; moved up if it ends above the view's bottom while taller than the view.
    void fitContent (bool alsoRows)
    {
        placed = false;
        const auto b = content.bounds();
        const int height = list.totalItems * list.getRowHeight(), seenHeight = getMaximumVisibleHeight();
        float y = b.y;
        if (y + (float) height < (float) seenHeight && height > seenHeight) y = (float) (seenHeight - height);
        content.setBounds ({ b.x, y, (float) std::max (list.minimumRowWidth, getMaximumVisibleWidth()), (float) height });
        if (alsoRows && ! placed) placeRows();
    }

    // The ring sized for what's seen (4 more than the rows that fit), and each view placed
    // and given its row.
    void placeRows()
    {
        placed = true;
        const int rowHeight = list.getRowHeight();
        if (rowHeight <= 0) return;
        const int top = getViewPositionY(), width = content.getWidth();
        const auto wanted = (size_t) (4 + getMaximumVisibleHeight() / rowHeight);
        ring.resize (std::min (wanted, ring.size()));
        while (ring.size() < wanted)
        {
            ring.emplace_back (std::make_unique<Row> (list));
            ring.back()->setVisible (true);
            content.add (*ring.back());
        }
        topRow = top / rowHeight;
        firstWhole = (top + rowHeight - 1) / rowHeight;
        lastWhole = (top + getMaximumVisibleHeight() - 1) / rowHeight;   // measured again: the ring may have changed
        const int first = firstShown();
        for (int row = first; row < first + (int) ring.size(); ++row)
            if (auto* view = viewFor (row))
            {
                const float away = list.passing != nullptr ? list.passing->away (row) : 0.0f;
                view->setBounds (0, row * rowHeight + (int) std::lround (away * (float) rowHeight), width, rowHeight);
                view->show (row, list.isRowSelected (row));
            }
    }

    // A row just chosen brought into sight, unless asked not to: scrolled to the top if it's
    // above; if below, to the bottom; or, for a key's jump of more than a screen, as near the
    // top as the rows allow.
    void showChosen (int row, bool dontScroll, int lastChosen, bool byClick)
    {
        placed = false;
        const int rowHeight = list.getRowHeight();
        if (! dontScroll && row < firstWhole) setViewPosition (getViewPositionX(), row * rowHeight);
        else if (! dontScroll && row >= lastWhole)
        {
            const int onScreen = lastWhole - firstWhole, total = list.totalItems;
            const bool jumped = row >= lastChosen + onScreen && onScreen < total - 1 && ! byClick;
            if (jumped) setViewPosition (getViewPositionX(), std::clamp (row, 0, std::max (0, total - onScreen)) * rowHeight);
            else setViewPosition (getViewPositionX(), std::max (0, (row + 1) * rowHeight - getMaximumVisibleHeight()));
        }
        if (! placed) placeRows();
    }

    void bringIntoSight (int row)
    {
        const int rowHeight = list.getRowHeight();
        if (row < firstWhole) setViewPosition (getViewPositionX(), row * rowHeight);
        else if (row >= lastWhole) setViewPosition (getViewPositionX(), std::max (0, (row + 1) * rowHeight - getMaximumVisibleHeight()));
    }

    // The keys that move through rows are the list's, not the scroll view's, unless a
    // modifier the list doesn't use is held (Shift only when several can be chosen).
    bool keyPressed (const Key& key) override
    {
        const int c = key.code();
        const bool moves = c == Key::up || c == Key::down || c == Key::left || c == Key::right
                        || c == Key::pageUp || c == Key::pageDown || c == Key::home || c == Key::end;
        if (moves)
        {
            const unsigned allowed = list.multipleSelection ? (unsigned) Modifiers::shift : 0u;
            if ((key.modifiers().flags & ~allowed & (unsigned) Modifiers::allKeys) == 0) return false;
        }
        return Viewport::keyPressed (key);
    }

    // Neither the scroll view nor what it scrolls is heard: a screen reader goes straight
    // from the list to its rows.
    struct Unheard final : View { bool unheard() const override { return true; } };
    Unheard content;
    bool unheard() const override { return true; }

private:
    ListBox& list;
    std::vector<std::unique_ptr<Row>> ring;
    int topRow = 0, firstWhole = 0, lastWhole = 0;   // the top row, and the first and last wholly seen
    bool placed = false;   // the rows placed since the last move

    void timerCallback() override
    {
        stopTimer();
        if (auto* p = list.peer()) p->structureSaid();
    }
};

ListBox::ListBox (const String& name, ListBoxModel* m) : listName (name)
{
    describe (Role::list, {});   // its name isn't heard; a title given is
    rows = std::make_unique<Rows> (*this);
    rows->setVisible (true);
    add (*rows);
    setWantsKeyboardFocus (true);
    model = m;
}

ListBox::~ListBox()
{
    remove (*rows);
    rows.reset();
}

ListBox::Moving* ListBox::moving()
{
    if (! isLively()) passing.reset();
    else if (passing == nullptr) passing = std::make_unique<Moving> (*this);
    return passing.get();
}
void ListBox::pointedAt (int row) { if (auto* m = moving()) m->over.to (row < totalItems ? row : -1, 70); }
void ListBox::chosenNow (int row) { if (auto* m = moving()) m->chosen.to (row, 110); }
float ListBox::overness (int row) const { return passing != nullptr ? passing->over.of (row) : 0.0f; }
float ListBox::chosenness (int row) const
{
    const bool is = isRowSelected (row);
    if (passing == nullptr || selected.size() > 1) return is ? 1.0f : 0.0f;
    if (is) return row == passing->chosen.now ? passing->chosen.in.now() : 1.0f;
    return row == passing->chosen.was ? passing->chosen.out.now() : 0.0f;
}
void ListBox::rowsArrive (int first, int count)
{
    auto* m = moving();
    if (m == nullptr || count <= 0) return;
    m->first = first;
    m->end = first + count;
    m->coming.jump (0.0f);
    m->coming.to (1.0f, { 200 });
}

void ListBox::Moving::step (ListBox& l)
{
    if (! from.empty()) l.rows->placeRows();
    if (! coming.isMoving()) { fresh.clear(); from.clear(); }
    l.repaint();
}

std::vector<std::uint64_t> ListBox::keysNow() const
{
    std::vector<std::uint64_t> keys;
    if (model == nullptr || totalItems <= 0 || totalItems > 5000 || model->rowKey (0) == 0) return keys;
    keys.reserve ((size_t) totalItems);
    for (int row = 0; row < totalItems; ++row) keys.push_back (model->rowKey (row));
    return keys;
}

void ListBox::rowsChanged()
{
    const auto before = rowKeys;
    // Where each row is seen now, on its way or not.
    std::vector<float> at (before.size());
    for (size_t i = 0; i < at.size(); ++i) at[i] = (float) i + (passing != nullptr ? passing->away ((int) i) : 0.0f);
    updateContent();
    auto* m = moving();
    if (m == nullptr || before.empty() || rowKeys == before) return;
    std::unordered_map<std::uint64_t, size_t> was;
    for (size_t i = 0; i < before.size(); ++i) was.emplace (before[i], i);
    // No further than what's on screen: one from far away comes in over the edge.
    const float most = (float) rows->ringSize();
    std::vector<bool> fresh (rowKeys.size());
    std::vector<float> from (rowKeys.size());
    for (size_t i = 0; i < rowKeys.size(); ++i)
        if (const auto it = was.find (rowKeys[i]); it == was.end()) fresh[i] = true;
        else from[i] = std::clamp (at[it->second] - (float) i, -most, most);
    m->first = m->end = 0;
    m->coming.jump (0.0f);   // which lets go of the last ones
    m->fresh = std::move (fresh);
    m->from = std::move (from);
    m->coming.to (1.0f, { 180 });
    rows->placeRows();
}

void ListBox::setModel (ListBoxModel* m)
{
    if (model == m) return;
    model = m;
    repaint();
    updateContent();
}

draw::Colour ListBox::backgroundColour() const
{
    if (background) return *background;
    auto* l = lookFor (*this);
    return l != nullptr ? l->listBackground() : draw::Colour (0xffffffffu);
}

draw::Colour ListBox::outlineColour() const
{
    if (outline) return *outline;
    auto* l = lookFor (*this);
    return l != nullptr ? l->listOutline() : draw::Colour (0xff000000u);
}

void ListBox::paint (draw::Canvas& c)
{
    if (! hasDoneInitialUpdate) updateContent();
    moving();   // made as it's first drawn, if it's lively
    c.setColour (backgroundColour());
    const draw::Rect all { 0.0f, 0.0f, (float) getWidth(), (float) getHeight() };
    if (corner > 0) c.fillRoundedRect (all, corner); else c.fillRect (all);
}

// The outline over the rows: four bars inside the edge, the sides between the top and bottom.
void ListBox::paintOver (draw::Canvas& c)
{
    if (outlineThickness <= 0) return;
    const float w = (float) getWidth(), h = (float) getHeight(), t = (float) outlineThickness;
    c.setColour (outlineColour());
    c.fillRect ({ 0.0f, 0.0f, w, t });
    c.fillRect ({ 0.0f, t, t, h - t * 2.0f });
    c.fillRect ({ w - t, t, t, h - t * 2.0f });
    c.fillRect ({ 0.0f, h - t, w, t });
}

void ListBox::resized()
{
    const int t = outlineThickness;
    rows->setBounds ({ (float) t, (float) t, (float) std::max (0, getWidth() - t * 2), (float) std::max (0, getHeight() - t * 2) });
    rows->setSingleStepSizes (20, getRowHeight());
    rows->fitContent (false);
}

void ListBox::visibilityChanged() { rows->fitContent (true); }

Viewport& ListBox::getViewport() { return *rows; }

// The model asked again how many rows; rows chosen past the end let go (and told).
void ListBox::tellChosen (int last)
{
    chosenNow (last);
    if (model != nullptr) model->selectedRowsChanged (last);
    if (auto* p = peer()) p->rowsChosenSaid();
}

void ListBox::updateContent()
{
    hasDoneInitialUpdate = true;
    totalItems = model != nullptr ? model->getNumRows() : 0;
    const bool chosenPastEnd = selected.size() > 0 && selected[selected.size() - 1] >= totalItems;
    if (chosenPastEnd)
    {
        selected.removeRange (totalItems, std::numeric_limits<int>::max());
        lastRowSelected = getSelectedRow (0);
    }
    rows->fitContent (isVisible());
    rows->resized();
    rowKeys = keysNow();
    if (chosenPastEnd) tellChosen (lastRowSelected);
}

void ListBox::selectRow (int row, bool dontScroll, bool deselectOthersFirst)
{
    selectRowInternal (row, dontScroll, deselectOthersFirst, false);
}

// A row chosen (the others let go first, as asked or when only one may be): brought into
// sight and told. Nothing happens if it's already the one chosen; a row outside the list
// lets go of every row, if the others were to be let go.
void ListBox::selectRowInternal (int row, bool dontScroll, bool deselectOthersFirst, bool isMouseClick)
{
    if (! multipleSelection) deselectOthersFirst = true;
    if (isRowSelected (row) && ! (deselectOthersFirst && getNumSelectedRows() > 1)) return;
    if (row < 0 || row >= totalItems)
    {
        if (deselectOthersFirst) deselectAllRows();
        return;
    }
    if (deselectOthersFirst) selected.clear();
    selected.addRange (row, row + 1);
    if (getHeight() == 0 || getWidth() == 0) dontScroll = true;
    rows->showChosen (row, dontScroll, lastRowSelected, isMouseClick);
    lastRowSelected = row;
    chosenNow (row);
    model->selectedRowsChanged (row);
    if (auto* p = peer()) p->rowsChosenSaid();
}

void ListBox::deselectRow (int row)
{
    if (! selected.contains (row)) return;
    selected.removeRange (row, row + 1);
    if (row == lastRowSelected) lastRowSelected = getSelectedRow (0);
    rows->placeRows();
    model->selectedRowsChanged (lastRowSelected);
    if (auto* p = peer()) p->rowsChosenSaid();
}

void ListBox::setSelectedRows (const RowSet& set, bool tellModel)
{
    selected = set;
    selected.removeRange (totalItems, std::numeric_limits<int>::max());
    if (! isRowSelected (lastRowSelected)) lastRowSelected = getSelectedRow (0);
    rows->placeRows();
    if (model != nullptr && tellModel) model->selectedRowsChanged (lastRowSelected);
    if (auto* p = peer()) p->rowsChosenSaid();
}

// Every row from the first to the last chosen (when several may be), the last chosen
// last of all, so it's the one brought into sight and told.
void ListBox::selectRangeOfRows (int firstRow, int lastRow, bool dontScroll)
{
    if (multipleSelection && firstRow != lastRow)
    {
        const int final = std::max (0, totalItems - 1);
        firstRow = std::clamp (firstRow, 0, final);
        lastRow = std::clamp (lastRow, 0, final);
        selected.addRange (std::min (firstRow, lastRow), std::max (firstRow, lastRow) + 1);
        selected.removeRange (lastRow, lastRow + 1);
    }
    selectRowInternal (lastRow, dontScroll, false, true);
}

void ListBox::flipRowSelection (int row)
{
    if (isRowSelected (row)) deselectRow (row);
    else selectRowInternal (row, false, false, true);
}

void ListBox::deselectAllRows()
{
    if (selected.isEmpty()) return;
    selected.clear();
    lastRowSelected = -1;
    rows->placeRows();
    tellChosen (lastRowSelected);
}

// A click's choice: Command (or every click, if asked) flips the row; Shift chooses the
// rows from the last chosen; else the row alone (a right-click on a chosen row keeps the
// choice; a press on one of several chosen keeps the others until it's let go).
void ListBox::selectRowsBasedOnModifierKeys (int row, Modifiers mods, bool isMouseUpEvent)
{
    if (multipleSelection && (mods.isCommandDown() || alwaysFlipSelection))
        flipRowSelection (row);
    else if (multipleSelection && mods.isShiftDown() && lastRowSelected >= 0)
        selectRangeOfRows (lastRowSelected, row);
    else if (! mods.isPopupMenu() || ! isRowSelected (row))
        selectRowInternal (row, false, ! (multipleSelection && ! isMouseUpEvent && isRowSelected (row)), true);
}

int ListBox::getSelectedRow (int index) const
{
    return index >= 0 && index < selected.size() ? selected[index] : -1;
}

int ListBox::getRowContainingPosition (int x, int y) const
{
    if (x < 0 || x >= getWidth()) return -1;
    const int row = (rows->getViewPositionY() + y - (int) rows->bounds().y) / rowHeight;
    return row >= 0 && row < totalItems ? row : -1;
}

// Where a row dropped at this point would go: before the row whose middle is below it.
int ListBox::getInsertionIndexForPosition (int x, int y) const
{
    if (x < 0 || x >= getWidth()) return -1;
    return std::clamp ((rows->getViewPositionY() + y + rowHeight / 2 - (int) rows->bounds().y) / rowHeight, 0, totalItems);
}

draw::Rect ListBox::getRowPosition (int rowNumber, bool relativeToComponentTopLeft) const
{
    int y = (int) rows->bounds().y + rowHeight * rowNumber;
    if (relativeToComponentTopLeft) y -= rows->getViewPositionY();
    return { rows->bounds().x, (float) y, (float) rows->content.getWidth(), (float) rowHeight };
}

void ListBox::setVerticalPosition (double proportion)
{
    const int hidden = rows->content.getHeight() - rows->getHeight();
    rows->setViewPosition (rows->getViewPositionX(), std::max (0, (int) std::nearbyint (proportion * hidden)));
}

double ListBox::getVerticalPosition() const
{
    const int hidden = rows->content.getHeight() - rows->getHeight();
    return hidden > 0 ? rows->getViewPositionY() / (double) hidden : 0;
}

int ListBox::getVisibleRowWidth() const { return rows->getViewWidth(); }
int ListBox::getVisibleContentWidth() const { return rows->getMaximumVisibleWidth(); }
void ListBox::scrollToEnsureRowIsOnscreen (int row) { rows->bringIntoSight (row); }
ScrollBar& ListBox::getVerticalScrollBar() { return rows->getVerticalScrollBar(); }
ScrollBar& ListBox::getHorizontalScrollBar() { return rows->getHorizontalScrollBar(); }

// The arrows, Page Up and Down, Home and End move the choice (with Shift, when several may
// be chosen, they choose every row from the last chosen); Return and Delete go to the
// model for a chosen row; Command-A chooses every row.
bool ListBox::keyPressed (const Key& key)
{
    const int c = key.code();
    const int page = rows->getHeight() / getRowHeight();
    const bool extend = multipleSelection && lastRowSelected >= 0 && key.modifiers().isShiftDown();
    const int from = std::max (0, lastRowSelected);
    // Where each key moves to: with Shift held, and alone.
    struct Move { int towards, alone; };
    std::optional<Move> move;
    switch (c)
    {
        case Key::up:       move = Move { lastRowSelected - 1, std::max (0, lastRowSelected - 1) }; break;
        case Key::down:     move = Move { lastRowSelected + 1, std::min (totalItems - 1, std::max (0, lastRowSelected + 1)) }; break;
        case Key::pageUp:   move = Move { lastRowSelected - page, std::max (0, from - page) }; break;
        case Key::pageDown: move = Move { lastRowSelected + page, std::min (totalItems - 1, from + page) }; break;
        case Key::home:     move = Move { 0, 0 }; break;
        case Key::end:      move = Move { totalItems - 1, totalItems - 1 }; break;
        default: break;
    }
    if (move)
    {
        if (extend) selectRangeOfRows (lastRowSelected, move->towards);
        else selectRow (move->alone);
        return true;
    }
    if (c == Key::enter && isRowSelected (lastRowSelected))
    {
        if (model != nullptr) model->returnKeyPressed (lastRowSelected);
        return true;
    }
    if ((c == Key::deleteForward || c == Key::backspace) && isRowSelected (lastRowSelected))
    {
        if (model != nullptr) model->deleteKeyPressed (lastRowSelected);
        return true;
    }
    // Command and A alone: Ctrl-A on Windows and Linux, where Command is Ctrl.
    if (multipleSelection && (c == 'A' || c == 'a') && (key.modifiers().flags & Modifiers::allKeys) == Modifiers::command)
    {
        selectRangeOfRows (0, std::numeric_limits<int>::max());
        return true;
    }
    return false;
}

// The wheel to whichever bars show, each its own way; else to what holds the list.
void ListBox::mouseWheel (const Mouse& m, const Wheel& w)
{
    bool used = false;
    if (w.deltaX != 0.0f && getHorizontalScrollBar().isVisible()) { used = true; getHorizontalScrollBar().mouseWheel (m, w); }
    if (w.deltaY != 0.0f && getVerticalScrollBar().isVisible()) { used = true; getVerticalScrollBar().mouseWheel (m, w); }
    if (! used) passWheelOn();
}

void ListBox::mouseUp (const Mouse& m)
{
    if (! m.movedSinceDown && model != nullptr) model->backgroundClicked (m);
}

void ListBox::setRowHeight (int h)
{
    rowHeight = std::max (1, h);
    rows->setSingleStepSizes (20, rowHeight);
    updateContent();
}

int ListBox::getNumRowsOnScreen() const { return rows->getMaximumVisibleHeight() / rowHeight; }

void ListBox::setMinimumContentWidth (int w)
{
    minimumRowWidth = w;
    updateContent();
}

void ListBox::setOutlineThickness (int t)
{
    outlineThickness = t;
    resized();
}

void ListBox::repaintRow (int row) { repaint (getRowPosition (row, true)); }

int ListBox::listRowCount() const { return model != nullptr ? model->getNumRows() : 0; }
View* ListBox::listRowView (int row) const { return rows->viewFor (row); }
int ListBox::listRowOf (const View& v) const { return rows->rowOf (&v); }

// A drag of rows: pictured by those dragged that are on screen, from the pointer's place.
void ListBox::startDragAndDrop (const View& from, const Mouse& e, const RowSet& rowsToDrag, const String& description)
{
    std::vector<const View*> pictured;
    const int firstRow = getRowContainingPosition (0, (int) rows->bounds().y);
    for (int i = getNumRowsOnScreen() + 2; --i >= 0;)
        if (rowsToDrag.contains (firstRow + i))
            if (auto* r = rows->viewFor (firstRow + i)) pictured.push_back (r);
    // The pointer, in the list's place (from the row's, up through what holds it).
    draw::Point at = e.position;
    for (const View* v = &from; v != nullptr && v != this; v = v->parent())
    {
        at.x += v->bounds().x;
        at.y += v->bounds().y;
    }
    if (auto* p = peer()) p->startDrag (description, pictured, at);
}

} // namespace kf::ui
