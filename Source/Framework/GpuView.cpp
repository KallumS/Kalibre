// kf::gpu::ViewDrawing: JUCE's carrier's CardDrawing (Source/App/DrawJuce.cpp) on
// Kalibre's own canvas (0199 layer 7, piece 8). docs/framework/gpu.md.

#include "GpuView.h"
#include "BuiltFor.h"
#include "Clock.h"
#include "Maths.h"
#include "System.h"
#if KF_MAC
 #include "DrawMac.h"
#elif KF_WINDOWS
 #include "DrawWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "DrawLinux.h"
#endif

#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

namespace kf::gpu
{
bool cardDrawing()
{
    // On by default (0196, layer 6); KALIBRE_SOFTWARE_DRAWING=on draws everything in software, as before.
    static const bool on = kf::system::environment ("KALIBRE_SOFTWARE_DRAWING") != "on";
    return on;
}

Pixels textPixels (const TextItem& item, float margin)
{
    Pixels out;
    const float s = item.scale;
    out.width = (int) std::ceil ((item.boxWidth + margin * 2) * s + item.offsetX);
    out.height = (int) std::ceil ((item.boxHeight + margin * 2) * s + item.offsetY);
    if (out.width <= 0 || out.height <= 0 || out.width > 16384 || out.height > 16384) return {};
    // In pixels: the words made larger by the scale, as JUCE's addTransform made them.
    const auto paint = [&] (draw::Canvas& c)
    {
        draw::Transformed g (c, draw::Transform::scaled (s).translated (item.offsetX + margin * s, item.offsetY + margin * s));
        g.setColour (draw::Colour (item.argb));
        g.setFont (item.font);
        if (item.fitted)
            g.drawFittedText (item.text, { 0, 0, (float) (int) item.boxWidth, (float) (int) item.boxHeight }, item.justify, item.maxLines, item.minScale);
        else
            g.drawText (item.text, { 0, 0, item.boxWidth, item.boxHeight }, item.justify, item.ellipsis);
    };
   #if KF_MAC
    out.data = draw::macPicture (out.width, out.height, 1.0f, paint);
   #elif KF_WINDOWS
    out.data = draw::windowsPicture (out.width, out.height, 1.0f, paint);
   #elif KF_HAS_OWN_WINDOW_LINUX
    out.data = draw::linuxPicture (out.width, out.height, 1.0f, paint);
   #endif
    if (out.data.size() != (size_t) out.width * (size_t) out.height) return {};
    return out;
}

namespace
{
// KALIBRE_CARD_RENDERER=opengl: OpenGL where the system has another (the Mac),
// to try Linux's renderer on the real views.
std::unique_ptr<Renderer> makeTheRenderer()
{
    return kf::system::environment ("KALIBRE_CARD_RENDERER") == "opengl" ? makeOpenGLRenderer() : makeRenderer();
}

// The renderer, made on a thread of its own as the window opens (getReady), so
// the window isn't held while its shaders are compiled (45 to 330 ms on the
// musician's Mac, more on CI's). Only the message thread asks for it.
struct Made
{
    std::function<std::unique_ptr<Renderer>()> make = makeTheRenderer;
    std::unique_ptr<Renderer> renderer;
    std::atomic<bool> made { false };
    std::thread maker;
    ~Made() { if (maker.joinable()) maker.join(); }
    void finish() { if (maker.joinable()) maker.join(); }   // waits, if it's being made
};
Made& made() { static Made m; return m; }
} // namespace

Renderer* ViewDrawing::renderer()
{
    auto& m = made();
    m.finish();
    if (! m.made) { m.renderer = m.make(); m.made = true; }
    return m.renderer.get();
}

Renderer* ViewDrawing::rendererIfReady()
{
    auto& m = made();
    if (m.maker.joinable() && ! m.made) return nullptr;   // still being made: this frame is the software's
    return renderer();
}

void ViewDrawing::getReady()
{
    auto& m = made();
    if (! cardDrawing() || m.made || m.maker.joinable()) return;
    m.maker = std::thread ([&m]
    {
        m.renderer = m.make();
        m.made = true;
    });
}

void ViewDrawing::remakeWith (std::function<std::unique_ptr<Renderer>()> make)
{
    auto& m = made();
    m.finish();
    m.renderer.reset();
    m.made = false;
    m.make = make != nullptr ? std::move (make) : makeTheRenderer;
}

bool ViewDrawing::render (int width, int height, float scale, const std::function<void (draw::Canvas&)>& draw, Pixels& out)
{
    draw::Point at;
    return render ({ 0, 0, (float) width, (float) height }, scale, draw, out, at);
}

bool ViewDrawing::render (draw::Rect part, float scale, const std::function<void (draw::Canvas&)>& draw,
                          Pixels& out, draw::Point& placedAt)
{
    auto* r = renderer();
    if (r == nullptr || part.w <= 0 || part.h <= 0) return false;
    // On whole pixels, so the picture lands on the screen's own.
    const int x0 = (int) std::floor (part.x * scale), y0 = (int) std::floor (part.y * scale);
    const int w = (int) std::ceil ((part.x + part.w) * scale) - x0, h = (int) std::ceil ((part.y + part.h) * scale) - y0;
    placedAt = { (float) x0 / scale, (float) y0 / scale };
    if (batch == nullptr || batch->width != w || batch->height != h || batch->scale != scale)
    {
        batch = std::make_unique<Batch> (w, h, scale);
        batch->makeText = [] (const TextItem& item, float margin) { return textPixels (item, margin); };
    }
    batch->clear();
    {
        draw::Moved moved (*batch, placedAt.x, placedAt.y);
        draw (moved);
    }
    const bool drawn = r->render (*batch, out);
    batch->forgetUnused();
    return drawn;
}

size_t ViewDrawing::cardFrom()
{
    static const kf::String set = kf::system::environment ("KALIBRE_CARD_FROM");
    static const size_t from = set.isEmpty() ? byTime : (size_t) set.getLargeIntValue();
    return from;
}

namespace
{
// The software's drawing, counted. If the frame began by covering the whole view
// with an opaque colour, it stops (the calls after aren't drawn) once it passes
// `limit` calls: the card draws the whole frame over it at once, so a view turning
// heavy never waits for the software. (Counted, not timed: a clock read in here,
// even every 32 calls, made the arrangement's frames 0.45 ms slower on the Mac.)
class CountedSoftware : public draw::Canvas
{
public:
    CountedSoftware (draw::Canvas& to, size_t limitCalls, float width, float height)
        : canvas (to), limit (limitCalls), w (width), h (height) {}
    // What was kept and not yet brought back is, so the canvas is as it began.
    ~CountedSoftware() { while (depth-- > 0) canvas.restore(); }
    size_t calls = 0;
    bool stopped = false;   // the calls past the limit weren't drawn
    const double started = kf::time::msCounterHiRes();
    size_t drawnCalls = 0;  // when it stopped: the calls drawn
    double drawnMs = 0;     // and how long they took

    // How long the software takes a call, in this view.
    double msPerCall() const
    {
        return stopped ? (drawnCalls > 0 ? drawnMs / (double) drawnCalls : 0.0)
                       : (calls > 0 ? (kf::time::msCounterHiRes() - started) / (double) calls : 0.0);
    }

    void setColour (draw::Colour c) override { colour = c; if (pass()) canvas.setColour (c); }
    void setFont (draw::Font f) override { if (pass()) canvas.setFont (f); }
    void fillAll() override { covers (true); if (pass()) canvas.fillAll(); }
    void fillRect (draw::Rect r) override { covers (r.x <= 0 && r.y <= 0 && r.x + r.w >= w && r.y + r.h >= h); if (pass()) canvas.fillRect (r); }
    void drawRect (draw::Rect r, float t) override { covers (false); if (pass()) canvas.drawRect (r, t); }
    void fillRoundedRect (draw::Rect r, float c) override { covers (false); if (pass()) canvas.fillRoundedRect (r, c); }
    void drawRoundedRect (draw::Rect r, float c, float t) override { covers (false); if (pass()) canvas.drawRoundedRect (r, c, t); }
    void fillEllipse (draw::Rect r) override { covers (false); if (pass()) canvas.fillEllipse (r); }
    void drawEllipse (draw::Rect r, float t) override { covers (false); if (pass()) canvas.drawEllipse (r, t); }
    void drawLine (draw::Point a, draw::Point b, float t) override { covers (false); if (pass()) canvas.drawLine (a, b, t); }
    void fillPath (const draw::Path& p) override { covers (false); if (pass()) canvas.fillPath (p); }
    void strokePath (const draw::Path& p, draw::Stroke st) override { covers (false); if (pass()) canvas.strokePath (p, st); }
    void drawText (const kf::String& t, draw::Rect r, int j, bool e) override { covers (false); if (pass()) canvas.drawText (t, r, j, e); }
    void drawFittedText (const kf::String& t, draw::Rect r, int j, int l, float m) override { covers (false); if (pass()) canvas.drawFittedText (t, r, j, l, m); }
    void save() override { if (pass()) { canvas.save(); ++depth; } }
    void restore() override { if (pass()) { canvas.restore(); --depth; } }
    void clipTo (draw::Rect r) override { if (! drawn) clipped = true; if (pass()) canvas.clipTo (r); }
    float textWidth (const kf::String& t, draw::Font f) override { return canvas.textWidth (t, f); }
    void drawPicture (const draw::PictureRef& p, draw::Rect r, float o) override
    {
        covers (false);   // a picture may be see-through
        if (pass()) canvas.drawPicture (p, r, o);
    }

private:
    draw::Canvas& canvas;
    size_t limit;
    float w, h;
    draw::Colour colour;
    bool drawn = false, opaque = false, clipped = false;
    int depth = 0;

    // Whether the frame's first drawing covered the view, opaque and unclipped.
    void covers (bool whole)
    {
        if (drawn) return;
        drawn = true;
        opaque = whole && ! clipped && colour.alpha() == 255;
    }
    bool pass()
    {
        ++calls;
        if (! stopped && opaque && calls > limit) stop();
        return ! stopped;
    }
    void stop()
    {
        stopped = true;
        drawnCalls = calls - 1;
        drawnMs = kf::time::msCounterHiRes() - started;
    }
};
} // namespace

bool ViewDrawing::paint (draw::Canvas& g, draw::Rect part, float width, float height, float scale,
                         const std::function<void (draw::Canvas&)>& draw)
{
    lastOnCard = false;
    auto* ready = cardDrawing() ? rendererIfReady() : nullptr;
    if (ready == nullptr || ! ready->onCard()) return false;
    const bool byCalls = from != byTime;
    scale = kf::largest (1.0f, scale);
    // Only the part asked for (a strip by the playhead, say): the software's own
    // drawing passes over the rest as quickly.
    const float x0 = std::max (0.0f, part.x), y0 = std::max (0.0f, part.y);
    const draw::Rect asked { x0, y0, std::min (width, part.x + part.w) - x0, std::min (height, part.y + part.h) - y0 };
    if (asked.w <= 0 || asked.h <= 0) return true;
    // The frame on the card, its calls counted on the way.
    auto onCard = [&]
    {
        const double t0 = kf::time::msCounterHiRes();
        size_t calls = 0;
        draw::Point at;
        if (! render (asked, scale, [&] (draw::Canvas& c)
            {
                draw::Counted counted (c);
                draw (counted);
                calls = counted.calls;
            }, pixels, at))
            return false;
        // A picture of its own while the last is still held (a window may keep it).
        if (picture == nullptr || picture.use_count() > 1 || picture->width != pixels.width || picture->height != pixels.height)
            picture = draw::Picture::make (pixels.width, pixels.height);
        std::copy (pixels.data.begin(), pixels.data.end(), picture->pixels.begin());
        g.drawPicture (picture, { at.x, at.y, (float) pixels.width / scale, (float) pixels.height / scale }, 1.0f);
        cardMs = cardMs * 0.75 + (kf::time::msCounterHiRes() - t0) * 0.25;
        // Stays the card's while it's the quicker (by calls: while a frame has at least
        // half as many, so scrolling past a sparse bar doesn't go back and forth).
        heavy = byCalls ? (from == 0 || calls >= from / 2)
                        : cardIsQuicker ((double) calls * softMsPerCall, cardMs, true);
        lastOnCard = true;
        return true;
    };
    if (heavy && onCard()) return true;
    // The software draws it, timed and counted for the next. A light frame is quicker
    // in software than the card's fixed cost (a picture made, copied back and put on
    // screen, 3 to 4 ms on a Retina screen). Nothing is kept.
    {
        // By time: as many calls as the software draws in the card's time (and a margin),
        // from the view's own time a call; until that's known, 4,000 (layer 3's measure).
        // A view's first frame is the software's all through (JUCE's text drawing, left
        // unready by a frame stopped part-way, made every frame after 0.6 ms slower).
        const size_t limit = ! painted ? SIZE_MAX
                           : byCalls ? from
                           : softMsPerCall > 0 ? (size_t) std::min (1.0e9, cardMs * 1.25 / softMsPerCall) : (size_t) 4000;
        painted = true;
        CountedSoftware counted (g, limit, width, height);
        draw (counted);
        const double ms = kf::time::msCounterHiRes() - counted.started;
        if (counted.calls >= 32) softMsPerCall = counted.msPerCall();
        heavy = byCalls ? (from == 0 || counted.calls >= from) : (counted.stopped || cardIsQuicker (ms, cardMs, false));
        if (! counted.stopped) return true;
    }
    // Heavy part-way: the card draws the whole frame over what the software began.
    if (onCard()) return true;
    // The card couldn't (lost, out of memory): the software draws all of it.
    heavy = false;
    draw (g);
    return true;
}
} // namespace kf::gpu
