// kf::draw (stage 5, layer 2, decision 0196; its colours and fitting written again for
// Kalibre, 0201): docs/framework/draw.md.

#include "Draw.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace kf::draw
{
// Colours: each made or changed by the same sums, in the same order, as every Kalibre has
// made them, so a theme's colours come out the same to the bit (0199, layer 5; written
// again, 0201). Held to the kept answers in Tests/App/References.
namespace
{
// A fraction as a byte: 0 at or below 0, 255 at or above 1, else rounded.
uint8_t toByte (float n) { return n <= 0.0f ? 0 : (n >= 1.0f ? 255 : (uint8_t) kf::roundToInt (n * 255.0f)); }

// Which of red, green and blue each hue sector puts its three values in: the brightest
// (0), the one that rises or falls across the sector (1 or 2), the darkest (3).
// Sector 0 runs red to yellow, 1 yellow to green, and so on round to magenta to red.
struct Sector { int red, green, blue; };
constexpr Sector sectors[6] { { 0, 2, 3 }, { 1, 0, 3 }, { 3, 0, 2 }, { 3, 1, 0 }, { 2, 3, 0 }, { 0, 3, 1 } };

// The hue, 0 to 1 round the circle, from the brightest channel and the other two's
// distances below it; 0 for a grey.
float hueOf (Colour c)
{
    const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
    const int hi = kf::largest (r, g, b), lo = kf::smallest (r, g, b);
    if (hi <= 0 || hi == lo) return 0.0f;
    const auto perStep = 1.0f / (float) (hi - lo);
    const auto belowR = (float) (hi - r) * perStep, belowG = (float) (hi - g) * perStep, belowB = (float) (hi - b) * perStep;
    float hue = r == hi ? belowB - belowG : g == hi ? 2.0f + belowR - belowB : 4.0f + belowG - belowR;
    hue *= 1.0f / 6.0f;
    return hue < 0.0f ? hue + 1.0f : hue;
}

// Where in the circle a hue falls: its sector (0 to 5, or 6 and beyond for none) and how
// far across it.
struct Place { float sector, across; };
Place placeOf (float hue)
{
    const auto h = ((hue - std::floor (hue)) * 360.0f) / 60.0f;
    return { h, h - std::floor (h) };
}

int sectorOf (float h) { return h < 1.0f ? 0 : h < 2.0f ? 1 : h < 3.0f ? 2 : h < 4.0f ? 3 : h < 5.0f ? 4 : h < 6.0f ? 5 : 6; }

Colour fromValues (const uint8_t (&values)[4], int sector, uint8_t alpha)
{
    const auto& s = sectors[sector];
    return Colour::fromRGBA (values[s.red], values[s.green], values[s.blue], alpha);
}

// Hue, saturation and brightness (the brightest channel).
struct Hsb
{
    float hue = 0, saturation = 0, brightness = 0;
    explicit Hsb (Colour c)
    {
        const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
        const int hi = kf::largest (r, g, b), lo = kf::smallest (r, g, b);
        if (hi <= 0) return;
        saturation = (float) (hi - lo) / (float) hi;
        if (saturation > 0.0f) hue = hueOf (c);
        brightness = (float) hi / 255.0f;
    }

    // The brightest channel the brightness, the darkest brought down by the saturation, the
    // third between them by how far across its sector the hue is.
    static Colour toColour (float h, float s, float v, uint8_t alpha)
    {
        v = kf::limit (0.0f, 255.0f, v * 255.0f);
        const auto top = (uint8_t) kf::roundToInt (v);
        if (s <= 0) return Colour::fromRGBA (top, top, top, alpha);
        s = kf::smallest (1.0f, s);
        const auto [sector, f] = placeOf (h);
        const uint8_t values[4] { top,
                                  (uint8_t) kf::roundToInt (v * (1.0f - s * f)),              // falling
                                  (uint8_t) kf::roundToInt (v * (1.0f - (s * (1.0f - f)))),   // rising
                                  (uint8_t) kf::roundToInt (v * (1.0f - s)) };
        return fromValues (values, std::min (sectorOf (sector), 5), alpha);
    }
    Colour toColour (Colour original) const { return toColour (hue, saturation, brightness, original.getAlpha()); }
};

// Hue, saturation and lightness (halfway between the brightest and darkest channels).
struct Hsl
{
    float hue = 0, saturation = 0, lightness = 0;
    explicit Hsl (Colour c)
    {
        const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
        const int hi = kf::largest (r, g, b), lo = kf::smallest (r, g, b);
        if (hi < 0) return;
        lightness = ((float) (hi + lo) / 2.0f) / 255.0f;
        if (lightness <= 0.0f) return;
        hue = hueOf (c);
        if (1.0f <= lightness) return;
        const auto denominator = 1.0f - std::abs ((2.0f * lightness) - 1.0f);
        saturation = ((float) (hi - lo) / 255.0f) / denominator;
    }

    // The brightest channel and the darkest from the lightness and saturation, the third
    // between them by how far across its sector the hue is; black past the sixth sector.
    static Colour toColour (float h, float s, float l, uint8_t alpha)
    {
        const auto top = l < 0.5f ? l * (1.0f + s) : l + s - (l * s);
        if (kf::approximatelyEqual (top, 0.0f)) return Colour::fromRGBA (0, 0, 0, alpha);
        const auto bottom = (2.0f * l) - top;
        const auto spread = (top - bottom) / top;
        const auto [sector, f] = placeOf (h);
        const auto step = top * spread * f;
        const auto rising = bottom + step, falling = top - step;
        const int which = sectorOf (sector);
        if (which > 5) return Colour::fromRGBA (0, 0, 0, alpha);
        const uint8_t values[4] { toByte (top), toByte (falling), toByte (rising), toByte (bottom) };
        return fromValues (values, which, alpha);
    }
};

// A pixel premultiplied by its alpha (each channel times alpha, rounded to the byte
// below, +127 first), and back (each over alpha, at most 255).
uint32_t premultiply (uint32_t argb)
{
    const uint32_t a = argb >> 24;
    if (a == 0xff) return argb;
    if (a == 0) return argb & 0xff000000u;
    const auto times = [a] (uint32_t v) { return (v * a + 0x7f) >> 8; };
    return (a << 24) | (times ((argb >> 16) & 0xff) << 16) | (times ((argb >> 8) & 0xff) << 8) | times (argb & 0xff);
}

uint32_t unpremultiply (uint32_t argb)
{
    const uint32_t a = argb >> 24;
    if (a == 0xff) return argb;
    if (a == 0) return argb & 0xff000000u;
    const auto over = [a] (uint32_t v) { return kf::smallest ((uint32_t) 0xffu, (v * 0xffu) / a); };
    return (a << 24) | (over ((argb >> 16) & 0xff) << 16) | (over ((argb >> 8) & 0xff) << 8) | over (argb & 0xff);
}

// Two of a pixel's channels at once (alpha and green, or red and blue, a byte apart), each
// moved `amount` 256ths of the way to the other pixel's; a channel's borrow left to fall
// into the gap between them, then masked off.
uint32_t stepTowards (uint32_t from, uint32_t to, uint32_t amount)
{
    uint32_t pair = from & 0x00ff00ffu;
    pair += (((to & 0x00ff00ffu) - pair) * amount) >> 8;
    return pair & 0x00ff00ffu;
}
} // namespace

Colour Colour::fromFloatRGBA (float r, float g, float b, float a) { return fromRGBA (toByte (r), toByte (g), toByte (b), toByte (a)); }
Colour Colour::fromHSV (float h, float s, float v, float a) { return Hsb::toColour (h, s, v, toByte (a)); }
Colour Colour::fromHSL (float h, float s, float l, float a) { return Hsl::toColour (h, s, l, toByte (a)); }
Colour Colour::greyLevel (float brightness) { const auto v = toByte (brightness); return fromRGB (v, v, v); }
Colour Colour::withAlpha (float a) const { return withAlpha (toByte (a)); }
uint32_t Colour::premultiplied() const { return premultiply (argb); }

// Premultiplied, moved a 255th at a time towards the other, and back.
Colour Colour::interpolatedWith (Colour other, float proportionOfOther) const
{
    if (proportionOfOther <= 0) return *this;
    if (proportionOfOther >= 1.0f) return other;
    const auto amount = (uint32_t) kf::roundToInt (proportionOfOther * 255.0f);
    const uint32_t from = premultiply (argb), to = premultiply (other.argb);
    const auto blueAndRed = stepTowards (from, to, amount);
    const auto greenAndAlpha = stepTowards (from >> 8, to >> 8, amount);
    return Colour (unpremultiply ((greenAndAlpha << 8) | blueAndRed));
}

// `src` drawn over this: the alphas combined, each channel this one's share of the mix.
Colour Colour::overlaidWith (Colour src) const
{
    const int destAlpha = getAlpha();
    if (destAlpha <= 0) return src;
    const int srcClear = 0xff - (int) src.getAlpha();
    const int alpha = 0xff - (((0xff - destAlpha) * srcClear) >> 8);
    if (alpha <= 0) return *this;
    const int share = (srcClear * destAlpha) / alpha;
    const auto mix = [share] (int s, int d) { return (uint8_t) (s + (((d - s) * share) >> 8)); };
    return fromRGBA (mix (src.getRed(), getRed()), mix (src.getGreen(), getGreen()), mix (src.getBlue(), getBlue()), (uint8_t) alpha);
}

// Each channel's distance from white (brighter) or itself (darker) shrunk by 1 / (1 + amount).
Colour Colour::brighter (float amount) const
{
    const auto keep = 1.0f / (1.0f + amount);
    const auto up = [keep] (int c) { return (uint8_t) (255 - (keep * (float) (255 - c))); };
    return fromRGBA (up (getRed()), up (getGreen()), up (getBlue()), getAlpha());
}

Colour Colour::darker (float amount) const
{
    const auto keep = 1.0f / (1.0f + amount);
    const auto down = [keep] (int c) { return (uint8_t) (keep * (float) c); };
    return fromRGBA (down (getRed()), down (getGreen()), down (getBlue()), getAlpha());
}

// How bright the eye sees it: the channels squared, weighted, summed and rooted.
float Colour::getPerceivedBrightness() const
{
    const auto r = getFloatRed(), g = getFloatGreen(), b = getFloatBlue();
    return std::sqrt (0.241f * (r * r) + 0.691f * (g * g) + 0.068f * (b * b));
}

// Black over a light colour, white over a dark one, `amount` opaque.
Colour Colour::contrasting (float amount) const
{
    const auto over = getPerceivedBrightness() >= 0.5f ? Colour (0xff000000u) : Colour (0xffffffffu);
    return overlaidWith (over.withAlpha (amount));
}

float Colour::getHue() const { return Hsb (*this).hue; }
float Colour::getSaturation() const { return Hsb (*this).saturation; }
float Colour::getBrightness() const { return Hsb (*this).brightness; }
float Colour::getLightness() const { return Hsl (*this).lightness; }
void Colour::getHSB (float& h, float& s, float& b) const { const Hsb c (*this); h = c.hue; s = c.saturation; b = c.brightness; }
void Colour::getHSL (float& h, float& s, float& l) const { const Hsl c (*this); h = c.hue; s = c.saturation; l = c.lightness; }
Colour Colour::withHue (float v) const { Hsb c (*this); c.hue = v; return c.toColour (*this); }
Colour Colour::withSaturation (float v) const { Hsb c (*this); c.saturation = v; return c.toColour (*this); }
Colour Colour::withBrightness (float v) const { Hsb c (*this); c.brightness = v; return c.toColour (*this); }
Colour Colour::withRotatedHue (float v) const { Hsb c (*this); c.hue += v; return c.toColour (*this); }
Colour Colour::withMultipliedSaturation (float v) const { Hsb c (*this); c.saturation = kf::smallest (1.0f, c.saturation * v); return c.toColour (*this); }
Colour Colour::withMultipliedBrightness (float v) const { Hsb c (*this); c.brightness = kf::smallest (1.0f, c.brightness * v); return c.toColour (*this); }

Rect Path::bounds() const
{
    float x0 = std::numeric_limits<float>::max(), y0 = x0, x1 = -x0, y1 = -x0;
    for (auto& piece : pieces)
        for (auto& p : piece.points)
        {
            x0 = std::min (x0, p.x); y0 = std::min (y0, p.y);
            x1 = std::max (x1, p.x); y1 = std::max (y1, p.y);
        }
    if (x0 > x1) return {};
    return { x0, y0, x1 - x0, y1 - y0 };
}

std::shared_ptr<Picture> Picture::make (int width, int height)
{
    static std::atomic<uint64_t> next { 0 };
    auto p = std::make_shared<Picture>();
    p->width = std::max (0, width);
    p->height = std::max (0, height);
    p->pixels.assign ((size_t) p->width * (size_t) p->height, 0u);
    p->id = ++next;
    return p;
}

namespace
{
struct PlainMeasurer : Measurer
{
    LineLayout layOut (const String& t, Font f) override
    {
        LineLayout l;
        const int n = t.length();
        for (int i = 0; i <= n; ++i) l.carets.push_back ((float) i * f.height * 0.6f);
        l.width = l.carets.back();
        l.ascent = f.height * 0.8f;
        l.descent = f.height * 0.2f;
        return l;
    }
};
Measurer* appMeasurer = nullptr;
}

void setMeasurer (Measurer* m) { appMeasurer = m; }

Measurer& measurer()
{
    static PlainMeasurer plain;
    return appMeasurer != nullptr ? *appMeasurer : plain;
}

float textWidth (const String& t, Font f) { return t.isEmpty() ? 0.0f : measurer().layOut (t, f).width; }
int textWidthInt (const String& t, Font f) { return (int) std::ceil (textWidth (t, f)); }

Font ofHeight (float height, Font f)
{
    f.height = 100.0f;
    const auto l = measurer().layOut ({}, f);
    f.height = l.height() > 0 ? height * 100.0f / l.height() : height;
    return f;
}

String asShaped (const String& t)
{
    if (! t.containsAnyOf ("\t\r\n")) return t;
    const auto nbsp = String::fromUTF8 ("\xc2\xa0"), joiner = String::fromUTF8 ("\xe2\x81\xa0");
    return t.replace ("\r\n", joiner + "\n").replace ("\t", nbsp).replace ("\r", nbsp).replace ("\n", nbsp);
}

float heightOf (Font f) { return measurer().layOut ({}, f).height(); }
float ascentOf (Font f) { return measurer().layOut ({}, f).ascent; }

float List::textWidth (const String& t, Font f)
{
    return measurer != nullptr ? measurer->textWidth (t, f) : 0.0f;
}

void List::playTo (Canvas& to) const { playTo (to, 1.0f); }

void List::playTo (Canvas& to, float opacity) const
{
    for (auto& c : calls)
    {
        const Rect r { c.f[0], c.f[1], c.f[2], c.f[3] };
        switch (c.op)
        {
            case Op::Colour:
            {
                auto colour = c.colour;
                if (opacity < 1.0f)
                    colour = (colour & 0x00ffffffu) | ((uint32_t) std::lround ((float) (colour >> 24) * opacity) << 24);
                to.setColour (Colour (colour));
                break;
            }
            case Op::Font: to.setFont ({ c.f[0], (c.a & 1) != 0, (c.a & 2) != 0 }); break;
            case Op::FillAll: to.fillAll(); break;
            case Op::FillRect: to.fillRect (r); break;
            case Op::DrawRect: to.drawRect (r, c.f[4]); break;
            case Op::FillRounded: to.fillRoundedRect (r, c.f[4]); break;
            case Op::DrawRounded: to.drawRoundedRect (r, c.f[4], c.f[5]); break;
            case Op::Ellipse: to.fillEllipse (r); break;
            case Op::DrawEllipse: to.drawEllipse (r, c.f[4]); break;
            case Op::Line: to.drawLine ({ c.f[0], c.f[1] }, { c.f[2], c.f[3] }, c.f[4]); break;
            case Op::FillPath: to.fillPath (paths[(size_t) c.a].path); break;
            case Op::StrokePath: to.strokePath (paths[(size_t) c.a].path, paths[(size_t) c.a].stroke); break;
            case Op::Text:
            {
                auto& t = texts[(size_t) c.a];
                to.drawText (t.text, r, t.justify, t.extra != 0);
                break;
            }
            case Op::FittedText:
            {
                auto& t = texts[(size_t) c.a];
                to.drawFittedText (t.text, r, t.justify, t.extra, t.minScale);
                break;
            }
            case Op::Save: to.save(); break;
            case Op::Restore: to.restore(); break;
            case Op::Clip: to.clipTo (r); break;
            case Op::Picture: to.drawPicture (pictures[(size_t) c.a], r, c.f[4] * opacity); break;
        }
    }
}

// Words fitted into a box: on one line if they fit, or squeezed onto one by just enough;
// else on more lines, the font made smaller (to 8 at the least) to fit their number, a
// line at a time, until they fit at full width; else, at the most lines tried, squeezed as
// little as lets them fit, the last line cut. `widths` gives each line's width for a font
// height, a squeeze and a number of lines.
Fitting fitText (const String& words, float width, float height, int maxLines, float minScale, float fontHeight,
                 const std::function<std::vector<float> (float, float, int)>& widths)
{
    constexpr float slack = 0.01f;   // a squeeze leaves this much room
    const auto fits = [width] (const std::vector<float>& w) { return std::all_of (w.begin(), w.end(), [width] (float x) { return x <= width; }); };

    // One line.
    const auto one = widths (fontHeight, 1.0f, 1);
    if (one.empty() || one.front() <= width) return { fontHeight, 1.0f, 1, false };
    if (one.front() * minScale < width) return { fontHeight, width / (one.front() + slack), 1, false };
    if (maxLines <= 1) return { fontHeight, minScale, 1, true };

    // More lines: no more than it has characters, and one for a short word with nowhere to
    // break. `needed` guesses the width they'd take on one line, room for the spaces at the
    // lines' ends included.
    const int length = words.length();
    if (length <= 12 && ! words.containsAnyOf (" -\t\r\n")) maxLines = 1;
    maxLines = std::min (maxLines, length);
    float font = fontHeight, needed = fontHeight * 1.4f;
    int lines = 1;
    while (lines < maxLines)
    {
        ++lines;
        const float lineHeight = height / (float) lines;   // the lines' own height, nothing between
        if (lineHeight < font) font = std::max (8.0f, lineHeight);
        const auto w = widths (font, 1.0f, lines);
        if (fits (w)) return { font, 1.0f, lines, false };
        needed = 0;
        for (float x : w) needed += x;
        needed += font * (float) lines * 1.4f;
        if (lineHeight < 8.0f) break;
    }

    // Squeezed: first by the guess; else the range between the least squeeze allowed and
    // the guess halved three times, keeping the widest that fits.
    float lower = minScale, upper = std::clamp ((float) lines * width / needed, minScale, 1.0f);
    const bool guessIsLeast = std::abs (upper - minScale) <= 1.0e-6f * std::max (1.0f, std::abs (minScale));
    if (fits (widths (font, upper, lines)) || guessIsLeast) return { font, upper, lines, true };

    float best = minScale;
    auto bestWidths = widths (font, minScale, lines);
    for (int i = 0; i < 3; ++i)
    {
        const float scale = lower + (upper - lower) * 0.5f;
        auto w = widths (font, scale, lines);
        if (! fits (w))
        {
            upper = std::min (upper, scale);
            continue;
        }
        lower = std::max (lower, scale);
        if (best < scale)
        {
            best = scale;
            bestWidths = std::move (w);
        }
    }

    // Then just wide enough for its widest line, if that fits too.
    float widest = 0;
    for (float x : bestWidths) widest = std::max (widest, x);
    if (widest > 0)
    {
        const float exact = std::clamp (best * width / (widest + slack), best, 1.0f);
        if (best < exact && fits (widths (font, exact, lines))) best = exact;
    }
    return { font, best, lines, true };
}
}
