// JUCE's hosting's answers kept (0199 layer 7, piece 8, step d): what a plug-in played,
// said and kept through JUCE's hosting, a line each, for Kalibre's own hosting to be held
// to once JUCE has gone. A sound is kept as a fingerprint of its samples' bytes, so the
// very same samples (what cancelling to exact silence proved) are the very same line.
// Kept a file per system (References.h's juceWordsOnThisSystem): each system's plug-in
// formats and maths answer their own way.
#pragma once

#include "Check.h"
#include "References.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace kal::testing::keptSound
{
namespace refs = kal::testing::references;

// "sound C x N <FNV-1a of the samples' bytes>", ±0 the same: Kalibre's buffers or JUCE's.
template <typename Buffer>
std::string fingerprint (const Buffer& b)
{
    if (refs::answersFolder() != nullptr)
    {
        std::vector<float> all;
        for (int c = 0; c < b.getNumChannels(); ++c)
            for (int i = 0; i < b.getNumSamples(); ++i) all.push_back (b.getSample (c, i));
        refs::writeRaw ("floats", all.data(), all.size() * sizeof (float), b.getNumChannels());
    }
    std::uint64_t h = 1469598103934665603ull;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float f = b.getSample (c, i);
            if (f == 0.0f) f = 0.0f;   // silence is silence, whichever sign
            std::uint32_t bits = 0;
            std::memcpy (&bits, &f, sizeof bits);
            for (int k = 0; k < 4; ++k) { h ^= (bits >> (8 * k)) & 0xff; h *= 1099511628211ull; }
        }
    char text[80];
    std::snprintf (text, sizeof (text), "sound %d x %d %016llx", b.getNumChannels(), b.getNumSamples(), (unsigned long long) h);
    return text;
}

// A number as words, the same way for either side's (every digit a float holds).
inline std::string number (double v)
{
    char text[40];
    std::snprintf (text, sizeof (text), "%.9g", v);
    return text;
}

// Kalibre's lines against JUCE's kept for this system (or JUCE's own while it's here and
// nothing's kept yet): how many differ, each shown.
inline int apartFromJuce (const kf::String& name, const std::vector<std::string>& ours, const std::vector<std::string>& juceLive)
{
    refs::writeAnswers (refs::perSystem (name), refs::joined (ours).toStdString());
    const auto juces = refs::juceWordsOnThisSystem (name, juceLive);
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), juces.size()); ++i)
    {
        const auto a = i < juces.size() ? juces[i] : std::string ("(none)");
        const auto b = i < ours.size() ? ours[i] : std::string ("(none)");
        if (a != b) { ++apart; std::printf ("    %s %zu: JUCE \"%s\", Kalibre's \"%s\"\n", name.toRawUTF8(), i, a.substr (0, 300).c_str(), b.substr (0, 300).c_str()); }
    }
    return apart;
}

// JUCE's kept lines for this system (JUCE's own while it's here and none are kept).
inline std::vector<std::string> juceSaid (const kf::String& name, const std::vector<std::string>& juceLive)
{
    return refs::juceWordsOnThisSystem (name, juceLive);
}
} // namespace kal::testing::keptSound
