// Instant Virtual Instrument as Kalibre's own copy (stage 6, decision 0199,
// layer 4), checked against the original (KallumS/Instant-Virtual-Instrument),
// which the tests still build. On the Mac, the original's samples to the last
// bit; elsewhere Kalibre's FFT is within a ten-thousandth of JUCE's, not the
// same bits, so the sound is held close instead.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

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
   #if KF_MAC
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
    // Off the Mac within 1% of the loudest played yet: a quiet block, a note's
    // last tail, is judged by the instrument's own level, not by its own
    // (Windows and Linux round the two copies' sums a hair apart, a
    // hundred-thousandth of full scale; corrected 14 December, the test new).
    Random r (199041);
    double loudestYet = 0;
    auto alike = [&loudestYet] (const Apart& d)
    {
        loudestYet = std::max (loudestYet, d.loudest);
        return d.sizeA == d.sizeB && (exact ? d.worst == 0 : d.worst <= 1.0e-2 * std::max (loudestYet, 1.0e-9));
    };
    // Clicks on the keyboard go into the next block spread by the millisecond each
    // was made in (JUCE's MidiKeyboardState, and Kalibre's as it): both copies'
    // clicked in the same one, just after the clock moves on, or a let-go that
    // crosses into the next in one copy lands 256 samples later in it (CI's Linux;
    // corrected 15 December, the test new).
    const auto justAfterATick = []
    {
        const auto now = Time::getMillisecondCounter();
        while (Time::getMillisecondCounter() == now) {}
    };
    for (int round = 0; round < 160; ++round)
    {
        String what;
        bool mayRebuild = false;
        switch (r.nextInt (10))
        {
            case 0: case 1: case 2:
            {
                const int i = r.nextInt (wps.size());
                const float v = r.nextFloat();
                what << "knob " << i << " to " << v;
                mayRebuild = true;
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
                mayRebuild = true;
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
                mayRebuild = true;
                own.setStateInformation (m.getData(), (int) m.getSize());
                was->setStateInformation (m.getData(), (int) m.getSize());
                break;
            }
            case 6:
            {
                const int note = 36 + r.nextInt (60);
                what << "key " << note << " clicked";
                justAfterATick();
                w.keyboardState.noteOn (1, note, 0.7f);
                o.keyboardState.noteOn (1, note, 0.7f);
                CHECK_EQ (o.keyboardState.isNoteOnForChannels (0xffff, note), w.keyboardState.isNoteOnForChannels (0xffff, note));
                break;
            }
            case 7:
            {
                what << "keys let go";
                justAfterATick();
                w.keyboardState.allNotesOff (0);
                o.keyboardState.allNotesOff (0);
                break;
            }
            default: what << "played"; break;
        }
        settle (w, o);
        // A rebuilt instrument is taken by the sound only once the last one let go of
        // has been thrown away, by each copy's own 5-a-second timer (the original's
        // SynthEngine::swapInstrumentIfPending, the same in both): a time for both to
        // have run, or one takes it a block before the other (CI's Mac, Release;
        // corrected 15 December, the test new).
        if (mayRebuild) MessageManager::getInstance()->runDispatchLoopUntil (250);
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
            const bool ok = alike (d);
            CHECK (ok);
            if (! ok) std::printf ("    round %d (%s): %g apart, the loudest %g (%g yet)\n", round, what.toRawUTF8(), d.worst, d.loudest, loudestYet);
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

#include "Plugin/PluginEditor.h"   // the original's window
#include "Ivi/IviPanel.h"          // Kalibre's own copy
#include "UiJuce.h"
#include "DrawJuce.h"

namespace uikf = kal::uikf;

namespace
{
// Words measured as the app measures them (its JUCE shaper; the plain guess without it).
struct AppMeasurer
{
    kf::draw::Measurer& was = kf::draw::measurer();
    AppMeasurer() { kf::draw::setMeasurer (&kal::juceMeasurer()); }
    ~AppMeasurer() { kf::draw::setMeasurer (&was); }
};

String said (const kf::String& s) { return String::fromUTF8 (s.toStdString().c_str()); }
String boxOf (kf::draw::Rect r) { return String (r.x, 2) + "," + String (r.y, 2) + " " + String (r.w, 2) + "x" + String (r.h, 2); }
String boxOf (juce::Rectangle<int> r, float s) { return boxOf (kf::draw::Rect { (float) r.getX() * s, (float) r.getY() * s, (float) r.getWidth() * s, (float) r.getHeight() * s }); }

MouseEvent mouseAt (Component& c, juce::Point<float> p, bool down)
{
    return MouseEvent (Desktop::getInstance().getMainMouseSource(), p, down ? ModifierKeys (ModifierKeys::leftButtonModifier) : ModifierKeys(),
                       MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, Time::getCurrentTime(), p, Time::getCurrentTime(), 1, false);
}
kf::ui::Mouse ownMouseAt (kf::draw::Point p, bool down)
{
    kf::ui::Mouse m;
    m.position = m.downPosition = p;
    if (down) m.mods = kf::ui::Modifiers (kf::ui::Modifiers::leftButton);
    return m;
}

// Every control of the two windows, side by side, with what it's called.
struct Pair { Component* was; kf::ui::View* own; String what; };
std::vector<Pair> pairsOf (IVIContent& a, own::IviContent& b)
{
    std::vector<Pair> v {
        { &a.loadButton, &b.loadButton, "Load Sample" }, { &a.demoButton, &b.demoButton, "Load Demo Sound" },
        { &a.exportButton, &b.exportButton, "Export SFZ" }, { &a.undoButton, &b.undoButton, "Undo" },
        { &a.dismissButton, &b.dismissButton, "Dismiss" }, { &a.textSize, &b.textSize, "Text size" },
        { &a.waveform, &b.waveform, "waveform" }, { &a.spectrum, &b.spectrum, "spectrum" },
        { &a.zoneMap, &b.zoneMap, "zone map" }, { &a.keyboard, &b.keyboard, "keyboard" },
        { &a.mapping, &b.mapping, "Mapping" }, { &a.timbre, &b.timbre, "Timbre" }, { &a.dynamics, &b.dynamics, "Dynamics" },
        { &a.shape, &b.shape, "Shape" }, { &a.output, &b.output, "Output" },
    };
    for (int i = 0; i < a.articulationButtons.size(); ++i)
        v.push_back ({ a.articulationButtons[i], b.articulationButtons[(size_t) i].get(), a.articulationButtons[i]->getButtonText() });
    IVIContent::Group* ga[] { &a.mapping, &a.timbre, &a.dynamics, &a.shape, &a.output };
    own::IviContent::Group* gb[] { &b.mapping, &b.timbre, &b.dynamics, &b.shape, &b.output };
    for (int g = 0; g < 5; ++g)
        for (size_t i = 0; i < std::min (ga[g]->cells.size(), gb[g]->cells.size()); ++i)
            v.push_back ({ ga[g]->cells[i].comp, gb[g]->cells[i].comp, ga[g]->title + " > " + ga[g]->cells[i].label->getText() });
    return v;
}

// The same places, both laid out for this width at this Text Size.
void sameLayout (IVIContent& a, own::IviContent& b, int width, float s, const String& when)
{
    const int ha = a.layout (width), hb = b.layout (width);
    CHECK_EQ (hb, ha);
    int wrong = 0;
    for (auto& p : pairsOf (a, b))
    {
        CHECK_EQ (p.own->isVisible(), p.was->isVisible());
        if (! p.was->isVisible()) continue;
        const auto want = boxOf (p.was->getBounds(), s), got = boxOf (p.own->bounds());
        CHECK_EQ (got, want);
        if (got != want && ++wrong <= 3) std::printf ("    %s at %d, %d%%, %s\n", p.what.toRawUTF8(), width, (int) std::lround (s * 100), when.toRawUTF8());
    }
    CHECK_EQ (boxOf (b.textSizeLabelBox), boxOf (a.textSizeLabel.getBounds(), 1.0f));
}

// JUCE's keyboard finds the key under a point (remappedXYToNote) privately, and only
// for a window that's frontmost on the screen at that point: the test calls the
// finder itself, as the original's keyboard would for a window nothing covers. (An
// explicit instantiation may name a private member: the usual way for a test.)
using RemapFn = KeyboardComponentBase::NoteAndVelocity (KeyboardComponentBase::*) (juce::Point<float>) const;
RemapFn remapped();
template <RemapFn F> struct Remapped { friend RemapFn remapped() { return F; } };
template struct Remapped<&KeyboardComponentBase::remappedXYToNote>;

KeyboardComponentBase::NoteAndVelocity originalNoteAt (KeyboardComponentBase& k, juce::Point<float> p)
{
    if (! k.getLocalBounds().toFloat().contains (p)) return { -1, 0.0f };
    return (k.*remapped()) (p);   // no scroll buttons: no offset
}

// Two pictures, how many pixels differ, and by more than 8 shades.
std::pair<int, int> differences (const Image& a, const Image& b)
{
    int differ = 0, beyond = 0;
    for (int y = 0; y < jmin (a.getHeight(), b.getHeight()); ++y)
        for (int x = 0; x < jmin (a.getWidth(), b.getWidth()); ++x)
        {
            const auto p = a.getPixelAt (x, y), q = b.getPixelAt (x, y);
            if (p == q) continue;
            ++differ;
            if (std::abs (p.getRed() - q.getRed()) > 8 || std::abs (p.getGreen() - q.getGreen()) > 8 || std::abs (p.getBlue() - q.getBlue()) > 8) ++beyond;
        }
    return { differ, beyond };
}
} // namespace

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's window, Kalibre's own copy, is the original's: laid out alike at every width and Text Size, the same words, tips and choices, its controls tied to the same settings, its keyboard and zone map played alike, and drawn alike")
{
    auto was = originalIvi();
    auto& w = static_cast<IVIProcessor&> (was->inner());
    OwnProcessor own (std::make_unique<own::IviDevice>());
    auto& o = *kfOf<own::IviDevice> (&own);
    w.loadDemo();
    o.loadDemo();
    settle (w, o);

    const AppMeasurer measurer;
    ::ivi::theme::LookAndFeel lnf;
    IVIContent a (w);
    a.setLookAndFeel (&lnf);
    a.setVisible (true);   // as in its window: a hidden one finds no key under the mouse
    float scale = 1.0f;
    own::IviLook look;
    own::IviContent b (o, scale);
    b.setLook (&look);
    auto at = [&] (float s)
    {
        scale = look.scale = s;
        b.setLook (&look);
    };

    // The same words: on the buttons, over the controls, in their tips, heard by a screen reader; the same choices.
    for (auto& p : pairsOf (a, b))
    {
        CHECK_EQ (said (p.own->getTooltip()), dynamic_cast<SettableTooltipClient*> (p.was) != nullptr ? dynamic_cast<SettableTooltipClient*> (p.was)->getTooltip() : String());
        if (dynamic_cast<ivi::ui::WaveformView*> (p.was) == nullptr && dynamic_cast<ivi::ui::SpectrumView*> (p.was) == nullptr
            && dynamic_cast<IVIContent::Group*> (p.was) == nullptr && p.was->getTitle().isNotEmpty())
            CHECK_EQ (said (p.own->title()), p.was->getTitle());
        if (auto* bw = dynamic_cast<Button*> (p.was))
            CHECK_EQ (said (dynamic_cast<kf::ui::Button*> (p.own)->getButtonText()), bw->getButtonText());
        if (auto* cw = dynamic_cast<ComboBox*> (p.was))
        {
            auto* co = dynamic_cast<kf::ui::ComboBox*> (p.own);
            CHECK_EQ (co->getNumItems(), cw->getNumItems());
            for (int i = 0; i < std::min (co->getNumItems(), cw->getNumItems()); ++i)
            {
                CHECK_EQ (said (co->getItemText (i)), cw->getItemText (i));
                CHECK_EQ (co->getItemId (i), cw->getItemId (i));
            }
        }
    }
    IVIContent::Group* ga[] { &a.mapping, &a.timbre, &a.dynamics, &a.shape, &a.output };
    own::IviContent::Group* gb[] { &b.mapping, &b.timbre, &b.dynamics, &b.shape, &b.output };
    for (int g = 0; g < 5; ++g)
    {
        CHECK_EQ (said (gb[g]->title), ga[g]->title);
        CHECK_EQ (gb[g]->cells.size(), ga[g]->cells.size());
        for (size_t i = 0; i < std::min (ga[g]->cells.size(), gb[g]->cells.size()); ++i)
        {
            CHECK_EQ (said (gb[g]->cells[i].name), ga[g]->cells[i].label->getText());
            CHECK_EQ (gb[g]->cells[i].width, ga[g]->cells[i].width);
        }
    }

    // The controls show the settings, and the settings follow the controls, both ways.
    auto sameControls = [&] (const String& when)
    {
        for (auto& p : pairsOf (a, b))
        {
            if (auto* sw = dynamic_cast<Slider*> (p.was))
            {
                auto* so = dynamic_cast<kf::ui::Slider*> (p.own);
                CHECK_EQ ((float) so->getValue(), (float) sw->getValue());
                CHECK_EQ (said (so->boxText()), sw->getTextFromValue (sw->getValue()));
                if ((float) so->getValue() != (float) sw->getValue()) std::printf ("    %s (%s)\n", p.what.toRawUTF8(), when.toRawUTF8());
            }
            else if (auto* cw = dynamic_cast<ComboBox*> (p.was))
                CHECK_EQ (dynamic_cast<kf::ui::ComboBox*> (p.own)->getSelectedItemIndex(), cw->getSelectedItemIndex());
            else if (auto* tw = dynamic_cast<ToggleButton*> (p.was))
                CHECK_EQ (dynamic_cast<kf::ui::Button*> (p.own)->getToggleState(), tw->getToggleState());
        }
        sameState (*was, own, w, o, when);
    };
    sameControls ("at first");
    {
        Random r (1199);
        const auto& wps = was->getParameters();
        const auto& ops = own.getParameters();
        auto pairs = pairsOf (a, b);
        for (int round = 0; round < 120; ++round)
        {
            if (r.nextBool())
            {
                // a setting changed from outside: the host, automation
                const int i = r.nextInt (wps.size());
                const float v = r.nextFloat();
                wps[i]->setValueNotifyingHost (v);
                ops[i]->setValueNotifyingHost (v);
            }
            else
            {
                // a control moved in the window
                auto& p = pairs[(size_t) r.nextInt ((int) pairs.size())];
                if (auto* sw = dynamic_cast<Slider*> (p.was))
                {
                    const double q = r.nextDouble();
                    auto* so = dynamic_cast<kf::ui::Slider*> (p.own);
                    sw->setValue (sw->proportionOfLengthToValue (q), sendNotificationSync);
                    so->setValue (so->proportionOfLengthToValue (q), kf::ui::Slider::Notify::sync);
                }
                else if (auto* cw = dynamic_cast<ComboBox*> (p.was))
                {
                    const int i = r.nextInt (cw->getNumItems());
                    cw->setSelectedItemIndex (i, sendNotificationSync);
                    dynamic_cast<kf::ui::ComboBox*> (p.own)->setSelectedItemIndex (i, kf::ui::ComboBox::Notify::sync);
                }
                else if (auto* tw = dynamic_cast<ToggleButton*> (p.was))
                {
                    const bool on = ! tw->getToggleState();
                    tw->setToggleState (on, sendNotificationSync);
                    dynamic_cast<kf::ui::Button*> (p.own)->setToggleState (on, true);
                }
                else
                    continue;
            }
            settle (w, o);
            sameControls ("round " + String (round));
        }
    }

    // Laid out alike: every width, every Text Size, with no message, a message with Undo, a warning.
    for (int state = 0; state < 3; ++state)
    {
        if (state == 1) { w.makeNewTakes(); o.makeNewTakes(); }
        if (state == 2) { w.loadSampleFile (File ("/no/such/sample.wav")); o.loadSampleFile (kf::File ("/no/such/sample.wav")); }
        if (state == 0) { w.dismissMessage(); o.dismissMessage(); }
        settle (w, o);
        a.refreshFromProcessor();
        b.refreshFromProcessor();
        CHECK_EQ (messageOf (b.shown()), messageOf (o.getMessage()));
        for (float s : { 1.0f, 1.25f, 1.5f, 2.0f })
        {
            at (s);
            for (int width : { 560, 640, 760, 899, 900, 1100, 1320, 1700, 2400 })
                sameLayout (a, b, width, s, "message " + String (state));
        }
    }
    at (1.0f);
    w.dismissMessage();
    o.dismissMessage();
    settle (w, o);
    a.refreshFromProcessor();
    b.refreshFromProcessor();

    // The keyboard: the same keys in the same places, a press found on the same key at
    // the same strength, and played by the mouse as JUCE's MidiKeyboardComponent plays
    // (its updateNoteUnderMouse, one finger).
    for (float s : { 1.0f, 1.5f })
    {
        at (s);
        for (int width : { 560, 1320 })
        {
            a.setBounds (0, 0, width, a.layout (width));
            b.layout (width);
            for (int note = own::ui::KeyboardView::rangeStart; note <= own::ui::KeyboardView::rangeEnd; ++note)
                CHECK_EQ (boxOf (b.keyboard.rectangleForKey (note)), boxOf (kf::draw::Rect { a.keyboard.getRectangleForKey (note).getX(), a.keyboard.getRectangleForKey (note).getY(),
                                                                                             a.keyboard.getRectangleForKey (note).getWidth(), a.keyboard.getRectangleForKey (note).getHeight() }));
            for (float y = -2.0f; y < 84.0f; y += 3.0f)
                for (float x = -3.0f; x < (float) width; x += 1.7f)
                {
                    const auto nw = originalNoteAt (a.keyboard, { x, y });
                    const auto no = b.keyboard.noteAt ({ x, y });
                    CHECK_EQ (no.note, nw.note);
                    CHECK_EQ (no.velocity, nw.velocity);
                }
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
            Random r (width);
            for (int i = 0; i < 200; ++i)
            {
                const juce::Point<float> p { r.nextFloat() * (float) (width - 24), r.nextFloat() * 84.0f - 2.0f };
                const int kind = r.nextInt (3);
                if (kind == 0)      { if (originalNoteAt (a.keyboard, p).note >= 0) press (p, true); b.keyboard.mouseDown (ownMouseAt ({ p.x * s, p.y * s }, true)); }
                else if (kind == 1) { if (originalNoteAt (a.keyboard, p).note >= 0) press (p, true); b.keyboard.mouseDrag (ownMouseAt ({ p.x * s, p.y * s }, true)); }
                else                { press (p, false); b.keyboard.mouseUp (ownMouseAt ({ p.x * s, p.y * s }, false)); }
                for (int note = 0; note < 128; ++note)
                    CHECK_EQ (o.keyboardState.isNoteOn (1, note), w.keyboardState.isNoteOn (1, note));
                // the same notes and strengths reach the sound (where in the block follows the
                // clock when each was clicked, a moment apart here: not compared)
                MidiBuffer mw;
                kf::midi::Buffer mo;
                w.keyboardState.processNextMidiBuffer (mw, 0, 64, true);
                o.keyboardState.processNextMidiBuffer (mo, 0, 64, true);
                std::vector<String> ew, eo;
                for (const auto m : mw) ew.push_back (String::toHexString (m.data, m.numBytes));
                for (const auto m : mo) { eo.push_back (String::toHexString (m.data, m.numBytes)); CHECK (m.samplePosition >= 0 && m.samplePosition < 64); }
                CHECK_EQ (StringArray (eo.data(), (int) eo.size()).joinIntoString ("; "), StringArray (ew.data(), (int) ew.size()).joinIntoString ("; "));
            }
            press ({ 1.0f, 1.0f }, false);
            b.keyboard.mouseUp (ownMouseAt ({ 1.0f, 1.0f }, false));
            b.keyboard.mouseExit (ownMouseAt ({ -10.0f, -10.0f }, false));   // the pointer gone, as for the original here
        }
    }
    at (1.0f);

    // The zone map: the same tip at every place, a cell heard alike, the keys moving its cursor alike.
    for (int width : { 700, 1320 })
    {
        a.setBounds (0, 0, width, a.layout (width));
        b.layout (width);
        for (float y = 0.0f; y < (float) a.zoneMap.getHeight(); y += 4.0f)
            for (float x = 0.0f; x < (float) a.zoneMap.getWidth(); x += 3.3f)
            {
                a.zoneMap.mouseMove (mouseAt (a.zoneMap, { x, y }, false));
                b.zoneMap.mouseMove (ownMouseAt ({ x, y }, false));
                CHECK_EQ (said (b.zoneMap.getTooltip()), a.zoneMap.getTooltip());
            }
        Random r (width + 1);
        for (int i = 0; i < 60; ++i)
        {
            const juce::Point<float> p { r.nextFloat() * (float) a.zoneMap.getWidth(), r.nextFloat() * (float) a.zoneMap.getHeight() };
            a.zoneMap.mouseDown (mouseAt (a.zoneMap, p, true));
            b.zoneMap.mouseDown (ownMouseAt ({ p.x, p.y }, true));
            for (int note = 0; note < 128; ++note)
                CHECK_EQ (o.keyboardState.isNoteOn (1, note), w.keyboardState.isNoteOn (1, note));
            a.zoneMap.mouseUp (mouseAt (a.zoneMap, p, false));
            b.zoneMap.mouseUp (ownMouseAt ({ p.x, p.y }, false));
        }
        using K = kf::ui::Key;
        for (auto [jk, ok] : { std::pair { KeyPress::leftKey, (int) K::left }, { KeyPress::rightKey, (int) K::right }, { KeyPress::upKey, (int) K::up },
                               { KeyPress::downKey, (int) K::down }, { KeyPress::spaceKey, (int) K::space }, { KeyPress::returnKey, (int) K::enter }, { 'x', (int) 'x' } })
            for (int n = 0; n < 3; ++n)
            {
                CHECK_EQ (b.zoneMap.keyPressed (K (ok)), a.zoneMap.keyPressed (KeyPress (jk)));
                CHECK_EQ (said (b.zoneMap.getTooltip()), a.zoneMap.getTooltip());
                for (int note = 0; note < 128; ++note)
                    CHECK_EQ (o.keyboardState.isNoteOn (1, note), w.keyboardState.isNoteOn (1, note));
            }
        w.keyboardState.allNotesOff (0);
        o.keyboardState.allNotesOff (0);
    }

    // The articulation buttons: the chosen one lit, their tips naming the keyswitch.
    for (int art : { 3, 0, 8 })
    {
        w.requestArticulation (art);
        o.requestArticulation (art);
        play (*was, own, {}, 64);
        a.tick();
        b.tick();
        for (int i = 0; i < a.articulationButtons.size(); ++i)
        {
            CHECK_EQ (b.articulationButtons[(size_t) i]->getToggleState(), a.articulationButtons[i]->getToggleState());
            CHECK_EQ (said (b.articulationButtons[(size_t) i]->getTooltip()), a.articulationButtons[i]->getTooltip());
        }
    }

    // Drawn alike: the same picture but for the edges of words and knobs.
    for (float s : { 1.0f, 1.5f })
        for (int width : { 700, 1320 })
        {
            at (s);
            const int h = a.layout (width);
            b.layout (width);
            a.setBounds (0, 0, width, h);
            b.setBounds (0, 0, (float) width * s, (float) h * s);
            a.setTransform (AffineTransform::scale (s));
            Component holder;
            holder.setSize ((int) std::lround ((float) width * s), (int) std::lround ((float) h * s));
            holder.addAndMakeVisible (a);
            uikf::JuceView carrier (b);
            const auto pw = holder.createComponentSnapshot (holder.getLocalBounds(), true, 1.0f);
            const auto po = carrier.createComponentSnapshot (carrier.getLocalBounds(), true, 1.0f);
            holder.removeChildComponent (&a);
            a.setTransform ({});
            CHECK_EQ (po.getWidth(), pw.getWidth());
            CHECK_EQ (po.getHeight(), pw.getHeight());
            const auto [differ, beyond] = differences (pw, po);
            std::printf ("  Instant Virtual Instrument at %d, %d%%: %d pixels differ, %d beyond 8 shades, of %d\n",
                         width, (int) std::lround (s * 100), differ, beyond, pw.getWidth() * pw.getHeight());
            if (auto* to = std::getenv ("KALIBRE_OWN_PICTURES"))
                for (auto [picture, who] : { std::pair { pw, "original" }, std::pair { po, "own" } })
                {
                    FileOutputStream out (File (to).getChildFile ("ivi-" + String (width) + "-" + String ((int) std::lround (s * 100)) + "-" + who + ".png"));
                    out.setPosition (0);
                    out.truncate();
                    PNGImageFormat().writeImageToStream (picture, out);
                }
            CHECK (beyond * 50 <= pw.getWidth() * pw.getHeight());
        }
    a.setLookAndFeel (nullptr);
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's window, Kalibre's own copy, zooms and scrolls as the original's: Text Size by its menu and keys, remembered, Esc, the scroll bar, files dropped, the export menu and its folder")
{
    OwnProcessor own (std::make_unique<own::IviDevice>());
    auto& o = *kfOf<own::IviDevice> (&own);
    const AppMeasurer measurer;
    IVIProcessor w;
    IVIContent a (w);
    ::ivi::theme::LookAndFeel lnf;
    a.setLookAndFeel (&lnf);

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
        CHECK_EQ (asked.second, (int) std::lround ((float) a.layout (1320) * 2.0f));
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
                auto fit = [&] (int available) { const int cw = std::max (IVIContent::minimumWidth, (int) ((float) available / s)); return std::pair { cw, a.layout (cw) }; };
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
            for (auto& f : files) want = want || File (said (f)).hasFileExtension ("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
            CHECK_EQ (panel.interestedInFiles (files), want);
        }
        panel.filesDropped ({ "/no/such/sound.txt" }, {});
        w.loadSampleFile (File ("/no/such/sound.txt"));
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_EQ (messageOf (o.getMessage()), messageOf (w.getMessage()));

       #if KF_MAC
        // The export menu, held as the tests hold the Mac's own, and the folder it asks for.
        if (uikf::ownMenus() && uikf::ownFilePanels())
        {
            panel.showExportMenu();
            auto* menu = uikf::heldMenu();
            CHECK (menu != nullptr);
            if (menu != nullptr)
            {
                CHECK_EQ (menu->getNumItems(), 2);
                CHECK_EQ (said (menu->items()[0].text), String::fromUTF8 ("Export This Articulation (Sustain)…"));
                CHECK_EQ (menu->items()[0].id, 1);
                CHECK_EQ (said (menu->items()[1].text), String::fromUTF8 ("Export All Articulations…"));
                CHECK_EQ (menu->items()[1].id, 2);
                uikf::chooseInHeldMenu (2);
                MessageManager::getInstance()->runDispatchLoopUntil (20);
                auto* asked = uikf::heldFilePanel();
                CHECK (asked != nullptr);
                if (asked != nullptr)
                {
                    CHECK (asked->kind == kf::ui::FilePanel::Kind::folder);
                    CHECK_EQ (said (asked->title), String ("Choose a Folder for the Library"));
                    uikf::answerHeldFilePanel ({});
                }
            }
            panel.getContent().loadButton.triggerClick();
            MessageManager::getInstance()->runDispatchLoopUntil (20);
            auto* asked = uikf::heldFilePanel();
            CHECK (asked != nullptr);
            if (asked != nullptr)
            {
                CHECK (asked->kind == kf::ui::FilePanel::Kind::open);
                CHECK_EQ (said (asked->title), String ("Choose a Sample"));
                CHECK_EQ (said (asked->patterns), String ("*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3"));
                uikf::answerHeldFilePanel ({});
            }
        }
       #endif
    }
    own::IviPanel::recallTextSize = recallWas;
    own::IviPanel::rememberTextSize = rememberWas;
    a.setLookAndFeel (nullptr);
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's keyboard, Kalibre's own copy, plays from the computer's letter keys as the original's: the same keys taken, each note held while its key is, at JUCE's notes and strength, let go with Shift or when the keys go elsewhere")
{
    auto was = originalIvi();
    auto& w = static_cast<IVIProcessor&> (was->inner());
    OwnProcessor own (std::make_unique<own::IviDevice>());
    auto& o = *kfOf<own::IviDevice> (&own);
    ::ivi::theme::LookAndFeel lnf;
    IVIContent a (w);
    a.setLookAndFeel (&lnf);
    float scale = 1.0f;
    own::IviLook look;
    own::IviContent b (o, scale);
    b.setLook (&look);

    // The same keys taken, by character, with and without modifiers.
    int differ = 0, taken = 0;
    for (int c = 0x20; c < 0x7f; ++c)
        for (int mods : { 0, (int) juce::ModifierKeys::shiftModifier, (int) juce::ModifierKeys::commandModifier })
        {
            const int code = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
            const bool theirs = a.keyboard.keyPressed (juce::KeyPress (c, juce::ModifierKeys (mods), 0));
            const bool ours = b.keyboard.keyPressed (kf::ui::Key (code, kf::ui::Modifiers (mods), 0));
            differ += theirs == ours ? 0 : 1;
            taken += ours ? 1 : 0;
        }
    std::printf ("    %d keys taken, %d differ\n", taken, differ);
    CHECK_EQ (differ, 0);
    CHECK_EQ (taken, 33);   // its 16 letters in either case, and ";"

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
