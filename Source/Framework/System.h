/*
    kf::system - what Kalibre asks of the computer, in place of JUCE's
    SystemStats (stage 6, decision 0199, layer 6). docs/framework/system.md
    explains it.

    Each answer is read where JUCE's read it and worded as JUCE's, so what
    Kalibre shows or keeps (the Mac's "Mac OSX 26.2", a crash report's
    processor) reads as before. No JUCE. Not for the audio thread (they
    make strings; the processor counts are kept after the first ask).
*/

#pragma once

#include "Text.h"

namespace kf::system
{
// An environment variable, or `otherwise` when it isn't set (on Windows, also when empty, as JUCE's).
String environment (const String& name, const String& otherwise = {});

String operatingSystemName();   // "Mac OSX 26.2", "Windows 11", "Linux"
String cpuModel();              // the processor's own name
String computerName();          // the Mac's without ".local", as JUCE's
int numCpus();                  // logical processors
int numPhysicalCpus();          // cores
} // namespace kf::system
