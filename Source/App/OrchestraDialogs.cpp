#include "OrchestraDialogs.h"
#include "UiJuce.h"
#include "OwnTypes.h"

#include "NoteNames.h"
#include "Runs.h"
#include "Theme.h"

namespace kal::orchestra
{
using namespace juce;

namespace
{
const kf::String ellipsis = kf::String::fromUTF8 ("\xe2\x80\xa6");

AlertWindow* ask (const kf::String& title, const kf::String& message)
{
    return new AlertWindow (toJuce (title), toJuce (message), MessageBoxIconType::NoIcon);
}

ToggleButton* tick (AlertWindow* w, const kf::String& name, bool on)
{
    auto* b = new ToggleButton (toJuce (name));
    b->setName ({});
    b->setTitle (toJuce (name));
    b->setToggleState (on, dontSendNotification);
    b->setSize (320, 24);
    w->addCustomComponent (b);
    return b;
}

void deleteTicks (AlertWindow* w)
{
    for (int i = w->getNumCustomComponents(); --i >= 0;) delete w->getCustomComponent (i);
}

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
    if (ids.empty()) { c.say ("Choose the tracks to name first.", true); return; }
    const auto* first = c.project.track (ids.front());
    kf::String base = first ? kf::String (first->name) : kf::String ("Track");
    // "Horn 1" suggests "Horn".
    base = base.trimCharactersAtEnd ("0123456789").trim();
    auto* w = ask (ids.size() == 1 ? "Rename the Track" : "Rename " + kf::String ((int) ids.size()) + " Tracks",
                   ids.size() == 1 ? kf::String ("Its new name:") : "One name for them all, numbered in their order: Horn becomes Horn 1, Horn 2" + ellipsis);
    w->addTextEditor ("name", toJuce (base));
    w->addButton ("Rename", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, ids] (int r)
    {
        if (r == 1) c.renameTracks (ids, w->getTextEditorContents ("name"));
    }), true);
}

void duplicateSeveralTimes (Controller& c)
{
    const auto ids = chosenOrFocus (c);
    if (ids.empty()) { c.say ("Choose the tracks to copy first.", true); return; }
    auto* w = ask ("Duplicate Several Times", "How many copies of each chosen track? Each copy is numbered on from its track's name.");
    w->addTextEditor ("copies", "3");
    w->addButton ("Duplicate", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, ids] (int r)
    {
        if (r == 1) c.duplicateTracks (ids, jlimit (1, 64, w->getTextEditorContents ("copies").getIntValue()));
    }), true);
}

void playableRange (Controller& c)
{
    const auto ids = chosenOrFocus (c);
    if (ids.empty()) { c.say ("Choose a track first.", true); return; }
    const auto* t = c.project.track (ids.front());
    const auto range = t ? notetools::rangeOf (*t) : notetools::PlayRange {};
    const kf::String by = t && t->rangeLow < 0 && range.known() ? " (as its name, " + kf::String (notetools::instrumentIn (t->name)) + ", says)" : kf::String();
    auto* w = ask ("Playable Range", "The lowest and highest notes the instrument plays" + by
                   + ". The piano roll dims the keys outside them. Leave both empty for what the track's name says.");
    w->addTextEditor ("low", range.known() ? juce::String (notes::name (range.low)) : juce::String(), "Lowest");
    w->addTextEditor ("high", range.known() ? juce::String (notes::name (range.high)) : juce::String(), "Highest");
    w->addButton ("Set", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, ids] (int r)
    {
        if (r != 1) return;
        const auto lo = w->getTextEditorContents ("low").trim(), hi = w->getTextEditorContents ("high").trim();
        if (lo.isEmpty() && hi.isEmpty()) { c.setRange (ids, -1, -1); return; }
        const int a = notes::parse (lo.toStdString()), b = notes::parse (hi.toStdString());
        if (a < 0 || b < 0) { c.say ("Write each as a note: C1, F#5, Bb2 (middle C is C3).", true); return; }
        c.setRange (ids, a, b);
    }), true);
}

//==============================================================================
void runDialog (Controller& c, bool editChosen)
{
    const auto* clip = c.clip();
    if (! clip || ! clip->isMidi()) { c.say ("Choose a MIDI clip first: the run goes into it.", true); return; }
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
    auto* w = ask (chosen ? "Edit the Run" : "Add a Run",
                   "A fast line from one note to another, as one thing: change it here again later. Middle C is C3.");
    w->addTextEditor ("from", juce::String (notes::name (r.from)), "From");
    w->addTextEditor ("to", juce::String (notes::name (r.to)), "To");
    w->addTextEditor ("beats", juce::String ((double) r.length / PPQ, 3).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."), "Length in Beats");
    StringArray scales;
    for (auto s : runs::allScales) scales.add (juce::String (runs::name (s)));
    w->addComboBox ("scale", scales, "Through");
    w->getComboBoxComponent ("scale")->setSelectedItemIndex ((int) r.scale, dontSendNotification);
    w->addTextEditor ("v0", juce::String (r.velocityFrom), "Starting Velocity");
    w->addTextEditor ("v1", juce::String (r.velocityTo), "Ending Velocity");
    w->addButton (chosen ? "Change" : "Add", 1, KeyPress (KeyPress::returnKey));
    if (chosen) w->addButton ("Make Ordinary Notes", 2);
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, r, chosen = chosen != nullptr] (int result)
    {
        if (result == 2) { c.runToNotes (r.id); return; }
        if (result != 1) return;
        auto run = r;
        const int a = notes::parse (w->getTextEditorContents ("from").toStdString());
        const int b = notes::parse (w->getTextEditorContents ("to").toStdString());
        if (a < 0 || b < 0) { c.say ("Write the run's ends as notes: C3, F#4, Bb2 (middle C is C3).", true); return; }
        run.from = a;
        run.to = b;
        run.length = std::max<Tick> (PPQ / 16, (Tick) std::llround (w->getTextEditorContents ("beats").getDoubleValue() * PPQ));
        run.scale = runs::allScales[jlimit (0, 6, w->getComboBoxComponent ("scale")->getSelectedItemIndex())];
        run.velocityFrom = jlimit (1, 127, w->getTextEditorContents ("v0").getIntValue());
        run.velocityTo = jlimit (1, 127, w->getTextEditorContents ("v1").getIntValue());
        if (chosen) c.changeRun (run); else c.addRun (run);
    }), true);
}

//==============================================================================
void typeChord (Controller& c, Tick start, Tick end, const kf::String& now)
{
    auto* w = ask ("Type a Chord", "From " + kf::String (c.project.tempo.formatBarBeat (start)) + " to " + kf::String (c.project.tempo.formatBarBeat (end))
                   + ": Cm7, F#dim, Bbsus4, G7b9, C/E. Empty gives it back to the chords Kalibre hears.");
    w->addTextEditor ("chord", toJuce (now));
    w->addButton ("Type", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, start, end] (int r)
    {
        if (r == 1) c.typeChord (start, end, w->getTextEditorContents ("chord"));
    }), true);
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
        else s << ", " << kf::String (j.format).toUpperCase() << (j.format == "mp3" ? kf::String() : ", " + kf::String (j.bitDepth) + (j.bitDepth == 32 ? "-bit float" : "-bit"));
        if (j.what != ExportJob::What::Loop) s << (j.span == ExportJob::Span::Loop ? ", the loop range" : ", the whole song");
        if (j.loudness < 0) s << ", " << ui::number (j.loudness, 0) << " LUFS";
    }
    return s;
}

void addExport (Controller& c, std::function<void()> then)
{
    auto* w = ask ("Add an Export", "Kept with the song: Export Everything does it again, each time.");
    w->addTextEditor ("name", "Mix", "Name");
    StringArray whats;
    for (auto* n : whatNames) whats.add (n);
    w->addComboBox ("what", whats, "What");
    w->getComboBoxComponent ("what")->setSelectedItemIndex (0, dontSendNotification);
    w->addComboBox ("format", { "WAV", "AIFF", "FLAC", "MP3" }, "Format");
    w->getComboBoxComponent ("format")->setSelectedItemIndex (0, dontSendNotification);
    w->addComboBox ("bits", { "16-bit", "24-bit", "32-bit Float" }, "Bit Depth");
    w->getComboBoxComponent ("bits")->setSelectedItemIndex (1, dontSendNotification);
    w->addComboBox ("span", { "The Whole Song", "The Loop Range" }, "Range");
    w->getComboBoxComponent ("span")->setSelectedItemIndex (0, dontSendNotification);
    w->addComboBox ("loud", { "As It Is", "-14 LUFS (Streaming)", "-16 LUFS (Apple Music)", "-23 LUFS (Broadcast)" }, "Loudness");
    w->getComboBoxComponent ("loud")->setSelectedItemIndex (0, dontSendNotification);
    auto* tail = tick (w, "Record the Tail", true);
    w->addButton ("Add", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, tail, then] (int r)
    {
        ExportJob j;
        j.name = w->getTextEditorContents ("name").trim().toStdString();
        if (j.name.empty()) j.name = "Export";
        j.what = (ExportJob::What) jlimit (0, 5, w->getComboBoxComponent ("what")->getSelectedItemIndex());
        const char* formats[] { "wav", "aiff", "flac", "mp3" };
        j.format = formats[jlimit (0, 3, w->getComboBoxComponent ("format")->getSelectedItemIndex())];
        const int bits[] { 16, 24, 32 };
        j.bitDepth = bits[jlimit (0, 2, w->getComboBoxComponent ("bits")->getSelectedItemIndex())];
        if (j.format == "flac" && j.bitDepth == 32) j.bitDepth = 24;
        j.span = w->getComboBoxComponent ("span")->getSelectedItemIndex() == 1 ? ExportJob::Span::Loop : ExportJob::Span::Song;
        const double louds[] { 0, -14, -16, -23 };
        j.loudness = louds[jlimit (0, 3, w->getComboBoxComponent ("loud")->getSelectedItemIndex())];
        j.ringOut = tail->getToggleState();
        deleteTicks (w);
        if (r == 1) c.apply ("Add to the Export Queue", [j] (Project& p) { p.exportQueue.push_back (j); });
        if (then) then();
    }), true);
}
} // namespace

namespace
{
// The queue, a line an export, in a list of a fixed size that scrolls when the
// queue is long: the window and its buttons stay where they are, however many
// exports or how long their names (the UAT, decision 0169).
struct QueueList : public Viewport
{
    static constexpr int rowHeight = 22, rows = 8, width = 460;

    struct Lines : public Component
    {
        StringArray lines;
        void paint (Graphics& g) override
        {
            auto& lf = getLookAndFeel();
            g.setColour (lf.findColour (AlertWindow::textColourId));
            g.setFont (lf.getAlertWindowMessageFont());
            for (int i = 0; i < lines.size(); ++i)
                g.drawText (lines[i], 4, i * rowHeight, getWidth() - 8, rowHeight, Justification::centredLeft, true);
        }
    };

    explicit QueueList (const StringArray& lines)
    {
        auto* l = new Lines();
        l->lines = lines;
        l->setSize (width - getScrollBarThickness(), jmax (1, lines.size()) * rowHeight);
        setViewedComponent (l, true);
        setScrollBarsShown (true, false);
        setSize (width, rows * rowHeight);
        setTitle ("Exports");
    }
};
} // namespace

AlertWindow* exportQueueWindow (const Controller& c)
{
    StringArray lines;
    for (auto& j : c.project.exportQueue) lines.add (juce::String (lines.size() + 1) + ". " + toJuce (describe (j)));
    if (lines.isEmpty()) lines.add ("Nothing yet.");
    auto* w = ask ("Export Queue", "The exports you make each time (the mix, the stems, a loop), done again in one go.");
    w->addCustomComponent (new QueueList (lines));
    // Always the same four buttons, so each stays where it is; dimmed when there's nothing to do.
    const bool any = ! c.project.exportQueue.empty();
    w->addButton (toJuce ("Add an Export" + ellipsis), 1);
    w->addButton ("Take the Last One Out", 2);
    w->addButton (toJuce ("Export Everything" + ellipsis), 3, KeyPress (KeyPress::returnKey));
    w->addButton ("Close", 0, KeyPress (KeyPress::escapeKey));
    w->getButton (1)->setEnabled (any);
    w->getButton (2)->setEnabled (any);
    return w;
}

void exportQueue (Controller& c, std::unique_ptr<FileChooser>& chooser)
{
    auto* w = exportQueueWindow (c);
    ui::present (w, ModalCallbackFunction::create ([&c, &chooser, w] (int r)
    {
        for (int k = w->getNumCustomComponents(); --k >= 0;) delete w->getCustomComponent (k);
        if (r == 1) addExport (c, [&c, &chooser] { exportQueue (c, chooser); });
        if (r == 2 && ! c.project.exportQueue.empty())
        {
            const kf::String gone = c.project.exportQueue.empty() ? kf::String() : kf::String (c.project.exportQueue.back().name);
            c.apply ("Take Out of the Export Queue", [] (Project& p) { if (! p.exportQueue.empty()) p.exportQueue.pop_back(); });
            c.say ("Took " + gone.quoted() + " out of the export queue.", false, true);   // with Undo (the UAT)
            exportQueue (c, chooser);
        }
        if (r == 3 && ! c.project.exportQueue.empty())
        {
            chooser = std::make_unique<FileChooser> ("Choose where the exports go", c.projectFolder());
            chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [&c] (const FileChooser& fc)
            {
                if (! fc.getResult().isDirectory()) return;
                c.say ("Exporting" + ellipsis);
                MessageManager::callAsync ([&c, f = fc.getResult()] { c.runExportQueue (f); });
            });
        }
    }), true);
}

//==============================================================================
void rememberLibrary (Controller& c)
{
    const auto* t = c.focus();
    if (! t) { c.say ("Choose the track that's set up for its library first.", true); return; }
    auto* w = ask ("Remember This Library's Settings",
                   "Its articulation map, its delay (" + ui::number (t->delayMs, 0) + " ms) and its range, kept for every track that plays this library. "
                   "Name the library as its tracks or its plug-in are named (CSS, BBCSO, Spitfire Strings):");
    w->addTextEditor ("library", c.libraryNameFor (t->id));
    w->addButton ("Remember", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    const Id id = t->id;
    ui::present (w, ModalCallbackFunction::create ([&c, w, id] (int r)
    {
        if (r == 1) c.rememberLibrarySettings (id, w->getTextEditorContents ("library"));
    }), true);
}

void importLibrary (Controller& c, std::unique_ptr<FileChooser>& chooser)
{
    chooser = std::make_unique<FileChooser> ("Bring in library settings someone shared", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.json");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [&c] (const FileChooser& fc)
    {
        if (fc.getResult().existsAsFile()) c.importLibraryDatabase (fc.getResult());
    });
}

void shareLibrary (Controller& c, std::unique_ptr<FileChooser>& chooser)
{
    chooser = std::make_unique<FileChooser> ("Save the library settings, to share", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("Library Settings.json"), "*.json");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [&c] (const FileChooser& fc)
    {
        if (fc.getResult() != juce::File()) c.exportLibraryDatabase (fc.getResult().withFileExtension (".json"));
    });
}

//==============================================================================
namespace
{
// Give To's list: a tick for each track the notes can go to, in a box that scrolls
// (a template's hundreds of tracks keep the window one size, as the export queue's).
struct TrackTicks : public Viewport
{
    static constexpr int rowHeight = 26, rows = 10, width = 380;
    std::vector<std::pair<Id, ToggleButton*>> ticks;

    TrackTicks (const Project& p, Id except)
    {
        auto* list = new Component();
        int y = 0;
        for (auto& t : p.tracks)
        {
            if (t.kind != TrackKind::Track || t.id == except) continue;
            // Its folder's name before it: "Strings: Violin 1".
            kf::String name (t.name);
            if (const auto* f = p.track (t.parent)) name = kf::String (f->name) + ": " + name;
            auto* b = new ToggleButton (toJuce (name));
            b->setBounds (4, y, width - 24, rowHeight);
            list->addAndMakeVisible (b);
            ticks.push_back ({ t.id, b });
            y += rowHeight;
        }
        list->setSize (width - getScrollBarThickness(), std::max (rowHeight, y));
        setViewedComponent (list, true);
        setScrollBarsShown (true, false);
        setSize (width, rows * rowHeight);
        setTitle ("Tracks");
    }
    ~TrackTicks() override
    {
        if (auto* list = getViewedComponent()) list->deleteAllChildren();
    }
    std::vector<Id> chosen() const
    {
        std::vector<Id> out;
        for (auto& [id, b] : ticks) if (b->getToggleState()) out.push_back (id);
        return out;
    }
};
} // namespace

void giveNotes (Controller& c)
{
    const Track* owner = nullptr;
    const auto* clip = c.project.clip (c.selectedClip, &owner);
    if (! clip || ! clip->isMidi() || c.selectedNotes.empty() || ! owner)
    {
        c.say ("Choose notes in a MIDI clip first (the Select menu chooses a chord's top notes, its roots, a line...), then give them to tracks.", true);
        return;
    }
    auto* list = new TrackTicks (c.project, owner->id);
    if (list->ticks.empty())
    {
        delete list;
        c.say ("There are no other tracks to give the notes to: add the instruments' tracks first.", true);
        return;
    }
    const int n = (int) c.selectedNotes.size();
    auto* w = ask ("Give the Chosen Notes To", "The " + kf::String (n) + (n == 1 ? " note" : " notes")
                   + " chosen, copied to each track ticked at the same place in the song: into its clip there, or a new one.");
    w->addCustomComponent (list);
    auto* move = tick (w, "Take Them Out of This Clip", false);
    w->addButton ("Give", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, list, move] (int r)
    {
        const auto tracks = list->chosen();
        const bool moving = move->getToggleState();
        deleteTicks (w);
        if (r != 1) return;
        if (tracks.empty()) { c.say ("Tick the tracks the notes go to.", true); return; }
        c.giveChosenNotes (tracks, moving);
    }), true);
}

void saveTrackPreset (Controller& c)
{
    const auto ids = chosenOrFocus (c);
    if (ids.empty()) { c.say ("Choose the tracks to keep as a preset first.", true); return; }
    const auto* first = c.project.track (ids.front());
    auto* w = ask ("Save a Track Preset", "The chosen tracks as they're set up (their plug-ins, sends and the returns they go to, routing, delays), "
                   "without their music. A folder brings everything in it.");
    w->addTextEditor ("name", first ? juce::String (first->name) : juce::String ("My Tracks"));
    w->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([&c, w, ids] (int r)
    {
        const auto name = kf::File::createLegalFileName (w->getTextEditorContents ("name").trim());
        if (r == 1 && name.isNotEmpty()) c.saveTrackPreset (ids, c.trackPresetsFolder().getChildFile (toJuce (name + ".kalibretrack")));
    }), true);
}

kf::ui::Menu trackPresetsMenu (Controller& c)
{
    kf::ui::Menu m;
    m.addItem (toJuce ("Save the Chosen Tracks as a Preset" + ellipsis), [&c] { saveTrackPreset (c); });
    m.addSeparator();
    auto found = c.trackPresetsFolder().findChildFiles (kf::File::findFiles, false, "*.kalibretrack");
    found.sort();
    for (auto& f : found) m.addItem (f.getFileNameWithoutExtension(), [&c, f] { c.loadTrackPreset (f); });
    if (found.isEmpty()) m.addItem ("No track presets yet", false, false, [] {});
    m.addSeparator();
    m.addItem (juce::String (ui::words().showInFiles).replace ("Show in", "Show Track Presets in"), [&c] { c.trackPresetsFolder().revealToUser(); });
    return m;
}

} // namespace kal::orchestra
