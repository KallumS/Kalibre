// Kalibre's own LADSPA hosting (stage 6, decision 0199 layer 4;
// docs/framework/ladspa-host.md), held against JUCE's: the test library
// (Tests/Plugin/TestLadspa.cpp, three plug-ins using every hint JUCE reads)
// found, described, opened and played. On Linux, where JUCE hosts LADSPA,
// every answer is JUCE's own and the sound nulls against it; on the Mac the
// answers JUCE's rules give, worked out here.
#include "Check.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "LadspaHost.h"
#include "OwnPlugins.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdlib>

#if defined (KALIBRE_TEST_LADSPA)
using namespace kal;

namespace
{
constexpr double rate = 48000;
constexpr int block = 256;
constexpr bool juceHostsLadspa =
   #if KF_LINUX && JUCE_PLUGINHOST_LADSPA
    true;
   #else
    false;
   #endif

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

#if KF_LINUX && JUCE_PLUGINHOST_LADSPA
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

// Each parameter's place, words and values, a line each.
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

// Blocks of the same sound played through it, every knob where `set` put it.
std::vector<float> played (juce::AudioPluginInstance& p, std::function<void (juce::AudioPluginInstance&)> set = {})
{
    if (set) set (p);
    p.prepareToPlay (rate, block);
    std::vector<float> out;
    for (int b = 0; b < 6; ++b)
    {
        juce::AudioBuffer<float> buffer (2, block);
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < block; ++s)
                buffer.setSample (c, s, (float) std::sin ((b * block + s) * (c == 0 ? 0.031 : 0.047)) * 0.6f);
        juce::MidiBuffer midi;
        p.processBlock (buffer, midi);
        for (int c = 0; c < p.getTotalNumOutputChannels(); ++c)
            for (int s = 0; s < block; ++s) out.push_back (buffer.getSample (c, s));
    }
    p.releaseResources();
    return out;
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
   #if KF_LINUX && JUCE_PLUGINHOST_LADSPA
    const auto theirs = juceFound();
    CHECK_EQ (theirs.size(), 3);
    for (int i = 0; i < juce::jmin (3, theirs.size()); ++i)
    {
        auto a = toJuce (found[(size_t) i]), b = *theirs[i];
        a.lastInfoUpdateTime = b.lastInfoUpdateTime = {};
        CHECK_EQ (a.createXml()->toString(), b.createXml()->toString());
    }
    juce::LADSPAPluginFormat format;
    juce::StringArray juceFiles = format.searchPathsForPlugins (juce::FileSearchPath (folder.toStdString()), true, false);
    CHECK (juceFiles.contains (juce::String (KALIBRE_TEST_LADSPA)));
   #endif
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
    CHECK_EQ (gain->getName(), juce::String ("kalibre_gain"));
    CHECK_EQ (gain->getTotalNumInputChannels(), 2);
    CHECK_EQ (gain->getTotalNumOutputChannels(), 2);
    CHECK (! gain->acceptsMidi());
    // Moved, the plug-in's number is worked out as JUCE's: the ceiling's half of 10.
    gain->getParameters()[5]->setValue (0.5f);
    CHECK_EQ (gain->getParameters()[5]->getCurrentValueAsText(), juce::String ("5.0000"));
    gain->getParameters()[2]->setValue (0.3f);
    CHECK_EQ (gain->getParameters()[2]->getCurrentValueAsText(), juce::String ("2"));
    gain->getParameters()[1]->setValue (0.6f);
    CHECK_EQ (gain->getParameters()[1]->getCurrentValueAsText(), juce::String ("1.0000"));
    // Its state: each parameter's 0..1, as floats.
    juce::MemoryBlock state;
    gain->getStateInformation (state);
    CHECK_EQ ((int) state.getSize(), 6 * (int) sizeof (float));
    const float* f = static_cast<const float*> (state.getData());
    CHECK_EQ (f[1], 0.6f);
    CHECK_EQ (f[2], 0.3f);
    CHECK_EQ (f[5], 0.5f);
    // A program chosen (any): its defaults again.
    gain->setCurrentProgram (0);
    CHECK_EQ (parametersOf (*gain), expected);
    gain->setStateInformation (state.getData(), (int) state.getSize());
    CHECK_EQ (gain->getParameters()[2]->getValue(), 0.3f);

    // Mono, the adder: one channel each way once it's set up to play, whatever it was given.
    auto adder = byKalibre (1);
    CHECK (adder != nullptr);
    if (adder == nullptr) return;
    CHECK_EQ (adder->getName(), juce::String ("kalibre_adder"));
    adder->prepareToPlay (rate, block);
    CHECK_EQ (adder->getTotalNumInputChannels(), 1);
    CHECK_EQ (adder->getTotalNumOutputChannels(), 1);
    // Its default's 100, but JUCE's prepareToPlay moves the first knob and back, and one
    // bounded only below then reads its 0..1 as the number: 0.5.
    CHECK_EQ (parametersOf (*adder), (std::vector<std::string> { "2 'Amount' 0.5 0.5 [0.5000] 0.37 auto 2147483647" }));
    // No number of its own: the list knows it by its file's (JUCE's hashCode of its path).
    juce::PluginDescription d;
    adder->fillInPluginDescription (d);
    CHECK_EQ (d.uniqueId, juce::File (KALIBRE_TEST_LADSPA).hashCode());
    adder->releaseResources();
    // The tone: no input, and no name of its own (its file's).
    auto tone = byKalibre (2);
    CHECK (tone != nullptr);
    if (tone == nullptr) return;
    tone->prepareToPlay (rate, block);
    CHECK_EQ (tone->getTotalNumInputChannels(), 0);
    CHECK_EQ (tone->getTotalNumOutputChannels(), 1);
    CHECK_EQ (tone->getBusCount (true), 1);   // there, and off, as JUCE's
    CHECK_EQ (tone->getName(), juce::File (KALIBRE_TEST_LADSPA).getFileNameWithoutExtension());
    tone->releaseResources();

   #if KF_LINUX && JUCE_PLUGINHOST_LADSPA
    for (int i = 0; i < 3; ++i)
    {
        auto a = byJuce (i);
        auto b = byKalibre (i);
        CHECK (a != nullptr && b != nullptr);
        if (a == nullptr || b == nullptr) continue;
        CHECK_EQ (parametersOf (*a), parametersOf (*b));
        CHECK_EQ (a->getName(), b->getName());
        a->prepareToPlay (rate, block);
        b->prepareToPlay (rate, block);
        for (const bool in : { true, false })
        {
            CHECK_EQ (a->getBusCount (in), b->getBusCount (in));
            CHECK_EQ (a->getTotalNumInputChannels(), b->getTotalNumInputChannels());
            CHECK_EQ (a->getTotalNumOutputChannels(), b->getTotalNumOutputChannels());
            for (int k = 0; k < juce::jmin (a->getBusCount (in), b->getBusCount (in)); ++k)
                CHECK_EQ (a->getBus (in, k)->getName(), b->getBus (in, k)->getName());
        }
        juce::PluginDescription da, db;
        a->fillInPluginDescription (da);
        b->fillInPluginDescription (db);
        da.lastInfoUpdateTime = db.lastInfoUpdateTime = {};
        CHECK_EQ (da.createXml()->toString(), db.createXml()->toString());
        // A state kept by either opens in the other, the same.
        for (auto* p : a->getParameters()) p->setValue (0.21f + 0.1f * (float) p->getParameterIndex());
        juce::MemoryBlock sa, sb;
        a->getStateInformation (sa);
        b->setStateInformation (sa.getData(), (int) sa.getSize());
        b->getStateInformation (sb);
        CHECK (sa == sb);
        CHECK_EQ (parametersOf (*a), parametersOf (*b));
        a->releaseResources();
        b->releaseResources();
    }
   #endif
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
    const auto g = played (*gain, [] (juce::AudioPluginInstance& p) { p.getParameters()[1]->setValue (1.0f); p.getParameters()[0]->setValue (0.8f); });
    CHECK_EQ ((int) g.size(), 6 * block * 2);
    float loudest = 0;
    for (auto v : g) loudest = std::max (loudest, std::fabs (v));
    CHECK (loudest > 0.2f);
    CHECK (*std::min_element (g.begin(), g.end()) < -0.2f);

   #if KF_LINUX && JUCE_PLUGINHOST_LADSPA
    // Against JUCE's: the very same samples, each plug-in, its knobs as they start and moved.
    for (int i = 0; i < 3; ++i)
        for (const bool moved : { false, true })
        {
            auto x = byJuce (i);
            auto y = byKalibre (i);
            CHECK (x != nullptr && y != nullptr);
            if (x == nullptr || y == nullptr) continue;
            auto set = [moved] (juce::AudioPluginInstance& p)
            {
                if (moved) for (auto* q : p.getParameters()) q->setValue (0.15f + 0.13f * (float) q->getParameterIndex());
            };
            const auto mine = played (*y, set), theirs = played (*x, set);
            CHECK_EQ (mine.size(), theirs.size());
            int differ = 0;
            for (size_t s = 0; s < std::min (mine.size(), theirs.size()); ++s) differ += mine[s] != theirs[s] ? 1 : 0;
            std::printf ("  plug-in %d%s: %d samples, %d differ\n", i, moved ? " moved" : "", (int) mine.size(), differ);
            CHECK_EQ (differ, 0);
            CHECK_EQ (parametersOf (*x), parametersOf (*y));   // the meter too
        }
   #endif
}
#endif
