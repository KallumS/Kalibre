/*
    kf::alsamidi - Linux's MIDI ports, through ALSA's sequencer, in Kalibre's
    own code (decision 0193, layer 6 of stage 2). docs/framework/alsamidi.md
    explains it in full.

    Lists the sequencer's ports with the names and identifiers JUCE gives them
    ("client-port", which songs keep), in JUCE's order; receives from a port
    and sends to one, whole messages either way (a long system exclusive
    message too, put back together), timed by the same clock as JUCE's
    Time::getMillisecondCounterHiRes. The same shape as kf::coremidi, so
    Kalibre's adapter (kal::ownmidi) uses either.

    No JUCE. Linux with ALSA only (the file is empty elsewhere). Listing and
    opening are for the message thread; what's received is told on the
    input's own thread, where nothing here allocates.
*/

#pragma once

#if defined(__linux__) && defined(KF_HAS_ALSA)

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::alsamidi
{

struct Port
{
    std::string name, identifier;   // as JUCE's MidiDeviceInfo has them
};

// Whether the sequencer is there (/dev/snd/seq; not on every machine).
bool available();

std::vector<Port> sources();
std::vector<Port> destinations();

// Told (on a thread of its own) whenever ports come or go, until the handle goes.
std::shared_ptr<void> watchPorts (std::function<void()> changed);

// A whole message received: its bytes, and when, in seconds of CLOCK_MONOTONIC.
using Receive = std::function<void (const std::uint8_t* bytes, int size, double seconds)>;

double now();

class Input
{
public:
    Input();
    ~Input();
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
    // One or more whole messages, now or at `seconds` (held on the output's own
    // thread until then; short ones only, as kf::miditimed says).
    void send (const std::uint8_t* bytes, int size, double seconds = 0);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

// A port of Kalibre's own that others send to or receive from (tests).
class VirtualSource
{
public:
    explicit VirtualSource (const std::string& name);
    ~VirtualSource();
    void send (const std::uint8_t* bytes, int size);
    std::string identifier() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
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

} // namespace kf::alsamidi

#endif
