// Modulators as devices (decision 0148): added from Add > Kalibre, their kind
// and targets chosen in the rack, printed into automation over a clip.

#include "Check.h"
#include "OwnTypesJuce.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "PluginManager.h"
#include "PluginMenu.h"
#include "Theme.h"
#include "JuceLook.h"
#include "BuiltinInstruments.h"
#include "Modulation.h"
#include "UiJuce.h"   // the tests' JUCE half (0199 layer 7, piece 6, step 11)

using namespace kal;
using namespace juce;

namespace
{
const Modulator* firstModulator (const Controller& c, Id track)
{
    const auto* t = c.project.track (track);
    return t && ! t->modulators.empty() ? &t->modulators.front() : nullptr;
}
} // namespace

TEST ("modulators: added with nothing to move, a control chosen, the kind changed with its targets kept, each one undo step")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
    const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    c.focusTrack = t;
    c.refresh();

    const Id mod = c.addModulator (t, ModKind::Lfo);
    CHECK (mod != 0);
    const auto* m = firstModulator (c, t);
    CHECK (m != nullptr);
    if (! m) return;
    CHECK (m->targets.empty());
    CHECK (m->on);
    CHECK_EQ (m->name, std::string ("LFO"));

    c.addModulatorTarget (t, mod, dev, 6, "Cutoff");
    c.addModulatorTarget (t, mod, dev, 6, "Cutoff");   // once is enough
    m = firstModulator (c, t);
    CHECK_EQ (m->targets.size(), size_t (1));

    c.setModulatorKind (t, mod, ModKind::Adsr);
    m = firstModulator (c, t);
    CHECK (m->kind == ModKind::Adsr);
    CHECK_EQ (m->name, std::string ("ADSR"));
    CHECK_EQ (m->targets.size(), size_t (1));

    c.setModulatorKind (t, mod, ModKind::Wavetable);
    CHECK (! firstModulator (c, t)->table.empty());   // a wavetable has a shape to play

    CHECK (c.undo());
    CHECK (firstModulator (c, t)->kind == ModKind::Adsr);
    c.removeModulatorTarget (t, mod, 0);
    CHECK (firstModulator (c, t)->targets.empty());
    CHECK (c.undo());
    CHECK (c.undo());
    CHECK (c.undo());
    CHECK (firstModulator (c, t)->targets.empty());
    CHECK (c.undo());
    CHECK (firstModulator (c, t) == nullptr);
}

TEST ("modulators: printed over the chosen clip into a lane, switched off, the control left where it sat")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
    const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    Clip clip;
    clip.id = c.project.newId();
    clip.start = PPQ * 4;
    clip.length = PPQ * 8;
    c.project.track (t)->clips().push_back (clip);
    c.focusTrack = t;
    c.refresh();
    auto* inst = engine.deviceInstance (dev);
    CHECK (inst != nullptr);
    if (! inst) return;
    auto* param = inst->getParameters()[6];
    param->setValue (0.4f);

    const Id mod = c.addModulator (t, ModKind::Lfo);
    c.addModulatorTarget (t, mod, dev, 6, param->getName (64));
    c.apply ("Square", [&] (Project& p)
    {
        auto& m = p.track (t)->modulators.front();
        m.shape = LfoShape::Square;
        m.syncBeats = 2;
        m.targets.front().amount = 0.5;
    });
    param->setValue (0.83f);   // where a block of modulation left it

    // Nothing chosen: nothing printed.
    c.printModulator (t, mod);
    CHECK (c.project.track (t)->automation.empty());
    CHECK (firstModulator (c, t)->on);

    c.selectedClips = { clip.id };
    c.printModulator (t, mod);
    const auto* track = c.project.track (t);
    CHECK_EQ (track->automation.size(), size_t (1));
    if (track->automation.empty()) return;
    const auto& lane = track->automation.front();
    CHECK (lane.target.device == dev);
    CHECK_EQ (lane.target.param, 6);
    CHECK (lane.shown);
    // From where it sat (0.4), half its range up and down, a beat each way.
    CHECK (std::abs (edit::valueAt (lane, PPQ * 4 + PPQ / 2, 0) - 0.9) < 1e-3);
    CHECK (std::abs (edit::valueAt (lane, PPQ * 5 + PPQ / 2, 0) - 0.0) < 1e-3);
    CHECK (std::abs (edit::valueAt (lane, PPQ * 2, 0) - 0.4) < 1e-3);
    CHECK (std::abs (edit::valueAt (lane, PPQ * 14, 0) - 0.4) < 1e-3);
    CHECK (! firstModulator (c, t)->on);
    CHECK (std::abs (param->getValue() - 0.4f) < 1e-3);   // let go of, back where it sat

    // One undo step brings the modulator back on, and no lane.
    CHECK (c.undo());
    CHECK (c.project.track (t)->automation.empty());
    CHECK (firstModulator (c, t)->on);
}

TEST ("modulators: a follower isn't printed; the rack shows each modulator's kind, targets by plug-in, and Print")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Bass");
        const Id dev = edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
        Clip clip;
        clip.id = c.project.newId();
        clip.length = PPQ * 4;
        c.project.track (t)->clips().push_back (clip);
        c.focusTrack = t;
        c.refresh();
        const Id mod = c.addModulator (t, ModKind::EnvelopeFollower);
        c.addModulatorTarget (t, mod, dev, 6, "Cutoff");
        c.selectedClips = { clip.id };
        c.printModulator (t, mod);
        CHECK (c.project.track (t)->automation.empty());
        CHECK (firstModulator (c, t)->on);

        c.setModulatorKind (t, mod, ModKind::Lfo);
        uikf::Carried<DeviceRack> rack (c);
        rack.setSize (1400, 300);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        std::map<String, String> buttons;   // title: text
        std::function<void (Component&)> find = [&] (Component& in)
        {
            for (auto* ch : in.getChildren())
            {
                if (auto* b = uikf::viewIn<theme::HouseButton> (ch); b && b->isVisible()) buttons[toJuce (b->getTitle())] = toJuce (b->getButtonText());
                find (*ch);
            }
        };
        find (rack);
        CHECK (buttons.count ("Kind") && buttons["Kind"].startsWith ("LFO"));
        CHECK (buttons.count ("Targets") && buttons["Targets"].contains (String (c.project.device (dev)->plugin.name) + ": Cutoff"));
        CHECK (buttons.count ("Print to Automation"));
        CHECK (buttons.count ("Modulator On"));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

namespace
{
MouseEvent mouseOn (Component& comp, juce::Point<float> p, juce::Point<float> down, bool dragged, ModifierKeys mods = ModifierKeys (ModifierKeys::leftButtonModifier))
{
    return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, mods, MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f,
                       &comp, &comp, Time::getCurrentTime(), down, Time::getCurrentTime(), 1, dragged);
}

Component* findTitled (Component& in, const String& title)
{
    for (auto* ch : in.getChildren())
    {
        if (ch->getTitle() == title) return ch;
        if (auto* found = findTitled (*ch, title)) return found;
    }
    return nullptr;
}
} // namespace

TEST ("modulators: a Drawn Wavetable's shape is drawn with the mouse, each drag one undo step; Shift draws a straight line (0149)")
{
    theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pad");
        edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
        c.focusTrack = t;
        c.refresh();
        CHECK_EQ (Controller::modulatorKindName (ModKind::Wavetable), String ("Drawn Wavetable"));
        c.addModulator (t, ModKind::Wavetable);
        uikf::Carried<DeviceRack> rack (c);
        rack.setSize (1400, 420);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        auto* view = findTitled (rack, "Shape Picture");
        CHECK (view != nullptr);
        if (! view) return;
        CHECK (view->getHeight() >= 60);   // big enough to draw on
        const float w = (float) view->getWidth(), h = (float) view->getHeight();
        const float top = h * 0.5f - h * 0.42f, bottom = h * 0.5f + h * 0.42f;

        // Along the top from a quarter to three quarters of the way across.
        const auto before = c.history.size();
        const juce::Point<float> from { w * 0.25f, top };
        view->mouseDown (mouseOn (*view, from, from, false));
        for (int i = 1; i <= 10; ++i) view->mouseDrag (mouseOn (*view, { w * (0.25f + 0.05f * (float) i), top }, from, true));
        view->mouseUp (mouseOn (*view, { w * 0.75f, top }, from, true));
        CHECK_EQ (c.history.size(), before + 1);
        const auto* m = firstModulator (c, t);
        CHECK (m->table.size() >= 256);
        CHECK (std::abs (modulation::tableAt (m->table, 0.5) - 1.0) < 1e-3);
        CHECK (std::abs (modulation::tableAt (m->table, 0.3) - 1.0) < 1e-3);
        CHECK (modulation::tableAt (m->table, 0.0) < 0.5);   // the sine's start, untouched

        // Shift: a straight line from the press, bottom left to top right.
        const juce::Point<float> low { w * 0.1f, bottom };
        const ModifierKeys shift (ModifierKeys::leftButtonModifier | ModifierKeys::shiftModifier);
        view->mouseDown (mouseOn (*view, low, low, false, shift));
        view->mouseDrag (mouseOn (*view, { w * 0.5f, h * 0.9f }, low, true, shift));   // wandering on the way
        view->mouseDrag (mouseOn (*view, { w * 0.3f, top }, low, true, shift));
        view->mouseUp (mouseOn (*view, { w * 0.3f, top }, low, true, shift));
        m = firstModulator (c, t);
        CHECK (std::abs (modulation::tableAt (m->table, 0.1) + 1.0) < 0.02);
        CHECK (std::abs (modulation::tableAt (m->table, 0.2)) < 0.03);
        CHECK (std::abs (modulation::tableAt (m->table, 0.3) - 1.0) < 0.02);
        CHECK (std::abs (modulation::tableAt (m->table, 0.5) - 1.0) < 1e-3);   // the first drag's line, after where Shift's went

        // Undo takes each drag back in turn.
        CHECK (c.undo());
        CHECK (std::abs (modulation::tableAt (firstModulator (c, t)->table, 0.1) + 1.0) > 0.1);
        CHECK (c.undo());
        CHECK (std::abs (modulation::tableAt (firstModulator (c, t)->table, 0.5) - 1.0) > 0.5);

        // An LFO's shape isn't drawn on.
        c.setModulatorKind (t, firstModulator (c, t)->id, ModKind::Lfo);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        view = findTitled (rack, "Shape Picture");
        if (! view) return;
        const auto lfoBefore = c.project;
        view->mouseDown (mouseOn (*view, from, from, false));
        view->mouseDrag (mouseOn (*view, { w * 0.6f, top }, from, true));
        view->mouseUp (mouseOn (*view, { w * 0.6f, top }, from, true));
        CHECK (c.project == lfoBefore);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("modulators: a Random Shape is a new shape each time it's chosen, drawn on like any wavetable; a new one is one undo step (0150)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Pad");
    c.focusTrack = t;
    c.refresh();
    const Id a = c.addRandomModulator (t);
    const Id b = c.addRandomModulator (t);
    const auto& mods = c.project.track (t)->modulators;
    CHECK_EQ (mods.size(), size_t (2));
    if (mods.size() < 2) return;
    CHECK (mods[0].kind == ModKind::Wavetable && mods[1].kind == ModKind::Wavetable);
    CHECK_EQ (mods[0].name, std::string ("Random"));
    CHECK (mods[0].table.size() == 256);
    CHECK (mods[0].table != mods[1].table);

    const auto first = mods[0].table;
    const auto steps = c.history.size();
    c.randomShape (t, a);
    CHECK_EQ (c.history.size(), steps + 1);
    CHECK (c.project.track (t)->modulators[0].table != first);
    CHECK (c.undo());
    CHECK (c.project.track (t)->modulators[0].table == first);

    // An LFO given a random shape becomes a wavetable, named for it, what it moves kept.
    const Id lfo = c.addModulator (t, ModKind::Lfo);
    c.addModulatorTarget (t, lfo, 0, 0, "X");
    c.randomShape (t, lfo);
    const auto& m = c.project.track (t)->modulators.back();
    CHECK (m.kind == ModKind::Wavetable);
    CHECK_EQ (m.name, std::string ("Random"));
    CHECK_EQ (m.targets.size(), size_t (1));
    CHECK (b != 0);
}
