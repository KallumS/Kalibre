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
// resized). A plug-in Kalibre hosts itself (PluginViewEditor) is held straight,
// in a window of Kalibre's own: the view the system draws it in is a child of
// this one, nothing of JUCE's between (0199 layer 4). Any other (JUCE's
// hosting, a plug-in apart's stand-in, a generic panel), or in JUCE's window,
// is JUCE's part (uikf::Foreign).
struct PluginWindow::Held : public kf::ui::View
{
    Held() { describe (kf::ui::Role::none, {}); }
    ~Held() override { if (shown != nullptr && ! gone) remove (*shown); }
    void hold (juce::AudioProcessorEditor& e, bool straight)
    {
        editor = &e;
        own = straight ? dynamic_cast<PluginViewEditor*> (&e) : nullptr;
        if (own != nullptr)
        {
            own->holdStraight (true);
            own->whereHeld = [this]
            {
                if (owner == nullptr || owner->ownWindow() == nullptr || shown == nullptr) return juce::Rectangle<int>();
                return uikf::toJuce (owner->ownWindow()->screenAreaOf (*shown));
            };
            shown = &own->pluginView().area();
        }
        else
        {
            part = std::make_unique<uikf::Foreign> (e);
            e.setVisible (true);   // in JUCE's window its own; in Kalibre's, shown with the view
            shown = part.get();
        }
        // Its place first: put in the window, it's given the view's.
        shown->setBounds (kf::draw::Rect { 0, 0, (float) e.getWidth(), (float) e.getHeight() });
        add (*shown);
        resized();
    }
    void resized() override
    {
        if (shown == nullptr || gone) return;
        const bool was = owner != nullptr && owner->placing;
        if (owner != nullptr) owner->placing = true;
        const auto r = editor->isResizable() ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                             : kf::draw::Rect { 0, 0, (float) editor->getWidth(), (float) editor->getHeight() };
        shown->setBounds (r);
        // In JUCE's window it's placed by its own bounds (in Kalibre's, by the view's);
        // one held straight is told its size this way.
        if (! editor->isOnDesktop()) editor->setBounds (uikf::toJuce (r));
        if (owner != nullptr) owner->placing = was;
        // One held straight that can't be this size (smaller than it allows): the window takes the one it took.
        if (own != nullptr && owner != nullptr && ! was && ! gone
            && (editor->getWidth() != (int) r.w || editor->getHeight() != (int) r.h))
            owner->follow (*editor);
    }
    // Its window about to be deleted where it is: let go of it, not touching it
    // (one held straight takes its view out of this one itself, as it goes).
    void letGo()
    {
        if (shown == nullptr || gone) return;
        if (part != nullptr) part->forget();
        gone = true;
    }
    void takeOut()
    {
        if (part != nullptr) remove (*part);
        else if (shown != nullptr && ! gone) remove (*shown);
        part.reset();
        shown = nullptr;
        own = nullptr;
        editor = nullptr;
        gone = false;
    }
    PluginWindow* owner = nullptr;   // set once it's made
    juce::AudioProcessorEditor* editor = nullptr;
    PluginViewEditor* own = nullptr;              // held straight
    std::unique_ptr<uikf::Foreign> part;          // or JUCE's part
    kf::ui::View* shown = nullptr;                // whichever
    bool gone = false;
};

namespace
{
int minimum (juce::AudioProcessorEditor& e, bool width)
{
    if (auto* k = e.getConstrainer()) return kf::largest (1, width ? k->getMinimumWidth() : k->getMinimumHeight());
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
    held().hold (*editor, ownWindow() != nullptr);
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
    follow (c);
}

void PluginWindow::follow (juce::Component& c)
{
    placing = true;
    setSize (c.getWidth(), c.getHeight());
    placing = false;
}

} // namespace kal
