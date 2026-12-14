/*
    A CLAP plug-in for the tests only (stage 6, 0199 layer 4): Kalibre's CLAP
    hosting is proved with it, before and after it moved onto Kalibre's own
    processor. JUCE builds no CLAPs, so it's written in CLAP's own C API.
    Never installed: the tests load it from the build.

    What it does, each simple enough to check by number:
    - sound: out = main x Gain, plus half the sidechain when that's on;
    - Gain (0 to 2, "1.00 x"), Mode (stepped: Soft, Hard, Off) and a hidden
      parameter the host shouldn't show;
    - notes: each note in (MIDI or CLAP's own) comes back out a semitone up,
      as MIDI; controller 7 sets Gain itself, told to the host as the
      plug-in's own change, with its gesture;
    - its state (Gain and Mode), and a latency of 32 samples;
    - on the Mac, a window (TestClapGuiMac.mm): orange with blue inside, that
      asks to be bigger the first time it's shown.
*/

#include <clap/clap.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#if defined (__APPLE__)
const clap_plugin_gui_t* testClapGui();
void testClapGuiMade (const clap_plugin_t*, const clap_host_t*);
void testClapGuiGone (const clap_plugin_t*);
#endif

namespace
{
enum : clap_id { gainId = 1, modeId = 2, hiddenId = 3 };

struct Plugin
{
    clap_plugin_t clap {};
    const clap_host_t* host = nullptr;
    double gain = 1.0, mode = 0.0, hidden = 0.0;
    bool active = false;
};

Plugin& self (const clap_plugin_t* p) { return *static_cast<Plugin*> (p->plugin_data); }

const char* features[] = { CLAP_PLUGIN_FEATURE_AUDIO_EFFECT, CLAP_PLUGIN_FEATURE_STEREO, nullptr };
const clap_plugin_descriptor_t descriptor {
    CLAP_VERSION_INIT, "com.kallumshah.kalibre.testclap", "Kalibre Test CLAP", "Kalibre", "https://github.com/KallumS/Kalibre",
    "", "", "1.0.0", "A CLAP for Kalibre's tests", features };

//==============================================================================
// Parameters.
bool paramInfo (const clap_plugin_t*, uint32_t index, clap_param_info_t* info)
{
    std::memset (info, 0, sizeof *info);
    switch (index)
    {
        case 0: info->id = gainId; std::snprintf (info->name, sizeof info->name, "Gain");
                info->min_value = 0; info->max_value = 2; info->default_value = 1;
                info->flags = CLAP_PARAM_IS_AUTOMATABLE; return true;
        case 1: info->id = modeId; std::snprintf (info->name, sizeof info->name, "Mode");
                info->min_value = 0; info->max_value = 2; info->default_value = 0;
                info->flags = CLAP_PARAM_IS_AUTOMATABLE | CLAP_PARAM_IS_STEPPED; return true;
        case 2: info->id = hiddenId; std::snprintf (info->name, sizeof info->name, "Hidden");
                info->min_value = 0; info->max_value = 1; info->default_value = 0;
                info->flags = CLAP_PARAM_IS_HIDDEN; return true;
        default: return false;
    }
}
double* valueOf (Plugin& p, clap_id id) { return id == gainId ? &p.gain : id == modeId ? &p.mode : id == hiddenId ? &p.hidden : nullptr; }
bool paramValue (const clap_plugin_t* plugin, clap_id id, double* out)
{
    auto* v = valueOf (self (plugin), id);
    if (v == nullptr) return false;
    *out = *v;
    return true;
}
const char* modeNames[] = { "Soft", "Hard", "Off" };
bool valueToText (const clap_plugin_t*, clap_id id, double value, char* out, uint32_t size)
{
    if (id == gainId) { std::snprintf (out, size, "%.2f x", value); return true; }
    if (id == modeId) { std::snprintf (out, size, "%s", modeNames[(int) std::lround (std::fmin (2.0, std::fmax (0.0, value)))]); return true; }
    return false;
}
bool textToValue (const clap_plugin_t*, clap_id id, const char* text, double* out)
{
    if (id == gainId) { *out = std::strtod (text, nullptr); return true; }
    if (id == modeId)
        for (int i = 0; i < 3; ++i)
            if (std::strcmp (text, modeNames[i]) == 0) { *out = i; return true; }
    return false;
}
void apply (Plugin& p, const clap_event_header_t* h)
{
    if (h->space_id == CLAP_CORE_EVENT_SPACE_ID && h->type == CLAP_EVENT_PARAM_VALUE)
    {
        auto* e = reinterpret_cast<const clap_event_param_value_t*> (h);
        if (auto* v = valueOf (p, e->param_id)) *v = e->value;
    }
}
void flush (const clap_plugin_t* plugin, const clap_input_events_t* in, const clap_output_events_t*)
{
    for (uint32_t i = 0, n = in->size (in); i < n; ++i) apply (self (plugin), in->get (in, i));
}
const clap_plugin_params_t params { [] (const clap_plugin_t*) -> uint32_t { return 3; }, paramInfo, paramValue, valueToText, textToValue, flush };

//==============================================================================
// Ports: a stereo main in and out, a stereo sidechain; notes in and out.
bool audioPort (const clap_plugin_t*, uint32_t index, bool isInput, clap_audio_port_info_t* info)
{
    if (index > (isInput ? 1u : 0u)) return false;
    std::memset (info, 0, sizeof *info);
    info->id = index;
    std::snprintf (info->name, sizeof info->name, "%s", index == 1 ? "Sidechain" : isInput ? "Main In" : "Main Out");
    info->flags = index == 0 ? CLAP_AUDIO_PORT_IS_MAIN : 0;
    info->channel_count = 2;
    info->port_type = CLAP_PORT_STEREO;
    info->in_place_pair = CLAP_INVALID_ID;
    return true;
}
const clap_plugin_audio_ports_t audioPorts { [] (const clap_plugin_t*, bool isInput) -> uint32_t { return isInput ? 2 : 1; }, audioPort };

bool notePort (const clap_plugin_t*, uint32_t index, bool, clap_note_port_info_t* info)
{
    if (index != 0) return false;
    std::memset (info, 0, sizeof *info);
    info->id = 0;
    info->supported_dialects = CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_CLAP;
    info->preferred_dialect = CLAP_NOTE_DIALECT_MIDI;
    std::snprintf (info->name, sizeof info->name, "Notes");
    return true;
}
const clap_plugin_note_ports_t notePorts { [] (const clap_plugin_t*, bool) -> uint32_t { return 1; }, notePort };

//==============================================================================
// State: Gain and Mode, as two numbers.
bool save (const clap_plugin_t* plugin, const clap_ostream_t* out)
{
    const double values[2] { self (plugin).gain, self (plugin).mode };
    return out->write (out, values, sizeof values) == (int64_t) sizeof values;
}
bool load (const clap_plugin_t* plugin, const clap_istream_t* in)
{
    double values[2] {};
    if (in->read (in, values, sizeof values) != (int64_t) sizeof values) return false;
    self (plugin).gain = values[0];
    self (plugin).mode = values[1];
    return true;
}
const clap_plugin_state_t state { save, load };
const clap_plugin_latency_t latency { [] (const clap_plugin_t*) -> uint32_t { return 32; } };

//==============================================================================
void midiOut (const clap_output_events_t* out, uint32_t time, uint8_t a, uint8_t b, uint8_t c)
{
    clap_event_midi_t e {};
    e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_MIDI, 0 };
    e.port_index = 0;
    e.data[0] = a; e.data[1] = b; e.data[2] = c;
    out->try_push (out, &e.header);
}
void ownChange (const clap_output_events_t* out, uint32_t time, clap_id id, double value)
{
    clap_event_param_gesture_t g {};
    g.header = { sizeof g, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_GESTURE_BEGIN, 0 };
    g.param_id = id;
    out->try_push (out, &g.header);
    clap_event_param_value_t e {};
    e.header = { sizeof e, time, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
    e.param_id = id;
    e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
    e.value = value;
    out->try_push (out, &e.header);
    g.header.type = CLAP_EVENT_PARAM_GESTURE_END;
    out->try_push (out, &g.header);
}

clap_process_status process (const clap_plugin_t* plugin, const clap_process_t* p)
{
    auto& me = self (plugin);
    const uint32_t frames = p->frames_count;
    const uint32_t events = p->in_events->size (p->in_events);
    uint32_t next = 0;
    const bool side = p->audio_inputs_count > 1 && p->audio_inputs[1].channel_count > 0;
    for (uint32_t i = 0; i < frames; ++i)
    {
        while (next < events)
        {
            auto* h = p->in_events->get (p->in_events, next);
            if (h->time > i) break;
            ++next;
            if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) continue;
            apply (me, h);
            if (h->type == CLAP_EVENT_MIDI)
            {
                auto* e = reinterpret_cast<const clap_event_midi_t*> (h);
                const int kind = e->data[0] & 0xf0;
                if (kind == 0x90 || kind == 0x80) midiOut (p->out_events, h->time, e->data[0], (uint8_t) (e->data[1] + 1), e->data[2]);
                if (kind == 0xb0 && e->data[1] == 7)
                {
                    me.gain = e->data[2] / 127.0 * 2.0;
                    ownChange (p->out_events, h->time, gainId, me.gain);
                }
            }
            else if (h->type == CLAP_EVENT_NOTE_ON || h->type == CLAP_EVENT_NOTE_OFF)
            {
                auto* e = reinterpret_cast<const clap_event_note_t*> (h);
                const auto status = (uint8_t) ((h->type == CLAP_EVENT_NOTE_ON ? 0x90 : 0x80) | (e->channel & 0x0f));
                midiOut (p->out_events, h->time, status, (uint8_t) (e->key + 1), (uint8_t) std::lround (e->velocity * 127.0));
            }
        }
        if (p->audio_outputs_count == 0) continue;
        for (uint32_t c = 0; c < p->audio_outputs[0].channel_count; ++c)
        {
            float v = 0;
            if (p->audio_inputs_count > 0 && c < p->audio_inputs[0].channel_count) v = p->audio_inputs[0].data32[c][i] * (float) me.gain;
            if (side && c < p->audio_inputs[1].channel_count) v += 0.5f * p->audio_inputs[1].data32[c][i];
            p->audio_outputs[0].data32[c][i] = v;
        }
    }
    return CLAP_PROCESS_CONTINUE;
}

const void* extension (const clap_plugin_t*, const char* id)
{
    if (std::strcmp (id, CLAP_EXT_PARAMS) == 0) return &params;
    if (std::strcmp (id, CLAP_EXT_AUDIO_PORTS) == 0) return &audioPorts;
    if (std::strcmp (id, CLAP_EXT_NOTE_PORTS) == 0) return &notePorts;
    if (std::strcmp (id, CLAP_EXT_STATE) == 0) return &state;
    if (std::strcmp (id, CLAP_EXT_LATENCY) == 0) return &latency;
   #if defined (__APPLE__)
    if (std::strcmp (id, CLAP_EXT_GUI) == 0) return testClapGui();
   #endif
    return nullptr;
}

const clap_plugin_t* create (const clap_plugin_factory_t*, const clap_host_t* host, const char* id)
{
    if (std::strcmp (id, descriptor.id) != 0) return nullptr;
    auto* p = new Plugin();
    p->host = host;
    p->clap.desc = &descriptor;
    p->clap.plugin_data = p;
    p->clap.init = [] (const clap_plugin_t*) { return true; };
    p->clap.destroy = [] (const clap_plugin_t* plugin)
    {
       #if defined (__APPLE__)
        testClapGuiGone (plugin);
       #endif
        delete &self (plugin);
    };
    p->clap.activate = [] (const clap_plugin_t* plugin, double, uint32_t, uint32_t) { self (plugin).active = true; return true; };
    p->clap.deactivate = [] (const clap_plugin_t* plugin) { self (plugin).active = false; };
    p->clap.start_processing = [] (const clap_plugin_t*) { return true; };
    p->clap.stop_processing = [] (const clap_plugin_t*) {};
    p->clap.reset = [] (const clap_plugin_t*) {};
    p->clap.process = process;
    p->clap.get_extension = extension;
    p->clap.on_main_thread = [] (const clap_plugin_t*) {};
   #if defined (__APPLE__)
    testClapGuiMade (&p->clap, host);
   #endif
    return &p->clap;
}

const clap_plugin_factory_t factory {
    [] (const clap_plugin_factory_t*) -> uint32_t { return 1; },
    [] (const clap_plugin_factory_t*, uint32_t i) -> const clap_plugin_descriptor_t* { return i == 0 ? &descriptor : nullptr; },
    create };
} // namespace

extern "C"
{
#if defined (_WIN32)
__declspec (dllexport)
#else
__attribute__ ((visibility ("default")))
#endif
extern const clap_plugin_entry_t clap_entry;

const clap_plugin_entry_t clap_entry {
    CLAP_VERSION_INIT,
    [] (const char*) { return true; },
    [] {},
    [] (const char* id) -> const void* { return std::strcmp (id, CLAP_PLUGIN_FACTORY_ID) == 0 ? &factory : nullptr; } };
}
