/*
    Instant Virtual Instrument's engine on Kalibre's own parts (stage 6,
    decision 0199, layer 4): what the original's library gave it, Kalibre's
    own. Kalibre's buffer, FFT, decibels and text give the same sums, so the
    engine's code is the original's, renamed; the tests check it plays the
    original's samples.
*/
#pragma once

#include "Maths.h"
#include "AudioBuffer.h"
#include "Dsp.h"
#include "Files.h"
#include "Gain.h"
#include "MidiBuffer.h"
#include "Text.h"

#include <cassert>
#include <cmath>
#include <vector>

namespace kal::ivi
{

// Limits, the smaller of two and pi are Kalibre's own (Maths.h: kf::limit, kf::smallest, kf::pi).

// A MIDI message's bytes, read.
struct Midi
{
    const std::uint8_t* d = nullptr;
    int n = 0;
    int status() const noexcept { return n > 0 ? (d[0] & 0xf0) : 0; }
    int byte (int i) const noexcept { return i < n ? d[i] : 0; }
    bool isNoteOn() const noexcept { return status() == 0x90 && byte (2) != 0; }
    bool isNoteOff() const noexcept { return status() == 0x80 || (status() == 0x90 && byte (2) == 0); }
    bool isPitchWheel() const noexcept { return status() == 0xe0; }
    bool isController() const noexcept { return status() == 0xb0; }
    bool isAllNotesOff() const noexcept { return isController() && byte (1) == 123; }
    bool isAllSoundOff() const noexcept { return isController() && byte (1) == 120; }
    int getNoteNumber() const noexcept { return byte (1); }
    float getFloatVelocity() const noexcept { return (float) byte (2) * (1.0f / 127.0f); }
    int getPitchWheelValue() const noexcept { return byte (1) | (byte (2) << 7); }
    int getControllerNumber() const noexcept { return byte (1); }
    int getControllerValue() const noexcept { return byte (2); }
};

// "C4", "F#5": a note's name with sharps, and its octave (middle C is C4).
inline kf::String midiNoteName (int note)
{
    static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (note < 0 || note > 127) return {};
    return kf::String (names[note % 12]) + kf::String (note / 12 - 1);
}
} // namespace kal::ivi
