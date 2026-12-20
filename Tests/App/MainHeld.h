// The main view as the tests hold it (0199 layer 7, piece 8, step c): in a window of
// Kalibre's own, as the app's MainWindow has it, but put on no screen and with no menu
// bar. In place of MainComponent, JUCE's window round the main view, the tests' and
// tools' until now (an API move). Questions are asked over it, under its top bar, as in
// the app (ui::setHostView).
#pragma once

#include "Image.h"
#include "MainView.h"
#include "Theme.h"
#include "Ui.h"
#include "Uikf.h"
#include "Window.h"

#include <functional>

namespace kal::testing
{
struct MainHeld
{
    explicit MainHeld (Controller& c) : view (c), window (view)
    {
        ui::setHostView (&view, &view.topBar());
        setSize (1440, 900);
    }
    ~MainHeld()
    {
        if (ui::hostView() == &view) ui::setHostView (nullptr, nullptr);
    }
    MainHeld (const MainHeld&) = delete;
    MainHeld& operator= (const MainHeld&) = delete;

    void setSize (int w, int h) { window.setSize ((float) w, (float) h); }
    int getWidth() const { return view.getWidth(); }
    int getHeight() const { return view.getHeight(); }
    // What the window shows, drawn off the screen by the system's own canvas, as the
    // window draws it (in place of JUCE's createComponentSnapshot).
    kf::draw::Image snapshot (float scale = 1.0f)
    {
        return kf::draw::Image::drawn (getWidth(), getHeight(), scale, [this] (kf::draw::Canvas& g)
        {
            window.paint (g, view.localBounds());
        });
    }
    MainView* operator->() { return &view; }
    MainView& operator*() { return view; }

    MainView view;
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
} // namespace kal::testing
