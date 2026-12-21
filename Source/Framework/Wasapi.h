/*
    kf::wasapi - Windows' sound devices through WASAPI, in Kalibre's own code
    (decision 0193, layer 6 of stage 2; its notes written again, 0201).
    docs/framework/wasapi.md explains it.

    Three ways: shared (Windows mixes Kalibre with other apps and converts the
    rate), exclusive (Kalibre has the device to itself) and shared at low
    latency (Windows 10's smaller shared periods). Lists the devices with the
    default first, under the names Windows shows; finds each pair's channels,
    rates and buffer sizes by asking the devices; and plays an output and an
    input together on a thread of its own at Windows' "Pro Audio" priority,
    the device's blocks reshaped to the size asked and its format converted.

    Windows only (empty elsewhere). Listing, describing, open and close are
    for the message thread (COM set up there); the callback runs on the
    stream's own thread, where nothing allocates or waits for a lock.
*/

#pragma once

#if defined(_WIN32)

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::wasapi
{

enum class Mode { shared, exclusive, lowLatency };

// The active devices: ids (Windows' endpoint ids) and the names Windows shows, the
// default device first. (Two of one name are told apart by the caller.)
struct Listing
{
    std::vector<std::string> outIds, outNames, inIds, inNames;
};
Listing list();

// Told (on a thread of Windows') when a device comes, goes, changes, or a default
// changes, until the handle goes.
std::shared_ptr<void> watchDevices (std::function<void()> changed);

// What an output and an input (either id may be empty) can do together in a mode;
// `ok` false if either can't be opened.
struct Description
{
    bool ok = false;
    int outs = 0, ins = 0;                 // channels
    std::vector<double> rates;
    std::vector<int> bufferSizes;
    int defaultBufferSize = 0, minBufferSize = 0;
    double defaultRate = 0;
    double outRate = 0, inRate = 0;        // each one's own default (after a rate change)
};
Description describe (const std::string& outputId, const std::string& inputId, Mode);

using Callback = std::function<void (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples)>;

class Stream
{
public:
    Stream();
    ~Stream();

    // Opens the chosen channels (indices) of an output and an input (either id empty)
    // and starts the thread, quiet until start(). Returns why not (the words Kalibre has
    // always shown), or nothing.
    std::string open (const std::string& outputId, const std::string& inputId, Mode,
                      const std::vector<int>& outs, const std::vector<int>& ins, double rate, int bufferSize);
    void start (Callback);
    void stop();      // the thread has left the callback once this returns
    void close();

    bool isOpen() const;
    double rate() const;
    int bufferSize() const;
    int inputLatency() const;
    int outputLatency() const;
    int xruns() const;   // the input's gaps (Windows' discontinuities), -1 with no input

    // What happened while open, told on the stream's thread (the stream has stopped
    // playing by then): the device went, or its rate was changed by another app
    // (`byInput` says which side).
    enum class Event { gone, rateChanged };
    void onEvent (std::function<void (Event, bool byInput)>);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace kf::wasapi

#endif
