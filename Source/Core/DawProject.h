/*
    DawProject - the open DAWproject format (Bitwig and PreSonus's, read by
    Bitwig Studio, Studio One, Cubase and others), in and out (decision 0077).

    A .dawproject is a zip holding project.xml, metadata.xml, the audio files
    and plug-in states. This part reads and writes the XML; the window does
    the zip (JUCE's), copying audio in and out.

    Carried: tracks, folders (nested), returns and the master, with volume,
    pan, mute, solo, colour, sends and outputs; tempo and time signatures with
    their changes; markers; MIDI clips with their notes and controllers
    (offset and loop kept); audio clips (where in the file, gain, fades);
    plug-ins on each channel. Kalibre's own devices carry their state in the
    file; the rest go by the id their format gives them, with their settings as
    a preset file any program can read (`Options::plugin`), and as Kalibre
    keeps them in a side file. Automation and warping too (decision 0084). Not
    yet: takes, versions.

    Written so other programs read it (0225, tried in Cubase 15): a track says
    what it holds; a clip that starts part of the way into its file is a clip
    inside a clip; steps and dB lines are drawn with points of their own; and
    a song whose tempo changes has every time in seconds for Cubase, and its
    tempo and time signature changes in beats for the others (`Program`, 0227,
    tried in Bitwig Studio 6), beside a copy for Kalibre (`Written::kalibreXml`).

    No JUCE in here.
*/

#pragma once

#include "Model.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace kal::dawproject
{

struct Written
{
    std::string projectXml, metadataXml;
    std::vector<std::pair<std::string, std::string>> audio;    // path in the zip -> the clip's file as the project has it
    std::vector<std::pair<std::string, std::string>> states;   // path in the zip -> a device's state (base64, as saved)
    // Automation curves (decision 0087): DAWproject's points are straight or held, so a
    // bent segment goes out as short straight pieces; the curves as they were go in
    // this side file (kalibre/automation.json), for Kalibre to read back. Empty: none.
    std::string kalibreAutomation;
    // The song as Kalibre reads it back, where that isn't projectXml: times in beats, loops
    // and track delays as they were (kalibre/project.xml). Empty: projectXml is it.
    std::string kalibreXml;
    std::vector<std::pair<std::string, std::string>> files;     // path in the zip -> its bytes (plug-ins' presets)
    // Audio that goes in changed, as a DAWproject can't say it: backwards, louder, upside down.
    struct Changed { bool reversed = false; double gain = 1.0; };
    std::map<std::string, Changed> changed;                     // path in the zip -> how
    std::vector<std::string> leftOut;                           // what the song has that the file can't carry, in words
};
inline constexpr const char* kalibreAutomationPath = "kalibre/automation.json";
inline constexpr const char* kalibreXmlPath = "kalibre/project.xml";

// A plug-in as other programs know it.
struct PluginForOthers
{
    std::string id;                                             // a VST3's class id, a CLAP's id; empty: not known
    std::string extension, preset;                              // its settings as a preset file ("vstpreset"), the file's bytes; empty: none
    std::map<int, std::string> parameters;                      // Kalibre's number for a knob -> the plug-in's own
};
// Who it's for (0227): no one file serves both, once the tempo or the time signature changes.
enum class Program
{
    cubase,   // every time in seconds then, as it counts beats as if the tempo never changed
    others    // in beats throughout, as the format's makers write it (Bitwig takes a tempo line's seconds for beats)
};
struct Options
{
    std::function<PluginForOthers (const Device&)> plugin;      // asked for each plug-in that isn't Kalibre's
    std::function<double (const std::string&)> fileSeconds;     // how long an audio file is; 0: not known
    // For programs that read a DAWproject less fully than its format goes, as Cubase does (0225): a loop
    // a clip each time round, a warped clip's whole file warped, the master a group every track plays into.
    bool spelledOut = false;
    Program program = Program::cubase;
};
Written write (const Project&, const std::string& appVersion, const Options& = {});

struct Read
{
    bool ok = false;
    std::string error;
    Project project;
    std::vector<std::string> leftOut;                           // what wasn't carried, in words
    std::map<Id, std::string> states;                           // device -> path in the zip of its state
    std::map<Id, std::string> kalibreStates;                    // device -> Kalibre's side file, when the zip has one
    std::map<Id, std::string> presets;                          // device -> its settings as a preset file (.vstpreset, .clap-preset)
};

// `projectXml`: kalibre/project.xml when the zip has one, else project.xml. `metadataXml` may be empty.
// `kalibreAutomation`: the side file's text when the zip has one.
Read read (const std::string& projectXml, const std::string& metadataXml = {}, const std::string& kalibreAutomation = {});

} // namespace kal::dawproject
