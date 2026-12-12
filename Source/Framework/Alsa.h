/*
    kf::alsa - Linux's sound cards through ALSA, in Kalibre's own code
    (decision 0193, layer 6 of stage 2). docs/framework/alsa.md explains it.

    Lists ALSA's devices as JUCE's "ALSA" kind does (as `aplay -L` shows them,
    "default" first, then "pulse"; PipeWire's ALSA device among them), each
    one's channels and sample rates, and plays an output and an input
    together on a real-time thread of its own: one buffer per channel, the
    card's own sample format converted to and from floats.

    No JUCE. Linux only (empty elsewhere, or without ALSA's headers).
    Listing, open and close are for the message thread; the callback runs on
    the stream's own thread, where nothing allocates or locks.
*/

#pragma once

#if defined(__linux__) && defined(KF_HAS_ALSA)

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::alsa
{

// ALSA's devices, as JUCE lists them: an id ("default", "hw:CARD=PCH,DEV=0", "pulse")
// and a name (its description, lines joined by "; ").
struct Listing
{
    std::vector<std::string> outIds, outNames, inIds, inNames;
};
Listing list();

// What a device can do, as JUCE finds it: channels (clamped as JUCE clamps them) and
// the common sample rates it takes; with both an input and an output, the rates both take.
struct Properties
{
    unsigned minOuts = 0, maxOuts = 0, minIns = 0, maxIns = 0;
    std::vector<double> rates;
};
Properties properties (const std::string& inputId, const std::string& outputId);

// Buffer sizes offered, and the default, as JUCE's.
std::vector<int> bufferSizes();
inline constexpr int defaultBufferSize = 512;

// Tests: ALSA's configuration read again (after ALSA_CONFIG_PATH changes).
void reloadConfig();

// Called with only the channels asked for: their buffers, then their counts.
using Callback = std::function<void (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples)>;

class Stream
{
public:
    Stream();
    ~Stream();

    // Opens `numIns` input channels on `inputId` and `numOuts` output channels on
    // `outputId` (either id may be empty), handing the callback the channels in
    // `activeIns` / `activeOuts`. Starts the thread, quiet until start(). Returns why
    // not, or nothing.
    std::string open (const std::string& inputId, const std::string& outputId, int numIns, int numOuts,
                      std::vector<int> activeIns, std::vector<int> activeOuts, double rate, int bufferSize);
    void start (Callback);
    void stop();      // the thread has left the callback once this returns
    void close();

    bool isOpen() const;
    bool isPlaying() const;
    double rate() const;
    int bufferSize() const;
    int bitDepth() const;
    int inputLatency() const;
    int outputLatency() const;
    int xruns() const;     // under- and overruns
    long blocks() const;   // blocks played since opened (tests)

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace kf::alsa

#endif
