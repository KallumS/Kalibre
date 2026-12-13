// kf::draw meets JUCE (stage 5, layer 2, decision 0196): docs/framework/draw.md.

#include "DrawJuce.h"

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
    auto font = juce::Font (FontOptions().withPointHeight (f.height));
    return f.bold ? font.boldened() : font;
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

void Pen::setFont (const juce::Font& f)
{
    fonts.back() = f;
    canvas.setFont ({ f.getHeightInPoints(), f.isBold() });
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
                kf::draw::Path flat;
                PathFlatteningIterator f (p);
                bool first = true;
                while (f.next())
                {
                    if (first) { flat.moveTo (f.x1, f.y1); first = false; }
                    flat.lineTo (f.x2, f.y2);
                    if (f.closesSubPath) flat.close();
                    if (f.isLastInSubpath()) first = true;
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
    static const bool on = SystemStats::getEnvironmentVariable ("KALIBRE_CARD_DRAWING", {}) == "on";
    return on;
}

kf::gpu::Renderer* CardDrawing::renderer()
{
    // Made once, on the message thread, the first time a view asks.
    // KALIBRE_CARD_RENDERER=opengl: OpenGL where the system has another (the Mac),
    // to try Linux's renderer on the real views.
    static auto r = SystemStats::getEnvironmentVariable ("KALIBRE_CARD_RENDERER", {}) == "opengl"
                        ? kf::gpu::makeOpenGLRenderer() : kf::gpu::makeRenderer();
    return r.get();
}

bool CardDrawing::render (int width, int height, float scale, bool nativeText, const std::function<void (Pen&)>& draw, kf::gpu::Pixels& out)
{
    auto* r = renderer();
    if (r == nullptr || width <= 0 || height <= 0) return false;
    const int w = (int) std::ceil ((float) width * scale), h = (int) std::ceil ((float) height * scale);
    if (batch == nullptr || batch->width != w || batch->height != h || batch->scale != scale)
    {
        batch = std::make_unique<kf::gpu::Batch> (w, h, scale);
        batch->makeText = [nativeText] (const kf::gpu::TextItem& item, float margin) { return textPixels (item, margin, nativeText); };
    }
    batch->clear();
    {
        Pen pen (*batch);
        draw (pen);
    }
    const bool drawn = r->render (*batch, out);
    batch->forgetUnused();
    return drawn;
}

size_t CardDrawing::cardFrom()
{
    static const size_t from = (size_t) SystemStats::getEnvironmentVariable ("KALIBRE_CARD_FROM", "4000").getLargeIntValue();
    return from;
}

bool CardDrawing::paint (Graphics& g, const Component& view, const std::function<void (Pen&)>& draw)
{
    if (! cardDrawing() || renderer() == nullptr || ! renderer()->onCard()) return false;
    // Kept first: a light frame is quicker in software than the card's fixed cost
    // (a picture made, copied back and put on screen, 3 to 4 ms on a Retina screen).
    list.clear();
    {
        Pen pen (list);
        draw (pen);
    }
    if (list.size() < cardFrom())
    {
        JuceCanvas canvas (g);
        list.playTo (canvas);
        return true;
    }
    const float scale = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! render (view.getWidth(), view.getHeight(), scale, true, [this] (Pen& p) { list.playTo (p.canvas); }, pixels)) return false;
    if (! picture.isValid() || picture.getWidth() != pixels.width || picture.getHeight() != pixels.height)
        picture = Image (Image::ARGB, pixels.width, pixels.height, false);
    {
        const Image::BitmapData bits (picture, Image::BitmapData::writeOnly);
        for (int y = 0; y < pixels.height; ++y)
            std::memcpy (bits.getLinePointer (y), pixels.data.data() + (size_t) y * (size_t) pixels.width, (size_t) pixels.width * 4);
    }
    Graphics::ScopedSaveState keep (g);
    g.setImageResamplingQuality (Graphics::lowResamplingQuality);
    g.drawImageTransformed (picture, AffineTransform::scale (1.0f / scale));
    return true;
}
}

