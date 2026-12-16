#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "MainWindow.h"

#include "OwnTypes.h"
#include "SettingsWindow.h"
#include "UiJuce.h"
#include "Window.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "WindowLinux.h"
#endif

namespace kal
{
using namespace juce;

#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#elif KF_HAS_OWN_WINDOW_LINUX
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

struct MainWindow::Shown
{
    virtual ~Shown() = default;
    virtual MainView& view() = 0;
    virtual void setVisible (bool) = 0;
    virtual bool isVisible() const = 0;
    virtual void setTitle (const kf::String&) = 0;
    virtual kf::String title() const = 0;
    virtual bool key (const kf::ui::Key&) = 0;
    virtual kf::ui::Window* own() { return nullptr; }
    virtual Component* juce() { return nullptr; }
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

namespace
{
// As JUCE's centreWithSize did: 1440 by 900, less on a smaller screen, in the middle of the main one.
kf::draw::IntRect firstPlace()
{
    kf::draw::IntRect screen (0, 0, 1480, 940);
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay()) screen = uikf::toKfInt (d->userArea);   // JUCE's screen
    const int w = kf::smallest (1440, screen.getWidth() - 40), h = kf::smallest (900, screen.getHeight() - 40);
    return kf::draw::IntRect (w, h).withCentre (screen.getCentre());
}

// The close button: Kalibre quits, asking to save first (Main.cpp).
void quit() { if (auto* app = JUCEApplication::getInstance()) app->systemRequestedQuit(); }

// JUCE's DocumentWindow (KALIBRE_JUCE_WINDOWS=on): as before layer 7.
struct JuceMain : public DocumentWindow
{
    explicit JuceMain (Controller& c) : DocumentWindow ("Kalibre", juceColour (theme::ground), DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        content = new MainComponent (c);
        setContentOwned (content, true);
        setResizable (true, true);
        // The smallest the window goes: the transport and a track still fit.
        setResizeLimits (900, 560, 10000, 10000);
        const auto r = firstPlace();
        centreWithSize (r.getWidth(), r.getHeight());
    }
    void closeButtonPressed() override { quit(); }
    // Keys that reach the window with nothing in it focused (after a dialog closes) go to
    // Kalibre's own: its shortcuts work without a click first (found in the UAT: ⇧⌘E did nothing).
    bool keyPressed (const KeyPress& k) override { return content != nullptr && content->keyPressed (k); }
    MainComponent* content = nullptr;
};

struct ByJuce : public MainWindow::Shown
{
    explicit ByJuce (Controller& c) : window (c) {}
    MainView& view() override { return window.content->get(); }
    void setVisible (bool v) override { window.setVisible (v); }
    bool isVisible() const override { return window.isVisible(); }
    void setTitle (const kf::String& t) override { window.setName (toJuce (t)); }
    kf::String title() const override { return kal::own (window.getName()); }
    bool key (const kf::ui::Key& k) override { return window.keyPressed (uikf::toJuce (k)); }
    Component* juce() override { return &window; }
    mutable JuceMain window;
};

#if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
// Kalibre's own (0197 layer 7): the view straight in the system's window.
struct ByKalibre : public MainWindow::Shown
{
    static OwnSystemWindow::Options options()
    {
        OwnSystemWindow::Options o;
        o.title = "Kalibre";
        const auto r = firstPlace();
        o.frame = { (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() };
        o.resizable = true;
        o.closable = true;
        o.smallest = { 900, 560 };
        return o;
    }
    explicit ByKalibre (Controller& c) : main (c), window (main, options())
    {
        window.onClose = [] { quit(); };
        // A key nothing focused used went up to the view already; with nothing
        // focused at all, it's Kalibre's own still (the UAT's ⇧⌘E).
        window.window().keysLeft = [this] (const kf::ui::Key& k) { return window.window().focused() == nullptr && main.keyPressed (k); };
        // Questions are asked over it, under its top bar (ui::present).
        ui::setHostView (&main, &main.topBar());
    }
    ~ByKalibre() override
    {
        if (ui::hostView() == &main) ui::setHostView (nullptr, nullptr);
    }
    MainView& view() override { return main; }
    void setVisible (bool v) override { if (v) window.show (true); else window.hide(); }
    bool isVisible() const override { return window.isVisible(); }
    void setTitle (const kf::String& t) override { name = t; window.setTitle (t); }
    kf::String title() const override { return name; }
    bool key (const kf::ui::Key& k) override { return window.window().key (k); }
    kf::ui::Window* own() override { return &window.window(); }
    MainView main;
    mutable OwnSystemWindow window;
    kf::String name { "Kalibre" };
};
#endif
} // namespace

MainWindow::MainWindow (Controller& c, bool askFirstRun)
{
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    if (! SettingsWindow::juceWindows())
    {
        auto byKalibre = std::make_unique<ByKalibre> (c);
       #if KF_HAS_OWN_WINDOW_LINUX && ! KF_MAC && ! KF_WINDOWS
        if (byKalibre->window.isConnected())
       #endif
            shown = std::move (byKalibre);
    }
   #endif
    if (shown == nullptr) shown = std::make_unique<ByJuce> (c);
    // The song's name, and Edited, in its title bar.
    view().onTitle = [s = shown.get()] (const kf::String& t) { s->setTitle (t); };
    useMenuBar();
    setVisible (true);
    if (askFirstRun)
        MessageManager::callAsync ([this, alive = std::weak_ptr<bool> (shown->alive)] { if (! alive.expired()) view().firstRun(); });
}

MainWindow::~MainWindow()
{
   #if KF_MAC
    if (uikf::ownMenus()) uikf::setMacMenuBar (nullptr);
    else MenuBarModel::setMacMainMenu (nullptr);
   #endif
    if (shown != nullptr) view().onTitle = nullptr;
    shown.reset();
}

MainView& MainWindow::view() { return shown->view(); }

void MainWindow::useMenuBar()
{
   #if KF_MAC
    if (uikf::ownMenus())
    {
        uikf::MacMenuBar bar;
        bar.names = [c = &view()]
        {
            std::vector<kf::String> names;
            for (auto& n : c->getMenuBarNames()) names.push_back (own (n));
            return names;
        };
        bar.menu = [c = &view()] (int index) { return c->menuFor (index); };
        bar.app = view().appMenu();
        uikf::setMacMenuBar (&bar);
        return;
    }
    extraAppMenu = uikf::toJuce (view().appMenu());
    MenuBarModel::setMacMainMenu (&view(), &extraAppMenu);
   #endif
}

void MainWindow::setVisible (bool v) { shown->setVisible (v); }
bool MainWindow::isVisible() const { return shown->isVisible(); }
kf::String MainWindow::getName() const { return shown->title(); }
bool MainWindow::keyPressed (const kf::ui::Key& k) { return shown->key (k); }
kf::ui::Window* MainWindow::ownWindow() const { return shown->own(); }
Component* MainWindow::juceWindow() const { return shown->juce(); }

} // namespace kal
