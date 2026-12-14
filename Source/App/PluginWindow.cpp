#include "PluginWindow.h"
#include "Messages.h"
#include "Theme.h"
#include "UiJuce.h"

namespace kal
{

// The plug-in's window, filling the view (or at its top left, when it can't be resized).
struct PluginWindow::Held : public kf::ui::View
{
    explicit Held (juce::AudioProcessorEditor& e) : editor (e), part (e)
    {
        describe (kf::ui::Role::none, {});
        e.setVisible (true);   // in JUCE's window its own; in Kalibre's, shown with the view
        add (part);
    }
    ~Held() override { if (! gone) remove (part); }
    void resized() override
    {
        if (gone) return;
        const bool was = owner != nullptr && owner->placing;
        if (owner != nullptr) owner->placing = true;
        const auto r = editor.isResizable() ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                            : kf::draw::Rect { 0, 0, (float) editor.getWidth(), (float) editor.getHeight() };
        part.setBounds (r);
        // In JUCE's window it's placed by its own bounds (in Kalibre's, by the Foreign's).
        if (! editor.isOnDesktop()) editor.setBounds (uikf::toJuce (r));
        if (owner != nullptr) owner->placing = was;
    }
    // Its window about to be deleted where it is: let go of it, not touching it.
    void letGo()
    {
        if (gone) return;
        part.forget();
        gone = true;
    }
    void takeOut() { remove (part); }
    PluginWindow* owner = nullptr;   // set once it's made
    juce::AudioProcessorEditor& editor;
    uikf::Foreign part;
    bool gone = false;
};

namespace
{
int minimum (juce::AudioProcessorEditor& e, bool width)
{
    if (auto* k = e.getConstrainer()) return juce::jmax (1, width ? k->getMinimumWidth() : k->getMinimumHeight());
    return 1;
}
} // namespace

PluginWindow::PluginWindow (const juce::String& title, juce::AudioProcessorEditor* editor, std::function<void()> closed)
    : SettingsWindow (title, std::make_unique<Held> (*editor), editor->getWidth(), editor->getHeight(),
                      minimum (*editor, true), minimum (*editor, false), editor->isResizable()),
      onClosed (std::move (closed)),
      content (editor)
{
    held().owner = this;
    editor->addComponentListener (this);
    setClosedByEscape (false);   // Esc is the plug-in's
    setOnClose ([this] { closeButtonPressed(); });
}

PluginWindow::~PluginWindow() { empty(); }

PluginWindow::Held& PluginWindow::held() { return static_cast<Held&> (SettingsWindow::content()); }

void PluginWindow::empty()
{
    if (! content) return;
    content->removeComponentListener (this);
    held().letGo();
    content.reset();   // the plug-in told, its window deleted while still in this one (0186)
    held().takeOut();
}

void PluginWindow::retire (std::unique_ptr<PluginWindow> w)
{
    if (! w) return;
    w->onClosed = nullptr;
    w->empty();
    editors::retireOwn (std::move (w));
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
