// kf::draw's List and kf::gpu's Batch and renderer (stage 5, decision 0196).

#include "Check.h"
#include "Draw.h"
#include "Gpu.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <memory>
#include <vector>

namespace
{
// Every renderer this system has: its own (Metal, Direct3D 11, OpenGL) and, on the
// Mac, OpenGL too, so Linux's renderer is tested where Kalibre is made (layer 5).
std::vector<std::unique_ptr<kf::gpu::Renderer>> renderers()
{
    std::vector<std::unique_ptr<kf::gpu::Renderer>> all;
    if (auto r = kf::gpu::makeRenderer()) all.push_back (std::move (r));
#if defined (__APPLE__)
    if (auto r = kf::gpu::makeOpenGLRenderer()) all.push_back (std::move (r));
#endif
    if (all.empty()) std::printf ("    no graphics card to draw with here\n");
    // CI says where there must be one (KALIBRE_EXPECT_CARD=on).
    if (const char* expect = std::getenv ("KALIBRE_EXPECT_CARD"); expect != nullptr && std::string (expect) == "on")
        CHECK (! all.empty());
    for (auto& r : all) std::printf ("    drawn by %s\n", r->name());
    return all;
}

uint32_t at (const kf::gpu::Pixels& p, int x, int y) { return p.data[(size_t) y * (size_t) p.width + (size_t) x]; }
int alphaAt (const kf::gpu::Pixels& p, int x, int y) { return (int) (at (p, x, y) >> 24); }
}

TEST ("draw (0196): a list keeps every call and plays them back in order")
{
    kf::draw::List list;
    list.setColour (kf::draw::Colour (0xff102030));
    list.fillRect ({ 1, 2, 3, 4 });
    list.save();
    list.clipTo ({ 0, 0, 10, 10 });
    kf::draw::Path p;
    p.moveTo (0, 0); p.lineTo (5, 0); p.lineTo (0, 5); p.close();
    list.fillPath (p);
    list.drawText ("Bar 1", { 0, 0, 40, 12 }, kf::draw::centredLeft, true);
    list.drawFittedText ("Two\nlines", { 0, 0, 40, 30 }, kf::draw::centred, 2, 0.6f);
    list.restore();
    kf::draw::List copy;
    list.playTo (copy);
    CHECK_EQ (copy.size(), list.size());
    CHECK_EQ (copy.paths.size(), (size_t) 1);
    CHECK (copy.paths[0].path.pieces[0].closed);
    CHECK_EQ (copy.texts.size(), (size_t) 2);
    CHECK (copy.texts[1].text == kf::String ("Two\nlines"));
    CHECK_EQ (copy.texts[1].extra, 2);
    CHECK (std::abs (copy.texts[1].minScale - 0.6f) < 1.0e-6f);
    CHECK_EQ (copy.calls[0].colour, (uint32_t) 0xff102030);
    CHECK (copy.calls[1].f[2] == 3.0f);
}

#if defined (__APPLE__)
// Build 906: a line put into Metal's shaders by mistake (the text the card compiles as
// Kalibre starts) left no Metal at all, and this Mac drew by OpenGL without a word; CI's
// Mac, with no OpenGL, had nothing. Every Mac Kalibre runs on has Metal.
TEST ("gpu (0196, layer 3): on the Mac the graphics card draws by Metal: its shaders compile")
{
    auto r = kf::gpu::makeRenderer();
    CHECK (r != nullptr);
    if (r != nullptr) CHECK_EQ (std::string (r->name()), std::string ("Metal"));
}
#endif

TEST ("gpu (0196, layer 3): the graphics card draws whole-pixel rectangles exactly, half-covered pixels half, inside its clip only")
{
    for (auto& renderer : renderers())
    {
    kf::gpu::Batch b (64, 48, 1.0f);
    b.setColour (kf::draw::Colour (0xff204080));
    b.fillRect ({ 4, 4, 10, 10 });               // whole pixels: exactly
    b.setColour (kf::draw::Colour (0xffffffff));
    b.fillRect ({ 20.5f, 4, 10, 10 });           // starts half way into a pixel
    b.setColour (kf::draw::Colour (0x80ff0000));
    b.fillRect ({ 4, 20, 10, 10 });              // half see-through, premultiplied
    b.save();
    b.clipTo ({ 40, 0, 5, 48 });                 // only 40 to 45 may be drawn
    b.setColour (kf::draw::Colour (0xff00ff00));
    b.fillRect ({ 30, 30, 30, 10 });
    b.restore();
    kf::gpu::Pixels out;
    CHECK (renderer->render (b, out));
    CHECK_EQ (out.width, 64);
    CHECK_EQ (at (out, 4, 4), (uint32_t) 0xff204080);
    CHECK_EQ (at (out, 13, 13), (uint32_t) 0xff204080);
    CHECK_EQ (at (out, 14, 13), (uint32_t) 0);
    CHECK_EQ (at (out, 3, 4), (uint32_t) 0);
    // Half of pixel 20 covered: half white.
    CHECK (std::abs (alphaAt (out, 20, 8) - 128) <= 1);
    CHECK_EQ (at (out, 21, 8), (uint32_t) 0xffffffff);
    CHECK (std::abs (alphaAt (out, 30, 8) - 128) <= 1);
    // Half see-through red, premultiplied as JUCE keeps it.
    const auto red = at (out, 8, 24);
    CHECK (std::abs ((int) (red >> 24) - 128) <= 1);
    CHECK (std::abs ((int) ((red >> 16) & 255) - 128) <= 1);
    CHECK_EQ ((red >> 8) & 255, (uint32_t) 0);
    // The clip.
    CHECK_EQ (at (out, 39, 35), (uint32_t) 0);
    CHECK_EQ (at (out, 40, 35), (uint32_t) 0xff00ff00);
    CHECK_EQ (at (out, 44, 35), (uint32_t) 0xff00ff00);
    CHECK_EQ (at (out, 45, 35), (uint32_t) 0);
    }
}

TEST ("gpu (0196, layer 3): rounded rectangles, ellipses, lines and filled paths cover what they should, with smoothed edges")
{
    for (auto& renderer : renderers())
    {
    kf::gpu::Batch b (100, 100, 2.0f);   // two pixels a point, as a Retina screen
    b.setColour (kf::draw::Colour (0xffffffff));
    b.fillRoundedRect ({ 5, 5, 20, 10 }, 4.0f);
    b.fillEllipse ({ 30, 5, 10, 10 });
    b.drawLine ({ 5, 30 }, { 45, 30 }, 2.0f);
    kf::draw::Path tri;
    tri.moveTo (5, 35); tri.lineTo (25, 35); tri.lineTo (5, 45); tri.close();
    b.fillPath (tri);
    // A path that crosses itself: filled where it winds round (JUCE's non-zero).
    kf::draw::Path star;
    star.moveTo (35, 35); star.lineTo (45, 45); star.lineTo (45, 35); star.lineTo (35, 45); star.close();
    b.fillPath (star);
    kf::gpu::Pixels out;
    CHECK (renderer->render (b, out));
    // Inside each: solid. Their corners and outsides: clear.
    CHECK_EQ (alphaAt (out, 30, 20), 255);        // the rounded rectangle's middle
    CHECK_EQ (alphaAt (out, 10, 10), 0);          // its corner, rounded away
    CHECK_EQ (alphaAt (out, 70, 20), 255);        // the ellipse's middle
    CHECK_EQ (alphaAt (out, 61, 11), 0);          // outside its circle
    CHECK_EQ (alphaAt (out, 40, 60), 255);        // on the line (y 29 to 31 points)
    CHECK_EQ (alphaAt (out, 40, 64), 0);
    CHECK_EQ (alphaAt (out, 14, 72), 255);        // inside the triangle
    CHECK_EQ (alphaAt (out, 45, 87), 0);          // past its long side
    // The bow tie's diagonals cross at (80, 80); its sides are at x 70 and 90.
    CHECK_EQ (alphaAt (out, 74, 80), 255);        // its left wing
    CHECK_EQ (alphaAt (out, 86, 80), 255);        // its right wing
    CHECK_EQ (alphaAt (out, 80, 74), 0);          // above the crossing: outside
    CHECK_EQ (alphaAt (out, 80, 86), 0);          // below it
    // Edges smoothed: some pixels part covered.
    int part = 0;
    for (auto px : out.data) if ((px >> 24) > 0 && (px >> 24) < 255) ++part;
    CHECK (part > 40);
    }
}

TEST ("gpu (0196, layer 5): a text picture lands pixel for pixel where the box is, the right way up, see-through where it is")
{
    for (auto& renderer : renderers())
    {
        kf::gpu::Batch b (64, 48, 1.0f);
        // A made-up "text" picture: each pixel's own colour says where it came from.
        b.makeText = [] (const kf::gpu::TextItem&, float)
        {
            kf::gpu::Pixels p;
            p.width = 6;
            p.height = 4;
            for (int y = 0; y < p.height; ++y)
                for (int x = 0; x < p.width; ++x)
                    p.data.push_back (x == 5 && y == 3 ? 0x40200000u : 0xff000000u | (uint32_t) (y * 40) << 8 | (uint32_t) (x * 40));
            return p;
        };
        b.setColour (kf::draw::Colour (0xffff0000));
        b.fillRect ({ 0, 0, 64, 48 });
        b.drawText ("Bar", { 20, 10, 30, 12 }, kf::draw::centredLeft, true);
        kf::gpu::Pixels out;
        CHECK (renderer->render (b, out));
        // The picture covers the box grown by the margin (4 points): from (16, 6).
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < 6; ++x)
                CHECK_EQ (at (out, 16 + x, 6 + y), 0xff000000u | (uint32_t) (y * 40) << 8 | (uint32_t) (x * 40));
        // Over red, the see-through corner: a quarter of its own, the rest red.
        const auto corner = at (out, 21, 9);
        CHECK_EQ (corner >> 24, (uint32_t) 255);
        CHECK (std::abs ((int) ((corner >> 16) & 255) - (0x20 + 191)) <= 1);
        // Outside it: the red underneath.
        CHECK_EQ (at (out, 15, 6), (uint32_t) 0xffff0000);
        CHECK_EQ (at (out, 22, 6), (uint32_t) 0xffff0000);
        CHECK_EQ (at (out, 16, 10), (uint32_t) 0xffff0000);
    }
}

TEST ("draw (0197, layer 2): a picture is kept by a list, moved, and drawn by the graphics card pixel for pixel, stretched smoothly, at its opacity")
{
    // Four by two: red on the left, blue on the right.
    auto picture = kf::draw::Picture::make (4, 2);
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 4; ++x) picture->pixels[(size_t) (y * 4 + x)] = x < 2 ? 0xffff0000u : 0xff0000ffu;
    CHECK (picture->id != 0);
    CHECK (kf::draw::Picture::make (1, 1)->id != picture->id);

    kf::draw::List list;
    list.drawPicture (picture, { 1, 1, 4, 2 }, 1.0f);
    kf::draw::List copy;
    list.playTo (copy);
    CHECK_EQ (copy.pictures.size(), (size_t) 1);
    CHECK (copy.pictures[0] == picture);
    CHECK (copy.calls[0].op == kf::draw::List::Op::Picture);
    kf::draw::List moved;
    kf::draw::Moved m (moved, 1, 1);
    m.drawPicture (picture, { 1, 1, 4, 2 }, 0.5f);
    CHECK (moved.calls[0].f[0] == 0.0f && moved.calls[0].f[1] == 0.0f && moved.calls[0].f[4] == 0.5f);

    for (auto& renderer : renderers())
    {
        kf::gpu::Batch b (16, 8, 1.0f);
        b.drawPicture (picture, { 2, 1, 4, 2 }, 1.0f);    // its own size: pixel for pixel
        b.drawPicture (picture, { 0, 4, 8, 2 }, 1.0f);    // twice as wide: smoothed
        b.drawPicture (picture, { 10, 1, 4, 2 }, 0.5f);   // half see-through
        b.drawPicture (picture, { 2, 1, 4, 2 }, 1.0f);    // again: the same kept copy
        CHECK_EQ (b.pictures.size(), (size_t) 3);
        kf::gpu::Pixels out;
        CHECK (renderer->render (b, out));
        CHECK_EQ (at (out, 2, 1), (uint32_t) 0xffff0000);
        CHECK_EQ (at (out, 3, 2), (uint32_t) 0xffff0000);
        CHECK_EQ (at (out, 4, 1), (uint32_t) 0xff0000ff);
        CHECK_EQ (at (out, 5, 2), (uint32_t) 0xff0000ff);
        CHECK_EQ (alphaAt (out, 1, 1), 0);
        CHECK_EQ (alphaAt (out, 6, 1), 0);
        CHECK_EQ (alphaAt (out, 2, 3), 0);
        // Stretched: its ends as they were, the middle between, more of the nearer.
        CHECK_EQ (at (out, 0, 4), (uint32_t) 0xffff0000);
        CHECK_EQ (at (out, 7, 5), (uint32_t) 0xff0000ff);
        const auto three = at (out, 3, 4), four = at (out, 4, 4);
        CHECK_EQ (three >> 24, (uint32_t) 255);
        CHECK (((three >> 16) & 255) > (three & 255) && (three & 255) > 0);
        CHECK ((four & 255) > ((four >> 16) & 255) && ((four >> 16) & 255) > 0);
        // At half: half its alpha, premultiplied.
        CHECK (std::abs ((int) (at (out, 10, 1) >> 24) - 128) <= 1);
        CHECK (std::abs ((int) ((at (out, 10, 1) >> 16) & 255) - 128) <= 1);
    }
}
