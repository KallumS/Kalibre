// kf::draw: one way for Kalibre's heavy views to draw (stage 5, layer 2, decision 0196).
//
// The arrangement, the piano roll and the meters draw through a Canvas: the
// handful of calls they use (colours, rectangles plain and rounded, ellipses,
// lines, paths, text in a box, clipping). A Canvas is played onto whatever
// draws the pixels: JUCE's Graphics today (Source/App/DrawJuce.h), the graphics
// card later (layer 3 on). A List keeps the calls, to be drawn again or by
// another thread's drawer. No JUCE here (docs/framework/draw.md).

#pragma once

#include <cmath>

#include "Maths.h"
#include "Text.h"

#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

namespace kf::draw
{
// A colour as JUCE's Colour keeps it: 0xAARRGGBB, not premultiplied.
struct Colour
{
    uint32_t argb = 0xff000000;
    constexpr Colour() = default;
    constexpr explicit Colour (uint32_t a) : argb (a) {}
    constexpr uint8_t alpha() const { return (uint8_t) (argb >> 24); }
    constexpr uint8_t red() const { return (uint8_t) (argb >> 16); }
    constexpr uint8_t green() const { return (uint8_t) (argb >> 8); }
    constexpr uint8_t blue() const { return (uint8_t) argb; }
    // Its alpha times this, as JUCE's Colour::withMultipliedAlpha sums and rounds it
    // (the alpha byte times m, halves to even; 0199 layer 5: it had been m of the
    // alpha as a fraction, a step apart from JUCE's at a few halves).
    Colour withMultipliedAlpha (float m) const
    {
        const int byte = kf::limit (0, 0xff, kf::roundToInt (m * (float) alpha()));
        return Colour ((argb & 0x00ffffffu) | ((uint32_t) byte << 24));
    }
    bool operator== (const Colour&) const = default;

    // JUCE's Colour's calls, by its names, with its answers to the bit (0199, layer 5).
    // (Made with nothing, a Colour is opaque black, not JUCE's transparent black.)
    static constexpr Colour fromRGB (uint8_t r, uint8_t g, uint8_t b) { return fromRGBA (r, g, b, 255); }
    static constexpr Colour fromRGBA (uint8_t r, uint8_t g, uint8_t b, uint8_t a)
    {
        return Colour (((uint32_t) a << 24) | ((uint32_t) r << 16) | ((uint32_t) g << 8) | (uint32_t) b);
    }
    static Colour fromFloatRGBA (float r, float g, float b, float a);
    static Colour fromHSV (float hue, float saturation, float brightness, float alpha);
    static Colour fromHSL (float hue, float saturation, float lightness, float alpha);
    static Colour greyLevel (float brightness);
    constexpr uint32_t getARGB() const { return argb; }
    constexpr uint8_t getAlpha() const { return alpha(); }
    constexpr uint8_t getRed() const { return red(); }
    constexpr uint8_t getGreen() const { return green(); }
    constexpr uint8_t getBlue() const { return blue(); }
    float getFloatAlpha() const { return (float) getAlpha() / 255.0f; }
    float getFloatRed() const { return (float) getRed() / 255.0f; }
    float getFloatGreen() const { return (float) getGreen() / 255.0f; }
    float getFloatBlue() const { return (float) getBlue() / 255.0f; }
    constexpr bool isTransparent() const { return getAlpha() == 0; }
    constexpr bool isOpaque() const { return getAlpha() == 0xff; }
    constexpr Colour withAlpha (uint8_t a) const { return Colour ((argb & 0x00ffffffu) | ((uint32_t) a << 24)); }
    Colour withAlpha (float a) const;
    // JUCE's premultiplied pixel, and its blends.
    uint32_t premultiplied() const;
    Colour interpolatedWith (Colour other, float proportionOfOther) const;
    Colour overlaidWith (Colour src) const;
    Colour brighter (float amount = 0.4f) const;
    Colour darker (float amount = 0.4f) const;
    Colour contrasting (float amount = 1.0f) const;
    float getHue() const;
    float getSaturation() const;
    float getBrightness() const;
    float getLightness() const;
    float getPerceivedBrightness() const;
    void getHSB (float& h, float& s, float& b) const;
    void getHSL (float& h, float& s, float& l) const;
    Colour withHue (float) const;
    Colour withSaturation (float) const;
    Colour withBrightness (float) const;
    Colour withRotatedHue (float) const;
    Colour withMultipliedSaturation (float) const;
    Colour withMultipliedBrightness (float) const;
};

// A point, and a rectangle, of whole numbers or of points (0199, layer 5: in
// place of JUCE's Point and Rectangle). Each has JUCE's calls by JUCE's own
// names and gives JUCE's answers to the bit (a whole-number rectangle's centre
// rounded down, a scaled one grown to whole numbers, rounding halves to even),
// so a view's layout code moves across unchanged. Point and Rect are of points;
// IntPoint and IntRect of whole numbers.
namespace geometry
{
// JUCE's floor and ceiling to an int, held to an int's range.
inline int floorAsInt (int n) { return n; }
inline int floorAsInt (float n) { return n > (float) std::numeric_limits<int>::min() ? (int) std::floor (n) : std::numeric_limits<int>::min(); }
inline int floorAsInt (double n) { return n > (double) std::numeric_limits<int>::min() ? (int) std::floor (n) : std::numeric_limits<int>::min(); }
inline int ceilAsInt (int n) { return n; }
inline int ceilAsInt (float n) { return n < (float) std::numeric_limits<int>::max() ? (int) std::ceil (n) : std::numeric_limits<int>::max(); }
inline int ceilAsInt (double n) { return n < (double) std::numeric_limits<int>::max() ? (int) std::ceil (n) : std::numeric_limits<int>::max(); }
// The float a type's distances and angles are in: a double's double, anything else's float.
template <typename T> using FloatOf = std::conditional_t<std::is_same_v<T, double>, double, float>;
template <typename T> T hypot (T a, T b)
{
    if constexpr (std::is_same_v<T, float>) return std::hypot (a, b);
    else return static_cast<T> (std::hypot ((double) a, (double) b));
}
}

template <typename T>
struct PointOf
{
    T x {}, y {};

    constexpr PointOf() = default;
    constexpr PointOf (T newX, T newY) : x (newX), y (newY) {}
    bool operator== (const PointOf&) const = default;

    constexpr bool isOrigin() const { return *this == PointOf(); }
    bool isFinite() const { return std::isfinite ((double) x) && std::isfinite ((double) y); }
    constexpr T getX() const { return x; }
    constexpr T getY() const { return y; }
    void setX (T v) { x = v; }
    void setY (T v) { y = v; }
    void setXY (T newX, T newY) { x = newX; y = newY; }
    void addXY (T dx, T dy) { x += dx; y += dy; }
    constexpr PointOf withX (T v) const { return { v, y }; }
    constexpr PointOf withY (T v) const { return { x, v }; }
    constexpr PointOf translated (T dx, T dy) const { return { (T) (x + dx), (T) (y + dy) }; }
    constexpr PointOf operator+ (PointOf o) const { return { (T) (x + o.x), (T) (y + o.y) }; }
    PointOf& operator+= (PointOf o) { x += o.x; y += o.y; return *this; }
    constexpr PointOf operator- (PointOf o) const { return { (T) (x - o.x), (T) (y - o.y) }; }
    PointOf& operator-= (PointOf o) { x -= o.x; y -= o.y; return *this; }
    constexpr PointOf operator-() const { return { (T) -x, (T) -y }; }
    template <typename O> constexpr PointOf operator* (PointOf<O> o) const { return { (T) (x * o.x), (T) (y * o.y) }; }
    template <typename O> constexpr PointOf operator/ (PointOf<O> o) const { return { (T) (x / o.x), (T) (y / o.y) }; }
    template <typename O> constexpr PointOf operator* (O m) const
    {
        using C = std::common_type_t<T, O>;
        return { (T) ((C) x * (C) m), (T) ((C) y * (C) m) };
    }
    template <typename O> constexpr PointOf operator/ (O d) const
    {
        using C = std::common_type_t<T, O>;
        return { (T) ((C) x / (C) d), (T) ((C) y / (C) d) };
    }
    template <typename O> PointOf& operator*= (O m) { x = (T) (x * m); y = (T) (y * m); return *this; }
    template <typename O> PointOf& operator/= (O d) { x = (T) (x / d); y = (T) (y / d); return *this; }

    T getDistanceFromOrigin() const { return geometry::hypot (x, y); }
    T getDistanceFrom (PointOf o) const { return geometry::hypot ((T) (x - o.x), (T) (y - o.y)); }
    constexpr T getDistanceSquaredFromOrigin() const { return x * x + y * y; }
    constexpr T getDistanceSquaredFrom (PointOf o) const { return (*this - o).getDistanceSquaredFromOrigin(); }
    // Clockwise from straight up, as JUCE's.
    geometry::FloatOf<T> getAngleToPoint (PointOf o) const
    {
        using F = geometry::FloatOf<T>;
        return static_cast<F> (std::atan2 (static_cast<F> (o.x - x), static_cast<F> (y - o.y)));
    }
    PointOf<geometry::FloatOf<T>> getPointOnCircumference (float radius, float angle) const
    {
        using F = geometry::FloatOf<T>;
        return { static_cast<F> (x + radius * std::sin (angle)), static_cast<F> (y - radius * std::cos (angle)) };
    }
    PointOf<geometry::FloatOf<T>> getPointOnCircumference (float radiusX, float radiusY, float angle) const
    {
        using F = geometry::FloatOf<T>;
        return { static_cast<F> (x + radiusX * std::sin (angle)), static_cast<F> (y - radiusY * std::cos (angle)) };
    }
    constexpr geometry::FloatOf<T> getDotProduct (PointOf o) const { return (geometry::FloatOf<T>) (x * o.x + y * o.y); }

    constexpr PointOf<int> toInt() const { return { static_cast<int> (x), static_cast<int> (y) }; }
    constexpr PointOf<float> toFloat() const { return { static_cast<float> (x), static_cast<float> (y) }; }
    constexpr PointOf<double> toDouble() const { return { static_cast<double> (x), static_cast<double> (y) }; }
    PointOf<int> roundToInt() const { return { kf::roundToInt (x), kf::roundToInt (y) }; }
};
template <typename T> PointOf<T> operator* (T value, PointOf<T> p) { return p * value; }

using Point = PointOf<float>;
using IntPoint = PointOf<int>;

template <typename T>
struct RectOf
{
    T x {}, y {}, w {}, h {};

    constexpr RectOf() = default;
    constexpr RectOf (T newX, T newY, T width, T height) : x (newX), y (newY), w (width), h (height) {}
    constexpr RectOf (T width, T height) : w (width), h (height) {}
    // Between two corners, either way round.
    RectOf (PointOf<T> a, PointOf<T> b) : x (kf::smallest (a.x, b.x)), y (kf::smallest (a.y, b.y)), w ((T) (a.x - b.x)), h ((T) (a.y - b.y))
    {
        if (w < T()) w = (T) -w;
        if (h < T()) h = (T) -h;
    }
    static constexpr RectOf leftTopRightBottom (T l, T t, T r, T b) { return { l, t, (T) (r - l), (T) (b - t) }; }
    bool operator== (const RectOf&) const = default;

    // Kalibre's own short names.
    T right() const { return x + w; }
    T bottom() const { return y + h; }
    bool empty() const { return w <= T() || h <= T(); }
    bool overlaps (const RectOf& o) const { return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom(); }

    // JUCE's Rectangle's, by its names.
    bool isEmpty() const { return w <= T() || h <= T(); }
    bool isFinite() const { return std::isfinite ((double) x) && std::isfinite ((double) y) && std::isfinite ((double) w) && std::isfinite ((double) h); }
    T getX() const { return x; }
    T getY() const { return y; }
    T getWidth() const { return w; }
    T getHeight() const { return h; }
    T getRight() const { return x + w; }
    T getBottom() const { return y + h; }
    T getCentreX() const { return x + w / (T) 2; }
    T getCentreY() const { return y + h / (T) 2; }
    PointOf<T> getCentre() const { return { (T) (x + w / (T) 2), (T) (y + h / (T) 2) }; }
    T getAspectRatio (bool widthOverHeight = true) const { return widthOverHeight ? w / h : h / w; }
    PointOf<T> getPosition() const { return { x, y }; }
    void setPosition (PointOf<T> p) { x = p.x; y = p.y; }
    void setPosition (T newX, T newY) { x = newX; y = newY; }
    PointOf<T> getTopLeft() const { return { x, y }; }
    PointOf<T> getTopRight() const { return { (T) (x + w), y }; }
    PointOf<T> getBottomLeft() const { return { x, (T) (y + h) }; }
    PointOf<T> getBottomRight() const { return { (T) (x + w), (T) (y + h) }; }
    void setSize (T newW, T newH) { w = newW; h = newH; }
    void setBounds (T newX, T newY, T newW, T newH) { x = newX; y = newY; w = newW; h = newH; }
    void setX (T v) { x = v; }
    void setY (T v) { y = v; }
    void setWidth (T v) { w = v; }
    void setHeight (T v) { h = v; }
    void setCentre (T cx, T cy) { x = cx - w / (T) 2; y = cy - h / (T) 2; }
    void setCentre (PointOf<T> c) { setCentre (c.x, c.y); }

    RectOf withX (T v) const { return { v, y, w, h }; }
    RectOf withY (T v) const { return { x, v, w, h }; }
    RectOf withRightX (T v) const { return { (T) (v - w), y, w, h }; }
    RectOf withBottomY (T v) const { return { x, (T) (v - h), w, h }; }
    RectOf withPosition (T newX, T newY) const { return { newX, newY, w, h }; }
    RectOf withPosition (PointOf<T> p) const { return { p.x, p.y, w, h }; }
    RectOf withZeroOrigin() const { return { w, h }; }
    RectOf withCentre (PointOf<T> c) const { return { (T) (c.x - w / (T) 2), (T) (c.y - h / (T) 2), w, h }; }
    RectOf withWidth (T v) const { return { x, y, kf::largest (T(), v), h }; }
    RectOf withHeight (T v) const { return { x, y, w, kf::largest (T(), v) }; }
    RectOf withSize (T newW, T newH) const { return { x, y, kf::largest (T(), newW), kf::largest (T(), newH) }; }
    RectOf withSizeKeepingCentre (T newW, T newH) const { return { (T) (x + (w - newW) / (T) 2), (T) (y + (h - newH) / (T) 2), newW, newH }; }
    void setLeft (T v) { w = kf::largest (T(), (T) (x + w - v)); x = v; }
    RectOf withLeft (T v) const { return { v, y, kf::largest (T(), (T) (x + w - v)), h }; }
    void setTop (T v) { h = kf::largest (T(), (T) (y + h - v)); y = v; }
    RectOf withTop (T v) const { return { x, v, w, kf::largest (T(), (T) (y + h - v)) }; }
    void setRight (T v) { x = kf::smallest (x, v); w = v - x; }
    RectOf withRight (T v) const { return { kf::smallest (x, v), y, kf::largest (T(), (T) (v - x)), h }; }
    void setBottom (T v) { y = kf::smallest (y, v); h = v - y; }
    RectOf withBottom (T v) const { return { x, kf::smallest (y, v), w, kf::largest (T(), (T) (v - y)) }; }
    RectOf withTrimmedLeft (T d) const { return withLeft (x + d); }
    RectOf withTrimmedRight (T d) const { return withWidth (w - d); }
    RectOf withTrimmedTop (T d) const { return withTop (y + d); }
    RectOf withTrimmedBottom (T d) const { return withHeight (h - d); }

    void translate (T dx, T dy) { x += dx; y += dy; }
    RectOf translated (T dx, T dy) const { return { (T) (x + dx), (T) (y + dy), w, h }; }
    RectOf operator+ (PointOf<T> d) const { return { (T) (x + d.x), (T) (y + d.y), w, h }; }
    RectOf& operator+= (PointOf<T> d) { x += d.x; y += d.y; return *this; }
    RectOf operator- (PointOf<T> d) const { return { (T) (x - d.x), (T) (y - d.y), w, h }; }
    RectOf& operator-= (PointOf<T> d) { x -= d.x; y -= d.y; return *this; }
    // Scaled, then (a whole-number rectangle) grown out to whole numbers, as JUCE's.
    template <typename F> RectOf operator* (F s) const { RectOf r (*this); r *= s; return r; }
    template <typename F> RectOf& operator*= (F s) { *this = RectOf<F> ((F) x * s, (F) y * s, (F) w * s, (F) h * s).template roundedTo<T>(); return *this; }
    template <typename F> RectOf operator/ (F s) const { RectOf r (*this); r /= s; return r; }
    template <typename F> RectOf& operator/= (F s) { *this = RectOf<F> ((F) x / s, (F) y / s, (F) w / s, (F) h / s).template roundedTo<T>(); return *this; }

    void expand (T dx, T dy)
    {
        const auto nw = kf::largest (T(), (T) (w + dx * 2)), nh = kf::largest (T(), (T) (h + dy * 2));
        setBounds (x - dx, y - dy, nw, nh);
    }
    RectOf expanded (T dx, T dy) const
    {
        const auto nw = kf::largest (T(), (T) (w + dx * 2)), nh = kf::largest (T(), (T) (h + dy * 2));
        return { (T) (x - dx), (T) (y - dy), nw, nh };
    }
    RectOf expanded (T d) const { return expanded (d, d); }
    void reduce (T dx, T dy) { expand ((T) -dx, (T) -dy); }
    RectOf reduced (T dx, T dy) const { return expanded ((T) -dx, (T) -dy); }
    RectOf reduced (T d) const { return reduced (d, d); }

    RectOf removeFromTop (T d) { const RectOf r (x, y, w, kf::smallest (d, h)); y += r.h; h -= r.h; return r; }
    RectOf removeFromLeft (T d) { const RectOf r (x, y, kf::smallest (d, w), h); x += r.w; w -= r.w; return r; }
    RectOf removeFromRight (T d) { d = kf::smallest (d, w); const RectOf r ((T) (x + w - d), y, d, h); w -= d; return r; }
    RectOf removeFromBottom (T d) { d = kf::smallest (d, h); const RectOf r (x, (T) (y + h - d), w, d); h -= d; return r; }

    PointOf<T> getConstrainedPoint (PointOf<T> p) const { return { kf::limit (x, (T) (x + w), p.x), kf::limit (y, (T) (y + h), p.y) }; }
    template <typename F> PointOf<T> getRelativePoint (F rx, F ry) const { return { (T) (x + static_cast<T> ((F) w * rx)), (T) (y + static_cast<T> ((F) h * ry)) }; }
    template <typename F> T proportionOfWidth (F p) const { return static_cast<T> ((F) w * p); }
    template <typename F> T proportionOfHeight (F p) const { return static_cast<T> ((F) h * p); }

    bool contains (T px, T py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    bool contains (PointOf<T> p) const { return p.x >= x && p.y >= y && p.x < x + w && p.y < y + h; }
    bool contains (RectOf o) const { return x <= o.x && y <= o.y && x + w >= o.x + o.w && y + h >= o.y + o.h; }
    bool intersects (RectOf o) const
    {
        return x + w > o.x && y + h > o.y && x < o.x + o.w && y < o.y + o.h && w > T() && h > T() && o.w > T() && o.h > T();
    }
    RectOf getIntersection (RectOf o) const
    {
        const auto nx = kf::largest (x, o.x), ny = kf::largest (y, o.y);
        const auto nw = (T) (kf::smallest ((T) (x + w), (T) (o.x + o.w)) - nx);
        if (nw >= T())
        {
            const auto nh = (T) (kf::smallest ((T) (y + h), (T) (o.y + o.h)) - ny);
            if (nh >= T()) return { nx, ny, nw, nh };
        }
        return {};
    }
    // Clips `other` to this; false (and `other` partly changed, as JUCE's) when they don't meet.
    bool intersectRectangle (RectOf& o) const
    {
        const auto maxX = kf::largest (o.x, x);
        o.w = kf::smallest ((T) (o.x + o.w), (T) (x + w)) - maxX;
        if (o.w > T())
        {
            const auto maxY = kf::largest (o.y, y);
            o.h = kf::smallest ((T) (o.y + o.h), (T) (y + h)) - maxY;
            if (o.h > T()) { o.x = maxX; o.y = maxY; return true; }
        }
        return false;
    }
    RectOf getUnion (RectOf o) const
    {
        if (o.isEmpty()) return *this;
        if (isEmpty()) return o;
        const auto nx = kf::smallest (x, o.x), ny = kf::smallest (y, o.y);
        return { nx, ny, (T) (kf::largest ((T) (x + w), (T) (o.x + o.w)) - nx), (T) (kf::largest ((T) (y + h), (T) (o.y + o.h)) - ny) };
    }
    RectOf constrainedWithin (RectOf area) const
    {
        const auto p = area.withSize (area.w - w, area.h - h).getConstrainedPoint ({ x, y });
        return { p.x, p.y, kf::smallest (w, area.w), kf::smallest (h, area.h) };
    }

    RectOf<int> getSmallestIntegerContainer() const
    {
        return RectOf<int>::leftTopRightBottom (geometry::floorAsInt (x), geometry::floorAsInt (y),
                                                geometry::ceilAsInt (x + w), geometry::ceilAsInt (y + h));
    }
    RectOf<int> getLargestIntegerWithin() const
    {
        const auto l = geometry::ceilAsInt (x), t = geometry::ceilAsInt (y);
        const auto r = geometry::floorAsInt (x + w), b = geometry::floorAsInt (y + h);
        return { l, t, kf::largest (0, r - l), kf::largest (0, b - t) };
    }
    RectOf<int> toNearestInt() const { return { kf::roundToInt (x), kf::roundToInt (y), kf::roundToInt (w), kf::roundToInt (h) }; }
    RectOf<int> toNearestIntEdges() const
    {
        return RectOf<int>::leftTopRightBottom (kf::roundToInt (x), kf::roundToInt (y), kf::roundToInt (x + w), kf::roundToInt (y + h));
    }
    RectOf<float> toFloat() const { return { static_cast<float> (x), static_cast<float> (y), static_cast<float> (w), static_cast<float> (h) }; }
    RectOf<double> toDouble() const { return { static_cast<double> (x), static_cast<double> (y), static_cast<double> (w), static_cast<double> (h) }; }
    // JUCE's toType: to whole numbers by the smallest that holds it.
    template <typename U> RectOf<U> toType() const { return roundedTo<U>(); }
    template <typename U> RectOf<U> roundedTo() const
    {
        if constexpr (std::is_same_v<U, int>) return getSmallestIntegerContainer();
        else return { static_cast<U> (x), static_cast<U> (y), static_cast<U> (w), static_cast<U> (h) };
    }
};

using Rect = RectOf<float>;
using IntRect = RectOf<int>;

// A line from one point to another: JUCE's Line's calls the views use, its answers to the bit.
template <typename T>
struct LineOf
{
    PointOf<T> start, end;
    constexpr LineOf() = default;
    constexpr LineOf (PointOf<T> a, PointOf<T> b) : start (a), end (b) {}
    constexpr LineOf (T x1, T y1, T x2, T y2) : start (x1, y1), end (x2, y2) {}
    bool operator== (const LineOf&) const = default;
    PointOf<T> getStart() const { return start; }
    PointOf<T> getEnd() const { return end; }
    T getStartX() const { return start.x; }
    T getStartY() const { return start.y; }
    T getEndX() const { return end.x; }
    T getEndY() const { return end.y; }
    T getLength() const { return start.getDistanceFrom (end); }
    // How far a point is from the line, and the nearest point on it.
    T getDistanceFromPoint (PointOf<T> target, PointOf<T>& onLine) const
    {
        const auto delta = end - start;
        const auto length = delta.x * delta.x + delta.y * delta.y;
        if (length > 0)
        {
            const auto prop = ((target.x - start.x) * delta.x + (target.y - start.y) * delta.y) / (double) length;
            if (prop >= 0 && prop <= 1.0)
            {
                onLine = start + delta * prop;
                return target.getDistanceFrom (onLine);
            }
        }
        const auto fromStart = target.getDistanceFrom (start), fromEnd = target.getDistanceFrom (end);
        if (fromStart < fromEnd) { onLine = start; return fromStart; }
        onLine = end;
        return fromEnd;
    }
};
using Line = LineOf<float>;

// Where text sits in its box, as JUCE's Justification's flags.
enum Justify : int
{
    left = 1, right = 2, centredX = 4,
    top = 8, bottom = 16, centredY = 32,
    centred = centredX | centredY, centredLeft = left | centredY, centredRight = right | centredY, topLeft = left | top,
    topRight = right | top, bottomLeft = left | bottom, bottomRight = right | bottom,
    centredTop = centredX | top, centredBottom = centredX | bottom,
};

struct Font
{
    float height = 13.0f;   // its height in points (JUCE's FontOptions::withPointHeight)
    bool bold = false;
    bool italic = false;   // the CC lanes' marks (0197: a view moved needed it)
    String face;           // a typeface by name ("Segoe UI"); empty: JUCE's default sans-serif (0199: ScaleView's on Windows)
    bool operator== (const Font&) const = default;
};

// One line of text laid out as it will be drawn (its shaping: kerning,
// letters joined, right to left; 0197, layer 5): where the caret stands before
// each character (carets[i], the edge it starts on; carets[n] after the last),
// how wide it is, and how far it reaches above and below its baseline.
struct LineLayout
{
    std::vector<float> carets;
    float width = 0, ascent = 0, descent = 0;
    float height() const { return ascent + descent; }
};

// What lays text out: the app's drawing's own shaper (JUCE's today); without
// one, each character 0.6 of the font's height wide, for tests without JUCE.
class Measurer
{
public:
    virtual ~Measurer() = default;
    virtual LineLayout layOut (const String&, Font) = 0;
};
void setMeasurer (Measurer*);   // the app's; nullptr: the plain one
Measurer& measurer();
// The system's own: Core Text on the Mac, DirectWrite on Windows, Pango on Linux (the app's).
Measurer& systemMeasurer();

// A font by JUCE's height (its ascent and descent together: JUCE's Font (15.0f) and
// FontOptions (15.0f)) rather than its points: the points worked out from the
// typeface's own ascent and descent, as JUCE's getHeightToPointsFactor does (0199 layer
// 7, piece 6, step 8: a fixed 0.85 was the Mac's font's, a pixel out on Linux's and Windows').
Font ofHeight (float height, Font f = {});
// A line of text as JUCE's shaper takes it (its SanitisedString): a tab, a carriage
// return or a line feed shaped as a no-break space, the return of a return and line
// feed as a word joiner, one character for each, so every caret stays where it was
// (0199 layer 7, piece 6, step 11: the Mac laid a tab out to its tab stops).
String asShaped (const String&);
// The other way: a font's height as JUCE's Font::getHeight gives it (its ascent and
// descent together), and its ascent (getAscent), by the app's measurer.
float heightOf (Font);
float ascentOf (Font);

// A line's width as JUCE's GlyphArrangement::getStringWidth gives it (its glyphs'
// advances, spaces at its ends too), by the app's measurer; textWidthInt rounded up, as
// getStringWidthInt (0199 layer 7, piece 6, step 8).
float textWidth (const String&, Font);
int textWidthInt (const String&, Font);

// A shape of lines (and curves already made into lines): moves start a new piece.
struct Path
{
    struct Piece { std::vector<Point> points; bool closed = false; };
    std::vector<Piece> pieces;
    void moveTo (float x, float y) { pieces.push_back ({ { { x, y } }, false }); }
    void lineTo (float x, float y) { if (pieces.empty()) moveTo (x, y); else pieces.back().points.push_back ({ x, y }); }
    void close() { if (! pieces.empty()) pieces.back().closed = true; }
    bool empty() const { return pieces.empty(); }
    Rect bounds() const;

    // JUCE's Path's calls for straight lines, by its names (0199, layer 5). Its
    // curves aren't here: a view that draws one keeps JUCE's Path for now.
    void startNewSubPath (float x, float y) { moveTo (x, y); }
    void startNewSubPath (Point p) { moveTo (p.x, p.y); }
    void lineTo (Point p) { lineTo (p.x, p.y); }
    void closeSubPath() { close(); }
    void clear() { pieces.clear(); }
    // Nothing but moves: no line to draw (JUCE's isEmpty).
    bool isEmpty() const
    {
        for (auto& piece : pieces)
            if (piece.points.size() > 1) return false;
        return true;
    }
    Rect getBounds() const { return bounds(); }
    void addTriangle (float x1, float y1, float x2, float y2, float x3, float y3)
    {
        moveTo (x1, y1); lineTo (x2, y2); lineTo (x3, y3); close();
    }
    void addTriangle (Point a, Point b, Point c) { addTriangle (a.x, a.y, b.x, b.y, c.x, c.y); }
    // From the bottom left, up, across and down, as JUCE's.
    void addRectangle (float x, float y, float w, float h)
    {
        auto x1 = x, y1 = y, x2 = x + w, y2 = y + h;
        if (w < 0) std::swap (x1, x2);
        if (h < 0) std::swap (y1, y2);
        moveTo (x1, y2); lineTo (x1, y1); lineTo (x2, y1); lineTo (x2, y2); close();
    }
    void addRectangle (Rect r) { addRectangle (r.x, r.y, r.w, r.h); }
};

// How a path's outline is drawn (JUCE's PathStrokeType, its default joints and ends).
struct Stroke
{
    enum class Joint { Mitered, Curved, Beveled };
    enum class End { Butt, Square, Rounded };
    float thickness = 1.0f;
    Joint joint = Joint::Mitered;
    End end = End::Butt;
    constexpr Stroke() = default;
    // As JUCE's PathStrokeType (thickness, joint, end) is made (0199, layer 5).
    constexpr Stroke (float t, Joint j = Joint::Mitered, End e = End::Butt) : thickness (t), joint (j), end (e) {}
    bool operator== (const Stroke&) const = default;
};

// A picture: pixels made once and drawn many times (a spectrogram, an icon, a
// film's frame; 0197, layer 2). 0xAARRGGBB premultiplied, as kf::gpu::Pixels and
// JUCE's ARGB images keep them, row by row from the top. Not changed once drawn:
// new pixels are a new picture. Each has its own number, by which a drawer
// keeps its copy (on the card, or as JUCE's image).
struct Picture
{
    int width = 0, height = 0;
    std::vector<uint32_t> pixels;
    uint64_t id = 0;
    bool empty() const { return width <= 0 || height <= 0; }
    // Transparent, width by height, with a new number.
    static std::shared_ptr<Picture> make (int width, int height);
};
using PictureRef = std::shared_ptr<const Picture>;

// What a view draws onto. Coordinates are the view's own, in points.
// How words are fitted into a box (Canvas::drawFittedText), chosen as JUCE's
// GlyphArrangement::addFittedText chooses (its createFittedText), the same on every
// system: on one line if they fit; else squeezed onto one, no narrower than minScale;
// else over more lines at the box's width, the font smaller to fit their number (no
// smaller than 8); only then squeezed, as little as lets them fit, the last line cut
// with "..." if they still don't. `widths (height, scale, lines)` asks the system's own
// shaping: the words at that font height and horizontal scale, broken at the box's
// width into at most `lines` lines (what's past the last held on it), each line's
// width without its trailing space.
struct Fitting
{
    float height = 0;      // the font's height
    float scale = 1;       // its horizontal scale
    int lines = 1;         // at most this many lines
    bool ellipsis = false; // the last line cut with "..." if it's too wide
};
Fitting fitText (const String& words, float width, float height, int maxLines, float minScale, float fontHeight,
                 const std::function<std::vector<float> (float height, float scale, int lines)>& widths);

class Canvas
{
public:
    virtual ~Canvas() = default;
    virtual void setColour (Colour) = 0;
    virtual void setFont (Font) = 0;
    virtual void fillAll() = 0;
    virtual void fillRect (Rect) = 0;
    virtual void drawRect (Rect, float thickness) = 0;
    virtual void fillRoundedRect (Rect, float corner) = 0;
    virtual void drawRoundedRect (Rect, float corner, float thickness) = 0;
    virtual void fillEllipse (Rect) = 0;
    virtual void drawEllipse (Rect, float thickness) = 0;
    virtual void drawLine (Point from, Point to, float thickness) = 0;
    virtual void fillPath (const Path&) = 0;
    virtual void strokePath (const Path&, Stroke) = 0;
    // One line of text in a box (JUCE's drawText, with "..." when it doesn't fit).
    virtual void drawText (const String&, Rect, int justify, bool ellipsis) = 0;
    // Text over at most maxLines lines, squeezed to fit, no narrower than
    // minScale (0: JUCE's own 0.7) of its width (JUCE's drawFittedText).
    virtual void drawFittedText (const String&, Rect, int justify, int maxLines, float minScale) = 0;
    // save() keeps the colour, the font and where drawing may go; restore()
    // brings back the last kept. clipTo narrows where drawing may go.
    virtual void save() = 0;
    virtual void restore() = 0;
    virtual void clipTo (Rect) = 0;
    // The text's width in the font, for laying out (the drawer's own measure).
    virtual float textWidth (const String&, Font) = 0;
    // A picture stretched to fill `to` (JUCE's drawImage with stretchToFit), at
    // `opacity` (0 to 1): smoothed where it's made larger or smaller.
    virtual void drawPicture (const PictureRef&, Rect to, float opacity) = 0;
};

// Every call passed on to another canvas, and counted (0196, layer 6): how a
// view's frame is known to be heavy without keeping its calls.
class Counted : public Canvas
{
public:
    explicit Counted (Canvas& to) : target (to) {}
    size_t calls = 0;

    void setColour (Colour c) override { ++calls; target.setColour (c); }
    void setFont (Font f) override { ++calls; target.setFont (f); }
    void fillAll() override { ++calls; target.fillAll(); }
    void fillRect (Rect r) override { ++calls; target.fillRect (r); }
    void drawRect (Rect r, float t) override { ++calls; target.drawRect (r, t); }
    void fillRoundedRect (Rect r, float c) override { ++calls; target.fillRoundedRect (r, c); }
    void drawRoundedRect (Rect r, float c, float t) override { ++calls; target.drawRoundedRect (r, c, t); }
    void fillEllipse (Rect r) override { ++calls; target.fillEllipse (r); }
    void drawEllipse (Rect r, float t) override { ++calls; target.drawEllipse (r, t); }
    void drawLine (Point a, Point b, float t) override { ++calls; target.drawLine (a, b, t); }
    void fillPath (const Path& p) override { ++calls; target.fillPath (p); }
    void strokePath (const Path& p, Stroke s) override { ++calls; target.strokePath (p, s); }
    void drawText (const String& t, Rect r, int j, bool e) override { ++calls; target.drawText (t, r, j, e); }
    void drawFittedText (const String& t, Rect r, int j, int l, float m) override { ++calls; target.drawFittedText (t, r, j, l, m); }
    void save() override { ++calls; target.save(); }
    void restore() override { ++calls; target.restore(); }
    void clipTo (Rect r) override { ++calls; target.clipTo (r); }
    float textWidth (const String& t, Font f) override { return target.textWidth (t, f); }
    void drawPicture (const PictureRef& p, Rect r, float o) override { ++calls; target.drawPicture (p, r, o); }

private:
    Canvas& target;
};

// Every call passed on, moved by (-dx, -dy): a view drawn into a picture of only
// the part of it asked for, whose top left is (dx, dy) in the view (0196, layer 6).
class Moved : public Canvas
{
public:
    Moved (Canvas& to, float x, float y) : target (to), dx (x), dy (y) {}

    void setColour (Colour c) override { target.setColour (c); }
    void setFont (Font f) override { target.setFont (f); }
    void fillAll() override { target.fillAll(); }
    void fillRect (Rect r) override { target.fillRect (m (r)); }
    void drawRect (Rect r, float t) override { target.drawRect (m (r), t); }
    void fillRoundedRect (Rect r, float c) override { target.fillRoundedRect (m (r), c); }
    void drawRoundedRect (Rect r, float c, float t) override { target.drawRoundedRect (m (r), c, t); }
    void fillEllipse (Rect r) override { target.fillEllipse (m (r)); }
    void drawEllipse (Rect r, float t) override { target.drawEllipse (m (r), t); }
    void drawLine (Point a, Point b, float t) override { target.drawLine (m (a), m (b), t); }
    void fillPath (const Path& p) override { target.fillPath (m (p)); }
    void strokePath (const Path& p, Stroke s) override { target.strokePath (m (p), s); }
    void drawText (const String& t, Rect r, int j, bool e) override { target.drawText (t, m (r), j, e); }
    void drawFittedText (const String& t, Rect r, int j, int l, float s) override { target.drawFittedText (t, m (r), j, l, s); }
    void save() override { target.save(); }
    void restore() override { target.restore(); }
    void clipTo (Rect r) override { target.clipTo (m (r)); }
    float textWidth (const String& t, Font f) override { return target.textWidth (t, f); }
    void drawPicture (const PictureRef& p, Rect r, float o) override { target.drawPicture (p, m (r), o); }

private:
    Canvas& target;
    float dx, dy;
    Path moved;   // kept, so a path's points aren't made again each time
    Rect m (Rect r) const { return { r.x - dx, r.y - dy, r.w, r.h }; }
    Point m (Point p) const { return { p.x - dx, p.y - dy }; }
    const Path& m (const Path& p)
    {
        moved.pieces.resize (p.pieces.size());
        for (size_t i = 0; i < p.pieces.size(); ++i)
        {
            auto& to = moved.pieces[i];
            to.closed = p.pieces[i].closed;
            to.points.resize (p.pieces[i].points.size());
            for (size_t k = 0; k < to.points.size(); ++k) to.points[k] = m (p.pieces[i].points[k]);
        }
        return moved;
    }
};

// How a view is drawn in its parent beyond its place (JUCE's AffineTransform,
// as Kalibre uses it: 0199 layer 7, piece 6): scaled the same both ways about
// the parent's top left, then moved. A point p in its parent's place is at
// p * scale + (x, y), as JUCE's AffineTransform::scale (s).translated (x, y).
struct Transform
{
    float scale = 1.0f, x = 0.0f, y = 0.0f;
    static Transform scaled (float s) { return { s, 0.0f, 0.0f }; }
    Transform translated (float dx, float dy) const { return { scale, x + dx, y + dy }; }
    bool isIdentity() const { return scale == 1.0f && x == 0.0f && y == 0.0f; }
    Point apply (Point p) const { return { p.x * scale + x, p.y * scale + y }; }
    Point undo (Point p) const { return { (p.x - x) / scale, (p.y - y) / scale }; }
    Rect apply (Rect r) const { return { r.x * scale + x, r.y * scale + y, r.w * scale, r.h * scale }; }
    Rect undo (Rect r) const { return { (r.x - x) / scale, (r.y - y) / scale, r.w / scale, r.h / scale }; }
    bool operator== (const Transform&) const = default;
};

// Every call passed on through a transform (as JUCE's Graphics::addTransform):
// placed, and made larger or smaller, lines, corners and the font's height too.
class Transformed : public Canvas
{
public:
    Transformed (Canvas& to, Transform t) : target (to), k (t) {}

    void setColour (Colour c) override { target.setColour (c); }
    void setFont (Font f) override { f.height *= k.scale; target.setFont (f); }
    void fillAll() override { target.fillAll(); }
    void fillRect (Rect r) override { target.fillRect (k.apply (r)); }
    void drawRect (Rect r, float t) override { target.drawRect (k.apply (r), t * k.scale); }
    void fillRoundedRect (Rect r, float c) override { target.fillRoundedRect (k.apply (r), c * k.scale); }
    void drawRoundedRect (Rect r, float c, float t) override { target.drawRoundedRect (k.apply (r), c * k.scale, t * k.scale); }
    void fillEllipse (Rect r) override { target.fillEllipse (k.apply (r)); }
    void drawEllipse (Rect r, float t) override { target.drawEllipse (k.apply (r), t * k.scale); }
    void drawLine (Point a, Point b, float t) override { target.drawLine (k.apply (a), k.apply (b), t * k.scale); }
    void fillPath (const Path& p) override { target.fillPath (m (p)); }
    void strokePath (const Path& p, Stroke s) override { s.thickness *= k.scale; target.strokePath (m (p), s); }
    void drawText (const String& t, Rect r, int j, bool e) override { target.drawText (t, k.apply (r), j, e); }
    void drawFittedText (const String& t, Rect r, int j, int l, float s) override { target.drawFittedText (t, k.apply (r), j, l, s); }
    void save() override { target.save(); }
    void restore() override { target.restore(); }
    // JUCE's clipToRectangle through a transform that doesn't turn: the smallest
    // whole rectangle around it (its Rectangle<int>::transformedBy), never shaded.
    void clipTo (Rect r) override
    {
        const auto t = k.apply (r);
        const float x = std::floor (t.x), y = std::floor (t.y);
        target.clipTo ({ x, y, std::ceil (t.right()) - x, std::ceil (t.bottom()) - y });
    }
    float textWidth (const String& t, Font f) override { f.height *= k.scale; return target.textWidth (t, f) / k.scale; }
    void drawPicture (const PictureRef& p, Rect r, float o) override { target.drawPicture (p, k.apply (r), o); }

private:
    Canvas& target;
    Transform k;
    Path made;   // kept, so a path's points aren't made again each time
    const Path& m (const Path& p)
    {
        made.pieces.resize (p.pieces.size());
        for (size_t i = 0; i < p.pieces.size(); ++i)
        {
            auto& to = made.pieces[i];
            to.closed = p.pieces[i].closed;
            to.points.resize (p.pieces[i].points.size());
            for (size_t n = 0; n < to.points.size(); ++n) to.points[n] = k.apply (p.pieces[i].points[n]);
        }
        return made;
    }
};

// The calls kept, in order: drawn again onto any Canvas.
class List : public Canvas
{
public:
    enum class Op : uint8_t { Colour, Font, FillAll, FillRect, DrawRect, FillRounded, DrawRounded, Ellipse, DrawEllipse, Line,
                              FillPath, StrokePath, Text, FittedText, Save, Restore, Clip, Picture };
    struct Call
    {
        Op op;
        int32_t a = 0;          // the justification, line count, or index into paths or texts
        float f[6] {};          // the rectangle (x, y, w, h), then a corner or thickness
        uint32_t colour = 0;    // the colour
    };

    void setColour (Colour c) override { calls.push_back ({ Op::Colour, 0, {}, c.argb }); }
    void setFont (Font f) override { calls.push_back ({ Op::Font, (f.bold ? 1 : 0) | (f.italic ? 2 : 0), { f.height } }); }
    void fillAll() override { calls.push_back ({ Op::FillAll }); }
    void fillRect (Rect r) override { add (Op::FillRect, r); }
    void drawRect (Rect r, float t) override { add (Op::DrawRect, r, t); }
    void fillRoundedRect (Rect r, float c) override { add (Op::FillRounded, r, c); }
    void drawRoundedRect (Rect r, float c, float t) override { add (Op::DrawRounded, r, c, t); }
    void fillEllipse (Rect r) override { add (Op::Ellipse, r); }
    void drawEllipse (Rect r, float t) override { add (Op::DrawEllipse, r, t); }
    void drawLine (Point a, Point b, float t) override { calls.push_back ({ Op::Line, 0, { a.x, a.y, b.x, b.y, t } }); }
    void fillPath (const Path& p) override { paths.push_back ({ p, {} }); calls.push_back ({ Op::FillPath, (int32_t) paths.size() - 1 }); }
    void strokePath (const Path& p, Stroke s) override { paths.push_back ({ p, s }); calls.push_back ({ Op::StrokePath, (int32_t) paths.size() - 1 }); }
    void drawText (const String& t, Rect r, int j, bool e) override
    {
        texts.push_back ({ t, j, e ? 1 : 0 });
        add (Op::Text, r);
        calls.back().a = (int32_t) texts.size() - 1;
    }
    void drawFittedText (const String& t, Rect r, int j, int lines, float minScale) override
    {
        texts.push_back ({ t, j, lines, minScale });
        add (Op::FittedText, r);
        calls.back().a = (int32_t) texts.size() - 1;
    }
    void save() override { calls.push_back ({ Op::Save }); }
    void restore() override { calls.push_back ({ Op::Restore }); }
    void clipTo (Rect r) override { add (Op::Clip, r); }
    // Measured by the Canvas it will be drawn on, when given one.
    float textWidth (const String& t, Font f) override;
    void drawPicture (const PictureRef& p, Rect r, float o) override
    {
        pictures.push_back (p);
        add (Op::Picture, r, o);
        calls.back().a = (int32_t) pictures.size() - 1;
    }

    // Every call again, in order, onto another canvas.
    void playTo (Canvas&) const;
    // ...each colour and picture at this opacity (a drag's picture, 0197 layer 6).
    void playTo (Canvas&, float opacity) const;
    void clear() { calls.clear(); paths.clear(); texts.clear(); pictures.clear(); }
    size_t size() const { return calls.size(); }

    // The canvas whose textWidth this list asks (it can't measure by itself).
    Canvas* measurer = nullptr;

    struct KeptPath { Path path; Stroke stroke; };
    struct KeptText { String text; int justify = 0; int extra = 0; float minScale = 0; };
    std::vector<Call> calls;
    std::vector<KeptPath> paths;
    std::vector<KeptText> texts;
    std::vector<PictureRef> pictures;

private:
    void add (Op op, Rect r, float c = 0, float t = 0) { calls.push_back ({ op, 0, { r.x, r.y, r.w, r.h, c, t } }); }
};
}
