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
}
