// kf::draw meets JUCE (stage 5, layer 2, decision 0196): docs/framework/draw.md.
//
// JuceCanvas draws a kf::draw::Canvas's calls with JUCE's Graphics, as the
// views drew before: the same pictures, pixel for pixel (the tests' JUCE side).
// Pen, what the heavy views draw with, is Kalibre's own (Pen.h).

#pragma once
#include "Image.h"
#include "OwnTypesJuce.h"

#include <cstdint>

#include "Draw.h"
#include "Gpu.h"
#include "Pen.h"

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

// JUCE's path and stroke as Kalibre's (the tests' JUCE parts, and what's left of JUCE's
// drawing): lines kept, a curve made into lines as JUCE's own drawing would.
kf::draw::Path pathOf (const juce::Path&);
kf::draw::Stroke strokeOf (const juce::PathStrokeType&);
inline kf::draw::Rect rectOf (juce::Rectangle<float> r) { return { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
inline kf::draw::IntRect rectOf (juce::Rectangle<int> r) { return { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }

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

