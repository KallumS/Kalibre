// Controller: The song's files: new, open, save, autosave and backups, the plug-ins' settings kept with them, and imports and exports. (Out of Controller.cpp, 0220.)
#include "ProjectTools.h"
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
#include "Version.h"

namespace kal
{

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
    logActivity (activity::Kind::New, "A new song, in Kalibre " + kf::String (KALIBRE_VERSION_AND_BUILD));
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
    unsavedName = "Untitled " + kf::Time::now().formatted ("%Y-%m-%d %H.%M.%S") + " " + kf::String (songsOpened);
    inTodaysColours (project);
    engine.locate (0);   // or the playhead stayed where the song before was left
    if (auto* f = engine.fader (project.master.id)) f->resetLoudness = true;
}

kf::File Controller::projectFolder() const
{
    return hasPlace() ? file.getParentDirectory()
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
    o["randomTrackNames"] = randomTrackNames;
    o["tallerChosenTrack"] = tallerChosenTrack;
    o["predictiveMidi"] = predictiveMidi;
    o["trackHeaderWidth"] = trackHeaderWidth;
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

kf::File Controller::autosaveFolder() { return kf::folders::support().getChildFile ("Autosave"); }

kf::File Controller::autosaveFile() const
{
    const auto folder = autosaveFolder();
    folder.createDirectory();
    // Two songs of one name were each other's autosave (0246): where the song is tells them apart.
    const auto name = file == kf::File() ? unsavedName
                                         : file.getFileNameWithoutExtension() + " " + kf::String::toHexString ((long long) file.getFullPathName().hashCode64());
    return folder.getChildFile (name + ".kalibre");
}

namespace
{
// Beside an autosave: the song it's of, by its path. None beside one never saved.
kf::File songOf (const kf::File& autosave) { return autosave.withFileExtension ("song"); }
constexpr const char* neverSaved = "Untitled 2???-??-?? *.kalibre";
constexpr size_t neverSavedKept = 12;
} // namespace

void Controller::autosave()
{
    if (! dirty || project.tracks.empty()) return;
    storeDeviceStates();
    const auto f = autosaveFile();
    if ((file != kf::File() && ! songOf (f).replaceWithText (file.getFullPathName(), false, false, nullptr))
        || ! f.replaceWithText (kf::String (file::save (stampedForSaving()))))
    {
        say ("The autosave couldn't be written to " + f.getParentDirectory().getFullPathName() + ". Save the project now and check the available disk space.", true);
        return;
    }
    // Songs never saved have one each: the oldest go.
    auto old = autosaveFolder().findChildFiles (kf::File::findFiles, false, neverSaved);
    std::sort (old.begin(), old.end(), [] (const kf::File& a, const kf::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    for (size_t i = neverSavedKept; i < old.size(); ++i) old[i].deleteFile();
}

std::vector<Controller::Autosaved> Controller::autosaves()
{
    std::vector<Autosaved> out;
    for (auto& f : autosaveFolder().findChildFiles (kf::File::findFiles | kf::File::ignoreHiddenFiles, false, "*.kalibre"))
    {
        Autosaved a { f, {}, kf::Time (f.getLastModificationTime()), f.getFileNameWithoutExtension() };
        if (const auto path = songOf (f).loadFileAsString().trim(); kf::File::isAbsolutePath (path)) { a.song = kf::File (path); a.name = a.song.getFileNameWithoutExtension(); }
        else if (a.name.startsWith ("Untitled ")) a.name = "Untitled";
        out.push_back (std::move (a));
    }
    std::sort (out.begin(), out.end(), [] (const Autosaved& a, const Autosaved& b) { return a.when > b.when; });
    return out;
}

std::optional<Controller::Autosaved> Controller::unsavedSince (kf::Time then)
{
    for (auto& a : autosaves())
        if (a.when > then && ! (a.song.existsAsFile() && a.song.getLastModificationTime() >= a.copy.getLastModificationTime())) return a;
    return std::nullopt;
}

bool Controller::openAutosave (const Autosaved& a)
{
    if (! open (a.copy)) return false;
    // It's that song as it was: saved where the song is, not over the autosave.
    file = a.song;
    if (file == kf::File()) unsavedName = a.copy.getFileNameWithoutExtension();
    findBesideSong();
    dirty = true;
    syncEngine();
    const auto missing = missingFiles().size();
    say ("Opened the autosave from " + a.when.toString (true, true, false) + ". Save to keep it."
         + (missing == 0 ? kf::String() : " " + kf::String ((int) missing) + (missing == 1 ? " audio file is" : " audio files are") + " missing: File > Relink Missing Files finds them in a folder."), missing > 0);
    sendChangeMessage();
    return true;
}

kf::File Controller::backupsFolder() const
{
    if (hasPlace()) return file.getParentDirectory().getChildFile ("Backups");
    const auto root = backupsRoot != kf::File() ? backupsRoot : scriptsFolder().getParentDirectory().getChildFile ("Backups");
    return root.getChildFile ("Untitled");
}

std::vector<kf::File> Controller::backups() const
{
    const auto stem = hasPlace() ? file.getFileNameWithoutExtension() : kf::String ("Untitled");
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
    const auto stem = hasPlace() ? file.getFileNameWithoutExtension() : kf::String ("Untitled");
    // Named by when it was made, so they sort by name; never two the same.
    auto when = kf::Time::now();
    auto nameAt = [&] (kf::Time t) { return folder.getChildFile (stem + " " + t.formatted ("%Y-%m-%d %H.%M.%S.") + kf::String (t.getMilliseconds()).paddedLeft ('0', 3) + ".kalibre"); };
    while (nameAt (when).exists()) when += 1;   // a millisecond
    const auto f = nameAt (when);
    if (! f.replaceWithText (text))
    {
        say ("The backup couldn't be written to " + folder.getFullPathName() + ". Check the available disk space.", true);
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
    findBesideSong();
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
    if (! f.existsAsFile()) { say (f.getFileName() + " couldn't be found. It may have been moved, or be on a drive that isn't connected.", true); return false; }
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
    findBesideSong();
    dirty = false;
    activityLog.clear();
    logActivity (activity::Kind::Open, "Opened " + f.getFileNameWithoutExtension() + " in Kalibre " + kf::String (KALIBRE_VERSION_AND_BUILD));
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
    const auto nameBefore = std::exchange (project.name, file.getFileNameWithoutExtension().toStdString());
    if (! file.replaceWithText (kf::String (file::save (stampedForSaving()))))
    {
        project.name = nameBefore;
        say ("The project couldn't be saved. Check the folder's permissions.", true);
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
            log.replaceWithText (kf::String (activity::heading (file.getFileNameWithoutExtension().toStdString(), KALIBRE_VERSION_AND_BUILD,
                                                            ("UTC" + [] { const auto o = kf::Time::now().getUTCOffsetString (true); return o == "Z" ? kf::String ("+00:00") : o; }()).toStdString())));
        if (! log.appendText (kf::String (activityLog.take())))
            say ("Saved " + file.getFileNameWithoutExtension() + ". Its activity log couldn't be written.", true, false, false);
    }
    else activityLog.clear();
    say ("Saved " + file.getFileNameWithoutExtension() + ".", false, false, false);
    return true;
}

bool Controller::saveAs (const kf::File& f)
{
    const auto was = file;
    const auto unsaved = was == kf::File() ? autosaveFile() : kf::File();
    const auto folder = projectFolder();
    const auto to = f.withFileExtension (".kalibre");
    // Files kept beside the song (Collect All Files) stay where they are: found there from its
    // new folder, in what Undo brings back too (0246).
    const bool elsewhere = to.getParentDirectory() != folder;
    const auto fromHere = [&folder] (Project& p)
    {
        std::map<std::string, std::string> moved;
        for (auto& path : projecttools::referencedFiles (p))
            if (! kf::File::isAbsolutePath (path))
                if (const auto there = folder.getChildFile (kf::String (path)); there.existsAsFile()) moved[path] = there.getFullPathName().toStdString();
        if (! moved.empty()) projecttools::replaceFiles (p, moved);
    };
    const Project before = project;   // it's this again if it can't be saved there (0248)
    if (elsewhere) fromHere (project);
    // The log so far goes with the song to its new name.
    const auto logBefore = activityLogFile();
    file = to;
    const auto after = activityLogFile();
    const bool logged = keepActivityLog && logBefore.existsAsFile() && logBefore != after && ! after.existsAsFile() && logBefore.copyFileTo (after);
    if (! save())
    {
        file = was;   // it's still the song it was (0246)
        project = before;
        if (logged) after.deleteFile();
        return false;
    }
    if (elsewhere) history.amend (project, fromHere);
    if (unsaved != kf::File()) unsaved.deleteFile();   // saved now, under its name
    return true;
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
    if (! owner || audio.getNumSamples() == 0 || rate <= 0) { say ("The sound couldn't be printed: its device wasn't found.", true); return false; }
    const kf::String name = kf::String (owner->name) + " " + deviceName;
    const auto file = recordingsFolder().getNonexistentChildFile (kf::File::createLegalFileName (name), ".wav");
    file.getParentDirectory().createDirectory();
    {
        auto writer = audiofile::floatWav (file, rate, audio.getNumChannels());
        if (! writer || ! audiofile::writeWhole (*writer, audio, 0, audio.getNumSamples()))
        {
            if (writer) { writer.reset(); file.deleteFile(); }
            say ("The printed sound couldn't be written. Check the available disk space.", true);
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

bool Controller::openMidiFile (const kf::File& f)
{
    {
        kf::FileInputStream in (f);
        kf::midi::MidiFile mf;
        if (! in.openedOk() || ! mf.readFrom (in)) { say ("The MIDI file couldn't be read.", true); return false; }
    }
    newProject();
    // Its first part goes on the new song's own track, called by the file's name unless it has several.
    if (! importFile (f, 0, 0, [this, &f] (Project& p)
        {
            if (auto* t = p.track (focusTrack)) t->name = f.getFileNameWithoutExtension().toStdString();
            return focusTrack;
        })) return false;
    say ("Opened " + f.getFileName() + " as a new song (save it to keep it).");
    sendChangeMessage();
    return true;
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
        if (! in.openedOk() || ! mf.readFrom (in)) { say ("The MIDI file couldn't be read.", true); return false; }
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
    if (! AudioCache::describe (f, seconds, sr, channels)) { say ("The file format isn't supported.", true); return false; }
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
        if (! audiofile::convertToFloatWav (f, copy)) { say ("Couldn't copy " + f.getFileName() + " to the project's Audio folder.", true); return false; }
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
    if (splitAtTransients) say (pieces < 2 ? kf::String ("No transients found. Imported as one clip.")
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
    if (options.metadata.title.empty() && hasPlace()) options.metadata.title = file.getFileNameWithoutExtension().toStdString();
    storeDeviceStates();
    kf::String error;   // filled by the engine
    bool ok = true;
    // How far it's got, said as it goes (the UAT): over every file, for stems.
    int files = 1, file = 0;
    int silent = 0;
    std::vector<kf::String> fromBefore, failed;   // stems of an earlier export left where they are, and tracks that weren't made (0248)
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
        // A file per track, each soloed in turn; none for one with nothing to play, which was a file
        // of silence (0221).
        std::vector<kf::String> names;
        options.unlessSilent = true;
        for (auto& t : project.tracks)
        {
            if (t.isFolder() && ! project.childrenOf (t.id).empty()) continue;
            Project copy = project;
            for (auto& x : copy.tracks) x.solo = x.id == t.id;
            // Two tracks of one name are two files.
            const auto plain = kf::String (t.name).replaceCharacters ("/\\:", "---");
            auto name = plain;
            for (int n = 2; kf::contains (names, name.toLowerCase()); ++n) name = plain + " " + kf::String (n);
            names.push_back (name.toLowerCase());
            const auto out = f.getParentDirectory().getChildFile (f.getFileNameWithoutExtension() + " - " + name + f.getFileExtension());
            const bool rendered = engine.render (copy, projectFolder(), out, options, progress, error);
            ok = rendered && ok;
            if (! rendered) failed.push_back (kf::String (t.name));
            else if (engine.lastExportSilent)
            {
                ++silent;
                if (out.existsAsFile()) fromBefore.push_back (out.getFileName());
            }
            ++file;
        }
    }
    syncEngine();
    // Made at the interface's rate; said when that isn't the song's own (0221).
    const auto rateSaid = [this]
    {
        const double at = engine.lastExportRate;
        if (at <= 0 || project.sampleRate <= 0 || std::abs (at - project.sampleRate) < 0.5) return kf::String();
        return " It's at " + ui::kiloHertz (at) + ", the audio device's rate; the song's own is " + ui::kiloHertz (project.sampleRate) + ".";
    }();
    // Two channels made of a surround mix's every speaker (0228).
    const kf::String foldedSaid = ok && engine.lastExportFolded ? " An MP3 has two channels: the surround mix is folded down to stereo." : "";
    // Whole numbers stop at full scale: what went past it was cut off (the UAT, decision 0133).
    const bool clips = ok && ! stems && ! (options.loudnessTarget < 0) && engine.lastExportWhole && engine.lastExportPeak > 1.0f;
    const kf::String stemsSaid = fromBefore.empty() ? kf::String()
        : " " + kf::String (projecttools::named (fromBefore)) + (fromBefore.size() == 1 ? " is" : " are") + " from an earlier export.";
    exportSaid = { clips ? (double) kf::audio::gainToDecibels (engine.lastExportPeak) : 0.0, foldedSaid, ok ? rateSaid : kf::String(), stemsSaid };
    heldUnderPeaks = ok && options.loudnessTarget < 0 && ! stems && engine.lastExportLoudness < options.loudnessTarget - 0.2;
    if (ok && options.loudnessTarget < 0 && ! stems)
        say ("Exported " + f.getFileName() + " at " + kf::String (engine.lastExportLoudness, 1) + " LUFS"
             + (engine.lastExportLoudness > options.loudnessTarget + 0.2 || engine.lastExportLoudness < options.loudnessTarget - 0.2
                    ? " (held back to keep peaks under " + ui::number (options.truePeakCeiling, 0) + " dBTP)." : ".") + foldedSaid + rateSaid);
    else if (clips)
        say ("Exported " + f.getFileName() + ", but it clips: its peak is "
             + ui::number (kf::audio::gainToDecibels (engine.lastExportPeak), 1)
             + " dB over full scale. Lower the master or export at 32-bit float." + foldedSaid + rateSaid, true);
    else if (ok)
        say (kf::String (stems ? "Exported every track to " + f.getParentDirectory().getFileName() + "." : "Exported " + f.getFileName() + ".")
             + (stems && silent > 0 ? " " + kf::String (silent) + (silent == 1 ? " was empty and not exported." : " were empty and not exported.") : kf::String()) + stemsSaid + foldedSaid + rateSaid);
    else if (stems && ! failed.empty()) say (kf::String (projecttools::named (failed)) + " couldn't be exported. " + error + stemsSaid, true);
    else say ("The export didn't finish. " + error, true);
    return ok;
}

} // namespace kal
