/*
    ProjectTools - a project's files, templates, tags and interchange (decision 0041).

      - Every audio file a project uses, and rewriting where they are: for
        Collect and Save, archiving and relinking files that moved.
      - Relinking by name: missing files found again in a folder.
      - Templates: a project's tracks, plug-ins and routing without its music.
      - ID3v2 tags for MP3 exports.
      - Final Cut Pro XML (xmeml): the audio clips, for video editors and
        other DAWs (DaVinci Resolve, Premiere, Logic).

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <functional>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace kal::projecttools
{

// Each file once, in the order first used (clips, takes, slots, renders, frozen tracks, the video).
std::vector<std::string> referencedFiles (const Project&);
// Every use of a key's file becomes its value.
void replaceFiles (Project&, const std::map<std::string, std::string>&);

// How many seconds of each file the song's clips play, from its start, in both its versions.
std::map<std::string, double> secondsNeeded (const Project&);

// Missing files found again among candidates of the same name (case ignored), and never by a guess
// (0248): one that could be it (`couldBe`: long enough), told from others of that name by the folders
// it's in, and taken for one missing file only. The rest that have candidates are for the musician
// to choose from, the likeliest first. Whatever order either list is in, the answer's the same.
struct Relinked
{
    struct Unsure { std::string missing; std::vector<std::string> candidates; };
    std::map<std::string, std::string> sure;
    std::vector<Unsure> unsure;
};
Relinked relink (std::vector<std::string> missing, std::vector<std::string> candidates,
                 const std::function<bool (const std::string& missing, const std::string& candidate)>& couldBe = {},
                 const std::function<bool (const std::string&, const std::string&)>& same = {});   // two candidates that hold the same
std::string fileNameOf (const std::string& path);
// Names for a message: "A.wav, B.wav, C.wav and 4 more".
std::string named (const std::vector<std::string>& names);
template <typename Text> std::string named (const std::vector<Text>& names)
{
    std::vector<std::string> plain;
    for (auto& n : names) plain.push_back (n.toStdString());
    return named (plain);
}

// The project as a template: tracks, plug-ins, sends, routing, tempo and scale;
// with `keepMusic` false, no clips, takes, slots, markers, sections or automation.
Project asTemplate (const Project&, bool keepMusic);

// An ID3v2.3 tag (title, artist, album, year, genre, track, comment, ISRC).
std::vector<unsigned char> id3v2 (const Metadata&);

// Final Cut Pro 7 XML of the audio clips, a track a track. `fileSeconds`
// gives a file's length; `framesPerSecond` the sequence's timebase.
std::string fcpXml (const Project&, std::function<double (const std::string&)> fileSeconds, int framesPerSecond = 25);

} // namespace kal::projecttools
