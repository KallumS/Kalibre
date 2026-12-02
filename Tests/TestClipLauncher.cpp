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
    Grid g;   // 4 x 4
    for (int col = 0; col < 3; ++col)
        for (int row = 0; row < 2; ++row)
            g.at (col, row) = { "Loop", "/s/loop.wav", 4.0, false };
    return g;
}
} // namespace

TEST ("launcher: a new grid is four by four, empty, nothing on")
{
    Grid g;
    CHECK_EQ (g.columns, 4);
    CHECK_EQ (g.rows, 4);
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

TEST ("launcher: columns and rows added up to eight, taken away only when empty")
{
    Grid g;
    CHECK (addColumn (g));
    CHECK_EQ (g.columns, 5);
    for (int i = 0; i < 10; ++i) addRow (g);
    CHECK_EQ (g.rows, maxRows);
    CHECK (! addRow (g));
    g.at (0, 7) = { "Pad", "/s/pad.wav", 16.0, true };
    CHECK (! removeRow (g));   // its last row holds a clip
    g.at (0, 7) = {};
    CHECK (removeRow (g));
    CHECK_EQ (g.rows, maxRows - 1);
}

TEST ("launcher: saved and read back the same; a bad text is no grid")
{
    auto g = withClips();
    g.at (1, 1).on = true;
    g.at (2, 0).gainDb = -6.0;
    g.columns = 6;
    const auto back = fromJson (toJson (g));
    CHECK (back.has_value());
    CHECK (back && *back == g);
    CHECK (! fromJson ("{\"nope\":1}").has_value());
    CHECK (! fromJson ("not json").has_value());
}
