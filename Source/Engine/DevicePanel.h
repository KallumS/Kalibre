/*
    DevicePanel - a device's window of Kalibre's own (0199 layer 7, piece 5c, step 5;
    a view of Kalibre's own since piece 6, step 4).

    What a device shows in the rack or a window of its own: a built-in device's
    panel, a hosted plug-in's own view, or a plug-in apart's helper's window. Until
    piece 5c each was JUCE's AudioProcessorEditor, made on JUCE's view of the
    device; then it belonged to the device itself (`DeviceInstance`), still a JUCE
    component; since piece 6 it's a kf::ui::View, and what's left of JUCE in a
    plug-in's own view is held inside it (uikf::Foreign) until step 5.

    Its resizing is JUCE's AudioProcessorEditor's, rule for rule (ported from
    JUCE 9.0.5, AGPLv3): resizable by the host only when its limits allow it, a
    corner to drag when asked for (kf::ui::ResizableCorner), its bounds kept to
    its limits when set through setBoundsConstrained (kf::ui::BoundsConstrainer),
    the window it's in told the limits (onLimitsChanged, where JUCE told its
    window's peer), and a host's scale kept (scale()). A test holds the two to
    the same answers (Tests/App/TestDevicePanel.cpp).

    A device has one active panel at a time, as JUCE's processor has one active
    editor: `DeviceInstance::createEditorAndMakeActive` makes it, and the panel
    tells its device when it goes.
*/

#pragma once

#include "Resizing.h"
#include "Ui.h"
#include "Weak.h"

#include <functional>
#include <memory>

namespace kal
{

class DeviceInstance;

class DevicePanel : public kf::ui::View
{
public:
    explicit DevicePanel (DeviceInstance& d);
    ~DevicePanel() override;
    DevicePanel (const DevicePanel&) = delete;
    DevicePanel& operator= (const DevicePanel&) = delete;

    // The device it shows (JUCE's `processor`).
    DeviceInstance& device;

    // Whether the host may resize it, and whether it has a corner of its own to drag.
    void setResizable (bool allowHostToResize, bool useBottomRightCornerResizer);
    bool isResizable() const noexcept { return resizableByHost; }
    // Its size limits (the default constrainer's); resizable unless they're one size.
    void setResizeLimits (int minimumWidth, int minimumHeight, int maximumWidth, int maximumHeight) noexcept;
    void setConstrainer (kf::ui::BoundsConstrainer*);
    kf::ui::BoundsConstrainer* getConstrainer() noexcept { return constrainer; }
    // New bounds kept to its limits, the side being dragged as JUCE's works it out.
    void setBoundsConstrained (kf::draw::IntRect newBounds);
    // The host's scale for it (a plug-in's own view may take it itself).
    virtual void setScaleFactor (float newScale);
    float scale() const noexcept { return hostScale; }

    // A child shown (JUCE's addAndMakeVisible: Kalibre's controls with JUCE's names start hidden).
    void addAndMakeVisible (kf::ui::View& v, int index = -1) { v.setVisible (true); add (v, index); }
    void addChildComponent (kf::ui::View& v, int index = -1) { add (v, index); }

    // JUCE's names for its place, in whole points.
    kf::draw::IntRect getBounds() const { return kf::ui::BoundsConstrainer::boundsOf (*this); }
    kf::draw::IntRect getLocalBounds() const { return { getWidth(), getHeight() }; }
    void setBounds (kf::draw::IntRect r) { View::setBounds (r.toFloat()); }
    void setBounds (int x, int y, int w, int h) { View::setBounds ((float) x, (float) y, (float) w, (float) h); }
    void setTopLeftPosition (int x, int y) { View::setBounds ((float) x, (float) y, bounds().w, bounds().h); }
    using View::setBounds;

    // Told just before it's closed, while it's still where it's shown: a plug-in's own
    // view tells the plug-in its window's going then, as VST3 asks (0186), before
    // whatever carries it lets go (editors::close, editors::Carrier).
    virtual void closing() {}

    // The window it's in is told its limits when they change (JUCE told its window's peer).
    std::function<void (kf::ui::BoundsConstrainer*)> onLimitsChanged;
    // Its corner, while it has one (tests).
    kf::ui::ResizableCorner* corner() const { return resizableCorner.get(); }

private:
    struct Watch final : public kf::ui::View::Watcher
    {
        explicit Watch (DevicePanel& p) : panel (p) {}
        void viewMovedOrResized (kf::ui::View&, bool, bool wasResized) override { panel.editorResized (wasResized); }
        DevicePanel& panel;
    };

    void editorResized (bool wasResized);
    void attachConstrainer (kf::ui::BoundsConstrainer*);
    void attachResizableCornerComponent();

    Watch watch { *this };
    bool resizableByHost = false;
    kf::ui::BoundsConstrainer defaultConstrainer;
    kf::ui::BoundsConstrainer* constrainer = nullptr;
    std::unique_ptr<kf::ui::ResizableCorner> resizableCorner;
    float hostScale = 1.0f;

    // kf::WeakReference<DevicePanel>: watched, not owned (JUCE's SafePointer), where others may close it.
    KF_DECLARE_WEAK_REFERENCEABLE (DevicePanel)
};

} // namespace kal
