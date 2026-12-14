// Instant Virtual Instrument as Kalibre's own copy (stage 6, decision 0199,
// layer 4), checked against the original (KallumS/Instant-Virtual-Instrument),
// which the tests still build. On the Mac, the original's samples to the last
// bit; elsewhere Kalibre's FFT is within a ten-thousandth of JUCE's, not the
// same bits, so the sound is held close instead.
#include "Check.h"

#include "Core/DemoSource.h"            // the original's (ThirdParty/InstantVirtualInstrument/Source)
#include "Core/MultisampleExporter.h"
#include "Core/SpectralAnalyzer.h"
#include "Core/SynthEngine.h"
#include "Ivi/DemoSource.h"             // Kalibre's own copy (Source/Engine/Ivi)
#include "Ivi/MultisampleExporter.h"
#include "Ivi/SpectralAnalyzer.h"
#include "Ivi/SynthEngine.h"

#include <cstdio>

using namespace juce;

namespace
{
namespace own = kal::ivi;
namespace was = ::ivi;

constexpr bool exact =
   #if JUCE_MAC
    true;
   #else
    false;
   #endif

// How far apart two runs of numbers are: the worst difference, and the loudest.
struct Apart
{
    double worst = 0, loudest = 0;
    size_t sizeA = 0, sizeB = 0;
    void add (double a, double b) { worst = std::max (worst, std::abs (a - b)); loudest = std::max ({ loudest, std::abs (a), std::abs (b) }); }
    template <typename A, typename B> void all (const A& a, const B& b)
    {
        sizeA += a.size(); sizeB += b.size();
        for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) add ((double) a[i], (double) b[i]);
    }
    // The same on the Mac; elsewhere within this part of the loudest.
    bool same (double part = 1.0e-3) const { return sizeA == sizeB && (exact ? worst == 0 : worst <= part * std::max (loudest, 1.0e-9)); }
};

std::vector<float> samplesOf (const AudioBuffer<float>& b)
{
    std::vector<float> v;
    for (int c = 0; c < b.getNumChannels(); ++c) v.insert (v.end(), b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    return v;
}
std::vector<float> samplesOf (const kf::audio::Buffer<float>& b)
{
    std::vector<float> v;
    for (int c = 0; c < b.getNumChannels(); ++c) v.insert (v.end(), b.getReadPointer (c), b.getReadPointer (c) + b.getNumSamples());
    return v;
}

kf::audio::Buffer<float> toOwn (const AudioBuffer<float>& b)
{
    kf::audio::Buffer<float> o (b.getNumChannels(), b.getNumSamples());
    for (int c = 0; c < b.getNumChannels(); ++c) o.copyFrom (c, 0, b.getReadPointer (c), b.getNumSamples());
    return o;
}

// Every number of two analyses, and how far apart they are.
Apart apart (const was::SpectralModel& a, const own::SpectralModel& b)
{
    Apart d;
    d.all (samplesOf (a.source), samplesOf (b.source));
    d.all (a.f0Ratio, b.f0Ratio); d.all (a.ratio, b.ratio); d.all (a.logRatio, b.logRatio);
    d.all (a.envDb, b.envDb); d.all (a.fineDb, b.fineDb); d.all (a.slopeA, b.slopeA); d.all (a.slopeB, b.slopeB);
    d.all (a.noiseAmp, b.noiseAmp); d.all (a.level, b.level); d.all (a.loopGain, b.loopGain);
    d.all (a.bandLo, b.bandLo); d.all (a.bandHi, b.bandHi); d.all (a.bandCentre, b.bandCentre);
    return d;
}

template <typename S> void setSettings (S& s, Random& r)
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
    // The demo sample, several ways.
    for (const auto& o : { was::DemoOptions {}, was::DemoOptions { 44100.0, 110.0, 1.5, false, 0.03f, true, 0.0004f, 11 },
                           was::DemoOptions { 96000.0, 440.0, 1.0, true, 0.0f, false, 0.0f, 3 } })
    {
        own::DemoOptions oo { o.sampleRate, o.f0, o.seconds, o.vibrato, o.noise, o.plucked, o.inharmonicity, o.seed };
        Apart d;
        d.all (samplesOf (was::makeDemoSample (o)), samplesOf (own::makeDemoSample (oo)));
        CHECK (d.sizeA > 0);
        CHECK_EQ (d.worst, 0.0);   // no FFT in it: the same everywhere
    }

    // Its analysis of the demo, and of a plucked one with its root given.
    const auto demo = was::makeDemoSample();
    auto analysedWas = was::SpectralAnalyzer::analyse (demo, 48000.0);
    auto analysedOwn = own::SpectralAnalyzer::analyse (toOwn (demo), 48000.0);
    CHECK (analysedWas != nullptr && analysedOwn != nullptr);
    if (analysedWas == nullptr || analysedOwn == nullptr) return;
    {
        const auto& a = *analysedWas;
        const auto& b = *analysedOwn;
        CHECK_EQ (b.pitched, a.pitched);
        CHECK_EQ (b.numFrames, a.numFrames);
        CHECK_EQ (b.numPartials, a.numPartials);
        CHECK_EQ (b.numBands, a.numBands);
        CHECK_EQ (b.fftSize, a.fftSize);
        CHECK_EQ (b.onsetFrame, a.onsetFrame);
        CHECK_EQ (b.attackEndFrame, a.attackEndFrame);
        CHECK_EQ (b.loopStartFrame, a.loopStartFrame);
        CHECK_EQ (b.loopEndFrame, a.loopEndFrame);
        CHECK_EQ (b.decaying, a.decaying);
        CHECK (std::abs (b.rootMidi - a.rootMidi) <= (exact ? 0.0f : 1.0e-3f));
        const auto d = apart (a, b);
        if (! d.same()) std::printf ("  the analyses: %.9g apart, the loudest %.9g\n", d.worst, d.loudest);
        CHECK (d.same());
    }
    {
        was::DemoOptions plucked;
        plucked.plucked = true;
        plucked.f0 = 330.0;
        const auto p = was::makeDemoSample (plucked);
        was::AnalysisOptions ow; ow.forcedRootMidi = 64.0f; ow.maxPartials = 60; ow.numBands = 16;
        own::AnalysisOptions oo; oo.forcedRootMidi = 64.0f; oo.maxPartials = 60; oo.numBands = 16;
        auto a = was::SpectralAnalyzer::analyse (p, 48000.0, ow);
        auto b = own::SpectralAnalyzer::analyse (toOwn (p), 48000.0, oo);
        CHECK (a != nullptr && b != nullptr);
        if (a != nullptr && b != nullptr)
        {
            CHECK_EQ (b->decaying, a->decaying);
            CHECK_EQ (b->rootForced, a->rootForced);
            CHECK_EQ (b->numFrames, a->numFrames);
            const auto d = apart (*a, *b);
            if (! d.same()) std::printf ("  the plucked analyses: %.9g apart, the loudest %.9g\n", d.worst, d.loudest);
            CHECK (d.same());
        }
        // Cancelled part way: nothing, both.
        int calls = 0;
        CHECK (was::SpectralAnalyzer::analyse (p, 48000.0, ow, [&] (float) { return ++calls < 3; }) == nullptr);
        calls = 0;
        CHECK (own::SpectralAnalyzer::analyse (toOwn (p), 48000.0, oo, [&] (float) { return ++calls < 3; }) == nullptr);
    }

    // The instrument built from it, and played: each takes the same notes and controllers, by chance.
    Random r (199067);
    for (int round = 0; round < 4; ++round)
    {
        was::BuildSettings bw;
        bw.lowKey = 36 + r.nextInt (12); bw.highKey = bw.lowKey + 24 + r.nextInt (36);
        bw.numLayers = 1 + r.nextInt (8); bw.numRoundRobins = 1 + r.nextInt (8);
        bw.seed = (uint32_t) r.nextInt (100000); bw.variation = r.nextFloat();
        own::BuildSettings bo { bw.lowKey, bw.highKey, bw.numLayers, bw.numRoundRobins, bw.seed, bw.variation };
        auto iw = was::buildInstrument (analysedWas, bw);
        auto io = own::buildInstrument (analysedOwn, bo);
        CHECK_EQ (io->zones.size(), iw->zones.size());
        for (int layer = 0; layer < bw.numLayers; ++layer)
            CHECK_EQ (own::Instrument::layerName (layer, bw.numLayers).toStdString(), was::Instrument::layerName (layer, bw.numLayers).toStdString());

        was::SynthEngine ew;
        own::SynthEngine eo;
        const double rate = round % 2 == 0 ? 48000.0 : 44100.0;
        const int block = 64 << r.nextInt (4);
        ew.prepare (rate, block);
        eo.prepare (rate, block);
        ew.setInstrument (std::move (iw));
        eo.setInstrument (std::move (io));
        was::EngineSettings sw;
        own::EngineSettings so;
        Random settingsBy (r.nextInt());
        Random settingsToo = settingsBy;
        setSettings (sw, settingsBy);
        setSettings (so, settingsToo);
        ew.setSettings (sw);
        eo.setSettings (so);
        const int art = r.nextInt (was::kNumArticulations);
        ew.setArticulation (art);
        eo.setArticulation (art);

        Apart sound;
        for (int b = 0; b < 300; ++b)
        {
            MidiBuffer m;
            for (int k = r.nextInt (4); k > 0; --k)
            {
                const int at = r.nextInt (block);
                switch (r.nextInt (10))
                {
                    case 0: case 1: case 2: m.addEvent (MidiMessage::noteOn (1, bw.lowKey + r.nextInt (bw.highKey - bw.lowKey + 1), (uint8) (1 + r.nextInt (127))), at); break;
                    case 3: case 4: m.addEvent (MidiMessage::noteOff (1, bw.lowKey + r.nextInt (bw.highKey - bw.lowKey + 1)), at); break;
                    case 5: m.addEvent (MidiMessage::noteOn (1, 24 + r.nextInt (was::kNumArticulations), (uint8) 100), at); break;   // a keyswitch
                    case 6: m.addEvent (MidiMessage::controllerEvent (1, r.nextBool() ? 1 : 11, r.nextInt (128)), at); break;
                    case 7: m.addEvent (MidiMessage::controllerEvent (1, 64, r.nextBool() ? 127 : 0), at); break;
                    case 8: m.addEvent (MidiMessage::pitchWheel (1, r.nextInt (16384)), at); break;
                    default: m.addEvent (r.nextInt (6) == 0 ? MidiMessage::allNotesOff (1) : MidiMessage::controllerEvent (1, 74, r.nextInt (128)), at); break;
                }
            }
            AudioBuffer<float> outWas (2, block);
            kf::audio::Buffer<float> outOwn (2, block);
            kf::midi::Buffer mo;
            mo.setBytes (m.data.begin(), (size_t) m.data.size());
            ew.process (outWas, m);
            eo.process (outOwn, mo);
            sound.all (samplesOf (outWas), samplesOf (outOwn));
            CHECK_EQ (eo.getArticulation(), ew.getArticulation());
            CHECK_EQ (eo.getActiveVoiceCount(), ew.getActiveVoiceCount());
            CHECK_EQ (eo.getLastKeyswitchNote(), ew.getLastKeyswitchNote());
            if (exact) CHECK_EQ (eo.getPlayheadFrame(), ew.getPlayheadFrame());
            ew.collectGarbage();
            eo.collectGarbage();
        }
        CHECK (sound.loudest > 0.001);
        if (! sound.same (1.0e-2)) std::printf ("  round %d's sound: %.9g apart, the loudest %.9g\n", round, sound.worst, sound.loudest);
        CHECK (sound.same (1.0e-2));
    }
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's export, Kalibre's own copy, writes the original's files: its SFZ to the letter and every sample's WAV to the byte, and says the same")
{
    auto model = was::SpectralAnalyzer::analyse (was::makeDemoSample(), 48000.0);
    auto modelOwn = own::SpectralAnalyzer::analyse (toOwn (was::makeDemoSample()), 48000.0);
    CHECK (model != nullptr && modelOwn != nullptr);
    if (model == nullptr || modelOwn == nullptr) return;
    was::BuildSettings bw; bw.lowKey = 60; bw.highKey = 62; bw.numLayers = 2; bw.numRoundRobins = 2;
    own::BuildSettings bo; bo.lowKey = 60; bo.highKey = 62; bo.numLayers = 2; bo.numRoundRobins = 2;
    auto iw = was::buildInstrument (model, bw);
    auto io = own::buildInstrument (modelOwn, bo);
    const auto root = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-ivi-export");
    root.deleteRecursively();
    was::ExportOptions ow;
    ow.parentFolder = root.getChildFile ("was");
    ow.instrumentName = "Test Strings";
    ow.articulations = { was::Articulation::Sustain, was::Articulation::Pizzicato };
    ow.holdSeconds = 0.4f;
    own::ExportOptions oo;
    oo.parentFolder = kf::File (root.getChildFile ("own").getFullPathName().toStdString());
    oo.instrumentName = "Test Strings";
    oo.articulations = { own::Articulation::Sustain, own::Articulation::Pizzicato };
    oo.holdSeconds = 0.4f;
    ow.parentFolder.createDirectory();
    oo.parentFolder.createDirectory();
    const auto rw = was::MultisampleExporter::exportSfz (*iw, {}, ow);
    const auto ro = own::MultisampleExporter::exportSfz (*io, {}, oo);
    CHECK (rw.ok);
    CHECK_EQ (ro.ok, rw.ok);
    CHECK_EQ (ro.filesWritten, rw.filesWritten);
    CHECK_EQ (ro.clippedFiles, rw.clippedFiles);
    CHECK_EQ (ro.message.toStdString(), rw.message.replace (ow.parentFolder.getFullPathName(), oo.parentFolder.getFullPathName().toStdString()).toStdString());
    CHECK_EQ (ro.sfzFile.getFileName().toStdString(), rw.sfzFile.getFileName().toStdString());
    CHECK_EQ (File (ro.sfzFile.getFullPathName().toStdString()).loadFileAsString(), rw.sfzFile.loadFileAsString());
    int compared = 0;
    for (const auto& f : rw.sfzFile.getParentDirectory().getChildFile ("samples").findChildFiles (File::findFiles, false, "*.wav"))
    {
        const File other (File (ro.sfzFile.getFullPathName().toStdString()).getParentDirectory().getChildFile ("samples").getChildFile (f.getFileName()));
        CHECK (other.existsAsFile());
        MemoryBlock a, b;
        f.loadFileAsData (a);
        other.loadFileAsData (b);
        if (exact) CHECK (a == b);
        else CHECK_EQ (a.getSize(), b.getSize());
        ++compared;
    }
    CHECK_EQ (compared, rw.filesWritten);
    root.deleteRecursively();
}

//==============================================================================
#include "HostedProcessor.h"
#include "OwnProcessor.h"
#include "Plugin/PluginProcessor.h"   // the original's processor
#include "Ivi/IviProcessor.h"         // Kalibre's own copy

using kal::OwnProcessor;
using kal::kfOf;

namespace
{
// Instant Virtual Instrument as it was built in until 0199's layer 4.
std::unique_ptr<kal::HostedProcessor> originalIvi()
{
    PluginDescription d;
    d.name = d.descriptiveName = "Instant Virtual Instrument";
    d.pluginFormatName = "Kalibre";
    d.manufacturerName = "Kalibre";
    d.fileOrIdentifier = "instant-virtual-instrument";
    d.isInstrument = true;
    d.numInputChannels = 0;
    d.numOutputChannels = 2;
    return std::make_unique<kal::HostedProcessor> (std::make_unique<IVIProcessor>(), d);
}

String savedBy (AudioProcessor& p)
{
    MemoryBlock m;
    p.getStateInformation (m);
    return m.toBase64Encoding();
}

// Messages run until both have finished what they started (analysis, export).
void settle (IVIProcessor& w, own::IviDevice& o)
{
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    const auto until = Time::getMillisecondCounter() + 120000;
    while ((w.isAnalysing() || o.isAnalysing() || w.isExporting() || o.isExporting()) && Time::getMillisecondCounter() < until)
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    MessageManager::getInstance()->runDispatchLoopUntil (20);
}

String messageOf (const IVIProcessor::Message& m) { return m.text + (m.warning ? " [warning]" : "") + (m.canUndo ? " [undo]" : ""); }
String messageOf (const own::IviDevice::Message& m)
{
    return String::fromUTF8 (m.text.toStdString().c_str()) + (m.warning ? " [warning]" : "") + (m.canUndo ? " [undo]" : "");
}

// Everything the window and the graph can read of the two, compared.
void sameState (kal::HostedProcessor& was, OwnProcessor& own, IVIProcessor& w, own::IviDevice& o, const String& when)
{
    CHECK_EQ (savedBy (own), savedBy (was));
    CHECK_EQ (messageOf (o.getMessage()), messageOf (w.getMessage()));
    CHECK_EQ (String::fromUTF8 (o.getSampleName().toStdString().c_str()), w.getSampleName());
    CHECK_EQ (o.getModel() != nullptr, w.getModel() != nullptr);
    const auto& ps = was.getParameters();
    for (int i = 0; i < ps.size(); ++i)
    {
        auto* wp = dynamic_cast<HostedAudioProcessorParameter*> (ps[i]);
        const auto id = wp->getParameterID();
        CHECK_EQ (o.rawValue (id.toRawUTF8()), w.apvts.getRawParameterValue (id)->load());
        CHECK_EQ (own.getParameters()[i]->getValue(), wp->getValue());
    }
    CHECK_EQ (o.getEngine().getArticulation(), w.getEngine().getArticulation());
    if (savedBy (own) != savedBy (was)) std::printf ("    (%s)\n", when.toRawUTF8());
}

// A block of sound from each, and how far apart.
Apart play (AudioProcessor& was, AudioProcessor& own, const MidiBuffer& midi, int n)
{
    AudioBuffer<float> a (2, n), b (2, n);
    a.clear(); b.clear();
    MidiBuffer ma (midi), mb (midi);
    was.processBlock (a, ma);
    own.processBlock (b, mb);
    Apart d;
    d.all (samplesOf (a), samplesOf (b));
    return d;
}

// Settings written by hand, as an older or other copy might have saved them:
// knobs missing, out of order, twice, without a value, with words for a
// value, unknown ones, extra details.
MemoryBlock handWritten (Random& r, const Array<AudioProcessorParameter*>& ps)
{
    XmlElement xml (r.nextInt (12) == 0 ? "NOTIVI" : "IVI");
    if (r.nextBool()) xml.setAttribute ("extra", r.nextInt (100));
    Array<int> order;
    for (int i = 0; i < ps.size(); ++i) if (r.nextInt (5) != 0) order.add (i);
    for (int i = order.size(); --i > 0;) order.swap (i, r.nextInt (i + 1));
    if (r.nextInt (4) == 0 && ! order.isEmpty()) order.add (order[r.nextInt (order.size())]);   // one twice
    for (int i : order)
    {
        auto* p = dynamic_cast<RangedAudioParameter*> (ps[i]);
        auto* e = xml.createNewChildElement (r.nextInt (15) == 0 ? "OTHER" : "PARAM");
        if (r.nextInt (6) == 0) e->setAttribute ("before", "x");
        e->setAttribute ("id", p->paramID);
        switch (r.nextInt (8))
        {
            case 0:  break;   // no value
            case 1:  e->setAttribute ("value", "loud"); break;
            case 2:  e->setAttribute ("value", r.nextFloat() * 400.0f - 100.0f); break;   // maybe out of range
            default: e->setAttribute ("value", p->convertFrom0to1 (r.nextFloat())); break;
        }
        if (r.nextInt (6) == 0) e->setAttribute ("after", r.nextInt (9));
    }
    if (r.nextInt (5) == 0) xml.createNewChildElement ("PARAM")->setAttribute ("id", "notAKnob");
    if (r.nextInt (6) == 0) xml.createNewChildElement ("PARAM")->setAttribute ("base64:blob", "3.ABCD");
    MemoryBlock m;
    AudioProcessor::copyXmlToBinary (xml, m);
    return m;
}
} // namespace

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's processor, Kalibre's own copy, is the original seen from outside: described, its knobs and their words, its messages, its sound, its settings saved and read to the byte, on choices made by chance")
{
    auto was = originalIvi();
    auto& w = static_cast<IVIProcessor&> (was->inner());
    OwnProcessor own (std::make_unique<own::IviDevice>());
    auto& o = *kfOf<own::IviDevice> (&own);

    // Described as the plug-in list knew it.
    PluginDescription dw, dn;
    was->fillInPluginDescription (dw);
    own.fillInPluginDescription (dn);
    CHECK_EQ (dn.createIdentifierString(), dw.createIdentifierString());
    CHECK_EQ (dn.name, dw.name);
    CHECK_EQ (dn.descriptiveName, dw.descriptiveName);
    CHECK_EQ (dn.pluginFormatName, dw.pluginFormatName);
    CHECK_EQ (dn.manufacturerName, dw.manufacturerName);
    CHECK_EQ (dn.category, dw.category);
    CHECK_EQ (dn.isInstrument, dw.isInstrument);
    CHECK_EQ (dn.numInputChannels, dw.numInputChannels);
    CHECK_EQ (dn.numOutputChannels, dw.numOutputChannels);
    CHECK_EQ (own.getName(), was->getName());
    CHECK_EQ (own.acceptsMidi(), was->acceptsMidi());
    CHECK_EQ (own.producesMidi(), was->producesMidi());
    CHECK_EQ (own.isMidiEffect(), was->isMidiEffect());
    CHECK_EQ (own.getTailLengthSeconds(), was->getTailLengthSeconds());
    CHECK_EQ (own.getNumPrograms(), was->getNumPrograms());
    CHECK_EQ (own.getProgramName (0), was->getProgramName (0));
    CHECK_EQ (own.getTotalNumInputChannels(), was->getTotalNumInputChannels());
    CHECK_EQ (own.getTotalNumOutputChannels(), was->getTotalNumOutputChannels());

    // Every knob, as a host sees it: its id, name, unit, steps, and its words
    // for values across its range, read back.
    const auto& wps = was->getParameters();
    const auto& ops = own.getParameters();
    CHECK_EQ (ops.size(), wps.size());
    for (int i = 0; i < std::min (ops.size(), wps.size()); ++i)
    {
        auto* a = dynamic_cast<HostedAudioProcessorParameter*> (wps[i]);
        auto* b = dynamic_cast<HostedAudioProcessorParameter*> (ops[i]);
        CHECK ((a != nullptr && b != nullptr));
        if (a == nullptr || b == nullptr) continue;
        CHECK_EQ (b->getParameterID(), a->getParameterID());
        CHECK_EQ (b->getName (100), a->getName (100));
        CHECK_EQ (b->getLabel(), a->getLabel());
        CHECK_EQ (b->getDefaultValue(), a->getDefaultValue());
        CHECK_EQ (b->getValue(), a->getValue());
        CHECK_EQ (b->getNumSteps(), a->getNumSteps());
        CHECK_EQ (b->isDiscrete(), a->isDiscrete());
        CHECK_EQ (b->isBoolean(), a->isBoolean());
        CHECK_EQ (b->isAutomatable(), a->isAutomatable());
        CHECK_EQ (b->isMetaParameter(), a->isMetaParameter());
        CHECK ((b->getAllValueStrings() == a->getAllValueStrings()));
        for (int k = 0; k <= 64; ++k)
        {
            const float v = (float) k / 64.0f;
            CHECK_EQ (b->getText (v, 100), a->getText (v, 100));
            CHECK_EQ (b->getValueForText (a->getText (v, 100)), a->getValueForText (a->getText (v, 100)));
        }
        for (auto* words : { "C4", "c#2", "Auto", "50%", "7 dB", "-3", "nonsense", "" })
            CHECK_EQ (b->getValueForText (words), a->getValueForText (words));
    }
    sameState (*was, own, w, o, "made");

    // Nothing to play yet: silence, and the messages for a file it can't use.
    was->prepareToPlay (48000.0, 512);
    own.prepareToPlay (48000.0, 512);
    {
        MidiBuffer m;
        m.addEvent (MidiMessage::noteOn (1, 60, (uint8) 100), 0);
        CHECK (play (*was, own, m, 512).same (1.0e-2));
    }
    const auto folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-ivi-processor");
    folder.deleteRecursively();
    folder.createDirectory();
    {
        const auto missing = folder.getChildFile ("missing.wav");
        w.loadSampleFile (missing);
        o.loadSampleFile (kf::File (missing.getFullPathName().toStdString()));
        settle (w, o);
        sameState (*was, own, w, o, "missing file");
        const auto shortOne = folder.getChildFile ("Short One.wav");
        {
            WavAudioFormat wav;
            std::unique_ptr<OutputStream> out = std::make_unique<FileOutputStream> (shortOne);
            auto writer = wav.createWriterFor (out, AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (1).withBitsPerSample (16));
            AudioBuffer<float> b (1, 40);
            for (int i = 0; i < 40; ++i) b.setSample (0, i, std::sin ((float) i));
            writer->writeFromAudioSampleBuffer (b, 0, 40);
        }
        w.loadSampleFile (shortOne);
        o.loadSampleFile (kf::File (shortOne.getFullPathName().toStdString()));
        settle (w, o);
        sameState (*was, own, w, o, "short file");
    }

    // The demo, then a sample of one's own (stereo, plucked, at another rate), Undo back to the demo.
    w.loadDemo();
    o.loadDemo();
    settle (w, o);
    sameState (*was, own, w, o, "demo");
    CHECK (o.getModel() != nullptr);
    const auto pluck = folder.getChildFile ("My Pluck.wav");
    {
        WavAudioFormat wav;
        std::unique_ptr<OutputStream> out = std::make_unique<FileOutputStream> (pluck);
        auto writer = wav.createWriterFor (out, AudioFormatWriterOptions{}.withSampleRate (44100).withNumChannels (2).withBitsPerSample (24));
        AudioBuffer<float> b (2, 44100);
        for (int i = 0; i < 44100; ++i)
        {
            const float env = std::exp (-(float) i / 6000.0f);
            b.setSample (0, i, env * (0.5f * std::sin (2.0f * MathConstants<float>::pi * 220.0f * (float) i / 44100.0f)
                                      + 0.2f * std::sin (2.0f * MathConstants<float>::pi * 660.0f * (float) i / 44100.0f)));
            b.setSample (1, i, env * 0.4f * std::sin (2.0f * MathConstants<float>::pi * 440.0f * (float) i / 44100.0f));
        }
        writer->writeFromAudioSampleBuffer (b, 0, 44100);
    }
    w.loadSampleFile (pluck);
    o.loadSampleFile (kf::File (pluck.getFullPathName().toStdString()));
    settle (w, o);
    sameState (*was, own, w, o, "pluck");
    w.undo();
    o.undo();
    settle (w, o);
    sameState (*was, own, w, o, "undo the pluck");

    // New takes: a new seed by chance on each, so only what's said of it is compared, and Undo brings the old one back.
    {
        const auto seedBefore = o.rawValue (own::params::seed);
        w.makeNewTakes();
        o.makeNewTakes();
        settle (w, o);
        const auto said = messageOf (o.getMessage());
        CHECK (said.startsWith ("New round robins and layer variations, from seed "));
        CHECK (said.endsWith (". [undo]"));
        CHECK (o.rawValue (own::params::seed) != seedBefore);
        CHECK_EQ (said.fromLastOccurrenceOf ("seed ", false, false).getIntValue(), (int) o.rawValue (own::params::seed));
        w.undo();
        o.undo();
        settle (w, o);
        sameState (*was, own, w, o, "undo new takes");
        CHECK_EQ (o.rawValue (own::params::seed), seedBefore);
        w.dismissMessage();
        o.dismissMessage();
        sameState (*was, own, w, o, "dismissed");
    }

    // Choices made by chance, the same on both, with sound played between.
    Random r (199041);
    for (int round = 0; round < 160; ++round)
    {
        String what;
        switch (r.nextInt (10))
        {
            case 0: case 1: case 2:
            {
                const int i = r.nextInt (wps.size());
                const float v = r.nextFloat();
                what << "knob " << i << " to " << v;
                wps[i]->setValueNotifyingHost (v);
                ops[i]->setValueNotifyingHost (v);
                break;
            }
            case 3:
            {
                const int a = r.nextInt (7);
                what << "articulation " << a;
                w.requestArticulation (a);
                o.requestArticulation (a);
                break;
            }
            case 4:
            {
                what << "settings swapped";
                MemoryBlock mw, mo;
                was->getStateInformation (mw);
                own.getStateInformation (mo);
                if (r.nextBool()) std::swap (mw, mo);
                own.setStateInformation (mw.getData(), (int) mw.getSize());
                was->setStateInformation (mo.getData(), (int) mo.getSize());
                break;
            }
            case 5:
            {
                const auto m = handWritten (r, w.getParameters());
                what << "hand-written " << m.toBase64Encoding().substring (0, 20);
                own.setStateInformation (m.getData(), (int) m.getSize());
                was->setStateInformation (m.getData(), (int) m.getSize());
                break;
            }
            case 6:
            {
                const int note = 36 + r.nextInt (60);
                what << "key " << note << " clicked";
                w.keyboardState.noteOn (1, note, 0.7f);
                o.keyboardState.noteOn (1, note, 0.7f);
                CHECK_EQ (o.keyboardState.isNoteOnForChannels (0xffff, note), w.keyboardState.isNoteOnForChannels (0xffff, note));
                break;
            }
            case 7:
            {
                what << "keys let go";
                w.keyboardState.allNotesOff (0);
                o.keyboardState.allNotesOff (0);
                break;
            }
            default: what << "played"; break;
        }
        settle (w, o);
        sameState (*was, own, w, o, what);

        // A block or two of notes, pedal, bends and controllers.
        for (int b = 0; b < 1 + r.nextInt (3); ++b)
        {
            MidiBuffer m;
            for (int e = r.nextInt (4); --e >= 0;)
            {
                const int at = r.nextInt (512);
                switch (r.nextInt (6))
                {
                    case 0: case 1: m.addEvent (MidiMessage::noteOn (1, 36 + r.nextInt (60), (uint8) (1 + r.nextInt (127))), at); break;
                    case 2: m.addEvent (MidiMessage::noteOff (1, 36 + r.nextInt (60)), at); break;
                    case 3: m.addEvent (MidiMessage::controllerEvent (1, r.nextBool() ? 1 : 64, r.nextInt (128)), at); break;
                    case 4: m.addEvent (MidiMessage::pitchWheel (1, r.nextInt (16384)), at); break;
                    default: m.addEvent (MidiMessage::noteOn (1, 24 + r.nextInt (8), (uint8) 100), at); break;   // a keyswitch
                }
            }
            const auto d = play (*was, own, m, 512);
            CHECK (d.same (1.0e-2));
            if (! d.same (1.0e-2)) std::printf ("    round %d (%s): %g apart, the loudest %g\n", round, what.toRawUTF8(), d.worst, d.loudest);
            for (int n = 0; n < 128; ++n)
                CHECK_EQ (o.keyboardState.isNoteOnForChannels (0xffff, n), w.keyboardState.isNoteOnForChannels (0xffff, n));
        }
    }

    // An export: a small instrument, every articulation, said the same (but for its folder).
    {
        for (auto [id, value] : { std::pair { "layers", 1.0f }, { "roundRobins", 1.0f }, { "lowKey", 60.0f }, { "highKey", 61.0f } })
        {
            const auto* p = dynamic_cast<RangedAudioParameter*> (w.apvts.getParameter (id));
            const float v = p->convertTo0to1 (value);
            for (int i = 0; i < wps.size(); ++i)
                if (dynamic_cast<HostedAudioProcessorParameter*> (wps[i])->getParameterID() == id)
                {
                    wps[i]->setValueNotifyingHost (v);
                    ops[i]->setValueNotifyingHost (v);
                }
        }
        settle (w, o);
        const auto fa = folder.getChildFile ("was"), fb = folder.getChildFile ("own");
        fa.createDirectory();
        fb.createDirectory();
        w.startExport (fa, true);
        o.startExport (kf::File (fb.getFullPathName().toStdString()), true);
        CHECK_EQ (messageOf (o.getMessage()), messageOf (w.getMessage()));
        settle (w, o);
        CHECK_EQ (messageOf (o.getMessage()).replace (fb.getFullPathName(), "<folder>"),
                  messageOf (w.getMessage()).replace (fa.getFullPathName(), "<folder>"));
        CHECK (! messageOf (o.getMessage()).contains ("[warning]"));
    }
    folder.deleteRecursively();
}
