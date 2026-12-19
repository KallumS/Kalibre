// Kalibre's own copy of Instant Virtual Instrument's engine (stage 6, 0199
// layer 4): the original's Core/DemoSource.h (KallumS/Instant-Virtual-Instrument),
// on Kalibre's own parts (IviKf.h). Change it as the original changes.
#pragma once

#include "IviKf.h"

namespace kal::ivi
{

struct DemoOptions
{
    double sampleRate = 48000.0;
    double f0 = 220.0;
    double seconds = 2.5;
    bool vibrato = true;
    float noise = 0.015f;         // bow noise level
    bool plucked = false;         // decaying instead of sustained
    float inharmonicity = 0.0f;   // piano-like partial stretch (B coefficient)
    uint32_t seed = 7;
};

/** Synthesises a bowed-string-like test tone with body resonances, vibrato and
    bow noise. Used for the "Demo" button and the test suite. */
kf::audio::Buffer<float> makeDemoSample (const DemoOptions& options = {});

} // namespace kal::ivi
