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
#elif KF_HAS_OWN_WINDOW_LINUX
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
#elif KF_HAS_OWN_WINDOW_LINUX
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

namespace
{
// Command-W (Ctrl+W elsewhere) or Esc: the window's closed, as it was in JUCE's
// (Esc only when it isn't left to the content).
bool closes (const kf::ui::Key& k, bool escapeToo)
{
    return k == kf::ui::Key ('W', kf::ui::Modifiers (kf::ui::Modifiers::command)) || (escapeToo && k.code() == kf::ui::Key::escape);
}

kf::ui::View* everyView (kf::ui::View& v, const std::function<void (kf::ui::View&)>& f)
{
    f (v);
    for (auto* k : v.children()) everyView (*k, f);
    return &v;
}
} // namespace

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

struct SettingsWindow::Shown
{
    virtual ~Shown() = default;
    virtual void setVisible (bool) = 0;
    virtual bool isVisible() const = 0;
    virtual void toFront (bool takeKeys) = 0;
    virtual juce::Rectangle<int> screenBounds() const = 0;
    virtual void setScreenBounds (juce::Rectangle<int>) = 0;
    virtual kf::ui::Window* own() { return nullptr; }
    virtual juce::Component* juce() { return nullptr; }
    bool escapeCloses = true;
    bool closable = true;   // none: no close button, and Command-W and Esc don't close it
    std::function<void()> closeAsked;   // none: hidden
    void close() { if (closeAsked) closeAsked(); else setVisible (false); }
};

namespace
{
// JUCE's DocumentWindow (KALIBRE_JUCE_WINDOWS=on): as before layer 7.
struct JuceShown : public juce::DocumentWindow
{
    JuceShown (const kf::String& title, kf::ui::View& root, int w, int h, int minW, int minH, SettingsWindow::Kind kind)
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
        if ((owner == nullptr || owner->closable) && closes (uikf::toKf (k), owner == nullptr || owner->escapeCloses)) { closeButtonPressed(); return true; }
        return DocumentWindow::keyPressed (k);
    }
    uikf::JuceView carrier;
    SettingsWindow::Shown* owner = nullptr;
};
} // namespace

namespace
{
struct ByJuce : public SettingsWindow::Shown
{
    ByJuce (const kf::String& title, kf::ui::View& root, int w, int h, int minW, int minH, SettingsWindow::Kind kind)
        : window (title, root, w, h, minW, minH, kind)
    {
        window.owner = this;
    }
    ~ByJuce() override { window.clearContentComponent(); }
    void setVisible (bool v) override { window.setVisible (v); }
    bool isVisible() const override { return window.isVisible(); }
    void toFront (bool takeKeys) override { window.toFront (takeKeys); }
    juce::Rectangle<int> screenBounds() const override
    {
        if (auto* c = window.getContentComponent()) return c->getScreenBounds();
        return window.getScreenBounds();
    }
    void setScreenBounds (juce::Rectangle<int> r) override
    {
        // The window's frame around content this big, here.
        const auto border = window.getContentComponentBorder();
        const auto frame = window.getPeer() != nullptr ? window.getPeer()->getFrameSize() : juce::BorderSize<int>();
        window.setBounds (r.getX() - border.getLeft(), r.getY() - border.getTop(),
                          r.getWidth() + border.getLeftAndRight(), r.getHeight() + border.getTopAndBottom());
        (void) frame;
    }
    juce::Component* juce() override { return &window; }
    mutable JuceShown window;
};

#if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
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
            if (! closable || ! closes (k, escapeCloses)) return false;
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
#endif
} // namespace

bool SettingsWindow::juceWindows()
{
    const char* v = std::getenv ("KALIBRE_JUCE_WINDOWS");
    if (v != nullptr && std::strcmp (v, "on") == 0) return true;
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    return false;
   #else
    return true;   // a system with no window of Kalibre's own yet
   #endif
}

SettingsWindow::SettingsWindow (const kf::String& title, std::unique_ptr<kf::ui::View> content, int width, int height,
                                int minWidth, int minHeight, Kind kind)
    : name (title), view (std::move (content)), ground (std::make_unique<Ground> (*view)), madeAs (kind)
{
    ground->describe (kf::ui::Role::none, kf::String (title.toStdString()));
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    if (! juceWindows())
    {
        auto own = std::make_unique<ByKalibre> (title, *ground, width, height, minWidth, minHeight, kind);
       #if KF_HAS_OWN_WINDOW_LINUX && ! KF_MAC && ! KF_WINDOWS
        if (own->window.isConnected())
       #endif
            shown = std::move (own);
    }
   #endif
    if (shown == nullptr)
        shown = std::make_unique<ByJuce> (title, *ground, width, height, minWidth, minHeight, kind);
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

juce::Image SettingsWindow::snapshot (float scale) const
{
    if (auto* w = dynamic_cast<juce::DocumentWindow*> (shown->juce()))
        if (auto* c = w->getContentComponent())
            return c->createComponentSnapshot (c->getLocalBounds(), true, scale);
    const int w = ground->getWidth(), h = ground->getHeight();
    juce::Image image (juce::Image::ARGB, kf::largest (1, kf::roundToInt ((float) w * scale)), kf::largest (1, kf::roundToInt ((float) h * scale)), true);
    juce::Graphics g (image);
    g.addTransform (juce::AffineTransform::scale (scale));
    JuceCanvas canvas (g);
    if (auto* own = shown->own()) own->paint (canvas, { 0, 0, (float) w, (float) h });
    return image;
}

kf::ui::Window* SettingsWindow::ownWindow() const { return shown->own(); }
juce::Component* SettingsWindow::juceWindow() const { return shown->juce(); }

} // namespace kal
