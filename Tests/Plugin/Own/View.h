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
    virtual void* handle() const = 0;   // its own NSView, HWND or X11 window
};

// In the host's view (an NSView, an HWND, an X11 window's ID), at its top left.
std::unique_ptr<NativeView> makeNativeView (void* parent, int width, int height, TestPlugin&);
} // namespace kaltest

#ifdef __OBJC__
@class NSView;
namespace kaltest
{
// A view of its own for a host that takes one (an Audio Unit's), and the plug-in taken from it when it goes.
NSView* makeTestPluginView (int width, int height, TestPlugin&);
void forgetTestPluginView (NSView*);
} // namespace kaltest
#endif
