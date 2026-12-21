// Kalibre's own sound cards and JUCE's written the same way, as words and lines (0199
// layer 7, piece 8, step d): their calls have the same names, so one template reads
// either. JUCE's side only while JUCE was here (until 0199 layer 7, piece 9).
#pragma once

#include "References.h"   // JUCE's answers, kept (0199 layer 7, pieces 8 and 9)
#include "AudioDevice.h"
#include "Text.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

namespace kal::testing::deviceLines
{
// Either side's lists written as words, to compare and show.
inline std::string join (const std::vector<kf::String>& v)
{
    std::string out;
    for (auto& s : v) out += (out.empty() ? "" : ", ") + s.toStdString();
    return out;
}
template <typename T> std::string join (const std::vector<T>& v)
{
    std::string out;
    for (auto x : v) out += (out.empty() ? "" : ", ") + std::string (kf::String (x).toRawUTF8());
    return out;
}
inline std::unique_ptr<kf::audio::Device> owned (std::unique_ptr<kf::audio::Device> d) { return d; }
inline std::string text (const kf::String& s) { return s.toStdString(); }
// The channels a device has on, highest first, as JUCE's toString (2) wrote them.
inline std::string text (const kf::audio::Channels& c) { return c.toString2().toStdString(); }
inline bool has (const std::vector<kf::String>& v, const kf::String& s) { return std::find (v.begin(), v.end(), s) != v.end(); }
inline kf::audio::Channels channels (int mask)
{
    kf::audio::Channels c;
    for (int i = 0; i < 31; ++i) if ((mask >> i) & 1) c.setBit (i);
    return c;
}

// What a kind of device lists, each device's channels, rates and sizes, as lines: JUCE's
// and Kalibre's the same way (their calls have the same names).
template <typename Type> std::vector<std::string> listed (Type& type, bool inputs)
{
    std::vector<std::string> lines;
    const auto names = type.getDeviceNames (inputs);
    std::vector<std::string> all;
    for (const auto& n : names) all.push_back (text (n));
    std::string list;
    for (auto& n : all) list += (list.empty() ? "" : ", ") + n;
    lines.push_back (std::string (inputs ? "inputs: " : "outputs: ") + list);
    lines.push_back ("default " + std::to_string (type.getDefaultDeviceIndex (inputs)));
    for (const auto& name : names)
    {
        auto d = owned (inputs ? type.createDevice ({}, name) : type.createDevice (name, {}));
        if (d == nullptr) { lines.push_back ("  " + text (name) + ": not made"); continue; }
        lines.push_back ("  " + text (name) + ": [" + join (inputs ? d->getInputChannelNames() : d->getOutputChannelNames()) + "] rates "
                         + join (d->getAvailableSampleRates()) + " sizes " + join (d->getAvailableBufferSizes()) + " default "
                         + std::to_string (d->getDefaultBufferSize()));
    }
    return lines;
}

// An output with an input, each pair as one line.
template <typename Type, typename Names> std::string paired (Type& type, const Names& o, const Names& i)
{
    auto d = owned (type.createDevice (o, i));
    if (d == nullptr) return "not made";
    return "out [" + join (d->getOutputChannelNames()) + "] in [" + join (d->getInputChannelNames()) + "] rates " + join (d->getAvailableSampleRates())
           + " sizes " + join (d->getAvailableBufferSizes()) + " default " + std::to_string (d->getDefaultBufferSize());
}
} // namespace kal::testing::deviceLines
