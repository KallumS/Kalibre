/*
    kf::jack - JACK (and PipeWire's JACK), in Kalibre's own code (decision
    0193, layer 6 of stage 2). docs/framework/jack.md explains it.

    Lists JACK's clients with audio ports as devices, as JUCE's "JACK" kind
    does (each client's ports its channels), registers a port of Kalibre's
    own for each, connects the ones chosen, and plays in JACK's own process
    callback: JACK's buffers handed straight to the engine.

    JACK's library is loaded when first needed (libjack.so.0), as JUCE does:
    Kalibre runs without JACK installed. No JUCE. Linux only.
*/

#pragma once

#if defined(__linux__)

#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kf::jack
{

// Whether JACK's library is there (not whether a server runs).
bool available();

// The clients with ports Kalibre can play to (outputs) and hear from (inputs), as JUCE
// lists them: in JACK's order, each once, Kalibre's own left out.
struct Listing
{
    std::vector<std::string> outputs, inputs;
};
Listing list();

// The name Kalibre's own client goes by in JACK (and in other apps' patchbays).
inline constexpr const char* clientName = "Kalibre";

using Callback = std::function<void (const float* const* ins, int numIns, float* const* outs, int numOuts, int numSamples)>;

class Client
{
public:
    // A client of Kalibre's own, with a port for each of `inputClient`'s and
    // `outputClient`'s channels (either may be empty).
    Client (const std::string& inputClient, const std::string& outputClient);
    ~Client();

    bool connected() const;               // the server was there
    std::vector<std::string> outputChannelNames() const;   // "playback_1", …
    std::vector<std::string> inputChannelNames() const;    // "capture_1", …
    double rate() const;
    int bufferSize() const;

    // Activates, connecting the chosen channels (indices) to the other client's ports.
    std::string open (const std::vector<int>& ins, const std::vector<int>& outs);
    void close();
    void start (Callback);
    void stop();       // JACK's thread has left the callback once this returns
    bool isOpen() const;

    // Which of Kalibre's ports are connected now (the musician may patch them elsewhere).
    std::vector<int> connectedOutputs() const;
    std::vector<int> connectedInputs() const;
    // Plays what's connected now (message thread); true if that changed.
    bool useConnected();
    std::vector<int> activeInputs() const;
    std::vector<int> activeOutputs() const;
    // Told (on JACK's thread) when ports are connected or not, and when the server goes.
    void onConnectionsChanged (std::function<void()>);
    void onShutdown (std::function<void()>);

    int inputLatency() const;
    int outputLatency() const;
    int xruns() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace kf::jack

#endif
