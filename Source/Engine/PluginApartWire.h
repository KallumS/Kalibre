/*
    PluginApartWire - what Kalibre and a plug-in's helper write to each other
    (decision 0192, layer 2; docs/framework/plugins-apart.md, "The wire").

    Two lines (kf::apart), each a piece of shared memory with its doorbells:

    - The sound line, one call per block (or per piece of a block): the block's
      samples, written by Kalibre and played in place by the helper; the MIDI
      in and out; the transport; parameter changes at their samples; the
      plug-in's latency. Plain numbers only: no pointers, nothing that
      allocates. Parameter values are mirrored after it.
    - The control line, for what isn't real time: opening the plug-in, its
      parameters' names, preparing it, states, programs, texts. A request and
      its answer are streams of bytes (juce::MemoryOutputStream), sent in parts
      when bigger than the line (a Kontakt state can be 7 MB).

    Both sides are built from this one file, so they always agree; the
    channel's header (its magic and version) is checked by the helper as it
    starts (`Answerer::agrees`). `version` here counts this layout's changes.
*/

#pragma once

#include "Apart.h"

#include <atomic>
#include <cstdint>

namespace kal::wire
{
inline constexpr uint32_t version = 4;   // 2: the plug-in's window (layer 3); 3: ARA, drops, swipes (layer 7); 4: a note at a time (0208)

inline constexpr int maxSamples = 4096;      // a longer block is sent in parts
inline constexpr int maxChannels = 64;       // Kontakt's most outputs
inline constexpr int maxMidiEvents = 2048;
inline constexpr int maxMidiBytes = 64 * 1024;
inline constexpr int maxChanges = 4096;      // parameter changes at their samples, one call
inline constexpr int maxParameters = 16384;

struct MidiEvent
{
    int32_t sample = 0;      // within the call's samples
    uint32_t size = 0;
    uint32_t at = 0;         // where its bytes start in the data
};

struct Midi
{
    uint32_t count = 0, bytes = 0;
    MidiEvent events[maxMidiEvents];
    uint8_t data[maxMidiBytes];
};

// Where the song is, as the play head says (juce::AudioPlayHead::PositionInfo).
struct Transport
{
    uint32_t has = 0;              // which of these are known: a bit each, as below
    uint32_t playing = 0, recording = 0, looping = 0;
    double bpm = 120, ppq = 0, ppqOfBar = 0, seconds = 0, loopStart = 0, loopEnd = 0;
    int64_t samples = 0;
    int32_t numerator = 4, denominator = 4;
    uint64_t hostTimeNs = 0;

    enum Has : uint32_t { HasBpm = 1, HasPpq = 2, HasBar = 4, HasSeconds = 8, HasSamples = 16,
                          HasSignature = 32, HasLoop = 64, HasHostTime = 128, HasAny = 256 };
};

// A parameter set at a sample: the helper cuts the call there and sets it,
// as TimedPlugin would have in Kalibre (decision 0089), so a block of dense
// automation is still one call.
struct Change
{
    int32_t sample = 0;
    int32_t parameter = 0;
    float value = 0;
};

// One parameter's value, seen by both. Kalibre's changes and the plug-in's
// own are counted apart, so each side knows what's new from the other.
struct Parameter
{
    std::atomic<float> value { 0 };          // the latest, from either side: as the plug-in has it, once it's had it
    std::atomic<float> wanted { 0 };         // Kalibre's latest set, before the plug-in rounds it to its steps
    std::atomic<uint32_t> fromKalibre { 0 }; // counts Kalibre's sets
    std::atomic<uint32_t> fromPlugin { 0 };  // counts the plug-in's own changes
    std::atomic<uint32_t> gestures { 0 };    // counts its gestures' starts and ends: odd while one is going
};
static_assert (std::atomic<float>::is_always_lock_free);

// The plug-in's window (layer 3). Where Kalibre shows it is written by Kalibre's
// message thread and read by the helper's 60 times a second: never a call, so
// Kalibre's window never waits for a helper's. The helper shows the plug-in's
// window in a frameless one of its own, kept over that place.
struct Window
{
    // Kalibre's, written between two bumps of `placed` (odd while it's being written).
    std::atomic<uint32_t> placed { 0 };
    std::atomic<int32_t> visible { 0 };
    std::atomic<int32_t> x { 0 }, y { 0 }, width { 0 }, height { 0 };   // the part of it shown, on the screen (JUCE's units)
    std::atomic<int32_t> offsetX { 0 }, offsetY { 0 };                  // the plug-in's window's top left, from that part's
    std::atomic<float> scale { 1 };                                     // and how much it's shrunk to fit (0058)
    std::atomic<int64_t> owner { 0 };    // Kalibre's window: on the Mac its window number, on Windows its HWND, on Linux its X window
    std::atomic<uint32_t> raise { 0 };   // bumped when Kalibre's window comes forward: the helper's goes back over it

    // The helper's.
    std::atomic<int32_t> open { 0 };                                    // a window of the plug-in's is open
    std::atomic<uint32_t> resized { 0 };                                // the plug-in changed its own window's size:
    std::atomic<int32_t> naturalWidth { 0 }, naturalHeight { 0 };       // to this
    std::atomic<uint32_t> shown { 0 };                                  // the `placed` it last showed, and how (tests, troubleshooting)
    std::atomic<int32_t> shownVisible { 0 }, shownX { 0 }, shownY { 0 }, shownWidth { 0 }, shownHeight { 0 };

    // Keys the plug-in didn't use, for Kalibre's window (Space plays, as when it's in Kalibre).
    static constexpr int maxKeys = 64;
    struct Key { int32_t code = 0, modifiers = 0; uint32_t character = 0; };
    Key keys[maxKeys];
    std::atomic<uint32_t> keysWritten { 0 };

    // Sideways swipes over it (two fingers on a trackpad), for Kalibre's rack to move, as when
    // the plug-in is in Kalibre's own window. The helper keeps them only when Kalibre wants them.
    std::atomic<int32_t> swipesWanted { 0 };
    float swipes[maxKeys] = {};   // in pixels, positive: the content moves right
    std::atomic<uint32_t> swipesWritten { 0 };
};

struct Sound
{
    // Kalibre's call
    uint32_t samples = 0;
    uint32_t channels = 0;          // the buffer's: the most of the plug-in's ins and outs
    uint32_t changeCount = 0;
    uint32_t perNote = 0;           // its track is MPE: told of each note by itself, if it can be (0208)
    std::atomic<uint32_t> kalibreChanged { 0 };  // bumped after any parameter's fromKalibre, so the helper looks only then
    Transport transport;
    Change changes[maxChanges];
    Midi midiIn;

    // The helper's answer
    Midi midiOut;
    int32_t latency = 0;
    uint32_t inWorkgroup = 0;       // the helper's playing thread is in Kalibre's audio workgroup (Mac, layer 5)
    uint32_t parameterCount = 0;
    std::atomic<uint32_t> pluginChanged { 0 };   // bumped after any parameter's fromPlugin or gestures, so Kalibre looks only then

    Window window;

    alignas (64) float audio[maxChannels][maxSamples];   // in, then played in place: out
};

inline constexpr size_t soundBytes = sizeof (kf::apart::Header) + sizeof (Sound) + sizeof (Parameter) * maxParameters;

inline Sound& soundOf (const kf::apart::Memory& m) { return *static_cast<Sound*> (kf::apart::payloadOf (m)); }
inline Parameter* parametersOf (const kf::apart::Memory& m)
{
    return reinterpret_cast<Parameter*> (static_cast<char*> (kf::apart::payloadOf (m)) + sizeof (Sound));
}

//==============================================================================
// The control line.
enum class Op : uint32_t
{
    Open = 1,         // the plug-in's ref → what it is (Info)
    Prepare,          // rate, block, offline → latency
    Release,
    Reset,
    GetState,         // → its state
    SetState,         // its state →
    SetProgram,       // index → latency
    ChangeProgramName,   // unused since 0199 layer 7, piece 5c (Kalibre's plug-ins keep no renames, as its own hosting)
    ParameterText,    // index, value → text
    ParameterFromText,// index, text → value
    SetOffline,       // true/false
    Stop,             // the helper ends
    More,             // the next part of the last answer
    Part,             // a part of a request too big for one call; the last part carries the op
    CheckLayout,      // buses' layout → whether the plug-in takes it
    SetLayout,        // buses' layout → done or not (a sidechain or a second output turned on)
    OpenWindow,       // → its size, whether it can be resized, and its limits
    CloseWindow,
    SetWindowSize,    // width, height → the size it took
    SetWindowScale,   // scale (Windows: a VST3 asked to draw smaller, 0129) → its size
    WindowPicture,    // → a PNG of its window as shown (the browser's pictures, 0138; tests)
    // ARA (layer 7): the plug-in's ARA session runs in the helper, beside it (AraHost.h).
    AraStart,         // its archive (base64) → whether it offers ARA; joined to a document of its own
    AraState,         // → ready, how many times it has told news
    AraUpdate,        // the track's layout (AraLayout) → the document made to hold it
    AraArchive,       // → its archive (base64)
    AraEnd,           // the session ended, the plug-in stopped while it ends
    DropFile          // a file's path, where (0-1 across and down) → dropped on its own view (Kontakt's .nki, 0190); what it did
};

struct Control
{
    uint32_t op = 0;
    uint32_t partOf = 0;     // Part: the op this is a part of
    uint64_t total = 0;      // the whole request's or answer's bytes
    uint64_t offset = 0;     // where this part starts
    uint32_t bytes = 0;      // this part's bytes
    int32_t ok = 0;          // the answer: 1 done, 0 failed (the bytes say why)
    uint8_t data[4 * 1024 * 1024];
};

inline constexpr size_t controlBytes = sizeof (kf::apart::Header) + sizeof (Control);
inline Control& controlOf (const kf::apart::Memory& m) { return *static_cast<Control*> (kf::apart::payloadOf (m)); }
} // namespace kal::wire
