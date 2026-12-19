#include "Resizing.h"

#include "Maths.h"

#include <cmath>
#include <cstdlib>

namespace kf::ui
{

// ---- BoundsConstrainer: JUCE's ComponentBoundsConstrainer ----

void BoundsConstrainer::setMinimumSize (int minimumWidth, int minimumHeight) noexcept
{
    minW = minimumWidth;
    minH = minimumHeight;
    if (minW > maxW) maxW = minW;
    if (minH > maxH) maxH = minH;
}

void BoundsConstrainer::setMaximumSize (int maximumWidth, int maximumHeight) noexcept
{
    maxW = kf::largest (minW, maximumWidth);
    maxH = kf::largest (minH, maximumHeight);
}

void BoundsConstrainer::setSizeLimits (int minimumWidth, int minimumHeight, int maximumWidth, int maximumHeight) noexcept
{
    minW = kf::largest (0, minimumWidth);
    minH = kf::largest (0, minimumHeight);
    maxW = kf::largest (minW, maximumWidth);
    maxH = kf::largest (minH, maximumHeight);
}

void BoundsConstrainer::setMinimumOnscreenAmounts (int whenOffTheTop, int whenOffTheLeft, int whenOffTheBottom, int whenOffTheRight) noexcept
{
    minOffTop = whenOffTheTop;
    minOffLeft = whenOffTheLeft;
    minOffBottom = whenOffTheBottom;
    minOffRight = whenOffTheRight;
}

void BoundsConstrainer::setFixedAspectRatio (double widthOverHeight) noexcept
{
    aspectRatio = kf::largest (0.0, widthOverHeight);
}

draw::IntRect BoundsConstrainer::boundsOf (const View& v)
{
    const auto b = v.bounds();
    return { (int) b.x, (int) b.y, (int) b.w, (int) b.h };
}

void BoundsConstrainer::setBoundsForView (View& v, draw::IntRect targetBounds, bool isStretchingTop, bool isStretchingLeft,
                                          bool isStretchingBottom, bool isStretchingRight)
{
    auto bounds = targetBounds;
    // What it's in: its parent's size; a view with none (the content of a window) has no
    // limit here, its window keeping it on the screen (JUCE's asked the screen it's on).
    const int most = 0x7fffffff;
    draw::IntRect limits { most, most };
    if (auto* parentView = v.parent()) limits = { parentView->getWidth(), parentView->getHeight() };
    checkBounds (bounds, boundsOf (v), limits, isStretchingTop, isStretchingLeft, isStretchingBottom, isStretchingRight);
    applyBoundsToView (v, bounds);
}

void BoundsConstrainer::checkBounds (draw::IntRect& bounds, const draw::IntRect& old, const draw::IntRect& limits,
                                     bool isStretchingTop, bool isStretchingLeft, bool isStretchingBottom, bool isStretchingRight)
{
    bounds.setWidth (kf::limit (minW, maxW, bounds.getWidth()));
    bounds.setHeight (kf::limit (minH, maxH, bounds.getHeight()));

    if (isStretchingLeft) bounds = bounds.withRightX (old.getRight());
    if (isStretchingTop) bounds = bounds.withBottomY (old.getBottom());

    if (bounds.isEmpty()) return;

    if (minOffTop > 0)
    {
        const int limit = limits.getY() + kf::smallest (minOffTop - bounds.getHeight(), 0);
        if (bounds.getY() < limit)
        {
            if (isStretchingTop) bounds.setTop (limits.getY());
            else bounds.setY (limit);
        }
    }
    if (minOffLeft > 0)
    {
        const int limit = limits.getX() + kf::smallest (minOffLeft - bounds.getWidth(), 0);
        if (bounds.getX() < limit)
        {
            if (isStretchingLeft) bounds.setLeft (limits.getX());
            else bounds.setX (limit);
        }
    }
    if (minOffBottom > 0)
    {
        const int limit = limits.getBottom() - kf::smallest (minOffBottom, bounds.getHeight());
        if (bounds.getY() > limit)
        {
            if (isStretchingBottom) bounds.setBottom (limits.getBottom());
            else bounds.setY (limit);
        }
    }
    if (minOffRight > 0)
    {
        const int limit = limits.getRight() - kf::smallest (minOffRight, bounds.getWidth());
        if (bounds.getX() > limit)
        {
            if (isStretchingRight) bounds.setRight (limits.getRight());
            else bounds.setX (limit);
        }
    }

    if (aspectRatio > 0.0)
    {
        bool adjustWidth;
        if ((isStretchingTop || isStretchingBottom) && ! (isStretchingLeft || isStretchingRight))
            adjustWidth = true;
        else if ((isStretchingLeft || isStretchingRight) && ! (isStretchingTop || isStretchingBottom))
            adjustWidth = false;
        else
        {
            const double oldRatio = (old.getHeight() > 0) ? std::abs (old.getWidth() / (double) old.getHeight()) : 0.0;
            const double newRatio = std::abs (bounds.getWidth() / (double) bounds.getHeight());
            adjustWidth = (oldRatio > newRatio);
        }

        if (adjustWidth)
        {
            bounds.setWidth (kf::roundToInt (bounds.getHeight() * aspectRatio));
            if (bounds.getWidth() > maxW || bounds.getWidth() < minW)
            {
                bounds.setWidth (kf::limit (minW, maxW, bounds.getWidth()));
                bounds.setHeight (kf::roundToInt (bounds.getWidth() / aspectRatio));
            }
        }
        else
        {
            bounds.setHeight (kf::roundToInt (bounds.getWidth() / aspectRatio));
            if (bounds.getHeight() > maxH || bounds.getHeight() < minH)
            {
                bounds.setHeight (kf::limit (minH, maxH, bounds.getHeight()));
                bounds.setWidth (kf::roundToInt (bounds.getHeight() * aspectRatio));
            }
        }

        if ((isStretchingTop || isStretchingBottom) && ! (isStretchingLeft || isStretchingRight))
            bounds.setX (old.getX() + (old.getWidth() - bounds.getWidth()) / 2);
        else if ((isStretchingLeft || isStretchingRight) && ! (isStretchingTop || isStretchingBottom))
            bounds.setY (old.getY() + (old.getHeight() - bounds.getHeight()) / 2);
        else
        {
            if (isStretchingLeft) bounds.setX (old.getRight() - bounds.getWidth());
            if (isStretchingTop) bounds.setY (old.getBottom() - bounds.getHeight());
        }
    }
}

// ---- ResizableCorner: JUCE's ResizableCornerComponent ----

ResizableCorner::ResizableCorner (View* viewToResize, BoundsConstrainer* c) : target (viewToResize), constrainer (c)
{
    setMouseCursor (Cursor (Cursor::Kind::bottomRightCornerResize));
}

void ResizableCorner::paint (draw::Canvas& c)
{
    auto* l = lookFor (*this);
    if (l != nullptr) l->drawCornerResizer (c, (float) getWidth(), (float) getHeight(), over || down, down);
    else Look::drawCornerResizerPlain (c, (float) getWidth(), (float) getHeight(), over || down, down);
}

void ResizableCorner::mouseDown (const Mouse&)
{
    if (target == nullptr) return;
    down = true;
    original = BoundsConstrainer::boundsOf (*target);
    if (constrainer != nullptr) constrainer->resizeStart();
    repaint();
}

void ResizableCorner::mouseDrag (const Mouse& m)
{
    if (target == nullptr) return;
    // The move rounded to whole points, as JUCE's getDistanceFromDragStartX and Y (not cut short).
    const auto d = m.offsetFromDown();
    const auto r = original.withSize (original.getWidth() + kf::roundToInt (d.x), original.getHeight() + kf::roundToInt (d.y));
    if (constrainer != nullptr) constrainer->setBoundsForView (*target, r, false, false, true, true);
    else target->setBounds (r.toFloat());
}

void ResizableCorner::mouseUp (const Mouse&)
{
    down = false;
    if (constrainer != nullptr) constrainer->resizeEnd();
    repaint();
}

bool ResizableCorner::hitTest (draw::Point p) const
{
    if (getWidth() <= 0) return false;
    const int x = (int) p.x, y = (int) p.y;
    const auto yAtX = getHeight() - (getHeight() * x / getWidth());
    return y >= yAtX - getHeight() / 4;
}

void Look::drawCornerResizerPlain (draw::Canvas& c, float w, float h, bool, bool)
{
    const auto lineThickness = kf::smallest (w, h) * 0.075f;
    for (float i = 0.0f; i < 1.0f; i += 0.3f)
    {
        c.setColour (draw::Colour (0xffd3d3d3u));   // JUCE's lightgrey
        c.drawLine ({ w * i, h + 1.0f }, { w + 1.0f, h * i }, lineThickness);
        c.setColour (draw::Colour (0xff555555u));   // JUCE's darkgrey
        c.drawLine ({ w * i + lineThickness, h + 1.0f }, { w + 1.0f, h * i + lineThickness }, lineThickness);
    }
}

} // namespace kf::ui
