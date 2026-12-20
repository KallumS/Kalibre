// Kalibre's own LADSPA hosting (stage 6, decision 0199 layer 4;
// docs/framework/ladspa-host.md), held against JUCE's: the test library
// (Tests/Plugin/TestLadspa.cpp, three plug-ins using every hint JUCE reads)
// found, described, opened and played. On Linux, where JUCE hosts LADSPA,
// every answer is JUCE's own and the sound nulls against it; on the Mac the
// answers JUCE's rules give, worked out here. Linux's JUCE answers are kept in
// Tests/App/References/ladspa/ (0199 layer 7, piece 8, step d), asked again while JUCE is
// here; the sound kept as a fingerprint of its samples' bytes.
#include "Check.h"
#include "MadeDevice.h"
#include "References.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "LadspaHost.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "OwnPlugins.h"
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>

#if defined (KALIBRE_TEST_LADSPA)
using namespace kal;

namespace
{
constexpr double rate = 48000;
constexpr int block = 256;
#if KALIBRE_TESTS_ASK_JUCE && KF_LINUX && JUCE_PLUGINHOST_LADSPA
 #define KAL_ASK_JUCE_LADSPA 1
#else
 #define KAL_ASK_JUCE_LADSPA 0
#endif
// JUCE hosts LADSPA on Linux: its answers there, kept.
constexpr bool juceHostsLadspa =
   #if KF_LINUX
    true;
   #else
    false;
   #endif
namespace refs = kal::testing::references;

std::vector<kf::plugins::Description> ownFound() { return ladspa::describe (KALIBRE_TEST_LADSPA); }

testing::Made byKalibre (int index)
{
    auto found = ownFound();
    if (index >= (int) found.size()) return nullptr;
    kf::String error;
    testing::Made p = ladspa::create (found[(size_t) index], rate, block, error);
    if (p != nullptr) p->setPlayConfigDetails (2, 2, rate, block);   // as the engine does, before it plays
    return p;
}

#if KAL_ASK_JUCE_LADSPA
juce::OwnedArray<juce::PluginDescription> juceFound()
{
    juce::LADSPAPluginFormat format;
    juce::OwnedArray<juce::PluginDescription> found;
    format.findAllTypesForFile (found, KALIBRE_TEST_LADSPA);
    return found;
}

std::unique_ptr<juce::AudioPluginInstance> byJuce (int index)
{
    auto found = juceFound();
    if (index >= found.size()) return nullptr;
    juce::LADSPAPluginFormat format;
    juce::String error;
    auto p = format.createInstanceFromDescription (*found[index], rate, block, error);
    if (p != nullptr) p->setPlayConfigDetails (2, 2, rate, block);
    return p;
}
#endif

// Each parameter's place, words and values, a line each: the same code for either side's
// processor, parameter and words (Kalibre's device, or JUCE's hosting's plug-in).
template <typename Words>
std::string numberWords (float v) { return Words (v).toStdString(); }

std::string parameterLine (const std::string& id, kf::audio::Parameter& q)
{
    return id + " '" + q.getName (4).toStdString() + "' " + numberWords<kf::String> (q.getDefaultValue()) + " " + numberWords<kf::String> (q.getValue())
         + " [" + q.getCurrentValueAsText().toStdString() + "] " + q.getText (0.37f, 64).toStdString() + " "
         + (q.isAutomatable() ? "auto" : "fixed") + " " + std::to_string (q.getNumSteps());
}

std::vector<std::string> parametersOf (DeviceInstance& p)
{
    std::vector<std::string> out;
    for (auto* q : p.getParameters()) out.push_back (parameterLine (q->getParameterID().isNotEmpty() ? q->getParameterID().toStdString() : "?", *q));
    return out;
}

#if KAL_ASK_JUCE_LADSPA
std::vector<std::string> parametersOf (juce::AudioPluginInstance& p)
{
    std::vector<std::string> out;
    for (auto* q : p.getParameters())
    {
        auto* h = dynamic_cast<juce::HostedAudioProcessorParameter*> (q);
        juce::String line = (h != nullptr ? h->getParameterID() : juce::String ("?")) + " '" + q->getName (4) + "' "
                          + juce::String (q->getDefaultValue()) + " " + juce::String (q->getValue()) + " ["
                          + q->getCurrentValueAsText() + "] " + q->getText (0.37f, 64) + " "
                          + (q->isAutomatable() ? "auto" : "fixed") + " " + juce::String (q->getNumSteps());
        out.push_back (line.toStdString());
    }
    return out;
}
#endif

// Blocks of the same sound played through it, every knob where `set` put it.
template <typename Processor, typename Audio, typename Midi>
std::vector<float> playedBy (Processor& p, std::function<void (Processor&)> set)
{
    if (set) set (p);
    p.prepareToPlay (rate, block);
    std::vector<float> out;
    for (int b = 0; b < 6; ++b)
    {
        Audio buffer (2, block);
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < block; ++s)
                buffer.setSample (c, s, (float) std::sin ((b * block + s) * (c == 0 ? 0.031 : 0.047)) * 0.6f);
        Midi midi;
        p.processBlock (buffer, midi);
        for (int c = 0; c < p.getTotalNumOutputChannels(); ++c)
            for (int s = 0; s < block; ++s) out.push_back (buffer.getSample (c, s));
    }
    p.releaseResources();
    return out;
}
std::vector<float> played (DeviceInstance& p, std::function<void (DeviceInstance&)> set = {})
{
    return playedBy<DeviceInstance, kf::audio::Buffer<float>, kf::midi::Buffer> (p, std::move (set));
}
#if KAL_ASK_JUCE_LADSPA
std::vector<float> played (juce::AudioPluginInstance& p, std::function<void (juce::AudioPluginInstance&)> set = {})
{
    return playedBy<juce::AudioPluginInstance, juce::AudioBuffer<float>, juce::MidiBuffer> (p, std::move (set));
}
#endif

// A sound as a line: how many samples, and a fingerprint of their bytes (FNV-1a), so the
// very same samples are the very same line.
std::string fingerprint (const std::vector<float>& v)
{
    std::uint64_t h = 1469598103934665603ull;
    for (float f : v)
    {
        std::uint32_t bits = 0;
        std::memcpy (&bits, &f, sizeof bits);
        for (int k = 0; k < 4; ++k) { h ^= (bits >> (8 * k)) & 0xff; h *= 1099511628211ull; }
    }
    char text[64];
    std::snprintf (text, sizeof (text), "%zu samples %016llx", v.size(), (unsigned long long) h);
    return text;
}

// Each answer split at its line ends (a description's XML runs over several): the kept
// file is read back a line at a time, so both sides are compared so (Build 910's Linux
// found a description kept whole and read back in pieces).
std::vector<std::string> byLine (const std::vector<std::string>& answers)
{
    std::vector<std::string> lines;
    for (auto& a : answers)
    {
        size_t from = 0;
        // A line's own end, "\r\n" in XML as JUCE writes it, isn't kept in a file of lines
        // (Build 911's Linux: every line of the XML a carriage return apart).
        auto line = [] (std::string l) { if (! l.empty() && l.back() == '\r') l.pop_back(); return l; };
        for (size_t at; (at = a.find ('\n', from)) != std::string::npos; from = at + 1)
            lines.push_back (line (a.substr (from, at - from)));
        lines.push_back (line (a.substr (from)));
    }
    return lines;
}

// Lines against the kept ones of JUCE's (or JUCE's own while it's here), each difference shown.
int apartFromJuce (const kf::String& name, const std::vector<std::string>& oursWhole, const std::vector<std::string>& juceLive)
{
    const auto ours = byLine (oursWhole);
    const auto juces = refs::juceWordsOnThisSystem (name, byLine (juceLive));
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), juces.size()); ++i)
    {
        const auto a = i < juces.size() ? juces[i] : std::string ("(none)");
        const auto b = i < ours.size() ? ours[i] : std::string ("(none)");
        if (a != b) { ++apart; std::printf ("    %s %zu: JUCE \"%s\", Kalibre's \"%s\"\n", name.toRawUTF8(), i, a.c_str(), b.c_str()); }
    }
    return apart;
}
} // namespace

TEST ("own LADSPA (0199, layer 4): the test library is found and described as JUCE's LADSPA scan describes it")
{
    const auto found = ownFound();
    CHECK_EQ ((int) found.size(), 3);
    if (found.size() != 3) return;
    const char* names[] { "Kalibre Test Gain", "Kalibre Test Adder", "Kalibre Test Tone" };
    for (int i = 0; i < 3; ++i)
    {
        const auto& d = found[(size_t) i];
        CHECK_EQ (d.name, kf::String (names[i]));
        CHECK_EQ (d.uniqueId, i);   // its place in the library (JUCE's numbering)
        CHECK_EQ (d.deprecatedUid, i);
        CHECK_EQ (d.pluginFormatName, kf::String ("LADSPA"));
        CHECK_EQ (d.category, kf::String ("Effect"));
        CHECK_EQ (d.manufacturerName, kf::String ("Kalibre"));
        CHECK_EQ (d.version, kf::String ("1.1"));
        // Every one's channels are the first's, as JUCE's scan gives them.
        CHECK_EQ (d.numInputChannels, 2);
        CHECK_EQ (d.numOutputChannels, 2);
        CHECK (! d.isInstrument);
        CHECK_EQ (d.fileOrIdentifier, kf::File (KALIBRE_TEST_LADSPA).getFullPathName());
    }
    // Found where LADSPA_PATH says, and its own files only.
    const auto folder = kf::File (KALIBRE_TEST_LADSPA).getParentDirectory().getFullPathName();
    const char* before = std::getenv ("LADSPA_PATH");
    const std::string kept = before != nullptr ? before : "";
    ::setenv ("LADSPA_PATH", ("/nowhere:" + folder.toStdString()).c_str(), 1);
    const auto files = ladspa::findFiles();
    if (before != nullptr) ::setenv ("LADSPA_PATH", kept.c_str(), 1); else ::unsetenv ("LADSPA_PATH");
    CHECK (std::find (files.begin(), files.end(), kf::File (KALIBRE_TEST_LADSPA).getFullPathName()) != files.end());
    CHECK (ladspa::mightBe (KALIBRE_TEST_LADSPA));
    CHECK (! ladspa::mightBe (folder));
    CHECK (ladspa::stillExists (found[0]));
    CHECK (! ladspa::needsRescanning (found[0]));
    if (juceHostsLadspa)
    {
        // Each description as JUCE's XML writes it (its time left out; the library's path
        // written as <ladspa>, so it's the same on any computer).
        const kf::String path (KALIBRE_TEST_LADSPA);
        auto line = [&] (const kf::String& xml) { return xml.replace (path, "<ladspa>").toStdString(); };
        std::vector<std::string> ours, theirs;
        for (auto d : found) { d.lastInfoUpdateTime = 0; ours.push_back (line (d.createXml()->toString())); }
       #if KAL_ASK_JUCE_LADSPA
        const auto juces = juceFound();
        CHECK_EQ (juces.size(), 3);
        for (auto* j : juces)
        {
            auto b = *j;
            b.lastInfoUpdateTime = {};
            theirs.push_back (line (kf::String::fromUTF8 (b.createXml()->toString().toRawUTF8())));
        }
        juce::LADSPAPluginFormat format;
        juce::StringArray juceFiles = format.searchPathsForPlugins (juce::FileSearchPath (folder.toStdString()), true, false);
        CHECK (juceFiles.contains (juce::String (KALIBRE_TEST_LADSPA)));
       #endif
        CHECK_EQ (apartFromJuce ("ladspa/described", ours, theirs), 0);
    }
    std::printf ("  %s\n", juceHostsLadspa ? "the same as JUCE's" : "JUCE's rules, worked out here");
}

TEST ("own LADSPA (0199, layer 4): its parameters, their words and defaults, programs, channels and state are JUCE's")
{
    auto gain = byKalibre (0);
    CHECK (gain != nullptr);
    if (gain == nullptr) return;
    CHECK (ladspa::isOwn (*gain));
    const std::vector<std::string> expected {
        // The gain's middle on a logarithmic scale, 1/16 to 4: 0.5.
        "4 'Gain' 0.5 0.5 [0.5000] 0.37 auto 2147483647",
        "5 'Invert' 0 0 [0.0000] 0.37 auto 2147483647",
        // A whole number, 0 to 8, high: 6.
        "6 'Steps' 0.75 0.75 [6] 0.37 auto 2147483647",
        // By the sample rate (48 kHz now): 48 Hz to 24 kHz, low (a quarter, not logarithmic).
        "7 'Cutoff' 0.25 0.25 [6036.0000] 0.37 auto 2147483647",
        "8 'Level' 0 0 [0.0000] 0.37 fixed 2147483647",
        "9 'Ceiling' 1 1 [10.0000] 0.37 auto 2147483647",
    };
    const auto own = parametersOf (*gain);
    CHECK_EQ (own, expected);
    CHECK_EQ (gain->getNumPrograms(), 0);
    CHECK_EQ (gain->getName(), kf::String ("kalibre_gain"));
    CHECK_EQ (gain->getTotalNumInputChannels(), 2);
    CHECK_EQ (gain->getTotalNumOutputChannels(), 2);
    CHECK (! gain->acceptsMidi());
    // Moved, the plug-in's number is worked out as JUCE's: the ceiling's half of 10.
    gain->getParameters()[5]->setValue (0.5f);
    CHECK_EQ (gain->getParameters()[5]->getCurrentValueAsText(), kf::String ("5.0000"));
    gain->getParameters()[2]->setValue (0.3f);
    CHECK_EQ (gain->getParameters()[2]->getCurrentValueAsText(), kf::String ("2"));
    gain->getParameters()[1]->setValue (0.6f);
    CHECK_EQ (gain->getParameters()[1]->getCurrentValueAsText(), kf::String ("1.0000"));
    // Its state: each parameter's 0..1, as floats.
    const auto state = gain->getStateInformation();
    CHECK_EQ ((int) state.size(), 6 * (int) sizeof (float));
    float f[6] {};
    std::memcpy (f, state.data(), std::min (sizeof (f), state.size()));
    CHECK_EQ (f[1], 0.6f);
    CHECK_EQ (f[2], 0.3f);
    CHECK_EQ (f[5], 0.5f);
    // A program chosen (any): its defaults again.
    gain->setCurrentProgram (0);
    CHECK_EQ (parametersOf (*gain), expected);
    gain->setStateInformation (state.data(), (int) state.size());
    CHECK_EQ (gain->getParameters()[2]->getValue(), 0.3f);

    // Mono, the adder: one channel each way once it's set up to play, whatever it was given.
    auto adder = byKalibre (1);
    CHECK (adder != nullptr);
    if (adder == nullptr) return;
    CHECK_EQ (adder->getName(), kf::String ("kalibre_adder"));
    adder->prepareToPlay (rate, block);
    CHECK_EQ (adder->getTotalNumInputChannels(), 1);
    CHECK_EQ (adder->getTotalNumOutputChannels(), 1);
    // Its default's 100, but JUCE's prepareToPlay moves the first knob and back, and one
    // bounded only below then reads its 0..1 as the number: 0.5.
    CHECK_EQ (parametersOf (*adder), (std::vector<std::string> { "2 'Amount' 0.5 0.5 [0.5000] 0.37 auto 2147483647" }));
    // No number of its own: the list knows it by its file's (JUCE's hashCode of its path).
    CHECK_EQ (adder->getPluginDescription().uniqueId, kf::File (KALIBRE_TEST_LADSPA).hashCode());
    adder->releaseResources();
    // The tone: no input, and no name of its own (its file's).
    auto tone = byKalibre (2);
    CHECK (tone != nullptr);
    if (tone == nullptr) return;
    tone->prepareToPlay (rate, block);
    CHECK_EQ (tone->getTotalNumInputChannels(), 0);
    CHECK_EQ (tone->getTotalNumOutputChannels(), 1);
    CHECK_EQ (tone->getBusCount (true), 1);   // there, and off, as JUCE's
    CHECK_EQ (tone->getName(), kf::File (KALIBRE_TEST_LADSPA).getFileNameWithoutExtension());
    tone->releaseResources();

    if (juceHostsLadspa)
    {
        // Each plug-in as either hosts it: its parameters, name, sets of channels and their
        // names, description, and a state kept by JUCE's opened in Kalibre's and saved again.
        auto describe = [] (auto& p, auto parameters, auto busName, auto description, auto save, auto load, auto setAll)
        {
            std::vector<std::string> lines = parameters (p);
            lines.push_back ("name " + std::string (p.getName().toRawUTF8()));
            p.prepareToPlay (rate, block);
            for (const bool in : { true, false })
            {
                std::string l = std::string (in ? "in" : "out") + " sets " + std::to_string (p.getBusCount (in)) + " channels "
                              + std::to_string (p.getTotalNumInputChannels()) + " " + std::to_string (p.getTotalNumOutputChannels());
                for (int k = 0; k < p.getBusCount (in); ++k) l += " '" + busName (p, in, k) + "'";
                lines.push_back (l);
            }
            lines.push_back (description (p));
            setAll (p);
            lines.push_back ("state " + save (p));
            load (p);
            for (auto& l : parameters (p)) lines.push_back ("loaded " + l);
            p.releaseResources();
            return lines;
        };
        const kf::String path (KALIBRE_TEST_LADSPA);
        auto hex = [] (const void* data, size_t n)
        {
            std::string h;
            char b[4];
            for (size_t k = 0; k < n; ++k) { std::snprintf (b, sizeof (b), "%02x", static_cast<const unsigned char*> (data)[k]); h += b; }
            return h;
        };
        for (int i = 0; i < 3; ++i)
        {
            std::vector<std::string> theirs;
            // JUCE's state, kept, opened in Kalibre's.
            std::string juceState;
           #if KAL_ASK_JUCE_LADSPA
            if (auto a = byJuce (i))
            {
                juce::MemoryBlock sa;
                theirs = describe (*a, [] (juce::AudioPluginInstance& p) { return parametersOf (p); },
                                   [] (juce::AudioPluginInstance& p, bool in, int k) { return p.getBus (in, k)->getName().toStdString(); },
                                   [&] (juce::AudioPluginInstance& p)
                                   {
                                       juce::PluginDescription d;
                                       p.fillInPluginDescription (d);
                                       d.lastInfoUpdateTime = {};
                                       return kf::String::fromUTF8 (d.createXml()->toString().toRawUTF8()).replace (path, "<ladspa>").toStdString();
                                   },
                                   [&] (juce::AudioPluginInstance& p) { p.getStateInformation (sa); return hex (sa.getData(), sa.getSize()); },
                                   [] (juce::AudioPluginInstance&) {},
                                   [] (juce::AudioPluginInstance& p) { for (auto* q : p.getParameters()) q->setValue (0.21f + 0.1f * (float) q->getParameterIndex()); });
            }
            else CHECK (false);
           #endif
            const auto kept = refs::juceWordsOnThisSystem ("ladspa/hosted-" + kf::String (i), byLine (theirs));
            for (auto& l : kept) if (l.rfind ("state ", 0) == 0) juceState = l.substr (6);
            auto b = byKalibre (i);
            CHECK (b != nullptr);
            if (b == nullptr) continue;
            std::vector<std::uint8_t> juceBytes;
            for (size_t k = 0; k + 1 < juceState.size(); k += 2) juceBytes.push_back ((std::uint8_t) std::stoi (juceState.substr (k, 2), nullptr, 16));
            const auto ours = describe (*b, [] (DeviceInstance& p) { return parametersOf (p); },
                                        [] (DeviceInstance& p, bool in, int k) { return p.getBus (in, k)->getName().toStdString(); },
                                        [&] (DeviceInstance& p)
                                        {
                                            auto d = p.getPluginDescription();
                                            d.lastInfoUpdateTime = 0;
                                            return d.createXml()->toString().replace (path, "<ladspa>").toStdString();
                                        },
                                        [&] (DeviceInstance& p)
                                        {
                                            // JUCE's state given to Kalibre's, saved again: the same.
                                            p.setStateInformation (juceBytes.data(), (int) juceBytes.size());
                                            const auto sb = p.getStateInformation();
                                            return hex (sb.data(), sb.size());
                                        },
                                        [] (DeviceInstance&) {},
                                        [] (DeviceInstance&) {});
            CHECK_EQ (apartFromJuce ("ladspa/hosted-" + kf::String (i), ours, theirs), 0);
        }
    }
}

TEST ("own LADSPA (0199, layer 4): each plug-in plays as through JUCE's hosting, started at 44.1 kHz as JUCE's starts it")
{
    // The tone, played at 48 kHz, was started at 44.1 kHz (JUCE's way): its sine's steps are 44.1 kHz's.
    // Its frequency, 440 at first, is the middle of 20 Hz to 20 kHz once JUCE's
    // prepareToPlay has moved the first knob and back (about 632 Hz).
    const float frequency = std::exp (std::log (20.0f) * 0.5f + std::log (20000.0f) * 0.5f);
    auto tone = byKalibre (2);
    CHECK (tone != nullptr);
    if (tone == nullptr) return;
    const auto t = played (*tone);
    CHECK_EQ ((int) t.size(), 6 * block);
    int off = 0;
    double phase = 0;
    for (int s = 0; s < (int) t.size(); ++s)
    {
        if (std::fabs (t[(size_t) s] - (float) std::sin (phase) * 0.25f) > 1.0e-6f) ++off;
        phase += 2.0 * 3.141592653589793 * (double) frequency / 44100.0;
    }
    CHECK_EQ (off, 0);
    // The adder, through run_adding: half its input and its amount (0.5, as above), on one channel.
    auto adder = byKalibre (1);
    CHECK (adder != nullptr);
    if (adder == nullptr) return;
    const auto a = played (*adder);
    CHECK_EQ ((int) a.size(), 6 * block);
    int wrong = 0;
    for (int b = 0; b < 6; ++b)
        for (int s = 0; s < block; ++s)
        {
            const float in = (float) std::sin ((b * block + s) * 0.031) * 0.6f;
            if (std::fabs (a[(size_t) (b * block + s)] - (in * 0.5f + 0.5f * 0.0001f)) > 1.0e-6f) ++wrong;
        }
    CHECK_EQ (wrong, 0);
    // The gain, in place: its knobs moved, the switch on.
    auto gain = byKalibre (0);
    CHECK (gain != nullptr);
    if (gain == nullptr) return;
    const auto g = played (*gain, [] (DeviceInstance& p) { p.getParameters()[1]->setValue (1.0f); p.getParameters()[0]->setValue (0.8f); });
    CHECK_EQ ((int) g.size(), 6 * block * 2);
    float loudest = 0;
    for (auto v : g) loudest = std::max (loudest, std::fabs (v));
    CHECK (loudest > 0.2f);
    CHECK (*std::min_element (g.begin(), g.end()) < -0.2f);

    if (juceHostsLadspa)
    {
        // Against JUCE's: the very same samples, each plug-in, its knobs as they start and moved.
        for (int i = 0; i < 3; ++i)
            for (const bool moved : { false, true })
            {
                std::vector<std::string> theirs;
               #if KAL_ASK_JUCE_LADSPA
                if (auto x = byJuce (i))
                {
                    theirs.push_back (fingerprint (played (*x, [moved] (juce::AudioPluginInstance& p)
                    {
                        if (moved) for (auto* q : p.getParameters()) q->setValue (0.15f + 0.13f * (float) q->getParameterIndex());
                    })));
                    for (auto& l : parametersOf (*x)) theirs.push_back (l);   // the meter too
                }
                else CHECK (false);
               #endif
                auto y = byKalibre (i);
                CHECK (y != nullptr);
                if (y == nullptr) continue;
                std::vector<std::string> ours { fingerprint (played (*y, [moved] (DeviceInstance& p)
                {
                    if (moved) for (auto* q : p.getParameters()) q->setValue (0.15f + 0.13f * (float) q->getParameterIndex());
                })) };
                for (auto& l : parametersOf (*y)) ours.push_back (l);
                std::printf ("  plug-in %d%s: %s\n", i, moved ? " moved" : "", ours[0].c_str());
                CHECK_EQ (apartFromJuce ("ladspa/played-" + kf::String (i) + (moved ? "-moved" : ""), ours, theirs), 0);
            }
    }
}
#endif
