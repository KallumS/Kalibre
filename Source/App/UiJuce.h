// kf::ui carried by JUCE (stage 5b, layer 2, decision 0197): JUCE's keys and
// mouse turned into Kalibre's, and JuceView, the JUCE Component that puts a
// kf::ui::View on screen in a JUCE window. Since 0199 layer 7, piece 6, step 11
// the tests' and tools' JUCE half alone (JUCE's windows, its menus beside a JUCE
// Component, JUCE's questions to compare with), until piece 8; Kalibre's own half,
// which the app's views use, is Uikf.h. docs/framework/ui.md.

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "Uikf.h"
#include "DrawJuce.h"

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

// A view placed from JUCE's rectangle (where a JUCE part says where).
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
    void mouseMove (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseMove (toKf (e)); }
    void mouseEnter (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseEnter (toKf (e)); }
    void mouseExit (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseExit (toKf (e)); }
    void mouseDown (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseDown (toKf (e)); }
    void mouseDrag (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseDrag (toKf (e)); }
    void mouseUp (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseUp (toKf (e)); }
    void mouseDoubleClick (const juce::MouseEvent& e) override { kf::ui::modifiersToldBy (true); view.mouseDoubleClick (toKf (e)); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify (const juce::MouseEvent& e, float scale) override { view.mouseMagnify (toKf (e), scale); }
    bool keyPressed (const juce::KeyPress& k) override { kf::ui::modifiersToldBy (true); return view.keyPressed (toKf (k)); }
    // JUCE's window tells of the key: so it says which are held, and which modifiers.
    bool keyStateChanged (bool isKeyDown) override { kf::ui::keysToldBy (true); kf::ui::modifiersToldBy (true); return view.keyStateChanged (isKeyDown); }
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
// Menus (Uikf.h) shown beside a JUCE Component, or at a place in JUCE's rectangle.
juce::PopupMenu toJuce (const kf::ui::Menu&);   // the tests' JUCE half, until 0199's piece 8
void show (const kf::ui::Menu&, juce::Component* beside, Answer = {});       // beside it (at the pointer if none)
void showAtPointer (const kf::ui::Menu&, juce::Component* over, Answer = {}); // at the pointer, in this one's look
inline void showAt (const kf::ui::Menu& m, juce::Rectangle<int> screenArea, Answer a = {}) { showAt (m, toKfInt (screenArea), std::move (a)); }
inline void showList (const kf::ui::Menu& m, juce::Rectangle<int> screenArea, const kf::ui::MenuShape& s, Answer a = {}) { showList (m, toKfInt (screenArea), s, std::move (a)); }

// JUCE's window for the same question, not shown (the parity tests); it owns what it holds.
std::unique_ptr<juce::AlertWindow> toJuce (const kf::ui::Question&);
// The question asked over this window now, Kalibre's own (0197 layer 6), or none.
kf::ui::QuestionView* askedIn (juce::Component& host);

// Kalibre's own half told what JUCE carries (Uikf.h's carriers()): done once, by
// the first JUCE carrier made and by theme::JuceLook.
void carryByJuce();
// Only JUCE's start kept from taking the Mac's menu bar (Build 890), for a
// program that starts JUCE: the test program, from its start (carryByJuce does
// it too, with the rest).
void guardMacMenuBar();
} // namespace kal::uikf

namespace kal::ui
{
// Questions in a JUCE window (the tests' JUCE main window, MainComponent): it
// registers itself as the host; questions are shown in it near the top, just
// under this (the top bar), across the middle; plug-ins' windows step aside
// meanwhile, in the rack and their own (ui::pluginsAside).
void setHost (juce::Component*);
juce::Component* host();
void present (juce::Component*, juce::ModalComponentManager::Callback*, bool deleteWhenDismissed);
void setQuestionsBelow (juce::Component*);
} // namespace kal::ui

namespace kal::uikf
{

// The JUCE Component on screen for a view (its carrier), for what still needs
// one: a menu shown beside it, a call-out. nullptr if it isn't on screen.
juce::Component* componentOf (const kf::ui::View&);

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
