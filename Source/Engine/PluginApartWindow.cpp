// A plug-in's own window when it plays apart: see PluginApartWindow.h (0192, layer 3).
#include "Maths.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "PluginApartWindow.h"
#include "Window.h"
#include "OwnTypes.h"
#include "Editors.h"
#include "PluginApart.h"
#include "PluginClip.h"
#include "PluginPictures.h"
#include "UiJuce.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#else
 #include "WindowLinux.h"
#endif


namespace kal::apartwindow
{
using namespace juce;

//==============================================================================
// Kalibre's side.
namespace
{
struct Placement
{
    bool visible = false;
    Rectangle<int> onScreen;
    Point<int> offset;
    float scale = 1.0f;
    int64_t owner = 0;
    uint32_t raise = 0;
    bool operator== (const Placement& o) const
    {
        return visible == o.visible && onScreen == o.onScreen && offset == o.offset && scale == o.scale && owner == o.owner && raise == o.raise;
    }
};

class Editor final : public PluginApartEditor, private kf::Timer
{
public:
    Editor (DeviceInstance& holder, PluginApart& p, wire::Window& w, const std::string& opened) : PluginApartEditor (holder), stand (p), win (w)
    {
        kf::MemoryInputStream in (opened, false);
        const int width = in.readInt(), height = in.readInt();
        const bool resizable = in.readBool();
        if (in.readBool())
        {
            // At least 1: a VST3's window leaves its least at 0 (its own checks are in its helper).
            const int minW = kf::largest (1, in.readInt()), minH = kf::largest (1, in.readInt());
            const int maxW = kf::largest (minW, in.readInt()), maxH = kf::largest (minH, in.readInt());
            limits.setSizeLimits (minW, minH, maxW, maxH);
            limits.setFixedAspectRatio (in.readDouble());
            setConstrainer (&limits);
        }
        setResizable (resizable, false);
        setOpaque (false);
        taking = true;
        setSize (kf::largest (1, width), kf::largest (1, height));
        taking = false;
        resizesSeen = win.resized.load (std::memory_order_acquire);
        keysSeen = win.keysWritten.load (std::memory_order_acquire);
        swipesSeen = win.swipesWritten.load (std::memory_order_acquire);
        Desktop::getInstance().addGlobalMouseListener (&clicks);
        startTimerHz (60);
    }

    ~Editor() override
    {
        stopTimer();
        Desktop::getInstance().removeGlobalMouseListener (&clicks);
        write ({});
        std::string nothing, answer;
        stand.control ((uint32_t) wire::Op::CloseWindow, nothing, answer, 10'000'000);
    }

    void showIn (Component* a, Point<int> o, float s) override
    {
        given = true;
        area = a;
        offset = o;
        shownScale = s;
        place();
    }

    // The rack asking a plug-in that can be resized for a size: the plug-in's answer is the size taken.
    void resized() override
    {
        if (taking || stand.hasGone()) return;
        kf::MemoryOutputStream o;
        o.writeInt (getWidth());
        o.writeInt (getHeight());
        std::string answer;
        if (stand.control ((uint32_t) wire::Op::SetWindowSize, o.bytes(), answer, 5'000'000)) take (answer);
    }

    void setScaleFactor (float s) override
    {
        kf::MemoryOutputStream o;
        o.writeFloat (s);
        std::string answer;
        if (stand.control ((uint32_t) wire::Op::SetWindowScale, o.bytes(), answer, 5'000'000)) take (answer);
    }

    // Nothing painted: the plug-in's window is over this, nothing of Kalibre's shows through.

    Image picture() override
    {
        std::string nothing, png;
        if (! stand.control ((uint32_t) wire::Op::WindowPicture, nothing, png, 10'000'000)) return {};
        return ImageFileFormat::loadFrom (png.data(), png.size());
    }

    bool dropFile (const File& file, Point<float> where, String& said) override
    {
        kf::MemoryOutputStream o;
        o.writeString (file.getFullPathName());
        o.writeFloat (where.x);
        o.writeFloat (where.y);
        std::string answer;
        const bool ok = stand.control ((uint32_t) wire::Op::DropFile, o.bytes(), answer, 30'000'000);
        kf::MemoryInputStream in (answer, false);
        said = in.isExhausted() ? String() : toJuce (in.readString());
        if (! ok && said.isEmpty()) said = "its helper didn't answer";
        return ok;
    }

private:
    void take (const std::string& answer)
    {
        kf::MemoryInputStream in (answer, false);
        const int w = in.readInt(), h = in.readInt();
        if (w <= 0 || h <= 0 || (w == getWidth() && h == getHeight())) return;
        taking = true;
        setSize (w, h);
        taking = false;
    }

    void timerCallback() override
    {
        place();
        if (const auto r = win.resized.load (std::memory_order_acquire); r != resizesSeen)
        {
            resizesSeen = r;
            const int w = win.naturalWidth.load(), h = win.naturalHeight.load();
            if (w > 0 && h > 0 && (w != getWidth() || h != getHeight()))
            {
                taking = true;
                setSize (w, h);   // the rack hears it as a plug-in resizing itself, and fits it again
                taking = false;
            }
        }
        passKeysOn();
        passSwipesOn();
    }

    // Where it's shown: the rack's clip (JUCE's, given), else where this is: carried by
    // JUCE (nullptr then), or in a window of Kalibre's own (ownWindow).
    Component* shownArea() const { return given ? area.getComponent() : uikf::componentOf (*this); }
    kf::ui::Window* ownWindow() const { return given ? nullptr : kf::ui::Window::holding (*this); }

    void place()
    {
        Placement now;
        if (auto* own = ownWindow())
        {
            auto* system = own->getSystem();
            void* native = system != nullptr ? system->nativeParent() : nullptr;
            const bool front = native != nullptr && Process::isForegroundProcess() && own->isActive();
            if (front && ! wasFront) ++raises;
            wasFront = front;
            if (native != nullptr && isShowing() && system->onScreen() && onShownSpace (native) && ! stand.hasGone())
            {
                // The part that shows (the rack's clip cuts it) and how much it's shrunk, as
                // the rack's JUCE clip said (0199 layer 7, piece 6).
                const auto s = own->shownOf (*this);
                const auto o = system->screenOrigin();
                now.onScreen = Rectangle<float> (o.x + s.part.x, o.y + s.part.y, s.part.w, s.part.h).toNearestInt();
                now.visible = ! now.onScreen.isEmpty();
                now.offset = { kf::roundToInt (s.area.x - s.part.x), kf::roundToInt (s.area.y - s.part.y) };
                now.scale = s.scale;
                now.owner = ownerOf (native);
            }
            now.raise = raises;
            write (now);
            return;
        }
        auto* a = shownArea();
        auto* top = a != nullptr ? a->getTopLevelComponent() : nullptr;
        auto* peer = top != nullptr ? top->getPeer() : nullptr;
        const bool front = peer != nullptr && Process::isForegroundProcess() && peer->isFocused();
        if (front && ! wasFront) ++raises;
        wasFront = front;
        if (peer != nullptr && a->isShowing() && ! peer->isMinimised() && onShownSpace (peer->getNativeHandle()) && ! stand.hasGone())
        {
            now.onScreen = a->getScreenBounds();
            now.visible = ! now.onScreen.isEmpty();
            now.offset = given ? offset : Point<int>();
            now.scale = given ? shownScale : 1.0f;
            now.owner = ownerOf (peer->getNativeHandle());
        }
        now.raise = raises;
        write (now);
    }

    // Written between two bumps of `placed`, so the helper never reads half of it.
    void write (const Placement& now)
    {
        if (now == last) return;
        last = now;
        const auto n = win.placed.load (std::memory_order_relaxed);
        win.placed.store (n + 1, std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_release);
        win.visible.store (now.visible ? 1 : 0, std::memory_order_relaxed);
        win.x.store (now.onScreen.getX(), std::memory_order_relaxed);
        win.y.store (now.onScreen.getY(), std::memory_order_relaxed);
        win.width.store (now.onScreen.getWidth(), std::memory_order_relaxed);
        win.height.store (now.onScreen.getHeight(), std::memory_order_relaxed);
        win.offsetX.store (now.offset.x, std::memory_order_relaxed);
        win.offsetY.store (now.offset.y, std::memory_order_relaxed);
        win.scale.store (now.scale, std::memory_order_relaxed);
        win.owner.store (now.owner, std::memory_order_relaxed);
        win.raise.store (now.raise, std::memory_order_relaxed);
        win.placed.store (n + 2, std::memory_order_release);
    }

    // Sideways swipes over it, given to the watch that holds it (the rack), as in Kalibre's window.
    void passSwipesOn()
    {
        win.swipesWanted.store (swipeWatched (*this) ? 1 : 0, std::memory_order_relaxed);
        const auto n = win.swipesWritten.load (std::memory_order_acquire);
        if (n - swipesSeen > (uint32_t) wire::Window::maxKeys) swipesSeen = n - (uint32_t) wire::Window::maxKeys;
        for (; swipesSeen != n; ++swipesSeen)
            swipedOver (*this, win.swipes[swipesSeen % (uint32_t) wire::Window::maxKeys]);
    }

    // Keys the plug-in didn't use, as if typed in Kalibre's window.
    void passKeysOn()
    {
        const auto n = win.keysWritten.load (std::memory_order_acquire);
        if (n - keysSeen > (uint32_t) wire::Window::maxKeys) keysSeen = n - (uint32_t) wire::Window::maxKeys;
        while (keysSeen != n)
        {
            const auto k = win.keys[keysSeen % (uint32_t) wire::Window::maxKeys];
            ++keysSeen;
            const kf::ui::Key key (k.code, kf::ui::Modifiers (k.modifiers), (char32_t) k.character);   // Kalibre's, as the helper's window had it
            if (auto* own = ownWindow()) { own->key (key); continue; }
            auto* a = shownArea();
            if (auto* top = a != nullptr ? a->getTopLevelComponent() : nullptr)
                if (auto* peer = top->getPeer())
                    peer->handleKeyPress (uikf::toJuce (key));
        }
    }

    // A click anywhere in Kalibre brings its window forward, over the helper's: it goes back over.
    struct Clicks : MouseListener
    {
        explicit Clicks (Editor& e) : owner (e) {}
        void mouseDown (const MouseEvent&) override { ++owner.raises; }
        Editor& owner;
    };

    PluginApart& stand;
    wire::Window& win;
    kf::ui::BoundsConstrainer limits;
    Component::SafePointer<Component> area;
    bool given = false, taking = false, wasFront = false;
    Point<int> offset;
    float shownScale = 1.0f;
    uint32_t raises = 0, resizesSeen = 0, keysSeen = 0, swipesSeen = 0;
    Placement last;
    Clicks clicks { *this };
};
} // namespace

DevicePanel* makeEditor (DeviceInstance& holder, PluginApart& p, wire::Window& w, const std::string& opened) { return new Editor (holder, p, w, opened); }

//==============================================================================
// The helper's side.
namespace
{
#if KF_MAC
using OwnSystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using OwnSystemWindow = kf::ui::WindowsWindow;
#else
using OwnSystemWindow = kf::ui::LinuxWindow;
#endif

// What the plug-in's window sits in, the helper's window's view of Kalibre's own (0199
// layer 7, piece 6). Keys it doesn't use come up to here, and go to Kalibre.
class Overlay final : public kf::ui::View
{
public:
    explicit Overlay (wire::Window& w) : win (w) { describe (kf::ui::Role::none, {}); }
    bool keyPressed (const kf::ui::Key& k) override
    {
        const auto n = win.keysWritten.load (std::memory_order_relaxed);
        auto& slot = win.keys[n % (uint32_t) wire::Window::maxKeys];
        slot.code = k.code();
        slot.modifiers = k.modifiers().flags;
        slot.character = (uint32_t) k.character();
        win.keysWritten.store (n + 1, std::memory_order_release);
        return true;
    }

    // A sideways swipe, for Kalibre (the Mac's are watched as Kalibre's are, in Shown). True: Kalibre took it.
    bool swiped (float px)
    {
        if (win.swipesWanted.load (std::memory_order_relaxed) == 0) return false;
        const auto n = win.swipesWritten.load (std::memory_order_relaxed);
        win.swipes[n % (uint32_t) wire::Window::maxKeys] = px;
        win.swipesWritten.store (n + 1, std::memory_order_release);
        return true;
    }

   #if ! KF_MAC
    // Off the Mac a wheel or trackpad the plug-in didn't use comes up to here (as in Kalibre's window).
    void mouseWheel (const kf::ui::Mouse& m, const kf::ui::Wheel& w) override
    {
        if (std::abs (w.deltaX) > std::abs (w.deltaY) && swiped (w.deltaX * 256.0f)) return;
        kf::ui::View::mouseWheel (m, w);
    }
   #endif

private:
    wire::Window& win;
};

// The helper's window: bare (no frame, not in the taskbar, a panel on the Mac that
// doesn't make the helper the active app), placed and owned as Kalibre says.
OwnSystemWindow::Options bareWindow()
{
    OwnSystemWindow::Options o;
    o.title = "Plug-in";
    o.frame = { 0, 0, 16, 16 };
    o.resizable = false;
    o.closable = false;
    o.bare = true;
    return o;
}

class Shown final : public Host, private kf::Timer, private ComponentListener, private kf::ui::View::Watcher
{
public:
    // A device's own panel, held straight in the window.
    Shown (DeviceInstance& d, wire::Window& w) : win (w), overlay (w)
    {
        start();
        // Opened once it has a window to measure (the Mac: HeartCore, DeviceRack.cpp).
        panel.reset (editors::open (d));
        shown = panel.get();
        panel->setBounds (kf::draw::Rect { 0, 0, (float) panel->getWidth(), (float) panel->getHeight() });
        panel->addWatcher (this);
        opened();
    }
    // Another window (the tests' JUCE editor, until piece 8): JUCE's part in the window, not shrunk.
    Shown (std::function<juce::Component*()> opener, wire::Window& w) : win (w), overlay (w)
    {
        start();
        other.reset (opener());
        other->addComponentListener (this);
        other->setVisible (true);
        part = std::make_unique<uikf::Foreign> (*other);
        shown = part.get();
        shown->setBounds (kf::draw::Rect { 0, 0, (float) other->getWidth(), (float) other->getHeight() });
        opened();
    }

    ~Shown() override
    {
        stopTimer();
        win.open.store (0, std::memory_order_release);
        win.shownVisible.store (0);
        if (auto* p = devicePanel()) p->removeWatcher (this);
        if (other != nullptr) other->removeComponentListener (this);
        // Closed while it's still in its window, as VST3 asks (0186).
        if (part != nullptr) part->forget();
        other.reset();
        if (part != nullptr) overlay.remove (*part);
        part.reset();
        panel.reset();   // a panel takes itself out of the window as it goes
        window.hide();
    }

    void writeOpened (kf::OutputStream& o) override
    {
        o.writeInt (width());
        o.writeInt (height());
        auto* p = devicePanel();
        o.writeBool (p != nullptr ? p->isResizable() : editors::isResizable (*other));
        const auto k = p != nullptr ? editors::limitsOf (*p) : editors::limitsOf (*other);
        o.writeBool (k.has_value());
        if (k)
        {
            o.writeInt (k->minWidth);
            o.writeInt (k->minHeight);
            o.writeInt (k->maxWidth);
            o.writeInt (k->maxHeight);
            o.writeDouble (k->aspect);
        }
    }

    void resize (int w, int h, kf::OutputStream& o) override
    {
        applying = true;
        kf::draw::IntRect want (0, 0, kf::largest (1, w), kf::largest (1, h));
        if (auto* p = devicePanel())
        {
            editors::checkSize (*p, want);
            p->setBounds (want.withZeroOrigin());
        }
        else
        {
            editors::checkSize (*other, want);
            other->setBounds (0, 0, want.getWidth(), want.getHeight());
            shown->setBounds (kf::draw::Rect { 0, 0, (float) other->getWidth(), (float) other->getHeight() });
        }
        applying = false;
        o.writeInt (width());
        o.writeInt (height());
    }

    void scale (float s, kf::OutputStream& o) override
    {
        applying = true;
        if (auto* p = devicePanel()) p->setScaleFactor (s);
        else editors::setScaleFactor (*other, s);
        applying = false;
        o.writeInt (width());
        o.writeInt (height());
    }

    DevicePanel* panelShown() override { return devicePanel(); }

    // What's on the screen in its window: the plug-in's view as shown, cut and shrunk.
    void picture (kf::OutputStream& o) override
    {
        const auto img = pictures::grab (overlay);
        juce::MemoryOutputStream png;   // JUCE's PNG writer wants JUCE's stream
        if (img.isValid() && PNGImageFormat().writeImageToStream (img, png)) o.write (png.getData(), png.getDataSize());
    }

private:
    void start()
    {
       #if KF_MAC
        // Sideways swipes over the plug-in, seen here as Kalibre sees them over its own window.
        swipes = watchNativeSwipes ([this]() -> std::optional<SwipeArea>
                                    {
                                        if (! window.isVisible()) return std::nullopt;
                                        return SwipeArea { window.nativeParent(), { 0.0f, 0.0f, overlay.bounds().w, overlay.bounds().h } };
                                    },
                                    [this] (float px) { return overlay.swiped (px); });
       #endif
    }

    void opened()
    {
        overlay.add (*shown);
        win.naturalWidth.store (width());
        win.naturalHeight.store (height());
        win.shownVisible.store (0);
        win.open.store (1, std::memory_order_release);
        seen = win.placed.load (std::memory_order_acquire) - 2;   // whatever Kalibre has written is read on the first tick
        startTimerHz (60);
    }

    DevicePanel* devicePanel() const { return panel.get(); }
    int width() const { if (auto* p = devicePanel()) return p->getWidth(); return other != nullptr ? other->getWidth() : 0; }
    int height() const { if (auto* p = devicePanel()) return p->getHeight(); return other != nullptr ? other->getHeight() : 0; }

    // The plug-in resized itself: Kalibre's told its new size.
    void sizeChanged()
    {
        if (applying) return;
        win.naturalWidth.store (width());
        win.naturalHeight.store (height());
        win.resized.fetch_add (1, std::memory_order_release);
    }
    void componentMovedOrResized (Component& c, bool, bool wasResized) override
    {
        if (&c != other.get() || ! wasResized) return;
        shown->setBounds (kf::draw::Rect { 0, 0, (float) other->getWidth(), (float) other->getHeight() });
        sizeChanged();
    }
    void viewMovedOrResized (kf::ui::View& v, bool, bool wasResized) override
    {
        if (&v == devicePanel() && wasResized) sizeChanged();
    }

    void timerCallback() override
    {
        const auto first = win.placed.load (std::memory_order_acquire);
        if (first == seen || (first & 1) != 0) return;
        const bool visible = win.visible.load (std::memory_order_relaxed) != 0;
        const Rectangle<int> onScreen (win.x.load (std::memory_order_relaxed), win.y.load (std::memory_order_relaxed),
                                       win.width.load (std::memory_order_relaxed), win.height.load (std::memory_order_relaxed));
        const Point<int> offset (win.offsetX.load (std::memory_order_relaxed), win.offsetY.load (std::memory_order_relaxed));
        const float s = win.scale.load (std::memory_order_relaxed);
        const int64_t owner = win.owner.load (std::memory_order_relaxed);
        const uint32_t raise = win.raise.load (std::memory_order_relaxed);
        std::atomic_thread_fence (std::memory_order_acquire);
        if (win.placed.load (std::memory_order_relaxed) != first) return;   // written again meanwhile: next tick
        seen = first;
        show (visible && ! onScreen.isEmpty(), onScreen, offset, s, owner, raise);
        win.shownVisible.store (visible && ! onScreen.isEmpty() ? 1 : 0);
        win.shownX.store (onScreen.getX());
        win.shownY.store (onScreen.getY());
        win.shownWidth.store (onScreen.getWidth());
        win.shownHeight.store (onScreen.getHeight());
        win.shown.store (first, std::memory_order_release);
    }

    void show (bool visible, Rectangle<int> onScreen, Point<int> offset, float s, int64_t owner, uint32_t raise)
    {
        const bool raising = raise != raisedFor || owner != ownerNow;
        raisedFor = raise;
        if (visible)
        {
            // The window is the part that shows; the plug-in's window in it placed and shrunk as in Kalibre.
            overlay.setBounds (kf::draw::Rect { 0, 0, (float) onScreen.getWidth(), (float) onScreen.getHeight() });
            window.window().setSize ((float) onScreen.getWidth(), (float) onScreen.getHeight());
            shown->setTransform (kf::draw::Transform::scaled (s > 0.01f ? s : 1.0f).translated ((float) offset.x, (float) offset.y));
           #if KF_MAC
            placePanel (window.nsWindow(), onScreen, owner, true, raising);
           #else
            window.setFrame ({ (float) onScreen.getX(), (float) onScreen.getY(), (float) onScreen.getWidth(), (float) onScreen.getHeight() });
            if (owner != ownerNow) setOwner (window.nativeParent(), owner);
            if (raising || ! window.isVisible()) window.show (false);
           #endif
        }
        else
        {
           #if KF_MAC
            placePanel (window.nsWindow(), onScreen, owner, false, false);
           #else
            window.hide();
           #endif
        }
        ownerNow = owner;
    }

    wire::Window& win;
    Overlay overlay;
    OwnSystemWindow window { overlay, bareWindow() };   // after the view it shows
    std::shared_ptr<void> swipes;
    editors::Owned panel;                     // the device's panel
    editors::AnyOwned other;                  // or JUCE's hosting's editor (the tests')
    std::unique_ptr<uikf::Foreign> part;      // its JUCE part
    kf::ui::View* shown = nullptr;            // whichever
    bool applying = false;
    uint32_t seen = 0, raisedFor = 0;
    int64_t ownerNow = 0;
};
} // namespace

std::unique_ptr<Host> Host::open (DeviceInstance& d, wire::Window& w)
{
    return std::make_unique<Shown> (d, w);   // its own panel, held straight in the helper's window
}
std::unique_ptr<Host> Host::open (std::function<juce::Component*()> opener, wire::Window& w)
{
    return std::make_unique<Shown> (std::move (opener), w);   // the tests' JUCE editor, JUCE's hosting
}

} // namespace kal::apartwindow

//==============================================================================
// Each system's own: the Mac's are in PluginApartWindowMac.mm. The system's
// headers only here, after everything else: <windows.h> has a Rectangle of its own.
#if KF_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#elif KF_LINUX
 #include <X11/Xlib.h>
 #include <X11/Xutil.h>
#endif

namespace kal::apartwindow
{
#if ! KF_MAC
int64_t ownerOf (void* native) { return (int64_t) (intptr_t) native; }
bool onShownSpace (void*) { return true; }

void setOwner (void* native, int64_t owner)
{
   #if KF_WINDOWS
    // An owned window: always over its owner, hidden with it when it's minimised.
    SetWindowLongPtrW ((HWND) native, GWLP_HWNDPARENT, (LONG_PTR) owner);
   #elif KF_LINUX
    static Display* display = XOpenDisplay (nullptr);
    if (display == nullptr || native == nullptr) return;
    keepXErrorsQuiet();
    XSetTransientForHint (display, (::Window) (uintptr_t) native, (::Window) owner);
    XFlush (display);
   #else
    kf::ignoreUnused (native, owner);
   #endif
}
#endif
} // namespace kal::apartwindow
