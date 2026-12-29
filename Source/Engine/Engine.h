/*
    Engine - the audio graph, the transport, plug-in instances, MIDI in.

    The project is turned into Kalibre's own audio graph (decision 0016; JUCE's
    AudioProcessorGraph until 0199 layer 7, piece 5c):
    a source, devices and a fader for every track, folders summing what's
    inside them, sends feeding returns, everything into the master. The graph
    lines up every path that meets at a sum by delaying the quicker ones -
    that is plug-in delay compensation, for AU, VST3 and CLAP alike.

    `sync` is called whenever the project changes. It keeps every plug-in
    instance that is still wanted (so a plug-in never reloads because a note
    moved), makes the ones that are new, drops deactivated ones (decision
    0010), rewires only when the shape of the project changed, and hands
    each track's playback lists to its source.

    The transport lives here: the audio callback moves the position, wraps
    the loop inside a block, and tells every node where the block is.
*/

#pragma once

#include "DeviceInstance.h"
#include "MidiMessage.h"
#include "Maths.h"
#include "OwnMidi.h"
#include "Messages.h"
#include "AraHost.h"
#include "Loudness.h"
#include "DeviceManager.h"
#include "MidiLearn.h"
#include "OwnPlayer.h"
#include "ParallelGraph.h"
#include "PluginManager.h"
#include "SyncDevices.h"
#include "TrackProcessors.h"


#include <map>
#include <mutex>
#include <set>

namespace kal
{
class SoundOnDisk;   // SoundOnDisk.h

// A processor the graph plays one at a time, never beside another: the
// Hardware Insert, which shares the interface's channels (0078).
bool mustRunAlone (DeviceInstance&);

class Engine : public kf::audio::DeviceCallback,
               private DeviceInstance::Listener,
               private kf::Timer,
               private kf::ChangeListener,
               private kf::audio::PlayHead
{
public:
    explicit Engine (PluginManager&);
    ~Engine() override;

    // Opens the audio device (the last one used, or the default). Returns an error, if any.
    kf::String startAudio (bool withInputs = true);
    // The same on the kinds of device given (tests: made-up cards).
    kf::String startAudioWith (std::vector<std::unique_ptr<kf::audio::DeviceType>> kinds, bool withInputs);
    kf::audio::DeviceManager& devices() { return deviceManager; }
    ownmidi::Inputs* midiInputs() { return ownMidiInputs.get(); }   // null until startAudio, or with no MIDI
    PluginManager& plugins() { return pluginManager; }

    //==========================================================================
    // The project (message thread).
    void sync (const Project&, Id liveTrack, const kf::File& projectFolder);

    DeviceInstance* deviceInstance (Id device) const;         // the device itself (0199 layer 7, piece 5c)
    kf::audio::Parameter* parameterOf (Id device, int index) const;   // one of its controls, or null
    // Where a parameter sits before its track's modulators move it (0148): their
    // base while modulated, else its value now.
    float modulationBase (Id track, Id device, int param, float fallback = 0.5f) const;
    // Load (decision 0038): each track's plug-ins' share of real time, and blocks that came late.
    double trackCpu (Id track) const;
    double secondsIn (Id device) const;   // a device's time on the audio threads, all told since it was made (KalibreBench)
    bool isResting (Id device) const;       // left out of the blocks now, having nothing to play (0202)
    // What Match Loudness is doing to a device's output now, in dB (decision 0056).
    float matchingDb (Id device) const;
    // The share of the time there is that's used: the block's, and what's played ahead of it (0204).
    double cpu();
    // Every performance core (decision 0078), or the audio thread alone.
    void setParallel (bool on) { graph.setParallel (on); }
    bool isParallel() const { return graph.isParallel(); }
    int audioThreads() const { return graph.workers() + 1; }
    ParallelGraph& audioGraph() { return graph; }   // tests
    // Kalibre's own player plays the sound card's blocks: with Kalibre's own graph (0199, layer 3).
    bool ownPlayer() const { return true; }   // Kalibre's own player and graph, the only ones (0199 layer 7, piece 5c)
    // Removed nodes are deleted a second and a half on, once nothing else holds them
    // and no window of theirs is open (the engine's timer calls it; tests give `now`).
    void letGoOfOld (std::uint32_t now);
    size_t waitingToGo() const { return graveyard.size(); }   // tests
    int dropouts() const;
    void resetDropouts();
    // A different song (opened, new, from a template, by chance): every plug-in the
    // last one had is let go of. Devices are numbered from 1 in every song, so an
    // instance kept by its number would play the next song with the last one's settings.
    void newSong();
    int loadedPlugins() const { return (int) allDevices.size(); }   // plug-in instances in memory (tests, 0103)
    Fader* fader (Id track) const;
    TrackSource* source (Id track) const;
    // Where a track's recording is written: its source, or for a Summing
    // track the recorder hearing the master (decision 0052).
    TrackSource* recordSource (Id track) const;
    int latencySamples();
    // How long after its place in the song what plays is heard, in seconds: the graph's delay (its
    // plug-ins') and the interface's own out (0228).
    double heardLateSeconds() const;
    // Audio thread, once this block's been played (a player beside the engine's): how long from the
    // block's start until a beat of the song's heard, its plug-ins' delay counted; 0 when it isn't playing.
    double secondsToNextBeat();
    // How long after the moment it was heard a note played with it is put in the song: that, and
    // the block it waits for (0228).
    double playedLateSeconds() const;
    double sampleRate() const { return rate; }

    // A device's saved state, as the project keeps it (base64); `version`
    // for a device of a version that isn't playing (decision 0050).
    std::string stateOf (Id device) const;
    // Its plug-in made afresh at the next sync, from the song's state (Load Again, 0192).
    void remake (Id device);
    // Those that put out what isn't a number (0220), or numbers far too big to be sound (0239),
    // since last asked; quick when none has.
    struct BrokenDevice { Id id = 0; bool tooLoud = false; };
    std::vector<BrokenDevice> brokenDevices();
    Id deviceOf (const kf::audio::Processor* p) const;   // the song's device playing it, or 0
    Id deviceIdOf (const DeviceInstance*) const;
    std::string stateOf (Id device, Id version) const;
    // Whether a plug-in's settings may be other than when stateOf last gave them (0220); false if it isn't loaded.
    bool settingsMayDiffer (Id device) const;
    bool settingsMayDiffer (Id device, Id version) const;
    std::string araStateOf (Id device) const;
    // How many channels a plug-in's sidechain input has (0: none).
    int sidechainChannels (Id device) const;
    static bool enableSidechain (DeviceInstance&);

    //==========================================================================
    // Transport.
    void play();
    void stop();
    void setRecording (bool);
    bool isPlaying() const { return playing.load(); }
    bool isRecording() const { return recording.load(); }
    void locate (double seconds);
    double position() const { return pos.load(); }
    // Where the music heard right now is: the position less what the graph delays it by.
    double heardPosition();
    // The same, between blocks too (0121): where the last block began, plus the time since,
    // so a playhead drawn many times a block moves evenly, not in a block's steps. Any thread.
    double smoothPosition() const;
    void setLoop (bool on, double start, double end);
    void setCountIn (double seconds) { countInSeconds = seconds; }

    //==========================================================================
    // Playing a note to hear it (clicking in the piano roll).
    // A message as if played on a keyboard (the tests play notes in with it).
    void playIn (const kf::midi::Message& m) { handleIncomingMidiMessage (m); }
    std::atomic<std::uint32_t> notesPlayedIn { 0 };   // notes from MIDI keyboards, for the top bar's timer (0091)
    void audition (Id track, int pitch, int velocity = 100, double seconds = 0.3);

    //==========================================================================
    // Last touched (decision 0024): whatever control a hand moves last.
    struct Touch
    {
        Id device = 0;
        int param = -1;
        kf::String name;
        float value = 0;
        int gesture = 0;   // 1 began, 0 a change, 2 ended
    };
    std::function<void (const Touch&)> onTouched;
    // While a plug-in's whole state is put back (A/B, a preset, Undo, switching
    // it on), the controls it sets weren't touched by hand (decision 0133).
    struct QuietTouches
    {
        explicit QuietTouches (Engine& e) : engine (e) { ++engine.quietTouches; }
        ~QuietTouches() { --engine.quietTouches; }
        Engine& engine;
    };
    int quietTouches = 0;   // message thread

    // MIDI learn (decision 0032).
    std::atomic<bool> learning { false };
    // Step input (decision 0076): keys played in are told to the window too, as they're played.
    std::atomic<bool> stepInputOn { false };
    std::function<void (int pitch, int velocity, bool on)> onStepKey;
    // Play Chords (0177): keys played in told to the window too, to revoice the chosen clips.
    std::atomic<bool> chordInputOn { false };
    std::function<void (int pitch, int velocity, bool on)> onChordKey;
    void setMappings (std::vector<MidiMapping>);
    std::function<void (int channel, int controller)> onLearned;
    std::function<void (const MidiMapping&, double value)> onMapped;

    // Messages for control surfaces and sync, taken out before the tracks hear them.
    std::function<bool (const kf::String& device, const kf::midi::Message&)> surfaceInput;
    std::function<void (const kf::String& device, const kf::midi::Message&)> syncInput;
    std::function<void (const kf::String&)> onMessage;
    std::function<void()> onAudioReady;
    std::function<void()> onDevicePluginChanged;   // a plug-in's own state changed
    // A plug-in just loaded often says it's changed as it finishes loading: not believed until
    // it's been quiet this long (or a hand turns something in it), so a song isn't Edited
    // merely by opening it (UAT 23 December).
    std::uint32_t settleMs = 5000;

    //==========================================================================
    struct RenderOptions
    {
        double start = 0, end = 0;          // seconds
        double tail = 2.0;                  // seconds more of the song, played on past the end
        // Record the Tail (0097): after the end nothing new plays, and what's sounding
        // (releases, reverbs, delays) rings until it's silent, at most ringOutMax seconds.
        bool ringOut = false;
        double ringOutMax = 30.0;
        // Freeze and bounce (0221): the song played on past `tail` till a second's gone by silent,
        // at most ringOutMax more: its lanes and modulators go on, as the song would.
        bool tillSilent = false;
        // The Second Pass (0097): the range played once unheard, then exported the second
        // time through, so what rings past its end is heard at its start (a loop that loops).
        bool secondPass = false;
        double sampleRate = 48000;
        int bitDepth = 24;
        bool normalise = false;
        double loudnessTarget = 0;          // LUFS (e.g. -14); 0 leaves the level alone
        double truePeakCeiling = -1.0;      // dBTP the loudness gain may not push past
        bool dither = true;
        kf::String format = "wav";        // wav, aiff, flac, mp3
        int mp3Kbps = 320;
        bool unlessSilent = false;          // a stem: with nothing in it no file is made, and one that was there stays (0248)
        bool playEverything = false;        // tests: with tracks soloed, every other track's plug-ins played too, though not heard
        Metadata metadata;                  // the song's details, written into the file (decision 0041)
    };
    // Renders the project as it would play (not in real time) into a file.
    // The device is paused while it works. `progress` returning false cancels.
    bool render (const Project&, const kf::File& folder, const kf::File& out, const RenderOptions&,
                 std::function<bool (float)> progress, kf::String& error);

    // One track, through its own plug-ins, into a 32-bit float WAV (freeze and bounce,
    // decision 0080). The others' plug-ins stay loaded but aren't played.
    bool renderTrack (const Project&, Id track, const kf::File& folder, const kf::File& out,
                      double start, double end, double tail, kf::String& error, bool tillSilent = false);

    // Offline effects on one audio clip: its audio through a chain, into a new file.
    bool renderOfflineFx (const Clip&, const kf::File& source, const kf::File& out, kf::String& error);

    // Consolidate (decision 0081): some of a track's audio clips, as they play (gain,
    // fades, warping, loops; no plug-ins), mixed at 64 bits from `from` to `to` into a
    // new 32-bit float WAV at the song's rate, normalised to 0 dBFS. `peak` is the
    // level it was turned up from: the new clip's gain, so it plays as loud as before.
    bool renderClips (const Project&, Id track, const std::set<Id>& clips, Tick from, Tick to,
                      const kf::File& folder, const kf::File& out, double& peak, kf::String& error);

    Shared shared;
    AudioCache cache;
    SyncDevices syncDevices;   // MIDI clock, timecode, Link (decision 0034)
    // The depth a file of this kind is written with, asked for `bits`: AIFF and FLAC hold whole
    // numbers of 24 bits at most (0221).
    static int depthFor (const kf::String& format, int bits) { return format == "aiff" || format == "flac" ? kf::limit (16, 24, bits) : bits; }
    bool lastExportFolded = false;                   // a surround mix, folded down to two channels (0228)
    double lastExportLoudness = loudness::silence;   // what the last export measured, after its gain
    bool lastExportSilent = false;                   // nothing over -120 dBFS in it, before any dither
    double lastExportRate = 0;                       // the rate it was written at
    bool keepFrozenLoaded = false;                   // a frozen track's plug-ins stay loaded, unplayed: frozen only for an export (0221)
    float lastExportPeak = 0;                        // its loudest sample, as written (1 is full scale, 0133)
    bool lastExportWhole = false;                    // written in whole numbers (16 or 24 bits, MP3): over 1 clips

    // The sound card's callback (the audio thread)
    void audioDeviceIOCallback (const float* const*, int, float* const*, int, int) override;
    void audioDeviceAboutToStart (kf::audio::Device*) override;
    void audioDeviceStopped() override;

private:
    PluginManager& pluginManager;
    std::mutex mappingLock;
    std::vector<MidiMapping> mappings;
    kf::audio::DeviceManager deviceManager;   // Kalibre's own (0199 layer 7, piece 5b)
    ParallelGraph graph;   // played on every performance core (decision 0078)
    OwnPlayer playerOwn;                 // Kalibre's own player, the only one (0199 layer 7, piece 5c)
    // A message that's come in now, for the next block, whichever player plays it.
    void collect (const kf::midi::Message&);

    using NodeID = ParallelGraph::NodeID;
    using Node = ParallelGraph::Node;   // Kalibre's, standing for JUCE's unless the graph is its own (0193)

    struct TrackNodes
    {
        Node::Ptr source, fader;
        Node::Ptr recorder;   // a Summing track's: hears the master, records it (decision 0052)
        Node::Ptr gate, blend; // an FX track's, on the master bus (decision 0172)
        std::map<Id, Node::Ptr> sends;
    };
    std::map<Id, TrackNodes> tracks;
    // Every version's devices, by (version, device): a device keeps its id in
    // each version it's copied to, with an instance of its own (decision 0050).
    using VersionedId = std::pair<Id, Id>;
    // ARA documents whose plug-ins are on their way out, each let go of once its plug-in is
    // (AraSession::leavePlugin). Before everything that holds a plug-in, so it's gone after it.
    std::vector<std::pair<DeviceInstance*, std::unique_ptr<AraSession>>> araLeaving;
    void endAra (Id device, bool pluginGoes);
    std::map<VersionedId, Node::Ptr> allDevices;
    std::map<VersionedId, std::string> allKeys;   // what each node was made from, to notice a swap
    std::uint32_t brokenSeen = 0;
    std::map<Id, Node::Ptr> deviceNodes;          // the playing versions' devices, by device id
    std::map<Id, Id> trackOf;                     // each playing device's track
    Id tailRead = 0;                              // the device whose tail was last read (measureLoad)
    void lineUpAutomation();                      // each fader, send and plug-in told how late it hears (0096)
    std::map<std::pair<Id, int>, Node::Ptr> splitNodes;
    std::map<Id, Node::Ptr> heldDelays;   // switched-off effects' delays, by device (decision 0086)
    int heldSamples (const Device& d) const
    {
        if (d.offLatency <= 0) return 0;
        return d.offLatencyRate > 0 ? kf::roundToInt (d.offLatency * rate / d.offLatencyRate) : d.offLatency;
    }   // the Note Splitters' outputs, by (device, output) (decision 0083)
    std::map<Id, DeviceInstance*> araOwner;   // the device each ARA session was started on
    struct Settling { std::uint32_t made = 0, last = 0; };
    std::map<const DeviceInstance*, Settling> settling;   // plug-ins just loaded (message thread)
    bool stillSettling (const DeviceInstance*);
    std::atomic<int> cardLatency { 0 };   // how late the card plays, in samples
    int cardInLatency = 0;                // and how late what comes in is (message thread)
    void tellRecorders();                 // how late what each track records comes to it (0228)
    double afterMaster = 0;               // the Cue track's own delay, after the master, in samples
    int latencyCountdown = 0;
    bool rendering = false;   // exporting: the Cue track is left out (decision 0051)
    std::atomic<int> startedInputs { 0 };   // the input channels of the device last started
    // A block longer than was said, in parts: where each channel's part begins (0248).
    static constexpr size_t mostPieceChannels = 256;
    std::vector<const float*> pieceIns;
    std::vector<float*> pieceOuts;
    bool renderHeardOnly = false;   // rendering: a track not heard for another's solo isn't played (UAT 23 December)
    Id renderOnlyTrack = 0;   // rendering one track alone (decision 0080)
    std::map<Id, std::unique_ptr<AraSession>> araSessions;
    // Kalibre's own MIDI inputs, when its own devices are asked for (0193, layer 6).
    std::unique_ptr<ownmidi::Inputs> ownMidiInputs;
    std::set<Id> araTracks;
    Node::Ptr audioIn, audioOut, midiIn, metronomeNode;
    std::vector<std::pair<Node::Ptr, std::uint32_t>> graveyard;   // let go of later (letGoOfOld)
    static bool readyToGo (const Node&, std::uint32_t buried, std::uint32_t now);
    std::vector<std::int64_t> shape;   // the wiring last built, as numbers (Engine::sync)
    // What each track's playing data was last made from (Engine::sync, layer 3): a track
    // that, and everything around it, hasn't changed since keeps its data.
    struct Synced
    {
        Track track;
        std::vector<const void*> uses;   // the nodes its data points at, by address: not held
    };
    std::map<Id, Synced> syncedTracks;
    // An export's sound, played and kept on the disk, brought to its level and written into `part` (0246).
    bool finishExport (SoundOnDisk&, int frames, const kf::File& part, const RenderOptions&, SurroundFormat, double rate, kf::String& error);
    // Every clip's sound waited for before an export: what would be missed in it that can't be had, or
    // hasn't come, as a message; nothing if it's all there (0246).
    kf::String soundMissing (const Project&, const kf::File& folder, const RenderOptions&, const std::function<bool (float)>& progress);
    // sync's steps, in EngineSync.cpp, and what they share.
    struct Syncing;
    void syncNodes (Syncing&);
    std::vector<std::int64_t> wiringOf (Syncing&);
    void rewire (Syncing&);
    void wireEffects (Syncing&);
    void wireInto (Syncing&, const Track&);
    void wireSidechains (Syncing&, const Track&);
    void wireOut (Syncing&, const Track&);
    void wireFurtherOutputs (Syncing&, const Track&);
    void wireSends (Syncing&, const Track&);
    void wireSplitters (Syncing&);
    void syncPlaces (Syncing&);
    void syncAra (Syncing&);
    void syncTracks (Syncing&);
    void setMixer (Syncing&, const Track&);
    bool syncPlaying (Syncing&, const Track&, bool sameAround);
    std::unique_ptr<TrackSource::Data> playingData (Syncing&, const Track&);
    std::unique_ptr<TrackSource::Mix> lanesOf (Syncing&, const Track&, TrackSource::Data&);
    void modulatorsOf (const Track&, const TrackSource::Data* before, TrackSource::Data&);
    void letGoOfModulated (const TrackSource::Data* old, const TrackSource::Data& now);
    int midiRoomFor (const TrackSource::Data&) const;
    void setUpSource (TrackSource&, const Track&);
    std::vector<const void*> usesOf (const Track&, const TrackNodes&) const;
    std::vector<std::shared_ptr<const CachedAudio>> regionAudioOf (const Syncing&, const Track&, const TrackSource::Data& had);
    TempoMap syncedTempo;
    std::vector<ArticulationMap> syncedMaps;
    kf::File syncedFolder;
    std::set<Id> syncedAra;

    double rate = 48000;
    int blockSize = 512;

    std::atomic<bool> playing { false }, recording { false };
    double aheadShare = 0, aheadSeconds = 0, aheadAsked = 0;   // cpu()'s: the last half-second's
    static constexpr double noJump = -1.0e9;
    std::atomic<double> pos { 0 }, seekTo { noJump };
    // Where a recording begins: after a count-in, where playing was asked
    // from, not the bar of clicks before it (decision 0133).
    std::atomic<double> recordFrom { noJump };
    // The song's scale, for a ScaleView added to it (0133).
    int songRoot = 0, songScale = 0;
    // When the last block played began, and where (0121): written by the audio thread
    // between two counts of `stampSeq` (odd while writing), read without a lock.
    std::atomic<std::uint32_t> stampSeq { 0 };
    std::atomic<double> stampPos { 0 }, stampMs { 0 };
    std::atomic<bool> loopOn { false };
    std::atomic<double> loopStart { 0 }, loopEnd { 0 };
    double countInSeconds = 0;
    std::atomic<bool> waitingForLink { false };
    Swap<TempoMap> tempo;
    TempoMap tempoCopy;
    Id liveTrack = 0;

    // The audio thread's own reading of the transport, for plug-ins.
    kf::audio::Position info;   // where the song is, for this block (Kalibre's own play head)
    std::optional<kf::audio::Position> getPosition() const override { return info; }

    void handleIncomingMidiMessage (const kf::midi::Message& m) { incoming ({}, m); }
    void incoming (const kf::String& from, const kf::midi::Message&);
    // Each device heard itself (0199 layer 7, piece 5c, step 4, part 3), not JUCE's face for it.
    void audioProcessorParameterChanged (DeviceInstance*, int index, float value) override;
    void audioProcessorParameterChangeGestureBegin (DeviceInstance*, int index) override;
    void audioProcessorParameterChangeGestureEnd (DeviceInstance*, int index) override;
    void audioProcessorChanged (DeviceInstance*, const DeviceInstance::ChangeDetails&) override;
    void touched (DeviceInstance*, int index, float value, int gesture);
    void timerCallback() override;
    // The device manager changed (a card chosen on the Audio tab, its rate, its channels):
    // its state is kept in Audio.xml for the next start, as JUCE's apps keep it.
    void changeListenerCallback (kf::ChangeBroadcaster*) override;

    Node::Ptr nodeForDevice (const Device&, Id version, kf::String& error);
    static DeviceInstance* deviceInstanceOf (const Node::Ptr&);   // the device a node plays, if it's one
    std::map<Id, std::vector<Id>> trackDevices;
    std::map<Id, std::int64_t> lastBusy;
    std::map<Id, double> trackLoad;
    std::int64_t lastLoadTicks = 0;
    int loadCountdown = 0;
    std::atomic<int> late { 0 };
    int dropoutBase = 0;
    void measureLoad();
    std::shared_ptr<bool> aliveToken = std::make_shared<bool> (true);   // for messages sent to the message thread
    void bury (Node::Ptr);
};

} // namespace kal
