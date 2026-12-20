// Instant Virtual Instrument as Kalibre's own copy (stage 6, decision 0199,
// layer 4), held to the original (KallumS/Instant-Virtual-Instrument). While
// JUCE is still here the tests build the original and compare the two live, as
// they always did: on the Mac to the last bit; elsewhere Kalibre's FFT is
// within a ten-thousandth of JUCE's, not the same bits, so the sound is held
// close instead. The original's answers are kept as they're asked, a line each,
// a file per system in Tests/App/References/ivi/ (0199 layer 7, piece 8, step
// d), so once JUCE has gone Kalibre's copy is held to them: words and whole
// numbers the same, sound and analyses held within the same part of the
// loudest as before, and on the Mac the same to the last bit too, where the
// original's every sample is kept (as a fingerprint) for this kind of build.
#include "Answers.h"
#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Files.h"
#include "Maths.h"
#include "MidiBuffer.h"
#include "MidiMessage.h"
#include "Text.h"
#include "XmlElement.h"

#include "DeviceInstance.h"
#include "Ivi/DemoSource.h"             // Kalibre's own copy (Source/Engine/Ivi)
#include "Ivi/MultisampleExporter.h"
#include "Ivi/SpectralAnalyzer.h"
#include "Ivi/SynthEngine.h"
#include "Ivi/IviProcessor.h"

#if KALIBRE_TESTS_ASK_JUCE
 #include "Core/DemoSource.h"            // the original's (ThirdParty/InstantVirtualInstrument/Source)
 #include "Core/MultisampleExporter.h"
 #include "Core/SpectralAnalyzer.h"
 #include "Core/SynthEngine.h"
 #include "Plugin/PluginProcessor.h"
 #include "HostedProcessor.h"
 // What's the original's, asked only while JUCE is here.
 #define ORIGINAL(...) __VA_ARGS__
#else
 #define ORIGINAL(...)
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
namespace refs = kal::testing::references;
namespace own = kal::ivi;
#if KALIBRE_TESTS_ASK_JUCE
namespace was = ::ivi;
#endif

using refs::exact;
using refs::text;
using refs::number;
using refs::Summary;
#if KALIBRE_TESTS_ASK_JUCE
std::string text (const juce::String& s) { return s.toStdString(); }
#endif

// Instant Virtual Instrument's original's answers, kept in Tests/App/References/ivi/.
struct Original : refs::Answers
{
    explicit Original (const char* part) : Answers (kf::String ("ivi/") + part, "the original's") {}
};

std::vector<float> samplesOf (const kf::audio::Buffer<float>& b)
{
    std::vector<float> v;
    for (int c = 0; c < b.getNumChannels(); ++c) v.insert (v.end(), b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    return v;
}
#if KALIBRE_TESTS_ASK_JUCE
std::vector<float> samplesOf (const juce::AudioBuffer<float>& b)
{
    std::vector<float> v;
    for (int c = 0; c < b.getNumChannels(); ++c) v.insert (v.end(), b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    return v;
}
juce::AudioBuffer<float> toJuce (const kf::audio::Buffer<float>& b)
{
    juce::AudioBuffer<float> o (b.getNumChannels(), b.getNumSamples());
    for (int c = 0; c < b.getNumChannels(); ++c) o.copyFrom (c, 0, b.getReadPointer (c), b.getNumSamples());
    return o;
}
juce::MidiBuffer toJuce (const kf::midi::Buffer& m)
{
    juce::MidiBuffer j;
    for (const auto e : m) j.addEvent (e.data, e.numBytes, e.samplePosition);
    return j;
}
#endif

// Every number of an analysis, a run each, compared with the original's within a
// thousandth of the loudest of them all.
void analyses (Original& k, const own::SpectralModel& b ORIGINAL(, const was::SpectralModel& a))
{
    k.numbers ("analysis", samplesOf (b.source) ORIGINAL(, samplesOf (a.source)), 1.0e-3);
    k.numbers ("analysis", b.f0Ratio ORIGINAL(, a.f0Ratio), 1.0e-3);
    k.numbers ("analysis", b.ratio ORIGINAL(, a.ratio), 1.0e-3);
    k.numbers ("analysis", b.logRatio ORIGINAL(, a.logRatio), 1.0e-3);
    k.numbers ("analysis", b.envDb ORIGINAL(, a.envDb), 1.0e-3);
    k.numbers ("analysis", b.fineDb ORIGINAL(, a.fineDb), 1.0e-3);
    k.numbers ("analysis", b.slopeA ORIGINAL(, a.slopeA), 1.0e-3);
    k.numbers ("analysis", b.slopeB ORIGINAL(, a.slopeB), 1.0e-3);
    k.numbers ("analysis", b.noiseAmp ORIGINAL(, a.noiseAmp), 1.0e-3);
    k.numbers ("analysis", b.level ORIGINAL(, a.level), 1.0e-3);
    k.numbers ("analysis", b.loopGain ORIGINAL(, a.loopGain), 1.0e-3);
    k.numbers ("analysis", b.bandLo ORIGINAL(, a.bandLo), 1.0e-3);
    k.numbers ("analysis", b.bandHi ORIGINAL(, a.bandHi), 1.0e-3);
    k.numbers ("analysis", b.bandCentre ORIGINAL(, a.bandCentre), 1.0e-3);
}

template <typename S> void setSettings (S& s, kf::Random& r)
{
    s.formant = r.nextFloat(); s.brightnessSpan = r.nextFloat() * 16; s.sourceDynamic = r.nextFloat();
    s.dynRangeDb = 6 + r.nextFloat() * 36; s.noiseDb = r.nextFloat() * 24 - 12; s.attackMs = r.nextFloat() * 200;
    s.releaseMs = 10 + r.nextFloat() * 800; s.glideMs = r.nextFloat() * 300; s.pitchDrift = r.nextFloat();
    s.tremoloRate = 2 + r.nextFloat() * 12; s.width = r.nextFloat(); s.masterGainDb = r.nextFloat() * 12 - 6;
    s.bendRange = (float) (1 + r.nextInt (12)); s.velocityBlend = r.nextBool(); s.dynamicsSource = r.nextInt (2);
    s.rrMode = r.nextInt (2); s.sustainMode = r.nextInt (3); s.polyphony = 1 + r.nextInt (32);
    s.maxPartials = 16 + r.nextInt (128); s.keyswitchBase = 24; s.keyswitchesEnabled = r.nextBool();
}
} // namespace

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's engine, Kalibre's own copy, makes the original's sound: its demo sample, its analysis, the instrument built and every articulation played, notes, pedal, bends and controllers made by chance")
{
    Original k ("engine");

    // The demo sample, several ways.
    for (const auto& oo : { own::DemoOptions {}, own::DemoOptions { 44100.0, 110.0, 1.5, false, 0.03f, true, 0.0004f, 11 },
                            own::DemoOptions { 96000.0, 440.0, 1.0, true, 0.0f, false, 0.0f, 3 } })
    {
       #if KALIBRE_TESTS_ASK_JUCE
        was::DemoOptions o { oo.sampleRate, oo.f0, oo.seconds, oo.vibrato, oo.noise, oo.plucked, oo.inharmonicity, oo.seed };
       #endif
        const auto made = samplesOf (own::makeDemoSample (oo));
        CHECK (! made.empty());
        k.numbers ("demo", made ORIGINAL(, samplesOf (was::makeDemoSample (o))), 0.0);   // no FFT in it: the same everywhere
    }

    // Its analysis of the demo, and of a plucked one with its root given.
    const auto demo = own::makeDemoSample();
    auto analysedOwn = own::SpectralAnalyzer::analyse (demo, 48000.0);
   #if KALIBRE_TESTS_ASK_JUCE
    auto analysedWas = was::SpectralAnalyzer::analyse (was::makeDemoSample(), 48000.0);
    CHECK (analysedWas != nullptr);
    if (analysedWas == nullptr) return;
   #endif
    CHECK (analysedOwn != nullptr);
    if (analysedOwn == nullptr) return;
    {
        const auto& b = *analysedOwn;
       #if KALIBRE_TESTS_ASK_JUCE
        const auto& a = *analysedWas;
       #endif
        k.same (b.pitched ORIGINAL(, a.pitched));
        k.same (b.numFrames ORIGINAL(, a.numFrames));
        k.same (b.numPartials ORIGINAL(, a.numPartials));
        k.same (b.numBands ORIGINAL(, a.numBands));
        k.same (b.fftSize ORIGINAL(, a.fftSize));
        k.same (b.onsetFrame ORIGINAL(, a.onsetFrame));
        k.same (b.attackEndFrame ORIGINAL(, a.attackEndFrame));
        k.same (b.loopStartFrame ORIGINAL(, a.loopStartFrame));
        k.same (b.loopEndFrame ORIGINAL(, a.loopEndFrame));
        k.same (b.decaying ORIGINAL(, a.decaying));
        k.numbers ("root", std::vector<float> { b.rootMidi } ORIGINAL(, std::vector<float> { a.rootMidi }), 1.0e-5);   // within a thousandth of a semitone
        analyses (k, b ORIGINAL(, a));
    }
    {
        own::DemoOptions plucked;
        plucked.plucked = true;
        plucked.f0 = 330.0;
        const auto p = own::makeDemoSample (plucked);
        own::AnalysisOptions oo; oo.forcedRootMidi = 64.0f; oo.maxPartials = 60; oo.numBands = 16;
        auto b = own::SpectralAnalyzer::analyse (p, 48000.0, oo);
        CHECK (b != nullptr);
       #if KALIBRE_TESTS_ASK_JUCE
        was::DemoOptions pw;
        pw.plucked = true;
        pw.f0 = 330.0;
        const auto pa = was::makeDemoSample (pw);
        was::AnalysisOptions ow; ow.forcedRootMidi = 64.0f; ow.maxPartials = 60; ow.numBands = 16;
        auto a = was::SpectralAnalyzer::analyse (pa, 48000.0, ow);
        CHECK (a != nullptr);
        if (a == nullptr) return;
       #endif
        if (b == nullptr) return;
        k.same (b->decaying ORIGINAL(, a->decaying));
        k.same (b->rootForced ORIGINAL(, a->rootForced));
        k.same (b->numFrames ORIGINAL(, a->numFrames));
        analyses (k, *b ORIGINAL(, *a));
        // Cancelled part way: nothing, both.
        int calls = 0;
        CHECK (own::SpectralAnalyzer::analyse (p, 48000.0, oo, [&] (float) { return ++calls < 3; }) == nullptr);
       #if KALIBRE_TESTS_ASK_JUCE
        calls = 0;
        CHECK (was::SpectralAnalyzer::analyse (pa, 48000.0, ow, [&] (float) { return ++calls < 3; }) == nullptr);
       #endif
    }

    // The instrument built from it, and played: each takes the same notes and controllers, by chance.
    kf::Random r (199067);
    for (int round = 0; round < 4; ++round)
    {
        own::BuildSettings bo;
        bo.lowKey = 36 + r.nextInt (12); bo.highKey = bo.lowKey + 24 + r.nextInt (36);
        bo.numLayers = 1 + r.nextInt (8); bo.numRoundRobins = 1 + r.nextInt (8);
        bo.seed = (uint32_t) r.nextInt (100000); bo.variation = r.nextFloat();
        auto io = own::buildInstrument (analysedOwn, bo);
       #if KALIBRE_TESTS_ASK_JUCE
        was::BuildSettings bw { bo.lowKey, bo.highKey, bo.numLayers, bo.numRoundRobins, bo.seed, bo.variation };
        auto iw = was::buildInstrument (analysedWas, bw);
       #endif
        k.same ((int) io->zones.size() ORIGINAL(, (int) iw->zones.size()));
        for (int layer = 0; layer < bo.numLayers; ++layer)
            k.same (text (own::Instrument::layerName (layer, bo.numLayers)) ORIGINAL(, text (was::Instrument::layerName (layer, bo.numLayers))));

        own::SynthEngine eo;
        const double rate = round % 2 == 0 ? 48000.0 : 44100.0;
        const int block = 64 << r.nextInt (4);
        eo.prepare (rate, block);
        eo.setInstrument (std::move (io));
        own::EngineSettings so;
        kf::Random settingsBy (r.nextInt());
        kf::Random settingsToo = settingsBy;
        setSettings (so, settingsBy);
        eo.setSettings (so);
        const int art = r.nextInt (own::kNumArticulations);
        eo.setArticulation (art);
       #if KALIBRE_TESTS_ASK_JUCE
        was::SynthEngine ew;
        ew.prepare (rate, block);
        ew.setInstrument (std::move (iw));
        was::EngineSettings sw;
        setSettings (sw, settingsToo);
        ew.setSettings (sw);
        ew.setArticulation (art);
       #endif
        (void) settingsToo;

        const std::string sound = "round " + std::to_string (round);
        double loudest = 0;
        for (int b = 0; b < 300; ++b)
        {
            kf::midi::Buffer mo;
            for (int n = r.nextInt (4); n > 0; --n)
            {
                using M = kf::midi::Message;
                const int at = r.nextInt (block);
                switch (r.nextInt (10))
                {
                    case 0: case 1: case 2: mo.addEvent (M::noteOn (1, bo.lowKey + r.nextInt (bo.highKey - bo.lowKey + 1), (uint8_t) (1 + r.nextInt (127))), at); break;
                    case 3: case 4: mo.addEvent (M::noteOff (1, bo.lowKey + r.nextInt (bo.highKey - bo.lowKey + 1)), at); break;
                    case 5: mo.addEvent (M::noteOn (1, 24 + r.nextInt (own::kNumArticulations), (uint8_t) 100), at); break;   // a keyswitch
                    case 6: mo.addEvent (M::controllerEvent (1, r.nextBool() ? 1 : 11, r.nextInt (128)), at); break;
                    case 7: mo.addEvent (M::controllerEvent (1, 64, r.nextBool() ? 127 : 0), at); break;
                    case 8: mo.addEvent (M::pitchWheel (1, r.nextInt (16384)), at); break;
                    default: mo.addEvent (r.nextInt (6) == 0 ? M::allNotesOff (1) : M::controllerEvent (1, 74, r.nextInt (128)), at); break;
                }
            }
           #if KALIBRE_TESTS_ASK_JUCE
            auto m = toJuce (mo);
            juce::AudioBuffer<float> outWas (2, block);
            ew.process (outWas, m);
           #endif
            kf::audio::Buffer<float> outOwn (2, block);
            eo.process (outOwn, mo);
            const auto played = samplesOf (outOwn);
            for (auto v : played) loudest = std::max (loudest, (double) std::abs (v));
            k.numbers (sound, played ORIGINAL(, samplesOf (outWas)), 1.0e-2);
            k.same (eo.getArticulation() ORIGINAL(, ew.getArticulation()));
            k.same (eo.getActiveVoiceCount() ORIGINAL(, ew.getActiveVoiceCount()));
            k.same (eo.getLastKeyswitchNote() ORIGINAL(, ew.getLastKeyswitchNote()));
            if (exact) k.same ((int) eo.getPlayheadFrame() ORIGINAL(, (int) ew.getPlayheadFrame()));
           #if KALIBRE_TESTS_ASK_JUCE
            ew.collectGarbage();
           #endif
            eo.collectGarbage();
        }
        CHECK (loudest > 0.001);
    }
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's export, Kalibre's own copy, writes the original's files: its SFZ to the letter and every sample's WAV to the byte, and says the same")
{
    Original k ("export");
    auto modelOwn = own::SpectralAnalyzer::analyse (own::makeDemoSample(), 48000.0);
    CHECK (modelOwn != nullptr);
    if (modelOwn == nullptr) return;
    own::BuildSettings bo; bo.lowKey = 60; bo.highKey = 62; bo.numLayers = 2; bo.numRoundRobins = 2;
    auto io = own::buildInstrument (modelOwn, bo);
    const auto root = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-ivi-export");
    root.deleteRecursively();
    own::ExportOptions oo;
    oo.parentFolder = root.getChildFile ("own");
    oo.instrumentName = "Test Strings";
    oo.articulations = { own::Articulation::Sustain, own::Articulation::Pizzicato };
    oo.holdSeconds = 0.4f;
    oo.parentFolder.createDirectory();
    const auto ro = own::MultisampleExporter::exportSfz (*io, {}, oo);
    CHECK (ro.ok);
   #if KALIBRE_TESTS_ASK_JUCE
    auto model = was::SpectralAnalyzer::analyse (was::makeDemoSample(), 48000.0);
    CHECK (model != nullptr);
    if (model == nullptr) return;
    was::BuildSettings bw; bw.lowKey = 60; bw.highKey = 62; bw.numLayers = 2; bw.numRoundRobins = 2;
    auto iw = was::buildInstrument (model, bw);
    was::ExportOptions ow;
    ow.parentFolder = juce::File (root.getChildFile ("was").getFullPathName().toStdString());
    ow.instrumentName = "Test Strings";
    ow.articulations = { was::Articulation::Sustain, was::Articulation::Pizzicato };
    ow.holdSeconds = 0.4f;
    ow.parentFolder.createDirectory();
    const auto rw = was::MultisampleExporter::exportSfz (*iw, {}, ow);
    auto bytesOf = [] (const juce::File& f) { juce::MemoryBlock m; f.loadFileAsData (m); return m.getSize() == 0 ? std::string() : std::string ((const char*) m.getData(), m.getSize()); };
   #endif
    auto ownBytes = [] (const kf::File& f) { std::string b; f.loadFileAsData (b); return b; };
    k.same (ro.ok ORIGINAL(, rw.ok));
    k.same (ro.filesWritten ORIGINAL(, rw.filesWritten));
    k.same (ro.clippedFiles ORIGINAL(, rw.clippedFiles));
    k.same (text (ro.message.replace (oo.parentFolder.getFullPathName(), "<folder>")) ORIGINAL(, text (rw.message.replace (ow.parentFolder.getFullPathName(), "<folder>"))));
    k.same (text (ro.sfzFile.getFileName()) ORIGINAL(, text (rw.sfzFile.getFileName())));
    k.same (text (ro.sfzFile.loadFileAsString()) ORIGINAL(, text (rw.sfzFile.loadFileAsString())));
    int compared = 0;
    auto written = ro.sfzFile.getParentDirectory().getChildFile ("samples").findChildFiles (kf::File::findFiles, false, "*.wav");
    std::sort (written.begin(), written.end(), [] (const kf::File& a, const kf::File& b) { return a.getFileName() < b.getFileName(); });
    k.same ((int) written.size() ORIGINAL(, rw.sfzFile.getParentDirectory().getChildFile ("samples").getNumberOfChildFiles (juce::File::findFiles, "*.wav")));
    for (const auto& f : written)
    {
       #if KALIBRE_TESTS_ASK_JUCE
        const auto theirs = rw.sfzFile.getParentDirectory().getChildFile ("samples").getChildFile (f.getFileName().toStdString());
        CHECK (theirs.existsAsFile());
       #endif
        k.same (text (f.getFileName()) ORIGINAL(, text (theirs.getFileName())));
        k.bytes (ownBytes (f) ORIGINAL(, bytesOf (theirs)));
        ++compared;
    }
    CHECK_EQ (compared, ro.filesWritten);
    root.deleteRecursively();
}

//==============================================================================
#include "AudioFormats.h"
#include "Base64.h"

namespace
{
#if KALIBRE_TESTS_ASK_JUCE
// Instant Virtual Instrument as it was built in until 0199's layer 4.
std::unique_ptr<kal::HostedProcessor> originalIvi()
{
    juce::PluginDescription d;
    d.name = d.descriptiveName = "Instant Virtual Instrument";
    d.pluginFormatName = "Kalibre";
    d.manufacturerName = "Kalibre";
    d.fileOrIdentifier = "instant-virtual-instrument";
    d.isInstrument = true;
    d.numInputChannels = 0;
    d.numOutputChannels = 2;
    return std::make_unique<kal::HostedProcessor> (std::make_unique<IVIProcessor>(), d);
}
std::string savedBy (juce::AudioProcessor& p)
{
    juce::MemoryBlock m;
    p.getStateInformation (m);
    return m.toBase64Encoding().toStdString();
}
std::string messageOf (const IVIProcessor::Message& m) { return text (m.text) + (m.warning ? " [warning]" : "") + (m.canUndo ? " [undo]" : ""); }
juce::HostedAudioProcessorParameter* hosted (juce::AudioProcessorParameter* p) { return dynamic_cast<juce::HostedAudioProcessorParameter*> (p); }
#endif
std::string savedBy (const kal::DeviceInstance& d)
{
    const auto state = d.get().getState();
    return text (kf::base64::blockToText (state.data(), state.size()));   // as JUCE's MemoryBlock writes it
}
std::string messageOf (const own::IviDevice::Message& m) { return text (m.text) + (m.warning ? " [warning]" : "") + (m.canUndo ? " [undo]" : ""); }

own::IviDevice& iviOf (kal::DeviceInstance& d) { return static_cast<own::IviDevice&> (d.get()); }

// Messages run until both have finished what they started (analysis, export).
void settle (own::IviDevice& o ORIGINAL(, IVIProcessor& w))
{
    kf::messages::runDispatchLoopUntil (20);
    const auto until = kf::time::msCounter() + 120000;
    auto busy = [&]
    {
        return o.isAnalysing() || o.isExporting() ORIGINAL(|| w.isAnalysing() || w.isExporting());
    };
    while (busy() && kf::time::msCounter() < until)
        kf::messages::runDispatchLoopUntil (10);
    kf::messages::runDispatchLoopUntil (20);
}

// Everything the window and the graph can read of the two.
void sameState (Original& k, kal::DeviceInstance& own ORIGINAL(, kal::HostedProcessor& was))
{
    auto& o = iviOf (own);
   #if KALIBRE_TESTS_ASK_JUCE
    auto& w = static_cast<IVIProcessor&> (was.inner());
   #endif
    k.same (savedBy (own) ORIGINAL(, savedBy (was)));
    k.same (messageOf (o.getMessage()) ORIGINAL(, messageOf (w.getMessage())));
    k.same (text (o.getSampleName()) ORIGINAL(, text (w.getSampleName())));
    k.same (o.getModel() != nullptr ORIGINAL(, w.getModel() != nullptr));
    const auto& ps = own.getParameters();
    for (size_t i = 0; i < ps.size(); ++i)
    {
        const auto id = ps[i]->getParameterID();
       #if KALIBRE_TESTS_ASK_JUCE
        auto* wp = hosted (was.getParameters()[(int) i]);
        CHECK_EQ (text (wp->getParameterID()), text (id));
       #endif
        k.same (o.rawValue (id.toRawUTF8()) ORIGINAL(, w.apvts.getRawParameterValue (wp->getParameterID())->load()));
        k.same (ps[i]->getValue() ORIGINAL(, wp->getValue()));
    }
    k.same (o.getEngine().getArticulation() ORIGINAL(, w.getEngine().getArticulation()));
}

// A block of sound from each.
void play (Original& k, kal::DeviceInstance& own ORIGINAL(, juce::AudioProcessor& was), const kf::midi::Buffer& midi, int n)
{
    kf::audio::Buffer<float> b (2, n);
    b.clear();
    kf::midi::Buffer mb (midi);
    own.processBlock (b, mb);
   #if KALIBRE_TESTS_ASK_JUCE
    juce::AudioBuffer<float> a (2, n);
    a.clear();
    auto ma = toJuce (midi);
    was.processBlock (a, ma);
   #endif
    // Off the Mac within 1% of the loudest played: a quiet block, a note's last tail, is
    // judged by the instrument's own level, not by its own (Windows and Linux round the two
    // copies' sums a hair apart, a hundred-thousandth of full scale; corrected 14 December,
    // the test new).
    k.numbers ("sound", samplesOf (b) ORIGINAL(, samplesOf (a)), 1.0e-2);
}

// Settings written by hand, as an older or other copy might have saved them:
// knobs missing, out of order, twice, without a value, with words for a
// value, unknown ones, extra details.
std::vector<uint8_t> handWritten (kf::Random& r, const std::vector<kf::audio::Parameter*>& ps)
{
    kf::XmlElement xml (r.nextInt (12) == 0 ? "NOTIVI" : "IVI");
    if (r.nextBool()) xml.setAttribute ("extra", r.nextInt (100));
    std::vector<int> order;
    for (int i = 0; i < (int) ps.size(); ++i) if (r.nextInt (5) != 0) order.push_back (i);
    for (int i = (int) order.size(); --i > 0;) std::swap (order[(size_t) i], order[(size_t) r.nextInt (i + 1)]);
    if (r.nextInt (4) == 0 && ! order.empty()) order.push_back (order[(size_t) r.nextInt ((int) order.size())]);   // one twice
    for (int i : order)
    {
        auto* p = dynamic_cast<kf::audio::RangedParameter*> (ps[(size_t) i]);
        auto* e = xml.createNewChildElement (r.nextInt (15) == 0 ? "OTHER" : "PARAM");
        if (r.nextInt (6) == 0) e->setAttribute ("before", "x");
        e->setAttribute ("id", p->getParameterID());
        switch (r.nextInt (8))
        {
            case 0:  break;   // no value
            case 1:  e->setAttribute ("value", "loud"); break;
            case 2:  e->setAttribute ("value", (double) (r.nextFloat() * 400.0f - 100.0f)); break;   // maybe out of range
            default: e->setAttribute ("value", (double) p->convertFrom0to1 (r.nextFloat())); break;
        }
        if (r.nextInt (6) == 0) e->setAttribute ("after", r.nextInt (9));
    }
    if (r.nextInt (5) == 0) xml.createNewChildElement ("PARAM")->setAttribute ("id", "notAKnob");
    if (r.nextInt (6) == 0) xml.createNewChildElement ("PARAM")->setAttribute ("base64:blob", "3.ABCD");
    const auto b = kf::xml::toBinary (xml);
    return { b.begin(), b.end() };
}

// A sound file written for both to load.
void writeWav (const kf::File& f, int rate, int channels, int bits, const kf::audio::Buffer<float>& b)
{
    kf::audio::WriterOptions o;
    o.sampleRate = rate;
    o.numChannels = channels;
    o.bitsPerSample = bits;
    f.deleteFile();
    auto w = kf::audio::Writer::wav (f, o);
    CHECK (w != nullptr);
    if (w != nullptr) CHECK (w->write (b.getArrayOfReadPointers(), b.getNumChannels(), b.getNumSamples()));
}
} // namespace

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's processor, Kalibre's own copy, is the original seen from outside: described, its knobs and their words, its messages, its sound, its settings saved and read to the byte, on choices made by chance")
{
    Original k ("processor");
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
   #if KALIBRE_TESTS_ASK_JUCE
    auto was = originalIvi();
    auto& w = static_cast<IVIProcessor&> (was->inner());
   #endif

    // Described as the plug-in list knew it.
    const auto dn = own.getPluginDescription();
   #if KALIBRE_TESTS_ASK_JUCE
    juce::PluginDescription dw;
    was->fillInPluginDescription (dw);
   #endif
    k.same (text (dn.createIdentifierString()) ORIGINAL(, text (dw.createIdentifierString())));
    k.same (text (dn.name) ORIGINAL(, text (dw.name)));
    k.same (text (dn.descriptiveName) ORIGINAL(, text (dw.descriptiveName)));
    k.same (text (dn.pluginFormatName) ORIGINAL(, text (dw.pluginFormatName)));
    k.same (text (dn.manufacturerName) ORIGINAL(, text (dw.manufacturerName)));
    k.same (text (dn.category) ORIGINAL(, text (dw.category)));
    k.same (dn.isInstrument ORIGINAL(, dw.isInstrument));
    k.same (dn.numInputChannels ORIGINAL(, dw.numInputChannels));
    k.same (dn.numOutputChannels ORIGINAL(, dw.numOutputChannels));
    k.same (text (own.getName()) ORIGINAL(, text (was->getName())));
    k.same (own.acceptsMidi() ORIGINAL(, was->acceptsMidi()));
    k.same (own.producesMidi() ORIGINAL(, was->producesMidi()));
    k.same (own.isMidiEffect() ORIGINAL(, was->isMidiEffect()));
    k.same (number (own.getTailLengthSeconds()) ORIGINAL(, number (was->getTailLengthSeconds())));
    k.same (own.get().getNumPrograms() ORIGINAL(, was->getNumPrograms()));
    k.same (text (own.get().getProgramName (0)) ORIGINAL(, text (was->getProgramName (0))));
    k.same (own.getTotalNumInputChannels() ORIGINAL(, was->getTotalNumInputChannels()));
    k.same (own.getTotalNumOutputChannels() ORIGINAL(, was->getTotalNumOutputChannels()));

    // Every knob, as a host sees it: its id, name, unit, steps, and its words
    // for values across its range, read back.
    const auto& ops = own.getParameters();
   #if KALIBRE_TESTS_ASK_JUCE
    const auto& wps = was->getParameters();
   #endif
    k.same ((int) ops.size() ORIGINAL(, wps.size()));
    for (size_t i = 0; i < ops.size(); ++i)
    {
        auto* b = ops[i];
       #if KALIBRE_TESTS_ASK_JUCE
        auto* a = hosted (wps[(int) i]);
        CHECK (a != nullptr);
        if (a == nullptr) continue;
       #endif
        k.same (text (b->getParameterID()) ORIGINAL(, text (a->getParameterID())));
        k.same (text (b->getName (100)) ORIGINAL(, text (a->getName (100))));
        k.same (text (b->getLabel()) ORIGINAL(, text (a->getLabel())));
        k.same (b->getDefaultValue() ORIGINAL(, a->getDefaultValue()));
        k.same (b->getValue() ORIGINAL(, a->getValue()));
        k.same (b->getNumSteps() ORIGINAL(, a->getNumSteps()));
        k.same (b->isDiscrete() ORIGINAL(, a->isDiscrete()));
        k.same (b->isBoolean() ORIGINAL(, a->isBoolean()));
        k.same (b->isAutomatable() ORIGINAL(, a->isAutomatable()));
        k.same (b->isMetaParameter() ORIGINAL(, a->isMetaParameter()));
        std::string all;
        for (auto& v : b->getAllValueStrings()) all += text (v) + "|";
       #if KALIBRE_TESTS_ASK_JUCE
        std::string allWas;
        for (auto& v : a->getAllValueStrings()) allWas += text (v) + "|";
       #endif
        k.same (all ORIGINAL(, allWas));
        for (int n = 0; n <= 64; ++n)
        {
            const float v = (float) n / 64.0f;
            const auto words = b->getText (v, 100);
            k.same (text (words) ORIGINAL(, text (a->getText (v, 100))));
            k.same (b->getValueForText (words) ORIGINAL(, a->getValueForText (a->getText (v, 100))));
        }
        for (auto* words : { "C4", "c#2", "Auto", "50%", "7 dB", "-3", "nonsense", "" })
            k.same (b->getValueForText (words) ORIGINAL(, a->getValueForText (words)));
    }
    sameState (k, own ORIGINAL(, *was));

    // Nothing to play yet: silence, and the messages for a file it can't use.
    own.prepareToPlay (48000.0, 512);
   #if KALIBRE_TESTS_ASK_JUCE
    was->prepareToPlay (48000.0, 512);
   #endif
    {
        kf::midi::Buffer m;
        m.addEvent (kf::midi::Message::noteOn (1, 60, (uint8_t) 100), 0);
        play (k, own ORIGINAL(, *was), m, 512);
    }
    const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-ivi-processor");
    folder.deleteRecursively();
    folder.createDirectory();
   #if KALIBRE_TESTS_ASK_JUCE
    auto asJuce = [] (const kf::File& f) { return juce::File (f.getFullPathName().toStdString()); };
   #endif
    {
        const auto missing = folder.getChildFile ("missing.wav");
        o.loadSampleFile (missing);
        ORIGINAL (w.loadSampleFile (asJuce (missing));)
        settle (o ORIGINAL(, w));
        sameState (k, own ORIGINAL(, *was));
        const auto shortOne = folder.getChildFile ("Short One.wav");
        {
            kf::audio::Buffer<float> b (1, 40);
            for (int i = 0; i < 40; ++i) b.setSample (0, i, std::sin ((float) i));
            writeWav (shortOne, 44100, 1, 16, b);
        }
        o.loadSampleFile (shortOne);
        ORIGINAL (w.loadSampleFile (asJuce (shortOne));)
        settle (o ORIGINAL(, w));
        sameState (k, own ORIGINAL(, *was));
    }

    // The demo, then a sample of one's own (stereo, plucked, at another rate), Undo back to the demo.
    o.loadDemo();
    ORIGINAL (w.loadDemo();)
    settle (o ORIGINAL(, w));
    sameState (k, own ORIGINAL(, *was));
    CHECK (o.getModel() != nullptr);
    const auto pluck = folder.getChildFile ("My Pluck.wav");
    {
        kf::audio::Buffer<float> b (2, 44100);
        for (int i = 0; i < 44100; ++i)
        {
            const float env = std::exp (-(float) i / 6000.0f);
            b.setSample (0, i, env * (0.5f * std::sin (2.0f * kf::pi<float> * 220.0f * (float) i / 44100.0f)
                                      + 0.2f * std::sin (2.0f * kf::pi<float> * 660.0f * (float) i / 44100.0f)));
            b.setSample (1, i, env * 0.4f * std::sin (2.0f * kf::pi<float> * 440.0f * (float) i / 44100.0f));
        }
        writeWav (pluck, 44100, 2, 24, b);
    }
    o.loadSampleFile (pluck);
    ORIGINAL (w.loadSampleFile (asJuce (pluck));)
    settle (o ORIGINAL(, w));
    sameState (k, own ORIGINAL(, *was));
    o.undo();
    ORIGINAL (w.undo();)
    settle (o ORIGINAL(, w));
    sameState (k, own ORIGINAL(, *was));

    // New takes: a new seed by chance on each, so only what's said of it is compared, and Undo brings the old one back.
    {
        const auto seedBefore = o.rawValue (own::params::seed);
        o.makeNewTakes();
        ORIGINAL (w.makeNewTakes();)
        settle (o ORIGINAL(, w));
        const auto said = o.getMessage();
        CHECK (said.text.startsWith ("New round robins and layer variations, from seed "));
        CHECK (said.text.endsWith ("."));
        CHECK (said.canUndo);
        CHECK (o.rawValue (own::params::seed) != seedBefore);
        CHECK_EQ (said.text.fromLastOccurrenceOf ("seed ", false, false).getIntValue(), (int) o.rawValue (own::params::seed));
        o.undo();
        ORIGINAL (w.undo();)
        settle (o ORIGINAL(, w));
        sameState (k, own ORIGINAL(, *was));
        CHECK_EQ (o.rawValue (own::params::seed), seedBefore);
        o.dismissMessage();
        ORIGINAL (w.dismissMessage();)
        sameState (k, own ORIGINAL(, *was));
    }

    // Choices made by chance, the same on both, with sound played between.
    kf::Random r (199041);
    // Clicks on the keyboard go into the next block spread by the millisecond each
    // was made in (JUCE's MidiKeyboardState, and Kalibre's as it): both copies'
    // clicked in the same one, just after the clock moves on, or a let-go that
    // crosses into the next in one copy lands 256 samples later in it (CI's Linux;
    // corrected 15 December, the test new).
    const auto justAfterATick = []
    {
        const auto now = kf::time::msCounter();
        while (kf::time::msCounter() == now) {}
    };
    for (int round = 0; round < 160; ++round)
    {
        bool mayRebuild = false;
        switch (r.nextInt (10))
        {
            case 0: case 1: case 2:
            {
                const int i = r.nextInt ((int) ops.size());
                const float v = r.nextFloat();
                mayRebuild = true;
                ORIGINAL (wps[i]->setValueNotifyingHost (v);)
                ops[(size_t) i]->setValueNotifyingHost (v);
                break;
            }
            case 3:
            {
                const int a = r.nextInt (7);
                ORIGINAL (w.requestArticulation (a);)
                o.requestArticulation (a);
                break;
            }
            case 4:
            {
                // each given the other's settings, or its own back (the same, as proved)
                mayRebuild = true;
                const auto mo = own.get().getState();
                const bool swapped = r.nextBool();
               #if KALIBRE_TESTS_ASK_JUCE
                juce::MemoryBlock mw;
                was->getStateInformation (mw);
                const std::vector<uint8_t> ws ((const uint8_t*) mw.getData(), (const uint8_t*) mw.getData() + mw.getSize());
                const auto& forOwn = swapped ? mo : ws;
                const auto& forWas = swapped ? ws : mo;
                own.get().setState (forOwn.data(), forOwn.size());
                was->setStateInformation (forWas.data(), (int) forWas.size());
               #else
                (void) swapped;
                own.get().setState (mo.data(), mo.size());
               #endif
                break;
            }
            case 5:
            {
                const auto m = handWritten (r, ops);
                mayRebuild = true;
                own.get().setState (m.data(), m.size());
                ORIGINAL (was->setStateInformation (m.data(), (int) m.size());)
                break;
            }
            case 6:
            {
                const int note = 36 + r.nextInt (60);
                justAfterATick();
                ORIGINAL (w.keyboardState.noteOn (1, note, 0.7f);)
                o.keyboardState.noteOn (1, note, 0.7f);
                k.same (o.keyboardState.isNoteOnForChannels (0xffff, note) ORIGINAL(, w.keyboardState.isNoteOnForChannels (0xffff, note)));
                break;
            }
            case 7:
            {
                justAfterATick();
                ORIGINAL (w.keyboardState.allNotesOff (0);)
                o.keyboardState.allNotesOff (0);
                break;
            }
            default: break;   // played
        }
        settle (o ORIGINAL(, w));
        // A rebuilt instrument is taken by the sound only once the last one let go of
        // has been thrown away, by each copy's own 5-a-second timer (the original's
        // SynthEngine::swapInstrumentIfPending, the same in both): a time for both to
        // have run, or one takes it a block before the other (CI's Mac, Release;
        // corrected 15 December, the test new).
        if (mayRebuild) kf::messages::runDispatchLoopUntil (250);
        sameState (k, own ORIGINAL(, *was));

        // A block or two of notes, pedal, bends and controllers.
        for (int b = 0; b < 1 + r.nextInt (3); ++b)
        {
            kf::midi::Buffer m;
            for (int e = r.nextInt (4); --e >= 0;)
            {
                using M = kf::midi::Message;
                const int at = r.nextInt (512);
                switch (r.nextInt (6))
                {
                    case 0: case 1: m.addEvent (M::noteOn (1, 36 + r.nextInt (60), (uint8_t) (1 + r.nextInt (127))), at); break;
                    case 2: m.addEvent (M::noteOff (1, 36 + r.nextInt (60)), at); break;
                    case 3: m.addEvent (M::controllerEvent (1, r.nextBool() ? 1 : 64, r.nextInt (128)), at); break;
                    case 4: m.addEvent (M::pitchWheel (1, r.nextInt (16384)), at); break;
                    default: m.addEvent (M::noteOn (1, 24 + r.nextInt (8), (uint8_t) 100), at); break;   // a keyswitch
                }
            }
            play (k, own ORIGINAL(, *was), m, 512);
            std::string held;
            for (int n = 0; n < 128; ++n) held += o.keyboardState.isNoteOnForChannels (0xffff, n) ? '1' : '0';
           #if KALIBRE_TESTS_ASK_JUCE
            std::string heldWas;
            for (int n = 0; n < 128; ++n) heldWas += w.keyboardState.isNoteOnForChannels (0xffff, n) ? '1' : '0';
           #endif
            k.same (held ORIGINAL(, heldWas));
        }
    }

    // An export: a small instrument, every articulation, said the same (but for its folder).
    {
        for (auto [id, value] : { std::pair { "layers", 1.0f }, { "roundRobins", 1.0f }, { "lowKey", 60.0f }, { "highKey", 61.0f } })
            for (auto* p : ops)
                if (p->getParameterID() == id)
                {
                    const float v = dynamic_cast<kf::audio::RangedParameter*> (p)->convertTo0to1 (value);
                   #if KALIBRE_TESTS_ASK_JUCE
                    const auto* wr = dynamic_cast<juce::RangedAudioParameter*> (w.apvts.getParameter (id));
                    CHECK_EQ (wr->convertTo0to1 (value), v);
                    for (auto* q : wps) if (hosted (q)->getParameterID() == id) q->setValueNotifyingHost (v);
                   #endif
                    p->setValueNotifyingHost (v);
                }
        settle (o ORIGINAL(, w));
        const auto fb = folder.getChildFile ("own");
        fb.createDirectory();
        o.startExport (fb, true);
       #if KALIBRE_TESTS_ASK_JUCE
        const auto fa = folder.getChildFile ("was");
        fa.createDirectory();
        w.startExport (asJuce (fa), true);
       #endif
        k.same (messageOf (o.getMessage()) ORIGINAL(, messageOf (w.getMessage())));
        settle (o ORIGINAL(, w));
        k.same (text (kf::String (messageOf (o.getMessage())).replace (fb.getFullPathName(), "<folder>"))
                ORIGINAL(, text (kf::String (messageOf (w.getMessage())).replace (fa.getFullPathName(), "<folder>"))));
        CHECK (! kf::String (messageOf (o.getMessage())).contains ("[warning]"));
    }
    folder.deleteRecursively();
}

//==============================================================================
#include "Ivi/IviPanel.h"          // Kalibre's own copy
#include "Controls.h"
#include "Image.h"
#include "Uikf.h"
#include "Window.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "Plugin/PluginEditor.h"   // the original's window
 #include "UiJuce.h"
#endif
#include <tuple>

namespace uikf = kal::uikf;

namespace
{
// Words measured as the app measures them (each system's own, 0199 layer 7, piece 6, step 8).
struct AppMeasurer
{
    kf::draw::Measurer& was = kf::draw::measurer();
    AppMeasurer() { kf::draw::setMeasurer (&kf::draw::systemMeasurer()); }
    ~AppMeasurer() { kf::draw::setMeasurer (&was); }
};

std::string boxOf (kf::draw::Rect r)
{
    char b[96];
    std::snprintf (b, sizeof b, "%.2f,%.2f %.2fx%.2f", r.x, r.y, r.w, r.h);
    return b;
}
kf::ui::Mouse ownMouseAt (kf::draw::Point p, bool down)
{
    kf::ui::Mouse m;
    m.position = m.downPosition = p;
    if (down) m.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
    return m;
}

// Every control of the window, in the original's order, with what it's called.
std::vector<std::pair<kf::ui::View*, std::string>> controlsOf (own::IviContent& b)
{
    std::vector<std::pair<kf::ui::View*, std::string>> v {
        { &b.loadButton, "Load Sample" }, { &b.demoButton, "Load Demo Sound" }, { &b.exportButton, "Export SFZ" }, { &b.undoButton, "Undo" },
        { &b.dismissButton, "Dismiss" }, { &b.textSize, "Text size" }, { &b.waveform, "waveform" }, { &b.spectrum, "spectrum" },
        { &b.zoneMap, "zone map" }, { &b.keyboard, "keyboard" }, { &b.mapping, "Mapping" }, { &b.timbre, "Timbre" }, { &b.dynamics, "Dynamics" },
        { &b.shape, "Shape" }, { &b.output, "Output" },
    };
    for (auto& a : b.articulationButtons) v.push_back ({ a.get(), text (a->getButtonText()) });
    for (auto* g : { &b.mapping, &b.timbre, &b.dynamics, &b.shape, &b.output })
        for (auto& c : g->cells) v.push_back ({ c.comp, text (g->title) + " > " + text (c.name) });
    return v;
}
own::IviContent::Group* groupsOf (own::IviContent& b, int g) { own::IviContent::Group* all[] { &b.mapping, &b.timbre, &b.dynamics, &b.shape, &b.output }; return all[g]; }

#if KALIBRE_TESTS_ASK_JUCE
std::string boxOf (juce::Rectangle<int> r, float s) { return boxOf (kf::draw::Rect { (float) r.getX() * s, (float) r.getY() * s, (float) r.getWidth() * s, (float) r.getHeight() * s }); }
juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> p, bool down)
{
    using namespace juce;
    return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys(),
                       MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), p, Time::getCurrentTime(), 1, false);
}
std::vector<juce::Component*> controlsOf (IVIContent& a)
{
    std::vector<juce::Component*> v { &a.loadButton, &a.demoButton, &a.exportButton, &a.undoButton, &a.dismissButton, &a.textSize, &a.waveform, &a.spectrum,
                                      &a.zoneMap, &a.keyboard, &a.mapping, &a.timbre, &a.dynamics, &a.shape, &a.output };
    for (auto* b : a.articulationButtons) v.push_back (b);
    for (auto* g : { &a.mapping, &a.timbre, &a.dynamics, &a.shape, &a.output })
        for (auto& c : g->cells) v.push_back (c.comp);
    return v;
}
IVIContent::Group* groupsOf (IVIContent& a, int g) { IVIContent::Group* all[] { &a.mapping, &a.timbre, &a.dynamics, &a.shape, &a.output }; return all[g]; }

// JUCE's keyboard finds the key under a point (remappedXYToNote) privately, and only
// for a window that's frontmost on the screen at that point: the test calls the
// finder itself, as the original's keyboard would for a window nothing covers. (An
// explicit instantiation may name a private member: the usual way for a test.)
using RemapFn = juce::KeyboardComponentBase::NoteAndVelocity (juce::KeyboardComponentBase::*) (juce::Point<float>) const;
RemapFn remapped();
template <RemapFn F> struct Remapped { friend RemapFn remapped() { return F; } };
template struct Remapped<&juce::KeyboardComponentBase::remappedXYToNote>;

juce::KeyboardComponentBase::NoteAndVelocity originalNoteAt (juce::KeyboardComponentBase& k, juce::Point<float> p)
{
    if (! k.getLocalBounds().toFloat().contains (p)) return { -1, 0.0f };
    return (k.*remapped()) (p);   // no scroll buttons: no offset
}

// A JUCE picture as one of Kalibre's (through its PNG).
kf::draw::Image asOwn (const juce::Image& i, std::string& png)
{
    juce::MemoryOutputStream out;
    juce::PNGImageFormat().writeImageToStream (i, out);
    png.assign ((const char*) out.getData(), out.getDataSize());
    return kf::draw::Image::readPng (png.data(), png.size());
}
std::string heldOf (juce::MidiKeyboardState& s)
{
    std::string held;
    for (int n = 0; n < 128; ++n) held += s.isNoteOn (1, n) ? '1' : '0';
    return held;
}
#endif
std::string heldOf (own::KeyboardState& s)
{
    std::string held;
    for (int n = 0; n < 128; ++n) held += s.isNoteOn (1, n) ? '1' : '0';
    return held;
}

// Bytes as JUCE's String::toHexString writes them: two digits each, a space between.
std::string hexOf (const uint8_t* data, int size)
{
    std::string h;
    for (int i = 0; i < size; ++i) { char b[4]; std::snprintf (b, sizeof b, i == 0 ? "%02x" : " %02x", data[i]); h += b; }
    return h;
}

// Two pictures, how many pixels differ, and by more than 8 shades.
std::pair<int, int> differences (const kf::draw::Image& a, const kf::draw::Image& b)
{
    int differ = 0, beyond = 0;
    for (int y = 0; y < std::min (a.getHeight(), b.getHeight()); ++y)
        for (int x = 0; x < std::min (a.getWidth(), b.getWidth()); ++x)
        {
            const auto p = a.pixel (x, y), q = b.pixel (x, y);
            if (p == q) continue;
            ++differ;
            auto apart = [&] (int shift) { return std::abs ((int) ((p >> shift) & 0xff) - (int) ((q >> shift) & 0xff)) > 8; };
            if (apart (16) || apart (8) || apart (0)) ++beyond;
        }
    return { differ, beyond };
}
} // namespace

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's window, Kalibre's own copy, is the original's: laid out alike at every width and Text Size, the same words, tips and choices, its controls tied to the same settings, its keyboard and zone map played alike, and drawn alike")
{
    Original k ("window");
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
    o.loadDemo();
   #if KALIBRE_TESTS_ASK_JUCE
    auto was = originalIvi();
    auto& w = static_cast<IVIProcessor&> (was->inner());
    w.loadDemo();
   #endif
    settle (o ORIGINAL(, w));

    const AppMeasurer measurer;
    float scale = 1.0f;
    own::IviLook look;
    own::IviContent b (o, scale);
    b.setLook (&look);
    auto at = [&] (float s)
    {
        scale = look.scale = s;
        b.setLook (&look);
    };
   #if KALIBRE_TESTS_ASK_JUCE
    ::ivi::theme::LookAndFeel lnf;
    IVIContent a (w);
    a.setLookAndFeel (&lnf);
    a.setVisible (true);   // as in its window: a hidden one finds no key under the mouse
    const auto theirs = controlsOf (a);
   #endif
    const auto ours = controlsOf (b);
    k.same ((int) ours.size() ORIGINAL(, (int) theirs.size()));
    if (ORIGINAL(theirs.size() != ours.size() ||) false) return;

    // The same words: on the buttons, over the controls, in their tips, heard by a screen reader; the same choices.
    for (size_t i = 0; i < ours.size(); ++i)
    {
        auto* p = ours[i].first;
       #if KALIBRE_TESTS_ASK_JUCE
        auto* q = theirs[i];
        auto* tipped = dynamic_cast<juce::SettableTooltipClient*> (q);
       #endif
        k.same (text (p->getTooltip()) ORIGINAL(, tipped != nullptr ? text (tipped->getTooltip()) : std::string()));
        const bool titled = dynamic_cast<own::ui::WaveformView*> (p) == nullptr && dynamic_cast<own::ui::SpectrumView*> (p) == nullptr
                            && dynamic_cast<own::IviContent::Group*> (p) == nullptr;
       #if KALIBRE_TESTS_ASK_JUCE
        const bool titledWas = dynamic_cast<::ivi::ui::WaveformView*> (q) == nullptr && dynamic_cast<::ivi::ui::SpectrumView*> (q) == nullptr
                               && dynamic_cast<IVIContent::Group*> (q) == nullptr;
        CHECK_EQ (titled, titledWas);
       #endif
        if (titled) k.sameWhereTheirsIsGiven (text (p->title()) ORIGINAL(, text (q->getTitle())));
        if (auto* bo = dynamic_cast<kf::ui::Button*> (p))
        {
           #if KALIBRE_TESTS_ASK_JUCE
            auto* bw = dynamic_cast<juce::Button*> (q);
            CHECK (bw != nullptr);
            if (bw == nullptr) continue;
           #endif
            k.same (text (bo->getButtonText()) ORIGINAL(, text (bw->getButtonText())));
        }
        if (auto* co = dynamic_cast<kf::ui::ComboBox*> (p))
        {
           #if KALIBRE_TESTS_ASK_JUCE
            auto* cw = dynamic_cast<juce::ComboBox*> (q);
            CHECK (cw != nullptr);
            if (cw == nullptr) continue;
           #endif
            k.same (co->getNumItems() ORIGINAL(, cw->getNumItems()));
            for (int n = 0; n < co->getNumItems(); ++n)
            {
                k.same (text (co->getItemText (n)) ORIGINAL(, text (cw->getItemText (n))));
                k.same (co->getItemId (n) ORIGINAL(, cw->getItemId (n)));
            }
        }
    }
    for (int g = 0; g < 5; ++g)
    {
        auto* gb = groupsOf (b, g);
       #if KALIBRE_TESTS_ASK_JUCE
        auto* ga = groupsOf (a, g);
       #endif
        k.same (text (gb->title) ORIGINAL(, text (ga->title)));
        k.same ((int) gb->cells.size() ORIGINAL(, (int) ga->cells.size()));
        for (size_t i = 0; i < gb->cells.size(); ++i)
        {
            k.same (text (gb->cells[i].name) ORIGINAL(, text (ga->cells[i].label->getText())));
            k.same (gb->cells[i].width ORIGINAL(, ga->cells[i].width));
        }
    }

    // The controls show the settings, and the settings follow the controls, both ways.
    auto sameControls = [&]
    {
        for (size_t i = 0; i < ours.size(); ++i)
        {
            auto* p = ours[i].first;
           #if KALIBRE_TESTS_ASK_JUCE
            auto* q = theirs[i];
           #endif
            if (auto* so = dynamic_cast<kf::ui::Slider*> (p))
            {
               #if KALIBRE_TESTS_ASK_JUCE
                auto* sw = dynamic_cast<juce::Slider*> (q);
               #endif
                k.same ((float) so->getValue() ORIGINAL(, (float) sw->getValue()));
                k.same (text (so->boxText()) ORIGINAL(, text (sw->getTextFromValue (sw->getValue()))));
            }
            else if (auto* co = dynamic_cast<kf::ui::ComboBox*> (p))
                k.same (co->getSelectedItemIndex() ORIGINAL(, dynamic_cast<juce::ComboBox*> (q)->getSelectedItemIndex()));
            else if (auto* to = dynamic_cast<kf::ui::TickBox*> (p))
                k.same (to->getToggleState() ORIGINAL(, dynamic_cast<juce::ToggleButton*> (q)->getToggleState()));
        }
        sameState (k, own ORIGINAL(, *was));
    };
    sameControls();
    {
        kf::Random r (1199);
        const auto& ops = own.getParameters();
       #if KALIBRE_TESTS_ASK_JUCE
        const auto& wps = was->getParameters();
       #endif
        for (int round = 0; round < 120; ++round)
        {
            if (r.nextBool())
            {
                // a setting changed from outside: the host, automation
                const int i = r.nextInt ((int) ops.size());
                const float v = r.nextFloat();
                ORIGINAL (wps[i]->setValueNotifyingHost (v);)
                ops[(size_t) i]->setValueNotifyingHost (v);
            }
            else
            {
                // a control moved in the window
                const auto i = (size_t) r.nextInt ((int) ours.size());
                auto* p = ours[i].first;
               #if KALIBRE_TESTS_ASK_JUCE
                auto* q = theirs[i];
               #endif
                if (auto* so = dynamic_cast<kf::ui::Slider*> (p))
                {
                    const double v = r.nextDouble();
                   #if KALIBRE_TESTS_ASK_JUCE
                    auto* sw = dynamic_cast<juce::Slider*> (q);
                    sw->setValue (sw->proportionOfLengthToValue (v), juce::sendNotificationSync);
                   #endif
                    so->setValue (so->proportionOfLengthToValue (v), kf::ui::Slider::Notify::sync);
                }
                else if (auto* co = dynamic_cast<kf::ui::ComboBox*> (p))
                {
                    const int n = r.nextInt (co->getNumItems());
                    ORIGINAL (dynamic_cast<juce::ComboBox*> (q)->setSelectedItemIndex (n, juce::sendNotificationSync);)
                    co->setSelectedItemIndex (n, kf::ui::ComboBox::Notify::sync);
                }
                else if (auto* to = dynamic_cast<kf::ui::TickBox*> (p))
                {
                    const bool on = ! to->getToggleState();
                    ORIGINAL (dynamic_cast<juce::ToggleButton*> (q)->setToggleState (on, juce::sendNotificationSync);)
                    to->setToggleState (on, true);
                }
                else
                    continue;
            }
            settle (o ORIGINAL(, w));
            sameControls();
        }
    }

    // Laid out alike: every width, every Text Size, with no message, a message with Undo, a warning.
    auto sameLayout = [&] (int width, float s)
    {
        k.same (b.layout (width) ORIGINAL(, a.layout (width)));
        for (size_t i = 0; i < ours.size(); ++i)
        {
            auto* p = ours[i].first;
           #if KALIBRE_TESTS_ASK_JUCE
            auto* q = theirs[i];
           #endif
            k.same (p->isVisible() ORIGINAL(, q->isVisible()));
            if (p->isVisible()) k.same (boxOf (p->bounds()) ORIGINAL(, boxOf (q->getBounds(), s)));
        }
        k.same (boxOf (b.textSizeLabelBox) ORIGINAL(, boxOf (a.textSizeLabel.getBounds(), 1.0f)));
        (void) s;
    };
    for (int state = 0; state < 3; ++state)
    {
        if (state == 1) { ORIGINAL (w.makeNewTakes();) o.makeNewTakes(); }
        if (state == 2) { ORIGINAL (w.loadSampleFile (juce::File ("/no/such/sample.wav"));) o.loadSampleFile (kf::File ("/no/such/sample.wav")); }
        if (state == 0) { ORIGINAL (w.dismissMessage();) o.dismissMessage(); }
        settle (o ORIGINAL(, w));
        ORIGINAL (a.refreshFromProcessor();)
        b.refreshFromProcessor();
        CHECK_EQ (messageOf (b.shown()), messageOf (o.getMessage()));
        for (float s : { 1.0f, 1.25f, 1.5f, 2.0f })
        {
            at (s);
            for (int width : { 560, 640, 760, 899, 900, 1100, 1320, 1700, 2400 })
                sameLayout (width, s);
        }
    }
    at (1.0f);
    ORIGINAL (w.dismissMessage();)
    o.dismissMessage();
    settle (o ORIGINAL(, w));
    ORIGINAL (a.refreshFromProcessor();)
    b.refreshFromProcessor();

    // The keyboard: the same keys in the same places, a press found on the same key at
    // the same strength, and played by the mouse as JUCE's MidiKeyboardComponent plays
    // (its updateNoteUnderMouse, one finger).
    for (float s : { 1.0f, 1.5f })
    {
        at (s);
        for (int width : { 560, 1320 })
        {
           #if KALIBRE_TESTS_ASK_JUCE
            a.setBounds (0, 0, width, a.layout (width));
           #endif
            b.layout (width);
            for (int note = own::ui::KeyboardView::rangeStart; note <= own::ui::KeyboardView::rangeEnd; ++note)
            {
               #if KALIBRE_TESTS_ASK_JUCE
                const auto kr = a.keyboard.getRectangleForKey (note);
               #endif
                k.same (boxOf (b.keyboard.rectangleForKey (note)) ORIGINAL(, boxOf (kf::draw::Rect { kr.getX(), kr.getY(), kr.getWidth(), kr.getHeight() })));
            }
            for (float y = -2.0f; y < 84.0f; y += 3.0f)
            {
                std::string row;
                ORIGINAL (std::string rowWas;)
                for (float x = -3.0f; x < (float) width; x += 1.7f)
                {
                    const auto no = b.keyboard.noteAt ({ x, y });
                    row += std::to_string (no.note) + ":" + number (no.velocity) + " ";
                   #if KALIBRE_TESTS_ASK_JUCE
                    const auto nw = originalNoteAt (a.keyboard, { x, y });
                    rowWas += std::to_string (nw.note) + ":" + number (nw.velocity) + " ";
                   #endif
                }
                k.same (row ORIGINAL(, rowWas));
            }
           #if KALIBRE_TESTS_ASK_JUCE
            int held = -1;
            auto press = [&] (juce::Point<float> p, bool isDown)
            {
                const auto nv = originalNoteAt (a.keyboard, p);
                if (isDown)
                {
                    if (nv.note == held) return;
                    if (held >= 0) { w.keyboardState.noteOff (1, held, nv.velocity); held = -1; }
                    if (nv.note >= 0) { w.keyboardState.noteOn (1, nv.note, nv.velocity); held = nv.note; }
                }
                else if (held >= 0) { w.keyboardState.noteOff (1, held, nv.velocity); held = -1; }
            };
           #endif
            kf::Random r (width);
            for (int i = 0; i < 200; ++i)
            {
                const kf::draw::Point p { r.nextFloat() * (float) (width - 24), r.nextFloat() * 84.0f - 2.0f };
                const int kind = r.nextInt (3);
               #if KALIBRE_TESTS_ASK_JUCE
                const juce::Point<float> pw { p.x, p.y };
                if (kind == 0 || kind == 1) { if (originalNoteAt (a.keyboard, pw).note >= 0) press (pw, true); }
                else press (pw, false);
               #endif
                if (kind == 0)      b.keyboard.mouseDown (ownMouseAt ({ p.x * s, p.y * s }, true));
                else if (kind == 1) b.keyboard.mouseDrag (ownMouseAt ({ p.x * s, p.y * s }, true));
                else                b.keyboard.mouseUp (ownMouseAt ({ p.x * s, p.y * s }, false));
                k.same (heldOf (o.keyboardState) ORIGINAL(, heldOf (w.keyboardState)));
                // the same notes and strengths reach the sound (where in the block follows the
                // clock when each was clicked, a moment apart here: not compared)
                kf::midi::Buffer mo;
                o.keyboardState.processNextMidiBuffer (mo, 0, 64, true);
                std::string eo;
                for (const auto m : mo)
                {
                    eo += hexOf (m.data, m.numBytes) + "; ";
                    CHECK ((m.samplePosition >= 0 && m.samplePosition < 64));
                }
               #if KALIBRE_TESTS_ASK_JUCE
                juce::MidiBuffer mw;
                w.keyboardState.processNextMidiBuffer (mw, 0, 64, true);
                std::string ew;
                for (const auto m : mw) ew += juce::String::toHexString (m.data, m.numBytes).toStdString() + "; ";
               #endif
                k.same (eo ORIGINAL(, ew));
            }
            ORIGINAL (press ({ 1.0f, 1.0f }, false);)
            b.keyboard.mouseUp (ownMouseAt ({ 1.0f, 1.0f }, false));
            b.keyboard.mouseExit (ownMouseAt ({ -10.0f, -10.0f }, false));   // the pointer gone, as for the original here
        }
    }
    at (1.0f);

    // The zone map: the same tip at every place, a cell heard alike, the keys moving its cursor alike.
    for (int width : { 700, 1320 })
    {
       #if KALIBRE_TESTS_ASK_JUCE
        a.setBounds (0, 0, width, a.layout (width));
       #endif
        b.layout (width);
        const int zw = (int) b.zoneMap.bounds().w, zh = (int) b.zoneMap.bounds().h;
        k.same (std::to_string (zw) + "x" + std::to_string (zh) ORIGINAL(, std::to_string (a.zoneMap.getWidth()) + "x" + std::to_string (a.zoneMap.getHeight())));
        for (float y = 0.0f; y < (float) zh; y += 4.0f)
        {
            std::string row;
            ORIGINAL (std::string rowWas;)
            for (float x = 0.0f; x < (float) zw; x += 3.3f)
            {
                b.zoneMap.mouseMove (ownMouseAt ({ x, y }, false));
                row += text (b.zoneMap.getTooltip()) + "\n";
               #if KALIBRE_TESTS_ASK_JUCE
                a.zoneMap.mouseMove (mouseAt (a.zoneMap, { x, y }, false));
                rowWas += text (a.zoneMap.getTooltip()) + "\n";
               #endif
            }
            k.same (row ORIGINAL(, rowWas));
        }
        kf::Random r (width + 1);
        for (int i = 0; i < 60; ++i)
        {
            const kf::draw::Point p { r.nextFloat() * (float) zw, r.nextFloat() * (float) zh };
            ORIGINAL (a.zoneMap.mouseDown (mouseAt (a.zoneMap, { p.x, p.y }, true));)
            b.zoneMap.mouseDown (ownMouseAt (p, true));
            k.same (heldOf (o.keyboardState) ORIGINAL(, heldOf (w.keyboardState)));
            ORIGINAL (a.zoneMap.mouseUp (mouseAt (a.zoneMap, { p.x, p.y }, false));)
            b.zoneMap.mouseUp (ownMouseAt (p, false));
        }
        using K = kf::ui::Key;
       #if KALIBRE_TESTS_ASK_JUCE
        using JK = juce::KeyPress;
        #define IVI_KEY(j, o) std::pair { (int) JK::j, (int) K::o }
       #else
        #define IVI_KEY(j, o) std::pair { 0, (int) K::o }
       #endif
        for (auto [jk, ok] : { IVI_KEY (leftKey, left), IVI_KEY (rightKey, right), IVI_KEY (upKey, up), IVI_KEY (downKey, down),
                               IVI_KEY (spaceKey, space), IVI_KEY (returnKey, enter), std::pair { (int) 'x', (int) 'x' } })
            for (int n = 0; n < 3; ++n)
            {
                (void) jk;
                k.same (b.zoneMap.keyPressed (K (ok)) ORIGINAL(, a.zoneMap.keyPressed (JK (jk))));
                k.same (text (b.zoneMap.getTooltip()) ORIGINAL(, text (a.zoneMap.getTooltip())));
                k.same (heldOf (o.keyboardState) ORIGINAL(, heldOf (w.keyboardState)));
            }
        #undef IVI_KEY
        ORIGINAL (w.keyboardState.allNotesOff (0);)
        o.keyboardState.allNotesOff (0);
    }

    // The articulation buttons: the chosen one lit, their tips naming the keyswitch.
    for (int art : { 3, 0, 8 })
    {
        ORIGINAL (w.requestArticulation (art);)
        o.requestArticulation (art);
        play (k, own ORIGINAL(, *was), {}, 64);
        ORIGINAL (a.tick();)
        b.tick();
        for (size_t i = 0; i < b.articulationButtons.size(); ++i)
        {
            k.same (b.articulationButtons[i]->getToggleState() ORIGINAL(, a.articulationButtons[(int) i]->getToggleState()));
            k.same (text (b.articulationButtons[i]->getTooltip()) ORIGINAL(, text (a.articulationButtons[(int) i]->getTooltip())));
        }
    }

    // Drawn alike: the same picture but for the edges of words and knobs. The original's
    // kept, a picture each, for this system.
    kf::ui::Window carrier (b);
    for (float s : { 1.0f, 1.5f })
        for (int width : { 700, 1320 })
        {
            at (s);
            const int h = b.layout (width);
            k.same (h ORIGINAL(, a.layout (width)));
            const int pw = (int) std::lround ((float) width * s), ph = (int) std::lround ((float) h * s);
            carrier.setSize ((float) width * s, (float) h * s);
            const auto po = kf::draw::Image::drawn (pw, ph, 1.0f, [&] (kf::draw::Canvas& g) { carrier.paint (g, b.localBounds()); });
            const auto name = kf::String ("ivi/window-") + kf::String (width) + "-" + kf::String ((int) std::lround (s * 100)) + "-" + refs::systemName() + ".png";
           #if KALIBRE_TESTS_ASK_JUCE
            a.setBounds (0, 0, width, h);
            a.setTransform (juce::AffineTransform::scale (s));
            juce::Component holder;
            holder.setSize (pw, ph);
            holder.addAndMakeVisible (a);
            std::string png;
            const auto theirsDrawn = asOwn (holder.createComponentSnapshot (holder.getLocalBounds(), true, 1.0f), png);
            holder.removeChildComponent (&a);
            a.setTransform ({});
            CHECK_EQ (po.getWidth(), theirsDrawn.getWidth());
            CHECK_EQ (po.getHeight(), theirsDrawn.getHeight());
            {
                const auto [differ, beyond] = differences (theirsDrawn, po);
                std::printf ("  Instant Virtual Instrument at %d, %d%%: %d pixels differ from the original's, %d beyond 8 shades, of %d\n",
                             width, (int) std::lround (s * 100), differ, beyond, pw * ph);
                CHECK (beyond * 50 <= pw * ph);
            }
            if (refs::recording())
            {
                CHECK (refs::file (name).getParentDirectory().createDirectory());
                CHECK (refs::file (name).replaceWithData (png.data(), png.size()));
                std::printf ("  recorded %s\n", refs::file (name).getFullPathName().toRawUTF8());
            }
           #endif
            if (! refs::recording())
            {
                const auto kept = kf::draw::Image::readPng (refs::file (name));
                if (! kept.isValid()) std::printf ("  the original's picture not kept for this system (%s)\n", name.toRawUTF8());
               #if ! KALIBRE_TESTS_ASK_JUCE
                CHECK (kept.isValid());
               #endif
                if (kept.isValid())
                {
                    CHECK_EQ (po.getWidth(), kept.getWidth());
                    CHECK_EQ (po.getHeight(), kept.getHeight());
                    const auto [differ, beyond] = differences (kept, po);
                    std::printf ("  Instant Virtual Instrument at %d, %d%%: %d pixels differ from the original's kept, %d beyond 8 shades\n",
                                 width, (int) std::lround (s * 100), differ, beyond);
                    CHECK (beyond * 50 <= pw * ph);
                }
            }
            if (auto* to = std::getenv ("KALIBRE_OWN_PICTURES"))
                CHECK (po.writePng (kf::File (to).getChildFile (kf::String ("ivi-") + kf::String (width) + "-" + kf::String ((int) std::lround (s * 100)) + "-own.png")));
        }
    ORIGINAL (a.setLookAndFeel (nullptr);)
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's window, Kalibre's own copy, zooms and scrolls as the original's: Text Size by its menu and keys, remembered, Esc, the scroll bar, files dropped, the export menu and its folder")
{
    Original k ("zoom");
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
    const AppMeasurer measurer;
   #if KALIBRE_TESTS_ASK_JUCE
    IVIProcessor w;
    IVIContent a (w);
    ::ivi::theme::LookAndFeel lnf;
    a.setLookAndFeel (&lnf);
   #endif
    // The content's height for a width, as the original lays it out at its Text Size of 100%.
    float one = 1.0f;
    own::IviLook look;
    own::IviContent laidOut (o, one);
    laidOut.setLook (&look);
    std::map<int, int> heights;
    auto heightFor = [&] (int width)
    {
        if (heights.count (width) == 0)
        {
            heights[width] = laidOut.layout (width);
            k.same (heights[width] ORIGINAL(, a.layout (width)));
        }
        return heights[width];
    };
    k.same (own::IviContent::minimumWidth ORIGINAL(, IVIContent::minimumWidth));

    int remembered = 0;
    const auto recallWas = own::IviPanel::recallTextSize;
    const auto rememberWas = own::IviPanel::rememberTextSize;
    own::IviPanel::recallTextSize = [] { return 150; };
    own::IviPanel::rememberTextSize = [&] (int p) { remembered = p; };
    {
        own::IviPanel panel (o);
        CHECK_EQ (panel.getTextSize(), 150);
        CHECK_EQ (panel.getContent().textSize.getSelectedId(), 150);
        std::pair<int, int> asked;
        panel.onPreferredSizeChanged = [&] (int pw, int ph) { asked = { pw, ph }; };
        using K = kf::ui::Key;
        using M = kf::ui::Modifiers;
        CHECK (panel.keyPressed (K ('=', M (M::command), U'=')));
        CHECK_EQ (panel.getTextSize(), 200);
        CHECK_EQ (remembered, 200);
        CHECK_EQ (panel.getContent().textSize.getSelectedId(), 200);
        // the size it asks for: the original's preferred width and its content's height, zoomed
        CHECK_EQ (asked.first, 2640);
        CHECK_EQ (asked.second, (int) std::lround ((float) heightFor (1320) * 2.0f));
        CHECK_EQ (panel.minimumWidth(), 1120);
        remembered = 0;
        CHECK (panel.keyPressed (K ('=', M (M::command), U'=')));
        CHECK_EQ (remembered, 0);   // at the largest already
        CHECK (panel.keyPressed (K ('-', M (M::command), U'-')));
        CHECK_EQ (panel.getTextSize(), 150);
        CHECK (panel.keyPressed (K ('0', M (M::command), U'0')));
        CHECK_EQ (panel.getTextSize(), 100);
        CHECK (! panel.keyPressed (K ('=', M(), U'=')));
        panel.getContent().textSize.setSelectedId (125, kf::ui::ComboBox::Notify::sync);
        CHECK_EQ (panel.getTextSize(), 125);
        CHECK_EQ (remembered, 125);

        // Fitted to the window as the original: as wide as it, never under 560 points,
        // a scroll bar's width taken off when it must scroll.
        for (int pct : { 100, 125, 200 })
        {
            panel.setTextSize (pct);
            const float s = (float) pct / 100.0f;
            for (auto [pw, ph] : { std::pair { 1320, 4000 }, { 1320, 600 }, { 500, 900 }, { 2000, 300 } })
            {
                panel.setBounds (0, 0, (float) pw, (float) ph);
                auto fit = [&] (int available) { const int cw = std::max (own::IviContent::minimumWidth, (int) ((float) available / s)); return std::pair { cw, heightFor (cw) }; };
                auto [cw, ch] = fit (pw);
                if ((float) ch * s > (float) ph) std::tie (cw, ch) = fit (pw - 8);
                CHECK_EQ (boxOf (panel.getContent().bounds()), boxOf (kf::draw::Rect { 0, 0, (float) cw * s, (float) ch * s }));
            }
        }

        // Esc takes the keys back from a control that has them.
        CHECK (! panel.keyPressed (K (K::escape)));

        // Files dropped: audio files it can read, as the original's list.
        for (auto files : { std::vector<kf::String> { "/a/b.wav" }, { "/a/b.txt" }, { "/a/b.txt", "/a/c.FLAC" }, { "/a/b.mp3" }, { "/a/b.aiff" }, { "/a/b.mid" } })
        {
            bool want = false;
            for (auto& f : files) want = want || kf::File (f).hasFileExtension ("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            CHECK_EQ (panel.interestedInFiles (files), want);
        }
        panel.filesDropped ({ "/no/such/sound.txt" }, {});
        ORIGINAL (w.loadSampleFile (juce::File ("/no/such/sound.txt"));)
        kf::messages::runDispatchLoopUntil (50);
        k.same (messageOf (o.getMessage()) ORIGINAL(, messageOf (w.getMessage())));

       #if KF_MAC
        // The export menu, held as the tests hold the Mac's own, and the folder it asks for.
        if (uikf::ownMenus())
        {
            panel.showExportMenu();
            auto* menu = uikf::heldMenu();
            CHECK (menu != nullptr);
            if (menu != nullptr)
            {
                CHECK_EQ (menu->getNumItems(), 2);
                CHECK_EQ (text (menu->items()[0].text), std::string ("Export This Articulation (Sustain)\xe2\x80\xa6"));
                CHECK_EQ (menu->items()[0].id, 1);
                CHECK_EQ (text (menu->items()[1].text), std::string ("Export All Articulations\xe2\x80\xa6"));
                CHECK_EQ (menu->items()[1].id, 2);
                uikf::chooseInHeldMenu (2);
                kf::messages::runDispatchLoopUntil (20);
                auto* asked = uikf::heldFilePanel();
                CHECK (asked != nullptr);
                if (asked != nullptr)
                {
                    CHECK (asked->kind == kf::ui::FilePanel::Kind::folder);
                    CHECK_EQ (text (asked->title), std::string ("Choose a Folder for the Library"));
                    uikf::answerHeldFilePanel ({});
                }
            }
            panel.getContent().loadButton.triggerClick();
            kf::messages::runDispatchLoopUntil (20);
            auto* asked = uikf::heldFilePanel();
            CHECK (asked != nullptr);
            if (asked != nullptr)
            {
                CHECK (asked->kind == kf::ui::FilePanel::Kind::open);
                CHECK_EQ (text (asked->title), std::string ("Choose a Sample"));
                CHECK_EQ (text (asked->patterns), std::string ("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"));
                uikf::answerHeldFilePanel ({});
            }
        }
       #endif
    }
    own::IviPanel::recallTextSize = recallWas;
    own::IviPanel::rememberTextSize = rememberWas;
    ORIGINAL (a.setLookAndFeel (nullptr);)
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's keyboard, Kalibre's own copy, plays from the computer's letter keys as the original's: the same keys taken, each note held while its key is, at JUCE's notes and strength, let go with Shift or when the keys go elsewhere")
{
    Original k ("letter-keys");
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
   #if KALIBRE_TESTS_ASK_JUCE
    auto was = originalIvi();
    auto& w = static_cast<IVIProcessor&> (was->inner());
    ::ivi::theme::LookAndFeel lnf;
    IVIContent a (w);
    a.setLookAndFeel (&lnf);
   #endif
    float scale = 1.0f;
    own::IviLook look;
    own::IviContent b (o, scale);
    b.setLook (&look);

    // The same keys taken, by character, with and without modifiers (JUCE's and Kalibre's
    // modifier bits are the same).
    int taken = 0;
    for (int mods : { 0, (int) kf::ui::Modifiers::shift, (int) kf::ui::Modifiers::command })
    {
        std::string ours;
        ORIGINAL (std::string theirs;)
        for (int c = 0x20; c < 0x7f; ++c)
        {
            const int code = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
            const bool took = b.keyboard.keyPressed (kf::ui::Key (code, kf::ui::Modifiers (mods), 0));
            ours += took ? '1' : '0';
            taken += took ? 1 : 0;
            ORIGINAL (theirs += a.keyboard.keyPressed (juce::KeyPress (c, juce::ModifierKeys (mods), 0)) ? '1' : '0';)
        }
        k.same (ours ORIGINAL(, theirs));
    }
    std::printf ("    %d keys taken\n", taken);
    CHECK_EQ (taken, 33);   // its 16 letters in either case, and ";"
   #if KALIBRE_TESTS_ASK_JUCE
    CHECK_EQ ((int) kf::ui::Modifiers::shift, (int) juce::ModifierKeys::shiftModifier);
    CHECK_EQ ((int) kf::ui::Modifiers::command, (int) juce::ModifierKeys::commandModifier);
    a.setLookAndFeel (nullptr);
   #endif

    // Held, each its note, as JUCE's keyStateChanged sums them: C5 (72) up, at full strength.
    // From no key held: earlier tests in the same run may have left keys told held
    // (Build 881's Linux run: three of these, their notes already on).
    kf::ui::forgetKeysHeld ({});
    auto& state = o.keyboardState;
    auto told = [&] (int code, bool down, int mods = 0)
    {
        kf::ui::noteKeyHeld (code, down, kf::ui::Modifiers (mods));
        kf::ui::keysToldBy (false);
        return b.keyboard.keyStateChanged (down);
    };
    const std::string keys = "AWSEDFTGYHUJKOLP;";
    for (size_t i = 0; i < keys.size(); ++i)
    {
        CHECK (told (keys[i], true));
        CHECK (state.isNoteOn (1, 72 + (int) i));
    }
    CHECK (! told ('Z', true));   // not one of its keys: nothing changed, not used
    told ('Z', false);
    for (int n = 0; n < 128; ++n) CHECK_EQ (state.isNoteOn (1, n), n >= 72 && n < 72 + (int) keys.size());
    CHECK (told ('W', false));
    CHECK (! state.isNoteOn (1, 73));
    CHECK (state.isNoteOn (1, 72));
    // Shift pressed: a key held with Shift isn't the plain key, so its note stops (JUCE's isCurrentlyDown).
    told (0, true, kf::ui::Modifiers::shift);
    for (int n = 0; n < 128; ++n) CHECK (! state.isNoteOn (1, n));
    kf::ui::forgetKeysHeld ({ kf::ui::Modifiers::shift });   // every key let go, then Shift
    told (0, false, 0);
    for (int n = 0; n < 128; ++n) CHECK (! state.isNoteOn (1, n));
    // Held again, then the keys go to another view: every note let go.
    CHECK (told ('A', true));
    CHECK (state.isNoteOn (1, 72));
    b.keyboard.focusLost();
    CHECK (! state.isNoteOn (1, 72));
    kf::ui::forgetKeysHeld ({});
}
