// The theme's own look (theme::LookAndFeel, 0199 layer 7, piece 6, step 11) held to
// what JUCE's LookAndFeel_V4 gave it in the theme (theme::JuceLook, its JUCE half):
// a menu's sizes, a question's fonts and colours, a tip laid out, and the colours JUCE's
// colour ids gave the tree, the text box and a slider's box, in every palette.
// Since piece 8, JUCE's answers are kept (Tests/App/References/look/): the colours for
// every system; the sizes, tips and fonts, which rest on this computer's fonts measured by
// its own measurer, a file per system. With JUCE's own shaper they're asked live, while
// JUCE is here (that shaper goes with it).
#include "Check.h"
#include "OwnTypes.h"
#include "References.h"
#include "Theme.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnTypesJuce.h"
 #include "DrawJuce.h"
 #include "JuceLook.h"
 #include <juce_gui_basics/juce_gui_basics.h>
#endif

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

using namespace kal;
namespace refs = kal::testing::references;

namespace
{
std::vector<kf::String> wordsToTry()
{
    return { "", "File", "Open Recent", "Quantise Notes…", "Ångström — ½ ♯", "W", "Save As…   ", "Track 12 (Audio)",
             "A very long menu item that goes on for quite a while" };
}

std::vector<kf::String> tipsToTry()
{
    std::vector<kf::String> tips = { "", "Play", "Plays from the start of the arrangement.", "Two\nlines", "Ends with a new line\n",
                                     "Blank\n\nbetween", "\nStarts on a blank line", "Spaces after   \nand before\n   words",
                                     "Ends on two\n\n", "   ", "Tab\tin it", "Ångström ½ — ♯ ✓",
                                     // Characters from fonts of their own, taller than the theme's (Build 907: on Linux
                                     // and Windows ✓'s line was taller in JUCE's layout, as its fallback font is there)
                                     "Keys \xf0\x9f\x8e\xb9 and \xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e", "\xf0\x9f\x8e\xb9\nTwo lines, the first an emoji" };
    tips.push_back (theme::wrapTip ("Records what comes in on the chosen inputs: audio from the sound card, or MIDI from the keyboard "
                                    "and controllers chosen in the Audio tab, into a new clip at the playhead (Option-click for more)."));
    tips.push_back (theme::wrapTip ("Short.\nThen a much longer second line that the tip wraps at its column, as Kalibre's tips are wrapped, "
                                    "into several lines of words."));
    return tips;
}
} // namespace

namespace
{
const int standards[] = { -1, 0, 12, 17, 20, 24, 30 };

std::string hexOf (float v) { char b[48]; std::snprintf (b, sizeof b, "%a", (double) v); return b; }
float fromHex (const std::string& s) { return std::strtof (s.c_str(), nullptr); }
std::vector<std::string> wordsIn (const std::string& line)
{
    std::vector<std::string> w;
    for (auto& t : kf::fromTokens (line, " ", "")) w.push_back (t.toStdString());
    return w;
}

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's look's answers, a line a case, with the measurer that's set.
std::vector<std::string> juceMenus (theme::JuceLook& look)
{
    std::vector<std::string> out;
    for (const auto& w : wordsToTry())
        for (bool separator : { false, true })
            for (int standard : standards)
            {
                int jw = 80, jh = 16;
                look.getIdealPopupMenuItemSizeWithOptions (toJuce (w), separator, standard, jw, jh, juce::PopupMenu::Options());
                out.push_back (std::to_string (jw) + " " + std::to_string (jh));
            }
    for (const auto& w : wordsToTry())
    {
        int jw = 80, jh = 16;
        look.getIdealPopupMenuSectionHeaderSizeWithOptions (toJuce (w), -1, jw, jh, juce::PopupMenu::Options());
        out.push_back (std::to_string (jw) + " " + std::to_string (jh));
    }
    out.push_back (std::to_string (look.getPopupMenuBorderSizeWithOptions (juce::PopupMenu::Options())) + " "
                   + std::to_string (look.getPopupMenuColumnSeparatorWidthWithOptions (juce::PopupMenu::Options())));
    return out;
}

std::vector<std::string> juceTips (theme::JuceLook& look)
{
    std::vector<std::string> out;
    for (const auto& t : tipsToTry())
    {
        juce::AttributedString s;
        s.setJustification (juce::Justification::topLeft);
        s.append (toJuce (t), JuceCanvas::fontFor (theme::font()), juce::Colours::white);
        juce::TextLayout layout;
        layout.createLayoutWithBalancedLineLengths (s, 10000.0f);
        std::string line = std::to_string (layout.getNumLines());
        for (int i = 0; i < layout.getNumLines(); ++i)
        {
            const auto y = layout.getLine (i).getLineBoundsY();
            line += " " + hexOf (y.getStart()) + " " + hexOf (y.getLength());
        }
        const auto bounds = look.getTooltipBounds (toJuce (t), { 0, 0 }, { 0, 0, 100000, 100000 });
        out.push_back (line + " " + hexOf (layout.getWidth()) + " " + hexOf (layout.getHeight()) + " " + std::to_string (bounds.getWidth()) + " "
                       + std::to_string (bounds.getHeight()));
    }
    return out;
}

std::vector<std::string> juceFonts (theme::JuceLook& look)
{
    const auto title = look.getAlertWindowTitleFont(), message = look.getAlertWindowMessageFont(), label = look.getAlertWindowFont();
    return { hexOf (title.getHeight()) + " " + hexOf (message.getHeight()) + " " + hexOf (label.getHeight()) + " " + (title.isBold() ? "1" : "0")
             + (message.isBold() ? "1" : "0") + (label.isBold() ? "1" : "0") + " " + hexOf (title.getHeightInPoints()) + " "
             + hexOf (message.getHeightInPoints()) + " " + hexOf (label.getHeightInPoints()) + " "
             + hexOf (juce::Font (juce::FontOptions (14.0f)).getHeightInPoints()) + " " + std::to_string (look.getAlertWindowButtonHeight()) };
}

std::vector<std::string> juceColours (theme::JuceLook& look)
{
    std::vector<std::string> out;
    const int palette = theme::currentPalette();
    for (int p = 0; p < (int) theme::palettes().size(); ++p)
    {
        theme::usePalette (p);
        look.useThemeColours();
        std::string line = theme::palettes()[(size_t) p].name;
        for (int id : { (int) juce::AlertWindow::backgroundColourId, (int) juce::AlertWindow::textColourId, (int) juce::AlertWindow::outlineColourId,
                        (int) juce::ComboBox::outlineColourId, (int) juce::TreeView::backgroundColourId, (int) juce::TreeView::selectedItemBackgroundColourId,
                        (int) juce::TreeView::linesColourId, (int) juce::TreeView::oddItemsColourId, (int) juce::TreeView::evenItemsColourId,
                        (int) juce::TextEditor::backgroundColourId, (int) juce::TextEditor::textColourId, (int) juce::TextEditor::outlineColourId,
                        (int) juce::TextEditor::focusedOutlineColourId, (int) juce::TextEditor::highlightColourId, (int) juce::TextEditor::highlightedTextColourId,
                        (int) juce::CaretComponent::caretColourId, (int) juce::TextEditor::shadowColourId, (int) juce::Slider::textBoxTextColourId,
                        (int) juce::Slider::textBoxBackgroundColourId, (int) juce::Slider::textBoxOutlineColourId, (int) juce::Slider::textBoxHighlightColourId })
        {
            char b[16];
            std::snprintf (b, sizeof b, " %08x", (unsigned) look.findColour (id).getARGB());
            line += b;
        }
        out.push_back (line);
    }
    theme::usePalette (palette);
    look.useThemeColours();
    return out;
}
#endif

// Kalibre's own look's answers, held to JUCE's lines; how many apart (and, for the menus,
// how many a fallback font shrunk: a difference kept, draw.md).
int menusApart (theme::LookAndFeel& own, const std::vector<std::string>& juce, int& tried, int& fallbackShrunk)
{
    int apart = 0;
    size_t at = 0;
    auto next = [&] (int& a, int& b) { const auto w = at < juce.size() ? wordsIn (juce[at]) : std::vector<std::string>(); ++at; a = w.size() > 0 ? std::atoi (w[0].c_str()) : -1; b = w.size() > 1 ? std::atoi (w[1].c_str()) : -1; };
    for (const auto& w : wordsToTry())
        for (bool separator : { false, true })
            for (int standard : standards)
            {
                int jw, jh;
                next (jw, jh);
                const auto mine = own.menuItemSize (w, separator, standard);
                // A fallback font's letters (here ♯) in words shrunk to fit a small item. JUCE
                // shrinks every font to the same height; Kalibre's fonts are in points, so the
                // fallback's is the main font's points.
                if (mine.y == (float) jh && mine.x != (float) jw && w.contains (kf::String::fromUTF8 ("\xe2\x99\xaf"))
                    && standard > 0 && kf::draw::heightOf (theme::font()) > (float) standard / 1.3f)
                {
                    ++fallbackShrunk;
                    continue;
                }
                if (mine.x != (float) jw || mine.y != (float) jh)
                {
                    if (apart < 5) std::printf ("    \"%s\" %s %d: %gx%g, JUCE's %dx%d\n", w.toRawUTF8(), separator ? "separator" : "item", standard, mine.x, mine.y, jw, jh);
                    ++apart;
                }
                ++tried;
            }
    for (const auto& w : wordsToTry())
    {
        int jw, jh;
        next (jw, jh);
        const auto mine = own.menuHeaderSize (w);
        apart += mine.x != (float) jw || mine.y != (float) jh ? 1 : 0;
        ++tried;
    }
    int border, gap;
    next (border, gap);
    apart += own.menuBorder() != border || own.menuColumnGap() != gap ? 1 : 0;
    return apart + (at != juce.size() ? 1 : 0);
}

// A character the theme's font hasn't (from U+2600 on: ✓, ♯, emoji, Japanese) is drawn in
// another font. JUCE sizes that font to its own height; Kalibre's fonts are in points, so a
// line with one can be another height and width: the difference kept for the menus too
// (draw.md). Found on Linux and Windows by Build 907 (✓'s line taller in JUCE's), and on the
// Mac with emoji. Such a tip must have JUCE's lines; its sizes are let be.
bool fromAnotherFont (const kf::String& t)
{
    const auto& u = t.toStdString();
    for (size_t i = 0; i < u.size(); ++i)
    {
        const auto c = (unsigned char) u[i];
        if (c >= 0xf0) return true;                                                          // past U+FFFF: emoji
        if (c >= 0xe0 && i + 1 < u.size() && (((c & 0x0f) << 6) | ((unsigned char) u[i + 1] & 0x3f)) >= 0x98) return true;   // U+2600 to U+FFFF
    }
    return false;
}

int tipsApart (theme::LookAndFeel& own, const std::vector<std::string>& juce, int& tried, float& most, int& otherFont)
{
    int apart = 0;
    size_t at = 0;
    for (const auto& t : tipsToTry())
    {
        const auto w = at < juce.size() ? wordsIn (juce[at]) : std::vector<std::string>();
        ++at;
        const auto mine = theme::layOutTip (t);
        if (fromAnotherFont (t))
        {
            const bool sameLines = ! w.empty() && (int) mine.lines.size() == std::atoi (w[0].c_str());
            if (! sameLines) ++apart;
            ++otherFont;
            ++tried;
            continue;
        }
        const int n = w.empty() ? -1 : std::atoi (w[0].c_str());
        bool same = n >= 0 && (int) mine.lines.size() == n && w.size() == (size_t) (1 + 2 * n + 4);
        for (int i = 0; same && i < n; ++i)
            same = mine.lines[(size_t) i].area.y == fromHex (w[(size_t) (1 + 2 * i)]) && mine.lines[(size_t) i].area.h == fromHex (w[(size_t) (2 + 2 * i)]);
        const float jw = same ? fromHex (w[w.size() - 4]) : 0, jh = same ? fromHex (w[w.size() - 3]) : 0;
        const int bw = same ? std::atoi (w[w.size() - 2].c_str()) : 0, bh = same ? std::atoi (w[w.size() - 1].c_str()) : 0;
        const auto off = std::max (std::abs (mine.width - jw), std::abs (mine.height - jh));
        if (same && off >= 0.001f) std::printf ("    \"%s\": %gx%g, JUCE's %gx%g\n", t.replace ("\n", "|").toRawUTF8(), mine.width, mine.height, jw, jh);
        if (same) most = std::max (most, off);
        const auto size = own.tipSize (t);
        same = same && size.x == (float) bw && size.y == (float) bh;
        if (! same)
        {
            if (apart < 5)
                std::printf ("    \"%s\": %d lines %gx%g (window %gx%g), JUCE's %s\n", t.replace ("\n", "|").toRawUTF8(), (int) mine.lines.size(),
                             mine.width, mine.height, size.x, size.y, at <= juce.size() ? juce[at - 1].c_str() : "(none)");
            ++apart;
        }
        ++tried;
    }
    return apart + (at != juce.size() ? 1 : 0);
}

int fontsApart (theme::LookAndFeel& own, const std::vector<std::string>& juce, float& most)
{
    const auto w = juce.empty() ? std::vector<std::string>() : wordsIn (juce[0]);
    if (w.size() != 9) return 1;
    const auto q = own.questionStyle();
    int apart = 0;
    apart += q.titleHeight != fromHex (w[0]) || q.messageHeight != fromHex (w[1]) || q.labelHeight != fromHex (w[2]) ? 1 : 0;
    apart += w[3] != std::string (q.title.bold ? "1" : "0") + (q.message.bold ? "1" : "0") + (q.label.bold ? "1" : "0") ? 1 : 0;
    most = std::max ({ most, std::abs (q.title.height - fromHex (w[4])), std::abs (q.message.height - fromHex (w[5])), std::abs (q.label.height - fromHex (w[6])),
                       std::abs (own.textBoxFont().height - fromHex (w[7])) });
    apart += q.buttonHeight != (float) std::atoi (w[8].c_str()) ? 1 : 0;
    return apart;
}

std::vector<std::string> ownColours (theme::LookAndFeel& own)
{
    std::vector<std::string> out;
    const int palette = theme::currentPalette();
    for (int p = 0; p < (int) theme::palettes().size(); ++p)
    {
        theme::usePalette (p);
        const auto q = own.questionStyle();
        const auto tree = own.treeColours();
        const auto box = own.textBoxColours();
        kf::ui::Slider slider;
        const auto typing = own.sliderTyping (slider);
        std::string line = theme::palettes()[(size_t) p].name;
        for (auto c : { q.background, q.text, q.outline, q.fieldOutline, tree.background, tree.selected, tree.lines, tree.odd, tree.even, box.background,
                        box.text, box.outline, box.focusedOutline, box.highlight, box.highlightedText, box.caret, box.shadow,
                        typing.text.value_or (kf::draw::Colour (1u)), typing.background.value_or (kf::draw::Colour (1u)),
                        typing.outline.value_or (kf::draw::Colour (1u)), typing.highlight.value_or (kf::draw::Colour (1u)) })
        {
            char b[16];
            std::snprintf (b, sizeof b, " %08x", (unsigned) c.argb);
            line += b;
        }
        out.push_back (line);
    }
    theme::usePalette (palette);
    return out;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the theme's own look gives a menu's sizes as JUCE's LookAndFeel_V4 gave them in the theme, with JUCE's shaper and the system's own")
{
    kf::draw::Measurer* before = &kf::draw::measurer();
    theme::LookAndFeel own;
    int tried = 0, apart = 0, fallbackShrunk = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook juceLook;
    kf::draw::setMeasurer (&kal::juceMeasurer());
    apart += menusApart (own, juceMenus (juceLook), tried, fallbackShrunk);   // JUCE's shaper: live, while it's here
   #endif
    kf::draw::setMeasurer (&kf::draw::systemMeasurer());
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = refs::juceWordsOnThisSystem ("look/menus", juceMenus (juceLook));
   #else
    const auto juces = refs::juceWordsOnThisSystem ("look/menus", {});
   #endif
    apart += menusApart (own, juces, tried, fallbackShrunk);
    kf::draw::setMeasurer (before);
    std::printf ("    %d sizes: %d apart; %d with a fallback font shrunk, apart by the difference kept\n", tried, apart, fallbackShrunk);
    CHECK_EQ (apart, 0);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the theme's own look lays a tip out as JUCE's TextLayout laid it out in the theme: its lines, their places and its size, with JUCE's shaper and the system's own")
{
    kf::draw::Measurer* before = &kf::draw::measurer();
    theme::LookAndFeel own;
    int tried = 0, apart = 0, otherFont = 0;
    float most = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook juceLook;
    kf::draw::setMeasurer (&kal::juceMeasurer());
    apart += tipsApart (own, juceTips (juceLook), tried, most, otherFont);
   #endif
    kf::draw::setMeasurer (&kf::draw::systemMeasurer());
   #if KALIBRE_TESTS_ASK_JUCE
    const auto juces = refs::juceWordsOnThisSystem ("look/tips", juceTips (juceLook));
   #else
    const auto juces = refs::juceWordsOnThisSystem ("look/tips", {});
   #endif
    apart += tipsApart (own, juces, tried, most, otherFont);
    kf::draw::setMeasurer (before);
    std::printf ("    %d tips: %d apart; widths and heights at most %.5f apart; %d with a character from another font, its sizes let be\n", tried, apart, most, otherFont);
    CHECK_EQ (apart, 0);
    CHECK (most < 0.001f);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the theme's own look gives a question's fonts and colours, the tree's, the text box's and a slider's box's as JUCE's colour ids and AlertWindow's fonts gave them, in every palette")
{
    theme::LookAndFeel own;
   #if KALIBRE_TESTS_ASK_JUCE
    theme::JuceLook juceLook;
    refs::keepText ("look/colours.txt", refs::joined (juceColours (juceLook)));
   #endif
    const int apart = refs::differingWords ("look/colours.txt", ownColours (own));
    std::printf ("    %d palettes: %d apart\n", (int) theme::palettes().size(), apart);
    CHECK_EQ (apart, 0);

    // The fonts, with JUCE's shaper (live, while it's here) and the system's own (kept).
    kf::draw::Measurer* before = &kf::draw::measurer();
    float most = 0;
    int fontsOff = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    kf::draw::setMeasurer (&kal::juceMeasurer());
    fontsOff += fontsApart (own, juceFonts (juceLook), most);
   #endif
    kf::draw::setMeasurer (&kf::draw::systemMeasurer());
   #if KALIBRE_TESTS_ASK_JUCE
    fontsOff += fontsApart (own, refs::juceWordsOnThisSystem ("look/fonts", juceFonts (juceLook)), most);
   #else
    fontsOff += fontsApart (own, refs::juceWordsOnThisSystem ("look/fonts", {}), most);
   #endif
    kf::draw::setMeasurer (before);
    std::printf ("    a question's fonts and the text box's: %d apart, points at most %.5f apart\n", fontsOff, most);
    CHECK_EQ (fontsOff, 0);
    CHECK (most < 0.001f);
}
