/*
    PluginApartWindow - a plug-in's own window when it plays apart (decision
    0192, layer 3; docs/framework/plugins-apart.md, "Its window").

    The plug-in's window can't be put inside Kalibre's from another process on
    the Mac, so on every system the helper shows it in a frameless window of
    its own, kept exactly over the place Kalibre shows it: the rack's panel or
    a window of its own. Inside, the rack's own PluginClip shrinks and cuts it
    as it does in Kalibre (0058), so it looks the same.

    - Kalibre's side, the stand-in's editor (makeEditor): the plug-in's size,
      for the rack to fit and place as any other. About 60 times a second it
      writes where it's shown into the sound line's memory (wire::Window); it
      never waits for the helper to do so.
    - The helper's side (Host): the plug-in's window in its frameless one,
      moved there when Kalibre's writing says. On the Mac that's an NSPanel
      that takes keys without coming in front of Kalibre as an app; on Windows
      a window owned by Kalibre's; on Linux one transient for Kalibre's.
    - Keys the plug-in doesn't use go back to Kalibre's window (Space plays);
      the plug-in resizing itself is told to Kalibre's side, which resizes.
*/

#pragma once
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "PluginApartWire.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Editors.h"
#include "Streams.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <functional>

#include <memory>

namespace kal
{
class PluginApart;

namespace apartwindow
{
// Kalibre's side: the stand-in's editor, from the helper's answer to OpenWindow.
DevicePanel* makeEditor (DeviceInstance& holder, PluginApart&, wire::Window&, const std::string& opened);

// The helper's side: the plug-in's own window, shown where Kalibre says.
class Host
{
public:
    virtual ~Host() = default;
    static std::unique_ptr<Host> open (DeviceInstance&, wire::Window&);            // Kalibre's own device
    // Another window, not a device's panel: JUCE's hosting's editor, when a test asked
    // (Tests/App/JucePlayed.h holds it, until piece 8). Shown as it is, not shrunk.
    struct Other
    {
        virtual ~Other() = default;
        virtual kf::ui::View& view() = 0;                    // what's shown, at the window's size
        virtual bool resizable() = 0;
        virtual std::optional<editors::Limits> limits() = 0;
        virtual void setSize (kf::draw::IntRect& want) = 0;  // kept to what it allows; `want` the size it took
        virtual void setScale (float) = 0;
        virtual void forget() {}                             // its window's about to go, still in this one
        std::function<void()> resizedItself;                 // to tell when it's resized itself
    };
    static std::unique_ptr<Host> open (std::function<std::unique_ptr<Other>()> opener, wire::Window&);
    virtual void writeOpened (kf::OutputStream&) = 0;                       // its size and limits
    virtual void resize (int width, int height, kf::OutputStream& answer) = 0; // the size it took
    virtual void scale (float, kf::OutputStream& answer) = 0;
    virtual void picture (kf::OutputStream& answer) = 0;                     // a PNG of it as shown
    virtual DevicePanel* panelShown() = 0;                       // the device's panel it shows (none: the tests' JUCE editor)
};

// Each system's own (PluginApartWindowMac.mm on the Mac; PluginApartWindow.cpp elsewhere).
int64_t ownerOf (void* nativeView);    // Kalibre's window (its native view's), as the helper names it
bool onShownSpace (void* nativeView);  // the Mac: on the Space being shown (elsewhere, true)
#if KF_MAC
// The helper's window (a bare kf::ui::MacWindow, a panel) placed just over Kalibre's.
void placePanel (void* nsWindow, juce::Rectangle<int> onScreen, int64_t above, bool visible, bool reorder);
#else
void setOwner (void* nativeWindow, int64_t owner);   // kept over Kalibre's window, hidden with it
#endif
} // namespace apartwindow
} // namespace kal
