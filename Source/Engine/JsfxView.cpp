#include "JsfxView.h"
#include "Lively.h"
#include "Theme.h"
#include "Uikf.h"
#include "Maths.h"

#include "ysfx.h"

#include <atomic>
#include <condition_variable>
#include <cmath>
#include <mutex>
#include <queue>
#include <thread>
#include <tuple>
#include <utility>

namespace kal
{

// Everything the JSFX's thread and the view share, held as long as either needs it.
struct JsfxView::Impl : std::enable_shared_from_this<JsfxView::Impl>
{
    JsfxView* self = nullptr;   // the message thread's; null once the view has gone
    ysfx_u fx;

    // The picture the JSFX draws into, as big as the view's pixels.
    struct Target
    {
        int width = 0, height = 0;
        bool wantRetina = false;
        std::vector<uint32_t> pixels { 0 };   // 'BGRA' bytes: 0xAARRGGBB words, as a picture's
        double bitmapScale = 1.0, dpiScale = 1.0;
    };
    std::shared_ptr<Target> target = std::make_shared<Target>();

    struct Input
    {
        uint32_t mods = 0, buttons = 0;
        int32_t x = 0, y = 0;   // in the picture's pixels, set as the frame's sent
        double wheel = 0, hwheel = 0;
        std::queue<std::tuple<uint32_t, uint32_t, bool>> keys;   // mods, key, pressed
        std::vector<kf::String> dropped;   // Kalibre: dropped since the last frame's message
    } input;
    // Where the pointer is, and where the files waiting were let go of, in the view's own points:
    // the picture's scale can change before the next frame (the first does as a window opens), and
    // the pointer move on (UAT 23 December: a sample went to Transient Shuffler's other row).
    kf::draw::Point pointer { 0, 0 }, droppedAt { 0, 0 };

    struct WindowState { bool hasFocus = false, isVisible = false, mouseOver = false, justReopened = true; } window;

    bool dirty = true;          // the next @gfx draws everything
    bool initialised = false;   // the JSFX's own size taken once
    float outputScaling = 1.0f;

    struct Pressed { int code = 0; uint32_t ykey = 0, ymods = 0; };
    std::vector<Pressed> keysPressed;

    // Dropped files, as the JSFX reads them (gfx_getdropfile), from its thread.
    std::mutex droppedLock;
    std::vector<kf::String> dropped;
    std::string droppedReturned;

    // The last frame, opaque, for the view to show.
    std::mutex frameLock;
    kf::draw::Image frame;
    uint32_t waited = 0;   // frames asked for and not yet shown (the message thread's)

    // A menu the JSFX asked for, answered on its thread.
    std::mutex menuLock;
    std::condition_variable menuAnswered;
    bool menuDone = false, closing = false;
    int menuValue = 0;

    // The JSFX's thread: @gfx can wait (gfx_showmenu), so not the message thread.
    struct Frame
    {
        std::shared_ptr<Target> target;
        bool dirty = false;
        Input input;
        WindowState window;
    };
    std::thread thread;
    std::mutex workLock;
    std::condition_variable work;
    std::queue<Frame> frameQueue;
    bool running = false;

    void start()
    {
        if (running) return;
        running = true;
        thread = std::thread ([this] { run(); });
    }

    void stop()
    {
        if (! running) return;
        {
            const std::lock_guard<std::mutex> g (workLock);
            running = false;
        }
        work.notify_one();
        thread.join();
        const std::lock_guard<std::mutex> g (workLock);
        while (! frameQueue.empty()) frameQueue.pop();
    }

    void post (Frame f)
    {
        {
            const std::lock_guard<std::mutex> g (workLock);
            if (! running) return;
            frameQueue.push (std::move (f));
        }
        work.notify_one();
    }

    void run()
    {
        for (;;)
        {
            Frame f;
            {
                std::unique_lock<std::mutex> g (workLock);
                work.wait (g, [this] { return ! running || ! frameQueue.empty(); });
                if (! running) return;
                f = std::move (frameQueue.front());
                frameQueue.pop();
            }
            draw (f);
        }
    }

    void draw (Frame& f)
    {
        ysfx_t* effect = fx.get();
        while (! f.input.keys.empty())
        {
            const auto [mods, key, pressed] = f.input.keys.front();
            f.input.keys.pop();
            ysfx_gfx_add_key (effect, mods, key, pressed);
        }
        // The first @gfx after opening: REAPER still says it isn't visible. Told before the mouse:
        // Command, Shift and the rest are told with no button down only while it has the keys (0251).
        ysfx_gfx_set_window_state (effect, f.window.hasFocus, f.window.isVisible && ! f.window.justReopened, f.window.mouseOver);
        ysfx_gfx_update_mouse (effect, f.input.mods, f.input.x, f.input.y, f.input.buttons, f.input.wheel, f.input.hwheel);
        if (! f.input.dropped.empty())   // Kalibre: the files dropped, with this frame's pointer
        {
            const std::lock_guard<std::mutex> g (droppedLock);
            dropped = f.input.dropped;
        }

        auto& t = *f.target;
        bool mustRepaint;
        {
            ysfx_gfx_config_t gc {};
            gc.user_data = this;
            gc.pixel_width = (uint32_t) kf::largest (1, t.width);
            gc.pixel_height = (uint32_t) kf::largest (1, t.height);
            gc.pixel_stride = gc.pixel_width * 4;
            gc.pixels = reinterpret_cast<uint8_t*> (t.pixels.data());
            gc.scale_factor = (ysfx_real) t.dpiScale;
            gc.show_menu = &showMenu;
            gc.set_cursor = &setCursor;
            gc.get_drop_file = &dropFile;
            ysfx_gfx_setup (effect, &gc);
            // Two @gfx can't run at once on different threads (ysfx's issue 44).
            static std::mutex oneAtATime;
            const std::lock_guard<std::mutex> g (oneAtATime);
            // The family's scripts have Kalibre's themes and fades of their own, for REAPER (0210):
            // here both are done from outside, so they're told not to.
            if (auto* host = ysfx_find_var (effect, "kt_host")) *host = theme::scriptsOwnLook() ? 0 : 1;
            mustRepaint = ysfx_gfx_run (effect) || f.dirty;
        }
        if (mustRepaint)
        {
            const int w = (int) kf::largest (1, t.width), h = (int) kf::largest (1, t.height);
            kf::draw::Image made (w, h);
            auto& out = made.edit().pixels;
            for (size_t i = 0; i < out.size(); ++i) out[i] = t.pixels[i] | 0xff000000u;   // opaque, as ysfx made it
            const std::lock_guard<std::mutex> g (frameLock);
            frame = std::move (made);
        }
        kf::messages::post ([weak = weak_from_this(), mustRepaint]
        {
            if (auto impl = weak.lock(); impl && impl->self != nullptr)
            {
                if (mustRepaint) { impl->self->repaint(); impl->self->passing->newFrame(); }
                if (impl->waited > 0) --impl->waited;
            }
        });
    }

    // The menu on the message thread, answered back here.
    static int32_t showMenu (void* user, const char* spec, int32_t x, int32_t y)
    {
        auto& impl = *static_cast<Impl*> (user);
        std::unique_lock<std::mutex> g (impl.menuLock);
        if (impl.closing) return 0;   // the view is going: no menu (ysfx's waited for one that never came)
        impl.menuDone = false;
        impl.menuValue = 0;
        const std::string desc (spec != nullptr ? spec : "");
        kf::messages::post ([weak = impl.weak_from_this(), desc, x, y]
        {
            auto impl = weak.lock();
            if (! impl) return;
            if (impl->self == nullptr) { impl->endMenu (0); return; }
            const auto menu = makeMenu (desc.c_str());
            auto answer = [weak] (int chosen) { if (auto i = weak.lock()) i->endMenu (chosen); };
            const double scale = impl->target->bitmapScale;
            if (const auto area = uikf::screenArea (*impl->self))
                uikf::showAt (menu, kf::draw::IntRect (area->getX() + kf::roundToInt (x / scale), area->getY() + kf::roundToInt (y / scale), 0, 0), answer);
            else
                uikf::show (menu, answer);
        });
        impl.menuAnswered.wait (g, [&] { return impl.menuDone; });
        return impl.menuValue;
    }

    // The JSFX's thread let go of any menu and kept from new ones, then stopped.
    void close()
    {
        {
            const std::lock_guard<std::mutex> g (menuLock);
            closing = true;
            menuDone = true;
            menuValue = 0;
        }
        menuAnswered.notify_one();
        stop();
        const std::lock_guard<std::mutex> g (menuLock);
        closing = false;
    }

    void endMenu (int chosen)
    {
        const std::lock_guard<std::mutex> g (menuLock);
        menuDone = true;
        menuValue = chosen;
        menuAnswered.notify_one();
    }

    static kf::ui::Menu makeMenu (const char* spec)
    {
        std::vector<kf::ui::Menu> chain (1);
        ysfx_menu_u desc { ysfx_parse_menu (spec) };
        if (! desc) return std::move (chain.front());
        for (uint32_t i = 0; i < desc->insn_count; ++i)
        {
            const ysfx_menu_insn_t& insn = desc->insns[i];
            const bool enabled = (insn.item_flags & ysfx_menu_item_disabled) == 0, ticked = (insn.item_flags & ysfx_menu_item_checked) != 0;
            switch (insn.opcode)
            {
                case ysfx_menu_item: chain.back().addItem ((int) insn.id, kf::String::fromUTF8 (insn.name), enabled, ticked); break;
                case ysfx_menu_separator: chain.back().addSeparator(); break;
                case ysfx_menu_sub: chain.emplace_back(); break;
                case ysfx_menu_endsub:
                    if (chain.size() > 1)
                    {
                        auto sub = std::move (chain.back());
                        chain.pop_back();
                        chain.back().addSubMenu (kf::String::fromUTF8 (insn.name), std::move (sub), enabled, ticked, 0);
                    }
                    break;
            }
        }
        return std::move (chain.front());
    }

    // Windows' cursor numbers, as REAPER's gfx_setcursor gives them.
    static void setCursor (void* user, int32_t cursor)
    {
        using K = kf::ui::Cursor::Kind;
        K kind = K::normal;
        switch (cursor)
        {
            case 32513: kind = K::iBeam; break;
            case 32515: kind = K::crosshair; break;
            case 32642: kind = K::bottomRightCornerResize; break;   // north-west to south-east: JUCE's top-left corner, the same line
            case 32644: kind = K::leftRightResize; break;
            case 32645: kind = K::upDownResize; break;
            case 32649: kind = K::pointingHand; break;
            default: break;   // the arrow; wait, four ways and north-east too (Kalibre has none of those)
        }
        kf::messages::post ([weak = static_cast<Impl*> (user)->weak_from_this(), kind]
        {
            if (auto impl = weak.lock(); impl && impl->self != nullptr) impl->self->setMouseCursor (kf::ui::Cursor (kind));
        });
    }

    static const char* dropFile (void* user, int32_t index)
    {
        auto& impl = *static_cast<Impl*> (user);
        const std::lock_guard<std::mutex> g (impl.droppedLock);
        if (index == -1) { impl.dropped.clear(); return nullptr; }
        if (index < 0 || index >= (int32_t) impl.dropped.size()) return nullptr;
        impl.droppedReturned = impl.dropped[(size_t) index].toStdString();
        return impl.droppedReturned.c_str();
    }

    // ysfx's keys: the named ones its own, others the character typed.
    static uint32_t keyCode (int code)
    {
        using K = kf::ui::Key;
        if (code >= K::F1 && code < K::F1 + 12) return (uint32_t) ysfx_key_f1 + (uint32_t) (code - K::F1);
        switch (code)
        {
            case K::left: return ysfx_key_left;
            case K::up: return ysfx_key_up;
            case K::right: return ysfx_key_right;
            case K::down: return ysfx_key_down;
            case K::pageUp: return ysfx_key_page_up;
            case K::pageDown: return ysfx_key_page_down;
            case K::home: return ysfx_key_home;
            case K::end: return ysfx_key_end;
            case K::insert: return ysfx_key_insert;
            // Kalibre's windows give these no character, so they never arrived (0251).
            case K::deleteForward: case K::numberPadDelete: return ysfx_key_delete;
            case K::backspace: return ysfx_key_backspace;
            case K::escape: return ysfx_key_escape;
            case K::enter: case K::tab: return (uint32_t) code;
            default: return 0;
        }
    }

    static uint32_t modifiers (kf::ui::Modifiers m)
    {
        uint32_t y = 0;
        if (m.isShiftDown()) y |= ysfx_mod_shift;
        if (m.isCtrlDown()) y |= ysfx_mod_ctrl;
        if (m.isAltDown()) y |= ysfx_mod_alt;
        if (m.isCommandDown()) y |= ysfx_mod_super;
        return y;
    }

    // The keys no longer held, told to the JSFX as let go.
    void releaseKeys()
    {
        const auto now = kf::ui::modifiersNow();
        for (auto it = keysPressed.begin(); it != keysPressed.end();)
        {
            if (kf::ui::isHeldNow (kf::ui::Key (it->code, now.withoutButtons()))) { ++it; continue; }
            const auto ykey = it->ykey;
            it = keysPressed.erase (it);
            if (fx != nullptr && ysfx_has_section (fx.get(), ysfx_section_gfx)) input.keys.emplace (modifiers (now), ykey, false);
        }
    }

    void keyModifiersNow() { input.mods = modifiers (kf::ui::modifiersNow()); }

    void pointerAt (kf::draw::Point p) { pointer = p; }

    // The picture's size: the view's (or the JSFX's own, the first time), in the screen's pixels.
    bool updateTarget (int newWidth, int newHeight, int newRetina)
    {
        // A script that never says gfx_ext_retina draws in points, as in REAPER, and is shown larger on a
        // sharp screen: given the screen's own pixels, Midular drew itself at half its size.
        const bool retina = newRetina == -1 ? target->wantRetina : newRetina != 0;
        const double dpi = retina ? (double) kf::largest (1.0f, self->pixelScale()) : 1.0;
        const float pixelFactor = (float) dpi / outputScaling;
        const float scaling = 1.0f / (outputScaling > 1.1f ? pixelFactor : 1.0f);
        newWidth = newWidth == -1 ? self->getWidth() : (int) ((float) newWidth * scaling);
        newHeight = newHeight == -1 ? self->getHeight() : (int) ((float) newHeight * scaling);
        const int w = (int) ((float) newWidth * pixelFactor), h = (int) ((float) newHeight * pixelFactor);
        const bool changed = target->width != w || target->height != h || target->wantRetina != retina
                             || std::abs (target->bitmapScale - pixelFactor) > 1e-4;
        if (changed)
        {
            auto t = std::make_shared<Target>();
            t->width = w;
            t->height = h;
            t->wantRetina = retina;
            t->pixels.assign ((size_t) kf::largest (1, w) * (size_t) kf::largest (1, h), 0u);
            t->bitmapScale = pixelFactor;
            t->dpiScale = dpi;
            target = std::move (t);
        }
        return changed;
    }

    void tick()
    {
        // @gfx can wait: never more than two frames ahead of the screen.
        if (waited > 1) return;
        ysfx_t* effect = fx.get();
        uint32_t dim[2] {};
        ysfx_get_gfx_dim (effect, dim);
        const bool retina = ysfx_gfx_wants_retina (effect);
        const bool first = ! initialised;   // drawn at the JSFX's own size: files wait for the view's
        if (initialised ? updateTarget (-1, -1, -1) : updateTarget ((int) dim[0], (int) dim[1], retina ? 1 : 0))
        {
            dirty = true;
            initialised = true;
        }
        Frame f;
        f.target = target;
        f.dirty = dirty;
        f.input.mods = input.mods;
        f.input.buttons = input.buttons;
        const bool dropping = ! first && ! input.dropped.empty();
        const auto at = dropping ? droppedAt : pointer;
        f.input.x = kf::roundToInt (at.x * target->bitmapScale);
        f.input.y = kf::roundToInt (at.y * target->bitmapScale);
        f.input.wheel = input.wheel;
        f.input.hwheel = input.hwheel;
        // A script reads mouse_cap once a frame: the keys pressed with the same modifiers go together,
        // with those modifiers, and any after them wait for the next frame (0251).
        for (bool pressed = false; ! input.keys.empty(); input.keys.pop())
        {
            const auto& [mods, key, down] = input.keys.front();
            if (down)
            {
                if (pressed && mods != f.input.mods) break;
                f.input.mods = mods;
                pressed = true;
            }
            f.input.keys.push (input.keys.front());
        }
        if (dropping) f.input.dropped = std::exchange (input.dropped, {});
        input.wheel = input.hwheel = 0;
        f.window = window;
        window.justReopened = false;
        post (std::move (f));
        ++waited;
    }
};

JsfxView::JsfxView() : impl (std::make_shared<Impl>()), passing (std::make_unique<theme::Passing> (*this))
{
    impl->self = this;
    impl->window.hasFocus = hasKeyboardFocus();
    impl->window.isVisible = isVisible();
    setClickOutsideTakesKeys (true);   // its own Command keys are the song's again after a click elsewhere (0251)
    setWantsKeyboardFocus (true);   // not opaque, as ysfx's was: nothing's drawn until the JSFX's first frame
}

JsfxView::~JsfxView()
{
    stopTimer();
    impl->close();
    impl->self = nullptr;
}

void JsfxView::setEffect (ysfx_s* fx)
{
    if (impl->fx.get() == fx) return;
    impl->close();
    impl->fx.reset (fx);
    if (fx != nullptr) ysfx_add_ref (fx);
    impl->dirty = true;
    impl->initialised = false;
    impl->input = {};
    impl->window = {};
    impl->window.hasFocus = hasKeyboardFocus();
    impl->window.isVisible = isVisible();
    impl->waited = 0;
    if (fx == nullptr || ! ysfx_has_section (fx, ysfx_section_gfx))
    {
        stopTimer();
        repaint();
    }
    else
    {
        impl->start();
        startTimerHz ((int) ysfx_get_requested_framerate (fx));
    }
    setMouseCursor (kf::ui::Cursor());
}

void JsfxView::timerCallback() { impl->tick(); }

void JsfxView::filesDropped (const std::vector<kf::String>& files, kf::draw::Point at)
{
    impl->keyModifiersNow();
    impl->pointerAt (at);
    impl->droppedAt = at;
    impl->input.dropped = files;   // Kalibre: sent with the next frame's pointer
}

kf::draw::Image JsfxView::frame() const
{
    const std::lock_guard<std::mutex> g (impl->frameLock);
    return impl->frame;
}

void JsfxView::paint (kf::draw::Canvas& canvas)
{
    auto picture = frame();
    if (! picture.isValid()) return;
    // In the theme now: a copy (made as it's changed), each colour turned to the theme's.
    theme::deviceColours (picture);
    const float scale = 1.0f / (float) impl->target->bitmapScale;
    canvas.drawPicture (picture.shared(), { 0, 0, (float) picture.getWidth() * scale, (float) picture.getHeight() * scale }, 1.0f);
    passing->paint (canvas);
}

void JsfxView::resized()
{
    if (impl->updateTarget (-1, -1, -1)) impl->dirty = true;
}

// A key of the JSFX's own with Command, and Shift or not; with Option, or the Mac's Control, it's another.
bool JsfxView::takesCommand (const kf::ui::Key& key) const
{
    const auto held = key.modifiers().flags & kf::ui::Modifiers::allKeys & ~kf::ui::Modifiers::shift;
    if (held != kf::ui::Modifiers::command) return false;
    const auto has = [this] (int c) { return c > ' ' && c < 0x7f && commandKeys.find ((char) c) != std::string::npos; };
    return has (key.code()) || has ((int) key.character());   // a number pad's + is the character's
}

bool JsfxView::keyPressed (const kf::ui::Key& key)
{
    impl->keyModifiersNow();
    // The Mac never says a key was let go while Command was held: one not held now is let go here,
    // or a second Command+Z would be taken for the first still down (0251).
    impl->releaseKeys();
    for (const auto& kp : impl->keysPressed)
        if (kp.code == key.code()) return true;
    Impl::Pressed kp;
    kp.code = key.code();
    kp.ykey = Impl::keyCode (key.code());
    if (kp.ykey == 0)
    {
        // With Command, Control or Alt a letter is its key, whatever it types (nothing on Windows, a
        // sign with the Mac's Option); ysfx gives it its number. Another key that types nothing is its key too.
        const auto m = key.modifiers();
        const bool combined = m.isCommandDown() || m.isCtrlDown() || m.isAltDown();
        if (combined && key.code() >= 'A' && key.code() <= 'Z') kp.ykey = (uint32_t) (key.code() - 'A' + 'a');
        else if (key.character() != 0) kp.ykey = (uint32_t) key.character();
        else if (combined && key.code() > ' ' && key.code() < 0x100) kp.ykey = (uint32_t) key.code();
    }
    kp.ymods = Impl::modifiers (key.modifiers());
    impl->keysPressed.push_back (kp);
    if (ysfx_t* fx = impl->fx.get(); fx != nullptr && ysfx_has_section (fx, ysfx_section_gfx))
        impl->input.keys.emplace (kp.ymods, kp.ykey, true);
    // Escape closes the window, space plays, and combinations are the app's, but for the JSFX's own.
    if (takesCommand (key)) return true;
    if (key.code() == kf::ui::Key::escape || key.code() == kf::ui::Key::space) return false;
    if (key.modifiers().isCtrlDown() || key.modifiers().isCommandDown()) return false;
    return true;
}

bool JsfxView::keyStateChanged (bool isKeyDown)
{
    impl->keyModifiersNow();
    if (! isKeyDown) impl->releaseKeys();
    const auto mods = kf::ui::modifiersNow();
    return ! (mods.isCtrlDown() || mods.isCommandDown());
}

void JsfxView::mouseMove (const kf::ui::Mouse& e) { impl->keyModifiersNow(); impl->pointerAt (e.position); }
void JsfxView::mouseEnter (const kf::ui::Mouse&) { impl->window.mouseOver = true; }
void JsfxView::mouseExit (const kf::ui::Mouse&) { impl->window.mouseOver = false; }
void JsfxView::focusGained() { impl->window.hasFocus = true; }
void JsfxView::focusLost() { impl->window.hasFocus = false; }
void JsfxView::visibilityChanged() { impl->window.isVisible = isVisible(); }

void JsfxView::mouseDown (const kf::ui::Mouse& e)
{
    passing->pressed (e.position);
    if (onHand) onHand (true);
    impl->keyModifiersNow();
    impl->pointerAt (e.position);
    uint32_t buttons = 0;
    if (e.mods.isLeftButtonDown()) buttons |= ysfx_button_left;
    if (e.mods.isMiddleButtonDown()) buttons |= ysfx_button_middle;
    if (e.mods.isRightButtonDown()) buttons |= ysfx_button_right;
    impl->input.buttons = buttons;
}

void JsfxView::mouseDrag (const kf::ui::Mouse& e) { passing->dragged (e.position); impl->keyModifiersNow(); impl->pointerAt (e.position); }

void JsfxView::mouseUp (const kf::ui::Mouse& e)
{
    passing->released();
    impl->keyModifiersNow();
    impl->pointerAt (e.position);
    impl->input.buttons = 0;
    if (onHand) onHand (false);
}

void JsfxView::mouseWheel (const kf::ui::Mouse& e, const kf::ui::Wheel& w)
{
    impl->keyModifiersNow();
    impl->pointerAt (e.position);
    const float pixelFactor = kf::largest (1.0f, pixelScale());   // ysfx's m_pixelFactor: the screen's
    if (onHand) onHand (true);
    impl->input.wheel += w.deltaY / pixelFactor;
    impl->input.hwheel += w.deltaX / pixelFactor;
    if (onHand) onHand (false);
}

} // namespace kal
