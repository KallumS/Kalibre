/*
    Resizing - a view's size limits and the corner to drag it by (0199 layer 7,
    piece 6, step 4).

    Ported from JUCE 9.0.5 (AGPLv3), rule for rule: BoundsConstrainer is JUCE's
    ComponentBoundsConstrainer (its size limits, how much of it must stay in
    view, a fixed shape, and which edge is being dragged), and ResizableCorner
    is its ResizableCornerComponent (a corner at the bottom right that resizes
    a view through its limits). A device's panel uses both (DevicePanel), as
    JUCE's AudioProcessorEditor did. A test holds them to JUCE's on the same
    steps (Tests/App/TestDevicePanel.cpp, Tests/App/TestResizing.cpp).
*/

#pragma once

#include "Controls.h"
#include "Draw.h"
#include "Ui.h"

namespace kf::ui
{

class BoundsConstrainer
{
public:
    BoundsConstrainer() = default;
    virtual ~BoundsConstrainer() = default;

    void setMinimumWidth (int w) noexcept { minW = w; }
    int getMinimumWidth() const noexcept { return minW; }
    void setMaximumWidth (int w) noexcept { maxW = w; }
    int getMaximumWidth() const noexcept { return maxW; }
    void setMinimumHeight (int h) noexcept { minH = h; }
    int getMinimumHeight() const noexcept { return minH; }
    void setMaximumHeight (int h) noexcept { maxH = h; }
    int getMaximumHeight() const noexcept { return maxH; }
    void setMinimumSize (int minimumWidth, int minimumHeight) noexcept;
    void setMaximumSize (int maximumWidth, int maximumHeight) noexcept;
    void setSizeLimits (int minimumWidth, int minimumHeight, int maximumWidth, int maximumHeight) noexcept;

    // How much must stay in view when it's moved off each edge (0: no limit).
    void setMinimumOnscreenAmounts (int whenOffTheTop, int whenOffTheLeft, int whenOffTheBottom, int whenOffTheRight) noexcept;
    int getMinimumWhenOffTheTop() const noexcept { return minOffTop; }
    int getMinimumWhenOffTheLeft() const noexcept { return minOffLeft; }
    int getMinimumWhenOffTheBottom() const noexcept { return minOffBottom; }
    int getMinimumWhenOffTheRight() const noexcept { return minOffRight; }

    // Width over height kept (0: any shape).
    void setFixedAspectRatio (double widthOverHeight) noexcept;
    double getFixedAspectRatio() const noexcept { return aspectRatio; }

    // New bounds kept to the limits, `old` what it was, `limits` what it's in (its parent's
    // size), the stretching flags the edges being dragged.
    virtual void checkBounds (draw::IntRect& bounds, const draw::IntRect& old, const draw::IntRect& limits,
                              bool isStretchingTop, bool isStretchingLeft, bool isStretchingBottom, bool isStretchingRight);
    virtual void resizeStart() {}
    virtual void resizeEnd() {}

    // A view given new bounds, kept to the limits (its parent's size its limits; none:
    // no limit), then set (applyBoundsToView).
    void setBoundsForView (View&, draw::IntRect targetBounds, bool isStretchingTop, bool isStretchingLeft,
                           bool isStretchingBottom, bool isStretchingRight);
    void checkViewBounds (View& v) { setBoundsForView (v, boundsOf (v), false, false, false, false); }
    virtual void applyBoundsToView (View& v, draw::IntRect bounds) { v.setBounds (bounds.toFloat()); }

    static draw::IntRect boundsOf (const View& v);

private:
    int minW = 0, maxW = 0x3fffffff, minH = 0, maxH = 0x3fffffff;
    int minOffTop = 0, minOffLeft = 0, minOffBottom = 0, minOffRight = 0;
    double aspectRatio = 0.0;
};

class ResizableCorner : public View
{
public:
    // The view it resizes (not owned), through its limits if it has them.
    ResizableCorner (View* viewToResize, BoundsConstrainer* constrainer);

    void paint (draw::Canvas&) override;
    void mouseEnter (const Mouse&) override { over = true; repaint(); }
    void mouseExit (const Mouse&) override { over = false; repaint(); }
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    bool hitTest (draw::Point) const override;

private:
    View* target;
    BoundsConstrainer* constrainer;
    draw::IntRect original;
    bool over = false, down = false;
};

} // namespace kf::ui
