/*
    JsfxView - a JSFX's own drawing (its @gfx), Kalibre's own view (0199
    layer 7, piece 6, step 9), in place of ysfx's JUCE one
    (plugin/components/graphics_view.cpp, Apache-2.0, which it follows).

    The same work as ysfx's: the JSFX draws on a thread of its own (its @gfx
    can wait, in gfx_showmenu), into a picture as big as the view's pixels,
    asked for at the frame rate the JSFX wants and never more than two ahead;
    each frame's picture is copied, its colours made opaque, and shown, in the
    theme's colours (theme::deviceColours, as Kalibre's ThemedGraphicsView
    did). Keys, the mouse, the wheel, focus, the pointer's shape, menus and
    dropped files go to the JSFX as ysfx gave them, but for the keys, which go
    as REAPER gives them (0251).

    Kept from Kalibre's changes to ysfx's view (cmake/App.cmake, 0199 layer
    4): a file dropped goes to the JSFX with the next frame's pointer, so it
    lands where it was let go.

    What differs: each frame's "repaint" is answered once (ysfx's coalesced
    updates could answer two frames once, and count one still waited for);
    the screen's density is known from the start, not after the first paint;
    a pointer shape Kalibre has no shape for (wait, four-way and the
    north-east diagonal, none used by the family's JSFX) is the arrow.
*/
#pragma once

#include "Ui.h"
#include "Image.h"
#include "Messages.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

struct ysfx_s;

namespace kal
{
namespace theme { class Passing; }

class JsfxView : public kf::ui::View, private kf::Timer
{
public:
    JsfxView();
    ~JsfxView() override;

    void setEffect (ysfx_s*);

    // Files let go of at this place in the view (Kalibre's own drag, the Finder's):
    // the pointer moved there, the files handed over with the next frame.
    void filesDropped (const std::vector<kf::String>& files, kf::draw::Point at);

    // The last frame as the JSFX drew it, opaque, before the theme (tests).
    kf::draw::Image frame() const;

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    bool keyPressed (const kf::ui::Key&) override;
    bool keyStateChanged (bool isKeyDown) override;
    void mouseMove (const kf::ui::Mouse&) override;
    void mouseEnter (const kf::ui::Mouse&) override;
    void mouseExit (const kf::ui::Mouse&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseWheel (const kf::ui::Mouse&, const kf::ui::Wheel&) override;
    // The keys this JSFX uses itself with Command (Ctrl on Windows and Linux), letters in upper
    // case: its alone, and not the app's too (0251).
    void setCommandKeys (const std::string& keys) { commandKeys = keys; }

    // The mouse pressed on the JSFX's own drawing, or a wheel turned over it (true, before the
    // script hears), and let go (false).
    std::function<void (bool down)> onHand;
    void focusGained() override;
    void focusLost() override;
    void visibilityChanged() override;

    struct Impl;

private:
    void timerCallback() override;
    bool takesCommand (const kf::ui::Key&) const;
    std::string commandKeys;
    std::shared_ptr<Impl> impl;
    std::unique_ptr<theme::Passing> passing;   // a click's change fades in (0207)
};

} // namespace kal
