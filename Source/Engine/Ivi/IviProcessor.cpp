// Kalibre's own copy of Instant Virtual Instrument's processor (stage 6, 0199
// layer 4): the original's Plugin/PluginProcessor.cpp and Parameters.cpp, on
// Kalibre's own parts. Change it as the original changes.
#include "Maths.h"
#include "IviProcessor.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "DemoSource.h"
#include "Tree.h"
#include "XmlElement.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <limits>
#include <random>
#include <thread>

namespace kal::ivi
{
using kf::audio::roundToInt;

//==============================================================================
namespace params
{
kf::String noteName (int note) { return midiNoteName (note); }

kf::String dynamicMarking (float x)
{
    static const char* names[] = { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };
    return names[kf::limit (0, 7, (int) (x * 8.0f))];
}

namespace
{
using kf::audio::ParameterAttributes;
using kf::audio::Range;

ParameterAttributes notAutomatable() { ParameterAttributes a; a.automatable = false; return a; }

int noteFromText (const kf::String& s)
{
    for (int n = 0; n < 128; ++n)
        if (noteName (n).equalsIgnoreCase (s.trim())) return n;
    return s.getIntValue();
}
kf::String percentText (float v, int) { return kf::String (kf::roundToInt (v * 100.0f)) + "%"; }
float percentFromText (const kf::String& s) { return s.getFloatValue() / 100.0f; }
float floatFromText (const kf::String& s) { return s.getFloatValue(); }
kf::audio::ParameterFloat::ToText unit (const char* suffix, int decimals)
{
    return [suffix, decimals] (float v, int) { return kf::String (v, decimals) + " " + suffix; };
}
} // namespace

// The original's createLayout, knob for knob, in its order.
std::vector<std::unique_ptr<kf::audio::RangedParameter>> createLayout()
{
    using namespace kf::audio;
    std::vector<std::unique_ptr<RangedParameter>> l;
    auto noteText = [] (int v, int) { return noteName (v); };
    l.push_back (std::make_unique<ParameterChoice> (articulation, 1, "Articulation", articulationNames(), 0));
    l.push_back (std::make_unique<ParameterInt> (layers, 1, "Dynamic layers", 1, 8, 5, notAutomatable()));
    l.push_back (std::make_unique<ParameterInt> (roundRobins, 1, "Round robins", 1, 8, 4, notAutomatable()));
    l.push_back (std::make_unique<ParameterInt> (lowKey, 1, "Lowest key", 0, 127, 36, notAutomatable(), noteText, noteFromText));
    l.push_back (std::make_unique<ParameterInt> (highKey, 1, "Highest key", 0, 127, 108, notAutomatable(), noteText, noteFromText));
    l.push_back (std::make_unique<ParameterFloat> (variation, 1, "Variation", Range<float> (0.0f, 1.0f), 0.5f, notAutomatable(), percentText, percentFromText));
    l.push_back (std::make_unique<ParameterInt> (seed, 1, "Seed", 1, 9999, 1, notAutomatable()));
    l.push_back (std::make_unique<ParameterInt> (rootNote, 1, "Root note", -1, 127, -1, notAutomatable(),
                                                 [] (int v, int) { return v < 0 ? kf::String ("Auto") : noteName (v); }));
    l.push_back (std::make_unique<ParameterFloat> (formant, 1, "Formant", Range<float> (0.0f, 1.0f), 0.75f, ParameterAttributes(), percentText, percentFromText));
    l.push_back (std::make_unique<ParameterFloat> (brightness, 1, "Brightness", Range<float> (0.0f, 18.0f, 0.1f), 8.0f, ParameterAttributes(), unit ("dB/oct", 1), floatFromText));
    l.push_back (std::make_unique<ParameterFloat> (sourceDynamic, 1, "Source dynamic", Range<float> (0.0f, 1.0f), 0.6f, ParameterAttributes(),
                                                   [] (float v, int) { return dynamicMarking (v); }));
    l.push_back (std::make_unique<ParameterFloat> (noise, 1, "Noise", Range<float> (-30.0f, 12.0f, 0.1f), 0.0f, ParameterAttributes(), unit ("dB", 1), floatFromText));
    l.push_back (std::make_unique<ParameterInt> (partials, 1, "Partials", 16, 256, 128));
    l.push_back (std::make_unique<ParameterFloat> (dynRange, 1, "Dynamic range", Range<float> (0.0f, 48.0f, 0.1f), 24.0f, ParameterAttributes(), unit ("dB", 1), floatFromText));
    l.push_back (std::make_unique<ParameterBool> (velocityBlend, 1, "Layer blend", true));
    l.push_back (std::make_unique<ParameterChoice> (dynSource, 1, "Dynamics from", std::vector<kf::String> { "Velocity", "Mod Wheel" }, 0));
    l.push_back (std::make_unique<ParameterChoice> (rrMode, 1, "Round robin order", std::vector<kf::String> { "Cycle", "Random" }, 0));
    l.push_back (std::make_unique<ParameterFloat> (attack, 1, "Attack", Range<float> (0.0f, 2000.0f, 0.0f, 0.35f), 0.0f, ParameterAttributes(), unit ("ms", 0), floatFromText));
    l.push_back (std::make_unique<ParameterFloat> (release, 1, "Release", Range<float> (10.0f, 5000.0f, 0.0f, 0.35f), 350.0f, ParameterAttributes(), unit ("ms", 0), floatFromText));
    l.push_back (std::make_unique<ParameterFloat> (glide, 1, "Legato glide", Range<float> (10.0f, 500.0f, 0.0f, 0.5f), 90.0f, ParameterAttributes(), unit ("ms", 0), floatFromText));
    l.push_back (std::make_unique<ParameterFloat> (tremoloRate, 1, "Tremolo rate", Range<float> (3.0f, 16.0f, 0.01f), 9.0f, ParameterAttributes(), unit ("Hz", 1), floatFromText));
    l.push_back (std::make_unique<ParameterFloat> (pitchDrift, 1, "Pitch drift", Range<float> (0.0f, 1.0f), 0.7f, ParameterAttributes(), percentText, percentFromText));
    l.push_back (std::make_unique<ParameterChoice> (sustainMode, 1, "Sustain", std::vector<kf::String> { "Auto", "Loop", "Natural" }, 0));
    l.push_back (std::make_unique<ParameterFloat> (gain, 1, "Gain", Range<float> (-36.0f, 12.0f, 0.1f), 0.0f, ParameterAttributes(), unit ("dB", 1), floatFromText));
    l.push_back (std::make_unique<ParameterFloat> (width, 1, "Stereo width", Range<float> (0.0f, 1.0f), 0.3f, ParameterAttributes(), percentText, percentFromText));
    l.push_back (std::make_unique<ParameterInt> (polyphony, 1, "Polyphony", 1, 32, 24));
    l.push_back (std::make_unique<ParameterInt> (bendRange, 1, "Bend range", 0, 12, 2));
    l.push_back (std::make_unique<ParameterInt> (ksBase, 1, "Lowest keyswitch", 0, 127 - 9, 24, notAutomatable(), noteText, noteFromText));
    l.push_back (std::make_unique<ParameterBool> (keyswitches, 1, "Keyswitches", true));
    return l;
}
} // namespace params

//==============================================================================
static std::uint32_t millisecondCounter()
{
    using namespace std::chrono;
    return (std::uint32_t) duration_cast<milliseconds> (steady_clock::now().time_since_epoch()).count();
}

// A velocity from 0 to 1 as a MIDI byte: times 127, rounded, kept to 0 to 127.
static std::uint8_t midiByte (float v) { return (std::uint8_t) kf::limit (0, 127, kf::roundToInt (v * 127.0f)); }

// A note on holds the key, a note off (or a note on at nothing) lets it go, all notes
// off lets go of its channel's.
void KeyboardState::noted (const std::uint8_t* d, int size) noexcept
{
    if (size < 3) return;
    const int status = d[0] & 0xf0, channel = d[0] & 0x0f, note = d[1] & 0x7f;
    const auto bit = (std::uint16_t) (1u << channel);
    if (status == 0x90 && d[2] != 0) held[(size_t) note].fetch_or (bit);
    else if (status == 0x80 || status == 0x90) held[(size_t) note].fetch_and ((std::uint16_t) ~bit);
    else if (status == 0xb0 && d[1] == 123) for (auto& h : held) h.fetch_and ((std::uint16_t) ~bit);
}

void KeyboardState::push (std::uint8_t status, int note, std::uint8_t velocity)
{
    const auto at = clicksIn.load();
    if (at - clicksOut.load() >= clicks.size()) return;   // full: dropped, as nothing waits
    clicks[at % clicks.size()] = { { status, (std::uint8_t) note, velocity }, millisecondCounter() };
    clicksIn.store (at + 1);
}

void KeyboardState::noteOn (int channel, int note, float velocity)
{
    if (note < 0 || note > 127 || channel < 1 || channel > 16) return;
    std::lock_guard<std::mutex> l (windowSide);
    push ((std::uint8_t) (0x90 | (channel - 1)), note, midiByte (velocity));
    held[(size_t) note].fetch_or ((std::uint16_t) (1u << (channel - 1)));
}

void KeyboardState::noteOff (int channel, int note, float)
{
    if (! isNoteOn (channel, note)) return;
    std::lock_guard<std::mutex> l (windowSide);
    push ((std::uint8_t) (0x80 | (channel - 1)), note, 0);   // a note off says no velocity, whatever it's given
    held[(size_t) note].fetch_and ((std::uint16_t) ~(1u << (channel - 1)));
}

void KeyboardState::allNotesOff (int channel)
{
    if (channel <= 0)
    {
        for (int c = 1; c <= 16; ++c) allNotesOff (c);
        return;
    }
    for (int n = 0; n < 128; ++n) noteOff (channel, n, 0.0f);
}

bool KeyboardState::isNoteOn (int channel, int note) const noexcept
{
    return channel >= 1 && channel <= 16 && isNoteOnForChannels (1 << (channel - 1), note);
}

bool KeyboardState::isNoteOnForChannels (int channelMask, int note) const noexcept
{
    return note >= 0 && note < 128 && (held[(size_t) note].load() & channelMask) != 0;
}

void KeyboardState::processNextMidiBuffer (kf::midi::Buffer& midi, int startSample, int numSamples, bool inject) noexcept
{
    for (const auto e : midi) noted (e.data, e.numBytes);

    // The clicks since the last block; those over half a second older than the last are
    // forgotten, and the rest spread over the block
    // as far apart as they were clicked.
    const auto in = clicksIn.load(), out = clicksOut.load();
    if (in == out) return;
    if (inject)
    {
        const auto last = clicks[(in - 1) % clicks.size()].time;
        std::uint32_t first = last;
        bool any = false;
        for (auto i = out; i != in; ++i)
        {
            const auto t = clicks[i % clicks.size()].time;
            if ((std::int32_t) (last - t) > 500) continue;
            if (! any || (std::int32_t) (t - first) < 0) first = t;
            any = true;
        }
        const double scale = numSamples / (double) ((std::int32_t) (last - first) + 1);
        for (auto i = out; i != in; ++i)
        {
            const auto& c = clicks[i % clicks.size()];
            if ((std::int32_t) (last - c.time) > 500) continue;
            const auto pos = kf::limit (0, numSamples - 1, kf::roundToInt ((std::int32_t) (c.time - first) * scale));
            midi.addEvent (c.bytes, 3, startSample + pos);
        }
    }
    clicksOut.store (in);
}

//==============================================================================
struct IviDevice::Worker
{
    Worker() : thread ([this] { run(); }) {}
    ~Worker()
    {
        {
            std::lock_guard<std::mutex> l (lock);
            jobs.clear();   // what hadn't started, dropped (the original's removeAllJobs)
            stopping = true;
        }
        wake.notify_all();
        thread.join();      // what had, finished
    }
    void add (std::function<void()> job)
    {
        {
            std::lock_guard<std::mutex> l (lock);
            jobs.push_back (std::move (job));
        }
        wake.notify_all();
    }
    void run()
    {
        for (;;)
        {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> l (lock);
                wake.wait (l, [this] { return stopping || ! jobs.empty(); });
                if (stopping) return;
                job = std::move (jobs.front());
                jobs.pop_front();
            }
            job();
        }
    }
    std::mutex lock;
    std::condition_variable wake;
    std::deque<std::function<void()>> jobs;
    bool stopping = false;
    std::thread thread;
};

const std::vector<const char*>& IviDevice::structuralParams()
{
    static const std::vector<const char*> ids { params::layers, params::roundRobins, params::lowKey, params::highKey,
                                                params::variation, params::seed, params::rootNote };
    return ids;
}

IviDevice::IviDevice() : worker (std::make_unique<Worker>())
{
    for (auto& p : params::createLayout())
    {
        auto k = std::make_unique<Knob>();
        k->parameter = p.get();
        // Not snapped to its steps at first.
        k->raw = p->getNormalisableRange().convertFrom0to1 (p->getDefaultValue());
        for (auto* id : structuralParams())
            k->structural |= p->getParameterID() == kf::String (id);
        p->addListener (this);
        knobs.push_back (std::move (k));
        addParameter (std::move (p));
    }
    for (auto& k : knobs) knobsById.push_back (k.get());
    std::sort (knobsById.begin(), knobsById.end(), [] (const Knob* a, const Knob* b)
               { return a->parameter->getParameterID().toStdString() < b->parameter->getParameterID().toStdString(); });
    tree = std::make_unique<kf::XmlElement> ("IVI");
    connectKnobsToTree();
    startTimerHz (5);
}

IviDevice::~IviDevice()
{
    alive->store (false);
    exportCancel = true;
    for (auto& k : knobs)
        k->parameter->removeListener (this);
    worker.reset();
    cancelPendingUpdate();
    stopTimer();
}

kf::audio::Processor::Description IviDevice::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = "instant-virtual-instrument";
    d.instrument = true;
    d.descriptiveName = "Instant Virtual Instrument";
    return d;
}

IviDevice::Knob* IviDevice::knob (const char* id) const
{
    for (auto& k : knobs)
        if (k->parameter->getParameterID() == kf::String (id)) return k.get();
    return nullptr;
}

kf::audio::RangedParameter* IviDevice::parameter (const char* id) const
{
    auto* k = knob (id);
    return k != nullptr ? k->parameter : nullptr;
}

float IviDevice::rawValue (const char* id) const
{
    auto* k = knob (id);
    return k != nullptr ? k->raw.load() : 0.0f;
}

void IviDevice::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate, std::max (samplesPerBlock, 512));
}

EngineSettings IviDevice::currentEngineSettings() const
{
    EngineSettings s;
    s.formant = rawValue (params::formant);
    s.brightnessSpan = rawValue (params::brightness);
    s.sourceDynamic = rawValue (params::sourceDynamic);
    s.dynRangeDb = rawValue (params::dynRange);
    s.noiseDb = rawValue (params::noise);
    s.attackMs = rawValue (params::attack);
    s.releaseMs = rawValue (params::release);
    s.glideMs = rawValue (params::glide);
    s.pitchDrift = rawValue (params::pitchDrift);
    s.tremoloRate = rawValue (params::tremoloRate);
    s.width = rawValue (params::width);
    s.masterGainDb = rawValue (params::gain);
    s.bendRange = rawValue (params::bendRange);
    s.velocityBlend = rawValue (params::velocityBlend) > 0.5f;
    s.dynamicsSource = (int) rawValue (params::dynSource);
    s.rrMode = (int) rawValue (params::rrMode);
    s.sustainMode = (int) rawValue (params::sustainMode);
    s.polyphony = (int) rawValue (params::polyphony);
    s.maxPartials = (int) rawValue (params::partials);
    s.keyswitchBase = (int) rawValue (params::ksBase);
    s.keyswitchesEnabled = rawValue (params::keyswitches) > 0.5f;
    return s;
}

BuildSettings IviDevice::currentBuildSettings() const
{
    BuildSettings b;
    b.numLayers = (int) rawValue (params::layers);
    b.numRoundRobins = (int) rawValue (params::roundRobins);
    b.lowKey = (int) rawValue (params::lowKey);
    b.highKey = (int) rawValue (params::highKey);
    if (b.highKey < b.lowKey)
        std::swap (b.lowKey, b.highKey);
    b.variation = rawValue (params::variation);
    b.seed = (uint32_t) rawValue (params::seed);
    return b;
}

void IviDevice::processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi)
{
    keyboardState.processNextMidiBuffer (midi, 0, buffer.getNumSamples(), true);
    engine.setSettings (currentEngineSettings());

    const int artParam = (int) rawValue (params::articulation);
    if (artParam != lastArticulationParam)
    {
        lastArticulationParam = artParam;
        engine.setArticulation (artParam);
    }
    const int requested = pendingArticulation.exchange (-1);
    if (requested >= 0)
        engine.setArticulation (requested);

    engine.process (buffer, midi);
}

void IviDevice::requestArticulation (int index)
{
    pendingArticulation = index;
    if (auto* p = parameter (params::articulation))
        p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
}

//==============================================================================
void IviDevice::audition (int key, int layer)
{
    engine.auditionNext (key, layer);
    const int layers = currentBuildSettings().numLayers;
    keyboardState.noteOn (1, key, kf::limit (0.01f, 1.0f, ((float) layer + 0.5f) / (float) layers));
}

void IviDevice::stopAudition (int key)
{
    keyboardState.noteOff (1, key, 0.0f);
}

void IviDevice::loadSampleFile (const kf::File& file)
{
    auto reader = kf::audio::Reader::openAny (file);
    if (reader == nullptr)
    {
        say (kf::String ("Couldn’t read “") + file.getFileName() + kf::String ("”. Choose a WAV, AIFF, FLAC, Ogg or MP3 file."), true);
        return;
    }

    const auto maxSamples = (long long) (30.0 * reader->sampleRate);
    const int len = (int) std::min (reader->lengthInSamples, maxSamples);
    if (len < 64)
    {
        say (kf::String ("“") + file.getFileName() + kf::String ("” is too short to use. Choose a sample of at least a tenth of a second."), true);
        return;
    }

    kf::audio::Buffer<float> buf ((int) reader->numChannels, len);
    reader->read (buf.getArrayOfWritePointers(), buf.getNumChannels(), 0, len, true);

    kf::audio::Buffer<float> mono (1, len);
    mono.clear();
    for (int c = 0; c < buf.getNumChannels(); ++c)
        mono.addFrom (0, 0, buf, c, 0, len, 1.0f / (float) buf.getNumChannels());

    setSourceAudio (std::move (mono), reader->sampleRate, file.getFileNameWithoutExtension(), true);
}

void IviDevice::loadDemo()
{
    DemoOptions o;
    o.sampleRate = 48000.0;
    o.seconds = 3.0;
    setSourceAudio (makeDemoSample (o), o.sampleRate, "Demo Strings", true);
}

void IviDevice::setSourceAudio (kf::audio::Buffer<float> mono, double sampleRate, const kf::String& name, bool keepForUndo)
{
    {
        std::lock_guard<std::mutex> lock (modelMutex);
        candidate = Candidate { std::move (mono), sampleRate, name, keepForUndo };
    }
    startAnalysis();
}

void IviDevice::makeNewTakes()
{
    auto* seed = parameter (params::seed);
    const int old = (int) rawValue (params::seed);
    static std::mt19937 random (std::random_device{}());
    int next = old;
    while (next == old)
        next = 1 + (int) (random() % 9999);
    seed->setValueNotifyingHost (seed->convertTo0to1 ((float) next));
    undoKind = UndoKind::seed;
    undoSeed = old;
    say (kf::String ("New round robins and layer variations, from seed ") + kf::String (next) + ".", false, true);
}

void IviDevice::undo()
{
    if (undoKind == UndoKind::seed)
    {
        auto* seed = parameter (params::seed);
        seed->setValueNotifyingHost (seed->convertTo0to1 ((float) undoSeed));
        undoKind = UndoKind::none;
        say (kf::String ("The takes from seed ") + kf::String (undoSeed) + kf::String (" are back."));
    }
    else if (undoKind == UndoKind::sample)
    {
        undoKind = UndoKind::none;
        kf::audio::Buffer<float> audio;
        {
            std::lock_guard<std::mutex> lock (modelMutex);
            audio = std::move (undoAudio);
        }
        setSourceAudio (std::move (audio), undoRate, undoName, false);
    }
}

void IviDevice::dismissMessage()
{
    {
        std::lock_guard<std::mutex> lock (statusMutex);
        message = {};
    }
    undoKind = UndoKind::none;
    sendChangeMessage();
}

IviDevice::Message IviDevice::getMessage() const
{
    std::lock_guard<std::mutex> lock (statusMutex);
    return message;
}

void IviDevice::say (const kf::String& text, bool warning, bool canUndo)
{
    {
        std::lock_guard<std::mutex> lock (statusMutex);
        message = { text, warning, canUndo };
    }
    sendChangeMessage();
}

void IviDevice::addJob (std::function<void()> job)
{
    worker->add (std::move (job));
}

void IviDevice::startAnalysis()
{
    kf::audio::Buffer<float> audio;
    double rate;
    kf::String name;
    {
        std::lock_guard<std::mutex> lock (modelMutex);
        const auto& from = candidate ? candidate->audio : sourceAudio;
        if (from.getNumSamples() == 0)
            return;
        audio.makeCopyOf (from);
        rate = candidate ? candidate->rate : sourceRate;
        name = candidate ? candidate->name : sampleName;
    }

    AnalysisOptions opt;
    opt.forcedRootMidi = rawValue (params::rootNote);

    const int generation = ++analysisGeneration;
    analysing = true;
    analysisProgress = 0.0f;
    say (kf::String ("Analysing “") + name + kf::String ("”…"));

    auto aliveFlag = alive;
    addJob ([this, audio = std::move (audio), rate, name, opt, generation, aliveFlag]
    {
        auto result = SpectralAnalyzer::analyse (audio, rate, opt, [this, generation, aliveFlag] (float p)
        {
            if (! aliveFlag->load() || analysisGeneration.load() != generation)
                return false;
            analysisProgress = p;
            return true;
        });

        if (result != nullptr)
            result->name = name;

        kf::messages::post ([this, result, generation, name, aliveFlag]
        {
            if (! aliveFlag->load() || analysisGeneration.load() != generation)
                return;
            analysing = false;
            if (result == nullptr)
            {
                // what was loaded before stays, in the sound and in the project
                kf::String kept;
                {
                    std::lock_guard<std::mutex> lock (modelMutex);
                    if (candidate && model != nullptr)
                        kept = kf::String (" “") + sampleName + kf::String ("” is still loaded.");
                    candidate.reset();
                }
                say (kf::String ("“") + name + kf::String ("” is silent or too short to analyse. Choose a longer sample.") + kept, true);
                return;
            }
            bool canUndo = false;
            {
                std::lock_guard<std::mutex> lock (modelMutex);
                model = result;
                if (candidate)
                {
                    if (candidate->keepForUndo && sourceAudio.getNumSamples() > 0)
                    {
                        undoAudio = std::move (sourceAudio);
                        undoRate = sourceRate;
                        undoName = sampleName;
                        undoKind = UndoKind::sample;
                        canUndo = true;
                    }
                    sourceAudio = std::move (candidate->audio);
                    sourceRate = candidate->rate;
                    sampleName = candidate->name;
                    candidate.reset();
                }
            }
            rebuildInstrument();
            const auto& m = *result;
            const auto bs = currentBuildSettings();
            kf::String s;
            s << kf::String ("“") << name << kf::String ("” is ready — ");
            if (m.pitched)
                s << "root " << params::noteName ((int) std::round (m.rootMidi)) << " (" << kf::String (m.f0Ref, 1) << " Hz), ";
            else
                s << kf::String ("no clear pitch, so it’s played as C4, ");
            s << (m.decaying ? "a plucked or struck sound" : "a sustained sound") << ", " << m.numPartials << " partials. "
              << (bs.highKey - bs.lowKey + 1) << kf::String (" keys × ") << bs.numLayers << kf::String (" layers × ")
              << bs.numRoundRobins << " round robins.";
            if (! m.pitched)
                s << kf::String (" If it should have a pitch, set Root note.");
            say (s, false, canUndo);
            sendChangeMessage();
        });
    });
}

void IviDevice::rebuildInstrument()
{
    std::shared_ptr<const SpectralModel> m;
    {
        std::lock_guard<std::mutex> lock (modelMutex);
        m = model;
    }
    if (m == nullptr)
        return;
    engine.setInstrument (buildInstrument (m, currentBuildSettings()));
    sendChangeMessage();
}

std::shared_ptr<const SpectralModel> IviDevice::getModel() const
{
    std::lock_guard<std::mutex> lock (modelMutex);
    return model;
}

kf::String IviDevice::getSampleName() const
{
    std::lock_guard<std::mutex> lock (modelMutex);
    return sampleName;
}


// Near enough to be the same value (kf::approximatelyEqual).
static bool nearly (float a, float b) { return kf::approximatelyEqual (a, b); }

void IviDevice::parameterValueChanged (int index, float)
{
    if (index < 0 || index >= (int) knobs.size()) return;
    auto& k = *knobs[(size_t) index];
    // The value the knob now holds, read back in its own units.
    const auto newValue = k.parameter->convertFrom0to1 (k.parameter->getValue());
    if (! k.listenersNeedCalling && nearly (k.raw, newValue))
        return;
    k.raw = newValue;
    if (k.structural)
    {
        if (k.parameter->getParameterID() == kf::String (params::rootNote))
            needsReanalysis = true;
        else
            needsRebuild = true;
        triggerAsyncUpdate();
    }
    k.listenersNeedCalling = false;
    k.needsUpdate = true;
}

void IviDevice::setDenormalisedValue (Knob& k, float value)
{
    if (! nearly (value, k.raw))
        k.parameter->setValueNotifyingHost (k.parameter->convertTo0to1 (value));
}

// Each knob to the last PARAM in the tree with its id (its value from there, or its
// default); a PARAM added for each that has none (and the knob set to its default).
void IviDevice::connectKnobsToTree()
{
    std::lock_guard<std::recursive_mutex> l (treeLock);
    for (auto& k : knobs) k->place = nullptr;
    for (auto* child : tree->getChildIterator())
    {
        const auto id = child->getStringAttribute ("id");
        for (auto* k : knobsById)
            if (k->parameter->getParameterID() == id)
            {
                k->place = child;
                setDenormalisedValue (*k, child->hasAttribute ("value")
                                              ? (float) kf::var (child->getStringAttribute ("value"))
                                              : k->parameter->convertFrom0to1 (k->parameter->getDefaultValue()));
            }
    }
    // Each added without a value, so the knob goes to its default (rounded to its steps).
    for (auto* k : knobsById)
        if (k->place == nullptr)
        {
            k->place = tree->createNewChildElement ("PARAM");
            k->place->setAttribute ("id", k->parameter->getParameterID());
            setDenormalisedValue (*k, k->parameter->convertFrom0to1 (k->parameter->getDefaultValue()));
        }
    flushKnobsToTree();
}

// Each knob changed since written to its PARAM (if its value there isn't near enough already).
void IviDevice::flushKnobsToTree() const
{
    std::lock_guard<std::recursive_mutex> l (treeLock);
    for (auto* k : knobsById)
    {
        auto updated = true;
        if (! k->needsUpdate.compare_exchange_strong (updated, false))
            continue;
        const float raw = k->raw;
        if (! k->place->hasAttribute ("value") || ! nearly ((float) kf::var (k->place->getStringAttribute ("value")), raw))
            k->place->setAttribute ("value", kf::var ((double) raw).toString());
    }
}

void IviDevice::handleAsyncUpdate()
{
    if (needsReanalysis.exchange (false))
    {
        needsRebuild = false;
        startAnalysis();
    }
    else if (needsRebuild.exchange (false))
    {
        rebuildInstrument();
    }
}

void IviDevice::timerCallback()
{
    engine.collectGarbage();
}

//==============================================================================
bool IviDevice::canExport (bool allArticulations)
{
    if (allArticulations || MultisampleExporter::canExport ((Articulation) engine.getArticulation()))
        return true;
    say (MultisampleExporter::legatoRefusal(), true);
    return false;
}

void IviDevice::startExport (const kf::File& folder, bool allArticulations)
{
    auto m = getModel();
    if (m == nullptr || exporting.load() || ! canExport (allArticulations))
        return;

    std::shared_ptr<Instrument> inst = buildInstrument (m, currentBuildSettings());
    const auto settings = currentEngineSettings();

    ExportOptions opt;
    opt.parentFolder = folder;
    opt.instrumentName = getSampleName().isNotEmpty() ? getSampleName() : kf::String ("Instrument");
    opt.articulations.clear();
    if (allArticulations)
        for (int a = 0; a < kNumArticulations; ++a)
            opt.articulations.push_back ((Articulation) a);
    else
        opt.articulations.push_back ((Articulation) engine.getArticulation());

    exporting = true;
    exportCancel = false;
    exportProgress = 0.0f;
    say (kf::String ("Exporting…"));

    auto aliveFlag = alive;
    addJob ([this, inst, settings, opt, aliveFlag]
    {
        auto result = MultisampleExporter::exportSfz (*inst, settings, opt, [this, aliveFlag] (float p)
        {
            exportProgress = p;
            return aliveFlag->load() && ! exportCancel.load();
        });

        kf::messages::post ([this, result, aliveFlag]
        {
            if (! aliveFlag->load())
                return;
            exporting = false;
            say (result.message, ! result.ok || result.clippedFiles > 0);
        });
    });
}

//==============================================================================
// The settings' XML as the original keeps it: text dropped, and an attribute named
// "base64:…" read as bytes and written again as base64 text.
static std::unique_ptr<kf::XmlElement> treeOf (const kf::XmlElement& xml)
{
    auto t = std::make_unique<kf::XmlElement> (xml.getTagName());
    for (int i = 0; i < xml.getNumAttributes(); ++i)
    {
        const auto& name = xml.getAttributeName (i);
        const auto& value = xml.getAttributeValue (i);
        std::string bytes;
        if (name.startsWith ("base64:") && kf::base64::blockFromText (value, bytes))
            t->setAttribute (name, kf::base64::blockToText (bytes));
        else
            t->setAttribute (name, value);
    }
    for (auto* child : xml.getChildIterator())
        if (! child->isTextElement())
            t->addChildElement (treeOf (*child).release());
    return t;
}

//==============================================================================
// As the original's AudioProcessorValueTreeState saves it: <IVI> with a PARAM for
// each knob (its id and its value as the knob shows it, written as Kalibre's settings
// write a number: text::serialiseDouble), and the sample, if there is one, as 24-bit FLAC in base64 text.
std::vector<std::uint8_t> IviDevice::getState() const
{
    std::unique_ptr<kf::XmlElement> copy;
    {
        std::lock_guard<std::recursive_mutex> l (treeLock);
        flushKnobsToTree();
        copy = std::make_unique<kf::XmlElement> (*tree);
    }
    auto& xml = *copy;

    kf::audio::Buffer<float> audio;
    double rate;
    kf::String name;
    {
        std::lock_guard<std::mutex> lock (modelMutex);
        audio.makeCopyOf (sourceAudio);
        rate = sourceRate;
        name = sampleName;
    }

    if (audio.getNumSamples() > 0)
    {
        // The sample in the song, so it opens again without the file.
        std::string flacData;
        {
            kf::audio::WriterOptions o;
            o.sampleRate = rate;
            o.numChannels = 1;
            o.bitsPerSample = 24;
            if (auto writer = kf::audio::Writer::flacInMemory (flacData, o))
                writer->write (audio.getArrayOfReadPointers(), 1, audio.getNumSamples());
        }
        auto* sample = xml.createNewChildElement ("Sample");
        sample->setAttribute ("name", name);
        sample->setAttribute ("rate", rate);
        sample->setAttribute ("flac", kf::base64::blockToText (flacData));
    }

    const auto bytes = kf::xml::toBinary (xml);
    return { bytes.begin(), bytes.end() };
}

void IviDevice::setState (const std::uint8_t* data, std::size_t size)
{
    auto xml = kf::xml::fromBinary (data, size);
    if (xml == nullptr)
        return;

    kf::audio::Buffer<float> audio;
    double rate = 44100.0;
    kf::String name;
    if (auto* sample = xml->getChildByName ("Sample"))
    {
        std::string flacData;
        if (kf::base64::blockFromText (sample->getStringAttribute ("flac"), flacData))
        {
            auto reader = kf::audio::Reader::flacFromBytes (std::move (flacData));
            if (reader != nullptr && reader->lengthInSamples > 0)
            {
                audio.setSize (1, (int) reader->lengthInSamples);
                reader->read (audio.getArrayOfWritePointers(), 1, 0, audio.getNumSamples());
                rate = reader->sampleRate;
            }
        }
        name = sample->getStringAttribute ("name");
        xml->removeChildElement (sample, true);
    }

    // The original's replaceState: the tree as loaded, each knob from its PARAM.
    if (xml->hasTagName ("IVI"))
    {
        std::lock_guard<std::recursive_mutex> l (treeLock);
        tree = treeOf (*xml);
        connectKnobsToTree();
    }

    if (audio.getNumSamples() > 0)
    {
        {
            // the project's own sample: the source at once, so saving again before it's analysed keeps it
            std::lock_guard<std::mutex> lock (modelMutex);
            sourceAudio = std::move (audio);
            sourceRate = rate;
            sampleName = name;
            candidate.reset();
        }
        auto apply = [this] { startAnalysis(); };
        if (kf::messages::isThisTheMessageThread())
            apply();
        else
            kf::messages::post ([aliveFlag = alive, apply]
            {
                if (aliveFlag->load()) apply();
            });

        // What the knobs set would only rebuild or analyse again: the analysis above does.
        needsRebuild = false;
        needsReanalysis = false;
    }
}

} // namespace kal::ivi
