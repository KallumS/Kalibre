// The theme's look for what JUCE still draws (0199 layer 7, piece 6, step 11): the
// tests' and the tools' JUCE controls and windows, and the app's JUCE application
// until piece 7. Kalibre's own look (theme::LookAndFeel) with JUCE's LookAndFeel_V4
// drawn in the theme, as Kalibre's look was before its JUCE half moved here; made, it
// is the one JUCE draws with (setDefaultLookAndFeel), and it wires Kalibre's views to
// JUCE's clipboard, keys, modal state and menus while JUCE's components carry them.
#pragma once

#include "Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kal::theme
{
class JuceLook : public LookAndFeel, public juce::LookAndFeel_V4
{
public:
    JuceLook();
    void useThemeColours();   // the theme's colours for everything JUCE draws (0132)

    juce::Font getTextButtonFont (juce::TextButton&, int) override;
    int getTextButtonWidthToFitText (juce::TextButton&, int buttonHeight) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;
    void drawTickBox (juce::Graphics&, juce::Component&, float x, float y, float w, float h, bool ticked, bool enabled,
                      bool highlighted, bool down) override;

    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackgroundWithOptions (juce::Graphics&, int w, int h, const juce::PopupMenu::Options&) override;
    juce::Font getMenuBarFont (juce::MenuBarComponent&, int, const juce::String&) override;
    void drawMenuBarBackground (juce::Graphics&, int w, int h, bool, juce::MenuBarComponent&) override;
    void drawMenuBarItem (juce::Graphics&, int w, int h, int, const juce::String&, bool over, bool open, bool,
                          juce::MenuBarComponent&) override;

    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;

    void drawScrollbar (juce::Graphics&, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                        int thumbStart, int thumbSize, bool over, bool down) override;
    void drawCornerResizer (juce::Graphics&, int w, int h, bool over, bool dragging) override;
    void drawStretchableLayoutResizerBar (juce::Graphics&, int w, int h, bool vertical, bool over, bool dragging) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int, int, int, int, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end,
                           juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;

    void fillTextEditorBackground (juce::Graphics&, int w, int h, juce::TextEditor&) override;
    void drawTextEditorOutline (juce::Graphics&, int w, int h, juce::TextEditor&) override;

    juce::Font getLabelFont (juce::Label&) override;

    // Kalibre's own controls' calls, which JUCE's own names would hide here.
    using kal::theme::LookAndFeel::drawTickBox;
    using kal::theme::LookAndFeel::drawComboBox;
    using kal::theme::LookAndFeel::drawScrollbar;
    using kal::theme::LookAndFeel::drawLinearSlider;
    using kal::theme::LookAndFeel::drawRotarySlider;
    using kal::theme::LookAndFeel::drawMenuBarBackground;
    using kal::theme::LookAndFeel::drawMenuBarItem;
};

// The device colours (deviceColours) for a picture JUCE drew (its premultiplied ARGB).
void deviceColours (juce::Image&);
// The focus ring drawn by JUCE's Graphics.
void drawFocusRing (juce::Graphics&, juce::Rectangle<float>, float radius = cornerRadius);
} // namespace kal::theme
