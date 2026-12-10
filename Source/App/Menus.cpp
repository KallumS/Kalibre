// The menus (decision 0027): in the Mac's own menu bar, so the window spends
// no space on them. Every command is here, with its key beside it.

#include "DeviceRack.h"
#include "MidiLearn.h"
#include "Song.h"
#include "Surround.h"
#include "MainComponent.h"
#include "CrashReports.h"
#include "OrchestraDialogs.h"

namespace kal
{
using namespace juce;

namespace
{
PopupMenu::Item item (const String& name, std::function<void()> action, const String& keys = {}, bool enabled = true, bool ticked = false)
{
    PopupMenu::Item i (name);
    i.setAction (std::move (action)).setEnabled (enabled).setTicked (ticked);
    i.shortcutKeyDescription = keys;
    return i;
}

String cmd (const char* k)
{
   #if JUCE_MAC
    return ui::u8 ("\xe2\x8c\x98") + k;
   #else
    return String ("Ctrl+") + k;
   #endif
}

String shiftCmd (const char* k)
{
   #if JUCE_MAC
    return ui::u8 ("\xe2\x87\xa7\xe2\x8c\x98") + k;
   #else
    return String ("Ctrl+Shift+") + k;
   #endif
}
} // namespace

StringArray MainComponent::getMenuBarNames()
{
    return { "File", "Edit", "Track", "Transport", "Automation", "View", "Scripts", "Help" };
}

void MainComponent::showAbout()
{
    auto* w = new AlertWindow ("Kalibre", aboutText(), MessageBoxIconType::NoIcon);
    w->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    ui::present (w, ModalCallbackFunction::create ([] (int) {}), true);
}

String MainComponent::aboutText()
{
    // Which build (0151): CI's number, as its Actions list shows it; 0 when made elsewhere.
    return String (KALIBRE_VERSION) + (KALIBRE_BUILD == 0 ? " (made on this computer)" : "")
           + "\n\nA DAW made to be exactly right for one musician. "
             "What changed in each build is in docs/CHANGES.md, in Kalibre's repository.";
}

PopupMenu MainComponent::appMenu()
{
    PopupMenu m;
   #if JUCE_MAC
    // First in the Kalibre menu, as on every Mac app; on Windows and Linux it's Help's (0136, 0139).
    m.addItem (item ("About Kalibre", [] { showAbout(); }));
    m.addSeparator();
   #endif
    m.addItem (item (ui::u8 ("Audio and MIDI Settings\xe2\x80\xa6"), [this]
    {
        browserShown = true;
        browser.setVisible (true);
        browser.showTab (Browser::Tab::Audio);
        resized();
    }, cmd (",")));
    // Scanning is in the Plug-in Manager; one place for it, one menu item (0069).
    m.addItem (item (ui::u8 ("Plug-in Manager\xe2\x80\xa6"), [this] { c.showPluginManager(); }));
    // The folders the browser's Sounds tab looks in (decision 0094).
    m.addItem (item (ui::u8 ("Library Folders\xe2\x80\xa6"), [this] { showLibraryFolders(); }));
    return m;
}

PopupMenu MainComponent::getMenuForIndex (int index, const String&)
{
    PopupMenu m;
    auto& p = c.project;
    auto k = [this] (const char* id) { return c.keys.textFor (id); };   // the key it has now (decision 0045)
    switch (index)
    {
        case 0:   // File
        {
            m.addItem (item ("New", [this] { checkSaved ([this] { c.newProject(); }); }, k ("new")));
            m.addItem (item ("New Random Song", [this] { randomSong(); }));   // the top bar's Random (0101)
            m.addItem (item (ui::u8 ("Open\xe2\x80\xa6"), [this] { openFile(); }, k ("open")));
            m.addItem (item ("Open the Last Autosave", [this]
            {
                const auto f = c.autosaveFile();
                checkSaved ([this, f]
                {
                    if (! f.existsAsFile()) { c.say ("There's no autosave for this project yet: one is made every three minutes while there are changes."); return; }
                    const auto keep = c.file;
                    if (c.open (f)) { c.file = keep; c.dirty = true; c.say ("Opened the autosave from " + f.getLastModificationTime().toString (true, true, false) + ". Save to keep it."); }
                });
            }));
            // Backups (decision 0073): every 15 minutes while it has changed.
            PopupMenu backups;
            const auto found = c.backups();
            for (int i = 0; i < jmin (12, found.size()); ++i)
            {
                const auto f = found[i];
                backups.addItem (item (f.getLastModificationTime().toString (true, true, false), [this, f] { checkSaved ([this, f] { c.openBackup (f); }); }));
            }
            if (found.isEmpty()) backups.addItem (item ("No backups yet: one is made every 15 minutes while there are changes", [] {}, {}, false));
            backups.addSeparator();
            backups.addItem (item (String (ui::words().showInFiles).replace ("Show in", "Show Backups in"), [this]
            {
                auto folder = c.backupsFolder();
                folder.createDirectory();
                folder.revealToUser();
            }));
            m.addSubMenu ("Open a Backup", backups);
            // Templates (decision 0041).
            PopupMenu templates;
            for (auto& f : c.templatesFolder().findChildFiles (File::findFiles, false, "*.kalibre"))
                templates.addItem (item (f.getFileNameWithoutExtension(), [this, f] { checkSaved ([this, f] { c.newFromTemplate (f); }); }));
            if (templates.getNumItems() == 0) templates.addItem (item ("No templates yet: File > Save as Template", [] {}, {}, false));
            m.addSubMenu ("New from Template", templates);
            m.addSeparator();
            m.addItem (item ("Save", [this] { saveFile(); }, k ("save")));
            m.addItem (item (ui::u8 ("Save As\xe2\x80\xa6"), [this] { c.file = File(); saveFile(); }, k ("saveAs")));
            m.addItem (item (ui::u8 ("Save as Template\xe2\x80\xa6"), [this]
            {
                auto* w = new AlertWindow ("Save as Template", "New songs can start from this one's tracks, plug-ins and routing.", MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : String ("My Template"));
                w->addButton ("Tracks and Plug-ins", 1, KeyPress (KeyPress::returnKey));
                w->addButton ("With the Music Too", 2);
                w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
                ui::present (w, ModalCallbackFunction::create ([this, w] (int r)
                {
                    if (r > 0) c.saveTemplate (w->getTextEditorContents ("name").trim(), r == 2);
                }), true);
            }));
            m.addSubMenu ("Track Presets", orchestra::trackPresetsMenu (c));   // decision 0162
            m.addItem (item (ui::u8 ("Articulation Manager\xe2\x80\xa6"), [this] { showArticulationManager(); }));
            // The studio (once a tab of the browser): how the Mac's other gear and agents reach Kalibre (0034, 0035, 0099).
            PopupMenu studio;
            studio.addItem (item (ui::u8 ("Sync and Control Surfaces\xe2\x80\xa6"), [this] { showStudio(); }));
            studio.addItem (item (ui::u8 ("AI Agents\xe2\x80\xa6"), [this] { showAgents(); }));
            m.addSubMenu ("Studio", studio);
            m.addItem (item ("Collect All Files and Save", [this] { if (! c.file.existsAsFile()) saveFile ([this] { c.collectAndSave(); }); else c.collectAndSave(); }));
            m.addItem (item (ui::u8 ("Relink Missing Files\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Choose the folder the missing files are in (folders inside it are searched too)", File::getSpecialLocation (File::userHomeDirectory));
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().isDirectory()) c.relinkFrom (fc.getResult());
                });
            }, {}, ! c.missingFiles().empty()));
            m.addItem (item (ui::u8 ("Archive the Project\xe2\x80\xa6"), [this]
            {
                const String song = c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : String ("Untitled");
                chooser = std::make_unique<FileChooser> ("Archive the project and its files", c.projectFolder().getParentDirectory().getChildFile (song + ".zip"), "*.zip");
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
                {
                    if (fc.getResult() != File()) c.archive (fc.getResult().withFileExtension (".zip"));
                });
            }));
            m.addItem (item (ui::u8 ("Song Details\xe2\x80\xa6"), [this] { songDetails(); }));
            // What's done in the song, written beside it on each save (0135).
            m.addItem (item ("Keep an Activity Log", [this]
            {
                c.setKeepActivityLog (! c.keepActivityLog);
                c.say (c.keepActivityLog ? String ("An activity log is kept beside each song: everything done in it, written when it's saved.")
                                         : String ("No activity log is kept from now on. Choose Keep an Activity Log again to start it."), false, false, false);
            }, {}, true, c.keepActivityLog));
            m.addSeparator();
            m.addItem (item (ui::u8 ("Import Audio or MIDI\xe2\x80\xa6"), [this] { importFiles(); }, k ("import")));
            m.addItem (item (ui::u8 ("Import MusicXML\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Import a score: each part becomes a track", File::getSpecialLocation (File::userDocumentsDirectory), "*.musicxml;*.xml;*.mxl");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) c.importMusicXml (fc.getResult());
                });
            }));
            m.addItem (item (ui::u8 ("Open a DAWproject\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Open a song from Bitwig, Studio One, Cubase or another program, as a new song",
                                                         File::getSpecialLocation (File::userDocumentsDirectory), "*.dawproject");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) checkSaved ([this, f = fc.getResult()] { c.importDawProject (f); });
                });
            }));
            m.addItem (item (ui::u8 ("Import DAWproject Tracks\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Choose a DAWproject: its tracks are added to this song",
                                                         File::getSpecialLocation (File::userDocumentsDirectory), "*.dawproject");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) c.importDawProjectTracks (fc.getResult());
                });
            }));
            m.addItem (item (ui::u8 ("Import Video\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Import a video", File::getSpecialLocation (File::userMoviesDirectory), "*.mov;*.mp4;*.m4v");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) c.importVideo (fc.getResult(), c.cursor);
                });
            }));
            m.addItem (item ("Remove the Video", [this] { c.apply ("Remove Video", [] (Project& pr) { pr.video = {}; }); }, {}, ! p.video.file.empty()));
            m.addItem (item (ui::u8 ("Export the Mix\xe2\x80\xa6"), [this] { exportAudio (false); }, k ("exportMix")));
            PopupMenu loud;
            loud.addItem (item (ui::u8 ("For Streaming (-14 LUFS)\xe2\x80\xa6"), [this] { exportAudio (false, -14.0); }));
            loud.addItem (item (ui::u8 ("For Apple Music (-16 LUFS)\xe2\x80\xa6"), [this] { exportAudio (false, -16.0); }));
            loud.addItem (item (ui::u8 ("For Broadcast (-23 LUFS)\xe2\x80\xa6"), [this] { exportAudio (false, -23.0); }));
            m.addSubMenu ("Export the Mix at a Loudness", loud);
            m.addItem (item (ui::u8 ("Export Every Track\xe2\x80\xa6"), [this] { exportAudio (true); }));
            m.addItem (item (ui::u8 ("Export MIDI\xe2\x80\xa6"), [this] { exportMidi(); }));
            m.addItem (item (ui::u8 ("Export MusicXML\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Export the notes as MusicXML, for Dorico, MuseScore, Sibelius or Finale",
                                                         c.projectFolder().getChildFile ((c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : String ("Song")) + ".musicxml"), "*.musicxml");
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
                {
                    if (fc.getResult() != File()) c.exportMusicXml (fc.getResult().withFileExtension (".musicxml"));
                });
            }));
            m.addItem (item (ui::u8 ("Export a DAWproject\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Export the song as a DAWproject, for Bitwig, Studio One, Cubase and others",
                                                         c.projectFolder().getChildFile ((c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : String ("Song")) + ".dawproject"), "*.dawproject");
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
                {
                    if (fc.getResult() != File()) c.exportDawProject (fc.getResult().withFileExtension (".dawproject"));
                });
            }));
            m.addItem (item (ui::u8 ("Export Several at Once\xe2\x80\xa6"), [this] { exportBatch(); }));
            m.addItem (item (ui::u8 ("Export Queue\xe2\x80\xa6"), [this] { orchestra::exportQueue (c, chooser); }));   // 0165
            m.addItem (item ("Clean Up MusicXML's Timing", [this]
            {
                c.cleanMusicXml = ! c.cleanMusicXml;
                c.storeEditingChoices();
                c.say (c.cleanMusicXml ? String ("MusicXML is written clean: beat by beat, straight or triplets, as played nearer, with the CC1 line's dynamics.")
                                       : String ("MusicXML is written as played, squared to 1/32s."));
            }, {}, true, c.cleanMusicXml));
            m.addSeparator();
            m.addItem (item (ui::u8 ("Export Final Cut XML\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Export the audio clips as Final Cut XML", c.projectFolder().getChildFile ("Song.xml"), "*.xml");
                chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
                {
                    if (fc.getResult() != File()) c.exportXml (fc.getResult().withFileExtension (".xml"));
                });
            }));
            m.addItem (item (ui::u8 ("Import Final Cut XML\xe2\x80\xa6"), [this]
            {
                chooser = std::make_unique<FileChooser> ("Import a Final Cut XML", File::getSpecialLocation (File::userHomeDirectory), "*.xml;*.fcpxml");
                chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
                {
                    if (fc.getResult().existsAsFile()) c.importXml (fc.getResult());
                });
            }));
           #if JUCE_WINDOWS
            // Windows' words (decision 0129): settings in File > Settings, and Exit on Alt+F4.
            m.addSeparator();
            m.addSubMenu ("Settings", appMenu());
            m.addItem (item ("Exit", [] { JUCEApplication::getInstance()->systemRequestedQuit(); }, "Alt+F4"));
           #elif ! JUCE_MAC
            // Linux (decision 0139): settings in File > Settings too; Quit on Ctrl+Q, as Linux programs have it.
            m.addSeparator();
            m.addSubMenu ("Settings", appMenu());
            m.addItem (item ("Quit", [] { JUCEApplication::getInstance()->systemRequestedQuit(); }, cmd ("Q")));
           #endif
            break;
        }
        case 1:   // Edit
        {
            m.addItem (item (c.history.canUndo() ? "Undo " + String (c.history.undoLabel()) : String ("Undo"), [this] { c.undo(); }, k ("undo"), c.history.canUndo()));
            m.addItem (item (c.history.canRedo() ? "Redo " + String (c.history.redoLabel()) : String ("Redo"), [this] { c.redo(); }, k ("redo"), c.history.canRedo()));
            m.addSeparator();
            m.addItem (item ("Delete", [this] { c.deleteSelection(); }, k ("delete")));
            m.addItem (item ("Duplicate", [this] { c.duplicateSelection(); }, k ("duplicate")));
            m.addItem (item ("Split at the Cursor", [this] { c.splitAtCursor(); }, k ("split")));
            m.addItem (item ("Snap to Zero Crossings", [this] { c.zeroCrossings = ! c.zeroCrossings; c.viewChanged(); }, {}, true, c.zeroCrossings));
            m.addItem (item ("Choose Every Note", [this] { c.selectAllNotes(); }, k ("chooseAll"), c.selectedClip != 0));
            m.addSeparator();
            m.addItem (item ("Quantise", [this] { c.quantiseSelection(); }, k ("quantise"), c.selectedClip != 0));
            m.addItem (item ("Context Quantise", [this] { c.contextQuantiseSelection(); }, k ("contextQuantise"), c.selectedClip != 0));   // 0180
            m.addItem (item ("Legato", [this] { const Id cid = c.selectedClip; auto ids = c.selectedNotes; c.apply ("Legato", [=] (Project& pr) { edit::legato (pr, cid, ids); }); }, {}, c.selectedClip != 0));
            m.addItem (item ("Humanise", [this] { const Id cid = c.selectedClip; auto ids = c.selectedNotes; c.apply ("Humanise", [=] (Project& pr) { edit::humanise (pr, cid, ids, PPQ / 48, 8, (unsigned) Time::currentTimeMillis()); }); }, {}, c.selectedClip != 0));
            m.addItem (item ("Join the Chosen Notes", [this] { const Id cid = c.selectedClip; auto ids = c.selectedNotes; c.apply ("Join Notes", [=] (Project& pr) { edit::joinNotes (pr, cid, ids); }); }, {}, c.selectedNotes.size() > 1));
            m.addItem (item ("Split the Chosen Notes at the Cursor", [this]
            {
                const Id cid = c.selectedClip;
                auto ids = c.selectedNotes;
                const auto* cl = c.clip();
                const Tick at = cl ? c.cursor - (cl->start - cl->offset) : 0;
                c.apply ("Split Notes", [=] (Project& pr) { edit::splitNotes (pr, cid, ids, at); });
            }, {}, ! c.selectedNotes.empty()));
            PopupMenu transpose;
            for (int s : { 12, 7, 1, -1, -7, -12 })
                transpose.addItem (item ((s > 0 ? "Up " : "Down ") + String (std::abs (s)), [this, s]
                {
                    const Id cid = c.selectedClip;
                    auto ids = c.selectedNotes;
                    if (ids.empty()) if (auto* cl = c.clip()) for (auto& n : cl->midi.notes) ids.insert (n.id);
                    c.apply ("Transpose", [=] (Project& pr) { edit::transpose (pr, cid, ids, s); });
                }));
            m.addSubMenu ("Transpose", transpose, c.selectedClip != 0);
            // Small note tools and runs (0157, 0161).
            m.addItem (item ("Double an Octave Up", [this] { c.doubleAtOctave (1); }, {}, c.selectedClip != 0));
            m.addItem (item ("Double an Octave Down", [this] { c.doubleAtOctave (-1); }, {}, c.selectedClip != 0));
            m.addItem (item ("Remove Duplicate Notes", [this] { c.removeDuplicateNotes(); }, {}, c.selectedClip != 0));
            m.addItem (item (ui::u8 ("Give the Chosen Notes To\xe2\x80\xa6"), [this] { orchestra::giveNotes (c); }, {}, ! c.selectedNotes.empty() && c.selectedClip != 0));   // 0178
            {
                PopupMenu runsMenu;
                runsMenu.addItem (item (ui::u8 ("Add a Run\xe2\x80\xa6"), [this] { orchestra::runDialog (c, false); }, {}, c.selectedClip != 0));
                runsMenu.addItem (item ("Turn the Chosen Notes into a Run", [this] { c.runFromChosenNotes(); }, {}, c.selectedNotes.size() >= 3));
                runsMenu.addItem (item (ui::u8 ("Edit the Run\xe2\x80\xa6"), [this] { orchestra::runDialog (c, true); }, {}, c.chosenRun() != nullptr));
                runsMenu.addItem (item ("Make the Run Ordinary Notes", [this] { if (const auto* r = c.chosenRun()) c.runToNotes (r->id); }, {}, c.chosenRun() != nullptr));
                m.addSubMenu ("Runs", runsMenu, c.selectedClip != 0);
            }
            // Each chord played on a MIDI keyboard replaces the next of the chosen clips' (0177).
            m.addItem (item ("Play Chords to Revoice", [this] { c.setPlayChords (! c.playChords); }, {}, true, c.playChords));
            m.addItem (item ("Join", [this] { c.join (c.selectedClips); }, k ("join"), c.selectedClips.size() > 1));   // 0141
            m.addSeparator();
            // The song's shape (decision 0037).
            m.addItem (item ("Ripple Editing", [this] { c.ripple = ! c.ripple; c.say (c.ripple ? "Ripple editing is on: deleting a clip pulls the later clips on its track back." : "Ripple editing is off."); }, {}, true, c.ripple));
            m.addItem (item (ui::u8 ("Insert Bars at the Cursor\xe2\x80\xa6"), [this]
            {
                auto* w = new AlertWindow ("Insert Bars", "Empty bars go in at the cursor's bar; everything after moves later.", MessageBoxIconType::NoIcon);
                w->addTextEditor ("bars", "4");
                w->addButton ("Insert", 1, KeyPress (KeyPress::returnKey));
                w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
                ui::present (w, ModalCallbackFunction::create ([this, w] (int ok)
                {
                    if (ok != 1) return;
                    const int bars = jlimit (1, 999, w->getTextEditorContents ("bars").getIntValue());
                    const int bar = c.project.tempo.barAt (c.cursor);
                    c.apply ("Insert Bars", [bar, bars] (Project& pr)
                    {
                        const Tick at = pr.tempo.barStart (bar);
                        song::insertTime (pr, at, pr.tempo.barStart (bar + bars) - at);
                    });
                }), true);
            }));
            const bool range = p.loop.end > p.loop.start;
            m.addItem (item ("Delete the Loop Range's Bars", [this] { const Tick a = c.project.loop.start, b = c.project.loop.end; c.apply ("Delete Bars", [a, b] (Project& pr) { song::removeTime (pr, a, b); }); }, {}, range));
            m.addItem (item ("Duplicate the Loop Range", [this] { const Tick a = c.project.loop.start, b = c.project.loop.end; c.apply ("Duplicate Bars", [a, b] (Project& pr) { song::duplicateTime (pr, a, b); }); }, {}, range));
            m.addItem (item ("Add a Section from the Loop Range", [this] { const Tick a = c.project.loop.start, b = c.project.loop.end; c.apply ("Add Section", [a, b] (Project& pr) { song::addSection (pr, "Section " + std::to_string (pr.sections.size() + 1), a, b); }); }, {}, range));
            break;
        }
        case 2:   // Track
        {
            m.addItem (item ("Add Track", [this] { c.addTrack (TrackKind::Track); }, k ("addTrack")));
            m.addItem (item ("Add Folder", [this] { c.addTrack (TrackKind::Folder); }, k ("addFolder")));
            // Stereo or surround (decision 0040).
            PopupMenu formats;
            for (auto f : { SurroundFormat::Stereo, SurroundFormat::Quad, SurroundFormat::Surround51, SurroundFormat::Surround71 })
                formats.addItem (item (surround::name (f), [this, f]
                {
                    c.apply ("Mix Format", [f] (Project& pr) { pr.surround = f; });
                    const int needed = surround::channels (f);
                    const int have = c.engine.devices().getCurrentAudioDevice()
                                       ? c.engine.devices().getCurrentAudioDevice()->getActiveOutputChannels().countNumberOfSetBits() : 2;
                    if (needed > have)
                        c.say ("The mix is " + String (surround::name (f)) + ": switch on " + String (needed) + " outputs in the browser's Audio tab to hear every speaker. Exports have every channel.");
                }, {}, true, p.surround == f));
            m.addSubMenu ("Mix Format", formats);
            m.addItem (item ("Add Return", [this] { c.addTrack (TrackKind::Return); }));
            m.addItem (item ("Add Summing Track", [this] { c.addTrack (TrackKind::Summing); }));
            m.addItem (item ("Add Clip Launcher Track", [this] { c.addTrack (TrackKind::Launcher); }));
            m.addItem (item ("Add FX Track", [this] { c.addTrack (TrackKind::Fx); }));
            m.addItem (item ("Add Cue Track", [this] { c.addTrack (TrackKind::Cue); }, {}, p.cue.empty()));
            m.addItem (item ("Put the Chosen Tracks in a Folder", [this] { c.folderFromSelection(); }));
            // Decisions 0157, 0163.
            m.addItem (item (ui::u8 ("Rename the Chosen Tracks\xe2\x80\xa6"), [this] { orchestra::renameTracks (c); }, {}, ! c.selectedTracks.empty()));
            m.addItem (item (ui::u8 ("Duplicate Several Times\xe2\x80\xa6"), [this] { orchestra::duplicateSeveralTimes (c); }, {}, ! c.selectedTracks.empty()));
            m.addItem (item ("Tidy by Name", [this] { c.tidyByName(); }));
            m.addSeparator();
            const auto* t = c.focus();
            m.addItem (item ("New Version", [this] { c.newVersion (c.focusTrack); }, {}, t && t->holdsClips()));
            m.addItem (item (ui::u8 ("Add a Plug-in\xe2\x80\xa6"), [this] { DeviceRack::addMenu (c, c.focusTrack, nullptr); }, {}, t != nullptr));
            m.addItem (item ("Duplicate", [this] { c.duplicateSelectedTracks(); }));
            m.addItem (item ("Delete", [this] { c.deleteSelectedTracks(); }));
            m.addSeparator();
            {
                // The four ways to arm (decisions 0064, 0065).
                const std::pair<const char*, ArmFor> ways[] { { "Arm for Recording Audio", ArmFor::Audio }, { "Arm for Recording MIDI", ArmFor::Midi },
                                                              { "Arm for Recording Audio and MIDI", ArmFor::Both }, { "Arm for Recording MIDI Input", ArmFor::MidiInput } };
                for (auto [name, how] : ways)
                    m.addItem (item (name, [this, how = how] { c.arm (c.focusTrack, how); }, {},
                                     t && t->records() && (how == ArmFor::Audio || t->kind != TrackKind::Summing), t && t->armed && t->armFor == how));
            }
            m.addItem (item ("Carry On in the Same Combination", [this] { c.carryOn(); }, {}, ! c.selectedNotes.empty()));   // 0157
            m.addItem (item (ui::u8 ("Playable Range\xe2\x80\xa6"), [this] { orchestra::playableRange (c); }, {}, t != nullptr));
            {
                // The library database (0164).
                PopupMenu lib;
                lib.addItem (item ("Apply Its Library's Settings", [this] { if (! c.applyLibrarySettings (c.focusTrack, false)) {} }, {}, t != nullptr));
                lib.addItem (item (ui::u8 ("Remember This Library's Settings\xe2\x80\xa6"), [this] { orchestra::rememberLibrary (c); }, {}, t != nullptr));
                lib.addSeparator();
                lib.addItem (item (ui::u8 ("Bring In Shared Settings\xe2\x80\xa6"), [this] { orchestra::importLibrary (c, chooser); }));
                lib.addItem (item (ui::u8 ("Share the Settings\xe2\x80\xa6"), [this] { orchestra::shareLibrary (c, chooser); }));
                m.addSubMenu ("Library Settings", lib);
            }
            m.addItem (item ("Load Instruments Only When Needed", [this] { c.setAdaptiveLoading (! c.adaptiveLoading); }, {}, true, c.adaptiveLoading));   // 0167
            m.addItem (item ("Freeze Tracks When the Computer Is Busy", [this] { c.setAdaptiveFreezing (! c.adaptiveFreezing); }, {}, true, c.adaptiveFreezing));
            m.addSeparator();
            PopupMenu maps;
            maps.addItem (item (ui::u8 ("New Articulation Map\xe2\x80\xa6"), [this]
            {
                // A starting map for an orchestral library's usual keyswitches, edited in the project.
                c.apply ("New Articulation Map", [] (Project& pr)
                {
                    ArticulationMap m2;
                    m2.id = pr.newId();
                    m2.name = "Strings " + std::to_string (pr.articulationMaps.size() + 1);
                    m2.articulations = {
                        { "Legato", 24, 100, -1, 0, -1, -1, -80, 0xff6FA8DC },
                        { "Sustain", 25, 100, -1, 0, -1, -1, -60, 0xff7FC8B6 },
                        { "Staccato", 26, 100, -1, 0, -1, -1, -20, 0xffE3C26F },
                        { "Spiccato", 27, 100, -1, 0, -1, -1, -15, 0xffE89A6B },
                        { "Pizzicato", 28, 100, -1, 0, -1, -1, -10, 0xffB892D9 },
                        { "Tremolo", 29, 100, -1, 0, -1, -1, -40, 0xffE07A86 },
                    };
                    pr.articulationMaps.push_back (m2);
                });
                c.say ("Made a map with six string articulations, each with its own keyswitch and delay. Set it on a track from the track's menu.");
            }));
            for (auto& map : p.articulationMaps)
            {
                PopupMenu one;
                for (size_t i = 0; i < map.articulations.size(); ++i)
                {
                    const auto& a = map.articulations[i];
                    one.addItem (item (String (a.name) + "  (key " + String (a.keyswitch) + ", " + ui::number (a.delayMs, 0) + ui::u8 (" ms)\xe2\x80\xa6"), [this, mid = map.id, i]
                    {
                        auto* m3 = c.project.articulationMap (mid);
                        if (! m3) return;
                        const auto& art = m3->articulations[i];
                        auto* w = new AlertWindow (String (art.name), "Keyswitch note, and delay in milliseconds (negative plays it early):", MessageBoxIconType::NoIcon);
                        w->addTextEditor ("name", String (art.name), "Name");
                        w->addTextEditor ("key", String (art.keyswitch), "Keyswitch");
                        w->addTextEditor ("delay", ui::number (art.delayMs, 0), "Delay (ms)");
                        w->addButton ("Set", 1, KeyPress (KeyPress::returnKey));
                        w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
                        ui::present (w, ModalCallbackFunction::create ([this, w, mid, i] (int ok)
                        {
                            if (ok != 1) return;
                            const auto name = w->getTextEditorContents ("name").toStdString();
                            const int key = jlimit (-1, 127, w->getTextEditorContents ("key").getIntValue());
                            const double delay = jlimit (-1000.0, 1000.0, w->getTextEditorContents ("delay").getDoubleValue());
                            c.apply ("Articulation", [=] (Project& pr)
                            {
                                for (auto& mm : pr.articulationMaps)
                                    if (mm.id == mid && i < mm.articulations.size())
                                    {
                                        mm.articulations[i].name = name;
                                        mm.articulations[i].keyswitch = key;
                                        mm.articulations[i].delayMs = delay;
                                    }
                            });
                        }), true);
                    }));
                }
                one.addItem (item ("Add an Articulation", [this, mid = map.id]
                {
                    c.apply ("Add Articulation", [mid] (Project& pr)
                    {
                        for (auto& mm : pr.articulationMaps)
                            if (mm.id == mid) mm.articulations.push_back ({ "Articulation " + std::to_string (mm.articulations.size() + 1), 30 });
                    });
                }));
                maps.addSubMenu (String (map.name), one);
            }
            m.addSubMenu ("Articulation Maps", maps);
            break;
        }
        case 3:   // Transport
        {
            m.addItem (item (c.engine.isPlaying() ? "Stop" : "Play", [this] { c.togglePlay(); }, "Space"));
            m.addItem (item ("Record", [this] { c.record(); }, k ("record"), true, c.engine.isRecording()));
            m.addItem (item ("Record at Half Speed", [this] { c.recordHalfTime(); }, {}, true, c.halfTimeTake()));   // 0166
            m.addItem (item ("Quick Sample Record", [this] { c.quickSampleRecord(); }, {}, true, c.quickSampleTake));
            m.addItem (item ("Stop and Go to the Start", [this] { c.stopAndGoToStart(); }, k ("stopStart")));
            m.addItem (item ("Go to the Start", [this] { c.goToStart(); }, k ("start")));
            m.addItem (item ("Go to the End", [this] { c.goToEnd(); }, k ("end")));
            m.addSeparator();
            m.addItem (item ("Loop", [this] { c.toggleLoop(); }, k ("loop"), true, p.loop.on));
            m.addItem (item ("Punch In and Out", [this] { c.apply ("Punch", [] (Project& pr) { pr.punch.on = ! pr.punch.on; }); }, {}, true, p.punch.on));
            m.addItem (item ("Set the Punch Range to the Loop", [this] { c.apply ("Punch Range", [] (Project& pr) { pr.punch.start = pr.loop.start; pr.punch.end = pr.loop.end; pr.punch.on = true; }); }));
            m.addItem (item ("Metronome", [this] { c.apply ("Metronome", [] (Project& pr) { pr.metronome.on = ! pr.metronome.on; }); }, {}, true, p.metronome.on));
            m.addItem (item ("Count-in", [this] { c.apply ("Count-in", [] (Project& pr) { pr.metronome.countIn = ! pr.metronome.countIn; }); }, {}, true, p.metronome.countIn));
            PopupMenu sub;
            for (int s : { 1, 2, 3, 4 })
                sub.addItem (item (s == 1 ? String ("Beats") : String ("Beats in ") + String (s), [this, s] { c.apply ("Click", [s] (Project& pr) { pr.metronome.subdivision = s; }); }, {}, true, p.metronome.subdivision == s));
            m.addSubMenu ("Metronome Clicks", sub);
            m.addSeparator();
            m.addItem (item ("Capture MIDI", [this] { c.captureMidi(); }, k ("capture")));
            m.addItem (item ("Capture Audio (the Last 30 Seconds)", [this] { c.captureAudio (30); }));
            m.addSeparator();
            m.addItem (item ("Tap Tempo", [this] { c.tapTempo(); }));
            m.addItem (item ("Ramp the Tempo to Here", [this]
            {
                // The previous tempo point ramps to a new point at the cursor.
                const Tick at = c.snapDown (c.cursor);
                c.apply ("Tempo Ramp", [at] (Project& pr)
                {
                    auto pts = pr.tempo.tempos();
                    for (auto& tp : pts) if (tp.tick < at) tp.rampToNext = false;
                    for (auto it = pts.rbegin(); it != pts.rend(); ++it) if (it->tick < at) { it->rampToNext = true; break; }
                    pr.tempo.setTempos (pts);
                    pr.tempo.setTempoAt (at, pr.tempo.bpmAt (at));
                });
                c.showTempoLane = true;
                c.say ("Added a tempo point at the cursor, ramping from the one before. Drag it in the tempo lane.");
            }));
            break;
        }
        case 4:   // Automation
        {
            m.addItem (item (c.lastTouched.valid() ? "Automate " + c.lastTouched.name : String ("Automate the Last Touched Control"),
                             [this] { c.automateLastTouched(); }, {}, c.lastTouched.valid()));
            PopupMenu mods;
            const char* kinds[] { "LFO", "ADSR Envelope", "ADR Envelope", "Envelope Follower", "Wavetable (Draw or Load a Sample)" };
            for (int k = 0; k < 5; ++k) mods.addItem (item (kinds[k], [this, k] { c.modulateLastTouched ((ModKind) k); }, {}, c.lastTouched.valid()));
            m.addSubMenu (c.lastTouched.valid() ? "Modulate " + c.lastTouched.name : String ("Modulate the Last Touched Control"), mods);
            m.addSeparator();
            m.addItem (item (c.lastTouched.valid() ? "MIDI Learn " + c.lastTouched.name + ui::u8 ("\xe2\x80\xa6") : ui::u8 ("MIDI Learn the Last Touched Control\xe2\x80\xa6"),
                             [this] { c.learnLastTouched(); }, k ("learn"), c.lastTouched.valid()));
            PopupMenu maps;
            for (size_t i = 0; i < p.midiMappings.size(); ++i)
            {
                const auto& mm = p.midiMappings[i];
                const String key = (mm.controller == midimap::pitchBend ? String ("Pitch bend") : "CC " + String (mm.controller))
                                 + (mm.channel > 0 ? ", channel " + String (mm.channel) : String());
                maps.addItem (item ("Forget " + key + ui::u8 (" \xe2\x86\x92 ") + String (mm.name), [this, i] { c.forgetMapping (i); }));
            }
            if (maps.getNumItems() == 0) maps.addItem (item ("None yet", [] {}, {}, false));
            m.addSubMenu ("MIDI Mappings", maps);
            m.addSeparator();
            const auto* t = c.focus();
            const char* modes[] { "Off", "Read", "Touch", "Latch", "Write", "Trim" };
            for (int i = 0; i < 6; ++i)
                m.addItem (item (String ("Mode: ") + modes[i], [this, i] { c.apply ("Automation Mode", [this, i] (Project& pr) { if (auto* x = pr.track (c.focusTrack)) x->autoMode = (AutoMode) i; }); },
                                 {}, t != nullptr, t && (int) t->autoMode == i));
            break;
        }
        case 5:   // View
        {
            m.addItem (item ("Devices", [this] { c.zoneTab = ZoneTab::Devices; showLowerZone(); c.viewChanged(); }, k ("devices"), true, c.zoneTab == ZoneTab::Devices));
            m.addItem (item ("Editor", [this] { c.zoneTab = ZoneTab::Editor; showLowerZone(); c.viewChanged(); }, k ("editor"), true, c.zoneTab == ZoneTab::Editor));
            m.addItem (item ("Mixer", [this] { c.zoneTab = ZoneTab::Mixer; showLowerZone(); c.viewChanged(); }, k ("mixer"), true, c.zoneTab == ZoneTab::Mixer));
            m.addItem (item ("Meters", [this] { c.zoneTab = ZoneTab::Meters; showLowerZone(); c.viewChanged(); }, k ("meters"), true, c.zoneTab == ZoneTab::Meters));
            m.addSeparator();
            m.addItem (item ("Browser", [this] { browserShown = ! browserShown; browser.setVisible (browserShown); resized(); }, k ("browser"), true, browserShown));
            m.addItem (item ("Lower Zone", [this] { if (lowerShown) hideLowerZone(); else showLowerZone(); }, k ("lowerZone"), true, lowerShown));
            m.addItem (item ("Section Lane", [this] { c.showSectionLane = ! c.showSectionLane; c.viewChanged(); }, {}, true, c.showSectionLane));
            m.addItem (item ("Chord Lane", [this] { c.showChordLane = ! c.showChordLane; c.viewChanged(); }, {}, true, c.showChordLane));
            m.addItem (item ("Tempo Lane", [this] { c.showTempoLane = ! c.showTempoLane; c.viewChanged(); }, {}, true, c.showTempoLane));
            {
                // The piano roll's notes (0157).
                PopupMenu colours;
                const std::pair<const char*, Controller::NoteColours> ways[] { { "By Track", Controller::NoteColours::Track },
                                                                               { "By Velocity", Controller::NoteColours::Velocity },
                                                                               { "By Pitch", Controller::NoteColours::Pitch } };
                for (auto [name, way] : ways)
                    colours.addItem (item (name, [this, way = way] { c.noteColours = way; c.storeEditingChoices(); c.viewChanged(); }, {}, true, c.noteColours == way));
                m.addSubMenu ("Note Colours", colours);
                m.addItem (item ("Chord Tones on Notes", [this] { c.showChordTones = ! c.showChordTones; c.storeEditingChoices(); c.viewChanged(); }, {}, true, c.showChordTones));
            }
            m.addItem (item ("Shade the Scale in the Piano Roll", [this] { c.apply ("Scale Shading", [] (Project& pr) { pr.scale.highlight = ! pr.scale.highlight; }); }, {}, true, p.scale.highlight));
            m.addItem (item ("Follow Playback", [this] { c.followPlayback = ! c.followPlayback; c.viewChanged(); }, {}, true, c.followPlayback));
            m.addItem (item ("Zoom to Fit", [this] { arrange.zoomToFit(); }, "F"));
            m.addSeparator();
            // Workspaces (decision 0045): the window's layout, by name.
            PopupMenu spaces, remove;
            for (auto& f : workspacesFolder().findChildFiles (File::findFiles, false, "*.json"))
            {
                spaces.addItem (item (f.getFileNameWithoutExtension(), [this, f] { loadWorkspace (f); }));
                remove.addItem (item (f.getFileNameWithoutExtension(), [this, f] { f.deleteFile(); c.say ("Deleted the workspace " + f.getFileNameWithoutExtension().quoted() + "."); }));
            }
            if (spaces.getNumItems() > 0) spaces.addSeparator();
            spaces.addItem (item (ui::u8 ("Save This Layout as a Workspace\xe2\x80\xa6"), [this]
            {
                auto* w = new AlertWindow ("Save a Workspace", "The browser, the lower zone and its height, the lanes and the zoom, by name.", MessageBoxIconType::NoIcon);
                w->addTextEditor ("name", "Mixing");
                w->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
                w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
                ui::present (w, ModalCallbackFunction::create ([this, w] (int r)
                {
                    if (r == 1 && w->getTextEditorContents ("name").trim().isNotEmpty()) saveWorkspace (w->getTextEditorContents ("name").trim());
                }), true);
            }));
            if (remove.getNumItems() > 0) spaces.addSubMenu ("Delete a Workspace", remove);
            m.addSubMenu ("Workspaces", spaces);
            PopupMenu sizes;
            for (int s : theme::textSizes())
                sizes.addItem (item (String (s) + "%", [this, s] { setTextSize ((float) s / 100.0f); }, s == 100 ? k ("actualSize") : String(), true, roundToInt (theme::scale() * 100) == s));
            m.addSubMenu ("Text Size", sizes);
            // Themes (0132): the window's colours, every one of them.
            PopupMenu themes;
            for (int i = 0; i < (int) theme::palettes().size(); ++i)
                themes.addItem (item (theme::palettes()[(size_t) i].name, [this, i] { setTheme (i); }, {}, true, theme::currentPalette() == i));
            m.addSubMenu ("Themes", themes);
            break;
        }
        case 6:   // Scripts
        {
            const auto folder = c.scriptsFolder();
            Array<File> scripts = folder.findChildFiles (File::findFiles, false, "*.lua");
            scripts.sort();
            for (auto& f : scripts)
                m.addItem (item (f.getFileNameWithoutExtension(), [this, f] { c.runScript (f); }));
            if (scripts.isEmpty()) m.addItem (item ("No scripts yet", [] {}, {}, false));
            m.addSeparator();
            m.addItem (item ("Show the Scripts Folder", [folder] { folder.revealToUser(); }));
            m.addItem (item ("Add the Example Scripts", [this, folder]
            {
               #if JUCE_MAC
                const auto examples = File::getSpecialLocation (File::currentApplicationFile)
                                         .getChildFile ("Contents/Resources/Scripts");
               #else
                // Beside Kalibre.exe, as the zip unpacks (decision 0129).
                const auto examples = File::getSpecialLocation (File::currentExecutableFile).getSiblingFile ("Scripts");
               #endif
                int copied = 0;
                for (auto& f : examples.findChildFiles (File::findFiles, false, "*.lua"))
                    if (f.copyFileTo (folder.getChildFile (f.getFileName()))) ++copied;
                c.say (copied > 0 ? "Added " + String (copied) + " example scripts to the Scripts menu."
                                  : "The examples are in the Scripts folder of Kalibre's source; copy them to the Scripts folder.");
            }));
            break;
        }
        case 7:   // Help
        {
           #if ! JUCE_MAC
            m.addItem (item ("About Kalibre", [] { showAbout(); }));   // where Windows and Linux programs keep it (0136, 0139)
            m.addSeparator();
           #endif
            m.addItem (item (ui::u8 ("Keys\xe2\x80\xa6"), [this] { showKeys(); }));
            m.addItem (item ("Show Crash Reports", []
            {
                auto f = crash::folder();
                f.createDirectory();
                f.revealToUser();
            }));
            m.addItem (item ("Kalibre on GitHub", [] { URL ("https://github.com/KallumS/Kalibre").launchInDefaultBrowser(); }));
            break;
        }
        default: break;
    }
    return m;
}

} // namespace kal
