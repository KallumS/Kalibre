/*
    DevicePanel - a device's window of Kalibre's own (0199 layer 7, piece 5c, step 5;
    a view of Kalibre's own since piece 6, step 4).

    What a device shows in the rack or a window of its own: a built-in device's
    panel, a hosted plug-in's own view, or a plug-in apart's helper's window. It
    belongs to the device (`DeviceInstance`) and is a kf::ui::View.

    Its size: resizable by the host only when its limits aren't one size, a
    corner to drag (18 points square, over everything) when asked for
    (kf::ui::ResizableCorner), its bounds kept to its limits when set through
    setBoundsConstrained (kf::ui::BoundsConstrainer), the window it's in told
    whenever its limits are others (onLimitsChanged), and a host's scale kept
    (scale()). Tests/App/TestDevicePanel.cpp holds it to the kept answers.

    A device has one active panel at a time:
    `DeviceInstance::createEditorAndMakeActive` makes it, and the panel tells
    its device when it goes.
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

    // The device it shows.
    DeviceInstance& device;

    // Whether the host may resize it, and whether it has a corner of its own to drag.
    void setResizable (bool allowHostToResize, bool useBottomRightCornerResizer);
    bool isResizable() const noexcept { return hostResizes; }
    // Its size limits (the default constrainer's); resizable unless they're one size.
    void setResizeLimits (int minimumWidth, int minimumHeight, int maximumWidth, int maximumHeight) noexcept;
    void setConstrainer (kf::ui::BoundsConstrainer*);
    kf::ui::BoundsConstrainer* getConstrainer() noexcept { return limitsNow; }
    // New bounds kept to its limits; a side that moved while the one across from it
    // stayed is the side being dragged.
    void setBoundsConstrained (kf::draw::IntRect newBounds);
    // The host's scale for it (a plug-in's own view may take it itself).
    virtual void setScaleFactor (float newScale);
    float scale() const noexcept { return hostScale; }

    // A child shown (the app's controls start hidden), or added as it is.
    void addAndMakeVisible (kf::ui::View& v, int index = -1) { v.setVisible (true); add (v, index); }
    void addChildComponent (kf::ui::View& v, int index = -1) { add (v, index); }

    // Its place, in whole points, by the names the panels call.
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

    // The window it's in is told its limits when they're others.
    std::function<void (kf::ui::BoundsConstrainer*)> onLimitsChanged;
    // Its corner, while it has one (tests).
    kf::ui::ResizableCorner* corner() const { return cornerView.get(); }

private:
    struct Watch final : public kf::ui::View::Watcher
    {
        explicit Watch (DevicePanel& p) : panel (p) {}
        void viewMovedOrResized (kf::ui::View&, bool, bool resized) override { if (resized) panel.placeCorner(); }
        DevicePanel& panel;
    };

    void placeCorner();
    void useLimits (kf::ui::BoundsConstrainer*);
    void newCorner();

    Watch watch { *this };
    bool hostResizes = false;
    kf::ui::BoundsConstrainer ownLimits;
    kf::ui::BoundsConstrainer* limitsNow = nullptr;
    std::unique_ptr<kf::ui::ResizableCorner> cornerView;
    float hostScale = 1.0f;

    // kf::WeakReference<DevicePanel>: watched, not owned, where others may close it.
    KF_DECLARE_WEAK_REFERENCEABLE (DevicePanel)
};

} // namespace kal
