/*
    Edit - every change to a project, as a function.

    The window never changes the model directly: it calls one of these, once
    per gesture, so a drag is one undo step (decision 0008). They keep the
    model's rules - folders followed by what is inside them, clips and notes
    in order, a track's devices MIDI effects first and audio effects last.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <cmath>
#include <functional>
#include <set>
#include <string>

namespace kal::edit
{

//==============================================================================
// Tracks

// Adds a track after `after` (0: at the end), inside `parent` (0: top level).
Id addTrack (Project&, TrackKind, const std::string& name, Id after = 0, Id parent = 0);

// The colour a new track is given, however it's made (0212): the app's is one of the house's
// at random. None set, as in the tests: the model's own grey. A Summing track and a Return have their own.
using TrackColour = std::uint32_t (*) (const Project&);
TrackColour& newTrackColour();
// At most this many tracks (folders, returns and Summing tracks count; the master and
// the Cue track don't): whatever would make more is refused as a whole (decision 0088).
inline constexpr int maxTracks = 5000;   // 0088, raised from 1000 (0175)
inline constexpr const char* tooManyTracks = "Unable to add more than 5000 tracks";
inline bool overTrackLimit (const Project& p) { return (int) p.tracks.size() > maxTracks; }
// The Cue track (decision 0051): there's one at most; returns it if it's there already.
Id addCue (Project&);

// Removes a track. A folder takes everything inside it with it unless
// `keepContents`, when its tracks move up to the folder's own parent.
void removeTrack (Project&, Id, bool keepContents = false);

// A copy just after it, with new ids throughout; a folder brings its contents.
Id duplicateTrack (Project&, Id);
// New ids throughout a track (its versions, clips, notes, devices, lanes, modulators), its
// devices' ids followed wherever the track itself names them. Not its parent or sends.
void renumberTrack (Project&, Track&);

// Moves a track (and everything inside it) to just before `before` (0: the
// end), inside `parent`. A folder can't be moved into itself.
bool moveTrack (Project&, Id track, Id before, Id parent);

// Puts the tracks in a new folder, at the first one's place. They must share a parent.
Id wrapInFolder (Project&, const std::vector<Id>& tracks, const std::string& name);

// All the tracks below a folder, at any depth, in order.
std::vector<Id> descendants (const Project&, Id folder);

//==============================================================================
// Versions (decision 0006)

// Four at most (maxVersions); each has its own devices (decision 0050): a new
// one starts with copies of the active one's, under the same ids.
// Copies the active version into a new one and makes it active. Returns its index, or -1.
int newVersion (Project&, Id track);
// An empty new version, made active.
int newEmptyVersion (Project&, Id track);
bool deleteVersion (Project&, Id track, int index);   // the last one stays
void selectVersion (Project&, Id track, int index);
void renameVersion (Project&, Id track, int index, const std::string&);

//==============================================================================
// Song versions (decision 0103): the whole song, twice at most.

inline constexpr int maxSongVersions = 2;
// Version 2, a copy of 1, chosen; version 1 waits, stored. False if there are two.
bool newSongVersion (Project&);
// The other version plays; the one playing is stored. False if it's the one playing or isn't there.
bool selectSongVersion (Project&, int index);
// The other plays (as version 1) if it's the one playing that goes.
bool deleteSongVersion (Project&, int index);
// The version playing, as it's stored while the other plays.
StoredSong storeSong (const Project&);
// Whether the version not playing has a frozen track playing this render.
bool otherVersionUses (const Project&, const std::string& file);

//==============================================================================
// Clips

Id addClip (Project&, Id track, Clip);
Id addMidiClip (Project&, Id track, Tick start, Tick length);
void removeClips (Project&, const std::set<Id>& clips);
bool moveClip (Project&, Id clip, Tick newStart, Id newTrack = 0);
void resizeClip (Project&, Id clip, Tick newStart, Tick newEnd);   // trims from either side
// Returns the right half's id. `fine`: for audio, how far past `at` (seconds,
// under a tick) the cut really is, so it can be on a zero crossing (decision 0054).
Id splitClip (Project&, Id clip, Tick at, double fine = 0);
Id duplicateClip (Project&, Id clip);                              // just after itself
Id consolidateClips (Project&, const std::set<Id>& clips);         // MIDI clips on one track into one
// Loop Its Content, or let it go: the clip doubles and repeats what it plays.
// A MIDI clip's content is first moved to start where the clip does (its
// offset made 0), so the loop is just what it played (a split's right half
// looped silence before, and the editors wrote past the loop's end).
void loopContent (Project&, Id clip);
void sortClips (Track&);
// Strip Silence (decision 0036): an audio clip becomes one clip for each
// stretch of its file (seconds) that has sound, each in its place, with short fades.
std::vector<Id> keepSourceSpans (Project&, Id clip, const std::vector<std::pair<double, double>>& sourceSpans);
// Split at Transients (0095): an audio clip cut where each hit (seconds into
// its file) is heard, the pieces side by side as it played. The pieces' ids,
// first to last (the first keeps the clip's id). Hits within 10 ms of an edge are passed over.
std::vector<Id> splitAtSource (Project&, Id clip, const std::vector<double>& hitSeconds);
// Where it would be cut, without cutting: so a question can say how many clips it makes (0130).
std::set<Tick> cutsAtSource (const Project&, Id clip, const std::vector<double>& hitSeconds);
// Reverse (0095): a MIDI clip's notes and controllers played backwards within
// what it plays; an audio clip played backwards (its `reversed`).
void reverseClip (Project&, Id clip);
// Invert, upside down (0095): a MIDI clip's notes mirrored, its highest made
// its lowest; an audio clip's polarity flipped (its `inverted`).
void invertClip (Project&, Id clip);
// Humanise (0124): each note of a MIDI clip a little different, by chance: its
// velocity up to `amount` of itself either way (10%), its start up to `amount` of
// `grid` either way (a 1/16 grid: a fortieth of a beat), its length kept. Never
// before the clip's content starts. The same seed, the same notes.
void humanise (Project&, Id clip, Tick grid, unsigned seed, double amount = 0.1);

//==============================================================================
// Notes (in a MIDI clip; ticks are the clip's own, from its content start)

Id addNote (Project&, Id clip, Note);
void removeNotes (Project&, Id clip, const std::set<Id>& notes);
void moveNotes (Project&, Id clip, const std::set<Id>& notes, Tick dt, int dPitch);
void resizeNotes (Project&, Id clip, const std::set<Id>& notes, Tick dStart, Tick dEnd, Tick minLength);
void setVelocity (Project&, Id clip, const std::set<Id>& notes, int velocity);
void scaleVelocity (Project&, Id clip, const std::set<Id>& notes, double factor);
std::set<Id> duplicateNotes (Project&, Id clip, const std::set<Id>& notes, Tick dt);
void quantise (Project&, Id clip, const std::set<Id>& notes, Tick grid, double strength = 1.0, bool ends = false);
void transpose (Project&, Id clip, const std::set<Id>& notes, int semitones);
void legato (Project&, Id clip, const std::set<Id>& notes);
void humanise (Project&, Id clip, const std::set<Id>& notes, Tick timing, int velocity, unsigned seed);
std::set<Id> splitNotes (Project&, Id clip, const std::set<Id>& notes, Tick at);
void joinNotes (Project&, Id clip, const std::set<Id>& notes);
void setArticulation (Project&, Id clip, const std::set<Id>& notes, int articulation);
void sortNotes (MidiData&);

//==============================================================================
// Devices (decision 0007)

Id addDevice (Project&, Id track, const PluginRef&, DeviceRole, int position = -1);
void removeDevice (Project&, Id device);
// A device that can't be taken away or changed: a Clip Launcher track's launcher (0152).
bool isFixed (const Track&, const Device&);
void moveDevice (Project&, Id device, int newIndex);
// Switched off, its latency (samples at `rate`) is kept, so a delay can stand in for it (decision 0086).
void setDeviceActive (Project&, Id device, bool active, const std::string& stateIfUnloading = {}, int latency = 0, double rate = 0);
void normaliseChain (Track&);

//==============================================================================
// Routing

// Whether `from` may send to `to` without the sound coming back round to itself.
bool canRoute (const Project&, Id from, Id to);
bool addSend (Project&, Id from, Id to, double gainDb = -6.0);

//==============================================================================
// Automation

AutomationLane& laneFor (Track&, const AutoTarget&, double defaultValue);
double valueAt (const AutomationLane&, Tick, double fallback);
// Between ticks too: the audio thread follows a curve sample by sample.
double valueAtTicks (const AutomationLane&, double ticks, double fallback);
// The same, read on from `hint` (the point it was last between, kept by the caller): a
// lane read sample by sample finds its place at once, not by a search each sample
// (stage 2, layer 4). Exactly the value above; a hint from anywhere is safe.
double valueAtTicks (const AutomationLane&, double ticks, double fallback, size_t& hint);
// The same, to the bit, for reading a lane place after place (a block's samples): the stretch
// between two points is looked up once, and its bend worked out once, until a place is outside it.
class LaneReader
{
public:
    LaneReader (const AutomationLane& l, double f, size_t& h) : lane (l), fallback (f), hint (h) {}
    double at (double tick)
    {
        if (! (tick >= from && tick < to)) find (tick);
        if (flat) return value;
        double f = (tick - from) / length;
        if (bent) f = std::pow (f, bend);
        return value + rise * f;
    }

private:
    void find (double tick);
    const AutomationLane& lane;
    const double fallback;
    size_t& hint;
    double from = 1, to = 0;   // nothing read yet
    double value = 0, rise = 0, length = 1, bend = 1;
    bool flat = true, bent = false;
};
void addPoint (AutomationLane&, AutoPoint);
void removePointsIn (AutomationLane&, Tick from, Tick to);
// Writes a value at a tick as a performer would: Touch and Latch replace what
// was there from the last write to here.
void writeValue (AutomationLane&, Tick from, Tick to, double value);
// Let go of at `at` in Touch or Trim: just after it the lane is `original` again (nothing if that had no points).
void returnToLane (AutomationLane&, const AutomationLane& original, Tick at);
// Taken hold of at `at`: the lane up to it stays as `original` has it, instead of leading to the first value written.
void leaveLane (AutomationLane&, const AutomationLane& original, Tick at);
// Trim mode: over [from, to] the lane becomes what it was (`original`) moved by `delta`.
void writeTrim (AutomationLane&, const AutomationLane& original, Tick from, Tick to, double delta);
// Copy and paste: the points of [from, to), from `from`, with its two edges' values.
std::vector<AutoPoint> copyPoints (const AutomationLane&, Tick from, Tick to);
// Replaces [at, at + length) with them.
void pastePoints (AutomationLane&, const std::vector<AutoPoint>&, Tick at, Tick length);

//==============================================================================
// Undo (snapshots; the project is small without its audio)

class History
{
public:
    // Told of each step as it's done, undone or redone, by its name: the
    // activity log (0135).
    enum class Step { Done, Undone, Redone };
    std::function<void (Step, const std::string& label)> onStep;

    void push (const Project& before, std::string label);
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    std::string undoLabel() const { return canUndo() ? undoStack.back().label : std::string {}; }
    std::string redoLabel() const { return canRedo() ? redoStack.back().label : std::string {}; }
    bool undo (Project& current);
    bool redo (Project& current);
    void clear() { undoStack.clear(); redoStack.clear(); }
    // Something that isn't the musician's doing, made so in every step kept, not a step itself;
    // a step that then changes nothing goes (UAT 23 December).
    void amend (const Project& current, const std::function<void (Project&)>&);
    size_t size() const { return undoStack.size(); }

    static constexpr size_t limit = 500;

private:
    struct Entry { Project project; std::string label; };
    std::vector<Entry> undoStack, redoStack;
};

} // namespace kal::edit
