/*
    kf::coreaudio - the Mac's sound cards, through CoreAudio, in Kalibre's own
    code (decision 0193, layer 6 of stage 2). docs/framework/coreaudio.md
    explains it in full.

    Lists the Mac's audio devices as JUCE's CoreAudio does (the same names,
    channels, sample rates and buffer sizes), and plays one: Kalibre's callback
    is called on CoreAudio's own real-time thread with a block of input and
    room for a block of output, one buffer per channel, as JUCE gives them.
    The device's audio workgroup is handed on, so the graph's workers can join
    it (0078).

    No JUCE. Mac only (the file is empty elsewhere). Listing, opening and
    closing are for the message thread; the callback runs on the device's
    thread, where nothing here allocates or locks.
*/

#pragma once

#if defined(__APPLE__)

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::coreaudio
{

struct Device
{
    std::uint32_t id = 0;               // CoreAudio's AudioObjectID
    std::string name, uid;
    int ins = 0, outs = 0;              // channels, over all its streams
    std::vector<std::string> inNames, outNames;   // each channel's name as JUCE gives it ("Output 3" if it has none)
    std::vector<double> rates;          // sample rates it can run at, as JUCE lists them
    std::vector<int> bufferSizes;       // powers of two in its range at the scan (bufferSizes() reads them now)
    double rate = 0;                    // what it runs at now
    int bufferSize = 0;
};

// Every device with any channels, in CoreAudio's order (JUCE's own aggregate
// devices left out, as JUCE does). Names as the Mac gives them: two the same
// are told apart by the caller, per direction, as JUCE does (" (2)").
std::vector<Device> devices();

// The Mac's chosen device for each direction (0 if none).
std::uint32_t defaultOutput();
std::uint32_t defaultInput();

// The buffer sizes it can run at, read from the device now, as JUCE reads
// them each time it's asked (a device's range can change after the scan, or
// be caught changing by it): powers of two within its range.
std::vector<int> bufferSizes (const Device&);

// The buffer size JUCE would choose: 512, kept within the device's sizes now.
int defaultBufferSize (const Device&);

// Sample rates both can run at (in the output's order), and the buffer sizes
// within both their ranges: what the two joined can be opened with.
std::vector<double> sharedRates (const Device& output, const Device& input);
std::vector<int> sharedBufferSizes (const Device& output, const Device& input);

// Tells `changed` (on one of CoreAudio's own threads, not the message thread)
// whenever the Mac's list of devices changes: one plugged in or out, made or
// taken away. Until the handle returned is let go.
std::shared_ptr<void> watchDevices (std::function<void()> changed);

// The start of the private aggregate devices' names, which `devices` leaves out.
inline constexpr const char* privatePrefix = "_KalibrePrivateAggregate_";

// Called on the device's thread for each block: `ins` and `outs` hold one
// buffer per channel, `n` samples each. Outputs arrive cleared.
using Callback = std::function<void (const float* const* ins, int numIns, float* const* outs, int numOuts, int n)>;

class Stream
{
public:
    Stream();
    ~Stream();
    Stream (const Stream&) = delete;
    Stream& operator= (const Stream&) = delete;

    // Opens `device` (its inputs and outputs) at this rate and buffer size, or
    // says why not. Runs nothing until start().
    std::string open (std::uint32_t device, double rate, int bufferSize);
    // Outputs on one device, inputs on another: the two joined in a private
    // aggregate device, clocked by the output's, as JUCE does. The callback sees
    // only the output device's outputs and the input device's inputs. One of
    // them 0, or both the same: as open (device, …).
    std::string open (std::uint32_t output, std::uint32_t input, double rate, int bufferSize);
    bool start (Callback);

    // What happened to the device while open, told on one of CoreAudio's own
    // threads: it's gone (unplugged; the callback isn't called again), or
    // another app changed its sample rate (to `rate()`'s new value).
    enum class Event { gone, rateChanged };
    void onEvent (std::function<void (Event)>);
    void simulate (Event);   // tests: as if it had happened
    void stop();
    void close();

    bool isOpen() const;
    bool isPlaying() const;
    double rate() const;
    int bufferSize() const;
    int numIns() const;
    int numOuts() const;
    // As JUCE counts it: the device's latency, its safety offset, a buffer, and its first stream's.
    int outputLatency() const;
    int inputLatency() const;
    // The device's os_workgroup_t, retained (release with os_release), or nullptr.
    void* copyWorkgroup() const;
    // Blocks played since start() (tests), and the device's overloads since open: CoreAudio
    // calling for a block before the last was ready (a dropout).
    long long blocks() const;
    int overloads() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace kf::coreaudio

#endif
