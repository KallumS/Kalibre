// Fonts and text measured by each system's own (0199 layer 7, piece 6, step 8): Core Text on
// the Mac, DirectWrite on Windows, Pango on Linux, the measurers Kalibre's windows draw with,
// held to JUCE's shaper (juceMeasurer: JUCE's TextEditor's way) while it's still here.

#include "Check.h"
#include "BuiltFor.h"
#include "Draw.h"
#include "DrawJuce.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>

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
        "A long name for a track in the arrangement",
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
    auto& theirs = kal::juceMeasurer();
    auto& mine = kf::draw::systemMeasurer();
    Apart most;
    int lines = 0, boldLost = 0;
    for (const auto& f : fontsToTry())
    {
        Apart here;
        for (const auto& w : wordsToTry())
        {
            const auto a = mine.layOut (w, f), b = theirs.layOut (w, f);
            // Bold and italic where the typeface has no bold italic (the Mac's Lucida
            // Grande): JUCE falls back to its plain face, losing the bold; Kalibre's keeps
            // it bold and slanted, as it draws it (a difference kept, written in 0199).
            if (f.bold && f.italic && b.width == theirs.layOut (w, { f.height, false, true, f.face }).width && a.width != b.width)
            {
                ++boldLost;
                continue;
            }
            here.take (between (a, b));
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
