/*
    Instant Virtual Instrument's engine on Kalibre's own parts (stage 6,
    decision 0199, layer 4): what the original's JuceIncludes.h gave it,
    Kalibre's own now. Kalibre's buffer, FFT, decibels and text carry JUCE's
    names and sums, so the engine's code is the original's, renamed; the
    tests check it plays the original's samples.
*/
#pragma once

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
using String = kf::String;
using StringArray = std::vector<kf::String>;

// JUCE's jlimit, jmin and MathConstants, as they are.
template <typename T> constexpr T jlimit (T lowest, T highest, T value) noexcept
{
    return value < lowest ? lowest : (highest < value ? highest : value);
}
template <typename T> constexpr T jmin (T a, T b) noexcept { return b < a ? b : a; }
template <typename T> struct MathConstants
{
    static constexpr T pi = static_cast<T> (3.141592653589793238L);
    static constexpr T twoPi = static_cast<T> (2 * 3.141592653589793238L);
};

// A MIDI message's bytes, read as JUCE's MidiMessage reads them.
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

// "C4", "F#5": JUCE's getMidiNoteName with sharps, the octave, middle C 4.
inline String midiNoteName (int note)
{
    static const char* const names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (note < 0 || note > 127) return {};
    return String (names[note % 12]) + String (note / 12 - 1);
}
} // namespace kal::ivi
