// Controller: Tracks as wholes: adding, folders, freezing, routing, and clips made into one or into sound. (Out of Controller.cpp, 0220.)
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
#include "TrackNames.h"

namespace kal
{

//==============================================================================
Id Controller::addTrack (TrackKind kind, const kf::String& name)
{
    Id made = 0;
    const Id after = focusTrack;
    Id parent = 0;
    if (auto* f = focus()) parent = f->isFolder() ? f->id : f->parent;
    auto label = name.isNotEmpty() ? name
               : kind == TrackKind::Track && randomTrackNames ? kf::String (tracknames::twoWords (project, (unsigned int) kf::Random::system().nextInt()))   // 0222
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

Project Controller::aloneInCopy (Id id, const std::set<Id>& onlyClips, bool instrumentsOnly) const
{
    // The whole song, so no other plug-in is unloaded; only this track goes out, at unity.
    Project copy = project;
    for (auto& t : copy.tracks) t.solo = false;
    // Its own two sides, before it's placed among a surround mix's speakers, which its fader still
    // does (0228: the front two of them were all that was heard).
    copy.surround = SurroundFormat::Stereo;
    copy.metronome.on = false;
    auto* t = copy.track (id);
    if (! t) return copy;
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
    // Only what the instruments play: effects (a reverb) bypassed, their delay kept.
    if (instrumentsOnly)
        for (auto& d : t->devices) if (d.role == DeviceRole::AudioFx) d.bypassed = true;
    return copy;
}

bool Controller::renderTrackAudio (Id id, const std::set<Id>& onlyClips, double start, double end, double tail,
                                   const kf::File& out, kf::String& error, bool instrumentsOnly, std::function<void (Project&)> adjust, bool tillSilent)
{
    if (! project.track (id)) { error = "There's no such track."; return false; }
    storeDeviceStates();
    auto copy = aloneInCopy (id, onlyClips, instrumentsOnly);
    if (adjust) adjust (copy);
    const bool ok = engine.renderTrack (copy, id, projectFolder(), out, start, end, tail, error, tillSilent);
    syncEngine();
    return ok;
}

// All of the track's clips, and what rings on after them till it's silent. Its Polarity isn't in
// it: the frozen track's own fader still turns it over (it came out turned over twice; 0221).
bool Controller::renderFrozen (Id id, const kf::File& out, kf::String& error)
{
    const auto* t = project.track (id);
    if (t == nullptr) return false;
    Tick end = 0;
    for (auto& c : t->clips()) end = std::max (end, c.end());
    return renderTrackAudio (id, {}, 0, project.tempo.secondsAt (end), 4.0, out, error, false,
                             [id] (Project& p) { if (auto* x = p.track (id)) x->phaseInvert = false; }, true);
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
    const auto out = recordingsFolder().getNonexistentChildFile (kf::String (t->name) + " frozen", ".wav");
    kf::String error;   // filled by the engine
    if (! renderFrozen (id, out, error))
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
        const auto out = recordingsFolder().getNonexistentChildFile (kf::String (t.name) + " frozen", ".wav");
        kf::String error;   // filled by the engine
        const Id id = t.id;
        if (renderFrozen (id, out, error))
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
        if (! renderTrackAudio (tid, clips, start, end, 4.0, out, error, false, {}, true)) { say ("The clips couldn't be bounced. " + error, true); return; }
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
                t->frontBack = source.frontBack;
                t->output = source.output;
                t->sends = source.sends;
                t->colour = source.colour;
                // What moves its fader and its sends isn't in the sound, so it moves the new one's (0221).
                t->autoMode = source.autoMode;
                for (auto lane : source.automation)
                    if (lane.target.kind == AutoTarget::Kind::Volume || lane.target.kind == AutoTarget::Kind::Pan
                        || lane.target.kind == AutoTarget::Kind::Mute || lane.target.kind == AutoTarget::Kind::SendLevel)
                    {
                        lane.id = p.newId();
                        t->automation.push_back (std::move (lane));
                    }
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

} // namespace kal
