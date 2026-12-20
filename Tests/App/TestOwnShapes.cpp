// kf::draw::Shape (0199 layer 7, piece 6, step 11) held to JUCE's Path: the same calls
// made by chance on both, then each cut into lines as the views draw it (JUCE's path
// read as Kalibre's Pen read it, kal::pathOf), its bounds, and its fit; with
// kf::draw::Placement against JUCE's RectanglePlacement, a font's JUCE height and ascent,
// and the menus' tick against LookAndFeel_V4's.
#include "Check.h"
#include "Chance.h"
#include "References.h"
#include "Shape.h"
#include "Theme.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include "DrawJuce.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

// Since piece 8 one scene runs on either side and JUCE's answers are kept
// (Tests/App/References/shapes/): the shapes' a file per system, as their arcs rest on the
// system's own sines and cosines.
namespace
{
namespace refs = kal::testing::references;

std::string exact (float v)
{
    char b[32];
    std::snprintf (b, sizeof b, "%a", (double) v);
    return b;
}
std::string linesOf (const kf::draw::Path& p)
{
    std::string out;
    for (auto& piece : p.pieces)
    {
        for (auto& pt : piece.points) out += exact (pt.x) + "," + exact (pt.y) + " ";
        out += piece.closed ? "closed;" : "open;";
    }
    return out;
}
std::string rectOf (float x, float y, float w, float h) { return exact (x) + " " + exact (y) + " " + exact (w) + " " + exact (h); }

struct Chance
{
    std::mt19937 rng { 199011 };
    float any (float lo, float hi) { return kal::testing::Uniform<float> (lo, hi) (rng); }
    int upTo (int n) { return kal::testing::Uniform<int> (0, n) (rng); }
};

// Each side's shapes: the calls Kalibre's views make.
struct KfShapes
{
    using Shape = kf::draw::Shape;
    static void start (Shape& s, float x, float y) { s.startNewSubPath (x, y); }
    static void line (Shape& s, float x, float y) { s.lineTo (x, y); }
    static void quadratic (Shape& s, float x, float y, float x2, float y2) { s.quadraticTo (x, y, x2, y2); }
    static void cubic (Shape& s, float x, float y, float x2, float y2, float x3, float y3) { s.cubicTo (x, y, x2, y2, x3, y3); }
    static void close (Shape& s) { s.closeSubPath(); }
    static void rectangle (Shape& s, float x, float y, float w, float h) { s.addRectangle (x, y, w, h); }
    static void rounded (Shape& s, float x, float y, float w, float h, float corner) { s.addRoundedRectangle (x, y, w, h, corner); }
    static void triangle (Shape& s, float x, float y, float x2, float y2, float x3, float y3) { s.addTriangle (x, y, x2, y2, x3, y3); }
    static void ellipse (Shape& s, float x, float y, float w, float h) { s.addEllipse (x, y, w, h); }
    static void centredArc (Shape& s, float x, float y, float w, float h, float from, float to, bool asNew) { s.addCentredArc (x, y, w, h, from, to, asNew); }
    static void arc (Shape& s, float x, float y, float w, float h, float from, float to, bool asNew) { s.addArc (x, y, w, h, from, to, asNew); }
    static void pie (Shape& s, float x, float y, float w, float h, float from, float to, float inner) { s.addPieSegment ({ x, y, w, h }, from, to, inner); }
    static void arrow (Shape& s, float x, float y, float x2, float y2, float thick, float headW, float headL) { s.addArrow ({ x, y, x2, y2 }, thick, headW, headL); }
    static void star (Shape& s, float x, float y, int points, float inner, float outer, float start) { s.addStar ({ x, y }, points, inner, outer, start); }
    static void transform (Shape& s, float sx, float sy, float dx, float dy) { s.applyTransform (kf::draw::Affine::scale (sx, sy).translated (dx, dy)); }
    static std::string lines (const Shape& s) { return linesOf (s.lines()); }
    static bool empty (const Shape& s) { return s.isEmpty(); }
    static std::string bounds (const Shape& s) { const auto r = s.bounds(); return rectOf (r.x, r.y, r.w, r.h); }
    static bool boundsEmpty (const Shape& s) { const auto r = s.bounds(); return r.w <= 0 || r.h <= 0; }
    static std::string fit (const Shape& s, float x, float y, float w, float h, bool keep, int justify)
    {
        const auto t = s.transformToFit ({ x, y, w, h }, keep, justify);
        return exact (t.m00) + " " + exact (t.m01) + " " + exact (t.m02) + " " + exact (t.m10) + " " + exact (t.m11) + " " + exact (t.m12);
    }
    static std::string tick (float height) { const auto t = kal::theme::tickShape (height); const auto r = t.bounds(); return linesOf (t.lines()) + rectOf (r.x, r.y, r.w, r.h); }
    static std::string placed (int flags, float sx, float sy, float sw, float sh, float ix, float iy, float iw, float ih)
    {
        const auto r = kf::draw::Placement (flags).appliedTo ({ sx, sy, sw, sh }, { ix, iy, iw, ih });
        return rectOf (r.x, r.y, r.w, r.h);
    }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceShapes
{
    using Shape = juce::Path;
    static void start (Shape& s, float x, float y) { s.startNewSubPath (x, y); }
    static void line (Shape& s, float x, float y) { s.lineTo (x, y); }
    static void quadratic (Shape& s, float x, float y, float x2, float y2) { s.quadraticTo (x, y, x2, y2); }
    static void cubic (Shape& s, float x, float y, float x2, float y2, float x3, float y3) { s.cubicTo (x, y, x2, y2, x3, y3); }
    static void close (Shape& s) { s.closeSubPath(); }
    static void rectangle (Shape& s, float x, float y, float w, float h) { s.addRectangle (x, y, w, h); }
    static void rounded (Shape& s, float x, float y, float w, float h, float corner) { s.addRoundedRectangle (x, y, w, h, corner); }
    static void triangle (Shape& s, float x, float y, float x2, float y2, float x3, float y3) { s.addTriangle (x, y, x2, y2, x3, y3); }
    static void ellipse (Shape& s, float x, float y, float w, float h) { s.addEllipse (x, y, w, h); }
    static void centredArc (Shape& s, float x, float y, float w, float h, float from, float to, bool asNew) { s.addCentredArc (x, y, w, h, 0.0f, from, to, asNew); }
    static void arc (Shape& s, float x, float y, float w, float h, float from, float to, bool asNew) { s.addArc (x, y, w, h, from, to, asNew); }
    static void pie (Shape& s, float x, float y, float w, float h, float from, float to, float inner) { s.addPieSegment ({ x, y, w, h }, from, to, inner); }
    static void arrow (Shape& s, float x, float y, float x2, float y2, float thick, float headW, float headL) { s.addArrow ({ x, y, x2, y2 }, thick, headW, headL); }
    static void star (Shape& s, float x, float y, int points, float inner, float outer, float start) { s.addStar ({ x, y }, points, inner, outer, start); }
    static void transform (Shape& s, float sx, float sy, float dx, float dy) { s.applyTransform (juce::AffineTransform::scale (sx, sy).translated (dx, dy)); }
    static std::string lines (const Shape& s) { return linesOf (kal::pathOf (s)); }   // read as Kalibre's Pen read JUCE's
    static bool empty (const Shape& s) { return s.isEmpty(); }
    static std::string bounds (const Shape& s) { const auto r = s.getBounds(); return rectOf (r.getX(), r.getY(), r.getWidth(), r.getHeight()); }
    static bool boundsEmpty (const Shape& s) { return s.getBounds().isEmpty(); }
    static std::string fit (const Shape& s, float x, float y, float w, float h, bool keep, int justify)
    {
        const auto t = s.getTransformToScaleToFit ({ x, y, w, h }, keep, juce::Justification (justify));
        return exact (t.mat00) + " " + exact (t.mat01) + " " + exact (t.mat02) + " " + exact (t.mat10) + " " + exact (t.mat11) + " " + exact (t.mat12);
    }
    static std::string tick (float height)
    {
        juce::LookAndFeel_V4 look;
        const auto t = look.getTickShape (height);
        const auto r = t.getBounds();
        return linesOf (kal::pathOf (t)) + rectOf (r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }
    static std::string placed (int flags, float sx, float sy, float sw, float sh, float ix, float iy, float iw, float ih)
    {
        const auto r = juce::RectanglePlacement (flags).appliedTo (juce::Rectangle<float> (sx, sy, sw, sh), juce::Rectangle<float> (ix, iy, iw, ih));
        return rectOf (r.getX(), r.getY(), r.getWidth(), r.getHeight());
    }
};
#endif

// 20,000 shapes made by chance, each its lines, bounds and fit in a box, a line each.
template <typename X>
std::vector<std::string> shapes()
{
    Chance c;
    std::vector<std::string> said;
    for (int n = 0; n < 20000; ++n)
    {
        typename X::Shape s;
        const int calls = 1 + c.upTo (5);
        for (int k = 0; k < calls; ++k)
        {
            const int kind = c.upTo (14);
            const float x = c.any (-50, 400), y = c.any (-50, 300), w = c.any (-20, 200), h = c.any (-20, 150);
            const float x2 = c.any (-50, 400), y2 = c.any (-50, 300), x3 = c.any (-50, 400), y3 = c.any (-50, 300);
            const float from = c.any (-7, 7), to = c.any (-7, 7);
            switch (kind)
            {
                case 0: X::start (s, x, y); break;
                case 1: X::line (s, x, y); break;
                case 2: X::quadratic (s, x, y, x2, y2); break;
                case 3: X::cubic (s, x, y, x2, y2, x3, y3); break;
                case 4: X::close (s); break;
                case 5: X::rectangle (s, x, y, w, h); break;
                case 6: { const float corner = c.any (0, 40); X::rounded (s, x, y, std::abs (w), std::abs (h), corner); break; }
                case 7: X::triangle (s, x, y, x2, y2, x3, y3); break;
                case 8: X::ellipse (s, x, y, w, h); break;
                case 9: { const bool asNew = c.upTo (1) == 0; X::centredArc (s, x, y, w, h, from, to, asNew); break; }
                case 10: { const bool asNew = c.upTo (1) == 0; X::arc (s, x, y, w, h, from, to, asNew); break; }
                case 11:
                {
                    // Whole circles too (the stereo split's), with a hole or without.
                    const float end = c.upTo (3) == 0 ? from + 6.2831853f : to;
                    const float inner = c.upTo (1) == 0 ? 0.0f : c.any (0.1f, 0.9f);
                    X::pie (s, x, y, std::abs (w), std::abs (h), from, end, inner);
                    break;
                }
                case 12:
                {
                    const float thick = c.any (0.5f, 6), headW = c.any (1, 12), headL = c.any (1, 12);
                    X::arrow (s, x, y, x2, y2, thick, headW, headL);
                    break;
                }
                case 13:
                {
                    const int points = 2 + c.upTo (6);
                    const float inner = c.any (1, 20), outer = c.any (1, 40), start = c.any (-3, 3);
                    X::star (s, x, y, points, inner, outer, start);
                    break;
                }
                default:
                {
                    const float sx = c.any (0.2f, 3), sy = c.any (0.2f, 3), dx = c.any (-40, 40), dy = c.any (-40, 40);
                    X::transform (s, sx, sy, dx, dy);
                    break;
                }
            }
        }
        std::string line = X::lines (s) + "|" + std::to_string (X::empty (s));
        if (! X::empty (s)) line += "|" + X::bounds (s);
        // Fitted into a box, proportions kept (each way justified) or not.
        const float bx = c.any (0, 100), by = c.any (0, 100), bw = c.any (1, 200), bh = c.any (1, 200);
        // Each draw a statement of its own: C++ leaves the order of a call's arguments, and of
        // + * |'s two sides, to the compiler, and Windows' and Linux's draw them the other
        // way round from the Mac's (Build 908).
        const int across = c.upTo (2) == 0 ? kf::draw::left : c.upTo (1) == 0 ? kf::draw::right : kf::draw::centredX;
        const int down = c.upTo (2) == 0 ? kf::draw::top : c.upTo (1) == 0 ? kf::draw::bottom : kf::draw::centredY;
        const int justify = across | down;
        const bool keep = c.upTo (1) == 0;
        if (! X::boundsEmpty (s)) line += "|" + X::fit (s, bx, by, bw, bh, keep, justify);
        said.push_back (line);
    }
    return said;
}

// The menus' tick at three heights, and 20,000 rectangles placed in others by chance.
template <typename X>
std::vector<std::string> placements()
{
    std::vector<std::string> said;
    for (float height : { 1.0f, 0.75f, 13.0f }) said.push_back (X::tick (height));
    Chance c;
    const int flags[] = { 1, 2, 4, 8, 16, 32, 64, 128, 256, 512 };
    for (int n = 0; n < 20000; ++n)
    {
        int f = 0;
        for (int bit : flags) if (c.upTo (3) == 0) f |= bit;
        const float sx = c.any (-50, 50), sy = c.any (-50, 50), sw = c.upTo (20) == 0 ? 0.0f : c.any (0, 400), sh = c.any (0, 300);
        const float ix = c.any (-50, 50), iy = c.any (-50, 50), iw = c.any (0, 400), ih = c.any (0, 300);
        said.push_back (X::placed (f, sx, sy, sw, sh, ix, iy, iw, ih));
    }
    return said;
}

// A shape's line in short, for keeping: each piece's count of points, open or closed, and
// the sums of its points; the bounds and fit as they were. Kept whole (the
// lines themselves would be 68 MB) and compared within a tolerance (References.h's
// nearlyTheSame: an optimised build rounds a few points of an arc a last bit apart).
std::string summaryOf (const std::string& line)
{
    const auto bar = line.find ('|');
    std::string points;
    for (char c : line.substr (0, bar)) { points += c; if (c == ';') points += ' '; }   // "open;" apart from the next point
    std::string out, word;
    int count = 0;
    double sx = 0, sy = 0;
    char b[160];
    auto take = [&]
    {
        if (word.empty()) return;
        if (word.back() == ';')
        {
            std::snprintf (b, sizeof b, "%d%c %.10g,%.10g;", count, word[0], sx, sy);   // o or c: open or closed
            out += b;
            count = 0; sx = sy = 0;
        }
        else
        {
            const auto comma = word.find (',');
            const double x = std::strtod (word.c_str(), nullptr), y = std::strtod (word.c_str() + comma + 1, nullptr);
            ++count;
            sx += x; sy += y;
        }
        word.clear();
    };
    for (char c : points) { if (c == ' ') take(); else word += c; }
    take();
    // The bounds and fit, as decimals (shorter than hex, and as near).
    if (bar != std::string::npos)
        for (size_t i = bar; i < line.size();)
        {
            const char c = line[i];
            if (c == '|' || c == ' ') { out += c; ++i; continue; }
            char* end = nullptr;
            const double v = std::strtod (line.c_str() + i, &end);
            if (end == line.c_str() + i) { out += c; ++i; continue; }
            std::snprintf (b, sizeof b, "%.9g", v);
            out += b;
            i = (size_t) (end - line.c_str());
        }
    return out;
}

std::vector<std::string> summariesOf (const std::vector<std::string>& lines)
{
    std::vector<std::string> out;
    out.reserve (lines.size());
    for (auto& l : lines) out.push_back (summaryOf (l));
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): Kalibre's own shapes are JUCE's paths: the same calls made by chance cut into the same lines, with the same bounds and fits")
{
    const auto ours = shapes<KfShapes>();
    std::vector<std::string> juces;
   #if KALIBRE_TESTS_ASK_JUCE
    // While JUCE is here: every point, to the bit, built alike.
    juces = summariesOf (shapes<JuceShapes>());
    {
        const auto juceLines = shapes<JuceShapes>();
        int live = 0;
        for (size_t i = 0; i < std::max (ours.size(), juceLines.size()); ++i)
            if ((i >= ours.size() || i >= juceLines.size() || ours[i] != juceLines[i]) && ++live <= 5)
                std::printf ("  case %d differs from JUCE's own: %s\n", (int) i, i < ours.size() ? ours[i].substr (0, 300).c_str() : "(none)");
        std::printf ("    to the bit against JUCE's own: %d differ\n", live);
        CHECK_EQ (live, 0);
    }
    refs::keepNearOnThisSystem ("shapes/summaries", juces);
   #endif
    const int apart = refs::differingNearOnThisSystem ("shapes/summaries", summariesOf (ours), juces);
    std::printf ("    20000 shapes made by chance, their lines, bounds and fits: %d differ\n", apart);
    CHECK_EQ (apart, 0);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the menus' tick is LookAndFeel_V4's, and a rectangle placed in another is placed as JUCE's RectanglePlacement places it")
{
   #if KALIBRE_TESTS_ASK_JUCE
    refs::keepLines ("shapes/placements.txt", placements<JuceShapes>());
   #endif
    const auto ours = placements<KfShapes>();
    const int apart = refs::differingLines ("shapes/placements.txt", ours);
    std::printf ("    the tick at 3 heights and 20000 placements made by chance: %d differ\n", apart);
    CHECK_EQ (apart, 0);
}

#if KALIBRE_TESTS_ASK_JUCE   // JUCE's fonts: with JUCE's drawing, in step e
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
#endif
