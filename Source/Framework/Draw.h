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

#include "Text.h"

#include <cstdint>
#include <memory>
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
    // Its alpha times this, as JUCE's Colour::withMultipliedAlpha rounds it (halves to even, its roundToInt).
    Colour withMultipliedAlpha (float m) const
    {
        const float a = (float) alpha() / 255.0f * m;
        const uint32_t byte = a <= 0.0f ? 0u : a >= 1.0f ? 255u : (uint32_t) (int) std::nearbyint ((double) (a * 255.0f));
        return Colour ((argb & 0x00ffffffu) | (byte << 24));
    }
    bool operator== (const Colour&) const = default;
};

struct Point { float x = 0, y = 0; bool operator== (const Point&) const = default; };

struct Rect
{
    float x = 0, y = 0, w = 0, h = 0;
    float right() const { return x + w; }
    float bottom() const { return y + h; }
    bool empty() const { return w <= 0 || h <= 0; }
    bool overlaps (const Rect& o) const { return x < o.right() && o.x < right() && y < o.bottom() && o.y < bottom(); }
    bool operator== (const Rect&) const = default;
};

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
};

// How a path's outline is drawn (JUCE's PathStrokeType, its default joints and ends).
struct Stroke
{
    float thickness = 1.0f;
    enum class Joint { Mitered, Curved, Beveled } joint = Joint::Mitered;
    enum class End { Butt, Square, Rounded } end = End::Butt;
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
