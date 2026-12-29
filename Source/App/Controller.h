/*
    Controller - the project, its undo history, what is chosen, and every
    command the window can give. Every view reads from it and asks it for
    changes; none of them edits the project itself.

    A change goes through `apply`, which keeps the project as it was for
    Undo, makes the change, tells the engine (sync) and repaints whatever
    listens. One gesture is one call, so one undo step (decision 0008).
*/

#pragma once

#include "AudioBuffer.h"
#include "Messages.h"
#include "WorkClock.h"
#include "Ui.h"
#include "Files.h"
#include "Library.h"
#include "RandomSong.h"
#include "DrumKit.h"
#include "Edit.h"
#include "ActivityLog.h"
#include "AutoCc.h"
#include "Engine.h"
#include "ControlSettings.h"
#include "DawProject.h"
#include "Patterns.h"
#include "NoteSelect.h"
#include "StepInput.h"
#include "Song.h"
#include "Keys.h"
#include "Toolbox.h"
#include "NoteTools.h"
#include "Chords.h"
#include "Listening.h"
#include "ProjectTools.h"
#include "Harmony.h"
#include "LibraryDb.h"


namespace kal
{
// Why a device's Random leaves a control alone (decision 0104), or empty: what the plug-in
// says of it (its bypass, meters, its own input and output gain, controls a host can't set),
// then its name and unit (randomsong::whyKept).
kf::String randomVerdict (const PluginManager::Control&, const kf::String& plugin);
// The Random Settings Report's text: every plug-in's controls, each random or kept and why.
kf::String randomReportText (const std::vector<PluginManager::PluginControls>&, int* plugins = nullptr, int* controls = nullptr);

// VST3 effects once filed as MIDI effects, put right on opening (decision 0058).
void refileEffects (Project&, const PluginManager&);

class ClipLauncherProcessor;


enum class EditorKind { PianoRoll, Drums, Steps, Euclid, Notation };
// The numbers are kept in saved workspaces: 3 was the clip launcher, taken out (0098).
enum class ZoneTab { Devices = 0, Editor = 1, Mixer = 2, Meters = 4, Video = 5 };

class Controller : public kf::ChangeBroadcaster, private kf::Timer
{
public:
    explicit Controller (Engine&);
    ~Controller() override;

    Engine& engine;
    Project project;
    edit::History history;
    kf::File file;
    bool dirty = false;

    //==========================================================================
    // What is chosen (never saved).
    std::vector<Id> selectedTracks;
    Id focusTrack = 0;              // the track being played and edited
    Id selectedClip = 0;            // the clip in the editor
    std::set<Id> selectedClips;
    std::set<Id> selectedNotes;
    Tick cursor = 0;                // where things go in, and where Play starts
    Tick grid = PPQ / 4;            // the editors' grid (the lower zone's Grid)
    Tick arrangeGrid = PPQ / 4;     // the arrangement's (the top bar's Grid, 0070)
    bool snap = true;
    bool followPlayback = true;
    bool followPages = false;       // Shift-click Follow: turn the page at the edge, not scroll (0070)
    std::vector<kf::String> hiddenInTopBar;   // the top bar's items hidden by right-click (0070)
    int cpuEverySeconds = 2;        // how often the CPU reading changes
    EditorKind editor = EditorKind::PianoRoll;
    ZoneTab zoneTab = ZoneTab::Devices;
    bool showChordLane = true;
    bool showTempoLane = false;
    bool showSectionLane = true;
    bool ripple = false;            // deleting clips pulls later ones back (decision 0037)
    bool zeroCrossings = false;     // audio edges snap to zero crossings (decision 0054)

    Track* focus() { return project.track (focusTrack); }
    Clip* clip() { return project.clip (selectedClip); }
    void focusOn (Id track);
    void selectClip (Id clip, bool openEditor = true);
    void selectTracks (std::vector<Id>);

    //==========================================================================
    // The tools (decision 0092): what a left click is, in the arrangement and
    // in the piano roll, chosen from the toolbox (Control-right-click). Not saved.
    tools::State arrangeTool, rollTool;
    tools::State& toolsFor (tools::Area a) { return a == tools::Area::Arrange ? arrangeTool : rollTool; }
    void chooseTool (tools::Area, tools::Tool, std::optional<int> mode = std::nullopt);
    void chooseToolEverywhere (tools::Tool);   // a tool's key: in each area that has it
    // The Range tool's stretch of time on some tracks: Delete clears what's in it.
    struct Range
    {
        std::vector<Id> tracks;
        Tick from = 0, to = 0;
        bool empty() const { return tracks.empty() || to <= from; }
    };
    Range range;

    //==========================================================================
    // Changes.
    // False when refused (more than edit::maxTracks, 0088): nothing changed.
    bool apply (const kf::String& label, std::function<void (Project&)> change);
    // A drag that showed its change in the project as it went (a tool's): the
    // project as it was before is put back, and the change made with apply.
    bool applyLive (const Project& before, const kf::String& label);

    // The top bar's timer (decision 0091): how long the user has made music in this
    // song, DAW Battle Pass's active-time clock. The window tells it when anything
    // happens; the Controller's timer ticks it; it goes into the song when saved.
    WorkClock workClock;
    void noteActivity() { activity = true; ++activityCount; }
    // DAW Battle Pass (0111) reads these as REAPER's change count and its keyboard: each
    // change to the song (an undo step, Undo, Redo), and anything noted as activity.
    std::uint32_t changeCount = 0, activityCount = 0;
    mutable std::set<Id> silent;               // isHeard's, and what it was worked out from
    mutable std::uint64_t silentFor = 0;
    void tickWorkClock (double nowSeconds);
    void beginWorkClock();      // a song opened or started: its own time so far
    const Project& stampedForSaving();
    bool activity = false;
    std::uint32_t midiHeard = 0;
    void refuseTooManyTracks();
    std::uint32_t refusedAt = 0;
    // The project changed in a way the engine needs to hear about but that
    // isn't an undo step (a fader being dragged): sync and repaint.
    void refresh();
    // Only the view changed (selection, zoom): repaint.
    void viewChanged() { sendChangeMessage(); }

    bool undo();
    bool redo();

    //==========================================================================
    // The message line under the transport (decisions 0025, 0070): what just
    // happened, until something else is chosen or pointed at (a warning,
    // until something else is chosen, or it's clicked); then what's chosen,
    // or what the pointer is over when nothing is.
    kf::String message;
    bool messageIsWarning = false;
    bool messageCanUndo = false;
    // `logged`: written in the activity log too (an export's progress isn't, 0135).
    void say (const kf::String&, bool warning = false, bool canUndo = false, bool logged = true);
    // A message with a button of its own beside it (Load Again, 0192): the button
    // goes when the message does.
    kf::String messageAction;
    std::function<void()> onMessageAction;
    void sayWithAction (const kf::String&, const kf::String& action, std::function<void()> act, bool warning = true);

    // Plug-ins apart (0192, layer 4): a plug-in whose helper crashed is silent,
    // Kalibre going on; the message line says which, on which track, and why,
    // with Load Again. Load Again makes each afresh, with the settings last kept
    // and the knobs turned since (all but those in the second before it went).
    std::vector<Id> stoppedPlugins;
    void pluginStopped (Id device, const kf::String& name, const kf::String& why);
    void loadPluginsAgain();

    // The activity log (decision 0135): what's done in the song, written beside
    // it as "<Song> Activity Log.txt" each time it's saved. On unless turned
    // off (File > Keep an Activity Log); kept between songs.
    activity::Log activityLog;
    bool keepActivityLog = true;
    bool agentActing = false;   // an AI agent's tool is running: its edits are marked so
    void setKeepActivityLog (bool);
    kf::File activityLogFile() const;   // beside the song; none before it's saved
    void logActivity (activity::Kind, const kf::String&);
    // Looks for plug-ins installed since the last scan, the progress in the
    // message line (decision 0047); `files` scans just those again.
    void scanPlugins (std::vector<std::pair<kf::String, kf::String>> files = {});
    void showPluginManager() { if (onShowPluginManager) onShowPluginManager(); }
    std::function<void()> onShowPluginManager;     // the window sets this
    void dismiss();

    // Step input (decision 0076): keys held on a MIDI keyboard, a number for the
    // length, written at the cursor as they're let go, the cursor moving on.
    bool stepInput = false;
    StepInput stepper;
    void setStepInput (bool on);
    void stepKey (int pitch, int velocity, bool on);
    bool stepDigit (int digit);     // false when step input is off
    bool stepRest();                // the - key: a rest as long as the length chosen
    void sayStepInput();

    // Play Chords (0177): each chord played on a MIDI keyboard replaces the next chord of
    // the chosen clips or the Range tool's range (MIDI fitted, audio transposed by its root).
    bool playChords = false;
    void setPlayChords (bool on);
    void chordKey (int pitch, int velocity, bool on);   // a key played in, as the engine tells it

    // Choose the chosen clip's notes by what they are (decision 0075); `only`, one editor's.
    void selectNotes (noteselect::What, std::optional<NoteFrom> only = std::nullopt);
    // Each voice of the clips' chords to a track of its own, one undo step (0075).
    void explodeChords (const std::set<Id>& clips);

    // Articulation maps (decision 0072): a library kept between songs, read
    // from Cubase, Logic or Reaticulate maps in the Articulation Manager.
    kf::File articulationFolder;             // empty: beside the plug-in list (tests set it)
    kf::File articulationLibraryFile() const;
    std::vector<ArticulationMap> articulationLibrary() const;   // read once, again only when its file changes
    void saveArticulationLibrary (const std::vector<ArticulationMap>&);
    // Each file's maps into the library (one of the same name and folder replaced); says what
    // came in. A folder brings every map in it and its folders, each keeping where it was
    // ("Art Conductor/Spitfire/Albion ONE", 0185).
    int importArticulationMaps (const std::vector<kf::File>&);
    // The same in two parts: the files read (on any thread), then put in the library.
    struct ReadMaps
    {
        std::vector<ArticulationMap> maps;
        std::vector<kf::String> problems, from;   // files not read and why; the folders and files chosen
        int notMaps = 0;                    // files in the folders that weren't maps (other .plist files)
    };
    static ReadMaps readArticulationFiles (const std::vector<kf::File>&);
    static int countArticulationFiles (const std::vector<kf::File>&);
    int addToArticulationLibrary (const ReadMaps&);
    // The map on the track, copied into the song first if it isn't there. One undo step.
    void useArticulationMap (Id track, const ArticulationMap&);
    // Articulations' own delays (decision 0082), set in the Articulation Manager: in the
    // library's map of that name and the song's (one undo step). False if none was found.
    // In the library, only the map of that name in `folder` when given (two folders can hold maps of one name, 0185).
    bool setArticulationDelay (const std::string& map, const std::set<int>& articulations, double ms, const std::string* folder = nullptr);
    void showArticulationManager() { if (onShowArticulationManager) onShowArticulationManager(); }
    std::function<void()> onShowArticulationManager;     // the window sets this
    // What the pointer is over, told by the arrangement and the piano roll.
    Id hoveredClip = 0, hoveredNote = 0;
    // A note pointed at in the piano roll also finds who doubles it (decision 0157): the
    // tracks playing it too, lit in the arrangement and named in the message line.
    void hover (Id clip, Id note = 0);
    std::vector<notetools::Doubler> doubling;
    Tick doublingFrom = 0, doublingTo = 0;
    // What's chosen (notes, else clips), or else what the pointer is over, in words.
    kf::String infoLine() const;
    kf::String describeClip (const Clip&) const;
    kf::String describeNotes (const Clip&, const std::set<Id>& notes) const;
    // Lets a message give way to the info once the choice or the pointer moves on.
    kf::String messageChoice, messagePointer;
    kf::String choiceKey() const;
    kf::String pointerKey() const { return kf::String ((long long) hoveredClip) + ":" + kf::String ((long long) hoveredNote); }
    // Called often (the top bar's timer): lets a message go once things moved on.
    void retireMessage();

    //==========================================================================
    // Transport.
    void togglePlay();
    void play();
    void stop();
    void record();
    // Arms a track (decisions 0064, 0065): for audio (click, red), MIDI
    // (right-click, blue: what its instrument is played, arpeggiators and MIDI
    // effects included), both (Shift-click) or MIDI input (Shift-right-click).
    // The same again disarms it; another kind switches to it.
    void arm (Id track, ArmFor);
    void locate (Tick);
    void goToStart();
    void goToEnd();             // where the last clip ends (0107)
    void stopAndGoToStart();    // the transport's Stop (0107)
    void toggleLoop();
    Tick playhead() const;
    // While recording, the take so far: from where recording starts to the
    // playhead, drawn growing on the armed tracks; {-1, -1} otherwise (the UAT).
    std::pair<Tick, Tick> recordingTake() const;
    // How far an export has got, 0 to 1, as it's written: the window shows it
    // at once in the message line (the UAT: the save panel sat frozen).
    std::function<void (float)> onExportProgress;
    // Where the playhead is to draw it, between ticks and between audio blocks, so it moves
    // evenly (0121); the cursor while stopped.
    double playheadExact() const;
    // Whether a track's heard as the song stands (0207: what isn't isn't lit as it plays).
    bool isHeard (Id track) const;
    void tapTempo();

    //==========================================================================
    // Files.
    void newProject();
    int songsOpened = 0;   // new, or opened: what's kept of the last song's (where it's scrolled, its loudness) goes
    // One of the track colours for a new track, at random (0212): never the grey, and none
    // a second time while there's one that fewer of the song's tracks have.
    static std::uint32_t randomTrackColour (const Project&);
    static void inTodaysColours (Project&);
    bool open (const kf::File&);
    bool save();
    bool saveAs (const kf::File&);
    kf::File projectFolder() const;
    // Autosaves: a copy every three minutes while there are changes, never over the project itself,
    // each song's its own (0246): by its name and where it is, or by when it was begun, one never saved.
    static kf::File autosaveFolder();
    kf::File autosaveFile() const;
    struct Autosaved { kf::File copy, song; kf::Time when; kf::String name; };   // song: none, if it was never saved
    static std::vector<Autosaved> autosaves();   // newest first
    // The newest of those written since then and not saved since: what a run that ended in a crash left.
    static std::optional<Autosaved> unsavedSince (kf::Time);
    bool openAutosave (const Autosaved&);        // as that song, to save where it is
    // While recording: says so once if a take can't be written (0220). From the timer.
    void watchRecording();
    // A device that puts out what isn't a number is reset, and said; one that goes on is offered
    // to be loaded again (0220). From the timer.
    void watchBroken();
    void autosave();
    // Backups (decision 0073): every 15 minutes while it has changed, a copy
    // of its own, dated, in the project folder's Backups (or Kalibre's own,
    // for a song not yet saved); the newest 48 kept.
    kf::File backupsFolder() const;
    kf::File backupsRoot;                    // empty: Application Support/Kalibre/Backups (tests set it)
    std::vector<kf::File> backups() const;   // newest first
    bool backup();                             // false when nothing changed since the last
    bool openBackup (const kf::File&);       // as this song, unsaved
    static constexpr int backupMinutes = 15, backupsKept = 48;
    kf::File recordingsFolder() const;
    // Audio or MIDI. With `makeTrack`, it runs first, in the same undo step, and
    // the clip goes on the track it returns (the browser's New Track with..., 0094).
    bool importFile (const kf::File&, Id track, Tick at, std::function<Id (Project&)> makeTrack = {}, const kf::String& label = {},
                     bool splitAtTransients = false, double sensitivity = -1);
    // A sample on the timeline split into a clip for each hit (0095): one undo step.
    // At `sensitivity` (0..1, higher finds more hits), or the one last chosen.
    bool importSplit (const kf::File& f, Id track, Tick at, double sensitivity = -1)
    { return importFile (f, track, at, {}, "Import Split at Transients", true, sensitivity); }
    // How readily a hit is found when audio is split at transients (0..1: higher finds
    // more, the quiet ones too), the last chosen, kept for next time (decision 0130).
    double transientSensitivity = 0.5;
    void setTransientSensitivity (double);
    // The tempo an audio file was made at: from its name ("Drums 96bpm") or its ACID chunk; 0 when unknown.
    static double tempoOfAudioFile (const kf::File&);
    // A device's printed sound (a JSFX's export_buffer_to_project) on a new track under its own.
    bool printFromDevice (DeviceInstance&, const kf::audio::Buffer<float>&, double sampleRate);
    bool importVideo (const kf::File&, Tick at);           // the picture, and its sound on a track (decision 0046)
    bool exportMidi (const kf::File&);
    // MusicXML (decision 0057): the chosen tracks (or every track with MIDI) out;
    // a score (.musicxml, .xml or zipped .mxl) in, a track for each part.
    // `everyTrack`: every track with MIDI, whatever's chosen (the export queue's).
    bool exportMusicXml (const kf::File&, bool everyTrack = false);
    bool importMusicXml (const kf::File&);
    // DAWproject (decision 0077): the song as a .dawproject for Bitwig, Studio One,
    // Cubase and others, its audio inside; and one opened as a new song. Cubase has one of its own,
    // as it reads less of the format, and its times another way (0227).
    bool exportDawProject (const kf::File&, dawproject::Program = dawproject::Program::cubase);
    bool importDawProject (const kf::File&);
    bool openMidiFile (const kf::File&);   // as a new song; one that can't be read leaves the song as it is
    // Its tracks added to this song, one undo step (0174); several files' at once, in one step,
    // their plug-ins turned off when asked (0188). What comes in isn't chosen, so with Load
    // Instruments Only When Needed its instruments wait unloaded.
    bool importDawProjectTracks (const kf::File&, bool turnedOff = false);   // JUCE's file: a list of them takes one too
    bool importDawProjectTracks (const std::vector<kf::File>&, bool turnedOff = false);
    bool exportAudio (const kf::File&, const Engine::RenderOptions&, bool stems);
    bool heldUnderPeaks = false;           // the last export's peaks kept it under the loudness it was to have
    std::vector<kf::String> exportNotes;   // what there was to say of the last queue's exports, one each
    // The song with one track alone at unity, as renderTrackAudio plays it.
    Project aloneInCopy (Id track, const std::set<Id>& onlyClips, bool instrumentsOnly) const;

    // A project's files (decision 0041; ProjectFiles.cpp).
    void findBesideSong();   // what's missing, in the song's own folder: it was moved (0247)
    // Saved before, and its folder's there: that song, though its file was deleted or moved meanwhile (0247).
    bool hasPlace() const { return file != kf::File() && file.getParentDirectory().isDirectory(); }
    kf::File templateFile (const kf::String& name) const;   // where one of that name is kept
    kf::File resolve (const std::string& path) const;   // absolute, or from the project's folder
    std::vector<std::string> missingFiles() const;
    int relinkFrom (const kf::File& folder);             // returns how many were found; what it can't tell is in unsureFiles
    std::vector<projecttools::Relinked::Unsure> unsureFiles;   // the last relinkFrom's, for the window to ask about (0248)
    void relinkTo (const std::map<std::string, std::string>&);   // those the musician chose
    bool collectAndSave();                                 // every file into the project's folder, then save
    // The project and its files in one .zip. With files missing it isn't made, unless asked for without them (0248).
    bool archive (const kf::File& zip, bool withoutMissing = false);
    kf::File templatesFolder() const;
    std::vector<kf::File> templates() const;   // by name
    bool saveTemplate (const kf::String& name, bool keepMusic);
    bool newFromTemplate (const kf::File&);
    bool exportXml (const kf::File&);
    bool importXml (const kf::File&);
    // Several exports at once into a folder: the mix as WAV and MP3, every track, the MIDI.
    struct Batch { bool mixWav = true, mixMp3 = true, stems = false, midi = false; double loudness = 0;
                   bool ringOut = true, secondPass = false; };   // Record the Tail, Export the Second Pass (0097)
    bool exportBatch (const kf::File& folder, const Batch&);
    // What the last export has to say besides that it's done: how far over full scale it clips
    // (0: it doesn't), that it was folded down to stereo, and its rate when that isn't the song's.
    struct ExportSaid { double overDb = 0; kf::String folded, rate, stems; } exportSaid;   // stems: which weren't made, and which are from before

    //==========================================================================
    // Tracks and clips.
    Id addTrack (TrackKind, const kf::String& name = {});
    void deleteSelectedTracks();
    void duplicateSelectedTracks();
    void folderFromSelection();
    // Clicking to choose (decision 0053), the same wherever tracks or clips are
    // shown: a plain click chooses only this one; Shift-click everything from
    // the last one clicked to this one (in `order`, as that view lists the
    // tracks); Option-click (Alt) adds it; Shift-Option-click takes it out;
    // Command-click adds or takes it away.
    void chooseTrack (Id, kf::ui::Modifiers, const std::vector<Id>& order);
    void chooseClip (Id, kf::ui::Modifiers);
    Id trackAnchor = 0, clipAnchor = 0;   // the last clicked without Shift
    // Option-click on a track's button (mute, solo, a version...) adds the
    // track to the selection instead of pressing it. True when it did.
    bool optionAdds (Id track);
    std::vector<Id> arrangeOrder() const;   // the tracks as the arrangement shows them
    // Where an edge of an audio clip goes when it's put at `at` (decision 0054):
    // with Snap to Zero Crossings on, the nearest zero crossing, as a tick
    // and the seconds past it; otherwise `at` itself.
    struct Edge { Tick tick = 0; double fine = 0; };
    Edge zeroEdge (const Clip&, Tick at) const;
    void newVersion (Id track);
    // Chooses version `index` (0-3) on each of these tracks that has it (decision 0050).
    void chooseVersion (const std::vector<Id>& tracks, int index);
    // Song versions (decision 0103), the top bar's 1 and 2: the whole song twice. The one
    // not playing has its plug-ins unloaded and its audio let go of, its settings kept.
    // Choosing one is an undo step; it plays on from where it was if it was playing.
    void newSongVersion();
    // Kalibre Drums (0105): the device a plug-in instance is, and its pattern dropped on a track at a tick.
    Id deviceOf (const kf::audio::Processor*) const;   // a device of Kalibre's own, as it knows itself
    Id dropDrumPattern (const kf::audio::Processor* drums, Id track, Tick at);   // the drums themselves (stage 6)
    // The kit of the track's Kalibre Drums, or its Drum Pads' pads with sounds, if it plays one: the drum grid's rows (0105, 0128).
    std::optional<drumkit::Kit> drumKitOn (Id track) const;
    void chooseSongVersion (int index);
    void deleteSongVersion (int index);
    void freezeItself (Id);          // as adaptive freezing does it, to be unfrozen when it's chosen
    void unfreezeItself (Id);        // and then not a step in Undo
    void sendTo (Id track, Id to);   // this track, or every chosen one when it's one of them
    // Freeze (decision 0080): the track rendered, quietly, through its own plug-ins to a
    // 32-bit float WAV, and its plug-ins unloaded with their states kept. Unfreezing
    // deletes the render and loads them again as they were.
    void freeze (Id track, bool);
    // Bounce in Place (decision 0080): the clips rendered through their track's plug-ins
    // onto a new audio track under it, made like it; the clips muted. One undo step.
    void bounceInPlace (const std::set<Id>& clips);
    // A clip from the arrangement dropped on a Clip Launcher's slot (0152): rendered to audio, put there.
    void clipIntoLauncher (ClipLauncherProcessor&, Id clip, int column, int row);
    // Clips on one track into one (decision 0081): MIDI clips' notes into one clip;
    // audio clips into a new file, normalised, the clip's gain making up for it.
    void consolidate (const std::set<Id>& clips);
    // Join (decision 0141): the chosen clips on each track become one clip, one undo step.
    // MIDI clips merged; pieces of one recording put back together; other audio rendered
    // into a new file (as Consolidate). Says what it did, and what it couldn't.
    void join (const std::set<Id>& clips);
    // The track alone through its own plug-ins at unity (its clips, or just `onlyClips`), from
    // `start` to `end` seconds and `tail` more, into a 32-bit float WAV. Nothing else is unloaded.
    bool renderTrackAudio (Id track, const std::set<Id>& onlyClips, double start, double end, double tail,
                           const kf::File& out, kf::String& error, bool instrumentsOnly = false,
                           std::function<void (Project&)> adjust = {},   // changes to the copy rendered, never the song
                           bool tillSilent = false);                      // past the tail, on until it's fallen silent (0221)

    // Fix Note Timings and Volume (decision 0085): Note Position & Volume Fixer,
    // built in. The clip's track rendered quietly (its instruments, no effects),
    // each note found in the render, the render deleted, and each note moved so
    // its sound lands where it's written and turned up or down to match the
    // other notes of its articulation. One undo step.
    struct NoteFixOptions
    {
        enum class Timing { NoteDelay, MoveNotes, Off } timing = Timing::NoteDelay;
        enum class Volume { Cc7, Cc11, Velocity, Off } volume = Volume::Cc7;
        bool toAttack = true;   // line up the attack; false: the very start of the sound
    };
    bool fixNoteTimingsAndVolume (Id clip, const NoteFixOptions&);
    NoteFixOptions lastNoteFix;   // what the dialog chose last
    // After Undo or Redo: a frozen track whose render was deleted by Unfreeze is rendered again.
    void refreezeMissing();
    bool renderFrozen (Id track, const kf::File& out, kf::String& error);   // what a frozen track plays (0221)
    Id newMidiClip (Id track, Tick start, Tick length);
    void deleteSelection();
    void duplicateSelection();
    void splitAtCursor();
    void quantiseSelection();
    // AutoCC (decision 0060): the family the chosen MIDI clip's track names,
    // if any; and its CC lanes filled as AutoCC would play the clip.
    autocc::Found autoCcFor() const;
    void autoCc();
    void selectAllNotes();

    //==========================================================================
    // Audio (decision 0036; AudioEditing.cpp).
    kf::File fileOf (const Clip&, bool rendered = true) const;
    static bool readAudio (const kf::File&, kf::audio::Buffer<float>&, double& rate);
    // A sample edit on [start, end) of the clip's file (its own samples): the
    // result goes into a new file the clip then plays, so Undo brings the old one back.
    bool editAudio (Id clip, const kf::String& label, int start, int end,
                    std::function<void (kf::audio::Buffer<float>&, int start, int end)>);
    void normaliseClip (Id clip);
    void stripSilence (Id clip, double thresholdDb = -48.0);
    void quantiseAudio (Id clip, double strength = 1.0);
    std::vector<double> hitsIn (Id clip, double sensitivity = -1);    // seconds into its file; -1: transientSensitivity
    int splitAtTransients (Id clip, double sensitivity = -1);         // the pieces made (0095, 0130)
    void renderOfflineFx (Id clip);

    //==========================================================================
    // Devices.
    // `position`: where in the track's devices (its role's place still kept); -1, after its kind.
    void addPlugin (Id track, const kf::plugins::Description&, std::optional<DeviceRole> as = {}, int position = -1);
    // A new track, named for the plug-in, with it on: one undo step (the browser, 0125).
    // A new track after the chosen one with the plug-in on it, one undo step; named `name` when
    // given, else after the plug-in, and with `state` (JUCE's base64) as its settings when given.
    // `also` changes the new track in the same undo step (a patch's articulation map, 0184); the
    // library's settings then leave the track's map as it is.
    Id addPluginOnNewTrack (const kf::plugins::Description&, const kf::String& name = {}, const std::string& state = {},
                            std::function<void (Project&, Id track)> also = {});
    // Where a plug-in's file is on this Mac (its bundle), or none (0125).
    static kf::File pluginFile (const kf::plugins::Description&);
    void addBuiltIn (Id track, const PluginRef&, DeviceRole);
    // The Note Splitter (decision 0083): how many outputs, the track each goes to,
    // and a new track for each output without one. Each one undo step.
    void setSplitterOutputs (Id device, int count);
    void setSplitterTarget (Id device, int output, Id track);
    void makeSplitterTracks (Id device);
    bool placeToolBlock (DeviceInstance& from, const struct ToolBlock&);   // decision 0068
    void setDeviceActive (Id device, bool);
    // Every plug-in on the chosen tracks switched on or off (0188), one undo step; their settings kept.
    void setChosenPluginsActive (bool);
    bool chosenHavePlugins (bool active) const;   // whether any chosen track has a plug-in that is (or isn't) on
    void storeDeviceStates();   // every loaded plug-in's state into the project, before a save
    // For an edit (0220): only the plug-ins whose settings may have changed since they were last
    // kept are asked. Those asked are noted, so keepWhatGoes can ask the rest it needs.
    void storeChangedStates();

    // Presets and A/B (decision 0039; Presets.cpp).
    kf::File presetsFolder (const PluginRef&) const;
    std::vector<kf::File> presetsFor (const PluginRef&) const;
    bool savePreset (Id device, const kf::String& name);
    bool loadPreset (Id device, const kf::File&);
    // The preset's plug-in on a new track, with the preset loaded: one undo step (0125).
    Id presetOnNewTrack (Id fromDevice, const kf::File&);
    void loadProgram (Id device, int index);
    void switchAB (Id device);           // the other of the two settings being compared
    void copyToOther (Id device);        // the one heard now becomes the other too
    // The device's Random button (decision 0104): every control set by chance but
    // those for volume, tuning and pitch (randomsong::keepsItsValue), and meters.
    // One undo step. Returns how many were changed. `seed` 0: a new chance each time.
    int randomSettings (Id device, unsigned seed = 0);
    kf::String whyNoRandom (Id device) const;   // "a pitch tool", "a utility", or empty
    // Every scanned plug-in's controls, each marked random or kept and why, written to `out`
    // (Plug-in Manager > Random Settings Report..., 0104). Each plug-in is read in the helper.
    void randomSettingsReport (const kf::File& out);
    bool settingByChance = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // for work finished off the message thread   // the plug-in's own reports of those changes aren't touches
    void pluginChanged (const Project& before, const kf::String& label);
    Id changedDevice = 0;

    // Offline effects being edited in the Devices tab (decision 0039), or 0.
    Id offlineClip = 0;

    //==========================================================================
    // Capture (decision 0017).
    void captureMidi();
    // The clip it last made, and how many it has: a view that hasn't shown it yet has it arrive (0207).
    struct Captured { Id clip = 0; int count = 0; };
    Captured captured;
    void captureAudio (double seconds = 30);

    //==========================================================================
    // Last touched (decision 0024).
    struct Touched
    {
        Id track = 0, device = 0;
        int param = -1;
        AutoTarget::Kind kind = AutoTarget::Kind::DeviceParam;
        kf::String name;
        bool valid() const { return (device != 0 && param >= 0) || (track != 0 && kind != AutoTarget::Kind::DeviceParam); }
        bool isPlugin() const { return kind == AutoTarget::Kind::DeviceParam; }
    };
    Touched lastTouched;
    void touched (const Engine::Touch&);
    // A control of Kalibre's own was moved (a fader, a pan knob).
    void touchedMix (Id track, AutoTarget::Kind, const kf::String& name);
    // A control moved by a hand while playing writes automation in Touch,
    // Latch, Write and Trim. `value` 0-1; gesture 1 began, 0 a change, 2 ended.
    void writeAutomation (Id track, const AutoTarget&, double value, int gesture);
    std::vector<AutoPoint> automationClipboard;   // copied points (decision 0038)
    Tick automationClipboardLength = 0;
    void automateLastTouched();
    void learnLastTouched();             // MIDI learn: the next knob moved is mapped to it
    void mapped (const MidiMapping&, double value);
    void forgetMapping (size_t index);
    void modulateLastTouched (ModKind);
    // Modulators as devices (0148): added from Add > Kalibre with nothing to move
    // yet, their kind changed, targets added and taken away, printed into
    // automation over the chosen clip.
    static kf::String modulatorKindName (ModKind);   // "LFO", "ADSR Envelope"...
    Id addModulator (Id track, ModKind);
    void setModulatorKind (Id track, Id mod, ModKind);
    void setModulatorOn (Id track, Id mod, bool on);
    void addModulatorTarget (Id track, Id mod, Id device, int param, const kf::String& name);
    void removeModulatorTarget (Id track, Id mod, size_t index);
    void printModulator (Id track, Id mod);
    // A Drawn Wavetable with a shape made by chance, new each time (0150); and a
    // modulator given a new one (made a wavetable if it wasn't).
    Id addRandomModulator (Id track);
    void randomShape (Id track, Id mod);

    //==========================================================================
    // Snapping.
    Tick snapTick (Tick) const;     // nearest grid line, from the bar line
    Tick snapDown (Tick) const;
    Tick arrangeSnap (Tick) const;  // the same, to the arrangement's grid

    // The studio's sync and control surface settings (decisions 0034, 0035).
    ControlSettings studio;
    kf::File studioFile() const;
    void storeEditingChoices();   // the sensitivity and the activity log's switch
    kf::File editingFile() const;   // editing choices kept between songs (the transients' sensitivity)
    void setStudio (const ControlSettings&);
    std::function<void()> onStudioChanged;   // the surfaces reconfigure
    int agentsListening = 0;                 // the port AI agents reach Kalibre on (MCP, 0099), 0 when off

    // The window's keys (decision 0045): registered by the window, kept with the app.
    Keys keys;

    // Scripts.
    kf::File scriptsFolder() const;
    void runScript (const kf::File&);
    bool runScriptCode (const kf::String& code, const kf::String& name, kf::String& said);

    // The Random button (decision 0101): a new song by chance, from the plug-ins
    // scanned, Kalibre's own devices and the musician's sounds. Replaces the song
    // (the window asks to save first). `lastRandomParts`: a line a track.
    randomsong::Catalogue randomCatalogue (const library::Index& sounds);
    // `addTo` (Shift-click, 0119): its tracks added to this song instead, in its key and at
    // its tempo, one undo step; the song kept.
    bool randomSong (const library::Index& sounds, unsigned seed, bool addTo = false);
    std::vector<std::string> lastRandomParts;
    // The device rack's Random (0102): devices by chance onto a track, one undo step;
    // an instrument when it has none and plays notes. False when there was nothing to add.
    // `replace` (a click, 0119): the track's devices taken out first, in the same undo step;
    // Shift-click adds to them, as before.
    bool randomDevices (Id track, unsigned seed, bool replace = false);
    std::function<const library::Index*()> soundsIndex;   // the Sounds tab's scan, for the Samplers' sounds
    std::function<void (bool addTo)> onRandomSong;   // the top bar's button asks the window

    // The engine's state of mind, for the window.
    std::function<void()> onTransportChanged;

    // The family's REAPER scripts that hand phrases to Midular and MIDI Production
    // Center, run as they are (decision 0093). The chosen MIDI clips into the device.
    std::unique_ptr<class ReaperScripts> reaperScripts;
    bool loadChosenClipsInto (Id device);

    //==========================================================================
    // Ideas from the orchestral DAW (Orchestra.cpp; docs/research/ORCHESTRAL-DAW.md).
    // The piano roll's notes coloured by their track, velocity or pitch, and what each is
    // in its chord (decision 0157). Kept between songs.
    enum class NoteColours { Track = 0, Velocity = 1, Pitch = 2 };
    NoteColours noteColours = NoteColours::Track;
    bool showChordTones = false;
    // A track added with no name of its own has one of two random words (0222); the chosen track
    // is drawn twice the standard height (0223); how the notes being put in might go on is shown
    // in the piano roll (0224). Off until turned on, and kept.
    bool randomTrackNames = false, tallerChosenTrack = false, predictiveMidi = false;
    // How wide the track headers were dragged, in points at 100% text (0236); 0: as they come. Kept.
    static constexpr int narrowestHeaders = 150, widestHeaders = 800;
    int trackHeaderWidth = 0;
    // The CC1 lane drawn as pp to ff and hairpins (decision 0159). Kept between songs.
    bool cc1AsDynamics = false;
    void setPredictiveMidi (bool);
    // The idea shown kept: its notes put in the chosen clip, and chosen, in one undo step.
    void keepIdea (const std::vector<Note>&);
    // Small note tools (0157), each one undo step: on the chosen notes, or every note of the clip.
    void doubleAtOctave (int octaves);
    void removeDuplicateNotes();
    // The tracks named Horn 1, Horn 2... in their order; and copied, each `copies` times.
    void renameTracks (const std::vector<Id>&, const kf::String& base);
    void duplicateTracks (const std::vector<Id>&, int copies);
    // The notes the tracks' instruments can play (-1, -1: as their names say).
    void setRange (const std::vector<Id>&, int low, int high);
    // Carry On in the Same Combination (0157): the tracks playing the chosen note chosen,
    // and armed for MIDI, so what's played next is played by all of them.
    void carryOn();
    // The harmony lane (0158): a chord typed over a stretch (empty: Kalibre's again),
    // the line between two moved, the notes under it revoiced. Each one undo step.
    void typeChord (Tick start, Tick end, const kf::String& name);
    // The same, and the notes and audio under it changed from the chord there to it (0233): the chosen
    // clips, else those whose chords are shown, else every clip with notes. One undo step. What was
    // done is said; false when nothing could be.
    bool changeChord (Tick start, Tick end, const kf::String& from, const kf::String& to);
    std::set<Id> clipsOfChord (Tick start, Tick end) const;
    void moveChordChange (Id region, Tick at);
    void revoice (Tick from, Tick to, chords::Revoice);
    std::vector<harmony::ChordSpan> laneChords (const std::vector<harmony::ChordSpan>& heard) const;
    // Audio clips listened to for their chords and key (0232): those ready now. The rest start
    // being listened to, on a thread of their own; `heardCount` goes up, and everything's told,
    // as each is done. `waiting`: whether any isn't ready.
    harmony::HeardClips heardClips (bool detectedOnly, bool* waiting = nullptr);
    std::uint32_t heardCount = 0;
    // The song's scale set to the one its notes and audio are in, once the audio's been listened to.
    void findScale();
    void heardMore();   // an audio clip has been listened to
    Listening listening;
    bool findingScale = false;
    // MusicXML written clean (0160); kept between songs.
    bool cleanMusicXml = true;
    bool importTurnedOff = true;   // the Import window's Bring Them In Turned Off (0188, 0189)
    // Runs (0161), in the chosen clip, each one undo step.
    Id addRun (const Run&);
    void changeRun (const Run&);
    bool runFromChosenNotes();
    void runToNotes (Id run);
    const Run* chosenRun() const;   // the run of the chosen notes, when they're all one run's
    // Track presets (0162).
    kf::File presetsFolderForTracks;   // empty: beside the plug-in list (tests set it)
    kf::File trackPresetsFolder() const;
    std::vector<kf::File> trackPresets() const;   // those saved, by name
    bool saveTrackPreset (const std::vector<Id>& tracks, const kf::File&);
    bool loadTrackPreset (const kf::File&);
    // Tidy by Name (0163): the chosen tracks (or all) in score order, a folder a family.
    void tidyByName();
    // A folder named for a family (Strings, Brass...): the tracks outside folders of that
    // family moved into it, one undo step (0176). How many could be, for its menu.
    void gatherIntoFolder (Id folder);
    // Context Quantise (0180): each beat to the grid its notes or hits fit, straight,
    // triplet or dotted, from the editors' grid value. One undo step each.
    void contextQuantiseSelection();
    void contextQuantiseAudio (Id clip);
    // Give To (0178): the chosen notes copied to these tracks at the same place in the
    // song (or moved), one undo step. How many notes were given.
    int giveChosenNotes (const std::vector<Id>& tracks, bool move);
    int gatherable (Id folder) const;
    // The library database (0164): settings for each sample library, kept between songs.
    kf::File libraryDatabaseFile;      // empty: beside the plug-in list (tests set it)
    kf::File libraryDatabasePath() const;
    librarydb::Database libraryDatabase() const;
    void saveLibraryDatabase (const librarydb::Database&);
    // The best entry for the track's instrument applied (when one is added, too). True if it changed anything.
    // `withMap` false: the library's delay and range only, the track's map left (a patch's own, 0184).
    bool applyLibrarySettings (Id track, bool quietIfNone = true, bool withMap = true);
    bool rememberLibrarySettings (Id track, const kf::String& library);
    int importLibraryDatabase (const kf::File&);
    bool exportLibraryDatabase (const kf::File&);
    kf::String libraryNameFor (Id track) const;   // a first guess: the instrument's name, else the track's
    // SINE's articulations from its own state (0182): a SINE track's map made by itself, and
    // following a change of instrument in SINE. Only tracks whose SINE window is open, unless
    // `everyTrack`. True if a map changed.
    bool followSine (bool everyTrack, Id onlyTrack = 0);
    // What a track's header says under its name: "3 inside", "Frozen", "Unloaded until chosen".
    kf::String trackFootnote (Id track) const;
    // The export queue (0165): every export kept with the song, done in one go.
    bool runExportQueue (const kf::File& folder);
    std::vector<const Track*> playedOnce() const;
    bool exportJob (const ExportJob&, const kf::File& folder);
    // Half Time Record and Quick Sample Record (0166): the next recording only.
    void recordHalfTime();
    void quickSampleRecord();
    bool halfTimeTake() const { return halfTimeTempo.has_value(); }
    bool quickSampleTake = false;
    // Loading and freezing as needed (0167); kept between songs.
    bool adaptiveLoading = false, adaptiveFreezing = false;
    std::set<Id> parked;                 // tracks whose plug-ins wait unloaded
    std::set<Id> autoFrozen;             // tracks frozen because the computer was busy
    std::set<Id> tracksToPark() const;
    // Whether loading or freezing as needed, as they're set, could act on the
    // track: its header shows Keep Loaded only then, so names keep their room.
    bool mayUnload (const Track&) const;
    void setAdaptiveLoading (bool);
    void setAdaptiveFreezing (bool);
    void freezeWhatsHeaviest();          // after a busy playback: the heaviest tracks not being worked on
    double busiestLoad = 0;              // the highest load of the last playback, 0-1
    std::map<Id, double> trackPeakLoad;

private:
    // The articulation library as last read or saved, and its file's date and size then (0185).
    struct LibraryCache { kf::File file; std::int64_t modified = 0; std::int64_t size = -1; std::vector<ArticulationMap> maps; };
    mutable LibraryCache libraryCache;

    // Play Chords: what it works on (the tracks and the stretch chosen when it was turned
    // on, or when the choice changed since), the keys held and those of the chord so far.
    struct ChordScope { std::vector<Id> tracks; Tick from = 0, to = 0; std::set<Id> chosen; std::vector<Id> rangeTracks; Tick rangeFrom = 0, rangeTo = 0; };
    ChordScope chordScope;
    std::set<int> chordHeld;
    std::vector<int> chordPlayed;
    Tick chordAt = 0;
    bool takeChordScope();                 // false when nothing is chosen
    std::set<Id> chordClips() const;
    void playedChord();
    std::optional<Project> readDawProject (const kf::File&, int& unmatched, std::vector<std::string>& leftOut, std::map<std::string, int>& withoutSettings);
    static kf::String saidWithoutSettings (const std::map<std::string, int>&);   // plug-ins the file has no settings for (0237), or nothing
    std::optional<TempoMap> halfTimeTempo;
    void endHalfTime();
    void adaptiveTick();
    Project syncCopy() const;            // the project as the engine plays it: parked tracks' plug-ins off
    std::vector<double> taps;
    bool wasRecording = false;
    std::uint32_t lastAutosave = 0, lastBackup = 0;
    std::uint32_t lastSineCheck = 0;   // SINE's open windows looked at every two seconds (0182)
    kf::String lastBackupText;
    kf::String unsavedName;                  // what a song never saved is autosaved as
    double recordFromSeconds = 0;
    struct Writing { Id track = 0, lane = 0; Tick lastTick = 0; bool on = false; Project before; double trimFrom = -1; Tick trimStart = 0;
                     std::vector<AutoTarget> targets; };   // those written so far
    void finishWriting();
    void anotherSong();
    // A knob, or a JSFX's window, of one of Kalibre's own devices in the hand (UAT 23 December):
    // its settings before, and once it's let go of, one undo step if they've changed.
    struct Turning { Id device = 0; int param = -1, held = 0, version = 0; kf::String name; std::string state; };
    Turning turning;
    struct Turned { Id device = 0; int param = -1; std::uint32_t at = 0, change = 0; size_t steps = 0; };
    Turned turned;   // the last such step: a wheel's next notch joins it
    void beginTurning (Id device, int param, const kf::String& name);
    void endTurning (Id device);
    void jsfxHeld (DeviceInstance&, bool down);
    bool ownerWrites (Id track) const;   // its automation mode writes what's moved now
    Writing writing;

    void syncEngine();
    std::map<Id, int> deviceStates() const;
    void reloadChangedStates (const std::map<Id, int>&);
    // Undo and Redo that change which version plays (0103): the settings of the
    // plug-ins being unloaded, as they are now, go into the version they rest in.
    void carryPlayingStates (const Project& was);
    Id syncedSongId = 0;   // the song version the engine's plug-ins are for (0103)
    std::vector<song::TrackMix> lastMix;   // the mix as last synced, for grouped tracks
    void timerCallback() override;
    void finishRecording();
    // A take's MIDI so far, out of its track's lists as it's played (0248): where in the song (ticks
    // played in, seconds caught at a plug-in), and the message.
    struct CaughtMidi
    {
        struct One { double at; std::uint8_t bytes[3]; bool fromOutput; };
        std::vector<One> played, tapped;
        bool toldLost = false;
    };
    std::map<Id, CaughtMidi> caughtMidi;
    void gatherMidi();
    std::set<Id> askedForEdit;   // storeChangedStates'
    void keepWhatGoes (Project& before);
    std::map<Id, std::uint32_t> resetAt;   // watchBroken's: when each was last reset, 0 once given up on
    bool toldDisk = false, toldLost = false;   // watchRecording has said so, this recording
};

} // namespace kal
