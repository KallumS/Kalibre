// Kalibre's own VST3 hosting (decision 0192, layer 6; docs/framework/vst3-host.md),
// proved against JUCE's: the same plug-in (Kalibre Test Plugin, which the build
// makes and never installs) played both ways, and one turned upside down and
// added to the other, must leave exact silence; its MIDI out, parameters,
// latency, programs and states must be the same too.
#include "Check.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "EditorsJuce.h"
#include "PluginApart.h"
#include "OwnProcessor.h"
#include "PluginApartWire.h"
#include "PicturesJuce.h"   // the plug-in pictures, with JUCE images (an API move)
#include "PluginManager.h"
#include "Vst3Host.h"
#include "AuHost.h"

#include <juce_audio_processors/juce_audio_processors.h>

using namespace juce;
using namespace kal;

namespace
{
constexpr double rate = 48000;
constexpr int block = 256;

PluginDescription testVst3()
{
    PluginDescription d;
   #ifdef KALIBRE_TEST_VST3
    VST3PluginFormat format;
    OwnedArray<PluginDescription> found;
    format.findAllTypesForFile (found, KALIBRE_TEST_VST3);
    if (! found.isEmpty()) d = *found[0];
   #endif
    return d;
}

// The same plug-in as an Audio Unit: made known to this program only, never installed.
PluginDescription testAu()
{
    PluginDescription d;
   #ifdef KALIBRE_TEST_AU
    String error;
    if (! kal::au::registerFile (File (KALIBRE_TEST_AU), d, error)) std::printf ("    the test AU: %s\n", error.toRawUTF8());
   #endif
    return d;
}

// Each kind the test plug-in is built as here: VST3, and on the Mac an AU.
std::vector<PluginDescription> testPlugins()
{
    std::vector<PluginDescription> all { testVst3() };
   #if KF_MAC
    all.push_back (testAu());
   #endif
    return all;
}

std::unique_ptr<AudioPluginInstance> byJuce (const PluginDescription& d)
{
    String error;
    std::unique_ptr<AudioPluginInstance> p;
   #if KF_MAC
    if (d.pluginFormatName == "AudioUnit") p = AudioUnitPluginFormat().createInstanceFromDescription (d, rate, block, error);
    else
   #endif
        p = VST3PluginFormat().createInstanceFromDescription (d, rate, block, error);
    if (p == nullptr) std::printf ("    JUCE couldn't make it: %s\n", error.toRawUTF8());
    return p;
}

testing::Made byKalibre (const PluginDescription& d)
{
    String error;
    auto p = d.pluginFormatName == "AudioUnit" ? kal::au::create (d, rate, block, error) : kal::vst3::create (d, rate, block, error);
    if (p == nullptr) std::printf ("    Kalibre couldn't make it: %s\n", error.toRawUTF8());
    return p;
}

// A play head moving on by each block, as a song's does.
struct Head : AudioPlayHead
{
    int64 sample = 0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo p;
        p.setIsPlaying (true);
        p.setBpm (120.0);
        p.setTimeInSamples (sample);
        p.setTimeInSeconds ((double) sample / rate);
        p.setPpqPosition ((double) sample / rate * 2.0);
        p.setPpqPositionOfLastBarStart (std::floor ((double) sample / rate * 2.0 / 4.0) * 4.0);
        p.setTimeSignature (TimeSignature { 4, 4 });
        return p;
    }
};

struct Played
{
    AudioBuffer<float> audio;
    std::vector<std::tuple<int, int, int, int>> midi;   // block, sample, note, velocity (0: off)
};

// A second of it: a quiet sine in, chords, its knobs moved now and then, a
// controller message among the notes, the song moving on.
Played play (AudioPluginInstance& p, const std::function<void (AudioPluginInstance&)>& setUp = {}, int blocks = (int) (rate / block))
{
    if (setUp) setUp (p);
    p.prepareToPlay (rate, block);
    Head head;
    p.setPlayHead (&head);
    const int channels = jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    Played out;
    out.audio.setSize (channels, blocks * block);
    AudioBuffer<float> b (channels, block);
    auto& params = p.getParameters();
    for (int k = 0; k < blocks; ++k)
    {
        b.clear();
        for (int ch = 0; ch < jmin (2, channels); ++ch)
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.25f * (float) std::sin ((k * block + i) * 0.01 * (ch + 1)));
        for (int ch = 2; ch < p.getTotalNumInputChannels(); ++ch)
            for (int i = 0; i < block; ++i) b.setSample (ch, i, 0.125f * (float) std::cos ((k * block + i) * 0.003));
        MidiBuffer midi;
        if (k % 30 == 0) for (int n : { 60, 64, 67 }) midi.addEvent (MidiMessage::noteOn (1, n + k / 30, (uint8) (90 + k % 7)), 13 + n % 5);
        if (k % 30 == 20) for (int n : { 60, 64, 67 }) midi.addEvent (MidiMessage::noteOff (1, n + k / 30), 101);
        if (k % 17 == 3) midi.addEvent (MidiMessage::controllerEvent (1, 1, k % 128), 7);
        if (k % 25 == 10) params[0]->setValue ((float) (0.3 + 0.2 * std::sin (k * 0.1)));   // Gain
        if (k == blocks / 2) params[1]->setValue (1.0f);                                     // Mode: Half
        if (k == blocks / 3) params[2]->setValue (1.0f);                                     // Invert
        p.processBlock (b, midi);
        for (const auto m : midi)
        {
            const auto msg = m.getMessage();
            if (msg.isNoteOnOrOff()) out.midi.emplace_back (k, m.samplePosition, msg.getNoteNumber(), msg.isNoteOn() ? msg.getVelocity() : 0);
        }
        for (int ch = 0; ch < channels; ++ch) out.audio.copyFrom (ch, k * block, b, ch, 0, block);
        head.sample += block;
    }
    p.releaseResources();
    p.setPlayHead (nullptr);
    return out;
}

double leftAfterCancelling (const AudioBuffer<float>& a, const AudioBuffer<float>& b)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples()) return 1e9;
    double most = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            most = jmax (most, std::abs ((double) a.getSample (c, i) + (double) -b.getSample (c, i)));
    return most;
}

// Played both ways: the same sound, bit for bit, and the same MIDI out.
// Its parameters' groups and names, as a host files them.
String groupsOf (const AudioProcessorParameterGroup& g, int depth = 0)
{
    String s;
    for (auto* node : g)
    {
        if (auto* sub = node->getGroup()) s << String::repeatedString (" ", depth) << "[" << sub->getName() << "]\n" << groupsOf (*sub, depth + 1);
        else if (auto* p = node->getParameter(); p != nullptr && depth > 0) s << String::repeatedString (" ", depth) << p->getName (64) << "\n";
    }
    return s;
}

bool isOwn (const AudioPluginInstance& p) { return kal::vst3::isOwn (p) || kal::au::isOwn (p); }

void nullsBothWays (const PluginDescription& d, const char* what, const std::function<void (AudioPluginInstance&)>& setUp = {})
{
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    CHECK (juce != nullptr && own != nullptr);
    if (juce == nullptr || own == nullptr) return;
    CHECK (isOwn (*own));
    const auto a = play (*juce, setUp), b = play (*own, setUp);
    const double left = leftAfterCancelling (a.audio, b.audio);
    std::printf ("  %s, %s: %d channels; what's left cancelling: %g; loudest %.3f; %d MIDI out both ways\n", d.pluginFormatName.toRawUTF8(), what,
                 a.audio.getNumChannels(), left, a.audio.getMagnitude (0, a.audio.getNumSamples()), (int) a.midi.size());
    CHECK_EQ (left, 0.0);
    CHECK (a.audio.getMagnitude (0, a.audio.getNumSamples()) > 0.01f);   // it played something
    CHECK (a.midi == b.midi);
    CHECK (! a.midi.empty());
    CHECK_EQ (juce->getLatencySamples(), own->getLatencySamples());
}
} // namespace

TEST ("own hosting: the test plug-in is built, and JUCE's hosting plays it as it says")
{
  for (const auto& d : testPlugins())
  {
    std::printf ("  %s (%s)\n", d.name.toRawUTF8(), d.fileOrIdentifier.toRawUTF8());
    CHECK_EQ (d.name, String ("Kalibre Test Plugin"));
    auto p = byJuce (d);
    CHECK (p != nullptr);
    if (p == nullptr) continue;
    CHECK_EQ (p->getParameters().size() >= 4, true);
    CHECK_EQ (p->getParameters()[1]->getName (64), String ("Mode"));
    const auto played = play (*p);
    CHECK (played.audio.getMagnitude (0, played.audio.getNumSamples()) > 0.01f);
    CHECK (! played.midi.empty());
    if (! played.midi.empty()) CHECK_EQ (std::get<2> (played.midi[0]), 60 + 12);   // an octave up
  }
}

TEST ("own hosting: sound, notes, MIDI out, controllers, knobs moved and the song's position null against JUCE's hosting")
{
    for (const auto& d : testPlugins()) nullsBothWays (d, "as it comes");
}

TEST ("own hosting: latency, a sidechain and a second output null against JUCE's hosting")
{
  for (const auto& d : testPlugins())
  {
    nullsBothWays (d, "300 samples late", [] (AudioPluginInstance& p) { p.getParameters()[3]->setValue (1.0f); });
    nullsBothWays (d, "its sidechain on", [] (AudioPluginInstance& p)
    {
        auto l = p.getBusesLayout();
        l.inputBuses.getReference (1) = AudioChannelSet::stereo();
        CHECK (p.setBusesLayout (l));
    });
    nullsBothWays (d, "its second output on", [] (AudioPluginInstance& p)
    {
        auto l = p.getBusesLayout();
        l.outputBuses.getReference (1) = AudioChannelSet::stereo();
        CHECK (p.setBusesLayout (l));
    });
  }
}

TEST ("own hosting: parameters, their words, programs and buses are as JUCE's hosting gives them")
{
  for (const auto& d : testPlugins())
  {
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    if (juce == nullptr || own == nullptr) { CHECK (false); continue; }
    std::printf ("  %s: %d parameters, %d programs\n", d.pluginFormatName.toRawUTF8(), own->getParameters().size(), own->getNumPrograms());
    auto& a = juce->getParameters();
    auto& b = own->getParameters();
    CHECK_EQ (a.size(), b.size());
    for (int i = 0; i < jmin (a.size(), b.size()); ++i)
    {
        auto* x = dynamic_cast<HostedAudioProcessorParameter*> (a[i]);
        auto* y = dynamic_cast<HostedAudioProcessorParameter*> (b[i]);
        CHECK_EQ (a[i]->getName (64), b[i]->getName (64));
        CHECK_EQ (a[i]->getNumSteps(), b[i]->getNumSteps());
        CHECK_EQ (a[i]->isDiscrete(), b[i]->isDiscrete());
        CHECK_EQ (a[i]->isAutomatable(), b[i]->isAutomatable());
        CHECK_EQ (a[i]->getDefaultValue(), b[i]->getDefaultValue());
        CHECK_EQ (a[i]->getValue(), b[i]->getValue());
        for (float v : { 0.0f, 0.37f, 1.0f }) CHECK_EQ (a[i]->getText (v, 64), b[i]->getText (v, 64));
        if (x != nullptr && y != nullptr) CHECK_EQ (x->getParameterID(), y->getParameterID());
    }
    CHECK_EQ (juce->getNumPrograms(), own->getNumPrograms());
    for (int i = 0; i < juce->getNumPrograms(); ++i) CHECK_EQ (juce->getProgramName (i), own->getProgramName (i));
    for (const bool in : { true, false })
    {
        CHECK_EQ (juce->getBusCount (in), own->getBusCount (in));
        for (int i = 0; i < jmin (juce->getBusCount (in), own->getBusCount (in)); ++i)
        {
            CHECK_EQ (juce->getBus (in, i)->getName(), own->getBus (in, i)->getName());
            CHECK (juce->getBus (in, i)->getCurrentLayout() == own->getBus (in, i)->getCurrentLayout());
        }
    }
    CHECK_EQ (juce->acceptsMidi(), own->acceptsMidi());
    CHECK_EQ (juce->producesMidi(), own->producesMidi());
    // A program chosen: the same knobs, and the same sound.
    CHECK ((juce->getBypassParameter() != nullptr) == (own->getBypassParameter() != nullptr));
    const auto groups = groupsOf (juce->getParameterTree());
    CHECK_EQ (groupsOf (own->getParameterTree()), groups);
    CHECK (groups.contains ("[Tone]"));
    nullsBothWays (d, "program Loud", [] (AudioPluginInstance& p) { p.setCurrentProgram (2); });
  }
}

TEST ("own hosting: a knob the plug-in turns itself reaches Kalibre as through JUCE's hosting")
{
  for (const auto& d : testPlugins())
  {
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    if (juce == nullptr || own == nullptr) { CHECK (false); continue; }
    struct Heard : AudioProcessorListener
    {
        int index = -1;
        std::vector<float> values;
        void audioProcessorParameterChanged (AudioProcessor*, int i, float v) override { if (i == index) values.push_back (v); }
        void audioProcessorChanged (AudioProcessor*, const ChangeDetails&) override {}
    };
    auto widthOf = [] (AudioPluginInstance& p)
    {
        for (auto* q : p.getParameters()) if (q->getName (64) == "Width") return q->getParameterIndex();
        return -1;
    };
    Heard a, b;
    a.index = widthOf (*juce);
    b.index = widthOf (*own);
    CHECK (a.index >= 0 && a.index == b.index);
    if (a.index < 0) continue;
    juce->addListener (&a);
    own->addListener (&b);
    for (auto* p : { juce.get(), own.get() })
    {
        p->prepareToPlay (rate, block);
        AudioBuffer<float> buffer (jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), block);
        for (int k = 0; k < 4; ++k)
        {
            buffer.clear();
            MidiBuffer midi;
            if (k == 1) midi.addEvent (MidiMessage::noteOn (1, 127, (uint8) 100), 10);
            p->processBlock (buffer, midi);
        }
    }
    MessageManager::getInstance()->runDispatchLoopUntil (200);
    const float wa = juce->getParameters()[a.index]->getValue(), wb = own->getParameters()[b.index]->getValue();
    std::printf ("  %s: Width now %.4f and %.4f; Kalibre told %d and %d times\n", d.pluginFormatName.toRawUTF8(), wa, wb, (int) a.values.size(), (int) b.values.size());
    CHECK_EQ (wb, wa);
    CHECK (std::abs (wa - 100.0f / 127.0f) < 0.01f);   // an AU passes it rounded (both hostings)
    CHECK (! b.values.empty());
    CHECK (! b.values.empty() && ! a.values.empty() && b.values.back() == a.values.back());
    juce->removeListener (&a);
    own->removeListener (&b);
    juce->releaseResources();
    own->releaseResources();
  }
}

TEST ("own hosting: a state kept by either hosting opens in the other, the same")
{
  for (const auto& d : testPlugins())
  {
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    if (juce == nullptr || own == nullptr) { CHECK (false); continue; }
    auto turn = [] (AudioPluginInstance& p)
    {
        p.getParameters()[0]->setValue (0.61f);
        p.getParameters()[1]->setValue (0.5f);
        p.getParameters()[3]->setValue (0.5f);
    };
    turn (*juce);
    turn (*own);
    MemoryBlock fromJuce, fromOwn;
    juce->getStateInformation (fromJuce);
    own->getStateInformation (fromOwn);
    std::printf ("  %s states: %d bytes kept by JUCE's hosting, %d by Kalibre's\n", d.pluginFormatName.toRawUTF8(), (int) fromJuce.getSize(), (int) fromOwn.getSize());
    CHECK (fromJuce == fromOwn);   // the same bytes: a song saved either way is the same file

    // Each opened in a fresh one of the other: its knobs as kept, and the same sound.
    auto ownFresh = byKalibre (d);
    auto juceFresh = byJuce (d);
    if (ownFresh == nullptr || juceFresh == nullptr) { CHECK (false); continue; }
    ownFresh->setStateInformation (fromJuce.getData(), (int) fromJuce.getSize());
    juceFresh->setStateInformation (fromOwn.getData(), (int) fromOwn.getSize());
    for (int i = 0; i < 4; ++i)
    {
        CHECK_EQ (ownFresh->getParameters()[i]->getValue(), juce->getParameters()[i]->getValue());
        CHECK_EQ (juceFresh->getParameters()[i]->getValue(), own->getParameters()[i]->getValue());
    }
    const auto a = play (*juceFresh), b = play (*ownFresh);
    CHECK_EQ (leftAfterCancelling (a.audio, b.audio), 0.0);
    CHECK_EQ (juceFresh->getLatencySamples(), ownFresh->getLatencySamples());
  }
}

namespace
{
// The test plug-in apart, in a helper, opened there by JUCE's hosting and by Kalibre's, played both ways.
void apartNullsAgainstJuce (const PluginDescription& d, std::function<void (std::optional<bool>)> choose)
{
    PluginRef ref;
    ref.format = d.pluginFormatName.toStdString();
    ref.identifier = d.fileOrIdentifier.toStdString();
    ref.name = d.name.toStdString();
    ref.manufacturer = d.manufacturerName.toStdString();
    ref.uid = d.uniqueId;
    if (auto xml = d.createXml()) ref.description = xml->toString().toStdString();

    // This plug-in apart, and slow blocks never cut: this compares sound.
    const auto rule = PluginApart::rule();
    const auto deadline = PluginApart::deadlineMicros.load();
    PluginApart::rule() = [&] (const PluginRef& r) { return r.identifier == ref.identifier; };
    PluginApart::deadlineMicros = 30'000'000;
    PluginManager pm;
    auto make = [&] (bool own)
    {
        choose (own);
        String error;
        testing::Made p = testing::create (pm, ref, rate, block, error);
        if (p == nullptr) std::printf ("    apart, %s hosting: %s\n", own ? "Kalibre's" : "JUCE's", error.toRawUTF8());
        return p;
    };
    auto byJuceApart = make (false);
    auto ownApart = make (true);
    choose ({});   // back to the default

    auto* a = kfOf<PluginApart> (byJuceApart.get());
    auto* b = kfOf<PluginApart> (ownApart.get());
    CHECK (a != nullptr && b != nullptr);
    if (a != nullptr && b != nullptr)
    {
        CHECK (! a->hostedByKalibre());   // each helper opened it as it was told
        CHECK (b->hostedByKalibre());
        for (auto setUp : std::vector<std::function<void (AudioPluginInstance&)>> {
                 {}, [] (AudioPluginInstance& p)
                 {
                     // Latency by its name: an AU lists its knobs in an order of its own.
                     for (auto* q : p.getParameters()) if (q->getName (64) == "Latency") q->setValue (1.0f);
                     p.setCurrentProgram (1);
                 } })
        {
            const auto x = play (*byJuceApart, setUp), y = play (*ownApart, setUp);
            MessageManager::getInstance()->runDispatchLoopUntil (100);   // a latency the plug-in changed, passed on
            const double left = leftAfterCancelling (x.audio, y.audio);
            std::printf ("  apart: what's left cancelling: %g; loudest %.3f; %d MIDI out both ways; latency %d and %d\n", left,
                         x.audio.getMagnitude (0, x.audio.getNumSamples()), (int) x.midi.size(), byJuceApart->getLatencySamples(), ownApart->getLatencySamples());
            CHECK_EQ (left, 0.0);
            CHECK (x.audio.getMagnitude (0, x.audio.getNumSamples()) > 0.01f);
            CHECK (x.midi == y.midi);
            // The test AU's latency, changed once it's going, reaches JUCE's hosting in a helper only
            // when the helper's messages next wake by themselves (the Mac's notice waits for that,
            // up to a second); Kalibre's hears it at once (0199, layer 4), as for a VST3.
            if (d.pluginFormatName == "VST3" || ! setUp) CHECK_EQ (byJuceApart->getLatencySamples(), ownApart->getLatencySamples());
            if (setUp) CHECK_EQ (ownApart->getLatencySamples(), 300);
        }
        MemoryBlock sa, sb;
        byJuceApart->getStateInformation (sa);
        ownApart->getStateInformation (sb);
        CHECK (sa == sb);
    }
    byJuceApart.reset();
    ownApart.reset();
    PluginApart::rule() = rule;
    PluginApart::deadlineMicros = deadline;
}
} // namespace

TEST ("own hosting, VST3: apart, in its helper, Kalibre's hosting nulls against JUCE's")
{
    apartNullsAgainstJuce (testVst3(), [] (std::optional<bool> own) { vst3::choose (own); });
}

#if KF_MAC
// The test AU is made known to the test program's helpers too (TestAppMain.cpp), as an
// installed one is to every program.
TEST ("own hosting, AU: apart, in its helper, Kalibre's hosting nulls against JUCE's")
{
    const auto d = testAu();
    CHECK (d.fileOrIdentifier.isNotEmpty());
    if (d.fileOrIdentifier.isNotEmpty()) apartNullsAgainstJuce (d, [] (std::optional<bool> own) { au::choose (own); });
}

TEST ("own hosting (0199, layer 4): a latency the plug-in changes while it plays reaches Kalibre, in its helper or not, by either hosting, VST3 and AU; by Kalibre's at once")
{
    for (const auto& d : testPlugins())
    {
        PluginRef ref;
        ref.format = d.pluginFormatName.toStdString();
        ref.identifier = d.fileOrIdentifier.toStdString();
        ref.name = d.name.toStdString();
        ref.manufacturer = d.manufacturerName.toStdString();
        ref.uid = d.uniqueId;
        if (auto xml = d.createXml()) ref.description = xml->toString().toStdString();
        const auto rule = PluginApart::rule();
        const auto deadline = PluginApart::deadlineMicros.load();
        for (const bool apart : { false, true })
            for (const bool own : { false, true })
            {
                PluginApart::rule() = [&] (const PluginRef& r) { return apart && r.identifier == ref.identifier; };
                PluginApart::deadlineMicros = 30'000'000;
                if (d.pluginFormatName == "AudioUnit") au::choose (own); else vst3::choose (own);
                PluginManager pm;
                String error;
                testing::Made p = testing::create (pm, ref, rate, block, error);
                CHECK (p != nullptr);
                if (p == nullptr) { std::printf ("    %s\n", error.toRawUTF8()); continue; }
                CHECK_EQ (kfOf<PluginApart> (p.get()) != nullptr, apart);
                p->prepareToPlay (rate, block);
                CHECK_EQ (p->getLatencySamples(), 0);
                // Playing, as Kalibre's graph does while the sound card runs, the latency
                // turned to 300 samples; the plug-in tells it later, through its messages.
                AudioBuffer<float> b (jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), block);
                MidiBuffer m;
                for (auto* q : p->getParameters()) if (q->getName (64) == "Latency") q->setValue (1.0f);
                int blocks = 0;
                const auto t0 = Time::getMillisecondCounterHiRes();
                for (; blocks < 300 && p->getLatencySamples() != 300; ++blocks)
                {
                    b.clear();
                    p->processBlock (b, m);
                    MessageManager::getInstance()->runDispatchLoopUntil (10);
                }
                std::printf ("  %s, %s, %s hosting: latency %d after %d blocks, %.0f ms\n", d.pluginFormatName.toRawUTF8(), apart ? "apart" : "in Kalibre",
                             own ? "Kalibre's" : "JUCE's", p->getLatencySamples(), blocks, Time::getMillisecondCounterHiRes() - t0);
                CHECK_EQ (p->getLatencySamples(), 300);
                // Kalibre's hosting hears it within a few blocks. JUCE's hears an Audio Unit's
                // through the Mac's notice, which waits until the message thread wakes by
                // itself: a second in a helper, whose loop has nothing else to wake it.
                if (own || d.pluginFormatName != "AudioUnit" || ! apart) CHECK (blocks <= 25);
                p->releaseResources();
            }
        au::choose ({});   // back to the default
        vst3::choose ({});
        PluginApart::rule() = rule;
        PluginApart::deadlineMicros = deadline;
    }
}
#endif

namespace
{
bool waitUntil (std::function<bool()> done, int ms = 5000)
{
    for (int waited = 0; waited < ms && ! done(); waited += 10)
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    return done();
}

// How many pixels differ, the two pictures the same size (else all of them).
int differing (const Image& a, const Image& b)
{
    if (! a.isValid() || ! b.isValid() || a.getBounds() != b.getBounds()) return 1 << 30;
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (a.getPixelAt (x, y) != b.getPixelAt (x, y)) ++n;
    return n;
}

// Pixels more than `shades` of 255 apart in any channel, as the drawing tests measure.
int differingBeyond (const Image& a, const Image& b, int shades)
{
    if (! a.isValid() || ! b.isValid() || a.getBounds() != b.getBounds()) return 1 << 30;
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
            if (std::abs ((int) p.getRed() - (int) q.getRed()) > shades || std::abs ((int) p.getGreen() - (int) q.getGreen()) > shades
                || std::abs ((int) p.getBlue() - (int) q.getBlue()) > shades || std::abs ((int) p.getAlpha() - (int) q.getAlpha()) > shades) ++n;
        }
    return n;
}

struct Backdrop : Component
{
    Backdrop (int x, int y, Component& shown)
    {
        setOpaque (true);
        // Room for it made bigger: a picture is cut to the window it's in.
        setBounds (x, y, shown.getWidth() + 140, shown.getHeight() + 140);
        addToDesktop (0);
        setVisible (true);
        addAndMakeVisible (shown);
        shown.setTopLeftPosition (20, 20);
    }
    void paint (Graphics& g) override { g.fillAll (Colours::darkslategrey); }
};
} // namespace

TEST ("own hosting: its own window is as JUCE's hosting shows it: its size, resizing and picture")
{
  for (const auto& d : testPlugins())
  {
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    if (juce == nullptr || own == nullptr) { CHECK (false); continue; }
    CHECK (testing::hasWindow (*juce));
    CHECK (testing::hasWindow (*own));
    testing::Shown a (testing::openWindow (*juce)), b (testing::openRaw (*own));
    CHECK (! testing::generic (b.get()));   // its own window, not a stand-in panel
    std::printf ("  %s, JUCE's: %dx%d%s; Kalibre's: %dx%d%s\n", d.pluginFormatName.toRawUTF8(), a->getWidth(), a->getHeight(), a.isResizable() ? ", resizable" : "",
                 b->getWidth(), b->getHeight(), b.isResizable() ? ", resizable" : "");
    CHECK_EQ (b->getWidth(), a->getWidth());
    CHECK_EQ (b->getHeight(), a->getHeight());
    CHECK (b.isResizable() == a.isResizable());
    {
        Backdrop wa (120, 140, *a), wb (120 + a->getWidth() + 180, 140, *b);
        const auto picturesOf = [&] { return std::pair (juceImageOf (pictures::grabNative (*a)), juceImageOf (pictures::grabNative (*b))); };
        CHECK (waitUntil ([&] { auto [x, y] = picturesOf(); return x.isValid() && ! pictures::looksBlank (x) && differing (x, y) == 0; }));
        // KALIBRE_OWN_PICTURES=<folder> keeps the pictures compared (CI keeps Linux's and Windows').
        const auto keep = [&] (const Image& juceOne, const Image& ownOne, const String& when)
        {
            if (auto folder = SystemStats::getEnvironmentVariable ("KALIBRE_OWN_PICTURES", {}); folder.isNotEmpty())
                for (auto [img, name] : { std::pair (juceOne, "juce"), std::pair (ownOne, "own") })
                    if (img.isValid())
                        if (auto out = File (folder).getChildFile (d.pluginFormatName + " " + name + when + ".png").createOutputStream())
                            PNGImageFormat().writeImageToStream (img, *out);
        };
        auto [x, y] = picturesOf();
        keep (x, y, {});
        std::printf ("  pictures: %dx%d and %dx%d, %d pixels differ\n", x.getWidth(), x.getHeight(), y.getWidth(), y.getHeight(), differing (x, y));
        CHECK (! pictures::looksBlank (y));

        const float pixels = (float) x.getWidth() / (float) a->getWidth();   // 2 on a Retina screen
        // Made bigger, both take what the plug-in allows, and draw the same again.
        a->setSize (a->getWidth() + 61, a->getHeight() + 37);
        b->setSize (b->getWidth() + 61, b->getHeight() + 37);
        CHECK_EQ (b->getWidth(), a->getWidth());
        CHECK_EQ (b->getHeight(), a->getHeight());
        CHECK (waitUntil ([&] { auto [p, q] = picturesOf(); return p.getWidth() == roundToInt ((float) a->getWidth() * pixels) && differing (p, q) == 0; }));
        {
            auto [p, q] = picturesOf();
            std::printf ("  made bigger: %dx%d and %dx%d, %d pixels differ\n", p.getWidth(), p.getHeight(), q.getWidth(), q.getHeight(), differing (p, q));
            keep (p, q, " bigger");
        }
        wa.removeChildComponent (a.get());
        wb.removeChildComponent (b.get());
    }
    a.reset();
    b.reset();
    CHECK (testing::activeWindow (*juce) == nullptr && testing::activeWindow (*own) == nullptr);
    // Opened again: a plug-in told its window went gives a new one.
    testing::Shown again (testing::openWindow (*own));
    CHECK (! testing::generic (again.get()));
  }
}

namespace
{
// The test VST3 opened in a helper, by Kalibre's hosting or JUCE's, its window
// shown, and the helper's picture of it once it's drawn (an X11 window on
// Linux is mapped and painted a while after it's shown: up to 5 s given).
// Whether a picture shows the test plug-in itself (its orange edge, its blue
// middle) and not something else that was on the screen where it was taken:
// under CI's Xvfb, where a helper's picture comes from the screen, JUCE's once
// "showed" a file browser left open there (12 December), and the test took that
// for the plug-in drawn.
bool showsTestPlugin (const Image& img)
{
    if (! img.isValid() || img.getWidth() < 20 || img.getHeight() < 20) return false;
    const auto edge = img.getPixelAt (1, img.getHeight() / 2), middle = img.getPixelAt (img.getWidth() / 2, img.getHeight() / 2);
    return edge.getRed() > edge.getBlue() + 60 && middle.getBlue() > middle.getRed() + 60;
}

Image pictureApart (bool own)
{
    const auto d = testVst3();   // an AU registered only here isn't known in a helper
    PluginRef ref;
    ref.format = "VST3";
    ref.identifier = d.fileOrIdentifier.toStdString();
    ref.name = d.name.toStdString();
    if (auto xml = d.createXml()) ref.description = xml->toString().toStdString();
    const auto rule = PluginApart::rule();
    PluginApart::rule() = [&] (const PluginRef& r) { return r.identifier == ref.identifier; };
    PluginManager pm;
    vst3::choose (own);
    String error;
    testing::Made p = testing::create (pm, ref, rate, block, error);
    vst3::choose ({});   // back to the default
    PluginApart::rule() = rule;
    auto* stand = kfOf<PluginApart> (p.get());
    CHECK (stand != nullptr);
    if (stand == nullptr) { std::printf ("    %s\n", error.toRawUTF8()); return {}; }
    CHECK (stand->hostedByKalibre() == own);
    CHECK (testing::hasWindow (*p));
    testing::Shown shown (testing::openWindow (*p));
    auto* standIn = dynamic_cast<PluginApartEditor*> (shown.panel());   // a view of Kalibre's own, carried (an API move)
    CHECK (standIn != nullptr);
    if (standIn == nullptr) return {};
    CHECK_EQ (shown->getWidth(), 400);
    CHECK_EQ (shown->getHeight(), 300);
    Image img;
    {
        Backdrop window (140, 160, *shown);
        auto& w = stand->windowShared();
        CHECK (waitUntil ([&] { return w.open.load() == 1 && w.shownVisible.load() == 1; }));
        waitUntil ([&] { img = juceImageOf (standIn->picture()); return img.isValid() && ! pictures::looksBlank (img); });
        if (auto folder = SystemStats::getEnvironmentVariable ("KALIBRE_OWN_PICTURES", {}); folder.isNotEmpty() && img.isValid())
            if (auto out = File (folder).getChildFile (String ("VST3 apart ") + (own ? "own" : "juce") + ".png").createOutputStream())
                PNGImageFormat().writeImageToStream (img, *out);
        window.removeChildComponent (shown.get());
    }
    shown.reset();
    return img;
}
} // namespace

TEST ("own hosting, VST3: apart, its own window is shown by its helper with Kalibre's hosting")
{
    // JUCE's hosting in the same helper first, as the control: Kalibre's must do as well.
    const auto byJuceApart = pictureApart (false);
    const auto ownApart = pictureApart (true);
    std::printf ("  the helper's pictures: JUCE's hosting %dx%d%s, Kalibre's %dx%d%s, %d pixels differ, %d more than 8 of 255\n",
                 byJuceApart.getWidth(), byJuceApart.getHeight(), pictures::looksBlank (byJuceApart) ? " (blank)" : "",
                 ownApart.getWidth(), ownApart.getHeight(), pictures::looksBlank (ownApart) ? " (blank)" : "", differing (byJuceApart, ownApart),
                 differingBeyond (byJuceApart, ownApart, 8));
    CHECK (ownApart.isValid());
    // Kalibre's hosting shows what JUCE's does, in the helper too (where what JUCE's shows is
    // the plug-in: on Linux a stray window on Xvfb's screen can be caught instead, either way).
    // No pixel more than 8 of 255 apart: on the Mac the plug-in's own drawing comes out a
    // shade or two different (how its view is attached in the helper), which the
    // musician's rule says not to chase; measured so with their OK, 14 December.
    if (showsTestPlugin (byJuceApart) || showsTestPlugin (ownApart)) CHECK_EQ (differingBeyond (byJuceApart, ownApart, 8), 0);
    // Drawn, where the helper's picture can be taken at all (JUCE's hosting there is the control).
    // On Linux under CI's Xvfb it can't yet, either way: the parity list's "plug-in pictures" row.
    if (showsTestPlugin (byJuceApart)) CHECK (showsTestPlugin (ownApart));
   #if ! KF_LINUX
    CHECK (! pictures::looksBlank (byJuceApart));
    CHECK (showsTestPlugin (byJuceApart));
   #endif
}

#include "UiJuce.h"

TEST ("own hosting, VST3: a plug-in's right-click menu is shown by Kalibre, as JUCE's hosting shows it: its items, a group as a submenu, a tick, a greyed one; the one chosen told to it")
{
  for (const auto& d : testPlugins())
  {
    if (d.pluginFormatName != "VST3") continue;
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    if (juce == nullptr || own == nullptr) { CHECK (false); continue; }
    auto param = [] (AudioPluginInstance& p, const String& name) -> AudioProcessorParameter*
    {
        for (auto* q : p.getParameters()) if (q->getName (64) == name) return q;
        return nullptr;
    };
    // Note 126: the plug-in asks for the host's menu.
    auto ask = [] (AudioPluginInstance& p)
    {
        AudioBuffer<float> buffer (jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()), block);
        buffer.clear();
        MidiBuffer midi;
        midi.addEvent (MidiMessage::noteOn (1, 126, (uint8) 100), 3);
        p.processBlock (buffer, midi);
    };
    for (auto* p : { juce.get(), own.get() }) p->prepareToPlay (rate, block);

    // JUCE's hosting gives one (shown modally there: a menu on screen, let go of at once).
    struct LetGo : Timer
    {
        bool saw = false;
        void timerCallback() override
        {
            if (ModalComponentManager::getInstance()->getNumModalComponents() > 0) { saw = true; PopupMenu::dismissAllActiveMenus(); }
        }
    } letGo;
    letGo.startTimer (50);
    ask (*juce);
    MessageManager::getInstance()->runDispatchLoopUntil (400);
    letGo.stopTimer();
    CHECK (letGo.saw);
    CHECK_EQ (param (*juce, "Brightness")->getValue(), 1.0f);

    // Kalibre's gives one too.
    ask (*own);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    CHECK_EQ (param (*own, "Brightness")->getValue(), 1.0f);
    if (kal::uikf::ownMenus())   // the Mac's own, held by the test program
    {
    // Held, on the Mac: what it holds, laid out as JUCE's lays the plug-in's items out.
    auto* menu = kal::uikf::heldMenu();
    CHECK (menu != nullptr);
    if (menu == nullptr) continue;
    auto describe = [] (const kf::ui::Menu& m)
    {
        std::function<String (const kf::ui::Menu&)> say = [&] (const kf::ui::Menu& x)
        {
            String s;
            for (auto& item : x.items())
            {
                if (item.kind == kf::ui::Menu::Item::Kind::separator) { s << "---|"; continue; }
                s << item.id << " " << kal::toJuce (item.text) << (item.enabled ? "" : " (greyed)") << (item.ticked ? " (ticked)" : "");
                if (item.sub != nullptr) s << " [" << say (*item.sub) << "]";
                s << "|";
            }
            return s;
        };
        return say (m);
    };
    const auto seen = describe (*menu);
    std::printf ("  held: %s\n", seen.toRawUTF8());
    CHECK_EQ (seen, String ("0 Width [2147483647 Half Width|]|---|7 Full Width (ticked)|8 Unavailable (greyed)|"));
    // The ticked one chosen: told to the plug-in (Width all the way up).
    kal::uikf::chooseInHeldMenu (7);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    CHECK_EQ (param (*own, "Width")->getValue(), 1.0f);
    // The one tagged 0, chosen from its submenu: told as 0 (Width half way).
    ask (*own);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    CHECK (kal::uikf::heldMenu() != nullptr);
    kal::uikf::chooseInHeldMenu (0x7fffffff);
    MessageManager::getInstance()->runDispatchLoopUntil (300);
    CHECK_EQ (param (*own, "Width")->getValue(), 0.5f);
    }
    else
    {
    // Elsewhere (and with JUCE's menus) JUCE's menu, built from Kalibre's, is on screen, unless
    // JUCE's let it go at once (it does when the program isn't the one in front): let go of.
    kal::uikf::dismissMenus();
    MessageManager::getInstance()->runDispatchLoopUntil (100);
    }
    for (auto* p : { juce.get(), own.get() }) p->releaseResources();
  }
}

//==============================================================================
// CLAP (0199 layer 4): Kalibre's own hosting from the start (JUCE has none), proved
// with the test CLAP (Tests/Plugin/TestClap.cpp), as it was and once it's Kalibre's
// own processor.
#include "ClapFormat.h"
#include "OwnProcessor.h"
#include "Plugin.h"

namespace
{
testing::Made testClap (juce::PluginDescription* described = nullptr)
{
    const auto found = kal::clap::describe (KALIBRE_TEST_CLAP);   // CLAP's own format (0199 layer 7, piece 5c)
    if (found.size() != 1) return nullptr;
    if (described != nullptr) *described = toJuce (found[0]);
    kf::String error;
    return kal::clap::create (found[0], 48000.0, 256, error);
}

struct Heard : juce::AudioProcessorParameter::Listener
{
    std::vector<float> values;
    int began = 0, ended = 0;
    void parameterValueChanged (int, float v) override { values.push_back (v); }
    void parameterGestureChanged (int, bool starting) override { (starting ? began : ended)++; }
};
} // namespace

TEST ("stage 6 (0199, layer 7): CLAP's own finding walks folders as JUCE's search did: bundles, files deep in, hidden ones and any case, each once, in the same order; the test CLAP described and still there")
{
    // A made-up place, named by CLAP_PATH, as JUCE's search path was made from it.
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Kalibre CLAP search");
    root.deleteRecursively();
    root.getChildFile ("A.clap/Contents/MacOS").createDirectory();
    root.getChildFile ("A.clap/Contents/MacOS/A").replaceWithText ("x");
    root.getChildFile ("sub/deeper").createDirectory();
    root.getChildFile ("sub/B.clap").replaceWithText ("x");
    root.getChildFile ("sub/notes.txt").replaceWithText ("x");
    root.getChildFile ("sub/deeper/D.CLAP").replaceWithText ("x");
    root.getChildFile (".hidden.clap").replaceWithText ("x");
    root.getChildFile ("sub/E.clap.txt").replaceWithText ("x");
    const char* had = std::getenv ("CLAP_PATH");
    const std::string was = had != nullptr ? had : "";
   #if KF_WINDOWS
    _putenv_s ("CLAP_PATH", root.getFullPathName().toRawUTF8());
   #else
    setenv ("CLAP_PATH", root.getFullPathName().toRawUTF8(), 1);
   #endif

    // JUCE's way, as ClapPluginFormat did it: its usual places and CLAP_PATH, those
    // there, each walked with RangedDirectoryIterator for "*.clap", files and folders.
    juce::FileSearchPath path;
   #if KF_MAC
    path.add (juce::File ("~/Library/Audio/Plug-Ins/CLAP"));
    path.add (juce::File ("/Library/Audio/Plug-Ins/CLAP"));
   #elif KF_WINDOWS
    path.add (juce::File::getSpecialLocation (juce::File::globalApplicationsDirectory).getChildFile ("Common Files/CLAP"));
    path.add (juce::File (juce::SystemStats::getEnvironmentVariable ("LOCALAPPDATA", {})).getChildFile ("Programs/Common/CLAP"));
   #else
    path.add (juce::File ("~/.clap"));
    path.add (juce::File ("/usr/lib/clap"));
   #endif
    path.add (root);
    path.removeNonExistentPaths();
    juce::StringArray theirs;
    for (int i = 0; i < path.getNumPaths(); ++i)
        for (const auto& entry : juce::RangedDirectoryIterator (juce::File (path.getRawString (i)), true, "*.clap", juce::File::findFilesAndDirectories))
            if (entry.getFile().hasFileExtension (".clap")) theirs.addIfNotAlreadyThere (entry.getFile().getFullPathName());
    juce::StringArray mine;
    for (auto& f : kal::clap::findFiles()) mine.add (toJuce (f));
    for (int i = 0; i < juce::jmax (theirs.size(), mine.size()); ++i)
        std::printf ("    %s%s\n", theirs[i].toRawUTF8(), theirs[i] == mine[i] ? "" : ("   | Kalibre's: " + mine[i]).toRawUTF8());
    CHECK (theirs == mine);
    int inRoot = 0;
    for (auto& f : mine) inRoot += f.startsWith (root.getFullPathName()) ? 1 : 0;
   #if KF_LINUX
    CHECK_EQ (inRoot, 3);   // A.clap, sub/B.clap, .hidden.clap: JUCE's "*.clap" counts case on Linux, as its files do
   #else
    CHECK_EQ (inRoot, 4);   // A.clap, sub/B.clap, sub/deeper/D.CLAP, .hidden.clap
   #endif
    CHECK (kal::clap::mightBe ("/x/Y.clap"));
    CHECK (! kal::clap::mightBe ("/x/Y.vst3"));

   #if KF_WINDOWS
    _putenv_s ("CLAP_PATH", was.c_str());
   #else
    if (had != nullptr) setenv ("CLAP_PATH", was.c_str(), 1); else unsetenv ("CLAP_PATH");
   #endif
    root.deleteRecursively();

    // The test CLAP, described (as the JUCE format class that went described it; its
    // words are checked in "clap hosting: the test CLAP is found and described").
    const auto described = kal::clap::describe (KALIBRE_TEST_CLAP);
    CHECK_EQ ((int) described.size(), 1);
    if (described.size() != 1) return;
    CHECK (kal::clap::stillExists (described[0]));
    auto gone = described[0];
    gone.fileOrIdentifier = "/nowhere/Gone.clap";
    CHECK (! kal::clap::stillExists (gone));
}

TEST ("stage 6 (0199, layer 7, piece 5c): a CLAP's number in the plug-in list is the one JUCE's String gave its id, letters past ASCII and all")
{
    // JUCE read a C string a byte a letter; ids in the wild are ASCII, but a list keeps
    // whatever number was made, so every byte must count as JUCE counted it.
    const char* ids[] = { "", "a", "com.kalibre.test-clap", "org.surge-synth-team.surge-xt", "com.u-he.Diva",
                          "caf\xc3\xa9.d\xc3\xa9j\xc3\xa0", "\xff\xfe\x80\x7f", "\xe2\x80\x94 dash", "\xf0\x9f\x8e\xb9.piano" };
    int differ = 0;
    for (auto* id : ids)
        if (kal::clap::idNumber (id) != juce::String (id).hashCode())
        {
            std::printf ("  \"%s\": %d, JUCE's %d\n", id, kal::clap::idNumber (id), juce::String (id).hashCode());
            ++differ;
        }
    CHECK_EQ (differ, 0);
}

TEST ("clap hosting: the test CLAP is found and described, its knobs, words, buses, latency and saved settings as it gives them")
{
    juce::PluginDescription d;
    auto p = testClap (&d);
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK_EQ (d.name, juce::String ("Kalibre Test CLAP"));
    CHECK_EQ (d.manufacturerName, juce::String ("Kalibre"));
    CHECK_EQ (d.pluginFormatName, juce::String ("CLAP"));
    CHECK_EQ (d.category, juce::String ("Effect"));
    CHECK_EQ (d.version, juce::String ("1.0.0"));
    CHECK_EQ (d.numInputChannels, 2);
    CHECK_EQ (d.numOutputChannels, 2);
    juce::PluginDescription said;
    p->fillInPluginDescription (said);
    CHECK_EQ (said.createIdentifierString(), d.createIdentifierString());
    CHECK_EQ (p->getName(), juce::String ("Kalibre Test CLAP"));
    CHECK (p->acceptsMidi());
    CHECK (! p->producesMidi());
    // A window on the Mac only (TestClapGuiMac.mm). KF_MAC is defined on the Mac alone.
   #if KF_MAC
    CHECK (testing::hasWindow (*p));
   #else
    CHECK (! testing::hasWindow (*p));
   #endif

    // Its knobs: the hidden one left out; the words its own.
    const auto& params = p->getParameters();
    CHECK_EQ (params.size(), 2);
    if (params.size() != 2) return;
    auto* gain = params[0];
    auto* mode = params[1];
    CHECK_EQ (gain->getName (100), juce::String ("Gain"));
    CHECK_EQ (gain->getName (2), juce::String ("Ga"));
    CHECK_EQ (gain->getValue(), 0.5f);
    CHECK_EQ (gain->getDefaultValue(), 0.5f);
    CHECK_EQ (gain->getText (0.5f, 100), juce::String ("1.00 x"));
    CHECK_EQ (gain->getValueForText ("1.50 x"), 0.75f);
    CHECK (gain->isAutomatable());
    CHECK (! gain->isDiscrete());
    CHECK_EQ (gain->getNumSteps(), juce::AudioProcessor::getDefaultNumParameterSteps());
    CHECK_EQ (mode->getName (100), juce::String ("Mode"));
    CHECK (mode->isDiscrete());
    CHECK (! mode->isBoolean());
    CHECK_EQ (mode->getNumSteps(), 3);
    CHECK_EQ (mode->getText (0.5f, 100), juce::String ("Hard"));
    CHECK_EQ (mode->getText (1.0f, 100), juce::String ("Off"));
    CHECK_EQ (mode->getValueForText ("Off"), 1.0f);
    if (auto* withId = dynamic_cast<juce::HostedAudioProcessorParameter*> (gain)) CHECK_EQ (withId->getParameterID(), juce::String ("1"));

    // Its buses: stereo in and out, and its sidechain offered, off at first.
    CHECK_EQ (p->getBusCount (true), 2);
    CHECK_EQ (p->getBusCount (false), 1);
    if (p->getBusCount (true) == 2)
    {
        CHECK_EQ (p->getBus (true, 1)->getName(), juce::String ("Sidechain"));
        CHECK (! p->getBus (true, 1)->isEnabled());
        CHECK_EQ (p->getBus (true, 1)->getLastEnabledLayout(), juce::AudioChannelSet::stereo());
    }
    CHECK_EQ (p->getTotalNumInputChannels(), 2);
    CHECK_EQ (p->getTotalNumOutputChannels(), 2);
    auto layout = p->getBusesLayout();
    layout.inputBuses.getReference (0) = juce::AudioChannelSet::mono();
    CHECK (! p->checkBusesLayoutSupported (layout));

    // Its latency, once it's going.
    p->prepareToPlay (48000.0, 256);
    CHECK_EQ (p->getLatencySamples(), 32);
    p->releaseResources();

    // Its state: Gain set while it isn't playing reaches it, is saved, and comes back.
    gain->setValue (0.25f);
    mode->setValue (1.0f);
    juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
    juce::MemoryBlock state;
    p->getStateInformation (state);
    CHECK_EQ ((int) state.getSize(), 16);
    if (state.getSize() == 16)
    {
        double kept[2] {};
        std::memcpy (kept, state.getData(), sizeof kept);
        CHECK_EQ (kept[0], 0.5);
        CHECK_EQ (kept[1], 2.0);
    }
    auto again = testClap();
    CHECK (again != nullptr);
    if (again == nullptr) return;
    again->setStateInformation (state.getData(), (int) state.getSize());
    CHECK_EQ (again->getParameters()[0]->getValue(), 0.25f);
    CHECK_EQ (again->getParameters()[1]->getValue(), 1.0f);
}

TEST ("clap hosting: the test CLAP's sound, its sidechain switched on, notes through, and a knob it turns itself told with its gesture")
{
    auto p = testClap();
    CHECK (p != nullptr);
    if (p == nullptr) return;
    auto* gain = p->getParameters()[0];
    Heard heard;
    gain->addListener (&heard);
    p->prepareToPlay (48000.0, 256);

    // Gain 1.5, a note and controller 7 (Gain to 2, from sample 20, by the plug-in itself).
    gain->setValue (0.75f);
    juce::AudioBuffer<float> buffer (2, 256);
    for (int i = 0; i < 256; ++i) { buffer.setSample (0, i, 0.5f); buffer.setSample (1, i, -0.25f); }
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, (juce::uint8) 100), 10);
    midi.addEvent (juce::MidiMessage::controllerEvent (1, 7, 127), 20);
    p->processBlock (buffer, midi);
    CHECK_EQ (buffer.getSample (0, 0), 0.5f * 1.5f);
    CHECK_EQ (buffer.getSample (1, 19), -0.25f * 1.5f);
    CHECK_EQ (buffer.getSample (0, 20), 0.5f * 2.0f);
    CHECK_EQ (buffer.getSample (1, 255), -0.25f * 2.0f);
    int notes = 0;
    for (const auto m : midi)
    {
        const auto msg = m.getMessage();
        CHECK (msg.isNoteOn());
        CHECK_EQ (msg.getNoteNumber(), 61);
        CHECK_EQ (msg.getVelocity(), (juce::uint8) 100);
        CHECK_EQ (m.samplePosition, 10);
        ++notes;
    }
    CHECK_EQ (notes, 1);
    for (int i = 0; i < 20 && heard.ended == 0; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
    CHECK_EQ (heard.began, 1);
    CHECK_EQ (heard.ended, 1);
    CHECK (! heard.values.empty() && heard.values.back() == 1.0f);
    CHECK_EQ (gain->getValue(), 1.0f);

    // The sidechain switched on: half of it added.
    p->releaseResources();
    auto layout = p->getBusesLayout();
    CHECK_EQ (layout.inputBuses.size(), 2);
    if (layout.inputBuses.size() != 2) return;
    layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
    CHECK (p->checkBusesLayoutSupported (layout));
    CHECK (p->setBusesLayout (layout));
    CHECK_EQ (p->getTotalNumInputChannels(), 4);
    p->prepareToPlay (48000.0, 256);
    juce::AudioBuffer<float> four (4, 256);
    for (int i = 0; i < 256; ++i) { four.setSample (0, i, 0.5f); four.setSample (1, i, 0.5f); four.setSample (2, i, 0.2f); four.setSample (3, i, -0.2f); }
    juce::MidiBuffer none;
    p->processBlock (four, none);
    const float left = 0.5f * 2.0f + 0.5f * 0.2f, right = 0.5f * 2.0f + 0.5f * -0.2f;
    CHECK_EQ (four.getSample (0, 100), left);
    CHECK_EQ (four.getSample (1, 100), right);
    p->releaseResources();
    gain->removeListener (&heard);
}

TEST ("clap hosting: a CLAP is Kalibre's own plug-in (kf::plugins::Plugin), held for the graph as the built-in devices are")
{
    auto p = testClap();
    CHECK (p != nullptr);
    if (p == nullptr) return;
    CHECK (kal::kfOf<kf::plugins::Plugin> (p.get()) != nullptr);
}

//==============================================================================
// A plug-in's own window as a view the system embeds (0199 layer 4).
#include "PluginWindow.h"
#include "UiJuce.h"

namespace
{
// What holds a plug-in's window in Kalibre's: how many views the system draws
// (kf::ui::Hosted) there are under `v`, and how many of those are JUCE's part (uikf::Foreign).
void hostedUnder (kf::ui::View& v, int& hosted, int& juce)
{
    if (dynamic_cast<uikf::Foreign*> (&v) != nullptr) ++juce;
    if (dynamic_cast<kf::ui::Hosted*> (&v) != nullptr) ++hosted;
    for (auto* k : v.children()) hostedUnder (*k, hosted, juce);
}

// JUCE's hosting's editor in a window of Kalibre's own, as Kalibre's PluginWindow held it
// until 0199 layer 7, piece 6, step 5d (the tests' own now): JUCE's part (uikf::Foreign) in
// the window's view, at the editor's size, given the window's when it's resizable. (In a
// window of JUCE's own its screen picture differs by a shade: JUCE's windows are sRGB.)
struct JuceEditorHeld final : kf::ui::View
{
    std::unique_ptr<juce::Component> editor;
    std::unique_ptr<uikf::Foreign> part;
    void resized() override
    {
        if (editor == nullptr || part == nullptr) return;
        const auto r = editors::isResizable (*editor) ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                                      : kf::draw::Rect { 0, 0, (float) editor->getWidth(), (float) editor->getHeight() };
        part->setBounds (r);
        if (! editor->isOnDesktop()) editor->setBounds (uikf::toJuce (r));
    }
};
struct JuceEditorWindow final : SettingsWindow
{
    static SettingsWindow::Kind kindOf (juce::Component& e) { SettingsWindow::Kind k; k.resizable = editors::isResizable (e); return k; }
    JuceEditorWindow (const kf::String& title, juce::Component* e)
        : SettingsWindow (title, std::make_unique<JuceEditorHeld>(), e->getWidth(), e->getHeight(), 1, 1, kindOf (*e))
    {
        auto& h = held();
        h.editor.reset (e);
        h.part = std::make_unique<uikf::Foreign> (*e);
        e->setVisible (true);
        h.part->setBounds (kf::draw::Rect { 0, 0, (float) e->getWidth(), (float) e->getHeight() });
        h.add (*h.part);
    }
    ~JuceEditorWindow() override { empty(); }
    JuceEditorHeld& held() { return static_cast<JuceEditorHeld&> (content()); }
    juce::Component* otherContent() { return held().editor.get(); }
    void empty()
    {
        auto& h = held();
        if (h.part == nullptr) return;
        h.remove (*h.part);
        h.part.reset();
        h.editor.reset();
    }
};
} // namespace

TEST ("own hosting (0199, layer 4): a plug-in's own window is a view the system embeds, put straight in Kalibre's window, and drawn as JUCE's hosting's is")
{
  for (const auto& d : testPlugins())
  {
    auto juce = byJuce (d);
    auto own = byKalibre (d);
    if (juce == nullptr || own == nullptr) { CHECK (false); continue; }
    {
        // JUCE's hosting's editor in a JUCE window of the test's own (0199 layer 7, piece 6, step 5d: an API move).
        JuceEditorWindow a ("JUCE's hosting", testing::openRaw (*juce));
        PluginWindow b ("Kalibre's hosting", editors::open (dynamic_cast<OwnProcessor&> (*own).device()), {});
        CHECK_EQ (b.getWidth(), a.getWidth());
        CHECK_EQ (b.getHeight(), a.getHeight());
        a.setTopLeftPosition ({ 120, 140 });
        b.setTopLeftPosition ({ 120 + a.getWidth() + 80, 140 });
        a.setVisible (true);
        b.setVisible (true);
        int hosted = 0, viaJuce = 0;
        hostedUnder (static_cast<SettingsWindow&> (b).content(), hosted, viaJuce);
        std::printf ("  %s: %d views the system draws, %d of them JUCE's part\n", d.pluginFormatName.toRawUTF8(), hosted, viaJuce);
        CHECK_EQ (hosted, 1);
        CHECK_EQ (viaJuce, 0);   // in Kalibre's own window, nothing of JUCE's between
        // Drawn as JUCE's hosting draws it, where Kalibre puts it.
        const auto picturesOf = [&] { return std::pair (juceImageOf (pictures::grab (*a.otherContent())), juceImageOf (pictures::grab (*b.panel()))); };
        CHECK (waitUntil ([&] { auto [x, y] = picturesOf(); return x.isValid() && ! pictures::looksBlank (x) && differing (x, y) == 0; }));
        auto [x, y] = picturesOf();
        std::printf ("  pictures: %dx%d and %dx%d, %d pixels differ\n", x.getWidth(), x.getHeight(), y.getWidth(), y.getHeight(), differing (x, y));
        CHECK (! pictures::looksBlank (y));
        // Made bigger by its window: the plug-in takes what it allows, as through JUCE's hosting, and draws the same.
        a.setSize (a.getWidth() + 61, a.getHeight() + 37);
        b.setSize (b.getWidth() + 61, b.getHeight() + 37);
        CHECK (waitUntil ([&] { return a.otherContent()->getWidth() == b.panel()->getWidth()
                                       && a.otherContent()->getHeight() == b.panel()->getHeight(); }));
        CHECK (waitUntil ([&] { auto [p, q] = picturesOf(); return p.isValid() && ! pictures::looksBlank (p) && differing (p, q) == 0; }));
        {
            auto [p, q] = picturesOf();
            std::printf ("  made bigger: %dx%d and %dx%d, %d pixels differ\n", p.getWidth(), p.getHeight(), q.getWidth(), q.getHeight(), differing (p, q));
        }
        a.empty();
        b.empty();
    }
    CHECK (testing::activeWindow (*juce) == nullptr && testing::activeWindow (*own) == nullptr);
  }
}

#if KF_MAC
TEST ("clap hosting (0199, layer 4): the test CLAP's window is a view the system embeds, put straight in Kalibre's window; its own resize followed, Kalibre's passed on")
{
    auto p = testClap();
    if (p == nullptr) { CHECK (false); return; }
    CHECK (testing::hasWindow (*p));
    {
        PluginWindow w ("CLAP", editors::open (dynamic_cast<OwnProcessor&> (*p).device()), {});
        CHECK (! testing::generic (w.panel()));   // its own window
        w.setTopLeftPosition ({ 140, 160 });
        w.setVisible (true);
        int hosted = 0, viaJuce = 0;
        hostedUnder (static_cast<SettingsWindow&> (w).content(), hosted, viaJuce);
        CHECK_EQ (hosted, 1);
        CHECK_EQ (viaJuce, 0);
        auto* shown = w.panel();
        // It asked to be 340 by 220 when it was first shown: the window follows.
        CHECK (waitUntil ([&] { return shown->getWidth() == 340 && shown->getHeight() == 220 && w.getWidth() == 340 && w.getHeight() == 220; }));
        std::printf ("  its own size: %dx%d, the window %dx%d\n", shown->getWidth(), shown->getHeight(), w.getWidth(), w.getHeight());
        Image img;
        CHECK (waitUntil ([&] { img = juceImageOf (pictures::grab (*shown)); return showsTestPlugin (img); }));
        const float pixels = (float) img.getWidth() / 340.0f;
        std::printf ("  its picture: %dx%d\n", img.getWidth(), img.getHeight());
        CHECK_EQ (img.getHeight(), roundToInt (220 * pixels));
        // Made bigger by its window: passed on, and the plug-in draws that big.
        w.setSize (420, 300);
        CHECK (waitUntil ([&] { return shown->getWidth() == 420 && shown->getHeight() == 300; }));
        CHECK (waitUntil ([&] { img = juceImageOf (pictures::grab (*shown)); return showsTestPlugin (img) && img.getWidth() == roundToInt (420 * pixels)
                                                                      && img.getPixelAt (img.getWidth() - 20, img.getHeight() - 20).getBlue() > 100; }));
        std::printf ("  made bigger: %dx%d\n", img.getWidth(), img.getHeight());
        // Smaller than it allows: it stays as small as it can be (200 by 100).
        w.setSize (120, 60);
        CHECK (waitUntil ([&] { img = juceImageOf (pictures::grab (*shown)); return showsTestPlugin (img) && img.getWidth() == roundToInt (200 * pixels); }));
        w.empty();
    }
    CHECK (testing::activeWindow (*p) == nullptr);
}

#endif

TEST ("stage 6 (0199, layer 7): VST3 and Audio Unit plug-ins open in Kalibre's own hosting; KALIBRE_JUCE_HOSTING=on no longer brings JUCE's back, only a test asking for it does")
{
    const char* had = std::getenv ("KALIBRE_JUCE_HOSTING");
    const std::string was = had != nullptr ? had : "";
    auto setSwitch = [] (const char* value)
    {
       #if KF_WINDOWS
        _putenv_s ("KALIBRE_JUCE_HOSTING", value != nullptr ? value : "");
       #else
        if (value != nullptr) setenv ("KALIBRE_JUCE_HOSTING", value, 1); else unsetenv ("KALIBRE_JUCE_HOSTING");
       #endif
    };
    const auto rule = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return false; };
    // By default; with the old switch set; and with a test asking for JUCE's (the
    // tests' own JUCE hosting, which is how the comparisons get it now).
    for (const int way : { 0, 1, 2 })
    {
        const bool juceAsked = way == 2;
        setSwitch (way == 1 ? "on" : nullptr);
        vst3::choose (juceAsked ? std::optional<bool> (false) : std::nullopt);
        au::choose (juceAsked ? std::optional<bool> (false) : std::nullopt);
        for (const auto& d : testPlugins())
        {
            if (d.fileOrIdentifier.isEmpty()) continue;
            PluginRef ref;
            ref.format = d.pluginFormatName.toStdString();
            ref.identifier = d.fileOrIdentifier.toStdString();
            ref.name = d.name.toStdString();
            if (auto xml = d.createXml()) ref.description = xml->toString().toStdString();
            PluginManager pm;
            String error;
            testing::Made p = testing::create (pm, ref, rate, block, error);
            CHECK (p != nullptr);
            if (p == nullptr) continue;
            const bool own = d.pluginFormatName == "VST3" ? vst3::isOwn (*p) : au::isOwn (*p);
            std::printf ("  %s, %s: %s hosting\n", d.pluginFormatName.toRawUTF8(), way == 0 ? "by default" : way == 1 ? "KALIBRE_JUCE_HOSTING=on" : "a test asking for JUCE's", own ? "Kalibre's" : "JUCE's");
            CHECK (own == ! juceAsked);
        }
    }
    vst3::choose ({});
    au::choose ({});
    setSwitch (had != nullptr ? was.c_str() : nullptr);
    PluginApart::rule() = rule;
}

#if KF_MAC
TEST ("own hosting (0199, layer 4): Apple's own Audio Units, real plug-ins on every Mac, are the same by both hostings: their knobs, their state, and their sound to silence")
{
    // Left out: AUNetSend (sends over the network), AURoundTripAAC and AUSoundIsolation
    // (an encoder's and a learned model's own timing: not the same twice by either).
    const char* codes[] = { "bpas", "dcmp", "dely", "dist", "filt", "greq", "hpas", "hshf", "lmtr", "lpas", "lshf",
                            "mcmp", "mrev", "nbeq", "nutp", "pmeq", "rogr", "rvb2", "sdly", "tmpt" };
    for (const char* code : codes)
    {
        const auto id = String ("AudioUnit:Effects/aufx,") + code + ",appl";
        const auto found = kal::au::describe (kal::own (id));
        CHECK (! found.empty());
        if (found.empty()) continue;
        const auto d = kal::toJuce (found.front());
        auto a = byJuce (d);
        auto b = byKalibre (d);
        CHECK (a != nullptr && b != nullptr);
        if (a == nullptr || b == nullptr) continue;
        // Their knobs: the same names, values and words.
        auto& pa = a->getParameters();
        auto& pb = b->getParameters();
        CHECK_EQ (pa.size(), pb.size());
        int knobsApart = 0;
        for (int i = 0; i < jmin (pa.size(), pb.size()); ++i)
            if (pa[i]->getName (64) != pb[i]->getName (64) || pa[i]->getValue() != pb[i]->getValue() || pa[i]->getText (pa[i]->getValue(), 64) != pb[i]->getText (pb[i]->getValue(), 64))
                ++knobsApart;
        CHECK_EQ (knobsApart, 0);
        // A second and a half of sound: a tone and seeded noise, the first knob moved half way through.
        auto playIt = [] (AudioPluginInstance& p)
        {
            p.prepareToPlay (rate, block);
            const int channels = jmax (p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
            const int blocks = (int) (1.5 * rate / block);
            AudioBuffer<float> out (channels, blocks * block), b (channels, block);
            Random noise (3);
            for (int k = 0; k < blocks; ++k)
            {
                b.clear();
                for (int i = 0; i < block; ++i)
                {
                    const float s = 0.3f * (float) std::sin ((k * block + i) * 0.03) + 0.1f * (noise.nextFloat() - 0.5f);
                    for (int ch = 0; ch < jmin (2, p.getTotalNumInputChannels()); ++ch) b.setSample (ch, i, s);
                }
                if (k == blocks / 2 && ! p.getParameters().isEmpty()) p.getParameters()[0]->setValue (0.7f);
                MidiBuffer midi;
                p.processBlock (b, midi);
                for (int ch = 0; ch < channels; ++ch) out.copyFrom (ch, k * block, b, ch, 0, block);
            }
            p.releaseResources();
            return out;
        };
        const auto sa = playIt (*a);
        const auto sb = playIt (*b);
        const double left = leftAfterCancelling (sa, sb);
        // Their state after: the same bytes.
        MemoryBlock ma, mb;
        a->getStateInformation (ma);
        b->getStateInformation (mb);
        std::printf ("  %-22s %3d knobs, %s apart; left after cancelling %g, loudest %.3f; state %s\n", d.name.toRawUTF8(), pa.size(),
                     knobsApart == 0 ? "none" : String (knobsApart).toRawUTF8(), left, sa.getMagnitude (0, sa.getNumSamples()), ma == mb ? "the same" : "differs");
        CHECK_EQ (left, 0.0);
        CHECK (ma == mb);
    }
}
#endif

//==============================================================================
// What the UAT of 16 December found (docs/uat/2026-12-16): Kalibre crashed as it
// quit with Pro-Q 4 (a CLAP) in the rack, the Mac emptying its pool of objects to
// let go of after Pro-Q's file had been unloaded with its last plug-in.
#if KF_WINDOWS
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

TEST ("clap hosting (UAT 16 December): a CLAP's file stays loaded once its last plug-in has gone, as a VST3's does, so nothing of it the system still holds outlives its code (Kalibre crashed quitting with Pro-Q 4 in the rack)")
{
    {
        auto p = testClap();
        CHECK (p != nullptr);
        if (p == nullptr) return;
    }
    kf::File binary (KALIBRE_TEST_CLAP);
    if (binary.isDirectory())
    {
        const auto files = binary.getChildFile ("Contents/MacOS").findChildFiles (kf::File::findFiles, false);
        if (! files.empty()) binary = files.front();
    }
   #if KF_WINDOWS
    CHECK (GetModuleHandleW (juce::String::fromUTF8 (binary.getFullPathName().toRawUTF8()).toWideCharPointer()) != nullptr);
   #else
    void* still = dlopen (binary.getFullPathName().toRawUTF8(), RTLD_LAZY | RTLD_NOLOAD);
    CHECK (still != nullptr);
    if (still != nullptr) dlclose (still);   // NOLOAD's own hold given back
   #endif
}
