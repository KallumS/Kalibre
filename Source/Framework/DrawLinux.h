/*
    kf::draw on Linux's own drawing (stage 5b, layer 6, decision 0197):
    CairoCanvas draws a view's calls with Cairo and its words with Pango (the
    drawing GTK's programs use), in the sans-serif JUCE chose on Linux (the
    first of Verdana, Bitstream Vera Sans, Luxi Sans, Liberation Sans, DejaVu
    Sans); linuxMeasurer lays a line out with Pango, for a text box's caret.
    What a window of Kalibre's own draws with on Linux.
    docs/framework/draw.md explains it.

    No JUCE. Linux only (built where Cairo and Pango's headers are:
    libcairo2-dev, libpango1.0-dev); the message thread only.
*/

#pragma once

#include "Draw.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::draw
{
class CairoCanvas : public Canvas
{
public:
    // A cairo_t whose places are points, y down.
    explicit CairoCanvas (void* cairo);
    ~CairoCanvas() override;

    void setColour (Colour) override;
    void setFont (Font) override;
    void fillAll() override;
    void fillRect (Rect) override;
    void drawRect (Rect, float thickness) override;
    void fillRoundedRect (Rect, float corner) override;
    void drawRoundedRect (Rect, float corner, float thickness) override;
    void fillEllipse (Rect) override;
    void drawEllipse (Rect, float thickness) override;
    void drawLine (Point from, Point to, float thickness) override;
    void fillPath (const Path&) override;
    void strokePath (const Path&, Stroke) override;
    void drawText (const String&, Rect, int justify, bool ellipsis) override;
    void drawFittedText (const String&, Rect, int justify, int maxLines, float minScale) override;
    void save() override;
    void restore() override;
    void clipTo (Rect) override;
    float textWidth (const String&, Font) override;
    void drawPicture (const PictureRef&, Rect to, float opacity) override;

private:
    struct State;
    void* cr;
    std::vector<std::unique_ptr<State>> states;
    State& now();
};

// A line laid out by Pango: each character's left edge.
Measurer& linuxMeasurer();

// Pixels of a canvas of Linux's own: width by height points at `scale` pixels
// a point, premultiplied 0xAARRGGBB, drawn by `paint` (the tests' and a
// window's picture).
std::vector<uint32_t> linuxPicture (int width, int height, float scale, const std::function<void (Canvas&)>& paint);

} // namespace kf::draw
