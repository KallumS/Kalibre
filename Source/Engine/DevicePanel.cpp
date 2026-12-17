#include "DevicePanel.h"
#include "DeviceInstance.h"

namespace kal
{

// JUCE's AudioProcessorEditor (JUCE 9.0.5, AGPLv3), step for step: its initialise().
DevicePanel::DevicePanel (DeviceInstance& d) : device (d)
{
    attachConstrainer (&defaultConstrainer);
    resizeListener = std::make_unique<Listener> (*this);
    addComponentListener (resizeListener.get());
}

DevicePanel::~DevicePanel()
{
    // What JUCE's editor asked its host to do (editorBeingDeleted): no longer the device's.
    device.panelGone (this);
    removeComponentListener (resizeListener.get());
}

void DevicePanel::setResizable (bool allowHostToResize, bool useBottomRightCornerResizer)
{
    resizableByHost = allowHostToResize;
    const auto hasResizableCorner = resizableCorner != nullptr;
    if (useBottomRightCornerResizer != hasResizableCorner)
    {
        if (useBottomRightCornerResizer) attachResizableCornerComponent();
        else resizableCorner = nullptr;
    }
}

void DevicePanel::setResizeLimits (int newMinimumWidth, int newMinimumHeight, int newMaximumWidth, int newMaximumHeight) noexcept
{
    // With a constrainer of its own set, these have no effect (JUCE asserts).
    if (constrainer != nullptr && constrainer != &defaultConstrainer) return;
    resizableByHost = (newMinimumWidth != newMaximumWidth || newMinimumHeight != newMaximumHeight);
    defaultConstrainer.setSizeLimits (newMinimumWidth, newMinimumHeight, newMaximumWidth, newMaximumHeight);
    if (constrainer == nullptr) setConstrainer (&defaultConstrainer);
    if (resizableCorner != nullptr) attachResizableCornerComponent();
    setBoundsConstrained (getBounds());
}

void DevicePanel::setConstrainer (juce::ComponentBoundsConstrainer* newConstrainer)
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

void DevicePanel::attachConstrainer (juce::ComponentBoundsConstrainer* newConstrainer)
{
    if (constrainer != newConstrainer)
    {
        constrainer = newConstrainer;
        updatePeer();
    }
}

void DevicePanel::attachResizableCornerComponent()
{
    resizableCorner = std::make_unique<juce::ResizableCornerComponent> (this, constrainer);
    Component::addChildComponent (resizableCorner.get());
    resizableCorner->setAlwaysOnTop (true);
    editorResized (true);
}

void DevicePanel::setBoundsConstrained (juce::Rectangle<int> newBounds)
{
    if (constrainer == nullptr)
    {
        setBounds (newBounds);
        return;
    }
    auto currentBounds = getBounds();
    constrainer->setBoundsForComponent (this, newBounds,
                                        newBounds.getY() != currentBounds.getY() && newBounds.getBottom() == currentBounds.getBottom(),
                                        newBounds.getX() != currentBounds.getX() && newBounds.getRight() == currentBounds.getRight(),
                                        newBounds.getY() == currentBounds.getY() && newBounds.getBottom() != currentBounds.getBottom(),
                                        newBounds.getX() == currentBounds.getX() && newBounds.getRight() != currentBounds.getRight());
}

void DevicePanel::editorResized (bool wasResized)
{
    if (! wasResized) return;
    bool resizerHidden = false;
    if (auto* peer = getPeer()) resizerHidden = peer->isFullScreen() || peer->isKioskMode();
    if (resizableCorner != nullptr)
    {
        resizableCorner->setVisible (! resizerHidden);
        const int resizerSize = 18;
        resizableCorner->setBounds (getWidth() - resizerSize, getHeight() - resizerSize, resizerSize, resizerSize);
    }
}

void DevicePanel::updatePeer()
{
    if (isOnDesktop())
        if (auto* peer = getPeer()) peer->setConstrainer (constrainer);
}

void DevicePanel::setScaleFactor (float newScale)
{
    hostScaleTransform = juce::AffineTransform::scale (newScale);
    setTransform (hostScaleTransform);
    editorResized (true);
}

} // namespace kal
