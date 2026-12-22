// Instant Virtual Instrument's window, Kalibre's own copy: see IviPanel.h.
// Ported from the original's Plugin/PluginEditor.cpp, Views.cpp and Theme.cpp,
// line by line where it can be; the keyboard Kalibre's own.
#include "Maths.h"
#include "Screens.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "IviPanel.h"
#include "Articulations.h"
#include "Folders.h"
#include "Instrument.h"
#include "Uikf.h"

#include <string_view>
#include <algorithm>
#include <cmath>
#include <tuple>

namespace kal::ivi
{
using kf::draw::Colour;
using kf::draw::Path;
using kf::draw::Point;
using kf::draw::Rect;

namespace
{
const kf::String audioWildcard = "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";

// The rectangle's calls the original uses, on Kalibre's rectangle.
Rect reduced (Rect r, float dx, float dy) { return { r.x + dx, r.y + dy, std::max (0.0f, r.w - 2 * dx), std::max (0.0f, r.h - 2 * dy) }; }
Rect reduced (Rect r, float d) { return reduced (r, d, d); }
Rect expanded (Rect r, float d) { return { r.x - d, r.y - d, r.w + 2 * d, r.h + 2 * d }; }
float centreX (Rect r) { return r.x + r.w * 0.5f; }
float centreY (Rect r) { return r.y + r.h * 0.5f; }
bool contains (Rect r, Point p) { return p.x >= r.x && p.y >= r.y && p.x < r.right() && p.y < r.bottom(); }
Rect trimmedTop (Rect r, float d) { d = std::min (d, r.h); return { r.x, r.y + d, r.w, r.h - d }; }
Rect trimmedBottom (Rect r, float d) { return { r.x, r.y, r.w, std::max (0.0f, r.h - d) }; }
Rect trimmedLeft (Rect r, float d) { d = std::min (d, r.w); return { r.x + d, r.y, r.w - d, r.h }; }
Rect trimmedRight (Rect r, float d) { return { r.x, r.y, std::max (0.0f, r.w - d), r.h }; }
Rect removeFromTop (Rect& r, float d) { d = std::min (d, r.h); Rect top { r.x, r.y, r.w, d }; r = trimmedTop (r, d); return top; }
Rect removeFromLeft (Rect& r, float d) { d = std::min (d, r.w); Rect left { r.x, r.y, d, r.h }; r = trimmedLeft (r, d); return left; }
Rect removeFromBottom (Rect& r, float d) { d = std::min (d, r.h); Rect b { r.x, r.bottom() - d, r.w, d }; r.h -= d; return b; }
Rect sizeKeepingCentre (Rect r, float w, float h) { return { r.x + (r.w - w) * 0.5f, r.y + (r.h - h) * 0.5f, w, h }; }
Rect unscaled (Rect r, float s) { return { r.x / s, r.y / s, r.w / s, r.h / s }; }

void triangle (kf::draw::Canvas& g, float x1, float y1, float x2, float y2, float x3, float y3)
{
    Path p;
    p.moveTo (x1, y1);
    p.lineTo (x2, y2);
    p.lineTo (x3, y3);
    p.close();
    g.fillPath (p);
}

// An arc from one angle to another, clockwise from 12 o'clock, in straight steps about 2 long.
Path arc (float cx, float cy, float r, float from, float to)
{
    Path p;
    const int steps = std::max (2, (int) std::ceil (std::abs (to - from) * std::max (4.0f, r) / 2.0f));
    for (int i = 0; i <= steps; ++i)
    {
        const float a = from + (to - from) * (float) i / (float) steps;
        const float x = cx + r * std::sin (a), y = cy - r * std::cos (a);
        if (i == 0) p.moveTo (x, y);
        else p.lineTo (x, y);
    }
    return p;
}

bool isBlack (int note) { return ((1 << (note % 12)) & 0x054a) != 0; }
kf::String noteName (int n) { return midiNoteName (n); }

float gainToDecibels (float gain, float minusInfinity)
{
    return gain > 0.0f ? std::max (minusInfinity, std::log10 (gain) * 20.0f) : minusInfinity;
}

// A view's own words, one line or wrapped by word.
std::vector<kf::String> wordsOf (const kf::String& s)
{
    std::vector<kf::String> out;
    const auto& t = s.toStdString();
    size_t i = 0;
    while (i < t.size())
    {
        while (i < t.size() && t[i] == ' ') ++i;
        if (i >= t.size()) break;
        auto j = t.find (' ', i);
        if (j == std::string::npos) j = t.size();
        out.push_back (kf::String (t.substr (i, j - i)));
        i = j;
    }
    return out;
}

std::vector<kf::String> wrapped (const kf::String& s, float width)
{
    std::vector<kf::String> out;
    kf::String line;
    for (const auto& word : wordsOf (s))
    {
        const auto tried = line.isEmpty() ? word : line + " " + word;
        if (line.isNotEmpty() && theme::textWidth (tried) > width)
        {
            out.push_back (line);
            line = word;
        }
        else
            line = tried;
    }
    if (line.isNotEmpty() || out.empty()) out.push_back (line);
    return out;
}

float lineHeight() { return kf::draw::measurer().layOut ("Ag", theme::font()).height(); }

/** A cell's width: at least 68 points, and wide enough for its label on two lines. */
int labelFit (const kf::String& name)
{
    const float one = theme::textWidth (name);
    if (one + 10.0f <= 68.0f)
        return 68;
    float best = one;
    const auto words = wordsOf (name);
    for (size_t i = 1; i < words.size(); ++i)
    {
        kf::String a, b;
        for (size_t j = 0; j < words.size(); ++j)
        {
            auto& side = j < i ? a : b;
            side = side.isEmpty() ? words[j] : side + " " + words[j];
        }
        best = std::min (best, std::max (theme::textWidth (a), theme::textWidth (b)));
    }
    return std::max (68, (int) std::ceil (best) + 10);
}

kf::String articulationHint (Articulation a)
{
    switch (a)
    {
        case Articulation::Sustain:    return "A long note that holds while the key is down.";
        case Articulation::Legato:     return "Play overlapping notes and they glide into each other without a new attack.";
        case Articulation::Staccato:   return "Short and detached. Plays to its end whatever the key does.";
        case Articulation::Spiccato:   return "Shorter and brighter than staccato, off the string.";
        case Articulation::Marcato:    return "An accented, bright attack that settles into a softer held note.";
        case Articulation::Pizzicato:  return "Plucked: it rings and dies away, the upper partials first.";
        case Articulation::Tremolo:    return "A fast, slightly uneven tremolo. Tremolo rate sets its speed.";
        case Articulation::Swell:      return "A crescendo from soft, growing brighter through the layers.";
        case Articulation::Fortepiano: return "A loud attack that drops straight to soft.";
        case Articulation::Count:      break;
    }
    return {};
}

/** Lays views left to right, wrapping at the edge (in unscaled points). */
struct Flow
{
    int x0, width, x, y, rowH = 0;
    std::function<void (kf::ui::View&, float, float, float, float)> place;
    Flow (int left, int w, int top, std::function<void (kf::ui::View&, float, float, float, float)> p)
        : x0 (left), width (w), x (left), y (top), place (std::move (p)) {}
    void add (kf::ui::View& c, int w, int h)
    {
        if (x > x0 && x + w > x0 + width)
            newRow();
        place (c, (float) x, (float) y, (float) w, (float) h);
        x += w + theme::gap;
        rowH = std::max (rowH, h);
    }
    void newRow() { x = x0; y += rowH + theme::gap; rowH = 0; }
    int bottom() const { return y + rowH; }
};

void drawRoll (kf::draw::Canvas& g, Rect r)
{
    g.setColour (theme::roll);
    g.fillRoundedRect (r, 4.0f);
    g.setColour (theme::rule);
    g.drawRoundedRect (reduced (r, 0.5f), 4.0f, 1.0f);
}

/** Draws the keyboard's ring if v has it; returns what is left inside it. */
Rect focusRing (kf::draw::Canvas& g, const kf::ui::View& v, Rect r, float corner = 4.0f)
{
    if (! v.hasKeyboardFocus())
        return r;
    g.setColour (theme::focus);
    g.drawRoundedRect (reduced (r, 1.0f), corner + 2.0f, 2.0f);
    return reduced (r, 4.0f);
}

/** A click leaves the keyboard where it was, as on the Mac; Tab reaches controls instead. */
void clicksKeepFocus (kf::ui::View& v)
{
    if (dynamic_cast<kf::ui::Button*> (&v) != nullptr || dynamic_cast<kf::ui::ComboBox*> (&v) != nullptr
        || dynamic_cast<kf::ui::Slider*> (&v) != nullptr)
        v.setMouseClickGrabsKeyboardFocus (false);
    for (auto* child : v.children())
        clicksKeepFocus (*child);
}

bool holdsKeys (const kf::ui::View& v)
{
    if (v.hasKeyboardFocus()) return true;
    for (auto* child : v.children())
        if (holdsKeys (*child)) return true;
    return false;
}
} // namespace

// ============================================================================ theme

namespace theme
{
kf::draw::Font font()
{
    // The original's 13 is the font's whole height; Kalibre sizes by points, so through
    // the typeface's own ascent and descent.
    return kf::draw::ofHeight (textPt);
}

float textWidth (const kf::String& s) { return kf::draw::measurer().layOut (s, font()).width; }

int buttonWidth (const kf::String& s) { return std::max (controlHeight, (int) std::ceil (textWidth (s)) + 28); }

kf::String lines (const kf::String& s, int max)
{
    kf::String out;
    bool firstPara = true;
    std::string all = s.toStdString(), para;
    size_t start = 0;
    while (start <= all.size())
    {
        auto end = all.find ('\n', start);
        if (end == std::string::npos) end = all.size();
        para = all.substr (start, end - start);
        if (! para.empty() && para.back() == '\r') para.pop_back();
        kf::String line;
        if (! firstPara) out = out + "\n";
        firstPara = false;
        bool firstLine = true;
        for (auto& word : wordsOf (kf::String (para)))
        {
            if (line.isNotEmpty() && line.length() + 1 + word.length() > max)
            {
                out = out + (firstLine ? "" : "\n") + line;
                firstLine = false;
                line = {};
            }
            line = line + (line.isEmpty() ? "" : " ") + word;
        }
        out = out + (firstLine ? "" : "\n") + line;
        if (end >= all.size()) break;
        start = end + 1;
    }
    return out;
}

Colour withAlpha (Colour c, float a)
{
    const uint32_t byte = a <= 0.0f ? 0u : a >= 1.0f ? 255u : (uint32_t) (int) std::lround (a * 255.0f);
    return Colour ((c.argb & 0x00ffffffu) | (byte << 24));
}

// One opaque colour a part of the way to another, in 255ths, two channels at a time (red
// and blue, alpha and green): each moves by its difference times the part, over 256. Kept
// to the bit, with its one quirk (the original's pictures have it): a channel moving down
// can take one off the channel two bytes above it (red's from blue's move, alpha's from
// green's), so a colour can come back a shade see-through.
Colour interpolated (Colour c, Colour other, float proportionOfOther)
{
    if (proportionOfOther <= 0) return c;
    if (proportionOfOther >= 1.0f) return other;
    const uint32_t amount = (uint32_t) (int) std::lround (proportionOfOther * 255.0f);
    uint32_t dEnd = c.argb & 0x00ff00ffu, dAg = (c.argb >> 8) & 0x00ff00ffu;
    const uint32_t sEnd = other.argb & 0x00ff00ffu, sAg = (other.argb >> 8) & 0x00ff00ffu;
    dEnd += (((sEnd - dEnd) * amount) >> 8) & 0x00ff00ffu;
    dAg += (((sAg - dAg) * amount) >> 8) & 0x00ff00ffu;
    return Colour ((dEnd & 0x00ff00ffu) | ((dAg & 0x00ff00ffu) << 8));
}

Colour shade (Colour c, float amount)
{
    // keep the alpha: a colour handed back transparent is a bug this function has had before
    const auto alpha = (float) c.alpha() / 255.0f;
    if (amount >= 0) return interpolated (c, withAlpha (Colour (0xffffffffu), alpha), amount);
    return interpolated (c, withAlpha (Colour (0xff000000u), alpha), -amount);
}
} // namespace theme

using namespace theme;

// ============================================================================ the scaled canvas

const Path& Scaled::m (const Path& p)
{
    scaled = p;
    for (auto& piece : scaled.pieces)
        for (auto& pt : piece.points)
            pt = { pt.x * scale, pt.y * scale };
    return scaled;
}

// ============================================================================ look

void IviLook::drawButton (kf::draw::Canvas& c, const kf::ui::Button& b, bool highlighted, bool down)
{
    Scaled g (c, scale);
    const Rect local { 0, 0, b.bounds().w / scale, b.bounds().h / scale };
    auto r = reduced (focusRing (g, b, local), 0.5f);
    const bool on = b.getToggleState();
    Colour fill = on ? accent : control;
    if (! b.isEnabled())   fill = withAlpha (fill, 0.4f);
    else if (down)         fill = on ? shade (accent, -0.18f) : controlHeld;
    else if (highlighted)  fill = on ? shade (accent, 0.18f) : controlHover;
    if (b.isLively() && b.isEnabled())
    {
        // One colour passing into the next, lit from its middle, as the rest of Kalibre's (0207).
        const auto s = b.shown();
        const auto mix = [&s] (Colour is, Colour over, Colour held) { return interpolated (interpolated (is, over, s.over), held, s.down); };
        g.setColour (mix (control, controlHover, controlHeld));
        g.fillRoundedRect (r, 3.0f);
        fill = withAlpha (mix (accent, shade (accent, 0.18f), shade (accent, -0.18f)), s.on);
        const float in = r.w * 0.5f * (1.0f - s.on);
        if (s.on > 0.0f) { g.setColour (fill); g.fillRoundedRect ({ r.x + in, r.y, r.w - in * 2.0f, r.h }, 3.0f); }
    }
    else
    {
        g.setColour (fill);
        g.fillRoundedRect (r, 3.0f);
    }
    g.setColour (ink);
    g.drawRoundedRect (r, 3.0f, 1.0f);

    // Ink on every button, chosen or not: the controls are lighter than the
    // ground, so the window's own light text would vanish on them.
    const auto f = font();
    g.setFont (f);
    g.setColour (b.isEnabled() ? ink : withAlpha (ink, 0.55f));
    const Rect area { 4, 2, std::floor (local.w) - 8, std::floor (local.h) - 4 };
    g.drawFittedText (b.getButtonText(), area, kf::draw::centred, 1, 1.0f);
}

float IviLook::buttonWidth (const kf::ui::Button& b, float) { return (float) theme::buttonWidth (b.getButtonText()) * scale; }

void IviLook::drawTickBox (kf::draw::Canvas& c, const kf::ui::TickBox& b, bool highlighted, bool)
{
    Scaled g (c, scale);
    const float w = b.bounds().w / scale, h = b.bounds().h / scale;
    if (b.hasKeyboardFocus())
    {
        // the ring goes round the box and its words, as the Mac's does
        g.setColour (focus);
        g.drawRoundedRect ({ 1.0f, 1.0f, std::min (w - 2.0f, textWidth (b.getButtonText()) + 34.0f), h - 2.0f }, 5.0f, 2.0f);
    }
    const Rect box { 7.0f, (h - 16.0f) * 0.5f, 16.0f, 16.0f };
    g.setColour (b.getToggleState() ? accent : (highlighted ? controlHover : control));
    g.fillRoundedRect (box, 3.0f);
    g.setColour (ink);
    g.drawRoundedRect (box, 3.0f, 1.0f);
    if (b.getToggleState())
    {
        Path tick;
        tick.moveTo (box.x + 4.0f, centreY (box));
        tick.lineTo (box.x + 7.0f, box.bottom() - 4.0f);
        tick.lineTo (box.right() - 3.5f, box.y + 4.0f);
        g.strokePath (tick, kf::draw::Stroke { 2.0f });
    }
    g.setColour (b.isEnabled() ? text : edge);
    g.setFont (font());
    g.drawText (b.getButtonText(), { 31.0f, 0.0f, std::floor (w) - 31.0f, std::floor (h) }, kf::draw::centredLeft, true);
}

void IviLook::drawRotarySlider (kf::draw::Canvas& c, const kf::ui::Slider& s, Rect areaIn, float pos, float start, float end)
{
    Scaled g (c, scale);
    auto bounds = unscaled (areaIn, scale);
    if (s.hasKeyboardFocus())
    {
        g.setColour (focus);
        g.drawRoundedRect (reduced (bounds, 1.0f), 6.0f, 2.0f);
    }
    bounds = reduced (bounds, 5.0f);
    const float radius = std::min (bounds.w, bounds.h) * 0.5f;
    const Point ctr { centreX (bounds), centreY (bounds) };
    const float angle = start + pos * (end - start);
    const float trackW = 5.0f;
    const float trackR = radius - trackW * 0.5f - 1.0f;
    using kf::draw::Stroke;
    const auto rounded = [] (float t) { return Stroke { t, Stroke::Joint::Curved, Stroke::End::Rounded }; };

    // the track: sunken, with a 4.7:1 edge so it can be seen (Apple asks 3:1 for things you grab)
    const auto track = arc (ctr.x, ctr.y, trackR, start, end);
    g.setColour (edge);
    g.strokePath (track, rounded (trackW + 2.0f));
    g.setColour (sunken);
    g.strokePath (track, rounded (trackW));

    // the value: the controls' grey, the yellow while it is being dragged (as Good Idea's slider grab)
    const bool dragging = s.isDragging();
    g.setColour (dragging ? accent : control);
    g.strokePath (arc (ctr.x, ctr.y, trackR, start, angle), rounded (trackW));

    // the knob: raised like a button, ink pointer
    const float kr = trackR - trackW - 3.0f;
    const bool over = s.isMouseOverOrDragging() && s.isEnabled();
    g.setColour (! s.isEnabled() ? withAlpha (control, 0.4f) : (over ? controlHover : control));
    g.fillEllipse ({ ctr.x - kr, ctr.y - kr, kr * 2.0f, kr * 2.0f });
    g.setColour (ink);
    g.drawEllipse ({ ctr.x - kr, ctr.y - kr, kr * 2.0f, kr * 2.0f }, 1.0f);
    // the pointer: a rounded bar from the top, turned to the value
    Path pointer;
    const float px = -1.5f, py = -kr + 2.0f, pw = 3.0f, ph = kr * 0.6f, pr = 1.5f;
    const float ca = std::cos (angle), sa = std::sin (angle);
    auto put = [&] (float x, float y) { pointer.lineTo (ctr.x + x * ca - y * sa, ctr.y + x * sa + y * ca); };
    for (int corner = 0; corner < 4; ++corner)
    {
        const float cx = corner == 0 || corner == 3 ? px + pr : px + pw - pr;
        const float cy = corner < 2 ? py + pr : py + ph - pr;
        const float a0 = (float) (corner + 2) * 1.5707963f;   // from the left (0), the top (1)...
        for (int i = 0; i <= 3; ++i)
        {
            const float a = a0 + 1.5707963f * (float) i / 3.0f;
            put (cx + pr * std::cos (a), cy + pr * std::sin (a));
        }
    }
    pointer.close();
    g.fillPath (pointer);
}

// The value under a knob, as the original's text box drew it, in its colours.
void IviLook::drawSliderValue (kf::draw::Canvas& c, const kf::ui::Slider& s, Rect boxIn, const kf::String& words)
{
    Scaled g (c, scale);
    const auto box = unscaled (boxIn, scale);
    g.setColour (sunken);
    g.fillRect (box);
    const float alpha = s.isEnabled() ? 1.0f : 0.5f;
    g.setColour (text.withMultipliedAlpha (alpha));
    g.setFont (font());
    const auto area = reduced (box, 5.0f, 1.0f);
    g.drawFittedText (words, area, kf::draw::centred, std::max (1, (int) (area.h / textPt)), 0.0f);
    g.setColour (edge.withMultipliedAlpha (alpha));
    g.drawRect (box, 1.0f);
}

kf::ui::TextEditStyle IviLook::sliderTyping (const kf::ui::Slider&)
{
    kf::ui::TextEditStyle t;
    t.font = font();
    t.font.height *= scale;
    t.text = text;
    t.background = sunken;
    t.outline = edge;
    t.highlight = withAlpha (accent, 0.35f);
    t.numbers = true;
    return t;
}

void IviLook::drawComboBox (kf::draw::Canvas& c, const kf::ui::ComboBox& box, bool down)
{
    Scaled g (c, scale);
    const Rect local { 0, 0, box.bounds().w / scale, box.bounds().h / scale };
    auto r = reduced (focusRing (g, box, local), 0.5f);
    g.setColour (! box.isEnabled() ? withAlpha (control, 0.4f) : (down ? controlHeld : (box.isOver() ? controlHover : control)));
    g.fillRoundedRect (r, 3.0f);
    g.setColour (ink);
    g.drawRoundedRect (r, 3.0f, 1.0f);
    const float ax = r.right() - 12.0f, ay = centreY (r);
    triangle (g, ax - 4.5f, ay - 2.0f, ax + 4.5f, ay - 2.0f, ax, ay + 3.0f);
}

kf::draw::Rect IviLook::comboBoxTextArea (const kf::ui::ComboBox& box)
{
    // the original's positionComboBoxText, in the window's pixels
    const float w = std::round (box.bounds().w / scale), h = std::round (box.bounds().h / scale);
    return { 6.0f * scale, 1.0f * scale, (w - 26.0f) * scale, (h - 2.0f) * scale };
}

void IviLook::drawComboBoxText (kf::draw::Canvas& c, const kf::ui::ComboBox& box, Rect at, const kf::String& words, bool)
{
    Scaled g (c, scale);
    const auto area = reduced (unscaled (at, scale), 5.0f, 1.0f);
    g.setColour (ink.withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
    g.setFont (font());
    g.drawFittedText (words, area, kf::draw::centredLeft, std::max (1, (int) (area.h / textPt)), 0.0f);
}

// The window's scroll bar isn't zoomed: it's the window's, not the content's.
void IviLook::drawScrollbar (kf::draw::Canvas& g, const kf::ui::ScrollBar&, Rect area, bool vertical, int thumbStart, int thumbSize, bool over, bool down)
{
    g.setColour (sunken);
    g.fillRect (area);
    const Rect t = vertical ? Rect { area.x + 2, (float) thumbStart, area.w - 4, (float) thumbSize }
                            : Rect { (float) thumbStart, area.y + 2, (float) thumbSize, area.h - 4 };
    g.setColour (down ? control : (over ? controlHover : thumb));
    g.fillRoundedRect (t, 3.0f);
}

namespace ui
{
// ============================================================================ text row

float TextRow::place (Rect area)
{
    area = reduced (area, 10.0f, 0.0f);
    const float lw = textWidth (left), rw = textWidth (right);
    rows = (right.isEmpty() || lw + (float) gap + rw <= area.w) ? 1 : 2;
    leftBox = { area.x, area.y + 3.0f, std::min (lw + 1.0f, area.w), lineHeight - 6.0f };
    const float ry = area.y + (float) (rows - 1) * lineHeight + 3.0f;
    rightBox = right.isEmpty() ? Rect()
                               : Rect { rows == 1 ? area.right() - rw - 1.0f : area.x, ry, std::min (rw + 1.0f, area.w), lineHeight - 6.0f };
    return lineHeight * (float) rows;
}

void TextRow::draw (kf::draw::Canvas& g, Colour leftColour, Colour rightColour) const
{
    g.setFont (font());
    g.setColour (leftColour);
    g.drawText (left, leftBox, kf::draw::centredLeft, true);
    if (right.isNotEmpty())
    {
        g.setColour (rightColour);
        g.drawText (right, rightBox, kf::draw::centredLeft, true);
    }
}

Colour layerColour (int layer, int numLayers)
{
    // from the menus' grey to the held controls' grey: every step stays blue (R < G < B)
    const float t = numLayers <= 1 ? 0.6f : (float) layer / (float) (numLayers - 1);
    return interpolated (popup, controlHeld, t);
}

// ============================================================================ waveform

void WaveformView::refresh()
{
    auto m = processor.getModel();
    if (m != shown)
    {
        shown = m;
        peaks.clear();
        resized();
    }
    repaint();
}

void WaveformView::tick()
{
    const float p = processor.getEngine().getPlayheadFrame();
    if (std::abs (p - lastPlayhead) > 0.5f || (p < 0.0f) != (lastPlayhead < 0.0f) || processor.isAnalysing())
        repaint();
}

void WaveformView::resized()
{
    header.left = "Sample";
    header.right = {};
    if (shown != nullptr)
        header.right = shown->name + "  ·  " + kf::String (shown->durationSeconds(), 2) + " s  ·  " + kf::String (shown->sampleRate / 1000.0, 1) + " kHz";
    header.place (area());
}

void WaveformView::paintScaled (kf::draw::Canvas& g)
{
    drawRoll (g, area());
    header.draw (g, label, textDim);
    auto box = trimmedBottom (reduced (trimmedTop (area(), TextRow::lineHeight * (float) header.rows), 10.0f, 0.0f), 8.0f);

    g.setFont (font());
    if (shown == nullptr)
    {
        g.setColour (textDim);
        g.drawText (processor.isAnalysing() ? kf::String ("Analysing…") : kf::String ("Drop a sample here, or choose Load Sample…"),
                    box, kf::draw::centred, true);
    }
    else
    {
        const auto& m = *shown;
        auto labels = removeFromTop (box, 18.0f);
        const int w = std::max (1, (int) box.w);
        const auto* x = m.source.getReadPointer (0);
        const int n = m.source.getNumSamples();

        if ((int) peaks.size() != w)
        {
            peaks.assign ((size_t) w, { 0.0f, 0.0f });
            for (int px = 0; px < w; ++px)
            {
                const int a = (int) ((int64_t) px * n / w), b = std::max (a + 1, (int) ((int64_t) (px + 1) * n / w));
                float lo = 0.0f, hi = 0.0f;
                for (int i = a; i < b && i < n; ++i)
                {
                    lo = std::min (lo, x[i]);
                    hi = std::max (hi, x[i]);
                }
                peaks[(size_t) px] = { lo, hi };
            }
        }

        const double dur = m.durationSeconds();
        auto xFor = [&] (double frame) { return box.x + (float) (m.frameToSeconds (frame) / dur) * box.w; };

        const float aX0 = xFor (m.onsetFrame), aX1 = xFor (m.attackEndFrame);
        const float lX0 = xFor (m.loopStartFrame), lX1 = xFor (m.loopEndFrame);
        g.setColour (frameHover);
        g.fillRect ({ aX0, box.y, std::max (1.0f, aX1 - aX0), box.h });
        g.setColour (m.decaying ? frameHover : rule);
        g.fillRect ({ lX0, box.y, std::max (1.0f, lX1 - lX0), box.h });

        float peak = 1.0e-6f;
        for (auto& p : peaks)
            peak = std::max ({ peak, -p.first, p.second });
        const float mid = centreY (box), half = box.h * 0.47f / peak;
        g.setColour (control);
        for (int px = 0; px < w; ++px)
        {
            const auto& p = peaks[(size_t) px];
            const float top = mid - p.second * half, bottom = mid - p.first * half + 1.0f;
            if (bottom > top) g.fillRect ({ (float) ((int) box.x + px), top, 1.0f, bottom - top });
        }

        g.setColour (thumb);
        for (float lx : { aX1, lX0, lX1 })
            g.fillRect ({ (float) (int) lx, box.y, 1.0f, box.h });

        g.setColour (textDim);
        g.drawText ("Attack", { aX0, labels.y, std::max (60.0f, aX1 - aX0 + 40.0f), 18.0f }, kf::draw::centredLeft, true);
        g.drawText (m.decaying ? kf::String ("Loop — used when Sustain is Loop") : kf::String ("Sustain loop"),
                    { lX0 + 4.0f, labels.y, std::max (240.0f, lX1 - lX0), 18.0f }, kf::draw::centredLeft, true);

        lastPlayhead = processor.getEngine().getPlayheadFrame();
        if (lastPlayhead >= 0.0f)
        {
            g.setColour (focus);
            g.fillRect ({ xFor (lastPlayhead) - 1.0f, box.y, 2.0f, box.h });
        }
    }

    if (processor.isAnalysing())
    {
        auto bar = sizeKeepingCentre (area(), std::min (300.0f, (float) (int) width() - 40.0f), 8.0f);
        bar.y += 24.0f;
        g.setColour (sunken);
        g.fillRoundedRect (bar, 3.0f);
        g.setColour (edge);
        g.drawRoundedRect (bar, 3.0f, 1.0f);
        g.setColour (control);
        auto inner = reduced (bar, 1.0f);
        inner.w = (bar.w - 2.0f) * processor.getAnalysisProgress();
        g.fillRoundedRect (inner, 2.0f);
    }
}

// ============================================================================ spectrum

void SpectrumView::resized()
{
    auto m = processor.getModel();
    header.left = "Spectral model";
    header.right = m != nullptr ? kf::String (m->numPartials) + " partials" : kf::String();
    header.place (area());
}

void SpectrumView::paintScaled (kf::draw::Canvas& g)
{
    drawRoll (g, area());
    auto m = processor.getModel();
    if (header.right.isEmpty() != (m == nullptr))
        resized();
    header.draw (g, label, textDim);
    auto box = trimmedBottom (reduced (trimmedTop (area(), TextRow::lineHeight * (float) header.rows), 10.0f, 0.0f), 22.0f);
    if (m == nullptr)
        return;

    const int frame = kf::limit (0, m->numFrames - 1, (m->loopStartFrame + m->loopEndFrame) / 2);
    const float fLo = 30.0f, fHi = 20000.0f;
    auto xFor = [&] (float f) { return box.x + box.w * std::log (f / fLo) / std::log (fHi / fLo); };

    float maxDb = -200.0f;
    for (int h = 0; h < m->numPartials; ++h)
        maxDb = std::max (maxDb, m->partialDb (frame, h));
    constexpr float range = 90.0f;
    auto yFor = [&] (float dB) { return box.bottom() - box.h * kf::limit (0.0f, 1.0f, (dB - (maxDb - range)) / range); };

    g.setFont (font());
    for (float f : { 100.0f, 1000.0f, 10000.0f })
    {
        g.setColour (rollLine);
        g.fillRect ({ (float) (int) xFor (f), box.y, 1.0f, box.h });
        g.setColour (textDim);
        g.drawText (f >= 1000.0f ? kf::String ((int) (f / 1000.0f)) + " kHz" : kf::String ((int) f) + " Hz",
                    { xFor (f) + 3.0f, box.bottom() + 3.0f, 60.0f, 17.0f }, kf::draw::centredLeft, true);
    }

    Path noise;
    noise.moveTo (xFor (m->bandCentre[0]), box.bottom());
    for (int b = 0; b < m->numBands; ++b)
        noise.lineTo (xFor (m->bandCentre[(size_t) b]),
                      yFor (gainToDecibels (m->noiseAmp[(size_t) frame * (size_t) m->numBands + (size_t) b], -200.0f)));
    noise.lineTo (xFor (m->bandCentre[(size_t) m->numBands - 1]), box.bottom());
    noise.close();
    g.setColour (rule);
    g.fillPath (noise);

    const double f0 = m->f0Ref * m->f0Ratio[(size_t) frame];
    Path body;
    g.setColour (control);
    for (int h = 0; h < m->numPartials; ++h)
    {
        const auto idx = (size_t) frame * (size_t) m->numPartials + (size_t) h;
        const float f = (float) (m->ratio[idx] * f0);
        if (f < fLo || f > fHi)
            continue;
        const float x = xFor (f);
        g.drawLine ({ x, box.bottom() }, { x, yFor (m->partialDb (frame, h)) }, 1.5f);
        const float env = m->slopeA[(size_t) frame] + m->slopeB[(size_t) frame] * m->logRatio[idx] + m->envDb[idx];
        body.lineTo (x, yFor (env));
    }
    g.setColour (text);
    g.strokePath (body, kf::draw::Stroke { 1.2f });
}

// ============================================================================ zone map

ZoneMapView::ZoneMapView (IviDevice& p, const float& s) : Part (s), processor (p)
{
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    describe (kf::ui::Role::group, "Zone map");
}

Rect ZoneMapView::gridArea() const
{
    auto r = trimmedRight (trimmedLeft (area(), (float) labelWidth), 10.0f);
    r = trimmedTop (r, TextRow::lineHeight * (float) header.rows + 18.0f);
    return trimmedBottom (r, TextRow::lineHeight * (float) legend.rows + 2.0f);
}

void ZoneMapView::updateText()
{
    const auto bs = processor.currentBuildSettings();
    const auto es = processor.currentEngineSettings();
    const int keys = bs.highKey - bs.lowKey + 1;
    const int total = keys * bs.numLayers * bs.numRoundRobins * kNumArticulations;
    header.left = "Library";
    kf::String thousands = kf::String (total % 1000);
    while (thousands.length() < 3) thousands = "0" + thousands;
    header.right = kf::String (keys) + " keys × " + kf::String (bs.numLayers) + " layers × " + kf::String (bs.numRoundRobins) + " round robins × "
                 + kf::String (kNumArticulations) + " articulations = "
                 + (total >= 1000 ? kf::String (total / 1000) + "," + thousands : kf::String (total)) + " zones";
    legend.left = "Rows are dynamic layers; stripes are round robins. Click a cell to hear it.";
    legend.right = {};
    if (es.keyswitchesEnabled)
        legend.right = "Keyswitches " + noteName (es.keyswitchBase) + "–" + noteName (es.keyswitchBase + kNumArticulations - 1)
                     + " · now " + articulationName ((Articulation) processor.getEngine().getArticulation());
}

int ZoneMapView::heightFor (int w) const
{
    TextRow h = header, l = legend;
    const Rect a { 0.0f, 0.0f, (float) w, 100.0f };
    const int layers = processor.currentBuildSettings().numLayers;
    return (int) (h.place (a) + 18.0f + (float) std::max (90, layers * 18) + l.place (a) + 2.0f);
}

void ZoneMapView::resized()
{
    updateText();
    const auto a = area();
    header.place (a);
    legend.place ({ a.x, a.h - TextRow::lineHeight * 2.0f, a.w, TextRow::lineHeight * 2.0f });
    // the legend sits at the bottom: place it again now that its row count is known
    legend.place ({ a.x, a.h - TextRow::lineHeight * (float) legend.rows, a.w, TextRow::lineHeight * (float) legend.rows });
}

ZoneMapView::Hit ZoneMapView::hitAt (Point p) const
{
    const auto a = gridArea();
    if (! contains (a, p))
        return {};
    const auto bs = processor.currentBuildSettings();
    Hit h;
    h.key = kf::limit (0, 127, (int) ((p.x - a.x) / a.w * 128.0f));
    h.layer = kf::limit (0, bs.numLayers - 1, bs.numLayers - 1 - (int) ((p.y - a.y) / a.h * (float) bs.numLayers));
    return h;
}

kf::String ZoneMapView::describeHit (Hit h) const
{
    if (h.key < 0)
        return {};
    const auto es = processor.currentEngineSettings();
    const auto bs = processor.currentBuildSettings();
    const auto name = noteName (h.key);
    if (es.keyswitchesEnabled && h.key >= es.keyswitchBase && h.key < es.keyswitchBase + kNumArticulations)
        return name + " — keyswitch for " + articulationName ((Articulation) (h.key - es.keyswitchBase)) + ". Click to choose it.";
    if (h.key >= bs.lowKey && h.key <= bs.highKey)
        return name + " — layer " + Instrument::layerName (h.layer, bs.numLayers) + " (" + kf::String (h.layer + 1) + " of "
             + kf::String (bs.numLayers) + "), " + kf::String (bs.numRoundRobins) + " round robins. Click to hear it.";
    return name + " is outside the mapped keys. Lowest key and Highest key set them.";
}

void ZoneMapView::paintScaled (kf::draw::Canvas& g)
{
    drawRoll (g, area());

    const auto bs = processor.currentBuildSettings();
    const auto es = processor.currentEngineSettings();
    const auto& engine = processor.getEngine();
    const bool haveModel = processor.getModel() != nullptr;
    const int currentArt = engine.getArticulation();
    {
        const auto before = legend.right;
        updateText();
        if (legend.right != before)
            resized();
    }
    header.draw (g, label, textDim);

    const auto grid = gridArea();
    const float kw = grid.w / 128.0f;
    const int L = bs.numLayers, R = bs.numRoundRobins;
    const float rowH = grid.h / (float) L;

    g.setFont (font());
    for (int k = 0; k < 128; k += 12)
    {
        g.setColour (textDim);
        g.drawText (noteName (k), { grid.x + (float) k * kw, grid.y - 18.0f, 40.0f, 17.0f }, kf::draw::centredLeft, true);
    }

    for (int k = 0; k < 128; ++k)
    {
        const Rect col { grid.x + (float) k * kw, grid.y, kw, grid.h };
        g.setColour (isBlack (k) ? sunken : roll);
        g.fillRect (col);

        if (es.keyswitchesEnabled && k >= es.keyswitchBase && k < es.keyswitchBase + kNumArticulations)
        {
            // keyswitches are buttons: the controls' grey, the chosen one the accent
            const bool cur = (k - es.keyswitchBase) == currentArt;
            const auto cell = reduced (col, 0.5f, 0.0f);
            g.setColour (cur ? accent : control);
            g.fillRect (cell);
            g.setColour (ink);
            g.fillRect (trimmedTop (cell, cell.h - 1.0f));
            continue;
        }
        if (k < bs.lowKey || k > bs.highKey)
            continue;

        const uint16_t mask = haveModel ? engine.getKeyLayerMask (k) : 0;
        const int rr = engine.getKeyRoundRobin (k);
        for (int l = 0; l < L; ++l)
        {
            const auto cell = reduced (Rect { col.x, grid.y + (float) (L - 1 - l) * rowH, kw, rowH }, 0.5f);
            const bool on = (mask >> l) & 1u;
            g.setColour (on ? accent : (haveModel ? layerColour (l, L) : frameHover));
            g.fillRect (cell);

            const float sh = cell.h / (float) R;
            if (R > 1 && sh >= 3.0f)
            {
                g.setColour (roll);
                for (int r = 1; r < R; ++r)
                    g.fillRect ({ cell.x, cell.y + sh * (float) r - 0.5f, cell.w, 1.0f });
            }
            if (on)
            {
                // which take is sounding: an ink stripe, not colour alone
                g.setColour (ink);
                g.fillRect ({ cell.x, cell.y + sh * (float) kf::limit (0, R - 1, rr) + sh * 0.3f, cell.w, std::max (1.0f, sh * 0.4f) });
            }
        }
    }

    // layer names, left of the rows
    for (int l = 0; l < L; ++l)
    {
        g.setColour (text);
        g.drawText (Instrument::layerName (l, L), { 6.0f, grid.y + (float) (L - 1 - l) * rowH, (float) labelWidth - 10.0f, rowH },
                    kf::draw::centredRight, true);
    }

    // the keyboard's cursor
    if (hasKeyboardFocus())
    {
        focusRing (g, *this, area(), 4.0f);
        const bool ks = es.keyswitchesEnabled && cursor.key >= es.keyswitchBase && cursor.key < es.keyswitchBase + kNumArticulations;
        auto c = ks ? Rect { grid.x + (float) cursor.key * kw, grid.y, kw, grid.h }
                    : Rect { grid.x + (float) cursor.key * kw, grid.y + (float) (L - 1 - kf::limit (0, L - 1, cursor.layer)) * rowH, kw, rowH };
        g.setColour (focus);
        g.drawRect (expanded (c, 2.0f), 2.0f);
    }

    legend.draw (g, textDim, textDim);
}

void ZoneMapView::press (Hit h)
{
    if (h.key < 0)
        return;
    const auto es = processor.currentEngineSettings();
    if (es.keyswitchesEnabled && h.key >= es.keyswitchBase && h.key < es.keyswitchBase + kNumArticulations)
    {
        processor.requestArticulation (h.key - es.keyswitchBase);
        return;
    }
    const auto bs = processor.currentBuildSettings();
    if (h.key < bs.lowKey || h.key > bs.highKey)
        return;
    releaseAudition();
    auditioning = h.key;
    processor.keyboardState.noteOn (1, h.key, kf::limit (0.01f, 1.0f, ((float) h.layer + 0.5f) / (float) bs.numLayers));
}

void ZoneMapView::releaseAudition()
{
    stopTimer();
    if (auditioning >= 0)
        processor.keyboardState.noteOff (1, auditioning, 0.0f);
    auditioning = -1;
}

void ZoneMapView::mouseDown (const kf::ui::Mouse& e)
{
    const auto h = hitAt (unscaled (e.position));
    if (h.key >= 0)
        cursor = h;
    press (h);
}

void ZoneMapView::mouseUp (const kf::ui::Mouse&)
{
    releaseAudition();
}

void ZoneMapView::mouseMove (const kf::ui::Mouse& e)
{
    setTooltip (describeHit (hitAt (unscaled (e.position))));
}

bool ZoneMapView::keyPressed (const kf::ui::Key& k)
{
    using kf::ui::Key;
    const auto bs = processor.currentBuildSettings();
    if (k.code() == Key::left)       cursor.key = std::max (0, cursor.key - 1);
    else if (k.code() == Key::right) cursor.key = std::min (127, cursor.key + 1);
    else if (k.code() == Key::up)    cursor.layer = std::min (bs.numLayers - 1, cursor.layer + 1);
    else if (k.code() == Key::down)  cursor.layer = std::max (0, cursor.layer - 1);
    else if (k.code() == Key::space || k.code() == Key::enter)
    {
        cursor.layer = kf::limit (0, bs.numLayers - 1, cursor.layer);
        press (cursor);
        if (auditioning >= 0)
            startTimer (700);
    }
    else
        return false;
    setTooltip (describeHit (cursor));
    repaint();
    return true;
}

// ============================================================================ keyboard
//
// A piano's keys from A0 to C8: white ones keyWidth wide, black ones 0.7 of that and 0.7 of
// the way down. Played with the pointer (as hard as how far down the key it's pressed),
// or, while it has the keyboard focus, with the typing keys A W S E D F T G Y H U J K O L P ;
// from C5 up, at full strength.

namespace
{
const int whiteKeys[] = { 0, 2, 4, 5, 7, 9, 11 }, blackKeys[] = { 1, 3, 6, 8, 10 };

// Where a key starts in its octave, in white keys' widths: a white key at its count
// among the white keys; a black key short of the next white key's left edge by a share of
// its own width (`black` of a white key's), so they sit as a piano's do, not centred.
float keyStart (int inOctave, float black)
{
    struct Place { int white; float share; };
    static constexpr Place places[12] = { { 0, 0.0f }, { 1, 0.6f }, { 1, 0.0f }, { 2, 0.4f }, { 2, 0.0f }, { 3, 0.0f },
                                          { 4, 0.7f }, { 4, 0.0f }, { 5, 0.5f }, { 5, 0.0f }, { 6, 0.3f }, { 6, 0.0f } };
    const auto& place = places[inOctave];
    return place.share > 0.0f ? place.white - black * place.share : (float) place.white;
}
} // namespace

KeyboardView::KeyboardView (IviDevice& p, KeyboardState& s, const float& sc) : Part (sc), processor (p), state (s)
{
    setWantsKeyboardFocus (true);
    setMouseClickGrabsKeyboardFocus (false);
    describe (kf::ui::Role::group, "Keyboard");
    for (const char c : std::string_view ("awsedftgyhujkolp;"))
        typingKeys.push_back (kf::ui::Key (c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c));
}

// A typing key is taken as the keyboard's; whether it's held is what plays.
bool KeyboardView::keyPressed (const kf::ui::Key& k)
{
    return std::find (typingKeys.begin(), typingKeys.end(), k) != typingKeys.end();
}

// Each typing key, from the top: a note on as it's held, off as it's let go.
bool KeyboardView::keyStateChanged (bool)
{
    bool used = false;
    for (int i = (int) typingKeys.size(); --i >= 0;)
    {
        const auto note = 12 * typingOctave + i;
        const bool held = kf::ui::isHeldNow (typingKeys[(size_t) i]);
        if (held == keysHeld[(size_t) note]) continue;
        keysHeld.set ((size_t) note, held);
        if (held) state.noteOn (1, note, velocity);
        else state.noteOff (1, note, 0.0f);
        used = true;
    }
    return used;
}

// A key's left and right edges, from the left of the octave below the lowest note.
KeyboardView::Range KeyboardView::span (int note, float width) const
{
    const int octave = note / 12, n = note % 12;
    const float start = (float) octave * 7.0f * width + keyStart (n, blackWidth) * width;
    return { start, start + (isBlack (n) ? blackWidth * width : width) };
}

// The same, from the keyboard's left edge (the lowest key's).
KeyboardView::Range KeyboardView::spanShown (int note) const
{
    const auto r = span (note, keyWidth);
    const float first = span (rangeStart, keyWidth).start;
    return { r.start - first, r.end - first };
}

Rect KeyboardView::rectangleForKey (int note) const
{
    const auto edges = spanShown (note);
    return { edges.start, 0.0f, edges.end - edges.start, isBlack (note) ? height() * blackLength : height() };
}

// The key at a point and how hard (how far down it, 0 to 1); the black keys, lying over
// the white, looked for first.
KeyboardView::NoteAndVelocity KeyboardView::noteAt (Point p) const
{
    if (! contains (area(), p))
        return {};
    const auto find = [&] (const auto& keys, float length) -> NoteAndVelocity
    {
        for (int octave = 12 * (rangeStart / 12); octave <= rangeEnd; octave += 12)
            for (int k : keys)
                if (const int note = octave + k; rangeStart <= note && note <= rangeEnd && spanShown (note).contains (p.x))
                    return { note, std::max (0.0f, p.y / length) };
        return {};
    };
    const float blackDown = height() * blackLength;
    if (p.y < blackDown)
        if (const auto black = find (blackKeys, blackDown); black.note >= 0)
            return black;
    return find (whiteKeys, (float) (int) height());
}

// The key under the pointer lit; while pressed, the note it's on played (one at a time),
// the one before let go.
void KeyboardView::followPointer (Point viewPoint, bool down)
{
    const auto at = noteAt (unscaled (viewPoint));
    if (at.note != noteOver)
    {
        noteOver = at.note;
        repaint();
    }
    const int was = noteHeld;
    if (down && at.note == was) return;
    if (was >= 0)
    {
        noteHeld = -1;
        state.noteOff (1, was, at.velocity);
    }
    if (down && at.note >= 0)
    {
        state.noteOn (1, at.note, at.velocity);
        noteHeld = at.note;
    }
}

void KeyboardView::pressAt (Point viewPoint)
{
    if (noteAt (unscaled (viewPoint)).note >= 0)
        followPointer (viewPoint, true);
}

void KeyboardView::mouseDown (const kf::ui::Mouse& m) { pressAt (m.position); }
void KeyboardView::mouseDrag (const kf::ui::Mouse& m) { pressAt (m.position); }
void KeyboardView::mouseUp (const kf::ui::Mouse& m) { followPointer (m.position, false); }

// Every note it's playing let go (the focus gone): the typing keys' from the top, then the pointer's.
void KeyboardView::letGoAll()
{
    for (int note = 128; --note >= 0;)
        if (keysHeld[(size_t) note])
            state.noteOff (1, note, 0.0f);
    keysHeld.reset();
    if (noteHeld >= 0)
        state.noteOff (1, noteHeld, 0.0f);
    noteHeld = noteOver = -1;
}

bool KeyboardView::isKeyswitch (int note) const
{
    const auto es = processor.currentEngineSettings();
    return es.keyswitchesEnabled && note >= es.keyswitchBase && note < es.keyswitchBase + kNumArticulations;
}

bool KeyboardView::isCurrentKeyswitch (int note) const
{
    return isKeyswitch (note) && note - processor.currentEngineSettings().keyswitchBase == processor.getEngine().getArticulation();
}

bool KeyboardView::isMapped (int note) const
{
    const auto bs = processor.currentBuildSettings();
    return note >= bs.lowKey && note <= bs.highKey;
}

// The ground the white keys' grey with an ink line along the bottom, then each octave's
// white keys and its black ones over them, then the focus ring.
void KeyboardView::paintScaled (kf::draw::Canvas& g)
{
    g.setColour (control);
    g.fillRect (area());
    g.setColour (ink);
    g.fillRect ({ 0.0f, (float) (int) height() - 1.0f, rectangleForKey (rangeEnd).right(), 1.0f });

    const auto draw = [&] (int octave, const auto& keys, auto drawKey)
    {
        for (int k : keys)
            if (const int key = octave + k; rangeStart <= key && key <= rangeEnd)
                (this->*drawKey) (g, key, rectangleForKey (key), state.isNoteOnForChannels (0xffff, key), noteOver == key);
    };
    for (int octave = 0; octave < 128; octave += 12)
    {
        draw (octave, whiteKeys, &KeyboardView::drawWhiteNote);
        draw (octave, blackKeys, &KeyboardView::drawBlackNote);
    }
    focusRing (g, *this, area(), 2.0f);
}

// A white key: grey where a note's mapped or a keyswitch (darker where neither), lit
// under the pointer, the accent when played or the keyswitch chosen; an ink line at its
// right; a notch at the top of a keyswitch, so it isn't told by colour alone; each C named.
void KeyboardView::drawWhiteNote (kf::draw::Canvas& g, int note, Rect a, bool isDown, bool isOver)
{
    const bool ks = isKeyswitch (note);
    Colour fill = isMapped (note) || ks ? control : thumb;
    if (isOver) fill = controlHover;
    if (isDown || isCurrentKeyswitch (note)) fill = accent;
    g.setColour (fill);
    g.fillRect (a);
    g.setColour (ink);
    g.fillRect ({ a.right() - 1.0f, a.y, 1.0f, a.h });
    if (ks)
    {
        const float cx = centreX (a), top = a.y;
        triangle (g, cx - 5.0f, top, cx + 5.0f, top, cx, top + 7.0f);
    }
    if (note % 12 == 0 && a.w >= textWidth ("C10"))
    {
        g.setFont (font());
        auto below = trimmedBottom (a, 4.0f);
        g.drawText (noteName (note), removeFromBottom (below, 18.0f), kf::draw::centred, true);
    }
}

// A black key: ink where mapped or a keyswitch (grey where neither), the pop-up's colour
// under the pointer, the accent when played; outlined; a keyswitch notched.
void KeyboardView::drawBlackNote (kf::draw::Canvas& g, int note, Rect a, bool isDown, bool isOver)
{
    Colour fill = isMapped (note) || isKeyswitch (note) ? ink : rule;
    if (isOver) fill = popup;
    if (isDown || isCurrentKeyswitch (note)) fill = accent;
    g.setColour (fill);
    g.fillRect (a);
    g.setColour (ink);
    g.drawRect (a, 1.0f);
    if (isKeyswitch (note))
    {
        const float cx = centreX (a), top = a.y + 2.0f;
        g.setColour (isCurrentKeyswitch (note) ? ink : control);
        triangle (g, cx - 4.0f, top, cx + 4.0f, top, cx, top + 6.0f);
    }
}
} // namespace ui

// ============================================================================ content: a control tied to a setting

// A control tied to a setting: it shows the setting (on the message thread, at once when
// the setting changes there, else as soon as it can), and moving it sets the setting only
// if that's another value: a drag as one gesture, a click or a choice a gesture of its own.
// While it's being shown the setting (`showing`), what the control says it did isn't sent back.
struct IviContent::Tie : private kf::audio::Parameter::Listener, private kf::AsyncUpdater
{
    kf::audio::RangedParameter& param;
    std::function<void (float)> show;   // the setting's value, in its own units
    std::atomic<float> heard { 0.0f };   // its value last told, 0 to 1
    bool showing = false;

    explicit Tie (kf::audio::RangedParameter& p) : param (p) { param.addListener (this); }
    ~Tie() override { param.removeListener (this); cancelPendingUpdate(); }

    void showNow() { if (show) show (param.convertFrom0to1 (param.getValue())); }
    void beginGesture() { param.beginChangeGesture(); }
    void endGesture() { param.endChangeGesture(); }
    void setInGesture (float v) { ifChanged (v, [this] (float f) { param.setValueNotifyingHost (f); }); }
    void setAsOneGesture (float v)
    {
        ifChanged (v, [this] (float f) { beginGesture(); param.setValueNotifyingHost (f); endGesture(); });
    }

private:
    // `set` called with the value, 0 to 1, unless the setting has it already: the same, or
    // within the smallest normal float, or a float's step times the larger of the two.
    template <typename Set>
    void ifChanged (float inUnits, Set&& set)
    {
        const auto wanted = param.convertTo0to1 (inUnits);
        const auto now = param.getValue();
        const auto apart = std::abs (now - wanted);
        const bool same = now == wanted || apart <= std::numeric_limits<float>::min()
                          || apart <= std::numeric_limits<float>::epsilon() * std::max (std::abs (now), std::abs (wanted));
        if (! same) set (wanted);
    }
    void parameterValueChanged (int, float v) override
    {
        heard = v;
        if (kf::messages::isThisTheMessageThread())
        {
            cancelPendingUpdate();
            handleAsyncUpdate();
        }
        else
            triggerAsyncUpdate();
    }
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override { if (show) show (param.convertFrom0to1 (heard)); }
};

void IviContent::place (kf::ui::View& v, float x, float y, float w, float h)
{
    v.setBounds (x * scale, y * scale, w * scale, h * scale);
}

// ============================================================================ Group

void IviContent::Group::paintScaled (kf::draw::Canvas& g)
{
    auto r = reduced (area(), 0.5f);
    g.setColour (rule);
    g.drawRoundedRect (r, 6.0f, 1.0f);
    g.setColour (label);
    g.setFont (font());
    g.drawText (title, { 12.0f, 12.0f, (float) (int) width() - 24.0f, 18.0f }, kf::draw::centredLeft, true);
    // the names over the controls (centred at the bottom, two lines at most, not squeezed)
    for (auto& cell : cells)
        if (cell.name.isNotEmpty())
        {
            const auto t = reduced (cell.labelBox, 5.0f, 1.0f);
            g.drawFittedText (cell.name, t, kf::draw::centredBottom, std::max (1, (int) (t.h / textPt)), 1.0f);
        }
}

void IviContent::Group::add (kf::ui::View& c, const kf::String& name, int w)
{
    View::add (c);
    cells.push_back ({ &c, name, w, {} });
}

int IviContent::Group::naturalWidth() const
{
    int w = 24;
    for (auto& c : cells)
        w += c.width;
    return w + gap * std::max (0, (int) cells.size() - 1);
}

int IviContent::Group::heightFor (int w) const
{
    int rows = 1, x = 12;
    for (auto& cell : cells)
    {
        if (x > 12 && x + cell.width > w - 12)
        {
            ++rows;
            x = 12;
        }
        x += cell.width + gap;
    }
    return 12 + 18 + 8 + rows * rowHeight + (rows - 1) * gap + 10;
}

void IviContent::Group::layoutCells()
{
    const int w = (int) std::lround (width());
    int x = 12, top = 12 + 18 + 8;
    for (auto& cell : cells)
    {
        if (x > 12 && x + cell.width > w - 12)
        {
            x = 12;
            top += rowHeight + gap;
        }
        cell.labelBox = { (float) x, (float) top, (float) cell.width, (float) labelHeight };
        const int y = top + labelHeight + 4;
        const bool isKnob = dynamic_cast<kf::ui::Slider*> (cell.comp) != nullptr;
        const float s = scale;
        cell.comp->setBounds ((float) x * s, (float) (isKnob ? y : y + 10) * s, (float) cell.width * s, (float) (isKnob ? knobHeight : controlHeight) * s);
        x += cell.width + gap;
    }
    repaint();
}

// ============================================================================ content

kf::ui::Slider& IviContent::knob (Group& g, const char* id, const kf::String& name, const kf::String& tip)
{
    auto s = std::make_unique<kf::ui::Slider> (kf::ui::Slider::Style::rotaryHorizontalVerticalDrag, kf::ui::Slider::TextBox::below);
    auto& slider = *s;
    owned.push_back (std::move (s));
    const int w = labelFit (name);
    slider.setTextBoxStyle (kf::ui::Slider::TextBox::below, false, w, 22);
    slider.setWantsKeyboardFocus (true);   // the arrow keys then move the value
    slider.setTooltip (tip);
    slider.describe (kf::ui::Role::slider, name);
    g.add (slider, name, w);

    auto& param = *processor.parameter (id);
    auto tie = std::make_unique<Tie> (param);
    auto* t = tie.get();
    slider.valueFromTextFunction = [&param] (const kf::String& text) { return (double) param.convertFrom0to1 (param.getValueForText (text)); };
    slider.textFromValueFunction = [&param] (double v) { return param.getText (param.convertTo0to1 ((float) v), 0); };
    slider.setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
    const kf::audio::Range<float> knobRange = param.getNormalisableRange();
    kf::ui::ValueRange r;
    r.start = knobRange.start;
    r.end = knobRange.end;
    r.interval = knobRange.interval;
    r.skew = knobRange.skew;
    r.symmetricSkew = knobRange.symmetricSkew;
    r.from0to1 = [range = knobRange] (double start, double end, double v) mutable { range.start = (float) start; range.end = (float) end; return (double) range.convertFrom0to1 ((float) v); };
    r.to0to1 = [range = knobRange] (double start, double end, double v) mutable { range.start = (float) start; range.end = (float) end; return (double) range.convertTo0to1 ((float) v); };
    r.snap = [range = knobRange] (double start, double end, double v) mutable { range.start = (float) start; range.end = (float) end; return (double) range.snapToLegalValue ((float) v); };
    slider.setNormalisableRange (std::move (r));
    t->show = [t, &slider] (float f)
    {
        t->showing = true;
        slider.setValue (f, kf::ui::Slider::Notify::sync);
        t->showing = false;
    };
    t->showNow();
    slider.valueHeard = [t, &slider] { if (! t->showing) t->setInGesture ((float) slider.getValue()); };
    slider.dragStartHeard = [t] { t->beginGesture(); };
    slider.dragEndHeard = [t] { t->endGesture(); };
    knobs.push_back ({ &slider, w });
    ties.push_back (std::move (tie));
    return slider;
}

kf::ui::ComboBox& IviContent::combo (Group& g, const char* id, const kf::String& name, const kf::String& tip, const std::vector<kf::String>& itemsIn)
{
    auto c = std::make_unique<kf::ui::ComboBox>();
    auto& box = *c;
    owned.push_back (std::move (c));
    auto& param = *processor.parameter (id);
    auto items = itemsIn;
    if (items.empty())
        if (auto* choice = dynamic_cast<kf::audio::ParameterChoice*> (&param))
            items = choice->getAllValueStrings();
    box.addItemList (items, 1);
    float widest = 0.0f;
    for (auto& i : items)
        widest = std::max (widest, textWidth (i));
    const int w = std::max (labelFit (name), (int) std::ceil (widest) + 46);
    box.setTooltip (tip);
    box.setTitle (name);
    g.add (box, name, w);

    auto tie = std::make_unique<Tie> (param);
    auto* t = tie.get();
    t->show = [t, &box, &param] (float newValue)
    {
        const auto normValue = param.convertTo0to1 (newValue);
        const auto index = (int) std::lround (normValue * (float) (box.getNumItems() - 1));
        if (index == box.getSelectedItemIndex())
            return;
        t->showing = true;
        box.setSelectedItemIndex (index, kf::ui::ComboBox::Notify::sync);
        t->showing = false;
    };
    t->showNow();
    box.onChange = [t, &box, &param]
    {
        if (t->showing)
            return;
        const auto numItems = box.getNumItems();
        const auto selected = (float) box.getSelectedItemIndex();
        const auto newValue = numItems > 1 ? selected / (float) (numItems - 1) : 0.0f;
        t->setAsOneGesture (param.convertFrom0to1 (newValue));
    };
    ties.push_back (std::move (tie));
    return box;
}

kf::ui::TickBox& IviContent::toggle (Group& g, const char* id, const kf::String& name, const kf::String& tip)
{
    auto b = std::make_unique<kf::ui::TickBox> ("On");
    auto& box = *b;
    owned.push_back (std::move (b));
    box.setTooltip (tip);
    box.setTitle (name);
    g.add (box, name, std::max (labelFit (name), (int) std::ceil (textWidth ("On")) + 44));

    auto tie = std::make_unique<Tie> (*processor.parameter (id));
    auto* t = tie.get();
    t->show = [t, &box] (float v)
    {
        t->showing = true;
        box.setToggleState (v >= 0.5f, true);
        t->showing = false;
    };
    t->showNow();
    box.onClick = [t, &box]
    {
        if (t->showing)
            return;
        t->setAsOneGesture (box.getToggleState() ? 1.0f : 0.0f);
    };
    ties.push_back (std::move (tie));
    return box;
}

IviContent::IviContent (IviDevice& p, const float& s)
    : loadButton ("Load Sample…"), demoButton ("Load Demo Sound"), exportButton ("Export SFZ…"),
      undoButton ("Undo"), dismissButton ("Dismiss"), newTakesButton ("New Takes"),
      waveform (p, s), spectrum (p, s), zoneMap (p, s), keyboard (p, p.keyboardState, s),
      mapping ("Mapping", s), timbre ("Timbre", s), dynamics ("Dynamics", s), shape ("Shape", s), output ("Output", s),
      processor (p), scale (s)
{
    for (auto* b : { &loadButton, &demoButton, &exportButton, &undoButton, &dismissButton })
        add (*b);
    undoButton.setVisible (false);
    dismissButton.setVisible (false);
    loadButton.setTooltip ("Choose one audio file of a single note: WAV, AIFF, FLAC, Ogg or MP3. You can also drop a file on the window.");
    demoButton.setTooltip ("Build an instrument from a built-in string-like tone, to try things out.");
    exportButton.setTooltip ("Write every key, layer and round robin to WAV files, with an SFZ file that maps them for any SFZ player.");
    undoButton.setTooltip ("Bring back what the last change replaced.");
    dismissButton.setTooltip ("Clear this message.");
    loadButton.onClick = [this] { if (onLoad) onLoad(); };
    demoButton.onClick = [this] { processor.loadDemo(); };
    exportButton.onClick = [this] { if (onExport) onExport(); };
    undoButton.onClick = [this] { processor.undo(); };
    dismissButton.onClick = [this] { processor.dismissMessage(); };

    for (auto size : IviPanel::textSizes())
        textSize.addItem (kf::String (size) + "%", size);
    textSize.setTooltip ("Make the whole window larger. Cmd+= and Cmd+– change it, and Cmd+0 goes back to 100% (Ctrl on Windows).");
    textSize.setTitle ("Text size");
    textSize.onChange = [this] { if (onTextSize) onTextSize(); };
    add (textSize);

    add (waveform);
    add (spectrum);
    add (zoneMap);
    add (keyboard);

    for (int a = 0; a < kNumArticulations; ++a)
    {
        auto b = std::make_unique<kf::ui::Button> (articulationName ((Articulation) a));
        b->onClick = [this, a] { processor.requestArticulation (a); };
        add (*b);
        articulationButtons.push_back (std::move (b));
    }

    // ---- mapping
    {
        std::vector<kf::String> notes { "Auto" };
        for (int n = 0; n < 128; ++n)
            notes.push_back (params::noteName (n));
        combo (mapping, params::rootNote, "Root note",
               "The note your sample plays. Auto finds it; set it if Auto picks the wrong octave.", notes);
    }
    knob (mapping, params::lowKey, "Lowest key", "The lowest key the instrument plays.");
    knob (mapping, params::highKey, "Highest key", "The highest key the instrument plays.");
    knob (mapping, params::layers, "Dynamic layers", "How many dynamic layers each key has, from pp to ff. Louder layers are brighter and speak faster.");
    knob (mapping, params::roundRobins, "Round robins", "How many takes each key and layer has. Repeated notes cycle through them.");
    knob (mapping, params::variation, "Variation", "How different the takes are: tuning, tone, attack, timing and noise.");
    knob (mapping, params::seed, "Seed", "The number the variations are made from. The same number always gives the same takes.");
    newTakesButton.setTooltip ("Make a fresh set of round robins and layer variations. Undo brings the old ones back.");
    newTakesButton.onClick = [this] { processor.makeNewTakes(); };
    mapping.add (newTakesButton, "", buttonWidth (newTakesButton.getButtonText()));
    add (mapping);

    // ---- timbre
    knob (timbre, params::formant, "Formant", "At 0% the tone moves with the pitch, like a sped-up tape. At 100% the instrument’s body stays put, as a real one does.");
    knob (timbre, params::brightness, "Brightness", "How much brighter the loud layers are than the soft ones.");
    knob (timbre, params::sourceDynamic, "Source dynamic", "The dynamic your sample was played at. The layers are made around it.");
    knob (timbre, params::noise, "Noise", "The level of the bow, breath or hammer noise in the sound.");
    knob (timbre, params::partials, "Partials", "How many partials each note has. Fewer use less CPU; more sound fuller in low notes.");
    add (timbre);

    // ---- dynamics
    knob (dynamics, params::dynRange, "Dynamic range", "How much louder the loudest layer is than the softest.");
    toggle (dynamics, params::velocityBlend, "Layer blend", "When on, the sound moves smoothly between neighbouring layers instead of switching.");
    combo (dynamics, params::dynSource, "Dynamics from", "Velocity, or the mod wheel (CC1) for long articulations, as orchestral libraries do.");
    combo (dynamics, params::rrMode, "Round robin order", "Cycle through the takes in turn, or pick them at random without repeating one.");
    add (dynamics);

    // ---- shape
    knob (shape, params::attack, "Attack", "An extra fade-in at the start of each note.");
    knob (shape, params::release, "Release", "How long a note takes to die away after you let go.");
    knob (shape, params::glide, "Legato glide", "How long Legato takes to slide from one note to the next.");
    knob (shape, params::tremoloRate, "Tremolo rate", "How fast Tremolo is, in strokes a second.");
    knob (shape, params::pitchDrift, "Pitch drift", "How much of the sample’s own pitch movement, such as vibrato, is kept.");
    combo (shape, params::sustainMode, "Sustain", "Auto loops sustained sounds and lets plucked or struck ones die away. Loop and Natural choose for you.");
    add (shape);

    // ---- output
    knob (output, params::gain, "Gain", "The output level.");
    knob (output, params::width, "Stereo width", "Spreads the keyboard across the stereo field: low notes left, high notes right.");
    knob (output, params::polyphony, "Polyphony", "How many notes can sound at once.");
    knob (output, params::bendRange, "Bend range", "How far the pitch wheel bends, in semitones.");
    toggle (output, params::keyswitches, "Keyswitches", "When on, the nine keys from Lowest keyswitch choose the articulation.");
    {
        std::vector<kf::String> notes;
        for (int n = 0; n <= 127 - 9; ++n)
            notes.push_back (params::noteName (n));
        combo (output, params::ksBase, "Lowest keyswitch", "The key that chooses Sustain. The other eight articulations follow it up the keyboard.", notes);
    }
    add (output);

    clicksKeepFocus (*this);
    updateArticulationButtons();
    refreshFromProcessor();
}

IviContent::~IviContent()
{
    ties.clear();
}

kf::ui::View* IviContent::controlNamed (const kf::String& name) const
{
    for (auto* g : { &mapping, &timbre, &dynamics, &shape, &output })
        for (auto& cell : g->cells)
            if (cell.name == name)
                return cell.comp;
    return nullptr;
}

void IviContent::paint (kf::draw::Canvas& c)
{
    Scaled g (c, scale);
    g.setColour (ground);
    g.fillAll();
    // "Text size", beside its menu (centred right, inside its border)
    g.setFont (font());
    g.setColour (label);
    g.drawFittedText ("Text size", reduced (textSizeLabelBox, 5.0f, 1.0f), kf::draw::centredRight, 1, 0.0f);
    if (shownMessage.text.isNotEmpty() && ! messageArea.empty())
    {
        auto r = messageArea;
        if (shownMessage.warning)
        {
            // the red marks; the words are in the lighter red, which can be read
            g.setColour (warn);
            g.fillRoundedRect (removeFromLeft (r, 4.0f), 2.0f);
            removeFromLeft (r, 8.0f);
        }
        // wrapped by word and centred up and down
        const auto rows = wrapped (shownMessage.text, r.w);
        const float lh = lineHeight();
        float y = r.y + (r.h - lh * (float) rows.size()) * 0.5f;
        g.setColour (shownMessage.warning ? warnText : textDim);
        for (const auto& row : rows)
        {
            g.drawText (row, { r.x, y, r.w, lh }, kf::draw::centredLeft, false);
            y += lh;
        }
    }
}

int IviContent::layout (int W)
{
    const int m = gap, inner = W - 2 * m;
    int y = m;
    const auto put = [this] (kf::ui::View& v, float x, float yy, float w, float h) { place (v, x, yy, w, h); };

    // toolbar: the actions, then Text size at the right
    {
        Flow f (m, inner, y, put);
        for (auto* b : { &loadButton, &demoButton, &exportButton })
            f.add (*b, buttonWidth (b->getButtonText()), controlHeight);
        const int lw = (int) std::ceil (textWidth ("Text size")) + 6, cw = (int) std::ceil (textWidth ("200%")) + 46;
        if (f.x + lw + cw > m + inner)
            f.newRow();
        const int right = m + inner;
        place (textSize, (float) (right - cw), (float) f.y, (float) cw, (float) controlHeight);
        textSizeLabelBox = { (float) (right - cw - lw - 6), (float) f.y, (float) lw, (float) controlHeight };
        f.rowH = std::max (f.rowH, controlHeight);
        y = f.bottom() + m;
    }

    // the message, at the top until dismissed
    undoButton.setVisible (shownMessage.text.isNotEmpty() && shownMessage.canUndo);
    dismissButton.setVisible (shownMessage.text.isNotEmpty());
    messageArea = {};
    if (shownMessage.text.isNotEmpty())
    {
        int right = m + inner;
        const int dw = buttonWidth (dismissButton.getButtonText()), uw = buttonWidth (undoButton.getButtonText());
        place (dismissButton, (float) (right - dw), (float) y, (float) dw, (float) controlHeight);
        right -= dw + gap;
        if (shownMessage.canUndo)
        {
            place (undoButton, (float) (right - uw), (float) y, (float) uw, (float) controlHeight);
            right -= uw + gap;
        }
        const int tw = std::max (100, right - m - (shownMessage.warning ? 12 : 0));
        const auto rows = wrapped (shownMessage.text, (float) tw);
        const int h = std::max (controlHeight, (int) std::ceil (lineHeight() * (float) rows.size()) + 4);
        messageArea = { (float) m, (float) y, (float) (right - m), (float) h };
        y += h + m;
    }

    // the sample and its model
    constexpr int viewH = 150;
    if (inner >= 900)
    {
        const int ww = (int) ((float) (inner - gap) * 0.58f);
        place (waveform, (float) m, (float) y, (float) ww, (float) viewH);
        place (spectrum, (float) (m + ww + gap), (float) y, (float) (inner - ww - gap), (float) viewH);
        y += viewH + m;
    }
    else
    {
        place (waveform, (float) m, (float) y, (float) inner, (float) viewH);
        y += viewH + m;
        place (spectrum, (float) m, (float) y, (float) inner, (float) viewH);
        y += viewH + m;
    }

    // the library
    {
        const int zh = zoneMap.heightFor (inner);
        place (zoneMap, (float) m, (float) y, (float) inner, (float) zh);
        y += zh + m;
    }

    // articulations: one row across the window when they fit, else wrapped
    {
        int bw = 0;
        for (auto& b : articulationButtons)
            bw = std::max (bw, buttonWidth (b->getButtonText()));
        const int n = (int) articulationButtons.size();
        if (n * bw + (n - 1) * gap <= inner)
            bw = (inner - (n - 1) * gap) / n;
        Flow f (m, inner, y, put);
        for (auto& b : articulationButtons)
            f.add (*b, bw, controlHeight);
        y = f.bottom() + m;
    }

    // the settings, wrapping at the edge
    {
        // the knobs' value boxes at the window's zoom (the original's whole content was zoomed)
        for (auto& k : knobs)
        {
            k.slider->setTextBoxStyle (kf::ui::Slider::TextBox::below, false, (int) std::lround ((float) k.width * scale), (int) std::lround (22.0f * scale));
            k.slider->setMouseDragSensitivity ((int) std::lround (250.0f * scale));
        }
        Flow f (m, inner, y, put);
        for (auto* g : { &mapping, &timbre, &dynamics, &shape, &output })
        {
            const int gw = std::min (inner, g->naturalWidth());
            f.add (*g, gw, g->heightFor (gw));
            g->layoutCells();
        }
        y = f.bottom() + m;
    }

    place (keyboard, (float) m, (float) y, (float) inner, 80.0f);
    keyboard.setKeyWidth ((float) inner / 52.0f);
    y += 80 + m;
    repaint();
    return y;
}

void IviContent::refreshFromProcessor()
{
    const auto msg = processor.getMessage();
    const bool relayout = msg.text != shownMessage.text || msg.canUndo != shownMessage.canUndo || msg.warning != shownMessage.warning;
    shownMessage = msg;
    if (relayout && getWidth() > 0)
        layout ((int) std::lround (bounds().w / scale));
    waveform.refresh();
    spectrum.repaint();
    zoneMap.repaint();
    exportButton.setEnabled (processor.getModel() != nullptr || processor.isExporting());
    repaint();
}

void IviContent::updateArticulationButtons()
{
    const int a = processor.getEngine().getArticulation();
    const auto es = processor.currentEngineSettings();
    const int ks = es.keyswitchesEnabled ? es.keyswitchBase : -1;
    if (a == shownArticulation && ks == shownKeyswitchBase)
        return;
    shownArticulation = a;
    shownKeyswitchBase = ks;
    for (int i = 0; i < (int) articulationButtons.size(); ++i)
    {
        auto& b = *articulationButtons[(size_t) i];
        b.setToggleState (i == a, false);
        kf::String tip = articulationHint ((Articulation) i);
        if (es.keyswitchesEnabled)
            tip = tip + " Keyswitch " + params::noteName (es.keyswitchBase + i) + ".";
        b.setTooltip (tip);
    }
}

void IviContent::tick()
{
    updateArticulationButtons();
    waveform.tick();
    zoneMap.repaint();
    keyboard.repaint();

    if (processor.isExporting())
    {
        shownMessage = { "Exporting… " + kf::String ((int) std::lround (processor.getExportProgress() * 100.0f))
                             + "%. Stop Export ends it; the samples written so far are kept.", false, false };
        repaint();
    }
    if (processor.isExporting() != wasExporting)
    {
        wasExporting = processor.isExporting();
        exportButton.setButtonText (wasExporting ? "Stop Export" : "Export SFZ…");
        layout ((int) std::lround (bounds().w / scale));
        if (! wasExporting)
            refreshFromProcessor();
    }
}

// ============================================================================ the window

const std::vector<int>& IviPanel::textSizes()
{
    static const std::vector<int> sizes { 100, 125, 150, 200 };
    return sizes;
}

namespace
{
kf::File textSizeFile()
{
    return kf::File (kf::folders::support().getChildFile ("Instant Virtual Instrument.settings"));
}
} // namespace

// Kept in Kalibre's own folder (the original kept its own file, beside its app's).
std::function<int()> IviPanel::recallTextSize = []
{
    const auto text = textSizeFile().loadFileAsString();
    const auto at = text.indexOf ("textSize=");
    return at < 0 ? 100 : text.substring (at + 9).getIntValue();
};
std::function<void (int)> IviPanel::rememberTextSize = [] (int percent)
{
    const auto file = textSizeFile();
    file.getParentDirectory().createDirectory();
    file.replaceWithText ("textSize=" + kf::String (percent) + "\n");
};

struct IviPanel::Panels
{
    uikf::FilePanels chooser;
};

IviPanel::IviPanel (IviDevice& p)
    : processor (p), content (p, scale), panels (std::make_unique<Panels>())
{
    setLook (&look);
    setWantsKeyboardFocus (true);
    describe (kf::ui::Role::group, "Instant Virtual Instrument");

    textSizePercent = recallTextSize ? recallTextSize() : 100;
    if (std::find (textSizes().begin(), textSizes().end(), textSizePercent) == textSizes().end())
        textSizePercent = 100;
    scale = look.scale = (float) textSizePercent / 100.0f;

    viewport.setScrollBarsShown (true, false, true, false);
    viewport.setViewedComponent (&holder);
    holder.add (content);
    add (viewport);

    chooseSample = [this] { defaultChooseSample(); };
    showExportMenu = [this] { defaultShowExportMenu(); };
    content.onLoad = [this] { if (chooseSample) chooseSample(); };
    content.onExport = [this]
    {
        if (processor.isExporting()) processor.cancelExport();
        else if (showExportMenu)     showExportMenu();
    };
    content.onTextSize = [this] { setTextSize (content.textSize.getSelectedId()); };
    content.textSize.setSelectedId (textSizePercent, kf::ui::ComboBox::Notify::none);

    processor.addChangeListener (this);
    startTimerHz (30);
}

IviPanel::~IviPanel()
{
    stopTimer();
    processor.removeChangeListener (this);
}

kf::draw::Point IviPanel::preferredSize()
{
    const float s = (float) textSizePercent / 100.0f;
    const auto was = content.bounds();
    const int h = content.layout (IviContent::preferredWidth);
    if (was.w > 0) content.layout ((int) std::lround (was.w / scale));
    const int w = (int) std::lround ((float) IviContent::preferredWidth * s), hh = (int) std::lround ((float) h * s);
    return { (float) std::max (IviContent::minimumWidth, w), (float) std::max (400, hh) };
}

int IviPanel::minimumWidth() const
{
    return (int) std::lround ((float) IviContent::minimumWidth * (float) textSizePercent / 100.0f);
}

void IviPanel::setTextSize (int percent)
{
    if (std::find (textSizes().begin(), textSizes().end(), percent) == textSizes().end() || percent == textSizePercent)
        return;
    textSizePercent = percent;
    scale = look.scale = (float) percent / 100.0f;
    if (rememberTextSize) rememberTextSize (percent);
    content.textSize.setSelectedId (percent, kf::ui::ComboBox::Notify::none);
    setLook (&look);   // every control drawn again at the new size
    if (onPreferredSizeChanged)
    {
        const auto pref = preferredSize();
        onPreferredSizeChanged ((int) pref.x, (int) pref.y);
    }
    layoutContent();
}

void IviPanel::paint (kf::draw::Canvas& g)
{
    g.setColour (ground);
    g.fillAll();
}

void IviPanel::resized()
{
    viewport.setBounds (localBounds());
    layoutContent();
}

void IviPanel::layoutContent()
{
    const float s = scale;
    auto fit = [&] (int available)
    {
        const int w = std::max (IviContent::minimumWidth, (int) ((float) available / s));
        return std::make_pair (w, content.layout (w));
    };
    auto [w, h] = fit (viewport.getWidth());
    if ((float) h * s > (float) viewport.getHeight())
        std::tie (w, h) = fit (viewport.getWidth() - viewport.getScrollBarThickness());
    content.setBounds (0, 0, (float) w * s, (float) h * s);
    holder.setSize ((int) std::lround ((float) w * s), (int) std::lround ((float) h * s));
}

bool IviPanel::keyPressed (const kf::ui::Key& k)
{
    const auto& sizes = textSizes();
    const int i = (int) (std::find (sizes.begin(), sizes.end(), textSizePercent) - sizes.begin());
    if (k.modifiers().isCommandDown())
    {
        const auto c = k.character();
        if (c == '=' || c == '+' || k.code() == '=') { setTextSize (sizes[(size_t) std::min ((int) sizes.size() - 1, i + 1)]); return true; }
        if (c == '-' || k.code() == '-')             { setTextSize (sizes[(size_t) std::max (0, i - 1)]); return true; }
        if (c == '0' || k.code() == '0')             { setTextSize (100); return true; }
    }
    if (k.code() == kf::ui::Key::escape)
    {
        // Esc lets go of the keyboard first, as on the Mac
        for (auto* child : children())
            if (holdsKeys (*child))
            {
                grabKeyboardFocus();
                return true;
            }
    }
    return false;
}

void IviPanel::changeListenerCallback (kf::ChangeBroadcaster*)
{
    const auto before = (int) std::lround (content.bounds().h);
    content.refreshFromProcessor();
    if ((int) std::lround ((float) content.layout ((int) std::lround (content.bounds().w / scale)) * scale) != before)
        layoutContent();
}

void IviPanel::timerCallback()
{
    content.tick();
}

void IviPanel::defaultChooseSample()
{
    panels->chooser.open ({ kf::ui::FilePanel::Kind::open, "Choose a Sample", {}, audioWildcard }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile())
            processor.loadSampleFile (f);
    });
}

void IviPanel::defaultShowExportMenu()
{
    kf::ui::Menu menu;
    menu.addItem (1, "Export This Articulation (" + articulationName ((Articulation) processor.getEngine().getArticulation()) + ")…");
    menu.addItem (2, "Export All Articulations…");
    uikf::show (menu, &content.exportButton, [this] (int choice)
    {
        if (choice == 0)
            return;
        const bool all = choice == 2;
        panels->chooser.open ({ kf::ui::FilePanel::Kind::folder, "Choose a Folder for the Library",
                                kf::File::getSpecialLocation (kf::File::userDocumentsDirectory), {} },
                              [this, all] (const kf::ui::FilePanel::Chosen& fc)
                              {
                                  const auto dir = fc.getResult();
                                  if (dir.isDirectory())
                                      processor.startExport (dir, all);
                              });
    });
}

bool IviPanel::interestedInFiles (const std::vector<kf::String>& files)
{
    for (auto& f : files)
        if (kf::File (f).hasFileExtension (audioWildcard))
            return true;
    return false;
}

void IviPanel::filesDropped (const std::vector<kf::String>& files, kf::draw::Point)
{
    for (auto& f : files)
        if (kf::File (f).hasFileExtension (audioWildcard))
        {
            processor.loadSampleFile (kf::File (f));
            return;
        }
    if (! files.empty())
        processor.loadSampleFile (kf::File (files[0]));   // says what it can't read, and what to choose instead
}

// ============================================================================ its window in Kalibre

namespace
{
class IviEditor : public DevicePanel
{
public:
    IviEditor (DeviceInstance& held, IviDevice& d) : DevicePanel (held), panel (d)
    {
        add (panel);
        setResizable (true, false);   // by the window's edges, as it was in Kalibre (no grip of its own)
        panel.onPreferredSizeChanged = [this] (int w, int h) { fit (w, h); };
        const auto pref = panel.preferredSize();
        fit ((int) pref.x, (int) pref.y);
    }
    void resized() override { panel.setBounds (localBounds()); }

private:
    // As the original's: within the main screen's room, never under its least.
    void fit (int w, int h)
    {
        if (auto d = kf::ui::mainScreen())
        {
            w = std::min (w, d->usable().w - 40);
            h = std::min (h, d->usable().h - 80);
        }
        setResizeLimits (panel.minimumWidth(), 400, 8000, 6000);
        setSize (std::max (IviContent::minimumWidth, w), std::max (400, h));
    }
    IviPanel panel;
};
} // namespace

DevicePanel* makeIviEditor (DeviceInstance& held, IviDevice& d)
{
    return new IviEditor (held, d);
}

} // namespace kal::ivi
