/*
    DeviceRack - the chosen track's plug-ins, side by side in the lower zone,
    each showing its own window (decision 0002): FabFilter Volcano, Pro-Q and
    Pro-C next to each other, ready to use, with nothing floating.

    Every plug-in window is fitted to the zone, its shape kept (decision
    0058): a resizable one is asked to take the zone's height; one that
    can't, or won't, is shown smaller, the same both ways, never stretched
    and never bigger than it is. If they don't all fit across, the rack
    scrolls sideways: its scroll bar, or a two-finger swipe anywhere over
    it. A panel is kept while its plug-in stays, so adding another doesn't
    make its window again (some went blank).

    The camera button takes a picture of a plug-in's window for the browser
    (decision 0138). The window button moves a plug-in's window out into a window of its own,
    and back (decision 0056). Match Loudness keeps an effect's output as loud
    as its input (decision 0056).

    Each plug-in has a header: its name; the power switch, which deactivates
    it - unloading it from memory and the processor, keeping its settings
    (decision 0010); bypass; and a menu to move or remove it. The order is
    always MIDI effects, instruments, audio effects (decision 0007).

    On the left, the track's modulators (decision 0012): each with its shape
    and its targets' amounts.
*/

#pragma once

#include "Controller.h"
#include "Theme.h"
#include "UiJuce.h"

namespace kal
{

class DevicePanel;
class ModulatorPanel;

class PluginWindow;

class DeviceRack : public juce::Component, public juce::DragAndDropTarget, private juce::ChangeListener, private juce::Timer
{
public:
    // A plug-in's window opens only once its panel is in a window on the screen
    // (on the Mac, where a plug-in measures the window it's put in); elsewhere
    // once it's inside the rack. Tests turn it on to try the Mac's rule.
   #if JUCE_MAC
    static inline bool pluginsNeedAWindow = true;
   #else
    static inline bool pluginsNeedAWindow = false;
   #endif

    // A plug-in dragged from the browser's Plug-ins tab is added where it's
    // dropped, on the track shown (a new one when none is), 0095.
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragEnter (const SourceDetails&) override { dropping = true; repaint(); }
    void itemDragExit (const SourceDetails&) override { dropping = false; repaint(); }
    void itemDropped (const SourceDetails&) override;
    void paintOverChildren (juce::Graphics&) override;
    // Where a drop at `x` (the rack's coordinates) goes in the track's devices.
    int dropIndex (int x) const;

    explicit DeviceRack (Controller&);
    ~DeviceRack() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void rebuild();

    // A menu of every plug-in, by role, for adding to `track`.
    static void addMenu (Controller&, Id track, juce::Component* target);

    // A plug-in's window in a window of its own (decision 0056).
    bool isFloating (Id device) const { return windows.count (device) > 0; }
    PluginWindow* floatingWindow (Id device) const { auto it = windows.find (device); return it != windows.end() ? it->second.get() : nullptr; }   // tests
    void float_ (Id device);
    void dock (Id device);
    void relayout() { layoutStrip(); }
    // The camera button (0138): a picture of the plug-in's window, for the browser.
    void photograph (Id device);
    std::function<void (bool)> onPhotographed;   // tests

    // How wide the rack's view is, and the part of it a panel can be seen in
    // (in the panel's own coordinates).
    int fitWidth() const { return viewport.getMaximumVisibleWidth(); }
    // The + Add and Random column after the last plug-in, with its gap.
    int sideWidth() { return juce::jmax (add.idealWidth(), random.idealWidth()) + theme::px (8) * 2; }
    juce::Rectangle<int> shownArea (const juce::Component& panel) const
    {
        return viewport.getViewArea().translated (-panel.getX(), -panel.getY());
    }

    // Where a device's plug-in window is drawn, in the rack's coordinates, and
    // the window itself (empty and null when it isn't shown here).
    juce::Rectangle<int> panelArea (Id device) const;   // a device's whole panel, in the rack's coordinates
    juce::Rectangle<int> pluginArea (Id device) const;
    juce::AudioProcessorEditor* editorOf (Id device) const;
    // Whether a device's plug-in window in the rack can be drawn now (0142; tests).
    bool onScreen (Id device) const;
    // Whether a device's name fits beside its panel's buttons (0133).
    bool nameFits (Id device) const;

private:
    Controller& c;
    kf::ui::View strip;                       // the devices' panels side by side, then + Add and Random
    uikf::JuceChildren stripPart { strip };   // the panels are JUCE's still
    theme::Viewport viewport;                 // Kalibre's own (0197 layer 4): scrolls the strip
    std::shared_ptr<void> swipes;
    juce::OwnedArray<DevicePanel> panels;
    juce::OwnedArray<ModulatorPanel> modulators;   // Kalibre's own views (0197)
    theme::HouseButton add { "+ Add", "Add a plug-in to this track: a MIDI effect, an instrument or an audio effect." };
    theme::HouseButton random { "Random", "The chosen track's devices replaced by chance, as the top bar's Random does: an instrument if the track plays notes, "
                                          "one or two effects, and now and then a MIDI effect. Shift-click: added to the devices it has. One undo step." };
    Id shownTrack = 0;
    Id reveal = 0;                 // a device just added, kept in view a moment (revealNew)
    juce::uint32 revealUntil = 0;
    void revealNew();
    bool dropping = false;
    juce::String shownShape;
    std::map<Id, std::unique_ptr<PluginWindow>> windows;
    std::map<Id, juce::AudioPluginInstance*> windowFor;

    void layoutStrip();
    void placeEditors();
    void closeStaleWindows();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void timerCallback() override;
};

} // namespace kal
