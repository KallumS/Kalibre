// The Clip Launcher's grid (decision 0152): clips that play in time with the
// song, chosen by the clips' own buttons, a column's and a row's.

#include "Check.h"
#include "ClipLauncher.h"

#include <cmath>

using namespace kal;
using namespace kal::launcher;

namespace
{
Grid withClips()
{
    Grid g;   // 8 x 8
    for (int col = 0; col < 3; ++col)
        for (int row = 0; row < 2; ++row)
            g.at (col, row) = { "Loop", "/s/loop.wav", 4.0, false };
    return g;
}
} // namespace

TEST ("launcher: a grid is eight by eight, empty, nothing on (the musician asked for 8 x 8)")
{
    Grid g;
    CHECK_EQ (g.columns, 8);
    CHECK_EQ (g.rows, 8);
    CHECK_EQ (maxColumns, 8);
    CHECK_EQ (maxRows, 8);
    for (int c = 0; c < maxColumns; ++c)
        for (int r = 0; r < maxRows; ++r) { CHECK (g.at (c, r).empty()); CHECK (! g.at (c, r).on); }
    CHECK (! anyOn (g));
}

TEST ("launcher: a clip's button turns it on and off; an empty slot stays off")
{
    auto g = withClips();
    toggleSlot (g, 1, 0);
    CHECK (g.at (1, 0).on);
    CHECK (anyOn (g));
    toggleSlot (g, 1, 0);
    CHECK (! g.at (1, 0).on);
    toggleSlot (g, 3, 3);
    CHECK (! g.at (3, 3).on);
}

TEST ("launcher: a column's button turns all its clips on, or off when they all are")
{
    auto g = withClips();
    g.at (0, 1).on = true;
    CHECK (state (g, Line::Column, 0) == Lit::Some);
    toggle (g, Line::Column, 0);
    CHECK (g.at (0, 0).on && g.at (0, 1).on);
    CHECK (state (g, Line::Column, 0) == Lit::All);
    CHECK (! g.at (0, 2).on);   // empty: nothing to play
    toggle (g, Line::Column, 0);
    CHECK (! g.at (0, 0).on && ! g.at (0, 1).on);
    CHECK (state (g, Line::Column, 0) == Lit::None);
    CHECK (! g.at (1, 0).on);   // other columns untouched
    CHECK (state (g, Line::Column, 3) == Lit::Empty);
}

TEST ("launcher: a row's button the same across the row; Option-click plays that row only")
{
    auto g = withClips();
    g.at (2, 0).on = true;
    toggle (g, Line::Row, 1);
    CHECK (g.at (0, 1).on && g.at (1, 1).on && g.at (2, 1).on);
    CHECK (g.at (2, 0).on);
    only (g, Line::Row, 0);
    CHECK (g.at (0, 0).on && g.at (1, 0).on && g.at (2, 0).on);
    CHECK (! g.at (0, 1).on && ! g.at (1, 1).on && ! g.at (2, 1).on);
    only (g, Line::Column, 2);
    CHECK (g.at (2, 0).on && g.at (2, 1).on);
    CHECK (! g.at (0, 0).on && ! g.at (1, 0).on);
}

TEST ("launcher: a clip's length in beats, from its own tempo or the song's, a whole number of beats")
{
    // A 120 BPM loop of 4 s is 8 beats, whatever the song's tempo.
    CHECK_EQ (beatsFor (4.0, 120.0, 90.0), 8.0);
    // No tempo of its own: the song's. 2.05 s at 120 is 4 beats.
    CHECK_EQ (beatsFor (2.05, 0.0, 120.0), 4.0);
    // Never less than a beat.
    CHECK_EQ (beatsFor (0.1, 0.0, 120.0), 1.0);
}

TEST ("launcher: where in a clip the song is: locked to the song's beats, from its start")
{
    CHECK (std::abs (placeIn (0.0, 4.0)) < 1e-12);
    CHECK (std::abs (placeIn (2.0, 4.0) - 0.5) < 1e-12);
    CHECK (std::abs (placeIn (9.0, 4.0) - 0.25) < 1e-12);   // the third pass, a beat in
    CHECK (std::abs (placeIn (-1.0, 4.0) - 0.75) < 1e-12);  // a count-in comes round too
}

TEST ("launcher: the last column and row work like the rest")
{
    Grid g;
    g.at (7, 7) = { "Pad", "/s/pad.wav", 16.0, false };
    toggle (g, Line::Column, 7);
    CHECK (g.at (7, 7).on);
    toggle (g, Line::Row, 7);
    CHECK (! g.at (7, 7).on);
    CHECK (state (g, Line::Row, 7) == Lit::None);
}

TEST ("launcher: saved and read back the same; a bad text is no grid")
{
    auto g = withClips();
    g.at (1, 1).on = true;
    g.at (2, 0).gainDb = -6.0;
    g.at (7, 6) = { "Last", "/s/last.wav", 2.0, true };
    const auto back = fromJson (toJson (g));
    CHECK (back.has_value());
    CHECK (back && *back == g);
    CHECK (! fromJson ("{\"nope\":1}").has_value());
    CHECK (! fromJson ("not json").has_value());
}


//==============================================================================
// The Clip Launcher track (decision 0152 amended): a kind of track whose
// instrument is the launcher, fixed; effects after it as on any track.

#include "Edit.h"
#include "ProjectFile.h"

TEST ("launcher track: made with the launcher as its instrument, nothing to play into it, and it holds clips (prints)")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Launcher, "Loops");
    const auto* track = p.track (t);
    CHECK (track != nullptr);
    if (! track) return;
    CHECK (track->isLauncher());
    CHECK (track->holdsClips());
    CHECK_EQ (track->devices.size(), size_t (1));
    CHECK (track->devices.front().plugin == deviceRef());
    CHECK (track->devices.front().role == DeviceRole::Instrument);
    CHECK (edit::isFixed (*track, track->devices.front()));
    CHECK_EQ (track->input.audioChannel, -1);
    CHECK_EQ (track->input.midiDevice, std::string ("None"));
    // An ordinary track's devices are never fixed, the launcher's own included.
    const Id other = edit::addTrack (p, TrackKind::Track, "Keys");
    const Id d = edit::addDevice (p, other, deviceRef(), DeviceRole::Instrument);
    CHECK (! edit::isFixed (*p.track (other), *p.device (d)));
}

TEST ("launcher track: its launcher can't be taken away; only audio effects go on it, after the launcher")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Launcher, "Loops");
    const Id launcherDevice = p.track (t)->devices.front().id;
    edit::removeDevice (p, launcherDevice);
    CHECK (p.device (launcherDevice) != nullptr);
    PluginRef synth; synth.format = "Kalibre"; synth.identifier = "synth"; synth.name = "Kalibre Synth";
    CHECK_EQ (edit::addDevice (p, t, synth, DeviceRole::Instrument), Id (0));
    CHECK_EQ (edit::addDevice (p, t, synth, DeviceRole::MidiFx), Id (0));
    PluginRef verb; verb.format = "Kalibre"; verb.identifier = "test-gain:1"; verb.name = "Reverb";
    const Id fx = edit::addDevice (p, t, verb, DeviceRole::AudioFx, 0);   // asked to go first: it goes after
    CHECK (fx != 0);
    CHECK_EQ (p.track (t)->devices.size(), size_t (2));
    CHECK_EQ (p.track (t)->devices.front().id, launcherDevice);
    edit::moveDevice (p, fx, 0);
    CHECK_EQ (p.track (t)->devices.front().id, launcherDevice);
    edit::removeDevice (p, fx);
    CHECK_EQ (p.track (t)->devices.size(), size_t (1));
}

TEST ("launcher track: saved and opened again as one")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Launcher, "Loops");
    const auto back = file::load (file::save (p));
    CHECK (back.has_value());
    if (! back) return;
    const auto* track = back->track (t);
    CHECK (track && track->kind == TrackKind::Launcher && track->devices.size() == 1);
}
