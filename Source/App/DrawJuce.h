// kf::draw meets JUCE (stage 5, layer 2, decision 0196): docs/framework/draw.md.
//
// JuceCanvas draws a kf::draw::Canvas's calls with JUCE's Graphics, as the
// views drew before: the same pictures, pixel for pixel. Pen is what the heavy
// views draw with: the calls of JUCE's Graphics they use, with JUCE's types,
// passed on to any Canvas (JUCE's today, the graphics card's later).

#pragma once

#include "Draw.h"
#include "Gpu.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace kal
{
class JuceCanvas : public kf::draw::Canvas
{
public:
    explicit JuceCanvas (juce::Graphics& graphics) : g (graphics) {}
    void setColour (kf::draw::Colour) override;
    void setFont (kf::draw::Font) override;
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
    void save() override { g.saveState(); }
    void restore() override { g.restoreState(); }
    void clipTo (kf::draw::Rect) override;
    float textWidth (const kf::String&, kf::draw::Font) override;

    // The font Kalibre's theme makes for a kf::draw::Font (theme::font's way).
    static juce::Font fontFor (kf::draw::Font);

private:
    juce::Graphics& g;
};

// JUCE's Graphics' calls, as the heavy views use them, onto a Canvas.
class Pen
{
public:
    explicit Pen (kf::draw::Canvas& to) : canvas (to) {}

    void setColour (juce::Colour c) { canvas.setColour (kf::draw::Colour (c.getARGB())); }
    void setFont (const juce::Font&);
    const juce::Font& getCurrentFont() const { return fonts.back(); }

    void fillAll() { canvas.fillAll(); }
    void fillAll (juce::Colour);
    void fillRect (int x, int y, int w, int h) { canvas.fillRect ({ (float) x, (float) y, (float) w, (float) h }); }
    void fillRect (float x, float y, float w, float h) { canvas.fillRect ({ x, y, w, h }); }
    void fillRect (juce::Rectangle<int> r) { fillRect (r.getX(), r.getY(), r.getWidth(), r.getHeight()); }
    void fillRect (juce::Rectangle<float> r) { fillRect (r.getX(), r.getY(), r.getWidth(), r.getHeight()); }
    void drawRect (juce::Rectangle<int> r, int thickness = 1) { canvas.drawRect (rect (r.toFloat()), (float) thickness); }
    void drawRect (juce::Rectangle<float> r, float thickness = 1.0f) { canvas.drawRect (rect (r), thickness); }
    void fillRoundedRectangle (juce::Rectangle<float> r, float corner) { canvas.fillRoundedRect (rect (r), corner); }
    void fillRoundedRectangle (float x, float y, float w, float h, float corner) { canvas.fillRoundedRect ({ x, y, w, h }, corner); }
    void drawRoundedRectangle (juce::Rectangle<float> r, float corner, float thickness) { canvas.drawRoundedRect (rect (r), corner, thickness); }
    void drawRoundedRectangle (float x, float y, float w, float h, float corner, float thickness) { canvas.drawRoundedRect ({ x, y, w, h }, corner, thickness); }
    void fillEllipse (juce::Rectangle<float> r) { canvas.fillEllipse (rect (r)); }
    void fillEllipse (float x, float y, float w, float h) { canvas.fillEllipse ({ x, y, w, h }); }
    void drawEllipse (float x, float y, float w, float h, float thickness) { canvas.drawEllipse ({ x, y, w, h }, thickness); }
    void drawLine (float x1, float y1, float x2, float y2, float thickness = 1.0f) { canvas.drawLine ({ x1, y1 }, { x2, y2 }, thickness); }
    void drawLine (juce::Line<float> l, float thickness = 1.0f) { drawLine (l.getStartX(), l.getStartY(), l.getEndX(), l.getEndY(), thickness); }
    // JUCE's: a one-pixel-wide rectangle.
    void drawVerticalLine (int x, float top, float bottom) { if (top < bottom) canvas.fillRect ({ (float) x, top, 1.0f, bottom - top }); }
    void drawHorizontalLine (int y, float left, float right) { if (left < right) canvas.fillRect ({ left, (float) y, right - left, 1.0f }); }
    void fillPath (const juce::Path& p) { canvas.fillPath (pathOf (p)); }
    void strokePath (const juce::Path&, const juce::PathStrokeType&);

    void drawText (const juce::String& t, juce::Rectangle<int> r, juce::Justification j, bool ellipsis = true) { drawText (t, r.toFloat(), j, ellipsis); }
    void drawText (const juce::String& t, int x, int y, int w, int h, juce::Justification j, bool ellipsis = true) { drawText (t, juce::Rectangle<int> (x, y, w, h), j, ellipsis); }
    void drawText (const juce::String& t, juce::Rectangle<float> r, juce::Justification j, bool ellipsis = true)
    {
        canvas.drawText (kf::String (t.toStdString()), rect (r), j.getFlags(), ellipsis);
    }
    void drawFittedText (const juce::String& t, juce::Rectangle<int> r, juce::Justification j, int maxLines, float minScale = 0.0f)
    {
        canvas.drawFittedText (kf::String (t.toStdString()), rect (r.toFloat()), j.getFlags(), maxLines, minScale);
    }
    void drawFittedText (const juce::String& t, int x, int y, int w, int h, juce::Justification j, int maxLines, float minScale = 0.0f)
    {
        drawFittedText (t, juce::Rectangle<int> (x, y, w, h), j, maxLines, minScale);
    }

    void saveState() { canvas.save(); fonts.push_back (fonts.back()); }
    void restoreState() { canvas.restore(); if (fonts.size() > 1) fonts.pop_back(); }
    void reduceClipRegion (juce::Rectangle<int> r) { canvas.clipTo (rect (r.toFloat())); }
    void reduceClipRegion (int x, int y, int w, int h) { reduceClipRegion (juce::Rectangle<int> (x, y, w, h)); }

    // As JUCE's Graphics::ScopedSaveState.
    struct ScopedSaveState
    {
        explicit ScopedSaveState (Pen& p) : pen (p) { pen.saveState(); }
        ~ScopedSaveState() { pen.restoreState(); }
        Pen& pen;
    };

    kf::draw::Canvas& canvas;

    static kf::draw::Rect rect (juce::Rectangle<float> r) { return { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
    static kf::draw::Path pathOf (const juce::Path&);

private:
    std::vector<juce::Font> fonts { juce::Font (juce::FontOptions()) };
};

// A text item's pixels, drawn by JUCE as drawText or drawFittedText would
// (native: the system's own drawing, as on screen; else JUCE's software's).
kf::gpu::Pixels textPixels (const kf::gpu::TextItem&, float margin, bool native);

// Whether the heavy views draw on the graphics card (0196): KALIBRE_CARD_DRAWING=on.
bool cardDrawing();

// A view's drawing on the graphics card: the view's draw (Pen&) kept in a
// batch, drawn by the card, and the picture put where the view is.
class CardDrawing
{
public:
    // False where there's no card, or it's switched off: the view draws as before.
    // The calls are kept first; only as many as the card draws faster than the
    // software (cardFrom) go to the card, fewer are drawn by JUCE as before.
    bool paint (juce::Graphics&, const juce::Component&, const std::function<void (Pen&)>& draw);
    // How many calls a frame needs for the card to be the quicker (measured on the
    // musician's Mac, 0196 layer 3); KALIBRE_CARD_FROM changes it, 0 for always.
    static size_t cardFrom();
    // The same, into pixels the size of the view times scale (for tests and the benchmark).
    bool render (int width, int height, float scale, bool nativeText, const std::function<void (Pen&)>& draw, kf::gpu::Pixels& out);
    static kf::gpu::Renderer* renderer();

private:
    std::unique_ptr<kf::gpu::Batch> batch;
    kf::draw::List list;
    kf::gpu::Pixels pixels;
    juce::Image picture;
};
}

