#include "Maths.h"
#include "PluginWindow.h"
#include "Messages.h"
#include "PluginViewEditor.h"
#include "Window.h"
#include "Theme.h"
#include "UiJuce.h"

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
    void holdOther (juce::Component& e)
    {
        other = &e;
        part = std::make_unique<uikf::Foreign> (e);
        e.setVisible (true);
        shown = part.get();
        // Its place first: put in the window, it's given the view's.
        shown->setBounds (kf::draw::Rect { 0, 0, (float) e.getWidth(), (float) e.getHeight() });
        add (*shown);
        resized();
    }
    bool resizable() const
    {
        if (panel != nullptr) return panel->isResizable();
        return other != nullptr && editors::isResizable (*other);
    }
    int contentWidth() const { return panel != nullptr ? panel->getWidth() : other != nullptr ? other->getWidth() : 0; }
    int contentHeight() const { return panel != nullptr ? panel->getHeight() : other != nullptr ? other->getHeight() : 0; }
    void resized() override
    {
        if (shown == nullptr || gone) return;
        const bool was = owner != nullptr && owner->placing;
        if (owner != nullptr) owner->placing = true;
        const auto r = resizable() ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                   : kf::draw::Rect { 0, 0, (float) contentWidth(), (float) contentHeight() };
        if (panel != nullptr) panel->setBounds (r);
        else
        {
            shown->setBounds (r);
            if (! other->isOnDesktop()) other->setBounds (uikf::toJuce (r));
        }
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
        if (part != nullptr) part->forget();
        gone = true;
    }
    void takeOut()
    {
        if (part != nullptr) remove (*part);
        part.reset();
        shown = nullptr;
        panel = nullptr;
        other = nullptr;
        gone = false;
    }
    PluginWindow* owner = nullptr;   // set once it's made
    DevicePanel* panel = nullptr;                 // the device's panel
    juce::Component* other = nullptr;             // or JUCE's editor (the tests)
    std::unique_ptr<uikf::Foreign> part;          // its JUCE part
    kf::ui::View* shown = nullptr;                // whichever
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

PluginWindow::PluginWindow (const kf::String& title, juce::Component* editor, std::function<void()> closed)
    : SettingsWindow (title, std::make_unique<Held>(), editor->getWidth(), editor->getHeight(),
                      minimum (editors::limitsOf (*editor), true), minimum (editors::limitsOf (*editor), false), kindFor (editors::isResizable (*editor))),
      onClosed (std::move (closed))
{
    windows().push_back (this);
    held().owner = this;
    setClosedByEscape (false);
    setOnClose ([this] { closeButtonPressed(); });
    // A device's panel the tests carried (testing::openRaw): held straight, as Kalibre holds it.
    if (auto* panel = editors::Carrier::uncarry (editor)) hold (panel);
    else holdOther (editor);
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
}

void PluginWindow::holdOther (juce::Component* editor)
{
    if (editor == nullptr) return;
    other.reset (editor);
    placing = true;
    setSize (editor->getWidth(), editor->getHeight());
    placing = false;
    held().holdOther (*editor);
    editor->addComponentListener (this);
}

void PluginWindow::empty()
{
    if (! hasContent()) return;
    if (devicePanel != nullptr) devicePanel->removeWatcher (this);
    if (other != nullptr) other->removeComponentListener (this);
    held().letGo();
    devicePanel.reset();   // the plug-in told, its window deleted while still in this one (0186)
    other.reset();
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
void PluginWindow::componentMovedOrResized (juce::Component& c, bool, bool resized)
{
    if (! resized || placing || &c != other.get()) return;
    follow (c.getWidth(), c.getHeight());
}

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
