/*
    kf::ui controls - Kalibre's own buttons, toggles, sliders, lists and the
    rest (stage 5b, layer 4, decision 0197). docs/framework/ui.md explains them.

    Each is a kf::ui::View: it takes the mouse and the keys by JUCE's rules
    for the same control (when a click counts, what Return and Space do, what
    a radio group turns off), so what Kalibre's code and the musician's hands
    expect stays the same, and a screen reader hears it as JUCE's.

    How each looks is the app's (its theme), through a Look, as JUCE's
    LookAndFeel was: kf doesn't know Kalibre's colours. With no Look set,
    controls draw plainly (tests).

    No JUCE. The message thread only.
*/

#pragma once

#include "Draw.h"
#include "Ui.h"

#include <functional>
#include <memory>
#include <optional>

namespace kf::ui
{
class Button;
class TickBox;

// How controls look and measure: the app's theme.
class Look
{
public:
    virtual ~Look() = default;
    // A button, over: the pointer over it; down: held (or flashed by triggerClick).
    virtual void drawButton (draw::Canvas&, const Button&, bool over, bool down) = 0;
    // The width a button's words need at this height.
    virtual float buttonWidth (const Button&, float height) = 0;
    // A tick box and its words.
    virtual void drawTickBox (draw::Canvas&, const TickBox&, bool over, bool down) = 0;
};
void setLook (Look*);   // the app's; nullptr: plain
Look* look();

// A button: words, clicked by the mouse, Return, or a screen reader. It can
// stay on when clicked (a toggle) or be one of a group of which only one is
// on (a radio group: its siblings with the same number), as JUCE's Button.
class Button : public View
{
public:
    explicit Button (const String& text = {});
    ~Button() override;

    void setButtonText (const String&);
    const String& getButtonText() const { return words; }

    // Clicked: what it does. onStateChange: it went on or off (JUCE's also told
    // of the pointer coming over it and pressing; nothing in Kalibre used that).
    std::function<void()> onClick, onStateChange;
    // What's tied to it (a device's setting) hears a click first, as JUCE's listeners.
    std::function<void()> clickHeard;

    // Clicking turns it on and off (or, in a group, on).
    void setClickingTogglesState (bool);
    bool getClickingTogglesState() const { return clickToggles; }
    // Its siblings with the same number: one on at a time. 0: none.
    void setRadioGroupId (int, bool notify = false);
    int getRadioGroupId() const { return group; }
    bool isToggleable() const { return clickToggles || group != 0; }

    // On or off; notify: as though clicked (onClick, then onStateChange), as
    // JUCE's sendNotification.
    void setToggleState (bool on, bool notify);
    bool getToggleState() const { return on; }

    // Clicked soon after (JUCE's triggerClick: on the message thread, after
    // what's already queued), shown held for a moment; nothing if greyed.
    void triggerClick();
    // Clicked now, as the mouse does it.
    void click();

    // The pointer over it; held down.
    bool isOver() const { return over; }
    bool isDown() const { return down || flashing; }

    // Its own colours, for the Look: when on (an armed track's), and a second
    // "on" filling its right half (armed for audio and MIDI).
    std::optional<draw::Colour> onFill, onFillRight;
    void setOnColours (std::optional<draw::Colour> left, std::optional<draw::Colour> right = {});

    // Keys: Return clicks it (JUCE's); Kalibre's own buttons add their own.
    bool keyPressed (const Key&) override;

    void paint (draw::Canvas&) override;
    void mouseEnter (const Mouse&) override;
    void mouseExit (const Mouse&) override;
    void mouseDown (const Mouse&) override;
    void mouseDrag (const Mouse&) override;
    void mouseUp (const Mouse&) override;
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }
    void enablementChanged() override;
    void visibilityChanged() override;
    bool activate() override;
    int tickState() const override { return isToggleable() ? (on ? 1 : 0) : -1; }
    bool toggle() override;

    // What a screen reader says: its name (its words if none given) and what it is.
    void setTitle (const String&);
    void setDescription (const String&);

    // The width its words need at this height (the Look's measure).
    float idealWidth (float height);

protected:
    Role ownRole = Role::button;   // what a screen reader calls it outside a radio group
    void describeAgain();

private:
    String words, givenTitle, givenDescription;
    bool on = false, clickToggles = false, over = false, down = false, flashing = false;
    int group = 0;
    std::shared_ptr<bool> alive;   // for what's posted (triggerClick, the flash)

    void clicked();   // toggled if it toggles, else sendClick
    void sendClick();
    void turnOffOthers (bool notify);
};

// A tick and its words beside it (JUCE's ToggleButton): a click ticks it and
// unticks it; a screen reader hears a toggle.
class TickBox : public Button
{
public:
    explicit TickBox (const String& text = {});
    void paint (draw::Canvas&) override;
};

} // namespace kf::ui
