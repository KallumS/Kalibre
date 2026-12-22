#include "Maths.h"
#include "PluginWindow.h"
#include "Messages.h"
#include "PluginViewEditor.h"
#include "Window.h"
#include "Theme.h"

namespace kal
{

// The plug-in's window, filling the view (or at its top left, when it can't be
// resized): the device's panel, a view of Kalibre's own, held straight (a plug-in
// Kalibre hosts itself has the view the system draws it in inside it: nothing of
// JUCE's between, 0199 layer 4); or JUCE's hosting's editor in the tests, JUCE's
// part (uikf::Foreign).
struct PluginWindow::Held : public kf::ui::View
{
    Held() { describe (kf::ui::Role::none, {}); }
    ~Held() override { if (shown != nullptr && ! gone) remove (*shown); }
    void hold (DevicePanel& p)
    {
        panel = &p;
        shown = &p;
        shown->setBounds (kf::draw::Rect { 0, 0, (float) p.getWidth(), (float) p.getHeight() });
        add (*shown);
        resized();
    }
    bool resizable() const
    {
        return panel != nullptr && panel->isResizable();
    }
    int contentWidth() const { return panel != nullptr ? panel->getWidth() : 0; }
    int contentHeight() const { return panel != nullptr ? panel->getHeight() : 0; }
    void resized() override
    {
        if (shown == nullptr || gone) return;
        const bool was = owner != nullptr && owner->placing;
        if (owner != nullptr) owner->placing = true;
        const auto r = resizable() ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                   : kf::draw::Rect { 0, 0, (float) contentWidth(), (float) contentHeight() };
        if (panel != nullptr) panel->setBounds (r);
        if (owner != nullptr) owner->placing = was;
        // A panel that can't be this size (smaller than it allows): the window takes the one it took.
        if (owner != nullptr && ! was && ! gone && (contentWidth() != (int) r.w || contentHeight() != (int) r.h))
            owner->follow (contentWidth(), contentHeight());
    }
    // Its window about to be deleted where it is: let go of it, not touching it
    // (a panel takes itself out of this one as it goes).
    void letGo()
    {
        if (shown == nullptr || gone) return;
        gone = true;
    }
    void takeOut()
    {
        shown = nullptr;
        panel = nullptr;
        gone = false;
    }
    PluginWindow* owner = nullptr;   // set once it's made
    DevicePanel* panel = nullptr;                 // the device's panel
    kf::ui::View* shown = nullptr;                // it, while held
    bool gone = false;
};

namespace
{
int minimum (const std::optional<editors::Limits>& l, bool width)
{
    if (l) return kf::largest (1, width ? l->minWidth : l->minHeight);
    return 1;
}

SettingsWindow::Kind kindFor (bool resizable)
{
    SettingsWindow::Kind k;
    k.resizable = resizable;
    return k;
}
} // namespace

namespace
{
std::vector<PluginWindow*>& windows()   // the message thread's
{
    static std::vector<PluginWindow*> all;
    return all;
}
} // namespace

const std::vector<PluginWindow*>& PluginWindow::all() { return windows(); }

PluginWindow::PluginWindow (const kf::String& title, DevicePanel* panel, std::function<void()> closed)
    : SettingsWindow (title, std::make_unique<Held>(), panel->getWidth(), panel->getHeight(),
                      minimum (editors::limitsOf (*panel), true), minimum (editors::limitsOf (*panel), false), kindFor (panel->isResizable())),
      onClosed (std::move (closed))
{
    windows().push_back (this);
    held().owner = this;
    setClosedByEscape (false);   // Esc is the plug-in's
    setOnClose ([this] { closeButtonPressed(); });
    hold (panel);
}

PluginWindow::PluginWindow (const kf::String& title, DeviceInstance& plugin, Kind kind)
    : SettingsWindow (title, std::make_unique<Held>(), 400, 300, 1, 1, kind)
{
    windows().push_back (this);
    held().owner = this;
    setClosedByEscape (false);
    setOnClose ([this] { closeButtonPressed(); });
    centreWithSize (400, 300);
    setVisible (true);
    hold (editors::open (plugin));
    if (hasContent()) centreWithSize (held().contentWidth(), held().contentHeight());
    toFront (false);
}

PluginWindow::~PluginWindow()
{
    auto& all = windows();
    all.erase (std::remove (all.begin(), all.end(), this), all.end());
    empty();
}

PluginWindow::Held& PluginWindow::held() { return static_cast<Held&> (SettingsWindow::content()); }

void PluginWindow::hold (DevicePanel* panel)
{
    if (panel == nullptr) return;
    devicePanel.reset (panel);
    placing = true;
    setSize (panel->getWidth(), panel->getHeight());
    placing = false;
    held().hold (*panel);
    panel->addWatcher (this);
    // One that said its size only as it was put in here (Kontakt 8, UAT 22 December).
    if (panel->getWidth() != getWidth() || panel->getHeight() != getHeight()) follow (panel->getWidth(), panel->getHeight());
}

void PluginWindow::empty()
{
    if (! hasContent()) return;
    if (devicePanel != nullptr) devicePanel->removeWatcher (this);
    held().letGo();
    devicePanel.reset();   // the plug-in told, its window deleted while still in this one (0186)
    held().takeOut();
}

void PluginWindow::retire (std::unique_ptr<PluginWindow> w, int afterMs)
{
    if (! w) return;
    w->onClosed = nullptr;
    w->empty();
    editors::retireOwn (std::move (w), afterMs);
}

void PluginWindow::closeButtonPressed()
{
    kf::messages::post ([f = onClosed] { if (f) f(); });
}

// The plug-in resized its own window: this one follows.
void PluginWindow::viewMovedOrResized (kf::ui::View& v, bool, bool resized)
{
    if (! resized || placing || &v != devicePanel.get()) return;
    follow (v.getWidth(), v.getHeight());
}

void PluginWindow::follow (int width, int height)
{
    placing = true;
    setSize (width, height);
    placing = false;
}

} // namespace kal
