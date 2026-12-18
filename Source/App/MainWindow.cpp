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
#else
 #include "WindowLinux.h"
#endif

namespace kal
{
using namespace juce;

#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#else
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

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

} // namespace

// Kalibre's own (0197 layer 7): the view straight in the system's window.
struct MainWindow::Shown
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
    explicit Shown (Controller& c) : main (c), window (main, options())
    {
        window.onClose = [] { quit(); };
        // A key nothing focused used went up to the view already; with nothing
        // focused at all, it's Kalibre's own still (the UAT's ⇧⌘E).
        window.window().keysLeft = [this] (const kf::ui::Key& k) { return window.window().focused() == nullptr && main.keyPressed (k); };
        // Questions are asked over it, under its top bar (ui::present).
        ui::setHostView (&main, &main.topBar());
    }
    ~Shown()
    {
        if (ui::hostView() == &main) ui::setHostView (nullptr, nullptr);
    }
    MainView& view() { return main; }
    void setVisible (bool v) { if (v) window.show (true); else window.hide(); }
    bool isVisible() const { return window.isVisible(); }
    void setTitle (const kf::String& t) { name = t; window.setTitle (t); }
    kf::String title() const { return name; }
    bool key (const kf::ui::Key& k) { return window.window().key (k); }
    kf::ui::Window* own() { return &window.window(); }
    MainView main;
    mutable OwnSystemWindow window;
    kf::String name { "Kalibre" };
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

MainWindow::MainWindow (Controller& c, bool askFirstRun)
{
    shown = std::make_unique<Shown> (c);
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

} // namespace kal
