/*
    kf::draw on Windows' own drawing (stage 5b, layer 6, decision 0197):
    D2DCanvas draws a view's calls with Direct2D and its words with
    DirectWrite, in Verdana, JUCE's sans-serif on Windows, smoothed in grey;
    windowsMeasurer lays a line out with DirectWrite, for a text box's caret.
    What a window of Kalibre's own draws with on Windows.
    docs/framework/draw.md explains it.

    No JUCE. Windows only; the message thread only.
*/

#pragma once

#include "Draw.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::draw
{
class D2DCanvas : public Canvas
{
public:
    // An ID2D1RenderTarget between BeginDraw and EndDraw, its places points
    // (its transform set to the pixels a point by the maker).
    explicit D2DCanvas (void* renderTarget);
    ~D2DCanvas() override;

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

    struct Native;

private:
    std::unique_ptr<Native> native;
};

// A line laid out by DirectWrite: each character's left edge.
Measurer& windowsMeasurer();

// Pixels of a canvas of Windows' own: width by height points at `scale` pixels
// a point, premultiplied 0xAARRGGBB, drawn by `paint` (the tests' and a
// window's picture).
std::vector<uint32_t> windowsPicture (int width, int height, float scale, const std::function<void (Canvas&)>& paint);

// Direct2D's and DirectWrite's factories, made once (ID2D1Factory*, IDWriteFactory*).
void* direct2D();
void* directWrite();

} // namespace kf::draw
