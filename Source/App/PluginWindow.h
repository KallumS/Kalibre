/*
    PluginWindow - a plug-in's own window in a window of Kalibre's own (0197
    layer 7): the rack's (0056), an X/Y Morph corner's (0114), a Split's
    part's, and the picture taker's (0138). A plug-in Kalibre hosts itself
    is held straight: the view the system draws it in (kf::ui::NativeChild)
    is a child of this window's, nothing of JUCE's between (0199 layer 4).
    Any other device's window (its DevicePanel, or JUCE's hosting's editor in
    the tests that compare the two) is held as JUCE's
    part (uikf::Foreign, put in the window's native view by JUCE's embedding);
    the window takes its size as it changes, and resizes it if it's
    resizable, no smaller than it allows. With KALIBRE_JUCE_WINDOWS=on,
    JUCE's DocumentWindow as before. Closed (its close button, Command-W):
    told to `onClosed`, later; emptied with the plug-in told first, while its
    window is still in this one (0056, 0186).
*/

#pragma once

#include "SettingsWindow.h"
#include "Editors.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

namespace kal
{

class PluginWindow : public SettingsWindow, private juce::ComponentListener
{
public:
    // The window is this one's to close (editors::close: the device told first): a device's
    // panel (DevicePanel), or JUCE's hosting's editor (the tests comparing them, until piece 8).
    PluginWindow (const kf::String& title, juce::Component* editor, std::function<void()> closed);
    // Shown first, the plug-in's window opened once it's on the screen (a
    // plug-in measures the window it's put in, 0110): the picture taker's,
    // in front, with no close button.
    PluginWindow (const kf::String& title, DeviceInstance&, Kind);   // the device's window opened here
    ~PluginWindow() override;

    // The plug-in's window closed, while still in this one; this window empty.
    void empty();
    juce::Component* getContentComponent() const { return content.get(); }   // its plug-in's window
    void closeButtonPressed();   // as its close button
    // Closed: its plug-in's window goes now, then it's hidden; the window itself a little later (0115).
    static void retire (std::unique_ptr<PluginWindow>, int afterMs = -1);
    std::function<void()> onClosed;
    // Every plug-in window there is now: a question steps them aside (ui::present),
    // as it did JUCE's windows that held a plug-in.
    static const std::vector<PluginWindow*>& all();

    struct Held;   // the view holding the plug-in's window

private:
    editors::AnyOwned content;
    bool placing = false;
    void hold (juce::Component*);
    void componentMovedOrResized (juce::Component&, bool moved, bool resized) override;
    void follow (juce::Component&);   // takes its plug-in's window's size
    Held& held();
};

} // namespace kal
