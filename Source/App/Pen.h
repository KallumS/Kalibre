// Pen (stage 5, layer 2, decision 0196; JUCE's half gone in 0199 layer 7, piece 6,
// step 11): what the heavy views draw with, the calls of JUCE's Graphics they used,
// in Kalibre's own types, passed on to any kf::draw::Canvas. docs/framework/draw.md.

#pragma once

#include "Draw.h"
#include "Image.h"
#include "Shape.h"

#include <string>
#include <vector>

namespace kal
{
class Pen
{
public:
    explicit Pen (kf::draw::Canvas& to) : canvas (to) {}

    void setColour (kf::draw::Colour c) { canvas.setColour (c); }
    void setFont (kf::draw::Font f) { fonts.back() = f; canvas.setFont (f); }
    kf::draw::Font getCurrentFont() const { return fonts.back(); }

    void fillAll() { canvas.fillAll(); }
    // JUCE's fillAll (colour): the colour for this fill only, nothing for a clear one.
    void fillAll (kf::draw::Colour c)
    {
        if (c.alpha() == 0) return;
        saveState();
        setColour (c);
        fillAll();
        restoreState();
    }
    void fillRect (int x, int y, int w, int h) { canvas.fillRect ({ (float) x, (float) y, (float) w, (float) h }); }
    void fillRect (float x, float y, float w, float h) { canvas.fillRect ({ x, y, w, h }); }
    void fillRect (kf::draw::IntRect r) { fillRect (r.x, r.y, r.w, r.h); }
    void fillRect (kf::draw::Rect r) { fillRect (r.x, r.y, r.w, r.h); }
    void drawRect (kf::draw::IntRect r, int thickness = 1) { canvas.drawRect (r.toFloat(), (float) thickness); }
    void drawRect (kf::draw::Rect r, float thickness = 1.0f) { canvas.drawRect (r, thickness); }
    void fillRoundedRectangle (kf::draw::Rect r, float corner) { canvas.fillRoundedRect (r, corner); }
    void fillRoundedRectangle (float x, float y, float w, float h, float corner) { canvas.fillRoundedRect ({ x, y, w, h }, corner); }
    void drawRoundedRectangle (kf::draw::Rect r, float corner, float thickness) { canvas.drawRoundedRect (r, corner, thickness); }
    void drawRoundedRectangle (float x, float y, float w, float h, float corner, float thickness) { canvas.drawRoundedRect ({ x, y, w, h }, corner, thickness); }
    void fillEllipse (kf::draw::Rect r) { canvas.fillEllipse (r); }
    void fillEllipse (float x, float y, float w, float h) { canvas.fillEllipse ({ x, y, w, h }); }
    void drawEllipse (kf::draw::Rect r, float thickness) { canvas.drawEllipse (r, thickness); }
    void drawEllipse (float x, float y, float w, float h, float thickness) { canvas.drawEllipse ({ x, y, w, h }, thickness); }
    void drawLine (float x1, float y1, float x2, float y2, float thickness = 1.0f) { canvas.drawLine ({ x1, y1 }, { x2, y2 }, thickness); }
    void drawLine (kf::draw::Line l, float thickness = 1.0f) { drawLine (l.start.x, l.start.y, l.end.x, l.end.y, thickness); }
    // JUCE's: a one-pixel-wide rectangle.
    void drawVerticalLine (int x, float top, float bottom) { if (top < bottom) canvas.fillRect ({ (float) x, top, 1.0f, bottom - top }); }
    void drawHorizontalLine (int y, float left, float right) { if (left < right) canvas.fillRect ({ left, (float) y, right - left, 1.0f }); }
    void fillPath (const kf::draw::Path& p) { canvas.fillPath (p); }
    void strokePath (const kf::draw::Path& p, kf::draw::Stroke s) { canvas.strokePath (p, s); }
    void fillPath (const kf::draw::Shape& s) { canvas.fillPath (s.lines()); }
    void strokePath (const kf::draw::Shape& s, kf::draw::Stroke st) { canvas.strokePath (s.lines(), st); }

    void drawText (const kf::String& t, kf::draw::IntRect r, int justify, bool ellipsis = true) { canvas.drawText (t, r.toFloat(), justify, ellipsis); }
    void drawText (const kf::String& t, kf::draw::Rect r, int justify, bool ellipsis = true) { canvas.drawText (t, r, justify, ellipsis); }
    void drawText (const kf::String& t, int x, int y, int w, int h, int justify, bool ellipsis = true) { drawText (t, kf::draw::IntRect (x, y, w, h), justify, ellipsis); }
    void drawText (const std::string& t, kf::draw::IntRect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    void drawText (const std::string& t, kf::draw::Rect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    void drawText (const char* t, kf::draw::IntRect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    void drawText (const char* t, kf::draw::Rect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    void drawFittedText (const kf::String& t, kf::draw::IntRect r, int justify, int maxLines, float minScale = 0.0f)
    {
        canvas.drawFittedText (t, r.toFloat(), justify, maxLines, minScale);
    }
    void drawFittedText (const kf::String& t, int x, int y, int w, int h, int justify, int maxLines, float minScale = 0.0f)
    {
        drawFittedText (t, kf::draw::IntRect (x, y, w, h), justify, maxLines, minScale);
    }
    void drawFittedText (const char* t, kf::draw::IntRect r, int justify, int maxLines, float minScale = 0.0f)
    {
        drawFittedText (kf::String (t), r, justify, maxLines, minScale);
    }

    void saveState() { canvas.save(); fonts.push_back (fonts.back()); }
    void restoreState() { canvas.restore(); if (fonts.size() > 1) fonts.pop_back(); }
    void reduceClipRegion (kf::draw::IntRect r) { canvas.clipTo (r.toFloat()); }
    void reduceClipRegion (int x, int y, int w, int h) { reduceClipRegion (kf::draw::IntRect (x, y, w, h)); }
    // A picture stretched to fill the rectangle (JUCE's drawImage, stretchToFit), at the colour's opacity.
    void drawPicture (const kf::draw::PictureRef& p, kf::draw::Rect r, float opacity = 1.0f) { canvas.drawPicture (p, r, opacity); }

    // As JUCE's Graphics::ScopedSaveState.
    struct ScopedSaveState
    {
        explicit ScopedSaveState (Pen& p) : pen (p) { pen.saveState(); }
        ~ScopedSaveState() { pen.restoreState(); }
        Pen& pen;
    };

    kf::draw::Canvas& canvas;

private:
    // JUCE's Graphics' first font: FontOptions(), 15 high in JUCE's kind of height.
    // Measured once, on the first Pen's first use (after the measurer is set).
    static kf::draw::Font first()
    {
        static const kf::draw::Font f = kf::draw::ofHeight (15.0f);
        return f;
    }
    std::vector<kf::draw::Font> fonts { first() };
};
} // namespace kal
