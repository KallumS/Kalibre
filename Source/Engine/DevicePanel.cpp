#include "DevicePanel.h"
#include "DeviceInstance.h"

namespace kal
{

DevicePanel::DevicePanel (DeviceInstance& d) : device (d)
{
    attachConstrainer (&defaultConstrainer);
    addWatcher (&watch);
}

DevicePanel::~DevicePanel()
{
    device.panelGone (this);
    removeWatcher (&watch);
    if (resizableCorner != nullptr) remove (*resizableCorner);
}

void DevicePanel::setResizable (bool allowHostToResize, bool useBottomRightCornerResizer)
{
    resizableByHost = allowHostToResize;
    const auto hasResizableCorner = resizableCorner != nullptr;
    if (useBottomRightCornerResizer != hasResizableCorner)
    {
        if (useBottomRightCornerResizer) attachResizableCornerComponent();
        else { remove (*resizableCorner); resizableCorner = nullptr; }
    }
}

void DevicePanel::setResizeLimits (int newMinimumWidth, int newMinimumHeight, int newMaximumWidth, int newMaximumHeight) noexcept
{
    // One of its own: these are ignored (JUCE asserts).
    if (constrainer != nullptr && constrainer != &defaultConstrainer) return;
    resizableByHost = (newMinimumWidth != newMaximumWidth || newMinimumHeight != newMaximumHeight);
    defaultConstrainer.setSizeLimits (newMinimumWidth, newMinimumHeight, newMaximumWidth, newMaximumHeight);
    if (constrainer == nullptr) setConstrainer (&defaultConstrainer);
    if (resizableCorner != nullptr) attachResizableCornerComponent();
    setBoundsConstrained (getBounds());
}

void DevicePanel::setConstrainer (kf::ui::BoundsConstrainer* newConstrainer)
{
    if (constrainer != newConstrainer)
    {
        attachConstrainer (newConstrainer);
        if (constrainer != nullptr)
            resizableByHost = (newConstrainer->getMinimumWidth() != newConstrainer->getMaximumWidth()
                               || newConstrainer->getMinimumHeight() != newConstrainer->getMaximumHeight());
        if (resizableCorner != nullptr) attachResizableCornerComponent();
    }
}

void DevicePanel::attachConstrainer (kf::ui::BoundsConstrainer* newConstrainer)
{
    if (constrainer != newConstrainer)
    {
        constrainer = newConstrainer;
        if (onLimitsChanged) onLimitsChanged (constrainer);
    }
}

void DevicePanel::attachResizableCornerComponent()
{
    if (resizableCorner != nullptr) remove (*resizableCorner);
    resizableCorner = std::make_unique<kf::ui::ResizableCorner> (this, constrainer);
    resizableCorner->setVisible (false);   // JUCE's addChildComponent
    add (*resizableCorner);
    resizableCorner->setAlwaysOnTop (true);
    editorResized (true);
}

void DevicePanel::setBoundsConstrained (kf::draw::IntRect newBounds)
{
    if (constrainer == nullptr)
    {
        setBounds (newBounds);
        return;
    }
    auto currentBounds = getBounds();
    constrainer->setBoundsForView (*this, newBounds,
                                   newBounds.getY() != currentBounds.getY() && newBounds.getBottom() == currentBounds.getBottom(),
                                   newBounds.getX() != currentBounds.getX() && newBounds.getRight() == currentBounds.getRight(),
                                   newBounds.getY() == currentBounds.getY() && newBounds.getBottom() != currentBounds.getBottom(),
                                   newBounds.getX() == currentBounds.getX() && newBounds.getRight() != currentBounds.getRight());
}

void DevicePanel::editorResized (bool wasResized)
{
    if (! wasResized) return;
    // JUCE hid it when its window was full screen; a panel is never its own window here.
    if (resizableCorner != nullptr)
    {
        resizableCorner->setVisible (true);
        const int resizerSize = 18;
        resizableCorner->setBounds ((float) (getWidth() - resizerSize), (float) (getHeight() - resizerSize), (float) resizerSize, (float) resizerSize);
    }
}

void DevicePanel::setScaleFactor (float newScale)
{
    hostScale = newScale;
    editorResized (true);
}

} // namespace kal
