#pragma once

// Kalibre's own MIDI ports (decision 0193, layer 6 of stage 2): kf::coremidi on
// the Mac, kf::winmidi on Windows, kf::alsamidi on Linux, in place of JUCE's
// MIDI devices (0199 layer 2; JUCE's inputs gone in layer 7, piece 5b).
// The same names and identifiers as JUCE's, so songs and settings that name a
// port find it either way. docs/framework/coremidi.md.

#include <juce_audio_devices/juce_audio_devices.h>

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace kal::ownmidi
{

// Whether Kalibre's own are there: on every system but Linux built without ALSA
// (where JUCE had none either).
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

    // Every port there now, in the system's order, and whether it's listened to: all are,
    // unless one is switched off (the Audio tab's Active MIDI Inputs, as JUCE's device
    // manager's were), until Kalibre is quit.
    struct Port { juce::String name, identifier; bool on = true; };
    std::vector<Port> ports() const;
    void setOn (const juce::String& identifier, bool on);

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
