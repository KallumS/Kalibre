/*
    kf::ui::WindowsAccess - a window of Kalibre's own as Windows' screen
    readers find it (stage 5b, layer 6, decision 0197): UI Automation's
    providers. The window is the root (its HWND's own provider underneath);
    every view a screen reader hears is a child of it, in
    Window::heardInOrder's order (one list). Each answers its control type,
    name, description, help and state, and the patterns it can do: Invoke,
    Toggle, Value, RangeValue, SelectionItem, ExpandCollapse and Text (a text
    box's words read and moved through by letter, word and line, by
    kf::ui::heard's rules).

    Made by WindowsWindow, which answers WM_GETOBJECT with it.
    Windows only; the message thread only (UI Automation calls it there).
    docs/framework/ui.md explains it.
*/

#pragma once

#include "Window.h"

#include <cstdint>
#include <memory>

namespace kf::ui
{
class WindowsWindow;

class WindowsAccess
{
public:
    explicit WindowsAccess (WindowsWindow&);
    ~WindowsAccess();   // every provider told it's gone

    // WM_GETOBJECT's answer: the root provider, for UI Automation's own asking.
    bool answer (uintptr_t wParam, intptr_t lParam, intptr_t& result);
    // The window's provider (IRawElementProviderFragmentRoot*, not counted): for tests.
    void* root();
    // A view's provider (IRawElementProviderFragment*, not counted), made once.
    void* elementFor (View&);
    // What changed, told as UI Automation's event for it.
    void heard (View&, WindowSystem::Heard);
    void gone (View&);

    struct Impl;

private:
    std::unique_ptr<Impl> impl;
};
} // namespace kf::ui
