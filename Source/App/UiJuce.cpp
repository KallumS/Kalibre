#include "UiJuce.h"
#include "OwnTypes.h"

#include <cstring>
#include <map>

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
      x (roundToInt (m.position.x)), y (roundToInt (m.position.y)), mods (toJuce (m.mods)), pressure (m.pressure)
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
struct JuceView::ForeignPeer : kf::ui::Peer
{
    explicit ForeignPeer (Foreign& f) : view (f) { view.setPeer (this); }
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

JuceView::JuceView (kf::ui::View& v) : view (v)
{
    view.setPeer (this);
    placing = true;
    setBounds (toJuce (view.bounds()));
    placing = false;
    Component::setVisible (view.isVisible());
    flagsChanged();
    described();
    framesWanted();
    cursorChanged();
    for (int i = 0; i < (int) view.children().size(); ++i) childAdded (*view.children()[(size_t) i], i);
}

JuceView::~JuceView()
{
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

bool JuceView::hitTest (int x, int y) { return view.hitTest ({ (float) x, (float) y }); }

void JuceView::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    view.mouseWheel (toKf (e), toKf (w));
}

std::unique_ptr<AccessibilityHandler> JuceView::createAccessibilityHandler()
{
    using R = kf::ui::Role;
    const auto r = view.role();
    AccessibilityActions actions;
    if (r == R::button || r == R::toggle || r == R::radio || r == R::menuItem || r == R::listItem || r == R::treeItem)
        actions.addAction (AccessibilityActionType::press, [this] { view.activate(); });
    return std::make_unique<AccessibilityHandler> (*this, toJuce (r), std::move (actions));
}

void JuceView::placed()
{
    if (placing) return;
    placing = true;
    setBounds (toJuce (view.bounds()));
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
    auto carrier = std::make_unique<JuceView> (child);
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

bool ownMenus()
{
    static const bool on = SystemStats::getEnvironmentVariable ("KALIBRE_OWN_MENUS", {}) == "on";
    return on;
}

#if JUCE_MAC
// MenusMac.mm: the Mac's own menu, at a place on the screen (in JUCE's points), or at the pointer.
void showMacMenu (const kf::ui::Menu&, std::optional<Rectangle<int>> screenArea, Answer);
#endif

namespace
{
void showJuce (const kf::ui::Menu& menu, PopupMenu::Options options, Answer answer)
{
    toJuce (menu).showMenuAsync (options, [answer = std::move (answer)] (int r) { if (answer) answer (r); });
}

bool shownOwn (const kf::ui::Menu& menu, std::optional<Rectangle<int>> screenArea, Answer& answer)
{
   #if JUCE_MAC
    if (ownMenus()) { showMacMenu (menu, screenArea, std::move (answer)); return true; }
   #else
    (void) menu; (void) screenArea; (void) answer;
   #endif
    return false;
}
} // namespace

void show (const kf::ui::Menu& menu, Answer answer)
{
    if (! shownOwn (menu, std::nullopt, answer)) showJuce (menu, PopupMenu::Options(), std::move (answer));
}

void show (const kf::ui::Menu& menu, Component* beside, Answer answer)
{
    if (beside == nullptr) { show (menu, std::move (answer)); return; }
    if (! shownOwn (menu, beside->getScreenBounds(), answer))
        showJuce (menu, PopupMenu::Options().withTargetComponent (beside), std::move (answer));
}

void show (const kf::ui::Menu& menu, const kf::ui::View* beside, Answer answer)
{
    show (menu, beside != nullptr ? componentOf (*beside) : nullptr, std::move (answer));
}

void showAt (const kf::ui::Menu& menu, Rectangle<int> screenArea, Answer answer)
{
    if (! shownOwn (menu, screenArea, answer))
        showJuce (menu, PopupMenu::Options().withTargetScreenArea (screenArea), std::move (answer));
}

void showAtPointer (const kf::ui::Menu& menu, Component* over, Answer answer)
{
    if (over == nullptr) { show (menu, std::move (answer)); return; }
    if (! shownOwn (menu, std::nullopt, answer))
        showJuce (menu, PopupMenu::Options().withTargetComponent (over).withMousePosition(), std::move (answer));
}
} // namespace kal::uikf
