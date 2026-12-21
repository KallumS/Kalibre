// GenericPanel: a device's controls in a list, for a device with no window of its own.
// GenericPanel.h says what it shows.

#include "GenericPanel.h"
#include "DeviceInstance.h"
#include "Messages.h"
#include "OwnTypes.h"
#include "Plugin.h"
#include "Maths.h"
#include "TreeView.h"

#include "Theme.h"

#include <atomic>
#include <cmath>

namespace kal::editors
{
namespace
{
using kf::audio::Parameter;

constexpr int rowHeight = 40, listWidth = 400;

kf::draw::Rect area (kf::draw::IntRect r) { return { (float) r.x, (float) r.y, (float) r.w, (float) r.h }; }
kf::draw::IntRect whole (const kf::ui::View& v) { return { 0, 0, v.getWidth(), v.getHeight() }; }

// A value set by the panel: one gesture around it, as a click is one step.
void setInOneGesture (Parameter& p, float value)
{
    p.beginChangeGesture();
    p.setValueNotifyingHost (value);
    p.endChangeGesture();
}

// A row's control, following its parameter: told when it changes (on any thread), it looks
// on the message thread, every 20 ms after a change, waiting 10 ms longer each look that
// finds none, a quarter second at most (the first look after 100 ms).
class RowControl : public kf::ui::View, private Parameter::Listener, private kf::Timer
{
public:
    explicit RowControl (Parameter& p) : parameter (p)
    {
        parameter.addListener (this);
        startTimer (100);
    }
    ~RowControl() override { parameter.removeListener (this); }

    // Shows the parameter's value now.
    virtual void read() = 0;

protected:
    Parameter& parameter;

private:
    void parameterValueChanged (int, float) override { changed.store (true); }
    void parameterGestureChanged (int, bool) override {}
    void timerCallback() override
    {
        if (changed.exchange (false))
        {
            read();
            startTimerHz (50);
        }
        else
            startTimer (std::min (250, getTimerInterval() + 10));
    }

    std::atomic<bool> changed { false };
};

// On or off (a boolean): a tick box, 8 in and 10 from the top and bottom.
class TickRow final : public RowControl
{
public:
    explicit TickRow (Parameter& p) : RowControl (p)
    {
        read();
        tick.onClick = [this] { if (on() != tick.getToggleState()) setInOneGesture (parameter, tick.getToggleState() ? 1.0f : 0.0f); };
        add (tick);
    }
    void resized() override
    {
        auto r = whole (*this);
        r.removeFromLeft (8);
        tick.setBounds (area (r.reduced (0, 10)));
    }
    void read() override { tick.setToggleState (on(), false); }

private:
    bool on() const { return parameter.getValue() >= 0.5f; }
    kf::ui::TickBox tick;
};

// Two steps: two buttons side by side, 80 wide, its two steps' words on them, one of
// them down. Set by its words where it has words (a plug-in's steps may be uneven).
class SwitchRow final : public RowControl
{
public:
    explicit SwitchRow (Parameter& p) : RowControl (p)
    {
        for (auto& side : sides)
        {
            side.setRadioGroupId (293847);
            side.setClickingTogglesState (true);
        }
        sides[0].setButtonText (parameter.getText (0.0f, 16));
        sides[1].setButtonText (parameter.getText (1.0f, 16));
        sides[0].setConnectedEdges (kf::ui::Button::ConnectedOnRight);
        sides[1].setConnectedEdges (kf::ui::Button::ConnectedOnLeft);
        sides[0].setToggleState (true, false);
        read();
        sides[1].onStateChange = [this] { secondChanged(); };
        for (auto& side : sides) add (side);
    }
    void resized() override
    {
        auto r = whole (*this).reduced (0, 8);
        r.removeFromLeft (8);
        for (auto& side : sides) side.setBounds (area (r.removeFromLeft (80)));
    }
    void read() override
    {
        const bool second = on();
        if (sides[1].getToggleState() == second) return;
        sides[1].setToggleState (second, false);
        sides[0].setToggleState (! second, false);
    }

private:
    void secondChanged()
    {
        const bool second = sides[1].getToggleState();
        if (on() == second) return;
        const bool hasWords = ! parameter.getAllValueStrings().empty();
        setInOneGesture (parameter, hasWords ? parameter.getValueForText (sides[second ? 1 : 0].getButtonText()) : (second ? 1.0f : 0.0f));
    }
    // On its second step: by its words if it has them (words it doesn't list: its value
    // rounded), else over halfway.
    bool on() const
    {
        const auto words = parameter.getAllValueStrings();
        if (words.empty()) return parameter.getValue() > 0.5f;
        auto index = kf::indexOf (words, parameter.getCurrentValueAsText());
        if (index < 0) index = kf::roundToInt (parameter.getValue());
        return index == 1;
    }
    kf::ui::Button sides[2];
};

// Steps with words: a menu of them, set by the words chosen.
class MenuRow final : public RowControl
{
public:
    explicit MenuRow (Parameter& p) : RowControl (p), words (p.getAllValueStrings())
    {
        menu.addItemList (words, 1);
        read();
        menu.onChange = [this] { if (parameter.getCurrentValueAsText() != menu.getText()) setInOneGesture (parameter, parameter.getValueForText (menu.getText())); };
        add (menu);
    }
    void resized() override
    {
        auto r = whole (*this);
        r.removeFromLeft (8);
        menu.setBounds (area (r.reduced (0, 10)));
    }

private:
    // Its words chosen; words it doesn't list, the step its value is nearest.
    void read() override
    {
        auto index = kf::indexOf (words, parameter.getCurrentValueAsText());
        if (index < 0) index = kf::roundToInt (parameter.getValue() * (float) ((int) words.size() - 1));
        menu.setSelectedItemIndex (index, kf::ui::ComboBox::Notify::none);
    }
    kf::ui::ComboBox menu;
    const std::vector<kf::String> words;
};

// Anything else: a slider (in steps, if it has them; a double click its default; not the
// wheel) and its value in words beside it, 80 wide, outlined. A drag is one gesture.
class SliderRow final : public RowControl
{
public:
    explicit SliderRow (Parameter& p) : RowControl (p)
    {
        const auto steps = parameter.getNumSteps();
        if (steps != Parameter::defaultNumSteps()) slider.setRange (0.0, 1.0, 1.0 / (steps - 1.0));
        else slider.setRange (0.0, 1.0);
        slider.setDoubleClickReturnValue (true, p.getDefaultValue());
        slider.setScrollWheelEnabled (false);
        add (slider);

        if (auto* l = kf::ui::lookFor (slider)) value.setOutlineColour (l->sliderTyping (slider).outline);
        value.setBorderSize ({ 1, 1, 1, 1 });
        value.setJustificationType (kf::draw::centred);
        add (value);

        read();
        slider.onValueChange = [this] { moved(); };
        slider.onDragStart = [this] { dragging = true; parameter.beginChangeGesture(); };
        slider.onDragEnd = [this] { dragging = false; parameter.endChangeGesture(); };
    }
    void resized() override
    {
        auto r = whole (*this).reduced (0, 10);
        value.setBounds (area (r.removeFromRight (80)));
        r.removeFromLeft (6);
        slider.setBounds (area (r));
    }
    void read() override
    {
        if (dragging) return;
        slider.setValue (parameter.getValue(), kf::ui::Slider::Notify::none);
        value.setText (parameter.getCurrentValueAsText());
    }

private:
    void moved()
    {
        const auto now = (float) slider.getValue();
        if (kf::approximatelyEqual (parameter.getValue(), now)) return;
        if (! dragging) parameter.beginChangeGesture();
        parameter.setValueNotifyingHost (now);
        value.setText (parameter.getCurrentValueAsText());
        if (! dragging) parameter.endChangeGesture();
    }
    kf::ui::Slider slider { kf::ui::Slider::Style::linearHorizontal, kf::ui::Slider::TextBox::none };
    kf::ui::Label value;
    bool dragging = false;
};

// The control a parameter gets: a tick box if it's on or off; a switch for two steps (as
// most hosts show them); a menu for its words when it has fewer than 1000 steps and a
// word for each (or one more or fewer); else a slider.
std::unique_ptr<RowControl> controlFor (Parameter& p)
{
    if (p.isBoolean()) return std::make_unique<TickRow> (p);
    const auto steps = p.getNumSteps();
    if (steps == 2) return std::make_unique<SwitchRow> (p);
    if (steps < 1000)
        if (const auto words = p.getAllValueStrings(); ! words.empty() && std::abs (steps - (int) words.size()) <= 1)
            return std::make_unique<MenuRow> (p);
    return std::make_unique<SliderRow> (p);
}

// A parameter's row: its name, 100 wide, set right; its control; its unit, 50 wide. Its
// name and unit read again when the device says they've changed.
class ParameterRow final : public kf::ui::View, private DeviceInstance::Listener, private kf::AsyncUpdater
{
public:
    ParameterRow (DeviceInstance& d, Parameter& p) : device (d), parameter (p), control (controlFor (p))
    {
        device.addListener (this);
        name.setText (parameter.getName (128));
        name.setJustificationType (kf::draw::centredRight);
        name.setInterceptsMouseClicks (false, false);
        add (name);
        unit.setText (parameter.getLabel());
        unit.setInterceptsMouseClicks (false, false);
        add (unit);
        add (*control);
        setSize (listWidth, rowHeight);
    }
    ~ParameterRow() override
    {
        cancelPendingUpdate();
        device.removeListener (this);
        remove (*control);
    }
    void resized() override
    {
        auto r = whole (*this);
        name.setBounds (area (r.removeFromLeft (100)));
        unit.setBounds (area (r.removeFromRight (50)));
        control->setBounds (area (r));
    }

private:
    void audioProcessorParameterChanged (DeviceInstance*, int, float) override {}
    void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails& details) override
    {
        if (! details.parameterInfoChanged) return;
        if (kf::messages::isThisTheMessageThread()) handleAsyncUpdate();
        else triggerAsyncUpdate();
    }
    void handleAsyncUpdate() override
    {
        name.setText (parameter.getName (128));
        unit.setText (parameter.getLabel());
        control->read();
    }

    DeviceInstance& device;
    Parameter& parameter;
    kf::ui::Label name, unit;
    std::unique_ptr<RowControl> control;
};

struct ParameterItem final : public kf::ui::TreeViewItem
{
    ParameterItem (DeviceInstance& d, Parameter& p) : device (d), parameter (p) {}
    bool mightContainSubItems() override { return false; }
    std::unique_ptr<kf::ui::View> createItemComponent() override { return std::make_unique<ParameterRow> (device, parameter); }
    int getItemHeight() const override { return rowHeight; }

    DeviceInstance& device;
    Parameter& parameter;
};

// A heading and what's in it: the automatable parameters only, and groups with any.
struct GroupItem final : public kf::ui::TreeViewItem
{
    // A plug-in's own group, as it gives it.
    GroupItem (DeviceInstance& d, const kf::plugins::ParameterGroup& group) : name (group.name)
    {
        for (auto& node : group.children)
        {
            if (auto* p = node.parameter; p != nullptr && p->isAutomatable()) addSubItem (new ParameterItem (d, *p));
            if (auto* inner = node.group.get())
                if (auto item = std::make_unique<GroupItem> (d, *inner); item->getNumSubItems() != 0) addSubItem (item.release());
        }
    }
    // Any other device's: its parameters in their order, in no group.
    explicit GroupItem (DeviceInstance& d)
    {
        for (auto* p : d.getParameters())
            if (p->isAutomatable()) addSubItem (new ParameterItem (d, *p));
    }
    bool mightContainSubItems() override { return getNumSubItems() > 0; }
    std::unique_ptr<kf::ui::View> createItemComponent() override { return std::make_unique<kf::ui::Label> (name); }

    kf::String name;
};

std::unique_ptr<GroupItem> allOf (DeviceInstance& d)
{
    if (auto* plugin = d.asPlugin()) return std::make_unique<GroupItem> (d, plugin->parameterTree());
    return std::make_unique<GroupItem> (d);
}

// How many levels of headings are below an item.
int depthBelow (const kf::ui::TreeViewItem& item)
{
    int deepest = 0;
    for (int i = 0; i < item.getNumSubItems(); ++i) deepest = std::max (deepest, 1 + depthBelow (*item.getSubItem (i)));
    return deepest;
}
} // namespace

// The tree: every heading open, its root hidden, 400 wide and an indent more for each
// level of headings.
struct GenericPanel::Pimpl
{
    explicit Pimpl (DeviceInstance& d) : all (allOf (d))
    {
        tree.setSize (listWidth + tree.getIndentSize() * depthBelow (*all), 400);
        tree.setDefaultOpenness (true);
        tree.setRootItemVisible (false);
        tree.setRootItem (all.get());
    }
    ~Pimpl() { tree.setRootItem (nullptr); }

    std::unique_ptr<GroupItem> all;
    kf::ui::TreeView tree;
};

// As wide as the list and its scroll bar, as high as the list (125 to 400); resizable.
GenericPanel::GenericPanel (DeviceInstance& d) : DevicePanel (d), pimpl (std::make_unique<Pimpl> (d))
{
    auto* scroller = pimpl->tree.getViewport();
    setOpaque (true);
    add (pimpl->tree);
    setResizable (true, false);
    const auto* rows = scroller->getViewedComponent();
    setSize (rows->getWidth() + scroller->getVerticalScrollBar().getWidth(), std::clamp (rows->getHeight(), 125, 400));
}

GenericPanel::~GenericPanel() { remove (pimpl->tree); }

void GenericPanel::paint (kf::draw::Canvas& c)
{
    c.setColour (theme::ground);
    c.fillAll();
}

void GenericPanel::resized() { pimpl->tree.setBounds (localBounds()); }

} // namespace kal::editors
