/*
    kf::ui::NativeChild - a view the system draws, made by Kalibre: a native
    child (an NSView on the Mac, a child HWND on Windows, an X11 window on
    Linux) that the window it's in puts over where the view is (0199 layer 4).

    What a plug-in is given to draw its own window in, in place of JUCE's
    NSViewComponent, HWNDComponent and XEmbedComponent. A window of Kalibre's
    own places it as it places any kf::ui::Hosted view; elsewhere whoever
    holds it calls hostIn itself (a JUCE editor, while JUCE's windows are
    there, puts it in its own peer).

    Its handle is there at once on the Mac; on Linux once it's first put in
    a window, on Windows once it first shows in one, as a child window needs
    its parent (onMade says when). onFirstPlaced says when it's first in a
    window: a plug-in attached then is drawn at the window's scale from the
    first (attached before, a VST3 apart was drawn half a point wider now
    and then). Taken out of a window it's kept, hidden and parked apart, so the
    plug-in's window in it lives on until it's deleted. Deleted, it's taken
    out of the view it's in first.

    No JUCE.
*/
#pragma once

#include "Ui.h"

#include <functional>
#include <memory>

namespace kf::ui
{
class NativeChild : public Hosted
{
public:
    NativeChild();
    ~NativeChild() override;

    // An NSView*, an HWND, or an X11 window's id: null until it's made.
    void* handle() const;
    std::function<void()> onMade;   // its handle is there now
    // Put in a window: a plug-in attached to it now is drawn at that window's scale from the first.
    bool inWindow() const;
    std::function<void()> onFirstPlaced;   // told the first time it's put in one

    void hostIn (void* nativeParent, draw::Rect inWindow, bool showing) override;
    // Cut to what shows and shrunk, as the rack's PluginClip did (0058): on the Mac
    // inside a clipping view whose bounds are scaled (AppKit draws the plug-in's view
    // smaller and hands it the mouse in its own points, never resizing it); on
    // Windows a window region, on Linux an X shape (what can't be scaled is shown at
    // its size there, as before).
    void cutTo (draw::Rect shown, float scale) override;

    // On the Mac its handle is its new size at once, not when its window next places it: a
    // plug-in told its new size after this may put its view by its holder's (UAT 22 December).
    void resized() override;

    // On the Mac, whether `points` is (to 2) what the screen has free from its top down (the Dock
    // left out), where it is or was among the last few places it was put. Never on the others.
    bool hadRoomBelow (int points) const;
    // How much it's shrunk to fit where it shows (1: not).
    float shrunkTo() const;

    // Hidden, and left in the window it's in, at its own size, with no view of Kalibre's holding it any
    // more: for a plug-in whose window can't be closed yet. Shown again when a window next places
    // it, taken out when this is deleted. False where it can't be (not in a window; not the Mac): nothing's changed.
    bool stayBehind(); void outNow();

    // The system's pixels for each of the window's points: told by whoever
    // holds it, else the window's own (the Mac counts in points: 1).
    void setPixelsPerPoint (float);
    float pixelsPerPoint() const;

    struct Native;

private:
    std::unique_ptr<Native> native;
};

} // namespace kf::ui
