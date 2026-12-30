#pragma once

#include "MidiBuffer.h"
#include "MidiMessage.h"
// Kalibre's own MIDI ports (decision 0193, layer 6 of stage 2): kf::coremidi on
// the Mac, kf::winmidi on Windows, kf::alsamidi on Linux, in place of JUCE's
// MIDI devices (0199 layer 2; JUCE's inputs gone in layer 7, piece 5b).
// The same names and identifiers as JUCE's, so songs and settings that name a
// port find it either way. docs/framework/coremidi.md.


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
    using Heard = std::function<void (const kf::String& identifier, const kf::midi::Message&)>;
    explicit Inputs (Heard);
    ~Inputs();
    void refresh();                   // message thread: open what's new, close what went
    int count() const;                // ports listened to (tests)

    // Every port there now, in the system's order, and whether it's listened to: all are,
    // unless one is switched off (the Audio tab's Active MIDI Inputs, as JUCE's device
    // manager's were), until Kalibre is quit.
    struct Port { kf::String name, identifier; bool on = true; };
    std::vector<Port> ports() const;
    void setOn (const kf::String& identifier, bool on);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// Every MIDI input and output port there now, in the system's order, with JUCE's
// names and identifiers (as songs and settings keep them): the track input menu's,
// the Studio panel's. None where the build has no MIDI (Linux without ALSA, as JUCE).
struct PortInfo { std::string name, identifier; };
std::vector<PortInfo> inputPorts();
std::vector<PortInfo> outputPorts();
// These in place of the computer's own, for a test's picture of a list of them; nullptr: the
// computer's again. Only what's listed: nothing is opened or sent to. The message thread's.
struct Ports { std::vector<PortInfo> inputs, outputs; };
void listPortsForTests (std::unique_ptr<Ports>);

// A MIDI output port, Kalibre's own.
class Output
{
public:
    virtual ~Output() = default;
    virtual void sendMessageNow (const kf::midi::Message&) = 0;
    // Each message at `startMs` (juce::Time::getMillisecondCounterHiRes) plus its
    // sample position at `rate`: Kalibre's own hold them until then without locking.
    virtual void sendBlockOfMessages (const kf::midi::Buffer&, double startMs, double rate) = 0;
};

// The output with this identifier; nullptr if it isn't there (or there's no MIDI).
// JUCE's outputs, the way back, are gone (0199 layer 7, piece 5b).
std::unique_ptr<Output> openOutput (const kf::String& identifier);

} // namespace kal::ownmidi
