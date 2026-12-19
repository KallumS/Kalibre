// kf::draw meets JUCE (stage 5, layer 2, decision 0196): docs/framework/draw.md.
//
// JuceCanvas draws a kf::draw::Canvas's calls with JUCE's Graphics, as the
// views drew before: the same pictures, pixel for pixel. Pen is what the heavy
// views draw with: the calls of JUCE's Graphics they use, with JUCE's types,
// passed on to any Canvas (JUCE's today, the graphics card's later).

#pragma once
#include "Image.h"

#include <cstdint>

#include "Draw.h"
#include "Gpu.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace kal
{
// Kalibre's colours where they meet JUCE's (0199, layer 5): a JUCE part handed a
// theme colour (the look's JUCE half, a JUCE component's colour), and back.
inline juce::Colour juceColour (kf::draw::Colour c) { return juce::Colour (c.argb); }
inline kf::draw::Colour ownColour (juce::Colour c) { return kf::draw::Colour (c.getARGB()); }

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
    void drawPicture (const kf::draw::PictureRef&, kf::draw::Rect, float opacity) override;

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
    void drawEllipse (juce::Rectangle<float> r, float thickness) { canvas.drawEllipse (rect (r), thickness); }
    void drawLine (float x1, float y1, float x2, float y2, float thickness = 1.0f) { canvas.drawLine ({ x1, y1 }, { x2, y2 }, thickness); }
    void drawLine (juce::Line<float> l, float thickness = 1.0f) { drawLine (l.getStartX(), l.getStartY(), l.getEndX(), l.getEndY(), thickness); }
    // JUCE's: a one-pixel-wide rectangle.
    void drawVerticalLine (int x, float top, float bottom) { if (top < bottom) canvas.fillRect ({ (float) x, top, 1.0f, bottom - top }); }
    void drawHorizontalLine (int y, float left, float right) { if (left < right) canvas.fillRect ({ left, (float) y, right - left, 1.0f }); }
    void fillPath (const juce::Path& p) { canvas.fillPath (pathOf (p)); }
    void strokePath (const juce::Path&, const juce::PathStrokeType&);

    void drawText (const kf::String& t, juce::Rectangle<int> r, int justify, bool ellipsis = true) { drawText (t, r.toFloat(), justify, ellipsis); }
    void drawText (const kf::String& t, int x, int y, int w, int h, int justify, bool ellipsis = true) { drawText (t, juce::Rectangle<int> (x, y, w, h), justify, ellipsis); }
    void drawText (const kf::String& t, juce::Rectangle<float> r, int justify, bool ellipsis = true)
    {
        canvas.drawText (t, rect (r), justify, ellipsis);
    }
    void drawFittedText (const kf::String& t, juce::Rectangle<int> r, int justify, int maxLines, float minScale = 0.0f)
    {
        canvas.drawFittedText (t, rect (r.toFloat()), justify, maxLines, minScale);
    }
    void drawFittedText (const kf::String& t, int x, int y, int w, int h, int justify, int maxLines, float minScale = 0.0f)
    {
        drawFittedText (t, juce::Rectangle<int> (x, y, w, h), justify, maxLines, minScale);
    }

    void saveState() { canvas.save(); fonts.push_back (fonts.back()); }
    void restoreState() { canvas.restore(); if (fonts.size() > 1) fonts.pop_back(); }
    void reduceClipRegion (juce::Rectangle<int> r) { canvas.clipTo (rect (r.toFloat())); }
    void reduceClipRegion (int x, int y, int w, int h) { reduceClipRegion (juce::Rectangle<int> (x, y, w, h)); }
    // A picture stretched to fill the rectangle (JUCE's drawImage, stretchToFit), at the colour's opacity.
    void drawPicture (const kf::draw::PictureRef& p, juce::Rectangle<float> r, float opacity = 1.0f) { canvas.drawPicture (p, rect (r), opacity); }

    // The same calls with Kalibre's own colours, fonts, rectangles and paths
    // (0199, layer 5): what a view moved off JUCE's types draws with. Each does
    // what its JUCE twin above does, so the pixels are the same.
    void setColour (kf::draw::Colour c) { canvas.setColour (c); }
    void setFont (kf::draw::Font);
    kf::draw::Font getCurrentDrawFont() const { return { fonts.back().getHeightInPoints(), fonts.back().isBold(), fonts.back().isItalic() }; }
    void fillAll (kf::draw::Colour c) { fillAll (juce::Colour (c.argb)); }
    void fillRect (kf::draw::IntRect r) { fillRect (r.x, r.y, r.w, r.h); }
    void fillRect (kf::draw::Rect r) { fillRect (r.x, r.y, r.w, r.h); }
    void drawRect (kf::draw::IntRect r, int thickness = 1) { canvas.drawRect (r.toFloat(), (float) thickness); }
    void drawRect (kf::draw::Rect r, float thickness = 1.0f) { canvas.drawRect (r, thickness); }
    void fillRoundedRectangle (kf::draw::Rect r, float corner) { canvas.fillRoundedRect (r, corner); }
    void drawRoundedRectangle (kf::draw::Rect r, float corner, float thickness) { canvas.drawRoundedRect (r, corner, thickness); }
    void fillEllipse (kf::draw::Rect r) { canvas.fillEllipse (r); }
    void drawEllipse (kf::draw::Rect r, float thickness) { canvas.drawEllipse (r, thickness); }
    void drawLine (kf::draw::Line l, float thickness = 1.0f) { drawLine (l.start.x, l.start.y, l.end.x, l.end.y, thickness); }
    void fillPath (const kf::draw::Path& p) { canvas.fillPath (p); }
    void strokePath (const kf::draw::Path& p, kf::draw::Stroke s) { canvas.strokePath (p, s); }
    void drawText (const kf::String& t, kf::draw::IntRect r, int justify, bool ellipsis = true) { canvas.drawText (t, r.toFloat(), justify, ellipsis); }
    void drawText (const kf::String& t, kf::draw::Rect r, int justify, bool ellipsis = true) { canvas.drawText (t, r, justify, ellipsis); }
    void drawFittedText (const kf::String& t, kf::draw::IntRect r, int justify, int maxLines, float minScale = 0.0f)
    {
        canvas.drawFittedText (t, r.toFloat(), justify, maxLines, minScale);
    }
    void drawText (const std::string& t, kf::draw::IntRect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    void drawText (const std::string& t, kf::draw::Rect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    // Words written in the code.
    void drawText (const char* t, kf::draw::IntRect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    // JUCE's strings, while a panel's words are still JUCE's (0199 layer 7, piece 6).
    void drawText (const juce::String& t, kf::draw::IntRect r, int justify, bool ellipsis = true) { drawText (kf::String (t.toStdString()), r, justify, ellipsis); }
    void drawText (const juce::String& t, kf::draw::Rect r, int justify, bool ellipsis = true) { drawText (kf::String (t.toStdString()), r, justify, ellipsis); }
    void drawFittedText (const juce::String& t, kf::draw::IntRect r, int justify, int maxLines, float minScale = 0.0f)
    {
        drawFittedText (kf::String (t.toStdString()), r, justify, maxLines, minScale);
    }
    void drawText (const char* t, kf::draw::Rect r, int justify, bool ellipsis = true) { drawText (kf::String (t), r, justify, ellipsis); }
    void drawFittedText (const char* t, kf::draw::IntRect r, int justify, int maxLines, float minScale = 0.0f)
    {
        drawFittedText (kf::String (t), r, justify, maxLines, minScale);
    }
    // JUCE's path (a curve, not yet Kalibre's own) drawn with Kalibre's stroke.
    void strokePath (const juce::Path& p, kf::draw::Stroke s) { canvas.strokePath (pathOf (p), s); }
    void reduceClipRegion (kf::draw::IntRect r) { canvas.clipTo (r.toFloat()); }
    void drawPicture (const kf::draw::PictureRef& p, kf::draw::Rect r, float opacity = 1.0f) { canvas.drawPicture (p, r, opacity); }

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

// A JUCE image's pixels as a kf::draw picture (made once: keep it), and a picture as JUCE's image.
kf::draw::PictureRef pictureOf (const juce::Image&);
juce::Image imageOf (const kf::draw::Picture&);
// The same as Kalibre's own picture type (kf::draw::Image), both ways: ARGB or RGB kept.
kf::draw::Image kfImageOf (const juce::Image&);
juce::Image juceImageOf (const kf::draw::Image&);

// A text item's pixels, drawn by JUCE as drawText or drawFittedText would
// (native: the system's own drawing, as on screen; else JUCE's software's).
kf::gpu::Pixels textPixels (const kf::gpu::TextItem&, float margin, bool native);

// Whether the heavy views draw on the graphics card (0196): yes, unless KALIBRE_SOFTWARE_DRAWING=on (layer 6).
bool cardDrawing();

// A view's drawing on the graphics card: the view's draw (Pen&) kept in a
// batch, drawn by the card, and the picture put where the view is.
class CardDrawing
{
public:
    // False where there's no card, or it's switched off: the view draws as before.
    // Otherwise each frame goes where it's drawn the quicker, measured as the view
    // draws (0196, layer 6): JUCE draws it, timed; one that takes longer than the
    // card does is finished by the card (when it began by covering the view: else
    // the next is the card's), and the next go to the card while the software,
    // from the view's own time a call, would be slower. Nothing is kept: a light
    // frame costs what it did.
    bool paint (juce::Graphics&, const juce::Component&, const std::function<void (Pen&)>& draw);
    // Or by the calls a frame makes: KALIBRE_CARD_FROM=n, from n calls on (0: every
    // frame), until a frame has fewer than half; byTime when it isn't set.
    static constexpr size_t byTime = SIZE_MAX;
    static size_t cardFrom();
    size_t from = cardFrom();   // this view's (tests set it)
    // Whether the card is the quicker for a frame the software would take softwareMs
    // to draw and the card cardMs; a margin either way, so a frame near the line
    // doesn't go back and forth.
    static bool cardIsQuicker (double softwareMs, double cardMs, bool onCardNow)
    {
        return softwareMs > cardMs * (onCardNow ? 0.8 : 1.25);
    }
    // The same, into pixels the size of the view times scale (for tests and the benchmark).
    bool render (int width, int height, float scale, bool nativeText, const std::function<void (Pen&)>& draw, kf::gpu::Pixels& out);
    // Only the part of the view asked for (in points): `out` covers it from the whole
    // pixel at or left of and above its corner, which is where it's set (in points).
    bool render (juce::Rectangle<int> part, float scale, bool nativeText, const std::function<void (Pen&)>& draw,
                 kf::gpu::Pixels& out, juce::Point<float>& placedAt);
    static kf::gpu::Renderer* renderer();          // waits, if it's still being made
    static kf::gpu::Renderer* rendererIfReady();   // nullptr while it's being made
    // Made ready, on a thread of its own, before a view needs it (the window calls this as it opens).
    static void getReady();
    // For tests: the renderer made again, by this (a slow one, say).
    static void remakeWith (std::function<std::unique_ptr<kf::gpu::Renderer>()>);
    // Whether the last paint was the card's (for tests).
    bool lastOnCard = false;

private:
    std::unique_ptr<kf::gpu::Batch> batch;
    bool heavy = false;          // the next frame is the card's
    double cardMs = 4.0;         // a card frame's time, kept as it's measured (a picture made, copied back, put on screen)
    double softMsPerCall = 0;    // the software's, from its last frames
    bool painted = false;        // a first frame drawn
    kf::gpu::Pixels pixels;
    juce::Image picture;
};
// JUCE's shaper laying out a line for Kalibre's own text box (0197 layer 5):
// the same ShapedText JUCE's TextEditor laid its words out with.
kf::draw::Measurer& juceMeasurer();
}

