// Kalibre Test Plugin's window on each system (ViewMac.mm, ViewWin.cpp,
// ViewLinux.cpp): drawn as JUCE drew its editor (TestPlugin.cpp): blue, an
// orange bar along the top, an orange frame 3 pixels wide, its name in the
// middle and its size along the bottom, in white; a file dropped on it kept
// in its state, a moment later, as JUCE gives a drop.
#pragma once

#include "Core.h"

namespace kaltest
{
struct NativeView
{
    virtual ~NativeView() = default;
    virtual void setSize (int width, int height) = 0;
};

// In the host's view (an NSView, an HWND, an X11 window's ID), at its top left.
std::unique_ptr<NativeView> makeNativeView (void* parent, int width, int height, TestPlugin&);
} // namespace kaltest
