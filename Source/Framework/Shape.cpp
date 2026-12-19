// kf::draw::Shape: see Shape.h. JUCE's Path's calls (juce_Path.cpp) and its
// PathFlatteningIterator (juce_PathIterator.cpp), ported for the views' shapes.
#include "Shape.h"
#include "Maths.h"

#include <algorithm>
#include <cmath>

namespace kf::draw
{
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
    if (! (data.empty() || data.back().kind == close)) data.push_back ({ close });
}

bool Shape::isEmpty() const
{
    for (auto& e : data)
        if (e.kind == line || e.kind == quad || e.kind == cubic) return false;
    return true;
}

bool Shape::curved() const
{
    for (auto& e : data)
        if (e.kind == quad || e.kind == cubic) return true;
    return false;
}

void Shape::addRectangle (float x, float y, float w, float h)
{
    auto x1 = x, y1 = y, x2 = x + w, y2 = y + h;
    if (w < 0) std::swap (x1, x2);
    if (h < 0) std::swap (y1, y2);
    data.push_back ({ move, x1, y2 });
    data.push_back ({ line, x1, y1 });
    data.push_back ({ line, x2, y1 });
    data.push_back ({ line, x2, y2 });
    data.push_back ({ close });
}

void Shape::addRoundedRectangle (float x, float y, float w, float h, float corner)
{
    const float csx = std::min (corner, w * 0.5f), csy = std::min (corner, h * 0.5f);
    const auto cs45x = csx * 0.45f, cs45y = csy * 0.45f;
    const auto x2 = x + w, y2 = y + h;
    startNewSubPath (x, y + csy);
    cubicTo (x, y + cs45y, x + cs45x, y, x + csx, y);
    lineTo (x2 - csx, y);
    cubicTo (x2 - cs45x, y, x2, y + cs45y, x2, y + csy);
    lineTo (x2, y2 - csy);
    cubicTo (x2, y2 - cs45y, x2 - cs45x, y2, x2 - csx, y2);
    lineTo (x + csx, y2);
    cubicTo (x + cs45x, y2, x, y2 - cs45y, x, y2 - csy);
    closeSubPath();
}

void Shape::addTriangle (float x1, float y1, float x2, float y2, float x3, float y3)
{
    startNewSubPath (x1, y1);
    lineTo (x2, y2);
    lineTo (x3, y3);
    closeSubPath();
}

void Shape::addEllipse (float x, float y, float w, float h)
{
    const auto hw = w * 0.5f, hw55 = hw * 0.55f, hh = h * 0.5f, hh55 = hh * 0.55f;
    const auto cx = x + hw, cy = y + hh;
    startNewSubPath (cx, cy - hh);
    cubicTo (cx + hw55, cy - hh, cx + hw, cy - hh55, cx + hw, cy);
    cubicTo (cx + hw, cy + hh55, cx + hw55, cy + hh, cx, cy + hh);
    cubicTo (cx - hw55, cy + hh, cx - hw, cy + hh55, cx - hw, cy);
    cubicTo (cx - hw, cy - hh55, cx - hw55, cy - hh, cx, cy - hh);
    closeSubPath();
}

void Shape::addCentredArc (float centreX, float centreY, float radiusX, float radiusY, float fromRadians, float toRadians, bool startAsNewSubPath)
{
    if (! (radiusX > 0.0f && radiusY > 0.0f)) return;
    const Point centre (centreX, centreY);
    const float step = 0.05f;   // JUCE's ellipseAngularIncrement
    auto angle = fromRadians;
    if (startAsNewSubPath) startNewSubPath (centre.getPointOnCircumference (radiusX, radiusY, angle));
    if (fromRadians < toRadians)
    {
        if (startAsNewSubPath) angle += step;
        while (angle < toRadians)
        {
            lineTo (centre.getPointOnCircumference (radiusX, radiusY, angle));
            angle += step;
        }
    }
    else
    {
        if (startAsNewSubPath) angle -= step;
        while (angle > toRadians)
        {
            lineTo (centre.getPointOnCircumference (radiusX, radiusY, angle));
            angle -= step;
        }
    }
    lineTo (centre.getPointOnCircumference (radiusX, radiusY, toRadians));
}

void Shape::addArc (float x, float y, float w, float h, float fromRadians, float toRadians, bool startAsNewSubPath)
{
    const auto rx = w / 2.0f, ry = h / 2.0f;
    addCentredArc (x + rx, y + ry, rx, ry, fromRadians, toRadians, startAsNewSubPath);
}

void Shape::addPieSegment (Rect b, float fromRadians, float toRadians, float inner)
{
    auto radiusX = b.w * 0.5f, radiusY = b.h * 0.5f;
    const Point centre (b.x + radiusX, b.y + radiusY);
    startNewSubPath (centre.getPointOnCircumference (radiusX, radiusY, fromRadians));
    addArc (b.x, b.y, b.w, b.h, fromRadians, toRadians);
    if (std::abs (fromRadians - toRadians) > 3.14159265358979323846f * 1.999f)
    {
        closeSubPath();
        if (inner > 0)
        {
            radiusX *= inner;
            radiusY *= inner;
            startNewSubPath (centre.getPointOnCircumference (radiusX, radiusY, toRadians));
            addArc (centre.x - radiusX, centre.y - radiusY, radiusX * 2.0f, radiusY * 2.0f, toRadians, fromRadians);
        }
    }
    else
    {
        if (inner > 0)
        {
            radiusX *= inner;
            radiusY *= inner;
            addArc (centre.x - radiusX, centre.y - radiusY, radiusX * 2.0f, radiusY * 2.0f, toRadians, fromRadians);
        }
        else
            lineTo (centre);
    }
    closeSubPath();
}

namespace
{
// JUCE's Line::getPointAlongLine (along, to the side).
Point along (Line l, float distanceFromStart, float perpendicular)
{
    const auto dx = l.end.x - l.start.x, dy = l.end.y - l.start.y;
    const auto length = std::hypot ((double) dx, (double) dy);
    if (length <= 0) return l.start;
    return { l.start.x + static_cast<float> ((dx * distanceFromStart - dy * perpendicular) / length),
             l.start.y + static_cast<float> ((dy * distanceFromStart + dx * perpendicular) / length) };
}
} // namespace

void Shape::addArrow (Line l, float lineThickness, float arrowheadWidth, float arrowheadLength)
{
    const Line reversed (l.end, l.start);
    lineThickness *= 0.5f;
    arrowheadWidth *= 0.5f;
    arrowheadLength = std::min (arrowheadLength, 0.8f * l.getLength());
    startNewSubPath (along (l, 0, lineThickness));
    lineTo (along (l, 0, -lineThickness));
    lineTo (along (reversed, arrowheadLength, lineThickness));
    lineTo (along (reversed, arrowheadLength, arrowheadWidth));
    lineTo (l.end);
    lineTo (along (reversed, arrowheadLength, -arrowheadWidth));
    lineTo (along (reversed, arrowheadLength, -lineThickness));
    closeSubPath();
}

void Shape::addStar (Point centre, int numberOfPoints, float innerRadius, float outerRadius, float startAngle)
{
    if (numberOfPoints <= 1) return;
    const auto between = 6.28318530717958647692f / (float) numberOfPoints;
    for (int i = 0; i < numberOfPoints; ++i)
    {
        const auto angle = startAngle + (float) i * between;
        const auto p = centre.getPointOnCircumference (outerRadius, angle);
        if (i == 0) startNewSubPath (p);
        else lineTo (p);
        lineTo (centre.getPointOnCircumference (innerRadius, angle + between * 0.5f));
    }
    closeSubPath();
}

void Shape::applyTransform (const Affine& t)
{
    for (auto& e : data)
    {
        if (e.kind == close) continue;
        t.apply (e.x1, e.y1);
        if (e.kind == quad || e.kind == cubic) t.apply (e.x2, e.y2);
        if (e.kind == cubic) t.apply (e.x3, e.y3);
    }
}

Rect Shape::bounds() const
{
    bool first = true;
    float xMin = 0, xMax = 0, yMin = 0, yMax = 0;
    auto extend = [&] (float x, float y)
    {
        if (first) { xMin = xMax = x; yMin = yMax = y; first = false; return; }
        if (x < xMin) xMin = x; else if (x > xMax) xMax = x;
        if (y < yMin) yMin = y; else if (y > yMax) yMax = y;
    };
    for (auto& e : data)
    {
        if (e.kind == close) continue;
        extend (e.x1, e.y1);
        if (e.kind == quad || e.kind == cubic) extend (e.x2, e.y2);
        if (e.kind == cubic) extend (e.x3, e.y3);
    }
    return { xMin, yMin, xMax - xMin, yMax - yMin };
}

Affine Shape::transformToFit (Rect into, bool preserveProportions, int justify) const
{
    const auto b = bounds();
    const auto x = into.x, y = into.y, w = into.w, h = into.h;
    if (preserveProportions)
    {
        if (w <= 0 || h <= 0 || b.w <= 0 || b.h <= 0) return {};
        float newW, newH;
        const auto srcRatio = b.h / b.w;
        if (srcRatio > h / w) { newW = h / srcRatio; newH = h; }
        else { newW = w; newH = w * srcRatio; }
        auto newXCentre = x, newYCentre = y;
        if ((justify & left) != 0) newXCentre += newW * 0.5f;
        else if ((justify & right) != 0) newXCentre += w - newW * 0.5f;
        else newXCentre += w * 0.5f;
        if ((justify & top) != 0) newYCentre += newH * 0.5f;
        else if ((justify & bottom) != 0) newYCentre += h - newH * 0.5f;
        else newYCentre += h * 0.5f;
        return Affine::translation (b.w * -0.5f - b.x, b.h * -0.5f - b.y).scaled (newW / b.w, newH / b.h).translated (newXCentre, newYCentre);
    }
    return Affine::translation (-b.x, -b.y).scaled (w / b.w, h / b.h).translated (x, y);
}

Path Shape::lines() const
{
    if (curved()) return flattened();
    // JUCE's Path::Iterator, as Kalibre's Pen read a JUCE path of lines.
    Path out;
    for (auto& e : data)
    {
        if (e.kind == move) out.moveTo (e.x1, e.y1);
        else if (e.kind == line) out.lineTo (e.x1, e.y1);
        else if (e.kind == close) out.close();
    }
    return out;
}

// JUCE's PathFlatteningIterator with no transform and its tolerance for measuring
// (0.6), each line it gives put into a path as Kalibre's Pen put them: a new piece
// at a sub-path's first line and after one closes.
Path Shape::flattened() const
{
    const float toleranceSquared = 0.6f * 0.6f;
    Path flat;
    bool first = true;
    float x1 = 0, y1 = 0, x2 = 0, y2 = 0, closeX = 0, closeY = 0;
    int subPathIndex = -1;
    std::vector<float> stack;   // as JUCE's: pushed in reverse, a kind last
    size_t source = 0;
    auto emit = [&] (bool closes)
    {
        if (first || subPathIndex == 0) flat.moveTo (x1, y1);
        first = false;
        flat.lineTo (x2, y2);
        if (closes) { flat.close(); first = true; }
    };
    for (;;)
    {
        x1 = x2;
        y1 = y2;
        float x3 = 0, y3 = 0, x4 = 0, y4 = 0;
        int kind = 0;
        bool found = false;
        for (;;)
        {
            if (stack.empty())
            {
                if (source == data.size()) break;
                const auto& e = data[source++];
                kind = e.kind;
                if (kind != close)
                {
                    x2 = e.x1; y2 = e.y1;
                    if (kind == quad) { x3 = e.x2; y3 = e.y2; }
                    else if (kind == cubic) { x3 = e.x2; y3 = e.y2; x4 = e.x3; y4 = e.y3; }
                }
            }
            else
            {
                kind = (int) stack.back(); stack.pop_back();
                if (kind != close)
                {
                    x2 = stack.back(); stack.pop_back();
                    y2 = stack.back(); stack.pop_back();
                    if (kind == quad) { x3 = stack.back(); stack.pop_back(); y3 = stack.back(); stack.pop_back(); }
                    else if (kind == cubic)
                    {
                        x3 = stack.back(); stack.pop_back(); y3 = stack.back(); stack.pop_back();
                        x4 = stack.back(); stack.pop_back(); y4 = stack.back(); stack.pop_back();
                    }
                }
            }
            if (kind == line)
            {
                ++subPathIndex;
                const bool closes = stack.empty() && source != data.size() && data[source].kind == close
                                    && kf::approximatelyEqual (x2, closeX) && kf::approximatelyEqual (y2, closeY);
                emit (closes);
                found = true;
                break;
            }
            auto push = [&] (std::initializer_list<float> values) { for (auto v : values) stack.push_back (v); };
            if (kind == quad)
            {
                const auto m1x = (x1 + x2) * 0.5f, m1y = (y1 + y2) * 0.5f;
                const auto m2x = (x2 + x3) * 0.5f, m2y = (y2 + y3) * 0.5f;
                const auto m3x = (m1x + m2x) * 0.5f, m3y = (m1y + m2y) * 0.5f;
                const auto errorX = m3x - x2, errorY = m3y - y2;
                const bool outside = errorX * errorX + errorY * errorY > toleranceSquared;
                const bool divisible = (! kf::approximatelyEqual (m3x, m1x) && ! kf::approximatelyEqual (m3x, m2x))
                                       || (! kf::approximatelyEqual (m3y, m1y) && ! kf::approximatelyEqual (m3y, m2y));
                if (outside && divisible)
                    push ({ y3, x3, m2y, m2x, (float) quad, m3y, m3x, m1y, m1x, (float) quad });
                else
                    push ({ y3, x3, (float) line, m3y, m3x, (float) line });
            }
            else if (kind == cubic)
            {
                const auto m1x = (x1 + x2) * 0.5f, m1y = (y1 + y2) * 0.5f;
                const auto m2x = (x3 + x2) * 0.5f, m2y = (y3 + y2) * 0.5f;
                const auto m3x = (x3 + x4) * 0.5f, m3y = (y3 + y4) * 0.5f;
                const auto m4x = (m1x + m2x) * 0.5f, m4y = (m1y + m2y) * 0.5f;
                const auto m5x = (m3x + m2x) * 0.5f, m5y = (m3y + m2y) * 0.5f;
                const auto e1x = m4x - x2, e1y = m4y - y2, e2x = m5x - x3, e2y = m5y - y3;
                const bool outside = e1x * e1x + e1y * e1y > toleranceSquared || e2x * e2x + e2y * e2y > toleranceSquared;
                const bool divisible = (! kf::approximatelyEqual (m4x, m1x) && ! kf::approximatelyEqual (m4x, m2x))
                                       || (! kf::approximatelyEqual (m4y, m1y) && ! kf::approximatelyEqual (m4y, m2y))
                                       || (! kf::approximatelyEqual (m5x, m3x) && ! kf::approximatelyEqual (m5x, m2x))
                                       || (! kf::approximatelyEqual (m5y, m3y) && ! kf::approximatelyEqual (m5y, m2y));
                if (outside && divisible)
                    push ({ y4, x4, m3y, m3x, m5y, m5x, (float) cubic, (m4y + m5y) * 0.5f, (m4x + m5x) * 0.5f, m4y, m4x, m1y, m1x, (float) cubic });
                else
                    push ({ y4, x4, (float) line, m5y, m5x, (float) line, m4y, m4x, (float) line });
            }
            else if (kind == close)
            {
                if (! kf::approximatelyEqual (x2, closeX) || ! kf::approximatelyEqual (y2, closeY))
                {
                    x1 = x2; y1 = y2;
                    x2 = closeX; y2 = closeY;
                    emit (true);
                    found = true;
                    break;
                }
            }
            else   // a move
            {
                subPathIndex = -1;
                closeX = x1 = x2;
                closeY = y1 = y2;
            }
        }
        if (! found) break;
    }
    return flat;
}
} // namespace kf::draw
