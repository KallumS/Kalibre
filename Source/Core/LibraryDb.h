/*
    LibraryDb - settings for each sample library, kept between songs and shared
    between musicians (decision 0164).

    An entry names a library the way a track shows it (words of the plug-in's
    name, its maker, or the track's name: "CSS Violins", "Spitfire Audio",
    "BBCSO Horns") and holds what a track playing it should have: its
    articulation map, its delay (most libraries speak late; a negative delay
    plays them early, so they land on the beat), and the notes it can play.
    When an instrument is added to a track, the entry that matches it best
    (the most words matched) is applied to the track, and the message line
    says so.

    The database is one JSON file. Importing another merges it: an entry for
    the same library is replaced by the newer. Nothing is in it to begin with:
    the musician fills it (Remember This Library's Settings) and shares it.

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <optional>
#include <string>
#include <vector>

namespace kal::librarydb
{

struct Entry
{
    std::string library;                   // what it's matched by: words in the plug-in's or track's name
    std::string maker;                     // and, if set, the plug-in's maker must hold this
    std::optional<ArticulationMap> map;    // its articulation map, as it is
    std::optional<double> delayMs;         // the track's delay
    int rangeLow = -1, rangeHigh = -1;     // the notes it plays; -1: as the track's name says
    std::string notes;                     // anything else worth saying, shown when it's applied
    bool operator== (const Entry&) const = default;
};

struct Database
{
    std::vector<Entry> entries;
    bool operator== (const Database&) const = default;
};

std::string save (const Database&);
Database load (const std::string& text);   // empty when it isn't one

// The best entry for an instrument on a track: every word of its `library` found in the
// plug-in's name, the plug-in's maker or the track's name (case ignored), the maker's too
// if it has one; of those, the one with the most words. Nothing when none matches.
const Entry* match (const Database&, const PluginRef& instrument, const std::string& trackName);

// The entry applied to a track: its map (copied into the song, or the song's of the same
// name), its delay, its range. Says what changed, in words; empty when nothing did.
std::string apply (Project&, Id track, const Entry&);

// The track as it's set up, as an entry for `library` (its map, delay and range).
Entry remember (const Project&, Id track, const std::string& library, const std::string& maker = {});

// Another database merged in: an entry for the same library and maker replaced. How many came in.
int merge (Database& into, const Database& from);
// One entry put in, replacing any for the same library and maker.
void put (Database&, const Entry&);

} // namespace kal::librarydb
