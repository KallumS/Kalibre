// Kalibre's own half of what the views ask of the system around them (0197,
// 0199 layer 7, piece 6, step 11): a mouse event with JUCE's names, a view's
// place in whole numbers, menus, questions, file panels, a device's settings
// tied to controls. No JUCE: what JUCE still carries (the tests' JUCE windows,
// until piece 8) is UiJuce.h's, which tells this half through `carriers()`.
// docs/framework/ui.md.

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "Maths.h"
#include "Image.h"
#include "QuestionView.h"
#include "FilePanel.h"
#include "FileBrowser.h"
#include "OwnFilePanels.h"
#include "Menu.h"
#include "Question.h"
#include "Ui.h"

#include "Controls.h"
#include "ParameterAttachment.h"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace kal::uikf
{

// A view's children, added and taken away (what held its JUCE parts, layer 4, when they
// were JUCE's): `Children jucePart { *this }; jucePart.add (button);`, or
// jucePart.add (list, false) for one not shown yet. Declared after what it holds (it goes first).
class Children
{
public:
    explicit Children (kf::ui::View& owner) : owner (owner) {}
    void add (kf::ui::View& v, bool visible = true)
    {
        v.setVisible (visible);
        owner.add (v);
    }
    void remove (kf::ui::View& v) { owner.remove (v); }

private:
    kf::ui::View& owner;
};

// JUCE's MouseEvent's names over Kalibre's Mouse, so a view's mouse code (the
// piano roll's rules are the musician's, 0009) moves across unchanged:
// `void mouseDown (const kf::ui::Mouse& m) override { const uikf::Event e (m); ... }`.
// Whole-pixel x and y as JUCE rounds them.
struct Event
{
    explicit Event (const kf::ui::Mouse&);
    const kf::ui::Mouse& mouse;
    kf::draw::Point position, mouseDownPosition;
    int x = 0, y = 0;
    kf::ui::Modifiers mods;
    float pressure = 0;
    kf::draw::IntPoint getPosition() const { return { x, y }; }
    kf::draw::IntPoint getMouseDownPosition() const { return mouseDownPosition.roundToInt(); }
    int getMouseDownX() const { return getMouseDownPosition().x; }
    int getMouseDownY() const { return getMouseDownPosition().y; }
    kf::draw::IntPoint getOffsetFromDragStart() const { return getPosition() - getMouseDownPosition(); }
    int getDistanceFromDragStart() const { return kf::roundToInt (position.getDistanceFrom (mouseDownPosition)); }
    int getDistanceFromDragStartX() const { return getOffsetFromDragStart().x; }
    int getDistanceFromDragStartY() const { return getOffsetFromDragStart().y; }
    kf::draw::IntPoint getScreenPosition() const { return mouse.screenPosition.roundToInt(); }
    int getNumberOfClicks() const { return mouse.clicks; }
    bool mouseWasDraggedSinceMouseDown() const { return mouse.movedSinceDown; }
};

// Where a view is in whole numbers (its own place, from 0, 0), for a view's
// layout code: Kalibre's own rectangle, with JUCE's Rectangle's calls (0199, layer 5).
inline kf::draw::IntRect area (const kf::ui::View& v) { return { 0, 0, v.getWidth(), v.getHeight() }; }
// Its place in its parent, the same way; and set from one (or from JUCE's, where a JUCE part says where).
inline kf::draw::IntRect boundsOf (const kf::ui::View& v) { return v.bounds().getSmallestIntegerContainer(); }
inline void place (kf::ui::View& v, kf::draw::IntRect r) { v.setBounds (r.toFloat()); }

// Menus (layer 3): a kf::ui::Menu shown, on the Mac as its own menu (NSMenu),
// elsewhere drawn by Kalibre (kf::ui::DrawnMenu, 0199 layer 5); JUCE's way back
// (KALIBRE_JUCE_MENUS=on) went in 0199's layer 7, piece 6. `answer` is told the
// chosen item's id, 0 for none, after its action; either may be left out.
using Answer = std::function<void (int)>;
void show (const kf::ui::Menu&, Answer = {});                                // at the pointer
void show (const kf::ui::Menu&, const kf::ui::View* beside, Answer = {});    // beside a view on screen
void showAt (const kf::ui::Menu&, kf::draw::IntRect screenArea, Answer = {});
// A list's menu (a combo box's), at its place on the screen: as wide as it, the
// chosen one shown (on the Mac as its own pop-up button's).
void showList (const kf::ui::Menu&, kf::draw::IntRect screenArea, const kf::ui::MenuShape&, Answer = {});
// Kalibre's own menus, always (0199 layer 7): on the Mac its own, on Windows and Linux drawn
// by Kalibre (kf::ui::DrawnMenu, 0199 layer 5), and on the Mac drawn too with
// KALIBRE_DRAWN_MENUS=on (the tests).
bool ownMenus();
bool drawnMenus();
// Where a menu was asked for, as JUCE's PopupMenu::Options said it.
struct MenuPlace
{
    std::optional<kf::draw::IntRect> area;      // on the screen; none: at the pointer
    void* attached = nullptr;                    // what it's for: a JUCE Component (JUCE's target component, the tests' JUCE half)
    const kf::ui::MenuShape* list = nullptr;     // a list's (a combo box's)
    bool atPointer = false;                      // at the pointer, over `attached`
    // What it's for, as the drawn menu asks (the JUCE half's, for a JUCE Component): gone,
    // a point on the screen over it, a key it takes.
    std::function<bool()> targetGone;
    std::function<bool (kf::draw::Point)> overTarget;
    std::function<bool (const kf::ui::Key&)> targetKey;
};
// Shown where it was asked for: the test's other menu if one's set, else Kalibre's
// drawn one, else the Mac's own; answered 0 if none can be (UiJuce's JUCE half
// shows beside a JUCE Component this way).
void showPlaced (const kf::ui::Menu&, const MenuPlace&, Answer);
// The test program's other menus (JUCE's PopupMenu, to compare with until 0199's
// piece 8, Tests/App/JuceMenus.h): shown in place of Kalibre's own while `show` is
// set; never set in Kalibre.
struct OtherMenus
{
    std::function<void (const kf::ui::Menu&, const MenuPlace&, Answer)> show;
    std::function<bool()> open;      // one of them open now
    std::function<void()> dismiss;   // every one open let go of
};
OtherMenus& otherMenusForTests();
// The test program: the Mac's own menus held open, not put on the screen (an NSMenu
// holds the program until a person answers it). The one held is answered 0 when
// another opens or it's let go of, as JUCE's open menu is.
void holdMenusForTests (bool);
const kf::ui::Menu* heldMenu();     // the one held open now, if one is
void chooseInHeldMenu (int id);     // its item chosen: the action, then the answer
bool menuOpen();                    // Kalibre's drawn one, one of Kalibre's own held, or a test's other one
void dismissMenus();                // every menu open let go of, answering 0

// Questions (0197, layer 3): Kalibre's own, asked inside the main window
// (ui::present), in a window of Kalibre's own since layer 6 (kf::ui::QuestionView,
// laid out as JUCE's AlertWindow was). The answer is the button's number and the
// question as it was left: what was typed, chosen and ticked.
using Answered = std::function<void (int, const kf::ui::Question&)>;
void ask (const kf::ui::Question&, Answered = {});
// The question asked now over a window of Kalibre's own (a small window of its own, layer 7), or none.
kf::ui::QuestionView* askedOnScreen();

// File panels (layer 3): the system's own Open and Save panels, asked for
// Kalibre's FilePanel. Kept by what asks (a member, as JUCE's FileChooser
// was): when it goes, so does a panel still open, unanswered.
class FilePanels
{
public:
    using Answer = std::function<void (const kf::ui::FilePanel::Chosen&)>;
    FilePanels();
    ~FilePanels();
    void open (const kf::ui::FilePanel&, Answer);
    // JUCE's FileChooser's flags for a panel (kf::ui::FileBrowser's, the same numbers),
    // which the system's own panels are set from as JUCE set them.
    static int flagsFor (const kf::ui::FilePanel&);
private:
    std::function<void()> closeOwn;   // the one open, while one is: closes it unanswered
};
// The system's own panels, made by Kalibre (0199 layer 5: OwnFilePanelsMac.mm,
// OwnFilePanelsWin.cpp, OwnFilePanelsLinux.cpp); on Linux with neither kdialog
// nor zenity, Kalibre's drawn one (kf::ui::FileBrowser, as JUCE drew its own
// then). Never JUCE's FileChooser (KALIBRE_JUCE_FILE_PANELS gone, layer 7).
// Kalibre's drawn panel, shown in a window of its own taking all the input until
// it's answered (any system: Linux uses it, the tests show it everywhere); what
// closes it unanswered. The one open now, if one is.
std::function<void()> showDrawnFilePanel (const kf::ui::FilePanel&, FilePanels::Answer);
kf::ui::FileChooserBox* drawnFilePanel();
// While one is open Kalibre's own windows wait, as with JUCE's (its modal
// component): a press there brings the panel forward. systemFilePanelOpen: one
// of the system's (or held in the tests), not Kalibre's drawn one, which holds
// the windows back itself (kf::ui::Window::addModal).
bool filePanelOpen();
bool systemFilePanelOpen();
// The test program: the Mac's own panels held open, not put on the screen.
void holdFilePanelsForTests (bool);
const kf::ui::FilePanel* heldFilePanel();
void answerHeldFilePanel (const kf::ui::FilePanel::Chosen&);
#if KF_MAC
std::vector<kf::String> describeMacPanel (const kf::ui::FilePanel&);   // how the panel's set, a line each (tests)
bool macPanelEnables (const kf::ui::FilePanel&, const kf::File&);        // whether it lets this be chosen (tests)
void showMacPanel (const kf::ui::FilePanel&, std::function<void (const kf::ui::FilePanel::Chosen&)>);
void frontMacPanel();
#endif
#if KF_MAC
std::vector<kf::String> describeMacMenu (const kf::ui::Menu&);   // the NSMenu made for it, as Menu::describe writes it (tests)
void showMacMenu (const kf::ui::Menu&, std::optional<kf::draw::IntRect> screenArea, Answer);
// A combo box's list, as the Mac's pop-up button's (0199 layer 5): `box` on the screen, in points.
void showMacList (const kf::ui::Menu&, kf::draw::IntRect box, const kf::ui::MenuShape&, Answer);
kf::draw::Rect openMacMenuFrame();   // tests: the open menu's place on the screen, in JUCE's points
int openMacMenuHighlighted();        // tests: the item under the keys, or -1
// Tests: as soon as a Mac menu is open, `pick` says which item's id to choose (0: none), and it's let go;
// if the menus are dismissed first, `pick` is dropped, not kept for the next one.
void answerMacMenuWhenOpen (std::function<int()> pick);
void dismissMacMenus();   // the open one let go, and a list asked for (and a test's answer waiting) not opened
bool macMenusOn();        // the Mac's own menus are Kalibre's (always, but with KALIBRE_DRAWN_MENUS=on)
// Tests: after ms, chooses the open Mac menu's item at index (-1 lets go of it).
void chooseInMacMenu (int index, int ms);
// Tests and KalibreBench: as soon as a Mac menu is open on screen, `opened` is
// called and the menu let go of (a Mac menu waits for a click; with none, for ever).
void closeMacMenuWhenOpen (std::function<void()> opened);

// The menu bar, the Mac's own (0199 layer 2): Kalibre's menus, each made
// as it opens, and the app's own menu (Kalibre's items, then Hide, Quit...).
struct MacMenuBar
{
    std::function<std::vector<kf::String>()> names;
    std::function<kf::ui::Menu (int)> menu;
    kf::ui::Menu app;
};
void setMacMenuBar (const MacMenuBar*);   // nullptr: the app's own menu alone
std::vector<kf::String> describeMacMenuBar();   // tests: "File > New (⌘N)", each menu as when it opens
bool chooseInMacMenuBar (const kf::String& menu, const kf::String& item);   // tests
kf::String macAppName();   // the app menu's title
#endif

// Controls (layer 4): a device's on/off setting tied to Kalibre's own button,
// as JUCE's ButtonParameterAttachment ties it to JUCE's: the button follows
// the setting, and a click sets it, one gesture. The device's own parameter
// (0199 layer 7, piece 5c), through Kalibre's own attachment.
class ButtonAttachment
{
public:
    ButtonAttachment (kf::audio::RangedParameter&, kf::ui::Button&);
    ~ButtonAttachment();
    void sendInitialUpdate();
private:
    kf::ui::Button& button;
    kf::audio::ParameterAttachment attachment;
    bool ignoring = false;
};

// A device's setting tied to one of Kalibre's own sliders, as JUCE's
// SliderParameterAttachment: its range, its words, its default on a
// double-click, a drag one gesture.
class SliderAttachment
{
public:
    SliderAttachment (kf::audio::RangedParameter&, kf::ui::Slider&);
    ~SliderAttachment();
    void sendInitialUpdate();
private:
    kf::ui::Slider& slider;
    kf::audio::ParameterAttachment attachment;
    bool ignoring = false;
};

// Where a view is on the screen, whatever carries it (a window of Kalibre's own,
// 0197 layer 7, or JUCE's Component in the tests); none if it isn't on the screen.
std::optional<kf::draw::IntRect> screenArea (const kf::ui::View&);

// What JUCE still carries, told by UiJuce's JUCE half once it's in use (a JUCE
// carrier made, or theme::JuceLook): empty in a Kalibre of Kalibre's own windows
// alone. Each is asked first; none set, Kalibre's own answer.
struct Carriers
{
    std::function<std::optional<kf::draw::IntRect> (const kf::ui::View&)> screenArea;   // a view JUCE carries: its place
    std::function<bool (const kf::ui::Menu&, const kf::ui::View&, Answer&)> showBeside;   // its menu, beside its JUCE carrier
    std::function<bool (const kf::ui::Question&, Answered&)> ask;   // asked in a JUCE window (a JUCE main window, the tests)
    std::function<kf::ui::QuestionView*()> asked;                    // the one asked there now
    std::function<void (bool)> watchPointer;   // JUCE's windows told of the pointer while a drawn menu's open
    std::function<bool()> hostsQuestions;      // a JUCE window hosts the questions (the tests' JUCE main window)
    // Plug-ins JUCE holds stepping aside for a question (in the JUCE window hosting
    // them, or in JUCE parts in this view, and JUCE's own windows): what brings them back.
    std::function<std::function<void()> (kf::ui::View*)> pluginsAside;
    // Something of JUCE's modal (the tests' JUCE questions and parts): Kalibre's
    // windows hold back for it, a press there tells it, a key goes to it.
    std::function<bool()> modalHeld;
    std::function<void()> modalAttempted;
    std::function<void (const kf::ui::Key&)> modalKey;
    // A view JUCE carries: the system's window it's in (its peer's) and its area
    // there, whether it shows (the Kontakt drop, a sideways swipe); drawn now (the top bar).
    // Its top window's too, for a plug-in apart's window over it: where the view is on the
    // screen, whether that window has the keys with Kalibre in front, and is minimised.
    struct NativePlace
    {
        void* native = nullptr; kf::draw::Rect area; bool showing = false;
        void* topNative = nullptr; kf::draw::IntRect screen; bool front = false, minimised = false;
    };
    std::function<std::optional<NativePlace> (const kf::ui::View&)> nativePlace;
    std::function<bool (const kf::ui::View&)> drawNow;
    // Told the theme changed, JUCE's way (its own controls too); false: JUCE doesn't carry it.
    std::function<bool (kf::ui::View&)> lookChanged;
    // A key given to the window JUCE carries the view in, as if typed there; false: none.
    std::function<bool (const kf::ui::View&, const kf::ui::Key&)> keyToWindow;
    // What's on the screen where a view JUCE carries is (PluginPicturesJuce.cpp); unset or
    // empty: JUCE doesn't carry it.
    std::function<kf::draw::Image (kf::ui::View&)> pictureOf;
    // Before Kalibre's Mac menu bar goes up: JUCE's own made first where JUCE
    // started (the tests and tools), so its start can't take Kalibre's place
    // after (Build 890). The app starts no JUCE: unset there.
    std::function<void()> beforeMacMenuBar;
};
Carriers& carriers();

// What Kalibre's own windows ask of the app, set once (0199 layer 7, piece 6,
// step 11): the system's clipboard; while a system's Open or Save panel (or
// something JUCE's carriers hold modal) is open, a press in a window brings it
// forward and the keys are its; a window's menus shown as the app's others
// are. JuceLook calls it until the app's own start (piece 7).
void setUpSystem();
} // namespace kal::uikf
