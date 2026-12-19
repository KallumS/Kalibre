// Kalibre Test LADSPA (stage 6, decision 0199 layer 4): a LADSPA library for the
// tests only, never installed, written on the standard's own interface. Its three
// plug-ins use every hint JUCE's LADSPA hosting reads, so Kalibre's own hosting
// can be held against it (Tests/App/TestOwnLadspa.cpp):
//   0  Kalibre Test Gain: stereo in place through run; a gain (logarithmic), a
//      switch, a whole number, a cutoff by the sample rate, a meter (an output
//      control) and one bounded only above.
//   1  Kalibre Test Adder: mono, through run_adding only; no number of its own,
//      so its hosting names it by its file.
//   2  Kalibre Test Tone: no input, a sine at the rate it was started at.
#include "../../Source/Engine/LadspaAbi.h"

#include <cmath>
#include <cstring>

namespace
{
struct Instance
{
    unsigned long rate = 0;
    LADSPA_Data* port[12] {};
    float low[2] {};
    double phase = 0;
    LADSPA_Data addingGain = 1;
};

float get (Instance* i, unsigned long p, float otherwise = 0) { return i->port[p] != nullptr ? *i->port[p] : otherwise; }

LADSPA_Handle instantiate (const LADSPA_Descriptor*, unsigned long rate)
{
    auto* i = new Instance();
    i->rate = rate;
    return i;
}
void connect (LADSPA_Handle h, unsigned long p, LADSPA_Data* at) { if (p < 12) static_cast<Instance*> (h)->port[p] = at; }
void activate (LADSPA_Handle h) { auto* i = static_cast<Instance*> (h); i->low[0] = i->low[1] = 0; i->phase = 0; }
void cleanup (LADSPA_Handle h) { delete static_cast<Instance*> (h); }

// Gain: 0 1 in, 2 3 out, 4 Gain, 5 Invert, 6 Steps, 7 Cutoff, 8 Level (out), 9 Ceiling.
void runGain (LADSPA_Handle h, unsigned long n)
{
    auto* i = static_cast<Instance*> (h);
    const float gain = get (i, 4, 1) * (get (i, 5) >= 0.5f ? -1.0f : 1.0f) * (1.0f + get (i, 9) * 0.01f);
    const float a = 1.0f - std::exp (-2.0f * 3.14159265f * get (i, 7) / (float) i->rate);
    float peak = 0;
    for (int c = 0; c < 2; ++c)
    {
        LADSPA_Data* in = i->port[c];
        LADSPA_Data* out = i->port[2 + c];
        if (out == nullptr) continue;
        for (unsigned long s = 0; s < n; ++s)
        {
            const float x = in != nullptr ? in[s] : 0.0f;
            i->low[c] += a * (x - i->low[c]);
            out[s] = i->low[c] * gain + get (i, 6) * 0.001f;
            peak = std::fmax (peak, std::fabs (out[s]));
        }
    }
    if (i->port[8] != nullptr) *i->port[8] = peak;
}

// Adder: 0 in, 1 out, 2 Amount.
void runAdding (LADSPA_Handle h, unsigned long n)
{
    auto* i = static_cast<Instance*> (h);
    if (i->port[0] == nullptr || i->port[1] == nullptr) return;
    for (unsigned long s = 0; s < n; ++s)
        i->port[1][s] += i->addingGain * (i->port[0][s] * 0.5f + get (i, 2) * 0.0001f);
}
void setAddingGain (LADSPA_Handle h, LADSPA_Data g) { static_cast<Instance*> (h)->addingGain = g; }

// Tone: 0 out, 1 Frequency.
void runTone (LADSPA_Handle h, unsigned long n)
{
    auto* i = static_cast<Instance*> (h);
    if (i->port[0] == nullptr) return;
    for (unsigned long s = 0; s < n; ++s)
    {
        i->port[0][s] = (float) std::sin (i->phase) * 0.25f;
        i->phase += 2.0 * 3.141592653589793 * get (i, 1, 440) / (double) i->rate;
    }
}

const LADSPA_PortDescriptor gainPorts[] {
    LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO, LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO,
    LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO, LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL,
    LADSPA_PORT_OUTPUT | LADSPA_PORT_CONTROL, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL };
const char* const gainNames[] { "Left In", "Right In", "Left Out", "Right Out", " Gain ", "Invert", "Steps", "Cutoff", "Level", "Ceiling" };
const LADSPA_PortRangeHint gainHints[] {
    {}, {}, {}, {},
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_LOGARITHMIC | LADSPA_HINT_DEFAULT_MIDDLE, 0.0625f, 4.0f },
    { LADSPA_HINT_TOGGLED | LADSPA_HINT_DEFAULT_0, 0, 0 },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_INTEGER | LADSPA_HINT_DEFAULT_HIGH, 0, 8 },
    { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_SAMPLE_RATE | LADSPA_HINT_DEFAULT_LOW, 0.001f, 0.5f },
    {},
    { LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_DEFAULT_MAXIMUM, 0, 10 } };

const LADSPA_PortDescriptor adderPorts[] { LADSPA_PORT_INPUT | LADSPA_PORT_AUDIO, LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO,
                                           LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL };
const char* const adderNames[] { "In", "Out", "Amount" };
const LADSPA_PortRangeHint adderHints[] { {}, {}, { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_DEFAULT_100, 0, 0 } };

const LADSPA_PortDescriptor tonePorts[] { LADSPA_PORT_OUTPUT | LADSPA_PORT_AUDIO, LADSPA_PORT_INPUT | LADSPA_PORT_CONTROL };
const char* const toneNames[] { "Out", "Frequency" };
const LADSPA_PortRangeHint toneHints[] { {}, { LADSPA_HINT_BOUNDED_BELOW | LADSPA_HINT_BOUNDED_ABOVE | LADSPA_HINT_LOGARITHMIC | LADSPA_HINT_DEFAULT_440, 20, 20000 } };

const LADSPA_Descriptor descriptors[] {
    { 4242, "kalibre_gain", LADSPA_PROPERTY_HARD_RT_CAPABLE, "Kalibre Test Gain", "Kalibre", "None", 10, gainPorts, gainNames, gainHints,
      nullptr, instantiate, connect, activate, runGain, nullptr, nullptr, nullptr, cleanup },
    { 0, "kalibre_adder", 0, "Kalibre Test Adder", "Kalibre", "None", 3, adderPorts, adderNames, adderHints,
      nullptr, instantiate, connect, activate, nullptr, runAdding, setAddingGain, nullptr, cleanup },
    { 4244, nullptr, 0, "Kalibre Test Tone", "Kalibre", "None", 2, tonePorts, toneNames, toneHints,
      nullptr, instantiate, connect, activate, runTone, nullptr, nullptr, nullptr, cleanup } };
} // namespace

extern "C" __attribute__ ((visibility ("default"))) const LADSPA_Descriptor* ladspa_descriptor (unsigned long index)
{
    return index < sizeof (descriptors) / sizeof (descriptors[0]) ? &descriptors[index] : nullptr;
}
