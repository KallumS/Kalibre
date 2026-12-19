/*
    kf::draw::Shape (0199 layer 7, piece 6, step 11): a shape with curves, as JUCE's
    Path made them for the views (a star, a rounded rectangle, an ellipse, an arc, a
    pie's slice, an arrow, quadratic and cubic curves), moved and scaled as JUCE's
    applyTransform moved them, and drawn as Kalibre's views drew JUCE's: its lines as
    they are, and a shape with a curve cut into lines as JUCE's PathFlatteningIterator
    cut it (lines()). Held to JUCE's in Tests/App/TestOwnShapes.cpp.
    docs/framework/draw.md.
*/

#pragma once

#include "Draw.h"
#include "Maths.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace kf::draw
{
// JUCE's AffineTransform, its six numbers and its sums (a point at
// m00 x + m01 y + m02, m10 x + m11 y + m12, in floats as JUCE's).
struct Affine
{
    float m00 = 1, m01 = 0, m02 = 0, m10 = 0, m11 = 1, m12 = 0;
    static Affine scale (float sx, float sy) { return { sx, 0, 0, 0, sy, 0 }; }
    static Affine scale (float s) { return scale (s, s); }
    static Affine translation (float dx, float dy) { return { 1, 0, dx, 0, 1, dy }; }
    // JUCE's translated: the same, then moved.
    Affine translated (float dx, float dy) const { return { m00, m01, m02 + dx, m10, m11, m12 + dy }; }
    // JUCE's scaled: the same, then scaled from the origin.
    Affine scaled (float sx, float sy) const { return { sx * m00, sx * m01, sx * m02, sy * m10, sy * m11, sy * m12 }; }
    bool isIdentity() const { return m01 == 0 && m10 == 0 && m02 == 0 && m12 == 0 && m00 == 1 && m11 == 1; }
    void apply (float& x, float& y) const
    {
        const float oldX = x;
        x = m00 * oldX + m01 * y + m02;
        y = m10 * oldX + m11 * y + m12;
    }
    Point apply (Point p) const { apply (p.x, p.y); return p; }
};

class Shape
{
public:
    void startNewSubPath (float x, float y);
    void startNewSubPath (Point p) { startNewSubPath (p.x, p.y); }
    void lineTo (float x, float y);
    void lineTo (Point p) { lineTo (p.x, p.y); }
    void quadraticTo (float x1, float y1, float x2, float y2);
    void cubicTo (float x1, float y1, float x2, float y2, float x3, float y3);
    void closeSubPath();
    void clear() { data.clear(); }
    bool isEmpty() const;

    void addRectangle (float x, float y, float w, float h);
    void addRectangle (Rect r) { addRectangle (r.x, r.y, r.w, r.h); }
    void addRoundedRectangle (float x, float y, float w, float h, float corner);
    void addRoundedRectangle (Rect r, float corner) { addRoundedRectangle (r.x, r.y, r.w, r.h, corner); }
    void addTriangle (float x1, float y1, float x2, float y2, float x3, float y3);
    void addTriangle (Point a, Point b, Point c) { addTriangle (a.x, a.y, b.x, b.y, c.x, c.y); }
    void addEllipse (float x, float y, float w, float h);
    void addEllipse (Rect r) { addEllipse (r.x, r.y, r.w, r.h); }
    // JUCE's with no rotation of the ellipse (the only kind the views use).
    void addCentredArc (float centreX, float centreY, float radiusX, float radiusY, float fromRadians, float toRadians, bool startAsNewSubPath);
    void addArc (float x, float y, float w, float h, float fromRadians, float toRadians, bool startAsNewSubPath = false);
    void addPieSegment (Rect bounds, float fromRadians, float toRadians, float innerCircleProportionalSize);
    void addArrow (Line line, float lineThickness, float arrowheadWidth, float arrowheadLength);
    void addStar (Point centre, int numberOfPoints, float innerRadius, float outerRadius, float startAngle);

    void applyTransform (const Affine&);
    // JUCE's getBounds: every point it holds, a curve's control points too.
    Rect bounds() const;
    // JUCE's getTransformToScaleToFit and scaleToFit (justify: kf::draw::Justify's).
    Affine transformToFit (Rect into, bool preserveProportions, int justify = centred) const;
    void scaleToFit (Rect into, bool preserveProportions) { applyTransform (transformToFit (into, preserveProportions)); }

    // As Kalibre's views draw it: its lines kept as they are where it has no curve,
    // else all of it cut into lines as JUCE's PathFlatteningIterator cuts it (no
    // transform, JUCE's tolerance for measuring, 0.6).
    Path lines() const;

private:
    enum Kind : int { move, line, quad, cubic, close };
    struct Element { Kind kind; float x1 = 0, y1 = 0, x2 = 0, y2 = 0, x3 = 0, y3 = 0; };
    std::vector<Element> data;
    bool curved() const;
    Path flattened() const;
};

// Where one rectangle goes in another (JUCE's RectanglePlacement, its flags
// and its appliedTo, worked in doubles as JUCE's are).
struct Placement
{
    enum Flags { xLeft = 1, xRight = 2, xMid = 4, yTop = 8, yBottom = 16, yMid = 32, stretchToFit = 64,
                 fillDestination = 128, onlyReduceInSize = 256, onlyIncreaseInSize = 512,
                 doNotResize = onlyIncreaseInSize | onlyReduceInSize, centred = xMid | yMid };
    int flags = centred;
    Placement (int f = centred) : flags (f) {}

    Rect appliedTo (Rect source, Rect d) const
    {
        double x = source.x, y = source.y, w = source.w, h = source.h;
        const double dx = d.x, dy = d.y, dw = d.w, dh = d.h;
        if (kf::approximatelyEqual (w, 0.0) || kf::approximatelyEqual (h, 0.0)) return source;
        if ((flags & stretchToFit) != 0) { x = dx; y = dy; w = dw; h = dh; }
        else
        {
            double scale = (flags & fillDestination) != 0 ? std::max (dw / w, dh / h) : std::min (dw / w, dh / h);
            if ((flags & onlyReduceInSize) != 0) scale = std::min (scale, 1.0);
            if ((flags & onlyIncreaseInSize) != 0) scale = std::max (scale, 1.0);
            w *= scale;
            h *= scale;
            x = (flags & xLeft) != 0 ? dx : (flags & xRight) != 0 ? dx + dw - w : dx + (dw - w) * 0.5;
            y = (flags & yTop) != 0 ? dy : (flags & yBottom) != 0 ? dy + dh - h : dy + (dh - h) * 0.5;
        }
        return { (float) x, (float) y, (float) w, (float) h };
    }
};
} // namespace kf::draw
