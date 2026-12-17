/*
    DevicePanel - a device's window of Kalibre's own (0199 layer 7, piece 5c, step 5).

    What a device shows in the rack or a window of its own: a built-in device's
    panel, a hosted plug-in's own view, or a plug-in apart's helper's window. Until
    now each was JUCE's AudioProcessorEditor, made on JUCE's view of the device;
    now it belongs to the device itself (`DeviceInstance`), and is still a JUCE
    component inside until piece 6 makes Kalibre's views their own.

    Its resizing is JUCE's AudioProcessorEditor's, rule for rule (ported from
    JUCE 9.0.5, AGPLv3): resizable by the host only when its limits allow it, a
    corner to drag when asked for, its bounds kept to its limits when set
    through setBoundsConstrained, its window's peer told the limits, and a
    host's scale applied as a transform. A test holds the two to the same
    answers (Tests/App/TestDevicePanel.cpp).

    A device has one active panel at a time, as JUCE's processor has one active
    editor: `DeviceInstance::createEditorAndMakeActive` makes it, and the panel
    tells its device when it goes.
*/

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace kal
{

class DeviceInstance;

class DevicePanel : public juce::Component
{
public:
    explicit DevicePanel (DeviceInstance& d);
    ~DevicePanel() override;

    // The device it shows (JUCE's `processor`).
    DeviceInstance& device;

    // Whether the host may resize it, and whether it has a corner of its own to drag.
    void setResizable (bool allowHostToResize, bool useBottomRightCornerResizer);
    bool isResizable() const noexcept { return resizableByHost; }
    // Its size limits (the default constrainer's); resizable unless they're one size.
    void setResizeLimits (int minimumWidth, int minimumHeight, int maximumWidth, int maximumHeight) noexcept;
    void setConstrainer (juce::ComponentBoundsConstrainer*);
    juce::ComponentBoundsConstrainer* getConstrainer() noexcept { return constrainer; }
    // New bounds kept to its limits, the side being dragged as JUCE's works it out.
    void setBoundsConstrained (juce::Rectangle<int> newBounds);
    // The host's scale for it (a plug-in's own view may take it itself).
    virtual void setScaleFactor (float newScale);

private:
    struct Listener final : public juce::ComponentListener
    {
        explicit Listener (DevicePanel& p) : panel (p) {}
        void componentMovedOrResized (juce::Component&, bool, bool wasResized) override { panel.editorResized (wasResized); }
        void componentParentHierarchyChanged (juce::Component&) override { panel.updatePeer(); }
        DevicePanel& panel;
    };

    void editorResized (bool wasResized);
    void updatePeer();
    void attachConstrainer (juce::ComponentBoundsConstrainer*);
    void attachResizableCornerComponent();

    std::unique_ptr<Listener> resizeListener;
    bool resizableByHost = false;
    juce::ComponentBoundsConstrainer defaultConstrainer;
    juce::ComponentBoundsConstrainer* constrainer = nullptr;
    std::unique_ptr<juce::ResizableCornerComponent> resizableCorner;
    juce::AffineTransform hostScaleTransform;

    JUCE_DECLARE_NON_COPYABLE (DevicePanel)
};

} // namespace kal
