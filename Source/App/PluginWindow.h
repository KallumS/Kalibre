/*
    PluginWindow - a plug-in's own window in a window of Kalibre's own (0197
    layer 7): the rack's (0056), an X/Y Morph corner's (0114), a Split's
    part's, and the picture taker's (0138). A plug-in Kalibre hosts itself
    is held straight: the view the system draws it in (kf::ui::NativeChild)
    is a child of this window's, nothing of JUCE's between (0199 layer 4).
    Every device's window is a view of Kalibre's own since 0199 layer 7, piece
    6 (its DevicePanel), held straight too; JUCE's hosting's editor, in the
    tests that compare the two, is held as JUCE's part (uikf::Foreign, put in
    the window's native view by JUCE's embedding). The window takes its size
    as it changes, and resizes it if it's resizable, no smaller than it
    allows. Closed (its close button, Command-W):
    told to `onClosed`, later; emptied with the plug-in told first, while its
    window is still in this one (0056, 0186).
*/

#pragma once

#include "SettingsWindow.h"
#include "Editors.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace kal
{

class PluginWindow : public SettingsWindow, private juce::ComponentListener, private kf::ui::View::Watcher
{
public:
    // The window is this one's to close (editors::close: the device told first).
    PluginWindow (const kf::String& title, DevicePanel* panel, std::function<void()> closed);
    // JUCE's hosting's editor (the tests comparing the two, until piece 8); a device's
    // panel carried for the tests is taken out of its carrier and held straight.
    PluginWindow (const kf::String& title, juce::Component* other, std::function<void()> closed);
    // Shown first, the plug-in's window opened once it's on the screen (a
    // plug-in measures the window it's put in, 0110): the picture taker's,
    // in front, with no close button.
    PluginWindow (const kf::String& title, DeviceInstance&, Kind);   // the device's window opened here
    ~PluginWindow() override;

    // The plug-in's window closed, while still in this one; this window empty.
    void empty();
    // What it shows: the device's panel, or (the tests) JUCE's editor; neither once emptied.
    DevicePanel* panel() const { return devicePanel.get(); }
    juce::Component* otherContent() const { return other.get(); }
    bool hasContent() const { return devicePanel != nullptr || other != nullptr; }
    void closeButtonPressed();   // as its close button
    // Closed: its plug-in's window goes now, then it's hidden; the window itself a little later (0115).
    static void retire (std::unique_ptr<PluginWindow>, int afterMs = -1);
    std::function<void()> onClosed;
    // Every plug-in window there is now: a question steps them aside (ui::present),
    // as it did JUCE's windows that held a plug-in.
    static const std::vector<PluginWindow*>& all();

    struct Held;   // the view holding the plug-in's window

private:
    editors::Owned devicePanel;
    editors::AnyOwned other;
    bool placing = false;
    void hold (DevicePanel*);
    void holdOther (juce::Component*);
    void componentMovedOrResized (juce::Component&, bool moved, bool resized) override;
    void viewMovedOrResized (kf::ui::View&, bool moved, bool resized) override;
    void follow (int width, int height);   // takes its plug-in's window's size
    Held& held();
};

} // namespace kal
