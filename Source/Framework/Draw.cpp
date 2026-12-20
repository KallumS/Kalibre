// kf::draw (stage 5, layer 2, decision 0196): docs/framework/draw.md.

#include "Draw.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

namespace kf::draw
{
// JUCE's Colour, sum for sum (its ColourHelpers), so a colour made or changed
// here is JUCE's to the bit (0199, layer 5).
namespace
{
uint8_t floatToByte (float n) { return n <= 0.0f ? 0 : (n >= 1.0f ? 255 : (uint8_t) kf::roundToInt (n * 255.0f)); }

float hueOf (Colour c)
{
    const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
    const int hi = kf::largest (r, g, b), lo = kf::smallest (r, g, b);
    float hue = 0.0f;
    if (hi > 0 && hi != lo)
    {
        const auto invDiff = 1.0f / (float) (hi - lo);
        const auto red = (float) (hi - r) * invDiff, green = (float) (hi - g) * invDiff, blue = (float) (hi - b) * invDiff;
        if (r == hi) hue = blue - green;
        else if (g == hi) hue = 2.0f + red - blue;
        else hue = 4.0f + green - red;
        hue *= 1.0f / 6.0f;
        if (hue < 0.0f) hue += 1.0f;
    }
    return hue;
}

struct Hsb
{
    float hue = 0, saturation = 0, brightness = 0;
    explicit Hsb (Colour c)
    {
        const int r = c.getRed(), g = c.getGreen(), b = c.getBlue();
        const int hi = kf::largest (r, g, b), lo = kf::smallest (r, g, b);
        if (hi > 0)
        {
            saturation = (float) (hi - lo) / (float) hi;
            if (saturation > 0.0f) hue = hueOf (c);
            brightness = (float) hi / 255.0f;
        }
    }
    static Colour toColour (float h, float s, float v, uint8_t alpha)
    {
        v = kf::limit (0.0f, 255.0f, v * 255.0f);
        const auto intV = (uint8_t) kf::roundToInt (v);
        if (s <= 0) return Colour::fromRGBA (intV, intV, intV, alpha);
        s = kf::smallest (1.0f, s);
        h = ((h - std::floor (h)) * 360.0f) / 60.0f;
        const auto f = h - std::floor (h);
        const auto x = (uint8_t) kf::roundToInt (v * (1.0f - s));
        if (h < 1.0f) return Colour::fromRGBA (intV, (uint8_t) kf::roundToInt (v * (1.0f - (s * (1.0f - f)))), x, alpha);
        if (h < 2.0f) return Colour::fromRGBA ((uint8_t) kf::roundToInt (v * (1.0f - s * f)), intV, x, alpha);
        if (h < 3.0f) return Colour::fromRGBA (x, intV, (uint8_t) kf::roundToInt (v * (1.0f - (s * (1.0f - f)))), alpha);
        if (h < 4.0f) return Colour::fromRGBA (x, (uint8_t) kf::roundToInt (v * (1.0f - s * f)), intV, alpha);
        if (h < 5.0f) return Colour::fromRGBA ((uint8_t) kf::roundToInt (v * (1.0f - (s * (1.0f - f)))), x, intV, alpha);
        return Colour::fromRGBA (intV, x, (uint8_t) kf::roundToInt (v * (1.0f - s * f)), alpha);
    }
    Colour toColour (Colour original) const { return toColour (hue, saturation, brightness, original.getAlpha()); }
};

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
    static Colour toColour (float h, float s, float l, uint8_t alpha)
    {
        const auto v = l < 0.5f ? l * (1.0f + s) : l + s - (l * s);
        if (kf::approximatelyEqual (v, 0.0f)) return Colour::fromRGBA (0, 0, 0, alpha);
        const auto min = (2.0f * l) - v;
        const auto sv = (v - min) / v;
        h = ((h - std::floor (h)) * 360.0f) / 60.0f;
        const auto f = h - std::floor (h);
        const auto vsf = v * sv * f;
        const auto mid1 = min + vsf, mid2 = v - vsf;
        if (h < 1.0f) return Colour::fromRGBA (floatToByte (v), floatToByte (mid1), floatToByte (min), alpha);
        if (h < 2.0f) return Colour::fromRGBA (floatToByte (mid2), floatToByte (v), floatToByte (min), alpha);
        if (h < 3.0f) return Colour::fromRGBA (floatToByte (min), floatToByte (v), floatToByte (mid1), alpha);
        if (h < 4.0f) return Colour::fromRGBA (floatToByte (min), floatToByte (mid2), floatToByte (v), alpha);
        if (h < 5.0f) return Colour::fromRGBA (floatToByte (mid1), floatToByte (min), floatToByte (v), alpha);
        if (h < 6.0f) return Colour::fromRGBA (floatToByte (v), floatToByte (min), floatToByte (mid2), alpha);
        return Colour::fromRGBA (0, 0, 0, alpha);
    }
};

// JUCE's pixel sums: premultiplied by alpha, and back.
uint32_t premultiply (uint32_t argb)
{
    const uint32_t a = argb >> 24;
    if (a == 0xff) return argb;
    if (a == 0) return argb & 0xff000000u;
    const uint32_t r = (((argb >> 16) & 0xff) * a + 0x7f) >> 8, g = (((argb >> 8) & 0xff) * a + 0x7f) >> 8, b = ((argb & 0xff) * a + 0x7f) >> 8;
    return (a << 24) | (r << 16) | (g << 8) | b;
}
uint32_t unpremultiply (uint32_t argb)
{
    const uint32_t a = argb >> 24;
    if (a == 0xff) return argb;
    if (a == 0) return argb & 0xff000000u;
    auto un = [a] (uint32_t v) { return kf::smallest ((uint32_t) 0xffu, (v * 0xffu) / a); };
    return (a << 24) | (un ((argb >> 16) & 0xff) << 16) | (un ((argb >> 8) & 0xff) << 8) | un (argb & 0xff);
}
}

Colour Colour::fromFloatRGBA (float r, float g, float b, float a) { return fromRGBA (floatToByte (r), floatToByte (g), floatToByte (b), floatToByte (a)); }
Colour Colour::fromHSV (float h, float s, float v, float a) { return Hsb::toColour (h, s, v, floatToByte (a)); }
Colour Colour::fromHSL (float h, float s, float l, float a) { return Hsl::toColour (h, s, l, floatToByte (a)); }
Colour Colour::greyLevel (float brightness) { const auto v = floatToByte (brightness); return fromRGB (v, v, v); }
Colour Colour::withAlpha (float a) const { return withAlpha (floatToByte (a)); }
uint32_t Colour::premultiplied() const { return premultiply (argb); }

Colour Colour::interpolatedWith (Colour other, float proportionOfOther) const
{
    if (proportionOfOther <= 0) return *this;
    if (proportionOfOther >= 1.0f) return other;
    // JUCE's tween: two channels at a time, in its own byte order (the same on
    // every system Kalibre runs on), carries and all.
    const uint32_t amount = (uint32_t) kf::roundToInt (proportionOfOther * 255.0f);
    const uint32_t c1 = premultiply (argb), c2 = premultiply (other.argb);
    uint32_t even = c1 & 0x00ff00ffu;
    even += (((c2 & 0x00ff00ffu) - even) * amount) >> 8;
    even &= 0x00ff00ffu;
    uint32_t odd = (c1 >> 8) & 0x00ff00ffu;
    odd += ((((c2 >> 8) & 0x00ff00ffu) - odd) * amount) >> 8;
    odd &= 0x00ff00ffu;
    return Colour (unpremultiply ((odd << 8) | even));
}

Colour Colour::overlaidWith (Colour src) const
{
    const int destAlpha = getAlpha();
    if (destAlpha <= 0) return src;
    const int invA = 0xff - (int) src.getAlpha();
    const int resA = 0xff - (((0xff - destAlpha) * invA) >> 8);
    if (resA <= 0) return *this;
    const int da = (invA * destAlpha) / resA;
    return fromRGBA ((uint8_t) (src.getRed() + ((((int) getRed() - src.getRed()) * da) >> 8)),
                     (uint8_t) (src.getGreen() + ((((int) getGreen() - src.getGreen()) * da) >> 8)),
                     (uint8_t) (src.getBlue() + ((((int) getBlue() - src.getBlue()) * da) >> 8)),
                     (uint8_t) resA);
}

Colour Colour::brighter (float amount) const
{
    amount = 1.0f / (1.0f + amount);
    return fromRGBA ((uint8_t) (255 - (amount * (float) (255 - getRed()))), (uint8_t) (255 - (amount * (float) (255 - getGreen()))),
                     (uint8_t) (255 - (amount * (float) (255 - getBlue()))), getAlpha());
}

Colour Colour::darker (float amount) const
{
    amount = 1.0f / (1.0f + amount);
    return fromRGBA ((uint8_t) (amount * (float) getRed()), (uint8_t) (amount * (float) getGreen()), (uint8_t) (amount * (float) getBlue()), getAlpha());
}

float Colour::getPerceivedBrightness() const
{
    const auto r = getFloatRed(), g = getFloatGreen(), b = getFloatBlue();
    return std::sqrt (0.241f * (r * r) + 0.691f * (g * g) + 0.068f * (b * b));
}

Colour Colour::contrasting (float amount) const
{
    return overlaidWith ((getPerceivedBrightness() >= 0.5f ? Colour (0xff000000u) : Colour (0xffffffffu)).withAlpha (amount));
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

Fitting fitText (const String& words, float width, float height, int maxLines, float minScale, float fontHeight,
                 const std::function<std::vector<float> (float, float, int)>& widths)
{
    constexpr float tolerance = 0.01f;   // JUCE's widthFittingTolerance
    const auto fit = [width] (const std::vector<float>& w) { return std::all_of (w.begin(), w.end(), [width] (float x) { return x <= width; }); };
    // One line, if it fits; else squeezed onto one, by just enough.
    {
        const auto one = widths (fontHeight, 1.0f, 1);
        if (one.empty() || one.front() <= width) return { fontHeight, 1.0f, 1, false };
        if (one.front() * minScale < width) return { fontHeight, width / (one.front() + tolerance), 1, false };
    }
    if (maxLines <= 1) return { fontHeight, minScale, 1, true };
    // More lines at the box's width, the font smaller to fit their number, until they fit.
    const int length = words.length();
    if (length <= 12 && ! words.containsAnyOf (" -\t\r\n")) maxLines = 1;
    maxLines = std::min (maxLines, length);
    float font = fontHeight, cumulative = fontHeight * 1.4f;
    int lines = 1;
    while (lines < maxLines)
    {
        ++lines;
        const float newHeight = height / (float) lines;   // JUCE's leading 1, no spacing added
        if (newHeight < font) font = std::max (8.0f, newHeight);
        const auto w = widths (font, 1.0f, lines);
        if (fit (w)) return { font, 1.0f, lines, false };
        // A guess at the width they'd need, with room for the spaces at the lines' ends.
        cumulative = 0;
        for (float x : w) cumulative += x;
        cumulative += font * (float) lines * 1.4f;
        if (newHeight < 8.0f) break;
    }
    // Squeezed as little as lets them fit (halving the range three times), the last line cut.
    float lower = minScale, upper = std::clamp ((float) lines * width / cumulative, minScale, 1.0f);
    if (fit (widths (font, upper, lines)) || std::abs (upper - minScale) <= 1.0e-6f * std::max (1.0f, std::abs (minScale)))
        return { font, upper, lines, true };
    float best = minScale;
    std::vector<float> bestWidths = widths (font, minScale, lines);
    for (int i = 0; i < 3; ++i)
    {
        const float scale = lower + (upper - lower) * 0.5f;
        auto w = widths (font, scale, lines);
        if (fit (w))
        {
            lower = std::max (lower, scale);
            if (best < scale) { best = scale; bestWidths = std::move (w); }
        }
        else upper = std::min (upper, scale);
    }
    // Then just wide enough for its widest line, if that fits too.
    float widest = 0;
    for (float x : bestWidths) widest = std::max (widest, x);
    if (widest > 0)
    {
        const float exact = std::clamp (best * width / (widest + tolerance), best, 1.0f);
        if (best < exact && fit (widths (font, exact, lines))) best = exact;
    }
    return { font, best, lines, true };
}
}
