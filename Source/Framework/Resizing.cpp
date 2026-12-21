// kf::ui::BoundsConstrainer and ResizableCorner (docs/framework/resizing.md), written for
// Kalibre (decision 0201) from what they must do; held to the kept answers by
// Tests/App/TestResizing.cpp and TestDevicePanel.cpp.
#include "Resizing.h"

#include "Maths.h"

#include <cmath>
#include <cstdlib>

namespace kf::ui
{

// ---- BoundsConstrainer (written for Kalibre, decision 0201) ----

void BoundsConstrainer::setMinimumSize (int width, int height) noexcept
{
    minW = width;
    minH = height;
    maxW = kf::largest (maxW, minW);   // a smallest over the largest raises the largest
    maxH = kf::largest (maxH, minH);
}

void BoundsConstrainer::setMaximumSize (int width, int height) noexcept
{
    maxW = kf::largest (width, minW);   // never below the smallest
    maxH = kf::largest (height, minH);
}

void BoundsConstrainer::setSizeLimits (int minimumWidth, int minimumHeight, int maximumWidth, int maximumHeight) noexcept
{
    minW = kf::largest (minimumWidth, 0);
    minH = kf::largest (minimumHeight, 0);
    maxW = kf::largest (maximumWidth, minW);
    maxH = kf::largest (maximumHeight, minH);
}

void BoundsConstrainer::setMinimumOnscreenAmounts (int top, int left, int bottom, int right) noexcept
{
    minOffTop = top;
    minOffLeft = left;
    minOffBottom = bottom;
    minOffRight = right;
}

void BoundsConstrainer::setFixedAspectRatio (double widthOverHeight) noexcept
{
    aspectRatio = widthOverHeight > 0.0 ? widthOverHeight : 0.0;
}

draw::IntRect BoundsConstrainer::boundsOf (const View& v)
{
    const auto b = v.bounds();
    return { (int) b.x, (int) b.y, (int) b.w, (int) b.h };
}

void BoundsConstrainer::setBoundsForView (View& v, draw::IntRect wanted, bool top, bool left, bool bottom, bool right)
{
    // Kept within its parent; a view with no parent (a window's content) has no limit here,
    // its window keeping it on the screen.
    draw::IntRect within { 0x7fffffff, 0x7fffffff };
    if (auto* p = v.parent()) within = { p->getWidth(), p->getHeight() };
    checkBounds (wanted, boundsOf (v), within, top, left, bottom, right);
    applyBoundsToView (v, wanted);
}

namespace
{
// Which of the size follows the other when the shape is fixed: dragging only the top or
// bottom moves the height, so the width follows; only a side, the height follows; a
// corner (or nothing), whichever the drag made too large for the old shape.
bool widthFollows (const draw::IntRect& b, const draw::IntRect& old, bool vertical, bool horizontal)
{
    if (vertical != horizontal) return vertical;
    const double was = old.getHeight() > 0 ? std::abs (old.getWidth() / (double) old.getHeight()) : 0.0;
    const double asked = std::abs (b.getWidth() / (double) b.getHeight());
    return was > asked;
}
} // namespace

void BoundsConstrainer::checkBounds (draw::IntRect& b, const draw::IntRect& old, const draw::IntRect& within,
                                     bool top, bool left, bool bottom, bool right)
{
    // 1. The size within its limits, the edges not being dragged staying where they were.
    b.setWidth (kf::limit (minW, maxW, b.getWidth()));
    b.setHeight (kf::limit (minH, maxH, b.getHeight()));
    if (left) b = b.withRightX (old.getRight());
    if (top) b = b.withBottomY (old.getBottom());
    if (b.isEmpty()) return;

    // 2. Enough of it left in view past each edge: the dragged edge stops at the limit,
    // otherwise the whole of it moves back.
    if (minOffTop > 0)
    {
        const int least = within.getY() - kf::largest (b.getHeight() - minOffTop, 0);
        if (b.getY() < least) { if (top) b.setTop (within.getY()); else b.setY (least); }
    }
    if (minOffLeft > 0)
    {
        const int least = within.getX() - kf::largest (b.getWidth() - minOffLeft, 0);
        if (b.getX() < least) { if (left) b.setLeft (within.getX()); else b.setX (least); }
    }
    if (minOffBottom > 0)
    {
        const int most = within.getBottom() - kf::smallest (b.getHeight(), minOffBottom);
        if (b.getY() > most) { if (bottom) b.setBottom (within.getBottom()); else b.setY (most); }
    }
    if (minOffRight > 0)
    {
        const int most = within.getRight() - kf::smallest (b.getWidth(), minOffRight);
        if (b.getX() > most) { if (right) b.setRight (within.getRight()); else b.setX (most); }
    }

    if (aspectRatio <= 0.0) return;

    // 3. The shape: one side made to fit the other; if that breaks its limits, it's held
    // there and the other made to fit it instead.
    const bool vertical = top || bottom, horizontal = left || right;
    if (widthFollows (b, old, vertical, horizontal))
    {
        b.setWidth (kf::roundToInt (b.getHeight() * aspectRatio));
        if (b.getWidth() < minW || b.getWidth() > maxW)
        {
            b.setWidth (kf::limit (minW, maxW, b.getWidth()));
            b.setHeight (kf::roundToInt (b.getWidth() / aspectRatio));
        }
    }
    else
    {
        b.setHeight (kf::roundToInt (b.getWidth() / aspectRatio));
        if (b.getHeight() < minH || b.getHeight() > maxH)
        {
            b.setHeight (kf::limit (minH, maxH, b.getHeight()));
            b.setWidth (kf::roundToInt (b.getHeight() * aspectRatio));
        }
    }

    // 4. Where it sits: centred on the old place across the side not dragged; from a
    // corner, the edges dragged move and the others stay.
    if (vertical && ! horizontal) b.setX (old.getX() + (old.getWidth() - b.getWidth()) / 2);
    else if (horizontal && ! vertical) b.setY (old.getY() + (old.getHeight() - b.getHeight()) / 2);
    else
    {
        if (left) b.setX (old.getRight() - b.getWidth());
        if (top) b.setY (old.getBottom() - b.getHeight());
    }
}

// ---- ResizableCorner (written for Kalibre, decision 0201) ----

ResizableCorner::ResizableCorner (View* resized, BoundsConstrainer* limits) : target (resized), constrainer (limits)
{
    setMouseCursor (Cursor (Cursor::Kind::bottomRightCornerResize));
}

void ResizableCorner::paint (draw::Canvas& c)
{
    const float w = (float) getWidth(), h = (float) getHeight();
    const bool lit = over || down;
    if (auto* look = lookFor (*this)) look->drawCornerResizer (c, w, h, lit, down);
    else Look::drawCornerResizerPlain (c, w, h, lit, down);
}

void ResizableCorner::mouseDown (const Mouse&)
{
    if (target == nullptr) return;
    original = BoundsConstrainer::boundsOf (*target);
    down = true;
    if (constrainer != nullptr) constrainer->resizeStart();
    repaint();
}

void ResizableCorner::mouseDrag (const Mouse& m)
{
    if (target == nullptr) return;
    // The view's size from when the drag began, plus how far it's gone, in whole points (rounded).
    const auto moved = m.offsetFromDown();
    const auto wanted = original.withSize (original.getWidth() + kf::roundToInt (moved.x),
                                           original.getHeight() + kf::roundToInt (moved.y));
    if (constrainer == nullptr) target->setBounds (wanted.toFloat());
    else constrainer->setBoundsForView (*target, wanted, false, false, true, true);
}

void ResizableCorner::mouseUp (const Mouse&)
{
    down = false;
    if (constrainer != nullptr) constrainer->resizeEnd();
    repaint();
}

// Only the part below the diagonal from its bottom left to its top right, and a quarter of its
// height above that, takes a click (in whole points).
bool ResizableCorner::hitTest (draw::Point p) const
{
    const int w = getWidth(), h = getHeight();
    if (w <= 0) return false;
    const int diagonalY = h - h * (int) p.x / w;
    return (int) p.y >= diagonalY - h / 4;
}

// Four light stripes, each with a dark one beside it, across the corner from its bottom
// left to its top right (with no look: the plain one).
void Look::drawCornerResizerPlain (draw::Canvas& c, float w, float h, bool, bool)
{
    const float thick = kf::smallest (w, h) * 0.075f;
    const draw::Colour light (0xffd3d3d3u), dark (0xff555555u);
    for (float along = 0.0f; along < 1.0f; along += 0.3f)
    {
        c.setColour (light);
        c.drawLine ({ w * along, h + 1.0f }, { w + 1.0f, h * along }, thick);
        c.setColour (dark);
        c.drawLine ({ w * along + thick, h + 1.0f }, { w + 1.0f, h * along + thick }, thick);
    }
}

} // namespace kf::ui
