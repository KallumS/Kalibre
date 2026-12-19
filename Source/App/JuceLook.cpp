// The theme's look for what JUCE still draws: the tests' and the tools' JUCE controls
// and windows, and the app's JUCE application until piece 7 (0199 layer 7, piece 6,
// step 11: moved out of Theme.cpp, whose own look is Kalibre's alone). It carries the
// JUCE half of Kalibre's wiring too: the clipboard, the keys held, the modal gate and
// the menus shown, as JUCE knows them while its components carry Kalibre's views.
#include "JuceLook.h"
#include "BuiltFor.h"
#include "DrawJuce.h"
#include "OwnTypes.h"
#include "UiJuce.h"
#include "Window.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "WindowLinux.h"
#endif

namespace kal::theme
{
using namespace juce;

namespace
{
// The theme's font as JUCE's (FontOptions with its points).
Font jf (float points = bodyPoints, bool bold = false) { return JuceCanvas::fontFor (font (points, bold)); }

// The palette changed: what JUCE draws, and every JUCE window, drawn again.
void paletteChanged()
{
    if (auto* look = dynamic_cast<JuceLook*> (&juce::LookAndFeel::getDefaultLookAndFeel())) look->useThemeColours();
    auto& desktop = Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto* comp = desktop.getComponent (i))
        {
            if (auto* w = dynamic_cast<ResizableWindow*> (comp)) w->setBackgroundColour (juceColour (ground));
            comp->sendLookAndFeelChange();
            comp->repaint();
        }
}
} // namespace

JuceLook::JuceLook()
{
    useThemeColours();
    setPaletteWatcher (&paletteChanged);
    uikf::carryByJuce();   // what JUCE carries told to Kalibre's own half (UiJuce.h)
    // The text box copies through the system's clipboard (JUCE's, until piece 7).
    struct SystemClip : kf::ui::Clipboard
    {
        void copyText (const kf::String& t) override { juce::SystemClipboard::copyTextToClipboard (kal::toJuce (t)); }
        kf::String text() override { return kal::own (juce::SystemClipboard::getTextFromClipboard()); }
    };
    static SystemClip clip;
    kf::ui::setClipboard (&clip);
    // The keys held now, as JUCE knows them while its windows carry the views.
    kf::ui::setModifiersSource ([] { return kf::ui::Modifiers (juce::ModifierKeys::currentModifiers.getRawFlags()); });
    kf::ui::setKeysHeldSource ([] (const kf::ui::Key& k) { return uikf::toJuce (k).isCurrentlyDown(); });
    // A window of Kalibre's own shows its menus as Kalibre's other menus are shown (0197 layer 6).
    auto menus = [] (const kf::ui::Menu& menu, kf::draw::Rect area, const kf::ui::MenuShape& shape, std::function<void (int)> answer)
    {
        const auto at = juce::Rectangle<float> (area.x, area.y, area.w, area.h).getSmallestIntegerContainer();
        if (shape.oneColumn) uikf::showList (menu, at, shape, std::move (answer));   // a combo box's list
        else uikf::showAt (menu, at, std::move (answer));
    };
    // While JUCE has something modal open (a question, the toolbox, a menu), a
    // window of Kalibre's own gives it the press and the keys, as JUCE's own
    // windows did (0197 layer 7): a click elsewhere closes the toolbox; the
    // question's keys stay the question's.
    kf::ui::Window::setGate ({
        [] { return juce::Component::getCurrentlyModalComponent() != nullptr || uikf::systemFilePanelOpen(); },
        []
        {
           #if KF_MAC
            if (uikf::systemFilePanelOpen()) { uikf::frontMacPanel(); return; }   // the Mac's own Open or Save panel (0199 layer 5)
           #elif KF_WINDOWS
            if (uikf::systemFilePanelOpen()) { uikf::frontWinPanel(); return; }   // Windows' own (0199 layer 5)
           #endif
            if (auto* modal = juce::Component::getCurrentlyModalComponent())
            {
                juce::ModalComponentManager::getInstance()->bringModalComponentsToFront();
                modal->inputAttemptWhenModal();
            }
        },
        [] (const kf::ui::Key& k)
        {
            if (uikf::systemFilePanelOpen()) return true;
            const auto key = uikf::toJuce (k);
            for (auto* comp = juce::Component::getCurrentlyModalComponent(); comp != nullptr; comp = comp->getParentComponent())
                if (comp->keyPressed (key)) return true;
            return true;   // used either way: the windows it's held back from don't get it
        } });
   #if KF_MAC
    kf::ui::MacWindow::setMenuShower (menus);
   #elif KF_WINDOWS
    kf::ui::WindowsWindow::setMenuShower (menus);
   #elif KF_HAS_OWN_WINDOW_LINUX
    kf::ui::LinuxWindow::setMenuShower (menus);
   #else
    (void) menus;
   #endif
}

void JuceLook::useThemeColours()
{
    auto scheme = palettes()[(size_t) currentPalette()].light ? getLightColourScheme() : getDarkColourScheme();
    scheme.setUIColour (ColourScheme::windowBackground, juceColour (ground));
    scheme.setUIColour (ColourScheme::widgetBackground, juceColour (sunken));
    scheme.setUIColour (ColourScheme::menuBackground, juceColour (raised));
    scheme.setUIColour (ColourScheme::outline, juceColour (rule));
    scheme.setUIColour (ColourScheme::defaultText, juceColour (text));
    scheme.setUIColour (ColourScheme::defaultFill, juceColour (control));
    scheme.setUIColour (ColourScheme::highlightedText, juceColour (text));
    scheme.setUIColour (ColourScheme::highlightedFill, juceColour (rule));
    scheme.setUIColour (ColourScheme::menuText, juceColour (text));
    setColourScheme (scheme);

    setColour (ResizableWindow::backgroundColourId, juceColour (ground));
    setColour (DocumentWindow::textColourId, juceColour (text));
    setColour (TextButton::buttonColourId, juceColour (control));
    setColour (TextButton::buttonOnColourId, juceColour (accent));
    setColour (TextButton::textColourOffId, juceColour (ink));
    setColour (TextButton::textColourOnId, juceColour (ink));
    setColour (ToggleButton::textColourId, juceColour (text));
    setColour (ToggleButton::tickColourId, juceColour (ink));
    setColour (ToggleButton::tickDisabledColourId, juceColour (edge));
    setColour (juce::Label::textColourId, juceColour (text));
    setColour (PopupMenu::backgroundColourId, juceColour (raised));
    setColour (PopupMenu::textColourId, juceColour (text));
    setColour (PopupMenu::headerTextColourId, juceColour (textOnRaised));
    setColour (PopupMenu::highlightedBackgroundColourId, juceColour (rule));
    setColour (PopupMenu::highlightedTextColourId, juceColour (text));
    setColour (TooltipWindow::backgroundColourId, juceColour (raised));
    setColour (TooltipWindow::textColourId, juceColour (text));
    setColour (TooltipWindow::outlineColourId, juceColour (rule));
    setColour (juce::ScrollBar::thumbColourId, juceColour (scrollGrab));
    setColour (juce::ScrollBar::trackColourId, juceColour (sunken));
    setColour (AlertWindow::backgroundColourId, juceColour (raised));
    setColour (AlertWindow::textColourId, juceColour (text));
    setColour (AlertWindow::outlineColourId, juceColour (rule));
    setColour (juce::ComboBox::backgroundColourId, juceColour (control));
    setColour (juce::ComboBox::textColourId, juceColour (ink));
    setColour (juce::ComboBox::arrowColourId, juceColour (ink));
    setColour (juce::ComboBox::outlineColourId, juceColour (edge));
    setColour (TextEditor::backgroundColourId, juceColour (sunken));
    setColour (TextEditor::textColourId, juceColour (text));
    setColour (TextEditor::outlineColourId, juceColour (edge));
    setColour (TextEditor::focusedOutlineColourId, juceColour (focusRing));
    setColour (TextEditor::highlightColourId, juceColour (rule));
    setColour (CaretComponent::caretColourId, juceColour (text));
    setColour (juce::Slider::thumbColourId, juceColour (control));
    setColour (juce::Slider::trackColourId, juceColour (rule));
    setColour (juce::Slider::backgroundColourId, juceColour (sunken));
    setColour (juce::Slider::textBoxTextColourId, juceColour (text));
    setColour (juce::Slider::textBoxBackgroundColourId, juceColour (sunken));
    setColour (juce::Slider::textBoxOutlineColourId, juceColour (rule));
    setColour (juce::Slider::rotarySliderFillColourId, juceColour (control));
    setColour (juce::Slider::rotarySliderOutlineColourId, juceColour (rule));
    setColour (juce::ListBox::backgroundColourId, juceColour (sunken));
    setColour (juce::ListBox::outlineColourId, juceColour (rule));
    setColour (juce::ListBox::textColourId, juceColour (text));
    setColour (TreeView::backgroundColourId, juceColour (sunken));
    setColour (TreeView::selectedItemBackgroundColourId, juceColour (rule));
    setColour (TableHeaderComponent::backgroundColourId, juceColour (raised));
    setColour (TableHeaderComponent::textColourId, juceColour (text));
    setColour (TableHeaderComponent::outlineColourId, juceColour (rule));
    setColour (TabbedButtonBar::tabOutlineColourId, juceColour (rule));
    setColour (TabbedButtonBar::frontOutlineColourId, juceColour (rule));
    setColour (FileTreeComponent::highlightColourId, juceColour (rule));
    setColour (DirectoryContentsDisplayComponent::highlightColourId, juceColour (rule));
    setColour (DirectoryContentsDisplayComponent::textColourId, juceColour (text));
    setColour (ProgressBar::backgroundColourId, juceColour (sunken));
    setColour (ProgressBar::foregroundColourId, juceColour (control));
}

Font JuceLook::getTextButtonFont (TextButton&, int) { return jf(); }

Font JuceLook::getLabelFont (juce::Label& l) { return l.getFont().withHeight (l.getFont().getHeight()); }

int JuceLook::getTextButtonWidthToFitText (TextButton& b, int buttonHeight)
{
    const auto w = kf::draw::textWidthInt (own (b.getButtonText()), drawFont());
    return kf::largest (buttonHeight, w + 2 * px (buttonPadding));
}

void JuceLook::drawButtonBackground (Graphics& g, Button& b, const juce::Colour& base, bool highlighted, bool down)
{
    const auto on = b.getToggleState();
    // A button may have an "on" colour of its own (an armed track's, decision 0064).
    const auto own = b.getProperties()["onColour"];
    const bool ownOn = on && ! own.isVoid();
    const auto onFill = ownOn ? Colour ((uint32) (int64) own) : accent;
    auto fill = on ? onFill : (base == findColour (TextButton::buttonColourId) ? control : ownColour (base));
    if (! b.isEnabled()) fill = rule;
    else if (down) fill = on ? (ownOn ? onFill.darker (0.2f) : accentHeld) : controlHeld;
    else if (highlighted) fill = on ? (ownOn ? onFill.brighter (0.08f) : accentHover) : (fill == control ? controlHover : fill.brighter (0.1f));

    const auto area = b.getLocalBounds().toFloat().reduced (1.0f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    g.setColour (juceColour (fill));
    g.fillRoundedRectangle (area, radius);
    // A second "on" colour fills the right half (armed for audio and MIDI, decision 0065).
    if (const auto second = b.getProperties()["onColour2"]; ownOn && ! second.isVoid() && b.isEnabled())
    {
        Colour two ((uint32) (int64) second);
        if (down) two = two.darker (0.2f); else if (highlighted) two = two.brighter (0.08f);
        g.saveState();
        g.reduceClipRegion (area.withLeft (area.getCentreX()).toNearestInt());
        g.setColour (juceColour (two));
        g.fillRoundedRectangle (area, radius);
        g.restoreState();
    }
    if (b.hasKeyboardFocus (false)) drawFocusRing (g, area, radius);
}

void JuceLook::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    const auto f = jf (b.getHeight() < px (24) ? smallPoints : bodyPoints);
    g.setFont (f);
    g.setColour (juceColour (b.isEnabled() ? ink : edge));
    const auto area = b.getLocalBounds();
    g.drawText (b.getButtonText(), area.reduced (2, 0), kf::draw::centred, true);
    // No bar under a chosen button's label: the user didn't want it (16 November).
}

void JuceLook::drawTickBox (Graphics& g, Component& c, float x, float y, float w, float h, bool ticked, bool enabled,
                               bool highlighted, bool)
{
    Rectangle<float> box (x, y, w, h);
    g.setColour (juceColour (ticked ? accent : (highlighted ? frameHover : sunken)));
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (juceColour (ticked ? accentHeld : edge));
    g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
    if (ticked)
    {
        Path p;
        p.startNewSubPath (box.getX() + w * 0.22f, box.getCentreY());
        p.lineTo (box.getX() + w * 0.43f, box.getBottom() - h * 0.25f);
        p.lineTo (box.getRight() - w * 0.2f, box.getY() + h * 0.25f);
        g.setColour (juceColour (enabled ? ink : edge));
        g.strokePath (p, PathStrokeType (2.0f));
    }
    if (c.hasKeyboardFocus (false)) drawFocusRing (g, box.expanded (3.0f), 4.0f);
}

void JuceLook::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool down)
{
    const auto boxSize = (float) kf::smallest (px (16), b.getHeight() - 4);
    drawTickBox (g, b, 2.0f, ((float) b.getHeight() - boxSize) * 0.5f, boxSize, boxSize, b.getToggleState(), b.isEnabled(),
                 highlighted, down);
    g.setColour (juceColour (b.isEnabled() ? text : textSecondary));
    g.setFont (jf());
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (kf::roundToInt (boxSize) + 8), kf::draw::centredLeft, 1);
}

Font JuceLook::getPopupMenuFont() { return jf(); }

void JuceLook::drawPopupMenuBackgroundWithOptions (Graphics& g, int w, int h, const PopupMenu::Options&)
{
    g.fillAll (juceColour (raised));
    g.setColour (juceColour (rule));
    g.drawRect (0, 0, w, h, 1);
}

Font JuceLook::getMenuBarFont (MenuBarComponent&, int, const juce::String&) { return jf(); }

void JuceLook::drawMenuBarBackground (Graphics& g, int w, int h, bool, MenuBarComponent&)
{
    g.fillAll (juceColour (ground));
    g.setColour (juceColour (rule));
    g.fillRect (0, h - 1, w, 1);
}

void JuceLook::drawMenuBarItem (Graphics& g, int w, int h, int, const juce::String& t, bool over, bool open, bool,
                                   MenuBarComponent& bar)
{
    if (open || over)
    {
        g.setColour (juceColour (raised));
        g.fillRect (0, 0, w, h - 1);
    }
    g.setColour (juceColour (text));
    g.setFont (getMenuBarFont (bar, 0, t));
    g.drawFittedText (t, 0, 0, w, h, kf::draw::centred, 1);
}

static TextLayout layoutTip (const kf::String& t)
{
    AttributedString s;
    s.setJustification (kf::draw::topLeft);
    s.append (toJuce (t), jf(), juceColour (text));
    TextLayout layout;
    layout.createLayoutWithBalancedLineLengths (s, 10000.0f);
    return layout;
}

Rectangle<int> JuceLook::getTooltipBounds (const juce::String& tip, Point<int> pos, Rectangle<int> parent)
{
    const auto layout = layoutTip (tip);
    const auto w = (int) std::ceil (layout.getWidth()) + 20;
    const auto h = (int) std::ceil (layout.getHeight()) + 12;
    return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                           pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

void JuceLook::drawTooltip (Graphics& g, const juce::String& t, int w, int h)
{
    const auto bounds = Rectangle<int> (w, h).toFloat();
    g.setColour (juceColour (raised));
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (juceColour (rule));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
    layoutTip (t).draw (g, bounds.reduced (10.0f, 6.0f));
}

void JuceLook::drawScrollbar (Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    g.setColour (juceColour (sunken));
    g.fillRect (x, y, w, h);
    const auto thumb = vertical ? Rectangle<int> (x, thumbStart, w, thumbSize) : Rectangle<int> (thumbStart, y, thumbSize, h);
    g.setColour (juceColour (down ? control : (over ? edge : scrollGrab)));
    g.fillRoundedRectangle (thumb.toFloat().reduced (2.0f), 3.0f);
}

void JuceLook::drawCornerResizer (Graphics& g, int w, int h, bool over, bool dragging)
{
    g.setColour (juceColour (dragging || over ? control : edge));
    for (float i = 0.3f; i < 1.0f; i += 0.3f)
        g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.5f);
}

void JuceLook::drawStretchableLayoutResizerBar (Graphics& g, int w, int h, bool vertical, bool over, bool dragging)
{
    g.fillAll (juceColour (ground));
    g.setColour (juceColour (dragging ? control : (over ? edge : rule)));
    if (vertical) g.fillRect (w / 2 - 1, 0, 2, h);
    else g.fillRect (0, h / 2 - 1, w, 2);
    // A grip in the middle, so it reads as something to drag.
    g.setColour (juceColour (dragging || over ? control : edge));
    const auto c = Point<float> ((float) w * 0.5f, (float) h * 0.5f);
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre (vertical ? c.translated (0, (float) i * 6) : c.translated ((float) i * 6, 0)));
}

void JuceLook::drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box)
{
    const auto area = Rectangle<int> (w, h).toFloat().reduced (1.0f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    g.setColour (juceColour (down ? controlHeld : (box.isMouseOver (true) ? controlHover : control)));
    g.fillRoundedRectangle (area, radius);
    Path arrow;
    const auto ax = area.getRight() - 12.0f, ay = area.getCentreY();
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (juceColour (ink));
    g.fillPath (arrow);
    if (box.hasKeyboardFocus (true)) drawFocusRing (g, area, radius);
}

Font JuceLook::getComboBoxFont (juce::ComboBox& b) { return jf (b.getHeight() < px (24) ? smallPoints : bodyPoints); }

void JuceLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 0, box.getWidth() - 22, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, juceColour (ink));
}

void JuceLook::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    const bool vertical = style == juce::Slider::LinearVertical;
    const auto r = Rectangle<int> (x, y, w, h).toFloat();
    const float track = 4.0f;
    auto rail = vertical ? Rectangle<float> (track, r.getHeight()).withCentre (r.getCentre())
                         : Rectangle<float> (r.getWidth(), track).withCentre (r.getCentre());
    g.setColour (juceColour (sunken));
    g.fillRoundedRectangle (rail, 2.0f);
    g.setColour (juceColour (edge));
    g.drawRoundedRectangle (rail, 2.0f, 1.0f);
    const float thumbLong = 10.0f, thumbShort = vertical ? kf::smallest (r.getWidth(), 22.0f) : kf::smallest (r.getHeight(), 18.0f);
    auto thumb = vertical ? Rectangle<float> (thumbShort, thumbLong).withCentre ({ r.getCentreX(), pos })
                          : Rectangle<float> (thumbLong, thumbShort).withCentre ({ pos, r.getCentreY() });
    const bool held = s.isMouseButtonDown();
    g.setColour (juceColour (held ? accent : (s.isMouseOver() ? controlHover : control)));
    g.fillRoundedRectangle (thumb, 3.0f);
    g.setColour (juceColour (ink));
    if (vertical) g.fillRect (thumb.withSizeKeepingCentre (thumb.getWidth() - 6.0f, 1.5f));
    else g.fillRect (thumb.withSizeKeepingCentre (1.5f, thumb.getHeight() - 6.0f));
    if (s.hasKeyboardFocus (false)) drawFocusRing (g, thumb.expanded (3.0f), 4.0f);
}

void JuceLook::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto r = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const auto size = kf::smallest (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const auto radius = size * 0.5f;
    const auto angle = start + pos * (end - start);
    Path back;
    back.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, start, end, true);
    g.setColour (juceColour (rule));
    g.strokePath (back, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    // A pan knob fills from the centre.
    const bool centred = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = centred ? (start + end) * 0.5f : start;
    Path value;
    value.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, kf::smallest (from, angle), kf::largest (from, angle), true);
    g.setColour (juceColour (s.isMouseButtonDown() ? accent : control));
    g.strokePath (value, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (juceColour (text));
    g.drawLine (c.x, c.y, c.x + (radius - 5.0f) * std::sin (angle), c.y - (radius - 5.0f) * std::cos (angle), 2.0f);
    if (s.hasKeyboardFocus (false)) drawFocusRing (g, r.withSizeKeepingCentre (size + 4, size + 4), size * 0.5f);
}

juce::Label* JuceLook::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (jf (smallPoints));
    l->setColour (juce::Label::textColourId, juceColour (text));
    l->setColour (juce::Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, Colours::transparentBlack);
    return l;
}

void JuceLook::fillTextEditorBackground (Graphics& g, int w, int h, TextEditor&)
{
    g.setColour (juceColour (sunken));
    g.fillRoundedRectangle (Rectangle<int> (w, h).toFloat(), 4.0f);
}

void JuceLook::drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& e)
{
    g.setColour (juceColour (e.hasKeyboardFocus (true) ? focusRing : edge));
    g.drawRoundedRectangle (Rectangle<int> (w, h).toFloat().reduced (0.5f), 4.0f, e.hasKeyboardFocus (true) ? 2.0f : 1.0f);
}

void deviceColours (juce::Image& image)
{
    if (! image.isValid()) return;
    static_assert (sizeof (PixelARGB) == 4);
    if (image.getFormat() != Image::ARGB)
    {
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
            {
                const auto c = image.getPixelAt (x, y);
                image.setPixelAt (x, y, juceColour (deviceColour (ownColour (c))));
            }
        return;
    }
    const Image::BitmapData bits (image, Image::BitmapData::readWrite);
    uint32 lastIn = 0, lastOut = 0;
    for (int y = 0; y < bits.height; ++y)
    {
        auto* line = bits.getLinePointer (y);
        for (int x = 0; x < bits.width; ++x)
        {
            auto* px = reinterpret_cast<PixelARGB*> (line + x * bits.pixelStride);
            // Opaque (nearly all): read and written as the 32-bit word it is (0xAARRGGBB).
            auto* word = reinterpret_cast<uint32*> (px);
            const uint32 raw = *word;
            if ((raw >> 24) == 0xffu)
            {
                if (raw != lastIn) { lastIn = raw; lastOut = deviceColourOpaque (raw); }
                *word = lastOut | 0xff000000u;
                continue;
            }
            const uint8 alpha = px->getAlpha();
            if (alpha == 0) continue;
            PixelARGB plain = *px;
            plain.unpremultiply();
            const uint32 in = (plain.getNativeARGB() & 0x00ffffffu) | 0xff000000u;
            if (in != lastIn) { lastIn = in; lastOut = deviceColourOpaque (in); }
            PixelARGB out (alpha, (uint8) ((lastOut >> 16) & 255), (uint8) ((lastOut >> 8) & 255), (uint8) (lastOut & 255));
            out.premultiply();
            *px = out;
        }
    }
}

void drawFocusRing (Graphics& g, Rectangle<float> area, float radius)
{
    g.setColour (juceColour (focusRing));
    const auto w = (float) focusRingWidth;
    g.drawRoundedRectangle (area.reduced (w * 0.5f), radius, w);
}

} // namespace kal::theme
