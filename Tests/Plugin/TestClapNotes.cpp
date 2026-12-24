/*
    A CLAP instrument for the tests only (decision 0208): it takes notes CLAP's
    own way, each with a number, and plays what's said of each note by itself.
    Never installed: the tests load it from the build.

    - a sine for each note: velocity is its loudness; tuning moves its pitch,
      pressure adds to its loudness (up to double), brightness adds its octave;
    - MIDI's own bends, pressure and controller 74 are counted, not played (the
      parameter "MIDI Moves"), so a test sees none came twice;
    - built with KALIBRE_TEST_CLAP_MPE, it says it takes MPE too, as u-he's do
      (which bend nothing told CLAP's way): then moves come as MIDI always did.
*/

#include <clap/clap.h>

#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
enum : clap_id { movesId = 1, notesId = 2 };

struct Voice { bool on = false; int32_t id = -1; int16_t channel = 0, key = 0; double velocity = 0, tuning = 0, pressure = 0, brightness = 0, phase = 0; };
struct Plugin
{
    clap_plugin_t clap {};
    const clap_host_t* host = nullptr;
    double rate = 48000;
    std::array<Voice, 64> voices {};
    double midiMoves = 0, clapNotes = 0;
};
Plugin& self (const clap_plugin_t* p) { return *static_cast<Plugin*> (p->plugin_data); }

const char* features[] = { CLAP_PLUGIN_FEATURE_INSTRUMENT, CLAP_PLUGIN_FEATURE_STEREO, nullptr };
#if defined (KALIBRE_TEST_CLAP_MPE)
const clap_plugin_descriptor_t descriptor { CLAP_VERSION_INIT, "com.kallumshah.kalibre.testclapmpe", "Kalibre Test CLAP MPE", "Kalibre", "", "", "", "1.0.0", "", features };
#else
const clap_plugin_descriptor_t descriptor { CLAP_VERSION_INIT, "com.kallumshah.kalibre.testclapnotes", "Kalibre Test CLAP Notes", "Kalibre", "", "", "", "1.0.0", "", features };
#endif

bool matches (const Voice& v, int32_t id, int16_t channel, int16_t key)
{
    return v.on && (id < 0 || v.id == id) && (channel < 0 || v.channel == channel) && (key < 0 || v.key == key);
}

void heard (Plugin& p, const clap_event_header_t* h)
{
    if (h->space_id != CLAP_CORE_EVENT_SPACE_ID) return;
    if (h->type == CLAP_EVENT_NOTE_ON)
    {
        auto* e = reinterpret_cast<const clap_event_note_t*> (h);
        ++p.clapNotes;
        for (auto& v : p.voices)
            if (! v.on) { v = { true, e->note_id, e->channel, e->key, e->velocity, 0, 0, 0, 0 }; break; }
    }
    else if (h->type == CLAP_EVENT_NOTE_OFF)
    {
        auto* e = reinterpret_cast<const clap_event_note_t*> (h);
        for (auto& v : p.voices) if (matches (v, e->note_id, e->channel, e->key)) v.on = false;
    }
    else if (h->type == CLAP_EVENT_NOTE_EXPRESSION)
    {
        auto* e = reinterpret_cast<const clap_event_note_expression_t*> (h);
        for (auto& v : p.voices)
            if (matches (v, e->note_id, e->channel, e->key))
            {
                if (e->expression_id == CLAP_NOTE_EXPRESSION_TUNING) v.tuning = e->value;
                if (e->expression_id == CLAP_NOTE_EXPRESSION_PRESSURE) v.pressure = e->value;
                if (e->expression_id == CLAP_NOTE_EXPRESSION_BRIGHTNESS) v.brightness = e->value;
            }
    }
    else if (h->type == CLAP_EVENT_MIDI)
    {
        const auto& d = reinterpret_cast<const clap_event_midi_t*> (h)->data;
        const int status = d[0] & 0xf0;
        if (status == 0xe0 || status == 0xd0 || (status == 0xb0 && d[1] == 74)) ++p.midiMoves;
        if (status == 0x90 && d[2] != 0)
            for (auto& v : p.voices)
                if (! v.on) { v = { true, -1, (int16_t) (d[0] & 15), (int16_t) d[1], d[2] / 127.0, 0, 0, 0, 0 }; break; }
        if (status == 0x80 || (status == 0x90 && d[2] == 0))
            for (auto& v : p.voices) if (matches (v, -1, (int16_t) (d[0] & 15), (int16_t) d[1])) v.on = false;
    }
}

clap_process_status process (const clap_plugin_t* plugin, const clap_process_t* b)
{
    auto& p = self (plugin);
    uint32_t next = 0;
    const uint32_t events = b->in_events->size (b->in_events);
    for (uint32_t i = 0; i < b->frames_count; ++i)
    {
        for (; next < events; ++next)
        {
            auto* h = b->in_events->get (b->in_events, next);
            if (h->time > i) break;
            heard (p, h);
        }
        double x = 0;
        for (auto& v : p.voices)
            if (v.on)
            {
                const double hz = 440.0 * std::pow (2.0, (v.key + v.tuning - 69.0) / 12.0);
                x += 0.1 * v.velocity * (1.0 + v.pressure) * (std::sin (v.phase) + v.brightness * std::sin (2.0 * v.phase));
                v.phase += 6.283185307179586 * hz / p.rate;
            }
        for (uint32_t c = 0; c < b->audio_outputs[0].channel_count; ++c) b->audio_outputs[0].data32[c][i] = (float) x;
    }
    // What it counted, told as its own parameters' changes.
    for (const auto id : { movesId, notesId })
    {
        clap_event_param_value_t e {};
        e.header = { sizeof e, b->frames_count - 1, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_PARAM_VALUE, 0 };
        e.param_id = id;
        e.note_id = -1; e.port_index = -1; e.channel = -1; e.key = -1;
        e.value = id == movesId ? p.midiMoves : p.clapNotes;
        b->out_events->try_push (b->out_events, &e.header);
    }
    return CLAP_PROCESS_CONTINUE;
}

const clap_plugin_note_ports_t notePorts {
    [] (const clap_plugin_t*, bool isInput) -> uint32_t { return isInput ? 1 : 0; },
    [] (const clap_plugin_t*, uint32_t i, bool isInput, clap_note_port_info_t* info)
    {
        if (i != 0 || ! isInput) return false;
        std::memset (info, 0, sizeof *info);
        info->supported_dialects = CLAP_NOTE_DIALECT_CLAP | CLAP_NOTE_DIALECT_MIDI;
       #if defined (KALIBRE_TEST_CLAP_MPE)
        info->supported_dialects |= CLAP_NOTE_DIALECT_MIDI_MPE;
       #endif
        info->preferred_dialect = CLAP_NOTE_DIALECT_CLAP;
        std::snprintf (info->name, sizeof info->name, "Notes");
        return true;
    } };
const clap_plugin_audio_ports_t audioPorts {
    [] (const clap_plugin_t*, bool isInput) -> uint32_t { return isInput ? 0 : 1; },
    [] (const clap_plugin_t*, uint32_t i, bool isInput, clap_audio_port_info_t* info)
    {
        if (i != 0 || isInput) return false;
        std::memset (info, 0, sizeof *info);
        std::snprintf (info->name, sizeof info->name, "Out");
        info->flags = CLAP_AUDIO_PORT_IS_MAIN;
        info->channel_count = 2;
        info->port_type = CLAP_PORT_STEREO;
        info->in_place_pair = CLAP_INVALID_ID;
        return true;
    } };
const clap_plugin_params_t params {
    [] (const clap_plugin_t*) -> uint32_t { return 2; },
    [] (const clap_plugin_t*, uint32_t i, clap_param_info_t* info)
    {
        if (i > 1) return false;
        std::memset (info, 0, sizeof *info);
        info->id = i == 0 ? movesId : notesId;
        std::snprintf (info->name, sizeof info->name, i == 0 ? "MIDI Moves" : "CLAP Notes");
        info->max_value = 1000;
        info->flags = CLAP_PARAM_IS_READONLY;
        return true;
    },
    [] (const clap_plugin_t* p, clap_id id, double* v) { *v = id == movesId ? self (p).midiMoves : self (p).clapNotes; return true; },
    [] (const clap_plugin_t*, clap_id, double v, char* out, uint32_t n) { std::snprintf (out, n, "%d", (int) std::lround (v)); return true; },
    [] (const clap_plugin_t*, clap_id, const char*, double*) { return false; },
    [] (const clap_plugin_t*, const clap_input_events_t*, const clap_output_events_t*) {} };

const void* extension (const clap_plugin_t*, const char* id)
{
    if (std::strcmp (id, CLAP_EXT_NOTE_PORTS) == 0) return &notePorts;
    if (std::strcmp (id, CLAP_EXT_AUDIO_PORTS) == 0) return &audioPorts;
    if (std::strcmp (id, CLAP_EXT_PARAMS) == 0) return &params;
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
    p->clap.destroy = [] (const clap_plugin_t* plugin) { delete &self (plugin); };
    p->clap.activate = [] (const clap_plugin_t* plugin, double rate, uint32_t, uint32_t) { self (plugin).rate = rate; self (plugin).voices = {}; return true; };
    p->clap.deactivate = [] (const clap_plugin_t*) {};
    p->clap.start_processing = [] (const clap_plugin_t*) { return true; };
    p->clap.stop_processing = [] (const clap_plugin_t*) {};
    p->clap.reset = [] (const clap_plugin_t* plugin) { self (plugin).voices = {}; };
    p->clap.process = process;
    p->clap.get_extension = extension;
    p->clap.on_main_thread = [] (const clap_plugin_t*) {};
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
