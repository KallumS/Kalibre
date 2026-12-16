#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "ToolPicker.h"
#include "DrawJuce.h"
#include "UiJuce.h"

#include <cstring>
#include "OwnTypes.h"
#include "SettingsWindow.h"
#include "Window.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "WindowLinux.h"
#endif

using namespace juce;

namespace kal
{

//==============================================================================
namespace toolicons
{
namespace
{
using tools::Tool;

// Each icon as lines to stroke and shapes to fill, in a 24 x 24 square.
struct Icon { Path stroke, fill; };

Icon iconFor (Tool t)
{
    Icon i;
    auto& s = i.stroke;
    auto& f = i.fill;
    auto poly = [] (Path& p, std::initializer_list<juce::Point<float>> pts)   // JUCE's path: the icons have curves
    {
        bool first = true;
        for (auto pt : pts) { if (first) p.startNewSubPath (pt); else p.lineTo (pt); first = false; }
        p.closeSubPath();
    };
    switch (t)
    {
        case Tool::Select:
            poly (f, { { 6, 2 }, { 6, 19 }, { 10, 15 }, { 13, 21.5f }, { 15.5f, 20.5f }, { 12.5f, 14 }, { 18, 14 } });
            break;
        case Tool::Range:
            s.startNewSubPath (4, 5);  s.lineTo (4, 19);
            s.startNewSubPath (20, 5); s.lineTo (20, 19);
            s.startNewSubPath (5, 12); s.lineTo (19, 12);
            s.startNewSubPath (8, 9);  s.lineTo (5, 12); s.lineTo (8, 15);
            s.startNewSubPath (16, 9); s.lineTo (19, 12); s.lineTo (16, 15);
            break;
        case Tool::Split:
            s.addEllipse (3.5f, 14.5f, 6, 6);
            s.addEllipse (14.5f, 14.5f, 6, 6);
            s.startNewSubPath (8.5f, 15); s.lineTo (17, 3);
            s.startNewSubPath (15.5f, 15); s.lineTo (7, 3);
            break;
        case Tool::Glue:
            f.addRoundedRectangle (2.5f, 9, 13, 8, 2);
            poly (f, { { 15, 10.5f }, { 20.5f, 12.5f }, { 20.5f, 13.5f }, { 15, 15.5f } });
            f.addEllipse (19.5f, 17, 3, 4);
            break;
        case Tool::Erase:
            poly (s, { { 3, 15 }, { 12, 6 }, { 19, 13 }, { 10, 22 } });
            s.startNewSubPath (7, 11); s.lineTo (14, 18);
            s.startNewSubPath (10, 22); s.lineTo (21, 22);
            break;
        case Tool::Zoom:
            s.addEllipse (3.5f, 3.5f, 12, 12);
            s.startNewSubPath (14, 14); s.lineTo (21, 21);
            s.startNewSubPath (6.5f, 9.5f); s.lineTo (12.5f, 9.5f);
            s.startNewSubPath (9.5f, 6.5f); s.lineTo (9.5f, 12.5f);
            break;
        case Tool::Mute:
            s.addRoundedRectangle (3, 3, 18, 18, 3);
            s.startNewSubPath (8, 8);  s.lineTo (16, 16);
            s.startNewSubPath (16, 8); s.lineTo (8, 16);
            break;
        case Tool::Draw:
            poly (s, { { 3.5f, 20.5f }, { 4.5f, 15.5f }, { 16, 4 }, { 20, 8 }, { 8.5f, 19.5f } });
            s.startNewSubPath (13.5f, 6.5f); s.lineTo (17.5f, 10.5f);
            break;
        case Tool::Line:
            s.startNewSubPath (5, 19); s.lineTo (19, 5);
            f.addEllipse (2.5f, 16.5f, 5, 5);
            f.addEllipse (16.5f, 2.5f, 5, 5);
            break;
        case Tool::Run:
            // A line rising through steps, its ends the handles.
            s.startNewSubPath (5, 19); s.lineTo (19, 5);
            f.addRectangle (7, 14.5f, 4, 2.5f);
            f.addRectangle (10.5f, 11, 4, 2.5f);
            f.addRectangle (14, 7.5f, 4, 2.5f);
            f.addEllipse (2.5f, 16.5f, 5, 5);
            f.addEllipse (16.5f, 2.5f, 5, 5);
            break;
        case Tool::Play:
            poly (f, { { 7, 4 }, { 19.5f, 12 }, { 7, 20 } });
            break;
        case Tool::Hand:
            f.addRoundedRectangle (5.5f, 10.5f, 13, 11, 4);
            f.addRoundedRectangle (5.5f, 6, 2.8f, 9, 1.4f);
            f.addRoundedRectangle (9, 3, 2.8f, 12, 1.4f);
            f.addRoundedRectangle (12.5f, 3.5f, 2.8f, 11, 1.4f);
            f.addRoundedRectangle (16, 6, 2.8f, 9, 1.4f);
            s.startNewSubPath (6.5f, 16); s.lineTo (3, 12);
            break;
        case Tool::Drumstick:
            s.startNewSubPath (4, 20); s.lineTo (16.5f, 7.5f);
            f.addEllipse (15, 2.5f, 6, 6);
            s.startNewSubPath (3, 22); s.lineTo (11, 22);
            break;
        case Tool::TimeWarp:
            poly (s, { { 8.5f, 3 }, { 15.5f, 3 }, { 19.5f, 21 }, { 4.5f, 21 } });
            s.startNewSubPath (12, 17); s.lineTo (16.5f, 6);
            f.addEllipse (13, 9, 4, 4);
            break;
    }
    return i;
}

void drawIcon (Graphics& g, const Icon& icon, kf::draw::Rect r, kf::draw::Colour colour, float width)
{
    const auto fit = AffineTransform::scale (r.getWidth() / 24.0f, r.getHeight() / 24.0f).translated (r.getX(), r.getY());
    g.setColour (juceColour (colour));   // JUCE's picture, for the pointer
    g.fillPath (icon.fill, fit);
    g.strokePath (icon.stroke, PathStrokeType (width * r.getWidth() / 24.0f, PathStrokeType::curved, PathStrokeType::rounded), fit);
}
} // namespace

void draw (Pen& g, tools::Tool t, kf::draw::Rect r, kf::draw::Colour colour)
{
    // As drawIcon: the shapes moved into the square, the lines stroked there at the width asked.
    const auto icon = iconFor (t);
    const auto fit = AffineTransform::scale (r.getWidth() / 24.0f, r.getHeight() / 24.0f).translated (r.getX(), r.getY());
    auto fill = icon.fill, stroke = icon.stroke;
    fill.applyTransform (fit);
    stroke.applyTransform (fit);
    g.setColour (colour);
    g.fillPath (fill);
    g.strokePath (stroke, kf::draw::Stroke (1.7f * r.getWidth() / 24.0f, kf::draw::Stroke::Joint::Curved, kf::draw::Stroke::End::Rounded));
}

kf::ui::Cursor cursor (tools::Tool t)
{
    using K = kf::ui::Cursor::Kind;
    if (t == Tool::Select) return K::normal;
    if (t == Tool::Hand) return K::draggingHand;
    if (t == Tool::Range) return K::iBeam;
    // Ink with a light edge, so it shows on the dark ground and on clips; drawn twice the size for sharp screens.
    static std::map<int, kf::ui::Cursor> made;
    if (auto it = made.find ((int) t); it != made.end()) return it->second;
    constexpr int size = 48;
    Image im (Image::ARGB, size, size, true);
    {
        Graphics g (im);
        const auto icon = iconFor (t);
        const auto r = kf::draw::Rect (0, 0, (float) size, (float) size).reduced (3);
        drawIcon (g, icon, r, theme::playhead, 4.2f);
        // The fills' light edge, then the ink on top.
        const auto fit = AffineTransform::scale (r.getWidth() / 24.0f).translated (r.getX(), r.getY());
        g.setColour (juceColour (theme::playhead));
        g.strokePath (icon.fill, PathStrokeType (2.5f), fit);
        drawIcon (g, icon, r, theme::ink, 1.7f);
    }
    // Where it points: a pencil's tip, the lens's middle, the cut.
    kf::draw::Point hot { 12, 12 };
    if (t == Tool::Draw || t == Tool::Line || t == Tool::Run || t == Tool::Drumstick) hot = { 4, 20 };
    else if (t == Tool::Erase) hot = { 5, 17 };
    else if (t == Tool::Zoom) hot = { 9.5f, 9.5f };
    else if (t == Tool::Split) hot = { 12, 9 };
    else if (t == Tool::Glue) hot = { 21, 13 };
    else if (t == Tool::Play) hot = { 7, 4 };
    const float k = (float) (size - 6) / 24.0f;
    auto picture = std::make_shared<kf::ui::Cursor::Picture>();
    picture->width = picture->height = size;
    picture->scale = 2.0f;
    picture->hotX = kf::roundToInt ((3 + hot.x * k) / 2.0f);
    picture->hotY = kf::roundToInt ((3 + hot.y * k) / 2.0f);
    picture->argb.resize ((size_t) size * size);
    {
        const Image::BitmapData d (im, Image::BitmapData::readOnly);
        for (int y = 0; y < size; ++y)
            std::memcpy (picture->argb.data() + (size_t) y * size, d.getLinePointer (y), (size_t) size * 4);
    }
    const kf::ui::Cursor mc (std::move (picture));
    made.emplace ((int) t, mc);
    return mc;
}
} // namespace toolicons

//==============================================================================
ToolBox::ToolBox (Controller& ctl, tools::Area a) : c (ctl), area (a)
{
    for (auto& i : tools::all())
        if (tools::availableIn (i.tool, area)) shown.push_back (i.tool);
    const int rows = ((int) shown.size() + columns() - 1) / columns();
    setSize (theme::px (8) * 2 + columns() * theme::px (76), theme::px (8) + rows * theme::px (58) + helpHeight());
    setWantsKeyboardFocus (true);
    describe (kf::ui::Role::none, "Tools");
}

namespace { ToolBox*& openNow() { static ToolBox* b = nullptr; return b; } }

ToolBox::~ToolBox()
{
    if (openNow() == this) openNow() = nullptr;
}

ToolBox* ToolBox::open() { return openNow(); }

namespace
{
// JUCE's small window for the box (KALIBRE_JUCE_WINDOWS=on): modal, as a menu, closed
// by a click anywhere else; deleted once it's let go.
struct ToolBoxWindow : public uikf::Carried<ToolBox>
{
    ToolBoxWindow (Controller& c, tools::Area area) : Carried (c, area)
    {
        get().closeWindow = [this] { if (isCurrentlyModal()) exitModalState (0); else delete this; };
    }
    void inputAttemptWhenModal() override { get().closeWindow(); }
};

#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#elif KF_HAS_OWN_WINDOW_LINUX
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

#if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
// Kalibre's own (0197 layer 7): the box in a pop-up window, taking all the input
// while it's open as JUCE's modal one did (kf::ui::Window::setPopup); gone a
// moment after it's closed (it's closed from inside the box).
struct OwnToolBox
{
    static OwnSystemWindow::Options options (kf::draw::IntRect r)
    {
        OwnSystemWindow::Options o;
        o.title = "Tools";
        o.frame = { (float) r.getX(), (float) r.getY(), (float) r.getWidth(), (float) r.getHeight() };
        o.resizable = false;
        o.closable = false;
        o.popup = true;
        return o;
    }
    OwnToolBox (Controller& c, tools::Area area, kf::draw::IntRect r) : box (c, area), window (box, options (r))
    {
        box.closeWindow = [this]
        {
            if (closing) return;
            closing = true;
            if (kf::ui::Window::popup() == &window.window()) kf::ui::Window::setPopup (nullptr, {});
            window.hide();
            MessageManager::callAsync ([this] { delete this; });
        };
        window.window().keysLeft = [this] (const kf::ui::Key& k) { return box.keyPressed (k); };
    }
    ToolBox box;
    OwnSystemWindow window;
    bool closing = false;
};
#endif
} // namespace

void ToolBox::show (Controller& c, tools::Area area, kf::draw::IntPoint screen)
{
    // Its top left a little up and left of the pointer, inside the screen.
    const ToolBox measure (c, area);
    auto r = kf::draw::IntRect (measure.getWidth(), measure.getHeight()).withPosition (screen.translated (-theme::px (24), -theme::px (20)));
    if (auto* d = Desktop::getInstance().getDisplays().getDisplayForPoint (uikf::toJuce (screen.toFloat())))   // JUCE's screens
        r = r.constrainedWithin (uikf::toKfInt (d->userBounds.toNearestInt()));
   #if KF_MAC || KF_WINDOWS || KF_HAS_OWN_WINDOW_LINUX
    if (! SettingsWindow::juceWindows())
    {
        auto* own = new OwnToolBox (c, area, r);
       #if KF_HAS_OWN_WINDOW_LINUX && ! KF_MAC && ! KF_WINDOWS
        if (! own->window.isConnected()) delete own;
        else
       #endif
        {
            if (auto* before = openNow()) before->close();
            openNow() = &own->box;
            kf::ui::Window::setPopup (&own->window.window(), [own] { own->box.close(); });
            own->window.show (true);
            own->box.grabKeyboardFocus();
            return;
        }
    }
   #endif
    auto* box = new ToolBoxWindow (c, area);
    openNow() = &box->get();
    box->setBounds (uikf::toJuce (r));   // JUCE's window (KALIBRE_JUCE_WINDOWS)
    box->addToDesktop (ComponentPeer::windowIsTemporary | ComponentPeer::windowHasDropShadow);
    box->setVisible (true);
    box->enterModalState (true, nullptr, true);
    box->get().grabKeyboardFocus();
}

kf::draw::IntRect ToolBox::cellBounds (int i) const
{
    const int w = theme::px (76), h = theme::px (58);
    return { theme::px (8) + (i % columns()) * w, theme::px (8) + (i / columns()) * h, w, h };
}

int ToolBox::cellAt (kf::draw::IntPoint p) const
{
    for (int i = 0; i < (int) shown.size(); ++i)
        if (cellBounds (i).contains (p)) return i;
    return -1;
}

void ToolBox::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    const auto& state = area == tools::Area::Arrange ? c.arrangeTool : c.rollTool;
    g.fillAll (theme::raised);
    g.setColour (theme::rule);
    g.drawRect (uikf::area (*this), 1);
    for (int i = 0; i < (int) shown.size(); ++i)
    {
        const auto tool = shown[(size_t) i];
        const auto& info = tools::info (tool);
        const auto cell = cellBounds (i).reduced (theme::px (2)).toFloat();
        const bool on = state.tool == tool;
        // The tool in use is lit; the one under the pointer raised.
        if (on) { g.setColour (theme::accent); g.fillRoundedRectangle (cell, theme::cornerRadius); }
        else if (i == hovered) { g.setColour (theme::rule); g.fillRoundedRectangle (cell, theme::cornerRadius); }
        const auto ink = on ? theme::ink : theme::text;
        const float icon = (float) theme::px (22);
        toolicons::draw (g, tool, kf::draw::Rect (cell.getCentreX() - icon / 2, cell.getY() + (float) theme::px (6), icon, icon), ink);
        kf::String name (info.name);
        if (! info.modes.empty()) name << ui::u8 (" \xe2\x96\xbe");
        g.setColour (ink);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (toJuce (name), cell.withTop (cell.getY() + (float) theme::px (32)).toNearestInt(), kf::draw::centredTop, true);
    }
    // What the tool under the pointer does (or the one in use), and its mode.
    const auto tool = hovered >= 0 ? shown[(size_t) hovered] : state.tool;
    const auto& info = tools::info (tool);
    kf::String help (info.help);
    if (! info.modes.empty())
    {
        const auto& mode = info.modes[(size_t) state.modeOf (tool)];
        help = kf::String (mode.name) + ": " + kf::String (mode.help);
        if (tool == state.tool) help << " Click it again for its other modes.";
        else if (hovered >= 0) help = kf::String (info.help) + " Right-click for its modes.";
    }
    auto text = uikf::area (*this).removeFromBottom (helpHeight()).reduced (theme::px (10), theme::px (4));
    g.setColour (theme::rule);
    g.fillRect (text.getX(), text.getY() - theme::px (2), text.getWidth(), 1);
    g.setColour (theme::textOnRaised);
    g.setFont (theme::font (theme::smallPoints));
    g.drawFittedText (toJuce (help), text, kf::draw::centredLeft, 2, 1.0f);
}

void ToolBox::mouseMove (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    const int now = cellAt (e.getPosition());
    if (now != hovered) { hovered = now; repaint(); }
}

void ToolBox::mouseExit (const kf::ui::Mouse&) { hovered = -1; repaint(); }

void ToolBox::mouseUp (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    const int i = cellAt (e.getPosition());
    if (i < 0) return;
    const auto tool = shown[(size_t) i];
    const auto& state = area == tools::Area::Arrange ? c.arrangeTool : c.rollTool;
    const bool hasModes = ! tools::info (tool).modes.empty();
    if (hasModes && (e.mods.isPopupMenu() || state.tool == tool)) modesMenu (tool);
    else pick (tool);
}

bool ToolBox::keyPressed (const kf::ui::Key& k)
{
    if (k == kf::ui::Key (kf::ui::Key::escape)) { close(); return true; }
    return false;
}

void ToolBox::pick (tools::Tool t, std::optional<int> mode)
{
    c.chooseTool (area, t, mode);
    close();
}

void ToolBox::modesMenu (tools::Tool t)
{
    const auto& info = tools::info (t);
    const auto& state = area == tools::Area::Arrange ? c.arrangeTool : c.rollTool;
    kf::ui::Menu m;
    m.addSectionHeader (info.name);
    for (int i = 0; i < (int) info.modes.size(); ++i)
        m.addItem (i + 1, info.modes[(size_t) i].name, true, state.tool == t && state.modeOf (t) == i);
    // Beside the tool's cell, on the screen (the box's window is where it is).
    auto cell = cellBounds ((int) (std::find (shown.begin(), shown.end(), t) - shown.begin()));
    if (auto* on = uikf::componentOf (*this)) cell = uikf::toKfInt (on->localAreaToGlobal (uikf::toJuce (cell)));   // where JUCE's window has it
    std::weak_ptr<bool> self (alive);
    uikf::showAt (m, cell, [this, self, t] (int r)
    {
        if (self.expired()) return;
        if (r > 0) pick (t, r - 1);
    });
}

void ToolBox::close()
{
    if (closeWindow) closeWindow();
}

} // namespace kal
