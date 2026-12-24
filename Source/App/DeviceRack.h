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
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#include "Messages.h"
#include "OwnedArray.h"
#include "Maths.h"
#include "Controller.h"
#include "Motion.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

class DevicePanel;
class RackPanel;
class ModulatorPanel;

class PluginWindow;

// Kalibre's own view (kf::ui, 0197 layer 2), its panels too; a plug-in's own
// window is JUCE's part inside its panel until stage 6 (uikf::Foreign).
class DeviceRack : public kf::ui::View, public kf::ui::DropTarget, private kf::ChangeListener, private kf::Timer
{
public:
    // A plug-in's window opens only once its panel is in a window on the screen
    // (on the Mac, where a plug-in measures the window it's put in); elsewhere
    // once it's inside the rack. Tests turn it on to try the Mac's rule.
   #if KF_MAC
    static inline bool pluginsNeedAWindow = true;
   #else
    static inline bool pluginsNeedAWindow = false;
   #endif

    // A plug-in dragged from the browser's Plug-ins tab is added where it's
    // dropped, on the track shown (a new one when none is), 0095.
    bool interestedInDrag (const kf::ui::DragItem&) override;
    void dragEnter (const kf::ui::DragItem&) override { dropping = true; repaint(); }
    void dragExit (const kf::ui::DragItem&) override { dropping = false; repaint(); }
    void dropped (const kf::ui::DragItem&) override;
    void paintOver (kf::draw::Canvas&) override;
    // Where a drop at `x` (the rack's coordinates) goes in the track's devices.
    int dropIndex (int x) const;

    explicit DeviceRack (Controller&);
    ~DeviceRack() override;

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void rebuild();

    // A menu of every plug-in, by role, for adding to `track`, shown beside `target` (at the pointer if none).
    static void addMenu (Controller&, Id track, const kf::ui::View* target);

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
    int sideWidth() { return kf::largest (addButton.idealWidth(), random.idealWidth()) + theme::px (8) * 2; }
    kf::draw::IntRect shownArea (const kf::ui::View& panel) const
    {
        return viewport.getViewArea().translated (-(int) panel.bounds().x, -(int) panel.bounds().y);
    }

    // Where a device's plug-in window is drawn, in the rack's coordinates, and
    // the window itself (empty and null when it isn't shown here).
    kf::draw::IntRect panelArea (Id device) const;   // a device's whole panel, in the rack's coordinates
    kf::draw::IntRect pluginArea (Id device) const;
    DevicePanel* editorOf (Id device) const;
    // Whether a device's plug-in window in the rack can be drawn now (0142; tests).
    bool onScreen (Id device) const;
    // Whether a device's name fits beside its panel's buttons (0133).
    bool nameFits (Id device) const;
    // The panel showing a device, Kalibre's own view (tests: a drop handed on to its plug-in's window, 0116).
    kf::ui::View* panelOf (Id device) const;

private:
    Controller& c;
    kf::ui::View strip;                       // the devices' panels side by side, then + Add and Random
    theme::Viewport viewport;                 // Kalibre's own (0197 layer 4): scrolls the strip
    std::shared_ptr<void> swipes;
    kf::OwnedArray<RackPanel> panels;          // Kalibre's own views (0197 layer 2)
    kf::OwnedArray<ModulatorPanel> modulators;   // Kalibre's own views (0197)
    theme::HouseButton addButton { "+ Add", "Add a plug-in to this track: a MIDI effect, an instrument or an audio effect." };
    theme::HouseButton random { "Random", "The chosen track's devices replaced by chance, as the top bar's Random does: an instrument if the track plays notes, "
                                          "one or two effects, and now and then a MIDI effect. Shift-click: added to the devices it has. One undo step." };
    Id shownTrack = 0;
    Id reveal = 0;                 // a device just added, kept in view a moment (revealNew)
    std::uint32_t revealUntil = 0;
    void revealNew (kf::draw::IntRect place);
    bool dropping = false;
    kf::String shownShape;
    std::map<Id, std::unique_ptr<PluginWindow>> windows;
    std::map<Id, DeviceInstance*> windowFor;   // the device each window shows
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // gone with the rack: a picture's delayed call checks it

    // A device added or taken out: those after it slide along from where they were, and the new
    // one's panel fades in (0207).
    std::map<Id, float> slidFrom;                // where each was; 0: the + Add button
    std::set<Id> arriving;
    kf::ui::Motion slide { *this, 1.0f, [this] { layoutStrip(); repaint(); } };
    void layoutStrip();
    void placeEditors();
    void closeStaleWindows();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback() override;
};

} // namespace kal
