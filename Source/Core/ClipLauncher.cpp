#include "ClipLauncher.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>

namespace kal::launcher
{

using json = nlohmann::json;

namespace
{
template <typename Fn> void eachIn (Grid& g, Line line, int index, Fn fn)
{
    if (line == Line::Column) { for (int r = 0; r < g.rows; ++r) fn (g.at (index, r)); }
    else                      { for (int c = 0; c < g.columns; ++c) fn (g.at (c, index)); }
}
template <typename Fn> void eachIn (const Grid& g, Line line, int index, Fn fn)
{
    if (line == Line::Column) { for (int r = 0; r < g.rows; ++r) fn (g.at (index, r)); }
    else                      { for (int c = 0; c < g.columns; ++c) fn (g.at (c, index)); }
}
bool inRange (const Grid& g, Line line, int index)
{
    return index >= 0 && index < (line == Line::Column ? g.columns : g.rows);
}
} // namespace

bool anyOn (const Grid& g)
{
    for (int c = 0; c < g.columns; ++c)
        for (int r = 0; r < g.rows; ++r)
            if (g.at (c, r).on && ! g.at (c, r).empty()) return true;
    return false;
}

void toggleSlot (Grid& g, int column, int row)
{
    if (column < 0 || column >= g.columns || row < 0 || row >= g.rows) return;
    auto& s = g.at (column, row);
    s.on = ! s.empty() && ! s.on;
}

Lit state (const Grid& g, Line line, int index)
{
    if (! inRange (g, line, index)) return Lit::Empty;
    int clips = 0, on = 0;
    eachIn (g, line, index, [&] (const Slot& s) { if (! s.empty()) { ++clips; if (s.on) ++on; } });
    return clips == 0 ? Lit::Empty : on == 0 ? Lit::None : on == clips ? Lit::All : Lit::Some;
}

void toggle (Grid& g, Line line, int index)
{
    if (! inRange (g, line, index)) return;
    const bool all = state (g, line, index) == Lit::All;
    eachIn (g, line, index, [all] (Slot& s) { s.on = ! s.empty() && ! all; });
}

void only (Grid& g, Line line, int index)
{
    if (! inRange (g, line, index)) return;
    for (auto& s : g.slots) s.on = false;
    eachIn (g, line, index, [] (Slot& s) { s.on = ! s.empty(); });
}

bool addColumn (Grid& g) { if (g.columns >= maxColumns) return false; ++g.columns; return true; }
bool addRow (Grid& g)    { if (g.rows >= maxRows) return false; ++g.rows; return true; }

bool removeColumn (Grid& g)
{
    if (g.columns <= 1 || state (g, Line::Column, g.columns - 1) != Lit::Empty) return false;
    for (int r = 0; r < maxRows; ++r) g.at (g.columns - 1, r) = {};
    --g.columns;
    return true;
}

bool removeRow (Grid& g)
{
    if (g.rows <= 1 || state (g, Line::Row, g.rows - 1) != Lit::Empty) return false;
    for (int c = 0; c < maxColumns; ++c) g.at (c, g.rows - 1) = {};
    --g.rows;
    return true;
}

double beatsFor (double seconds, double ownBpm, double songBpm)
{
    const double bpm = ownBpm > 0 ? ownBpm : (songBpm > 0 ? songBpm : 120.0);
    return std::max (1.0, std::round (std::max (0.0, seconds) * bpm / 60.0));
}

double placeIn (double ppq, double beats)
{
    if (beats <= 0) return 0;
    const double x = std::fmod (ppq, beats) / beats;
    return x < 0 ? x + 1.0 : (x >= 1.0 ? 0.0 : x);
}

std::string toJson (const Grid& g)
{
    json slots = json::array();
    for (int r = 0; r < maxRows; ++r)
        for (int c = 0; c < maxColumns; ++c)
        {
            const auto& s = g.at (c, r);
            if (s == Slot {}) continue;
            slots.push_back ({ { "column", c }, { "row", r }, { "name", s.name }, { "file", s.file },
                               { "beats", s.beats }, { "on", s.on }, { "gainDb", s.gainDb } });
        }
    return json ({ { "kalibreClipLauncher", 1 }, { "columns", g.columns }, { "rows", g.rows }, { "slots", slots } }).dump();
}

std::optional<Grid> fromJson (const std::string& text)
{
    const auto j = json::parse (text, nullptr, false);
    if (! j.is_object() || ! j.contains ("kalibreClipLauncher")) return std::nullopt;
    try
    {
        Grid g;
        g.columns = std::clamp (j.value ("columns", 4), 1, maxColumns);
        g.rows = std::clamp (j.value ("rows", 4), 1, maxRows);
        for (auto& e : j.value ("slots", json::array()))
        {
            const int c = e.value ("column", -1), r = e.value ("row", -1);
            if (c < 0 || c >= maxColumns || r < 0 || r >= maxRows) continue;
            auto& s = g.at (c, r);
            s.name = e.value ("name", std::string());
            s.file = e.value ("file", std::string());
            s.beats = std::clamp (e.value ("beats", 4.0), 0.25, 1024.0);
            s.on = e.value ("on", false);
            s.gainDb = std::clamp (e.value ("gainDb", 0.0), -36.0, 12.0);
        }
        return g;
    }
    catch (...) { return std::nullopt; }
}

} // namespace kal::launcher
