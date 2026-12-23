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

Controller::Controller (Engine& e) : engine (e)
{
    engine.onTouched = [this] (const Engine::Touch& t) { touched (t); };
    engine.onMessage = [this] (const kf::String& m) { say (m, true); };
    PluginApart::onGone = [this] (PluginApart& p) { pluginStopped (engine.deviceOf (&p), p.getName(), p.whyGone()); };
    insertToolBlock = [this] (DeviceInstance& from, const ToolBlock& b) { return placeToolBlock (from, b); };
    setJsfxExportHandler ([this] (DeviceInstance& from, const kf::audio::Buffer<float>& audio, double rate) { printFromDevice (from, audio, rate); });
    setJsfxHandHandler ([this] (DeviceInstance& d, bool down) { jsfxHeld (d, down); });
    engine.cache.onReady = [this] { syncEngine(); sendChangeMessage(); };
    // Kalibre Drums (0105): each edit in its window one undo step; its Random Samples from the Sounds tab.
    DrumMachine::edit = [this] (DrumMachine& dm, const kf::String& label, std::function<void()> change)
    {
        const Id id = deviceOf (&dm);
        if (id == 0) { change(); return; }
        storeChangedStates();
        const Project before = project;
        change();
        changedDevice = id;
        pluginChanged (before, label);
    };
    DrumMachine::sounds = [this] { return soundsIndex ? soundsIndex() : nullptr; };
    // Drum Pads (0128): the same.
    DrumPadsProcessor::edit = [this] (DrumPadsProcessor& dp, const kf::String& label, std::function<void()> change)
    {
        const Id id = deviceOf (&dp);
        if (id == 0) { change(); return; }
        storeChangedStates();
        const Project before = project;
        change();
        changedDevice = id;
        pluginChanged (before, label);
    };
    DrumPadsProcessor::sounds = DrumMachine::sounds;
    // Kalibre Sampler (0108): a sample loaded, by hand or by chance, one undo step.
    KalibreSampler::edit = [this] (KalibreSampler& s, const kf::String& label, std::function<void()> change)
    {
        const Id id = deviceOf (&s);
        if (id == 0) { change(); return; }
        storeChangedStates();
        const Project before = project;
        change();
        changedDevice = id;
        pluginChanged (before, label);
    };
    KalibreSampler::sounds = DrumMachine::sounds;
    KalibreSampler::say = [this] (const kf::String& m, bool warning) { say (m, warning, ! warning); };
    DrumMachine::say = [this] (const kf::String& m, bool warning) { say (m, warning, ! warning); };
    DrumPadsProcessor::say = DrumMachine::say;
    // The Clip Launcher (0152): the same, and a clip from the arrangement rendered into a slot.
    ClipLauncherProcessor::edit = [this] (ClipLauncherProcessor& cl, const kf::String& label, std::function<void()> change)
    {
        const Id id = deviceOf (&cl);
        if (id == 0) { change(); return; }
        storeChangedStates();
        const Project before = project;
        change();
        changedDevice = id;
        pluginChanged (before, label);
    };
    ClipLauncherProcessor::say = DrumMachine::say;
    ClipLauncherProcessor::songBpm = [this] { return project.tempo.bpmAt (cursor); };
    ClipLauncherProcessor::dropClip = [this] (ClipLauncherProcessor& cl, Id clip, int column, int row) { clipIntoLauncher (cl, clip, column, row); };
    engine.onAudioReady = [this] { syncEngine(); sendChangeMessage(); };
    engine.onLearned = [this] (int channel, int controller)
    {
        if (! lastTouched.valid()) return;
        auto lt = lastTouched;
        AutoTarget target;
        target.kind = lt.kind;
        target.device = lt.device;
        target.param = lt.param;
        target.paramName = lt.name.toStdString();
        apply ("MIDI Learn", [=] (Project& p) { midimap::learn (p, channel, controller, lt.track, target, lt.name.toStdString()); });
        say ((controller == midimap::pitchBend ? kf::String ("Pitch bend") : "Controller " + kf::String (controller)) + " on channel "
             + kf::String (channel) + " now moves " + lt.name + ".", false, true);
    };
    engine.onMapped = [this] (const MidiMapping& m, double v) { mapped (m, v); };
    // Another machine, or Link, moving the transport and the tempo (decision 0034).
    engine.syncDevices.onCommand = [this] (const SyncDevices::Command& cmd)
    {
        using K = SyncDevices::Command::Kind;
        switch (cmd.kind)
        {
            case K::Tempo:
                // Followed only while the song has one tempo; a tempo map is the song's own.
                if (project.tempo.tempos().size() == 1 && std::abs (project.tempo.bpmAt (0) - cmd.value) > 0.005)
                {
                    project.tempo.setTempoAt (0, cmd.value);
                    refresh();
                }
                break;
            case K::Play:
                if (cmd.value >= 0) locate (project.tempo.tickAt (project.tempo.secondsAt ((Tick) std::llround (cmd.value * PPQ))));
                play();
                break;
            case K::Stop: if (engine.isPlaying()) stop(); break;
            case K::Locate: if (! engine.isPlaying()) locate ((Tick) std::llround (cmd.value * PPQ)); break;
            case K::LocateSeconds: locate (project.tempo.tickAt (std::max (0.0, cmd.value))); break;
            case K::Record: if (! engine.isRecording()) record(); break;
            case K::Chase:
                // Timecode coming in (decision 0043): start there, and keep within a tenth of a second.
                if (! engine.isPlaying()) { locate (project.tempo.tickAt (std::max (0.0, cmd.value))); play(); }
                else if (std::abs (engine.position() - cmd.value) > 0.1) engine.locate (std::max (0.0, cmd.value));
                break;
        }
    };
    if (auto loaded = loadSettings (studioFile().loadFileAsString().toStdString())) studio = *loaded;
    // The parsed file is kept while it's read: a pointer into a temporary had gone by the time
    // it was used, and nothing was read back (the UAT, 9 December).
    const auto editing = kf::json::parse (own (editingFile().loadFileAsString()));
    if (editing.is_object())
    {
        // Each read as JUCE's var read it (kf::json).
        auto has = [&editing] (const char* name) { return kf::json::has (editing, name); };
        auto get = [&editing] (const char* name) -> const kf::json::Value& { return kf::json::property (editing, name); };
        if (has ("transientSensitivity")) transientSensitivity = kf::limit (0.0, 1.0, kf::json::toDouble (get ("transientSensitivity")));
        if (has ("activityLog")) keepActivityLog = kf::json::toBool (get ("activityLog"));
        if (has ("noteColours")) noteColours = (NoteColours) kf::limit (0, 2, kf::json::toInt (get ("noteColours")));
        if (has ("chordTones")) showChordTones = kf::json::toBool (get ("chordTones"));
        if (has ("cc1AsDynamics")) cc1AsDynamics = kf::json::toBool (get ("cc1AsDynamics"));
        if (has ("cleanMusicXml")) cleanMusicXml = kf::json::toBool (get ("cleanMusicXml"));
        if (has ("importTurnedOff")) importTurnedOff = kf::json::toBool (get ("importTurnedOff"));
        if (has ("adaptiveLoading")) adaptiveLoading = kf::json::toBool (get ("adaptiveLoading"));
        if (has ("adaptiveFreezing")) adaptiveFreezing = kf::json::toBool (get ("adaptiveFreezing"));
    }
    // Every undo step goes in the activity log, by its name (0135).
    history.onStep = [this] (edit::History::Step step, const std::string& label)
    {
        using S = edit::History::Step;
        logActivity (step == S::Undone ? activity::Kind::Undo : step == S::Redone ? activity::Kind::Redo
                     : agentActing ? activity::Kind::Agent : activity::Kind::Edit,
                     kf::String (label));
    };
   #if ! KF_MAC
    // Kalibre's own network MIDI session (0129) back on, as the Mac keeps its own on.
    if (studio.networkMidi) networkmidi::setEnabled (true);
   #endif
    engine.syncDevices.configure (studio);
    engine.onDevicePluginChanged = [this] { dirty = true; lastSineCheck = 0; };   // and SINE's map looked at soon (0182)
    MorphProcessor::choosePlugin = nullptr;
    DeviceInstance::setPanel<NoteSplitterProcessor> (nullptr);
    newProject();
    beginWorkClock();
    reaperScripts = std::make_unique<ReaperScripts> (*this);
    startTimerHz (30);
}

bool Controller::loadChosenClipsInto (Id device)
{
    std::vector<Id> clips;
    for (auto id : selectedClips) if (auto* cl = project.clip (id); cl && cl->isMidi()) clips.push_back (id);
    if (clips.empty() && ! (clip() && clip()->isMidi()))
    {
        say ("Choose a MIDI clip first (click it in the arrangement), then load it.", true);
        return false;
    }
    return reaperScripts->loadChosenClips (device);
}

Controller::~Controller()
{
    stopTimer();
    PluginApart::onGone = nullptr;
    setJsfxExportHandler ({});
    setJsfxHandHandler ({});
    reaperScripts.reset();
    engine.cache.onReady = nullptr;
    DrumMachine::edit = nullptr;
    DrumMachine::sounds = nullptr;
    DrumMachine::say = nullptr;
    DrumPadsProcessor::edit = nullptr;
    DrumPadsProcessor::sounds = nullptr;
    DrumPadsProcessor::say = nullptr;
    ClipLauncherProcessor::edit = nullptr;
    ClipLauncherProcessor::say = nullptr;
    ClipLauncherProcessor::songBpm = nullptr;
    ClipLauncherProcessor::dropClip = nullptr;
    KalibreSampler::edit = nullptr;
    KalibreSampler::sounds = nullptr;
    KalibreSampler::say = nullptr;
    // Every engine callback that comes back here: a message sent before this went can arrive after.
    engine.onTouched = nullptr;
    engine.onMessage = nullptr;
    engine.onDevicePluginChanged = nullptr;
    engine.onAudioReady = nullptr;
    engine.onLearned = nullptr;
    engine.onMapped = nullptr;
    engine.onStepKey = nullptr;
    insertToolBlock = nullptr;
}

//==============================================================================
void Controller::syncEngine()
{
    // The other song version chosen (0103): every plug-in let go of, and the new
    // version's made from their settings. Its devices have the same numbers.
    if (project.songId != syncedSongId)
    {
        engine.newSong();
        syncedSongId = project.songId;
    }
    lastMix = song::mixOf (project);
    engine.setMappings (project.midiMappings);
    // Loading as needed (0167): instruments on tracks with nothing to play wait unloaded,
    // their settings kept in the song first.
    const auto park = tracksToPark();
    if (park != parked)
    {
        bool newlyParked = false;
        for (auto id : park) newlyParked = newlyParked || ! parked.count (id);
        if (newlyParked) storeDeviceStates();
        parked = park;
    }
    if (parked.empty()) engine.sync (project, focusTrack, projectFolder());
    else engine.sync (syncCopy(), focusTrack, projectFolder());
    const double ls = project.tempo.secondsAt (project.loop.start), le = project.tempo.secondsAt (project.loop.end);
    engine.setLoop (project.loop.on, ls, le);
    engine.setCountIn (project.metronome.countIn ? project.tempo.secondsAt (project.tempo.barStart (project.metronome.countInBars)) : 0.0);
}

bool Controller::applyLive (const Project& before, const kf::String& label)
{
    auto after = std::make_shared<Project> (std::move (project));
    project = before;
    return apply (label, [after] (Project& p) { p = *after; });
}

void Controller::chooseTool (tools::Area area, tools::Tool tool, std::optional<int> mode)
{
    auto& state = toolsFor (area);
    if (! state.choose (tool, area, mode)) return;
    if (tool != tools::Tool::Range && area == tools::Area::Arrange) range = {};
    say (kf::String (area == tools::Area::Arrange ? "Arrangement" : "Piano roll") + " tool: " + kf::String (state.describe()) + ". "
         + kf::String (tools::info (tool).help));
    viewChanged();
}

void Controller::chooseToolEverywhere (tools::Tool tool)
{
    const bool inArrange = arrangeTool.choose (tool, tools::Area::Arrange);
    const bool inRoll = rollTool.choose (tool, tools::Area::Roll);
    if (! inArrange && ! inRoll) return;
    if (tool != tools::Tool::Range) range = {};
    const auto& state = inArrange ? arrangeTool : rollTool;
    say ("Tool: " + kf::String (state.describe()) + (inArrange && inRoll ? "" : inArrange ? " (in the arrangement)" : " (in the piano roll)")
         + ". " + kf::String (tools::info (tool).help));
    viewChanged();
}

bool Controller::apply (const kf::String& label, std::function<void (Project&)> change)
{
    storeChangedStates();
    Project before = project;
    change (project);
    activity = true;   // an edit is music-making (0091)
    // Never more than edit::maxTracks (5000, 0088, 0175): the whole change is refused.
    if (edit::overTrackLimit (project) && project.tracks.size() > before.tracks.size())
    {
        project = std::move (before);
        refuseTooManyTracks();
        return false;
    }
    // Linked clips and grouped tracks follow (decision 0037).
    song::propagateLinks (before, project);
    song::propagateGroups (song::mixOf (before), project);
    fxtracks::carryAutomation (before, project);   // each FX clip's automation goes with it (0173)
    if (project == before) return true;
    keepWhatGoes (before);
    history.push (before, label.toStdString());
    ++changeCount;
    ++activityCount;
    dirty = true;
    // Choices that point at things no longer there are let go.
    if (! project.clip (selectedClip)) selectedClip = 0;
    for (auto it = selectedClips.begin(); it != selectedClips.end();)
        it = project.clip (*it) ? std::next (it) : selectedClips.erase (it);
    selectedTracks.erase (std::remove_if (selectedTracks.begin(), selectedTracks.end(),
                                          [this] (Id id) { return ! project.track (id); }),
                          selectedTracks.end());
    if (! project.track (focusTrack)) focusTrack = project.tracks.empty() ? 0 : project.tracks.front().id;
    syncEngine();
    sendChangeMessage();
    return true;
}

void Controller::refuseTooManyTracks()
{
    say (edit::tooManyTracks, true);
    refusedAt = kf::time::msCounter();
}

std::map<Id, int> Controller::deviceStates() const
{
    std::map<Id, int> out;
    for (auto& t : project.tracks) for (auto& d : t.devices) out[d.id] = d.stateVersion;
    for (auto& d : project.master.devices) out[d.id] = d.stateVersion;
    for (auto& t : project.cue) for (auto& d : t.devices) out[d.id] = d.stateVersion;
    return out;
}

// Undo and redo put a plug-in's settings back when they were what changed
// (a preset, A/B); a plug-in whose settings didn't change is left alone.
void Controller::reloadChangedStates (const std::map<Id, int>& was)
{
    auto reload = [this, &was] (const Track& t)
    {
        for (auto& d : t.devices)
        {
            auto it = was.find (d.id);
            if (it == was.end() || it->second == d.stateVersion || d.state.empty()) continue;
            if (auto* inst = engine.deviceInstance (d.id))
            {
                std::string bytes;
                const Engine::QuietTouches quiet (engine);   // not a hand (0133)
                if (kf::base64::blockFromText (kf::String (d.state.str()), bytes)) inst->setStateInformation (bytes.data(), (int) bytes.size());
            }
        }
    };
    for (auto& t : project.tracks) reload (t);
    reload (project.master);
    for (auto& t : project.cue) reload (t);
}

void Controller::carryPlayingStates (const Project& was)
{
    auto carry = [] (const Track& before, Track& now)
    {
        if (before.version().id == now.version().id) return;
        for (auto& v : now.versions)
            if (v.id == before.version().id)
                for (auto& d : v.devices)
                    for (auto& playing : before.devices)
                        if (playing.id == d.id && playing.plugin.identifier == d.plugin.identifier && ! playing.state.empty())
                        {
                            d.state = playing.state;
                            if (! playing.araState.empty()) d.araState = playing.araState;
                        }
    };
    if (was.songId != project.songId)
    {
        // The other song version (0103): the one left goes into store as it is now.
        if (was.songVersions() == 2 && project.songVersions() == 2 && was.songVersion != project.songVersion)
            project.otherVersion = edit::storeSong (was);
        return;
    }
    for (auto& t : project.tracks)
        if (auto* before = was.track (t.id)) carry (*before, t);
}

void Controller::refresh()
{
    song::propagateGroups (lastMix, project);
    dirty = true;
    syncEngine();
    sendChangeMessage();
}

bool Controller::undo()
{
    storeChangedStates();
    const auto label = history.undoLabel();
    const auto states = deviceStates();
    const Project was = project;
    if (! history.undo (project)) return false;
    ++changeCount;
    carryPlayingStates (was);
    dirty = true;
    syncEngine();
    reloadChangedStates (states);
    refreezeMissing();
    say ("Undid " + kf::String (label) + ".");
    return true;
}

bool Controller::redo()
{
    storeChangedStates();
    const auto label = history.redoLabel();
    const auto states = deviceStates();
    const Project was = project;
    if (! history.redo (project)) return false;
    ++changeCount;
    carryPlayingStates (was);
    dirty = true;
    syncEngine();
    reloadChangedStates (states);
    refreezeMissing();
    say ("Redid " + kf::String (label) + ".");
    return true;
}

void Controller::say (const kf::String& said, bool warning, bool canUndo, bool logged)
{
    // What a refused command would have said next doesn't cover the refusal (0088).
    if (refusedAt != 0 && kf::time::msCounter() - refusedAt < 250) return;
    const auto m = said;   // the message line is JUCE's, for now
    if (logged) logActivity (activity::Kind::Message, m);
    message = m;
    messageIsWarning = warning;
    messageCanUndo = canUndo;
    messageAction.clear();
    onMessageAction = nullptr;
    messageChoice = choiceKey();
    messagePointer = pointerKey();
    sendChangeMessage();
}

void Controller::sayWithAction (const kf::String& m, const kf::String& action, std::function<void()> act, bool warning)
{
    say (m, warning);
    if (message != m) return;   // not said (a refusal's moment, 0088)
    messageAction = action;
    onMessageAction = std::move (act);
    sendChangeMessage();
}

void Controller::pluginStopped (Id device, const kf::String& pluginName, const kf::String& why)
{
    Track* track = nullptr;
    const auto* d = device != 0 ? project.device (device, &track) : nullptr;
    if (d == nullptr) return;   // not one of the song's (a browser's preview, a scan)
    if (std::find (stoppedPlugins.begin(), stoppedPlugins.end(), device) == stoppedPlugins.end()) stoppedPlugins.push_back (device);
    const kf::String name = pluginName.isNotEmpty() ? pluginName : d->plugin.name.empty() ? kf::String ("A plug-in") : kf::String (d->plugin.name);
    kf::String m = name + (track != nullptr ? " on " + kf::String (track->name) : kf::String()) + " stopped: " + why
             + ". Kalibre went on; it's silent until it's loaded again, with its settings as last kept.";
    if (stoppedPlugins.size() > 1) m << " (" << (int) stoppedPlugins.size() << " plug-ins have stopped.)";
    sayWithAction (m, stoppedPlugins.size() > 1 ? "Load Them Again" : "Load Again", [this] { loadPluginsAgain(); });
}

void Controller::loadPluginsAgain()
{
    struct Again { Id device; std::vector<std::pair<int, float>> turned; };
    std::vector<Again> again;
    for (auto id : stoppedPlugins)
    {
        auto* stand = kfOf<PluginApart> (engine.deviceInstance (id));
        if (stand == nullptr || ! stand->hasGone()) continue;   // gone from the song, or loaded again since
        if (auto* d = project.device (id))
        {
            if (auto s = engine.stateOf (id); ! s.empty()) d->state = s;   // the settings last kept
            if (auto a = engine.araStateOf (id); ! a.empty()) d->araState = a;   // and its ARA edits (Melodyne's)
        }
        again.push_back ({ id, stand->changedSinceKept() });
        engine.remake (id);
    }
    stoppedPlugins.clear();
    if (again.empty()) { dismiss(); return; }
    refresh();
    int loaded = 0;
    kf::String failed;
    for (auto& a : again)
    {
        auto* inst = engine.deviceInstance (a.device);
        auto* stand = kfOf<PluginApart> (inst);
        if (inst == nullptr || (stand != nullptr && stand->hasGone()))
        {
            if (const auto* d = project.device (a.device)) failed << (failed.isEmpty() ? "" : ", ") << kf::String (d->plugin.name);
            continue;
        }
        const auto& params = engine.deviceInstance (a.device)->getParameters();
        for (auto& [index, value] : a.turned)
            if (index >= 0 && index < (int) params.size()) params[(size_t) index]->setValue (value);
        ++loaded;
    }
    if (failed.isNotEmpty()) say (failed + " couldn't be loaded again: the plug-in itself may need looking at (Help > Show Crash Reports).", true);
    else say (loaded == 1 ? "Loaded again, with its settings as last kept." : "Loaded " + kf::String (loaded) + " plug-ins again, with their settings as last kept.");
}

void Controller::setStepInput (bool on)
{
    stepInput = on;
    stepper.reset();
    engine.stepInputOn = on;
    engine.onStepKey = [this] (int pitch, int velocity, bool down) { stepKey (pitch, velocity, down); };
    if (on) sayStepInput();
    else say ("Step input is off.");
    sendChangeMessage();
}

void Controller::sayStepInput()
{
    say ("Step input: hold keys on a MIDI keyboard, press 1 to 8 for the length (1 = 1/128, 4 = 1/16, 6 = 1/4, 8 = 1/1; 9 then a number: dotted; "
         "0 then a number: triplet), let go to write them; - for a rest that long. Now " + kf::String (stepper.lengthName()) + ".");
}

bool Controller::stepDigit (int d)
{
    if (! stepInput) return false;
    stepper.digit (d);
    sayStepInput();
    return true;
}

bool Controller::stepRest()
{
    if (! stepInput) return false;
    const Tick len = stepper.rest();
    const Tick to = cursor + len;
    // The chosen clip grows to hold the rest, so what's written next lands in it.
    const auto* cl = clip();
    if (cl && cl->isMidi() && cl->loopLength == 0 && to > cl->end())
    {
        const Id cid = selectedClip;
        apply ("Step Input Rest", [&] (Project& p)
        {
            if (auto* c = p.clip (cid))
                c->length = std::max (c->length, p.tempo.barStart (p.tempo.barAt (to - 1) + 1) - c->start);
        });
    }
    locate (to);
    say ("Rest. Step input: now " + kf::String (stepper.lengthName()) + "; - for another rest.");
    return true;
}

void Controller::stepKey (int pitch, int velocity, bool on)
{
    if (! stepInput) return;
    if (on) { stepper.keyDown (pitch, velocity); return; }
    auto notes = stepper.keyUp (pitch);
    if (notes.empty()) return;
    const Tick len = stepper.length();
    const auto from = editor == EditorKind::Drums ? NoteFrom::Drums : NoteFrom::Roll;
    const Tick at = cursor;
    Id cid = clip() && clip()->isMidi() ? selectedClip : 0;
    const Id track = focusTrack;
    std::set<Id> made;
    apply ("Step Input", [&] (Project& p)
    {
        auto* cl = p.clip (cid);
        if (! cl)
        {
            // No clip chosen: a new one on the track, from the bar the cursor is in.
            const auto* t = p.track (track);
            if (! t || ! t->holdsClips()) return;
            const int bar = p.tempo.barAt (at);
            cid = edit::addMidiClip (p, track, p.tempo.barStart (bar), p.tempo.meterAtBar (bar).barTicks());
            cl = p.clip (cid);
            if (! cl) return;
        }
        Tick rel = at - (cl->start - cl->offset);
        if (cl->loopLength > 0) rel = ((rel % cl->loopLength) + cl->loopLength) % cl->loopLength;
        for (auto n : notes)
        {
            n.start = rel;
            n.from = from;
            made.insert (edit::addNote (p, cid, n));
        }
        // Past its end, the clip grows to the bar the notes end in.
        if (cl->loopLength == 0 && rel + len > cl->offset + cl->length)
        {
            const Tick songEnd = cl->start - cl->offset + rel + len;
            cl->length = std::max (cl->length, p.tempo.barStart (p.tempo.barAt (songEnd - 1) + 1) - cl->start);
        }
    });
    if (made.empty()) { say ("Choose a track for step input to write into.", true); return; }
    if (selectedClip != cid) { selectedClip = cid; selectedClips = { cid }; }
    selectedNotes = made;
    locate (at + len);
}

void Controller::selectNotes (noteselect::What what, std::optional<NoteFrom> only)
{
    const auto* cl = clip();
    if (! cl || ! cl->isMidi()) { say ("Choose a MIDI clip first."); return; }
    selectedNotes = noteselect::choose (*cl, project.tempo, what, only);
    static const char* names[] { "roots", "thirds", "fifths", "sevenths", "ninths", "elevenths", "thirteenths",
                                 "notes on the beat", "notes off the beat", "notes along the bottom", "notes along the top" };
    const int n = (int) selectedNotes.size();
    if (n == 0) say (kf::String ("There are no ") + names[(int) what] + " in this clip.");
    else say ("Chose the " + kf::String (names[(int) what]) + ": " + kf::String (n) + (n == 1 ? " note." : " notes."));
    sendChangeMessage();
}

void Controller::explodeChords (const std::set<Id>& clips)
{
    int tracks = 0;
    std::vector<Id> first;
    apply ("Explode Chords", [&] (Project& p)
    {
        for (auto id : clips)
        {
            const auto made = noteselect::explode (p, id);
            tracks += (int) made.size();
            if (first.empty()) first = made;
        }
    });
    if (tracks == 0) { say ("There are no chords to explode: a clip needs notes played together."); return; }
    selectedClip = 0;
    selectedClips.clear();
    selectedNotes.clear();
    if (! first.empty()) focusOn (first.front());
    say ("Exploded the chords into " + kf::String (tracks) + " tracks, a voice each, top to bottom, with the track's plug-ins.", false, true);
}

kf::String Controller::choiceKey() const
{
    kf::String k;
    for (auto id : selectedNotes) k << (std::int64_t) id << ",";
    k << "|";
    for (auto id : selectedClips) k << (std::int64_t) id << ",";
    return k;
}

void Controller::retireMessage()
{
    if (message.isEmpty()) return;
    const bool choiceMoved = choiceKey() != messageChoice;
    const bool pointerMoved = pointerKey() != messagePointer && hoveredClip != 0;
    if (choiceMoved || (! messageIsWarning && pointerMoved)) dismiss();
}

kf::String Controller::describeNotes (const Clip& clip, const std::set<Id>& ids) const
{
    std::vector<const Note*> ns;
    for (auto& n : clip.midi.notes) if (ids.count (n.id)) ns.push_back (&n);
    if (ns.empty()) return {};
    const auto& tempo = project.tempo;
    const Tick base = clip.start - clip.offset;
    const kf::String dot = ui::u8 (" \xc2\xb7 ");
    if (ns.size() == 1)
    {
        const auto& n = *ns.front();
        return kf::String (harmony::noteName (project.scale, n.pitch)) + dot + "Velocity " + kf::String (n.velocity)
             + dot + "Length " + kf::String (tempo.describeLength (base + n.start, n.length))
             + dot + "At " + kf::String (tempo.formatBarBeat (base + n.start));
    }
    int lo = 127, hi = 0, vlo = 127, vhi = 0;
    Tick llo = std::numeric_limits<Tick>::max(), lhi = 0;
    for (auto* n : ns)
    {
        lo = std::min (lo, n->pitch); hi = std::max (hi, n->pitch);
        vlo = std::min (vlo, n->velocity); vhi = std::max (vhi, n->velocity);
        llo = std::min (llo, n->length); lhi = std::max (lhi, n->length);
    }
    const kf::String dash = ui::u8 ("\xe2\x80\x93");
    kf::String s = kf::String ((int) ns.size()) + " notes" + dot;
    s << (lo == hi ? kf::String (harmony::noteName (project.scale, lo))
                   : kf::String (harmony::noteName (project.scale, lo)) + " to " + kf::String (harmony::noteName (project.scale, hi)));
    s << dot << "Velocity " << (vlo == vhi ? kf::String (vlo) : kf::String (vlo) + dash + kf::String (vhi));
    s << dot << (llo == lhi ? "Length " + kf::String (tempo.describeLength (base, llo))
                            : "Lengths " + kf::String (tempo.describeLength (base, llo)) + " to " + kf::String (tempo.describeLength (base, lhi)));
    return s;
}

kf::String Controller::describeClip (const Clip& c) const
{
    const auto& tempo = project.tempo;
    const kf::String dot = ui::u8 (" \xc2\xb7 ");
    kf::String s = kf::String (c.name).isNotEmpty() ? kf::String (c.name) : kf::String (c.isMidi() ? "MIDI clip" : "Audio clip");
    s << dot << kf::String (tempo.describeLength (c.start, c.length));
    if (c.isMidi())
    {
        const auto w = patterns::windowOf (c);
        int count = 0;
        for (auto& n : c.midi.notes) count += n.start >= w.from && n.start < w.from + w.length ? 1 : 0;
        s << dot << count << (count == 1 ? " note" : " notes");
        if (c.loopLength > 0) s << dot << "Looped every " << kf::String (tempo.describeLength (c.start, c.loopLength));
    }
    else
    {
        const double secs = tempo.secondsAt (c.end()) - tempo.secondsAt (c.start);
        s << " (" << kf::String (secs, 1) << " s)";
        if (! c.audio.file.empty()) s << dot << kf::File (kf::String (c.audio.file)).getFileName();
    }
    s << dot << "From " << kf::String (tempo.formatBarBeat (c.start));
    return s;
}

kf::String Controller::infoLine() const
{
    // A note pointed at that others double says who (0157), whatever's chosen.
    if (const auto* clip = project.clip (hoveredClip); clip && clip->isMidi() && hoveredNote != 0 && ! doubling.empty())
    {
        auto s = describeNotes (*clip, { hoveredNote });
        std::vector<kf::String> same, octaves;
        for (auto& d : doubling)
            if (const auto* t = project.track (d.track)) (d.exact ? same : octaves).push_back (kf::String (t->name));
        if (s.isNotEmpty())
            return s + ui::u8 (" \xc2\xb7 ") + "Doubled by " + kf::join (same, ", ")
                 + (same.empty() || octaves.empty() ? kf::String() : kf::String (", ")) + (octaves.empty() ? kf::String() : kf::join (octaves, ", ") + " in octaves");
    }
    if (const auto* clip = project.clip (selectedClip); clip && clip->isMidi() && ! selectedNotes.empty())
    {
        const auto s = describeNotes (*clip, selectedNotes);
        if (s.isNotEmpty()) return s;
    }
    if (selectedClips.size() == 1)
        if (const auto* clip = project.clip (*selectedClips.begin())) return describeClip (*clip);
    if (selectedClips.size() > 1)
    {
        Tick from = std::numeric_limits<Tick>::max(), to = 0;
        int notes = 0, n = 0;
        for (auto id : selectedClips)
            if (const auto* clip = project.clip (id))
            {
                ++n;
                from = std::min (from, clip->start);
                to = std::max (to, clip->end());
                if (clip->isMidi())
                {
                    const auto w = patterns::windowOf (*clip);
                    for (auto& x : clip->midi.notes) notes += x.start >= w.from && x.start < w.from + w.length ? 1 : 0;
                }
            }
        if (n > 0)
        {
            const kf::String dot = ui::u8 (" \xc2\xb7 ");
            kf::String s = kf::String (n) + " clips" + dot + kf::String (project.tempo.describeLength (from, to - from)) + " in all"
                     + dot + "From " + kf::String (project.tempo.formatBarBeat (from));
            if (notes > 0) s << dot << notes << " notes";
            return s;
        }
    }
    if (const auto* clip = project.clip (hoveredClip))
    {
        if (hoveredNote != 0 && clip->isMidi())
        {
            const auto s = describeNotes (*clip, { hoveredNote });
            if (s.isNotEmpty()) return s;
        }
        return describeClip (*clip);
    }
    return {};
}

void Controller::scanPlugins (std::vector<std::pair<kf::String, kf::String>> files)
{
    auto& pm = engine.plugins();
    if (pm.scanning()) { say ("Plug-ins are being scanned already."); return; }
    say ("Scanning plug-ins" + ui::u8 ("\xe2\x80\xa6"));
    auto progress = [this] (float p, const kf::String& what)
    {
        if (p >= 1.0f) say ("Scan finished: " + what + ".", what.contains ("Turned off") || what.contains ("couldn't"));
        else say ("Scanning plug-ins, " + kf::String (kf::roundToInt (p * 100)) + "%: " + what);
    };
    if (files.empty()) { pm.scan (progress); return; }
    pm.rescan (files, progress);
}

void Controller::dismiss()
{
    message.clear();
    messageCanUndo = false;
    messageAction.clear();
    onMessageAction = nullptr;
    sendChangeMessage();
}

//==============================================================================
void Controller::focusOn (Id track)
{
    if (focusTrack == track) return;
    focusTrack = track;
    // A track frozen because the computer was busy is unfrozen when it's chosen (0167).
    if (autoFrozen.count (track))
    {
        autoFrozen.erase (track);
        if (const auto* t = project.track (track); t && t->frozen) unfreezeItself (track);
    }
    if (std::find (selectedTracks.begin(), selectedTracks.end(), track) == selectedTracks.end())
        selectedTracks = { track };
    syncEngine();   // the live MIDI follows the focus
    sendChangeMessage();
}

void Controller::selectClip (Id id, bool openEditor)
{
    selectedClip = id;
    selectedClips = { id };
    selectedNotes.clear();
    const Track* owner = nullptr;
    const auto* clip = project.clip (id, &owner);
    if (clip && owner) focusOn (owner->id);
    if (openEditor && id != 0) zoneTab = owner && owner->isFx() ? ZoneTab::Devices : ZoneTab::Editor;   // an FX clip: its track's effects (0172)
    // A drum track's clip opens in the drum grid, any other in the piano roll, when the
    // editor left open was the other of the two (the UAT's bass opened in the drum grid).
    if (openEditor && clip && owner && clip->isMidi() && (editor == EditorKind::Drums || editor == EditorKind::PianoRoll))
    {
        bool drums = false;
        for (auto& d : owner->devices) drums |= d.plugin.format == "Kalibre" && (d.plugin.identifier == "drums" || d.plugin.identifier == "drum-pads");
        for (auto& n : clip->midi.notes) drums |= n.from == NoteFrom::Drums;
        editor = drums ? EditorKind::Drums : EditorKind::PianoRoll;
    }
    sendChangeMessage();
}

void Controller::selectTracks (std::vector<Id> ids)
{
    selectedTracks = std::move (ids);
    if (! selectedTracks.empty()) focusOn (selectedTracks.back());
    sendChangeMessage();
}

//==============================================================================
void Controller::togglePlay() { if (engine.isPlaying()) stop(); else play(); }

void Controller::play()
{
    if (engine.isPlaying()) return;
    logActivity (activity::Kind::Play, "Played from bar " + kf::String (project.tempo.barAt (cursor) + 1));
    engine.locate (project.tempo.secondsAt (cursor));
    engine.play();
    if (onTransportChanged) onTransportChanged();
    sendChangeMessage();
}

void Controller::stop()
{
    finishWriting();   // Latch and Write hold until playing stops
    const bool wasPlaying = engine.isPlaying();
    if (wasPlaying) logActivity (activity::Kind::Stop, "Stopped at bar " + kf::String (project.tempo.barAt (playhead()) + 1));
    engine.stop();
    if (wasRecording) finishRecording();
    // Stopping twice goes back to the start.
    if (! wasPlaying) cursor = 0;
    engine.locate (project.tempo.secondsAt (cursor));
    if (onTransportChanged) onTransportChanged();
    sendChangeMessage();
}

void Controller::arm (Id id, ArmFor how)
{
    const auto* t = project.track (id);
    if (! t || ! t->holdsClips()) return;
    if (t->isLauncher()) { say ("A Clip Launcher track plays the clips in its launcher: there's nothing to record into it."); return; }
    if (t->isFx()) { say ("An FX track's clips switch its effects on over the master: there's nothing to record into it."); return; }
    if (how != ArmFor::Audio && t->kind == TrackKind::Summing)
    {
        say ("A Summing track records the master's sound, so it's armed for audio.");
        how = ArmFor::Audio;
    }
    const bool same = t->armed && t->armFor == how;
    const char* names[] { "Arm for Audio", "Arm for MIDI", "Arm for Audio and MIDI", "Arm for MIDI Input" };
    apply (names[(int) how], [=] (Project& p)
    {
        if (auto* x = p.track (id)) { x->armed = ! same; x->armFor = how; }
    });
}

namespace
{
// The notes a track's own clips play, taken out of what its instrument was
// played while recording: a note-on of the same pitch within 15 ms of when
// one of theirs was sent (its track's and its own delay, its random timing
// allowed for), and its note-off (decision 0133).
std::vector<capture::Event> withoutClipNotes (const Track& t, const TempoMap& tempo, const std::vector<capture::Event>& caught)
{
    struct Theirs { int pitch; double seconds, slack; };
    std::vector<Theirs> theirs;
    for (const auto& c : t.clips())
    {
        if (! c.isMidi() || c.muted) continue;
        const Tick content = c.loopLength > 0 ? c.loopLength : std::numeric_limits<Tick>::max() / 4;
        for (Tick base = c.start - c.offset; base < c.end(); base += content)
        {
            for (const auto& n : c.midi.notes)
            {
                if (c.loopLength > 0 && n.start >= c.loopLength) continue;
                const Tick at = base + n.start;
                if (at >= c.start && at < c.end())
                    theirs.push_back ({ n.pitch, tempo.secondsAt (at) + (t.delayMs + n.delayMs) / 1000.0,
                                        0.015 + std::abs (n.timingMs) / 1000.0 });
            }
            if (c.loopLength <= 0) break;
        }
    }
    std::vector<capture::Event> out;
    std::array<int, 128> dropping {};
    for (const auto& e : caught)
    {
        const int kind = e.bytes[0] & 0xF0, pitch = e.bytes[1] & 0x7F;
        const bool on = kind == 0x90 && e.bytes[2] > 0, off = kind == 0x80 || (kind == 0x90 && e.bytes[2] == 0);
        if (on && std::any_of (theirs.begin(), theirs.end(), [&] (const Theirs& x)
                               { return x.pitch == pitch && std::abs (x.seconds - e.wallSeconds) <= x.slack; }))
        {
            ++dropping[(size_t) pitch];
            continue;
        }
        if (off && dropping[(size_t) pitch] > 0)
        {
            --dropping[(size_t) pitch];
            continue;
        }
        out.push_back (e);
    }
    return out;
}
} // namespace

void Controller::record()
{
    if (wasRecording) { stop(); return; }
    std::vector<Id> armed;
    for (auto& t : project.tracks) if (t.armed) armed.push_back (t.id);
    if (armed.empty() && focus() && focus()->holdsClips())
    {
        // Recording with nothing armed records onto the track being played: for
        // MIDI if it has an instrument or MIDI effect or no sound coming in.
        const auto* f = focus();
        const bool plays = std::any_of (f->devices.begin(), f->devices.end(), [] (const Device& d) { return d.role != DeviceRole::AudioFx; });
        const bool midi = f->kind != TrackKind::Summing && (plays || f->input.audioChannel < 0);
        apply ("Arm Track", [id = focusTrack, midi] (Project& p) { if (auto* t = p.track (id)) { t->armed = true; t->armFor = midi ? ArmFor::Midi : ArmFor::Audio; } });
        armed.push_back (focusTrack);
    }
    if (armed.empty()) { say ("Choose a track to record onto first.", true); return; }

    Tick from = cursor;
    if (project.punch.on) from = project.punch.start;
    recordFromSeconds = project.tempo.secondsAt (from);
    {
        std::vector<kf::String> names;
        for (auto id : armed) if (const auto* t = project.track (id)) names.push_back (t->name);
        logActivity (activity::Kind::Record, "Recording on " + kf::join (names, ", ") + " from bar " + kf::String (project.tempo.barAt (from) + 1));
    }
    const auto folder = recordingsFolder();
    toldDisk = toldLost = false;
    std::vector<TrackSource*> begun;
    for (auto id : armed)
    {
        // Nothing left over from before.
        if (auto* s = engine.source (id))
        {
            s->tappedFifo.reset();
            s->playedFifo.reset();
        }
        if (auto* s = engine.recordSource (id))
        {
            const auto* t = project.track (id);
            // A Summing track records the master (decision 0052); others armed for audio their input.
            if (t && (t->kind == TrackKind::Summing || (t->input.audioChannel >= 0 && t->armedAudio())))
            {
                if (! s->startRecording (folder.getNonexistentChildFile (kf::String (t->name).replaceCharacters ("/\\:", "---") + " "
                                                                         + kf::Time::now().formatted ("%Y-%m-%d %H%M%S"), ".wav"),
                                         engine.sampleRate()))
                {
                    // Better not to start than to play into nothing (0220).
                    for (auto* other : begun) other->stopRecording().deleteFile();
                    say (kf::String (t->name) + "'s recording couldn't be made in " + folder.getFullPathName()
                         + ", so nothing is recording. Check the disk has room and that folder can be written to.", true);
                    return;
                }
                begun.push_back (s);
            }
        }
    }
    wasRecording = true;
    engine.setRecording (true);
    if (project.punch.on)
        cursor = std::max<Tick> (0, project.punch.start - project.tempo.barStart (project.metronome.preRollBars) );
    play();
}

namespace
{
// Said when a take isn't whole: while it's recorded, and once it's finished (0220).
kf::String aboutTake (const kf::String& track, const TrackSource::RecordingTrouble& t)
{
    if (t.disk) return "The disk stopped taking " + track + "'s recording: it may be full. What was recorded before that is kept.";
    if (t.lostSeconds > 0) return "The disk couldn't keep up with " + track + "'s recording: "
                                + (t.lostSeconds < 0.1 ? kf::String ("a moment") : kf::String (t.lostSeconds, 1) + " seconds") + " of it is silent.";
    return {};
}
} // namespace

void Controller::watchRecording()
{
    if (! wasRecording || (toldDisk && toldLost)) return;
    for (auto& t : project.tracks)
    {
        if (! t.armed) continue;
        const auto* s = engine.recordSource (t.id);
        if (s == nullptr || ! s->isRecording()) continue;
        const auto trouble = s->recordingTrouble();
        auto& told = trouble.disk ? toldDisk : toldLost;
        if (told || ! (trouble.disk || trouble.lostSeconds > 0)) continue;
        told = true;
        say (aboutTake (t.name, trouble), true);
    }
}

void Controller::watchBroken()
{
    for (const Id id : engine.brokenDevices())
    {
        Track* track = nullptr;
        const auto* d = project.device (id, &track);
        auto* inst = engine.deviceInstance (id);
        if (d == nullptr || inst == nullptr) continue;
        const kf::String name = kf::String (d->plugin.name.empty() ? std::string ("A device") : d->plugin.name)
                              + (track != nullptr ? " on " + kf::String (track->name) : kf::String());
        const auto now = std::max<std::uint32_t> (1, kf::time::msCounter());
        const auto was = resetAt.find (id);
        if (was != resetAt.end() && was->second == 0) continue;   // said already
        if (was != resetAt.end() && now - was->second < 10000)
        {
            was->second = 0;
            sayWithAction (name + " keeps putting out broken sound, so it's silent. The rest of the song plays on.", "Load Again", [this, id]
            {
                storeDeviceStates();
                engine.remake (id);
                resetAt.erase (id);
                refresh();
                dismiss();
            });
            continue;
        }
        resetAt[id] = now;
        inst->suspendProcessing (true);
        inst->reset();
        inst->suspendProcessing (false);
        say (name + " put out broken sound for a moment: it was silenced and started afresh.", true);
    }
}

void Controller::finishRecording()
{
    wasRecording = false;
    engine.setRecording (false);
    std::vector<kf::String> troubles;   // said at the end, so nothing's said over them
    // What each armed track recorded: one clip, or a take per pass of the loop (decision 0029).
    struct Recorded { Id track; std::vector<Clip> passes; };
    std::vector<Recorded> made;
    const bool looping = project.loop.on && ! project.punch.on && project.loop.end > project.loop.start;
    for (auto& t : project.tracks)
    {
        if (! t.armed) continue;
        auto* s = engine.source (t.id);
        if (! s) continue;
        // Audio: a Summing track's is the master's (decision 0052).
        if (auto* rs = engine.recordSource (t.id); rs && rs->isRecording())
        {
            auto* s = rs;
            const auto f = s->stopRecording();
            const auto trouble = s->recordingTrouble();
            if (const auto what = aboutTake (t.name, trouble); what.isNotEmpty()) troubles.push_back (what);
            const double startSeconds = s->recordStartSeconds();
            const bool began = s->recordBegan();
            double seconds = 0, sr = 0;
            int channels = 0;
            const bool readable = began && AudioCache::describe (f, seconds, sr, channels);
            if (readable && seconds > 0.05)
            {
                Clip c;
                c.kind = Clip::Kind::Audio;
                c.name = t.name;
                c.start = project.tempo.tickAt (startSeconds);
                c.length = std::max<Tick> (1, project.tempo.tickAt (startSeconds + seconds) - c.start);
                c.audio.file = f.getFullPathName().toStdString();
                c.audio.sourceLength = seconds;
                c.audio.fileSampleRate = sr;
                c.audio.fileChannels = channels;
                // A Summing track's first moments belong before where recording began
                // (the master arrives after the graph's delay): they're left out (decision 0052).
                if (const double lead = s->recordLatencySeconds.load(); lead > 0 && lead < seconds)
                {
                    c.audio.sourceStart = lead;
                    c.start = project.tempo.tickAt (startSeconds + lead);
                    c.length = std::max<Tick> (1, project.tempo.tickAt (startSeconds + seconds) - c.start);
                }
                // What came before the song's start (a take from zero, less the
                // input's delay) is left out (decision 0133).
                if (startSeconds + c.audio.sourceStart < 0)
                {
                    c.audio.sourceStart = -startSeconds;
                    c.start = 0;
                    c.length = std::max<Tick> (1, project.tempo.tickAt (startSeconds + seconds));
                }
                if (project.punch.on)
                {
                    // Only what fell inside the punch range is kept.
                    const Tick a = std::max (c.start, project.punch.start), b = std::min (c.end(), project.punch.end);
                    if (b <= a) continue;
                    c.audio.sourceStart = project.tempo.secondsAt (a) - startSeconds;
                    c.start = a;
                    c.length = b - a;
                    c.offset = 0;
                }
                made.push_back ({ t.id, looping ? comp::audioPasses (c, seconds, project.tempo, project.loop.start, project.loop.end)
                                                : std::vector<Clip> { c } });
            }
            else if (began && ! readable)
            {
                // Never thrown away unasked: it may still be rescued.
                if (! trouble.disk) troubles.push_back (kf::String (t.name) + "'s recording couldn't be read back. It's been left at " + f.getFullPathName() + ".");
            }
            else f.deleteFile();
        }
        if (t.kind == TrackKind::Summing) continue;   // it records sound only
        // Armed for MIDI (decision 0064): what the instrument was played, caught on it
        // (or, if it sent notes of its own, what it sent); with no instrument or MIDI
        // effect, what was played in.
        std::vector<capture::Event> events, tappedIn, tappedOut;
        {
            int s1, n1, s2, n2;
            s->tappedFifo.prepareToRead (s->tappedFifo.getNumReady(), s1, n1, s2, n2);
            for (int i = 0; i < n1 + n2; ++i)
            {
                const auto& p = s->tapped[(size_t) (i < n1 ? s1 + i : s2 + i - n1)];
                capture::Event e;
                e.wallSeconds = p.seconds;
                e.songTicks = project.tempo.ticksAt (p.seconds);
                std::memcpy (e.bytes, p.bytes, 3);
                (p.fromOutput ? tappedOut : tappedIn).push_back (e);
            }
            s->tappedFifo.finishedRead (n1 + n2);
        }
        // What was played in, before any plug-in.
        std::vector<capture::Event> playedIn;
        {
            int s1, n1, s2, n2;
            s->playedFifo.prepareToRead (s->playedFifo.getNumReady(), s1, n1, s2, n2);
            for (int i = 0; i < n1 + n2; ++i)
            {
                const auto& p = s->played[(size_t) (i < n1 ? s1 + i : s2 + i - n1)];
                capture::Event e;
                e.songTicks = p.ticks;
                e.wallSeconds = project.tempo.secondsAt ((Tick) p.ticks);
                std::memcpy (e.bytes, p.bytes, 3);
                playedIn.push_back (e);
            }
            s->playedFifo.finishedRead (n1 + n2);
        }
        const bool sentNotes = std::any_of (tappedOut.begin(), tappedOut.end(), [] (const capture::Event& e) { return (e.bytes[0] & 0xF0) == 0x90; });
        // What the instrument was played holds the track's own clips too: they're
        // not a performance, and are taken out (the UAT: every note came back
        // doubled, decision 0133). An arpeggiator's own notes stay (0064).
        if (t.armedPlugins()) events = sentNotes ? tappedOut : withoutClipNotes (t, project.tempo, tappedIn);
        // Armed for MIDI input (decision 0065): what was played in, before any plug-in.
        if (events.empty() && (t.armedPlugins() || t.armedMidiIn())) events = playedIn;
        if (! (t.armedPlugins() || t.armedMidiIn()) || events.empty()) continue;
        Recorded midi { t.id, {} };
        for (auto& pass : looping ? comp::midiPasses (events) : std::vector<std::vector<capture::Event>> { events })
        {
            const auto r = capture::lastPerformance (pass, project.tempo, cursor, 1.0e9);
            if (r.notes.empty()) continue;
            Clip c;
            c.kind = Clip::Kind::Midi;
            c.name = t.name;
            c.start = looping ? project.loop.start : r.start;
            c.length = looping ? project.loop.end - project.loop.start : r.length;
            c.midi.notes = r.notes;
            c.midi.events = r.events;
            if (t.mpe) mpe::gatherExpression (c.midi);   // each note's own bends and pressure (decision 0042)
            if (looping)
            {
                // Each pass is placed on the loop.
                for (auto& n : c.midi.notes) n.start += r.start - project.loop.start;
                for (auto& e : c.midi.events) e.tick += r.start - project.loop.start;
            }
            if (project.punch.on)
            {
                auto& n = c.midi.notes;
                n.erase (std::remove_if (n.begin(), n.end(), [&] (const Note& x)
                {
                    const Tick at = c.start + x.start;
                    return at < project.punch.start || at >= project.punch.end;
                }), n.end());
            }
            if (! c.midi.notes.empty()) midi.passes.push_back (c);
        }
        if (! midi.passes.empty()) made.push_back (midi);
    }
    // Half Time Record (0166): the tempo as it was, now the take is in beats.
    endHalfTime();
    // Quick Sample Record (0166): each MIDI take played through its track, kept as audio.
    if (quickSampleTake)
    {
        quickSampleTake = false;
        for (auto& rec : made)
        {
            if (rec.passes.empty() || ! rec.passes.front().isMidi()) continue;
            std::vector<Clip> audio;
            const auto* t = project.track (rec.track);
            for (auto& pass : rec.passes)
            {
                const auto out = recordingsFolder().getNonexistentChildFile (kf::String (t ? t->name : "Sample") + " sample", ".wav");
                const double a = project.tempo.secondsAt (pass.start), b = project.tempo.secondsAt (pass.end());
                kf::String error;   // filled by the engine
                const Id tid = rec.track;
                if (! renderTrackAudio (tid, {}, a, b, 2.0, out, error, false, [tid, pass] (Project& cp)
                    {
                        if (auto* x = cp.track (tid)) { x->clips().clear(); x->clips().push_back (pass); }
                    }))
                {
                    say ("The sample couldn't be made. " + error, true);
                    continue;
                }
                double seconds = 0, sr = 0;
                int channels = 0;
                if (! AudioCache::describe (out, seconds, sr, channels)) continue;
                Clip c;
                c.kind = Clip::Kind::Audio;
                c.name = pass.name;
                c.start = pass.start;
                c.length = std::max<Tick> (1, project.tempo.tickAt (a + seconds) - c.start);
                c.audio.file = out.getFullPathName().toStdString();
                c.audio.sourceLength = seconds;
                c.audio.fileSampleRate = sr;
                c.audio.fileChannels = channels;
                audio.push_back (c);
            }
            if (! audio.empty()) rec.passes = audio;
        }
    }
    if (made.empty())
    {
        if (! troubles.empty()) say (kf::join (troubles, " "), true);
        return;
    }
    int takes = 0;
    apply ("Record", [&made, &takes] (Project& p)
    {
        for (auto& rec : made)
        {
            auto* t = p.track (rec.track);
            if (! t) continue;
            auto& v = t->version();
            const bool audio = ! rec.passes.front().isMidi();
            const Tick a = rec.passes.front().start, b = rec.passes.back().end();
            // Recording audio over audio, or going round a loop, makes takes to comp from.
            bool overlaps = false;
            for (auto& c : v.clips)
                if (c.fromTake == 0 && ! c.isMidi() && audio && c.end() > a && c.start < std::max (b, rec.passes.front().end())) overlaps = true;
            const bool asTakes = rec.passes.size() > 1 || ! v.takes.empty() || overlaps;
            if (! asTakes)
            {
                edit::addClip (p, rec.track, rec.passes.front());
                continue;
            }
            if (v.takes.empty() && overlaps)
            {
                // What was there becomes the first take.
                std::vector<Clip> before;
                for (auto& c : v.clips) if (c.fromTake == 0 && ! c.isMidi() && c.end() > a && c.start < b) before.push_back (c);
                v.clips.erase (std::remove_if (v.clips.begin(), v.clips.end(), [&] (const Clip& c)
                {
                    return c.fromTake == 0 && ! c.isMidi() && c.end() > a && c.start < b;
                }), v.clips.end());
                comp::addTake (p, rec.track, before);
                ++takes;
            }
            for (auto& pass : rec.passes) { comp::addTake (p, rec.track, { pass }); ++takes; }
            v.takesShown = true;
        }
    });
    if (! troubles.empty()) say (kf::join (troubles, " "), true, true);
    else if (takes > 0) say ("Recorded " + kf::String (takes) + " takes. The newest plays; drag across another take's lane to use it there instead.", false, true);
    else say ("Recorded " + kf::String ((int) made.size()) + (made.size() == 1 ? " take." : " takes."), false, true);
}

void Controller::locate (Tick t)
{
    cursor = std::max<Tick> (0, t);
    engine.locate (project.tempo.secondsAt (cursor));
    sendChangeMessage();
}

void Controller::goToStart() { locate (0); }

// The transport's Go to End and Stop (0107).
void Controller::goToEnd() { locate (project.lastClipEnd()); }

void Controller::stopAndGoToStart()
{
    if (engine.isPlaying()) stop();
    locate (0);
}

void Controller::toggleLoop()
{
    apply (project.loop.on ? "Loop Off" : "Loop On", [] (Project& p) { p.loop.on = ! p.loop.on; });
}

std::pair<Tick, Tick> Controller::recordingTake() const
{
    if (! wasRecording || ! engine.isRecording()) return { -1, -1 };
    const Tick from = project.tempo.tickAt (recordFromSeconds);
    const Tick now = playhead();
    if (now <= from) return { -1, -1 };   // counting in, or not yet at the punch
    return { from, now };
}

Tick Controller::playhead() const
{
    return engine.isPlaying() ? project.tempo.tickAt (const_cast<Engine&> (engine).heardPosition()) : cursor;
}

bool Controller::isHeard (Id track) const
{
    std::uint64_t now = 1469598103934665603ull;
    for (auto& t : project.tracks)
        now = (now ^ (((std::uint64_t) t.id << 32) ^ ((std::uint64_t) t.parent << 3) ^ (t.mute ? 1u : 0u) ^ (t.solo ? 2u : 0u) ^ (t.enabled ? 4u : 0u))) * 1099511628211ull;
    if (now != silentFor) { silent = playback::silentTracks (project); silentFor = now; }
    return silent.count (track) == 0;
}

double Controller::playheadExact() const
{
    return engine.isPlaying() ? project.tempo.ticksAt (engine.smoothPosition()) : (double) cursor;
}

void Controller::tapTempo()
{
    const double now = kf::time::msCounterHiRes() / 1000.0;
    if (! taps.empty() && now - taps.back() > 2.0) taps.clear();
    taps.push_back (now);
    if (taps.size() > 8) taps.erase (taps.begin());
    if (taps.size() < 3) { say ("Keep tapping."); return; }
    const double beat = (taps.back() - taps.front()) / (double) (taps.size() - 1);
    const double bpm = std::round (60.0 / beat * 10.0) / 10.0;
    apply ("Tap Tempo", [bpm] (Project& p) { p.tempo.setTempoAt (0, bpm); });
    say ("Tempo set to " + kf::String (bpm, 1) + " BPM.");
}

//==============================================================================
std::uint32_t Controller::randomTrackColour (const Project& p)
{
    const auto& all = theme::trackColours();   // the first is the grey
    std::vector<int> has (all.size(), 0);
    for (auto& t : p.tracks)
        for (size_t i = 1; i < all.size(); ++i) has[i] += t.colour == all[i].getARGB() ? 1 : 0;
    const int fewest = *std::min_element (has.begin() + 1, has.end());
    std::vector<std::uint32_t> from;
    for (size_t i = 1; i < all.size(); ++i) if (has[i] == fewest) from.push_back (all[i].getARGB());
    return from[(size_t) kf::Random::system().nextInt ((int) from.size())];
}

void Controller::newProject()
{
    engine.stop();
    engine.newSong();
    project = Project();
    beginWorkClock();
    history.clear();
    file = kf::File();
    dirty = false;
    activityLog.clear();
    logActivity (activity::Kind::New, "A new song, in Kalibre " + kf::String (KALIBRE_VERSION));
    const Id t = edit::addTrack (project, TrackKind::Track, "Track 1");
    focusTrack = t;
    selectedTracks = { t };
    selectedClip = 0;
    selectedNotes.clear();
    cursor = 0;
    anotherSong();
    syncEngine();
    sendChangeMessage();
}

// Tracks, clips and sections in the paler colours offered before wear the ones in their places now (0215).
void Controller::inTodaysColours (Project& p)
{
    const auto now = [] (std::uint32_t& c) { c = theme::savedTrackColour (c); };
    const auto track = [&now] (Track& t) { now (t.colour); for (auto& v : t.versions) { for (auto& clip : v.clips) now (clip.colour); for (auto& take : v.takes) for (auto& clip : take.clips) now (clip.colour); } };
    for (auto& t : p.tracks) track (t);
    for (auto& t : p.cue) track (t);
    track (p.master);
    for (auto& s : p.sections) now (s.colour);
}

// A song just opened, or a new one: the views and the loudness start again (UAT 23 December).
void Controller::anotherSong()
{
    ++songsOpened;
    inTodaysColours (project);
    engine.locate (0);   // or the playhead stayed where the song before was left
    if (auto* f = engine.fader (project.master.id)) f->resetLoudness = true;
}

kf::File Controller::projectFolder() const
{
    return file.existsAsFile() ? file.getParentDirectory()
                               : kf::folders::music();
}

kf::File Controller::editingFile() const
{
    return scriptsFolder().getParentDirectory().getChildFile ("Editing.json");
}

void Controller::setTransientSensitivity (double s)
{
    transientSensitivity = kf::limit (0.0, 1.0, s);
    storeEditingChoices();
}

void Controller::storeEditingChoices()
{
    kf::json::Value o = kf::json::Value::object();   // written as JUCE's JSON wrote it
    o["transientSensitivity"] = transientSensitivity;
    o["activityLog"] = keepActivityLog;
    o["noteColours"] = (int) noteColours;
    o["chordTones"] = showChordTones;
    o["cc1AsDynamics"] = cc1AsDynamics;
    o["cleanMusicXml"] = cleanMusicXml;
    o["importTurnedOff"] = importTurnedOff;
    o["adaptiveLoading"] = adaptiveLoading;
    o["adaptiveFreezing"] = adaptiveFreezing;
    editingFile().replaceWithText (kf::json::toString (o));
}

kf::File Controller::studioFile() const
{
    return scriptsFolder().getParentDirectory().getChildFile ("Studio.json");
}

void Controller::setStudio (const ControlSettings& s)
{
    studio = s;
    studioFile().replaceWithText (kf::String (saveSettings (s)));
    engine.syncDevices.configure (studio);
    if (onStudioChanged) onStudioChanged();
    sendChangeMessage();
}

kf::File Controller::autosaveFile() const
{
    auto folder = scriptsFolder().getParentDirectory().getChildFile ("Autosave");
    folder.createDirectory();
    return folder.getChildFile ((file.existsAsFile() ? file.getFileNameWithoutExtension() : kf::String ("Untitled")) + ".kalibre");
}

void Controller::autosave()
{
    if (! dirty || project.tracks.empty()) return;
    storeDeviceStates();
    const auto f = autosaveFile();
    if (! f.replaceWithText (kf::String (file::save (stampedForSaving()))))
        say ("The autosave couldn't be written to " + f.getParentDirectory().getFullPathName() + ". Save the song now, and check the disk has room.", true);
}

kf::File Controller::backupsFolder() const
{
    if (file.existsAsFile()) return file.getParentDirectory().getChildFile ("Backups");
    const auto root = backupsRoot != kf::File() ? backupsRoot : scriptsFolder().getParentDirectory().getChildFile ("Backups");
    return root.getChildFile ("Untitled");
}

std::vector<kf::File> Controller::backups() const
{
    const auto stem = file.existsAsFile() ? file.getFileNameWithoutExtension() : kf::String ("Untitled");
    auto found = backupsFolder().findChildFiles (kf::File::findFiles, false, stem + " 2???-??-?? *.kalibre");
    // Newest first: their names are when they were made, to the millisecond.
    std::sort (found.begin(), found.end(), [] (const kf::File& a, const kf::File& b) { return a.getFileName() > b.getFileName(); });
    return found;
}

bool Controller::backup()
{
    if (project.tracks.empty()) return false;
    storeDeviceStates();
    const kf::String text (file::save (stampedForSaving()));
    if (text == lastBackupText) return false;
    auto folder = backupsFolder();
    folder.createDirectory();
    const auto stem = file.existsAsFile() ? file.getFileNameWithoutExtension() : kf::String ("Untitled");
    // Named by when it was made, so they sort by name; never two the same.
    auto when = kf::Time::now();
    auto nameAt = [&] (kf::Time t) { return folder.getChildFile (stem + " " + t.formatted ("%Y-%m-%d %H.%M.%S.") + kf::String (t.getMilliseconds()).paddedLeft ('0', 3) + ".kalibre"); };
    while (nameAt (when).exists()) when += 1;   // a millisecond
    const auto f = nameAt (when);
    if (! f.replaceWithText (text))
    {
        say ("The song's backup couldn't be written to " + folder.getFullPathName() + ". Check the disk has room.", true);
        return false;
    }
    lastBackupText = text;
    auto all = backups();
    for (size_t i = backupsKept; i < all.size(); ++i) all[i].deleteFile();
    return true;
}

bool Controller::openBackup (const kf::File& f)
{
    const auto keep = file;
    if (! open (f)) return false;
    // It's this song as it was: saved where the song is, not over the backup.
    file = keep;
    dirty = true;
    syncEngine();
    say ("Opened the backup from " + kf::Time (f.getLastModificationTime()).toString (true, true, false) + ". Save to keep it.");
    return true;
}

kf::File Controller::recordingsFolder() const
{
    auto f = projectFolder().getChildFile ("Audio");
    f.createDirectory();
    return f;
}

// VST3 effects were filed as MIDI effects, before the instrument, where they
// heard nothing (decision 0058): put them with the audio effects.
void refileEffects (Project& p, const PluginManager& plugins)
{
    auto refile = [&plugins] (std::vector<Device>& devices)
    {
        bool moved = false;
        for (auto& d : devices)
            if (d.role == DeviceRole::MidiFx && d.plugin.format == "VST3")
                if (kf::plugins::Description desc; PluginManager::descriptionFor (d.plugin, desc) && plugins.roleOf (desc) == DeviceRole::AudioFx)
                {
                    d.role = DeviceRole::AudioFx;
                    moved = true;
                }
        return moved;
    };
    auto track = [&] (Track& t)
    {
        if (refile (t.devices)) edit::normaliseChain (t);
        for (auto& v : t.versions)
            if (refile (v.devices))
                std::stable_sort (v.devices.begin(), v.devices.end(), [] (const Device& a, const Device& b) { return (int) a.role < (int) b.role; });
    };
    for (auto& t : p.tracks) track (t);
    track (p.master);
    for (auto& t : p.cue) track (t);
}

bool Controller::open (const kf::File& f)
{
    std::string error;
    auto loaded = file::load (f.loadFileAsString().toStdString(), &error);
    if (! loaded) { say (kf::String (error), true); return false; }
    if (edit::overTrackLimit (*loaded)) { refuseTooManyTracks(); return false; }   // 0088
    engine.stop();
    engine.newSong();
    project = std::move (*loaded);
    beginWorkClock();   // the song's own time so far (0091)
    refileEffects (project, engine.plugins());
    history.clear();
    file = f;
    dirty = false;
    activityLog.clear();
    logActivity (activity::Kind::Open, "Opened " + f.getFileNameWithoutExtension() + " in Kalibre " + kf::String (KALIBRE_VERSION));
    focusTrack = project.tracks.empty() ? 0 : project.tracks.front().id;
    selectedTracks.clear();
    if (focusTrack) selectedTracks.push_back (focusTrack);
    selectedClip = 0;
    selectedNotes.clear();
    cursor = 0;
    anotherSong();
    syncEngine();
    say ("Opened " + f.getFileNameWithoutExtension() + ".", false, false, false);
    // Files that have moved since (decision 0041).
    if (const auto missing = missingFiles(); ! missing.empty())
        say ("Opened " + f.getFileNameWithoutExtension() + ". " + kf::String ((int) missing.size()) + (missing.size() == 1 ? " audio file is" : " audio files are")
             + " missing: File > Relink Missing Files finds them in a folder.", true);
    return true;
}

namespace
{
// Every plug-in of a track, those of the versions not playing too (they wait with settings of
// their own, 0050): `ask (device, version)`, 0 for the playing one's.
template <typename Ask> void everyDevice (Track& t, Ask&& ask)
{
    for (auto& d : t.devices) if (d.active) ask (d, (Id) 0);
    for (size_t v = 0; v < t.versions.size(); ++v)
        if ((int) v != t.activeVersion)
            for (auto& d : t.versions[v].devices) if (d.active) ask (d, t.versions[v].id);
}
template <typename Do> void everyTrack (Project& p, Do&& what)
{
    for (auto& t : p.tracks) what (t);
    what (p.master);
    for (auto& t : p.cue) what (t);
}
// The same settings are the same text, shared by every undo step that has them (0142).
void keepText (SharedText& kept, std::string s) { if (! s.empty() && ! (kept == s)) kept = std::move (s); }
void askFor (const Engine& engine, Device& d, Id version)
{
    keepText (d.state, version != 0 ? engine.stateOf (d.id, version) : engine.stateOf (d.id));
    if (version == 0) keepText (d.araState, engine.araStateOf (d.id));
}
} // namespace

void Controller::storeDeviceStates()
{
    everyTrack (project, [this] (Track& t) { everyDevice (t, [this] (Device& d, Id version) { askFor (engine, d, version); }); });
}

void Controller::storeChangedStates()
{
    askedForEdit.clear();
    everyTrack (project, [this] (Track& t)
    {
        everyDevice (t, [this] (Device& d, Id version)
        {
            if (! (version != 0 ? engine.settingsMayDiffer (d.id, version) : engine.settingsMayDiffer (d.id))) return;
            askFor (engine, d, version);
            if (version == 0) askedForEdit.insert (d.id);
        });
    });
}

// After an edit, before the engine follows it: a plug-in it took away, unloaded or copied, and
// that wasn't asked for its settings, is asked now, while it's there. It may have changed them
// itself without a word (0220); for the rest, that waits for a save or their turn.
void Controller::keepWhatGoes (Project& before)
{
    std::map<Id, const Track*> now;
    std::set<Id> was, copied;
    everyTrack (project, [&] (Track& t) { now[t.id] = &t; });
    everyTrack (before, [&] (Track& t) { for (auto& d : t.devices) was.insert (d.id); });
    std::vector<const Device*> made;
    for (auto& [id, t] : now)
        for (auto& d : t->devices) if (was.count (d.id) == 0 && ! d.state.empty()) made.push_back (&d);
    const auto same = [] (const Track& a, const Track& b)
    {
        return a.enabled == b.enabled && a.frozen == b.frozen && a.activeVersion == b.activeVersion && a.versions.size() == b.versions.size()
            && std::equal (a.devices.begin(), a.devices.end(), b.devices.begin(), b.devices.end(), [] (const Device& x, const Device& y)
               { return x.id == y.id && x.active == y.active && x.plugin.identifier == y.plugin.identifier; });
    };
    const bool another = before.songId != project.songId || before.songVersion != project.songVersion;
    everyTrack (before, [&] (Track& t)
    {
        const auto it = now.find (t.id);
        const bool stays = ! another && it != now.end() && same (t, *it->second);
        if (stays && made.empty()) return;
        for (auto& d : t.devices)
        {
            if (! d.active || askedForEdit.count (d.id) > 0) continue;
            if (stays && std::none_of (made.begin(), made.end(), [&d] (const Device* m) { return m->state.sharesWith (d.state); })) continue;
            const auto old = d.state, oldAra = d.araState;
            askFor (engine, d, 0);
            if (d.state.sharesWith (old) && d.araState.sharesWith (oldAra)) continue;
            // Wherever the edit left what it was, the device itself or a copy of it.
            everyTrack (project, [&] (Track& p)
            {
                const auto mend = [&] (std::vector<Device>& devices)
                {
                    for (auto& x : devices)
                    {
                        if (! old.empty() && x.state.sharesWith (old)) x.state = d.state;
                        if (! oldAra.empty() && x.araState.sharesWith (oldAra)) x.araState = d.araState;
                    }
                };
                mend (p.devices);
                for (auto& v : p.versions) mend (v.devices);
            });
        }
    });
}

bool Controller::save()
{
    if (! file.getFullPathName().endsWith (".kalibre")) return false;
    storeDeviceStates();
    project.name = file.getFileNameWithoutExtension().toStdString();
    if (! file.replaceWithText (kf::String (file::save (stampedForSaving()))))
    {
        say ("The project couldn't be saved. Check the folder can be written to.", true);
        return false;
    }
    dirty = false;
    // The activity log, beside it: what's been done since the last save (0135).
    if (keepActivityLog)
    {
        const int secs = (int) project.workSeconds;
        logActivity (activity::Kind::Save, "Saved " + file.getFileNameWithoutExtension() + " (music made in it for "
                     + kf::String (secs / 3600) + ":" + kf::String ((secs / 60) % 60).paddedLeft ('0', 2) + ":" + kf::String (secs % 60).paddedLeft ('0', 2) + " in all)");
        const auto log = activityLogFile();
        if (! log.existsAsFile())
            log.replaceWithText (kf::String (activity::heading (file.getFileNameWithoutExtension().toStdString(), KALIBRE_VERSION,
                                                            ("UTC" + [] { const auto o = kf::Time::now().getUTCOffsetString (true); return o == "Z" ? kf::String ("+00:00") : o; }()).toStdString())));
        if (! log.appendText (kf::String (activityLog.take())))
            say ("Saved " + file.getFileNameWithoutExtension() + ", but its activity log couldn't be written beside it.", true, false, false);
    }
    else activityLog.clear();
    say ("Saved " + file.getFileNameWithoutExtension() + ".", false, false, false);
    return true;
}

bool Controller::saveAs (const kf::File& f)
{
    // The log so far goes with the song to its new name.
    const auto before = activityLogFile();
    file = f.withFileExtension (".kalibre");
    const auto after = activityLogFile();
    if (keepActivityLog && before.existsAsFile() && before != after && ! after.existsAsFile()) before.copyFileTo (after);
    return save();
}

kf::File Controller::activityLogFile() const
{
    if (! file.getFullPathName().endsWith (".kalibre")) return {};
    return file.getSiblingFile (file.getFileNameWithoutExtension() + " Activity Log.txt");
}

void Controller::logActivity (activity::Kind kind, const kf::String& what)
{
    if (! keepActivityLog || what.isEmpty()) return;
    activityLog.add (kf::Time::now().formatted ("%Y-%m-%d %H:%M:%S").toStdString(), kind, what.toStdString());
}

void Controller::setKeepActivityLog (bool on)
{
    if (on == keepActivityLog) return;
    keepActivityLog = on;
    if (on) logActivity (activity::Kind::Log, "Switched on again: nothing was kept while it was off.");
    else activityLog.clear();
    storeEditingChoices();
}

// A device's sound printed into the song (Transient Shuffler's Print, 0094):
// a 32-bit float WAV in the song's Audio folder, as a clip at the cursor on a
// new track under the device's own, one undo step.
bool Controller::printFromDevice (DeviceInstance& from, const kf::audio::Buffer<float>& audio, double rate)
{
    Id track = 0;
    kf::String deviceName;
    for (auto& t : project.tracks)
        for (auto& d : t.devices)
            if (engine.deviceInstance (d.id) == &from) { track = t.id; deviceName = kf::String (d.plugin.name); }
    const auto* owner = project.track (track);
    if (! owner || audio.getNumSamples() == 0 || rate <= 0) { say ("The printed sound couldn't be put in the song: its device wasn't found.", true); return false; }
    const kf::String name = kf::String (owner->name) + " " + deviceName;
    const auto file = recordingsFolder().getNonexistentChildFile (kf::File::createLegalFileName (name), ".wav");
    file.getParentDirectory().createDirectory();
    {
        auto writer = audiofile::floatWav (file, rate, audio.getNumChannels());
        if (! writer || ! audiofile::write (*writer, audio, 0, audio.getNumSamples()))
        {
            say ("The printed sound couldn't be written to the song's Audio folder.", true);
            return false;
        }
    }
    Id made = 0;
    const bool ok = importFile (file, 0, cursor, [&] (Project& p)
    {
        made = edit::addTrack (p, TrackKind::Track, name.toStdString(), track);
        return made;
    }, "Print " + deviceName);
    if (! ok) return false;
    focusOn (made);
    selectedTracks = { made };
    say ("Printed " + deviceName + "'s sound onto a new track, " + name.quoted() + ", at the cursor.");
    sendChangeMessage();
    return true;
}

double Controller::tempoOfAudioFile (const kf::File& f)
{
    auto r = audiofile::open (f);
    return audioFileTempo (f.getFileName(), r ? r->metadata : kf::audio::Metadata());
}

bool Controller::importFile (const kf::File& original, Id trackId, Tick at, std::function<Id (Project&)> makeTrack, const kf::String& label,
                             bool splitAtTransients, double sensitivity)
{
    if (sensitivity < 0) sensitivity = transientSensitivity;
    auto f = original;
    const auto ext = f.getFileExtension().toLowerCase();
    if (ext == ".mid" || ext == ".midi")
    {
        kf::FileInputStream in (f);
        kf::midi::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) { say ("That MIDI file couldn't be read.", true); return false; }
        const int fileTpq = mf.getTimeFormat() > 0 ? mf.getTimeFormat() : 960;
        apply (label.isNotEmpty() ? label : kf::String ("Import MIDI"), [&] (Project& p)
        {
            Id target = makeTrack ? makeTrack (p) : trackId;
            // Its parts, each by its own name; the first keeps the file's when it's the only one.
            const auto isPart = [&mf] (int i)
            {
                for (int e = 0; e < mf.getTrack (i)->getNumEvents(); ++e)
                    if (const auto& m = mf.getTrack (i)->getEventPointer (e)->message; ! m.isMetaEvent() && ! m.isSysEx()) return true;
                return false;
            };
            int parts = 0;
            for (int i = 0; i < mf.getNumTracks(); ++i) parts += isPart (i) ? 1 : 0;
            bool nameFirst = makeTrack != nullptr && parts > 1;
            for (int i = 0; i < mf.getNumTracks(); ++i)
            {
                auto seq = *mf.getTrack (i);
                seq.updateMatchedPairs();
                Clip c;
                c.kind = Clip::Kind::Midi;
                c.name = f.getFileNameWithoutExtension().toStdString();
                c.start = at;
                std::string partName;
                for (int e = 0; e < seq.getNumEvents(); ++e)
                {
                    const auto& m = seq.getEventPointer (e)->message;
                    const Tick t = (Tick) std::llround (m.getTimeStamp() * PPQ / fileTpq);
                    if (m.isNoteOn())
                    {
                        const auto offIndex = seq.getIndexOfMatchingKeyUp (e);
                        const Tick end = offIndex >= 0 ? (Tick) std::llround (seq.getEventPointer (offIndex)->message.getTimeStamp() * PPQ / fileTpq) : t + PPQ;
                        c.midi.notes.push_back ({ 0, t, std::max<Tick> (1, end - t), m.getNoteNumber(), m.getVelocity(), m.getChannel() - 1 });
                    }
                    else if (m.isController())
                        c.midi.events.push_back ({ t, EventType::Controller, m.getChannel() - 1, m.getControllerNumber(), m.getControllerValue() });
                    else if (m.isPitchWheel())
                        c.midi.events.push_back ({ t, EventType::PitchBend, m.getChannel() - 1, 0, m.getPitchWheelValue() });
                    else if (m.isChannelPressure())
                        c.midi.events.push_back ({ t, EventType::ChannelPressure, m.getChannel() - 1, 0, m.getChannelPressureValue() });
                    else if (m.isAftertouch())
                        c.midi.events.push_back ({ t, EventType::PolyPressure, m.getChannel() - 1, m.getNoteNumber(), m.getAfterTouchValue() });
                    else if (m.isProgramChange())
                        c.midi.events.push_back ({ t, EventType::ProgramChange, m.getChannel() - 1, 0, m.getProgramChangeNumber() });
                    else if (m.isTrackNameEvent() && partName.empty())
                        partName = m.getTextFromTextMetaEvent().trim().toStdString();
                    else if (m.isTempoMetaEvent() && i == 0 && at == 0)
                        p.tempo.setTempoAt (t, 60.0 / m.getTempoSecondsPerQuarterNote());
                    else if (m.isTimeSignatureMetaEvent() && i == 0 && at == 0)
                    {
                        int num = 4, den = 4;
                        m.getTimeSignatureInfo (num, den);
                        p.tempo.setMeterAt (p.tempo.barAt (t), num, den);
                    }
                }
                if (c.midi.notes.empty() && c.midi.events.empty()) continue;
                Tick end = 0;
                for (auto& n : c.midi.notes) end = std::max (end, n.end());
                if (c.midi.notes.empty()) for (auto& e : c.midi.events) end = std::max (end, e.tick + 1);   // a part of controllers alone
                // Whole bars counted from where it goes, not to the next bar line,
                // so a file put on beat 3 keeps its length and its copies land on
                // the beat (the UAT).
                const int bar = p.tempo.barAt (at);
                const Tick barTicks = std::max<Tick> (1, p.tempo.barStart (bar + 1) - p.tempo.barStart (bar));
                c.length = (end + barTicks - 1) / barTicks * barTicks;
                edit::sortNotes (c.midi);
                if (! p.track (target) || ! p.track (target)->holdsClips())
                    target = edit::addTrack (p, TrackKind::Track, partName.empty() ? f.getFileNameWithoutExtension().toStdString() : partName);
                else if (nameFirst && ! partName.empty()) p.track (target)->name = partName;
                nameFirst = false;
                edit::addClip (p, target, c);
                target = 0;   // each further MIDI track on a track of its own
            }
        });
        return true;
    }
    double seconds = 0, sr = 0;
    int channels = 0;
    if (! AudioCache::describe (f, seconds, sr, channels)) { say ("Kalibre can't read that file.", true); return false; }
    const double fileTempo = tempoOfAudioFile (original);
    // Split at Transients as it comes in (0095): the hits, in seconds into the file.
    std::vector<double> hits;
    size_t pieces = 0;
    if (splitAtTransients)
    {
        kf::audio::Buffer<float> buf;
        double rate = 0;
        if (readAudio (original, buf, rate))
            for (int s : audiotools::transients (buf.getArrayOfReadPointers(), buf.getNumChannels(), buf.getNumSamples(), rate, sensitivity))
                hits.push_back (s / rate);
    }
    // Kept as a 32-bit float WAV, copied into the song's Audio folder if it isn't one (decision 0079).
    if (! audiofile::isFloatWav (f))
    {
        const auto copy = recordingsFolder().getNonexistentChildFile (f.getFileNameWithoutExtension(), ".wav");
        if (! audiofile::convertToFloatWav (f, copy)) { say ("Kalibre couldn't copy " + f.getFileName() + " into the song's Audio folder.", true); return false; }
        f = copy;
    }
    apply (label.isNotEmpty() ? label : kf::String ("Import Audio"), [&] (Project& p)
    {
        Id target = makeTrack ? makeTrack (p) : trackId;
        if (! p.track (target) || ! p.track (target)->holdsClips())
            target = edit::addTrack (p, TrackKind::Track, original.getFileNameWithoutExtension().toStdString());
        Clip c;
        c.kind = Clip::Kind::Audio;
        c.name = original.getFileNameWithoutExtension().toStdString();
        c.start = at;
        c.length = std::max<Tick> (1, p.tempo.tickAt (p.tempo.secondsAt (at) + seconds) - at);
        c.audio.file = f.getFullPathName().toStdString();
        c.audio.sourceLength = seconds;
        c.audio.fileSampleRate = sr;
        c.audio.fileChannels = channels;
        // A loop named with its tempo ("Drums 96bpm"), or carrying it (an ACID chunk), is warped to the project.
        const double bpm = fileTempo;
        {
            if (bpm >= 40 && bpm <= 300)
            {
                c.audio.sourceBpm = bpm;
                c.audio.warp = WarpMode::Spectral;
                c.length = (Tick) std::llround (seconds * bpm / 60.0 * PPQ);
            }
        }
        const Id made = edit::addClip (p, target, c);
        if (! hits.empty()) pieces = edit::splitAtSource (p, made, hits).size();
    });
    if (splitAtTransients) say (pieces < 2 ? kf::String ("No hits were found in it: it's one clip.")
                                           : "Split into " + clipsForHits ((int) pieces, (int) hits.size()) + ".", false, true);
    return true;
}

namespace
{
// A track's MIDI as it's heard, at the ticks it's written at (its delays and articulations'
// switches are Kalibre's own, and stay out of a file for others): notes, controllers, bends,
// pressure and programs; an MPE track's notes each on a channel of its own, as they're played (0042).
kf::midi::Sequence midiOf (const Track& t)
{
    using M = kf::midi::Message;
    struct Told { Tick at; int order; M message; };   // at the same moment: notes' ends, then controllers, then notes
    std::vector<Told> told;
    std::array<Tick, 16> busy {};   // MPE: when each channel is free
    if (t.mpe)
        for (auto [cc, v] : { std::pair { 101, 0 }, std::pair { 100, 6 }, std::pair { 6, 15 } })
            told.push_back ({ 0, 0, M::controllerEvent (1, cc, v) });
    for (auto& c : t.clips())
    {
        if (! c.isMidi() || c.muted) continue;
        const bool loops = c.loopLength > 0;
        for (Tick base = c.start - c.offset; base < c.end(); base += c.loopLength)
        {
            const Tick passEnd = loops ? std::min (c.end(), base + c.loopLength) : c.end();
            for (auto& n : c.midi.notes)
            {
                const Tick a = base + n.start, b = std::min (a + n.length, passEnd);
                if (n.muted || a < c.start || b <= a) continue;
                int channel = (n.channel & 15) + 1;
                if (t.mpe)
                {
                    int best = 1;   // 2 to 16, the one free longest; 1 is the zone's own
                    for (int ch = 2; ch < 16; ++ch) if (busy[(size_t) ch] < busy[(size_t) best]) best = ch;
                    busy[(size_t) best] = b;
                    channel = best + 1;
                    const auto express = [&] (Tick at, const NoteExpression& e)
                    {
                        told.push_back ({ at, 1, M::pitchWheel (channel, mpe::bendValue (e.bend)) });
                        told.push_back ({ at, 1, M::channelPressureChange (channel, (int) std::lround (e.pressure * 127)) });
                        told.push_back ({ at, 1, M::controllerEvent (channel, 74, (int) std::lround (e.timbre * 127)) });
                    };
                    express (a, mpe::expressionAt (n, 0));
                    for (auto& e : n.expression) if (e.tick > 0 && a + e.tick < b) express (a + e.tick, e);
                }
                told.push_back ({ a, 2, M::noteOn (channel, n.pitch, (std::uint8_t) std::clamp (n.velocity, 1, 127)) });
                told.push_back ({ b, 0, M::noteOff (channel, n.pitch) });
            }
            for (auto& e : c.midi.events)
            {
                const Tick a = base + e.tick;
                if (a < c.start || a >= passEnd) continue;
                const int channel = (e.channel & 15) + 1;
                switch (e.type)
                {
                    case EventType::Controller:      told.push_back ({ a, 1, M::controllerEvent (channel, e.number, e.value) }); break;
                    case EventType::PitchBend:       told.push_back ({ a, 1, M::pitchWheel (channel, e.value) }); break;
                    case EventType::ChannelPressure: told.push_back ({ a, 1, M::channelPressureChange (channel, e.value) }); break;
                    case EventType::PolyPressure:    told.push_back ({ a, 1, M::aftertouchChange (channel, e.number, e.value) }); break;
                    case EventType::ProgramChange:   told.push_back ({ a, 1, M::programChange (channel, e.value) }); break;
                }
            }
            if (! loops) break;
        }
    }
    std::stable_sort (told.begin(), told.end(), [] (const Told& a, const Told& b) { return a.at != b.at ? a.at < b.at : a.order < b.order; });
    kf::midi::Sequence seq;
    seq.addEvent (M::textMetaEvent (3, t.name));
    for (auto& x : told) seq.addEvent (x.message, (double) x.at);
    seq.updateMatchedPairs();
    return seq;
}
} // namespace

bool Controller::exportMidi (const kf::File& f)
{
    kf::midi::MidiFile mf;
    mf.setTicksPerQuarterNote ((int) PPQ);
    kf::midi::Sequence conductor;
    for (auto& tp : project.tempo.tempos())
        conductor.addEvent (kf::midi::Message::tempoMetaEvent ((int) std::llround (60000000.0 / tp.bpm)), (double) tp.tick);
    for (auto& m : project.tempo.meters())
        conductor.addEvent (kf::midi::Message::timeSignatureMetaEvent (m.numerator, m.denominator), (double) project.tempo.barStart (m.bar));
    mf.addTrack (conductor);
    for (auto& t : project.tracks) mf.addTrack (midiOf (t));
    // Whole before it takes the place of what was there (0220).
    kf::MemoryOutputStream out;
    if (! mf.writeTo (out) || ! f.replaceWithData (out.getData(), out.getDataSize())) { say ("The MIDI file couldn't be written.", true); return false; }
    say ("Exported " + f.getFileName() + ".");
    return true;
}

bool Controller::exportAudio (const kf::File& f, const Engine::RenderOptions& given, bool stems)
{
    auto options = given;
    options.metadata = project.metadata;   // the song's details go into the file (decision 0041)
    if (options.metadata.title.empty() && file.existsAsFile()) options.metadata.title = file.getFileNameWithoutExtension().toStdString();
    storeDeviceStates();
    kf::String error;   // filled by the engine
    bool ok = true;
    // How far it's got, said as it goes (the UAT): over every file, for stems.
    int files = 1, file = 0;
    if (stems)
        files = kf::largest (1, (int) std::count_if (project.tracks.begin(), project.tracks.end(), [this] (const Track& t)
        {
            return ! (t.isFolder() && ! project.childrenOf (t.id).empty());
        }));
    auto progress = [this, &file, files] (float p)
    {
        if (onExportProgress) onExportProgress (((float) file + kf::limit (0.0f, 1.0f, p)) / (float) files);
        return true;
    };
    if (! stems)
        ok = engine.render (project, projectFolder(), f, options, progress, error);
    else
    {
        // A file per track, each soloed in turn.
        for (auto& t : project.tracks)
        {
            if (t.isFolder() && ! project.childrenOf (t.id).empty()) continue;
            Project copy = project;
            for (auto& x : copy.tracks) x.solo = x.id == t.id;
            const auto out = f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension() + " - "
                                                                  + kf::String (t.name).replaceCharacters ("/\\:", "---"))
                                .withFileExtension (f.getFileExtension());
            ok = engine.render (copy, projectFolder(), out, options, progress, error) && ok;
            ++file;
        }
    }
    syncEngine();
    if (ok && options.loudnessTarget < 0 && ! stems)
        say ("Exported " + f.getFileName() + " at " + kf::String (engine.lastExportLoudness, 1) + " LUFS"
             + (engine.lastExportLoudness > options.loudnessTarget + 0.2 || engine.lastExportLoudness < options.loudnessTarget - 0.2
                    ? " (held back so its peaks stay under " + ui::number (options.truePeakCeiling, 0) + " dBTP)." : "."));
    else if (ok && ! stems && engine.lastExportWhole && engine.lastExportPeak > 1.0f)
        // Whole numbers stop at full scale: what went past it was cut off (the UAT, decision 0133).
        say ("Exported " + f.getFileName() + ", but it clips: its loudest moment is "
             + ui::number (kf::audio::gainToDecibels (engine.lastExportPeak), 1)
             + " dB over full scale. Turn the master down, or export at 32-bit float.", true);
    else if (ok) say (stems ? "Exported every track to " + f.getParentDirectory().getFileName() + "." : "Exported " + f.getFileName() + ".");
    else say ("The export didn't finish. " + error, true);
    return ok;
}

//==============================================================================
Id Controller::addTrack (TrackKind kind, const kf::String& name)
{
    Id made = 0;
    const Id after = focusTrack;
    Id parent = 0;
    if (auto* f = focus()) parent = f->isFolder() ? f->id : f->parent;
    auto label = name.isNotEmpty() ? name
               : kind == TrackKind::Folder ? kf::String ("Folder")
               : kind == TrackKind::Summing ? kf::String ("Summing")
               : kind == TrackKind::Launcher ? kf::String ("Clip Launcher")
               : kind == TrackKind::Fx ? kf::String ("FX")
               : kind == TrackKind::Cue ? kf::String ("Cue")
               : kind == TrackKind::Return ? kf::String ("Return " + kf::String::charToString ((char32_t) ('A' + (int) std::count_if (project.tracks.begin(), project.tracks.end(), [] (const Track& t) { return t.kind == TrackKind::Return; }))))
                                           : kf::String ("Track " + kf::String ((int) project.tracks.size() + 1));
    if (! apply ("Add Track", [&] (Project& p)
    {
        made = edit::addTrack (p, kind, label.toStdString(), kind == TrackKind::Return ? 0 : after,
                               kind == TrackKind::Return ? 0 : parent);
        auto& colours = theme::trackColours();
        if (auto* t = p.track (made); t && ! t->isCue())
            t->colour = edit::newTrackColour() != nullptr ? edit::newTrackColour() (p) : colours[(int) p.tracks.size() % colours.size()].getARGB();
    })) return 0;
    if (made) { selectedTracks = { made }; focusOn (made); }
    if (kind == TrackKind::Summing)
        say ("A Summing track records what the master plays. Arm it and record: the mix goes onto it from where recording starts.");
    if (kind == TrackKind::Fx && made)
    {
        // Its effects in the device rack, to add to (0172).
        zoneTab = ZoneTab::Devices;
        say ("An FX track: add audio effects to it, then double-click its lane for a clip. While a clip lasts, the whole mix plays through its effects; drag the clip's top corners to fade them in and out.");
        viewChanged();
    }
    if (kind == TrackKind::Launcher && made)
    {
        // Its launcher is in the device rack: shown, to drag clips into (0152).
        zoneTab = ZoneTab::Devices;
        say ("A Clip Launcher track: drag samples, or clips from the arrangement, into its grid below. Effects go after it, as on any track.");
        viewChanged();
    }
    if (kind == TrackKind::Cue)
    {
        // It's in the mixer, after the master (decision 0051).
        zoneTab = ZoneTab::Mixer;
        say ("The Cue track is after the master in the mixer. Its plug-ins, pan and mono are heard but never exported.");
        viewChanged();
    }
    return made;
}

void Controller::deleteSelectedTracks()
{
    if (selectedTracks.empty()) return;
    auto ids = selectedTracks;
    apply (ids.size() == 1 ? "Delete Track" : "Delete Tracks", [ids] (Project& p) { for (auto id : ids) edit::removeTrack (p, id); });
    say (ids.size() == 1 ? "Deleted the track." : "Deleted " + kf::String ((int) ids.size()) + " tracks.", false, true);
}

void Controller::duplicateSelectedTracks()
{
    auto ids = selectedTracks;
    apply ("Duplicate Track", [ids] (Project& p) { for (auto id : ids) edit::duplicateTrack (p, id); });
}

void Controller::folderFromSelection()
{
    auto ids = selectedTracks;
    if (ids.empty() && focusTrack) ids = { focusTrack };
    Id made = 0;
    apply ("Put in Folder", [&] (Project& p) { made = edit::wrapInFolder (p, ids, "Folder"); });
    if (made == 0) say ("Tracks go into a folder together only when they're at the same level.", true);
    else focusOn (made);
}

bool Controller::renderTrackAudio (Id id, const std::set<Id>& onlyClips, double start, double end, double tail,
                                   const kf::File& out, kf::String& error, bool instrumentsOnly, std::function<void (Project&)> adjust)
{
    storeDeviceStates();
    // The whole song, so no other plug-in is unloaded; only this track goes out, at unity.
    Project copy = project;
    for (auto& t : copy.tracks) t.solo = false;
    auto* t = copy.track (id);
    if (! t) { error = "There's no such track."; return false; }
    t->frozen = false;
    t->mute = false;
    t->volumeDb = 0;
    t->pan = 0;
    t->sends.clear();
    t->automation.erase (std::remove_if (t->automation.begin(), t->automation.end(), [] (const AutomationLane& a)
    {
        return a.target.kind == AutoTarget::Kind::Volume || a.target.kind == AutoTarget::Kind::Pan || a.target.kind == AutoTarget::Kind::Mute;
    }), t->automation.end());
    if (! onlyClips.empty())
        t->clips().erase (std::remove_if (t->clips().begin(), t->clips().end(), [&] (const Clip& c) { return onlyClips.count (c.id) == 0; }), t->clips().end());
    copy.metronome.on = false;
    // Only what the instruments play: effects (a reverb) bypassed, their delay kept.
    if (instrumentsOnly)
        for (auto& d : t->devices) if (d.role == DeviceRole::AudioFx) d.bypassed = true;
    if (adjust) adjust (copy);
    const bool ok = engine.renderTrack (copy, id, projectFolder(), out, start, end, tail, error);
    syncEngine();
    return ok;
}

void Controller::freeze (Id id, bool on)
{
    auto* t = project.track (id);
    if (! t || ! t->holdsClips()) return;
    if (t->isFx()) { if (on) say ("An FX track plays the master's sound through its effects as it goes: it can't be frozen.", true); return; }
    if (! on)
    {
        const std::string renderPath = t->frozenFile;
        const kf::File render { kf::String (renderPath) };
        apply ("Unfreeze", [id] (Project& p) { if (auto* x = p.track (id)) { x->frozen = false; x->frozenFile.clear(); } });
        // The render goes (Undo renders it again); the plug-ins come back with their states.
        // Not if the other song version plays it too (0103).
        if (render.existsAsFile() && ! edit::otherVersionUses (project, renderPath)) render.deleteFile();
        say ("Unfrozen: the render is deleted and its plug-ins are loaded again, as they were.", false, true);
        return;
    }
    if (t->frozen) return;
    Tick end = 0;
    for (auto& c : t->clips()) end = std::max (end, c.end());
    const auto out = recordingsFolder().getNonexistentChildFile (kf::String (t->name) + " frozen", ".wav");
    kf::String error;   // filled by the engine
    if (! renderTrackAudio (id, {}, 0, project.tempo.secondsAt (end), 4.0, out, error))
    {
        say ("The track couldn't be frozen. " + error, true);
        return;
    }
    const auto path = out.getFullPathName().toStdString();
    apply ("Freeze", [id, path] (Project& p) { if (auto* x = p.track (id)) { x->frozen = true; x->frozenFile = path; } });
    say ("Frozen: it plays as audio and its plug-ins are unloaded, their states kept. Unfreeze to change it.", false, true);
}

void Controller::unfreezeItself (Id id)
{
    storeDeviceStates();
    const auto* t = project.track (id);
    if (t == nullptr) return;
    const std::string path = t->frozenFile;
    const auto thaw = [&] (Project& p)
    {
        if (auto* x = p.track (id); x != nullptr && x->frozen && x->frozenFile == path) { x->frozen = false; x->frozenFile.clear(); }
    };
    thaw (project);
    history.amend (project, thaw);
    ++changeCount;
    dirty = true;
    syncEngine();
    const kf::File render { kf::String (path) };
    if (! path.empty() && render.existsAsFile() && ! edit::otherVersionUses (project, path)) render.deleteFile();
    say ("Unfrozen, as you chose it: Kalibre had frozen it while the computer was busy.");
}

void Controller::sendTo (Id track, Id to)
{
    std::vector<Id> from { track };
    if (std::find (selectedTracks.begin(), selectedTracks.end(), track) != selectedTracks.end()) from = selectedTracks;
    apply ("Add Send", [&] (Project& p)
    {
        for (auto id : from)
        {
            const auto* t = p.track (id);
            if (t == nullptr || id == to || ! edit::canRoute (p, id, to)) continue;
            // With several, those that go there already are left as they are.
            if (from.size() > 1 && std::any_of (t->sends.begin(), t->sends.end(), [to] (const Send& s) { return s.target == to; })) continue;
            edit::addSend (p, id, to);
        }
    });
}

void Controller::refreezeMissing()
{
    for (auto& t : project.tracks)
    {
        if (! t.frozen || (! t.frozenFile.empty() && kf::File (kf::String (t.frozenFile)).existsAsFile())) continue;
        Tick end = 0;
        for (auto& c : t.clips()) end = std::max (end, c.end());
        const auto out = recordingsFolder().getNonexistentChildFile (kf::String (t.name) + " frozen", ".wav");
        kf::String error;   // filled by the engine
        const Id id = t.id;
        if (renderTrackAudio (id, {}, 0, project.tempo.secondsAt (end), 4.0, out, error))
        {
            if (auto* x = project.track (id)) x->frozenFile = out.getFullPathName().toStdString();
            syncEngine();
        }
        else say ("The track couldn't be frozen again. " + error, true);
    }
}

void Controller::consolidate (const std::set<Id>& chosen)
{
    const Track* owner = nullptr;
    int midi = 0, audio = 0;
    Tick from = std::numeric_limits<Tick>::max(), to = 0;
    std::string name;
    for (auto cid : chosen)
    {
        const Track* o = nullptr;
        const auto* c = project.clip (cid, &o);
        if (! c) continue;
        if (owner && o != owner) { say ("Choose clips on one track to consolidate.", true); return; }
        owner = o;
        (c->isMidi() ? midi : audio)++;
        if (c->start < from) { from = c->start; name = c->name; }
        to = std::max (to, c->end());
    }
    if (! owner) return;
    if (midi > 0 && audio > 0) { say ("Choose only MIDI clips or only audio clips to consolidate.", true); return; }
    if (midi > 0)
    {
        apply ("Consolidate", [&] (Project& p) { edit::consolidateClips (p, chosen); });
        return;
    }
    if (owner->frozen) { say ("Unfreeze " + kf::String (owner->name) + " to consolidate its clips.", true); return; }
    const Id tid = owner->id;
    if (name.empty()) name = owner->name;
    const auto out = recordingsFolder().getNonexistentChildFile (kf::String (name) + " consolidated", ".wav");
    double peak = 1;
    kf::String error;   // filled by the engine
    if (! engine.renderClips (project, tid, chosen, from, to, projectFolder(), out, peak, error))
    {
        say ("The clips couldn't be consolidated. " + error, true);
        return;
    }
    const double seconds = project.tempo.secondsAt (to) - project.tempo.secondsAt (from);
    const double rate = engine.sampleRate();
    Id made = 0;
    apply ("Consolidate", [&] (Project& p)
    {
        edit::removeClips (p, chosen);
        Clip c;
        c.kind = Clip::Kind::Audio;
        c.name = name;
        c.start = from;
        c.length = std::max<Tick> (1, to - from);
        c.audio.file = out.getFullPathName().toStdString();
        c.audio.sourceLength = seconds;
        c.audio.fileSampleRate = rate;
        c.audio.fileChannels = 2;
        c.audio.gainDb = 20.0 * std::log10 (peak);   // as loud as before
        made = edit::addClip (p, tid, c);
    });
    selectedClip = made;
    selectedClips = { made };
    say ("Consolidated into one clip: a new file, normalised, the clip turned down by "
         + kf::String (-20.0 * std::log10 (peak), 1) + " dB to play as before.", false, true);
}

void Controller::join (const std::set<Id>& chosen)
{
    // Each track's chosen clips, in the arrangement's order.
    std::map<Id, std::set<Id>> byTrack;
    std::vector<kf::String> problems;
    int locked = 0;
    for (auto cid : chosen)
    {
        const Track* owner = nullptr;
        const auto* cl = project.clip (cid, &owner);
        if (! cl || ! owner) continue;
        if (cl->locked || owner->locked) { ++locked; continue; }
        byTrack[owner->id].insert (cid);
    }
    struct Render { Id track; std::set<Id> clips; kf::File out; double peak = 1; Tick from = 0, to = 0; double seconds = 0; std::string name; };
    std::vector<std::set<Id>> merge;   // MIDI, or one recording's pieces
    std::vector<Render> renders;       // audio that needs a new file
    for (auto& [tid, ids] : byTrack)
    {
        if (ids.size() < 2) continue;
        const auto* track = project.track (tid);
        int midi = 0, audio = 0;
        Render r;
        r.track = tid;
        r.clips = ids;
        r.from = std::numeric_limits<Tick>::max();
        for (auto cid : ids)
        {
            const auto* cl = project.clip (cid);
            (cl->isMidi() ? midi : audio)++;
            if (cl->start < r.from) { r.from = cl->start; r.name = cl->name; }
            r.to = std::max (r.to, cl->end());
        }
        if (midi > 0 && audio > 0) { problems.push_back ("on " + kf::String (track->name) + ", a MIDI clip and an audio clip can't become one"); continue; }
        Project trial = project;
        if (midi > 0 || tools::glueAll (trial, ids) != 0) { merge.push_back (ids); continue; }
        if (track->frozen) { problems.push_back (kf::String (track->name) + " is frozen: unfreeze it to join its audio clips"); continue; }
        if (r.name.empty()) r.name = track->name;
        r.out = recordingsFolder().getNonexistentChildFile (kf::String (r.name) + " joined", ".wav");
        kf::String error;   // filled by the engine
        if (! engine.renderClips (project, tid, ids, r.from, r.to, projectFolder(), r.out, r.peak, error))
        {
            problems.push_back ("on " + kf::String (track->name) + ", the audio couldn't be written (" + error + ")");
            continue;
        }
        r.seconds = project.tempo.secondsAt (r.to) - project.tempo.secondsAt (r.from);
        renders.push_back (r);
    }
    if (merge.empty() && renders.empty())
    {
        say (! problems.empty() ? "Nothing was joined: " + kf::join (problems, "; ") + "."
             : locked > 0 ? kf::String ("Locked clips can't be joined: unlock them first.")
                          : kf::String ("Choose two or more clips on a track to join them: drag a box over them, or Shift-click each."), true);
        return;
    }
    std::set<Id> made;
    const double rate = engine.sampleRate();
    apply ("Join", [&] (Project& p)
    {
        for (auto& ids : merge)
        {
            const auto* first = p.clip (*ids.begin());
            const Id id = first && first->isMidi() ? edit::consolidateClips (p, ids) : tools::glueAll (p, ids);
            if (id != 0) made.insert (id);
        }
        for (auto& r : renders)
        {
            edit::removeClips (p, r.clips);
            Clip cl;
            cl.kind = Clip::Kind::Audio;
            cl.name = r.name;
            cl.start = r.from;
            cl.length = std::max<Tick> (1, r.to - r.from);
            cl.audio.file = r.out.getFullPathName().toStdString();
            cl.audio.sourceLength = r.seconds;
            cl.audio.fileSampleRate = rate;
            cl.audio.fileChannels = 2;
            cl.audio.gainDb = 20.0 * std::log10 (r.peak);   // as loud as before
            made.insert (edit::addClip (p, r.track, cl));
        }
    });
    selectedClips = made;
    if (! made.empty()) selectedClip = *made.begin();
    kf::String said = made.size() == 1 ? kf::String ("Joined into one clip") : "Joined into " + kf::String ((int) made.size()) + " clips, one on each track";
    said << (renders.empty() ? "." : ": the audio as a new file, sounding as before.");
    if (! problems.empty()) said << " Not joined: " << kf::join (problems, "; ") << ".";
    say (said, ! problems.empty(), true);
}

// A clip from the arrangement into a Clip Launcher's slot (0152): rendered to
// audio first, a MIDI clip through its track's plug-ins as it's heard, an
// audio clip as it plays (fades, warp), without them. Exactly as long as the clip.
void Controller::clipIntoLauncher (ClipLauncherProcessor& launcher, Id clipId, int column, int row)
{
    const Track* owner = nullptr;
    const auto* clip = project.clip (clipId, &owner);
    if (! clip || ! owner) return;
    if (owner->frozen) { say ("Unfreeze " + kf::String (owner->name) + " to put its clips in the Clip Launcher: its plug-ins are unloaded.", true); return; }
    const kf::String name (clip->name.empty() ? owner->name : clip->name);
    const auto out = recordingsFolder().getNonexistentChildFile (name + " (Clip Launcher)", ".wav");
    kf::String error;   // filled by the engine
    double gainDb = 0.0;
    bool ok = false;
    if (clip->isMidi())
        ok = renderTrackAudio (owner->id, { clipId }, project.tempo.secondsAt (clip->start), project.tempo.secondsAt (clip->end()), 0.0, out, error);
    else
    {
        double peak = 1.0;
        ok = engine.renderClips (project, owner->id, { clipId }, clip->start, clip->end(), projectFolder(), out, peak, error);
        if (ok && peak > 0.0) gainDb = kf::limit (-36.0, 12.0, 20.0 * std::log10 (peak));
    }
    if (! ok) { say (name + " couldn't be put in the Clip Launcher. " + error, true); return; }
    launcher::Slot slot;
    slot.name = name.toStdString();
    slot.file = out.getFullPathName().toStdString();
    slot.beats = kf::largest (0.25, (double) clip->length / (double) PPQ);
    slot.gainDb = gainDb;
    slot.on = launcher.grid().at (column, row).on;
    auto g = launcher.grid();
    g.at (column, row) = slot;
    launcher.perform ("Put " + name + " in the Clip Launcher", [&launcher, g] { launcher.setGrid (g); });
    say (name + (clip->isMidi() ? " rendered to audio and put" : " put") + " in the Clip Launcher. Click it to play it with the song.", false, true);
}

void Controller::bounceInPlace (const std::set<Id>& chosen)
{
    // By track: each track's clips rendered together, from the first one's start.
    std::map<Id, std::set<Id>> byTrack;
    for (auto cid : chosen)
    {
        const Track* owner = nullptr;
        if (project.clip (cid, &owner) && owner) byTrack[owner->id].insert (cid);
    }
    if (byTrack.empty()) return;
    struct Made { Id track; Tick start; double seconds; std::string file, name; double rate; };
    std::vector<Made> made;
    for (auto& [tid, clips] : byTrack)
    {
        const auto* t = project.track (tid);
        if (! t) continue;
        if (t->frozen) { say ("Unfreeze " + kf::String (t->name) + " to bounce its clips: its plug-ins are unloaded.", true); return; }
        Tick from = std::numeric_limits<Tick>::max(), to = 0;
        for (auto cid : clips) if (auto* c = project.clip (cid)) { from = std::min (from, c->start); to = std::max (to, c->end()); }
        const double start = project.tempo.secondsAt (from), end = project.tempo.secondsAt (to);
        const auto out = recordingsFolder().getNonexistentChildFile (kf::String (t->name) + " bounce", ".wav");
        kf::String error;   // filled by the engine
        if (! renderTrackAudio (tid, clips, start, end, 4.0, out, error)) { say ("The clips couldn't be bounced. " + error, true); return; }
        // Its tail kept to where it goes quiet, never shorter than the clips.
        double seconds = end - start, rate = engine.sampleRate();
        {
            if (auto r = audiofile::open (out); r)
            {
                rate = r->sampleRate;
                kf::audio::Buffer<float> b ((int) r->numChannels, (int) r->lengthInSamples);
                audiofile::read (*r, b, 0, b.getNumSamples(), 0, true, true);
                int last = 0;
                for (int i = b.getNumSamples(); --i >= 0;)
                {
                    bool loud = false;
                    for (int ch = 0; ch < b.getNumChannels(); ++ch) loud |= std::abs (b.getSample (ch, i)) > 1.0e-4f;
                    if (loud) { last = i + 1; break; }
                }
                seconds = kf::largest (seconds, (double) last / rate);
            }
        }
        made.push_back ({ tid, from, seconds, out.getFullPathName().toStdString(), t->name + " Bounce", rate });
    }
    std::set<Id> newClips;
    apply ("Bounce in Place", [&] (Project& p)
    {
        for (auto& m : made)
        {
            const auto* src = p.track (m.track);
            if (! src) continue;
            const Track source = *src;
            const Id nt = edit::addTrack (p, TrackKind::Track, m.name, m.track, source.parent);
            if (auto* t = p.track (nt))
            {
                t->volumeDb = source.volumeDb;
                t->pan = source.pan;
                t->output = source.output;
                t->sends = source.sends;
                t->colour = source.colour;
            }
            Clip c;
            c.kind = Clip::Kind::Audio;
            c.name = m.name;
            c.start = m.start;
            c.length = std::max<Tick> (1, p.tempo.tickAt (p.tempo.secondsAt (m.start) + m.seconds) - m.start);
            c.audio.file = m.file;
            c.audio.sourceLength = m.seconds;
            c.audio.fileSampleRate = m.rate;
            c.audio.fileChannels = 2;
            newClips.insert (edit::addClip (p, nt, c));
            for (auto cid : byTrack[m.track]) if (auto* x = p.clip (cid)) x->muted = true;
        }
    });
    selectedClips = newClips;
    if (! newClips.empty()) selectedClip = *newClips.begin();
    say ("Bounced to audio on a new track under each, through its plug-ins; the clips are muted, not gone.", false, true);
}

void Controller::chooseTrack (Id id, kf::ui::Modifiers mods, const std::vector<Id>& order)
{
    auto sel = selectedTracks;
    const auto at = [&order] (Id x) { return std::find (order.begin(), order.end(), x); };
    // Shift-Option-click takes it out of what's chosen.
    if (mods.isShiftDown() && mods.isAltDown())
    {
        sel.erase (std::remove (sel.begin(), sel.end(), id), sel.end());
        if (sel.empty()) { selectedTracks.clear(); sendChangeMessage(); return; }
        selectTracks (sel);
        return;
    }
    if (mods.isShiftDown() && trackAnchor != 0 && at (trackAnchor) != order.end() && at (id) != order.end())
    {
        // From the last one clicked to this one; this one last, so it takes the focus.
        const auto a = at (trackAnchor) - order.begin(), b = at (id) - order.begin();
        std::vector<Id> range;
        for (auto i = a; i != b; i += (b > a ? 1 : -1)) range.push_back (order[(size_t) i]);
        range.push_back (id);
        selectTracks (range);
        return;
    }
    trackAnchor = id;
    const auto it = std::find (sel.begin(), sel.end(), id);
    if (mods.isAltDown())
    {
        if (it != sel.end()) sel.erase (it);
        sel.push_back (id);
    }
    else if (mods.isCommandDown())
    {
        if (it != sel.end()) sel.erase (it);
        else sel.push_back (id);
        if (sel.empty()) { selectedTracks.clear(); sendChangeMessage(); return; }
    }
    else sel = { id };
    selectTracks (sel);
}

bool Controller::optionAdds (Id track)
{
    const auto mods = kf::ui::modifiersNow();
    if (! mods.isAltDown()) return false;
    // Option adds it; Shift-Option takes it out.
    chooseTrack (track, kf::ui::Modifiers (kf::ui::Modifiers::alt | (mods.isShiftDown() ? kf::ui::Modifiers::shift : 0)), {});
    return true;
}

std::vector<Id> Controller::arrangeOrder() const
{
    std::vector<Id> order;
    for (auto& t : project.tracks) if (! t.hidden && ! project.hiddenByFolder (t.id)) order.push_back (t.id);
    return order;
}

void Controller::chooseClip (Id id, kf::ui::Modifiers mods)
{
    const Track* owner = nullptr;
    const auto* clip = project.clip (id, &owner);
    if (! clip || ! owner) return;
    if (mods.isShiftDown() && mods.isAltDown())
    {
        // Shift-Option-click takes it out of what's chosen.
        selectedClips.erase (id);
        if (selectedClip == id) selectedClip = selectedClips.empty() ? 0 : *selectedClips.begin();
        viewChanged();
        return;
    }
    const Track* anchorOwner = nullptr;
    const auto* anchor = clipAnchor != 0 ? project.clip (clipAnchor, &anchorOwner) : nullptr;
    if (mods.isShiftDown() && anchor && anchorOwner)
    {
        // Every clip on the tracks from the anchor's to this one's, from the
        // earlier start to the later end: the rectangle the two make.
        const auto order = arrangeOrder();
        const auto a = std::find (order.begin(), order.end(), anchorOwner->id), b = std::find (order.begin(), order.end(), owner->id);
        if (a != order.end() && b != order.end())
        {
            const Tick from = std::min (anchor->start, clip->start), to = std::max (anchor->end(), clip->end());
            std::set<Id> range;
            for (auto i = std::min (a, b); i <= std::max (a, b); ++i)
                if (const auto* t = project.track (*i))
                    for (auto& x : t->clips())
                        if (x.start < to && x.end() > from) range.insert (x.id);
            selectedClips = range;
            selectedClip = id;
            viewChanged();
            return;
        }
    }
    clipAnchor = id;
    if (mods.isAltDown()) { selectedClips.insert (id); selectedClip = id; viewChanged(); return; }
    if (mods.isCommandDown())
    {
        if (selectedClips.count (id)) selectedClips.erase (id);
        else selectedClips.insert (id);
        viewChanged();
        return;
    }
    if (! selectedClips.count (id) || selectedClip != id) selectClip (id, clip->isMidi());
}

void Controller::newVersion (Id track)
{
    const auto* t = project.track (track);
    if (t && (int) t->versions.size() >= maxVersions)
    {
        say ("A track has four versions at most. Delete one to make another.", true);
        return;
    }
    // The copy starts with the plug-ins' settings as they are now.
    storeDeviceStates();
    int index = -1;
    apply ("New Version", [&] (Project& p) { index = edit::newVersion (p, track); });
    if (index >= 0) say ("Version " + kf::String (index + 1) + " made, with its own copy of the plug-ins. The others are kept: "
                         "choose one with the 1 to 4 buttons in the mixer, or the track's version number.");
}

void Controller::chooseVersion (const std::vector<Id>& ids, int index)
{
    std::vector<Id> changing, missing;
    for (auto id : ids)
        if (const auto* t = project.track (id); t && t->holdsClips())
        {
            if (index >= (int) t->versions.size()) missing.push_back (id);
            else if (t->activeVersion != index) changing.push_back (id);
        }
    if (! changing.empty())
    {
        // A version from before versions had their own plug-ins takes copies with today's settings.
        storeDeviceStates();
        apply ("Version " + kf::String (index + 1), [&] (Project& p) { for (auto id : changing) edit::selectVersion (p, id, index); });
    }
    if (! missing.empty())
        say (kf::String ((int) missing.size()) + (missing.size() == 1 ? " track has" : " tracks have") + " no version " + kf::String (index + 1)
             + ", so " + (missing.size() == 1 ? "it stays" : "they stay") + " as " + (missing.size() == 1 ? "it is." : "they are."));
}

Id Controller::deviceOf (const kf::audio::Processor* p) const
{
    if (p == nullptr) return 0;
    auto in = [&] (const Track& t) -> Id
    {
        for (auto& d : t.devices)
            if (auto* held = engine.deviceInstance (d.id); held != nullptr && &held->get() == p) return d.id;
        return 0;
    };
    for (auto& t : project.tracks) if (auto id = in (t)) return id;
    for (auto& t : project.cue) if (auto id = in (t)) return id;
    return in (project.master);
}

std::optional<drumkit::Kit> Controller::drumKitOn (Id track) const
{
    const auto* t = project.track (track);
    if (! t) return std::nullopt;
    for (auto& d : t->devices)
        if (d.active)
        {
            if (auto* dm = kfOf<DrumMachine> (engine.deviceInstance (d.id))) return dm->kit();
            // Drum Pads (0128): its pads that have a sound, lowest first.
            if (auto* dp = kfOf<DrumPadsProcessor> (engine.deviceInstance (d.id)))
                if (const auto pads = drumpads::sounding (dp->kit()); ! pads.empty()) return drumpads::asDrumKit (dp->kit(), pads);
        }
    return std::nullopt;
}

// The drums' pattern dragged onto the arrangement (0105): a clip of the drum grid's
// notes; on the device's own track its pattern is switched off, so it isn't heard twice.
Id Controller::dropDrumPattern (const kf::audio::Processor* from, Id track, Tick at)
{
    const Id dev = deviceOf (from);
    auto* dm = kfOf<DrumMachine> (engine.deviceInstance (dev));
    if (! dm) return 0;
    Track* owner = nullptr;
    project.device (dev, &owner);
    const auto* target = project.track (track);
    if (! target || ! target->holdsClips()) track = owner ? owner->id : 0;
    if (track == 0) return 0;
    const auto kit = dm->kit();
    Clip clip;
    clip.kind = Clip::Kind::Midi;
    clip.name = "Beat";
    clip.start = std::max<Tick> (0, at);
    clip.length = drumkit::patternLength (kit);
    clip.midi = drumkit::patternNotes (kit);
    // Its feel too: the drum grid shows the kit's swing and gate, and keeps
    // them when the beat is changed there (the UAT showed 0%, decision 0133).
    clip.drumsFeel = { kit.pattern.swing, kit.pattern.gate };
    for (auto& n : clip.midi.notes) n.id = 0;
    storeDeviceStates();
    const Project before = project;
    const bool own = owner && owner->id == track;
    if (own && kit.playsPattern)
    {
        auto off = kit;
        off.playsPattern = false;
        dm->setKit (off);
    }
    const Id made = edit::addClip (project, track, clip);
    changedDevice = own ? dev : 0;
    pluginChanged (before, "Drag the Beat to the Timeline");
    selectClip (made);
    say (own && kit.playsPattern ? "The beat is a clip on the timeline, which the drum grid opens. Kalibre Drums' own pattern is switched off, "
                                   "so it isn't heard twice: Play Pattern turns it back on."
                                 : "The beat is a clip on the timeline, which the drum grid opens.", false, true);
    return made;
}

void Controller::newSongVersion()
{
    if (project.songVersions() >= edit::maxSongVersions) { chooseSongVersion (1 - project.songVersion); return; }
    apply ("New Song Version", [] (Project& p) { edit::newSongVersion (p); });
    say ("Song version 2 made, a copy of version 1, and chosen. Change it freely: click 1 in the top bar to go back. "
         "The version not playing has its plug-ins unloaded and its settings kept.", false, true);
}

void Controller::chooseSongVersion (int index)
{
    if (index == project.songVersion) return;
    if (index >= project.songVersions()) { newSongVersion(); return; }
    if (engine.isRecording()) { say ("Stop recording before choosing another song version.", true); return; }
    const bool wasPlaying = engine.isPlaying();
    const double at = engine.position();
    if (wasPlaying) engine.stop();
    selectedClip = 0;
    selectedClips.clear();
    selectedNotes.clear();
    if (apply ("Song Version " + kf::String (index + 1), [index] (Project& p) { edit::selectSongVersion (p, index); inTodaysColours (p); }))
        say ("Song version " + kf::String (index + 1) + ". Version " + kf::String (2 - index) + "'s plug-ins are unloaded, their settings kept.", false, true);
    if (wasPlaying) { engine.locate (at); engine.play(); }
}

void Controller::deleteSongVersion (int index)
{
    if (project.songVersions() < 2) return;
    const bool playingOne = index == project.songVersion;
    if (playingOne && engine.isRecording()) { say ("Stop recording before deleting this song version.", true); return; }
    apply ("Delete Song Version " + kf::String (index + 1), [index] (Project& p) { edit::deleteSongVersion (p, index); });
    say ("Song version " + kf::String (index + 1) + " deleted" + (playingOne ? kf::String (": the other plays, as version 1.") : kf::String (".")), false, true);
}

Id Controller::newMidiClip (Id track, Tick start, Tick length)
{
    Id made = 0;
    apply ("New Clip", [&] (Project& p) { made = edit::addMidiClip (p, track, start, length); });
    if (made) selectClip (made);
    return made;
}

void Controller::deleteSelection()
{
    if (! range.empty())
    {
        const auto r = range;
        range = {};
        apply ("Clear the Range", [r] (Project& p) { tools::clearRange (p, r.tracks, r.from, r.to); });
        return;
    }
    if (! selectedNotes.empty() && selectedClip)
    {
        auto notes = selectedNotes;
        const Id c = selectedClip;
        apply ("Delete Notes", [c, notes] (Project& p) { edit::removeNotes (p, c, notes); });
        selectedNotes.clear();
        return;
    }
    if (! selectedClips.empty())
    {
        auto clips = selectedClips;
        const bool rippling = ripple;
        apply ("Delete Clips", [clips, rippling] (Project& p)
        {
            if (rippling) song::rippleRemove (p, clips);   // later clips close the gap
            else edit::removeClips (p, clips);
        });
        selectedClips.clear();
        selectedClip = 0;
        return;
    }
    deleteSelectedTracks();
}

void Controller::duplicateSelection()
{
    if (! selectedNotes.empty() && selectedClip)
    {
        const auto* c = clip();
        Tick lo = std::numeric_limits<Tick>::max(), hi = 0;
        for (auto& n : c->midi.notes)
            if (selectedNotes.count (n.id)) { lo = std::min (lo, n.start); hi = std::max (hi, n.end()); }
        const Tick span = std::max (grid, hi - lo);
        std::set<Id> made;
        const Id cid = selectedClip;
        auto notes = selectedNotes;
        apply ("Duplicate Notes", [&] (Project& p) { made = edit::duplicateNotes (p, cid, notes, span); });
        selectedNotes = made;
        sendChangeMessage();
        return;
    }
    auto clips = selectedClips;
    std::set<Id> made;
    apply ("Duplicate Clips", [&] (Project& p) { for (auto c : clips) made.insert (edit::duplicateClip (p, c)); });
    if (! made.empty()) { selectedClips = made; selectedClip = *made.begin(); }
}

void Controller::splitAtCursor()
{
    auto clips = selectedClips;
    if (clips.empty())
        for (auto& t : project.tracks)
            if (std::find (selectedTracks.begin(), selectedTracks.end(), t.id) != selectedTracks.end())
                for (auto& c : t.clips()) if (c.start < cursor && c.end() > cursor) clips.insert (c.id);
    // Each audio clip is cut at its own nearest zero crossing when that's on (decision 0054).
    std::map<Id, Edge> cuts;
    for (auto id : clips)
        if (const auto* cl = project.clip (id))
        {
            auto e = zeroEdge (*cl, cursor);
            if (e.tick <= cl->start || e.tick >= cl->end()) e = { cursor, 0 };
            cuts[id] = e;
        }
    apply ("Split", [cuts] (Project& p) { for (auto& [id, e] : cuts) edit::splitClip (p, id, e.tick, e.fine); });
}

Controller::Edge Controller::zeroEdge (const Clip& clip, Tick at) const
{
    if (! zeroCrossings || clip.isMidi()) return { at, 0 };
    // The audio as it plays (the file, or its warped render), and where `at` falls in it.
    auto audio = engine.cache.forClip (clip, project.tempo, projectFolder());
    if (! audio || audio->buffer.getNumSamples() == 0) return { at, 0 };
    const auto& tempo = project.tempo;
    const bool plain = clip.audio.warp == WarpMode::Off && ! clip.audio.reversed && std::abs (clip.audio.transpose) < 1e-6;
    const double base = (plain ? clip.audio.sourceStart : 0.0) - tempo.secondsAt (clip.start - clip.offset);
    const double rate = audio->sampleRate;
    const int want = (int) std::llround ((base + tempo.secondsAt (at)) * rate);
    // Ten milliseconds either way reaches a crossing of anything above 50 Hz.
    const int z = audiotools::nearestZeroCrossing (audio->buffer.getArrayOfReadPointers(), audio->buffer.getNumChannels(),
                                                   audio->buffer.getNumSamples(), want, (int) (rate * 0.01));
    const double song = z / rate - base;
    const Tick tick = tempo.tickAt (song);
    return { tick, song - tempo.secondsAt (tick) };
}

autocc::Found Controller::autoCcFor() const
{
    const Track* owner = nullptr;
    const auto* cl = project.clip (selectedClip, &owner);
    if (! cl || ! cl->isMidi() || ! owner) return {};
    return autocc::familyFor (*owner);
}

void Controller::autoCc()
{
    const auto found = autoCcFor();
    if (found.family == autocc::Family::None)
    {
        say ("Auto needs a track named for its instrument, such as Violins, Horns or Flute (or an instrument named so).");
        return;
    }
    const Id cid = selectedClip;
    apply ("Auto CC", [&] (Project& p) { autocc::fill (p, cid, found.family); });
    say ("Auto: CC1 (dynamics), CC11 (expression), CC7 (volume) and CC21 (vibrato) drawn as AutoCC plays "
         + kf::String (autocc::familyName (found.family)) + ", from " + kf::String (found.from).quoted() + ".", false, true);
}

void Controller::quantiseSelection()
{
    if (! selectedClip) { say ("Open a MIDI clip to quantise its notes."); return; }
    const Id c = selectedClip;
    auto notes = selectedNotes;
    const Tick g = grid;
    apply ("Quantise", [=] (Project& p) { edit::quantise (p, c, notes, g); });
}

void Controller::selectAllNotes()
{
    if (auto* c = clip())
    {
        selectedNotes.clear();
        for (auto& n : c->midi.notes) selectedNotes.insert (n.id);
        sendChangeMessage();
    }
}

//==============================================================================
void Controller::addPlugin (Id track, const kf::plugins::Description& d, std::optional<DeviceRole> as, int position)
{
    const auto ref = PluginManager::refFor (d);
    const auto role = as ? *as : engine.plugins().roleOf (d);
    if (const auto* t = project.track (track); t && t->isCue() && role != DeviceRole::AudioFx)
    {
        say ("The Cue track takes audio effects only: nothing plays into it but the master.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isLauncher() && role != DeviceRole::AudioFx)
    {
        say ("A Clip Launcher track takes audio effects only: the Clip Launcher is its instrument.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isFx() && role != DeviceRole::AudioFx)
    {
        say ("An FX track takes audio effects only: the master's sound goes through them.", true);
        return;
    }
    Id made = 0;
    apply ("Add " + d.name, [&] (Project& p) { made = edit::addDevice (p, track, ref, role, position); });
    if (made && ! engine.deviceInstance (made))
        say (d.name + " couldn't be loaded.", true);
    else if (made && role == DeviceRole::Instrument) { applyLibrarySettings (track); followSine (true, track); }   // its library's settings (0164), SINE's map (0182)
    zoneTab = ZoneTab::Devices;
    sendChangeMessage();
}

Id Controller::addPluginOnNewTrack (const kf::plugins::Description& d, const kf::String& name, const std::string& state,
                                    std::function<void (Project&, Id)> also)
{
    const auto ref = PluginManager::refFor (d);
    const auto role = engine.plugins().roleOf (d);
    const auto trackName = name.isNotEmpty() ? name : d.name;
    Id track = 0, made = 0;
    const Id after = focusTrack;
    apply ("New Track with " + trackName, [&] (Project& p)
    {
        track = edit::addTrack (p, TrackKind::Track, trackName.toStdString(), p.track (after) ? after : 0);
        made = edit::addDevice (p, track, ref, role);
        if (! state.empty())
            if (auto* dev = p.device (made)) dev->state = state;   // the engine gives it to the plug-in as it's made
        if (also) also (p, track);
    });
    if (track == 0) return 0;
    // Chosen, so loaded even when instruments load only as needed (0167): the edit above was
    // made with the track before it chosen, which left the new one waiting (Build 489).
    selectedTracks = { track };
    focusOn (track);
    if (made && ! engine.deviceInstance (made)) say (d.name + " couldn't be loaded.", true);
    else if (made && role == DeviceRole::Instrument) { applyLibrarySettings (track, true, ! also); followSine (true, track); }   // its library's settings (0164), SINE's map (0182)
    zoneTab = ZoneTab::Devices;
    sendChangeMessage();
    return track;
}

kf::File Controller::pluginFile (const kf::plugins::Description& d)
{
    const kf::File direct (d.fileOrIdentifier);
    if (kf::File::isAbsolutePath (d.fileOrIdentifier) && direct.exists()) return direct;
    // An Audio Unit is known by its codes: its bundle is looked for by name where AUs live.
    for (auto dir : { kf::File::getSpecialLocation (kf::File::userHomeDirectory).getChildFile ("Library/Audio/Plug-Ins/Components"),
                      kf::File ("/Library/Audio/Plug-Ins/Components") })
        for (auto& f : dir.findChildFiles (kf::File::findDirectories, false, "*.component"))
            if (f.getFileNameWithoutExtension().equalsIgnoreCase (d.name) || f.getFileNameWithoutExtension().equalsIgnoreCase (d.descriptiveName))
                return f;
    return {};
}

// A Lua tool's block, into the song (decision 0068): one part on the
// device's own track at the playhead; several, a new track each under it,
// named for its instrument. One undo step either way.
bool Controller::placeToolBlock (DeviceInstance& from, const ToolBlock& b)
{
    Id track = 0;
    for (auto& t : project.tracks)
        for (auto& d : t.devices)
            if (engine.deviceInstance (d.id) == &from) track = t.id;
    if (track == 0 || b.parts.empty()) return false;

    const Tick at = playhead();
    const Tick length = std::max<Tick> (PPQ / 4, (Tick) std::llround (b.beats * PPQ));
    auto clipOf = [&] (const ToolBlock::Part& part, const std::string& name)
    {
        Clip c;
        c.kind = Clip::Kind::Midi;
        c.start = at;
        c.length = length;
        c.name = name;
        for (const auto& n : part.notes)
        {
            Note note;
            note.start = (Tick) std::llround (n.start * PPQ);
            note.length = std::max<Tick> (1, (Tick) std::llround (n.length * PPQ));
            note.pitch = n.pitch;
            note.velocity = n.velocity;
            note.channel = n.channel;
            c.midi.notes.push_back (note);
        }
        edit::sortNotes (c.midi);
        return c;
    };

    Id made = 0;
    const auto label = kf::String (from.getName()) + ": " + kf::String (b.name);
    apply (label, [&] (Project& p)
    {
        if (b.parts.size() == 1) { made = edit::addClip (p, track, clipOf (b.parts.front(), b.name)); return; }
        const auto* t = p.track (track);
        const Id parent = t ? t->parent : 0;
        Id after = track;
        for (const auto& part : b.parts)
        {
            after = edit::addTrack (p, TrackKind::Track, part.name, after, parent);
            const Id c = edit::addClip (p, after, clipOf (part, b.name + " - " + part.name));
            if (made == 0) made = c;
        }
    });
    if (made == 0) return false;
    selectClip (made);
    return true;
}

void Controller::addBuiltIn (Id track, const PluginRef& ref, DeviceRole role)
{
    if (const auto* t = project.track (track); t && t->isCue() && role != DeviceRole::AudioFx)
    {
        say ("The Cue track takes audio effects only: nothing plays into it but the master.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isLauncher() && role != DeviceRole::AudioFx)
    {
        say ("A Clip Launcher track takes audio effects only: the Clip Launcher is its instrument.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isFx() && role != DeviceRole::AudioFx)
    {
        say ("An FX track takes audio effects only: the master's sound goes through them.", true);
        return;
    }
    apply ("Add " + kf::String (ref.name), [&] (Project& p) { edit::addDevice (p, track, ref, role); });
    if (role == DeviceRole::Instrument) { applyLibrarySettings (track); followSine (true, track); }   // its library's settings (0164), SINE's map (0182)
    zoneTab = ZoneTab::Devices;
    sendChangeMessage();
}

void Controller::setSplitterOutputs (Id device, int count)
{
    count = kf::limit (1, NoteSplit::maxOutputs, count);
    apply ("Note Splitter Outputs", [&] (Project& p) { if (auto* d = p.device (device)) d->midiTo.resize ((size_t) count, 0); });
}

void Controller::setSplitterTarget (Id device, int output, Id track)
{
    apply ("Note Splitter Output", [&] (Project& p)
    {
        if (auto* d = p.device (device); d && output >= 0 && output < (int) d->midiTo.size()) d->midiTo[(size_t) output] = track;
    });
}

void Controller::makeSplitterTracks (Id device)
{
    Track* owner = nullptr;
    if (! project.device (device, &owner) || ! owner) return;
    const Id own = owner->id;
    int made = 0;
    apply ("New Tracks for the Note Splitter", [&] (Project& p)
    {
        Track* o = nullptr;
        auto* d = p.device (device, &o);
        if (! d || ! o) return;
        const std::string base = o->name;
        const Id parent = o->parent;
        Id after = own;
        for (size_t k = 0; k < d->midiTo.size(); ++k)
        {
            if (p.track (d->midiTo[k])) { after = d->midiTo[k]; continue; }
            const Id t = edit::addTrack (p, TrackKind::Track, base + " " + std::to_string (k + 1), after, parent);
            if (auto* dd = p.device (device)) dd->midiTo[k] = t;
            after = t;
            ++made;
        }
    });
    if (made > 0) say ("Made " + kf::String (made) + (made == 1 ? " track" : " tracks") + " for the Note Splitter's outputs. Give each an instrument.", false, true);
}

void Controller::setDeviceActive (Id device, bool active)
{
    const auto state = active ? std::string() : engine.stateOf (device);
    // Its delay stays where it was (0086), so switching it off doesn't pull its track early.
    auto* inst = active ? nullptr : engine.deviceInstance (device);
    const int latency = inst ? inst->getLatencySamples() : 0;
    const double rate = engine.sampleRate();
    apply (active ? "Activate Plug-in" : "Deactivate Plug-in", [=] (Project& p) { edit::setDeviceActive (p, device, active, state, latency, rate); });
    if (! active) say ("Deactivated: unloaded from memory and the processor. Its settings are kept for when it's switched back on.");
}

void Controller::setChosenPluginsActive (bool active)
{
    std::vector<Id> chosen = selectedTracks;
    if (chosen.empty() && focusTrack != 0) chosen.push_back (focusTrack);
    struct Change { Id device; std::string state; int latency; };
    std::vector<Change> changes;
    for (auto id : chosen)
        if (const auto* t = project.track (id))
            for (auto& d : t->devices)
            {
                if (d.active == active || edit::isFixed (*t, d)) continue;
                auto* inst = active ? nullptr : engine.deviceInstance (d.id);
                changes.push_back ({ d.id, active ? std::string() : engine.stateOf (d.id), inst ? inst->getLatencySamples() : 0 });
            }
    if (changes.empty())
    {
        say (active ? "The chosen tracks' plug-ins are all on." : "The chosen tracks' plug-ins are all off.");
        return;
    }
    const double rate = engine.sampleRate();
    apply (active ? "Activate Plug-ins" : "Deactivate Plug-ins", [changes, active, rate] (Project& p)
    {
        for (auto& ch : changes) edit::setDeviceActive (p, ch.device, active, ch.state, ch.latency, rate);
    });
    say (kf::String ((int) changes.size()) + (changes.size() == 1 ? " plug-in " : " plug-ins ")
         + (active ? "switched on." : "switched off: unloaded, their settings kept."), false, true);
}

bool Controller::chosenHavePlugins (bool active) const
{
    std::vector<Id> chosen = selectedTracks;
    if (chosen.empty() && focusTrack != 0) chosen.push_back (focusTrack);
    for (auto id : chosen)
        if (const auto* t = project.track (id))
            for (auto& d : t->devices)
                if (d.active == active && ! edit::isFixed (*t, d)) return true;
    return false;
}

//==============================================================================
void Controller::captureMidi()
{
    auto* t = focus();
    if (! t || ! t->holdsClips()) { say ("Choose a track to put the captured MIDI on.", true); return; }
    const auto r = capture::lastPerformance (engine.shared.midiCapture.snapshot(), project.tempo, cursor);
    if (r.notes.empty()) { say ("There's nothing played to capture yet."); return; }
    Clip c;
    c.kind = Clip::Kind::Midi;
    c.name = t->name + " Capture";
    c.start = r.start;
    c.length = r.length;
    c.midi.notes = r.notes;
    c.midi.events = r.events;
    if (t->mpe) mpe::gatherExpression (c.midi);
    Id made = 0;
    const Id tid = t->id;
    apply ("Capture MIDI", [&] (Project& p) { made = edit::addClip (p, tid, c); });
    captured = { made, captured.count + 1 };
    selectClip (made);
    say ("Captured " + kf::String ((int) r.notes.size()) + " notes" + (r.wasPlaying ? " where they were played." : " at the cursor."), false, true);
}

void Controller::captureAudio (double seconds)
{
    auto* t = focus();
    auto* s = t ? engine.source (t->id) : nullptr;
    if (! s || ! t->holdsClips()) return;
    const auto audio = s->recentInput (seconds);
    if (audio.getNumSamples() == 0 || audio.getMagnitude (0, audio.getNumSamples()) < 1.0e-4f)
    {
        say ("Nothing has come in on this track's input. Arm it or turn its monitoring on, and Kalibre keeps the last minute.");
        return;
    }
    // Trim silence at the front.
    int first = 0;
    while (first < audio.getNumSamples() && std::abs (audio.getSample (0, first)) < 1.0e-3f && std::abs (audio.getSample (1, first)) < 1.0e-3f) ++first;
    const auto f = recordingsFolder().getNonexistentChildFile (kf::String (t->name) + " Capture", ".wav");
    auto w = audiofile::floatWav (f, engine.sampleRate(), 2);   // decision 0079
    if (! w) { say ("The captured audio couldn't be saved.", true); return; }
    audiofile::write (*w, audio, first, audio.getNumSamples() - first);
    w.reset();
    importFile (f, t->id, cursor);
    say ("Captured the last " + kf::String ((audio.getNumSamples() - first) / engine.sampleRate(), 1) + " seconds at the cursor.", false, true);
}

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

//==============================================================================
Tick Controller::snapTick (Tick t) const
{
    if (! snap || grid <= 0) return t;
    const int bar = project.tempo.barAt (t);
    const Tick start = project.tempo.barStart (bar);
    return start + (Tick) std::llround ((double) (t - start) / (double) grid) * grid;
}

Tick Controller::arrangeSnap (Tick t) const
{
    if (! snap || arrangeGrid <= 0) return t;
    const int bar = project.tempo.barAt (t);
    const Tick start = project.tempo.barStart (bar);
    return start + (Tick) std::llround ((double) (t - start) / (double) arrangeGrid) * arrangeGrid;
}

Tick Controller::snapDown (Tick t) const
{
    if (! snap || grid <= 0) return t;
    const int bar = project.tempo.barAt (t);
    const Tick start = project.tempo.barStart (bar);
    return start + ((t - start) / grid) * grid;
}

//==============================================================================
kf::File Controller::scriptsFolder() const
{
    auto f = kf::folders::support().getChildFile ("Scripts");
    f.createDirectory();
    return f;
}

void Controller::runScript (const kf::File& f)
{
    kf::String said;
    if (! runScriptCode (f.loadFileAsString(), f.getFileNameWithoutExtension(), said)) { say (f.getFileNameWithoutExtension() + ": " + said, true); return; }
    if (said.isNotEmpty()) say (said);
}

// A script's text run as one undo step named `name`: false (and why, in `said`)
// when it failed; what it printed in `said` when it ran (0019, and agents, 0099).
bool Controller::runScriptCode (const kf::String& code, const kf::String& name, kf::String& said)
{
    script::Context ctx;
    ctx.selectedTracks = selectedTracks;
    ctx.selectedClip = selectedClip;
    ctx.selectedNotes = selectedNotes;
    ctx.cursor = cursor;
    ctx.playhead = playhead();
    ctx.message = [this] (const std::string& m) { say (kf::String (m)); };
    ctx.action = [this] (const std::string& a)
    {
        if (a == "play") { play(); return true; }
        if (a == "stop") { stop(); return true; }
        if (a == "record") { record(); return true; }
        return false;
    };
    storeDeviceStates();
    Project before = project;
    const auto r = script::run (project, code.toStdString(), name.toStdString(), ctx);
    if (! r.ok) { said = kf::String (r.error); return false; }
    if (edit::overTrackLimit (project) && project.tracks.size() > before.tracks.size())
    {
        project = std::move (before);
        refuseTooManyTracks();
        sendChangeMessage();
        said = "It would make more than " + kf::String (edit::maxTracks) + " tracks.";
        return false;
    }
    selectedClip = r.after.selectedClip;
    selectedNotes = r.after.selectedNotes;
    if (r.changed)
    {
        history.push (before, name.toStdString());
        dirty = true;
        syncEngine();
    }
    said = kf::String (r.printed).trim();
    sendChangeMessage();
    return true;
}

//==============================================================================
// The song as saved: with how long it has been worked on so far.
const Project& Controller::stampedForSaving()
{
    project.workSeconds = workClock.active;
    return project;
}

void Controller::beginWorkClock()
{
    workClock.begin (project.workSeconds, kf::time::msCounterHiRes() / 1000.0);
    activity = false;
}

void Controller::tickWorkClock (double now)
{
    // A note played on a MIDI keyboard counts as much as a click.
    const auto heard = engine.notesPlayedIn.load();
    if (heard != midiHeard) { midiHeard = heard; activity = true; }
    workClock.tick (now, activity, engine.isPlaying(), engine.isRecording());
    activity = false;
}

void Controller::timerCallback()
{
    tickWorkClock (kf::time::msCounterHiRes() / 1000.0);
    if (reaperScripts) reaperScripts->sync();   // MIDI Production Center's loader while there's one (0093)
    watchRecording();
    watchBroken();
    // Every three minutes, while not recording.
    const auto now = kf::time::msCounter();
    if (now - lastAutosave > 180000 && ! wasRecording)
    {
        lastAutosave = now;
        autosave();
    }
    // A backup every 15 minutes, while it has changed (decision 0073).
    if (lastBackup == 0) lastBackup = now;
    if (now - lastBackup > (std::uint32_t) backupMinutes * 60000 && ! wasRecording)
    {
        lastBackup = now;
        if (dirty) backup();
    }
    // SINE's map follows an instrument changed in its window (0182).
    if (now - lastSineCheck > 2000 && ! wasRecording)
    {
        lastSineCheck = now;
        followSine (false);
    }
    // Follow playback: the cursor stays where Play started; the view follows the playhead.
    static bool lastPlaying = false;
    const bool playing = engine.isPlaying();
    adaptiveTick();
    if (playing != lastPlaying)
    {
        lastPlaying = playing;
        activity = true;
        if (! playing && wasRecording) finishRecording();
        // Freezing as needed (0167): after a playback that came near the limit.
        if (! playing && adaptiveFreezing && busiestLoad > 0.75 && ! wasRecording) freezeWhatsHeaviest();
        if (! playing) { busiestLoad = 0; trackPeakLoad.clear(); }
        if (onTransportChanged) onTransportChanged();
    }
}

} // namespace kal
