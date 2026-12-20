// Fonts and text measured by each system's own (0199 layer 7, piece 6, step 8): Core Text on
// the Mac, DirectWrite on Windows, Pango on Linux, the measurers Kalibre's windows draw with,
// held to JUCE's shaper (juceMeasurer: JUCE's TextEditor's way) while it's still here.

#include "Check.h"
#include "BuiltFor.h"
#include "Draw.h"
#include "KeptUi.h"   // JUCE's answers kept (0199 layer 7, piece 8, step c)
#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnTypesJuce.h"
 #include "DrawJuce.h"
 #include "OwnTypes.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

namespace
{
std::vector<kf::draw::Font> fontsToTry()
{
    std::vector<kf::draw::Font> fonts;
    for (const float h : { 9.0f, 10.2f, 11.0f, 12.75f, 13.0f, 13.6f, 15.3f, 17.0f, 20.0f, 24.0f })
    {
        fonts.push_back ({ h });
        fonts.push_back ({ h, true });
    }
    fonts.push_back ({ 13.0f, false, true });
    fonts.push_back ({ 13.0f, true, true });
    return fonts;
}

const std::vector<kf::String>& wordsToTry()
{
    static const std::vector<kf::String> words {
        "Kalibre", "file:", "Hamburgefonstiv", "AVAVA To Ty WA", "0123456789", "Wy., ;:!?",
        "Instant Virtual Instrument", "Audio buffer size:", "fi fl ffi", "  two spaces  ",
        "caf\xc3\xa9 \xe2\x99\xab", "Grid|Tap", "128 samples (2.9 ms)", "-12.0 dB", "C#4 Db4",
        "A long name for a track in the arrangement", "Tab\tin it",
    };
    return words;
}

struct Apart
{
    float width = 0, caret = 0, ascent = 0, descent = 0;
    void take (const Apart& o)
    {
        width = std::max (width, o.width); caret = std::max (caret, o.caret);
        ascent = std::max (ascent, o.ascent); descent = std::max (descent, o.descent);
    }
};

// A line's layout as numbers, whole, and read back (JUCE's kept: a hundredth is the
// test's own tolerance, so they're kept exactly and compared here).
std::string written (const kf::draw::LineLayout& l, bool flag)
{
    char b[64];
    std::string out;
    for (float v : { l.width, l.ascent, l.descent }) { std::snprintf (b, sizeof (b), "%.9g ", (double) v); out += b; }
    out += flag ? "1 |" : "0 |";
    for (float v : l.carets) { std::snprintf (b, sizeof (b), " %.9g", (double) v); out += b; }
    return out;
}
kf::draw::LineLayout readLayout (const std::string& line, bool& flag)
{
    kf::draw::LineLayout l;
    std::istringstream in (line);
    int f = 0;
    std::string bar;
    in >> l.width >> l.ascent >> l.descent >> f >> bar;
    flag = f != 0;
    for (float v; in >> v;) l.carets.push_back (v);
    return l;
}

Apart between (const kf::draw::LineLayout& a, const kf::draw::LineLayout& b)
{
    Apart d;
    d.width = std::abs (a.width - b.width);
    d.ascent = std::abs (a.ascent - b.ascent);
    d.descent = std::abs (a.descent - b.descent);
    for (size_t i = 0; i < std::min (a.carets.size(), b.carets.size()); ++i)
        d.caret = std::max (d.caret, std::abs (a.carets[i] - b.carets[i]));
    if (a.carets.size() != b.carets.size()) d.caret = 1.0e6f;
    return d;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 8): each system's own measurer lays a line out as JUCE's shaper does: widths, every caret, ascent and descent, in every size and style the views use")
{
    auto& mine = kf::draw::systemMeasurer();
    // JUCE's shaper's layouts, each with whether it's as wide as the plain italic.
    std::vector<std::string> juceLive;
   #if KALIBRE_TESTS_ASK_JUCE
    for (const auto& f : fontsToTry())
        for (const auto& w : wordsToTry())
        {
            auto& theirs = kal::juceMeasurer();
            const auto b = theirs.layOut (w, f);
            juceLive.push_back (written (b, b.width == theirs.layOut (w, { f.height, false, true, f.face }).width));
        }
   #endif
    const auto juces = kal::testing::references::juceWordsOnThisSystem ("fonts/lines", juceLive);
    CHECK_EQ (juces.size(), fontsToTry().size() * wordsToTry().size());
    size_t at = 0;
    Apart most;
    int lines = 0, boldLost = 0;
    for (const auto& f : fontsToTry())
    {
        Apart here;
        for (const auto& w : wordsToTry())
        {
            if (at >= juces.size()) break;
            bool asItalic = false;
            const auto a = mine.layOut (w, f), b = readLayout (juces[at++], asItalic);
            // Bold and italic where the typeface has no bold italic (the Mac's Lucida
            // Grande): JUCE falls back to its plain face, losing the bold; Kalibre's keeps
            // it bold and slanted, as it draws it (a difference kept, written in 0199).
            if (f.bold && f.italic && asItalic && a.width != b.width)
            {
                ++boldLost;
                continue;
            }
            const auto d = between (a, b);
            if (d.width >= 0.01f || d.caret >= 0.01f || d.ascent >= 0.01f || d.descent >= 0.01f)
                std::printf ("    apart at %.2f%s%s in \"%s\": width %.3f (%.3f, JUCE's %.3f), caret %.3f, ascent %.3f, descent %.3f\n", f.height, f.bold ? " bold" : "",
                             f.italic ? " italic" : "", w.toRawUTF8(), d.width, a.width, b.width, d.caret, d.ascent, d.descent);
            here.take (d);
            ++lines;
        }
        std::printf ("    %5.2f%s%s: width %.3f, caret %.3f, ascent %.3f, descent %.3f\n", f.height, f.bold ? " bold" : "", f.italic ? " italic" : "",
                     here.width, here.caret, here.ascent, here.descent);
        most.take (here);
    }
    std::printf ("  %d lines; the most apart: width %.3f, caret %.3f, ascent %.3f, descent %.3f; %d bold italic where JUCE lost the bold\n",
                 lines, most.width, most.caret, most.ascent, most.descent, boldLost);
    // To a hundredth of a pixel: what JUCE's shaper and the system's lay out from the same
    // typeface's own advances and kerning.
    CHECK (most.width < 0.01f);
    CHECK (most.caret < 0.01f);
    CHECK (most.ascent < 0.01f);
    CHECK (most.descent < 0.01f);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 8): a line's width by Kalibre's own measuring is JUCE's GlyphArrangement::getStringWidth, and rounded up as its getStringWidthInt, with JUCE's shaper and the system's own")
{
    // JUCE's widths, each whole and rounded up, and the plain italic's (to see where it
    // lost the bold), kept.
    std::vector<std::string> juceLive;
   #if KALIBRE_TESTS_ASK_JUCE
    for (const auto& f : fontsToTry())
        for (const auto& w : wordsToTry())
        {
            char b[96];
            std::snprintf (b, sizeof (b), "%.9g %d %.9g", (double) juce::GlyphArrangement::getStringWidth (kal::JuceCanvas::fontFor (f), kal::toJuce (w)),
                           juce::GlyphArrangement::getStringWidthInt (kal::JuceCanvas::fontFor (f), kal::toJuce (w)),
                           (double) juce::GlyphArrangement::getStringWidth (kal::JuceCanvas::fontFor ({ f.height, false, true }), kal::toJuce (w)));
            juceLive.push_back (b);
        }
   #endif
    const auto juces = kal::testing::references::juceWordsOnThisSystem ("fonts/widths", juceLive);
    CHECK_EQ (juces.size(), fontsToTry().size() * wordsToTry().size());
    kf::draw::Measurer* before = &kf::draw::measurer();
    int tried = 0, boldLost = 0;
    float most = 0;
    int wholeApart = 0;
    // The system's own measurer, and JUCE's shaper (Kalibre's way to it) while it's here.
    std::vector<kf::draw::Measurer*> measurers { &kf::draw::systemMeasurer() };
   #if KALIBRE_TESTS_ASK_JUCE
    measurers.push_back (&kal::juceMeasurer());
   #endif
    for (auto* m : measurers)
    {
        kf::draw::setMeasurer (m);
        size_t at = 0;
        for (const auto& f : fontsToTry())
            for (const auto& w : wordsToTry())
            {
                if (at >= juces.size()) break;
                std::istringstream in (juces[at++]);
                float width = 0, italicWidth = 0;
                int whole = 0;
                in >> width >> whole >> italicWidth;
                const float mine = kf::draw::textWidth (w, f);
                // As in the test above: JUCE's lost bold where the typeface has no bold italic.
                if (m == &kf::draw::systemMeasurer() && f.bold && f.italic && width == italicWidth && width != mine)
                {
                    ++boldLost;
                    continue;
                }
                most = std::max (most, std::abs (mine - width));
                wholeApart += kf::draw::textWidthInt (w, f) == whole ? 0 : 1;
                ++tried;
            }
    }
    kf::draw::setMeasurer (before);
    CHECK_EQ (kf::draw::textWidth ({}, { 13.0f }), 0.0f);
    std::printf ("  %d widths; the most apart %.4f; %d whole widths apart; %d bold italic where JUCE lost the bold\n", tried, most, wholeApart, boldLost);
    CHECK (most < 0.01f);
    CHECK_EQ (wholeApart, 0);
}

#include "ToolPicker.h"
#include "TheLook.h"

using namespace kal;

TEST ("stage 6 (0199, layer 7, piece 6, step 8): the toolbox's pointers are drawn by the system's own canvas, as JUCE's canvas draws them but for their edges' smoothing; the same size, sharpness and points")
{
    testing::TheLook look;
    int pictures = 0;
    for (const auto& i : tools::all())
    {
        const auto c = toolicons::cursor (i.tool);
        if (c.kind != kf::ui::Cursor::Kind::picture) continue;
        ++pictures;
        CHECK (c.picture != nullptr);
        if (c.picture == nullptr) continue;
        CHECK_EQ (c.picture->width, 48);
        CHECK_EQ (c.picture->height, 48);
        CHECK_EQ (c.picture->scale, 2.0f);
        // JUCE's canvas's picture of it, kept.
        kf::draw::Image juces;
       #if KALIBRE_TESTS_ASK_JUCE
        {
            juce::Image image (juce::Image::ARGB, 48, 48, true);
            {
                juce::Graphics g (image);
                kal::JuceCanvas canvas (g);
                toolicons::drawCursor (canvas, i.tool);
            }
            juces = kal::kfImageOf (image);
        }
       #endif
        const auto theirs = testing::keptUi::juceDrew (kf::String ("fonts/pointer-") + kf::String (i.name).replaceCharacter (' ', '-'), juces);
        CHECK (theirs.isValid() && theirs.getWidth() == 48 && theirs.getHeight() == 48);
        if (! theirs.isValid()) continue;
        int apart = 0, inked = 0;
        for (int y = 0; y < 48; ++y)
            for (int x = 0; x < 48; ++x)
            {
                const auto p = c.picture->argb[(size_t) (y * 48 + x)], q = theirs.pixel (x, y);
                int d = 0;
                for (int s = 0; s < 32; s += 8) d = std::max (d, std::abs ((int) ((p >> s) & 255) - (int) ((q >> s) & 255)));
                apart += d > 8 ? 1 : 0;
                inked += (q >> 24) != 0 ? 1 : 0;
            }
        std::printf ("    %s: %d of %d drawn pixels more than 8 of 255 apart\n", i.name, apart, inked);
        CHECK (inked > 100);
        CHECK (apart * 4 < inked);   // the edges' smoothing only: most of it the same
    }
    CHECK (pictures >= 8);
}
