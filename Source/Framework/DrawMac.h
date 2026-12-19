/*
    kf::draw on the Mac's own drawing (stage 5b, layer 6, decision 0197):
    MacCanvas draws a view's calls with Core Graphics and Core Text, as JUCE
    drew them on the Mac (JUCE's own window drew with Core Graphics too, its
    words in Lucida Grande); macMeasurer lays a line out with Core Text, for a
    text box's caret. What a window of Kalibre's own draws with on the Mac.
    docs/framework/draw.md explains it.

    No JUCE. The Mac only; the message thread only.
*/

#pragma once

#include "Draw.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::draw
{
class MacCanvas : public Canvas
{
public:
    // A CGContextRef whose places are points, y down (a flipped view's, or a
    // bitmap's flipped by the maker).
    explicit MacCanvas (void* cgContext);
    ~MacCanvas() override;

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
    void* context;
    std::vector<std::unique_ptr<State>> states;
    State& now();
};

// A line laid out by Core Text: each character's left edge, as JUCE's shaper gives them.
Measurer& macMeasurer();

// Pixels of a canvas of the Mac's own: width by height points at `scale`
// pixels a point, premultiplied 0xAARRGGBB, drawn by `paint` (the tests' and a
// window's picture).
std::vector<uint32_t> macPicture (int width, int height, float scale, const std::function<void (Canvas&)>& paint);

} // namespace kf::draw
