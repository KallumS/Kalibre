// DevicePanel: see DevicePanel.h.
#include "DevicePanel.h"
#include "DeviceInstance.h"

namespace kal
{
namespace
{
constexpr int cornerSize = 18;

// Limits that leave more than one size.
bool resizesBetween (const kf::ui::BoundsConstrainer& c)
{
    return c.getMinimumWidth() != c.getMaximumWidth() || c.getMinimumHeight() != c.getMaximumHeight();
}
} // namespace

DevicePanel::DevicePanel (DeviceInstance& d) : device (d)
{
    useLimits (&ownLimits);
    addWatcher (&watch);
}

DevicePanel::~DevicePanel()
{
    device.panelGone (this);
    removeWatcher (&watch);
    if (cornerView != nullptr) remove (*cornerView);
}

void DevicePanel::setResizable (bool allowHostToResize, bool useBottomRightCornerResizer)
{
    hostResizes = allowHostToResize;
    if (useBottomRightCornerResizer == (cornerView != nullptr)) return;
    if (useBottomRightCornerResizer)
        newCorner();
    else
    {
        remove (*cornerView);
        cornerView = nullptr;
    }
}

// Its own limits (ignored while it uses another's): resizable unless they're one size;
// its corner made again on them, and its bounds kept to them.
void DevicePanel::setResizeLimits (int newMinimumWidth, int newMinimumHeight, int newMaximumWidth, int newMaximumHeight) noexcept
{
    if (limitsNow != nullptr && limitsNow != &ownLimits) return;
    hostResizes = newMinimumWidth != newMaximumWidth || newMinimumHeight != newMaximumHeight;
    ownLimits.setSizeLimits (newMinimumWidth, newMinimumHeight, newMaximumWidth, newMaximumHeight);
    if (limitsNow == nullptr) setConstrainer (&ownLimits);
    if (cornerView != nullptr) newCorner();
    setBoundsConstrained (getBounds());
}

void DevicePanel::setConstrainer (kf::ui::BoundsConstrainer* newConstrainer)
{
    if (limitsNow == newConstrainer) return;
    useLimits (newConstrainer);
    if (limitsNow != nullptr) hostResizes = resizesBetween (*newConstrainer);
    if (cornerView != nullptr) newCorner();
}

void DevicePanel::useLimits (kf::ui::BoundsConstrainer* newLimits)
{
    if (limitsNow == newLimits) return;
    limitsNow = newLimits;
    if (onLimitsChanged) onLimitsChanged (limitsNow);
}

// A corner on the limits now, in front of everything, placed at once.
void DevicePanel::newCorner()
{
    if (cornerView != nullptr) remove (*cornerView);
    cornerView = std::make_unique<kf::ui::ResizableCorner> (this, limitsNow);
    cornerView->setVisible (false);
    add (*cornerView);
    cornerView->setAlwaysOnTop (true);
    placeCorner();
}

void DevicePanel::setBoundsConstrained (kf::draw::IntRect newBounds)
{
    if (limitsNow == nullptr)
    {
        setBounds (newBounds);
        return;
    }
    const auto now = getBounds();
    // One side moved and the one across from it kept: that side is dragged.
    const auto dragged = [] (int side, int nowSide, int across, int nowAcross) { return side != nowSide && across == nowAcross; };
    limitsNow->setBoundsForView (*this, newBounds,
                                 dragged (newBounds.getY(), now.getY(), newBounds.getBottom(), now.getBottom()),
                                 dragged (newBounds.getX(), now.getX(), newBounds.getRight(), now.getRight()),
                                 dragged (newBounds.getBottom(), now.getBottom(), newBounds.getY(), now.getY()),
                                 dragged (newBounds.getRight(), now.getRight(), newBounds.getX(), now.getX()));
}

// The corner, if it has one, shown in its bottom right.
void DevicePanel::placeCorner()
{
    if (cornerView == nullptr) return;
    cornerView->setVisible (true);
    cornerView->setBounds ((float) (getWidth() - cornerSize), (float) (getHeight() - cornerSize), (float) cornerSize, (float) cornerSize);
}

void DevicePanel::setScaleFactor (float newScale)
{
    hostScale = newScale;
    placeCorner();
}

} // namespace kal
