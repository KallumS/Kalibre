/*
    ClipLauncher - the Clip Launcher device's grid (decision 0152).

    Not a place to make a song, as Ableton's or Bitwig's: a grid of clips,
    each a sound file (a sample dropped in, or a clip rendered to audio), that
    play over and over in time with the song while it plays. Which ones play
    is chosen with buttons: each clip's own, a column's (all its clips) and a
    row's. A clip is locked to the song's beats from the song's start, so one
    switched on mid-song comes in at the right place, as if it had been
    playing all along.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <array>
#include <optional>
#include <string>

namespace kal::launcher
{

inline constexpr int maxColumns = 8;
inline constexpr int maxRows = 8;

struct Slot
{
    std::string name;          // shown on it
    std::string file;          // the sound; empty for an empty slot
    double beats = 4.0;        // how long one pass is, in the song's beats
    bool on = false;           // plays while the song plays
    double gainDb = 0.0;       // -36 .. +12

    bool empty() const { return file.empty(); }
    bool operator== (const Slot&) const = default;
};

// Eight by eight, always (the musician asked for 8 x 8).
struct Grid
{
    int columns = maxColumns, rows = maxRows;
    std::array<Slot, maxColumns * maxRows> slots {};

    Slot& at (int column, int row)             { return slots[static_cast<size_t> (row * maxColumns + column)]; }
    const Slot& at (int column, int row) const { return slots[static_cast<size_t> (row * maxColumns + column)]; }
    bool operator== (const Grid&) const = default;
};

// The Clip Launcher as a device: the instrument of a Clip Launcher track, fixed (0152).
PluginRef deviceRef();

bool anyOn (const Grid&);

// A clip's own button: on, off. An empty slot stays off.
void toggleSlot (Grid&, int column, int row);

// A column's or a row's button.
enum class Line { Column, Row };
enum class Lit { Empty, None, Some, All };     // how its button is lit: no clips; none on; some; all
Lit state (const Grid&, Line, int index);
// All its clips on; when they all are already, all off.
void toggle (Grid&, Line, int index);
// Its clips on and every other clip off (Option-click: play this row only).
void only (Grid&, Line, int index);

// How many beats a sound is: from its own tempo when it has one (a name's
// "120 BPM", or found in its hits), else the song's; a whole number, at least one.
double beatsFor (double seconds, double ownBpm, double songBpm);

// Where in a clip `beats` long the song is at `ppq` (quarter notes from the
// song's start): 0 at its start .. under 1, coming round every pass.
double placeIn (double ppq, double beats);

std::string toJson (const Grid&);
std::optional<Grid> fromJson (const std::string&);

} // namespace kal::launcher
