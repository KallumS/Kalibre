// kf::ui carried by JUCE (stage 5b, layer 2, decision 0197): JUCE's keys and
// mouse turned into Kalibre's, and JuceView, the JUCE Component that puts a
// kf::ui::View on screen while the windows are JUCE's (layer 6 replaces it).
// docs/framework/ui.md.

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "Maths.h"
#include "QuestionView.h"
#include "DrawJuce.h"
#include "FilePanel.h"
#include "FileBrowser.h"
#include "OwnFilePanels.h"
#include "Menu.h"
#include "Question.h"
#include "Ui.h"

#include "Controls.h"
#include "ParameterAttachment.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <optional>
#include <vector>

namespace kal::uikf
{
kf::ui::Key toKf (const juce::KeyPress&);
juce::KeyPress toJuce (const kf::ui::Key&);
inline kf::ui::Modifiers toKf (juce::ModifierKeys m) { return kf::ui::Modifiers (m.getRawFlags()); }
inline juce::ModifierKeys toJuce (kf::ui::Modifiers m) { return juce::ModifierKeys (m.flags); }
kf::ui::Mouse toKf (const juce::MouseEvent&);
kf::ui::Wheel toKf (const juce::MouseWheelDetails&);
juce::AccessibilityRole toJuce (kf::ui::Role);
juce::MouseCursor toJuce (const kf::ui::Cursor&);
juce::MouseWheelDetails toJuce (const kf::ui::Wheel&);
inline kf::draw::Point toKf (juce::Point<float> p) { return { p.x, p.y }; }
inline kf::draw::Rect toKf (juce::Rectangle<float> r) { return { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
inline kf::draw::Rect toKf (juce::Rectangle<int> r) { return { (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() }; }
inline juce::Rectangle<int> toJuce (kf::draw::Rect r)
{
    return juce::Rectangle<float> (r.x, r.y, r.w, r.h).getSmallestIntegerContainer();
}
// Kalibre's own whole-number rectangles and points where they meet JUCE's (0199, layer 5).
inline kf::draw::IntRect toKfInt (juce::Rectangle<int> r) { return { r.getX(), r.getY(), r.getWidth(), r.getHeight() }; }
inline juce::Rectangle<int> toJuce (kf::draw::IntRect r) { return { r.x, r.y, r.w, r.h }; }
inline juce::Rectangle<float> toJuceFloat (kf::draw::Rect r) { return { r.x, r.y, r.w, r.h }; }
inline kf::draw::IntPoint toKf (juce::Point<int> p) { return { p.x, p.y }; }
inline juce::Point<int> toJuce (kf::draw::IntPoint p) { return { p.x, p.y }; }
inline juce::Point<float> toJuce (kf::draw::Point p) { return { p.x, p.y }; }

// A JUCE Component inside a Kalibre view, until it's Kalibre's own (its
// buttons and lists, layer 4; a plug-in's window until stage 6): placed,
// shown and hidden as a view is. `Foreign rest { restButton }; add (rest);`
// In JUCE's window it's a child of the view's carrier; in a window of
// Kalibre's own (layer 7) it's put in the window's native view by JUCE's
// own embedding (addToDesktop with a parent), over where the view is.
// Placed and shown by its own setBounds and setVisible, as before (a JUCE part
// laid out by its holder's code): the Foreign follows, so Kalibre's window puts
// it there (UAT 16 December: the browser's Audio tab, told the browser's place
// for it, was drawn over the browser's buttons, the Foreign left at 0, 0).
class Foreign : public kf::ui::Hosted, private juce::ComponentListener
{
public:
    explicit Foreign (juce::Component& c);
    ~Foreign() override;
    juce::Component& component;
    void hostIn (void* nativeParent, kf::draw::Rect inWindow, bool showing) override;
    // The component is about to be deleted where it is (a plug-in's window,
    // closed while still in its window, 0186): never touched again.
    void forget();

private:
    void* hostedIn = nullptr;   // the native parent it's on the desktop in
    bool forgotten = false;
    int hosting = 0;            // within hostIn: its own places, the window's, not followed
    void componentMovedOrResized (juce::Component&, bool, bool) override;
    void componentVisibilityChanged (juce::Component&) override;
    void componentBeingDeleted (juce::Component&) override { forgotten = true; hostedIn = nullptr; }
};

// A Kalibre view's JUCE children (its buttons and lists until layer 4), each
// in a Foreign. Placed and shown by their own setBounds and setVisible, as
// before: `JuceChildren jucePart { *this }; jucePart.add (button);` in place of
// addAndMakeVisible (button), jucePart.add (list, false) of addChildComponent.
// Declared after the components it holds (it goes first).
class JuceChildren
{
public:
    explicit JuceChildren (kf::ui::View& owner) : owner (owner) {}
    ~JuceChildren() { for (auto& f : held) owner.remove (*f); }
    // A view of Kalibre's own (its controls, as they move): a child of the owner.
    void add (kf::ui::View& v, bool visible = true)
    {
        v.setVisible (visible);
        owner.add (v);
    }
    void remove (kf::ui::View& v) { owner.remove (v); }
    void add (juce::Component& c, bool visible = true)
    {
        c.setVisible (visible);
        held.push_back (std::make_unique<Foreign> (c));
        held.back()->setVisible (visible);
        owner.add (*held.back());
    }
    void remove (juce::Component& c)
    {
        for (auto it = held.begin(); it != held.end(); ++it)
            if (&(*it)->component == &c) { owner.remove (**it); held.erase (it); return; }
    }

private:
    kf::ui::View& owner;
    std::vector<std::unique_ptr<Foreign>> held;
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
    juce::ModifierKeys mods;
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
inline void place (kf::ui::View& v, juce::Rectangle<int> r) { v.setBounds (toKf (r)); }

// A kf::ui::View on screen in a JUCE Component, and its children each in one of
// their own, made as they're added. The view isn't owned; it outlives this.
class JuceView : public juce::Component, public juce::TooltipClient, public juce::TextInputTarget, public kf::ui::Peer   // public: componentOf finds it from a view's peer
{
public:
    explicit JuceView (kf::ui::View&);
    juce::String getTooltip() override { return juce::String::fromUTF8 (view.getTooltip().toRawUTF8()); }
    ~JuceView() override;
    kf::ui::View& view;
    // The child carrying a child view (nullptr if it isn't one of this one's).
    JuceView* carrierOf (const kf::ui::View&) const;
    CardDrawing& drawing() { return card; }   // how it was last drawn (tests)

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void moved() override;
    void visibilityChanged() override;
    // Put on the desktop or in a JUCE part (or taken off): the view it carries is told,
    // and all it holds, as JUCE tells its own (the views below it were told by Kalibre's tree).
    void parentHierarchyChanged() override { if (view.parent() == nullptr) view.hierarchyChanged(); }
    void lookAndFeelChanged() override { view.themeChanged(); }   // JUCE says a theme changed
    bool hitTest (int x, int y) override;
    void mouseMove (const juce::MouseEvent& e) override { view.mouseMove (toKf (e)); }
    void mouseEnter (const juce::MouseEvent& e) override { view.mouseEnter (toKf (e)); }
    void mouseExit (const juce::MouseEvent& e) override { view.mouseExit (toKf (e)); }
    void mouseDown (const juce::MouseEvent& e) override { view.mouseDown (toKf (e)); }
    void mouseDrag (const juce::MouseEvent& e) override { view.mouseDrag (toKf (e)); }
    void mouseUp (const juce::MouseEvent& e) override { view.mouseUp (toKf (e)); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { view.mouseDoubleClick (toKf (e)); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent& e, float scale) override { view.mouseMagnify (toKf (e), scale); }
    bool keyPressed (const juce::KeyPress& k) override { return view.keyPressed (toKf (k)); }
    // JUCE's window tells of the key: so it says which are held.
    bool keyStateChanged (bool isKeyDown) override { kf::ui::keysToldBy (true); return view.keyStateChanged (isKeyDown); }
    void focusGained (FocusChangeType how) override
    {
        view.setFocusCause (how == focusChangedByTabKey ? kf::ui::View::Focus::tab
                            : how == focusChangedByMouseClick ? kf::ui::View::Focus::mouse : kf::ui::View::Focus::asked);
        view.focusGained();
    }
    void focusLost (FocusChangeType) override { view.focusLost(); }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    // Modal (a box typed into), a click elsewhere: what's done then.
    std::function<void()> whenInputOutside;
    void inputAttemptWhenModal() override { if (whenInputOutside) whenInputOutside(); }

    // A text box's (kf::ui::TextInput, 0197 layer 5): what the system's typing
    // (an accent held, other languages' input) asks of it, as JUCE's TextEditor.
    kf::ui::TextInput* textInput() const { return dynamic_cast<kf::ui::TextInput*> (&view); }
    bool isTextInputActive() const override { auto* t = textInput(); return t != nullptr && t->takesTyping(); }
    juce::Range<int> getHighlightedRegion() const override;
    void setHighlightedRegion (const juce::Range<int>&) override;
    void setTemporaryUnderlining (const juce::Array<juce::Range<int>>&) override;
    juce::String getTextInRange (const juce::Range<int>&) const override;
    void insertTextAtCaret (const juce::String&) override;
    int getCaretPosition() const override;
    juce::Rectangle<int> getCaretRectangleForCharIndex (int) const override;
    int getTotalNumChars() const override;
    int getCharIndexForPoint (juce::Point<int>) const override;
    juce::RectangleList<int> getTextBounds (juce::Range<int>) const override;
    VirtualKeyboardType getKeyboardType() override;

private:
    std::vector<std::unique_ptr<JuceView>> kids;
    struct ForeignPeer;
    std::vector<std::unique_ptr<ForeignPeer>> foreign;
    // A view the system draws (kf::ui::NativeChild: the Video tab's film), carried
    // here: put in this window's own native view, over where it is (0199 layer 6).
    struct HostedPlacer;
    std::unique_ptr<HostedPlacer> hostedPlacer;
    bool placing = false;   // JUCE moved it: not told back
    CardDrawing card, cardOver;   // for a view drawn on the card (View::setDrawnOnCard, 0196): under its children, and over

    void placed() override;
    void shown() override;
    void redraw (kf::draw::Rect) override;
    void childAdded (kf::ui::View&, int index) override;
    void childRemoved (kf::ui::View&) override;
    void giveKeys() override { grabKeyboardFocus(); }
    bool holdsKeys() const override { return hasKeyboardFocus (false); }
    void dropKeys() override { giveAwayKeyboardFocus(); }
    bool mouseHeld() const override { return isMouseButtonDown(); }
    void described() override;
    void flagsChanged() override;
    void framesWanted() override;
    void cursorChanged() override { setMouseCursor (toJuce (view.getMouseCursor())); }
    bool onScreen() const override { return isShowing(); }
    float pixelScale() const override;
    void startTyping (const kf::String&, const kf::ui::TextEditStyle&, std::function<void (const kf::String&)>) override;
    void endTyping (bool discard) override;
    bool typing() const override;
    void setPointerUnbounded (bool) override;
    bool pointerUnbounded() const override;
    void movePointerTo (kf::draw::Point) override;
    void showMenu (const kf::ui::Menu&, const kf::ui::MenuShape&, std::function<void (int)>) override;
    void dismissMenus() override;
    void valueSaid() override;
    void rowsChosenSaid() override;
    void structureSaid() override;
    void textSaid() override;
    void textChosenSaid() override;
    void typingChanged() override;
    void endComposing() override;
    void startDrag (const kf::String&, const std::vector<const kf::ui::View*>&, kf::draw::Point grabbedAt) override;
    void startDragOf (const kf::String&, std::shared_ptr<const kf::draw::List>, kf::draw::Point size, kf::draw::Point offset) override;
    std::unique_ptr<juce::VBlankAttachment> vblank;
    // A box typed into over it (a slider's value, a track's name): Kalibre's own (layer 5).
    struct TypingBox;
    std::unique_ptr<TypingBox> typingBox;
    void finishTyping (bool discard);
};
// A view and its carrier in one, for a JUCE parent that holds its children by
// value while the views move across a file at a time: `Carried<MetersView>
// meters { c };` is a Component, and meters.get() the view.
template <typename V>
struct Holding
{
    template <typename... Args> explicit Holding (Args&&... args) : held (std::forward<Args> (args)...) {}
    V held;
};

// The carrier of a view that takes what's dragged within the window
// (kf::ui::DropTarget) or files from the system (kf::ui::FileDropTarget): JUCE's
// drags go to the view, if it takes them; else JUCE looks on to its parents.
class DropCarrier : public JuceView, public juce::DragAndDropTarget, public juce::FileDragAndDropTarget
{
public:
    using JuceView::JuceView;
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    bool shouldDrawDragImageWhenOver() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int x, int y) override;
    void fileDragMove (const juce::StringArray&, int x, int y) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray&, int x, int y) override;
};
// A carrier for a view: a DropCarrier for one that takes drops.
std::unique_ptr<JuceView> carrierFor (kf::ui::View&);

template <typename V>
using CarrierOf = std::conditional_t<std::is_base_of_v<kf::ui::DropTarget, V> || std::is_base_of_v<kf::ui::FileDropTarget, V>, DropCarrier, JuceView>;

template <typename V>
class Carried : private Holding<V>, public CarrierOf<V>
{
public:
    template <typename... Args>
    explicit Carried (Args&&... args) : Holding<V> (std::forward<Args> (args)...), CarrierOf<V> (Holding<V>::held) {}
    V& get() { return Holding<V>::held; }
    const V& get() const { return Holding<V>::held; }
    V* operator->() { return &get(); }
    const V* operator->() const { return &get(); }
};
// Menus (layer 3): a kf::ui::Menu shown, on the Mac as its own menu (NSMenu),
// elsewhere drawn by Kalibre (kf::ui::DrawnMenu, 0199 layer 5); JUCE's way back
// (KALIBRE_JUCE_MENUS=on) went in 0199's layer 7, piece 6. `answer` is told the
// chosen item's id, 0 for none, after its action; either may be left out.
using Answer = std::function<void (int)>;
juce::PopupMenu toJuce (const kf::ui::Menu&);   // the tests' JUCE half, until 0199's piece 8
void show (const kf::ui::Menu&, Answer = {});                                // at the pointer
void show (const kf::ui::Menu&, juce::Component* beside, Answer = {});       // beside it (at the pointer if none)
void show (const kf::ui::Menu&, const kf::ui::View* beside, Answer = {});    // beside a view on screen
void showAt (const kf::ui::Menu&, juce::Rectangle<int> screenArea, Answer = {});
inline void showAt (const kf::ui::Menu& m, kf::draw::IntRect screenArea, Answer a = {}) { showAt (m, toJuce (screenArea), std::move (a)); }
void showAtPointer (const kf::ui::Menu&, juce::Component* over, Answer = {}); // at the pointer, in this one's look
// A list's menu (a combo box's), at its place on the screen: as wide as it, the
// chosen one shown (on the Mac as its own pop-up button's).
void showList (const kf::ui::Menu&, juce::Rectangle<int> screenArea, const kf::ui::MenuShape&, Answer = {});
// Kalibre's own menus, always (0199 layer 7): on the Mac its own, on Windows and Linux drawn
// by Kalibre (kf::ui::DrawnMenu, 0199 layer 5), and on the Mac drawn too with
// KALIBRE_DRAWN_MENUS=on (the tests).
bool ownMenus();
bool drawnMenus();
// Where a menu was asked for, as JUCE's PopupMenu::Options said it.
struct MenuPlace
{
    std::optional<juce::Rectangle<int>> area;   // on the screen; none: at the pointer
    juce::Component* attached = nullptr;          // what it's for (JUCE's target component)
    const kf::ui::MenuShape* list = nullptr;      // a list's (a combo box's)
    bool atPointer = false;                       // at the pointer, over `attached`
};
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
// JUCE's window for the same question, not shown (the parity tests); it owns what it holds.
std::unique_ptr<juce::AlertWindow> toJuce (const kf::ui::Question&);
// The question asked over this window now, Kalibre's own (0197 layer 6), or none.
kf::ui::QuestionView* askedIn (juce::Component& host);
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
void showMacMenu (const kf::ui::Menu&, std::optional<juce::Rectangle<int>> screenArea, Answer);
// A combo box's list, as the Mac's pop-up button's (0199 layer 5): `box` on the screen, in JUCE's points.
void showMacList (const kf::ui::Menu&, juce::Rectangle<int> box, const kf::ui::MenuShape&, Answer);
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

// The JUCE Component on screen for a view (its carrier), for what still needs
// one: a menu shown beside it, a call-out. nullptr if it isn't on screen.
juce::Component* componentOf (const kf::ui::View&);
// Where a view is on the screen, whatever carries it (JUCE's Component or a
// window of Kalibre's own, 0197 layer 7); none if it isn't on the screen.
std::optional<juce::Rectangle<int>> screenArea (const kf::ui::View&);

// The view a JUCE Component carries, if it's one of this kind (tests: Kalibre's
// own button among a window's children, where JUCE's Button was).
template <typename V>
V* viewIn (juce::Component* c)
{
    if (auto* carrier = dynamic_cast<JuceView*> (c)) return dynamic_cast<V*> (&carrier->view);
    return nullptr;
}

// A view of this kind in a JUCE Component's tree, its own or carried (tests, the benchmark).
template <typename V>
V* find (juce::Component& root)
{
    if (auto* v = dynamic_cast<V*> (&root)) return v;
    if (auto* carrier = dynamic_cast<JuceView*> (&root))
        if (auto* v = dynamic_cast<V*> (&carrier->view)) return v;
    for (auto* child : root.getChildren())
        if (auto* v = find<V> (*child)) return v;
    return nullptr;
}
} // namespace kal::uikf
