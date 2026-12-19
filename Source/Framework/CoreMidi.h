/*
    kf::coremidi - the Mac's MIDI ports, through CoreMIDI, in Kalibre's own
    code (decision 0193, layer 6 of stage 2). docs/framework/coremidi.md
    explains it in full.

    Lists the Mac's MIDI sources and destinations with the names and
    identifiers JUCE gives them (Kalibre keeps those identifiers in songs: a
    track's MIDI input), receives from a source and sends to a destination,
    whole messages either way (a long system exclusive message too), timed
    by the Mac's clock. CoreMIDI's MIDI 1.0 event lists underneath.

    No JUCE. Mac only (the file is empty elsewhere). Listing and opening are
    for the message thread; what's received is told on CoreMIDI's own thread,
    where nothing here allocates.
*/

#pragma once

#if defined(__APPLE__)

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::coremidi
{

struct Port
{
    std::string name, identifier;   // as JUCE's MidiDeviceInfo has them
    std::uint32_t endpoint = 0;     // CoreMIDI's MIDIEndpointRef
};

std::vector<Port> sources();
std::vector<Port> destinations();

// Told (on CoreMIDI's thread) whenever ports come or go, until the handle goes.
std::shared_ptr<void> watchPorts (std::function<void()> changed);

// A whole message received: its bytes, and when it arrived, in seconds of the
// Mac's clock (as juce::Time::getMillisecondCounterHiRes() / 1000 counts).
using Receive = std::function<void (const std::uint8_t* bytes, int size, double seconds)>;

// Seconds of that clock now.
double now();

class Input
{
public:
    Input();
    ~Input();
    // Listens to the source with this identifier, or says why not.
    std::string open (const std::string& identifier, Receive);
    void close();
    bool isOpen() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

class Output
{
public:
    Output();
    ~Output();
    std::string open (const std::string& identifier);
    void close();
    bool isOpen() const;
    // Sends one or more whole messages (running status not used), now or at
    // `seconds` of the Mac's clock: CoreMIDI holds them until then.
    void send (const std::uint8_t* bytes, int size, double seconds = 0);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// A source and a destination of Kalibre's own, which other apps (and tests) see.
class VirtualSource
{
public:
    explicit VirtualSource (const std::string& name);
    ~VirtualSource();
    void send (const std::uint8_t* bytes, int size);
    std::string identifier() const;

private:
    std::uint32_t endpoint = 0;
};

class VirtualDestination
{
public:
    VirtualDestination (const std::string& name, Receive);
    ~VirtualDestination();
    std::string identifier() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace kf::coremidi

#endif
