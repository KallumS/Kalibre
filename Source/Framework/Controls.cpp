#include "Controls.h"

#include "Messages.h"

#include <algorithm>
#include <vector>

namespace kf::ui
{
namespace
{
Look* current = nullptr;
}

void setLook (Look* l) { current = l; }
Look* look() { return current; }

// ---- Button ----

Button::Button (const String& text) : words (text), alive (std::make_shared<bool> (true))
{
    setWantsKeyboardFocus (true);
    describeAgain();
}

Button::~Button() { *alive = false; }

void Button::setButtonText (const String& t)
{
    if (t == words) return;
    words = t;
    describeAgain();
    repaint();
}

void Button::setTitle (const String& t) { givenTitle = t; describeAgain(); }
void Button::setDescription (const String& d) { givenDescription = d; describeAgain(); }

void Button::describeAgain()
{
    // JUCE's: a radio button in a group, else a button (one that toggles has a tick).
    const auto r = group != 0 ? Role::radio : ownRole;
    describe (r, givenTitle.isEmpty() ? words : givenTitle, givenDescription);
}

void Button::setClickingTogglesState (bool t)
{
    clickToggles = t;
    describeAgain();
    if (peer() != nullptr) peer()->described();   // a tick now, or none: heard again
}

void Button::setRadioGroupId (int id, bool notify)
{
    if (id == group) return;
    group = id;
    if (on) turnOffOthers (notify);
    describeAgain();
}

void Button::setOnColours (std::optional<draw::Colour> left, std::optional<draw::Colour> right)
{
    onFill = left;
    onFillRight = right;
    repaint();
}

void Button::turnOffOthers (bool notify)
{
    if (group == 0 || parent() == nullptr) return;
    const auto watch = alive;
    for (auto* v : std::vector<View*> (parent()->children()))
        if (auto* b = dynamic_cast<Button*> (v); b != nullptr && b != this && b->group == group)
        {
            b->setToggleState (false, notify);
            if (! *watch) return;
        }
}

void Button::setToggleState (bool shouldBeOn, bool notify)
{
    if (shouldBeOn == on) return;
    const auto watch = alive;
    if (shouldBeOn)
    {
        turnOffOthers (notify);
        if (! *watch) return;
    }
    on = shouldBeOn;
    repaint();
    if (notify)
    {
        sendClick();
        if (! *watch) return;
        if (onStateChange) onStateChange();
    }
}

void Button::clicked()
{
    if (clickToggles)
    {
        const bool shouldBeOn = group != 0 || ! on;
        if (shouldBeOn != on) { setToggleState (shouldBeOn, true); return; }
    }
    sendClick();
}

void Button::sendClick()
{
    const auto watch = alive;
    if (clickHeard) clickHeard();
    if (*watch && onClick) onClick();
}

void Button::click()
{
    if (isEnabled()) clicked();
}

void Button::triggerClick()
{
    messages::post ([watch = alive, this]
    {
        if (! *watch || ! isEnabled()) return;
        // Shown held for a moment, as JUCE's.
        flashing = true;
        repaint();
        Timer::callAfterDelay (100, [watch, this] { if (*watch) { flashing = false; repaint(); } });
        clicked();
    });
}

bool Button::activate()
{
    triggerClick();
    return true;
}

bool Button::toggle()
{
    if (! isToggleable()) return false;
    if (isEnabled()) setToggleState (! on, true);
    return true;
}

bool Button::keyPressed (const Key& k)
{
    if (isEnabled() && k.code() == Key::enter)
    {
        triggerClick();
        return true;
    }
    return false;
}

void Button::mouseEnter (const Mouse&) { over = true; repaint(); }
void Button::mouseExit (const Mouse&) { over = false; down = false; repaint(); }

void Button::mouseDown (const Mouse& m)
{
    over = true;
    down = isEnabled() && isVisible();
    (void) m;
    repaint();
}

void Button::mouseDrag (const Mouse& m)
{
    const bool now = hitTest (m.position);
    if (now != over) { over = now; repaint(); }
}

void Button::mouseUp (const Mouse& m)
{
    const bool wasDown = down, wasOver = over;
    over = hitTest (m.position);
    down = false;
    repaint();
    if (wasDown && wasOver && isEnabled())
    {
        const auto watch = alive;
        clicked();
        if (! *watch) return;
    }
}

void Button::enablementChanged()
{
    if (! isEnabled()) down = false;
    repaint();
}

void Button::visibilityChanged()
{
    flashing = false;
    down = false;
}

void Button::paint (draw::Canvas& c)
{
    if (auto* l = look()) { l->drawButton (c, *this, over, isDown()); return; }
    // Plain: a box and its words.
    c.setColour (draw::Colour (on ? 0xff4a7bd0u : 0xff3a3a3au));
    c.fillRect (localBounds());
    c.setColour (draw::Colour (0xffffffffu));
    c.drawText (words, localBounds(), draw::centred, true);
}

float Button::idealWidth (float height)
{
    if (auto* l = look()) return l->buttonWidth (*this, height);
    return height;
}

// ---- TickBox ----

TickBox::TickBox (const String& text) : Button (text)
{
    setClickingTogglesState (true);
    ownRole = Role::toggle;   // JUCE's ToggleButton's
    describeAgain();
}

void TickBox::paint (draw::Canvas& c)
{
    if (auto* l = look()) { l->drawTickBox (c, *this, isOver(), isDown()); return; }
    const float s = std::min (16.0f, localBounds().h - 4.0f);
    c.setColour (draw::Colour (getToggleState() ? 0xff4a7bd0u : 0xff3a3a3au));
    c.fillRect ({ 2.0f, (localBounds().h - s) * 0.5f, s, s });
    c.setColour (draw::Colour (0xffffffffu));
    c.drawText (getButtonText(), { s + 10.0f, 0.0f, localBounds().w - s - 10.0f, localBounds().h }, draw::centredLeft, true);
}

} // namespace kf::ui
