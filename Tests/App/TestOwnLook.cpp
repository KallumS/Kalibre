// The theme's own look (theme::LookAndFeel, 0199 layer 7, piece 6, step 11) held to
// what JUCE's LookAndFeel_V4 gave it in the theme (theme::JuceLook, its JUCE half):
// a menu's sizes, a question's fonts and colours, a tip laid out, and the colours JUCE's
// colour ids gave the tree, the text box and a slider's box, in every palette.
#include "Check.h"
#include "OwnTypesJuce.h"
#include "DrawJuce.h"
#include "JuceLook.h"
#include "OwnTypes.h"
#include "Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <string>
#include <vector>

using namespace kal;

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
                                     "Ends on two\n\n", "   ", "Tab\tin it", "Ångström ½ — ♯ ✓" };
    tips.push_back (theme::wrapTip ("Records what comes in on the chosen inputs: audio from the sound card, or MIDI from the keyboard "
                                    "and controllers chosen in the Audio tab, into a new clip at the playhead (Option-click for more)."));
    tips.push_back (theme::wrapTip ("Short.\nThen a much longer second line that the tip wraps at its column, as Kalibre's tips are wrapped, "
                                    "into several lines of words."));
    return tips;
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the theme's own look gives a menu's sizes as JUCE's LookAndFeel_V4 gave them in the theme, with JUCE's shaper and the system's own")
{
    kf::draw::Measurer* before = &kf::draw::measurer();
    theme::JuceLook juceLook;
    theme::LookAndFeel& own = juceLook;   // its own half, Kalibre's
    kf::draw::Measurer* measurers[] = { &kal::juceMeasurer(), &kf::draw::systemMeasurer() };
    int tried = 0, apart = 0, fallbackShrunk = 0;
    for (auto* m : measurers)
    {
        kf::draw::setMeasurer (m);
        for (const auto& w : wordsToTry())
            for (bool separator : { false, true })
                for (int standard : { -1, 0, 12, 17, 20, 24, 30 })
                {
                    int jw = 80, jh = 16;
                    juceLook.getIdealPopupMenuItemSizeWithOptions (toJuce (w), separator, standard, jw, jh, juce::PopupMenu::Options());
                    const auto mine = own.menuItemSize (w, separator, standard);
                    // A difference kept (draw.md): a fallback font's letters (here ♯) in words
                    // shrunk to fit a small item. JUCE shrinks every font to the same height;
                    // Kalibre's fonts are in points, so the fallback's is the main font's points.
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
            int jw = 80, jh = 16;
            juceLook.getIdealPopupMenuSectionHeaderSizeWithOptions (toJuce (w), -1, jw, jh, juce::PopupMenu::Options());
            const auto mine = own.menuHeaderSize (w);
            apart += mine.x != (float) jw || mine.y != (float) jh ? 1 : 0;
            ++tried;
        }
    }
    kf::draw::setMeasurer (before);
    std::printf ("    %d sizes: %d apart; %d with a fallback font shrunk, apart by the difference kept\n", tried, apart, fallbackShrunk);
    CHECK_EQ (apart, 0);
    CHECK_EQ (own.menuBorder(), juceLook.getPopupMenuBorderSizeWithOptions (juce::PopupMenu::Options()));
    CHECK_EQ (own.menuColumnGap(), juceLook.getPopupMenuColumnSeparatorWidthWithOptions (juce::PopupMenu::Options()));
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the theme's own look lays a tip out as JUCE's TextLayout laid it out in the theme: its lines, their places and its size, with JUCE's shaper and the system's own")
{
    kf::draw::Measurer* before = &kf::draw::measurer();
    theme::JuceLook juceLook;
    theme::LookAndFeel& own = juceLook;
    int tried = 0, apart = 0;
    float most = 0;
    for (auto* m : { &kal::juceMeasurer(), &kf::draw::systemMeasurer() })
    {
        kf::draw::setMeasurer (m);
        for (const auto& t : tipsToTry())
        {
            juce::AttributedString s;
            s.setJustification (juce::Justification::topLeft);
            s.append (toJuce (t), JuceCanvas::fontFor (theme::font()), juce::Colours::white);
            juce::TextLayout layout;
            layout.createLayoutWithBalancedLineLengths (s, 10000.0f);
            const auto mine = theme::layOutTip (t);
            bool same = (int) mine.lines.size() == layout.getNumLines();
            for (int i = 0; same && i < layout.getNumLines(); ++i)
            {
                const auto y = layout.getLine (i).getLineBoundsY();
                same = mine.lines[(size_t) i].area.y == y.getStart() && mine.lines[(size_t) i].area.h == y.getLength();
            }
            const auto off = std::max (std::abs (mine.width - layout.getWidth()), std::abs (mine.height - layout.getHeight()));
            if (off >= 0.001f) std::printf ("    \"%s\" (%s): %gx%g, JUCE's %gx%g\n", t.replace ("\n", "|").toRawUTF8(), m == &kal::juceMeasurer() ? "JUCE's shaper" : "the system's",
                                            mine.width, mine.height, layout.getWidth(), layout.getHeight());
            most = std::max (most, off);
            // The tip's window: JUCE's bounds' size, the same.
            const auto bounds = juceLook.getTooltipBounds (toJuce (t), { 0, 0 }, { 0, 0, 100000, 100000 });
            const auto size = own.tipSize (t);
            same = same && size.x == (float) bounds.getWidth() && size.y == (float) bounds.getHeight();
            if (! same)
            {
                if (apart < 5)
                    std::printf ("    \"%s\": %d lines %gx%g (window %gx%g), JUCE's %d %gx%g (%dx%d)\n", t.replace ("\n", "|").toRawUTF8(), (int) mine.lines.size(),
                                 mine.width, mine.height, size.x, size.y, layout.getNumLines(), layout.getWidth(), layout.getHeight(), bounds.getWidth(), bounds.getHeight());
                ++apart;
            }
            ++tried;
        }
    }
    kf::draw::setMeasurer (before);
    std::printf ("    %d tips: %d apart; widths and heights at most %.5f apart\n", tried, apart, most);
    CHECK_EQ (apart, 0);
    CHECK (most < 0.001f);
}

TEST ("stage 6 (0199, layer 7, piece 6, step 11): the theme's own look gives a question's fonts and colours, the tree's, the text box's and a slider's box's as JUCE's colour ids and AlertWindow's fonts gave them, in every palette")
{
    const int palette = theme::currentPalette();
    theme::JuceLook juceLook;
    theme::LookAndFeel& own = juceLook;
    auto k = [&] (int id) { return kf::draw::Colour (juceLook.findColour (id).getARGB()); };
    int apart = 0;
    for (int p = 0; p < (int) theme::palettes().size(); ++p)
    {
        theme::usePalette (p);
        juceLook.useThemeColours();
        const auto q = own.questionStyle();
        auto same = [&] (const char* what, kf::draw::Colour a, kf::draw::Colour b)
        {
            if (a == b) return;
            if (apart < 8) std::printf ("    %s in %s: %08x, JUCE's %08x\n", what, theme::palettes()[(size_t) p].name, (unsigned) a.argb, (unsigned) b.argb);
            ++apart;
        };
        same ("the question's ground", q.background, k (juce::AlertWindow::backgroundColourId));
        same ("the question's words", q.text, k (juce::AlertWindow::textColourId));
        same ("the question's outline", q.outline, k (juce::AlertWindow::outlineColourId));
        same ("a question's field's outline", q.fieldOutline, k (juce::ComboBox::outlineColourId));
        const auto tree = own.treeColours();
        same ("the tree's ground", tree.background, k (juce::TreeView::backgroundColourId));
        same ("the tree's chosen row", tree.selected, k (juce::TreeView::selectedItemBackgroundColourId));
        same ("the tree's lines", tree.lines, k (juce::TreeView::linesColourId));
        same ("the tree's odd rows", tree.odd, k (juce::TreeView::oddItemsColourId));
        same ("the tree's even rows", tree.even, k (juce::TreeView::evenItemsColourId));
        const auto box = own.textBoxColours();
        same ("the text box's ground", box.background, k (juce::TextEditor::backgroundColourId));
        same ("the text box's words", box.text, k (juce::TextEditor::textColourId));
        same ("the text box's outline", box.outline, k (juce::TextEditor::outlineColourId));
        same ("the text box's focused outline", box.focusedOutline, k (juce::TextEditor::focusedOutlineColourId));
        same ("the text box's chosen ground", box.highlight, k (juce::TextEditor::highlightColourId));
        same ("the text box's chosen words", box.highlightedText, k (juce::TextEditor::highlightedTextColourId));
        same ("the text box's caret", box.caret, k (juce::CaretComponent::caretColourId));
        same ("the text box's shadow", box.shadow, k (juce::TextEditor::shadowColourId));
        kf::ui::Slider slider;
        const auto typing = own.sliderTyping (slider);
        same ("a slider's box's words", typing.text.value_or (kf::draw::Colour (1u)), k (juce::Slider::textBoxTextColourId));
        same ("a slider's box's ground", typing.background.value_or (kf::draw::Colour (1u)), k (juce::Slider::textBoxBackgroundColourId));
        same ("a slider's box's outline", typing.outline.value_or (kf::draw::Colour (1u)), k (juce::Slider::textBoxOutlineColourId));
        same ("a slider's box's chosen", typing.highlight.value_or (kf::draw::Colour (1u)), k (juce::Slider::textBoxHighlightColourId));
    }
    theme::usePalette (palette);
    juceLook.useThemeColours();
    std::printf ("    %d palettes: %d colours apart\n", (int) theme::palettes().size(), apart);
    CHECK_EQ (apart, 0);

    // The fonts, with JUCE's shaper and the system's own.
    kf::draw::Measurer* before = &kf::draw::measurer();
    float most = 0;
    for (auto* m : { &kal::juceMeasurer(), &kf::draw::systemMeasurer() })
    {
        kf::draw::setMeasurer (m);
        const auto q = own.questionStyle();
        const auto title = juceLook.getAlertWindowTitleFont(), message = juceLook.getAlertWindowMessageFont(), label = juceLook.getAlertWindowFont();
        CHECK_EQ (q.titleHeight, title.getHeight());
        CHECK_EQ (q.messageHeight, message.getHeight());
        CHECK_EQ (q.labelHeight, label.getHeight());
        CHECK_EQ (q.title.bold, title.isBold());
        CHECK_EQ (q.message.bold, message.isBold());
        CHECK_EQ (q.label.bold, label.isBold());
        most = std::max ({ most, std::abs (q.title.height - title.getHeightInPoints()), std::abs (q.message.height - message.getHeightInPoints()),
                           std::abs (q.label.height - label.getHeightInPoints()),
                           std::abs (own.textBoxFont().height - juce::Font (juce::FontOptions (14.0f)).getHeightInPoints()) });
        CHECK_EQ (q.buttonHeight, (float) juceLook.getAlertWindowButtonHeight());
    }
    kf::draw::setMeasurer (before);
    std::printf ("    a question's fonts and the text box's: points at most %.5f apart\n", most);
    CHECK (most < 0.001f);
}
