#include "PluginWindow.h"
#include "Messages.h"
#include "Theme.h"
#include "UiJuce.h"

namespace kal
{

// The plug-in's window, filling the view (or at its top left, when it can't be resized).
struct PluginWindow::Held : public kf::ui::View
{
    Held() { describe (kf::ui::Role::none, {}); }
    ~Held() override { if (part != nullptr && ! gone) remove (*part); }
    void hold (juce::AudioProcessorEditor& e)
    {
        editor = &e;
        part = std::make_unique<uikf::Foreign> (e);
        e.setVisible (true);   // in JUCE's window its own; in Kalibre's, shown with the view
        // Its place first: put in the window, it's given the Foreign's.
        part->setBounds (kf::draw::Rect { 0, 0, (float) e.getWidth(), (float) e.getHeight() });
        add (*part);
        resized();
    }
    void resized() override
    {
        if (part == nullptr || gone) return;
        const bool was = owner != nullptr && owner->placing;
        if (owner != nullptr) owner->placing = true;
        const auto r = editor->isResizable() ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                             : kf::draw::Rect { 0, 0, (float) editor->getWidth(), (float) editor->getHeight() };
        part->setBounds (r);
        // In JUCE's window it's placed by its own bounds (in Kalibre's, by the Foreign's).
        if (! editor->isOnDesktop()) editor->setBounds (uikf::toJuce (r));
        if (owner != nullptr) owner->placing = was;
    }
    // Its window about to be deleted where it is: let go of it, not touching it.
    void letGo()
    {
        if (part == nullptr || gone) return;
        part->forget();
        gone = true;
    }
    void takeOut()
    {
        if (part != nullptr) remove (*part);
        part.reset();
        editor = nullptr;
        gone = false;
    }
    PluginWindow* owner = nullptr;   // set once it's made
    juce::AudioProcessorEditor* editor = nullptr;
    std::unique_ptr<uikf::Foreign> part;
    bool gone = false;
};

namespace
{
int minimum (juce::AudioProcessorEditor& e, bool width)
{
    if (auto* k = e.getConstrainer()) return juce::jmax (1, width ? k->getMinimumWidth() : k->getMinimumHeight());
    return 1;
}

SettingsWindow::Kind kindFor (juce::AudioProcessorEditor& e)
{
    SettingsWindow::Kind k;
    k.resizable = e.isResizable();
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

PluginWindow::PluginWindow (const juce::String& title, juce::AudioProcessorEditor* editor, std::function<void()> closed)
    : SettingsWindow (title, std::make_unique<Held>(), editor->getWidth(), editor->getHeight(),
                      minimum (*editor, true), minimum (*editor, false), kindFor (*editor)),
      onClosed (std::move (closed))
{
    windows().push_back (this);
    held().owner = this;
    setClosedByEscape (false);   // Esc is the plug-in's
    setOnClose ([this] { closeButtonPressed(); });
    hold (editor);
}

PluginWindow::PluginWindow (const juce::String& title, juce::AudioPluginInstance& plugin, Kind kind)
    : SettingsWindow (title, std::make_unique<Held>(), 400, 300, 1, 1, kind)
{
    windows().push_back (this);
    held().owner = this;
    setClosedByEscape (false);
    setOnClose ([this] { closeButtonPressed(); });
    centreWithSize (400, 300);
    setVisible (true);
    hold (editors::open (plugin));
    if (content) centreWithSize (content->getWidth(), content->getHeight());
    toFront (false);
}

PluginWindow::~PluginWindow()
{
    auto& all = windows();
    all.erase (std::remove (all.begin(), all.end(), this), all.end());
    empty();
}

PluginWindow::Held& PluginWindow::held() { return static_cast<Held&> (SettingsWindow::content()); }

void PluginWindow::hold (juce::AudioProcessorEditor* editor)
{
    if (editor == nullptr) return;
    content.reset (editor);
    placing = true;
    setSize (editor->getWidth(), editor->getHeight());
    placing = false;
    held().hold (*editor);
    editor->addComponentListener (this);
}

void PluginWindow::empty()
{
    if (! content) return;
    content->removeComponentListener (this);
    held().letGo();
    content.reset();   // the plug-in told, its window deleted while still in this one (0186)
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
    if (! resized || placing || &c != content.get()) return;
    placing = true;
    setSize (c.getWidth(), c.getHeight());
    placing = false;
}

} // namespace kal
