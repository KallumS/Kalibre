/*
    PluginApartPlayed - what a plug-in apart's helper plays (0199 layer 7, piece 5c,
    step 5, part 4c; its own header since step 7): Kalibre's own device
    (PluginApart.cpp's OwnPlayed), or, when a test that started the helper asked
    for it, JUCE's hosting of the plug-in (the test program's own,
    Tests/App/JucePlayed.h, until piece 8), given through
    PluginApart::otherPlayedForTests. Each tells the helper of its parameters'
    changes and gestures. No JUCE in it.
*/
#pragma once

#include "MidiBuffer.h"
#include "Processor.h"
#include "Streams.h"
#include "Text.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace kal
{
class AraSession;
namespace wire { struct Window; }
namespace apartwindow { class Host; }

namespace apartplayed
{
struct Played
{
    virtual ~Played() = default;
    std::function<void (int, float)> changed;   // a parameter, by its index
    std::function<void (int)> gestured;

    virtual kf::String name() const = 0;
    virtual int parameters() const = 0;
    virtual float value (int i) const = 0;
    virtual void setValue (int i, float v) = 0;
    virtual kf::String text (int i, float v) const = 0;
    virtual float valueForText (int i, const kf::String&) const = 0;
    virtual void writeInfo (kf::OutputStream&, int parameterCount) = 0;
    virtual void setPlayHead (const kf::audio::PlayHead*) = 0;
    virtual void setNonRealtime (bool) = 0;
    virtual void setRateAndBufferSizeDetails (double, int) = 0;
    virtual void prepareToPlay (double, int) = 0;
    virtual void releaseResources() = 0;
    virtual void reset() = 0;
    virtual int latency() const = 0;
    virtual std::vector<std::uint8_t> state() = 0;
    virtual void setState (const std::string&) = 0;
    virtual bool checkLayout (kf::InputStream&) = 0;
    virtual bool setLayout (kf::InputStream&) = 0;
    virtual std::unique_ptr<apartwindow::Host> openWindow (wire::Window&) = 0;
    virtual std::unique_ptr<AraSession> startAra (const std::string& archive, std::function<void (std::function<void()>)> whileStopped) = 0;
    virtual void setProgram (int) = 0;
    virtual void process (float* const* channels, int count, int samples, kf::midi::Buffer&) = 0;   // in place
};
} // namespace apartplayed
} // namespace kal
