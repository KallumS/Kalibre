// kf::gpu: a kf::draw::List drawn by the graphics card (stage 5, layers 3 to 5,
// decision 0196). docs/framework/gpu.md.
//
// A Batch turns a list's calls into what every graphics card draws the same
// way: shapes (one quad each, their edges smoothed by the card from the shape's
// own distance, as Core Graphics smooths them by area), filled paths (cut out
// with the stencil, then covered), and pictures (text, made once by the system
// and kept). A Renderer draws a batch into pixels: Metal on the Mac (layer 3),
// Direct3D on Windows (4), OpenGL on Linux (5). No JUCE here.

#pragma once

#include "Draw.h"

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace kf::gpu
{
// Premultiplied BGRA pixels, as JUCE's ARGB images keep them in memory.
struct Pixels
{
    int width = 0, height = 0;
    std::vector<uint32_t> data;
    uint64_t id = 0;   // set when a batch keeps it: a renderer keeps its copy on the card by it
    bool empty() const { return width <= 0 || height <= 0; }
};

// One shape: a quad the card colours by how much of each pixel the shape covers.
struct Shape
{
    enum Kind : uint32_t { Rect = 0, RoundedFill = 1, RoundedStroke = 2, EllipseFill = 3, EllipseStroke = 4, Segment = 5, Picture = 6 };
    float quad[4];       // where it's drawn, in pixels: x0, y0, x1, y1 (the shape plus a pixel round it)
    float shape[4];      // the shape itself: a rectangle's x0, y0, x1, y1; a segment's two ends
    float colour[4];     // premultiplied red, green, blue, alpha (0 to 1)
    float corner = 0;    // a rounded rectangle's corner
    float thickness = 0; // an outline's, or a segment's
    uint32_t kind = Rect;
    uint32_t picture = 0; // which picture, for Picture
};

// What the card does next, in order.
struct Step
{
    enum Kind { Shapes, PathFill } kind = Shapes;
    int scissor[4] {};        // where drawing may go, in pixels: x, y, width, height
    uint32_t first = 0, count = 0;   // shapes, or the path's triangles' points
    float cover[4] {};        // a path's bounds, to cover where its stencil is set
    float colour[4] {};       // a path's colour
    uint32_t picture = 0;     // the shapes' picture, 1 on (0: shapes without one)
};

// Text as the system draws it: made once by the Batch's text maker, kept by its key.
struct TextItem
{
    kf::String text;
    kf::draw::Font font;
    uint32_t argb = 0;
    float boxWidth = 0, boxHeight = 0;   // in points
    float offsetX = 0, offsetY = 0;      // the box's place within its first pixel
    int justify = 0, maxLines = 1;
    bool fitted = false, ellipsis = true;
    float minScale = 0, scale = 1;
    std::string key() const;
};

class Batch : public kf::draw::Canvas
{
public:
    // scale: pixels a point; width and height: the picture's, in pixels.
    Batch (int width, int height, float scale);

    // Makes a text item's pixels (the system's own text drawing); the picture
    // covers the box grown by `margin` points all round. Kept between frames by key.
    using TextMaker = std::function<Pixels (const TextItem&, float margin)>;
    TextMaker makeText;
    static constexpr float textMargin = 4.0f;

    void setColour (kf::draw::Colour) override;
    void setFont (kf::draw::Font f) override { state.back().font = f; }
    void fillAll() override;
    void fillRect (kf::draw::Rect) override;
    void drawRect (kf::draw::Rect, float thickness) override;
    void fillRoundedRect (kf::draw::Rect, float corner) override;
    void drawRoundedRect (kf::draw::Rect, float corner, float thickness) override;
    void fillEllipse (kf::draw::Rect) override;
    void drawEllipse (kf::draw::Rect, float thickness) override;
    void drawLine (kf::draw::Point, kf::draw::Point, float thickness) override;
    void fillPath (const kf::draw::Path&) override;
    void strokePath (const kf::draw::Path&, kf::draw::Stroke) override;
    void drawText (const kf::String&, kf::draw::Rect, int justify, bool ellipsis) override;
    void drawFittedText (const kf::String&, kf::draw::Rect, int justify, int maxLines, float minScale) override;
    void save() override { state.push_back (state.back()); }
    void restore() override { if (state.size() > 1) state.pop_back(); }
    void clipTo (kf::draw::Rect) override;
    float textWidth (const kf::String&, kf::draw::Font) override { return 0; }
    // Drawn as the card draws text, its own pixels one for one: a picture at
    // another size or opacity is made so once (smoothed) and kept, as text is.
    void drawPicture (const kf::draw::PictureRef&, kf::draw::Rect, float opacity) override;

    // Ready for a renderer: the calls since the last clear().
    std::vector<Shape> shapes;
    std::vector<float> pathPoints;   // x, y pairs, in pixels: triangles fanned from each piece's first point
    std::vector<Step> steps;
    // The pictures this frame uses, by number (Shape::picture).
    std::vector<const Pixels*> pictures;

    int width, height;
    float scale;

    // Starts a new frame; the pictures made are kept.
    void clear();
    // Pictures not used for this many frames are let go.
    void forgetUnused (int frames = 120);

private:
    struct State
    {
        float colour[4] { 0, 0, 0, 1 };
        kf::draw::Font font;
        int clip[4];   // x0, y0, x1, y1, in pixels
    };
    std::vector<State> state;
    void addShape (Shape s);
    void segment (kf::draw::Point a, kf::draw::Point b, float thickness, bool squareEnds);
    void text (TextItem, kf::draw::Rect box);
    void place (const Pixels&, float x, float y);
    struct Kept { Pixels pixels; uint32_t lastFrame = 0; };
    std::map<std::string, Kept> kept;
    std::map<const Pixels*, uint32_t> pictureIndex;
    uint32_t frame = 0;
};

// Draws a batch into pixels, on the graphics card.
class Renderer
{
public:
    virtual ~Renderer() = default;
    // Into `out` (premultiplied BGRA, width x height), cleared to transparent first.
    virtual bool render (const Batch&, Pixels& out) = 0;
    virtual const char* name() const = 0;
    // False where the "card" is the system drawing in software (Windows' WARP, on
    // a computer without one): right for the tests, slower than JUCE for the app.
    virtual bool onCard() const { return true; }
};

// This system's renderer, or nullptr where there's no graphics card to draw with.
std::unique_ptr<Renderer> makeRenderer();
// OpenGL's (layer 5): Linux's own; the Mac's too, for its tests; nullptr on Windows.
std::unique_ptr<Renderer> makeOpenGLRenderer();
}
