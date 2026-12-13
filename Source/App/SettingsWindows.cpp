#include "SettingsWindows.h"
#include "OwnTypes.h"

namespace kal
{
using namespace juce;

SettingsWindow::SettingsWindow (const juce::String& title, Component* content, int w, int h)
    : DocumentWindow (title, theme::ground, DocumentWindow::closeButton)
{
    setUsingNativeTitleBar (true);
    setContentOwned (content, false);
    setResizable (true, false);
    setResizeLimits (360, 300, 10000, 10000);
    setSize (w, h);
}

bool SettingsWindow::keyPressed (const KeyPress& k)
{
    if (k == KeyPress ('w', ModifierKeys::commandModifier, 0) || k.getKeyCode() == KeyPress::escapeKey)
    {
        setVisible (false);
        return true;
    }
    return DocumentWindow::keyPressed (k);
}

//==============================================================================
// The studio's settings are taller than most screens: they scroll.
struct StudioWindow::View : public Component
{
    explicit View (Controller& c) : studio (c)
    {
        setTitle ("Studio");
        viewport.setViewedComponent (&studio);
        viewport.setScrollBarsShown (true, false);
        addAndMakeVisible (viewport.onScreen());
    }
    void paint (Graphics& g) override { g.fillAll (theme::ground); }
    void resized() override
    {
        viewport.setBounds (getLocalBounds().reduced (theme::px (8)));
        studio.setSize (viewport.getWidth() - viewport.getScrollBarThickness(),
                        jmax (viewport.getHeight(), studio.preferredHeight()));
    }

    StudioPanel studio;   // Kalibre's own view (0197)
    theme::Viewport viewport;   // Kalibre's own (0197 layer 4)
};

StudioWindow::StudioWindow (Controller& c)
    : SettingsWindow ("Studio", new View (c), 560, 760)
{
    view = dynamic_cast<View*> (getContentComponent());
    studio = &view->studio;
}

void StudioWindow::showAgents()
{
    view->resized();
    view->viewport.setViewPosition (0, jmax (0, studio->agentsTop()));
}

//==============================================================================
namespace
{
// Kalibre's own view (kf::ui, 0197, layer 2), holding the keys' panel.
struct KeysView : public kf::ui::View
{
    explicit KeysView (Keys& k) : keys (k)
    {
        describe (kf::ui::Role::none, "Keys");
        add (keys);
    }
    void paint (kf::draw::Canvas& canvas) override { Pen g (canvas); g.fillAll (theme::ground); }
    void resized() override { uikf::place (keys, uikf::area (*this).reduced (theme::px (8))); }
    KeysPanel keys;
};
} // namespace

KeysWindow::KeysWindow (Keys& k)
    : SettingsWindow ("Keys", new uikf::Carried<KeysView> (k), 520, 680)
{
    keys = &dynamic_cast<uikf::Carried<KeysView>&> (*getContentComponent())->keys;
}

} // namespace kal
