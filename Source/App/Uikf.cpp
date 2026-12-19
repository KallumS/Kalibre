// Kalibre's own half of what the views ask of the system around them: menus,
// questions, file panels, controls tied to a device's settings (Uikf.h; JUCE's
// half is UiJuce.cpp). docs/framework/ui.md.

#include "System.h"
#include "Screens.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "Clock.h"
#include "Locks.h"
#include "Messages.h"
#include "Uikf.h"
#include "Theme.h"
#include "Window.h"
#include "SettingsWindow.h"
#include "DrawnMenu.h"
#include "OwnFilePanels.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "WindowLinux.h"
#endif

#include <cmath>
#include <cstdint>
#include <utility>

namespace kal::uikf
{
using kf::ui::Key;

Carriers& carriers() { static Carriers c; return c; }

Event::Event (const kf::ui::Mouse& m)
    : mouse (m), position (m.position.x, m.position.y), mouseDownPosition (m.downPosition.x, m.downPosition.y),
      x (kf::roundToInt (m.position.x)), y (kf::roundToInt (m.position.y)), mods (m.mods), pressure (m.pressure)
{
}

std::optional<kf::draw::IntRect> screenArea (const kf::ui::View& v)
{
    if (auto& juce = carriers().screenArea)
        if (auto r = juce (v)) return r;
    if (auto* w = kf::ui::Window::holding (v)) return w->screenAreaOf (v).toNearestInt();
    return std::nullopt;
}

// ---- Menus (layer 3) ----

namespace
{
bool switched (const char* name, const char* value) { return kf::system::environment (name).equalsIgnoreCase (value); }
} // namespace

// Kalibre's own always (0199 layer 7): the Mac's (0199 layer 2), drawn by Kalibre on
// Windows and Linux (layer 5); KALIBRE_JUCE_MENUS and KALIBRE_OWN_MENUS no longer change it.
bool ownMenus() { return true; }

bool drawnMenus()
{
   #if KF_MAC
    // The Mac keeps its own; Kalibre's drawn ones there only when asked (the tests).
    return switched ("KALIBRE_DRAWN_MENUS", "on") || switched ("KALIBRE_DRAWN_MENUS", "1");
   #else
    return true;
   #endif
}

OtherMenus& otherMenusForTests() { static OtherMenus other; return other; }

bool macMenusOn()
{
   #if KF_MAC
    return ! drawnMenus();
   #else
    return false;
   #endif
}

namespace
{
struct Held { std::shared_ptr<kf::ui::Menu> menu; Answer answer; };
bool& holding() { static bool h = false; return h; }
std::optional<Held>& held() { static std::optional<Held> h; return h; }

// The one held answered (its item's action first, as the Mac's own does), after the call.
void answerHeld (int id)
{
    if (! held()) return;
    auto h = std::move (*held());
    held().reset();
    const kf::ui::Menu::Item* chosen = nullptr;
    std::function<void (const kf::ui::Menu&)> find = [&] (const kf::ui::Menu& m)
    {
        for (auto& item : m.items())
        {
            if (chosen == nullptr && id != 0 && item.id == id) chosen = &item;
            if (item.sub != nullptr) find (*item.sub);
        }
    };
    find (*h.menu);
    if (chosen != nullptr && chosen->action) kf::messages::post ([menu = h.menu, action = chosen->action] { action(); });
    if (h.answer) kf::messages::post ([answer = h.answer, id = chosen != nullptr ? id : 0] { answer (id); });
}
} // namespace

void holdMenusForTests (bool h) { holding() = h; if (! h) answerHeld (0); }
const kf::ui::Menu* heldMenu() { return held() ? held()->menu.get() : nullptr; }
void chooseInHeldMenu (int id) { answerHeld (id); }

bool menuOpen()
{
    auto& other = otherMenusForTests();
    return held() || kf::ui::DrawnMenu::isOpen() || (other.open && other.open());
}

void dismissMenus()
{
    answerHeld (0);
    kf::ui::DrawnMenu::dismissAll();
    if (auto& other = otherMenusForTests(); other.dismiss) other.dismiss();
   #if KF_MAC
    dismissMacMenus();
   #endif
}

#if KF_MAC
// MenusMac.mm: the Mac's own menu, at a place on the screen (in points), or at the pointer.
void showMacMenu (const kf::ui::Menu&, std::optional<kf::draw::IntRect> screenArea, Answer);
void showMacList (const kf::ui::Menu&, kf::draw::IntRect box, const kf::ui::MenuShape&, Answer);
#endif

namespace
{
// A test's other menu (JUCE's), in place of Kalibre's own while it's set.
bool shownOther (const kf::ui::Menu& menu, const MenuPlace& place, Answer& answer)
{
    auto& other = otherMenusForTests();
    if (! other.show) return false;
    other.show (menu, place, std::move (answer));
    return true;
}

// None of Kalibre's could be shown (Linux with no screen): answered 0, as a menu let go of.
void notShown (Answer& answer)
{
    if (answer) kf::messages::post ([a = std::move (answer)] { a (0); });
}

// ---- Kalibre's drawn menu (0199 layer 5): Windows' and Linux's own ----

#if KF_MAC
using MenuSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using MenuSystemWindow = kf::ui::WindowsWindow;
#elif KF_HAS_OWN_WINDOW_LINUX
using MenuSystemWindow = kf::ui::LinuxWindow;
#endif

#if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
// Its window: a pop-up of Kalibre's own that never takes the keys (JUCE's menu
// window: temporary, ignoring key presses, a drop shadow).
struct DrawnMenuWindow : kf::ui::DrawnMenu::System::Holder
{
    static MenuSystemWindow::Options options (kf::draw::Rect r)
    {
        MenuSystemWindow::Options o;
        o.title = "Menu";
        o.frame = r;
        o.resizable = false;
        o.closable = false;
        o.popup = true;
        o.takesKeys = false;
        return o;
    }
    DrawnMenuWindow (kf::ui::View& v, kf::draw::Rect r) : system (v, options (r)) {}
    kf::ui::Window& window() override { return system.window(); }
    void setFrame (kf::draw::Rect r) override { system.setFrame (r); system.window().setSize (r.w, r.h); }
    void show() override { system.show (false); }
    void hide() override { system.hide(); }
    MenuSystemWindow system;
};
#endif

// What it asks of the system (where the pointer is, the buttons, the screen, whether
// Kalibre's in front), as JUCE's PopupMenu asked JUCE.
kf::ui::DrawnMenu::System drawnMenuSystem()
{
    kf::ui::DrawnMenu::System s;
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    s.makeWindow = [] (kf::ui::View& v, kf::draw::Rect r) -> std::unique_ptr<kf::ui::DrawnMenu::System::Holder>
    {
        auto w = std::make_unique<DrawnMenuWindow> (v, r);
       #if KF_HAS_OWN_WINDOW_LINUX && ! KF_MAC && ! KF_WINDOWS
        if (! w->system.isConnected()) return nullptr;
       #endif
        return w;
    };
   #endif
    s.pointer = [] { return kf::ui::pointerNow(); };
    // The buttons as the last event told them, or as the system says now (JUCE's two).
    s.buttonsDown = [] { return kf::ui::modifiersNow().isAnyButtonDown() || kf::ui::buttonsHeldNow(); };
    // The usable area less a notch's (JUCE's userBounds within its safe area), in whole points.
    s.screenArea = [] (kf::draw::Point at) -> kf::draw::Rect
    {
        const auto d = kf::ui::screenAt (at);
        if (! d) return kf::draw::Rect { 0, 0, 1920, 1080 };
        const auto& a = d->area;
        const kf::draw::Rect safe { a.x + (float) d->safe.left, a.y + (float) d->safe.top,
                                    a.w - (float) (d->safe.left + d->safe.right), a.h - (float) (d->safe.top + d->safe.bottom) };
        const auto& u = d->userArea;
        const float x = std::max (u.x, safe.x), y = std::max (u.y, safe.y);
        const float w = std::max (0.0f, std::min (u.x + u.w, safe.x + safe.w) - x), h = std::max (0.0f, std::min (u.y + u.h, safe.y + safe.h) - y);
        return kf::draw::Rect { x, y, w, h }.toNearestInt().toFloat();
    };
    s.inFront = [] { return kf::ui::inFront(); };
    s.now = [] { return kf::time::msCounter(); };
    // JUCE's windows (the tests'), told of the pointer while a menu is open (UiJuce.cpp).
    s.watchOthers = [] (bool on) { if (auto& w = carriers().watchPointer) w (on); };
    return s;
}

void readyDrawnMenus()
{
    static bool ready = false;
    if (ready) return;
    ready = true;
    kf::ui::DrawnMenu::setSystem (drawnMenuSystem());
}

kf::ui::DrawnMenu::Options drawnOptions (const MenuPlace& place)
{
    kf::ui::DrawnMenu::Options o;
    if (place.area) o.target = place.area->toFloat();
    else
    {
        const auto p = kf::ui::pointerNow().roundToInt();   // JUCE's Options(): an empty area at the pointer
        o.target = { (float) p.x, (float) p.y, 0.0f, 0.0f };
    }
    if (auto* shape = place.list)
    {
        o.visibleId = shape->chosen;
        o.selectedId = shape->chosen;
        o.minimumWidth = shape->minimumWidth;
        if (shape->oneColumn) o.maximumColumns = 1;
        if (shape->itemHeight > 0) o.itemHeight = shape->itemHeight;
    }
    o.targetGone = place.targetGone;
    o.overTarget = place.overTarget;
    o.targetKey = place.targetKey;
    return o;
}

bool shownDrawn (const kf::ui::Menu& menu, const MenuPlace& place, Answer& answer)
{
    if (! drawnMenus()) return false;
    if (holding())
    {
        answerHeld (0);   // one at a time, as JUCE's
        kf::ui::DrawnMenu::dismissAll();
        held() = Held { std::make_shared<kf::ui::Menu> (menu), std::move (answer) };
        return true;
    }
    readyDrawnMenus();
   #if KF_HAS_OWN_WINDOW_LINUX && ! KF_MAC && ! KF_WINDOWS
    // No X server of Kalibre's own to show it on: JUCE's.
    static const bool connects = []
    {
        kf::ui::View probe;
        DrawnMenuWindow w (probe, { 0, 0, 1, 1 });
        return w.system.isConnected();
    }();
    if (! connects) return false;
   #endif
    answerHeld (0);
    kf::ui::DrawnMenu::show (menu, drawnOptions (place), std::move (answer));
    return true;
}

bool shownOwn (const kf::ui::Menu& menu, std::optional<kf::draw::IntRect> screenArea, Answer& answer)
{
   #if KF_MAC
    if (macMenusOn())
    {
        if (holding())
        {
            answerHeld (0);   // one at a time, as JUCE's
            held() = Held { std::make_shared<kf::ui::Menu> (menu), std::move (answer) };
            return true;
        }
        (void) screenArea;
        showMacMenu (menu, screenArea, std::move (answer));
        return true;
    }
   #else
    (void) menu; (void) screenArea; (void) answer;
   #endif
    return false;
}

// A combo box's list: the Mac's own, beside the box (0199 layer 5), where its menus are.
bool shownOwnList (const kf::ui::Menu& menu, kf::draw::IntRect box, const kf::ui::MenuShape& shape, Answer& answer)
{
   #if KF_MAC
    if (macMenusOn())
    {
        if (holding())
        {
            answerHeld (0);
            held() = Held { std::make_shared<kf::ui::Menu> (menu), std::move (answer) };
            return true;
        }
        showMacList (menu, box, shape, std::move (answer));
        return true;
    }
   #else
    (void) menu; (void) box; (void) shape; (void) answer;
   #endif
    return false;
}
} // namespace

void showPlaced (const kf::ui::Menu& menu, const MenuPlace& place, Answer answer)
{
    if (shownOther (menu, place, answer) || shownDrawn (menu, place, answer)) return;
    if (! (place.list != nullptr && place.list->oneColumn && place.area ? shownOwnList (menu, *place.area, *place.list, answer)
                                                                         : shownOwn (menu, place.atPointer ? std::nullopt : place.area, answer)))
        notShown (answer);
}

void show (const kf::ui::Menu& menu, Answer answer)
{
    if (shownOther (menu, {}, answer) || shownDrawn (menu, {}, answer) || shownOwn (menu, std::nullopt, answer)) return;
    notShown (answer);
}

void show (const kf::ui::Menu& menu, const kf::ui::View* beside, Answer answer)
{
    // Carried by JUCE (the tests): beside its carrier, as JUCE's menus were.
    if (auto& juce = carriers().showBeside; juce && beside != nullptr && juce (menu, *beside, answer)) return;
    // Beside it on the screen; at the pointer if it isn't on the screen.
    if (beside != nullptr)
        if (const auto area = screenArea (*beside)) { showAt (menu, *area, std::move (answer)); return; }
    show (menu, std::move (answer));
}

void showAt (const kf::ui::Menu& menu, kf::draw::IntRect screenArea, Answer answer)
{
    if (shownOther (menu, { screenArea }, answer) || shownDrawn (menu, { screenArea }, answer)) return;
    if (! shownOwn (menu, screenArea, answer)) notShown (answer);
}

void showList (const kf::ui::Menu& menu, kf::draw::IntRect screenArea, const kf::ui::MenuShape& shape, Answer answer)
{
    MenuPlace place;
    place.area = screenArea;
    place.list = &shape;
    if (shownOther (menu, place, answer)) return;
    if (shownDrawn (menu, place, answer)) return;
    if (! shownOwnList (menu, screenArea, shape, answer)) notShown (answer);
}

// ---- Questions (layer 3) ----

namespace
{
kf::draw::IntRect questionScreen()
{
    if (auto d = kf::ui::mainScreen()) return d->usable();
    return { 0, 0, 1440, 900 };
}

#if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#else
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

// A question over Kalibre's own main window, in a window of Kalibre's own
// (0199 layer 5): no frame, a shadow, over the others (as JUCE's was), taking
// all the input till it's answered (Window::addModal); plug-ins step aside.
struct OwnQuestion
{
    static std::vector<OwnQuestion*>& open() { static std::vector<OwnQuestion*> all; return all; }

    static OwnSystemWindow::Options options (const kf::ui::QuestionView& v, const kf::String& title)
    {
        const auto b = v.bounds();
        const auto r = ui::ownQuestionPlace ((int) std::ceil (b.w), (int) std::ceil (b.h)).value_or (kf::draw::IntRect());
        OwnSystemWindow::Options o;
        o.title = title;
        o.frame = { (float) r.getX(), (float) r.getY(), b.w, b.h };
        o.resizable = false;
        o.closable = false;
        o.popup = true;   // borderless: nothing to minimise
        return o;
    }

    OwnQuestion (const kf::ui::Question& q, kf::draw::IntRect screen, Answered a)
        : view (q, (float) screen.w, (float) screen.h),
          window (view, options (view, q.title)),
          answer (std::move (a))
    {
        view.onAnswer = [this] (int r) { finish (r); };
        back = ui::pluginsAside();
        open().push_back (this);
        kf::ui::Window::addModal (window.window(), { [this] { window.show (true); }, false });
        window.show (true);
        // A field to type in is ready, its words chosen, so typing replaces them (0133).
        // Shown in its window is enough: on Linux the window is on screen only a
        // moment later, once the X server says so, and the keys mustn't wait for it.
        if (auto* t = view.firstTextBox(); t != nullptr && t->isVisible())
        {
            t->grabKeyboardFocus();
            t->selectAll();
        }
        else
        {
            view.setWantsKeyboardFocus (true);
            view.grabKeyboardFocus();
        }
    }

    void finish (int r)
    {
        if (finished) return;
        finished = true;
        kf::ui::Window::removeModal (window.window());
        window.hide();
        open().erase (std::remove (open().begin(), open().end(), this), open().end());
        if (back) back();
        // As JUCE's modal window's callback: after the call that answered it.
        kf::messages::post ([this, r, answered = view.answered()]
        {
            if (answer) answer (r, answered);
            delete this;
        });
    }

    kf::ui::QuestionView view;
    OwnSystemWindow window;
    Answered answer;
    std::function<void()> back;
    bool finished = false;
};

bool askedInOwn (const kf::ui::Question& q, Answered& answer)
{
    if (ui::hostView() == nullptr) return false;
    if (! ui::ownQuestionPlace (1, 1)) return false;   // none while a JUCE window hosts them (the tests)
    new OwnQuestion (q, questionScreen(), std::move (answer));   // it deletes itself once answered
    return true;
}
#else
bool askedInOwn (const kf::ui::Question&, Answered&) { return false; }
#endif
} // namespace

void ask (const kf::ui::Question& q, Answered answer)
{
    if (askedInOwn (q, answer)) return;
    // In a JUCE window (the tests' JUCE main window): JUCE's way (UiJuce.cpp).
    if (auto& juce = carriers().ask; juce && juce (q, answer)) return;
    // Nowhere to ask it (no window yet): answered as let go of, after the call.
    if (answer) kf::messages::post ([answer, q] { answer (0, q); });
}

kf::ui::QuestionView* askedOnScreen()
{
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    if (! OwnQuestion::open().empty()) return &OwnQuestion::open().back()->view;
   #endif
    if (auto& juce = carriers().asked) return juce();
    return nullptr;
}
} // namespace kal::uikf

namespace kal::uikf
{
FilePanels::FilePanels() = default;

// Gone, as JUCE's FileChooser went: a panel still open closed, unanswered.
FilePanels::~FilePanels()
{
    if (auto close = std::exchange (closeOwn, nullptr)) close();
}

int FilePanels::flagsFor (const kf::ui::FilePanel& p)
{
    using F = kf::ui::FileBrowser;
    switch (p.kind)
    {
        case kf::ui::FilePanel::Kind::save: return F::saveMode | F::warnAboutOverwriting;
        case kf::ui::FilePanel::Kind::folder: return F::openMode | F::canSelectDirectories | (p.several ? F::canSelectMultipleItems : 0);
        case kf::ui::FilePanel::Kind::open: break;
    }
    return F::openMode | F::canSelectFiles | (p.several ? F::canSelectMultipleItems : 0);
}

namespace
{
int& panelsOpen() { static int n = 0; return n; }
bool& holdingPanels() { static bool h = false; return h; }
struct HeldPanel { kf::ui::FilePanel panel; FilePanels::Answer answer; };
std::optional<HeldPanel>& heldPanel() { static std::optional<HeldPanel> h; return h; }

// Kalibre's drawn panel (JUCE's FileChooser::NonNative): the browser, with the
// files asked for (any, "*", when none are) when files can be chosen and any
// folder when folders can, in its box, filling a window of its own.
struct DrawnPanelView : public kf::ui::View
{
    DrawnPanelView (int flags, const kf::ui::FilePanel& p)
        : filter ((flags & kf::ui::FileBrowser::canSelectFiles) != 0 ? (p.patterns.trim().isEmpty() ? kf::String ("*") : p.patterns) : kf::String(),
                  (flags & kf::ui::FileBrowser::canSelectDirectories) != 0 ? kf::String ("*") : kf::String()),
          browser (flags, p.start, &filter),
          box (p.title, {}, browser, (flags & kf::ui::FileBrowser::warnAboutOverwriting) != 0)
    {
        add (box);
    }
    void resized() override { box.setBounds (localBounds()); }
    kf::ui::FileBrowser::Filter filter;
    kf::ui::FileBrowser browser;
    kf::ui::FileChooserBox box;
};
struct DrawnPanel
{
    std::unique_ptr<SettingsWindow> window;
    DrawnPanelView* view = nullptr;
    FilePanels::Answer answer;
};
std::unique_ptr<DrawnPanel>& drawnPanel() { static std::unique_ptr<DrawnPanel> d; return d; }

// Gone (answered or not): its window taken off the screen now, let go of a message later
// (it may be what's being clicked).
void closeDrawnPanel (bool tell, const kf::ui::FilePanel::Chosen& chosen)
{
    auto gone = std::move (drawnPanel());
    if (gone == nullptr) return;
    if (auto* w = gone->window->ownWindow()) kf::ui::Window::removeModal (*w);
    gone->window->setVisible (false);
    auto answer = std::move (gone->answer);
    std::shared_ptr<DrawnPanel> later (gone.release());
    kf::messages::post ([later] {});
    if (tell && answer) answer (chosen);
}
} // namespace

kf::ui::FileChooserBox* drawnFilePanel() { return drawnPanel() != nullptr ? &drawnPanel()->view->box : nullptr; }

std::function<void()> showDrawnFilePanel (const kf::ui::FilePanel& p, FilePanels::Answer answer)
{
    closeDrawnPanel (false, {});
    const int flags = FilePanels::flagsFor (p);
    auto view = std::make_unique<DrawnPanelView> (flags, p);
    auto* v = view.get();
    auto panel = std::make_unique<DrawnPanel>();
    panel->view = v;
    panel->answer = std::move (answer);
    // JUCE's: resizable from 300 by 300 to 1200 by 1000, 600 by 500 in the middle of the screen.
    panel->window = std::make_unique<SettingsWindow> (p.title, std::move (view), kf::ui::FileChooserBox::defaultWidth(),
                                                      kf::ui::FileChooserBox::defaultHeight(), 300, 300);
    auto* raw = panel.get();
    raw->window->setOnClose ([] { if (auto* box = drawnFilePanel()) box->cancelPressed(); });
    v->box.finished = [raw, v] (bool chosen)
    {
        if (drawnPanel().get() != raw) return;
        kf::ui::FilePanel::Chosen c;
        if (chosen)
            for (int i = 0; i < v->browser.getNumSelectedFiles(); ++i) c.files.push_back (v->browser.getSelectedFile (i));
        closeDrawnPanel (true, c);
    };
    v->box.ask = [] (const kf::ui::FileChooserBox::Asked& q, std::function<void (bool, const kf::String&)> told)
    {
        kf::ui::Question w (q.title, q.message);
        if (q.field.isNotEmpty()) w.addText ("field", {});
        w.addButton (q.okText.isEmpty() ? kf::String ("OK") : q.okText, 1, kf::ui::Question::Key::returnKey);
        if (q.okText.isNotEmpty()) w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        ask (w, [told = std::move (told), field = q.field.isNotEmpty()] (int r, const kf::ui::Question& asked)
        {
            if (told) told (r == 1, field ? asked.text ("field") : kf::String());
        });
    };
    drawnPanel() = std::move (panel);
    raw->window->centreWithSize (kf::ui::FileChooserBox::defaultWidth(), kf::ui::FileChooserBox::defaultHeight());
    raw->window->setVisible (true);
    raw->window->toFront (true);
    // It takes all the input while it's open, as JUCE's modal dialog box: a press in
    // another of Kalibre's windows brings it forward.
    if (auto* w = raw->window->ownWindow())
        kf::ui::Window::addModal (*w, { [] { if (drawnPanel() != nullptr) drawnPanel()->window->toFront (true); } });
    return [raw] { if (drawnPanel().get() == raw) closeDrawnPanel (false, {}); };
}

bool filePanelOpen() { return panelsOpen() > 0 || drawnPanel() != nullptr; }
bool systemFilePanelOpen() { return panelsOpen() > 0; }
void holdFilePanelsForTests (bool h) { holdingPanels() = h; }
const kf::ui::FilePanel* heldFilePanel() { return heldPanel() ? &heldPanel()->panel : nullptr; }

void answerHeldFilePanel (const kf::ui::FilePanel::Chosen& chosen)
{
    if (! heldPanel()) return;
    auto h = std::move (*heldPanel());
    heldPanel().reset();
    --panelsOpen();
    if (h.answer) h.answer (chosen);
}

#if ! KF_MAC
namespace
{
// The window an own panel is over: Kalibre's main window.
void* panelOwner()
{
    if (auto* v = ui::hostView())
        if (auto* w = kf::ui::Window::holding (*v))
            if (auto* s = w->getSystem()) return s->nativeParent();
    return nullptr;
}
} // namespace
#endif

void FilePanels::open (const kf::ui::FilePanel& p, Answer answer)
{
    // One at a time, as JUCE's: the one open before closed, unanswered.
    if (auto close = std::exchange (closeOwn, nullptr)) close();
    if (holdingPanels())
    {
        ++panelsOpen();
        if (heldPanel()) answerHeldFilePanel ({});   // one at a time: the one before, cancelled
        heldPanel() = HeldPanel { p, std::move (answer) };
        return;
    }
   #if KF_LINUX
    // Neither kdialog nor zenity: Kalibre's drawn one, as JUCE drew its own then.
    if (! linuxPanelProgramThere())
    {
        closeOwn = showDrawnFilePanel (p, std::move (answer));
        return;
    }
   #endif
    ++panelsOpen();
   #if KF_MAC
    showMacPanel (p, [answer = std::move (answer)] (const kf::ui::FilePanel::Chosen& c)
    {
        --panelsOpen();
        if (answer) answer (c);
    });
   #else
    // Windows' or Linux's own (OwnFilePanelsWin.cpp, OwnFilePanelsLinux.cpp): answered
    // once, whether chosen, cancelled or closed with this.
    auto open = std::make_shared<bool> (true);
    auto done = [open, answer = std::move (answer)] (const kf::ui::FilePanel::Chosen& c)
    {
        if (! std::exchange (*open, false)) return;
        --panelsOpen();
        if (answer) answer (c);
    };
    #if KF_WINDOWS
    auto close = showWinPanel (p, panelOwner(), done);
    #else
    auto close = showLinuxPanel (p, (std::uint64_t) (uintptr_t) panelOwner(), done);
    #endif
    closeOwn = [open, close]
    {
        close();
        if (std::exchange (*open, false)) --panelsOpen();
    };
   #endif
}
} // namespace kal::uikf

// ---- Controls (layer 4) ----
namespace kal::uikf
{
ButtonAttachment::ButtonAttachment (kf::audio::RangedParameter& param, kf::ui::Button& b)
    : button (b),
      attachment (param, [this] (float f)
      {
          const kf::ScopedValueSetter<bool> svs (ignoring, true);
          button.setToggleState (f >= 0.5f, true);
      })
{
    sendInitialUpdate();
    button.clickHeard = [this]
    {
        if (! ignoring) attachment.setValueAsCompleteGesture (button.getToggleState() ? 1.0f : 0.0f);
    };
}

ButtonAttachment::~ButtonAttachment() { button.clickHeard = nullptr; }

void ButtonAttachment::sendInitialUpdate() { attachment.sendInitialUpdate(); }

SliderAttachment::SliderAttachment (kf::audio::RangedParameter& param, kf::ui::Slider& s)
    : slider (s),
      attachment (param, [this] (float f)
      {
          const kf::ScopedValueSetter<bool> svs (ignoring, true);
          slider.setValue (f, kf::ui::Slider::Notify::sync);
      })
{
    slider.valueFromTextFunction = [&param] (const kf::String& t) { return (double) param.convertFrom0to1 (param.getValueForText (t)); };
    slider.textFromValueFunction = [&param] (double v) { return param.getText (param.convertTo0to1 ((float) v), 0); };
    slider.setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
    // The setting's own mapping, at float: the parameter's own range, as JUCE's
    // stand-in for it gave (its mapping functions the range's, whatever ends asked).
    const auto& range = param.getNormalisableRange();
    kf::ui::ValueRange r;
    r.start = range.start;
    r.end = range.end;
    r.interval = range.interval;
    r.skew = range.skew;
    r.symmetricSkew = range.symmetricSkew;
    r.from0to1 = [&range] (double, double, double v) { return (double) range.convertFrom0to1 ((float) v); };
    r.to0to1 = [&range] (double, double, double v) { return (double) range.convertTo0to1 ((float) v); };
    r.snap = [&range] (double, double, double v) { return (double) range.snapToLegalValue ((float) v); };
    slider.setNormalisableRange (std::move (r));
    sendInitialUpdate();
    slider.valueHeard = [this] { if (! ignoring) attachment.setValueAsPartOfGesture ((float) slider.getValue()); };
    slider.dragStartHeard = [this] { attachment.beginGesture(); };
    slider.dragEndHeard = [this] { attachment.endGesture(); };
}

SliderAttachment::~SliderAttachment()
{
    slider.valueHeard = nullptr;
    slider.dragStartHeard = nullptr;
    slider.dragEndHeard = nullptr;
}

void SliderAttachment::sendInitialUpdate() { attachment.sendInitialUpdate(); }
void setUpSystem()
{
    static bool done = false;
    if (std::exchange (done, true)) return;
    kf::ui::setClipboard (&kf::ui::systemClipboard());
    // While a system's panel or JUCE's modal part is open, a window of Kalibre's
    // own gives it the press and the keys, as JUCE's own windows did (0197 layer 7):
    // the question's keys stay the question's.
    kf::ui::Window::setGate ({
        [] { auto& held = carriers().modalHeld; return systemFilePanelOpen() || (held && held()); },
        []
        {
           #if KF_MAC
            if (systemFilePanelOpen()) { frontMacPanel(); return; }   // the Mac's own Open or Save panel (0199 layer 5)
           #elif KF_WINDOWS
            if (systemFilePanelOpen()) { frontWinPanel(); return; }   // Windows' own (0199 layer 5)
           #endif
            if (auto& tell = carriers().modalAttempted) tell();
        },
        [] (const kf::ui::Key& k)
        {
            if (! systemFilePanelOpen())
                if (auto& to = carriers().modalKey) to (k);
            return true;   // used either way: the windows it's held back from don't get it
        } });
    // A window of Kalibre's own shows its menus as Kalibre's other menus are shown (0197 layer 6).
    auto menus = [] (const kf::ui::Menu& menu, kf::draw::Rect area, const kf::ui::MenuShape& shape, std::function<void (int)> answer)
    {
        const auto at = area.getSmallestIntegerContainer();
        if (shape.oneColumn) showList (menu, at, shape, std::move (answer));   // a combo box's list
        else showAt (menu, at, std::move (answer));
    };
   #if KF_MAC
    kf::ui::MacWindow::setMenuShower (menus);
   #elif KF_WINDOWS
    kf::ui::WindowsWindow::setMenuShower (menus);
   #elif KF_HAS_OWN_WINDOW_LINUX
    kf::ui::LinuxWindow::setMenuShower (menus);
   #else
    (void) menus;
   #endif
}
} // namespace kal::uikf

