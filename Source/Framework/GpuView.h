// kf::gpu::ViewDrawing: a heavy view (View::setDrawnOnCard: the arrangement, the
// piano roll, the meters) drawn by the graphics card when that's the quicker, in
// Kalibre's own windows (0196, layer 6). JUCE's carrier did this with CardDrawing
// (Source/App/DrawJuce.h); Kalibre's window had lost it with the carrier (piece 7),
// and has it back here, the same rules, on Kalibre's own canvas (0199 layer 7,
// piece 8). docs/framework/gpu.md. No JUCE here.

#pragma once

#include "Gpu.h"

#include <cstdint>
#include <functional>
#include <memory>

namespace kf::gpu
{
// Whether the heavy views draw on the graphics card: yes, unless
// KALIBRE_SOFTWARE_DRAWING=on (0196, layer 6).
bool cardDrawing();

// A text item's pixels, drawn by the system's own canvas (Core Graphics, Direct2D,
// Cairo, as Kalibre's windows draw words): the box grown by `margin` points all round.
Pixels textPixels (const TextItem&, float margin);

class ViewDrawing
{
public:
    // False where there's no card, or it's switched off: the view draws as before.
    // Otherwise each frame goes where it's drawn the quicker, measured as the view
    // draws: the software draws it, timed; one that takes longer than the card does
    // is finished by the card (when it began by covering the view: else the next is
    // the card's), and the next go to the card while the software, from the view's
    // own time a call, would be slower. Nothing is kept: a light frame costs what it did.
    // `onto` is the view's own place (its top left at 0, 0), `part` the part of it
    // asked for, `scale` the screen's pixels a point.
    bool paint (draw::Canvas& onto, draw::Rect part, float width, float height, float scale,
                const std::function<void (draw::Canvas&)>& draw);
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
    bool render (int width, int height, float scale, const std::function<void (draw::Canvas&)>& draw, Pixels& out);
    // Only the part of the view asked for (in points): `out` covers it from the whole
    // pixel at or left of and above its corner, which is where it's set (in points).
    bool render (draw::Rect part, float scale, const std::function<void (draw::Canvas&)>& draw,
                 Pixels& out, draw::Point& placedAt);
    static Renderer* renderer();          // waits, if it's still being made
    static Renderer* rendererIfReady();   // nullptr while it's being made
    // Made ready, on a thread of its own, before a view needs it (the main window calls this as it opens).
    static void getReady();
    // For tests: the renderer made again, by this (a slow one, say); nullptr: the usual way.
    static void remakeWith (std::function<std::unique_ptr<Renderer>()>);
    // Whether the last paint was the card's (for tests).
    bool lastOnCard = false;

private:
    std::unique_ptr<Batch> batch;
    bool heavy = false;          // the next frame is the card's
    double cardMs = 4.0;         // a card frame's time, kept as it's measured (a picture made, copied back, put on screen)
    double softMsPerCall = 0;    // the software's, from its last frames
    bool painted = false;        // a first frame drawn
    Pixels pixels;
    std::shared_ptr<draw::Picture> picture;
};
} // namespace kf::gpu
