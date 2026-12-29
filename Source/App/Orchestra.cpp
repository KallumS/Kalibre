// More of the Controller: ideas from the orchestral DAW (docs/research/ORCHESTRAL-DAW.md), each
// its own decision (0157-0168): small note tools, the harmony lane, runs, track
// presets, Tidy by Name, the library database, the export queue, Half Time and
// Quick Sample Record, loading and freezing as needed.

#include "Maths.h"
#include "Controller.h"
#include "OwnTypes.h"
#include "Players.h"

#include "AudioFiles.h"
#include "AudioTools.h"
#include "ProjectFile.h"
#include "ContextQuantise.h"
#include "NoteTools.h"
#include "PlayedChords.h"
#include "Runs.h"
#include "Theme.h"
#include "TrackPresets.h"

namespace kal
{

namespace
{
kf::String joinNames (const std::vector<kf::String>& names)
{
    if (names.size() <= 1) return kf::join (names, "");
    return kf::join (std::vector<kf::String> (names.begin(), names.end() - 1), ", ") + " and " + names.back();
}
} // namespace

//==============================================================================
// Who doubles the note pointed at (0157).
void Controller::hover (Id clip, Id note)
{
    const bool same = clip == hoveredClip && note == hoveredNote;
    hoveredClip = clip;
    hoveredNote = note;
    if (same) return;
    const bool had = ! doubling.empty();
    doubling.clear();
    const Track* owner = nullptr;
    const auto* c = note != 0 ? project.clip (clip, &owner) : nullptr;
    if (! c || ! c->isMidi() || ! owner)
    {
        doublingFrom = doublingTo = 0;
        if (had) sendChangeMessage();
        return;
    }
    for (auto& n : c->midi.notes)
        if (n.id == note)
        {
            doublingFrom = c->start - c->offset + n.start;
            doublingTo = doublingFrom + n.length;
            doubling = notetools::doublers (project, n.pitch, doublingFrom, doublingTo, owner->id);
        }
    sendChangeMessage();
}

//==============================================================================
// Small note tools (0157).
void Controller::doubleAtOctave (int octaves)
{
    auto* cl = clip();
    if (! cl || ! cl->isMidi()) { say ("Choose notes in a MIDI clip first.", true); return; }
    std::set<Id> ids = selectedNotes;
    if (ids.empty()) for (auto& n : cl->midi.notes) ids.insert (n.id);
    std::set<Id> made;
    const Id cid = cl->id;
    apply (octaves > 0 ? "Double an Octave Up" : "Double an Octave Down", [&] (Project& p) { made = notetools::doubleAtOctave (p, cid, ids, octaves); });
    if (made.empty()) say ("Nothing to double: each octave is already present or out of range.");
    else selectedNotes = made;
    sendChangeMessage();
}

void Controller::removeDuplicateNotes()
{
    auto* cl = clip();
    if (! cl || ! cl->isMidi()) { say ("Choose a MIDI clip first.", true); return; }
    const Id cid = cl->id;
    const auto ids = selectedNotes;
    int gone = 0;
    // Counted first, so nothing is an undo step when there's nothing to do.
    {
        Project trial = project;
        gone = notetools::removeDuplicates (trial, cid, ids);
    }
    if (gone == 0) { say ("No duplicate notes."); return; }
    apply ("Remove Duplicate Notes", [=] (Project& p) { notetools::removeDuplicates (p, cid, ids); });
    selectedNotes.clear();
    say ("Removed " + kf::String (gone) + (gone == 1 ? " duplicate note" : " duplicate notes") + ". The longest and loudest of each is kept.", false, true);
}

void Controller::renameTracks (const std::vector<Id>& ids, const kf::String& base)
{
    std::vector<Id> ordered;
    for (auto& t : project.tracks) if (std::find (ids.begin(), ids.end(), t.id) != ids.end()) ordered.push_back (t.id);
    if (ordered.empty() || base.trim().isEmpty()) return;
    const auto names = notetools::numberedNames (base.trim().toStdString(), (int) ordered.size());
    apply (ordered.size() == 1 ? "Rename Track" : "Rename Tracks", [=] (Project& p)
    {
        for (size_t i = 0; i < ordered.size(); ++i) if (auto* t = p.track (ordered[i])) t->name = names[i];
    });
}

void Controller::duplicateTracks (const std::vector<Id>& ids, int copies)
{
    copies = kf::limit (1, 64, copies);
    std::vector<Id> ordered;
    for (auto& t : project.tracks)
        if (std::find (ids.begin(), ids.end(), t.id) != ids.end() && ! t.isCue()) ordered.push_back (t.id);
    if (ordered.empty()) return;
    std::vector<Id> made;
    apply (copies == 1 ? "Duplicate Tracks" : "Duplicate Tracks " + kf::String (copies) + " Times", [&] (Project& p)
    {
        for (auto id : ordered)
        {
            const auto* t = p.track (id);
            if (! t) continue;
            const auto base = t->name;
            Id last = id;
            // Numbered on from the track's own name: Horn 1 makes Horn 2, Horn 3...; a name with
            // no number becomes the first of them (the UAT: Horn beside Horn 2).
            const auto names = notetools::numberedNames (base, copies + 1);
            if (auto* original = p.track (id); original && original->name != names.front()) original->name = names.front();
            for (int k = 0; k < copies; ++k)
            {
                const Id copy = edit::duplicateTrack (p, last);
                if (! copy) break;
                if (auto* x = p.track (copy)) x->name = names[(size_t) k + 1];
                made.push_back (copy);
                last = copy;
            }
        }
    });
    if (! made.empty()) { selectedTracks = made; sendChangeMessage(); }
}

void Controller::setRange (const std::vector<Id>& ids, int low, int high)
{
    if (ids.empty()) return;
    if (low > high) std::swap (low, high);
    apply ("Playable Range", [=] (Project& p)
    {
        for (auto id : ids)
            if (auto* t = p.track (id)) { t->rangeLow = kf::limit (-1, 127, low); t->rangeHigh = kf::limit (-1, 127, high); }
    });
}

void Controller::carryOn()
{
    const Track* owner = nullptr;
    const auto* cl = project.clip (selectedClip, &owner);
    if (! cl || ! cl->isMidi() || ! owner || selectedNotes.empty()) { say ("Choose a note in the piano roll first to arm the tracks that play it.", true); return; }
    const Note* note = nullptr;
    for (auto& n : cl->midi.notes) if (selectedNotes.count (n.id)) { note = &n; break; }
    if (! note) return;
    const Tick at = cl->start - cl->offset + note->start;
    std::vector<Id> tracks { owner->id };
    for (auto& d : notetools::doublers (project, note->pitch, at, at + note->length, owner->id)) tracks.push_back (d.track);
    std::vector<kf::String> names;
    apply ("Carry On in the Same Combination", [&] (Project& p)
    {
        for (auto& t : p.tracks)
        {
            const bool in = std::find (tracks.begin(), tracks.end(), t.id) != tracks.end();
            if (in) { t.armed = true; t.armFor = ArmFor::Midi; names.push_back (t.name); }
            else if (t.armed && t.holdsClips()) t.armed = false;
        }
    });
    selectedTracks = tracks;
    focusTrack = owner->id;
    syncEngine();
    sendChangeMessage();
    say (tracks.size() == 1 ? "No other track plays the note. " + names[0] + " is armed for MIDI."
                            : joinNames (names) + " are armed for MIDI.");
}

//==============================================================================
// The harmony lane (0158).
void Controller::typeChord (Tick start, Tick end, const kf::String& name)
{
    const auto text = name.trim().toStdString();
    if (! text.empty() && text != "auto" && ! chords::parse (text).valid())
    {
        say (name.trim().quoted() + " isn't a recognised chord. Examples: Cm7, F#dim, Bbsus4, C/E.", true);
        return;
    }
    apply (text.empty() || text == "auto" ? "Clear Typed Chord" : "Type Chord " + name.trim(), [=] (Project& p) { chords::type (p, start, end, text); });
}

void Controller::moveChordChange (Id region, Tick at)
{
    apply ("Move Chord Change", [=] (Project& p) { chords::moveChange (p, region, at); });
}

void Controller::revoice (Tick from, Tick to, chords::Revoice how)
{
    // The chosen clips, or every pitched clip under it.
    std::set<Id> clips;
    for (auto id : selectedClips)
        if (const auto* cl = project.clip (id); cl && cl->isMidi() && cl->end() > from && cl->start < to) clips.insert (id);
    if (clips.empty())
        for (auto& t : project.tracks)
        {
            if (! t.holdsClips() || harmony::isDrumTrack (t)) continue;
            for (auto& cl : t.clips()) if (cl.isMidi() && ! cl.muted && cl.end() > from && cl.start < to) clips.insert (cl.id);
        }
    int changed = 0;
    {
        Project trial = project;
        changed = chords::revoice (trial, clips, from, to, how);
    }
    if (changed == 0) { say (how == chords::Revoice::FitToChord ? "Nothing to change. Type a chord on the harmony lane first." : "No chords to revoice."); return; }
    const char* names[] { "Invert Up", "Invert Down", "Open the Voicing", "Close the Voicing", "Fit to the Chord", "Smooth Voice Leading" };
    apply (names[(int) how], [=] (Project& p) { chords::revoice (p, clips, from, to, how); });
    say ("Revoiced " + kf::String (changed) + (changed == 1 ? " chord." : " chords."), false, true);
}

std::vector<harmony::ChordSpan> Controller::laneChords (const std::vector<harmony::ChordSpan>& heard) const
{
    // What's typed replaces what's heard; what's heard fills the rest.
    std::vector<harmony::ChordSpan> out;
    for (auto h : heard)
    {
        Tick a = h.start;
        for (auto& r : project.chords)
        {
            if (r.end <= a || r.start >= h.end) continue;
            if (r.start > a) { auto piece = h; piece.start = a; piece.end = r.start; out.push_back (piece); }
            a = std::max (a, r.end);
        }
        if (a < h.end) { h.start = a; out.push_back (h); }
    }
    for (auto& r : project.chords)
    {
        harmony::ChordSpan s;
        s.start = r.start;
        s.end = r.end;
        s.name = r.name;
        s.typed = r.id;
        out.push_back (s);
    }
    std::sort (out.begin(), out.end(), [] (const harmony::ChordSpan& a, const harmony::ChordSpan& b) { return a.start < b.start; });
    return out;
}

//==============================================================================
// Runs (0161).
Id Controller::addRun (const Run& r)
{
    auto* cl = clip();
    if (! cl || ! cl->isMidi()) { say ("Choose a MIDI clip for the run first.", true); return 0; }
    const Id cid = cl->id;
    Id made = 0;
    apply ("Add Run", [&] (Project& p) { made = runs::add (p, cid, r); });
    selectedNotes.clear();
    if (const auto* now = clip()) for (auto& n : now->midi.notes) if (n.run == made) selectedNotes.insert (n.id);
    sendChangeMessage();
    return made;
}

void Controller::changeRun (const Run& r)
{
    const Id cid = selectedClip;
    apply ("Change Run", [=] (Project& p) { runs::change (p, cid, r); });
    selectedNotes.clear();
    if (const auto* now = clip()) for (auto& n : now->midi.notes) if (n.run == r.id) selectedNotes.insert (n.id);
    sendChangeMessage();
}

bool Controller::runFromChosenNotes()
{
    const auto* cl = clip();
    if (! cl || ! cl->isMidi()) return false;
    auto r = runs::fromNotes (project, *cl, selectedNotes);
    if (! r) { say ("Choose at least three notes for the run first.", true); return false; }
    const Id cid = cl->id;
    const auto ids = selectedNotes;
    Id made = 0;
    apply ("Turn Into a Run", [&] (Project& p)
    {
        edit::removeNotes (p, cid, ids);
        made = runs::add (p, cid, *r);
    });
    selectedNotes.clear();
    if (const auto* now = clip()) for (auto& n : now->midi.notes) if (n.run == made) selectedNotes.insert (n.id);
    say ("A run from " + kf::String (harmony::noteName (project.scale, r->from)) + " to " + kf::String (harmony::noteName (project.scale, r->to))
         + ", in " + kf::String (runs::name (r->scale)) + ". Edit the Run changes it.", false, true);
    sendChangeMessage();
    return true;
}

void Controller::runToNotes (Id run)
{
    const Id cid = selectedClip;
    apply ("Make Ordinary Notes", [=] (Project& p) { runs::toNotes (p, cid, run); });
}

const Run* Controller::chosenRun() const
{
    const auto* cl = project.clip (selectedClip);
    if (! cl || selectedNotes.empty()) return nullptr;
    Id run = 0;
    for (auto& n : cl->midi.notes)
        if (selectedNotes.count (n.id))
        {
            if (n.run == 0 || (run != 0 && n.run != run)) return nullptr;
            run = n.run;
        }
    return run != 0 ? runs::find (*cl, run) : nullptr;
}

//==============================================================================
// Track presets (0162).
kf::File Controller::trackPresetsFolder() const
{
    const auto folder = presetsFolderForTracks != kf::File() ? presetsFolderForTracks
                                                   : engine.plugins().listFile().getParentDirectory().getChildFile ("Track Presets");
    folder.createDirectory();
    return folder;
}

std::vector<kf::File> Controller::trackPresets() const
{
    auto found = trackPresetsFolder().findChildFiles (kf::File::findFiles, false, "*.kalibretrack");
    std::sort (found.begin(), found.end());
    return found;
}

bool Controller::saveTrackPreset (const std::vector<Id>& ids, const kf::File& f)
{
    if (ids.empty()) { say ("Choose tracks for the preset first.", true); return false; }
    storeDeviceStates();
    const auto tracks = presets::extract (project, ids);
    if (tracks.empty()) return false;
    if (! f.replaceWithText (kf::String::fromUTF8 (file::saveTrackPreset (tracks, presets::mapsUsed (project, tracks)).c_str())))
    {
        say ("The preset couldn't be saved.", true);
        return false;
    }
    say ("Saved " + kf::String ((int) tracks.size()) + (tracks.size() == 1 ? " track" : " tracks") + " as the preset " + f.getFileNameWithoutExtension().quoted()
         + ": the browser's Presets tab brings " + (tracks.size() == 1 ? "it" : "them") + " into any song.");
    viewChanged();   // the browser's list
    return true;
}

bool Controller::loadTrackPreset (const kf::File& f)
{
    std::vector<Track> tracks;
    std::vector<ArticulationMap> maps;
    if (! file::loadTrackPreset (f.loadFileAsString().toStdString(), tracks, maps)) { say (f.getFileName() + " isn't a track preset.", true); return false; }
    const Id after = focusTrack;
    Id parent = 0;
    if (const auto* t = focus()) parent = t->isFolder() ? t->id : t->parent;
    std::vector<Id> made;
    if (! apply ("Load Track Preset " + f.getFileNameWithoutExtension(), [&] (Project& p) { made = presets::insert (p, tracks, maps, p.track (after) && ! p.track (after)->isFolder() ? after : 0, parent); inTodaysColours (p); }))
        return false;
    if (made.empty()) return false;
    selectedTracks = made;
    focusOn (made.front());
    say ("Added " + f.getFileNameWithoutExtension().quoted() + ": " + kf::String ((int) made.size()) + (made.size() == 1 ? " track." : " tracks."), false, true);
    return true;
}

//==============================================================================
void Controller::tidyByName()
{
    std::vector<Id> ids;
    if (selectedTracks.size() > 1) ids = selectedTracks;
    int moved = 0;
    {
        Project trial = project;
        moved = presets::tidy (trial, ids);
    }
    if (moved == 0) { say ("Nothing to tidy: tracks are already in score order."); return; }
    apply ("Tidy by Name", [=] (Project& p) { presets::tidy (p, ids); });
    say ("Put " + kf::String (moved) + (moved == 1 ? " track" : " tracks") + " in score order, with a folder for each family.", false, true);
}

int Controller::giveChosenNotes (const std::vector<Id>& tracks, bool move)
{
    const Id cid = selectedClip;
    const auto notes = selectedNotes;
    int given = 0;
    std::vector<kf::String> names;
    for (Id t : tracks) if (const auto* tr = project.track (t)) names.push_back (tr->name);
    apply (move ? "Move Notes To Tracks" : "Give Notes To Tracks", [&] (Project& p) { given = notetools::giveTo (p, cid, notes, tracks, move); });
    if (given == 0) { say ("No notes were given. Choose notes in a MIDI clip, and other tracks.", true); return 0; }
    if (move) selectedNotes.clear();
    const int each = (int) notes.size();
    kf::String list = joinNames (names);
    say ((move ? "Moved " : "Gave ") + kf::String (each) + (each == 1 ? " note" : " notes") + " to " + list + ".", false, true);
    return given;
}

namespace
{
kf::String feelsSaid (const contextq::Counts& n)
{
    std::vector<kf::String> parts;
    if (n.straight > 0) parts.push_back (kf::String (n.straight) + (n.straight == 1 ? " beat straight" : " beats straight"));
    if (n.triplet > 0) parts.push_back (kf::String (n.triplet) + (n.triplet == 1 ? " beat in triplets" : " beats in triplets"));
    if (n.dotted > 0) parts.push_back (kf::String (n.dotted) + (n.dotted == 1 ? " beat dotted" : " beats dotted"));
    return kf::join (parts, ", ");
}
} // namespace

void Controller::contextQuantiseSelection()
{
    const auto* cl = clip();
    if (! cl || ! cl->isMidi()) { say ("Open a MIDI clip to quantise."); return; }
    const Id cid = selectedClip;
    const auto notes = selectedNotes;
    const Tick value = grid;
    contextq::Counts counts;
    apply ("Context Quantise", [&] (Project& p) { counts = contextq::quantiseNotes (p, cid, notes, value); });
    say ("Context Quantise: " + feelsSaid (counts) + ".", false, true);
}

void Controller::contextQuantiseAudio (Id clipId)
{
    const auto* cl = project.clip (clipId);
    if (! cl || cl->isMidi()) return;
    const auto hits = hitsIn (clipId);
    if (hits.empty()) { say ("No transients found in the clip."); return; }
    const Tick value = grid;
    contextq::Counts counts;
    apply ("Context Quantise Audio", [&] (Project& p)
    {
        auto* x = p.clip (clipId);
        if (! x) return;
        const Tick contentStart = x->start - x->offset;
        const Tick contentLength = x->loopLength > 0 ? x->loopLength : x->offset + x->length;
        x->audio.markers = contextq::markers (x->audio, hits, p.tempo, contentStart, contentLength, value, &counts);
        if (x->audio.warp == WarpMode::Off) x->audio.warp = WarpMode::Granular;   // as Quantise Audio (0022)
    });
    say ("Context Quantise: " + kf::String ((int) hits.size()) + " hits with warp markers, " + feelsSaid (counts) + ". Clear the markers to restore the timing.", false, true);
}

int Controller::gatherable (Id folder) const
{
    const auto family = presets::familyOfFolder (project, folder);
    if (family == presets::Family::None) return 0;
    int n = 0;
    for (auto& t : project.tracks)
        n += t.parent == 0 && t.kind == TrackKind::Track && presets::familyOf (t.name) == family ? 1 : 0;
    return n;
}

void Controller::gatherIntoFolder (Id folder)
{
    const auto family = presets::familyOfFolder (project, folder);
    const auto* f = project.track (folder);
    if (! f || family == presets::Family::None)
    {
        say ("Name the folder after a family to gather its tracks: Strings, Woodwinds, Brass, Percussion, Keyboards & Harp or Voices.", true);
        return;
    }
    const kf::String familyName (presets::familyName (family)), folderName (f->name);
    std::vector<Id> moved;
    apply ("Move the " + familyName + " Tracks Here", [&] (Project& p) { moved = presets::gather (p, folder); });
    if (moved.empty()) { say ("No tracks outside folders are " + familyName + "."); return; }
    std::vector<kf::String> names;
    for (auto id : moved) if (const auto* t = project.track (id)) names.push_back (t->name);
    say ("Moved " + kf::String ((int) moved.size()) + (moved.size() == 1 ? " track" : " tracks") + " into " + folderName + ": "
         + kf::join (names, ", ") + ".", false, true);
}

//==============================================================================
// The library database (0164).
kf::File Controller::libraryDatabasePath() const
{
    if (libraryDatabaseFile != kf::File()) return libraryDatabaseFile;
    return engine.plugins().listFile().getParentDirectory().getChildFile ("Library Settings.json");
}

librarydb::Database Controller::libraryDatabase() const
{
    return librarydb::load (libraryDatabasePath().loadFileAsString().toStdString());
}

void Controller::saveLibraryDatabase (const librarydb::Database& db)
{
    libraryDatabasePath().getParentDirectory().createDirectory();
    libraryDatabasePath().replaceWithText (kf::String::fromUTF8 (librarydb::save (db).c_str()));
}

kf::String Controller::libraryNameFor (Id track) const
{
    // The instrument's own name first (the UAT: the track's name was offered); a sampler's
    // is the one to change to the library's.
    const auto* t = project.track (track);
    if (! t) return {};
    for (auto& d : t->devices) if (d.role == DeviceRole::Instrument) return kf::String (d.plugin.name);
    return kf::String (t->name);
}

kf::String Controller::trackFootnote (Id track) const
{
    const auto* t = project.track (track);
    if (! t) return {};
    if (t->isFolder()) return kf::String ((int) project.childrenOf (track).size()) + " inside";
    if (t->frozen) return "Frozen";
    if (parked.count (track)) return "Unloaded until chosen";   // 0167
    return {};
}

bool Controller::applyLibrarySettings (Id track, bool quietIfNone, bool withMap)
{
    const auto* t = project.track (track);
    if (! t) return false;
    const Device* instrument = nullptr;
    for (auto& d : t->devices) if (d.role == DeviceRole::Instrument) { instrument = &d; break; }
    const auto db = libraryDatabase();
    const auto* e = librarydb::match (db, instrument ? instrument->plugin : PluginRef {}, t->name);
    if (! e)
    {
        if (! quietIfNone) say ("No library settings match " + kf::String (t->name).quoted() + ". Set up the track, then choose Track > Remember This Library's Settings.");
        return false;
    }
    auto entry = *e;
    if (! withMap) entry.map.reset();
    std::string said;
    {
        Project trial = project;
        said = librarydb::apply (trial, track, entry);
    }
    if (said.empty())
    {
        if (! quietIfNone) say (kf::String (t->name) + " has " + kf::String (entry.library).quoted() + "'s settings already.");
        return false;
    }
    apply ("Library Settings", [=] (Project& p) { librarydb::apply (p, track, entry); });
    say ("Library settings for " + kf::String (entry.library).quoted() + ": " + kf::String (said) + "." + (entry.notes.empty() ? kf::String() : " " + kf::String (entry.notes)), false, true);
    return true;
}

bool Controller::followSine (bool everyTrack, Id onlyTrack)
{
    // Each SINE track's state, as SINE gives it now, read for its instruments and their
    // keyswitches: tried on a copy first, so nothing changed makes no undo step.
    std::vector<std::pair<Id, std::string>> states;
    for (auto& t : project.tracks)
    {
        if (onlyTrack != 0 && t.id != onlyTrack) continue;
        for (auto& d : t.devices)
        {
            if (d.role != DeviceRole::Instrument || ! d.active || ! players::isSine (d.plugin)) continue;
            auto* inst = engine.deviceInstance (d.id);
            if (! inst || (! everyTrack && inst->getActiveEditor() == nullptr)) continue;
            if (auto s = engine.stateOf (d.id); ! s.empty()) states.emplace_back (t.id, std::move (s));
            break;
        }
    }
    if (states.empty()) return false;
    Project trial = project;
    std::vector<std::string> said;
    for (auto& [track, state] : states)
        if (auto s = players::followSine (trial, track, state); ! s.empty()) said.push_back (s);
    if (said.empty()) return false;
    apply ("SINE Articulations", [states] (Project& p) { for (auto& [track, state] : states) players::followSine (p, track, state); });
    say ("Articulation map: " + kf::String (said.front()) + (said.size() > 1 ? " (and " + kf::String ((int) said.size() - 1) + " more tracks)" : kf::String()) + ".", false, true);
    return true;
}

bool Controller::rememberLibrarySettings (Id track, const kf::String& library)
{
    if (library.trim().isEmpty() || ! project.track (track)) return false;
    auto db = libraryDatabase();
    kf::String maker;
    for (auto& d : project.track (track)->devices) if (d.role == DeviceRole::Instrument) { maker = kf::String (d.plugin.manufacturer); break; }
    librarydb::put (db, librarydb::remember (project, track, library.trim().toStdString()));
    saveLibraryDatabase (db);
    say ("Remembered " + library.trim().quoted() + ". Matching tracks get these settings when their instrument is added.");
    return true;
}

int Controller::importLibraryDatabase (const kf::File& f)
{
    const auto from = librarydb::load (f.loadFileAsString().toStdString());
    if (from.entries.empty()) { say (f.getFileName() + " holds no library settings.", true); return 0; }
    auto db = libraryDatabase();
    const int n = librarydb::merge (db, from);
    saveLibraryDatabase (db);
    say ("Imported settings for " + kf::String (n) + (n == 1 ? " library." : " libraries."));
    return n;
}

bool Controller::exportLibraryDatabase (const kf::File& f)
{
    const auto db = libraryDatabase();
    if (db.entries.empty()) { say ("No library settings to share.", true); return false; }
    const bool ok = f.replaceWithText (kf::String::fromUTF8 (librarydb::save (db).c_str()));
    say (ok ? "Saved the settings of " + kf::String ((int) db.entries.size()) + " libraries to " + f.getFileName() + "." : kf::String ("The file couldn't be written."), ! ok);
    return ok;
}

//==============================================================================
// Predictive MIDI (0224): the piano roll shows how the notes might go on.
void Controller::setPredictiveMidi (bool on)
{
    predictiveMidi = on;
    storeEditingChoices();
    say (on ? "Predictive MIDI on. Suggested notes appear darker in the piano roll. Press Tab to keep them, "
              + kf::String (platform::with (platform::words().option, "Tab")) + (platform::windows ? " (or Shift+Tab)" : "") + " for another suggestion."
            : kf::String ("Predictive MIDI off."));
    viewChanged();
}

void Controller::keepIdea (const std::vector<Note>& notes)
{
    const Id clip = selectedClip;
    if (notes.empty() || project.clip (clip) == nullptr) return;
    std::set<Id> made;
    if (! apply ("Keep the Idea", [&] (Project& p) { made.clear(); for (auto& n : notes) made.insert (edit::addNote (p, clip, n)); })) return;
    selectedNotes = made;
    say ("Idea kept: " + kf::String ((int) made.size()) + (made.size() == 1 ? " note." : " notes."), false, true);
}

//==============================================================================
// The export queue (0165).
namespace
{
// Every track that's a file of its own: not a folder holding tracks, nor the Cue track.
std::vector<const Track*> stemTracks (const Project& p)
{
    std::vector<const Track*> out;
    for (auto& t : p.tracks)
        if (! (t.isFolder() && ! p.childrenOf (t.id).empty()) && ! t.isCue()) out.push_back (&t);
    return out;
}

kf::String safeName (const kf::String& s) { return s.replaceCharacters ("/\\:*?\"<>|", "---------").trim(); }

bool writeWav (const kf::File& f, const kf::audio::Buffer<float>& audio, int samples, double rate, int bits, const kf::audio::Metadata& meta = {})
{
    const int depth = bits == 32 ? 32 : bits == 16 ? 16 : 24;
    // Whole before it takes the place of what was there (0246).
    const auto part = f.hiddenSibling();
    auto w = audiofile::writer ("wav", part, rate, audio.getNumChannels(), depth, meta, depth == 32);
    const bool ok = w && audiofile::writeWhole (*w, audio, 0, samples);
    w.reset();
    if (! ok) part.deleteFile();
    return ok && part.swapInto (f);
}

// The mix less every stem, into a file of its own: gone through half a minute at a time, so none is
// held whole, and each file opened only for its turn (0246).
bool writeRest (const kf::File& f, const kf::File& mixFile, const std::vector<kf::File>& stems)
{
    const auto mix = audiofile::open (mixFile);
    if (! mix) return false;
    const int channels = (int) mix->numChannels, piece = (int) (mix->sampleRate * 30);
    const auto part = f.hiddenSibling();
    auto w = audiofile::writer ("wav", part, mix->sampleRate, channels, 32, {}, true);
    kf::audio::Buffer<float> rest (channels, piece), stem (channels, piece);
    std::vector<double> total ((size_t) channels * (size_t) piece);
    bool ok = w != nullptr;
    for (std::int64_t at = 0; ok && at < mix->lengthInSamples; at += piece)
    {
        const int n = (int) kf::smallest<std::int64_t> (piece, mix->lengthInSamples - at);
        ok = mix->read (rest.getArrayOfWritePointers(), channels, at, n);
        std::fill (total.begin(), total.end(), 0.0);
        for (auto& s : stems)
        {
            const auto r = audiofile::open (s);
            const int m = r ? (int) kf::limit<std::int64_t> (0, n, r->lengthInSamples - at) : 0;
            if (! r || (m > 0 && ! r->read (stem.getArrayOfWritePointers(), kf::smallest (channels, (int) r->numChannels), at, m))) { ok = false; break; }
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto* x = stem.getReadPointer (kf::smallest (ch, (int) r->numChannels - 1));
                for (int i = 0; i < m; ++i) total[(size_t) ch * (size_t) piece + (size_t) i] += x[i];
            }
        }
        for (int ch = 0; ch < channels; ++ch)
        {
            auto* x = rest.getWritePointer (ch);
            for (int i = 0; i < n; ++i) x[i] = (float) ((double) x[i] - (double) (float) total[(size_t) ch * (size_t) piece + (size_t) i]);
        }
        ok = ok && audiofile::write (*w, rest, 0, n);
    }
    ok = ok && w->finish();
    w.reset();
    if (! ok) part.deleteFile();
    return ok && part.swapInto (f);
}
} // namespace

// The tracks whose plug-ins may play differently each time (any but Kalibre's own), that can be
// played once and that kept: not one another track's plugged into, or that hears another.
std::vector<const Track*> Controller::playedOnce() const
{
    std::set<Id> tied;
    for (auto& t : project.tracks)
    {
        if (t.sourceDevice != 0)
            for (auto& x : project.tracks)
                if (std::any_of (x.devices.begin(), x.devices.end(), [&t] (const Device& d) { return d.id == t.sourceDevice; })) { tied.insert (x.id); tied.insert (t.id); }
        for (auto& d : t.devices)
        {
            if (d.sidechainFrom != 0) tied.insert (t.id);
            for (const auto to : d.midiTo) { tied.insert (t.id); tied.insert (to); }
        }
    }
    std::vector<const Track*> out;
    for (auto& t : project.tracks)
        if (t.kind == TrackKind::Track && ! t.frozen && ! t.mute && ! t.clips().empty() && tied.count (t.id) == 0
            && std::any_of (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.active && ! d.bypassed && (d.plugin.format != "Kalibre" || kf::String (d.plugin.identifier).startsWith ("test-")); }))
            out.push_back (&t);
    return out;
}

bool Controller::exportJob (const ExportJob& j, const kf::File& folder)
{
    folder.createDirectory();
    const kf::String song = file != kf::File() ? file.getFileNameWithoutExtension() : kf::String ("Mix");
    const kf::String base = safeName (song + " - " + kf::String (j.name));
    Engine::RenderOptions o;
    o.tail = 0;
    o.ringOut = j.ringOut;
    o.secondPass = j.secondPass;
    const bool loop = j.span == ExportJob::Span::Loop && project.loop.end > project.loop.start;
    o.start = loop ? project.tempo.secondsAt (project.loop.start) : 0.0;
    o.end = loop ? project.tempo.secondsAt (project.loop.end) : project.tempo.secondsAt (project.songEnd());
    o.format = j.format == "mp3" || j.format == "flac" || j.format == "aiff" ? kf::String (j.format) : kf::String ("wav");
    o.bitDepth = Engine::depthFor (o.format, j.bitDepth);
    o.dither = o.bitDepth < 32;
    if (j.sampleRate > 0) o.sampleRate = j.sampleRate;
    o.loudnessTarget = j.loudness;
    o.metadata = project.metadata;
    const kf::String ext = "." + o.format;
    switch (j.what)
    {
        case ExportJob::What::Mix:        return exportAudio (folder.getChildFile (base + ext), o, false);
        case ExportJob::What::EveryTrack:
        {
            auto sub = folder.getChildFile (base);
            sub.createDirectory();
            return exportAudio (sub.getChildFile (safeName (song) + ext), o, true);
        }
        case ExportJob::What::Midi:       return exportMidi (folder.getChildFile (base + ".mid"));
        case ExportJob::What::MusicXml:   return exportMusicXml (folder.getChildFile (base + ".musicxml"), true);   // every track, whatever's chosen
        case ExportJob::What::AddingStems:
        {
            // Every track without the master's effects, and the rest in a file of its own:
            // the files added together are the mix (32-bit float WAV, so nothing is rounded).
            storeDeviceStates();
            auto sub = folder.getChildFile (base);
            sub.createDirectory();
            o.format = "wav";
            o.bitDepth = 32;
            o.dither = false;
            o.loudnessTarget = 0;
            o.normalise = false;
            o.secondPass = false;
            o.ringOut = false;
            o.tail = j.ringOut ? 4.0 : 0.0;   // every file the same length
            kf::String error;
            // A plug-in with chance in it (a synth's drift, a sampler's round robins) plays a little
            // differently each time, and what differed was heard in The Rest. So each track with one is
            // played once, and that's what the mix and its own file are both made from (0221).
            std::vector<kf::File> once;
            Project base = project;
            for (auto* t : playedOnce())
            {
                auto alone = aloneInCopy (t->id, {}, false);
                if (auto* x = alone.track (t->id)) x->phaseInvert = false;
                const auto f = kf::File::createTempFile ("kalibre-stem.wav");
                if (! engine.renderTrack (alone, t->id, projectFolder(), f, 0, o.end, o.tail, error)) { f.deleteFile(); continue; }
                once.push_back (f);
                auto* x = base.track (t->id);
                x->frozen = true;
                x->frozenFile = f.getFullPathName().toStdString();
            }
            engine.keepFrozenLoaded = true;
            struct Tidy
            {
                Engine& engine;
                std::vector<kf::File>& files;
                ~Tidy() { engine.keepFrozenLoaded = false; for (auto& f : files) f.deleteFile(); }
            };
            const Tidy tidy { engine, once };
            const auto mix = kf::File::createTempFile ("kalibre-mix.wav");
            bool ok = engine.render (base, projectFolder(), mix, o, [] (float) { return true; }, error);
            if (! ok) { mix.deleteFile(); say ("The stems couldn't be exported. " + error, true); syncEngine(); return false; }
            std::vector<kf::File> stems;
            std::vector<kf::String> fromBefore;
            o.unlessSilent = true;
            for (auto* t : stemTracks (project))
            {
                Project copy = base;
                for (auto& x : copy.tracks) x.solo = x.id == t->id;
                for (auto& d : copy.master.devices) d.bypassed = true;
                const auto out = sub.getChildFile (safeName (kf::String (t->name)) + ".wav");
                if (! engine.render (copy, projectFolder(), out, o, [] (float) { return true; }, error)) { ok = false; continue; }
                // A track with nothing to play (a return heard only through what sends to it, an
                // empty track) isn't a file of its own: silence adds nothing (the UAT). Silent is
                // under -120 dBFS: an idle reverb on a return leaves 1e-16 everywhere.
                if (engine.lastExportSilent) { if (out.existsAsFile()) fromBefore.push_back (out.getFileName()); continue; }   // one from before stays (0248)
                stems.push_back (out);
            }
            const int written = (int) stems.size();
            // What the master's effects and the shared returns did: the mix less the tracks.
            ok = writeRest (sub.getChildFile ("The Rest (Master and Shared Effects).wav"), mix, stems) && ok;
            mix.deleteFile();
            syncEngine();
            const kf::String old = fromBefore.empty() ? kf::String() : " " + kf::String (projecttools::named (fromBefore)) + (fromBefore.size() == 1 ? " is" : " are") + " from an earlier export: leave " + (fromBefore.size() == 1 ? "it" : "them") + " out.";
            say (ok ? "Exported " + kf::String (written) + " tracks and the rest into " + sub.getFileName() + ". Together they match the mix exactly." + old
                    : "Some stems couldn't be exported. " + error, ! ok);
            return ok;
        }
        case ExportJob::What::Loop:
        {
            // The range and what rings on after it, the ringing folded back into its start.
            storeDeviceStates();
            o.format = "wav";
            o.bitDepth = 32;
            o.dither = false;
            o.ringOut = true;          // after the end nothing new plays: only what rings on
            o.ringOutMax = 10.0;
            o.secondPass = false;
            o.loudnessTarget = 0;
            o.tail = 0;
            const auto tailed = folder.getChildFile (base + " (With Tail).wav");
            kf::String error;
            if (! engine.render (project, projectFolder(), tailed, o, [] (float) { return true; }, error)) { say ("The loop couldn't be exported. " + error, true); syncEngine(); return false; }
            kf::audio::Buffer<float> audio;
            double rate = 0;
            if (! readAudio (tailed, audio, rate)) { syncEngine(); return false; }
            const int loopLength = kf::limit (1, audio.getNumSamples(), (int) std::llround ((o.end - o.start) * rate));
            audiotools::foldTail (audio.getArrayOfWritePointers(), audio.getNumChannels(), audio.getNumSamples(), loopLength);
            const kf::audio::Metadata meta { { "NumSampleLoops", "1" }, { "Loop0Start", "0" },
                                                                { "Loop0End", kf::String (loopLength - 1) }, { "Loop0Type", "0" } };
            const bool ok = writeWav (folder.getChildFile (base + ".wav"), audio, loopLength, rate, j.bitDepth, meta);
            syncEngine();
            say (ok ? "Exported " + base + ".wav as a seamless loop, and the range with its tail."
                    : kf::String ("The loop couldn't be written."), ! ok);
            return ok;
        }
    }
    return false;
}

bool Controller::runExportQueue (const kf::File& folder)
{
    if (project.exportQueue.empty()) { say ("The export queue is empty.", true); return false; }
    bool ok = true;
    int done = 0;
    exportNotes.clear();
    std::vector<kf::String> warnings;   // what an export warned of is kept, not covered by the next (the UAT: a mix that clipped)
    for (auto& j : project.exportQueue)
    {
        if (onExportProgress) onExportProgress ((float) done / (float) project.exportQueue.size());
        heldUnderPeaks = false;
        const bool fine = exportJob (j, folder);
        ok = fine && ok;
        if (messageIsWarning || ! fine) { warnings.push_back (kf::String (j.name) + ": " + message); exportNotes.push_back (warnings.back()); }
        else if (heldUnderPeaks) exportNotes.push_back (kf::String (j.name) + ": " + message);
        ++done;
    }
    if (warnings.empty())
    {
        const auto held = exportNotes.size();
        say ("Exported " + kf::String (done) + " from the queue to " + folder.getFullPathName() + "."
             + (held == 0 ? kf::String() : " " + kf::join (exportNotes, " ")));
    }
    else say ("Exported " + kf::String (done) + " from the queue to " + folder.getFullPathName() + ". " + kf::join (warnings, " ") , true);
    return ok;
}

//==============================================================================
// Half Time Record and Quick Sample Record (0166).
void Controller::recordHalfTime()
{
    if (engine.isRecording()) { stop(); return; }
    bool audio = false;
    for (auto& t : project.tracks) audio = audio || t.armedAudio();
    if (audio) { say ("Half Time Record is for MIDI only. Right-click a track's arm button to arm it for MIDI.", true); return; }
    // The song at half its tempo while the take lasts; what's played is written in beats,
    // so it plays back at full speed. The tempo comes back as it was when recording stops.
    halfTimeTempo = project.tempo;
    auto halved = project.tempo.tempos();
    for (auto& tp : halved) tp.bpm *= 0.5;
    project.tempo.setTempos (halved);
    syncEngine();
    record();
    if (! engine.isRecording() && ! wasRecording) endHalfTime();
    else say ("Recording at half speed. It plays back at full speed.");
}

void Controller::endHalfTime()
{
    if (! halfTimeTempo) return;
    project.tempo = *halfTimeTempo;
    halfTimeTempo.reset();
    syncEngine();
}

void Controller::quickSampleRecord()
{
    if (engine.isRecording()) { stop(); return; }
    quickSampleTake = true;
    record();
    if (wasRecording) say ("Quick Sample Record on. The recording becomes audio when stopped.");
    else quickSampleTake = false;
}

//==============================================================================
// Loading and freezing as needed (0167).
std::set<Id> Controller::tracksToPark() const
{
    std::set<Id> out;
    if (! adaptiveLoading) return out;
    // Tracks fed by another (instrument outputs, a Note Splitter's) and sidechain sources play though empty.
    std::set<Id> fed, sourcedDevices;
    for (auto& t : project.tracks)
    {
        if (t.sourceDevice != 0) sourcedDevices.insert (t.sourceDevice);
        for (auto& d : t.devices)
        {
            for (auto m : d.midiTo) fed.insert (m);
            if (d.sidechainFrom) fed.insert (d.sidechainFrom);
        }
    }
    for (auto& t : project.tracks)
    {
        if (t.kind != TrackKind::Track || t.armed || t.frozen || t.keepLoaded || fed.count (t.id)) continue;
        if (t.id == focusTrack || std::find (selectedTracks.begin(), selectedTracks.end(), t.id) != selectedTracks.end()) continue;
        if (! t.clips().empty()) continue;
        const bool hasInstrument = std::any_of (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.role == DeviceRole::Instrument && d.active; });
        if (! hasInstrument) continue;
        // An instrument whose outputs other tracks play stays.
        if (std::none_of (t.devices.begin(), t.devices.end(), [&] (const Device& d) { return sourcedDevices.count (d.id) > 0; })) out.insert (t.id);
    }
    return out;
}

bool Controller::mayUnload (const Track& t) const
{
    if (t.keepLoaded) return adaptiveLoading || adaptiveFreezing;   // so it can be let go again
    if (t.kind != TrackKind::Track) return false;
    const auto has = [&t] (auto&& f) { return std::any_of (t.devices.begin(), t.devices.end(), f); };
    if (adaptiveLoading && t.clips().empty() && has ([] (const Device& d) { return d.role == DeviceRole::Instrument && d.active; })) return true;
    return adaptiveFreezing && ! t.clips().empty() && has ([] (const Device& d) { return d.active && d.role != DeviceRole::MidiFx; });
}

Project Controller::syncCopy() const
{
    Project copy = project;
    for (auto id : parked)
        if (auto* t = copy.track (id))
            for (auto& d : t->devices) d.active = false;
    return copy;
}

void Controller::setAdaptiveLoading (bool on)
{
    adaptiveLoading = on;
    storeEditingChoices();
    syncEngine();
    say (on ? "Instruments on empty tracks are unloaded until needed: "
              + kf::String ((int) parked.size()) + (parked.size() == 1 ? " track unloaded." : " tracks unloaded.")
            : kf::String ("All instruments loaded."));
}

void Controller::setAdaptiveFreezing (bool on)
{
    adaptiveFreezing = on;
    storeEditingChoices();
    say (on ? kf::String ("Automatic freezing on. At high processor load, the heaviest idle tracks are frozen when playback stops. Choose one to unfreeze it.")
            : kf::String ("Automatic freezing off."));
}

void Controller::freezeWhatsHeaviest()
{
    // Heaviest first, while the load was over three quarters: tracks with clips, not chosen,
    // armed or frozen already, until what's frozen would bring it under two thirds.
    std::vector<std::pair<double, Id>> heavy;
    for (auto& [id, load] : trackPeakLoad)
    {
        const auto* t = project.track (id);
        if (! t || ! t->holdsClips() || t->isFx() || t->frozen || t->armed || t->keepLoaded || t->clips().empty() || id == focusTrack) continue;
        if (std::find (selectedTracks.begin(), selectedTracks.end(), id) != selectedTracks.end()) continue;
        if (std::none_of (t->devices.begin(), t->devices.end(), [] (const Device& d) { return d.active && d.role != DeviceRole::MidiFx; })) continue;
        heavy.push_back ({ load, id });
    }
    std::sort (heavy.rbegin(), heavy.rend());
    double load = busiestLoad;
    std::vector<kf::String> names;
    for (auto& [l, id] : heavy)
    {
        if (load < 0.66) break;
        const auto name = kf::String (project.track (id)->name);
        freezeItself (id);
        if (project.track (id) && project.track (id)->frozen) { names.push_back (name); load -= l; }
    }
    if (! names.empty())
        say ("Froze to reduce processor load: " + joinNames (names) + ". Choose a frozen track to unfreeze it.", false, true);
}

void Controller::freezeItself (Id id)
{
    freeze (id, true);
    if (project.track (id) && project.track (id)->frozen) autoFrozen.insert (id);
}

void Controller::adaptiveTick()
{
    if (! adaptiveFreezing) return;
    if (engine.isPlaying())
    {
        busiestLoad = kf::largest (busiestLoad, engine.cpu());
        for (auto& t : project.tracks) trackPeakLoad[t.id] = kf::largest (trackPeakLoad[t.id], engine.trackCpu (t.id));
    }
}

} // namespace kal

//==============================================================================
// Play Chords (0177).
namespace kal
{

bool Controller::takeChordScope()
{
    ChordScope s;
    if (! range.empty())
    {
        s.tracks = range.tracks;
        s.from = range.from;
        s.to = range.to;
    }
    else
    {
        Tick from = std::numeric_limits<Tick>::max(), to = 0;
        std::set<Id> tracks;
        for (Id id : selectedClips)
        {
            const Track* owner = nullptr;
            if (const auto* c = project.clip (id, &owner); c && owner)
            {
                tracks.insert (owner->id);
                from = std::min (from, c->start);
                to = std::max (to, c->end());
            }
        }
        if (tracks.empty()) return false;
        s.tracks.assign (tracks.begin(), tracks.end());
        s.from = from;
        s.to = to;
    }
    s.chosen = selectedClips;
    s.rangeTracks = range.tracks;
    s.rangeFrom = range.from;
    s.rangeTo = range.to;
    chordScope = s;
    return true;
}

std::set<Id> Controller::chordClips() const
{
    // Every clip on the scope's tracks over its stretch: pieces cut from a clip as it's
    // transposed are in it too.
    std::set<Id> out;
    for (Id t : chordScope.tracks)
        if (const auto* track = project.track (t); track && track->holdsClips() && ! track->isFx())
            for (auto& c : track->clips())
                if (c.start < chordScope.to && c.end() > chordScope.from) out.insert (c.id);
    return out;
}

void Controller::setPlayChords (bool on)
{
    playChords = on;
    chordHeld.clear();
    chordPlayed.clear();
    engine.chordInputOn = on;
    engine.onChordKey = [this] (int pitch, int velocity, bool down) { chordKey (pitch, velocity, down); };
    if (! on) { say ("Play Chords off."); sendChangeMessage(); return; }
    if (! takeChordScope())
    {
        say ("Play Chords: choose clips or a range, then play chords on a MIDI keyboard to replace the chords there in turn.", true);
        sendChangeMessage();
        return;
    }
    const auto list = playchords::slots (project, chordClips(), chordScope.from, chordScope.to);
    int i = playchords::slotAt (list, cursor);
    if (i < 0 || list[(size_t) i].start > cursor + PPQ * 64) i = 0;
    if (! list.empty() && (cursor < list[(size_t) i].start || cursor >= list[(size_t) i].end)) locate (list[(size_t) i].start);
    say ("Play Chords on. Each chord played on a MIDI keyboard replaces the chord at the cursor. "
         + kf::String ((int) list.size()) + (list.size() == 1 ? " chord" : " chords") + " to replace. Click in the ruler to move the cursor.");
    sendChangeMessage();
}

void Controller::chordKey (int pitch, int, bool on)
{
    if (! playChords) return;
    if (on)
    {
        if (chordHeld.empty())
        {
            chordPlayed.clear();
            chordAt = engine.isPlaying() ? playhead() : cursor;   // playing: where the playhead was as the chord began
        }
        chordHeld.insert (pitch);
        if (std::find (chordPlayed.begin(), chordPlayed.end(), pitch) == chordPlayed.end()) chordPlayed.push_back (pitch);
        return;
    }
    chordHeld.erase (pitch);
    if (chordHeld.empty() && ! chordPlayed.empty()) playedChord();
}

void Controller::playedChord()
{
    const auto played = chordPlayed;
    chordPlayed.clear();
    // Chosen something else since: that's what it works on now.
    if (selectedClips != chordScope.chosen || range.tracks != chordScope.rangeTracks || range.from != chordScope.rangeFrom || range.to != chordScope.rangeTo)
        if (! takeChordScope()) { say ("Play Chords: choose clips or a range first.", true); return; }
    const auto clips = chordClips();
    const auto list = playchords::slots (project, clips, chordScope.from, chordScope.to);
    const int i = playchords::slotAt (list, chordAt);
    if (i < 0)   // before the chosen stretch, the first chord; after it, none
    {
        say ("Play Chords: the cursor is past the chosen clips. Click in the ruler to move it.", true);
        return;
    }
    const auto slot = list[(size_t) i];
    playchords::Result r;
    apply ("Play a Chord", [&] (Project& p) { r = playchords::apply (p, clips, slot, played); });
    const kf::String where = kf::String (project.tempo.formatBarBeat (slot.start));
    kf::String said = (r.name.empty() ? kf::String ("A chord") : kf::String (r.name)) + " at " + where + ".";
    if (r.midiNotes == 0 && r.audioPieces == 0) said = "Nothing to revoice at " + where + ": play two notes or more for MIDI chords.";
    else if (r.audioPieces > 0) said << " The audio there moved " << (r.semitones > 0 ? "up " : "down ") << std::abs (r.semitones) << (std::abs (r.semitones) == 1 ? " semitone." : " semitones.");
    if (! engine.isPlaying())
    {
        if (i + 1 < (int) list.size()) { locate (list[(size_t) i + 1].start); said << " Next: " << kf::String (project.tempo.formatBarBeat (list[(size_t) i + 1].start)) << "."; }
        else said << " That was the last one.";
    }
    say (said, false, true);
}

} // namespace kal
