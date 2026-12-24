#include <cstdio>
#include "Weak.h"
#include "MidiMessage.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Locks.h"
#include "System.h"
#include "Maths.h"
#include "ClapFormat.h"
#include "MidiPerNote.h"
#include "Clock.h"
#include "Files.h"
#include "DevicePanel.h"
#include "Plugin.h"
#include "Draw.h"
#include "Messages.h"
#include "Programs.h"

#include <clap/clap.h>

#include <atomic>
#include <map>
#include <array>

namespace kal::clap
{

namespace
{
thread_local bool onAudioThread = false;

//==============================================================================
// One loaded .clap: its entry is initialised once however many plug-ins use it.
struct Library
{
    explicit Library (const kf::File& bundle)
    {
        kf::File binary = bundle;
       #if KF_MAC
        if (bundle.isDirectory())
        {
            auto macos = bundle.getChildFile ("Contents/MacOS");
            auto files = macos.findChildFiles (kf::File::findFiles, false);
            if (! files.empty()) binary = files.front();
        }
       #endif
        if (! lib.open (binary.getFullPathName())) return;
        entry = static_cast<const clap_plugin_entry_t*> (lib.getFunction ("clap_entry"));
        if (entry && clap_version_is_compatible (entry->clap_version) && entry->init (bundle.getFullPathName().toRawUTF8()))
            initialised = true;
        else
            entry = nullptr;
    }

    ~Library()
    {
        if (entry && initialised) entry->deinit();
        lib.close();
    }

    const clap_plugin_factory_t* factory() const
    {
        return entry ? static_cast<const clap_plugin_factory_t*> (entry->get_factory (CLAP_PLUGIN_FACTORY_ID)) : nullptr;
    }

    kf::DynamicLibrary lib;
    const clap_plugin_entry_t* entry = nullptr;
    bool initialised = false;
};

// Loaded once a process and kept, as VST3's modules are (and JUCE's hosting keeps
// them): unloaded with its last plug-in, something of it the system still held
// outlived its code, and Kalibre crashed as it quit with Pro-Q 4 in the rack (the
// UAT of 16 December: the Mac's pool of objects to let go of, emptied after).
// Never let go, not even as the process ends: its deinit and unloading would come
// after everything else of it, where nothing waits for them.
std::shared_ptr<Library> openLibrary (const kf::File& f)
{
    static auto& open = *new std::map<kf::String, std::shared_ptr<Library>>();
    static kf::CriticalSection lock;
    const kf::ScopedLock sl (lock);
    auto& slot = open[f.getFullPathName()];
    if (slot != nullptr) return slot;
    auto made = std::make_shared<Library> (f);
    if (! made->entry) return nullptr;
    slot = made;
    return made;
}


} // namespace

// JUCE's String (clapId).hashCode(): JUCE read a C string a byte a letter (as ASCII,
// so a byte past 127 is that letter, not UTF-8), each 31 times the last plus the next.
int idNumber (const char* clapId)
{
    std::uint32_t h = 0;
    for (auto* p = clapId; p != nullptr && *p != 0; ++p) h = 31u * h + (std::uint32_t) (unsigned char) *p;
    return (int) h;
}

namespace
{
bool hasFeature (const clap_plugin_descriptor_t* d, const char* feature)
{
    if (! d->features) return false;
    for (auto f = d->features; *f; ++f)
        if (std::strcmp (*f, feature) == 0) return true;
    return false;
}

void fillDescription (kf::plugins::Description& p, const clap_plugin_descriptor_t* d, const kf::File& file)
{
    p.name = kf::String::fromUTF8 (d->name);
    p.descriptiveName = kf::String::fromUTF8 (d->description ? d->description : d->name);
    p.manufacturerName = kf::String::fromUTF8 (d->vendor ? d->vendor : "");
    p.version = kf::String::fromUTF8 (d->version ? d->version : "");
    p.pluginFormatName = "CLAP";
    p.fileOrIdentifier = file.getFullPathName();
    p.lastFileModTime = file.getLastModificationTime();
    p.lastInfoUpdateTime = kf::time::nowMs();
    p.uniqueId = p.deprecatedUid = idNumber (d->id);
    p.isInstrument = hasFeature (d, CLAP_PLUGIN_FEATURE_INSTRUMENT);
    p.category = p.isInstrument ? "Instrument"
               : hasFeature (d, CLAP_PLUGIN_FEATURE_NOTE_EFFECT) ? "Note Effect"
               : hasFeature (d, CLAP_PLUGIN_FEATURE_ANALYZER) ? "Analyzer"
                                                              : "Effect";
    p.numInputChannels = p.isInstrument ? 0 : 2;
    p.numOutputChannels = hasFeature (d, CLAP_PLUGIN_FEATURE_NOTE_EFFECT) ? 0 : 2;
    p.hasSharedContainer = false;
    p.hasARAExtension = false;
}

//==============================================================================
// Events going into and out of a block, in a buffer reserved once.
struct EventList
{
    EventList() { bytes.resize (1 << 18); offsets.reserve (8192); }   // room for a block of notes each moving by itself (0208)

    void clear() { used = 0; offsets.clear(); }

    bool push (const clap_event_header_t* h)
    {
        if (used + h->size > bytes.size() || offsets.size() == offsets.capacity()) return false;
        std::memcpy (bytes.data() + used, h, h->size);
        offsets.push_back (used);
        used += h->size;
        return true;
    }

    uint32_t size() const { return (uint32_t) offsets.size(); }
    const clap_event_header_t* get (uint32_t i) const
    {
        return reinterpret_cast<const clap_event_header_t*> (bytes.data() + offsets[i]);
    }

    clap_input_events_t input()
    {
        return { this,
                 [] (const clap_input_events_t* l) { return static_cast<EventList*> (l->ctx)->size(); },
                 [] (const clap_input_events_t* l, uint32_t i) { return static_cast<EventList*> (l->ctx)->get (i); } };
    }

    clap_output_events_t output()
    {
        return { this, [] (const clap_output_events_t* l, const clap_event_header_t* h)
                 { return static_cast<EventList*> (l->ctx)->push (h); } };
    }

    // Keeps the order stable by time, which CLAP requires.
    void sortByTime()
    {
        std::stable_sort (offsets.begin(), offsets.end(), [this] (size_t a, size_t b)
        {
            return reinterpret_cast<const clap_event_header_t*> (bytes.data() + a)->time
                 < reinterpret_cast<const clap_event_header_t*> (bytes.data() + b)->time;
        });
    }

    std::vector<uint8_t> bytes;
    std::vector<size_t> offsets;
    size_t used = 0;
};

class ClapInstance;

//==============================================================================
// A CLAP's parameter as Kalibre's own (0199 layer 4), shown to JUCE's graph as a hosted one.
class ClapParameter : public kf::plugins::PluginParameter
{
public:
    ClapParameter (ClapInstance& o, const clap_param_info_t& info, double value);

    float getValue() const override { return normalised.load(); }
    void setValue (float v) override;
    float getDefaultValue() const override { return toNormal (defaultValue); }
    kf::String getName (int maximumStringLength) const override { return name.substring (0, maximumStringLength); }
    kf::String getText (float v, int) const override;
    float getValueForText (const kf::String&) const override;
    bool isDiscrete() const override { return (flags & CLAP_PARAM_IS_STEPPED) != 0; }
    bool isBoolean() const override { return isDiscrete() && max - min == 1.0; }
    int getNumSteps() const override
    {
        return isDiscrete() ? kf::largest (2, (int) (max - min) + 1) : defaultNumSteps();
    }
    std::vector<kf::String> getAllValueStrings() const override { return {}; }   // as JUCE's hosted parameter gives
    static kf::audio::ParameterAttributes attributesOf (const clap_param_info_t& info)
    {
        kf::audio::ParameterAttributes a;
        a.automatable = (info.flags & CLAP_PARAM_IS_AUTOMATABLE) != 0;
        return a;
    }

    float toNormal (double plain) const { return max > min ? (float) kf::limit (0.0, 1.0, (plain - min) / (max - min)) : 0.0f; }
    double toPlain (float n) const { return min + (double) n * (max - min); }

    ClapInstance& owner;
    clap_id id;
    void* cookie;
    kf::String name;
    double min, max, defaultValue;
    uint32_t flags;
    std::atomic<float> normalised { 0.0f };
    std::atomic<bool> changedByPlugin { false };
    std::atomic<int> gesture { 0 };   // from the plug-in: 1 began, 2 ended, both kept when one block has both
};

//==============================================================================
// A CLAP as Kalibre's own plug-in (0199 layer 4): held by its DeviceInstance.
class ClapInstance : public kf::plugins::Plugin, private kf::Timer
{
public:
    ClapInstance (std::shared_ptr<Library> library, const clap_plugin_descriptor_t* d, const kf::plugins::Description& desc)
        : lib (std::move (library)), description (desc)
    {
        busLayout = busesFor (desc);
        host.clap_version = CLAP_VERSION;
        host.host_data = this;
        host.name = "Kalibre";
        host.vendor = "Kallum Shah";
        host.url = "https://github.com/KallumS/Kalibre";
        host.version = KALIBRE_VERSION;
        host.get_extension = [] (const clap_host_t* h, const char* id) { return self (h)->hostExtension (id); };
        host.request_restart = [] (const clap_host_t* h) { self (h)->requestRestart(); };
        host.request_process = [] (const clap_host_t* h) { self (h)->wake(); };
        host.request_callback = [] (const clap_host_t* h)
        {
            auto* s = self (h);
            kf::messages::post ([w = kf::WeakReference<ClapInstance> (s)]
            {
                if (auto* i = w.get()) i->plugin->on_main_thread (i->plugin);
            });
        };

        if (auto* f = lib->factory())
            plugin = f->create_plugin (f, &host, d->id);
        if (plugin && ! plugin->init (plugin))
        {
            plugin->destroy (plugin);
            plugin = nullptr;
        }
        if (! plugin) return;

        params   = static_cast<const clap_plugin_params_t*>   (plugin->get_extension (plugin, CLAP_EXT_PARAMS));
        state    = static_cast<const clap_plugin_state_t*>    (plugin->get_extension (plugin, CLAP_EXT_STATE));
        latency  = static_cast<const clap_plugin_latency_t*>  (plugin->get_extension (plugin, CLAP_EXT_LATENCY));
        gui      = static_cast<const clap_plugin_gui_t*>      (plugin->get_extension (plugin, CLAP_EXT_GUI));
        tail     = static_cast<const clap_plugin_tail_t*>     (plugin->get_extension (plugin, CLAP_EXT_TAIL));
        timers   = static_cast<const clap_plugin_timer_support_t*> (plugin->get_extension (plugin, CLAP_EXT_TIMER_SUPPORT));
        notePorts = static_cast<const clap_plugin_note_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_NOTE_PORTS));
        audioPorts = static_cast<const clap_plugin_audio_ports_t*> (plugin->get_extension (plugin, CLAP_EXT_AUDIO_PORTS));

        // A second input port is a sidechain (decision 0031): offered as JUCE's second input bus.
        if (audioPorts && description.numInputChannels > 0 && audioPorts->count (plugin, true) >= 2)
        {
            clap_audio_port_info_t info {};
            if (audioPorts->get (plugin, 1, true, &info) && info.channel_count > 0)
            {
                sidechainPortChannels = (int) kf::smallest (2u, info.channel_count);
                busLayout.moreInputs.push_back ({ "Sidechain", sidechainPortChannels, false });
            }
        }

        if (notePorts && notePorts->count (plugin, true) > 0)
        {
            clap_note_port_info_t info {};
            if (notePorts->get (plugin, 0, true, &info))
            {
                prefersClapNotes = (info.preferred_dialect == CLAP_NOTE_DIALECT_CLAP);
                // On an MPE track (0208): each note by itself, unless it takes MPE, which it's given as
                // ever: u-he's take both, like CLAP's notes best, and bend none of them told CLAP's way.
                takesExpression = (info.supported_dialects & CLAP_NOTE_DIALECT_CLAP) != 0
                               && (info.supported_dialects & CLAP_NOTE_DIALECT_MIDI_MPE) == 0;
            }
        }

        // Its buses as they are at first: the main ones on, the sidechain off.
        std::vector<int> in, out;
        if (busLayout.inputs > 0) in.push_back (busLayout.inputs);
        for (size_t i = 0; i < busLayout.moreInputs.size(); ++i) in.push_back (0);
        if (busLayout.outputs > 0) out.push_back (busLayout.outputs);
        setBuses (std::move (in), std::move (out));
        buildParameters();
        startTimerHz (30);
    }

    ~ClapInstance() override
    {
        stopTimer();
        editorClosing();
        if (plugin)
        {
            if (active) { stopProcessing(); plugin->deactivate (plugin); }
            plugin->destroy (plugin);
        }
        for (auto& t : timerObjects) t.second->stopTimer();
        masterReference.clear();
    }

    bool valid() const { return plugin != nullptr; }

    static Layout busesFor (const kf::plugins::Description& d)
    {
        Layout l;
        l.inputs = d.numInputChannels > 0 ? 2 : 0;
        l.outputs = d.numOutputChannels > 0 ? 2 : 0;
        l.inputName = "Input";
        l.outputName = "Output";
        return l;
    }
    Layout layout() const override { return busLayout; }
    int totalChannels (bool in) const noexcept { int n = 0; for (auto c : in ? inputBuses() : outputBuses()) n += c; return n; }

    static ClapInstance* self (const clap_host_t* h) { return static_cast<ClapInstance*> (h->host_data); }

    //==========================================================================
    kf::String getName() const override { return description.name; }
    kf::plugins::Description describePlugin() const override { return description; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return description.category == "Note Effect"; }
    bool isMidiEffect() const override { return description.category == "Note Effect"; }
    double getTailLengthSeconds() const override
    {
        return (tail && plugin && active) ? (double) tail->get (plugin) / kf::largest (1.0, getSampleRate()) : 0.0;
    }
    // The standard's infinite: INT32_MAX or more.
    bool tailNeverEnds() const override { return tail && plugin && active && tail->get (plugin) >= (uint32_t) std::numeric_limits<std::int32_t>::max(); }
    bool mayRest() const override { return true; }
    bool saysItSleeps() const override { return lastSaid == CLAP_PROCESS_SLEEP; }
    clap_process_status lastSaid = CLAP_PROCESS_CONTINUE;   // the audio thread's
    bool hasWindow() const override
    {
        if (! gui || ! plugin) return false;
       #if KF_MAC
        return gui->is_api_supported (plugin, CLAP_WINDOW_API_COCOA, false);
       #elif KF_LINUX || KF_BSD
        return gui->is_api_supported (plugin, CLAP_WINDOW_API_X11, false);
       #else
        return false;
       #endif
    }
    // Whoever holds it for JUCE's graph (its window is that one's editor), set when it's made.
    DeviceInstance* holder = nullptr;   // the device holding it

    // Stereo in and out, the sidechain its own port's channels; any of them off.
    bool supportsBuses (const std::vector<int>& in, const std::vector<int>& out) const override
    {
        for (size_t i = 0; i < in.size(); ++i)
        {
            if (in[i] == 0) continue;
            if (i == 1) { if (in[i] != sidechainPortChannels) return false; continue; }
            if (in[i] != 2) return false;
        }
        for (auto n : out) if (n != 0 && n != 2) return false;
        return true;
    }

    //==========================================================================
    void prepareToPlay (double sampleRate, int blockSize) override
    {
        if (! plugin) return;
        if (active) { stopProcessing(); plugin->deactivate (plugin); active = false; }
        lastRate = sampleRate;
        lastBlock = blockSize;
        setRateAndBlockSize (sampleRate, blockSize);
        perNote.clear();
        active = plugin->activate (plugin, sampleRate, 1, (uint32_t) kf::largest (1, blockSize));
        scratchIn.setSize (2, kf::largest (1, blockSize));
        scratchSide.setSize (2, kf::largest (1, blockSize));
        scratchOut.setSize (2, kf::largest (1, blockSize));
        if (latency && active) setLatencySamples ((int) latency->get (plugin));
    }

    void releaseResources() override
    {
        if (plugin && active)
        {
            stopProcessing();
            plugin->deactivate (plugin);
            active = false;
        }
    }

    void stopProcessing()
    {
        if (processing.exchange (false)) plugin->stop_processing (plugin);
    }

    void queueParameter (clap_id id, double plain)
    {
        int s1, n1, s2, n2;
        paramFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0) paramQueue[(size_t) s1] = { id, plain };
        else if (n2 > 0) paramQueue[(size_t) s2] = { id, plain };
        paramFifo.finishedWrite (n1 + n2);
    }

    void processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi) override
    {
        onAudioThread = true;
        const int frames = buffer.getNumSamples();
        if (! plugin || ! active || frames > scratchOut.getNumSamples())
        {
            buffer.clear();
            midi.clear();
            onAudioThread = false;
            return;
        }
        if (! processing.load())
            processing = plugin->start_processing (plugin);

        inEvents.clear();
        outEvents.clear();

        // Parameter changes from the window, automation and modulators.
        {
            int s1, n1, s2, n2;
            paramFifo.prepareToRead (paramFifo.getNumReady(), s1, n1, s2, n2);
            auto push = [this] (const PendingParam& p)
            {
                clap_event_param_value_t e {};
                e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
                e.param_id = p.id;
                e.cookie = nullptr;
                e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
                e.value = p.value;
                inEvents.push (&e.header);
            };
            for (int i = 0; i < n1; ++i) push (paramQueue[(size_t) (s1 + i)]);
            for (int i = 0; i < n2; ++i) push (paramQueue[(size_t) (s2 + i)]);
            paramFifo.finishedRead (n1 + n2);
        }

        // On an MPE track, each note with a number of its own and what's said of it alone (0208).
        const bool expressive = takesExpression && isPerNote();
        if (std::exchange (wasExpressive, expressive) != expressive) perNote.clear();
        for (const auto m : midi)
        {
            if (expressive)
            {
                const auto when = (uint32_t) kf::limit (0, frames - 1, m.samplePosition);
                if (perNote.take (m.data, m.numBytes, [this, when] (const kf::midi::PerNote::Event& e) { express (e, when); })) continue;
            }
            const kf::midi::Message msg (m.data, m.numBytes, m.samplePosition);
            const auto time = (uint32_t) kf::limit (0, frames - 1, m.samplePosition);
            if (prefersClapNotes && (msg.isNoteOn() || msg.isNoteOff()))
            {
                clap_event_note_t e {};
                e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID,
                             (uint16_t) (msg.isNoteOn() ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
                e.note_id = -1;
                e.port_index = 0;
                e.channel = (int16_t) (msg.getChannel() - 1);
                e.key = (int16_t) msg.getNoteNumber();
                e.velocity = msg.getFloatVelocity();
                inEvents.push (&e.header);
            }
            else if (msg.getRawDataSize() <= 3)
            {
                clap_event_midi_t e {};
                e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 };
                e.port_index = 0;
                for (int i = 0; i < msg.getRawDataSize(); ++i) e.data[i] = msg.getRawData()[i];
                inEvents.push (&e.header);
            }
        }
        inEvents.sortByTime();

        // Audio: the input is copied, since a plug-in may not expect to work in place.
        const int inChannels = totalChannels (true), outChannels = totalChannels (false);
        for (int c = 0; c < 2; ++c)
            scratchIn.copyFrom (c, 0, buffer.getReadPointer (kf::smallest (c, kf::largest (0, buffer.getNumChannels() - 1))), frames);
        float* inPtrs[2] { scratchIn.getWritePointer (0), scratchIn.getWritePointer (1) };
        float* outPtrs[2] { scratchOut.getWritePointer (0), scratchOut.getWritePointer (1) };
        clap_audio_buffer_t ins[2] {}, out {};
        auto& in = ins[0];
        in.data32 = inPtrs; in.channel_count = 2;
        out.data32 = outPtrs; out.channel_count = 2;
        // The sidechain, when it's switched on: the buffer's channels after the main input's.
        float* sidePtrs[2] { scratchSide.getWritePointer (0), scratchSide.getWritePointer (1) };
        bool side = false;
        if (busChannels (true, 1) > 0)
        {
            const int first = busChannel (true, 1);
            for (int c = 0; c < sidechainPortChannels; ++c)
                if (first + c < buffer.getNumChannels()) scratchSide.copyFrom (c, 0, buffer.getReadPointer (first + c), frames);
            ins[1].data32 = sidePtrs;
            ins[1].channel_count = (uint32_t) sidechainPortChannels;
            side = true;
        }

        clap_event_transport_t transport {};
        fillTransport (transport);

        clap_process_t p {};
        p.steady_time = (int64_t) steadyTime;
        p.frames_count = (uint32_t) frames;
        p.transport = &transport;
        p.audio_inputs = inChannels > 0 ? ins : nullptr;
        p.audio_inputs_count = inChannels > 0 ? (side ? 2u : 1u) : 0u;
        p.audio_outputs = outChannels > 0 ? &out : nullptr;
        p.audio_outputs_count = outChannels > 0 ? 1u : 0u;
        auto inList = inEvents.input();
        auto outList = outEvents.output();
        p.in_events = &inList;
        p.out_events = &outList;

        const auto status = plugin->process (plugin, &p);
        steadyTime += (uint64_t) frames;
        lastSaid = status;

        if (status == CLAP_PROCESS_ERROR)
            buffer.clear();
        else if (outChannels > 0)
            for (int c = 0; c < buffer.getNumChannels(); ++c)
                buffer.copyFrom (c, 0, scratchOut.getReadPointer (kf::smallest (c, 1)), frames);

        midi.clear();
        for (uint32_t i = 0; i < outEvents.size(); ++i)
            handleOutput (outEvents.get (i), midi);
        onAudioThread = false;
    }

    // A note, or a move of one note, as CLAP's own event.
    void express (const kf::midi::PerNote::Event& e, uint32_t time)
    {
        using What = kf::midi::PerNote::What;
        if (e.what == What::noteOn || e.what == What::noteOff)
        {
            clap_event_note_t n {};
            n.header = { sizeof n, time, CLAP_CORE_EVENT_SPACE_ID, (uint16_t) (e.what == What::noteOn ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF), 0 };
            n.note_id = e.note;
            n.port_index = 0;
            n.channel = (int16_t) e.channel;
            n.key = (int16_t) e.key;
            n.velocity = e.value;
            inEvents.push (&n.header);
            return;
        }
        clap_event_note_expression_t x {};
        x.header = { sizeof x, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_NOTE_EXPRESSION, 0 };
        x.expression_id = e.what == What::bend ? CLAP_NOTE_EXPRESSION_TUNING : e.what == What::pressure ? CLAP_NOTE_EXPRESSION_PRESSURE : CLAP_NOTE_EXPRESSION_BRIGHTNESS;
        x.note_id = e.note;
        x.port_index = 0;
        x.channel = (int16_t) e.channel;
        x.key = (int16_t) e.key;
        x.value = e.value;   // semitones, or 0 to 1
        inEvents.push (&x.header);
    }

    void handleOutput (const clap_event_header_t* h, kf::midi::Buffer& midi)
    {
        if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
        switch (h->type)
        {
            case CLAP_EVENT_NOTE_ON:
            case CLAP_EVENT_NOTE_OFF:
            {
                auto* e = reinterpret_cast<const clap_event_note_t*> (h);
                const int ch = kf::limit (1, 16, e->channel + 1);
                const auto msg = h->type == CLAP_EVENT_NOTE_ON ? kf::midi::Message::noteOn (ch, e->key, (float) e->velocity)
                                                               : kf::midi::Message::noteOff (ch, e->key, (float) e->velocity);
                midi.addEvent (msg.getRawData(), msg.getRawDataSize(), (int) h->time);
                break;
            }
            case CLAP_EVENT_MIDI:
            {
                auto* e = reinterpret_cast<const clap_event_midi_t*> (h);
                midi.addEvent (e->data, kf::midi::Message::getMessageLengthFromFirstByte (e->data[0]), (int) h->time);
                break;
            }
            case CLAP_EVENT_PARAM_VALUE:
            {
                auto* e = reinterpret_cast<const clap_event_param_value_t*> (h);
                if (auto* prm = parameterFor (e->param_id))
                {
                    prm->normalised = prm->toNormal (e->value);
                    prm->changedByPlugin = true;
                }
                break;
            }
            case CLAP_EVENT_PARAM_GESTURE_BEGIN:
            case CLAP_EVENT_PARAM_GESTURE_END:
            {
                auto* e = reinterpret_cast<const clap_event_param_gesture_t*> (h);
                if (auto* prm = parameterFor (e->param_id))
                    prm->gesture.fetch_or (h->type == CLAP_EVENT_PARAM_GESTURE_BEGIN ? 1 : 2);
                break;
            }
            default: break;
        }
    }

    void fillTransport (clap_event_transport_t& t)
    {
        t.header = { sizeof t, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };
        auto* head = getPlayHead();
        if (! head) return;
        const auto pos = head->getPosition();
        if (! pos) return;
        if (pos->bpm) { t.flags |= CLAP_TRANSPORT_HAS_TEMPO; t.tempo = *pos->bpm; }
        if (pos->ppq)
        {
            t.flags |= CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
            t.song_pos_beats = (clap_beattime) std::llround (*pos->ppq * (double) CLAP_BEATTIME_FACTOR);
            if (pos->barStartPpq) t.bar_start = (clap_beattime) std::llround (*pos->barStartPpq * (double) CLAP_BEATTIME_FACTOR);
            if (pos->barCount) t.bar_number = (int32_t) *pos->barCount;
        }
        if (pos->seconds)
        {
            t.flags |= CLAP_TRANSPORT_HAS_SECONDS_TIMELINE;
            t.song_pos_seconds = (clap_sectime) std::llround (*pos->seconds * (double) CLAP_SECTIME_FACTOR);
        }
        if (pos->metre)
        {
            t.flags |= CLAP_TRANSPORT_HAS_TIME_SIGNATURE;
            t.tsig_num = (uint16_t) pos->metre->numerator;
            t.tsig_denom = (uint16_t) pos->metre->denominator;
        }
        if (pos->playing) t.flags |= CLAP_TRANSPORT_IS_PLAYING;
        if (pos->recording) t.flags |= CLAP_TRANSPORT_IS_RECORDING;
        if (pos->looping)
        {
            t.flags |= CLAP_TRANSPORT_IS_LOOP_ACTIVE;
            if (pos->loop)
            {
                t.loop_start_beats = (clap_beattime) std::llround (pos->loop->ppqStart * (double) CLAP_BEATTIME_FACTOR);
                t.loop_end_beats = (clap_beattime) std::llround (pos->loop->ppqEnd * (double) CLAP_BEATTIME_FACTOR);
            }
        }
    }

    //==========================================================================
    struct Stream { std::vector<std::uint8_t>* block; size_t read = 0; };

    std::vector<std::uint8_t> getState() const override
    {
        std::vector<std::uint8_t> out;
        if (! state || ! plugin) return {};
        Stream s { &out };
        clap_ostream_t os { &s, [] (const clap_ostream_t* st, const void* data, uint64_t size) -> int64_t
        {
            auto* bytes = static_cast<const std::uint8_t*> (data);
            static_cast<Stream*> (st->ctx)->block->insert (static_cast<Stream*> (st->ctx)->block->end(), bytes, bytes + size);
            return (int64_t) size;
        } };
        state->save (plugin, &os);
        return out;
    }

    void setState (const std::uint8_t* data, std::size_t size) override
    {
        if (! state || ! plugin) return;
        std::vector<std::uint8_t> block (data, data + size);
        Stream s { &block };
        clap_istream_t is { &s, [] (const clap_istream_t* st, void* buffer, uint64_t size) -> int64_t
        {
            auto* str = static_cast<Stream*> (st->ctx);
            const auto left = str->block->size() - str->read;
            const auto n = (size_t) kf::smallest<uint64_t> (size, left);
            if (n > 0) std::memcpy (buffer, str->block->data() + str->read, n);
            str->read += n;
            return (int64_t) n;
        } };
        state->load (plugin, &is);
        refreshParameterValues();
    }

    //==========================================================================
    void buildParameters()
    {
        if (! params) return;
        const auto count = params->count (plugin);
        kf::plugins::ParameterGroup tree;
        for (uint32_t i = 0; i < count; ++i)
        {
            clap_param_info_t info {};
            if (! params->get_info (plugin, i, &info)) continue;
            if (info.flags & CLAP_PARAM_IS_HIDDEN) continue;
            double v = info.default_value;
            params->get_value (plugin, info.id, &v);
            auto p = std::make_unique<ClapParameter> (*this, info, v);
            byId[info.id] = p.get();
            tree.add (std::move (p));
        }
        setParameterTree (std::move (tree));
    }

    ClapParameter* parameterFor (clap_id id)
    {
        auto it = byId.find (id);
        return it == byId.end() ? nullptr : it->second;
    }

    void refreshParameterValues()
    {
        if (! params) return;
        for (auto& [id, p] : byId)
        {
            double v = 0;
            if (params->get_value (plugin, id, &v))
            {
                p->normalised = p->toNormal (v);
                p->changedByPlugin = true;
            }
        }
    }

    kf::String valueToText (clap_id id, double v) const
    {
        char buf[256] {};
        if (params && params->value_to_text (plugin, id, v, buf, sizeof buf)) return kf::String::fromUTF8 (buf);
        return kf::String (v, 2);
    }

    double textToValue (clap_id id, const kf::String& t, double fallback) const
    {
        double v = fallback;
        if (params && params->text_to_value (plugin, id, t.toRawUTF8(), &v)) return v;
        return t.getDoubleValue();
    }

    // Parameter changes the plug-in made are told to the host on the message thread.
    void timerCallback() override
    {
        for (auto& [id, p] : byId)
        {
            const auto g = p->gesture.exchange (0);
            if ((g & 1) != 0) p->beginChangeGesture();
            if (p->changedByPlugin.exchange (false)) p->sendValueChangedMessageToListeners (p->normalised.load());
            if ((g & 2) != 0) p->endChangeGesture();
        }
        // While stopped and not processing, parameters still need flushing.
        if (params && plugin && ! processing.load() && paramFifo.getNumReady() > 0)
        {
            inEvents.clear();
            outEvents.clear();
            int s1, n1, s2, n2;
            paramFifo.prepareToRead (paramFifo.getNumReady(), s1, n1, s2, n2);
            for (int i = 0; i < n1 + n2; ++i)
            {
                const auto& pp = paramQueue[(size_t) (i < n1 ? s1 + i : s2 + i - n1)];
                clap_event_param_value_t e {};
                e.header = { sizeof e, 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
                e.param_id = pp.id;
                e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
                e.value = pp.value;
                inEvents.push (&e.header);
            }
            paramFifo.finishedRead (n1 + n2);
            auto inList = inEvents.input();
            auto outList = outEvents.output();
            params->flush (plugin, &inList, &outList);
        }
    }

    //==========================================================================
    const void* hostExtension (const char* id)
    {
        static const clap_host_log_t log { [] (const clap_host_t*, clap_log_severity, const char* msg)
        {
           #if ! defined (NDEBUG)
            std::fprintf (stderr, "CLAP: %s\n", msg);   // as JUCE's DBG: debug builds only
           #endif
            kf::ignoreUnused (msg);
        } };
        static const clap_host_thread_check_t threadCheck {
            [] (const clap_host_t*) { return kf::messages::isThisTheMessageThread(); },
            [] (const clap_host_t*) { return onAudioThread; } };
        static const clap_host_params_t hostParams {
            [] (const clap_host_t* h, clap_param_rescan_flags) { self (h)->refreshParameterValues(); },
            [] (const clap_host_t*, clap_id, clap_param_clear_flags) {},
            [] (const clap_host_t*) {} };
        static const clap_host_latency_t hostLatency { [] (const clap_host_t* h) { self (h)->requestRestart(); } };
        static const clap_host_state_t hostState { [] (const clap_host_t* h)
        {
            kf::messages::post ([w = kf::WeakReference<ClapInstance> (self (h))]
            {
                if (auto* i = w.get()) i->tellStateChanged (Changed::settings);
            });
        } };
        static const clap_host_gui_t hostGui {
            [] (const clap_host_t*) {},
            [] (const clap_host_t* h, uint32_t w, uint32_t hh) { return self (h)->requestResize (w, hh); },
            [] (const clap_host_t*) { return true; },
            [] (const clap_host_t*) { return false; },
            [] (const clap_host_t*, bool) {} };
        static const clap_host_timer_support_t hostTimers {
            [] (const clap_host_t* h, uint32_t period, clap_id* id) { return self (h)->registerTimer (period, id); },
            [] (const clap_host_t* h, clap_id id) { return self (h)->unregisterTimer (id); } };
        static const clap_host_audio_ports_t hostPorts {
            [] (const clap_host_t*, uint32_t) { return false; },
            [] (const clap_host_t*, uint32_t) {} };
        static const clap_host_note_ports_t hostNotePorts {
            [] (const clap_host_t*) -> uint32_t { return CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_MIDI_MPE; },
            [] (const clap_host_t*, uint32_t) {} };

        const kf::String ext (id);
        if (ext == CLAP_EXT_LOG) return &log;
        if (ext == CLAP_EXT_THREAD_CHECK) return &threadCheck;
        if (ext == CLAP_EXT_PARAMS) return &hostParams;
        if (ext == CLAP_EXT_LATENCY) return &hostLatency;
        if (ext == CLAP_EXT_STATE) return &hostState;
        if (ext == CLAP_EXT_GUI) return &hostGui;
        if (ext == CLAP_EXT_TIMER_SUPPORT) return &hostTimers;
        if (ext == CLAP_EXT_AUDIO_PORTS) return &hostPorts;
        if (ext == CLAP_EXT_NOTE_PORTS) return &hostNotePorts;
        return nullptr;
    }

    // A restart (after a latency change) is done on the message thread.
    void requestRestart()
    {
        kf::messages::post ([w = kf::WeakReference<ClapInstance> (this)]
        {
            auto* i = w.get();
            if (! i || ! i->plugin || ! i->active || i->holder == nullptr) return;
            // Its holder told of a new latency (the graph's delays follow) by setLatencySamples.
            i->holder->suspendProcessing (true);
            i->prepareToPlay (i->lastRate, i->lastBlock);
            i->holder->suspendProcessing (false);
        });
    }

    struct PluginTimer : public kf::Timer
    {
        PluginTimer (ClapInstance& o, clap_id i) : owner (o), id (i) {}
        void timerCallback() override { if (owner.timers) owner.timers->on_timer (owner.plugin, id); }
        ClapInstance& owner;
        clap_id id;
    };

    bool registerTimer (uint32_t period, clap_id* id)
    {
        *id = nextTimer++;
        auto t = std::make_unique<PluginTimer> (*this, *id);
        t->startTimer ((int) kf::largest (1u, period));
        timerObjects[*id] = std::move (t);
        return true;
    }

    bool unregisterTimer (clap_id id)
    {
        auto it = timerObjects.find (id);
        if (it == timerObjects.end()) return false;
        it->second->stopTimer();
        timerObjects.erase (it);
        return true;
    }

    bool requestResize (uint32_t w, uint32_t h);
    void editorClosing();
    std::unique_ptr<kf::plugins::PluginView> openView() override;

    std::shared_ptr<Library> lib;
    kf::plugins::Description description;
    clap_host_t host {};
    const clap_plugin_t* plugin = nullptr;
    const clap_plugin_params_t* params = nullptr;
    const clap_plugin_state_t* state = nullptr;
    const clap_plugin_latency_t* latency = nullptr;
    const clap_plugin_gui_t* gui = nullptr;
    const clap_plugin_tail_t* tail = nullptr;
    const clap_plugin_timer_support_t* timers = nullptr;
    const clap_plugin_note_ports_t* notePorts = nullptr;
    bool prefersClapNotes = false, takesExpression = false, wasExpressive = false;
    kf::midi::PerNote perNote;   // the audio thread's

    bool active = false;
    std::atomic<bool> processing { false };
    double lastRate = 48000;
    int lastBlock = 512;
    uint64_t steadyTime = 0;

    kf::audio::Buffer<float> scratchIn, scratchOut, scratchSide;
    Layout busLayout;
    const clap_plugin_audio_ports_t* audioPorts = nullptr;
    int sidechainPortChannels = 0;   // the second input port's channels, 0 for none
    EventList inEvents, outEvents;

    struct PendingParam { clap_id id; double value; };
    kf::AbstractFifo paramFifo { 4096 };
    std::array<PendingParam, 4096> paramQueue {};
    std::map<clap_id, ClapParameter*> byId;

    std::map<clap_id, std::unique_ptr<PluginTimer>> timerObjects;
    clap_id nextTimer = 1;

    class ClapView* view = nullptr;   // its window, while it's open

    KF_DECLARE_WEAK_REFERENCEABLE (ClapInstance)
};

//==============================================================================
ClapParameter::ClapParameter (ClapInstance& o, const clap_param_info_t& info, double value)
    : PluginParameter (kf::String ((long long) info.id), 0, kf::String::fromUTF8 (info.name), attributesOf (info)),
      owner (o), id (info.id), cookie (info.cookie), name (kf::String::fromUTF8 (info.name)),
      min (info.min_value), max (info.max_value), defaultValue (info.default_value), flags (info.flags)
{
    normalised = toNormal (value);
}

void ClapParameter::setValue (float v)
{
    normalised = kf::limit (0.0f, 1.0f, v);
    owner.queueParameter (id, toPlain (normalised));
    owner.wake();
}

kf::String ClapParameter::getText (float v, int) const { return owner.valueToText (id, toPlain (v)); }
float ClapParameter::getValueForText (const kf::String& t) const { return toNormal (owner.textToValue (id, t, toPlain (normalised))); }

//==============================================================================
// The plug-in's own window (0199 layer 4): made by the plug-in in the view
// Kalibre made for it (kf::ui::NativeChild), which Kalibre's window puts where
// it shows it. Its size in the plug-in's own numbers, as before (scale 1 off
// the Mac). A plug-in whose window can't be made has none: its knobs are shown.
class ClapView final : public kf::plugins::PluginView
{
public:
    explicit ClapView (ClapInstance& i) : owner (i)
    {
        created = owner.gui->create (owner.plugin, api(), false);
        if (! created) return;
       #if ! KF_MAC
        owner.gui->set_scale (owner.plugin, 1.0);
       #endif
        uint32_t gw = 400, gh = 300;
        owner.gui->get_size (owner.plugin, &gw, &gh);
        w = kf::largest (1, (int) gw);
        h = kf::largest (1, (int) gh);
        canResize = owner.gui->can_resize (owner.plugin);
        owner.view = this;
        area().onMade = [this] { attach(); };
        attach();   // the Mac's view is there at once; Windows' and Linux's once it's in a window
    }

    ~ClapView() override
    {
        area().onMade = nullptr;
        if (owner.view == this) owner.view = nullptr;
        if (created && owner.plugin)
        {
            owner.gui->hide (owner.plugin);
            owner.gui->destroy (owner.plugin);   // while its view is still where it was (0186)
        }
    }

    bool made() const { return created; }
    int width() const override { return w; }
    int height() const override { return h; }
    bool resizable() const override { return canResize; }
    void allowed (int& width, int& height) override
    {
        if (! canResize) { width = w; height = h; return; }
        auto aw = (uint32_t) kf::largest (1, width), ah = (uint32_t) kf::largest (1, height);
        if (owner.gui->adjust_size (owner.plugin, &aw, &ah)) { width = (int) aw; height = (int) ah; }
    }
    void resize (int width, int height) override
    {
        if (! created || inResize || ! canResize) return;
        w = kf::largest (1, width);
        h = kf::largest (1, height);
        if (! attached) return;
        auto aw = (uint32_t) w, ah = (uint32_t) h;
        owner.gui->adjust_size (owner.plugin, &aw, &ah);
        owner.gui->set_size (owner.plugin, aw, ah);
        // A size it can't be (smaller than it allows): whoever shows it takes the one it can, as a VST3's.
        if ((int) aw != w || (int) ah != h)
        {
            const kf::ScopedValueSetter<bool> svs (inResize, true);
            w = kf::largest (1, (int) aw);
            h = kf::largest (1, (int) ah);
            if (onResized) onResized (w, h);
        }
    }

    // The plug-in asking for another size.
    void pluginResize (uint32_t pw, uint32_t ph)
    {
        const kf::ScopedValueSetter<bool> svs (inResize, true);
        w = kf::largest (1, (int) pw);
        h = kf::largest (1, (int) ph);
        if (onResized) onResized (w, h);
    }

private:
    ClapInstance& owner;
    bool created = false, attached = false, canResize = false, inResize = false;
    int w = 400, h = 300;

    static const char* api()
    {
       #if KF_MAC
        return CLAP_WINDOW_API_COCOA;
       #elif KF_WINDOWS
        return CLAP_WINDOW_API_WIN32;
       #else
        return CLAP_WINDOW_API_X11;
       #endif
    }

    void attach()
    {
        if (! created || attached) return;
        void* handle = area().handle();
        if (handle == nullptr) return;
        clap_window_t window {};
        window.api = api();
       #if KF_MAC
        window.cocoa = handle;
       #elif KF_WINDOWS
        window.win32 = handle;
       #else
        window.x11 = (clap_xwnd) (uintptr_t) handle;
       #endif
        if (owner.gui->set_parent (owner.plugin, &window))
        {
            attached = true;
            owner.gui->show (owner.plugin);
        }
    }
};

std::unique_ptr<kf::plugins::PluginView> ClapInstance::openView()
{
    auto v = std::make_unique<ClapView> (*this);
    if (! v->made()) return nullptr;
    return v;
}

bool ClapInstance::requestResize (uint32_t w, uint32_t h)
{
    kf::messages::post ([i = kf::WeakReference<ClapInstance> (this), w, h]
    {
        if (auto* p = i.get(); p != nullptr && p->view != nullptr) p->view->pluginResize (w, h);
    });
    return true;
}

// Its window closed with it (decision 0056: its device's panel deleted, which tells the device).
void ClapInstance::editorClosing()
{
    if (holder == nullptr) return;
    delete holder->getActiveEditor();   // the panel tells its device it's gone
}

} // namespace

//==============================================================================
// Kalibre's own (0199 layer 7, piece 5c).
namespace
{
std::vector<kf::File> searchedFolders()
{
    std::vector<kf::File> folders;
    auto add = [&] (const kf::File& f) { if (f.isDirectory() && std::find (folders.begin(), folders.end(), f) == folders.end()) folders.push_back (f); };
   #if KF_MAC
    add (kf::File ("~/Library/Audio/Plug-Ins/CLAP"));
    add (kf::File ("/Library/Audio/Plug-Ins/CLAP"));
   #elif KF_WINDOWS
    add (kf::File::getSpecialLocation (kf::File::globalApplicationsDirectory).getChildFile ("Common Files/CLAP"));
    // CLAP's own per-user place on Windows: %LOCALAPPDATA%\Programs\Common\CLAP.
    add (kf::File (kf::system::environment ("LOCALAPPDATA")).getChildFile ("Programs/Common/CLAP"));
   #else
    add (kf::File ("~/.clap"));
    add (kf::File ("/usr/lib/clap"));
   #endif
    const auto env = kf::system::environment ("CLAP_PATH");
   #if KF_WINDOWS
    for (auto& dir : kf::fromTokens (env, ";", ""))   // Windows parts a path list at ";" (C:\ has a colon)
   #else
    for (auto& dir : kf::fromTokens (env, ":", ""))
   #endif
        if (dir.isNotEmpty() && kf::File::isAbsolutePath (dir)) add (kf::File (dir));
    return folders;
}
} // namespace

std::vector<kf::String> findFiles()
{
    std::vector<kf::String> found;
    for (auto& dir : searchedFolders())
        dir.findChildFiles (kf::File::findFilesAndDirectories, true, "*.clap", kf::File::FollowSymlinks::yes, [&] (const kf::File::Found& f)
        {
            const auto path = f.file.getFullPathName();
            if (f.file.hasFileExtension (".clap") && std::find (found.begin(), found.end(), path) == found.end()) found.push_back (path);
            return true;
        });
    return found;
}

bool mightBe (const kf::String& file) { return kf::File (file).hasFileExtension (".clap"); }

std::vector<kf::plugins::Description> describe (const kf::String& path)
{
    std::vector<kf::plugins::Description> out;
    const kf::File file (path);
    auto library = openLibrary (file);
    if (! library) return out;
    auto* factory = library->factory();
    if (! factory) return out;
    for (uint32_t i = 0; i < factory->get_plugin_count (factory); ++i)
    {
        auto* d = factory->get_plugin_descriptor (factory, i);
        if (! d || ! clap_version_is_compatible (d->clap_version)) continue;
        kf::plugins::Description desc;
        fillDescription (desc, d, file);
        out.push_back (desc);
    }
    return out;
}

bool stillExists (const kf::plugins::Description& d) { return kf::File (d.fileOrIdentifier).exists(); }

kf::String idOf (const kf::plugins::Description& desc)
{
    const auto library = openLibrary (kf::File (desc.fileOrIdentifier));
    auto* factory = library ? library->factory() : nullptr;
    for (uint32_t i = 0; factory != nullptr && i < factory->get_plugin_count (factory); ++i)
        if (auto* d = factory->get_plugin_descriptor (factory, i); d && idNumber (d->id) == desc.uniqueId) return kf::String::fromUTF8 (d->id);
    return {};
}

std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& desc, double sampleRate, int blockSize,
                                                   kf::String& error)
{
    auto library = openLibrary (kf::File (desc.fileOrIdentifier));
    if (! library || ! library->factory())
    {
        error = "The CLAP plug-in couldn't be opened.";
        return nullptr;
    }
    auto* factory = library->factory();
    for (uint32_t i = 0; i < factory->get_plugin_count (factory); ++i)
    {
        auto* d = factory->get_plugin_descriptor (factory, i);
        if (! d || idNumber (d->id) != desc.uniqueId) continue;
        auto instance = std::make_unique<ClapInstance> (library, d, desc);
        if (! instance->valid())
        {
            error = "The CLAP plug-in didn't start.";
            return nullptr;
        }
        auto* made = instance.get();
        auto held = std::make_unique<DeviceInstance> (std::move (instance));
        held->setRateAndBufferSizeDetails (sampleRate, blockSize);
        made->holder = held.get();
        made->setRateAndBlockSize (sampleRate, blockSize);
        return held;
    }
    error = "That plug-in isn't in its file any more.";
    return nullptr;
}

} // namespace kal::clap
