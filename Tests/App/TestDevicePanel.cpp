// kal::DevicePanel, a device's window of Kalibre's own (0199 layer 7, piece 5c, step 5),
// against JUCE's AudioProcessorEditor, whose rules it ports: the same steps on each, every
// answer the same (resizing, limits, the corner, the host's scale, the window's peer), and
// a device's one active panel as JUCE's processor's one active editor. Kalibre's is a view of
// Kalibre's own since piece 6, step 4 (its corner, limits and scale ported, kf::ui::ResizableCorner
// and kf::ui::BoundsConstrainer): read through its own calls, the log's words the same (an API move).

#include "Check.h"
#include "EditorsJuce.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "JuceEditors.h"
#include "Resizing.h"

#include <type_traits>

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace
{
struct JuceSide final : public juce::AudioProcessorEditor
{
    explicit JuceSide (juce::AudioProcessor& p) : AudioProcessorEditor (p) {}
};
struct OwnSide final : public kal::DevicePanel
{
    explicit OwnSide (kal::DeviceInstance& d) : DevicePanel (d) {}
};

// JUCE's processor, with an editor or without.
struct Holder final : public juce::AudioProcessor
{
    bool windowed = true;
    const juce::String getName() const override { return "Holder"; }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    juce::AudioProcessorEditor* createEditor() override { return windowed ? new JuceSide (*this) : nullptr; }
    bool hasEditor() const override { return windowed; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};

// Kalibre's: a device kind given a panel, and one not.
struct Windowed final : public kf::audio::Processor
{
    kf::String getName() const override { return "Windowed"; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};
struct Bare final : public kf::audio::Processor
{
    kf::String getName() const override { return "Bare"; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
};

std::string text (juce::Rectangle<int> r) { return r.toString().toStdString(); }
std::string text (kf::draw::IntRect r) { return text (juce::Rectangle<int> (r.x, r.y, r.w, r.h)); }

template <typename Constrainer>
std::string limits (Constrainer* c)
{
    if (c == nullptr) return "none";
    return std::to_string (c->getMinimumWidth()) + "x" + std::to_string (c->getMinimumHeight()) + "-"
         + std::to_string (c->getMaximumWidth()) + "x" + std::to_string (c->getMaximumHeight());
}

// Its corners, as each holds them: JUCE's children, Kalibre's own views.
std::string corners (JuceSide& p, int& n)
{
    std::string s;
    for (auto* ch : p.getChildren())
        if (auto* r = dynamic_cast<juce::ResizableCornerComponent*> (ch))
        {
            ++n;
            s += ", corner " + text (r->getBounds()) + (r->isVisible() ? " shown" : " hidden") + (r->isAlwaysOnTop() ? " on top" : "");
        }
    return s;
}
std::string corners (OwnSide& p, int& n)
{
    std::string s;
    for (auto* ch : p.children())
        if (auto* r = dynamic_cast<kf::ui::ResizableCorner*> (ch))
        {
            ++n;
            s += ", corner " + text (r->bounds().getSmallestIntegerContainer()) + (r->isVisible() ? " shown" : " hidden") + (r->isAlwaysOnTop() ? " on top" : "");
        }
    return s;
}
// The host's scale: JUCE's as its transform, Kalibre's as its scale.
std::pair<float, float> scaleOf (JuceSide& p) { const auto t = p.getTransform(); return { t.mat00, t.mat11 }; }
std::pair<float, float> scaleOf (OwnSide& p) { return { p.scale(), p.scale() }; }

template <typename Panel>
std::string state (Panel& p)
{
    std::string s = "resizable " + std::to_string (p.isResizable()) + ", limits " + limits (p.getConstrainer())
                  + ", bounds " + text (p.getBounds());
    int n = 0;
    s += corners (p, n);
    s += ", corners " + std::to_string (n);
    const auto [sx, sy] = scaleOf (p);
    s += ", transform " + std::to_string (sx) + " " + std::to_string (sy);
    return s;
}

// The window it's shown in told its limits when it takes it, and told again when they change:
// JUCE's peer, its own window on the desktop; Kalibre's, a window of Kalibre's own, holding it
// (it reads them as it takes it, and hears onLimitsChanged).
struct OnScreen
{
    std::function<const void*()> told;
    std::function<void()> gone;
};
OnScreen show (JuceSide& p)
{
    p.addToDesktop (juce::ComponentPeer::windowIsTemporary | juce::ComponentPeer::windowIgnoresKeyPresses);
    auto* peer = p.getPeer();
    return { [peer] () -> const void* { return peer != nullptr ? peer->getConstrainer() : nullptr; }, [&p] { p.removeFromDesktop(); } };
}
OnScreen show (OwnSide& p)
{
    auto heard = std::make_shared<const void*> (p.getConstrainer());
    p.onLimitsChanged = [heard] (kf::ui::BoundsConstrainer* c) { *heard = c; };
    return { [heard] { return *heard; }, [&p] { p.onLimitsChanged = nullptr; } };
}

// The same steps on either.
template <typename Panel>
std::vector<std::string> walk (Panel& p)
{
    std::vector<std::string> log;
    auto note = [&] (const char* what) { log.push_back (std::string (what) + ": " + state (p)); };
    note ("made");
    p.setSize (300, 200);
    note ("sized");
    p.setResizeLimits (200, 100, 800, 600);
    note ("limits");
    p.setBoundsConstrained ({ 0, 0, 1000, 50 });
    note ("too wide and too short");
    p.setBounds (100, 100, 400, 300);
    p.setBoundsConstrained ({ 50, 100, 450, 300 });   // its left edge dragged out
    note ("left edge dragged");
    p.setBoundsConstrained ({ 100, 0, 400, 400 });    // its top dragged up
    note ("top dragged");
    p.setBoundsConstrained ({ 100, 100, 1000, 1000 }); // its bottom right dragged out
    note ("corner dragged");
    p.setResizable (true, true);
    note ("with a corner");
    p.setSize (500, 400);
    note ("resized with a corner");
    p.setResizeLimits (250, 150, 700, 500);
    note ("new limits with a corner");
    p.setScaleFactor (1.5f);
    note ("scaled");
    p.setScaleFactor (1.0f);
    note ("scaled back");
    p.setResizable (false, false);
    note ("corner taken away");
    p.setResizable (true, false);
    note ("resizable, no corner");
    p.setResizeLimits (300, 300, 300, 300);
    note ("one size only");

    using Constrainer = std::conditional_t<std::is_base_of_v<juce::Component, Panel>, juce::ComponentBoundsConstrainer, kf::ui::BoundsConstrainer>;
    Constrainer own;
    own.setSizeLimits (100, 100, 400, 400);
    p.setConstrainer (&own);
    log.push_back ("custom is its: " + std::to_string (p.getConstrainer() == &own));
    note ("custom constrainer");
    p.setResizeLimits (10, 10, 20, 20);   // no effect with one of its own (JUCE asserts)
    log.push_back ("custom still its: " + std::to_string (p.getConstrainer() == &own) + ", limits " + limits (&own));
    note ("limits ignored");
    p.setResizable (true, true);
    note ("corner with custom");
    p.setBoundsConstrained ({ 0, 0, 5000, 5000 });
    note ("custom clips");
    Constrainer fixed;
    fixed.setSizeLimits (250, 250, 250, 250);
    p.setConstrainer (&fixed);
    note ("custom of one size");
    p.setResizeLimits (10, 10, 20, 20);   // still no effect: not made resizable by them
    note ("limits ignored, one size");

    // On the desktop: its window's peer told its limits, and told again when they change.
    auto shown = show (p);
    log.push_back ("peer told: " + std::to_string (shown.told() == &fixed));
    p.setConstrainer (&own);
    log.push_back ("peer told again: " + std::to_string (shown.told() == &own));
    shown.gone();

    p.setResizable (false, false);
    p.setConstrainer (nullptr);
    log.push_back ("none: " + std::to_string (p.getConstrainer() == nullptr));
    p.setBoundsConstrained ({ 5, 6, 5000, 4000 });
    note ("no constrainer");
    return log;
}

void same (const std::vector<std::string>& own, const std::vector<std::string>& juce)
{
    CHECK_EQ (own.size(), juce.size());
    for (size_t i = 0; i < own.size() && i < juce.size(); ++i)
        if (own[i] != juce[i]) { std::printf ("  step %d:\n    Kalibre's \"%s\"\n    JUCE's    \"%s\"\n", (int) i, own[i].c_str(), juce[i].c_str()); CHECK (own[i] == juce[i]); }
}
} // namespace

TEST ("stage 6 (0199, layer 7, piece 5c): Kalibre's own device panel resizes as JUCE's editor does: resizable by its limits, kept to them from the side dragged, its corner, the host's scale, its window's peer told, a constrainer of its own")
{
    Holder holder;
    JuceSide theirs (holder);
    const auto juceLog = walk (theirs);

    kal::DeviceInstance device (std::make_unique<Windowed>());
    OwnSide ours (device);
    const auto ownLog = walk (ours);

    same (ownLog, juceLog);
    CHECK (ownLog.size() > 20);
}

TEST ("stage 6 (0199, layer 7, piece 5c): a device has one active panel at a time, as JUCE's processor has one active editor: none made while one's open, the next once it's closed, one not made active leaving it be, a device with none given a generic one")
{
    kal::DeviceInstance::setPanel<Windowed> ([] (kal::DeviceInstance& d, Windowed&) -> kal::DevicePanel* { return new OwnSide (d); });

    // The same steps on each: JUCE's processor and Kalibre's device.
    auto steps = [] (auto& p, auto make, auto close, auto open, auto& bare)
    {
        std::vector<std::string> log;
        auto active = [&] { return p.getActiveEditor(); };
        log.push_back ("at first: " + std::to_string (active() == nullptr) + ", has one: " + std::to_string (p.hasEditor()));
        auto* first = p.createEditorAndMakeActive();
        log.push_back ("made: " + std::to_string (first != nullptr) + ", active: " + std::to_string (active() == first));
        auto* second = p.createEditorAndMakeActive();   // JUCE asserts: one's open
        log.push_back ("again: " + std::to_string (second == nullptr) + ", still the first: " + std::to_string (active() == first));
        close (first);
        log.push_back ("closed: " + std::to_string (active() == nullptr));
        auto* third = p.createEditorAndMakeActive();
        log.push_back ("made again: " + std::to_string (third != nullptr) + ", active: " + std::to_string (active() == third));
        auto* loose = make();   // made, not made active
        close (loose);
        log.push_back ("another closed: " + std::to_string (active() == third));
        // Opened as Kalibre opens windows (editors::open): the one open closed first.
        auto* opened = open (p);
        log.push_back ("opened: " + std::to_string (opened != nullptr) + ", active: " + std::to_string (active() == opened)
                       + ", resizable " + std::to_string (opened != nullptr && opened->isResizable()));
        close (opened);
        log.push_back ("closed again: " + std::to_string (active() == nullptr));
        // None of its own: a generic one, never active.
        auto* generic = open (bare);
        log.push_back ("generic: " + std::to_string (generic != nullptr) + ", active: " + std::to_string (bare.getActiveEditor() == nullptr)
                       + ", resizable " + std::to_string (generic != nullptr && generic->isResizable()) + ", has one: " + std::to_string (bare.hasEditor()));
        close (generic);
        return log;
    };

    Holder holder, bareHolder;
    bareHolder.windowed = false;
    const auto juceLog = steps (holder, [&] { return new JuceSide (holder); },
                                [] (juce::AudioProcessorEditor* e) { kal::editors::close (e); },
                                [] (juce::AudioProcessor& p) { return kal::editors::open (p); }, bareHolder);

    kal::DeviceInstance device (std::make_unique<Windowed>()), bare (std::make_unique<Bare>());
    const auto ownLog = steps (device, [&] { return new OwnSide (device); },
                               [] (kal::DevicePanel* e) { kal::editors::close (e); },
                               [] (kal::DeviceInstance& d) { return kal::editors::open (d); }, bare);

    same (ownLog, juceLog);
    CHECK_EQ (ownLog.size(), (size_t) 9);
    kal::DeviceInstance::setPanel<Windowed> (nullptr);
}
