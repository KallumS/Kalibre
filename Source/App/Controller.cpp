#include "KontaktLoad.h"
#include "PatchSources.h"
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
    engine.cache.onReady = [this] { syncEngine(); if (findingScale) findScale(); sendChangeMessage(); };
    listening.onDone = [this] { heardMore(); };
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
        if (has ("randomTrackNames")) randomTrackNames = kf::json::toBool (get ("randomTrackNames"));
        if (has ("tallerChosenTrack")) tallerChosenTrack = kf::json::toBool (get ("tallerChosenTrack"));
        if (has ("trackHeaderWidth"))
            if (const int w = kf::json::toInt (get ("trackHeaderWidth")); w > 0) trackHeaderWidth = kf::limit (narrowestHeaders, widestHeaders, w);
        if (has ("predictiveMidi")) predictiveMidi = kf::json::toBool (get ("predictiveMidi"));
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
        say ("Choose a MIDI clip in the arrangement first.", true);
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
    listening.onDone = nullptr;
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
    std::vector<Id> emptyKontakts, emptySines;
    if (park != parked)
    {
        bool newlyParked = false;
        for (auto id : park) newlyParked = newlyParked || ! parked.count (id);
        if (newlyParked) storeDeviceStates();
        // Kontakts and SINEs that waited with no instrument, loaded now: given the one their track's named after (0240, 0241).
        for (auto id : parked)
            if (const auto* t = park.count (id) == 0 ? project.track (id) : nullptr)
                for (auto& d : t->devices)
                {
                    if (d.active && kontakt::isEmptyKontakt (d)) emptyKontakts.push_back (d.id);
                    if (d.active && patchsources::isEmptySine (d)) emptySines.push_back (d.id);
                }
        parked = park;
        if (! emptySines.empty()) patchsources::sineByName (*this, project, emptySines).give (project);   // before they load
    }
    if (parked.empty()) engine.sync (project, focusTrack, projectFolder());
    else engine.sync (syncCopy(), focusTrack, projectFolder());
    kontakt::loadByTrackName (*this, emptyKontakts, false);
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
             + ". It stays silent until reloaded. Its last kept settings are restored.";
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
    if (failed.isNotEmpty()) say (failed + " couldn't be reloaded. See Help > Show Crash Reports.", true);
    else say (loaded == 1 ? "Loaded again with its last kept settings." : "Loaded " + kf::String (loaded) + " plug-ins again with their last kept settings.");
}

void Controller::setStepInput (bool on)
{
    stepInput = on;
    stepper.reset();
    engine.stepInputOn = on;
    engine.onStepKey = [this] (int pitch, int velocity, bool down) { stepKey (pitch, velocity, down); };
    if (on) sayStepInput();
    else say ("Step input off.");
    sendChangeMessage();
}

void Controller::sayStepInput()
{
    say ("Step input on. Hold notes on a MIDI keyboard and press 1 to 8 for the length (1 = 1/128, 4 = 1/16, 6 = 1/4, 8 = 1/1). "
         "9 then a number: dotted. 0 then a number: triplet. - for a rest. Length: " + kf::String (stepper.lengthName()) + ".");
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
    say ("Rest. Step input: now " + kf::String (stepper.lengthName()) + ". Press - for another rest.");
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
    if (made.empty()) { say ("Choose a track for step input.", true); return; }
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
    if (n == 0) say (kf::String ("No ") + names[(int) what] + " in this clip.");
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
    if (tracks == 0) { say ("No chords to explode."); return; }
    selectedClip = 0;
    selectedClips.clear();
    selectedNotes.clear();
    if (! first.empty()) focusOn (first.front());
    say ("Exploded the chords into " + kf::String (tracks) + " tracks, one voice each.", false, true);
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
    if (pm.scanning()) { say ("A scan is already running."); return; }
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
        say ("A track has four versions at most. Delete one to add another.", true);
        return;
    }
    // The copy starts with the plug-ins' settings as they are now.
    storeDeviceStates();
    int index = -1;
    apply ("New Version", [&] (Project& p) { index = edit::newVersion (p, track); });
    if (index >= 0) say ("Version " + kf::String (index + 1) + " added, with its own copy of the plug-ins. "
                         "Switch versions with buttons 1 to 4 in the mixer or the track's version number.");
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
    say (own && kit.playsPattern ? "Beat added to the timeline. Kalibre Drums' own pattern is off to avoid doubling. "
                                   "Play Pattern turns it back on."
                                 : "Beat added to the timeline.", false, true);
    return made;
}

void Controller::newSongVersion()
{
    if (project.songVersions() >= edit::maxSongVersions) { chooseSongVersion (1 - project.songVersion); return; }
    apply ("New Song Version", [] (Project& p) { edit::newSongVersion (p); });
    say ("Song version 2 added, a copy of version 1. Click 1 in the top bar to return to version 1. "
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
        say ("Song version " + kf::String (index + 1) + ". Version " + kf::String (2 - index) + "'s plug-ins are unloaded with their settings kept.", false, true);
    if (wasPlaying) { engine.locate (at); engine.play(); }
}

void Controller::deleteSongVersion (int index)
{
    if (project.songVersions() < 2) return;
    const bool playingOne = index == project.songVersion;
    if (playingOne && engine.isRecording()) { say ("Stop recording before deleting this song version.", true); return; }
    apply ("Delete Song Version " + kf::String (index + 1), [index] (Project& p) { edit::deleteSongVersion (p, index); });
    say ("Song version " + kf::String (index + 1) + " deleted" + (playingOne ? kf::String (". The other is now version 1.") : kf::String (".")), false, true);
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
        say ("Auto needs a track or instrument named after an instrument, such as Violins, Horns or Flute.");
        return;
    }
    const Id cid = selectedClip;
    apply ("Auto CC", [&] (Project& p) { autocc::fill (p, cid, found.family); });
    say ("Auto: CC1 (dynamics), CC11 (expression), CC7 (volume) and CC21 (vibrato) drawn as AutoCC plays "
         + kf::String (autocc::familyName (found.family)) + ", from " + kf::String (found.from).quoted() + ".", false, true);
}

void Controller::quantiseSelection()
{
    if (! selectedClip) { say ("Open a MIDI clip to quantise."); return; }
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
        say ("The Cue track takes audio effects only.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isLauncher() && role != DeviceRole::AudioFx)
    {
        say ("A Clip Launcher track takes audio effects only.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isFx() && role != DeviceRole::AudioFx)
    {
        say ("An FX track takes audio effects only.", true);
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

    const Tick at = b.onBar ? project.tempo.barStart (project.tempo.barAt (playhead())) : playhead();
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
        say ("The Cue track takes audio effects only.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isLauncher() && role != DeviceRole::AudioFx)
    {
        say ("A Clip Launcher track takes audio effects only.", true);
        return;
    }
    if (const auto* t = project.track (track); t && t->isFx() && role != DeviceRole::AudioFx)
    {
        say ("An FX track takes audio effects only.", true);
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
    if (made > 0) say ("Made " + kf::String (made) + (made == 1 ? " track" : " tracks") + " for the Note Splitter's outputs. Add an instrument to each.", false, true);
}

void Controller::setDeviceActive (Id device, bool active)
{
    const auto state = active ? std::string() : engine.stateOf (device);
    // Its delay stays where it was (0086), so switching it off doesn't pull its track early.
    auto* inst = active ? nullptr : engine.deviceInstance (device);
    const int latency = inst ? inst->getLatencySamples() : 0;
    const double rate = engine.sampleRate();
    const auto* d = project.device (device);
    const bool empty = active && d != nullptr && ! d->active && kontakt::isEmptyKontakt (*d);
    const auto sines = active && d != nullptr && ! d->active ? patchsources::sineByName (*this, project, { device }) : patchsources::SineByName();   // 0241
    apply (active ? "Activate Plug-in" : "Deactivate Plug-in", [=] (Project& p)
    {
        edit::setDeviceActive (p, device, active, state, latency, rate);
        sines.give (p);
    });
    if (! active) say ("Plug-in unloaded. Its settings are kept.");
    else if (const auto said = sines.said(); said.isNotEmpty()) say (said, sines.states.empty());
    if (empty) kontakt::loadByTrackName (*this, { device });   // 0240
}

void Controller::setChosenPluginsActive (bool active)
{
    std::vector<Id> chosen = selectedTracks;
    if (chosen.empty() && focusTrack != 0) chosen.push_back (focusTrack);
    struct Change { Id device; std::string state; int latency; };
    std::vector<Change> changes;
    std::vector<Id> emptyKontakts;   // to be given their instruments (0240)
    for (auto id : chosen)
        if (const auto* t = project.track (id))
            for (auto& d : t->devices)
            {
                if (d.active == active || edit::isFixed (*t, d)) continue;
                if (active && kontakt::isEmptyKontakt (d)) emptyKontakts.push_back (d.id);
                auto* inst = active ? nullptr : engine.deviceInstance (d.id);
                changes.push_back ({ d.id, active ? std::string() : engine.stateOf (d.id), inst ? inst->getLatencySamples() : 0 });
            }
    if (changes.empty())
    {
        say (active ? "Plug-ins on the chosen tracks turned on." : "Plug-ins on the chosen tracks turned off.");
        return;
    }
    const double rate = engine.sampleRate();
    std::vector<Id> changed;
    if (active) for (auto& ch : changes) changed.push_back (ch.device);
    const auto sines = patchsources::sineByName (*this, project, changed);   // 0241
    apply (active ? "Activate Plug-ins" : "Deactivate Plug-ins", [changes, active, rate, sines] (Project& p)
    {
        for (auto& ch : changes) edit::setDeviceActive (p, ch.device, active, ch.state, ch.latency, rate);
        sines.give (p);
    });
    say (kf::String ((int) changes.size()) + (changes.size() == 1 ? " plug-in " : " plug-ins ")
         + (active ? "switched on." : "switched off: unloaded, their settings kept.")
         + (sines.said().isEmpty() ? kf::String() : " " + sines.said()), false, true);
    kontakt::loadByTrackName (*this, emptyKontakts);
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
    if (! t || ! t->holdsClips()) { say ("Choose a track for the captured MIDI.", true); return; }
    // Each was kept with where the song was as it came, and is put where the song was heard (0228).
    const auto r = capture::lastPerformance (capture::whereHeard (engine.shared.midiCapture.snapshot(), project.tempo, engine.heardLateSeconds()), project.tempo, cursor);
    if (r.notes.empty()) { say ("Nothing to capture."); return; }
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
        say ("No input to capture. Arm the track or turn on its monitoring to keep the last minute.");
        return;
    }
    // Trim silence at the front.
    int first = 0;
    while (first < audio.getNumSamples() && std::abs (audio.getSample (0, first)) < 1.0e-3f && std::abs (audio.getSample (1, first)) < 1.0e-3f) ++first;
    const auto f = recordingsFolder().getNonexistentChildFile (kf::String (t->name) + " Capture", ".wav");
    auto w = audiofile::floatWav (f, engine.sampleRate(), 2);   // decision 0079
    if (! w) { say ("The captured audio couldn't be saved.", true); return; }
    if (! audiofile::writeWhole (*w, audio, first, audio.getNumSamples() - first))
    {
        w.reset();
        f.deleteFile();   // the sound is still kept: Capture can be asked again
        say ("The captured audio couldn't be saved. Check the available disk space and try again.", true);
        return;
    }
    w.reset();
    importFile (f, t->id, cursor);
    say ("Captured the last " + kf::String ((audio.getNumSamples() - first) / engine.sampleRate(), 1) + " seconds at the cursor.", false, true);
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
