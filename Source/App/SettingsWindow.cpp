#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "SettingsWindow.h"

#include "DrawJuce.h"
#include "Theme.h"
#include "UiJuce.h"
#include "Window.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#else
 #include "WindowLinux.h"
#endif

#include <cstdlib>
#include <cstring>

namespace kal
{

#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#else
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

namespace
{
kf::ui::View* everyView (kf::ui::View& v, const std::function<void (kf::ui::View&)>& f)
{
    f (v);
    for (auto* k : v.children()) everyView (*k, f);
    return &v;
}
} // namespace

bool SettingsWindow::Shown::closes (const kf::ui::Key& k, bool escapeToo)
{
    return k == kf::ui::Key ('W', kf::ui::Modifiers (kf::ui::Modifiers::command)) || (escapeToo && k.code() == kf::ui::Key::escape);
}

// The theme's ground behind the view, which fills it.
struct SettingsWindow::Ground : public kf::ui::View
{
    explicit Ground (kf::ui::View& v) : content (v)
    {
        setOpaque (true);
        add (content);
    }
    ~Ground() override { remove (content); }
    void paint (kf::draw::Canvas& canvas) override { Pen g (canvas); g.fillAll (theme::ground); }
    void resized() override { content.setBounds ({ 0, 0, bounds().w, bounds().h }); }
    kf::ui::View& content;
};


namespace
{
// Kalibre's own (0197 layer 7).
struct ByKalibre : public SettingsWindow::Shown
{
    static OwnSystemWindow::Options options (const kf::String& title, int w, int h, int minW, int minH, SettingsWindow::Kind kind)
    {
        OwnSystemWindow::Options o;
        o.title = kf::String (title.toStdString());
        o.frame = { 100, 100, (float) w, (float) h };
        o.resizable = kind.resizable;
        o.closable = kind.closable;
        o.inFront = kind.inFront;
        o.smallest = { (float) minW, (float) minH };
       #if KF_MAC
        o.minimisable = false;   // as JUCE's DocumentWindow with only its close button
       #endif
        return o;
    }
    ByKalibre (const kf::String& title, kf::ui::View& root, int w, int h, int minW, int minH, SettingsWindow::Kind kind)
        : window (root, options (title, w, h, minW, minH, kind))
    {
        window.onClose = [this] { close(); };
        window.window().keysLeft = [this] (const kf::ui::Key& k)
        {
            if (! closable || ! Shown::closes (k, escapeCloses)) return false;
            close();
            return true;
        };
    }
    void setVisible (bool v) override { if (v) window.show (false); else window.hide(); }
    bool isVisible() const override { return window.isVisible(); }
    void toFront (bool takeKeys) override { window.show (takeKeys); }
    juce::Rectangle<int> screenBounds() const override
    {
        const auto f = window.frame();
        return juce::Rectangle<float> (f.x, f.y, f.w, f.h).toNearestInt();
    }
    void setScreenBounds (juce::Rectangle<int> r) override
    {
        window.setFrame ({ (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() });
    }
    kf::ui::Window* own() override { return &window.window(); }
    mutable OwnSystemWindow window;
};
} // namespace

SettingsWindow::OtherWindow& SettingsWindow::otherWindowForTests()
{
    static OtherWindow other;
    return other;
}

SettingsWindow::SettingsWindow (const kf::String& title, std::unique_ptr<kf::ui::View> content, int width, int height,
                                int minWidth, int minHeight, Kind kind)
    : name (title), view (std::move (content)), ground (std::make_unique<Ground> (*view)), madeAs (kind)
{
    ground->describe (kf::ui::Role::none, kf::String (title.toStdString()));
    if (auto& other = otherWindowForTests()) shown = other (title, *ground, width, height, minWidth, minHeight, kind);
    else shown = std::make_unique<ByKalibre> (title, *ground, width, height, minWidth, minHeight, kind);
    shown->closable = kind.closable;
}

void SettingsWindow::setClosedByEscape (bool c) { shown->escapeCloses = c; }
void SettingsWindow::setOnClose (std::function<void()> f) { shown->closeAsked = std::move (f); }
void SettingsWindow::setTopLeftPosition (juce::Point<int> p) { shown->setScreenBounds (shown->screenBounds().withPosition (p)); }

SettingsWindow::~SettingsWindow()
{
    shown.reset();
    ground.reset();
}

void SettingsWindow::setVisible (bool v) { shown->setVisible (v); }
bool SettingsWindow::isVisible() const { return shown->isVisible(); }
void SettingsWindow::toFront (bool takeKeys) { shown->toFront (takeKeys); }
int SettingsWindow::getWidth() const { return ground->getWidth(); }
int SettingsWindow::getHeight() const { return ground->getHeight(); }
juce::Rectangle<int> SettingsWindow::getScreenBounds() const { return shown->screenBounds(); }

void SettingsWindow::setSize (int width, int height)
{
    shown->setScreenBounds (shown->screenBounds().withSize (width, height));
}

void SettingsWindow::centreAroundComponent (juce::Component* c, int width, int height)
{
    // As JUCE's TopLevelWindow::centreAroundComponent: on the component (else the
    // window that's active), kept 12 points inside its screen; with neither, in
    // the middle of the main screen at that size, whatever its size (centreWithSize).
    if (c == nullptr) c = juce::TopLevelWindow::getActiveTopLevelWindow();
    if (c == nullptr || c->getBounds().isEmpty()) { centreWithSize (width, height); return; }
    centreAround (c->getScreenBounds(), width, height);
}

void SettingsWindow::centreWithSize (int width, int height)
{
    // As JUCE's Component::centreWithSize: the middle of the screen it's on, not kept to it.
    const auto& displays = juce::Desktop::getInstance().getDisplays();
    const auto* d = displays.getDisplayForPoint (shown->screenBounds().getCentre());
    if (d == nullptr) d = displays.getPrimaryDisplay();
    const auto screen = d != nullptr ? d->userArea : juce::Rectangle<int> (width, height);
    shown->setScreenBounds ({ screen.getCentreX() - width / 2, screen.getCentreY() - height / 2, width, height });
}

void SettingsWindow::centreAround (juce::Rectangle<int> around, int width, int height)
{
    auto r = juce::Rectangle<int> (around.getCentreX() - width / 2, around.getCentreY() - height / 2, width, height);
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForPoint (around.getCentre()))
        r = r.constrainedWithin (d->userArea.reduced (12, 12));
    shown->setScreenBounds (r);
}

void SettingsWindow::themeChanged()
{
    everyView (*ground, [] (kf::ui::View& v) { v.themeChanged(); });
    view->resized();   // laid out again at the new text size
    ground->repaint();
}

kf::draw::Image SettingsWindow::snapshot (float scale) const
{
    if (shown->own() == nullptr) return kfImageOf (shown->picture (scale));   // a test's other window
    // Drawn as the window draws itself, by the system's own canvas (0199 layer 7, piece 6, step 8).
    return kf::draw::Image::drawn (ground->getWidth(), ground->getHeight(), scale, [&] (kf::draw::Canvas& canvas) { paintTo (canvas); });
}

void SettingsWindow::paintTo (kf::draw::Canvas& canvas) const
{
    if (auto* own = shown->own()) own->paint (canvas, { 0, 0, (float) ground->getWidth(), (float) ground->getHeight() });
}

kf::ui::Window* SettingsWindow::ownWindow() const { return shown->own(); }

} // namespace kal
