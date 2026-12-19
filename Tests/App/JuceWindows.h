// JUCE's DocumentWindow for a settings window (0199 layer 7, piece 6): what
// KALIBRE_JUCE_WINDOWS=on gave before JUCE's windows left Kalibre. The tests that
// compare Kalibre's own windows with JUCE's make JUCE's here, until piece 8:
// `testing::JuceWindows juce;` and every SettingsWindow made meanwhile is JUCE's.
#pragma once

#include "DrawJuce.h"
#include "OwnTypesJuce.h"
#include "SettingsWindow.h"
#include "Theme.h"
#include "UiJuce.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace kal::testing
{
// JUCE's DocumentWindow holding the view, as SettingsWindow made it before layer 7.
struct JuceShownWindow : public juce::DocumentWindow
{
    JuceShownWindow (const kf::String& title, kf::ui::View& root, int w, int h, int minW, int minH, SettingsWindow::Kind kind)
        : DocumentWindow (toJuce (title), juceColour (theme::ground), kind.closable ? DocumentWindow::closeButton : 0), carrier (root)
    {
        setUsingNativeTitleBar (true);
        setContentNonOwned (&carrier, false);
        setResizable (kind.resizable, false);
        setAlwaysOnTop (kind.inFront);
        setResizeLimits (minW, minH, 10000, 10000);
        setSize (w, h);
    }
    void closeButtonPressed() override { if (owner != nullptr) owner->close(); else setVisible (false); }
    bool keyPressed (const juce::KeyPress& k) override
    {
        if ((owner == nullptr || owner->closable) && SettingsWindow::Shown::closes (uikf::toKf (k), owner == nullptr || owner->escapeCloses))
        {
            closeButtonPressed();
            return true;
        }
        return DocumentWindow::keyPressed (k);
    }
    uikf::JuceView carrier;
    SettingsWindow::Shown* owner = nullptr;
};

struct JuceShown : public SettingsWindow::Shown
{
    JuceShown (const kf::String& title, kf::ui::View& root, int w, int h, int minW, int minH, SettingsWindow::Kind kind)
        : window (title, root, w, h, minW, minH, kind)
    {
        window.owner = this;
    }
    ~JuceShown() override { window.clearContentComponent(); }
    void setVisible (bool v) override { window.setVisible (v); }
    bool isVisible() const override { return window.isVisible(); }
    void toFront (bool takeKeys) override { window.toFront (takeKeys); }
    kf::draw::IntRect screenBounds() const override
    {
        if (auto* c = window.getContentComponent()) return uikf::toKfInt (c->getScreenBounds());
        return uikf::toKfInt (window.getScreenBounds());
    }
    void setScreenBounds (kf::draw::IntRect kept) override
    {
        const auto r = uikf::toJuce (kept);
        // The window's frame around content this big, here.
        const auto border = window.getContentComponentBorder();
        window.setBounds (r.getX() - border.getLeft(), r.getY() - border.getTop(),
                          r.getWidth() + border.getLeftAndRight(), r.getHeight() + border.getTopAndBottom());
    }
    kf::draw::Image picture (float scale) const override
    {
        if (auto* c = window.getContentComponent()) return kfImageOf (c->createComponentSnapshot (c->getLocalBounds(), true, scale));
        return {};
    }
    mutable JuceShownWindow window;
};

// While one is held, every settings window made is JUCE's DocumentWindow.
struct JuceWindows
{
    explicit JuceWindows (bool on = true) { set (on); }
    ~JuceWindows() { set (false); }
    static void set (bool on)
    {
        if (on)
            SettingsWindow::otherWindowForTests() = [] (const kf::String& t, kf::ui::View& v, int w, int h, int minW, int minH, SettingsWindow::Kind k)
            {
                return std::unique_ptr<SettingsWindow::Shown> (std::make_unique<JuceShown> (t, v, w, h, minW, minH, k));
            };
        else SettingsWindow::otherWindowForTests() = nullptr;
    }
};
} // namespace kal::testing
