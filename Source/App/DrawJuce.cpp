// kf::draw meets JUCE (stage 5, layer 2, decision 0196): docs/framework/draw.md.

#include "System.h"
#include "Clock.h"
#include "Maths.h"
#include "DrawJuce.h"

#include <atomic>
#include <thread>
#include <unordered_map>

#include <cmath>

using namespace juce;

namespace kal
{
namespace
{
juce::String toJuceText (const kf::String& s) { return juce::String::fromUTF8 (s.toRawUTF8()); }

bool whole (float v) { return std::floor (v) == v && std::abs (v) < 1.0e7f; }
bool whole (kf::draw::Rect r) { return whole (r.x) && whole (r.y) && whole (r.w) && whole (r.h); }
Rectangle<float> juceRect (kf::draw::Rect r) { return { r.x, r.y, r.w, r.h }; }
Rectangle<int> intRect (kf::draw::Rect r) { return { (int) r.x, (int) r.y, (int) r.w, (int) r.h }; }

juce::Path juceOf (const kf::draw::Path& p)
{
    juce::Path out;
    for (auto& piece : p.pieces)
    {
        if (piece.points.empty()) continue;
        out.startNewSubPath (piece.points[0].x, piece.points[0].y);
        for (size_t i = 1; i < piece.points.size(); ++i)
            out.lineTo (piece.points[i].x, piece.points[i].y);
        if (piece.closed) out.closeSubPath();
    }
    return out;
}
}

void JuceCanvas::setColour (kf::draw::Colour c) { g.setColour (juce::Colour (c.argb)); }

juce::Font JuceCanvas::fontFor (kf::draw::Font f)
{
    auto options = FontOptions().withPointHeight (f.height);
    if (f.face.isNotEmpty()) options = options.withName (toJuceText (f.face));
    auto font = juce::Font (options);
    if (f.bold) font = font.boldened();
    return f.italic ? font.italicised() : font;
}

void JuceCanvas::setFont (kf::draw::Font f) { g.setFont (fontFor (f)); }
void JuceCanvas::fillAll() { g.fillAll(); }

// Whole numbers take JUCE's whole-pixel calls, as the views' int calls did.
void JuceCanvas::fillRect (kf::draw::Rect r)
{
    if (whole (r)) g.fillRect (intRect (r));
    else g.fillRect (juceRect (r));
}

void JuceCanvas::drawRect (kf::draw::Rect r, float thickness)
{
    if (whole (r) && whole (thickness)) g.drawRect (intRect (r), (int) thickness);
    else g.drawRect (juceRect (r), thickness);
}

void JuceCanvas::fillRoundedRect (kf::draw::Rect r, float corner) { g.fillRoundedRectangle (juceRect (r), corner); }
void JuceCanvas::drawRoundedRect (kf::draw::Rect r, float corner, float t) { g.drawRoundedRectangle (juceRect (r), corner, t); }
void JuceCanvas::fillEllipse (kf::draw::Rect r) { g.fillEllipse (juceRect (r)); }
void JuceCanvas::drawEllipse (kf::draw::Rect r, float t) { g.drawEllipse (juceRect (r), t); }
void JuceCanvas::drawLine (kf::draw::Point a, kf::draw::Point b, float t) { g.drawLine (Line<float> (a.x, a.y, b.x, b.y), t); }
void JuceCanvas::fillPath (const kf::draw::Path& p) { g.fillPath (juceOf (p)); }

void JuceCanvas::strokePath (const kf::draw::Path& p, kf::draw::Stroke s)
{
    const auto joint = s.joint == kf::draw::Stroke::Joint::Curved ? PathStrokeType::curved
                     : s.joint == kf::draw::Stroke::Joint::Beveled ? PathStrokeType::beveled : PathStrokeType::mitered;
    const auto end = s.end == kf::draw::Stroke::End::Square ? PathStrokeType::square
                   : s.end == kf::draw::Stroke::End::Rounded ? PathStrokeType::rounded : PathStrokeType::butt;
    g.strokePath (juceOf (p), PathStrokeType (s.thickness, joint, end));
}

void JuceCanvas::drawText (const kf::String& t, kf::draw::Rect r, int justify, bool ellipsis)
{
    g.drawText (toJuceText (t), juceRect (r), Justification (justify), ellipsis);
}

void JuceCanvas::drawFittedText (const kf::String& t, kf::draw::Rect r, int justify, int lines, float minScale)
{
    g.drawFittedText (toJuceText (t), intRect (r), Justification (justify), lines, minScale);
}

void JuceCanvas::clipTo (kf::draw::Rect r) { g.reduceClipRegion (intRect (r)); }

float JuceCanvas::textWidth (const kf::String& t, kf::draw::Font f)
{
    return (float) GlyphArrangement::getStringWidthInt (fontFor (f), toJuceText (t));
}

namespace
{
struct JuceMeasurer : kf::draw::Measurer
{
    kf::draw::LineLayout layOut (const kf::String& t, kf::draw::Font f) override
    {
        const auto font = JuceCanvas::fontFor (f);
        const auto text = toJuceText (t);
        const int n = text.length();
        kf::draw::LineLayout out;
        out.carets.assign ((size_t) n + 1, 0.0f);
        out.ascent = font.getAscent();
        out.descent = font.getDescent();
        if (n == 0) return out;
        // As JUCE's TextEditor shapes a paragraph (its updateBaseShapedTextOptions).
        const detail::ShapedText shaped (text, detail::ShapedText::Options {}.withFont (font)
                                                                                .withTrailingWhitespacesShouldFit (true)
                                                                                .withDrawLinesInFull());
        const auto& lines = shaped.getLineMetricsForGlyphRange();
        if (! lines.isEmpty())
        {
            const auto& m = lines.front().value;
            out.ascent = m.maxAscent;
            out.descent = m.maxDescent;
            out.width = m.effectiveLineLength;
        }
        // Each character's left and right, from the glyphs made of it (a
        // ligature's characters share its width), and which way it reads.
        std::vector<float> lo ((size_t) n, std::numeric_limits<float>::max()), hi ((size_t) n, std::numeric_limits<float>::lowest());
        std::vector<char> ltr ((size_t) n, 1), seen ((size_t) n, 0);
        for (int64 g = 0; g < shaped.getNumGlyphs(); ++g)
        {
            const auto range = shaped.getTextRange (g);
            const auto bounds = shaped.getGlyphsBounds ({ g, g + 1 }).getBounds();
            const auto len = (float) std::max ((int64) 1, range.getLength());
            const bool l = shaped.isLtr (g);
            for (auto i = range.getStart(); i < range.getEnd() && i < n; ++i)
            {
                const auto k = (float) (i - range.getStart());
                const float a = l ? bounds.getX() + bounds.getWidth() * k / len : bounds.getRight() - bounds.getWidth() * (k + 1) / len;
                const float b = a + bounds.getWidth() / len;
                lo[(size_t) i] = std::min (lo[(size_t) i], a);
                hi[(size_t) i] = std::max (hi[(size_t) i], b);
                ltr[(size_t) i] = l ? 1 : 0;
                seen[(size_t) i] = 1;
            }
        }
        float last = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            if (! seen[(size_t) i]) { out.carets[(size_t) i] = last; continue; }
            out.carets[(size_t) i] = ltr[(size_t) i] ? lo[(size_t) i] : hi[(size_t) i];
            last = ltr[(size_t) i] ? hi[(size_t) i] : lo[(size_t) i];
        }
        out.carets[(size_t) n] = last;
        return out;
    }
};
}

kf::draw::Measurer& juceMeasurer()
{
    static JuceMeasurer m;
    return m;
}

kf::draw::PictureRef pictureOf (const Image& image)
{
    if (! image.isValid()) return {};
    const auto argb = image.convertedToFormat (Image::ARGB);
    auto p = kf::draw::Picture::make (argb.getWidth(), argb.getHeight());
    const Image::BitmapData data (argb, Image::BitmapData::readOnly);
    for (int y = 0; y < p->height; ++y)
        std::memcpy (p->pixels.data() + (size_t) y * (size_t) p->width, data.getLinePointer (y), (size_t) p->width * 4);
    return p;
}

Image imageOf (const kf::draw::Picture& p)
{
    Image image (Image::ARGB, std::max (1, p.width), std::max (1, p.height), true);
    if (p.empty()) return image;
    Image::BitmapData data (image, Image::BitmapData::writeOnly);
    for (int y = 0; y < p.height; ++y)
        std::memcpy (data.getLinePointer (y), p.pixels.data() + (size_t) y * (size_t) p.width, (size_t) p.width * 4);
    return image;
}

kf::draw::Image kfImageOf (const Image& image)
{
    if (! image.isValid()) return {};
    const auto argb = image.convertedToFormat (Image::ARGB);
    auto p = kf::draw::Picture::make (argb.getWidth(), argb.getHeight());
    const Image::BitmapData data (argb, Image::BitmapData::readOnly);
    for (int y = 0; y < p->height; ++y)
        std::memcpy (p->pixels.data() + (size_t) y * (size_t) p->width, data.getLinePointer (y), (size_t) p->width * 4);
    return kf::draw::Image (std::move (p), image.hasAlphaChannel());
}

Image juceImageOf (const kf::draw::Image& image)
{
    if (! image.isValid()) return {};
    auto argb = imageOf (*image.get());
    return image.hasAlpha() ? argb : argb.convertedToFormat (Image::RGB);
}

void JuceCanvas::drawPicture (const kf::draw::PictureRef& p, kf::draw::Rect r, float opacity)
{
    if (p == nullptr || p->empty() || r.empty() || opacity <= 0) return;
    // JUCE's copy of each picture, kept while the picture is (the message thread's);
    // let go as JUCE shuts down, before it counts what's left.
    struct Kept { std::weak_ptr<const kf::draw::Picture> picture; Image image; };
    struct Images : DeletedAtShutdown
    {
        ~Images() override { instance() = nullptr; }
        static Images*& instance() { static Images* i = nullptr; return i; }
        std::unordered_map<uint64_t, Kept> kept;
    };
    if (Images::instance() == nullptr) Images::instance() = new Images();
    auto& kept = Images::instance()->kept;
    auto it = kept.find (p->id);
    if (it == kept.end())
    {
        for (auto i = kept.begin(); i != kept.end();)
            i = i->second.picture.expired() ? kept.erase (i) : std::next (i);
        it = kept.emplace (p->id, Kept { p, imageOf (*p) }).first;
    }
    g.saveState();
    g.setOpacity (std::min (1.0f, opacity));
    g.drawImage (it->second.image, juceRect (r), RectanglePlacement::stretchToFit);
    g.restoreState();
}

void Pen::setFont (const juce::Font& f)
{
    fonts.back() = f;
    canvas.setFont ({ f.getHeightInPoints(), f.isBold(), f.isItalic() });
}

// The font JUCE's theme makes for it (JuceCanvas::fontFor), kept for getCurrentFont.
void Pen::setFont (kf::draw::Font f)
{
    fonts.back() = JuceCanvas::fontFor (f);
    canvas.setFont (f);
}

void Pen::fillAll (juce::Colour c)
{
    // JUCE's: the colour for this fill only.
    if (c.isTransparent()) return;
    saveState();
    setColour (c);
    fillAll();
    restoreState();
}

void Pen::strokePath (const juce::Path& p, const PathStrokeType& s)
{
    kf::draw::Stroke stroke;
    stroke.thickness = s.getStrokeThickness();
    stroke.joint = s.getJointStyle() == PathStrokeType::curved ? kf::draw::Stroke::Joint::Curved
                 : s.getJointStyle() == PathStrokeType::beveled ? kf::draw::Stroke::Joint::Beveled : kf::draw::Stroke::Joint::Mitered;
    stroke.end = s.getEndStyle() == PathStrokeType::square ? kf::draw::Stroke::End::Square
               : s.getEndStyle() == PathStrokeType::rounded ? kf::draw::Stroke::End::Rounded : kf::draw::Stroke::End::Butt;
    canvas.strokePath (pathOf (p), stroke);
}

// The views' paths are lines (lineTo, addTriangle): kept as they are. A curve,
// should one come, is made into lines as JUCE's own drawing would.
kf::draw::Path Pen::pathOf (const juce::Path& p)
{
    kf::draw::Path out;
    for (juce::Path::Iterator i (p); i.next();)
    {
        switch (i.elementType)
        {
            case juce::Path::Iterator::startNewSubPath: out.moveTo (i.x1, i.y1); break;
            case juce::Path::Iterator::lineTo: out.lineTo (i.x1, i.y1); break;
            case juce::Path::Iterator::closePath: out.close(); break;
            case juce::Path::Iterator::quadraticTo:
            case juce::Path::Iterator::cubicTo:
            {
                // Rare in these views: flatten the whole path instead.
                // A piece starts with each sub-path's first line (subPathIndex 0) and after
                // one closes: a closed curve's last line isn't "last in its sub-path" to JUCE
                // (its close comes after), so the next piece had been joined on to it.
                kf::draw::Path flat;
                PathFlatteningIterator f (p);
                bool first = true;
                while (f.next())
                {
                    if (first || f.subPathIndex == 0) flat.moveTo (f.x1, f.y1);
                    first = false;
                    flat.lineTo (f.x2, f.y2);
                    if (f.closesSubPath) { flat.close(); first = true; }
                }
                return flat;
            }
        }
    }
    return out;
}

kf::gpu::Pixels textPixels (const kf::gpu::TextItem& item, float margin, bool native)
{
    kf::gpu::Pixels out;
    const float s = item.scale;
    out.width = (int) std::ceil ((item.boxWidth + margin * 2) * s + item.offsetX);
    out.height = (int) std::ceil ((item.boxHeight + margin * 2) * s + item.offsetY);
    if (out.width <= 0 || out.height <= 0 || out.width > 16384 || out.height > 16384) return {};
    Image image = native ? Image (Image::ARGB, out.width, out.height, true, NativeImageType())
                         : Image (Image::ARGB, out.width, out.height, true, SoftwareImageType());
    {
        Graphics g (image);
        g.addTransform (AffineTransform::scale (s).translated (item.offsetX + margin * s, item.offsetY + margin * s));
        g.setColour (juce::Colour (item.argb));
        g.setFont (JuceCanvas::fontFor (item.font));
        const auto text = toJuceText (item.text);
        if (item.fitted)
            g.drawFittedText (text, Rectangle<int> (0, 0, (int) item.boxWidth, (int) item.boxHeight), Justification (item.justify), item.maxLines, item.minScale);
        else
            g.drawText (text, Rectangle<float> (0, 0, item.boxWidth, item.boxHeight), Justification (item.justify), item.ellipsis);
    }
    out.data.resize ((size_t) out.width * (size_t) out.height);
    const Image::BitmapData bits (image, Image::BitmapData::readOnly);
    for (int y = 0; y < out.height; ++y)
        std::memcpy (out.data.data() + (size_t) y * (size_t) out.width, bits.getLinePointer (y), (size_t) out.width * 4);
    return out;
}

bool cardDrawing()
{
    // On by default (0196, layer 6); KALIBRE_SOFTWARE_DRAWING=on draws everything with JUCE, as before.
    static const bool on = kf::system::environment ("KALIBRE_SOFTWARE_DRAWING") != "on";
    return on;
}

namespace
{
// KALIBRE_CARD_RENDERER=opengl: OpenGL where the system has another (the Mac),
// to try Linux's renderer on the real views.
std::unique_ptr<kf::gpu::Renderer> makeTheRenderer()
{
    return kf::system::environment ("KALIBRE_CARD_RENDERER") == "opengl"
               ? kf::gpu::makeOpenGLRenderer() : kf::gpu::makeRenderer();
}

// The renderer, made on a thread of its own as the window opens (getReady), so
// the window isn't held while its shaders are compiled (45 to 330 ms on the
// musician's Mac, more on CI's). Only the message thread asks for it.
struct Made
{
    std::function<std::unique_ptr<kf::gpu::Renderer>()> make = makeTheRenderer;
    std::unique_ptr<kf::gpu::Renderer> renderer;
    std::atomic<bool> made { false };
    std::thread maker;
    ~Made() { if (maker.joinable()) maker.join(); }
    void finish() { if (maker.joinable()) maker.join(); }   // waits, if it's being made
};
Made& made() { static Made m; return m; }
}

kf::gpu::Renderer* CardDrawing::renderer()
{
    auto& m = made();
    m.finish();
    if (! m.made) { m.renderer = m.make(); m.made = true; }
    return m.renderer.get();
}

kf::gpu::Renderer* CardDrawing::rendererIfReady()
{
    auto& m = made();
    if (m.maker.joinable() && ! m.made) return nullptr;   // still being made: this frame is the software's
    return renderer();
}

void CardDrawing::getReady()
{
    auto& m = made();
    if (! cardDrawing() || m.made || m.maker.joinable()) return;
    m.maker = std::thread ([&m]
    {
        m.renderer = m.make();
        m.made = true;
    });
}

void CardDrawing::remakeWith (std::function<std::unique_ptr<kf::gpu::Renderer>()> make)
{
    auto& m = made();
    m.finish();
    m.renderer.reset();
    m.made = false;
    m.make = make != nullptr ? std::move (make) : makeTheRenderer;
}

bool CardDrawing::render (int width, int height, float scale, bool nativeText, const std::function<void (Pen&)>& draw, kf::gpu::Pixels& out)
{
    Point<float> at;
    return render ({ 0, 0, width, height }, scale, nativeText, draw, out, at);
}

bool CardDrawing::render (Rectangle<int> part, float scale, bool nativeText, const std::function<void (Pen&)>& draw,
                          kf::gpu::Pixels& out, Point<float>& placedAt)
{
    auto* r = renderer();
    if (r == nullptr || part.isEmpty()) return false;
    // On whole pixels, so the picture lands on the screen's own.
    const int x0 = (int) std::floor ((float) part.getX() * scale), y0 = (int) std::floor ((float) part.getY() * scale);
    const int w = (int) std::ceil ((float) part.getRight() * scale) - x0, h = (int) std::ceil ((float) part.getBottom() * scale) - y0;
    placedAt = { (float) x0 / scale, (float) y0 / scale };
    if (batch == nullptr || batch->width != w || batch->height != h || batch->scale != scale)
    {
        batch = std::make_unique<kf::gpu::Batch> (w, h, scale);
        batch->makeText = [nativeText] (const kf::gpu::TextItem& item, float margin) { return textPixels (item, margin, nativeText); };
    }
    batch->clear();
    {
        kf::draw::Moved moved (*batch, placedAt.x, placedAt.y);
        Pen pen (moved);
        draw (pen);
    }
    const bool drawn = r->render (*batch, out);
    batch->forgetUnused();
    return drawn;
}

size_t CardDrawing::cardFrom()
{
    static const kf::String set = kf::system::environment ("KALIBRE_CARD_FROM");
    static const size_t from = set.isEmpty() ? byTime : (size_t) set.getLargeIntValue();
    return from;
}

namespace
{
// JUCE's drawing, counted. If the frame began by covering the whole view with an
// opaque colour, it stops (the calls after aren't drawn) once it passes `limit`
// calls: the card draws the whole frame over it at once, so a view turning heavy
// never waits for the software. (Counted, not timed: a clock read in here, even
// every 32 calls, made the arrangement's frames 0.45 ms slower on the Mac.)
class CountedJuce : public kf::draw::Canvas
{
public:
    CountedJuce (Graphics& g, size_t limitCalls, float width, float height)
        : canvas (g), limit (limitCalls), w (width), h (height) {}
    // What was kept and not yet brought back is, so JUCE's state is as it began.
    ~CountedJuce() { while (depth-- > 0) canvas.restore(); }
    size_t calls = 0;
    bool stopped = false;   // the calls past the limit weren't drawn
    const double started = kf::time::msCounterHiRes();
    size_t drawnCalls = 0;  // when it stopped: the calls drawn
    double drawnMs = 0;     // and how long they took

    // How long JUCE takes a call, in this view.
    double msPerCall() const
    {
        return stopped ? (drawnCalls > 0 ? drawnMs / (double) drawnCalls : 0.0)
                       : (calls > 0 ? (kf::time::msCounterHiRes() - started) / (double) calls : 0.0);
    }

    void setColour (kf::draw::Colour c) override { colour = c; if (pass()) canvas.setColour (c); }
    void setFont (kf::draw::Font f) override { if (pass()) canvas.setFont (f); }
    void fillAll() override { covers (true); if (pass()) canvas.fillAll(); }
    void fillRect (kf::draw::Rect r) override { covers (r.x <= 0 && r.y <= 0 && r.x + r.w >= w && r.y + r.h >= h); if (pass()) canvas.fillRect (r); }
    void drawRect (kf::draw::Rect r, float t) override { covers (false); if (pass()) canvas.drawRect (r, t); }
    void fillRoundedRect (kf::draw::Rect r, float c) override { covers (false); if (pass()) canvas.fillRoundedRect (r, c); }
    void drawRoundedRect (kf::draw::Rect r, float c, float t) override { covers (false); if (pass()) canvas.drawRoundedRect (r, c, t); }
    void fillEllipse (kf::draw::Rect r) override { covers (false); if (pass()) canvas.fillEllipse (r); }
    void drawEllipse (kf::draw::Rect r, float t) override { covers (false); if (pass()) canvas.drawEllipse (r, t); }
    void drawLine (kf::draw::Point a, kf::draw::Point b, float t) override { covers (false); if (pass()) canvas.drawLine (a, b, t); }
    void fillPath (const kf::draw::Path& p) override { covers (false); if (pass()) canvas.fillPath (p); }
    void strokePath (const kf::draw::Path& p, kf::draw::Stroke st) override { covers (false); if (pass()) canvas.strokePath (p, st); }
    void drawText (const kf::String& t, kf::draw::Rect r, int j, bool e) override { covers (false); if (pass()) canvas.drawText (t, r, j, e); }
    void drawFittedText (const kf::String& t, kf::draw::Rect r, int j, int l, float m) override { covers (false); if (pass()) canvas.drawFittedText (t, r, j, l, m); }
    void save() override { if (pass()) { canvas.save(); ++depth; } }
    void restore() override { if (pass()) { canvas.restore(); --depth; } }
    void clipTo (kf::draw::Rect r) override { if (! drawn) clipped = true; if (pass()) canvas.clipTo (r); }
    float textWidth (const kf::String& t, kf::draw::Font f) override { return canvas.textWidth (t, f); }
    void drawPicture (const kf::draw::PictureRef& p, kf::draw::Rect r, float o) override
    {
        covers (false);   // a picture may be see-through
        if (pass()) canvas.drawPicture (p, r, o);
    }

private:
    JuceCanvas canvas;
    size_t limit;
    float w, h;
    kf::draw::Colour colour;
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
        if (! stopped && opaque)
        {
            if (calls > limit) stop();
        }
        return ! stopped;
    }
    void stop()
    {
        stopped = true;
        drawnCalls = calls - 1;
        drawnMs = kf::time::msCounterHiRes() - started;
    }
};
}

bool CardDrawing::paint (Graphics& g, const Component& view, const std::function<void (Pen&)>& draw)
{
    lastOnCard = false;
    auto* ready = cardDrawing() ? rendererIfReady() : nullptr;
    if (ready == nullptr || ! ready->onCard()) return false;
    const bool byCalls = from != byTime;
    const float scale = kf::largest (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    // The frame on the card, its calls counted on the way.
    auto onCard = [&]
    {
        const double t0 = kf::time::msCounterHiRes();
        size_t calls = 0;
        // Only the part JUCE asks for (a strip by the playhead, say): JUCE's own
        // drawing passes over the rest as quickly.
        const auto part = g.getClipBounds().getIntersection (view.getLocalBounds());
        Point<float> at;
        if (! render (part, scale, true, [&] (Pen& p)
            {
                kf::draw::Counted counted (p.canvas);
                Pen pen (counted);
                draw (pen);
                calls = counted.calls;
            }, pixels, at))
            return false;
        if (! picture.isValid() || picture.getWidth() != pixels.width || picture.getHeight() != pixels.height)
            picture = Image (Image::ARGB, pixels.width, pixels.height, false);
        {
            const Image::BitmapData bits (picture, Image::BitmapData::writeOnly);
            for (int y = 0; y < pixels.height; ++y)
                std::memcpy (bits.getLinePointer (y), pixels.data.data() + (size_t) y * (size_t) pixels.width, (size_t) pixels.width * 4);
        }
        {
            Graphics::ScopedSaveState keep (g);
            g.setOpacity (1.0f);   // a picture is drawn with the colour's opacity: whatever JUCE began with
            g.setImageResamplingQuality (Graphics::lowResamplingQuality);
            g.drawImageTransformed (picture, AffineTransform::scale (1.0f / scale).translated (at));
        }
        cardMs = cardMs * 0.75 + (kf::time::msCounterHiRes() - t0) * 0.25;
        // Stays the card's while it's the quicker (by calls: while a frame has at least
        // half as many, so scrolling past a sparse bar doesn't go back and forth).
        heavy = byCalls ? (from == 0 || calls >= from / 2)
                        : cardIsQuicker ((double) calls * softMsPerCall, cardMs, true);
        lastOnCard = true;
        return true;
    };
    if (heavy && onCard()) return true;
    // JUCE draws it, timed and counted for the next. A light frame is quicker in
    // software than the card's fixed cost (a picture made, copied back and put on
    // screen, 3 to 4 ms on a Retina screen). Nothing is kept.
    {
        // By time: as many calls as the software draws in the card's time (and a margin),
        // from the view's own time a call; until that's known, 4,000 (layer 3's measure).
        // A view's first frame is JUCE's all through: stopping it part-way left JUCE's
        // text drawing unready, and every frame after 0.6 ms slower (the arrangement
        // on the Mac, 0196 layer 6).
        const size_t limit = ! painted ? SIZE_MAX
                           : byCalls ? from
                           : softMsPerCall > 0 ? (size_t) std::min (1.0e9, cardMs * 1.25 / softMsPerCall) : (size_t) 4000;
        painted = true;
        CountedJuce counted (g, limit, (float) view.getWidth(), (float) view.getHeight());
        {
            Pen pen (counted);
            draw (pen);
        }
        const double ms = kf::time::msCounterHiRes() - counted.started;
        if (counted.calls >= 32) softMsPerCall = counted.msPerCall();
        heavy = byCalls ? (from == 0 || counted.calls >= from) : (counted.stopped || cardIsQuicker (ms, cardMs, false));
        if (! counted.stopped) return true;
    }
    // Heavy part-way: the card draws the whole frame over what JUCE began.
    if (onCard()) return true;
    // The card couldn't (lost, out of memory): JUCE draws all of it.
    heavy = false;
    JuceCanvas canvas (g);
    Pen pen (canvas);
    draw (pen);
    return true;
}
}

