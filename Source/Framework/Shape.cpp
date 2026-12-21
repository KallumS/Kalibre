// kf::draw::Shape: see Shape.h. The shapes are built from their points as Kalibre's
// views have always drawn them (a rounded corner a cubic with its handles at 0.45 of
// the corner, an ellipse four cubics with theirs at 0.55, an arc lines every 0.05
// radians); a curve is drawn as straight lines by halving it until each half is
// within 0.6 of a pixel (lines()).
#include "Shape.h"
#include "Maths.h"

#include <algorithm>
#include <cmath>

namespace kf::draw
{
//==============================================================================
// Building

void Shape::startNewSubPath (float x, float y) { data.push_back ({ move, x, y }); }

void Shape::lineTo (float x, float y)
{
    if (data.empty()) startNewSubPath (0, 0);
    data.push_back ({ line, x, y });
}

void Shape::quadraticTo (float x1, float y1, float x2, float y2)
{
    if (data.empty()) startNewSubPath (0, 0);
    data.push_back ({ quad, x1, y1, x2, y2 });
}

void Shape::cubicTo (float x1, float y1, float x2, float y2, float x3, float y3)
{
    if (data.empty()) startNewSubPath (0, 0);
    data.push_back ({ cubic, x1, y1, x2, y2, x3, y3 });
}

void Shape::closeSubPath()
{
    if (! data.empty() && data.back().kind != close) data.push_back ({ close });
}

bool Shape::isEmpty() const
{
    return std::none_of (data.begin(), data.end(), [] (const Element& e) { return e.kind == line || e.kind == quad || e.kind == cubic; });
}

bool Shape::curved() const
{
    return std::any_of (data.begin(), data.end(), [] (const Element& e) { return e.kind == quad || e.kind == cubic; });
}

// From the bottom left corner, up, across and down; a negative size turned round.
void Shape::addRectangle (float x, float y, float w, float h)
{
    const auto left = w < 0 ? x + w : x, right = w < 0 ? x : x + w;
    const auto top = h < 0 ? y + h : y, bottom = h < 0 ? y : y + h;
    data.push_back ({ move, left, bottom });
    data.push_back ({ line, left, top });
    data.push_back ({ line, right, top });
    data.push_back ({ line, right, bottom });
    data.push_back ({ close });
}

// Clockwise from the top of the left side, each corner a cubic; no corner bigger than
// half the side.
void Shape::addRoundedRectangle (float x, float y, float w, float h, float corner)
{
    const float cx = std::min (corner, w * 0.5f), cy = std::min (corner, h * 0.5f);
    const auto hx = cx * 0.45f, hy = cy * 0.45f;   // the handles
    const auto right = x + w, bottom = y + h;
    startNewSubPath (x, y + cy);
    cubicTo (x, y + hy, x + hx, y, x + cx, y);
    lineTo (right - cx, y);
    cubicTo (right - hx, y, right, y + hy, right, y + cy);
    lineTo (right, bottom - cy);
    cubicTo (right, bottom - hy, right - hx, bottom, right - cx, bottom);
    lineTo (x + cx, bottom);
    cubicTo (x + hx, bottom, x, bottom - hy, x, bottom - cy);
    closeSubPath();
}

void Shape::addTriangle (float x1, float y1, float x2, float y2, float x3, float y3)
{
    startNewSubPath (x1, y1);
    lineTo (x2, y2);
    lineTo (x3, y3);
    closeSubPath();
}

// Clockwise from the top, a cubic to each quarter.
void Shape::addEllipse (float x, float y, float w, float h)
{
    const auto rx = w * 0.5f, hx = rx * 0.55f, ry = h * 0.5f, hy = ry * 0.55f;
    const auto cx = x + rx, cy = y + ry;
    startNewSubPath (cx, cy - ry);
    cubicTo (cx + hx, cy - ry, cx + rx, cy - hy, cx + rx, cy);
    cubicTo (cx + rx, cy + hy, cx + hx, cy + ry, cx, cy + ry);
    cubicTo (cx - hx, cy + ry, cx - rx, cy + hy, cx - rx, cy);
    cubicTo (cx - rx, cy - hy, cx - hx, cy - ry, cx, cy - ry);
    closeSubPath();
}

// Lines every 0.05 radians from one angle towards the other (the first a step on where
// the arc starts a sub-path of its own), then one to the last angle exactly.
void Shape::addCentredArc (float centreX, float centreY, float radiusX, float radiusY, float fromRadians, float toRadians, bool startAsNewSubPath)
{
    if (! (radiusX > 0.0f && radiusY > 0.0f)) return;
    const Point centre (centreX, centreY);
    const auto at = [&] (float angle) { return centre.getPointOnCircumference (radiusX, radiusY, angle); };
    const float step = fromRadians < toRadians ? 0.05f : -0.05f;
    const auto before = [&] (float angle) { return step > 0 ? angle < toRadians : angle > toRadians; };

    auto angle = fromRadians;
    if (startAsNewSubPath)
    {
        startNewSubPath (at (angle));
        angle += step;
    }
    for (; before (angle); angle += step) lineTo (at (angle));
    lineTo (at (toRadians));
}

void Shape::addArc (float x, float y, float w, float h, float fromRadians, float toRadians, bool startAsNewSubPath)
{
    const auto rx = w / 2.0f, ry = h / 2.0f;
    addCentredArc (x + rx, y + ry, rx, ry, fromRadians, toRadians, startAsNewSubPath);
}

// The outer arc; then, with a hole, the inner arc back (a whole circle's hole a sub-path of
// its own), or without one, a line to the centre.
void Shape::addPieSegment (Rect b, float fromRadians, float toRadians, float inner)
{
    auto rx = b.w * 0.5f, ry = b.h * 0.5f;
    const Point centre (b.x + rx, b.y + ry);
    startNewSubPath (centre.getPointOnCircumference (rx, ry, fromRadians));
    addArc (b.x, b.y, b.w, b.h, fromRadians, toRadians);

    const bool wholeCircle = std::abs (fromRadians - toRadians) > 3.14159265358979323846f * 1.999f;
    if (wholeCircle) closeSubPath();
    if (inner > 0)
    {
        rx *= inner;
        ry *= inner;
        if (wholeCircle) startNewSubPath (centre.getPointOnCircumference (rx, ry, toRadians));
        addArc (centre.x - rx, centre.y - ry, rx * 2.0f, ry * 2.0f, toRadians, fromRadians);
    }
    else if (! wholeCircle)
        lineTo (centre);
    closeSubPath();
}

namespace
{
// The point `distance` along a line from its start and `side` to its left, worked in
// doubles.
Point along (Line l, float distance, float side)
{
    const auto dx = l.end.x - l.start.x, dy = l.end.y - l.start.y;
    const auto length = std::hypot ((double) dx, (double) dy);
    if (length <= 0) return l.start;
    return { l.start.x + static_cast<float> ((dx * distance - dy * side) / length),
             l.start.y + static_cast<float> ((dy * distance + dx * side) / length) };
}
} // namespace

// The shaft from the line's start, then the head to its end (no longer than 0.8 of the line).
void Shape::addArrow (Line l, float lineThickness, float arrowheadWidth, float arrowheadLength)
{
    const Line back (l.end, l.start);
    const auto shaft = lineThickness * 0.5f, head = arrowheadWidth * 0.5f;
    const auto headLength = std::min (arrowheadLength, 0.8f * l.getLength());
    startNewSubPath (along (l, 0, shaft));
    lineTo (along (l, 0, -shaft));
    lineTo (along (back, headLength, shaft));
    lineTo (along (back, headLength, head));
    lineTo (l.end);
    lineTo (along (back, headLength, -head));
    lineTo (along (back, headLength, -shaft));
    closeSubPath();
}

// Each point on the outer circle, the dip between it and the next on the inner.
void Shape::addStar (Point centre, int numberOfPoints, float innerRadius, float outerRadius, float startAngle)
{
    if (numberOfPoints <= 1) return;
    const auto between = 6.28318530717958647692f / (float) numberOfPoints;
    for (int i = 0; i < numberOfPoints; ++i)
    {
        const auto angle = startAngle + (float) i * between;
        const auto tip = centre.getPointOnCircumference (outerRadius, angle);
        if (i == 0) startNewSubPath (tip);
        else lineTo (tip);
        lineTo (centre.getPointOnCircumference (innerRadius, angle + between * 0.5f));
    }
    closeSubPath();
}

//==============================================================================
// Moving and measuring

namespace
{
// Each of an element's points, given to `fn`.
template <typename Element, typename Fn>
void eachPoint (Element& e, int quadKind, int cubicKind, Fn&& fn)
{
    fn (e.x1, e.y1);
    if (e.kind == quadKind || e.kind == cubicKind) fn (e.x2, e.y2);
    if (e.kind == cubicKind) fn (e.x3, e.y3);
}
} // namespace

void Shape::applyTransform (const Affine& t)
{
    for (auto& e : data)
        if (e.kind != close) eachPoint (e, quad, cubic, [&] (float& x, float& y) { t.apply (x, y); });
}

Rect Shape::bounds() const
{
    bool any = false;
    float xMin = 0, xMax = 0, yMin = 0, yMax = 0;
    const auto take = [&] (float x, float y)
    {
        if (! any) { xMin = xMax = x; yMin = yMax = y; any = true; return; }
        if (x < xMin) xMin = x; else if (x > xMax) xMax = x;
        if (y < yMin) yMin = y; else if (y > yMax) yMax = y;
    };
    for (auto& e : data)
        if (e.kind != close) eachPoint (e, quad, cubic, take);
    return { xMin, yMin, xMax - xMin, yMax - yMin };
}

// Kept in proportion: as big as fits, placed by `justify` (centred by default), moved by
// its centre. Otherwise stretched to fill.
Affine Shape::transformToFit (Rect into, bool preserveProportions, int justify) const
{
    const auto b = bounds();
    if (! preserveProportions)
        return Affine::translation (-b.x, -b.y).scaled (into.w / b.w, into.h / b.h).translated (into.x, into.y);
    if (into.w <= 0 || into.h <= 0 || b.w <= 0 || b.h <= 0) return {};

    const auto ratio = b.h / b.w;
    const bool taller = ratio > into.h / into.w;
    const auto w = taller ? into.h / ratio : into.w;
    const auto h = taller ? into.h : into.w * ratio;
    // Where its centre goes along one side: at its start, its end, or the middle.
    const auto centreAlong = [] (float from, float room, float size, bool atStart, bool atEnd)
    {
        return from + (atStart ? size * 0.5f : atEnd ? room - size * 0.5f : room * 0.5f);
    };
    const auto cx = centreAlong (into.x, into.w, w, (justify & left) != 0, (justify & right) != 0);
    const auto cy = centreAlong (into.y, into.h, h, (justify & top) != 0, (justify & bottom) != 0);
    return Affine::translation (b.w * -0.5f - b.x, b.h * -0.5f - b.y).scaled (w / b.w, h / b.h).translated (cx, cy);
}

//==============================================================================
// Drawing as lines

namespace
{
// Curves halved until each piece is near enough a line, the lines put into a path: a new
// piece at each sub-path's first line and after one closes. Where a sub-path's last line
// ends where it started and a close follows, that line closes it; otherwise the close
// draws a line back.
class Flattener
{
public:
    explicit Flattener (Path& p) : out (p) {}

    void moveTo (float x, float y)
    {
        linesInSubPath = 0;
        atX = startX = x;
        atY = startY = y;
    }

    // A straight line; `closeFollows` where it's its element's last and a close comes next.
    void straight (float x, float y, bool closeFollows)
    {
        ++linesInSubPath;
        put (x, y, closeFollows && kf::approximatelyEqual (x, startX) && kf::approximatelyEqual (y, startY));
    }

    void close()
    {
        if (! kf::approximatelyEqual (atX, startX) || ! kf::approximatelyEqual (atY, startY))
            put (startX, startY, true);
    }

    // From where the pen is, by (x2, y2), to (x3, y3). Halved where its middle is further
    // than the tolerance from its handle and halving still moves it; else two lines, to
    // its middle and its end.
    void quad (float x2, float y2, float x3, float y3, bool closeFollows)
    {
        const float x1 = atX, y1 = atY;
        const auto m1x = (x1 + x2) * 0.5f, m1y = (y1 + y2) * 0.5f;
        const auto m2x = (x2 + x3) * 0.5f, m2y = (y2 + y3) * 0.5f;
        const auto m3x = (m1x + m2x) * 0.5f, m3y = (m1y + m2y) * 0.5f;
        const auto errorX = m3x - x2, errorY = m3y - y2;
        const bool outside = errorX * errorX + errorY * errorY > toleranceSquared;
        const bool divisible = (! same (m3x, m1x) && ! same (m3x, m2x)) || (! same (m3y, m1y) && ! same (m3y, m2y));
        if (outside && divisible)
        {
            quad (m1x, m1y, m3x, m3y, false);
            quad (m2x, m2y, x3, y3, closeFollows);
            return;
        }
        straight (m3x, m3y, false);
        straight (x3, y3, closeFollows);
    }

    // From where the pen is, by (x2, y2) and (x3, y3), to (x4, y4). Halved where either
    // quarter point is further than the tolerance from its handle and halving still moves
    // it; else three lines, by the two quarter points.
    void cubic (float x2, float y2, float x3, float y3, float x4, float y4, bool closeFollows)
    {
        const float x1 = atX, y1 = atY;
        const auto m1x = (x1 + x2) * 0.5f, m1y = (y1 + y2) * 0.5f;
        const auto m2x = (x3 + x2) * 0.5f, m2y = (y3 + y2) * 0.5f;
        const auto m3x = (x3 + x4) * 0.5f, m3y = (y3 + y4) * 0.5f;
        const auto m4x = (m1x + m2x) * 0.5f, m4y = (m1y + m2y) * 0.5f;
        const auto m5x = (m3x + m2x) * 0.5f, m5y = (m3y + m2y) * 0.5f;
        const auto e1x = m4x - x2, e1y = m4y - y2, e2x = m5x - x3, e2y = m5y - y3;
        const bool outside = e1x * e1x + e1y * e1y > toleranceSquared || e2x * e2x + e2y * e2y > toleranceSquared;
        const bool divisible = (! same (m4x, m1x) && ! same (m4x, m2x)) || (! same (m4y, m1y) && ! same (m4y, m2y))
                            || (! same (m5x, m3x) && ! same (m5x, m2x)) || (! same (m5y, m3y) && ! same (m5y, m2y));
        if (outside && divisible)
        {
            cubic (m1x, m1y, m4x, m4y, (m4x + m5x) * 0.5f, (m4y + m5y) * 0.5f, false);
            cubic (m5x, m5y, m3x, m3y, x4, y4, closeFollows);
            return;
        }
        straight (m4x, m4y, false);
        straight (m5x, m5y, false);
        straight (x4, y4, closeFollows);
    }

private:
    static constexpr float toleranceSquared = 0.6f * 0.6f;
    static bool same (float a, float b) { return kf::approximatelyEqual (a, b); }

    void put (float x, float y, bool closes)
    {
        if (newPiece || linesInSubPath == 1) out.moveTo (atX, atY);
        newPiece = false;
        out.lineTo (x, y);
        if (closes)
        {
            out.close();
            newPiece = true;
        }
        atX = x;
        atY = y;
    }

    Path& out;
    float atX = 0, atY = 0, startX = 0, startY = 0;
    int linesInSubPath = 0;   // the closing line back not counted
    bool newPiece = true;
};
} // namespace

Path Shape::lines() const
{
    if (curved()) return flattened();
    Path out;
    for (auto& e : data)
    {
        if (e.kind == move) out.moveTo (e.x1, e.y1);
        else if (e.kind == line) out.lineTo (e.x1, e.y1);
        else if (e.kind == close) out.close();
    }
    return out;
}

Path Shape::flattened() const
{
    Path flat;
    Flattener f (flat);
    for (size_t i = 0; i < data.size(); ++i)
    {
        const auto& e = data[i];
        const bool closeFollows = i + 1 < data.size() && data[i + 1].kind == close;
        switch (e.kind)
        {
            case move:  f.moveTo (e.x1, e.y1); break;
            case line:  f.straight (e.x1, e.y1, closeFollows); break;
            case quad:  f.quad (e.x1, e.y1, e.x2, e.y2, closeFollows); break;
            case cubic: f.cubic (e.x1, e.y1, e.x2, e.y2, e.x3, e.y3, closeFollows); break;
            case close: f.close(); break;
        }
    }
    return flat;
}
} // namespace kf::draw
