#include "Maths.h"
#include "SettingsWindows.h"
#include "OwnTypes.h"
#include "Pen.h"

namespace kal
{
using namespace juce;

//==============================================================================
// The studio's settings are taller than most screens: they scroll.
struct StudioWindow::View : public kf::ui::View
{
    explicit View (Controller& c) : studio (c)
    {
        describe (kf::ui::Role::none, "Studio");
        viewport.setViewedComponent (&studio);
        viewport.setScrollBarsShown (true, false);
        add (viewport);
        viewport.setVisible (true);
    }
    void resized() override
    {
        uikf::place (viewport, uikf::area (*this).reduced (theme::px (8)));
        studio.setSize (viewport.getWidth() - viewport.getScrollBarThickness(),
                        kf::largest (viewport.getHeight(), studio.preferredHeight()));
    }

    StudioPanel studio;   // Kalibre's own view (0197)
    theme::Viewport viewport;   // Kalibre's own (0197 layer 4)
};

StudioWindow::StudioWindow (Controller& c)
    : SettingsWindow ("Studio", std::make_unique<View> (c), 560, 760)
{
    view = &dynamic_cast<View&> (content());
    studio = &view->studio;
}

void StudioWindow::showAgents()
{
    view->resized();
    view->viewport.setViewPosition (0, kf::largest (0, studio->agentsTop()));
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
    : SettingsWindow ("Keys", std::make_unique<KeysView> (k), 520, 680)
{
    keys = &dynamic_cast<KeysView&> (content()).keys;
}

} // namespace kal
