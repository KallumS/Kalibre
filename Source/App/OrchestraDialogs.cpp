#include "Maths.h"
#include "OrchestraDialogs.h"
#include "Uikf.h"
#include "OwnTypes.h"

#include "NoteNames.h"
#include "Runs.h"
#include "Theme.h"

namespace kal::orchestra
{

namespace
{
const kf::String ellipsis = kf::String::fromUTF8 ("\xe2\x80\xa6");

std::vector<Id> chosenOrFocus (Controller& c)
{
    std::vector<Id> ids;
    for (auto& t : c.project.tracks)
        if (std::find (c.selectedTracks.begin(), c.selectedTracks.end(), t.id) != c.selectedTracks.end()) ids.push_back (t.id);
    if (ids.empty() && c.focusTrack != 0) ids.push_back (c.focusTrack);
    return ids;
}
} // namespace

//==============================================================================
void renameTracks (Controller& c)
{
    const auto ids = chosenOrFocus (c);
    if (ids.empty()) { c.say ("Choose tracks to rename first.", true); return; }
    const auto* first = c.project.track (ids.front());
    kf::String base = first ? kf::String (first->name) : kf::String ("Track");
    // "Horn 1" suggests "Horn".
    base = base.trimCharactersAtEnd ("0123456789").trim();
    kf::ui::Question w (own (ids.size() == 1 ? "Rename the Track" : "Rename " + kf::String ((int) ids.size()) + " Tracks"), own (ids.size() == 1 ? kf::String ("New name:") : "Tracks are numbered in order: Horn 1, Horn 2" + ellipsis));
    w.addText ("name", own (base));
    w.addButton ("Rename", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, ids] (int r, const kf::ui::Question& asked)
    {
        if (r == 1) c.renameTracks (ids, asked.text ("name"));
    });
}

void duplicateSeveralTimes (Controller& c)
{
    const auto ids = chosenOrFocus (c);
    if (ids.empty()) { c.say ("Choose tracks to duplicate first.", true); return; }
    kf::ui::Question w ("Duplicate Several Times", "Number of copies of each chosen track:");
    w.addText ("copies", "3");
    w.addButton ("Duplicate", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, ids] (int r, const kf::ui::Question& asked)
    {
        if (r == 1) c.duplicateTracks (ids, kf::limit (1, 64, asked.text ("copies").getIntValue()));
    });
}

void playableRange (Controller& c)
{
    const auto ids = chosenOrFocus (c);
    if (ids.empty()) { c.say ("Choose a track first.", true); return; }
    const auto* t = c.project.track (ids.front());
    const auto range = t ? notetools::rangeOf (*t) : notetools::PlayRange {};
    const kf::String by = t && t->rangeLow < 0 && range.known() ? " (as its name, " + kf::String (notetools::instrumentIn (t->name)) + ", says)" : kf::String();
    kf::ui::Question w ("Playable Range", own ("The lowest and highest notes the instrument plays" + by
                   + ". The piano roll dims the keys outside them. Leave both empty for what the track's name says."));
    w.addText ("low", own (range.known() ? kf::String (notes::name (range.low)) : kf::String()), "Lowest");
    w.addText ("high", own (range.known() ? kf::String (notes::name (range.high)) : kf::String()), "Highest");
    w.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, ids] (int r, const kf::ui::Question& asked)
    {
        if (r != 1) return;
        const auto lo = asked.text ("low").trim(), hi = asked.text ("high").trim();
        if (lo.isEmpty() && hi.isEmpty()) { c.setRange (ids, -1, -1); return; }
        const int a = notes::parse (lo.toStdString()), b = notes::parse (hi.toStdString());
        if (a < 0 || b < 0) { c.say ("Enter each as a note: C1, F#5, Bb2 (middle C is C3).", true); return; }
        c.setRange (ids, a, b);
    });
}

//==============================================================================
void runDialog (Controller& c, bool editChosen)
{
    const auto* clip = c.clip();
    if (! clip || ! clip->isMidi()) { c.say ("Choose a MIDI clip for the run first.", true); return; }
    Run r;
    const Run* chosen = editChosen ? c.chosenRun() : nullptr;
    if (chosen) r = *chosen;
    else
    {
        // From the chosen note, if there's one, up an octave over a beat from the cursor.
        r.start = std::max<Tick> (0, c.cursor - (clip->start - clip->offset));
        for (auto& n : clip->midi.notes) if (c.selectedNotes.count (n.id)) { r.from = n.pitch; r.start = n.start; break; }
        r.to = std::min (127, r.from + 12);
        r.length = PPQ;
    }
    kf::ui::Question w (kf::String (chosen ? "Edit the Run" : "Add a Run"), "A fast line between two notes. Middle C is C3.");
    w.addText ("from", own (kf::String (notes::name (r.from))), "From");
    w.addText ("to", own (kf::String (notes::name (r.to))), "To");
    w.addText ("beats", own (kf::String ((double) r.length / PPQ, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd (".")), "Length in Beats");
    std::vector<kf::String> scales;
    for (auto s : runs::allScales) scales.push_back (runs::name (s));
    w.addChoice ("scale", scales, "Through");
    w.choose ("scale", (int) r.scale);
    w.addText ("v0", own (kf::String (r.velocityFrom)), "Starting Velocity");
    w.addText ("v1", own (kf::String (r.velocityTo)), "Ending Velocity");
    w.addButton (kf::String (chosen ? "Change" : "Add"), 1, kf::ui::Question::Key::returnKey);
    if (chosen) w.addButton ("Make Ordinary Notes", 2);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, r, chosen = chosen != nullptr] (int result, const kf::ui::Question& asked)
    {
        if (result == 2) { c.runToNotes (r.id); return; }
        if (result != 1) return;
        auto run = r;
        const int a = notes::parse (asked.text ("from").toStdString());
        const int b = notes::parse (asked.text ("to").toStdString());
        if (a < 0 || b < 0) { c.say ("Enter the run's ends as notes: C3, F#4, Bb2 (middle C is C3).", true); return; }
        run.from = a;
        run.to = b;
        run.length = std::max<Tick> (PPQ / 16, (Tick) std::llround (asked.text ("beats").getDoubleValue() * PPQ));
        run.scale = runs::allScales[kf::limit (0, 6, asked.chosen ("scale"))];
        run.velocityFrom = kf::limit (1, 127, asked.text ("v0").getIntValue());
        run.velocityTo = kf::limit (1, 127, asked.text ("v1").getIntValue());
        if (chosen) c.changeRun (run); else c.addRun (run);
    });
}

//==============================================================================
void typeChord (Controller& c, Tick start, Tick end, const kf::String& now)
{
    const auto where = kf::String (c.project.tempo.formatBarBeat (start)) + " to " + kf::String (c.project.tempo.formatBarBeat (end));
    // Over a chord that's there: the notes and audio under it can follow (0233).
    const bool change = now.isNotEmpty() && ! c.clipsOfChord (start, end).empty();
    kf::ui::Question w (kf::String (change ? "Change Chord" : "Type a Chord"), own (change ? where + ". The notes and audio change to fit the new chord."
                   : "From " + where + ": Cm7, F#dim, Bbsus4, G7b9, C/E. Leave empty to use the detected chord."));
    w.addText ("chord", own (now));
    if (change) w.addButton ("Change", 2, kf::ui::Question::Key::returnKey);
    if (change) w.addButton ("Name Only", 1);
    else w.addButton ("Type", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, start, end, now] (int r, const kf::ui::Question& asked)
    {
        const auto name = asked.text ("chord").trim();
        if (r == 1 || (r == 2 && name.isEmpty())) c.typeChord (start, end, name);
        else if (r == 2 && name != now.trim()) c.changeChord (start, end, now, name);
    });
}

kf::ui::Menu revoiceMenu (Controller& c, Tick from, Tick to, bool typed)
{
    kf::ui::Menu m;
    using R = chords::Revoice;
    m.addItem ("Invert Up", [&c, from, to] { c.revoice (from, to, R::InvertUp); });
    m.addItem ("Invert Down", [&c, from, to] { c.revoice (from, to, R::InvertDown); });
    m.addItem ("Open the Voicing", [&c, from, to] { c.revoice (from, to, R::Open); });
    m.addItem ("Close the Voicing", [&c, from, to] { c.revoice (from, to, R::Close); });
    m.addItem ("Fit to the Typed Chord", typed, false, [&c, from, to] { c.revoice (from, to, R::FitToChord); });
    m.addItem ("Smooth the Voice Leading", [&c, from, to] { c.revoice (from, to, R::VoiceLeading); });
    return m;
}

//==============================================================================
namespace
{
const char* whatNames[] { "The Mix", "Every Track", "Stems That Add Up to the Mix", "A Seamless Loop of the Loop Range", "The MIDI", "The Notation (MusicXML)" };

kf::String describe (const ExportJob& j)
{
    kf::String s = kf::String (j.name) + ": " + whatNames[(int) j.what];
    const bool audio = j.what != ExportJob::What::Midi && j.what != ExportJob::What::MusicXml;
    if (audio)
    {
        if (j.what == ExportJob::What::AddingStems) s << ", 32-bit float WAV";
        else
        {
            const int bits = Engine::depthFor (j.format, j.bitDepth);
            s << ", " << kf::String (j.format).toUpperCase() << (j.format == "mp3" ? kf::String() : ", " + kf::String (bits) + (bits == 32 ? "-bit float" : "-bit"));
        }
        if (j.what != ExportJob::What::Loop) s << (j.span == ExportJob::Span::Loop ? ", the loop range" : ", the whole song");
        if (j.loudness < 0) s << ", " << ui::number (j.loudness, 0) << " LUFS";
    }
    return s;
}

void addExport (Controller& c, std::function<void()> then)
{
    kf::ui::Question w ("Add an Export", "Kept with the project for Export Everything.");
    w.addText ("name", "Mix", "Name");
    std::vector<kf::String> whats;
    for (auto* n : whatNames) whats.push_back (n);
    w.addChoice ("what", whats, "What");
    w.choose ("what", 0);
    w.addChoice ("format", { "WAV", "AIFF", "FLAC", "MP3" }, "Format");
    w.choose ("format", 0);
    w.addChoice ("bits", { "16-bit", "24-bit", "32-bit Float (WAV; AIFF and FLAC are 24-bit)" }, "Bit Depth");
    w.choose ("bits", 1);
    w.addChoice ("span", { "The Whole Song", "The Loop Range" }, "Range");
    w.choose ("span", 0);
    w.addChoice ("loud", { "As It Is", "-14 LUFS (Streaming)", "-16 LUFS (Apple Music)", "-23 LUFS (Broadcast)" }, "Loudness");
    w.choose ("loud", 0);
    w.addTick ("Record the Tail", true);
    w.addButton ("Add", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, then] (int r, const kf::ui::Question& asked)
    {
        ExportJob j;
        j.name = asked.text ("name").trim().toStdString();
        if (j.name.empty()) j.name = "Export";
        j.what = (ExportJob::What) kf::limit (0, 5, asked.chosen ("what"));
        const char* formats[] { "wav", "aiff", "flac", "mp3" };
        j.format = formats[kf::limit (0, 3, asked.chosen ("format"))];
        const int bits[] { 16, 24, 32 };
        j.bitDepth = bits[kf::limit (0, 2, asked.chosen ("bits"))];
        j.bitDepth = Engine::depthFor (j.format, j.bitDepth);
        j.span = asked.chosen ("span") == 1 ? ExportJob::Span::Loop : ExportJob::Span::Song;
        const double louds[] { 0, -14, -16, -23 };
        j.loudness = louds[kf::limit (0, 3, asked.chosen ("loud"))];
        j.ringOut = asked.ticked ("Record the Tail");
        if (r == 1) c.apply ("Add to the Export Queue", [j] (Project& p) { p.exportQueue.push_back (j); });
        if (then) then();
    });
}
} // namespace


kf::ui::Question exportQueueWindow (const Controller& c)
{
    std::vector<kf::String> lines;
    for (auto& j : c.project.exportQueue) lines.push_back (kf::String ((int) lines.size() + 1) + ". " + describe (j));
    if (lines.empty()) lines.push_back ("Nothing yet.");
    kf::ui::Question w ("Export Queue", "Exports kept with the project, repeated together.");
    w.addLines (lines, 8, 460);   // a list of a fixed size that scrolls: the buttons stay where they are (0169)
    w.fields().back().name = "Exports";
    // Always the same four buttons, so each stays where it is; dimmed when there's nothing to do.
    const bool any = ! c.project.exportQueue.empty();
    w.addButton ("Add an Export" + ellipsis, 1);
    w.addButton ("Take the Last One Out", 2);
    w.addButton ("Export Everything" + ellipsis, 3, kf::ui::Question::Key::returnKey);
    w.addButton ("Close", 0, kf::ui::Question::Key::escapeKey);
    w.setEnabled (2, any);
    w.setEnabled (3, any);
    return w;
}

kf::ui::Question exportNotesWindow (const std::vector<kf::String>& notes)
{
    kf::ui::Question said ("Export Queue", "The exports are done, with notes:");
    said.addLines (notes, 10, 560, true);
    said.addButton ("OK", 0, kf::ui::Question::Key::returnKey);
    return said;
}

void exportQueue (Controller& c, uikf::FilePanels& chooser)
{
    uikf::ask (exportQueueWindow (c), [&c, &chooser] (int r, const kf::ui::Question&)
    {
        if (r == 1) addExport (c, [&c, &chooser] { exportQueue (c, chooser); });
        if (r == 2 && ! c.project.exportQueue.empty())
        {
            const kf::String gone = c.project.exportQueue.empty() ? kf::String() : kf::String (c.project.exportQueue.back().name);
            c.apply ("Take Out of the Export Queue", [] (Project& p) { if (! p.exportQueue.empty()) p.exportQueue.pop_back(); });
            c.say ("Removed " + gone.quoted() + " from the export queue.", false, true);   // with Undo (the UAT)
            exportQueue (c, chooser);
        }
        if (r == 3 && ! c.project.exportQueue.empty())
        {
            chooser.open ({ kf::ui::FilePanel::Kind::folder, "Choose where the exports go", own (c.projectFolder()) }, [&c] (const kf::ui::FilePanel::Chosen& fc)
            {
                if (! fc.getResult().isDirectory()) return;
                c.say ("Exporting" + ellipsis);
                kf::messages::post ([&c, f = fc.getResult()]
                {
                    c.runExportQueue (f);
                    if (c.exportNotes.empty()) return;
                    // All of what there is to say of them: the message line hasn't the room (0221).
                    uikf::ask (exportNotesWindow (c.exportNotes), [] (int, const kf::ui::Question&) {});
                });
            });
        }
    });
}

//==============================================================================
void rememberLibrary (Controller& c)
{
    const auto* t = c.focus();
    if (! t) { c.say ("Choose a track set up for its library first.", true); return; }
    kf::ui::Question w ("Remember This Library's Settings", own ("Keeps the articulation map, delay (" + ui::number (t->delayMs, 0) + " ms) and range, for every track that plays this library. "
                   "Library name, as in its tracks or plug-in (CSS, BBCSO, Spitfire Strings):"));
    w.addText ("library", own (c.libraryNameFor (t->id)));
    w.addButton ("Remember", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    const Id id = t->id;
    uikf::ask (w, [&c, id] (int r, const kf::ui::Question& asked)
    {
        if (r == 1) c.rememberLibrarySettings (id, asked.text ("library"));
    });
}

void importLibrary (Controller& c, uikf::FilePanels& chooser)
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Bring in library settings someone shared", own (kf::File::getSpecialLocation (kf::File::userDocumentsDirectory)), "*.json" }, [&c] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult().existsAsFile()) c.importLibraryDatabase (fc.getResult());
    });
}

void shareLibrary (Controller& c, uikf::FilePanels& chooser)
{
    chooser.open ({ kf::ui::FilePanel::Kind::save, "Save the library settings, to share", own (kf::File::getSpecialLocation (kf::File::userDocumentsDirectory).getChildFile ("Library Settings.json")), "*.json" }, [&c] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() != kf::File()) c.exportLibraryDatabase (fc.getResult().withFileExtension (".json"));
    });
}

//==============================================================================

void giveNotes (Controller& c)
{
    const Track* owner = nullptr;
    const auto* clip = c.project.clip (c.selectedClip, &owner);
    if (! clip || ! clip->isMidi() || c.selectedNotes.empty() || ! owner)
    {
        c.say ("Choose notes in a MIDI clip first. The Select menu can choose them by chord degree or line.", true);
        return;
    }
    // A tick for each track the notes can go to, its folder's name before it: "Strings: Violin 1".
    std::vector<kf::String> names;
    std::vector<Id> ids;
    for (auto& t : c.project.tracks)
    {
        if (t.kind != TrackKind::Track || t.id == owner->id) continue;
        kf::String name (t.name);
        if (const auto* f = c.project.track (t.parent)) name = kf::String (f->name) + ": " + name;
        names.push_back (name);
        ids.push_back (t.id);
    }
    if (ids.empty())
    {
        c.say ("No other tracks to give the notes to.", true);
        return;
    }
    const int n = (int) c.selectedNotes.size();
    kf::ui::Question w ("Give the Chosen Notes To", own (kf::String (n) + (n == 1 ? " note" : " notes") + " copied to each chosen track, at the same position."));
    w.addTicks ("Tracks", names, 10, 380);
    w.addTick ("Take Them Out of This Clip", false);
    w.addButton ("Give", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, ids] (int r, const kf::ui::Question& asked)
    {
        std::vector<Id> tracks;
        const auto on = asked.tickedIn ("Tracks");
        for (size_t i = 0; i < on.size() && i < ids.size(); ++i) if (on[i]) tracks.push_back (ids[i]);
        const bool moving = asked.ticked ("Take Them Out of This Clip");
        if (r != 1) return;
        if (tracks.empty()) { c.say ("Choose at least one track.", true); return; }
        c.giveChosenNotes (tracks, moving);
    });
}

void saveTrackPreset (Controller& c, Id clicked)
{
    // Right-clicked: that track, with the others chosen if it's one of them.
    auto ids = chosenOrFocus (c);
    if (clicked != 0 && std::find (ids.begin(), ids.end(), clicked) == ids.end()) ids = { clicked };
    if (ids.empty()) { c.say ("Choose tracks for the preset first.", true); return; }
    const auto* first = c.project.track (ids.front());
    kf::ui::Question w ("Save a Track Preset", kf::String (ids.size() == 1 ? "Keeps the track's" : "Keeps the chosen tracks'") + " plug-ins, sends, returns, routing and delays, without clips. "
                   "A folder includes everything in it.");
    w.addText ("name", own (first ? kf::String (first->name) : kf::String ("My Tracks")));
    w.addButton ("Save", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [&c, ids] (int r, const kf::ui::Question& asked)
    {
        const auto name = kf::File::createLegalFileName (asked.text ("name").trim());
        if (r != 1 || name.isEmpty()) return;
        const auto f = c.trackPresetsFolder().getChildFile (name + ".kalibretrack");
        if (! f.existsAsFile()) { c.saveTrackPreset (ids, f); return; }
        kf::ui::Question again ("Replace the track preset " + name.quoted() + "?", "A preset with this name already exists.");
        again.addButton ("Replace", 1, kf::ui::Question::Key::returnKey);
        again.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        uikf::ask (again, [&c, ids, f] (int yes, const kf::ui::Question&) { if (yes == 1) c.saveTrackPreset (ids, f); });
    });
}

kf::ui::Menu trackPresetsMenu (Controller& c)
{
    kf::ui::Menu m;
    m.addItem ("Save the Chosen Tracks as a Preset" + ellipsis, [&c] { saveTrackPreset (c); });
    m.addSeparator();
    const auto found = c.trackPresets();
    for (auto& f : found) m.addItem (f.getFileNameWithoutExtension(), [&c, f] { c.loadTrackPreset (f); });
    if (found.empty()) m.addItem ("No Track Presets", false, false, [] {});
    m.addSeparator();
    m.addItem (kf::String (ui::words().showInFiles).replace ("Show in", "Show Track Presets in"), [&c] { c.trackPresetsFolder().revealToUser(); });
    return m;
}

} // namespace kal::orchestra
