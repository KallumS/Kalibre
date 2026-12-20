// Kalibre's own list of a device's controls (editors::GenericPanel, 0199 layer 7, piece 5c,
// step 5, part 4d; its own controls and tree since piece 6, step 4b) against JUCE's
// GenericAudioProcessorEditor on JUCE's view of the same device, whose rules it ports: the
// same size, the same rows, each with the same control in the same place showing the same
// thing; each control used on both sets the parameter the same, with the same gestures; and
// each shows a change made elsewhere. For a device with every kind of parameter, a plug-in
// with groups in groups, and every one of Kalibre's own devices. JUCE's answers kept, a file
// a device and system, in Tests/App/References/generic/ (0199 layer 7, piece 8, step c):
// Kalibre's panel in a window of its own on no screen, as the rack holds it.

#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "DeviceInstance.h"
#include "GenericPanel.h"
#include "Plugin.h"
#include "PluginManager.h"
#include "PluginMenu.h"
#include "Theme.h"
#include "TreeView.h"
#include "Controls.h"
#include "Window.h"
#include "Image.h"
#include "System.h"
#include "KeptUi.h"   // JUCE's answers kept (0199 layer 7, piece 8, step c)
#include "TheLook.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "EditorsJuce.h"
 #include "MadeDevice.h"
 #include "OwnProcessor.h"
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace kal;
using kf::String;

namespace
{
bool waitUntil (std::function<bool()> done, int ms = 3000)
{
    for (int waited = 0; waited < ms && ! done(); waited += 10)
        kf::messages::runDispatchLoopUntil (10);
    return done();
}

using Lines = std::vector<std::string>;
using Describe = std::function<Lines()>;

// Kalibre's, its own controls (since 0199 layer 7, piece 6, step 4b), told in JUCE's words.
std::string at (const kf::ui::View& v, const kf::ui::View& root)
{
    int x = 0, y = 0;
    for (auto* p = &v; p != nullptr && p != &root; p = p->parent()) { x += (int) p->bounds().x; y += (int) p->bounds().y; }
    return " @" + std::to_string (x) + "," + std::to_string (y) + " " + std::to_string (v.getWidth()) + "x" + std::to_string (v.getHeight());
}
// Every control shown, depth first: what it is, where, and what it shows.
void describe (const kf::ui::View& v, const kf::ui::View& root, Lines& out)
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

// Kalibre's panel, in a window of Kalibre's own on no screen.
struct OwnPanel
{
    editors::GenericPanel panel;
    kf::ui::Window window { panel };
    explicit OwnPanel (DeviceInstance& d) : panel (d) {}
    void setHeight (int h) { window.setSize ((float) panel.getWidth(), (float) h); }
    Lines describeNow() const
    {
        Lines out { "size " + std::to_string (panel.getWidth()) + "x" + std::to_string (panel.getHeight()) };
        describe (panel, panel, out);
        return out;
    }
};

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
Lines settled (const Describe& describeNow, uint32_t notBefore = 0)
{
    const auto giveUp = kf::time::msCounter() + 1500;
    auto last = describeNow();
    auto stillSince = kf::time::msCounter();
    for (;;)
    {
        const auto t = kf::time::msCounter();
        if (t >= notBefore && t >= stillSince + 30) break;
        if (t >= giveUp) { ++unsettled(); break; }
        kf::messages::runDispatchLoopUntil (10);
        auto now = describeNow();
        if (now != last) stillSince = kf::time::msCounter();
        last = std::move (now);
    }
    return last;
}

void settle (const Describe& d) { settled (d); }
// Just made, resized or changed: past its next look at the parameters.
Lines shown (const Describe& d) { return settled (d, kf::time::msCounter() + 120); }

// Each control of a kind, in order, to use.
template <typename T>
void each (kf::ui::View& v, std::vector<T*>& out, bool top = true)
{
    if (! top && ! v.isVisible()) return;
    if (auto* t = dynamic_cast<T*> (&v)) { out.push_back (t); return; }
    for (auto* child : v.children()) each (*child, out, false);
}

// Kalibre's controls, counted as JUCE's are: on/off boxes, then buttons, menus and sliders.
struct OwnControls
{
    std::vector<kf::ui::TickBox*> toggles;
    std::vector<kf::ui::Button*> buttons;   // not tick boxes
    std::vector<kf::ui::ComboBox*> menus;
    std::vector<kf::ui::Slider*> sliders;

    explicit OwnControls (kf::ui::View& panel)
    {
        each (panel, toggles);
        std::vector<kf::ui::Button*> all;
        each (panel, all);
        for (auto* b : all) if (dynamic_cast<kf::ui::TickBox*> (b) == nullptr) buttons.push_back (b);
        each (panel, menus);
        each (panel, sliders);
    }
    int count() const { return (int) (toggles.size() + buttons.size() + menus.size() + sliders.size()); }
    // The which'th used as the musician would: what kind it was.
    std::string use (int i)
    {
        if (i < (int) toggles.size()) { toggles[(size_t) i]->setToggleState (! toggles[(size_t) i]->getToggleState(), true); return "on/off"; }
        if ((i -= (int) toggles.size()) < (int) buttons.size()) { buttons[(size_t) i]->setToggleState (true, true); return "button"; }
        if ((i -= (int) buttons.size()) < (int) menus.size())
        {
            auto* m = menus[(size_t) i];
            m->setSelectedItemIndex ((m->getSelectedItemIndex() + 1) % std::max (1, m->getNumItems()), kf::ui::ComboBox::Notify::sync);
            return "menu";
        }
        if ((i -= (int) menus.size()) < (int) sliders.size())
        {
            auto* sl = sliders[(size_t) i];
            sl->setValue (sl->getValue() < 0.5 ? 0.73 : 0.21, kf::ui::Slider::Notify::sync);
            return "slider";
        }
        return "nothing";
    }
};

#if KALIBRE_TESTS_ASK_JUCE
// JUCE's side, the same words (JUCE's panel isn't on screen: what's in it is looked at as shown).
std::string at (juce::Component& c, juce::Component& root)
{
    const auto r = root.getLocalArea (&c, c.getLocalBounds());
    return " @" + std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " " + std::to_string (r.getWidth()) + "x" + std::to_string (r.getHeight());
}
void describe (juce::Component& c, juce::Component& root, Lines& out)
{
    using namespace juce;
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
        out.push_back ("slider " + juce::String (s->getValue(), 6).toStdString() + " of " + juce::String (s->getMinimum()).toStdString() + ".."
                       + juce::String (s->getMaximum()).toStdString() + " by " + juce::String (s->getInterval(), 8).toStdString()
                       + " default " + juce::String (s->getDoubleClickReturnValue(), 6).toStdString() + at (c, root));
        return;
    }
    else if (auto* l = dynamic_cast<Label*> (&c))
        out.push_back ("words '" + l->getText().toStdString() + "' placed " + std::to_string (l->getJustificationType().getFlags()) + at (c, root));
    for (auto* child : c.getChildren()) describe (*child, root, out);
}
Describe describing (juce::Component& panel)
{
    return [&panel]
    {
        Lines out { "size " + std::to_string (panel.getWidth()) + "x" + std::to_string (panel.getHeight()) };
        describe (panel, panel, out);
        return out;
    };
}
template <typename T>
void each (juce::Component& c, std::vector<T*>& out, bool top = true)
{
    if (! top && ! c.isVisible()) return;
    if (auto* t = dynamic_cast<T*> (&c)) { out.push_back (t); return; }
    for (auto* child : c.getChildren()) each (*child, out, false);
}
struct JuceControls
{
    std::vector<juce::ToggleButton*> toggles;
    std::vector<juce::TextButton*> buttons;
    std::vector<juce::ComboBox*> menus;
    std::vector<juce::Slider*> sliders;
    explicit JuceControls (juce::Component& panel)
    {
        each (panel, toggles);
        each (panel, buttons);
        each (panel, menus);
        each (panel, sliders);
    }
    int count() const { return (int) (toggles.size() + buttons.size() + menus.size() + sliders.size()); }
    std::string use (int i)
    {
        using juce::sendNotificationSync;
        if (i < (int) toggles.size()) { toggles[(size_t) i]->setToggleState (! toggles[(size_t) i]->getToggleState(), sendNotificationSync); return "on/off"; }
        if ((i -= (int) toggles.size()) < (int) buttons.size()) { buttons[(size_t) i]->setToggleState (true, sendNotificationSync); return "button"; }
        if ((i -= (int) buttons.size()) < (int) menus.size())
        {
            auto* m = menus[(size_t) i];
            m->setSelectedItemIndex ((m->getSelectedItemIndex() + 1) % std::max (1, m->getNumItems()), sendNotificationSync);
            return "menu";
        }
        if ((i -= (int) menus.size()) < (int) sliders.size())
        {
            auto* sl = sliders[(size_t) i];
            sl->setValue (sl->getValue() < 0.5 ? 0.73 : 0.21, sendNotificationSync);
            return "slider";
        }
        return "nothing";
    }
};
#endif

struct Compare
{
    int differences = 0;
    void same (const Lines& theirs, const Lines& mine, const std::string& what)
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
    Lines log;
    void parameterValueChanged (int i, float v) override { log.push_back ("value " + std::to_string (i) + " " + String (v, 5).toStdString()); }
    void parameterGestureChanged (int i, bool starting) override { log.push_back ((starting ? "begin " : "end ") + std::to_string (i)); }
};

// JUCE's answers for a device, kept: each step's lines after a "== step" line.
struct KeptSteps
{
    std::map<std::string, Lines> steps;
    int controlSteps = 0;   // "control n used" steps: JUCE's controls, and one past them
    explicit KeptSteps (const kf::String& name)
    {
        const auto f = testing::references::file (testing::references::perSystem (name));
        if (testing::references::recording() || ! f.existsAsFile()) return;
        Lines* into = nullptr;
        for (auto& l : kf::fromLines (f.loadFileAsString()))
        {
            const auto line = l.toStdString();
            if (line.rfind ("== ", 0) == 0)
            {
                into = &steps[line.substr (3)];
                controlSteps += line.rfind ("== control ", 0) == 0 ? 1 : 0;
            }
            else if (into != nullptr) into->push_back (line);
        }
        for (auto& [step, lines] : steps)
            if (! lines.empty() && lines.back().empty()) lines.pop_back();
    }
    bool any() const { return ! steps.empty(); }
};

std::string fileName (const std::string& name)
{
    std::string out;
    for (char ch : name) out += std::isalnum ((unsigned char) ch) ? (char) std::tolower ((unsigned char) ch) : '-';
    return out;
}

// Opened on both, the same steps taken on each, from the same values; JUCE's side asked
// while it's here (`view`, JUCE's view of the device), else its kept answers.
void compare (DeviceInstance& d, void* juceView, const std::string& name, Compare& c)
{
    (void) juceView;
    const kf::String keptName = "generic/" + fileName (name);
    const KeptSteps kept (keptName);
    Lines juceAll;   // every step of JUCE's, to keep
    // A step: JUCE's lines (live, or kept), against Kalibre's.
    auto step = [&] (const std::string& what, const Lines& theirs, const Lines& mine)
    {
        c.same (theirs, mine, name + ", " + what);
        juceAll.push_back ("== " + what);
        juceAll.insert (juceAll.end(), theirs.begin(), theirs.end());
    };
    auto keptStep = [&] (const std::string& what) -> Lines
    {
        const auto it = kept.steps.find (what);
        return it != kept.steps.end() ? it->second : Lines {};
    };

    const auto& params = d.getParameters();
    // From each parameter's default: a device that sets one by chance as it's made (the
    // MIDI Production Center's seed) would otherwise give JUCE's kept answers a value of
    // its own each run (0199 layer 7, piece 8: kept, they must be the same every time).
    for (auto* p : params) p->setValue (p->getDefaultValue());
    std::vector<float> start;
    for (auto* p : params) start.push_back (p->getValue());
    auto restore = [&] { for (size_t i = 0; i < params.size(); ++i) params[i]->setValue (start[i]); };
   #if KALIBRE_TESTS_ASK_JUCE
    auto& view = *static_cast<juce::AudioProcessor*> (juceView);
    auto makeJuce = [&] { return std::make_unique<juce::GenericAudioProcessorEditor> (view); };
   #endif

    // Made taller: every row made and shown (a tree makes only the rows in sight).
    const int tall = 40 * ((int) params.size() + 8);
    {
        OwnPanel mine (d);
        const Describe own = [&mine] { return mine.describeNow(); };
       #if KALIBRE_TESTS_ASK_JUCE
        auto theirs = makeJuce();
        const auto juces = describing (*theirs);
        const auto opened = shown (own);
        step ("opened", shown (juces), opened);
       #else
        const auto opened = shown (own);
        step ("opened", keptStep ("opened"), opened);
       #endif
        // KALIBRE_GENERIC_PICTURES=<folder>: Kalibre's kept as a picture, to be looked at (JUCE's too, while it's here).
        if (const auto folder = kf::system::environment ("KALIBRE_GENERIC_PICTURES"); folder.isNotEmpty())
        {
            const auto base = kf::File (folder).getChildFile (fileName (name));
            kf::draw::Image::drawn (mine.panel.getWidth(), mine.panel.getHeight(), 2.0f, [&] (kf::draw::Canvas& g)
            {
                mine.window.paint (g, { 0, 0, (float) mine.panel.getWidth(), (float) mine.panel.getHeight() });
            }).writePng (base.withFileExtension ("kalibre.png"));
           #if KALIBRE_TESTS_ASK_JUCE
            testing::keptUi::kfPicture (theirs->createComponentSnapshot (theirs->getLocalBounds(), true, 2.0f)).writePng (base.withFileExtension ("juce.png"));
           #endif
        }
        // Rows were made: a control for each automatable parameter in sight, and its words.
        int automatable = 0;
        for (auto* p : params) automatable += p->isAutomatable() ? 1 : 0;
        CHECK (automatable == 0 || opened.size() > 3);
        CHECK (mine.panel.isResizable());
        mine.setHeight (tall);
       #if KALIBRE_TESTS_ASK_JUCE
        theirs->setSize (theirs->getWidth(), tall);
        step ("every row", shown (juces), shown (own));
       #else
        step ("every row", keptStep ("every row"), shown (own));
       #endif
    }

    // Each control used, as the musician would, one panel open at a time (both would hear
    // each other's changes): the parameter told the same, and the panel showing the same.
    auto used = [&] (Heard& heard, const std::string& did, uint32_t madeAt, uint32_t usedAt, const Describe& panel, uint32_t after)
    {
        for (auto* p : params) p->removeListener (&heard);
        Lines out { did };
        for (auto& h : heard.log) out.push_back (h);
        for (auto* p : params) out.push_back (String (p->getValue(), 5).toStdString());
        auto now = settled (panel, std::max (madeAt, usedAt) + after);   // past its next look at the parameters
        out.insert (out.end(), now.begin(), now.end());
        return out;
    };
    auto useOwn = [&] (int which, uint32_t after) -> Lines
    {
        restore();
        OwnPanel opened (d);
        const auto madeAt = kf::time::msCounter();
        opened.setHeight (tall);
        const Describe panel = [&opened] { return opened.describeNow(); };
        settle (panel);
        Heard heard;
        for (auto* p : params) p->addListener (&heard);
        OwnControls controls (opened.panel);
        const std::string did = controls.use (which);
        return used (heard, did, madeAt, kf::time::msCounter(), panel, after);
    };
   #if KALIBRE_TESTS_ASK_JUCE
    auto useJuce = [&] (int which, uint32_t after) -> Lines
    {
        restore();
        auto opened = makeJuce();
        const auto madeAt = kf::time::msCounter();
        opened->setSize (opened->getWidth(), tall);
        const auto panel = describing (*opened);
        settle (panel);
        Heard heard;
        for (auto* p : params) p->addListener (&heard);
        JuceControls controls (*opened);
        const std::string did = controls.use (which);
        return used (heard, did, madeAt, kf::time::msCounter(), panel, after);
    };
   #endif
    // Every control JUCE's shows, and one past them (nothing used): counted once (from its
    // kept answers once JUCE has gone; Kalibre's own count where there are none).
    int controls = 0;
   #if KALIBRE_TESTS_ASK_JUCE
    {
        auto theirs = makeJuce();
        theirs->setSize (theirs->getWidth(), tall);
        settle (describing (*theirs));
        controls = JuceControls (*theirs).count();
    }
   #else
    if (kept.any()) controls = kept.controlSteps - 1;
    else
    {
        OwnPanel mine (d);
        mine.setHeight (tall);
        settle ([&mine] { return mine.describeNow(); });
        controls = OwnControls (mine.panel).count();
    }
   #endif
    // Looked at again, waiting longer, when the two differ: CI's busy Mac ran a panel's
    // 100 ms look at its parameters late, and one was caught still showing what was set,
    // not the parameter's own value (Build 902).
    for (int which = 0; which <= controls; ++which)
    {
        const auto what = "control " + std::to_string (which) + " used";
        auto mine = useOwn (which, 120);
       #if KALIBRE_TESTS_ASK_JUCE
        auto theirs = useJuce (which, 120);
        if (theirs != mine) { theirs = useJuce (which, 600); mine = useOwn (which, 600); }
       #else
        const auto theirs = keptStep (what);
        if (theirs != mine) mine = useOwn (which, 600);
       #endif
        step (what, theirs, mine);
    }

    // A change made elsewhere (automation, another window): both show it, soon.
    restore();
    {
        OwnPanel mine (d);
        mine.setHeight (tall);
       #if KALIBRE_TESTS_ASK_JUCE
        auto theirs = makeJuce();
        theirs->setSize (theirs->getWidth(), tall);
       #endif
        for (auto* p : params) if (p->isAutomatable()) p->setValueNotifyingHost (p->getValue() < 0.5f ? 1.0f : 0.0f);
        waitUntil ([] { return false; }, 400);
        const auto own = shown ([&mine] { return mine.describeNow(); });
       #if KALIBRE_TESTS_ASK_JUCE
        step ("changed elsewhere", shown (describing (*theirs)), own);
       #else
        step ("changed elsewhere", keptStep ("changed elsewhere"), own);
       #endif
    }
    restore();
    for (auto* p : params) p->sendValueChangedMessageToListeners (p->getValue());
    waitUntil ([] { return false; }, 400);
    // JUCE's answers kept, or checked against those kept, while it's here (where they
    // differ, the step and line said first).
   #if KALIBRE_TESTS_ASK_JUCE
    int shownApart = 0;
    for (const auto& [what, lines] : kept.steps)
    {
        Lines live;
        for (size_t i = 0; i < juceAll.size(); ++i)
            if (juceAll[i] == "== " + what)
                for (size_t k = i + 1; k < juceAll.size() && juceAll[k].rfind ("== ", 0) != 0; ++k) live.push_back (juceAll[k]);
        for (size_t i = 0; i < std::max (lines.size(), live.size()) && shownApart < 5; ++i)
            if ((i < lines.size() ? lines[i] : "(none)") != (i < live.size() ? live[i] : "(none)"))
                std::printf ("    %s, %s, line %d: kept \"%s\", JUCE now \"%s\"\n", name.c_str(), what.c_str(), (int) i,
                             i < lines.size() ? lines[i].c_str() : "(none)", i < live.size() ? live[i].c_str() : "(none)"), ++shownApart;
    }
   #endif
    testing::references::juceWordsOnThisSystem (keptName, juceAll);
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

void compareDevice (std::unique_ptr<DeviceInstance> d, const std::string& name, Compare& c)
{
   #if KALIBRE_TESTS_ASK_JUCE
    testing::Made m (std::move (d));
    compare (*m.device, static_cast<juce::AudioProcessor*> (m.juce()), name, c);
   #else
    compare (*d, nullptr, name, c);
   #endif
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own list of a device's controls gives JUCE's: every kind of parameter, groups in groups, its size, each control used and each change shown")
{
    // Both lists in Kalibre's look, as in the app (an API move, 0199 layer 7, piece 6, step 4b):
    // Kalibre's own controls take their sizes from Kalibre's look (its scroll bar, its tree's
    // indent), JUCE's from JUCE's default one, which in the app was the same look.
    testing::TheLook look;
    Compare c;
    unsettled() = 0;
    compareDevice (std::make_unique<DeviceInstance> (std::make_unique<EveryKind>()), "every kind", c);
    compareDevice (std::make_unique<DeviceInstance> (std::make_unique<Grouped>()), "a plug-in's groups", c);
    std::printf ("  %d differences; %d looks never still for 30 ms\n", c.differences, unsettled());
    CHECK_EQ (c.differences, 0);
}

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own list of controls gives JUCE's for every one of Kalibre's own devices")
{
    testing::TheLook look;
    Compare c;
    unsettled() = 0;
    PluginManager pm;
    int devices = 0;
    std::set<std::string> names;
    for (const auto& d : pluginmenu::ownDevices())
    {
        kf::String error;
        auto made = pm.create (d.ref, 48000.0, 512, error);
        if (made == nullptr) { std::printf ("  %s: not made (%s)\n", d.shortName.toRawUTF8(), error.toRawUTF8()); continue; }
        ++devices;
        // Its short name, or its whole one where two share it (the X/Y Morph's two): a kept file each.
        const auto name = names.insert (d.shortName.toStdString()).second ? d.shortName.toStdString() : d.name.toStdString();
        compareDevice (std::move (made), name, c);
    }
    std::printf ("  %d devices, %d differences; %d looks never still for 30 ms\n", devices, c.differences, unsettled());
    CHECK (devices > 20);
    CHECK_EQ (c.differences, 0);
}
