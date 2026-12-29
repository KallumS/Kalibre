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


#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{
namespace refs = kal::testing::references;
namespace own = kal::ivi;

using refs::exact;
using refs::text;
using refs::number;
using refs::Summary;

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

// Every number of an analysis, a run each, compared with the original's within a
// thousandth of the loudest of them all.
void analyses (Original& k, const own::SpectralModel& b)
{
    k.numbers ("analysis", samplesOf (b.source), 1.0e-3);
    k.numbers ("analysis", b.f0Ratio, 1.0e-3);
    k.numbers ("analysis", b.ratio, 1.0e-3);
    k.numbers ("analysis", b.logRatio, 1.0e-3);
    k.numbers ("analysis", b.envDb, 1.0e-3);
    k.numbers ("analysis", b.fineDb, 1.0e-3);
    k.numbers ("analysis", b.slopeA, 1.0e-3);
    k.numbers ("analysis", b.slopeB, 1.0e-3);
    k.numbers ("analysis", b.noiseAmp, 1.0e-3);
    k.numbers ("analysis", b.level, 1.0e-3);
    k.numbers ("analysis", b.loopGain, 1.0e-3);
    k.numbers ("analysis", b.bandLo, 1.0e-3);
    k.numbers ("analysis", b.bandHi, 1.0e-3);
    k.numbers ("analysis", b.bandCentre, 1.0e-3);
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
        const auto made = samplesOf (own::makeDemoSample (oo));
        CHECK (! made.empty());
        k.numbers ("demo", made, 0.0);   // no FFT in it: the same everywhere
    }

    // Its analysis of the demo, and of a plucked one with its root given.
    const auto demo = own::makeDemoSample();
    auto analysedOwn = own::SpectralAnalyzer::analyse (demo, 48000.0);
    CHECK (analysedOwn != nullptr);
    if (analysedOwn == nullptr) return;
    {
        const auto& b = *analysedOwn;
        k.same (b.pitched);
        k.same (b.numFrames);
        k.same (b.numPartials);
        k.same (b.numBands);
        k.same (b.fftSize);
        k.same (b.onsetFrame);
        k.same (b.attackEndFrame);
        k.same (b.loopStartFrame);
        k.same (b.loopEndFrame);
        k.same (b.decaying);
        k.numbers ("root", std::vector<float> { b.rootMidi }, 1.0e-5);   // within a thousandth of a semitone
        analyses (k, b);
    }
    {
        own::DemoOptions plucked;
        plucked.plucked = true;
        plucked.f0 = 330.0;
        const auto p = own::makeDemoSample (plucked);
        own::AnalysisOptions oo; oo.forcedRootMidi = 64.0f; oo.maxPartials = 60; oo.numBands = 16;
        auto b = own::SpectralAnalyzer::analyse (p, 48000.0, oo);
        CHECK (b != nullptr);
        if (b == nullptr) return;
        k.same (b->decaying);
        k.same (b->rootForced);
        k.same (b->numFrames);
        analyses (k, *b);
        // Cancelled part way: nothing, both.
        int calls = 0;
        CHECK (own::SpectralAnalyzer::analyse (p, 48000.0, oo, [&] (float) { return ++calls < 3; }) == nullptr);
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
        k.same ((int) io->zones.size());
        for (int layer = 0; layer < bo.numLayers; ++layer)
            k.same (text (own::Instrument::layerName (layer, bo.numLayers)));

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
            kf::audio::Buffer<float> outOwn (2, block);
            eo.process (outOwn, mo);
            const auto played = samplesOf (outOwn);
            for (auto v : played) loudest = std::max (loudest, (double) std::abs (v));
            k.numbers (sound, played, 1.0e-2);
            k.same (eo.getArticulation());
            k.same (eo.getActiveVoiceCount());
            k.same (eo.getLastKeyswitchNote());
            if (exact) k.same ((int) eo.getPlayheadFrame());
            eo.collectGarbage();
        }
        CHECK (loudest > 0.001);
    }
}

// The held notes' WAVs, looped since the original's 0.2.1, and the SFZ that says where, aren't
// held to the original's kept answers (made before): the tests below hold them to what they're for.
TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's export, Kalibre's own copy, writes the original's files, every pizzicato's WAV to the byte, and says the same")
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
    auto ownBytes = [] (const kf::File& f) { std::string b; f.loadFileAsData (b); return b; };
    k.same (ro.ok);
    k.same (ro.filesWritten);
    k.same (ro.clippedFiles);
    k.same (text (ro.message.replace (oo.parentFolder.getFullPathName(), "<folder>")));
    k.same (text (ro.sfzFile.getFileName()));
    int compared = 0;
    auto written = ro.sfzFile.getParentDirectory().getChildFile ("samples").findChildFiles (kf::File::findFiles, false, "*.wav");
    std::sort (written.begin(), written.end(), [] (const kf::File& a, const kf::File& b) { return a.getFileName() < b.getFileName(); });
    k.same ((int) written.size());
    for (const auto& f : written)
    {
        ++compared;
        if (! f.getFileName().contains ("Pizzicato")) continue;
        k.same (text (f.getFileName()));
        k.bytes (ownBytes (f));
    }
    CHECK_EQ (compared, ro.filesWritten);
    root.deleteRecursively();
}

//==============================================================================
#include "AudioFormats.h"
#include "Base64.h"

namespace
{
std::string savedBy (const kal::DeviceInstance& d)
{
    const auto state = d.get().getState();
    return text (kf::base64::blockToText (state.data(), state.size()));   // as JUCE's MemoryBlock writes it
}
std::string messageOf (const own::IviDevice::Message& m) { return text (m.text) + (m.warning ? " [warning]" : "") + (m.canUndo ? " [undo]" : ""); }

own::IviDevice& iviOf (kal::DeviceInstance& d) { return static_cast<own::IviDevice&> (d.get()); }

// Messages run until both have finished what they started (analysis, export).
void settle (own::IviDevice& o)
{
    kf::messages::runDispatchLoopUntil (20);
    const auto until = kf::time::msCounter() + 120000;
    auto busy = [&]
    {
        return o.isAnalysing() || o.isExporting();
    };
    while (busy() && kf::time::msCounter() < until)
        kf::messages::runDispatchLoopUntil (10);
    kf::messages::runDispatchLoopUntil (20);
}

// Everything the window and the graph can read of the two.
void sameState (Original& k, kal::DeviceInstance& own)
{
    auto& o = iviOf (own);
    k.same (savedBy (own));
    k.same (messageOf (o.getMessage()));
    k.same (text (o.getSampleName()));
    k.same (o.getModel() != nullptr);
    const auto& ps = own.getParameters();
    for (size_t i = 0; i < ps.size(); ++i)
    {
        const auto id = ps[i]->getParameterID();
        k.same (o.rawValue (id.toRawUTF8()));
        k.same (ps[i]->getValue());
    }
    k.same (o.getEngine().getArticulation());
}

// A block of sound from each.
void play (Original& k, kal::DeviceInstance& own, const kf::midi::Buffer& midi, int n, bool heldToIt = true)
{
    kf::audio::Buffer<float> b (2, n);
    b.clear();
    kf::midi::Buffer mb (midi);
    own.processBlock (b, mb);
    // Off the Mac within 1% of the loudest played: a quiet block, a note's last tail, is
    // judged by the instrument's own level, not by its own (Windows and Linux round the two
    // copies' sums a hair apart, a hundred-thousandth of full scale; corrected 14 December,
    // the test new).
    if (heldToIt) k.numbers ("sound", samplesOf (b), 1.0e-2);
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

    // Described as the plug-in list knew it.
    const auto dn = own.getPluginDescription();
    k.same (text (dn.createIdentifierString()));
    k.same (text (dn.name));
    k.same (text (dn.descriptiveName));
    k.same (text (dn.pluginFormatName));
    k.same (text (dn.manufacturerName));
    k.same (text (dn.category));
    k.same (dn.isInstrument);
    k.same (dn.numInputChannels);
    k.same (dn.numOutputChannels);
    k.same (text (own.getName()));
    k.same (own.acceptsMidi());
    k.same (own.producesMidi());
    k.same (own.isMidiEffect());
    k.same (number (own.getTailLengthSeconds()));
    k.same (own.get().getNumPrograms());
    k.same (text (own.get().getProgramName (0)));
    k.same (own.getTotalNumInputChannels());
    k.same (own.getTotalNumOutputChannels());

    // Every knob, as a host sees it: its id, name, unit, steps, and its words
    // for values across its range, read back.
    const auto& ops = own.getParameters();
    k.same ((int) ops.size());
    for (size_t i = 0; i < ops.size(); ++i)
    {
        auto* b = ops[i];
        k.same (text (b->getParameterID()));
        k.same (text (b->getName (100)));
        k.same (text (b->getLabel()));
        k.same (b->getDefaultValue());
        k.same (b->getValue());
        k.same (b->getNumSteps());
        k.same (b->isDiscrete());
        k.same (b->isBoolean());
        k.same (b->isAutomatable());
        k.same (b->isMetaParameter());
        std::string all;
        for (auto& v : b->getAllValueStrings()) all += text (v) + "|";
        k.same (all);
        for (int n = 0; n <= 64; ++n)
        {
            const float v = (float) n / 64.0f;
            const auto words = b->getText (v, 100);
            k.same (text (words));
            k.same (b->getValueForText (words));
        }
        for (auto* words : { "C4", "c#2", "Auto", "50%", "7 dB", "-3", "nonsense", "" })
            k.same (b->getValueForText (words));
    }
    sameState (k, own);

    // Nothing to play yet: silence, and the messages for a file it can't use.
    own.prepareToPlay (48000.0, 512);
    {
        kf::midi::Buffer m;
        m.addEvent (kf::midi::Message::noteOn (1, 60, (uint8_t) 100), 0);
        play (k, own, m, 512);
    }
    const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-ivi-processor");
    folder.deleteRecursively();
    folder.createDirectory();
    {
        const auto missing = folder.getChildFile ("missing.wav");
        o.loadSampleFile (missing);
        
        settle (o);
        sameState (k, own);
        const auto shortOne = folder.getChildFile ("Short One.wav");
        {
            kf::audio::Buffer<float> b (1, 40);
            for (int i = 0; i < 40; ++i) b.setSample (0, i, std::sin ((float) i));
            writeWav (shortOne, 44100, 1, 16, b);
        }
        o.loadSampleFile (shortOne);
        
        settle (o);
        sameState (k, own);
    }

    // The demo, then a sample of one's own (stereo, plucked, at another rate), Undo back to the demo.
    o.loadDemo();
    
    settle (o);
    sameState (k, own);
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
    
    settle (o);
    sameState (k, own);
    o.undo();
    
    settle (o);
    sameState (k, own);

    // New takes: a new seed by chance on each, so only what's said of it is compared, and Undo brings the old one back.
    {
        const auto seedBefore = o.rawValue (own::params::seed);
        o.makeNewTakes();
        
        settle (o);
        const auto said = o.getMessage();
        CHECK (said.text.startsWith ("New round robins and layer variations, from seed "));
        CHECK (said.text.endsWith ("."));
        CHECK (said.canUndo);
        CHECK (o.rawValue (own::params::seed) != seedBefore);
        CHECK_EQ (said.text.fromLastOccurrenceOf ("seed ", false, false).getIntValue(), (int) o.rawValue (own::params::seed));
        o.undo();
        
        settle (o);
        sameState (k, own);
        CHECK_EQ (o.rawValue (own::params::seed), seedBefore);
        o.dismissMessage();
        
        sameState (k, own);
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
    // In these blocks (counted from the first played, before the rounds) the original had a note
    // stuck: a knob had moved the keyswitches onto its key before it was let go. Put right in its
    // 0.2.1, so its answers there, made before, were taken out; with that one line put back as it
    // was, all six were the same to the bit (29 December).
    const std::set<int> noteStuckInTheOriginal { 228, 229, 230, 231, 232, 233 };
    int block = 1;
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
                
                ops[(size_t) i]->setValueNotifyingHost (v);
                break;
            }
            case 3:
            {
                const int a = r.nextInt (7);
                
                o.requestArticulation (a);
                break;
            }
            case 4:
            {
                // each given the other's settings, or its own back (the same, as proved)
                mayRebuild = true;
                const auto mo = own.get().getState();
                const bool swapped = r.nextBool();
                (void) swapped;
                own.get().setState (mo.data(), mo.size());
                break;
            }
            case 5:
            {
                const auto m = handWritten (r, ops);
                mayRebuild = true;
                own.get().setState (m.data(), m.size());
                
                break;
            }
            case 6:
            {
                const int note = 36 + r.nextInt (60);
                justAfterATick();
                
                o.keyboardState.noteOn (1, note, 0.7f);
                k.same (o.keyboardState.isNoteOnForChannels (0xffff, note));
                break;
            }
            case 7:
            {
                justAfterATick();
                
                o.keyboardState.allNotesOff (0);
                break;
            }
            default: break;   // played
        }
        settle (o);
        // A rebuilt instrument is taken by the sound only once the last one let go of
        // has been thrown away, by each copy's own 5-a-second timer (the original's
        // SynthEngine::swapInstrumentIfPending, the same in both): a time for both to
        // have run, or one takes it a block before the other (CI's Mac, Release;
        // corrected 15 December, the test new).
        if (mayRebuild) kf::messages::runDispatchLoopUntil (250);
        sameState (k, own);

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
            play (k, own, m, 512, noteStuckInTheOriginal.count (block++) == 0);
            std::string held;
            for (int n = 0; n < 128; ++n) held += o.keyboardState.isNoteOnForChannels (0xffff, n) ? '1' : '0';
            k.same (held);
        }
    }

    // An export: a small instrument, every articulation, said the same (but for its folder).
    {
        for (auto [id, value] : { std::pair { "layers", 1.0f }, { "roundRobins", 1.0f }, { "lowKey", 60.0f }, { "highKey", 61.0f } })
            for (auto* p : ops)
                if (p->getParameterID() == id)
                {
                    const float v = dynamic_cast<kf::audio::RangedParameter*> (p)->convertTo0to1 (value);
                    p->setValueNotifyingHost (v);
                }
        settle (o);
        const auto fb = folder.getChildFile ("own");
        fb.createDirectory();
        o.startExport (fb, true);
        k.same (messageOf (o.getMessage()));
        settle (o);
        k.same (text (kf::String (messageOf (o.getMessage())).replace (fb.getFullPathName(), "<folder>"))
);
        CHECK (! kf::String (messageOf (o.getMessage())).contains ("[warning]"));
    }
    folder.deleteRecursively();
}

//==============================================================================
// The original's 0.2.1: what its review found, put right in both.
namespace
{
float levelDb (const std::vector<float>& x, double from, double to)
{
    double sum = 0;
    const auto a = (size_t) (from * 48000), b = std::min (x.size(), (size_t) (to * 48000));
    for (size_t i = a; i < b; ++i) sum += (double) x[i] * x[i];
    return (float) (10.0 * std::log10 (sum / (double) std::max<size_t> (1, b - a) + 1.0e-20));
}
std::map<std::string, std::string> contentsOf (const kf::File& folder)
{
    std::map<std::string, std::string> all;
    for (const auto& f : folder.findChildFiles (kf::File::findFiles, true, "*"))
        f.loadFileAsData (all[text (f.getRelativePathFrom (folder))]);
    return all;
}
void playTo (own::SynthEngine& e, const std::vector<kf::midi::Message>& events, int blocks)
{
    kf::audio::Buffer<float> out (2, 512);
    for (int i = 0; i < blocks; ++i)
    {
        kf::midi::Buffer m;
        if (i == 0) for (const auto& x : events) m.addEvent (x, 0);
        e.process (out, m);
    }
}
} // namespace

TEST ("Instant Virtual Instrument: a key let go after the keyswitches move onto it stops, and a cell of the library plays its own layer, whatever the mod wheel says, never bending a legato line")
{
    using M = kf::midi::Message;
    auto model = own::SpectralAnalyzer::analyse (own::makeDemoSample(), 48000.0);
    CHECK (model != nullptr);
    if (model == nullptr) return;
    own::BuildSettings bs; bs.numLayers = 5;
    for (bool pedal : { false, true })
    {
        own::SynthEngine e;
        e.prepare (48000.0, 512);
        e.setInstrument (own::buildInstrument (model, bs));
        own::EngineSettings s;
        e.setSettings (s);
        playTo (e, { M::controllerEvent (1, 64, pedal ? 127 : 0), M::noteOn (1, 60, (uint8_t) 100) }, 10);
        CHECK_EQ (e.getActiveVoiceCount(), 1);
        s.keyswitchBase = 60;
        e.setSettings (s);
        playTo (e, { M::noteOff (1, 60) }, 10);
        playTo (e, { M::controllerEvent (1, 64, 0) }, 200);
        CHECK_EQ (e.getActiveVoiceCount(), 0);
    }
    for (int source : { 0, 1 })
    {
        own::SynthEngine e;
        e.prepare (48000.0, 512);
        e.setInstrument (own::buildInstrument (model, bs));
        own::EngineSettings s;
        s.dynamicsSource = source;
        e.setSettings (s);
        playTo (e, { M::controllerEvent (1, 1, 0) }, 100);
        for (int layer = 0; layer < 5; ++layer)
        {
            e.auditionNext (60, layer);
            playTo (e, { M::noteOn (1, 60, (uint8_t) 64) }, 20);
            CHECK_EQ ((int) e.getKeyLayerMask (60), 1 << layer);
            playTo (e, { M::noteOff (1, 60) }, 200);
        }
        e.setArticulation ((int) own::Articulation::Legato);
        playTo (e, { M::noteOn (1, 64, (uint8_t) 100) }, 10);
        e.auditionNext (67, 4);
        playTo (e, { M::noteOn (1, 67, (uint8_t) 100) }, 10);
        CHECK (e.getKeyLayerMask (64) != 0);
        CHECK_EQ ((int) e.getKeyLayerMask (67), 16);
    }
}

TEST ("Instant Virtual Instrument's export never touches a library already there, keeps nothing when stopped, refuses Legato alone, and gives held notes a loop that holds")
{
    auto model = own::SpectralAnalyzer::analyse (own::makeDemoSample(), 48000.0);
    CHECK (model != nullptr);
    if (model == nullptr) return;
    own::BuildSettings bs; bs.lowKey = 60; bs.highKey = 61; bs.numLayers = 1; bs.numRoundRobins = 1;
    auto inst = own::buildInstrument (model, bs);
    const auto folder = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-ivi-export-safety");
    folder.deleteRecursively();
    own::ExportOptions o;
    o.parentFolder = folder;
    o.instrumentName = "Cello";
    o.articulations = { own::Articulation::Staccato };
    CHECK (own::MultisampleExporter::exportSfz (*inst, {}, o).ok);
    const auto before = contentsOf (folder);
    CHECK_EQ ((int) before.size(), 3);
    own::EngineSettings louder; louder.masterGainDb = -3.0f;
    int calls = 0;
    CHECK (! own::MultisampleExporter::exportSfz (*inst, louder, o, [&] (float) { return ++calls < 2; }).ok);
    CHECK (contentsOf (folder) == before);
    const auto again = own::MultisampleExporter::exportSfz (*inst, louder, o);
    CHECK (again.ok);
    CHECK (again.sfzFile == folder.getChildFile ("Cello_2").getChildFile ("Cello.sfz"));
    CHECK (again.sfzFile.existsAsFile());
    const auto after = contentsOf (folder);
    CHECK_EQ ((int) after.size(), 6);
    for (const auto& [name, bytes] : before) CHECK (after.count (name) == 1 && after.at (name) == bytes);

    o.instrumentName = "Line";
    o.articulations = { own::Articulation::Legato };
    const auto legato = own::MultisampleExporter::exportSfz (*inst, {}, o);
    CHECK (! legato.ok);
    CHECK (legato.message.contains ("Legato"));
    CHECK (! folder.getChildFile ("Line").exists());
    folder.deleteRecursively();

    for (auto art : { own::Articulation::Sustain, own::Articulation::Tremolo, own::Articulation::Swell })
    {
        const auto z = own::MultisampleExporter::renderForExport (*inst, {}, 60, 0, 0, art, o);
        CHECK (z.loopEnd - z.loopStart >= (int) (o.loopSeconds * 48000));
        CHECK (z.loopEnd < z.audio.getNumSamples());
        if (z.loopEnd <= 0) continue;
        const auto* x = z.audio.getReadPointer (0);
        CHECK (std::abs (x[z.loopEnd - 1] - x[z.loopStart - 1]) < 1.0e-6f);
        std::vector<float> held;
        for (int at = 0; held.size() < 480000;)
        {
            held.push_back (x[at]);
            if (++at == z.loopEnd) at = z.loopStart;
        }
        CHECK (std::abs (levelDb (held, 8.0, 9.9) - levelDb (held, z.loopStart / 48000.0, z.loopEnd / 48000.0)) < 1.0f);
    }
}

TEST ("Instant Virtual Instrument keeps its sample, in the sound and in the song, when another can't be used")
{
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
    own.prepareToPlay (48000.0, 512);
    o.loadDemo();
    settle (o);
    const auto before = savedBy (own);
    const auto silent = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("kalibre-ivi-silent.wav");
    kf::audio::Buffer<float> nothing (1, 48000);
    nothing.clear();
    writeWav (silent, 48000, 1, 24, nothing);
    o.loadSampleFile (silent);
    CHECK (savedBy (own) == before);
    settle (o);
    CHECK (savedBy (own) == before);
    CHECK (o.getMessage().warning);
    CHECK (o.getMessage().text.contains ("Demo Strings"));
    CHECK_EQ (text (o.getSampleName()), std::string ("Demo Strings"));
    silent.deleteFile();
}

//==============================================================================
#include "Ivi/IviPanel.h"          // Kalibre's own copy
#include "Controls.h"
#include "Image.h"
#include "Uikf.h"
#include "Window.h"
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
    settle (o);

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
    const auto ours = controlsOf (b);
    k.same ((int) ours.size());
    if ( false) return;

    // The same words: on the buttons, over the controls, in their tips, heard by a screen reader; the same choices.
    for (size_t i = 0; i < ours.size(); ++i)
    {
        auto* p = ours[i].first;
        k.same (text (p->getTooltip()));
        const bool titled = dynamic_cast<own::ui::WaveformView*> (p) == nullptr && dynamic_cast<own::ui::SpectrumView*> (p) == nullptr
                            && dynamic_cast<own::IviContent::Group*> (p) == nullptr;
        if (titled) k.sameWhereTheirsIsGiven (text (p->title()));
        if (auto* bo = dynamic_cast<kf::ui::Button*> (p))
        {
            k.same (text (bo->getButtonText()));
        }
        if (auto* co = dynamic_cast<kf::ui::ComboBox*> (p))
        {
            k.same (co->getNumItems());
            for (int n = 0; n < co->getNumItems(); ++n)
            {
                k.same (text (co->getItemText (n)));
                k.same (co->getItemId (n));
            }
        }
    }
    for (int g = 0; g < 5; ++g)
    {
        auto* gb = groupsOf (b, g);
        k.same (text (gb->title));
        k.same ((int) gb->cells.size());
        for (size_t i = 0; i < gb->cells.size(); ++i)
        {
            k.same (text (gb->cells[i].name));
            k.same (gb->cells[i].width);
        }
    }

    // The controls show the settings, and the settings follow the controls, both ways.
    auto sameControls = [&]
    {
        for (size_t i = 0; i < ours.size(); ++i)
        {
            auto* p = ours[i].first;
            if (auto* so = dynamic_cast<kf::ui::Slider*> (p))
            {
                k.same ((float) so->getValue());
                k.same (text (so->boxText()));
            }
            else if (auto* co = dynamic_cast<kf::ui::ComboBox*> (p))
                k.same (co->getSelectedItemIndex());
            else if (auto* to = dynamic_cast<kf::ui::TickBox*> (p))
                k.same (to->getToggleState());
        }
        sameState (k, own);
    };
    sameControls();
    {
        kf::Random r (1199);
        const auto& ops = own.getParameters();
        for (int round = 0; round < 120; ++round)
        {
            if (r.nextBool())
            {
                // a setting changed from outside: the host, automation
                const int i = r.nextInt ((int) ops.size());
                const float v = r.nextFloat();
                
                ops[(size_t) i]->setValueNotifyingHost (v);
            }
            else
            {
                // a control moved in the window
                const auto i = (size_t) r.nextInt ((int) ours.size());
                auto* p = ours[i].first;
                if (auto* so = dynamic_cast<kf::ui::Slider*> (p))
                {
                    const double v = r.nextDouble();
                    so->setValue (so->proportionOfLengthToValue (v), kf::ui::Slider::Notify::sync);
                }
                else if (auto* co = dynamic_cast<kf::ui::ComboBox*> (p))
                {
                    const int n = r.nextInt (co->getNumItems());
                    
                    co->setSelectedItemIndex (n, kf::ui::ComboBox::Notify::sync);
                }
                else if (auto* to = dynamic_cast<kf::ui::TickBox*> (p))
                {
                    const bool on = ! to->getToggleState();
                    
                    to->setToggleState (on, true);
                }
                else
                    continue;
            }
            settle (o);
            sameControls();
        }
    }

    // Laid out alike: every width, every Text Size, with no message, a message with Undo, a warning.
    auto sameLayout = [&] (int width, float s)
    {
        k.same (b.layout (width));
        for (size_t i = 0; i < ours.size(); ++i)
        {
            auto* p = ours[i].first;
            k.same (p->isVisible());
            if (p->isVisible()) k.same (boxOf (p->bounds()));
        }
        k.same (boxOf (b.textSizeLabelBox));
        (void) s;
    };
    for (int state = 0; state < 3; ++state)
    {
        if (state == 1) {  o.makeNewTakes(); }
        if (state == 2) {  o.loadSampleFile (kf::File ("/no/such/sample.wav")); }
        if (state == 0) {  o.dismissMessage(); }
        settle (o);
        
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
    
    o.dismissMessage();
    settle (o);
    
    b.refreshFromProcessor();

    // The keyboard: the same keys in the same places, a press found on the same key at
    // the same strength, and played by the mouse as JUCE's MidiKeyboardComponent plays
    // (its updateNoteUnderMouse, one finger).
    for (float s : { 1.0f, 1.5f })
    {
        at (s);
        for (int width : { 560, 1320 })
        {
            b.layout (width);
            for (int note = own::ui::KeyboardView::rangeStart; note <= own::ui::KeyboardView::rangeEnd; ++note)
            {
                k.same (boxOf (b.keyboard.rectangleForKey (note)));
            }
            for (float y = -2.0f; y < 84.0f; y += 3.0f)
            {
                std::string row;
                
                for (float x = -3.0f; x < (float) width; x += 1.7f)
                {
                    const auto no = b.keyboard.noteAt ({ x, y });
                    row += std::to_string (no.note) + ":" + number (no.velocity) + " ";
                }
                k.same (row);
            }
            kf::Random r (width);
            for (int i = 0; i < 200; ++i)
            {
                const kf::draw::Point p { r.nextFloat() * (float) (width - 24), r.nextFloat() * 84.0f - 2.0f };
                const int kind = r.nextInt (3);
                if (kind == 0)      b.keyboard.mouseDown (ownMouseAt ({ p.x * s, p.y * s }, true));
                else if (kind == 1) b.keyboard.mouseDrag (ownMouseAt ({ p.x * s, p.y * s }, true));
                else                b.keyboard.mouseUp (ownMouseAt ({ p.x * s, p.y * s }, false));
                k.same (heldOf (o.keyboardState));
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
                k.same (eo);
            }
            
            b.keyboard.mouseUp (ownMouseAt ({ 1.0f, 1.0f }, false));
            b.keyboard.mouseExit (ownMouseAt ({ -10.0f, -10.0f }, false));   // the pointer gone, as for the original here
        }
    }
    at (1.0f);

    // The zone map: the same tip at every place, a cell heard alike, the keys moving its cursor alike.
    for (int width : { 700, 1320 })
    {
        b.layout (width);
        const int zw = (int) b.zoneMap.bounds().w, zh = (int) b.zoneMap.bounds().h;
        k.same (std::to_string (zw) + "x" + std::to_string (zh));
        for (float y = 0.0f; y < (float) zh; y += 4.0f)
        {
            std::string row;
            
            for (float x = 0.0f; x < (float) zw; x += 3.3f)
            {
                b.zoneMap.mouseMove (ownMouseAt ({ x, y }, false));
                row += text (b.zoneMap.getTooltip()) + "\n";
            }
            k.same (row);
        }
        kf::Random r (width + 1);
        for (int i = 0; i < 60; ++i)
        {
            const kf::draw::Point p { r.nextFloat() * (float) zw, r.nextFloat() * (float) zh };
            
            b.zoneMap.mouseDown (ownMouseAt (p, true));
            k.same (heldOf (o.keyboardState));
            
            b.zoneMap.mouseUp (ownMouseAt (p, false));
        }
        using K = kf::ui::Key;
        for (int ok : { (int) K::left, (int) K::right, (int) K::up, (int) K::down, (int) K::space, (int) K::enter, (int) 'x' })
            for (int n = 0; n < 3; ++n)
            {
                k.same (b.zoneMap.keyPressed (K (ok)));
                k.same (text (b.zoneMap.getTooltip()));
                k.same (heldOf (o.keyboardState));
            }
        
        o.keyboardState.allNotesOff (0);
    }

    // The articulation buttons: the chosen one lit, their tips naming the keyswitch.
    for (int art : { 3, 0, 8 })
    {
        
        o.requestArticulation (art);
        play (k, own, {}, 64);
        
        b.tick();
        for (size_t i = 0; i < b.articulationButtons.size(); ++i)
        {
            k.same (b.articulationButtons[i]->getToggleState());
            k.same (text (b.articulationButtons[i]->getTooltip()));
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
            k.same (h);
            const int pw = (int) std::lround ((float) width * s), ph = (int) std::lround ((float) h * s);
            carrier.setSize ((float) width * s, (float) h * s);
            const auto po = kf::draw::Image::drawn (pw, ph, 1.0f, [&] (kf::draw::Canvas& g) { carrier.paint (g, b.localBounds()); });
            const auto name = kf::String ("ivi/window-") + kf::String (width) + "-" + kf::String ((int) std::lround (s * 100)) + "-" + refs::systemName() + ".png";
            if (! refs::recording())
            {
                const auto kept = kf::draw::Image::readPng (refs::file (name));
                if (! kept.isValid()) std::printf ("  the original's picture not kept for this system (%s)\n", name.toRawUTF8());
                CHECK (kept.isValid());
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
    
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's window, Kalibre's own copy, zooms and scrolls as the original's: Text Size by its menu and keys, remembered, Esc, the scroll bar, files dropped, the export menu and its folder")
{
    Original k ("zoom");
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
    const AppMeasurer measurer;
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
            k.same (heights[width]);
        }
        return heights[width];
    };
    k.same (own::IviContent::minimumWidth);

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
        
        kf::messages::runDispatchLoopUntil (50);
        k.same (messageOf (o.getMessage()));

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
    
}

TEST ("stage 6 (0199, layer 4): Instant Virtual Instrument's keyboard, Kalibre's own copy, plays from the computer's letter keys as the original's: the same keys taken, each note held while its key is, at JUCE's notes and strength, let go with Shift or when the keys go elsewhere")
{
    Original k ("letter-keys");
    kal::DeviceInstance own (std::make_unique<own::IviDevice>());
    auto& o = iviOf (own);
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
        
        for (int c = 0x20; c < 0x7f; ++c)
        {
            const int code = c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
            const bool took = b.keyboard.keyPressed (kf::ui::Key (code, kf::ui::Modifiers (mods), 0));
            ours += took ? '1' : '0';
            taken += took ? 1 : 0;
            
        }
        k.same (ours);
    }
    std::printf ("    %d keys taken\n", taken);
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
