#include "ParameterAttachment.h"

#include "Maths.h"

namespace kf::audio
{

ParameterAttachment::ParameterAttachment (RangedParameter& p, std::function<void (float)> parameterChanged)
    : parameter (p), setValue (std::move (parameterChanged))
{
    parameter.addListener (this);
}

ParameterAttachment::~ParameterAttachment()
{
    parameter.removeListener (this);
    cancelPendingUpdate();
}

void ParameterAttachment::sendInitialUpdate()
{
    parameterValueChanged ({}, parameter.getValue());
}

void ParameterAttachment::setValueAsCompleteGesture (float newDenormalisedValue)
{
    callIfParameterValueChanged (newDenormalisedValue, [this] (float f)
    {
        beginGesture();
        parameter.setValueNotifyingHost (f);
        endGesture();
    });
}

void ParameterAttachment::beginGesture()
{
    parameter.beginChangeGesture();
}

void ParameterAttachment::setValueAsPartOfGesture (float newDenormalisedValue)
{
    callIfParameterValueChanged (newDenormalisedValue, [this] (float f) { parameter.setValueNotifyingHost (f); });
}

void ParameterAttachment::endGesture()
{
    parameter.endChangeGesture();
}

template <typename Callback>
void ParameterAttachment::callIfParameterValueChanged (float newDenormalisedValue, Callback&& callback)
{
    const auto newValue = parameter.convertTo0to1 (newDenormalisedValue);
    if (! approximatelyEqual (parameter.getValue(), newValue))
        callback (newValue);
}

void ParameterAttachment::parameterValueChanged (int, float newValue)
{
    lastValue = newValue;
    if (messages::isThisTheMessageThread())
    {
        cancelPendingUpdate();
        handleAsyncUpdate();
    }
    else
        triggerAsyncUpdate();
}

void ParameterAttachment::handleAsyncUpdate()
{
    if (setValue != nullptr) setValue (parameter.convertFrom0to1 (lastValue));
}

} // namespace kf::audio
