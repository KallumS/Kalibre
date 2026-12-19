// Kalibre's own list of a device's controls (editors::GenericPanel, 0199 layer 7, piece 5c,
// step 5, part 4d; its own controls and tree since piece 6, step 4b) against JUCE's GenericAudioProcessorEditor on JUCE's view of the same
// device, whose rules it ports: the same size, the same rows, each with the same control
// in the same place showing the same thing; each control used on both sets the parameter
// the same, with the same gestures; and each shows a change made elsewhere. For a device
// with every kind of parameter, a plug-in with groups in groups, and every one of
// Kalibre's own devices.

#include "Check.h"
#include "DeviceInstance.h"
#include "EditorsJuce.h"
#include "GenericPanel.h"
#include "MadeDevice.h"
#include "OwnProcessor.h"
#include "Plugin.h"
#include "PluginManager.h"
#include "PluginMenu.h"
#include "Theme.h"
#include "JuceLook.h"
#include "TreeView.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace kal;
using namespace juce;

namespace
{
bool waitUntil (std::function<bool()> done, int ms = 3000)
{
    for (int waited = 0; waited < ms && ! done(); waited += 10)
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    return done();
}

std::string at (Component& c, Component& root)
{
    const auto r = root.getLocalArea (&c, c.getLocalBounds());
    return " @" + std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " " + std::to_string (r.getWidth()) + "x" + std::to_string (r.getHeight());
}

// Every control shown, depth first: what it is, where, and what it shows.
// (The panel itself isn't on screen: what's in it is looked at as shown.)
void describe (Component& c, Component& root, std::vector<std::string>& out)
{
    if (&c != &root && ! c.isVisible()) return;
    if (auto* t = dynamic_cast<ToggleButton*> (&c))
        out.push_back ("on/off " + std::string (t->getToggleState() ? "on" : "off") + at (c, root));
    else if (auto* b = dynamic_cast<TextButton*> (&c))
        out.push_back ("button '" + b->getButtonText().toStdString() + "' " + (b->getToggleState() ? "down" : "up")
                       + " edges " + std::to_string (b->getConnectedEdgeFlags()) + at (c, root));
    else if (auto* m = dynamic_cast<ComboBox*> (&c))
    {
        std::string items;
        for (int i = 0; i < m->getNumItems(); ++i) items += "|" + m->getItemText (i).toStdString();
        out.push_back ("menu " + items + " chosen " + std::to_string (m->getSelectedItemIndex()) + at (c, root));
        return;   // its own label inside is its text, shown above
    }
    else if (auto* s = dynamic_cast<Slider*> (&c))
    {
        out.push_back ("slider " + String (s->getValue(), 6).toStdString() + " of " + String (s->getMinimum()).toStdString() + ".."
                       + String (s->getMaximum()).toStdString() + " by " + String (s->getInterval(), 8).toStdString()
                       + " default " + String (s->getDoubleClickReturnValue(), 6).toStdString() + at (c, root));
        return;
    }
    else if (auto* l = dynamic_cast<Label*> (&c))
        out.push_back ("words '" + l->getText().toStdString() + "' placed " + std::to_string (l->getJustificationType().getFlags()) + at (c, root));
    for (auto* child : c.getChildren()) describe (*child, root, out);
}

// Kalibre's, its own controls (since 0199 layer 7, piece 6, step 4b), told in the same words.
std::string at (const kf::ui::View& v, const kf::ui::View& root)
{
    int x = 0, y = 0;
    for (auto* p = &v; p != nullptr && p != &root; p = p->parent()) { x += (int) p->bounds().x; y += (int) p->bounds().y; }
    return " @" + std::to_string (x) + "," + std::to_string (y) + " " + std::to_string (v.getWidth()) + "x" + std::to_string (v.getHeight());
}
void describe (const kf::ui::View& v, const kf::ui::View& root, std::vector<std::string>& out)
{
    if (&v != &root && ! v.isVisible()) return;
    if (auto* t = dynamic_cast<const kf::ui::TickBox*> (&v))
        out.push_back ("on/off " + std::string (t->getToggleState() ? "on" : "off") + at (v, root));
    else if (auto* b = dynamic_cast<const kf::ui::Button*> (&v))
        out.push_back ("button '" + b->getButtonText().toStdString() + "' " + (b->getToggleState() ? "down" : "up")
                       + " edges " + std::to_string (b->getConnectedEdgeFlags()) + at (v, root));
    else if (auto* m = dynamic_cast<const kf::ui::ComboBox*> (&v))
    {
        std::string items;
        for (int i = 0; i < m->getNumItems(); ++i) items += "|" + m->getItemText (i).toStdString();
        out.push_back ("menu " + items + " chosen " + std::to_string (m->getSelectedItemIndex()) + at (v, root));
        return;
    }
    else if (auto* sl = dynamic_cast<const kf::ui::Slider*> (&v))
    {
        out.push_back ("slider " + String (sl->getValue(), 6).toStdString() + " of " + String (sl->getMinimum()).toStdString() + ".."
                       + String (sl->getMaximum()).toStdString() + " by " + String (sl->getInterval(), 8).toStdString()
                       + " default " + String (sl->getDoubleClickReturnValue(), 6).toStdString() + at (v, root));
        return;
    }
    else if (auto* l = dynamic_cast<const kf::ui::Label*> (&v))
        out.push_back ("words '" + l->getText().toStdString() + "' placed " + std::to_string (l->getJustificationType()) + at (v, root));
    for (auto* child : v.children()) describe (*child, root, out);
}

std::vector<std::string> describeNow (Component& panel)
{
    std::vector<std::string> out { "size " + std::to_string (panel.getWidth()) + "x" + std::to_string (panel.getHeight()) };
    if (auto* own = editors::panelOf (&panel)) describe (*own, *own, out);
    else describe (panel, panel, out);
    return out;
}

// A tree makes the rows in sight a moment after it's shown or resized (JUCE's TreeView,
// either list's), and a control shows its parameter's value on its timer, first 100 ms
// after it's made (JUCE's rule, kept): waited for until the panel stays the same for
// 30 ms, and not before `notBefore` (half a second more at most, a busy Mac).
// Settled by the clock, not by rounds (a round of the loop is 16 ms on Windows, more on a
// busy Mac): `notBefore` is past JUCE's panel's own look at its parameters (a 100 ms timer)
// after what changed, then unchanged for 30 ms; 1.5 s at most. CI's busy Mac drew one a
// little later than a 30 ms stillness alone waited for (Build 898); waiting 150 ms of
// stillness after every step took 42 minutes there and 3 on Windows' watchdog (Build 901).
int& unsettled() { static int n = 0; return n; }
std::vector<std::string> settled (Component& panel, juce::uint32 notBefore = 0)
{
    const auto giveUp = Time::getMillisecondCounter() + 1500;
    auto last = describeNow (panel);
    auto stillSince = Time::getMillisecondCounter();
    for (;;)
    {
        const auto t = Time::getMillisecondCounter();
        if (t >= notBefore && t >= stillSince + 30) break;
        if (t >= giveUp) { ++unsettled(); break; }
        MessageManager::getInstance()->runDispatchLoopUntil (10);
        auto now = describeNow (panel);
        if (now != last) stillSince = Time::getMillisecondCounter();
        last = std::move (now);
    }
    return last;
}

void settle (Component& panel) { settled (panel); }
// Just made, resized or changed: past its next look at the parameters.
std::vector<std::string> shown (Component& panel) { return settled (panel, Time::getMillisecondCounter() + 120); }

// Each control of a kind, in order, to use.
template <typename T>
void each (Component& c, std::vector<T*>& out, bool top = true)
{
    if (! top && ! c.isVisible()) return;
    if (auto* t = dynamic_cast<T*> (&c)) { out.push_back (t); return; }
    for (auto* child : c.getChildren()) each (*child, out, false);
}
template <typename T>
void each (kf::ui::View& v, std::vector<T*>& out, bool top = true)
{
    if (! top && ! v.isVisible()) return;
    if (auto* t = dynamic_cast<T*> (&v)) { out.push_back (t); return; }
    for (auto* child : v.children()) each (*child, out, false);
}

// One of the controls, counted as JUCE's are: on/off boxes, then buttons, menus and sliders.
struct Controls
{
    std::vector<ToggleButton*> toggles;
    std::vector<TextButton*> buttons;
    std::vector<ComboBox*> menus;
    std::vector<Slider*> sliders;
    std::vector<kf::ui::TickBox*> ownToggles;
    std::vector<kf::ui::Button*> ownButtons;   // not tick boxes
    std::vector<kf::ui::ComboBox*> ownMenus;
    std::vector<kf::ui::Slider*> ownSliders;

    explicit Controls (Component& panel)
    {
        if (auto* own = editors::panelOf (&panel))
        {
            each (*own, ownToggles);
            std::vector<kf::ui::Button*> all;
            each (*own, all);
            for (auto* b : all) if (dynamic_cast<kf::ui::TickBox*> (b) == nullptr) ownButtons.push_back (b);
            each (*own, ownMenus);
            each (*own, ownSliders);
        }
        else
        {
            each (panel, toggles);
            each (panel, buttons);
            each (panel, menus);
            each (panel, sliders);
        }
    }
    int count() const
    {
        return (int) (toggles.size() + buttons.size() + menus.size() + sliders.size()
                      + ownToggles.size() + ownButtons.size() + ownMenus.size() + ownSliders.size());
    }
    // The which'th used as the musician would: what kind it was.
    std::string use (int i)
    {
        const auto n = [] (auto& a, auto& b) { return (int) (a.size() + b.size()); };
        if (i < n (toggles, ownToggles))
        {
            if (! toggles.empty()) toggles[(size_t) i]->setToggleState (! toggles[(size_t) i]->getToggleState(), sendNotificationSync);
            else ownToggles[(size_t) i]->setToggleState (! ownToggles[(size_t) i]->getToggleState(), true);
            return "on/off";
        }
        if ((i -= n (toggles, ownToggles)) < n (buttons, ownButtons))
        {
            if (! buttons.empty()) buttons[(size_t) i]->setToggleState (true, sendNotificationSync);
            else ownButtons[(size_t) i]->setToggleState (true, true);
            return "button";
        }
        if ((i -= n (buttons, ownButtons)) < n (menus, ownMenus))
        {
            if (! menus.empty())
            {
                auto* m = menus[(size_t) i];
                m->setSelectedItemIndex ((m->getSelectedItemIndex() + 1) % std::max (1, m->getNumItems()), sendNotificationSync);
            }
            else
            {
                auto* m = ownMenus[(size_t) i];
                m->setSelectedItemIndex ((m->getSelectedItemIndex() + 1) % std::max (1, m->getNumItems()), kf::ui::ComboBox::Notify::sync);
            }
            return "menu";
        }
        if ((i -= n (menus, ownMenus)) < n (sliders, ownSliders))
        {
            if (! sliders.empty()) { auto* sl = sliders[(size_t) i]; sl->setValue (sl->getValue() < 0.5 ? 0.73 : 0.21, sendNotificationSync); }
            else { auto* sl = ownSliders[(size_t) i]; sl->setValue (sl->getValue() < 0.5 ? 0.73 : 0.21, kf::ui::Slider::Notify::sync); }
            return "slider";
        }
        return "nothing";
    }
};

struct Compare
{
    int differences = 0;
    void same (const std::vector<std::string>& theirs, const std::vector<std::string>& mine, const std::string& what)
    {
        const size_t n = std::max (theirs.size(), mine.size());
        for (size_t i = 0; i < n; ++i)
        {
            const auto t = i < theirs.size() ? theirs[i] : "(nothing)";
            const auto m = i < mine.size() ? mine[i] : "(nothing)";
            if (t != m && ++differences <= 40) std::printf ("    %s, line %d:\n      JUCE's:    %s\n      Kalibre's: %s\n", what.c_str(), (int) i, t.c_str(), m.c_str());
        }
    }
};

// What the device's parameters hear: each value set and each gesture.
struct Heard final : kf::audio::Parameter::Listener
{
    std::vector<std::string> log;
    void parameterValueChanged (int i, float v) override { log.push_back ("value " + std::to_string (i) + " " + String (v, 5).toStdString()); }
    void parameterGestureChanged (int i, bool starting) override { log.push_back ((starting ? "begin " : "end ") + std::to_string (i)); }
};

// Opened on both, the same steps taken on each, from the same values.
void compare (DeviceInstance& d, juce::AudioProcessor& view, const std::string& name, Compare& c)
{
    const auto& params = d.getParameters();
    std::vector<float> start;
    for (auto* p : params) start.push_back (p->getValue());
    auto restore = [&] { for (size_t i = 0; i < params.size(); ++i) params[i]->setValue (start[i]); };

    auto make = [&] (bool juces) -> std::unique_ptr<Component>
    {
        if (juces) return std::unique_ptr<Component> (new GenericAudioProcessorEditor (view));
        return std::unique_ptr<Component> (editors::carry (new editors::GenericPanel (d)));   // a view of Kalibre's own, carried (an API move)
    };
    // Made taller: every row made and shown (a tree makes only the rows in sight).
    const int tall = 40 * ((int) params.size() + 8);
    {
        auto theirs = make (true), mine = make (false);
        const auto opened = shown (*mine);
        c.same (shown (*theirs), opened, name + ", opened");
        // KALIBRE_GENERIC_PICTURES=<folder>: both kept as pictures, to be looked at side by side.
        if (auto folder = SystemStats::getEnvironmentVariable ("KALIBRE_GENERIC_PICTURES", {}); folder.isNotEmpty())
            for (auto [panel, who] : { std::pair<Component*, const char*> { theirs.get(), "juce" }, { mine.get(), "kalibre" } })
            {
                auto f = File (folder).getChildFile (String (name).replaceCharacter (' ', '-').replaceCharacter ('\'', '-') + "-" + who + ".png");
                f.deleteFile();
                if (auto out = f.createOutputStream()) PNGImageFormat().writeImageToStream (panel->createComponentSnapshot (panel->getLocalBounds(), true, 2.0f), *out);
            }
        // Rows were made: a control for each automatable parameter in sight, and its words.
        int automatable = 0;
        for (auto* p : params) automatable += p->isAutomatable() ? 1 : 0;
        CHECK (automatable == 0 || opened.size() > 3);
        CHECK (editors::isResizable (*mine));
        for (auto* p : { theirs.get(), mine.get() }) p->setSize (p->getWidth(), tall);
        c.same (shown (*theirs), shown (*mine), name + ", every row");
    }

    // Each control used, as the musician would, one panel open at a time (both would hear
    // each other's changes): the parameter told the same, and the panel showing the same.
    auto use = [&] (bool juces, int which, juce::uint32 after) -> std::vector<std::string>
    {
        restore();
        auto opened = make (juces);
        const auto madeAt = Time::getMillisecondCounter();
        auto& panel = *opened;
        panel.setSize (panel.getWidth(), tall);
        settle (panel);
        Heard heard;
        for (auto* p : params) p->addListener (&heard);
        Controls controls (panel);   // JUCE's or Kalibre's own (an API move, 0199 layer 7, piece 6)
        const std::string did = controls.use (which);
        const auto usedAt = Time::getMillisecondCounter();
        for (auto* p : params) p->removeListener (&heard);
        std::vector<std::string> out { did };
        for (auto& h : heard.log) out.push_back (h);
        for (auto* p : params) out.push_back (String (p->getValue(), 5).toStdString());
        auto now = settled (panel, std::max (madeAt, usedAt) + after);   // past its next look at the parameters
        out.insert (out.end(), now.begin(), now.end());
        return out;
    };
    // Every control JUCE's shows, and one past them (nothing used): counted once.
    int controls = 0;
    {
        auto theirs = make (true);
        theirs->setSize (theirs->getWidth(), tall);
        settle (*theirs);
        controls = Controls (*theirs).count();
    }
    // Looked at again, waiting longer, when the two differ: CI's busy Mac ran a panel's
    // 100 ms look at its parameters late, and one was caught still showing what was set,
    // not the parameter's own value (Build 902).
    for (int which = 0; which <= controls; ++which)
    {
        auto theirs = use (true, which, 120), mine = use (false, which, 120);
        if (theirs != mine) { theirs = use (true, which, 600); mine = use (false, which, 600); }
        c.same (theirs, mine, name + ", control " + std::to_string (which) + " used");
    }

    // A change made elsewhere (automation, another window): both show it, soon.
    restore();
    auto theirs = make (true), mine = make (false);
    for (auto* p : { theirs.get(), mine.get() }) p->setSize (p->getWidth(), tall);
    for (auto* p : params) if (p->isAutomatable()) p->setValueNotifyingHost (p->getValue() < 0.5f ? 1.0f : 0.0f);
    waitUntil ([] { return false; }, 400);
    c.same (shown (*theirs), shown (*mine), name + ", changed elsewhere");
    restore();
    for (auto* p : params) p->sendValueChangedMessageToListeners (p->getValue());
    waitUntil ([] { return false; }, 400);
}

// A device with every kind of parameter JUCE's list tells apart.
struct EveryKind final : public kf::audio::Processor
{
    EveryKind()
    {
        using namespace kf::audio;
        ParameterAttributes db;
        db.label = "dB";
        addParameter (std::make_unique<ParameterFloat> ("gain", 1, "Gain", kf::audio::Range<float> (-60.0f, 6.0f), 0.0f, db));
        addParameter (std::make_unique<ParameterFloat> ("stepped", 1, "Stepped", kf::audio::Range<float> (0.0f, 10.0f, 0.5f), 2.0f));
        addParameter (std::make_unique<ParameterBool> ("on", 1, "On", true));
        addParameter (std::make_unique<ParameterChoice> ("shape", 1, "Shape", std::vector<kf::String> { "Sine", "Saw", "Square" }, 1));
        addParameter (std::make_unique<ParameterChoice> ("pair", 1, "Pair", std::vector<kf::String> { "Left", "Right" }, 0));
        addParameter (std::make_unique<ParameterInt> ("voices", 1, "Voices", 1, 8, 4));
        addParameter (std::make_unique<ParameterInt> ("two", 1, "Two Steps", 0, 1, 0));
        addParameter (std::make_unique<ParameterInt> ("many", 1, "Many Steps", 0, 2000, 10));
        ParameterAttributes hidden;
        hidden.automatable = false;
        addParameter (std::make_unique<ParameterFloat> ("hidden", 1, "Not Automated", kf::audio::Range<float> (0.0f, 1.0f), 0.5f, hidden));
        addParameter (std::make_unique<ParameterFloat> ("long", 1, "A Name Longer Than The Row Has Room For, To See Where It's Cut", 0.0f, 1.0f, 0.25f));
    }
    kf::String getName() const override { return "Every Kind"; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};

// A hosted parameter of its own words (a plug-in's), discrete or not.
struct Knob final : public kf::audio::Parameter
{
    Knob (kf::String id, kf::String name, int steps, std::vector<kf::String> words = {})
        : Parameter (id, 1, name), steps (steps), words (std::move (words)) {}
    float getValue() const override { return v; }
    void setValue (float x) override { v = x; }
    float getDefaultValue() const override { return 0.0f; }
    kf::String getText (float x, int) const override
    {
        if (! words.empty()) return words[(size_t) std::min ((int) words.size() - 1, (int) (x * (float) (words.size() - 1) + 0.5f))];
        return kf::String (std::to_string ((int) (x * 100.0f + 0.5f)) + "%");
    }
    float getValueForText (const kf::String& t) const override
    {
        for (size_t i = 0; i < words.size(); ++i) if (words[i] == t) return words.size() > 1 ? (float) i / (float) (words.size() - 1) : 0.0f;
        return 0.0f;
    }
    int getNumSteps() const override { return steps; }
    bool isDiscrete() const override { return ! words.empty(); }
    std::vector<kf::String> getAllValueStrings() const override { return words; }
    float v = 0.0f;
    int steps;
    std::vector<kf::String> words;
};

// A plug-in with its parameters in groups, a group in a group, and one empty.
struct Grouped final : public kf::plugins::Plugin
{
    Grouped()
    {
        kf::plugins::ParameterGroup tree;
        tree.add (std::make_unique<Knob> ("level", "Level", kf::audio::Parameter::defaultNumSteps()));
        auto& osc = tree.addGroup ("osc", "Oscillator", " | ");
        osc.add (std::make_unique<Knob> ("wave", "Wave", 4, std::vector<kf::String> { "Sine", "Triangle", "Saw", "Square" }));
        osc.add (std::make_unique<Knob> ("sync", "Sync", 2, std::vector<kf::String> { "Free", "Synced" }));
        auto& inner = osc.addGroup ("fine", "Fine", " | ");
        inner.add (std::make_unique<Knob> ("detune", "Detune", kf::audio::Parameter::defaultNumSteps()));
        tree.addGroup ("empty", "Empty", " | ");
        tree.add (std::make_unique<Knob> ("odd", "Odd Words", 5, std::vector<kf::String> { "A", "B" }));
        setParameterTree (std::move (tree));
    }
    kf::plugins::Description describePlugin() const override
    {
        kf::plugins::Description d;
        d.name = "Grouped";
        return d;
    }
    kf::String getName() const override { return "Grouped"; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};

// Both lists in Kalibre's look, as in the app (an API move, 0199 layer 7, piece 6, step 4b):
// Kalibre's own controls take their sizes from Kalibre's look (its scroll bar, its tree's
// indent), JUCE's from JUCE's default one, which in the app is the same look.
struct InKalibresLook
{
    kal::theme::JuceLook look;
    InKalibresLook() { LookAndFeel::setDefaultLookAndFeel (&look); }
    ~InKalibresLook() { LookAndFeel::setDefaultLookAndFeel (nullptr); }
};

void compareDevice (std::unique_ptr<DeviceInstance> d, const std::string& name, Compare& c)
{
    testing::Made m (std::move (d));
    compare (*m.device, *m, name, c);
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own list of a device's controls gives JUCE's: every kind of parameter, groups in groups, its size, each control used and each change shown")
{
    InKalibresLook inLook;
    Compare c;
    unsettled() = 0;
    compareDevice (std::make_unique<DeviceInstance> (std::make_unique<EveryKind>()), "every kind", c);
    compareDevice (std::make_unique<DeviceInstance> (std::make_unique<Grouped>()), "a plug-in's groups", c);
    std::printf ("  %d differences; %d looks never still for 30 ms\n", c.differences, unsettled());
    CHECK_EQ (c.differences, 0);
}

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own list of controls gives JUCE's for every one of Kalibre's own devices")
{
    InKalibresLook inLook;
    Compare c;
    unsettled() = 0;
    PluginManager pm;
    int devices = 0;
    for (const auto& d : pluginmenu::ownDevices())
    {
        kf::String error;
        auto made = pm.create (d.ref, 48000.0, 512, error);
        if (made == nullptr) { std::printf ("  %s: not made (%s)\n", d.shortName.toRawUTF8(), error.toRawUTF8()); continue; }
        ++devices;
        compareDevice (std::move (made), d.shortName.toStdString(), c);
    }
    std::printf ("  %d devices, %d differences; %d looks never still for 30 ms\n", devices, c.differences, unsettled());
    CHECK (devices > 20);
    CHECK_EQ (c.differences, 0);
}
