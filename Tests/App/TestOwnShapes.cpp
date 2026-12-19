// kf::draw::Shape (0199 layer 7, piece 6, step 11) held to JUCE's Path: the same calls
// made by chance on both, then each cut into lines as the views draw it (JUCE's path
// read as Kalibre's Pen read it, kal::pathOf), its bounds, and its fit; with
// kf::draw::Placement against JUCE's RectanglePlacement, a font's JUCE height and ascent,
// and the menus' tick against LookAndFeel_V4's.
#include "Check.h"
#include "DrawJuce.h"
#include "Shape.h"
#include "Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <random>
#include <string>

namespace
{
bool sameLines (const kf::draw::Path& a, const kf::draw::Path& b)
{
    if (a.pieces.size() != b.pieces.size()) return false;
    for (size_t k = 0; k < a.pieces.size(); ++k)
        if (a.pieces[k].points != b.pieces[k].points || a.pieces[k].closed != b.pieces[k].closed) return false;
    return true;
}

bool sameAffine (const kf::draw::Affine& a, const juce::AffineTransform& t)
{
    return a.m00 == t.mat00 && a.m01 == t.mat01 && a.m02 == t.mat02 && a.m10 == t.mat10 && a.m11 == t.mat11 && a.m12 == t.mat12;
}

bool sameRect (kf::draw::Rect a, juce::Rectangle<float> b) { return a.x == b.getX() && a.y == b.getY() && a.w == b.getWidth() && a.h == b.getHeight(); }

struct Chance
{
    std::mt19937 rng { 199011 };
    float any (float lo, float hi) { return std::uniform_real_distribution<float> (lo, hi) (rng); }
    int upTo (int n) { return std::uniform_int_distribution<int> (0, n) (rng); }
};
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): Kalibre's own shapes are JUCE's paths: the same calls made by chance cut into the same lines, with the same bounds and fits")
{
    Chance c;
    int differ = 0, boundsDiffer = 0, fitsDiffer = 0;
    const char* firstDiffer = nullptr;
    const char* names[] = { "start", "line", "quadratic", "cubic", "close", "rectangle", "rounded rectangle", "triangle", "ellipse",
                            "centred arc", "arc", "pie segment", "arrow", "star", "transform" };
    for (int n = 0; n < 20000; ++n)
    {
        juce::Path theirs;
        kf::draw::Shape own;
        const int calls = 1 + c.upTo (5);
        const char* last = nullptr;
        for (int k = 0; k < calls; ++k)
        {
            const int kind = c.upTo (14);
            last = names[kind];
            const float x = c.any (-50, 400), y = c.any (-50, 300), w = c.any (-20, 200), h = c.any (-20, 150);
            const float x2 = c.any (-50, 400), y2 = c.any (-50, 300), x3 = c.any (-50, 400), y3 = c.any (-50, 300);
            const float from = c.any (-7, 7), to = c.any (-7, 7);
            switch (kind)
            {
                case 0: theirs.startNewSubPath (x, y); own.startNewSubPath (x, y); break;
                case 1: theirs.lineTo (x, y); own.lineTo (x, y); break;
                case 2: theirs.quadraticTo (x, y, x2, y2); own.quadraticTo (x, y, x2, y2); break;
                case 3: theirs.cubicTo (x, y, x2, y2, x3, y3); own.cubicTo (x, y, x2, y2, x3, y3); break;
                case 4: theirs.closeSubPath(); own.closeSubPath(); break;
                case 5: theirs.addRectangle (x, y, w, h); own.addRectangle (x, y, w, h); break;
                case 6:
                {
                    const float corner = c.any (0, 40), aw = std::abs (w), ah = std::abs (h);
                    theirs.addRoundedRectangle (x, y, aw, ah, corner);
                    own.addRoundedRectangle (x, y, aw, ah, corner);
                    break;
                }
                case 7: theirs.addTriangle (x, y, x2, y2, x3, y3); own.addTriangle (x, y, x2, y2, x3, y3); break;
                case 8: theirs.addEllipse (x, y, w, h); own.addEllipse (x, y, w, h); break;
                case 9:
                {
                    const bool asNew = c.upTo (1) == 0;
                    theirs.addCentredArc (x, y, w, h, 0.0f, from, to, asNew);
                    own.addCentredArc (x, y, w, h, from, to, asNew);
                    break;
                }
                case 10:
                {
                    const bool asNew = c.upTo (1) == 0;
                    theirs.addArc (x, y, w, h, from, to, asNew);
                    own.addArc (x, y, w, h, from, to, asNew);
                    break;
                }
                case 11:
                {
                    // Whole circles too (the stereo split's), with a hole or without.
                    const float end = c.upTo (3) == 0 ? from + 6.2831853f : to;
                    const float inner = c.upTo (1) == 0 ? 0.0f : c.any (0.1f, 0.9f);
                    theirs.addPieSegment ({ x, y, std::abs (w), std::abs (h) }, from, end, inner);
                    own.addPieSegment ({ x, y, std::abs (w), std::abs (h) }, from, end, inner);
                    break;
                }
                case 12:
                {
                    const float thick = c.any (0.5f, 6), headW = c.any (1, 12), headL = c.any (1, 12);
                    theirs.addArrow ({ x, y, x2, y2 }, thick, headW, headL);
                    own.addArrow ({ x, y, x2, y2 }, thick, headW, headL);
                    break;
                }
                case 13:
                {
                    const int points = 2 + c.upTo (6);
                    const float inner = c.any (1, 20), outer = c.any (1, 40), start = c.any (-3, 3);
                    theirs.addStar ({ x, y }, points, inner, outer, start);
                    own.addStar ({ x, y }, points, inner, outer, start);
                    break;
                }
                default:
                {
                    const float sx = c.any (0.2f, 3), sy = c.any (0.2f, 3), dx = c.any (-40, 40), dy = c.any (-40, 40);
                    theirs.applyTransform (juce::AffineTransform::scale (sx, sy).translated (dx, dy));
                    own.applyTransform (kf::draw::Affine::scale (sx, sy).translated (dx, dy));
                    break;
                }
            }
        }
        if (! sameLines (own.lines(), kal::pathOf (theirs)) || own.isEmpty() != theirs.isEmpty())
        {
            if (firstDiffer == nullptr) firstDiffer = last;
            ++differ;
        }
        if (! theirs.isEmpty() && ! sameRect (own.bounds(), theirs.getBounds())) ++boundsDiffer;
        // Fitted into a box, proportions kept (each way justified) or not.
        const juce::Rectangle<float> box (c.any (0, 100), c.any (0, 100), c.any (1, 200), c.any (1, 200));
        const int justify = (c.upTo (2) == 0 ? kf::draw::left : c.upTo (1) == 0 ? kf::draw::right : kf::draw::centredX)
                          | (c.upTo (2) == 0 ? kf::draw::top : c.upTo (1) == 0 ? kf::draw::bottom : kf::draw::centredY);
        const bool keep = c.upTo (1) == 0;
        if (! theirs.getBounds().isEmpty()
            && ! sameAffine (own.transformToFit ({ box.getX(), box.getY(), box.getWidth(), box.getHeight() }, keep, justify),
                             theirs.getTransformToScaleToFit (box, keep, juce::Justification (justify))))
            ++fitsDiffer;
    }
    std::printf ("    20000 shapes made by chance: %d cut into other lines (first: %s), %d with other bounds, %d fitted otherwise\n", differ,
                 firstDiffer != nullptr ? firstDiffer : "none", boundsDiffer, fitsDiffer);
    CHECK_EQ (differ, 0);
    CHECK_EQ (boundsDiffer, 0);
    CHECK_EQ (fitsDiffer, 0);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the menus' tick is LookAndFeel_V4's, and a rectangle placed in another is placed as JUCE's RectanglePlacement places it")
{
    for (float height : { 1.0f, 0.75f, 13.0f })
    {
        juce::LookAndFeel_V4 look;
        CHECK (sameLines (kal::theme::tickShape (height).lines(), kal::pathOf (look.getTickShape (height))));
        CHECK (sameRect (kal::theme::tickShape (height).bounds(), look.getTickShape (height).getBounds()));
    }
    Chance c;
    int differ = 0;
    const int flags[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512 };
    for (int n = 0; n < 20000; ++n)
    {
        int f = 0;
        for (int bit : flags) if (c.upTo (3) == 0) f |= bit;
        const juce::Rectangle<float> source (c.any (-50, 50), c.any (-50, 50), c.upTo (20) == 0 ? 0.0f : c.any (0, 400), c.any (0, 300)),
                                     into (c.any (-50, 50), c.any (-50, 50), c.any (0, 400), c.any (0, 300));
        const auto theirs = juce::RectanglePlacement (f).appliedTo (source, into);
        const auto own = kf::draw::Placement (f).appliedTo ({ source.getX(), source.getY(), source.getWidth(), source.getHeight() },
                                                           { into.getX(), into.getY(), into.getWidth(), into.getHeight() });
        if (! sameRect (own, theirs)) ++differ;
    }
    std::printf ("    20000 placements made by chance: %d differ\n", differ);
    CHECK_EQ (differ, 0);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): a font's height and ascent by Kalibre's own measuring are JUCE's Font::getHeight and getAscent, with JUCE's shaper and the system's own")
{
    kf::draw::Measurer* before = &kf::draw::measurer();
    float most = 0;
    int tried = 0;
    for (auto* m : { &kal::juceMeasurer(), &kf::draw::systemMeasurer() })
    {
        kf::draw::setMeasurer (m);
        for (float points : { 8.0f, 11.0f, 13.0f, 14.5f, 20.0f, 33.0f })
            for (bool bold : { false, true })
            {
                const kf::draw::Font f { points, bold };
                const auto j = kal::JuceCanvas::fontFor (f);
                most = std::max ({ most, std::abs (kf::draw::heightOf (f) - j.getHeight()), std::abs (kf::draw::ascentOf (f) - j.getAscent()) });
                // And back: a font of JUCE's height is that high.
                most = std::max (most, std::abs (kf::draw::heightOf (kf::draw::ofHeight (points, f)) - points));
                ++tried;
            }
    }
    kf::draw::setMeasurer (before);
    std::printf ("    %d fonts: the most apart %.4f\n", tried, most);
    CHECK (most < 0.01f);
}
