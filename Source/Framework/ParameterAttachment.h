/*
    ParameterAttachment - a control on screen tied to a device's parameter
    (JUCE's ParameterAttachment, 0199 layer 7, piece 5c, step 4, part 3).

    The control is told the parameter's value (in its own range, not 0 to 1)
    whenever it changes: at once on the message thread, else once the message
    thread gets to it (the latest value only). The control sets it back as a
    whole gesture (a click) or as part of one (a drag, between beginGesture
    and endGesture); a value the parameter already has isn't sent again. As
    JUCE's, without its undo manager (Kalibre never gave one).
*/

#pragma once

#include "Messages.h"
#include "Parameter.h"

#include <atomic>
#include <functional>

namespace kf::audio
{

class ParameterAttachment : private Parameter::Listener, private AsyncUpdater
{
public:
    ParameterAttachment (RangedParameter&, std::function<void (float)> parameterChanged);
    ~ParameterAttachment() override;

    // The control told the value now (as when it's made).
    void sendInitialUpdate();

    // From the control, in the parameter's own range.
    void setValueAsCompleteGesture (float newDenormalisedValue);
    void beginGesture();
    void setValueAsPartOfGesture (float newDenormalisedValue);
    void endGesture();

private:
    template <typename Callback>
    void callIfParameterValueChanged (float newDenormalisedValue, Callback&&);
    void parameterValueChanged (int, float) override;
    void parameterGestureChanged (int, bool) override {}
    void handleAsyncUpdate() override;

    RangedParameter& parameter;
    std::atomic<float> lastValue { 0.0f };
    std::function<void (float)> setValue;
};

} // namespace kf::audio
