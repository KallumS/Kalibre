#include "Locks.h"
#include "OwnedArray.h"
#include "Pen.h"
#include "Window.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "MidiMessage.h"
#include "Maths.h"
#include "NoteSplitter.h"
#include "AudioFiles.h"
#include "PluginWindow.h"
#include "Messages.h"
#include "Base64.h"
#include "OwnTypes.h"
#include "XmlElement.h"
#include <limits>
#include <array>
#include "MorphProcessor.h"
#include "Notepad.h"
#include "JsfxDevice.h"
#include "LuaTool/LuaTool.h"

#include "BuiltinInstruments.h"
#include "Editors.h"
#include "ContainerProcessor.h"
#include "MultibandProcessor.h"
#include "Gain.h"
#include <chrono>
#include <cstring>
#include "StereoSplitProcessor.h"
#include "DrumMachine.h"
#include "DrumPadsDevice.h"
#include "ClipLauncherDevice.h"
#include "HardwareInsert.h"
#include "Morph.h"
#include "PluginManager.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

std::function<void (std::function<void (const PluginRef&)>)> MorphProcessor::choosePlugin;

PluginRef morphRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "xy-morph";
    r.name = "X/Y Morph";
    r.manufacturer = "Kalibre";
    return r;
}

namespace
{
// An instrument with two stereo outputs: silence on the first, a steady 0.25
// on the second (the tests use it for instruments' further outputs).
// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class MultiOutTest : public kf::audio::Processor
{
public:
    kf::String getName() const override { return "Multi-Out Test"; }
    Layout layout() const override
    {
        Layout l { 0, 0 };
        l.moreOutputs = { { "Main", 2, true }, { "Aux", 2, false } };
        return l;
    }
    Description describe() const override { Description d; d.instrument = true; return d; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        m.clear();
        b.clear();
        for (int ch = 2; ch < b.getNumChannels(); ++ch)
        {
            auto* w = b.getWritePointer (ch);
            for (int i = 0; i < b.getNumSamples(); ++i) w[i] = 0.25f;
        }
    }
    // Each output stereo or off; no inputs.
    bool supportsBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        for (int o : out) if (o != 0 && o != 2) return false;
        return in.empty();
    }
    bool acceptsMidi() const override { return true; }
};

// A device that only delays the sound by a fixed number of samples and says
// so: the tests use it to hold plug-in delay compensation to account.
// The tests' simple devices, Kalibre's own processors (stage 6, 0199 layer 3),
// held by their DeviceInstances.
class LatencyTest : public kf::audio::Processor
{
public:
    explicit LatencyTest (int samples) : delay (samples) { setLatencySamples (samples); }
    kf::String getName() const override { return "Latency Test"; }
    void prepareToPlay (double, int) override { line.setSize (2, delay + 1); line.clear(); pos = 0; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer&) override
    {
        const int size = line.getNumSamples();
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                line.setSample (ch, pos, b.getSample (ch, i));
                b.setSample (ch, i, line.getSample (ch, (pos + 1) % size));
            }
            pos = (pos + 1) % size;
        }
    }

private:
    int delay;
    kf::audio::Buffer<float> line;
    int pos = 0;
};

// For the tests: a plug-in that turns the sound down or up by so many dB.
class GainTest : public LatencyTest
{
public:
    explicit GainTest (float db) : LatencyTest (0), gain (kf::audio::decibelsToGain (db)) {}
    kf::String getName() const override { return "Gain Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override { LatencyTest::processBlock (b, m); b.applyGain (gain); }

private:
    float gain;
};

// Plays quiet noise over what comes in, never the same twice, as a synth's drift is (0221).
class ChanceTest : public LatencyTest
{
public:
    ChanceTest() : LatencyTest (0) {}
    kf::String getName() const override { return "Chance Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        LatencyTest::processBlock (b, m);
        for (int i = 0; i < b.getNumSamples(); ++i)
            for (int ch = 0; ch < 2; ++ch)
            {
                now = now * 1664525u + 1013904223u;
                b.addSample (ch, i, (float) (std::int32_t) now * (0.1f / 2147483648.0f));
            }
    }

private:
    std::uint32_t now = (std::uint32_t) kf::time::msCounter() * 2654435761u;
};

// Passes sound on until it has played so many samples, then puts out what isn't a number, as
// a filter that has blown up does: until it's reset, or for good (0220). Or, `loud`, numbers
// far too big to be sound, as SINE Player's first ones can be (0239).
class BrokenTest : public LatencyTest
{
public:
    BrokenTest (int samples, bool always, bool loud) : LatencyTest (0), after (samples), forGood (always), tooLoud (loud) {}
    kf::String getName() const override { return "Broken Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        LatencyTest::processBlock (b, m);
        for (int i = 0; i < b.getNumSamples(); ++i, ++played)
            if (played >= after && (forGood || ! mended))
                for (int ch = 0; ch < b.getNumChannels(); ++ch) b.setSample (ch, i, tooLoud ? (ch == 0 ? 183586.0f : -4.86e30f) : ch == 0 ? std::numeric_limits<float>::quiet_NaN() : std::numeric_limits<float>::infinity());
    }
    void reset() override { if (played >= after) mended = true; }

private:
    const int after;
    const bool forGood, tooLoud;
    long long played = 0;
    bool mended = false;
};

// A gain with one parameter, read once at the start of each call as most
// plug-ins read theirs: what sample-accurate automation is tested on (0089).
class ParamGainTest : public LatencyTest
{
public:
    ParamGainTest() : LatencyTest (0)
    {
        auto g = std::make_unique<kf::audio::ParameterFloat> ("gain", 1, "Gain", kf::audio::Range<float> (0.0f, 1.0f), 1.0f);   // continuous, not in 0.01 steps
        gain = g.get();
        addParameter (std::move (g));
    }
    kf::String getName() const override { return "Parameter Gain Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override { LatencyTest::processBlock (b, m); b.applyGain (gain->get()); }

private:
    kf::audio::ParameterFloat* gain = nullptr;
};

// For the tests of plug-ins apart (0192, layer 4): a gain whose second parameter,
// Crash, makes its next block crash with a bad memory access, as a plug-in with a
// bug does. Only ever played in a helper of its own: in Kalibre it would end Kalibre.
// Its state is its gain (4 bytes, a float, little-endian as JUCE's streams wrote it),
// so a test can see the settings come back.
class CrashTest : public LatencyTest
{
public:
    CrashTest() : LatencyTest (0)
    {
        auto g = std::make_unique<kf::audio::ParameterFloat> ("gain", 1, "Gain", kf::audio::Range<float> (0.0f, 1.0f), 1.0f);
        gain = g.get();
        addParameter (std::move (g));
        auto c = std::make_unique<kf::audio::ParameterBool> ("crash", 1, "Crash", false);
        crash = c.get();
        addParameter (std::move (c));
    }
    kf::String getName() const override { return "Crash Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        if (crash->get())
        {
            volatile int* nowhere = nullptr;
            *nowhere = 1;   // the crash
        }
        LatencyTest::processBlock (b, m);
        b.applyGain (gain->get());
    }
    std::vector<std::uint8_t> getState() const override
    {
        const float g = gain->get();
        std::uint32_t bits;
        std::memcpy (&bits, &g, 4);
        return { (std::uint8_t) bits, (std::uint8_t) (bits >> 8), (std::uint8_t) (bits >> 16), (std::uint8_t) (bits >> 24) };
    }
    void setState (const std::uint8_t* d, std::size_t size) override
    {
        if (size < 4) return;
        const std::uint32_t bits = (std::uint32_t) d[0] | ((std::uint32_t) d[1] << 8) | ((std::uint32_t) d[2] << 16) | ((std::uint32_t) d[3] << 24);
        float g;
        std::memcpy (&g, &bits, 4);
        *gain = g;
    }

private:
    kf::audio::ParameterFloat* gain = nullptr;
    kf::audio::ParameterBool* crash = nullptr;
};

// A device that takes a fixed time each block, as a heavy plug-in does: the
// tests see it played on several threads at once (decision 0078).
class BusyTest : public LatencyTest
{
public:
    explicit BusyTest (double ms) : LatencyTest (0), seconds (ms / 1000.0) {}
    kf::String getName() const override { return "Busy Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        LatencyTest::processBlock (b, m);
        const auto until = std::chrono::steady_clock::now() + std::chrono::duration<double> (seconds);
        while (std::chrono::steady_clock::now() < until) {}
    }

private:
    double seconds;
};

// Passes sound through, counting the blocks it plays: the tests see that a render plays only
// what's heard (UAT 23 December, 3).
class CountTest : public LatencyTest
{
public:
    explicit CountTest (int which) : LatencyTest (0), count (blocksCounted()[(size_t) (which & 7)]) {}
    kf::String getName() const override { return "Count Test"; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override { ++count; LatencyTest::processBlock (b, m); }

private:
    std::atomic<int>& count;
};

std::unique_ptr<DeviceInstance> held (std::unique_ptr<kf::audio::Processor> p)
{
    return std::make_unique<DeviceInstance> (std::move (p));
}
} // namespace

namespace
{
// A device with a sidechain input that plays only its sidechain: the tests use
// it to hold sidechain routing to account.
// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class SidechainTest : public kf::audio::Processor
{
public:
    kf::String getName() const override { return "Sidechain Test"; }
    Layout layout() const override
    {
        Layout l { 0, 0 };
        l.moreInputs = { { "In", 2, true }, { "Sidechain", 2, false } };
        l.moreOutputs = { { "Out", 2, true } };
        return l;
    }
    void prepareToPlay (double, int block) override { copy.setSize (2, std::max (1, block)); }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer&) override
    {
        const int n = b.getNumSamples();
        if (n > copy.getNumSamples()) return;
        const int side = busChannel (true, 1), sides = busChannels (true, 1), outs = busChannels (false, 0);
        copy.clear();
        for (int ch = 0; ch < std::min (2, sides); ++ch) copy.copyFrom (ch, 0, b.getReadPointer (side + ch), n);
        for (int ch = 0; ch < outs; ++ch) std::copy (copy.getReadPointer (std::min (ch, 1)), copy.getReadPointer (std::min (ch, 1)) + n, b.getWritePointer (ch));
    }

private:
    kf::audio::Buffer<float> copy;   // made before playing, not each block as before
};
} // namespace

namespace
{
// For the tests: a sloppily edited sample library (decision 0085), Note
// Position & Volume Fixer's made-up one. Each note sounds late by its own
// amount (by key and velocity), its attack rising over a while; keys 64, 67
// and 71 too loud or too quiet. CC7 is channel volume on the General MIDI
// curve, 100 to begin with.
// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class SloppyTest : public kf::audio::Processor
{
public:
    static double hash (int n)
    {
        std::uint32_t x = (std::uint32_t) n ^ 0x9e3779b9u;
        x *= 0x85ebca6bu; x ^= x >> 13; x *= 0xc2b2ae35u; x ^= x >> 16;
        return x / 4294967296.0;
    }
    static double delayMs (int p, int v) { return 45 + 70 * hash (p * 7 + 1) + (127 - v) * 0.12; }
    static double attackMs (int p) { return 12 + 30 * hash (p * 13 + 5); }
    static double gainDb (int p, int v) { return -34 + 0.25 * v - 0.08 * (p - 60) + (p == 64 ? 5.0 : p == 67 ? -4.0 : p == 71 ? 3.5 : 0.0); }

    kf::String getName() const override { return "Sloppy Library Test"; }
    Layout layout() const override { return { 0, 2 }; }
    Description describe() const override { Description d; d.instrument = true; return d; }
    void prepareToPlay (double r, int) override { rate = r; for (auto& v : voices) v = {}; cc7 = 100; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& midi) override
    {
        b.clear();
        auto it = midi.begin();
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            for (; it != midi.end() && (*it).samplePosition <= i; ++it)
            {
                const kf::midi::Message m ((*it).data, (*it).numBytes, (double) (*it).samplePosition);
                if (m.isNoteOn())
                {
                    for (auto& v : voices)
                        if (! v.on) { v = { true, m.getNoteNumber(), m.getVelocity(), 0, -1 }; break; }
                }
                else if (m.isNoteOff())
                {
                    for (auto& v : voices) if (v.on && v.pitch == m.getNoteNumber() && v.off < 0) v.off = v.age;
                }
                else if (m.isController() && m.getControllerNumber() == 7) cc7 = m.getControllerValue();
                else if (m.isAllNotesOff() || m.isAllSoundOff()) for (auto& v : voices) v = {};
            }
            double out = 0;
            for (auto& v : voices)
            {
                if (! v.on) continue;
                const double t = (v.age - delayMs (v.pitch, v.vel) / 1000 * rate) / rate;
                ++v.age;
                if (t < 0) continue;
                const double A = attackMs (v.pitch) / 1000;
                double env = t < A ? 0.5 * (1 - std::cos (kf::pi<double> * t / A)) : std::exp (-(t - A) * 0.6);
                if (v.off >= 0)
                {
                    const double tr = (double) (v.age - v.off) / rate;
                    env *= std::exp (-tr * 12);
                    if (tr > 0.8) { v.on = false; continue; }
                }
                const double f0 = 440 * std::pow (2.0, (v.pitch - 69) / 12.0);
                double s = 0;
                for (int h = 1; h <= 6 && h * f0 <= rate * 0.45; ++h) s += std::sin (kf::twoPi<double> * h * f0 * t + hash (v.pitch * 31 + h) * 6.283) / h;
                out += std::pow (10.0, gainDb (v.pitch, v.vel) / 20) * env * s * 0.5;
            }
            out *= std::pow (cc7 / 127.0, 2.0);
            b.setSample (0, i, (float) out);
            b.setSample (1, i, (float) out);
        }
    }
    double getTailLengthSeconds() const override { return 1; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }

private:
    struct Voice { bool on = false; int pitch = 0, vel = 0; std::int64_t age = 0, off = -1; };
    std::array<Voice, 32> voices {};
    double rate = 48000;
    int cc7 = 100;
};

// For the tests: a free-running arpeggiator (decision 0064). Whatever comes
// in is dropped; out comes a C5 every quarter of a second, a tenth long.
// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class ArpTest : public kf::audio::Processor
{
public:
    kf::String getName() const override { return "Arp Test"; }
    Layout layout() const override { return { 0, 0 }; }   // no sound in or out, as before
    void prepareToPlay (double r, int) override { rate = r; at = 0; }
    void processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m) override
    {
        m.clear();
        const auto every = (std::int64_t) (rate * 0.25), length = (std::int64_t) (rate * 0.1);
        const std::uint8_t on[] { 0x90, 72, 100 }, off[] { 0x80, 72, 0 };
        for (int i = 0; i < b.getNumSamples(); ++i, ++at)
        {
            if (at % every == 0) m.addEvent (on, 3, i);
            if (at % every == length) m.addEvent (off, 3, i);
        }
    }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return true; }

private:
    double rate = 48000;
    std::int64_t at = 0;
};
} // namespace

std::array<std::atomic<int>, 8>& blocksCounted()
{
    static std::array<std::atomic<int>, 8> counts {};
    return counts;
}

std::unique_ptr<DeviceInstance> makeBuiltIn (const PluginRef& ref, PluginManager& pm)
{
    if (ref.identifier == "test-arp") return held (std::make_unique<ArpTest>());
    if (ref.identifier == "test-sloppy") return held (std::make_unique<SloppyTest>());
    if (ref.identifier == "test-param-gain") return held (std::make_unique<ParamGainTest>());
    if (ref.identifier == "test-crash") return held (std::make_unique<CrashTest>());   // only ever apart (0192)
    if (ref.identifier == "note-splitter") return held (std::make_unique<NoteSplitterProcessor>());   // decision 0083
    if (auto j = makeJsfx (ref)) return j;   // the family's JSFX (decision 0066)
    if (ref.identifier == "instant-virtual-instrument") return makeInstantVirtualInstrument();   // decision 0067
    if (ref.identifier == "scaleview") return makeScaleView();   // decision 0093
    if (ref.identifier == "notepad") return makeNotepad();   // decision 0216
    if (auto t = makeLuaTool (ref)) return t;   // the family's ReaImGui tools (decision 0068)
    if (ref.identifier == "test-chance") return held (std::make_unique<ChanceTest>());
    if (ref.identifier == "test-sidechain") return held (std::make_unique<SidechainTest>());
    if (ref.identifier == "test-multiout") return held (std::make_unique<MultiOutTest>());
    if (ref.identifier == "xy-morph") return held (std::make_unique<MorphProcessor> (pm));
    if (ref.identifier == "container") return held (std::make_unique<ContainerProcessor> (pm));
    if (ref.identifier == "multiband") return held (std::make_unique<MultibandProcessor> (pm));   // decision 0126
    if (ref.identifier == "stereo-split") return held (std::make_unique<StereoSplitProcessor> (pm));   // decision 0127
    if (ref.identifier == "drums") return held (std::make_unique<DrumMachine> (pm));   // decision 0105
    if (ref.identifier == "drum-pads") return held (std::make_unique<DrumPadsProcessor> (pm));   // decision 0128
    if (ref.identifier == "clip-launcher") return held (std::make_unique<ClipLauncherProcessor>());   // decision 0152
    if (auto inst = makeInstrument (ref)) return inst;
    if (ref.identifier == "hardware-insert") return held (std::make_unique<HardwareInsert>());
    if (kf::String (ref.identifier).startsWith ("test-gain:"))
        return held (std::make_unique<GainTest> (kf::String (ref.identifier).fromFirstOccurrenceOf (":", false, false).getFloatValue()));
    if (kf::String (ref.identifier).startsWith ("test-broken:") || kf::String (ref.identifier).startsWith ("test-loud:"))
        return held (std::make_unique<BrokenTest> (kf::String (ref.identifier).fromFirstOccurrenceOf (":", false, false).getIntValue(),
                                                   kf::String (ref.identifier).endsWith (":always"), kf::String (ref.identifier).startsWith ("test-loud:")));
    if (kf::String (ref.identifier).startsWith ("test-busy:"))
        return held (std::make_unique<BusyTest> (kf::String (ref.identifier).fromFirstOccurrenceOf (":", false, false).getDoubleValue()));
    if (kf::String (ref.identifier).startsWith ("test-count:"))
        return held (std::make_unique<CountTest> (kf::String (ref.identifier).fromFirstOccurrenceOf (":", false, false).getIntValue()));
    if (kf::String (ref.identifier).startsWith ("test-latency:"))
        return held (std::make_unique<LatencyTest> (kf::String (ref.identifier).fromFirstOccurrenceOf (":", false, false).getIntValue()));
    return nullptr;
}

kf::String MorphProcessor::Corner::name() const
{
    switch (kind)
    {
        case Kind::Plugin: return kf::String (ref.name);
        case Kind::Sample: return file.getFileNameWithoutExtension();
        case Kind::Empty:  break;
    }
    return "Empty";
}

DevicePanel* makeMorphEditor (DeviceInstance&, MorphProcessor&);   // below

MorphProcessor::MorphProcessor (PluginManager& pm)
    : plugins (pm)
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<MorphProcessor> ([] (DeviceInstance& held, MorphProcessor& p) { return makeMorphEditor (held, p); }), true);
    (void) panel;
    auto px = std::make_unique<MorphParameter> ("x", "X", 0.0f);
    auto py = std::make_unique<MorphParameter> ("y", "Y", 1.0f);
    x = px.get();
    y = py.get();
    addParameter (std::move (px));
    addParameter (std::move (py));
}

MorphProcessor::~MorphProcessor()
{
    *alive = false;
    for (auto& w : windows) w.reset();   // the corners' windows go before their plug-ins
}

kf::audio::Processor::Description MorphProcessor::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = "xy-morph";
    d.category = "Effect";
    return d;
}

// A corner's window goes before its plug-in does.
static void dropEditor (MorphProcessor::Corner& c)
{
    if (c.plugin)
        editors::close (c.plugin->getActiveEditor());
}

//==============================================================================
// A corner's plug-in in a window of its own: "X/Y Morph  A: Serum" (a PluginWindow, 0197 layer 7).

void MorphProcessor::showCornerWindow (int c)
{
    if (c < 0 || c >= 4) return;
    auto* plug = corners[(size_t) c].plugin.get();
    if (plug == nullptr) return;
    if (! windows[(size_t) c])
    {
        auto* editor = editors::open (*plug);
        std::weak_ptr<bool> token = alive;
        auto w = std::make_unique<PluginWindow> ("X/Y Morph  " + kf::String (morph::cornerName (c)) + ": " + corners[(size_t) c].name(), editor,
                                                 [this, token, c] { if (! token.expired()) closeCornerWindow (c); });
        // Each corner a step further along, beside Kalibre's window.
        if (auto* top = kf::ui::Window::activeWindow())   // Kalibre's own (JUCE's saw none of them)
        {
            const auto middle = top->screenArea().toNearestInt().getCentre();
            // From its plug-in's own size: the window can take it a moment later (Build 905:
            // on CI's Mac it was 784 by 510 here, the plug-in's 900 by 260 soon after).
            const int width = editor != nullptr ? editor->getWidth() : w->getWidth(), height = editor != nullptr ? editor->getHeight() : w->getHeight();
            w->setTopLeftPosition ({ middle.x + 40 * c - width / 2, middle.y + 30 * c - height / 2 });
        }
        else w->centreWithSize (w->getWidth(), w->getHeight());
        windows[(size_t) c] = std::move (w);
    }
    windows[(size_t) c]->setVisible (true);
    windows[(size_t) c]->toFront (true);
    if (onWindowsChanged) onWindowsChanged();
}

void MorphProcessor::closeCornerWindow (int c)
{
    if (c < 0 || c >= 4 || ! windows[(size_t) c]) return;
    // Its plug-in's window goes now; the window itself a little later (0115).
    if (auto* w = windows[(size_t) c].get()) { w->onClosed = nullptr; w->empty(); w->setVisible (false); }
    editors::retireOwn (std::move (windows[(size_t) c]));
    if (onWindowsChanged) onWindowsChanged();
}

bool MorphProcessor::loadPlugin (int c, const PluginRef& ref, kf::String& error)
{
    auto instance = plugins.create (ref, rate, block, error);
    if (! instance) return false;
    instance->setPlayConfigDetails (2, 2, rate, block);
    instance->prepareToPlay (rate, block);
    closeCornerWindow (c);
    {
        const kf::ScopedLock sl (cornerLock);
        auto& corner = corners[(size_t) c];
        dropEditor (corner);
        corner.kind = Corner::Kind::Plugin;
        corner.ref = ref;
        corner.plugin = std::move (instance);
        corner.sample.setSize (0, 0);
    }
    updateLatency();
    if (onCornersChanged) onCornersChanged();
    return true;
}

bool MorphProcessor::loadSample (int c, const kf::File& f, kf::String& error)
{
    auto reader = audiofile::open (f);
    if (! reader) { error = "That file isn't audio Kalibre can read."; return false; }
    const auto frames = (int) kf::smallest<std::int64_t> (reader->lengthInSamples, (std::int64_t) (reader->sampleRate * 60));
    kf::audio::Buffer<float> buf (2, frames);
    audiofile::read (*reader, buf, 0, frames, 0, true, true);
    closeCornerWindow (c);
    {
        const kf::ScopedLock sl (cornerLock);
        auto& corner = corners[(size_t) c];
        dropEditor (corner);
        corner.kind = Corner::Kind::Sample;
        corner.file = f;
        corner.sample = std::move (buf);
        corner.sampleRate = reader->sampleRate;
        corner.plugin.reset();
    }
    updateLatency();
    if (onCornersChanged) onCornersChanged();
    return true;
}

void MorphProcessor::clearCorner (int c)
{
    closeCornerWindow (c);
    {
        const kf::ScopedLock sl (cornerLock);
        dropEditor (corners[(size_t) c]);
        corners[(size_t) c] = Corner();
    }
    updateLatency();
    if (onCornersChanged) onCornersChanged();
}

void MorphProcessor::updateLatency()
{
    int most = 0;
    for (auto& c : corners) if (c.plugin) most = kf::largest (most, c.plugin->getLatencySamples());
    for (size_t i = 0; i < 4; ++i)
    {
        delayLines[i].setSize (2, kf::largest (1, most + block + 1));
        delayLines[i].clear();
        delayWrite[i] = 0;
    }
    if (most != getLatencySamples()) setLatencySamples (most);
}

void MorphProcessor::prepareToPlay (double sr, int bs)
{
    rate = sr;
    block = bs;
    scratch.setSize (2, bs);
    sum.setSize (2, bs);
    scratchMidi.ensureSize (2048);
    for (auto& c : corners)
        if (c.plugin)
        {
            c.plugin->setPlayConfigDetails (2, 2, sr, bs);
            c.plugin->prepareToPlay (sr, bs);
        }
    updateLatency();
    for (auto& v : voices) v = Voice();
}

void MorphProcessor::releaseResources()
{
    for (auto& c : corners) if (c.plugin) c.plugin->releaseResources();
}

// What its corners and the lines after them hold let go, or one that broke stays so (0239).
void MorphProcessor::reset()
{
    const kf::ScopedLock sl (cornerLock);
    for (auto& c : corners) if (c.plugin) c.plugin->reset();
    for (auto& line : delayLines) line.clear();
    for (auto& v : voices) v = Voice();
}

void MorphProcessor::renderSamples (kf::audio::Buffer<float>& out, const kf::midi::Buffer& midi, const std::array<float, 4>& w)
{
    const int n = out.getNumSamples();
    int sampleIndex = 0;
    auto renderTo = [&] (int end)
    {
        for (auto& v : voices)
        {
            if (v.corner < 0) continue;
            const auto& c = corners[(size_t) v.corner];
            if (c.kind != Corner::Kind::Sample || c.sample.getNumSamples() == 0) { v.corner = -1; continue; }
            const float cw = w[(size_t) v.corner];
            for (int i = sampleIndex; i < end; ++i)
            {
                const auto p = (int) v.pos;
                if (p + 1 >= c.sample.getNumSamples()) { v.corner = -1; break; }
                const auto f = (float) (v.pos - p);
                if (v.releasing) { v.fade -= 1.0f / (float) (0.05 * rate); if (v.fade <= 0) { v.corner = -1; break; } }
                const float g = v.gain * cw * v.fade;
                for (int ch = 0; ch < 2; ++ch)
                {
                    const auto* s = c.sample.getReadPointer (ch);
                    out.addSample (ch, i, g * (s[p] + (s[p + 1] - s[p]) * f));
                }
                v.pos += v.step;
            }
        }
        sampleIndex = end;
    };
    for (const auto m : midi)
    {
        renderTo (kf::limit (0, n, m.samplePosition));
        const kf::midi::Message msg (m.data, m.numBytes, m.samplePosition);
        if (msg.isNoteOn())
        {
            for (int c = 0; c < 4; ++c)
            {
                if (corners[(size_t) c].kind != Corner::Kind::Sample) continue;
                auto v = std::find_if (voices.begin(), voices.end(), [] (const Voice& x) { return x.corner < 0; });   // an iterator, not always a pointer (MSVC)
                if (v == voices.end()) v = voices.begin();
                v->corner = c;
                v->note = msg.getNoteNumber();
                v->pos = 0;
                v->step = std::pow (2.0, (msg.getNoteNumber() - 60) / 12.0) * corners[(size_t) c].sampleRate / rate;
                v->gain = msg.getFloatVelocity();
                v->releasing = false;
                v->fade = 1.0f;
            }
        }
        else if (msg.isNoteOff())
        {
            for (auto& v : voices) if (v.note == msg.getNoteNumber()) v.releasing = true;
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
        {
            for (auto& v : voices) v.corner = -1;
        }
    }
    renderTo (n);
}

void MorphProcessor::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    auto& buffer = audio;
    const int n = buffer.getNumSamples();
    const kf::ScopedTryLock tl (cornerLock);
    if (! tl.isLocked() || n > scratch.getNumSamples()) { buffer.clear(); return; }

    const auto w = morph::weightsAt (x->get(), y->get());
    sum.clear();
    const int latency = getLatencySamples();
    bool anyPlugin = false, anySample = false;

    for (size_t c = 0; c < 4; ++c)
    {
        auto& corner = corners[c];
        if (corner.kind == Corner::Kind::Sample) anySample = true;
        if (! corner.plugin) continue;
        anyPlugin = true;
        for (int ch = 0; ch < 2; ++ch) scratch.copyFrom (ch, 0, buffer, kf::smallest (ch, buffer.getNumChannels() - 1), 0, n);
        scratchMidi.clear();
        scratchMidi.addEvents (midi, 0, n, 0);
        corner.plugin->setPerNote (isPerNote());   // its track's MPE (0208)
        corner.plugin->processBlock (scratch, scratchMidi);

        // Held back by the difference to the slowest corner.
        const int hold = latency - corner.plugin->getLatencySamples();
        auto& line = delayLines[c];
        const int size = line.getNumSamples();
        for (int i = 0; i < n; ++i)
        {
            for (int ch = 0; ch < 2; ++ch)
            {
                line.setSample (ch, delayWrite[c], scratch.getSample (ch, i));
                const int r = (delayWrite[c] - hold + size) % size;
                sum.addSample (ch, i, w[c] * line.getSample (ch, r));
            }
            delayWrite[c] = (delayWrite[c] + 1) % size;
        }
    }
    if (anySample) renderSamples (sum, midi, w);

    if (anyPlugin || anySample)
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch) buffer.copyFrom (ch, 0, sum, kf::smallest (ch, 1), 0, n);
    // With no corners at all, the sound passes through.
    midi.clear();
}

std::vector<std::uint8_t> MorphProcessor::getState() const
{
    kf::XmlElement xml ("XYMorph");
    xml.setAttribute ("x", (double) x->get());
    xml.setAttribute ("y", (double) y->get());
    for (int c = 0; c < 4; ++c)
    {
        auto* e = xml.createNewChildElement ("Corner");
        const auto& corner = corners[(size_t) c];
        e->setAttribute ("index", c);
        if (corner.kind == Corner::Kind::Plugin && corner.plugin)
        {
            e->setAttribute ("kind", "plugin");
            e->setAttribute ("ref", kf::String (corner.ref.description));
            e->setAttribute ("format", kf::String (corner.ref.format));
            e->setAttribute ("identifier", kf::String (corner.ref.identifier));
            e->setAttribute ("name", kf::String (corner.ref.name));
            e->setAttribute ("uid", corner.ref.uid);
            const auto state = corner.plugin->getStateInformation();
                        e->setAttribute ("state", kf::base64::blockToText (state.data(), state.size()));
        }
        else if (corner.kind == Corner::Kind::Sample)
        {
            e->setAttribute ("kind", "sample");
            e->setAttribute ("file", corner.file.getFullPathName());
        }
    }
    const auto bytes = kf::xml::toBinary (xml);
    return { bytes.begin(), bytes.end() };
}

void MorphProcessor::setState (const std::uint8_t* data, std::size_t size)
{
    auto xml = kf::xml::fromBinary (data, size);
    if (! xml || ! xml->hasTagName ("XYMorph")) return;
    *x = (float) xml->getDoubleAttribute ("x", 0.0);
    *y = (float) xml->getDoubleAttribute ("y", 1.0);
    for (auto* e : xml->getChildWithTagNameIterator ("Corner"))
    {
        const int c = kf::limit (0, 3, e->getIntAttribute ("index"));
        kf::String error;
        const auto& kind = e->getStringAttribute ("kind");
        if (kind == "plugin")
        {
            PluginRef r;
            r.description = e->getStringAttribute ("ref");
            r.format = e->getStringAttribute ("format");
            r.identifier = e->getStringAttribute ("identifier");
            r.name = e->getStringAttribute ("name");
            r.uid = e->getIntAttribute ("uid");
            // The same plug-in is kept, and left alone if it's set the same (a knob's undo).
            const auto& has = corners[(size_t) c];
            const bool same = has.kind == Corner::Kind::Plugin && has.plugin != nullptr && has.ref.format == r.format && has.ref.identifier == r.identifier && has.ref.uid == r.uid;
            if (same && editors::setAlready (*has.plugin, e->getStringAttribute ("state"))) continue;
            if (same || loadPlugin (c, r, error))
            {
                std::string state;
                kf::base64::blockFromText (e->getStringAttribute ("state"), state);
                corners[(size_t) c].plugin->setStateInformation (state.data(), (int) state.size());
            }
            else
            {
                // A missing plug-in keeps its place (VST-Morpher's decision 0010).
                corners[(size_t) c].kind = Corner::Kind::Plugin;
                corners[(size_t) c].ref = r;
            }
        }
        else if (kind == "sample")
            loadSample (c, kf::File (e->getStringAttribute ("file")), error);
    }
}

//==============================================================================
namespace
{
class Pad : public kf::ui::View, private kf::Timer
{
public:
    explicit Pad (MorphProcessor& p) : proc (p)
    {
        setWantsKeyboardFocus (true);
        describe (kf::ui::Role::none, "X/Y pad", "Drag the point to morph between the four corners. The arrow keys move it.");
        startTimerHz (30);
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        auto r = uikf::area (*this).toFloat().reduced (1.0f);
        g.setColour (theme::roll);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (theme::rule);
        for (int i = 1; i < 4; ++i)
        {
            g.drawVerticalLine (kf::roundToInt (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
            g.drawHorizontalLine (kf::roundToInt (r.getY() + r.getHeight() * (float) i / 4.0f), r.getX(), r.getRight());
        }
        g.setColour (theme::edge);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
        const auto w = morph::weightsAt (proc.x->get(), proc.y->get());
        g.setFont (theme::font (theme::smallPoints));
        for (int c = 0; c < 4; ++c)
        {
            const auto pos = morph::cornerPosition (c);
            const auto label = kf::String (morph::cornerName (c)) + "  " + proc.corner (c).name() + "  " + kf::String (kf::roundToInt (w[(size_t) c] * 100)) + "%";
            auto area = kf::draw::Rect (r.getWidth() * 0.5f - 8.0f, 18.0f)
                            .withPosition (pos[0] < 0.5f ? r.getX() + 6.0f : r.getCentreX() + 2.0f,
                                           pos[1] > 0.5f ? r.getY() + 4.0f : r.getBottom() - 22.0f);
            g.setColour (theme::text);
            g.drawFittedText (label, area.toNearestInt(), pos[0] < 0.5f ? kf::draw::centredLeft : kf::draw::centredRight, 1);
        }
        const auto point = kf::draw::Point (r.getX() + proc.x->get() * r.getWidth(), r.getBottom() - proc.y->get() * r.getHeight());
        g.setColour (dragging ? theme::accent : theme::control);
        g.fillEllipse (kf::draw::Rect (16.0f, 16.0f).withCentre (point));
        g.setColour (theme::ink);
        g.drawEllipse (kf::draw::Rect (16.0f, 16.0f).withCentre (point), 1.5f);
        if (hasKeyboardFocus()) theme::drawFocusRing (g, r.expanded (0.0f), 6.0f);
    }

    void mouseDown (const kf::ui::Mouse& m) override
    {
        const uikf::Event e (m);
        dragging = true;
        proc.x->beginChangeGesture();
        proc.y->beginChangeGesture();
        mouseDrag (m);
    }

    void mouseDrag (const kf::ui::Mouse& m) override
    {
        const uikf::Event e (m);
        const auto r = uikf::area (*this).toFloat().reduced (1.0f);
        proc.x->setValueNotifyingHost (kf::limit (0.0f, 1.0f, ((float) e.x - r.getX()) / r.getWidth()));
        proc.y->setValueNotifyingHost (kf::limit (0.0f, 1.0f, (r.getBottom() - (float) e.y) / r.getHeight()));
        repaint();
    }

    void mouseUp (const kf::ui::Mouse&) override
    {
        dragging = false;
        proc.x->endChangeGesture();
        proc.y->endChangeGesture();
        repaint();
    }

    bool keyPressed (const kf::ui::Key& key) override
    {
        using K = kf::ui::Key;
        const auto& k = key;
        const float step = k.modifiers().isShiftDown() ? 0.1f : 0.02f;
        if (k == K::left)  { proc.x->setValueNotifyingHost (kf::largest (0.0f, proc.x->get() - step)); return true; }
        if (k == K::right) { proc.x->setValueNotifyingHost (kf::smallest (1.0f, proc.x->get() + step)); return true; }
        if (k == K::up)    { proc.y->setValueNotifyingHost (kf::smallest (1.0f, proc.y->get() + step)); return true; }
        if (k == K::down)  { proc.y->setValueNotifyingHost (kf::largest (0.0f, proc.y->get() - step)); return true; }
        return false;
    }

    void timerCallback() override { repaint(); }

    MorphProcessor& proc;
    bool dragging = false;
};

class MorphEditor : public DevicePanel
{
public:
    // `held` is the Morph as the engine holds it (its DeviceInstance), `p` the Morph itself.
    MorphEditor (DeviceInstance& held, MorphProcessor& p) : DevicePanel (held), proc (p), pad (p)
    {
        addAndMakeVisible (pad);
        for (int c = 0; c < 4; ++c)
        {
            auto* b = buttons.add (new theme::HouseButton (kf::String (morph::cornerName (c))));
            // A corner with a plug-in: its window. Empty or a sample, or a right-click: what it plays.
            b->onClick = [this, c]
            {
                if (! kf::ui::modifiersNow().isPopupMenu() && proc.corner (c).plugin != nullptr) proc.showCornerWindow (c);
                else cornerMenu (c);
            };
            addAndMakeVisible (*b);
        }
        proc.onCornersChanged = [this, alive = std::weak_ptr<bool> (alive)] { if (! alive.expired()) refresh(); };
        proc.onWindowsChanged = [this, alive = std::weak_ptr<bool> (alive)] { if (! alive.expired()) refresh(); };
        setResizable (true, false);
        setSize (360, 300);
        refresh();
    }

    ~MorphEditor() override
    {
        proc.onCornersChanged = nullptr;
        proc.onWindowsChanged = nullptr;
    }

    void cornerMenu (int c)
    {
        kf::ui::Menu m;
        m.addItem (ui::u8 ("Load Plug-in\xe2\x80\xa6"), [this, c]
        {
            if (MorphProcessor::choosePlugin)
                MorphProcessor::choosePlugin ([this, alive = std::weak_ptr<bool> (alive), c] (const PluginRef& r)
                {
                    kf::String error;
                    // Loaded: its window opens, on its own.
                    if (! alive.expired() && proc.loadPlugin (c, r, error)) proc.showCornerWindow (c);
                });
        });
        m.addItem (ui::u8 ("Load Sample\xe2\x80\xa6"), [this, c]
        {
            chooser.open ({ kf::ui::FilePanel::Kind::open, "Choose a sample", {}, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg" },
                                  [this, alive = std::weak_ptr<bool> (alive), c] (const kf::ui::FilePanel::Chosen& fc)
            {
                kf::String error;
                if (! alive.expired() && fc.getResult().existsAsFile()) proc.loadSample (c, fc.getResult(), error);
            });
        });
        m.addItem ("Show Its Window", proc.corner (c).plugin != nullptr, false, [this, c] { proc.showCornerWindow (c); });
        m.addSeparator();
        m.addItem ("Clear", proc.corner (c).kind != MorphProcessor::Corner::Kind::Empty, false, [this, c] { proc.clearCorner (c); });
        uikf::show (m, buttons[c]);
    }

    // Each letter lit while its corner's window is open; "A..." when a click asks what it plays.
    void refresh()
    {
        for (int c = 0; c < 4; ++c)
        {
            const auto& corner = proc.corner (c);
            const kf::String name (morph::cornerName (c));
            auto* b = buttons[c];
            const bool plug = corner.plugin != nullptr;
            b->setButtonText (plug ? name : name + ui::u8 ("\xe2\x80\xa6"));
            b->setToggleState (proc.cornerWindowOpen (c), false);
            b->setTip (plug ? "Corner " + name + ": " + corner.name() + ". Click to open its window; right-click to change what it plays."
                            : "Choose what corner " + name + " plays: a plug-in or a sample.");
        }
        repaint();
    }

    void paint (kf::draw::Canvas& c) override { c.setColour (theme::sunken); c.fillAll(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        auto row = r.removeFromBottom (theme::px (theme::controlHeight));
        const int w = (row.getWidth() - 3 * 6) / 4;
        for (int i = 0; i < 4; ++i) { buttons[i]->setBounds (row.removeFromLeft (w)); row.removeFromLeft (6); }
        r.removeFromBottom (8);
        pad.setBounds (r.toFloat());
    }

    MorphProcessor& proc;
    Pad pad;   // Kalibre's own view (0197)
    kf::OwnedArray<theme::HouseButton> buttons;
    uikf::FilePanels chooser;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};
} // namespace

DevicePanel* makeMorphEditor (DeviceInstance& held, MorphProcessor& p) { return new MorphEditor (held, p); }

} // namespace kal
