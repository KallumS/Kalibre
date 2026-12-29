// Controller: Playing and recording: play and stop, arming, recording and what's made of a take, and its warnings. (Out of Controller.cpp, 0220.)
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
    if (t->isLauncher()) { say ("Clip Launcher tracks can't be recorded onto."); return; }
    if (t->isFx()) { say ("FX tracks can't be recorded onto."); return; }
    if (how != ArmFor::Audio && t->kind == TrackKind::Summing)
    {
        say ("Armed for audio: a Summing track records the master.");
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
    if (armed.empty()) { say ("Choose a track to record onto.", true); return; }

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
    caughtMidi.clear();
    std::vector<TrackSource*> begun;
    for (auto id : armed)
    {
        // Nothing left over from before.
        if (auto* s = engine.source (id))
        {
            s->tappedFifo.reset();
            s->playedFifo.reset();
            s->midiLost = 0;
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
                         + ". Recording didn't start. Check the available disk space and the folder's permissions.", true);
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
kf::String lostMidi (const kf::String& track, int count)
{
    return track + "'s MIDI take isn't whole: " + kf::String (count) + (count == 1 ? " message was" : " messages were") + " lost while Kalibre was busy. Check its last notes and controllers.";
}
} // namespace

// What each armed track was played, taken out of its lists while there's room in them: they hold a
// minute or two of a controller's moves, and what came after was lost (0248).
void Controller::gatherMidi()
{
    for (auto& t : project.tracks)
    {
        if (! t.armed) continue;
        auto* s = engine.source (t.id);
        if (s == nullptr) continue;
        auto& kept = caughtMidi[t.id];
        const auto take = [] (kf::AbstractFifo& list, const auto& from, std::vector<CaughtMidi::One>& to, const auto& as)
        {
            int s1, n1, s2, n2;
            list.prepareToRead (list.getNumReady(), s1, n1, s2, n2);
            for (int i = 0; i < n1 + n2; ++i) to.push_back (as (from[(size_t) (i < n1 ? s1 + i : s2 + i - n1)]));
            list.finishedRead (n1 + n2);
        };
        take (s->playedFifo, s->played, kept.played, [] (const TrackSource::Played& p) { return CaughtMidi::One { p.ticks, { p.bytes[0], p.bytes[1], p.bytes[2] }, false }; });
        take (s->tappedFifo, s->tapped, kept.tapped, [] (const TrackSource::Tapped& p) { return CaughtMidi::One { p.seconds, { p.bytes[0], p.bytes[1], p.bytes[2] }, p.fromOutput }; });
    }
}

void Controller::watchRecording()
{
    if (wasRecording)
    {
        gatherMidi();
        for (auto& t : project.tracks)
            if (const auto* s = t.armed ? engine.source (t.id) : nullptr; s != nullptr && s->midiLost.load() > 0 && ! caughtMidi[t.id].toldLost)
            {
                caughtMidi[t.id].toldLost = true;
                say (lostMidi (t.name, s->midiLost.load()), true);
            }
    }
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
    for (const auto [device, tooLoud] : engine.brokenDevices())
    {
        const Id id = device;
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
            sayWithAction (name + (tooLoud ? " keeps producing dangerously loud audio and was silenced." : " keeps producing invalid audio and was silenced."), "Load Again", [this, id]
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
        say (name + (tooLoud ? " produced a dangerously loud burst, which was silenced, and was restarted." : " produced invalid audio and was restarted."), true);
    }
}

void Controller::finishRecording()
{
    wasRecording = false;
    engine.setRecording (false);
    gatherMidi();   // the last of it, now nothing more comes
    const auto caught = std::exchange (caughtMidi, {});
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
            const double lead = s->recordLeadSeconds();
            const bool began = s->recordBegan();
            double seconds = 0, sr = 0;
            int channels = 0;
            const bool readable = began && AudioCache::describe (f, seconds, sr, channels);
            if (readable && seconds > lead + 0.05)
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
                // Its first moments belong before where recording began (the master arrives
                // after the graph's delay, 0052; a player hears the song late, and is heard later
                // still, 0228): they're left out.
                if (lead > 0)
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
                made.push_back ({ t.id, looping ? comp::audioPasses (c, seconds - c.audio.sourceStart, project.tempo, project.loop.start, project.loop.end)
                                                : std::vector<Clip> { c } });
            }
            else if (began && ! readable)
            {
                // Never thrown away unasked: it may still be rescued.
                if (! trouble.disk) troubles.push_back (kf::String (t.name) + "'s recording couldn't be read back. It's kept at " + f.getFullPathName() + ".");
            }
            else f.deleteFile();
        }
        if (t.kind == TrackKind::Summing) continue;   // it records sound only
        // Armed for MIDI (decision 0064): what the instrument was played, caught on it
        // (or, if it sent notes of its own, what it sent); with no instrument or MIDI
        // effect, what was played in.
        std::vector<capture::Event> events, tappedIn, tappedOut;
        const auto of = caught.find (t.id);
        static const CaughtMidi none;
        const auto& midiSoFar = of == caught.end() ? none : of->second;
        if (const int lost = s->midiLost.load(); lost > 0) troubles.push_back (lostMidi (t.name, lost));
        for (const auto& p : midiSoFar.tapped)
        {
            capture::Event e;
            e.wallSeconds = p.at;
            e.songTicks = project.tempo.ticksAt (p.at);
            std::memcpy (e.bytes, p.bytes, 3);
            (p.fromOutput ? tappedOut : tappedIn).push_back (e);
        }
        // What was played in, before any plug-in.
        std::vector<capture::Event> playedIn;
        for (const auto& p : midiSoFar.played)
        {
            capture::Event e;
            e.songTicks = p.at;
            e.wallSeconds = project.tempo.secondsAt ((Tick) p.at);
            std::memcpy (e.bytes, p.bytes, 3);
            playedIn.push_back (e);
        }
        const bool sentNotes = std::any_of (tappedOut.begin(), tappedOut.end(), [] (const capture::Event& e) { return (e.bytes[0] & 0xF0) == 0x90; });
        // What the instrument was played holds the track's own clips too: they're
        // not a performance, and are taken out (the UAT: every note came back
        // doubled, decision 0133). An arpeggiator's own notes stay (0064).
        if (t.armedPlugins()) events = sentNotes ? tappedOut : withoutClipNotes (t, project.tempo, tappedIn);
        const bool own = events.empty() || capture::playersOwn (events, playedIn);
        // Armed for MIDI input (decision 0065): what was played in, before any plug-in.
        if (events.empty() && (t.armedPlugins() || t.armedMidiIn())) events = playedIn;
        if (! (t.armedPlugins() || t.armedMidiIn()) || events.empty()) continue;
        Recorded midi { t.id, {} };
        // Played with what was heard, so put where that was in the song (0228); round a loop, a
        // note on its first beat stays in its own pass.
        double from = project.tempo.ticksAt (recordFromSeconds);
        for (auto& played : looping ? comp::midiPasses (events) : std::vector<std::vector<capture::Event>> { events })
        {
            const auto pass = own ? capture::whereHeard (std::move (played), project.tempo, engine.playedLateSeconds(), from) : played;
            from = (double) project.loop.start;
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
    else if (takes > 0) say ("Recorded " + kf::String (takes) + " takes. The newest plays. Drag across another take's lane to use it instead.", false, true);
    else say ("Recorded " + kf::String ((int) made.size()) + (made.size() == 1 ? " take." : " takes."), false, true);
}

} // namespace kal
