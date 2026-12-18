// GenericPanel: JUCE's GenericAudioProcessorEditor (JUCE 9.0.5,
// juce_GenericAudioProcessorEditor.cpp, AGPLv3) ported onto a device of Kalibre's own.
// What it shows and does is JUCE's, rule for rule; the parameters are the device's.

#include "GenericPanel.h"
#include "DeviceInstance.h"
#include "Messages.h"
#include "OwnTypes.h"
#include "Plugin.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <atomic>
#include <cmath>

namespace kal::editors
{
namespace
{
using kf::audio::Parameter;

// Told of a change by the parameter, looked at on a timer: every 20 ms after a change, the
// wait growing by 10 ms to a quarter second while nothing changes (JUCE's ParameterListener).
class ParameterListener : private Parameter::Listener, private kf::Timer
{
public:
    explicit ParameterListener (Parameter& p) : parameter (p)
    {
        parameter.addListener (this);
        startTimer (100);
    }
    ~ParameterListener() override { parameter.removeListener (this); }

    Parameter& getParameter() const noexcept { return parameter; }
    virtual void handleNewParameterValue() = 0;

private:
    void parameterValueChanged (int, float) override { changed.store (1); }
    void parameterGestureChanged (int, bool) override {}

    void timerCallback() override
    {
        int was = 1;
        if (changed.compare_exchange_strong (was, 0))
        {
            handleNewParameterValue();
            startTimerHz (50);
        }
        else
            startTimer (std::min (250, getTimerInterval() + 10));
    }

    Parameter& parameter;
    std::atomic<int> changed { 0 };
};

class ParameterComponent : public juce::Component, public ParameterListener
{
public:
    using ParameterListener::ParameterListener;
};

std::vector<juce::String> wordsOf (const Parameter& p)
{
    std::vector<juce::String> all;
    for (auto& w : p.getAllValueStrings()) all.push_back (toJuce (w));
    return all;
}
int indexIn (const std::vector<juce::String>& words, const juce::String& w)
{
    for (size_t i = 0; i < words.size(); ++i) if (words[i] == w) return (int) i;
    return -1;
}

//==============================================================================
class BooleanParameterComponent final : public ParameterComponent
{
public:
    explicit BooleanParameterComponent (Parameter& p) : ParameterComponent (p)
    {
        handleNewParameterValue();
        button.onClick = [this] { buttonClicked(); };
        addAndMakeVisible (button);
    }
    void paint (juce::Graphics&) override {}
    void resized() override
    {
        auto area = getLocalBounds();
        area.removeFromLeft (8);
        button.setBounds (area.reduced (0, 10));
    }
    void handleNewParameterValue() override { button.setToggleState (isParameterOn(), juce::dontSendNotification); }

private:
    void buttonClicked()
    {
        if (isParameterOn() != button.getToggleState())
        {
            getParameter().beginChangeGesture();
            getParameter().setValueNotifyingHost (button.getToggleState() ? 1.0f : 0.0f);
            getParameter().endChangeGesture();
        }
    }
    bool isParameterOn() const { return getParameter().getValue() >= 0.5f; }

    juce::ToggleButton button;
};

//==============================================================================
class SwitchParameterComponent final : public ParameterComponent
{
public:
    explicit SwitchParameterComponent (Parameter& p) : ParameterComponent (p)
    {
        for (auto& button : buttons)
        {
            button.setRadioGroupId (293847);
            button.setClickingTogglesState (true);
        }
        buttons[0].setButtonText (toJuce (getParameter().getText (0.0f, 16)));
        buttons[1].setButtonText (toJuce (getParameter().getText (1.0f, 16)));
        buttons[0].setConnectedEdges (juce::Button::ConnectedOnRight);
        buttons[1].setConnectedEdges (juce::Button::ConnectedOnLeft);
        buttons[0].setToggleState (true, juce::dontSendNotification);
        handleNewParameterValue();
        buttons[1].onStateChange = [this] { rightButtonChanged(); };
        for (auto& button : buttons) addAndMakeVisible (button);
    }
    void paint (juce::Graphics&) override {}
    void resized() override
    {
        auto area = getLocalBounds().reduced (0, 8);
        area.removeFromLeft (8);
        for (auto& button : buttons) button.setBounds (area.removeFromLeft (80));
    }
    void handleNewParameterValue() override
    {
        const bool newState = isParameterOn();
        if (buttons[1].getToggleState() != newState)
        {
            buttons[1].setToggleState (newState, juce::dontSendNotification);
            buttons[0].setToggleState (! newState, juce::dontSendNotification);
        }
    }

private:
    void rightButtonChanged()
    {
        const auto buttonState = buttons[1].getToggleState();
        if (isParameterOn() != buttonState)
        {
            getParameter().beginChangeGesture();
            if (getParameter().getAllValueStrings().empty())
                getParameter().setValueNotifyingHost (buttonState ? 1.0f : 0.0f);
            else
            {
                // A parameter with words is set by its words (a plug-in's steps may be uneven).
                const auto selectedText = buttons[buttonState ? 1 : 0].getButtonText();
                getParameter().setValueNotifyingHost (getParameter().getValueForText (kf::String (selectedText.toStdString())));
            }
            getParameter().endChangeGesture();
        }
    }
    bool isParameterOn() const
    {
        const auto words = wordsOf (getParameter());
        if (words.empty()) return getParameter().getValue() > 0.5f;
        auto index = indexIn (words, toJuce (getParameter().getCurrentValueAsText()));
        if (index < 0) index = juce::roundToInt (getParameter().getValue());   // unexpected words: as JUCE's
        return index == 1;
    }

    juce::TextButton buttons[2];
};

//==============================================================================
class ChoiceParameterComponent final : public ParameterComponent
{
public:
    explicit ChoiceParameterComponent (Parameter& p) : ParameterComponent (p), parameterValues (wordsOf (p))
    {
        juce::StringArray items;
        for (auto& w : parameterValues) items.add (w);
        box.addItemList (items, 1);
        handleNewParameterValue();
        box.onChange = [this] { boxChanged(); };
        addAndMakeVisible (box);
    }
    void paint (juce::Graphics&) override {}
    void resized() override
    {
        auto area = getLocalBounds();
        area.removeFromLeft (8);
        box.setBounds (area.reduced (0, 10));
    }

private:
    void handleNewParameterValue() override
    {
        auto index = indexIn (parameterValues, toJuce (getParameter().getCurrentValueAsText()));
        if (index < 0) index = juce::roundToInt (getParameter().getValue() * (float) ((int) parameterValues.size() - 1));
        box.setSelectedItemIndex (index, juce::dontSendNotification);
    }
    void boxChanged()
    {
        if (toJuce (getParameter().getCurrentValueAsText()) != box.getText())
        {
            getParameter().beginChangeGesture();
            getParameter().setValueNotifyingHost (getParameter().getValueForText (kf::String (box.getText().toStdString())));
            getParameter().endChangeGesture();
        }
    }

    juce::ComboBox box;
    const std::vector<juce::String> parameterValues;
};

//==============================================================================
class SliderParameterComponent final : public ParameterComponent
{
public:
    explicit SliderParameterComponent (Parameter& p) : ParameterComponent (p)
    {
        if (getParameter().getNumSteps() != Parameter::defaultNumSteps())
            slider.setRange (0.0, 1.0, 1.0 / (getParameter().getNumSteps() - 1.0));
        else
            slider.setRange (0.0, 1.0);
        slider.setDoubleClickReturnValue (true, p.getDefaultValue());
        slider.setScrollWheelEnabled (false);
        addAndMakeVisible (slider);

        valueLabel.setColour (juce::Label::outlineColourId, slider.findColour (juce::Slider::textBoxOutlineColourId));
        valueLabel.setBorderSize ({ 1, 1, 1, 1 });
        valueLabel.setJustificationType (juce::Justification::centred);
        addAndMakeVisible (valueLabel);

        handleNewParameterValue();
        slider.onValueChange = [this] { sliderValueChanged(); };
        slider.onDragStart = [this] { sliderStartedDragging(); };
        slider.onDragEnd = [this] { sliderStoppedDragging(); };
    }
    void paint (juce::Graphics&) override {}
    void resized() override
    {
        auto area = getLocalBounds().reduced (0, 10);
        valueLabel.setBounds (area.removeFromRight (80));
        area.removeFromLeft (6);
        slider.setBounds (area);
    }
    void handleNewParameterValue() override
    {
        if (! isDragging)
        {
            slider.setValue (getParameter().getValue(), juce::dontSendNotification);
            updateTextDisplay();
        }
    }

private:
    void updateTextDisplay() { valueLabel.setText (toJuce (getParameter().getCurrentValueAsText()), juce::dontSendNotification); }
    void sliderValueChanged()
    {
        const auto newVal = (float) slider.getValue();
        if (! juce::approximatelyEqual (getParameter().getValue(), newVal))
        {
            if (! isDragging) getParameter().beginChangeGesture();
            getParameter().setValueNotifyingHost ((float) slider.getValue());
            updateTextDisplay();
            if (! isDragging) getParameter().endChangeGesture();
        }
    }
    void sliderStartedDragging() { isDragging = true; getParameter().beginChangeGesture(); }
    void sliderStoppedDragging() { isDragging = false; getParameter().endChangeGesture(); }

    juce::Slider slider { juce::Slider::LinearHorizontal, juce::Slider::TextEntryBoxPosition::NoTextBox };
    juce::Label valueLabel;
    bool isDragging = false;
};

//==============================================================================
class ParameterDisplayComponent final : public juce::Component, private DeviceInstance::Listener, private kf::AsyncUpdater
{
public:
    ParameterDisplayComponent (DeviceInstance& d, Parameter& p) : device (d), parameter (p)
    {
        device.addListener (this);
        parameterName.setText (toJuce (parameter.getName (128)), juce::dontSendNotification);
        parameterName.setJustificationType (juce::Justification::centredRight);
        parameterName.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (parameterName);

        parameterLabel.setText (toJuce (parameter.getLabel()), juce::dontSendNotification);
        parameterLabel.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (parameterLabel);

        addAndMakeVisible (*(parameterComp = createParameterComp()));
        setSize (400, 40);
    }
    ~ParameterDisplayComponent() override
    {
        cancelPendingUpdate();
        device.removeListener (this);
    }
    void resized() override
    {
        auto area = getLocalBounds();
        parameterName.setBounds (area.removeFromLeft (100));
        parameterLabel.setBounds (area.removeFromRight (50));
        parameterComp->setBounds (area);
    }

private:
    DeviceInstance& device;
    Parameter& parameter;
    juce::Label parameterName, parameterLabel;
    std::unique_ptr<ParameterComponent> parameterComp;

    std::unique_ptr<ParameterComponent> createParameterComp() const
    {
        if (parameter.isBoolean()) return std::make_unique<BooleanParameterComponent> (parameter);
        // Most hosts show a parameter of two steps as a switch.
        if (parameter.getNumSteps() == 2) return std::make_unique<SwitchParameterComponent> (parameter);
        // Steps with words: a menu of them, if not too many.
        constexpr auto arbitraryDiscreteChoiceThreshold = 1000;
        if (const auto numSteps = parameter.getNumSteps(); numSteps < arbitraryDiscreteChoiceThreshold)
        {
            const auto valueStrings = parameter.getAllValueStrings();
            if (! valueStrings.empty() && std::abs (numSteps - (int) valueStrings.size()) <= 1)
                return std::make_unique<ChoiceParameterComponent> (parameter);
        }
        return std::make_unique<SliderParameterComponent> (parameter);
    }

    void audioProcessorParameterChanged (DeviceInstance*, int, float) override {}
    void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails& details) override
    {
        if (! details.parameterInfoChanged) return;
        if (kf::messages::isThisTheMessageThread()) handleAsyncUpdate();
        else triggerAsyncUpdate();
    }
    void handleAsyncUpdate() override
    {
        parameterName.setText (toJuce (parameter.getName (128)), juce::dontSendNotification);
        parameterLabel.setText (toJuce (parameter.getLabel()), juce::dontSendNotification);
        if (auto* p = parameterComp.get()) p->handleNewParameterValue();
    }
};

//==============================================================================
struct ParamControlItem final : public juce::TreeViewItem
{
    ParamControlItem (DeviceInstance& d, Parameter& p) : device (d), param (p) {}
    bool mightContainSubItems() override { return false; }
    std::unique_ptr<juce::Component> createItemComponent() override { return std::make_unique<ParameterDisplayComponent> (device, param); }
    int getItemHeight() const override { return 40; }

    DeviceInstance& device;
    Parameter& param;
};

struct ParameterGroupItem final : public juce::TreeViewItem
{
    // A plug-in's own groups, depth first, as it gives them.
    ParameterGroupItem (DeviceInstance& d, const kf::plugins::ParameterGroup& group) : name (toJuce (group.name))
    {
        for (auto& node : group.children)
        {
            if (auto* param = node.parameter)
                if (param->isAutomatable()) addSubItem (new ParamControlItem (d, *param));
            if (auto* inner = node.group.get())
            {
                auto groupItem = std::make_unique<ParameterGroupItem> (d, *inner);
                if (groupItem->getNumSubItems() != 0) addSubItem (groupItem.release());
            }
        }
    }
    // Any other device's: its parameters in their order, in no group.
    explicit ParameterGroupItem (DeviceInstance& d)
    {
        for (auto* param : d.getParameters())
            if (param->isAutomatable()) addSubItem (new ParamControlItem (d, *param));
    }
    bool mightContainSubItems() override { return getNumSubItems() > 0; }
    std::unique_ptr<juce::Component> createItemComponent() override { return std::make_unique<juce::Label> (name, name); }

    juce::String name;
};

std::unique_ptr<ParameterGroupItem> rootOf (DeviceInstance& d)
{
    if (auto* plugin = d.asPlugin()) return std::make_unique<ParameterGroupItem> (d, plugin->parameterTree());
    return std::make_unique<ParameterGroupItem> (d);
}

int getNumIndents (const juce::TreeViewItem& item)
{
    int maxInner = 0;
    for (auto i = 0; i < item.getNumSubItems(); ++i) maxInner = std::max (maxInner, 1 + getNumIndents (*item.getSubItem (i)));
    return maxInner;
}
} // namespace

//==============================================================================
struct GenericPanel::Pimpl
{
    explicit Pimpl (DeviceInstance& d) : groupItem (rootOf (d))
    {
        const auto numIndents = getNumIndents (*groupItem);
        const auto width = 400 + view.getIndentSize() * numIndents;
        view.setSize (width, 400);
        view.setDefaultOpenness (true);
        view.setRootItemVisible (false);
        view.setRootItem (groupItem.get());
    }
    ~Pimpl() { view.setRootItem (nullptr); }

    std::unique_ptr<ParameterGroupItem> groupItem;
    juce::TreeView view;
};

GenericPanel::GenericPanel (DeviceInstance& d) : DevicePanel (d), pimpl (std::make_unique<Pimpl> (d))
{
    auto* viewport = pimpl->view.getViewport();
    setOpaque (true);
    addAndMakeVisible (pimpl->view);
    setResizable (true, false);
    setSize (viewport->getViewedComponent()->getWidth() + viewport->getVerticalScrollBar().getWidth(),
             juce::jlimit (125, 400, viewport->getViewedComponent()->getHeight()));
}

GenericPanel::~GenericPanel() = default;

void GenericPanel::paint (juce::Graphics& g) { g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId)); }
void GenericPanel::resized() { pimpl->view.setBounds (getLocalBounds()); }

} // namespace kal::editors
