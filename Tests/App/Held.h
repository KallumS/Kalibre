// A view of Kalibre's own as the tests hold it (0199 layer 7, piece 8, step c): in a
// window of Kalibre's own put on no screen, which carries it as the app's windows do (its
// size, drawing, keys, focus and drags). In place of uikf::Carried, JUCE's component round
// a view, the tests' until now (an API move).
#pragma once

#include "BuiltFor.h"
#include "Image.h"
#include "Ui.h"
#include "Window.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#else
 #include "WindowLinux.h"
#endif

#include <functional>
#include <utility>
#include <vector>

namespace kal::testing
{
template <typename T>
struct Held
{
    template <typename... Args>
    explicit Held (Args&&... args) : view (std::forward<Args> (args)...), window (view) {}
    Held (const Held&) = delete;
    Held& operator= (const Held&) = delete;

    void setSize (int w, int h) { window.setSize ((float) w, (float) h); }
    int getWidth() const { return view.getWidth(); }
    int getHeight() const { return view.getHeight(); }
    T* operator->() { return &view; }
    T& operator*() { return view; }
    T& get() { return view; }
    const T* operator->() const { return &view; }
    const T& operator*() const { return view; }

    // What the window shows, drawn off the screen by the system's own canvas, as the window
    // draws it (in place of JUCE's createComponentSnapshot).
    kf::draw::Image snapshot (float scale = 1.0f)
    {
        return kf::draw::Image::drawn (getWidth(), getHeight(), scale, [this] (kf::draw::Canvas& g)
        {
            window.paint (g, view.localBounds());
        });
    }

    T view;
    kf::ui::Window window;
};
// A view's place in one it's inside (its parents' places added up, through their
// transforms' places, as boundsInParent gives them).
inline kf::draw::Rect areaIn (const kf::ui::View& top, const kf::ui::View& v)
{
    auto r = v.localBounds();
    for (const kf::ui::View* at = &v; at != nullptr && at != &top; at = at->parent())
    {
        const auto b = at->boundsInParent();
        r.x += b.x;
        r.y += b.y;
    }
    return r;
}

// The first view of a kind in a tree (itself, then its children's trees, in order)
// that passes: nullptr if none.
template <typename T>
T* findIn (kf::ui::View& top, const std::function<bool (T&)>& passes = {})
{
    if (auto* t = dynamic_cast<T*> (&top); t != nullptr && (! passes || passes (*t))) return t;
    for (auto* child : top.children())
        if (auto* found = findIn<T> (*child, passes)) return found;
    return nullptr;
}
// Every view of a kind under one (its children's trees, in order, not itself); with
// shownOnly, only those visible, their parents too (as JUCE's search that skipped
// what's hidden).
template <typename T>
std::vector<T*> allIn (kf::ui::View& top, bool shownOnly = false)
{
    std::vector<T*> out;
    std::function<void (kf::ui::View&)> walk = [&] (kf::ui::View& in)
    {
        for (auto* child : in.children())
        {
            if (shownOnly && ! child->isVisible()) continue;
            if (auto* t = dynamic_cast<T*> (child)) out.push_back (t);
            walk (*child);
        }
    };
    walk (top);
    return out;
}

// A view in a window of Kalibre's own on the screen, shown without taking the keys (in
// place of JUCE's DocumentWindow with the view's carrier in it): for what's only so on the
// screen (a plug-in's own view shown, a native view placed).
#if KF_MAC
using SystemWindow = kf::ui::MacWindow;
#elif KF_WINDOWS
using SystemWindow = kf::ui::WindowsWindow;
#else
using SystemWindow = kf::ui::LinuxWindow;
#endif
inline SystemWindow::Options screenOptions (kf::draw::Rect frame)
{
    SystemWindow::Options o;
    o.title = "Kalibre's tests";
    o.frame = frame;
    return o;
}
template <typename T>
struct OnScreen
{
    template <typename... Args>
    explicit OnScreen (kf::draw::Rect frame, Args&&... args)
        : view (std::forward<Args> (args)...), system (view, options (frame))
    {
        system.show (false);
    }
    ~OnScreen() { system.hide(); }
    OnScreen (const OnScreen&) = delete;
    OnScreen& operator= (const OnScreen&) = delete;
    T* operator->() { return &view; }
    T& operator*() { return view; }
    kf::ui::Window& window() { return system.window(); }

    static SystemWindow::Options options (kf::draw::Rect frame) { return screenOptions (frame); }
    T view;
    SystemWindow system;
};
} // namespace kal::testing
