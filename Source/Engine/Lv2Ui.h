/*
    Lv2Ui - what an LV2 plug-in's window needs of the system, for Kalibre's
    own LV2 hosting (Lv2Instance.cpp; stage 6, decision 0199 layer 4): the
    few things JUCE's hosting did with the system's own views, done here
    without JUCE.

    On the Mac (Lv2UiMac.mm): an NSView's size, and a watch on it (JUCE's
    NSViewFrameWatcher), so a plug-in that resizes its own view is followed.
    On Linux (Lv2UiLinux.cpp): a window of the host's own that the plug-in's
    window is made in (JUCE's XEmbedComponent's host window), parked until
    Kalibre's view for it is in a window, and the plug-in's window kept the
    size of it, as JUCE's kept it.

    No JUCE.
*/
#pragma once

#include <functional>
#include <memory>

namespace kal::lv2::native
{
#if defined (__APPLE__)
// An NSView's frame, its size in points (cut to whole points, as JUCE's read it).
void frameSize (void* nsView, int& width, int& height);
// An NSView made this size (a test, as a plug-in resizing its own view).
void setFrameSize (void* nsView, int width, int height);

// Told each time an NSView's frame changes (JUCE's NSViewFrameWatcher). None is
// watched for a null view (JUCE's watched every view then).
class FrameWatcher
{
public:
    FrameWatcher (void* nsView, std::function<void()> changed);
    ~FrameWatcher();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    FrameWatcher (const FrameWatcher&) = delete;
    FrameWatcher& operator= (const FrameWatcher&) = delete;
};
#elif defined (__linux__)
// An X11 window's size in pixels (XGetGeometry, as JUCE's read it); false if there's none.
bool windowSize (unsigned long window, int& width, int& height);
// Where an X11 window is on the screen, in pixels, and whether it's seen (a test, to say
// whose plug-in's window is where).
bool windowOnScreen (unsigned long window, int& x, int& y, int& width, int& height, bool& viewable);

// JUCE's XEmbedComponent's own window, which a plug-in's window is made in: made at once,
// parked on the screen's root (unmapped, never the window manager's), put in a parent
// when there's one; the first window made in it (or put in it) is the plug-in's, kept
// the size of this one (a plug-in's own resize is undone, as JUCE's undid it) and mapped
// with it. Its own connection to the X server. Message thread.
class HostWindow
{
public:
    HostWindow();
    ~HostWindow();

    unsigned long id() const;
    // Put in a parent (0: parked again), at its top left, this size in pixels.
    void placeIn (unsigned long parent, int width, int height);
    // This size (in pixels), the plug-in's window with it (JUCE's componentMovedOrResized).
    void fit (int width, int height);
    // What the server said since: the plug-in's window made in it, or resized (JUCE's handleX11Event).
    void poll();
    // The plug-in's window taken out (to the root, unmapped), before the plug-in deletes it.
    void removeClient();

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
    HostWindow (const HostWindow&) = delete;
    HostWindow& operator= (const HostWindow&) = delete;
};
#endif
} // namespace kal::lv2::native
