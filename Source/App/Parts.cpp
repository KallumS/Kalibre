#include "Parts.h"
#include "Pen.h"

namespace kal::parts
{

using kf::ui::Link;

class Words::Made : public kf::ui::View
{
public:
    Made() { setInterceptsMouseClicks (false, false); }
    void say (const Words& w)
    {
        if (w == now) return;
        now = w;
        describe (now.text.isEmpty() || now.unheard ? kf::ui::Role::none : kf::ui::Role::text, now.unheard ? kf::String() : now.text);
        repaint();
    }
    void paint (kf::draw::Canvas& canvas) override
    {
        if (now.text.isEmpty()) return;
        Pen g (canvas);
        g.setColour (now.ink == Ink::main ? theme::text : theme::textSecondary);
        g.setFont (theme::font (now.points, now.bold));
        const kf::draw::IntRect r (0, 0, getWidth(), getHeight());
        if (now.cut) g.drawText (now.text, r, now.justify, true);
        else g.drawFittedText (now.text, r, now.justify, now.lines);
    }
    Words now;
};

std::unique_ptr<Words::Made> Words::make() { return std::make_unique<Made>(); }
void Words::bring (Made& v, const Words& now, const Words*) { v.say (now); }
int Words::width (Made&, const Words& now, int) { return kf::draw::textWidthInt (now.text, theme::font (now.points, now.bold)) + 1; }
Part words (Words w) { return Part::of (std::move (w)); }
Part small (const kf::String& t) { Words w; w.text = t; return words (std::move (w)); }
Part heading (const kf::String& t)
{
    Words w;
    w.text = t;
    w.ink = Words::Ink::main;
    w.points = theme::bodyPoints;
    w.bold = true;
    return words (std::move (w));
}

//==============================================================================
std::unique_ptr<Tick::Made> Tick::make() { return std::make_unique<Made>(); }
void Tick::join (Made& v, Link<Tick> link)
{
    v.onClick = [&v, link] { link.tell (&Tick::onChange, v.getToggleState()); };
}
void Tick::bring (Made& v, const Tick& now, const Tick* before)
{
    v.setButtonText (now.text);
    if (before == nullptr || before->tip != now.tip) v.setTooltip (theme::wrapTip (now.tip));
    v.setToggleState (now.on, false);
    v.setEnabled (now.enabled);
}
int Tick::width (Made& v, const Tick&, int height) { return kf::roundToInt (v.kf::ui::Button::idealWidth ((float) height)); }
Part tick (Tick t) { return Part::of (std::move (t)); }

//==============================================================================
std::unique_ptr<Choice::Made> Choice::make() { return std::make_unique<Made>(); }
void Choice::join (Made& v, Link<Choice> link)
{
    v.onChange = [&v, link] { link.tell (&Choice::onChange, v.getSelectedItemIndex()); };
}
void Choice::bring (Made& v, const Choice& now, const Choice* before)
{
    using Notify = kf::ui::ComboBox::Notify;
    if (before == nullptr || before->title != now.title) v.setTitle (now.title);
    if (before == nullptr || before->tip != now.tip) v.setTooltip (theme::wrapTip (now.tip));
    if (before == nullptr || before->items != now.items)
    {
        v.clear (Notify::none);
        v.addItemList (now.items, 1);
    }
    if (v.getSelectedItemIndex() != now.chosen) v.setSelectedItemIndex (now.chosen, Notify::none);
    v.setEnabled (now.enabled);
}
int Choice::width (Made&, const Choice&, int) { return theme::px (120); }
Part choice (Choice c) { return Part::of (std::move (c)); }

//==============================================================================
std::unique_ptr<Field::Made> Field::make() { return std::make_unique<Made>(); }
void Field::join (Made& v, Link<Field> link)
{
    v.onReturnKey = [&v, link] { link.tell (link.now().onReturn ? &Field::onReturn : &Field::onDone, v.getText()); };
    v.onFocusLost = [&v, link] { link.tell (&Field::onDone, v.getText()); };
    v.onTextChange = [&v, link] { if (link.now().onType) link.tell (&Field::onType, v.getText()); };
}
void Field::bring (Made& v, const Field& now, const Field* before)
{
    if (before == nullptr || before->title != now.title) v.setTitle (now.title);
    if (before == nullptr || before->tip != now.tip) v.setTooltip (theme::wrapTip (now.tip));
    if (before == nullptr || before->hint != now.hint) v.setTextToShowWhenEmpty (now.hint);
    if (before == nullptr || before->most != now.most || before->only != now.only) v.setInputRestrictions (now.most, now.only);
    if (before == nullptr || before->justify != now.justify) v.setJustification (now.justify);
    // Being typed in, it's only changed if what's said has.
    if (v.getText() != now.text && (before == nullptr || before->text != now.text || ! v.hasKeyboardFocus (true))) v.setText (now.text, false);
    v.setEnabled (now.enabled);
}
int Field::width (Made&, const Field&, int) { return theme::px (120); }
Part field (Field f) { return Part::of (std::move (f)); }

//==============================================================================
std::unique_ptr<Press::Made> Press::make() { return std::make_unique<Made> (kf::String()); }
void Press::join (Made& v, Link<Press> link)
{
    v.onClick = [link] { link.tell (&Press::onClick); };
}
void Press::bring (Made& v, const Press& now, const Press* before)
{
    if (before == nullptr || before->text != now.text || before->tip != now.tip)
    {
        v.setButtonText (now.text);
        v.setTip (now.tip.isEmpty() ? now.text : now.tip);   // and called by its words, or its tip when they're short
    }
    if (now.title.isNotEmpty() && v.getTitle() != now.title) v.setTitle (now.title);
    if (const bool toggles = now.switches || now.group != 0; v.getClickingTogglesState() != toggles) v.setClickingTogglesState (toggles);
    v.setRadioGroupId (now.group);
    v.setToggleState (now.on, false);
    v.setEnabled (now.enabled);
}
int Press::width (Made& v, const Press& now, int) { return v.idealWidth (now.size); }
Part button (Press p) { return Part::of (std::move (p)); }

//==============================================================================
std::unique_ptr<Knob::Made> Knob::make() { return std::make_unique<Made> (theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::NoTextBox); }
void Knob::join (Made& v, Link<Knob> link)
{
    v.onDragStart = [link] { link.tell (&Knob::onStart); };
    v.onValueChange = [&v, link] { link.tell (&Knob::onMove, v.getValue(), v.isMouseButtonDown()); };
    v.onDragEnd = [link] { link.tell (&Knob::onEnd); };
}
void Knob::bring (Made& v, const Knob& now, const Knob* before)
{
    if (v.getSliderStyle() != now.style) v.setSliderStyle (now.style);
    if (before == nullptr || before->boxWide != now.boxWide || before->boxHigh != now.boxHigh)
        v.setTextBoxStyle (now.boxHigh > 0 ? theme::Slider::TextBoxBelow : theme::Slider::NoTextBox, false, now.boxWide, now.boxHigh);
    if (before == nullptr || before->least != now.least || before->most != now.most || before->step != now.step || before->middle != now.middle)
    {
        v.setRange (now.least, now.most, now.step);
        if (now.middle) v.setSkewFactorFromMidPoint (*now.middle);
    }
    if (before == nullptr || before->home != now.home || before->goesHome != now.goesHome) v.setDoubleClickReturnValue (now.goesHome, now.home);
    if (before == nullptr || before->unit != now.unit) v.setTextValueSuffix (now.unit);
    if (before == nullptr || before->title != now.title) v.setTitle (now.title);
    if (before == nullptr || before->tip != now.tip) v.setTooltip (now.tip.isEmpty() ? kf::String() : theme::wrapTip (now.tip));
    v.setValue (now.value, kf::ui::Slider::Notify::none);
}
Part knob (Knob k) { return Part::of (std::move (k)); }

Part byWords (std::vector<std::pair<kf::String, Part>> buttons, int across, int between, int high)
{
    const auto font = theme::font (high < theme::px (24) ? theme::smallPoints : theme::bodyPoints);   // as a button draws its words
    std::vector<float> wants;
    float all = 0;
    for (auto& [text, part] : buttons) { wants.push_back ((float) kf::draw::textWidthInt (text, font)); all += wants.back(); }
    const int n = (int) buttons.size();
    const float edge = 4.0f, room = (float) (across - between * (n - 1)) - edge * (float) n;
    const float spare = kf::largest (0.0f, room - all) / (float) kf::largest (1, n), scale = all > room && all > 0 ? room / all : 1.0f;
    std::vector<Part> out;
    float at = 0;
    for (int i = 0; i < n; ++i)
    {
        if (i > 0) out.push_back (gap (between));
        const float to = at + wants[(size_t) i] * scale + spare + edge;
        out.push_back (std::move (buttons[(size_t) i].second).wide (kf::roundToInt (to) - kf::roundToInt (at)));
        at = to;
    }
    return row (std::move (out)).high (high);
}

} // namespace kal::parts
