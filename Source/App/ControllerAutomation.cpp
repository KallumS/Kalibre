// Controller: Controls that move: what was last touched, automation written by hand, MIDI Learn and modulators. (Out of Controller.cpp, 0220.)
#include "Base64.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "MidiFile.h"
#include "Gain.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "Maths.h"
#include "Controller.h"
#include "OwnTypes.h"
#include "Json.h"
#include "PluginApart.h"
#include "Folders.h"
#include "Toolbox.h"
#include "TransientQuestion.h"
#include "DrumMachine.h"
#include "FxTracks.h"
#include "NetworkMidi.h"
#include "DrumPadsDevice.h"
#include "ClipLauncherDevice.h"
#include "BuiltinInstruments.h"
#include "LibraryScanner.h"
#include "ReaperScripts.h"
#include "NoteSplitter.h"
#include "AudioFiles.h"
#include "JsfxDevice.h"
#include "AudioTools.h"
#include "Capture.h"
#include "Modulation.h"
#include "Comp.h"
#include "MidiLearn.h"
#include "Mpe.h"
#include "Harmony.h"
#include "LuaHost.h"
#include "LuaTool/LuaTool.h"
#include "MorphProcessor.h"
#include "ProjectFile.h"
#include "Song.h"
#include "Theme.h"

namespace kal
{

//==============================================================================
void Controller::touched (const Engine::Touch& t)
{
    if (settingByChance) return;   // the device's Random (0104)
    Track* owner = nullptr;
    if (! project.device (t.device, &owner)) return;
    const bool changed = lastTouched.device != t.device || lastTouched.param != t.param;
    lastTouched = { owner->id, t.device, t.param, AutoTarget::Kind::DeviceParam, t.name };

    // Writing automation while playing, for Touch, Latch, Write and Trim.
    AutoTarget target;
    target.kind = AutoTarget::Kind::DeviceParam;
    target.device = t.device;
    target.param = t.param;
    target.paramName = t.name.toStdString();
    // One undo step for Kalibre's own devices, unless the move's written as automation, which is
    // a step itself. A JSFX's sliders, told of after they've moved, only name what its window's hand did.
    const bool telling = jsfxTellingSliders();
    if (t.gesture == 1 && ! telling) beginTurning (t.device, t.param, t.name);
    if (t.gesture == 1 && telling && turning.device == t.device && turning.param < 0) { turning.param = t.param; turning.name = t.name; }
    writeAutomation (owner->id, target, t.value, t.gesture);
    if ((writing.on && writing.track == owner->id) || (t.gesture == 2 && ownerWrites (owner->id))) turning = {};
    else if (t.gesture == 2 && ! telling) endTurning (t.device);
    if (changed) sendChangeMessage();
}

bool Controller::ownerWrites (Id track) const
{
    const auto* t = project.track (track);
    return t != nullptr && engine.isPlaying() && t->autoMode != AutoMode::Read && t->autoMode != AutoMode::Off;
}

void Controller::beginTurning (Id device, int param, const kf::String& name)
{
    const auto* d = project.device (device);
    if (d == nullptr || d->plugin.format != "Kalibre") return;   // others' plug-ins have an undo of their own
    if (turning.held > 0 && turning.device == device) { ++turning.held; return; }   // two at once: the X/Y pad
    turning = { device, param, 1, d->stateVersion, name, engine.stateOf (device) };
}

void Controller::endTurning (Id device)
{
    if (turning.held == 0 || turning.device != device || --turning.held > 0) return;
    const auto was = std::exchange (turning, {});
    auto* d = project.device (device);
    // Its own window has made a step of it (Kalibre Drums, a preset).
    if (d == nullptr || d->stateVersion != was.version || was.state.empty()) return;
    auto now = engine.stateOf (device);
    if (now.empty() || now == was.state) return;
    const auto at = kf::time::msCounter();
    dirty = true;
    if (turned.device == device && turned.param == was.param && at - turned.at < 400 && turned.steps == history.size() && turned.change == changeCount)
    {
        d->state = std::move (now);   // the wheel's next notch
        turned.at = at;
        return;
    }
    d->state = was.state;
    Project before = project;
    d->state = std::move (now);
    ++d->stateVersion;
    history.push (before, (was.name.isNotEmpty() ? was.name : kf::String (d->plugin.name)).toStdString());
    ++changeCount;
    turned = { device, was.param, at, changeCount, history.size() };
    sendChangeMessage();
}

void Controller::jsfxHeld (DeviceInstance& inst, bool down)
{
    const Id device = engine.deviceIdOf (&inst);
    if (device == 0 || settingByChance) return;
    if (down) { beginTurning (device, -1, {}); return; }
    // The script hears it on its next frame, and Kalibre of its sliders a little after.
    kf::Timer::callAfterDelay (250, [this, device, here = std::weak_ptr<bool> (alive)] { if (! here.expired()) endTurning (device); });
}

void Controller::writeAutomation (Id trackId, const AutoTarget& target, double value, int gesture)
{
    auto* owner = project.track (trackId);
    if (! owner || ! engine.isPlaying() || owner->autoMode == AutoMode::Read || owner->autoMode == AutoMode::Off) return;
    if (gesture == 1 || ! writing.on || writing.track != trackId)
    {
        if (writing.on) finishWriting();
        writing.on = true;
        writing.before = project;
        writing.track = trackId;
        writing.targets.clear();
        writing.lastTick = playhead();
    }
    auto& lane = edit::laneFor (*owner, target, value);
    if (lane.id == 0) lane.id = project.newId();
    const Tick now = playhead();
    // What the lane said up to the touch stays (UAT 23 December): the first value written isn't led up to.
    const bool first = std::find (writing.targets.begin(), writing.targets.end(), target) == writing.targets.end();
    if (first)
    {
        writing.targets.push_back (target);
        if (const auto* was = writing.before.track (trackId); was != nullptr && owner->autoMode != AutoMode::Trim)
            for (auto& l : was->automation) if (l.target == target) edit::leaveLane (lane, l, now);
    }
    const Tick from = first ? now : writing.lastTick;
    if (owner->autoMode == AutoMode::Trim)
    {
        // Trim (decision 0038): the lane keeps its shape, moved by how far the hand moved
        // the control from what the lane said when the touch began.
        const AutomationLane* original = nullptr;
        if (auto* bt = writing.before.track (trackId))
            for (auto& l : bt->automation) if (l.target == target) original = &l;
        if (original && ! original->points.empty())
        {
            if (gesture == 1 || writing.trimFrom < 0) { writing.trimFrom = edit::valueAt (*original, now, value); writing.trimStart = now; }
            const double delta = value - writing.trimFrom;
            edit::writeTrim (lane, *original, writing.trimStart, now, delta);
        }
        else edit::writeValue (lane, from, now, value);
    }
    else edit::writeValue (lane, from, now, value);
    writing.lastTick = now;
    if (gesture == 2 && (owner->autoMode == AutoMode::Touch || owner->autoMode == AutoMode::Trim))
    {
        // Let go: what it said before from here on (UAT 23 December).
        if (const auto* was = writing.before.track (trackId))
            for (auto& l : was->automation) if (l.target == target) edit::returnToLane (lane, l, now);
        finishWriting();
    }
}

void Controller::finishWriting()
{
    if (! writing.on) return;
    writing.on = false;
    writing.trimFrom = -1;
    history.push (writing.before, "Write Automation");
    dirty = true;
    refresh();
}

void Controller::touchedMix (Id track, AutoTarget::Kind kind, const kf::String& name)
{
    const auto* t = project.track (track);
    lastTouched = { track, 0, -1, kind, (t ? kf::String (t->name) + " " : kf::String()) + name };
    sendChangeMessage();
}

void Controller::learnLastTouched()
{
    if (! lastTouched.valid()) { say ("Move a control first, on a plug-in or in the mixer; then choose MIDI Learn and move a knob."); return; }
    engine.learning = true;
    say ("Move a knob, fader or button on your MIDI controller to map it to " + lastTouched.name + ui::u8 ("\xe2\x80\xa6"));
}

void Controller::forgetMapping (size_t index)
{
    if (index >= project.midiMappings.size()) return;
    apply ("Forget Mapping", [index] (Project& p) { p.midiMappings.erase (p.midiMappings.begin() + (long) index); });
}

void Controller::mapped (const MidiMapping& m, double v)
{
    auto* t = project.track (m.track);
    if (! t) return;
    switch (m.target.kind)
    {
        case AutoTarget::Kind::Volume:
            t->volumeDb = midimap::volumeFromNormal (v);
            if (auto* f = engine.fader (m.track)) f->volumeDb = (float) t->volumeDb;
            dirty = true;
            sendChangeMessage();
            break;
        case AutoTarget::Kind::Pan:
            t->pan = midimap::panFromNormal (v);
            if (auto* f = engine.fader (m.track)) f->pan = (float) t->pan;
            dirty = true;
            sendChangeMessage();
            break;
        case AutoTarget::Kind::Mute:
            if ((v >= 0.5) != t->mute)
            {
                const Id id = m.track;
                const bool on = v >= 0.5;
                apply (on ? "Mute" : "Unmute", [id, on] (Project& p) { if (auto* x = p.track (id)) x->mute = on; });
            }
            break;
        case AutoTarget::Kind::DeviceParam:
            // As if a hand moved it: it writes automation in Touch, Latch and Write.
            if (auto* p = engine.parameterOf (m.target.device, m.target.param)) p->setValueNotifyingHost ((float) v);
            break;
        case AutoTarget::Kind::SendLevel:
        case AutoTarget::Kind::MorphX:
        case AutoTarget::Kind::MorphY:
            break;
    }
}

void Controller::automateLastTouched()
{
    if (! lastTouched.valid()) { say ("Move a control first, on a plug-in or in the mixer: its automation lane appears here."); return; }
    if (! lastTouched.isPlugin())
    {
        auto lt = lastTouched;
        apply ("Automate " + lt.name, [lt] (Project& p)
        {
            auto* t = p.track (lt.track);
            if (! t) return;
            AutoTarget target;
            target.kind = lt.kind;
            const double now = lt.kind == AutoTarget::Kind::Pan ? (t->pan + 1.0) / 2.0 : (t->volumeDb + 60.0) / 66.0;
            auto& lane = edit::laneFor (*t, target, now);
            if (lane.id == 0) lane.id = p.newId();
            lane.shown = true;
        });
        say ("Automation lane for " + lt.name + " added under its track.");
        return;
    }
    auto* touchedParam = engine.parameterOf (lastTouched.device, lastTouched.param);
    const float v = touchedParam != nullptr ? touchedParam->getValue() : 0.5f;
    auto lt = lastTouched;
    apply ("Automate " + lt.name, [lt, v] (Project& p)
    {
        auto* t = p.track (lt.track);
        if (! t) return;
        AutoTarget target;
        target.kind = AutoTarget::Kind::DeviceParam;
        target.device = lt.device;
        target.param = lt.param;
        target.paramName = lt.name.toStdString();
        auto& lane = edit::laneFor (*t, target, v);
        if (lane.id == 0) lane.id = p.newId();
        lane.shown = true;
    });
    say ("Automation lane for " + lt.name + " added under its track.");
}

void Controller::modulateLastTouched (ModKind kind)
{
    if (! lastTouched.valid() || ! lastTouched.isPlugin()) { say ("Move a control on a plug-in first, then choose what modulates it."); return; }
    auto lt = lastTouched;
    apply ("Modulate " + lt.name, [lt, kind] (Project& p)
    {
        auto* t = p.track (lt.track);
        if (! t) return;
        Modulator m;
        m.id = p.newId();
        m.kind = kind;
        static const char* names[] { "LFO", "ADSR", "ADR", "Follower", "Wavetable" };
        m.name = names[(int) kind];
        if (kind == ModKind::Wavetable)
            for (int i = 0; i < 64; ++i) m.table.push_back ((float) std::sin (i / 64.0 * kf::twoPi<double>));
        m.targets.push_back ({ lt.device, lt.param, 0.25, lt.name.toStdString() });
        t->modulators.push_back (m);
    });
    say ("Modulating " + lt.name + ". Its amount and shape are under Modulators in the device rack.");
}

//==============================================================================
// Modulators as devices (0148)

namespace
{
const char* shortModName (ModKind k)
{
    static const char* names[] { "LFO", "ADSR", "ADR", "Follower", "Wavetable" };
    return names[std::clamp ((int) k, 0, 4)];
}

Modulator* findModulator (Project& p, Id track, Id mod)
{
    if (auto* t = p.track (track))
        for (auto& m : t->modulators) if (m.id == mod) return &m;
    return nullptr;
}

void giveTable (Modulator& m)
{
    if (m.kind == ModKind::Wavetable && m.table.empty())
        for (int i = 0; i < 64; ++i) m.table.push_back ((float) std::sin (i / 64.0 * kf::twoPi<double>));
}
} // namespace

kf::String Controller::modulatorKindName (ModKind k)
{
    static const char* names[] { "LFO", "ADSR Envelope", "ADR Envelope", "Envelope Follower", "Drawn Wavetable" };
    return names[std::clamp ((int) k, 0, 4)];
}

Id Controller::addModulator (Id track, ModKind kind)
{
    if (! project.track (track)) return 0;
    Id made = 0;
    apply ("Add " + modulatorKindName (kind), [&] (Project& p)
    {
        auto* t = p.track (track);
        if (! t) return;
        Modulator m;
        m.id = made = p.newId();
        m.kind = kind;
        m.name = shortModName (kind);
        giveTable (m);
        t->modulators.push_back (m);
    });
    if (made != 0)
        say (modulatorKindName (kind) + " added, on the left of the device rack. Click Choose What It Moves to give it a control.");
    return made;
}

namespace
{
std::uint32_t newRoll() { return (std::uint32_t) kf::Random::system().nextInt (0x7fffffff) + 1u; }
} // namespace

Id Controller::addRandomModulator (Id track)
{
    if (! project.track (track)) return 0;
    Id made = 0;
    const auto shape = modulation::randomShape (newRoll());
    apply ("Add a Random Shape", [&] (Project& p)
    {
        auto* t = p.track (track);
        if (! t) return;
        Modulator m;
        m.id = made = p.newId();
        m.kind = ModKind::Wavetable;
        m.name = "Random";
        m.table = shape;
        t->modulators.push_back (m);
    });
    if (made != 0)
        say ("A random shape added, on the left of the device rack: draw on it, or choose Random Shape in its menu for another. "
             "Click Choose What It Moves to give it a control.");
    return made;
}

void Controller::randomShape (Id track, Id mod)
{
    const auto shape = modulation::randomShape (newRoll());
    apply ("Random Shape", [=] (Project& p)
    {
        auto* m = findModulator (p, track, mod);
        if (! m) return;
        if (m->name == shortModName (m->kind)) m->name = "Random";
        m->kind = ModKind::Wavetable;
        m->table = shape;
        m->tableFile.clear();
    });
}

void Controller::setModulatorKind (Id track, Id mod, ModKind kind)
{
    apply ("Modulator Kind", [=] (Project& p)
    {
        auto* m = findModulator (p, track, mod);
        if (! m || m->kind == kind) return;
        if (m->name == shortModName (m->kind)) m->name = shortModName (kind);
        m->kind = kind;
        giveTable (*m);
    });
}

void Controller::setModulatorOn (Id track, Id mod, bool on)
{
    apply (on ? "Modulator On" : "Modulator Off", [=] (Project& p)
    {
        if (auto* m = findModulator (p, track, mod)) m->on = on;
    });
}

void Controller::addModulatorTarget (Id track, Id mod, Id device, int param, const kf::String& name)
{
    apply ("Modulate " + name, [=] (Project& p)
    {
        auto* m = findModulator (p, track, mod);
        if (! m) return;
        for (auto& t : m->targets) if (t.device == device && t.param == param) return;
        // A new target moves as far as the others (one Amount knob moves them all).
        const double amount = m->targets.empty() ? 0.25 : m->targets.front().amount;
        m->targets.push_back ({ device, param, amount, name.toStdString() });
    });
}

void Controller::removeModulatorTarget (Id track, Id mod, size_t index)
{
    apply ("Stop Modulating", [=] (Project& p)
    {
        if (auto* m = findModulator (p, track, mod); m && index < m->targets.size())
            m->targets.erase (m->targets.begin() + (std::ptrdiff_t) index);
    });
}

void Controller::printModulator (Id track, Id mod)
{
    const auto* m = findModulator (project, track, mod);
    if (! m) return;
    const kf::String name (m->name);
    if (! modulation::printable (m->kind))
    {
        say ("An Envelope Follower moves with the sound as it plays, so it can't be printed. An LFO, envelope or wavetable can.", true);
        return;
    }
    if (m->targets.empty())
    {
        say ("Give " + name + " something to move first: click Choose What It Moves.", true);
        return;
    }
    // Over the chosen clips: this track's, else any track's.
    Tick from = 0, to = 0;
    for (bool anyTrack : { false, true })
    {
        bool found = false;
        for (const auto& t : project.tracks)
        {
            if (! anyTrack && t.id != track) continue;
            for (const auto& c : t.clips())
                if (selectedClips.count (c.id))
                {
                    from = found ? std::min (from, c.start) : c.start;
                    to = found ? std::max (to, c.end()) : c.end();
                    found = true;
                }
        }
        if (found) break;
    }
    if (to <= from)
    {
        say ("Choose a clip in the arrangement first: " + name + " is printed over its length.", true);
        return;
    }
    std::vector<double> bases;
    for (const auto& t : m->targets) bases.push_back (engine.modulationBase (track, t.device, t.param));
    int lanes = 0;
    apply ("Print " + name + " to Automation", [&] (Project& p) { lanes = modulation::print (p, track, mod, from, to, bases); });
    if (lanes > 0)
        say ("Printed " + name + " into " + kf::String (lanes) + (lanes == 1 ? " automation lane" : " automation lanes")
             + " over the chosen clip, and switched it off so it isn't heard twice. Its power button turns it on again.",
             false, true);
}

} // namespace kal
