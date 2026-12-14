// Kalibre Test Plugin: a VST3 (every system) and an AU (the Mac) that the
// build makes, for the tests only (decision 0192, layer 6). Kalibre's own
// VST3 and AU hosting is proved against JUCE's by loading this one plug-in
// both ways and cancelling one against the other: so everything a host must
// carry is here, and everything it does is exact, from what it's given alone:
//
// - sound in and out (main stereo bus), a sidechain input and a second
//   stereo output, both off until a host turns them on;
// - notes in: a voice per note, a sine, whose phase counts samples from the
//   note's own sample; MIDI out: each note echoed an octave up;
// - parameters: Gain (smooth), Mode (3 steps, with words), Invert (on/off),
//   Latency (0, 100 or 300 samples, told to the host and kept as a delay);
// - the song's position: the play head's beat added, very quietly;
// - three programs; its state (every parameter and a word of its own);
// - a window, a plain one, 400 x 300, resizable;
// - (VST3) note 126 asks the host for a right-click menu, as FabFilter's
//   and u-he's do, fills it with its own items and has the host show it:
//   Brightness says whether the host gave one (1) or not (0), and an item
//   chosen sets Width (Full Width 1, Half Width, tagged 0, 0.5).
//
// It's never installed: the tests load it from the build's own folder.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <pluginterfaces/vst/ivstcontextmenu.h>
#include <pluginterfaces/vst/ivsteditcontroller.h>

#include <array>
#include <atomic>
#include <cmath>

using namespace juce;

namespace
{
class TestPlugin : public AudioProcessor, private VST3ClientExtensions
{
public:
    TestPlugin()
        : AudioProcessor (BusesProperties()
                              .withInput ("Input", AudioChannelSet::stereo(), true)
                              .withOutput ("Output", AudioChannelSet::stereo(), true)
                              .withInput ("Sidechain", AudioChannelSet::stereo(), false)
                              .withOutput ("Second", AudioChannelSet::stereo(), false))
    {
        addParameter (gain = new AudioParameterFloat ({ "gain", 1 }, "Gain", 0.0f, 2.0f, 1.0f));
        addParameter (mode = new AudioParameterChoice ({ "mode", 1 }, "Mode", StringArray { "Through", "Square", "Half" }, 0));
        addParameter (invert = new AudioParameterBool ({ "invert", 1 }, "Invert", false));
        addParameter (latency = new AudioParameterChoice ({ "latency", 1 }, "Latency", StringArray { "0", "100", "300" }, 0));
        // A group of its own (a VST3 unit, an AU clump), as a host must file them; heard nowhere.
        addParameterGroup (std::make_unique<AudioProcessorParameterGroup> (
            "tone", "Tone", "|", std::make_unique<AudioParameterFloat> (ParameterID { "brightness", 1 }, "Brightness", 0.0f, 1.0f, 0.5f),
            std::unique_ptr<AudioParameterFloat> (width = new AudioParameterFloat (ParameterID { "width", 1 }, "Width", 0.0f, 1.0f, 0.25f))));
    }

    const String getName() const override { return "Kalibre Test Plugin"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        if (out != AudioChannelSet::stereo() || in != AudioChannelSet::stereo()) return false;
        for (int i = 1; i < l.inputBuses.size(); ++i)
            if (! l.inputBuses[i].isDisabled() && l.inputBuses[i] != AudioChannelSet::stereo()) return false;
        for (int i = 1; i < l.outputBuses.size(); ++i)
            if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != AudioChannelSet::stereo()) return false;
        return true;
    }

    int latencyNow() const { return std::array<int, 3> { 0, 100, 300 }[(size_t) latency->getIndex()]; }

    void prepareToPlay (double rate, int) override
    {
        sampleRate = rate;
        voices = {};
        ring.assign (2 * 512, 0.0f);
        at = 0;
        told = latencyNow();
        setLatencySamples (told);
    }
    void releaseResources() override {}
    void reset() override { voices = {}; std::fill (ring.begin(), ring.end(), 0.0f); at = 0; }

    void processBlock (AudioBuffer<float>& b, MidiBuffer& midi) override
    {
        const int n = b.getNumSamples();
        if (latencyNow() != told) { told = latencyNow(); setLatencySamples (told); }
        // The song's position: the beat it starts at, very quietly (0 when nothing says).
        double beat = 0;
        if (auto* head = getPlayHead())
            if (auto pos = head->getPosition())
                if (auto ppq = pos->getPpqPosition()) beat = *ppq;
        const float g = gain->get(), sign = invert->get() ? -1.0f : 1.0f;
        const int m = mode->getIndex();
        auto main = getBusBuffer (b, false, 0);
        auto side = getBusBuffer (b, true, 1);
        MidiBuffer out;
        auto it = midi.begin();
        for (int i = 0; i < n; ++i)
        {
            for (; it != midi.end() && (*it).samplePosition <= i; ++it)
            {
                const auto msg = (*it).getMessage();
                // The top note turns its own Width knob (as a knob turned in its window): the host must hear it.
                if (msg.isNoteOn() && msg.getNoteNumber() == 127)
                {
                    width->setValueNotifyingHost (msg.getFloatVelocity());
                    continue;
                }
                if (msg.isNoteOn() && msg.getNoteNumber() == 126)
                {
                    MessageManager::callAsync ([this] { askForMenu(); });
                    continue;
                }
                if (msg.isNoteOn())
                {
                    voices[(size_t) msg.getNoteNumber()] = { true, 0, msg.getFloatVelocity() };
                    out.addEvent (MidiMessage::noteOn (msg.getChannel(), jmin (127, msg.getNoteNumber() + 12), msg.getVelocity()), i);
                }
                else if (msg.isNoteOff())
                {
                    voices[(size_t) msg.getNoteNumber()].on = false;
                    out.addEvent (MidiMessage::noteOff (msg.getChannel(), jmin (127, msg.getNoteNumber() + 12)), i);
                }
            }
            float voice = 0;
            for (int k = 0; k < 128; ++k)
                if (auto& v = voices[(size_t) k]; v.on)
                {
                    const double hz = 440.0 * std::pow (2.0, (k - 69) / 12.0);
                    voice += 0.1f * v.velocity * (float) std::sin (MathConstants<double>::twoPi * hz * (double) v.samples++ / sampleRate);
                }
            for (int ch = 0; ch < main.getNumChannels(); ++ch)
            {
                float x = main.getSample (ch, i);
                if (side.getNumChannels() > ch) x += 0.5f * side.getSample (ch, i);
                if (m == 1) x = x * x;
                else if (m == 2) x *= 0.5f;
                x = sign * g * (x + voice) + 1.0e-4f * (float) std::fmod (beat, 1.0);
                // Held back as long as it says (the latency it reports).
                const size_t len = (size_t) told + 1;
                auto& r = ring[(size_t) ch * 512 + (at + (size_t) i) % len];
                const float delayed = told > 0 ? r : x;
                r = x;
                main.setSample (ch, i, delayed);
            }
        }
        at = told > 0 ? (at + (size_t) n) % (size_t) (told + 1) : 0;
        // The second output: the first, halved.
        auto second = getBusBuffer (b, false, 1);
        for (int ch = 0; ch < second.getNumChannels() && ch < main.getNumChannels(); ++ch)
        {
            second.copyFrom (ch, 0, main, ch, 0, n);
            second.applyGain (ch, 0, n, 0.5f);
        }
        midi.swapWith (out);
    }

    // Three programs, each its own gain and mode.
    int getNumPrograms() override { return 3; }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram (int i) override
    {
        program = jlimit (0, 2, i);
        *gain = std::array<float, 3> { 1.0f, 0.5f, 1.5f }[(size_t) program];
        *mode = program;
    }
    const String getProgramName (int i) override { return StringArray { "Plain", "Quiet", "Loud" }[i]; }
    void changeProgramName (int, const String&) override {}

    void getStateInformation (MemoryBlock& m) override
    {
        MemoryOutputStream o (m, false);
        o.writeString ("Kalibre Test Plugin state");
        o.writeFloat (gain->get());
        o.writeInt (mode->getIndex());
        o.writeBool (invert->get());
        o.writeInt (latency->getIndex());
        o.writeInt (program);
        if (dropped.isNotEmpty()) o.writeString (dropped);   // only when one was: states before stay the same bytes
    }
    void setStateInformation (const void* d, int size) override
    {
        MemoryInputStream in (d, (size_t) size, false);
        if (in.readString() != "Kalibre Test Plugin state") return;
        *gain = in.readFloat();
        *mode = in.readInt();
        *invert = in.readBool();
        *latency = in.readInt();
        program = in.readInt();
        dropped = in.isExhausted() ? String() : in.readString();
    }
    String dropped;   // the last file dropped on its window

    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override
    {
        // It takes a file dropped on it, as Kontakt takes an .nki (0190), and keeps its path in its state.
        struct Editor : AudioProcessorEditor, FileDragAndDropTarget
        {
            explicit Editor (TestPlugin& p) : AudioProcessorEditor (p), owner (p) { setResizable (true, false); setSize (400, 300); }
            TestPlugin& owner;
            bool isInterestedInFileDrag (const StringArray&) override { return true; }
            void filesDropped (const StringArray& files, int, int) override { if (! files.isEmpty()) owner.dropped = files[0]; }
            // A bar, a frame and its size written in it: a window shown blank, cut or at the wrong size is seen.
            void paint (Graphics& g) override
            {
                g.fillAll (Colour (0xff2b5f8a));
                g.setColour (Colour (0xffe8b04a));
                g.fillRect (getLocalBounds().removeFromTop (40));
                g.drawRect (getLocalBounds(), 3);
                g.setColour (Colours::white);
                g.drawText ("Kalibre Test Plugin", getLocalBounds(), Justification::centred);
                g.drawText (String (getWidth()) + " x " + String (getHeight()), getLocalBounds().removeFromBottom (40), Justification::centred);
            }
        };
        return new Editor (*this);
    }

    VST3ClientExtensions* getVST3ClientExtensions() override { return this; }

private:
    void setIComponentHandler (Steinberg::FUnknown* h) override { handler = h; }

    // What a plug-in that draws its menus through the host does (Steinberg's way): the host's
    // menu asked for, its own items put in (a group, a separator, a ticked one, a greyed one),
    // shown at a place in its view; the chosen one is told to it.
    struct Target final : Steinberg::Vst::IContextMenuTarget
    {
        TestPlugin& owner;
        std::atomic<Steinberg::uint32> refs { 1 };
        explicit Target (TestPlugin& o) : owner (o) {}
        Steinberg::tresult PLUGIN_API executeMenuItem (Steinberg::int32 tag) override
        {
            owner.width->setValueNotifyingHost (tag == 7 ? 1.0f : tag == 0 ? 0.5f : 0.0f);
            return Steinberg::kResultOk;
        }
        Steinberg::tresult PLUGIN_API queryInterface (const Steinberg::TUID iid, void** obj) override
        {
            if (std::memcmp (iid, Steinberg::Vst::IContextMenuTarget_iid, sizeof (Steinberg::TUID)) == 0
                || std::memcmp (iid, Steinberg::FUnknown_iid, sizeof (Steinberg::TUID)) == 0)
            {
                *obj = this;
                addRef();
                return Steinberg::kResultOk;
            }
            *obj = nullptr;
            return Steinberg::kNoInterface;
        }
        Steinberg::uint32 PLUGIN_API addRef() override { return ++refs; }
        Steinberg::uint32 PLUGIN_API release() override { const auto r = --refs; if (r == 0) delete this; return r; }
    };

    void askForMenu()
    {
        Steinberg::Vst::IComponentHandler3* h3 = nullptr;
        if (handler == nullptr || handler->queryInterface (Steinberg::Vst::IComponentHandler3_iid, (void**) &h3) != Steinberg::kResultOk || h3 == nullptr)
        {
            brightness().setValueNotifyingHost (0.0f);
            return;
        }
        auto* menu = h3->createContextMenu (nullptr, nullptr);
        h3->release();
        brightness().setValueNotifyingHost (menu != nullptr ? 1.0f : 0.0f);
        if (menu == nullptr) return;
        auto* target = new Target (*this);
        auto add = [&] (const char16_t* name, Steinberg::int32 tag, Steinberg::int32 flags)
        {
            Steinberg::Vst::IContextMenuItem item {};
            for (int i = 0; name[i] != 0 && i < 127; ++i) item.name[i] = (Steinberg::Vst::TChar) name[i];
            item.tag = tag;
            item.flags = flags;
            menu->addItem (item, target);
        };
        using Item = Steinberg::Vst::IContextMenuItem;
        add (u"Width", 1, Item::kIsGroupStart & ~Item::kIsDisabled);
        add (u"Half Width", 0, 0);
        add (u"", 2, Item::kIsGroupEnd);
        add (u"", 3, Item::kIsSeparator);
        add (u"Full Width", 7, Item::kIsChecked);
        add (u"Unavailable", 8, Item::kIsDisabled);
        add (u"Taken Out", 9, 0);
        Item gone {};
        gone.tag = 9;
        menu->removeItem (gone, target);
        menu->popup (10, 20);
        target->release();
        menu->release();
    }

    AudioParameterFloat& brightness() { return *static_cast<AudioParameterFloat*> (getParameters()[4]); }

    Steinberg::FUnknown* handler = nullptr;
    struct Voice { bool on = false; int64 samples = 0; float velocity = 0; };
    std::array<Voice, 128> voices {};
    AudioParameterFloat* gain = nullptr;
    AudioParameterFloat* width = nullptr;
    AudioParameterChoice* mode = nullptr;
    AudioParameterBool* invert = nullptr;
    AudioParameterChoice* latency = nullptr;
    std::vector<float> ring;
    size_t at = 0;
    int told = 0, program = 0;
    double sampleRate = 48000;
};
} // namespace

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestPlugin(); }
