/*
    kf::folders - where Kalibre keeps its own files (decision 0191).

    The first part of Kalibre's own framework (docs/framework/folders.md).
    Every place that reads or writes Kalibre's settings, plug-in list,
    autosaves, scripts, crash reports and the rest asks here, so one switch
    moves all of them: the benchmark (KalibreBench) and the app's tests point
    it at a scratch folder and leave the musician's own files alone.

        support()   Kalibre's own folder:
                      Mac      ~/Library/Application Support/Kalibre
                      Windows  %APPDATA%\Kalibre
                      Linux    ~/.config/Kalibre (or where ~/.config/user-dirs.dirs says)
        music()     where a song with no file of its own is put: ~/Music/Kalibre
                    (the system's Music folder)

    useInstead (root) moves both under `root` (root/Support, root/Music). It
    sets the environment variable KALIBRE_FOLDERS, so the helper processes
    Kalibre starts (the plug-in scanner, 0047) follow it too. Setting
    KALIBRE_FOLDERS before Kalibre starts does the same for the whole app.

    Neither makes the folder: callers create what they write into, as before.
    Not for other apps' folders (REAPER's, Kontakt's, SINE's): those stay
    where those apps keep them.

    Called from the message thread or a helper thread, never the audio thread
    (it reads the environment and builds paths).
*/

#pragma once

#include <juce_core/juce_core.h>

namespace kf::folders
{
inline constexpr const char* environmentName = "KALIBRE_FOLDERS";

juce::File support();
juce::File music();

// Kalibre's settings file (Kalibre.settings, kf::PropertiesFile), where JUCE's
// PropertiesFile put it: in support() on the Mac and Windows, and moved; on
// Linux ~/Kalibre/Kalibre.settings, as it always has been (0199 layer 6).
juce::File settingsFile();

// Everything under `root` from now on, for this process and those it starts.
// An empty File puts them back where they belong.
void useInstead (const juce::File& root);

// The root given by useInstead or KALIBRE_FOLDERS; an empty File when none.
juce::File movedTo();
} // namespace kf::folders
