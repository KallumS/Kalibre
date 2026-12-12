/*
    kf::winmidi - Windows' MIDI ports, through WinMM (as Kalibre's JUCE build uses), in Kalibre's
    own code (decision 0193, layer 6 of stage 2). docs/framework/winmidi.md
    explains it in full.

    Lists the MIDI ports with the names and identifiers JUCE gives them
    (the driver's interface path, which songs keep), in JUCE's order;
    receives from a port
    and sends to one, whole messages either way (a long system exclusive
    message too, put back together), timed by the same clock as JUCE's
    Time::getMillisecondCounterHiRes. WinMM can't make ports of its own, so
    there are no virtual ones here. The same shape as kf::coremidi, so
    Kalibre's adapter (kal::ownmidi) uses either.

    No JUCE. Windows only (the file is empty elsewhere). Listing and
    opening are for the message thread; what's received is told on the
    input's WinMM callback, where nothing here allocates.
*/

#pragma once

#if defined(_WIN32)

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::winmidi
{

struct Port
{
    std::string name, identifier;   // as JUCE's MidiDeviceInfo has them
};

std::vector<Port> sources();
std::vector<Port> destinations();

// Told (on a thread of its own, which looks once a second: WinMM tells nothing)
// whenever ports come or go, until the handle goes.
std::shared_ptr<void> watchPorts (std::function<void()> changed);

// A whole message received: its bytes, and when, in seconds of the performance counter.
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

} // namespace kf::winmidi

#endif
