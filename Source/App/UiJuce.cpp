#include "System.h"
#include "Screens.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "UiJuce.h"
#include "OwnTypes.h"
#include "Theme.h"
#include "Window.h"
#include "SettingsWindow.h"
#include "DrawnMenu.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "WindowLinux.h"
#endif

#include <cstdint>
#include <cstring>
#include <map>
#include <utility>

namespace kal::uikf
{
using namespace juce;
using kf::ui::Key;

namespace
{
// JUCE's codes for the keys that type nothing, and Kalibre's. JUCE's are the
// system's own (a Mac's function keys, Windows' virtual keys, X11's keysyms).
const std::vector<std::pair<int, int>>& keyCodes()
{
    static const auto table = []
    {
        std::vector<std::pair<int, int>> t {
            { KeyPress::spaceKey, Key::space }, { KeyPress::escapeKey, Key::escape }, { KeyPress::returnKey, Key::enter },
            { KeyPress::tabKey, Key::tab }, { KeyPress::backspaceKey, Key::backspace }, { KeyPress::deleteKey, Key::deleteForward },
            { KeyPress::insertKey, Key::insert }, { KeyPress::upKey, Key::up }, { KeyPress::downKey, Key::down },
            { KeyPress::leftKey, Key::left }, { KeyPress::rightKey, Key::right }, { KeyPress::pageUpKey, Key::pageUp },
            { KeyPress::pageDownKey, Key::pageDown }, { KeyPress::homeKey, Key::home }, { KeyPress::endKey, Key::end },
            { KeyPress::playKey, Key::play }, { KeyPress::stopKey, Key::stop }, { KeyPress::fastForwardKey, Key::fastForward },
            { KeyPress::rewindKey, Key::rewind },
            { KeyPress::numberPadAdd, Key::numberPadAdd }, { KeyPress::numberPadSubtract, Key::numberPadSubtract },
            { KeyPress::numberPadMultiply, Key::numberPadMultiply }, { KeyPress::numberPadDivide, Key::numberPadDivide },
            { KeyPress::numberPadSeparator, Key::numberPadSeparator }, { KeyPress::numberPadDecimalPoint, Key::numberPadDecimalPoint },
            { KeyPress::numberPadEquals, Key::numberPadEquals }, { KeyPress::numberPadDelete, Key::numberPadDelete },
        };
        for (int i = 0; i < 16; ++i) t.push_back ({ KeyPress::F1Key + i, Key::F1 + i });
        for (int i = 0; i < 8; ++i) t.push_back ({ KeyPress::F17Key + i, Key::F1 + 16 + i });
        for (int i = 0; i < 11; ++i) t.push_back ({ KeyPress::F25Key + i, Key::F1 + 24 + i });
        for (int i = 0; i < 10; ++i) t.push_back ({ KeyPress::numberPad0 + i, Key::numberPad0 + i });
        return t;
    }();
    return table;
}
}

kf::ui::Key toKf (const KeyPress& k)
{
    int code = k.getKeyCode();
    // A key this system hasn't (JUCE's -1: the Mac's Insert) stays as JUCE has it.
    for (auto& [juce, own] : keyCodes())
        if (juce == code && juce > 0) { code = own; break; }
    return Key (code, toKf (k.getModifiers()), (char32_t) k.getTextCharacter());
}

KeyPress toJuce (const kf::ui::Key& k)
{
    int code = k.code();
    for (auto& [juce, own] : keyCodes())
        if (own == code) { code = juce; break; }
    return KeyPress (code, toJuce (k.modifiers()), (juce_wchar) k.character());
}

kf::ui::Mouse toKf (const MouseEvent& e)
{
    kf::ui::Mouse m;
    m.position = { e.position.x, e.position.y };
    const auto screen = e.getScreenPosition().toFloat();
    m.screenPosition = { screen.x, screen.y };
    m.downPosition = { e.mouseDownPosition.x, e.mouseDownPosition.y };
    m.mods = toKf (e.mods);
    m.clicks = e.getNumberOfClicks();
    m.time = (double) e.eventTime.toMilliseconds() / 1000.0;
    m.downTime = (double) e.mouseDownTime.toMilliseconds() / 1000.0;
    m.movedSinceDown = e.mouseWasDraggedSinceMouseDown();
    m.source = e.source.isTouch() ? kf::ui::Mouse::Source::touch : e.source.isPen() ? kf::ui::Mouse::Source::pen : kf::ui::Mouse::Source::mouse;
    m.pressure = e.isPressureValid() ? e.pressure : 0.0f;
    return m;
}

Event::Event (const kf::ui::Mouse& m)
    : mouse (m), position (m.position.x, m.position.y), mouseDownPosition (m.downPosition.x, m.downPosition.y),
      x (kf::roundToInt (m.position.x)), y (kf::roundToInt (m.position.y)), mods (toJuce (m.mods)), pressure (m.pressure)
{
}

MouseCursor toJuce (const kf::ui::Cursor& c)
{
    using K = kf::ui::Cursor::Kind;
    switch (c.kind)
    {
        case K::normal: return MouseCursor::NormalCursor;
        case K::crosshair: return MouseCursor::CrosshairCursor;
        case K::draggingHand: return MouseCursor::DraggingHandCursor;
        case K::iBeam: return MouseCursor::IBeamCursor;
        case K::leftRightResize: return MouseCursor::LeftRightResizeCursor;
        case K::upDownResize: return MouseCursor::UpDownResizeCursor;
        case K::bottomRightCornerResize: return MouseCursor::BottomRightCornerResizeCursor;
        case K::pointingHand: return MouseCursor::PointingHandCursor;
        case K::picture: break;
    }
    if (c.picture == nullptr) return MouseCursor::NormalCursor;
    // Made once for each picture: the system keeps its cursor.
    static std::map<const void*, MouseCursor> made;
    if (auto it = made.find (c.picture.get()); it != made.end()) return it->second;
    const auto& p = *c.picture;
    Image im (Image::ARGB, p.width, p.height, true);
    {
        const Image::BitmapData d (im, Image::BitmapData::writeOnly);
        for (int y = 0; y < p.height; ++y)
            std::memcpy (d.getLinePointer (y), p.argb.data() + (size_t) y * (size_t) p.width, (size_t) p.width * 4);
    }
    const MouseCursor mc (ScaledImage (im, (double) p.scale), Point<int> (p.hotX, p.hotY));
    made.emplace (c.picture.get(), mc);
    return mc;
}

MouseWheelDetails toJuce (const kf::ui::Wheel& w)
{
    MouseWheelDetails d;
    d.deltaX = w.deltaX;
    d.deltaY = w.deltaY;
    d.isReversed = w.reversed;
    d.isSmooth = w.smooth;
    d.isInertial = w.inertial;
    return d;
}

Component* componentOf (const kf::ui::View& v) { return dynamic_cast<JuceView*> (v.peer()); }

std::optional<Rectangle<int>> screenArea (const kf::ui::View& v)
{
    if (auto* comp = componentOf (v)) return comp->isShowing() ? std::optional (comp->getScreenBounds()) : std::nullopt;
    if (auto* w = kf::ui::Window::holding (v))
    {
        const auto r = w->screenAreaOf (v);
        return Rectangle<float> (r.x, r.y, r.w, r.h).toNearestInt();
    }
    return std::nullopt;
}

kf::ui::Wheel toKf (const MouseWheelDetails& w)
{
    return { w.deltaX, w.deltaY, w.isReversed, w.isSmooth, w.isInertial };
}

AccessibilityRole toJuce (kf::ui::Role r)
{
    using R = kf::ui::Role;
    switch (r)
    {
        case R::none: return AccessibilityRole::unspecified;
        case R::group: return AccessibilityRole::group;
        case R::button: return AccessibilityRole::button;
        case R::toggle: return AccessibilityRole::toggleButton;
        case R::radio: return AccessibilityRole::radioButton;
        case R::slider: return AccessibilityRole::slider;
        case R::comboBox: return AccessibilityRole::comboBox;
        case R::text: return AccessibilityRole::staticText;
        case R::textBox: return AccessibilityRole::editableText;
        case R::list: return AccessibilityRole::list;
        case R::listItem: return AccessibilityRole::listItem;
        case R::tree: return AccessibilityRole::tree;
        case R::treeItem: return AccessibilityRole::treeItem;
        case R::table: return AccessibilityRole::table;
        case R::scrollBar: return AccessibilityRole::scrollBar;
        case R::menu: return AccessibilityRole::popupMenu;
        case R::menuItem: return AccessibilityRole::menuItem;
        case R::image: return AccessibilityRole::image;
        case R::window: return AccessibilityRole::window;
        case R::dialog: return AccessibilityRole::dialogWindow;
        case R::label: return AccessibilityRole::label;
    }
    return AccessibilityRole::unspecified;
}

// ---- JuceView ----

// What carries a Foreign view: its own JUCE Component, a child of the carrier.
Foreign::Foreign (juce::Component& c) : component (c)
{
    component.addComponentListener (this);
    if (! component.getBounds().isEmpty()) setBounds (toKf (component.getBounds()));
    // Shown as made (a JUCE part's made hidden, shown by where it's put): its own setVisible later is followed.
}

Foreign::~Foreign()
{
    if (forgotten) return;
    component.removeComponentListener (this);
    if (hostedIn != nullptr && component.isOnDesktop()) component.removeFromDesktop();
}

void Foreign::forget()
{
    if (! forgotten) component.removeComponentListener (this);
    forgotten = true;
    hostedIn = nullptr;
}

// Its holder's place for it, in its holder's places: the Foreign's own. (On the
// desktop in Kalibre's window, it's put there by hostIn, at the window's places.)
void Foreign::componentMovedOrResized (juce::Component&, bool, bool)
{
    if (hosting > 0 || forgotten) return;
    const auto r = toKf (component.getBounds());
    if (r != bounds()) setBounds (r);
}

void Foreign::componentVisibilityChanged (juce::Component&)
{
    if (hosting > 0 || forgotten) return;
    if (component.isVisible() != isVisible()) setVisible (component.isVisible());
}

void Foreign::hostIn (void* parent, kf::draw::Rect r, bool showing)
{
    if (forgotten) return;
    ++hosting;
    const struct Done { int& n; ~Done() { --n; } } done { hosting };
    if (parent == nullptr)
    {
        if (hostedIn != nullptr && component.isOnDesktop()) component.removeFromDesktop();
        hostedIn = nullptr;
        return;
    }
    if (hostedIn != parent || ! component.isOnDesktop())
    {
        if (component.isOnDesktop()) component.removeFromDesktop();
        if (auto* p = component.getParentComponent()) p->removeChildComponent (&component);
        component.addToDesktop (0, parent);   // a child of the window's own native view
        hostedIn = parent;
    }
    component.setBounds (toJuce (r));   // in the parent's places: the window's
    component.setVisible (showing);
}

struct JuceView::ForeignPeer : kf::ui::Peer
{
    // Where it is and whether it shows, as the Foreign already says (a view laid out before it's carried).
    explicit ForeignPeer (Foreign& f) : view (f) { view.setPeer (this); placed(); shown(); }
    ~ForeignPeer() override { if (view.peer() == this) view.setPeer (nullptr); }
    Foreign& view;
    void placed() override { view.component.setBounds (toJuce (view.bounds())); }
    void shown() override { view.component.setVisible (view.isVisible()); }
    void redraw (kf::draw::Rect r) override { view.component.repaint (toJuce (r)); }
    void childAdded (kf::ui::View&, int) override { jassertfalse; }   // a foreign view's children are JUCE's
    void childRemoved (kf::ui::View&) override {}
    void giveKeys() override { view.component.grabKeyboardFocus(); }
    bool holdsKeys() const override { return view.component.hasKeyboardFocus (true); }
};

// As a JUCE editor holding a plug-in's view puts it in its own window (PluginViewEditor):
// in the peer's native view, at the carrier's place in it, shown while the carrier is.
struct JuceView::HostedPlacer final : public juce::ComponentMovementWatcher
{
    HostedPlacer (JuceView& c, kf::ui::Hosted& h) : juce::ComponentMovementWatcher (&c), carrier (c), hosted (h) { place(); }
    ~HostedPlacer() override { if (placed) hosted.hostIn (nullptr, {}, false); }
    JuceView& carrier;
    kf::ui::Hosted& hosted;
    bool placed = false;
    using juce::ComponentMovementWatcher::componentMovedOrResized;
    void componentMovedOrResized (bool, bool) override { place(); }
    void componentPeerChanged() override { place(); }
    using juce::ComponentMovementWatcher::componentVisibilityChanged;
    void componentVisibilityChanged() override { place(); }
    void place()
    {
        auto* peer = carrier.getPeer();
        if (peer == nullptr)
        {
            if (placed) hosted.hostIn (nullptr, {}, false);
            placed = false;
            return;
        }
        const auto r = peer->getComponent().getLocalArea (&carrier, carrier.getLocalBounds());
        hosted.hostIn (peer->getNativeHandle(), toKf (r), carrier.isShowing());
        placed = true;
    }
};

JuceView::JuceView (kf::ui::View& v) : view (v)
{
    view.setPeer (this);
    placing = true;
    setBounds (toJuce (view.bounds()));
    if (view.isTransformed())
        setTransform (juce::AffineTransform::scale (view.getTransform().scale).translated (view.getTransform().x, view.getTransform().y));
    placing = false;
    Component::setVisible (view.isVisible());
    flagsChanged();
    described();
    framesWanted();
    cursorChanged();
    for (int i = 0; i < (int) view.children().size(); ++i) childAdded (*view.children()[(size_t) i], i);
    if (auto* h = dynamic_cast<kf::ui::Hosted*> (&view); h != nullptr && dynamic_cast<Foreign*> (h) == nullptr)
        hostedPlacer = std::make_unique<HostedPlacer> (*this, *h);
}

JuceView::~JuceView()
{
    hostedPlacer.reset();
    vblank.reset();
    kids.clear();
    foreign.clear();
    if (view.peer() == this) view.setPeer (nullptr);
}

JuceView* JuceView::carrierOf (const kf::ui::View& child) const
{
    for (auto& k : kids)
        if (&k->view == &child) return k.get();
    return nullptr;
}

void JuceView::paint (Graphics& g)
{
    if (view.isDrawnOnCard() && cardDrawing() && card.paint (g, *this, [this] (Pen& p) { view.paint (p.canvas); }))
        return;
    JuceCanvas canvas (g);
    view.paint (canvas);
}

void JuceView::paintOverChildren (Graphics& g)
{
    if (view.isDrawnOnCard() && cardDrawing() && cardOver.paint (g, *this, [this] (Pen& p) { view.paintOver (p.canvas); }))
        return;
    JuceCanvas canvas (g);
    view.paintOver (canvas);
}

// JUCE placed it (a JUCE parent's layout): the view is told, without telling back.
void JuceView::resized()
{
    if (placing) return;
    placing = true;
    view.setBounds (toKf (getBounds()));
    placing = false;
}

void JuceView::moved() { resized(); }

void JuceView::visibilityChanged()
{
    if (! placing && isVisible() != view.isVisible())
    {
        placing = true;
        view.setVisible (isVisible());
        placing = false;
    }
}

// The view's own test, then JUCE's Component::hitTest's rule for one that lets
// clicks through (setInterceptsMouseClicks): itself not, its children perhaps.
bool JuceView::hitTest (int x, int y)
{
    if (! view.hitTest ({ (float) x, (float) y })) return false;
    if (view.takesMouse()) return true;
    if (view.childrenTakeMouse())
        for (int i = getNumChildComponents(); --i >= 0;)
        {
            auto& child = *getChildComponent (i);
            const auto p = child.getLocalPoint (this, Point<int> (x, y));
            if (child.isVisible() && child.getLocalBounds().contains (p) && child.hitTest (p.x, p.y)) return true;
        }
    return false;
}

void JuceView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    view.wheelPassedOn (true);
    view.mouseWheel (toKf (e), toKf (w));
    if (view.wheelPassedOn (true)) Component::mouseWheelMove (e, w);   // to its parent, as JUCE's
}

namespace
{
// A view as a screen reader hears it: JUCE's handler, with a toggle's tick (as JUCE's buttons have).
// A toggle's value, "On" or "Off", as JUCE's buttons say it.
struct TickValue : AccessibilityTextValueInterface
{
    explicit TickValue (JuceView& c) : carrier (c) {}
    bool isReadOnly() const override { return true; }
    String getCurrentValueAsString() const override { return carrier.view.tickState() > 0 ? "On" : "Off"; }
    void setValueAsString (const String&) override {}
    JuceView& carrier;
};

// A number a screen reader reads and sets (a slider's), as JUCE's Slider's.
struct NumberValue : AccessibilityValueInterface
{
    explicit NumberValue (JuceView& c) : carrier (c) {}
    kf::ui::View::Number now() const { return carrier.view.number().value_or (kf::ui::View::Number {}); }
    bool isReadOnly() const override { return false; }
    double getCurrentValue() const override { return now().value; }
    void setValue (double v) override { carrier.view.setNumber (v); }
    String getCurrentValueAsString() const override { return String::fromUTF8 (now().text.toRawUTF8()); }
    void setValueAsString (const String& t) override { carrier.view.setNumberText (kf::String (t.toStdString())); }
    AccessibleValueRange getRange() const override { const auto n = now(); return { { n.minimum, n.maximum }, n.step }; }
    JuceView& carrier;
};

// Words read as the value, not changed by a screen reader (a combo box's choice, as JUCE's).
struct SpokenValue : AccessibilityTextValueInterface
{
    explicit SpokenValue (JuceView& c) : carrier (c) {}
    bool isReadOnly() const override { return true; }
    String getCurrentValueAsString() const override { return String::fromUTF8 (carrier.view.spokenValue().value_or (kf::String()).toRawUTF8()); }
    void setValueAsString (const String&) override {}
    JuceView& carrier;
};

// A list's rows for a screen reader (JUCE's ListBox's TableInterface).
struct RowsTable : AccessibilityTableInterface
{
    explicit RowsTable (JuceView& c) : carrier (c) {}
    int getNumRows() const override { return std::max (0, carrier.view.listRowCount()); }
    int getNumColumns() const override { return 1; }
    const AccessibilityHandler* getHeaderHandler() const override { return nullptr; }
    const AccessibilityHandler* getRowHandler (int row) const override
    {
        if (auto* v = carrier.view.listRowView (row))
            if (auto* comp = componentOf (*v)) return comp->getAccessibilityHandler();
        return nullptr;
    }
    const AccessibilityHandler* getCellHandler (int, int) const override { return nullptr; }
    Optional<Span> getRowSpan (const AccessibilityHandler& h) const override
    {
        if (auto* jv = dynamic_cast<const JuceView*> (&h.getComponent()))
            if (const int row = carrier.view.listRowOf (jv->view); row != -1) return Span { row, 1 };
        return nullopt;
    }
    Optional<Span> getColumnSpan (const AccessibilityHandler&) const override { return Span { 0, 1 }; }
    void showCell (const AccessibilityHandler& h) const override
    {
        if (const auto row = getRowSpan (h)) carrier.view.showListRow (row->begin);
    }
    JuceView& carrier;
};

// One of a list's rows, its list found above it (JUCE's RowCellInterface).
struct RowCell : AccessibilityCellInterface
{
    explicit RowCell (JuceView& c) : carrier (c) {}
    int getDisclosureLevel() const override { return 0; }
    const AccessibilityHandler* getTableHandler() const override
    {
        for (auto* p = carrier.getParentComponent(); p != nullptr; p = p->getParentComponent())
            if (auto* jv = dynamic_cast<JuceView*> (p); jv != nullptr && jv->view.listRowCount() >= 0)
                return jv->getAccessibilityHandler();
        return nullptr;
    }
    JuceView& carrier;
};

// A text box's words, read and moved by a screen reader (JUCE's TextEditorTextInterface).
struct TextReader : AccessibilityTextInterface
{
    explicit TextReader (JuceView& c) : carrier (c) {}
    kf::ui::TextInput& in() const { return *carrier.textInput(); }
    bool isDisplayingProtectedText() const override { return in().hidesText(); }
    bool isReadOnly() const override { return in().readOnly(); }
    int getTotalNumCharacters() const override { return in().characterCount(); }
    Range<int> getSelection() const override { return carrier.getHighlightedRegion(); }
    void setSelection (Range<int> r) override { carrier.setHighlightedRegion (r); }
    String getText (Range<int> r) const override
    {
        if (isDisplayingProtectedText()) return String::repeatedString ("*", getTotalNumCharacters());
        return carrier.getTextInRange (r);
    }
    void setText (const String& t) override { in().setAllText (kal::own (t)); }
    int getTextInsertionOffset() const override { return in().caretIndex(); }
    RectangleList<int> getTextBounds (Range<int> r) const override
    {
        RectangleList<int> global;
        for (auto& a : carrier.getTextBounds (r)) global.add (carrier.localAreaToGlobal (a));
        return global;
    }
    int getOffsetAtPoint (Point<int> p) const override
    {
        return in().indexAt (toKf (carrier.getLocalPoint (nullptr, p).toFloat()));
    }
    JuceView& carrier;
};

AccessibilityHandler::Interfaces interfacesFor (JuceView& c)
{
    if (c.textInput() != nullptr) return AccessibilityHandler::Interfaces (std::make_unique<TextReader> (c));
    if (c.view.listRowCount() >= 0) return AccessibilityHandler::Interfaces (std::make_unique<RowsTable> (c));
    if (c.view.chosenState() >= 0) return AccessibilityHandler::Interfaces (std::make_unique<RowCell> (c));
    if (c.view.spokenValue().has_value()) return AccessibilityHandler::Interfaces (std::make_unique<SpokenValue> (c));
    if (c.view.number().has_value()) return AccessibilityHandler::Interfaces (std::make_unique<NumberValue> (c));
    if (c.view.tickState() >= 0) return AccessibilityHandler::Interfaces (std::make_unique<TickValue> (c));
    return {};
}

struct ViewAccessibility : AccessibilityHandler
{
    ViewAccessibility (JuceView& c, AccessibilityRole r, AccessibilityActions a)
        : AccessibilityHandler (c, r, std::move (a), interfacesFor (c)),
          carrier (c) {}
    String getTitle() const override { return String::fromUTF8 (carrier.view.heardTitle().toRawUTF8()); }
    String getHelp() const override { return String::fromUTF8 (carrier.view.heardHelp().toRawUTF8()); }
    AccessibleState getCurrentState() const override
    {
        if (carrier.view.unheard()) return AccessibleState().withIgnored();
        auto state = AccessibilityHandler::getCurrentState();
        if (const auto chosen = carrier.view.chosenState(); chosen >= 0)
        {
            state = state.withAccessibleOffscreen();
            state = carrier.view.choosesSeveral() ? state.withMultiSelectable() : state.withSelectable();
            if (chosen > 0) state = state.withSelected();
        }
        if (const auto t = carrier.view.tickState(); t >= 0)
        {
            state = state.withCheckable();
            if (t > 0) state = state.withChecked();
        }
        if (const auto x = carrier.view.expandedState(); x >= 0)
            state = x > 0 ? state.withExpandable().withExpanded() : state.withExpandable().withCollapsed();
        return state;
    }
    JuceView& carrier;
};
} // namespace

// Kalibre's own text box over the whole view, as JUCE's Label showed its
// editor: its words all chosen, the keys given to it, and (as the Label went
// modal) a click anywhere else closing it with its words kept. Done is told
// only if the words changed, as the Label's onTextChange was. Gone once closed.
struct JuceView::TypingBox
{
    kf::ui::TextBox box;
    std::unique_ptr<JuceView> carrier;
    kf::String original;
    std::function<void (const kf::String&)> done;
    bool closing = false;
};

void JuceView::startTyping (const kf::String& text, const kf::ui::TextEditStyle& style, std::function<void (const kf::String&)> done)
{
    if (typing()) return;
    if (typingBox != nullptr && typingBox->carrier != nullptr) removeChildComponent (typingBox->carrier.get());
    typingBox = std::make_unique<TypingBox>();
    auto& t = *typingBox;
    t.original = text;
    t.done = std::move (done);
    t.box.setFont (style.font);
    kf::ui::TextBox::Colours c;
    c.text = style.text;
    c.background = style.background;
    c.outline = style.outline;
    c.highlight = style.highlight;
    t.box.setColours (c);
    t.box.setKeyboardType (style.numbers);
    t.box.setText (text, false);
    t.box.setBounds (view.localBounds());
    t.carrier = std::make_unique<JuceView> (t.box);
    addAndMakeVisible (*t.carrier);
    const Component::SafePointer<JuceView> safe (this);
    t.box.onReturnKey = [safe] { if (safe != nullptr) safe->finishTyping (false); };
    t.box.onEscapeKey = [safe] { if (safe != nullptr) safe->finishTyping (true); };
    t.box.onFocusLost = [safe] { if (safe != nullptr) safe->finishTyping (false); };
    t.carrier->whenInputOutside = [safe] { if (safe != nullptr) safe->finishTyping (false); };
    t.carrier->grabKeyboardFocus();
    t.box.setHighlightedRegion ({ 0, t.box.getTotalNumChars() });
    repaint();
    t.carrier->enterModalState (false);
    t.carrier->grabKeyboardFocus();
}

void JuceView::finishTyping (bool discard)
{
    if (typingBox == nullptr || typingBox->closing) return;
    auto& t = *typingBox;
    t.closing = true;
    const auto words = t.box.getText();
    const bool changed = ! discard && words != t.original;
    auto done = std::move (t.done);
    t.carrier->exitModalState (0);
    removeChildComponent (t.carrier.get());
    // Gone a moment later: this may be its own key or focus being told.
    MessageManager::callAsync ([gone = std::shared_ptr<TypingBox> (std::move (typingBox))] { (void) gone; });
    repaint();
    if (changed && done) done (words);
}

void JuceView::endTyping (bool discard) { finishTyping (discard); }
// As the gfx tools had it: the peer's scale, or the display's if more.
float JuceView::pixelScale() const
{
    float scale = 1.0f;
    if (auto* p = getPeer()) scale = (float) p->getPlatformScaleFactor();
    if (auto* d = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds())) scale = kf::largest (scale, (float) d->scale);
    return scale;
}

bool JuceView::typing() const { return typingBox != nullptr && ! typingBox->closing; }

void JuceView::setPointerUnbounded (bool on) { Desktop::getInstance().getMainMouseSource().enableUnboundedMouseMovement (on, false); }

bool JuceView::pointerUnbounded() const
{
    for (auto& ms : Desktop::getInstance().getMouseSources())
        if (ms.isUnboundedMouseMovementEnabled()) return true;
    return false;
}

void JuceView::movePointerTo (kf::draw::Point p)
{
    Desktop::getInstance().getMainMouseSource().setScreenPosition (localPointToGlobal (Point<float> (p.x, p.y)));
}

std::unique_ptr<AccessibilityHandler> JuceView::createAccessibilityHandler()
{
    using R = kf::ui::Role;
    const auto r = view.role();
    // Not heard, its children are (a list's scroll view, as JUCE's ListViewport).
    if (view.unheard() && view.chosenState() < 0) return createIgnoredAccessibilityHandler (*this);
    AccessibilityActions actions;
    if (r == R::button || r == R::toggle || r == R::radio || r == R::menuItem || r == R::listItem || r == R::treeItem)
        actions.addAction (AccessibilityActionType::press, [this] { view.activate(); });
    // An editable label (JUCE's LabelAccessibilityHandler): pressed, its box opens.
    if (r == R::textBox && textInput() == nullptr)
        actions.addAction (AccessibilityActionType::press, [this] { view.activate(); });
    if (view.tickState() >= 0 || view.chosenState() >= 0)
        actions.addAction (AccessibilityActionType::toggle, [this] { view.toggle(); });
    if (view.chosenState() >= 0)
        actions.addAction (AccessibilityActionType::focus, [this] { view.focusAction(); });
    if (r == R::comboBox)
    {
        actions.addAction (AccessibilityActionType::press, [this] { view.activate(); });
        actions.addAction (AccessibilityActionType::showMenu, [this] { view.activate(); });
    }
    if (auto* t = textInput(); t != nullptr && t->readOnly())
        return std::make_unique<ViewAccessibility> (*this, AccessibilityRole::staticText, std::move (actions));
    return std::make_unique<ViewAccessibility> (*this, toJuce (r), std::move (actions));
}

void JuceView::placed()
{
    if (placing) return;
    placing = true;
    setBounds (toJuce (view.bounds()));
    const auto t = view.getTransform();   // scaled and moved (0199 layer 7, piece 6)
    setTransform (juce::AffineTransform::scale (t.scale).translated (t.x, t.y));
    placing = false;
}

void JuceView::shown()
{
    if (placing) return;
    placing = true;
    Component::setVisible (view.isVisible());
    placing = false;
}

void JuceView::redraw (kf::draw::Rect r) { Component::repaint (toJuce (r)); }

void JuceView::childAdded (kf::ui::View& child, int index)
{
    if (auto* f = dynamic_cast<Foreign*> (&child))
    {
        // Its bounds and showing are its own (set by its setBounds and setVisible), not the Foreign's.
        auto carrier = std::make_unique<ForeignPeer> (*f);
        addChildComponent (f->component, index);
        foreign.push_back (std::move (carrier));
        return;
    }
    auto carrier = carrierFor (child);
    // JUCE's order is back to front, as the view's is.
    addChildComponent (*carrier, index);
    kids.push_back (std::move (carrier));
}

void JuceView::childRemoved (kf::ui::View& child)
{
    for (auto it = foreign.begin(); it != foreign.end(); ++it)
        if (&(*it)->view == &child)
        {
            removeChildComponent (&(*it)->view.component);
            foreign.erase (it);
            return;
        }
    for (auto it = kids.begin(); it != kids.end(); ++it)
        if (&(*it)->view == &child)
        {
            removeChildComponent (it->get());
            kids.erase (it);
            return;
        }
}

void JuceView::framesWanted()
{
    if (view.eachFrame() && vblank == nullptr)
        vblank = std::make_unique<VBlankAttachment> (this, [this] { if (view.eachFrame()) view.eachFrame()(); });
    else if (! view.eachFrame()) vblank.reset();
}

void JuceView::described()
{
    setTitle (view.title().toStdString());
    setDescription (view.description().toStdString());
    setHelpText (view.help().toStdString());
    invalidateAccessibilityHandler();
}

void JuceView::flagsChanged()
{
    setOpaque (view.isOpaque());
    setWantsKeyboardFocus (view.getWantsKeyboardFocus());
    setInterceptsMouseClicks (view.takesMouse(), view.childrenTakeMouse());
    setMouseClickGrabsKeyboardFocus (view.getMouseClickGrabsKeyboardFocus());
    Component::setEnabled (view.isEnabledItself());   // JUCE greys its children, as the view's are
}

// ---- Menus (layer 3) ----

PopupMenu toJuce (const kf::ui::Menu& menu)
{
    PopupMenu out;
    for (auto& item : menu.items())
    {
        PopupMenu::Item i (kal::toJuce (item.text));
        i.isSeparator = item.isSeparator();
        i.isSectionHeader = item.isHeader();
        i.itemID = item.id;
        i.action = item.action;
        i.isEnabled = item.enabled;
        i.isTicked = item.ticked;
        i.shortcutKeyDescription = kal::toJuce (item.keys);
        if (item.coloured) i.colour = Colour (item.colour);
        if (item.sub != nullptr) i.subMenu = std::make_unique<PopupMenu> (toJuce (*item.sub));
        if (i.isSeparator) i.text = {};
        out.addItem (std::move (i));
    }
    return out;
}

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
    if (chosen != nullptr && chosen->action) MessageManager::callAsync ([menu = h.menu, action = chosen->action] { action(); });
    if (h.answer) MessageManager::callAsync ([answer = h.answer, id = chosen != nullptr ? id : 0] { answer (id); });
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
// MenusMac.mm: the Mac's own menu, at a place on the screen (in JUCE's points), or at the pointer.
void showMacMenu (const kf::ui::Menu&, std::optional<Rectangle<int>> screenArea, Answer);
void showMacList (const kf::ui::Menu&, Rectangle<int> box, const kf::ui::MenuShape&, Answer);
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
    if (answer) MessageManager::callAsync ([a = std::move (answer)] { a (0); });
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

// JUCE's windows (with KALIBRE_JUCE_WINDOWS=on, and what JUCE still shows) told
// of the pointer, as Kalibre's own windows tell it (Window::setPointerWatch);
// a press in one, off the menu, closes it (JUCE's inputAttemptWhenModal).
struct JuceWindowsWatch : MouseListener
{
    static void tell (const MouseEvent& e, kf::ui::Window::Pointer::Kind kind, const MouseWheelDetails* w = nullptr)
    {
        if (! kf::ui::DrawnMenu::isOpen()) return;
        kf::ui::Window::Pointer p;
        p.kind = kind;
        const auto at = e.getScreenPosition();
        p.screen = { (float) at.x, (float) at.y };
        // JUCE's mouse-up carries the button let go (its modifiers from before); Kalibre's own
        // windows tell an up without it (Window::mouseUp), and the drawn menu reads the buttons
        // from the event: told as theirs (Build 884, Linux: a drag from a JUCE part let go on an
        // item didn't choose it).
        p.mods = toKf (kind == kf::ui::Window::Pointer::Kind::up ? e.mods.withoutMouseButtons() : e.mods);
        if (w != nullptr) p.wheel = toKf (*w);
        if (kind == kf::ui::Window::Pointer::Kind::down && ! kf::ui::DrawnMenu::overAnyMenu (p.screen))
            kf::ui::DrawnMenu::pressElsewhere();
        kf::ui::DrawnMenu::pointerEvent (p);
    }
    void mouseMove (const MouseEvent& e) override { tell (e, kf::ui::Window::Pointer::Kind::move); }
    void mouseDown (const MouseEvent& e) override { tell (e, kf::ui::Window::Pointer::Kind::down); }
    void mouseDrag (const MouseEvent& e) override { tell (e, kf::ui::Window::Pointer::Kind::drag); }
    void mouseUp (const MouseEvent& e) override { tell (e, kf::ui::Window::Pointer::Kind::up); }
    void mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w) override { tell (e, kf::ui::Window::Pointer::Kind::wheel, &w); }
};

// What it asks of the system, from JUCE's own answers while JUCE is here (where the
// pointer is, the buttons, the screen, whether Kalibre's in front), as its PopupMenu asked.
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
    s.now = [] { return Time::getMillisecondCounter(); };
    // Only while a menu is open: JUCE's Desktop looks at the pointer every few
    // milliseconds while anything listens, and JUCE's own menus shown meanwhile
    // (with the app not in front) were shut before they could be used.
    s.watchOthers = [] (bool on)
    {
        static JuceWindowsWatch watch;
        if (on) Desktop::getInstance().addGlobalMouseListener (&watch);
        else Desktop::getInstance().removeGlobalMouseListener (&watch);
    };
    return s;
}

void readyDrawnMenus()
{
    static bool ready = false;
    if (ready) return;
    ready = true;
    kf::ui::DrawnMenu::setSystem (drawnMenuSystem());
}

// JUCE's PopupMenu::Options, for the drawn menu.
struct DrawnPlace
{
    std::optional<Rectangle<int>> area;   // none: at the pointer
    Component* attached = nullptr;        // what it's for (JUCE's target component)
    const kf::ui::MenuShape* list = nullptr;
};

kf::ui::DrawnMenu::Options drawnOptions (const DrawnPlace& place)
{
    kf::ui::DrawnMenu::Options o;
    if (place.area) o.target = { (float) place.area->getX(), (float) place.area->getY(), (float) place.area->getWidth(), (float) place.area->getHeight() };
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
    if (auto* c = place.attached)
    {
        Component::SafePointer<Component> safe (c);
        o.targetGone = [safe] { return safe == nullptr; };
        o.overTarget = [safe] (kf::draw::Point p)
        {
            return safe != nullptr && safe->reallyContains (safe->getLocalPoint (nullptr, Point<float> (p.x, p.y)).roundToInt(), true);
        };
        o.targetKey = [safe] (const Key& k) { return safe != nullptr && safe->keyPressed (toJuce (k)); };
    }
    return o;
}

bool shownDrawn (const kf::ui::Menu& menu, const DrawnPlace& place, Answer& answer)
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

bool shownOwn (const kf::ui::Menu& menu, std::optional<Rectangle<int>> screenArea, Answer& answer)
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
bool shownOwnList (const kf::ui::Menu& menu, Rectangle<int> box, const kf::ui::MenuShape& shape, Answer& answer)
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

void show (const kf::ui::Menu& menu, Answer answer)
{
    if (shownOther (menu, {}, answer) || shownDrawn (menu, {}, answer) || shownOwn (menu, std::nullopt, answer)) return;
    notShown (answer);
}

void show (const kf::ui::Menu& menu, Component* beside, Answer answer)
{
    if (beside == nullptr) { show (menu, std::move (answer)); return; }
    if (shownOther (menu, { beside->getScreenBounds(), beside }, answer)) return;
    if (shownDrawn (menu, { beside->getScreenBounds(), beside }, answer)) return;
    if (! shownOwn (menu, beside->getScreenBounds(), answer)) notShown (answer);
}

void show (const kf::ui::Menu& menu, const kf::ui::View* beside, Answer answer)
{
    // In a window of Kalibre's own (0197 layer 7): beside it on the screen, as there.
    if (beside != nullptr && componentOf (*beside) == nullptr)
        if (const auto area = screenArea (*beside)) { showAt (menu, *area, std::move (answer)); return; }
    show (menu, beside != nullptr ? componentOf (*beside) : nullptr, std::move (answer));
}

void showAt (const kf::ui::Menu& menu, Rectangle<int> screenArea, Answer answer)
{
    if (shownOther (menu, { screenArea }, answer) || shownDrawn (menu, { screenArea }, answer)) return;
    if (! shownOwn (menu, screenArea, answer)) notShown (answer);
}

void showAtPointer (const kf::ui::Menu& menu, Component* over, Answer answer)
{
    if (over == nullptr) { show (menu, std::move (answer)); return; }
    if (shownOther (menu, { std::nullopt, over, nullptr, true }, answer)) return;
    if (shownDrawn (menu, { std::nullopt, over }, answer)) return;
    if (! shownOwn (menu, std::nullopt, answer)) notShown (answer);
}

// A view's menu beside it (a combo box's list), laid out as JUCE's
// getOptionsForComboBoxPopupMenu; answered only while the view is there.
void JuceView::showMenu (const kf::ui::Menu& menu, const kf::ui::MenuShape& shape, std::function<void (int)> answer)
{
    Answer once = [safe = Component::SafePointer<JuceView> (this), answer = std::move (answer)] (int r) { if (safe != nullptr && answer) answer (r); };
    if (shape.atPointer)
    {
        if (shownOther (menu, { std::nullopt, this, nullptr, true }, once)) return;
        if (shownDrawn (menu, { std::nullopt, this }, once)) return;
        if (! shownOwn (menu, std::nullopt, once)) notShown (once);
        return;
    }
    // A list (a combo box's) as the Mac's pop-up button's; other menus beside the view.
    if (shownOther (menu, { getScreenBounds(), this, &shape }, once)) return;
    if (shownDrawn (menu, { getScreenBounds(), this, &shape }, once)) return;
    if (! (shape.oneColumn ? shownOwnList (menu, getScreenBounds(), shape, once) : shownOwn (menu, getScreenBounds(), once))) notShown (once);
}

void showList (const kf::ui::Menu& menu, juce::Rectangle<int> screenArea, const kf::ui::MenuShape& shape, Answer answer)
{
    if (shownOther (menu, { screenArea, nullptr, &shape }, answer)) return;
    if (shownDrawn (menu, { screenArea, nullptr, &shape }, answer)) return;
    if (! shownOwnList (menu, screenArea, shape, answer)) notShown (answer);
}

void JuceView::dismissMenus() { uikf::dismissMenus(); }

void JuceView::valueSaid()
{
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (AccessibilityEvent::valueChanged);
}

void JuceView::textSaid()
{
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (AccessibilityEvent::textChanged);
}

void JuceView::textChosenSaid()
{
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (AccessibilityEvent::textSelectionChanged);
}

void JuceView::typingChanged()
{
    if (auto* p = getPeer()) p->refreshTextInputTarget();
    invalidateAccessibilityHandler();   // read only: heard as words, not a box to type in
}

void JuceView::endComposing()
{
    if (auto* p = getPeer()) p->closeInputMethodContext();
}

// The system's typing, passed to the text box (TextInput's places are JUCE's).
Range<int> JuceView::getHighlightedRegion() const
{
    auto* t = textInput();
    if (t == nullptr) return {};
    const auto r = t->chosenText();
    return { r.start, r.end };
}

void JuceView::setHighlightedRegion (const Range<int>& r)
{
    if (auto* t = textInput()) t->chooseText ({ r.getStart(), r.getEnd() });
}

void JuceView::setTemporaryUnderlining (const Array<Range<int>>& ranges)
{
    auto* t = textInput();
    if (t == nullptr) return;
    std::vector<kf::ui::TextInput::Range> under;
    for (auto& r : ranges) under.push_back ({ r.getStart(), r.getEnd() });
    t->underline (std::move (under));
}

String JuceView::getTextInRange (const Range<int>& r) const
{
    auto* t = textInput();
    return t != nullptr ? kal::toJuce (t->textIn ({ r.getStart(), r.getEnd() })) : String();
}

void JuceView::insertTextAtCaret (const String& s)
{
    if (auto* t = textInput()) t->type (kal::own (s));
}

int JuceView::getCaretPosition() const
{
    auto* t = textInput();
    return t != nullptr ? t->caretIndex() : 0;
}

Rectangle<int> JuceView::getCaretRectangleForCharIndex (int i) const
{
    auto* t = textInput();
    return t != nullptr ? toJuce (t->caretArea (i)) : Rectangle<int>();
}

int JuceView::getTotalNumChars() const
{
    auto* t = textInput();
    return t != nullptr ? t->characterCount() : 0;
}

int JuceView::getCharIndexForPoint (Point<int> p) const
{
    auto* t = textInput();
    return t != nullptr ? t->indexAt (toKf (p.toFloat())) : 0;
}

RectangleList<int> JuceView::getTextBounds (Range<int> r) const
{
    RectangleList<int> list;
    if (auto* t = textInput())
        for (auto& a : t->textAreas ({ r.getStart(), r.getEnd() })) list.add (toJuce (a));
    return list;
}

TextInputTarget::VirtualKeyboardType JuceView::getKeyboardType()
{
    auto* t = textInput();
    return t != nullptr && t->numbersKeyboard() ? decimalKeyboard : textKeyboard;
}

void JuceView::rowsChosenSaid()
{
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (AccessibilityEvent::rowSelectionChanged);
}

void JuceView::structureSaid()
{
    if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (AccessibilityEvent::structureChanged);
}

// ---- Drops (JUCE's DragAndDropTarget and FileDragAndDropTarget) ----

namespace
{
kf::ui::DragItem itemOf (const DragAndDropTarget::SourceDetails& d)
{
    kf::ui::DragItem item;
    item.description = kf::String (d.description.toString().toStdString());
    if (auto* from = dynamic_cast<JuceView*> (d.sourceComponent.get())) item.source = &from->view;
    item.at = { (float) d.localPosition.x, (float) d.localPosition.y };
    return item;
}

std::vector<kf::String> filesOf (const StringArray& files)
{
    std::vector<kf::String> out;
    for (auto& f : files) out.emplace_back (f.toStdString());
    return out;
}
} // namespace

std::unique_ptr<JuceView> carrierFor (kf::ui::View& v)
{
    if (dynamic_cast<kf::ui::DropTarget*> (&v) != nullptr || dynamic_cast<kf::ui::FileDropTarget*> (&v) != nullptr)
        return std::make_unique<DropCarrier> (v);
    return std::make_unique<JuceView> (v);
}

bool DropCarrier::isInterestedInDragSource (const SourceDetails& d)
{
    auto* t = dynamic_cast<kf::ui::DropTarget*> (&view);
    return t != nullptr && t->interestedInDrag (itemOf (d));
}
void DropCarrier::itemDragEnter (const SourceDetails& d) { if (auto* t = dynamic_cast<kf::ui::DropTarget*> (&view)) t->dragEnter (itemOf (d)); }
void DropCarrier::itemDragMove (const SourceDetails& d) { if (auto* t = dynamic_cast<kf::ui::DropTarget*> (&view)) t->dragMove (itemOf (d)); }
void DropCarrier::itemDragExit (const SourceDetails& d) { if (auto* t = dynamic_cast<kf::ui::DropTarget*> (&view)) t->dragExit (itemOf (d)); }
void DropCarrier::itemDropped (const SourceDetails& d) { if (auto* t = dynamic_cast<kf::ui::DropTarget*> (&view)) t->dropped (itemOf (d)); }
bool DropCarrier::shouldDrawDragImageWhenOver()
{
    auto* t = dynamic_cast<kf::ui::DropTarget*> (&view);
    return t == nullptr || t->drawDragPictureOver();
}

bool DropCarrier::isInterestedInFileDrag (const StringArray& files)
{
    auto* t = dynamic_cast<kf::ui::FileDropTarget*> (&view);
    return t != nullptr && t->interestedInFiles (filesOf (files));
}
void DropCarrier::fileDragEnter (const StringArray& f, int x, int y) { if (auto* t = dynamic_cast<kf::ui::FileDropTarget*> (&view)) t->fileDragEnter (filesOf (f), { (float) x, (float) y }); }
void DropCarrier::fileDragMove (const StringArray& f, int x, int y) { if (auto* t = dynamic_cast<kf::ui::FileDropTarget*> (&view)) t->fileDragMove (filesOf (f), { (float) x, (float) y }); }
void DropCarrier::fileDragExit (const StringArray& f) { if (auto* t = dynamic_cast<kf::ui::FileDropTarget*> (&view)) t->fileDragExit (filesOf (f)); }
void DropCarrier::filesDropped (const StringArray& f, int x, int y) { if (auto* t = dynamic_cast<kf::ui::FileDropTarget*> (&view)) t->filesDropped (filesOf (f), { (float) x, (float) y }); }

// A drag of a list's rows, JUCE's ListBox's way: their picture at twice the
// size, see-through, carried by JUCE's DragAndDropContainer (until layer 6).
void JuceView::startDrag (const kf::String& description, const std::vector<const kf::ui::View*>& pictured, kf::draw::Point grabbedAt)
{
    auto* dragContainer = DragAndDropContainer::findParentDragContainerFor (this);
    if (dragContainer == nullptr) { jassertfalse; return; }
    std::vector<Component*> rowComps;
    for (auto* v : pictured)
        if (auto* comp = componentOf (*v)) rowComps.push_back (comp);
    Rectangle<int> imageArea;
    for (auto* rowComp : rowComps)
    {
        const auto pos = getLocalPoint (rowComp, Point<int>());
        imageArea = imageArea.getUnion ({ pos.x, pos.y, rowComp->getWidth(), rowComp->getHeight() });
    }
    imageArea = imageArea.getIntersection (getLocalBounds());
    const auto additionalScale = 2.0f;
    const auto listScale = Component::getApproximateScaleFactorForComponent (this) * additionalScale;
    Image snapshot (Image::ARGB, kf::roundToInt ((float) imageArea.getWidth() * listScale), kf::roundToInt ((float) imageArea.getHeight() * listScale), true);
    for (auto* rowComp : rowComps)
    {
        Graphics g (snapshot);
        g.setOrigin ((getLocalPoint (rowComp, Point<int>()) - imageArea.getPosition()) * additionalScale);
        const auto rowScale = Component::getApproximateScaleFactorForComponent (rowComp) * additionalScale;
        if (g.reduceClipRegion (rowComp->getLocalBounds() * rowScale))
        {
            g.beginTransparencyLayer (0.6f);
            g.addTransform (AffineTransform::scale (rowScale));
            rowComp->paintEntireComponent (g, false);
            g.endTransparencyLayer();
        }
    }
    auto p = imageArea.getPosition() - Point<float> (grabbedAt.x, grabbedAt.y).toInt();
    dragContainer->startDragging (String::fromUTF8 (description.toRawUTF8()), this, ScaledImage (snapshot, additionalScale), true, &p);
}

// A drag carrying a picture drawn for it (a clip's chip, 0098), JUCE's way:
// drawn into an image, held `offset` from the pointer.
void JuceView::startDragOf (const kf::String& description, std::shared_ptr<const kf::draw::List> picture, kf::draw::Point size, kf::draw::Point offset)
{
    auto* dragContainer = DragAndDropContainer::findParentDragContainerFor (this);
    if (dragContainer == nullptr || picture == nullptr) return;
    const float scale = Component::getApproximateScaleFactorForComponent (this);
    Image image (Image::ARGB, kf::largest (1, kf::roundToInt (size.x * scale)), kf::largest (1, kf::roundToInt (size.y * scale)), true);
    {
        Graphics g (image);
        g.addTransform (AffineTransform::scale (scale));
        JuceCanvas canvas (g);
        picture->playTo (canvas);
    }
    Point<int> at (kf::roundToInt (offset.x), kf::roundToInt (offset.y));
    dragContainer->startDragging (String::fromUTF8 (description.toRawUTF8()), this, ScaledImage (image, scale), false, &at);
}

// ---- Questions (layer 3) ----

namespace
{
// A panel of Kalibre's own, kept alive by the window that carries it.
struct KeptView { std::shared_ptr<kf::ui::View> view; };
struct HeldView : private KeptView, public JuceView
{
    explicit HeldView (std::shared_ptr<kf::ui::View> v) : KeptView { std::move (v) }, JuceView (*KeptView::view) {}
};

// Lines read through, in a list of a fixed size that scrolls when there are many:
// the window and its buttons stay where they are (the export queue, 0169).
struct LinesList : public Viewport
{
    static constexpr int rowHeight = 22;

    struct Lines : public Component
    {
        StringArray lines;
        void paint (Graphics& g) override
        {
            auto& lf = getLookAndFeel();
            g.setColour (lf.findColour (AlertWindow::textColourId));
            g.setFont (lf.getAlertWindowMessageFont());
            for (int i = 0; i < lines.size(); ++i)
                g.drawText (lines[i], 4, i * rowHeight, getWidth() - 8, rowHeight, Justification::centredLeft, true);
        }
    };

    LinesList (const StringArray& lines, int rows, int width, const juce::String& title)
    {
        auto* l = new Lines();
        l->lines = lines;
        l->setSize (width - getScrollBarThickness(), kf::largest (1, lines.size()) * rowHeight);
        setViewedComponent (l, true);
        setScrollBarsShown (true, false);
        setSize (width, rows * rowHeight);
        setTitle (title);
    }
};

// A list of ticks in a box that scrolls (Give To's tracks: a template's hundreds keep
// the window one size, as the export queue's).
struct TickList : public Viewport
{
    static constexpr int rowHeight = 26;
    std::vector<ToggleButton*> ticks;

    TickList (const kf::ui::Question::Field& f)
    {
        auto* list = new Component();
        int y = 0;
        for (size_t i = 0; i < f.items.size(); ++i)
        {
            auto* b = new ToggleButton (kal::toJuce (f.items[i]));
            b->setToggleState (f.ons[i], dontSendNotification);
            b->setBounds (4, y, f.width - 24, rowHeight);
            list->addAndMakeVisible (b);
            ticks.push_back (b);
            y += rowHeight;
        }
        list->setSize (f.width - getScrollBarThickness(), std::max (rowHeight, y));
        setViewedComponent (list, true);
        setScrollBarsShown (true, false);
        setSize (f.width, f.rows * rowHeight);
        setTitle (kal::toJuce (f.name));
    }
    ~TickList() override
    {
        if (auto* list = getViewedComponent()) list->deleteAllChildren();
    }
};

// JUCE's AlertWindow holding a Kalibre question, and the parts it adds of its own.
struct QuestionWindow : public AlertWindow
{
    explicit QuestionWindow (const kf::ui::Question& q)
        : AlertWindow (kal::toJuce (q.title), kal::toJuce (q.message), MessageBoxIconType::NoIcon), question (q)
    {
        using Kind = kf::ui::Question::Field::Kind;
        for (auto& f : question.fields())
        {
            switch (f.kind)
            {
                case Kind::text: addTextEditor (kal::toJuce (f.name), kal::toJuce (f.text), kal::toJuce (f.label)); break;
                case Kind::choice:
                {
                    StringArray items;
                    for (auto& i : f.items) items.add (kal::toJuce (i));
                    addComboBox (kal::toJuce (f.name), items, kal::toJuce (f.label));
                    getComboBoxComponent (kal::toJuce (f.name))->setSelectedItemIndex (f.chosen, dontSendNotification);
                    break;
                }
                case Kind::tick:
                {
                    auto* b = new ToggleButton (kal::toJuce (f.name));
                    b->setName ({});   // the window would print its name again above it
                    b->setTitle (kal::toJuce (f.name));
                    b->setToggleState (f.on, dontSendNotification);
                    b->setSize (f.width, 24);
                    own (b);
                    break;
                }
                case Kind::view: own (new HeldView (f.view)); break;
                case Kind::words: addTextBlock (kal::toJuce (f.text)); break;
                case Kind::ticks: own (new TickList (f)); break;
                case Kind::lines:
                {
                    StringArray lines;
                    for (auto& l : f.items) lines.add (kal::toJuce (l));
                    own (new LinesList (lines, f.rows, f.width, kal::toJuce (f.name)));
                    break;
                }
            }
        }
        int index = 0;
        for (auto& b : question.buttons())
        {
            const auto key = b.key == kf::ui::Question::Key::returnKey ? KeyPress (KeyPress::returnKey)
                           : b.key == kf::ui::Question::Key::escapeKey ? KeyPress (KeyPress::escapeKey) : KeyPress();
            addButton (kal::toJuce (b.text), b.result, key);
            getButton (index++)->setEnabled (b.enabled);
        }
        question.setCloser ([safe = Component::SafePointer<AlertWindow> (this)] (int r) { if (safe) safe->exitModalState (r); });
    }

    ~QuestionWindow() override
    {
        question.setCloser ({});
        while (getNumCustomComponents() > 0) removeCustomComponent (0);   // JUCE's lists forget them before they go
    }

    // What was typed, chosen and ticked, read from JUCE's fields.
    void readBack()
    {
        using Kind = kf::ui::Question::Field::Kind;
        int ownIndex = 0;
        for (auto& f : question.fields())
        {
            switch (f.kind)
            {
                case Kind::text: f.text = kal::own (getTextEditorContents (kal::toJuce (f.name))); break;
                case Kind::choice: f.chosen = getComboBoxComponent (kal::toJuce (f.name))->getSelectedItemIndex(); break;
                case Kind::tick: f.on = static_cast<ToggleButton*> (owned[ownIndex++])->getToggleState(); break;
                case Kind::view: case Kind::lines: ++ownIndex; break;
                case Kind::words: break;
                case Kind::ticks:
                {
                    auto* list = static_cast<TickList*> (owned[ownIndex++]);
                    for (size_t i = 0; i < list->ticks.size() && i < f.ons.size(); ++i) f.ons[i] = list->ticks[i]->getToggleState();
                    break;
                }
            }
        }
    }

    void own (Component* c) { owned.add (c); addCustomComponent (c); }

    kf::ui::Question question;
    OwnedArray<Component> owned;
};

// Read back before the window goes, then answered.
struct Answering : public ModalComponentManager::Callback
{
    Answering (QuestionWindow& w, Answered a) : window (&w), answer (std::move (a)) {}
    void modalStateFinished (int r) override
    {
        auto* w = static_cast<QuestionWindow*> (window.getComponent());
        if (w == nullptr) { if (answer) answer (r, {}); return; }
        w->readBack();
        const auto answered = w->question;
        if (answer) answer (r, answered);
    }
    Component::SafePointer<Component> window;
    Answered answer;
};

// Kalibre's own question window (0197 layer 6), carried over the main window as
// JUCE's AlertWindow was: laid out for the screen it's on, as JUCE's was.
struct KeptQuestion { std::unique_ptr<kf::ui::QuestionView> asked; };
struct QuestionCarrier : private KeptQuestion, public JuceView
{
    QuestionCarrier (const kf::ui::Question& q, juce::Rectangle<int> screen)
        : KeptQuestion { std::make_unique<kf::ui::QuestionView> (q, (float) screen.getWidth(), (float) screen.getHeight()) },
          JuceView (*KeptQuestion::asked)
    {
        setName (kal::toJuce (q.title));
        setBounds (uikf::toJuce (KeptQuestion::asked->bounds()));
        KeptQuestion::asked->onAnswer = [this] (int r) { exitModalState (r); };
    }
    kf::ui::QuestionView& question() { return *KeptQuestion::asked; }
};

struct AnsweringOwn : public ModalComponentManager::Callback
{
    AnsweringOwn (QuestionCarrier& w, Answered a) : window (&w), answer (std::move (a)) {}
    void modalStateFinished (int r) override
    {
        auto* w = static_cast<QuestionCarrier*> (window.getComponent());
        const auto answered = w != nullptr ? w->question().answered() : kf::ui::Question();
        if (answer) answer (r, answered);
    }
    Component::SafePointer<Component> window;
    Answered answer;
};

juce::Rectangle<int> questionScreen()
{
    if (auto d = kf::ui::mainScreen()) return toJuce (d->usable());
    if (auto* h = ui::host()) return h->getLocalBounds();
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
        const auto r = ui::ownQuestionPlace (Rectangle<int> ((int) std::ceil (b.w), (int) std::ceil (b.h))).value_or (Rectangle<int>());
        OwnSystemWindow::Options o;
        o.title = title;
        o.frame = { (float) r.getX(), (float) r.getY(), b.w, b.h };
        o.resizable = false;
        o.closable = false;
        o.popup = true;   // borderless: nothing to minimise
        return o;
    }

    OwnQuestion (const kf::ui::Question& q, Rectangle<int> screen, Answered a)
        : view (q, (float) screen.getWidth(), (float) screen.getHeight()),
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
        MessageManager::callAsync ([this, r, answered = view.answered()]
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
    if (ui::host() != nullptr || ui::hostView() == nullptr) return false;
    if (! ui::ownQuestionPlace ({ 1, 1 })) return false;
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
    auto* w = new QuestionCarrier (q, questionScreen());
    ui::present (w, new AnsweringOwn (*w, std::move (answer)), true);
    // A field to type in is ready, its words chosen, so typing replaces them (0133).
    if (auto* t = w->question().firstTextBox(); t != nullptr && t->isShowing())
    {
        t->grabKeyboardFocus();
        t->selectAll();
    }
}

kf::ui::QuestionView* askedOnScreen()
{
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    if (! OwnQuestion::open().empty()) return &OwnQuestion::open().back()->view;
   #endif
    auto& desktop = Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto* own = dynamic_cast<QuestionCarrier*> (desktop.getComponent (i))) return &own->question();
    return nullptr;
}

kf::ui::QuestionView* askedIn (juce::Component& host)
{
    for (auto* ch : host.getChildren())
        if (auto* own = dynamic_cast<QuestionCarrier*> (ch)) return &own->question();
    return nullptr;
}

std::unique_ptr<juce::AlertWindow> toJuce (const kf::ui::Question& q)
{
    return std::make_unique<QuestionWindow> (q);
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
          const juce::ScopedValueSetter<bool> svs (ignoring, true);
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
          const juce::ScopedValueSetter<bool> svs (ignoring, true);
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
} // namespace kal::uikf
