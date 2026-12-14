#pragma once

// Kalibre's own MIDI ports (decision 0193, layer 6 of stage 2): kf::coremidi on
// the Mac, kf::winmidi on Windows, kf::alsamidi on Linux, in place of JUCE's
// MIDI devices, by default (0199 layer 2; KALIBRE_JUCE_DEVICES=on for JUCE's).
// The same names and identifiers as JUCE's, so songs and settings that name a
// port find it either way. docs/framework/coremidi.md.

#include <juce_audio_devices/juce_audio_devices.h>

#include <functional>
#include <map>
#include <memory>

namespace kal::ownmidi
{

// Whether Kalibre's own are used (as owndevices::wanted).
bool wanted();

// Every MIDI input listened to, those plugged in later too; each message is
// handed on with its port's identifier, on the system's MIDI thread (as JUCE's
// device manager hands them on its MIDI thread).
class Inputs
{
public:
    using Heard = std::function<void (const juce::String& identifier, const juce::MidiMessage&)>;
    explicit Inputs (Heard);
    ~Inputs();
    void refresh();                   // message thread: open what's new, close what went
    int count() const;                // ports listened to (tests)

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// A MIDI output: Kalibre's own or JUCE's, sent to the same way.
class Output
{
public:
    virtual ~Output() = default;
    virtual void sendMessageNow (const juce::MidiMessage&) = 0;
    // Each message at `startMs` (juce::Time::getMillisecondCounterHiRes) plus its
    // sample position at `rate`: Kalibre's own hold them until then without locking.
    virtual void sendBlockOfMessages (const juce::MidiBuffer&, double startMs, double rate) = 0;
};

// The output with this identifier, Kalibre's own if `own` (else JUCE's, with its
// background thread for timed blocks); nullptr if it isn't there.
std::unique_ptr<Output> openOutput (const juce::String& identifier, bool own = wanted());

} // namespace kal::ownmidi
