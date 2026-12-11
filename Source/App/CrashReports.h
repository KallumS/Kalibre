/*
    CrashReports - when Kalibre crashes, a report of where (decision 0073).

    install() sets handlers for the signals a crash raises (a bad memory
    access, an abort, an illegal instruction). The handler writes, with
    nothing but calls safe inside a signal handler, a text file into the
    folder: what went wrong, the plug-in the audio thread was in if it was
    in one, and the stack. Then the signal goes on as before, so the Mac
    writes its own report too and the program ends.

    On the next start, unread() finds reports newer than the last one shown,
    and the message line says what happened (Help > Show Crash Reports).

    A plug-in loaded into Kalibre may set handlers of its own for those
    signals (copy protection often does), and then Kalibre's never runs. So
    each start is noted (Running.txt) and each quit clears it: a start that
    finds it, and no report of Kalibre's since, knows the last run ended
    unexpectedly, and brings in macOS's own report of it (0140).
*/

#pragma once

#include <juce_core/juce_core.h>

#include <optional>

namespace kal::crash
{

void install (const juce::File& folder, const juce::String& version);
// In a plug-in's helper (0192, layer 4): a crash written to `report`, the file Kalibre
// named when it started the helper, saying the helper's plug-in (crashcontext::helperPlugin).
// Its name isn't one of Kalibre's own ("Kalibre Plug-in Crash …"), so the next start
// doesn't take it for a crash of Kalibre's.
void installForHelper (const juce::File& report, const juce::String& version);
// Its first line's what, in words: "a bad memory access".
juce::String what (const juce::File& report);
juce::File folder();     // Application Support/Kalibre/Crash Reports

// Reports written after `since`, newest first.
juce::Array<juce::File> since (const juce::File& folder, juce::Time since);
// Its first lines, in words: "a bad memory access, in Riffer".
juce::String summary (const juce::File& report);

// Kalibre is running: noted, so the next start knows if it ended unexpectedly.
// Returns when the last run started if it didn't end by quitting (else nullopt).
std::optional<juce::Time> markRunning (const juce::File& folder);
// Kalibre is quitting as asked.
void markQuit (const juce::File& folder);
// Where the system keeps its own crash reports: ~/Library/Logs/DiagnosticReports on the Mac.
juce::File systemReports();
// The system's newest report of a Kalibre crash since `since` (not a helper's: one
// whose parent is Kalibre, 0192), turned into one of
// Kalibre's in `folder` (what went wrong in Kalibre's words, the crashed thread's
// calls, and the system's file copied beside it); none: a missing File.
juce::File bringInSystemReport (const juce::File& folder, const juce::File& systemFolder, juce::Time since, const juce::String& version);

} // namespace kal::crash
