/*
    Kalibre Test Plugin as an LV2, on LV2's own C interface (stage 6, 0199
    layer 7, piece 4; docs/framework/test-plugins.md): what JUCE's LV2 wrapper
    (juce_audio_plugin_client_LV2.cpp) does with the plug-in, done here with no
    JUCE, so a host sees the same: the same ports, the same URIs mapped, its
    parameters set and told through patch:Set as JUCE's ParameterStorage does
    (a host's own changes not told back; the plug-in's told at the next block,
    in their order), MIDI measured as JUCE's MidiBuffer measures it, "enabled"
    off playing it bypassed, its state as JUCE's own base 64, its window made
    in the host's view and its size asked for as JUCE's scale manager asks, and
    the bundle's files written through JUCE's turtle_recall (Lv2Ttl.h).
    Held to JUCE's made one by Tests/App/TestOwnTestPluginsLv2.cpp.
*/
#include "Core.h"
#include "Lv2Ttl.h"
#include "View.h"

extern "C"
{
#include "lv2/atom/atom.h"
#include "lv2/atom/forge.h"
#include "lv2/atom/util.h"
#include "lv2/buf-size/buf-size.h"
#include "lv2/core/lv2.h"
#include "lv2/instance-access/instance-access.h"
#include "lv2/midi/midi.h"
#include "lv2/options/options.h"
#include "lv2/patch/patch.h"
#include "lv2/state/state.h"
#include "lv2/time/time.h"
#include "lv2/ui/ui.h"
#include "lv2/urid/urid.h"
}

#include <fstream>
#include <map>

namespace kaltest
{
namespace
{
constexpr const char* pluginUri = "urn:kalibre:testplugin";
const std::string uiUri = std::string (pluginUri) + ":UI";
const std::string stateUri = std::string (pluginUri) + ":StateString";
const std::string programUri = std::string (pluginUri) + ":Program";

const LV2_Feature* feature (const LV2_Feature* const* features, const char* uri)
{
    for (auto f = features; f != nullptr && *f != nullptr; ++f)
        if (std::strcmp ((*f)->URI, uri) == 0) return *f;
    return nullptr;
}

template <typename T>
T featureData (const LV2_Feature* const* features, const char* uri)
{
    const auto* f = feature (features, uri);
    return f != nullptr ? static_cast<T> (f->data) : T {};
}

const LV2_Options_Option* option (const LV2_Options_Option* options, LV2_URID key)
{
    for (auto o = options; o->value != nullptr; ++o)
        if (o->key == key) return o;
    return nullptr;
}

// JUCE's NumericAtomParser: a Bool, Int, Long, Float or Double of its own size, as the number wanted.
struct Numbers
{
    LV2_URID_Map map;
    LV2_URID tDouble, tFloat, tInt, tLong, tBool;
    explicit Numbers (LV2_URID_Map m)
        : map (m), tDouble (id (LV2_ATOM__Double)), tFloat (id (LV2_ATOM__Float)), tInt (id (LV2_ATOM__Int)), tLong (id (LV2_ATOM__Long)), tBool (id (LV2_ATOM__Bool)) {}
    LV2_URID id (const char* uri) const { return map.map (map.handle, uri); }
    template <typename T>
    std::optional<T> parse (uint32_t size, uint32_t type, const void* data) const
    {
        if (data == nullptr) return {};
        if ((type == tBool || type == tInt) && size == 4) return (T) *(const int32_t*) data;
        if (type == tLong && size == 8) return (T) *(const int64_t*) data;
        if (type == tFloat && size == 4) return (T) *(const float*) data;
        if (type == tDouble && size == 8) return (T) *(const double*) data;
        return {};
    }
    template <typename T>
    std::optional<T> parse (const LV2_Atom* a) const { return a == nullptr ? std::nullopt : parse<T> (a->size, a->type, a + 1); }
    template <typename T>
    std::optional<T> parse (const LV2_Options_Option* o) const { return o == nullptr ? std::nullopt : parse<T> (o->size, o->type, o->value); }
};

// JUCE's MemoryBlock::toBase64Encoding and fromBase64Encoding: its own alphabet, its length first.
const char base64Table[] = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";

int bitRange (const std::vector<char>& d, size_t start, size_t bits)
{
    int res = 0;
    auto byte = start >> 3;
    auto offset = start & 7;
    size_t soFar = 0;
    while (bits > 0 && byte < d.size())
    {
        const auto now = std::min (bits, 8 - offset);
        const int mask = (0xff >> (8 - now)) << offset;
        res |= ((((int) (uint8_t) d[byte]) & mask) >> offset) << soFar;
        soFar += now;
        bits -= now;
        ++byte;
        offset = 0;
    }
    return res;
}

void setBitRange (std::vector<char>& d, size_t start, size_t bits, int value)
{
    auto byte = start >> 3;
    auto offset = start & 7;
    uint32_t mask = ~((((uint32_t) 0xffffffff) << (32 - bits)) >> (32 - bits));
    while (bits > 0 && byte < d.size())
    {
        const auto now = std::min (bits, 8 - offset);
        const uint32_t tempMask = (mask << offset) | ~((((uint32_t) 0xffffffff) >> offset) << offset);
        const uint32_t tempBits = (uint32_t) value << offset;
        d[byte] = (char) (((uint32_t) (uint8_t) d[byte] & tempMask) | tempBits);
        ++byte;
        bits -= now;
        value >>= now;
        mask >>= now;
        offset = 0;
    }
}

std::string toBase64 (const std::vector<char>& d)
{
    std::string s = std::to_string (d.size()) + ".";
    const auto chars = ((d.size() << 3) + 5) / 6;
    for (size_t i = 0; i < chars; ++i) s += base64Table[bitRange (d, i * 6, 6)];
    return s;
}

const signed char base64Decoding[] =
{
    63, 0, 0, 0, 0, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 0, 0, 0, 0, 0, 0, 0,
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26,
    0, 0, 0, 0, 0, 0, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52
};

std::vector<char> fromBase64 (const char* text, size_t size)
{
    std::vector<char> d;
    size_t dot = 0;
    while (dot < size && text[dot] != 0 && text[dot] != '.') ++dot;
    if (dot >= size || text[dot] != '.') return d;
    d.assign ((size_t) std::max (0, intIn (std::string (text, dot))), 0);
    size_t pos = 0;
    for (size_t i = dot + 1; i < size && text[i] != 0; ++i)
    {
        const int c = (int) (uint8_t) text[i] - 43;
        if (c >= 0 && c < (int) sizeof (base64Decoding)) setBitRange (d, pos++ * 6, 6, base64Decoding[c]);
    }
    return d;
}

// How long a MIDI event is, as JUCE's MidiBuffer measures it (0: not one).
int eventLength (const uint8_t* d, int most)
{
    if (most <= 0) return 0;
    const unsigned byte = d[0];
    if (byte == 0xf0 || byte == 0xf7)
    {
        int i = 1;
        while (i < most)
            if (d[i++] == 0xf7) break;
        return i;
    }
    if (byte == 0xff)
    {
        if (most == 1) return 1;
        int value = 0, used = 0;
        for (int i = 1; i < most && used < 4; ++i)
        {
            ++used;
            value = (value << 7) | (d[i] & 0x7f);
            if ((d[i] & 0x80) == 0) break;
        }
        return std::min (most, value + 2 + used);
    }
    if (byte >= 0x80)
    {
        static const char lengths[] = { 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
                                        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
                                        2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
                                        3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 2, 3, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
        return std::min (most, (int) lengths[byte & 0x7f]);
    }
    return 0;
}

struct RawEvent
{
    int position;
    std::vector<uint8_t> bytes;
};

// A parameter's value in its own range from 0 to 1 and back, as JUCE's RangedAudioParameter (a Bool's range stepped by 1).
float to01 (const Param& p, float v)
{
    if (p.isBoolean()) return clamp01 (std::floor (v + 0.5f) <= 0.0f ? 0.0f : (std::floor (v + 0.5f) >= 1.0f ? 1.0f : std::floor (v + 0.5f)));
    return p.convertTo0to1 (v);
}
float from01 (const Param& p, float v)
{
    if (p.isBoolean()) { const float s = std::floor (clamp01 (v) + 0.5f); return s <= 0.0f ? 0.0f : (s >= 1.0f ? 1.0f : s); }
    return p.convertFrom0to1 (v);
}

// The plug-in's scale: the host's when given (JUCE's PluginScaleFactorManager), kept by the plug-in for its windows.
struct Scale
{
    std::optional<float> host;
    float get() const { return host.value_or (1.0f); }
    // What a size in the window is in the host's, and back: the Mac counts in points, Linux in pixels at the host's scale.
    float platform() const
    {
       #if defined (__APPLE__)
        return 1.0f;
       #else
        return get();
       #endif
    }
};

struct Ui;

struct Instance
{
    LV2_URID_Map map;
    TestPlugin plugin;
    Numbers numbers;
    LV2_Atom_Forge forge;
    // Its ports.
    const float* audioIn[4] {};
    float* audioOut[4] {};
    const LV2_Atom_Sequence* events = nullptr;
    LV2_Atom_Sequence* eventsOut = nullptr;
    float* latency = nullptr;
    const float* freeWheeling = nullptr;
    const float* enabled = nullptr;
    // What changed, for the host (JUCE's FlaggedFloatCache): told at the next block, in their order.
    std::vector<std::atomic<uint32_t>> changed;
    std::vector<LV2_URID> paramUrids;
    bool ignoreCallbacks = false;
    std::vector<std::vector<float>> audio;
    std::vector<float*> pointers;
    std::vector<RawEvent> midi;
    Scale scale;
    std::vector<Ui*> windows;
    LV2_URID uSequence, uMidi, uObject, uPatchSet, uPatchSubject, uPatchProperty, uPatchValue, uUrid, uPlugin, uProgram, uState, uInt, uString;

    LV2_URID id (const char* uri) const { return map.map (map.handle, uri); }

    Instance (double sampleRate, int maxBlock, LV2_URID_Map m)
        : map (m), numbers (m), changed (6)
    {
        // What JUCE's wrapper maps, in its order.
        lv2_atom_forge_init (&forge, &map);
        id (LV2_ATOM__Chunk);
        uSequence = id (LV2_ATOM__Sequence);
        for (auto& p : plugin.params) paramUrids.push_back (id ((std::string (pluginUri) + ":" + p->id).c_str()));
        uPatchSet = id (LV2_PATCH__Set);
        uPatchProperty = id (LV2_PATCH__property);
        uPatchSubject = id (LV2_PATCH__subject);
        uPatchValue = id (LV2_PATCH__value);
        uPlugin = id (pluginUri);
        uUrid = id (LV2_ATOM__URID);
        uObject = id (LV2_ATOM__Object);
        for (const char* t : { LV2_ATOM__Blank, LV2_ATOM__Object, LV2_TIME__Position, LV2_TIME__bar, LV2_TIME__barBeat, LV2_TIME__beat, LV2_TIME__beatUnit,
                               LV2_TIME__beatsPerBar, LV2_TIME__beatsPerMinute, LV2_TIME__frame, LV2_TIME__speed })
            id (t);
        uProgram = id (programUri.c_str());
        uState = id (stateUri.c_str());
        uInt = id (LV2_ATOM__Int);
        uString = id (LV2_ATOM__String);
        id (LV2_BUF_SIZE__maxBlockLength);
        id (LV2_BUF_SIZE__sequenceSize);
        uMidi = id (LV2_MIDI__MidiEvent);
        id (LV2_STATE__StateChanged);

        for (auto& p : plugin.params)
            p->changed = [this] (Param& q, float v)
            {
                (void) v;
                if (ignoreCallbacks) return;
                changed[(size_t) q.index] |= 1u;
            };
        plugin.askForMenu = [this] { plugin.brightness->setValueNotifyingHost (0.0f); };   // no menu to ask for in an LV2
        plugin.prepareToPlay (sampleRate);
        audio.assign (4, std::vector<float> ((size_t) std::max (0, maxBlock)));
        for (auto& a : audio) pointers.push_back (a.data());
        midi.reserve (512);
    }

    void connect (uint32_t port, void* data)
    {
        switch (port)
        {
            case 8: events = (const LV2_Atom_Sequence*) data; break;
            case 9: eventsOut = (LV2_Atom_Sequence*) data; break;
            case 10: latency = (float*) data; break;
            case 11: freeWheeling = (const float*) data; break;
            case 12: enabled = (const float*) data; break;
            default:
                if (port < 4) audioIn[port] = (const float*) data;
                else if (port < 8) audioOut[port - 4] = (float*) data;
        }
    }

    void setFromHost (LV2_URID urid, float value)
    {
        for (size_t i = 0; i < paramUrids.size(); ++i)
            if (paramUrids[i] == urid)
            {
                auto& p = *plugin.params[i];
                const auto scaled = to01 (p, value);
                if (! approximatelyEqual (scaled, p.getValue()))
                {
                    ignoreCallbacks = true;
                    p.setValueNotifyingHost (scaled);
                    ignoreCallbacks = false;
                }
                return;
            }
    }

    void patchSet (const LV2_Atom_Event* e)
    {
        if (e->body.type != uObject) return;
        const auto* o = (const LV2_Atom_Object*) &e->body;
        if (o->body.otype != uPatchSet) return;
        const LV2_Atom *subject = nullptr, *property = nullptr, *value = nullptr;
        LV2_Atom_Object_Query q[] { { uPatchSubject, &subject }, { uPatchProperty, &property }, { uPatchValue, &value }, LV2_ATOM_OBJECT_QUERY_END };
        lv2_atom_object_query (o, q);
        if (subject != nullptr && ! (subject->type == uUrid && ((const LV2_Atom_URID*) subject)->body == uPlugin)) return;
        if (property == nullptr || property->type != uUrid) return;
        if (const auto v = numbers.parse<float> (value)) setFromHost (((const LV2_Atom_URID*) property)->body, *v);
    }

    void run (uint32_t n)
    {
        midi.clear();
        for (auto& a : audio) if (a.size() < n) a.resize (n);   // (JUCE's keeps what it has, and grows)
        for (size_t c = 0; c < 4; ++c) pointers[c] = audio[c].data();
        if (events != nullptr && events->atom.type == uSequence)
            LV2_ATOM_SEQUENCE_FOREACH (events, e)
            {
                patchSet (e);
                if (e->body.type == uMidi)
                {
                    const auto* bytes = (const uint8_t*) (e + 1);
                    const int length = eventLength (bytes, (int) e->body.size);
                    if (length <= 0) continue;
                    RawEvent r { (int) e->time.frames, std::vector<uint8_t> (bytes, bytes + length) };
                    auto at = std::upper_bound (midi.begin(), midi.end(), r.position, [] (int p, const RawEvent& x) { return p < x.position; });
                    midi.insert (at, std::move (r));
                }
            }
        for (size_t c = 0; c < 4; ++c)
        {
            if (audioIn[c] != nullptr) std::copy (audioIn[c], audioIn[c] + n, audio[c].begin());
            else std::fill (audio[c].begin(), audio[c].begin() + n, 0.0f);
        }
        const bool on = enabled == nullptr || *enabled > 0.5f;
        if (on)
        {
            std::vector<MidiEvent> notes;
            for (auto& r : midi)
            {
                MidiEvent m;
                m.position = r.position;
                for (size_t i = 0; i < 3 && i < r.bytes.size(); ++i) m.bytes[i] = r.bytes[i];
                notes.push_back (m);
            }
            plugin.processBlock (pointers.data(), 4, (int) n, 2, 2, 2, 2, std::nullopt, notes);
            midi.clear();
            for (auto& m : notes) midi.push_back ({ m.position, std::vector<uint8_t> (m.bytes, m.bytes + 3) });
        }
        else
        {
            plugin.processBlockBypassed (pointers.data(), 4, (int) n, 2);
        }
        for (size_t c = 0; c < 4; ++c)
            if (audioOut[c] != nullptr) std::copy (audio[c].begin(), audio[c].begin() + n, audioOut[c]);

        if (eventsOut != nullptr)
        {
            lv2_atom_forge_set_buffer (&forge, (uint8_t*) eventsOut, eventsOut->atom.size);
            LV2_Atom_Forge_Frame sequence;
            lv2_atom_forge_sequence_head (&forge, &sequence, 0);
            for (size_t i = 0; i < changed.size(); ++i)
            {
                if ((changed[i].exchange (0) & 1u) == 0) continue;
                auto& p = *plugin.params[i];
                lv2_atom_forge_frame_time (&forge, 0);
                LV2_Atom_Forge_Frame object;
                lv2_atom_forge_object (&forge, &object, 0, uPatchSet);
                lv2_atom_forge_key (&forge, uPatchProperty);
                lv2_atom_forge_urid (&forge, paramUrids[i]);
                lv2_atom_forge_key (&forge, uPatchValue);
                lv2_atom_forge_float (&forge, from01 (p, p.getValue()));
                lv2_atom_forge_pop (&forge, &object);
            }
            for (auto& m : midi)
            {
                lv2_atom_forge_frame_time (&forge, m.position);
                lv2_atom_forge_atom (&forge, (uint32_t) m.bytes.size(), uMidi);
                lv2_atom_forge_write (&forge, m.bytes.data(), (uint32_t) m.bytes.size());
            }
            lv2_atom_forge_pop (&forge, &sequence);
        }
        if (latency != nullptr) *latency = (float) plugin.reportedLatency();
    }

    LV2_State_Status store (LV2_State_Store_Function storeFn, LV2_State_Handle handle)
    {
        const auto text = toBase64 (plugin.getState());
        storeFn (handle, uState, text.c_str(), text.size() + 1, uString, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE);
        return LV2_STATE_SUCCESS;
    }

    LV2_State_Status retrieve (LV2_State_Retrieve_Function retrieveFn, LV2_State_Handle handle)
    {
        size_t size = 0;
        uint32_t type = 0, flags = 0;
        const auto* program = retrieveFn (handle, uProgram, &size, &type, &flags);
        if (program != nullptr && type == uInt && size == sizeof (int32_t))
        {
            int32_t i;
            std::memcpy (&i, program, 4);
            plugin.setCurrentProgram (i);
            return LV2_STATE_SUCCESS;
        }
        const auto* data = retrieveFn (handle, uState, &size, &type, &flags);
        if (data == nullptr) return LV2_STATE_ERR_NO_PROPERTY;
        if (type != uString) return LV2_STATE_ERR_BAD_TYPE;
        const auto bytes = fromBase64 ((const char*) data, size);
        plugin.setState (bytes.data(), bytes.size());
        return LV2_STATE_SUCCESS;
    }

    void setHostScale (float s);
};

// ---- its window ----

struct Ui
{
    Instance& plugin;
    const LV2UI_Resize* resize = nullptr;
    LV2_URID_Map map {};
    std::unique_ptr<NativeView> view;
    int width = 400, height = 300;   // its size, as the window counts it
    float given = 0;                 // the scale given back when asked

    Ui (Instance& p, void* parent, const LV2UI_Resize* r, const LV2_URID_Map* m) : plugin (p), resize (r)
    {
        if (m != nullptr) map = *m;
        view = makeNativeView (parent, physical (width), physical (height), plugin.plugin);
        plugin.windows.push_back (this);
    }
    ~Ui()
    {
        plugin.windows.erase (std::remove (plugin.windows.begin(), plugin.windows.end(), this), plugin.windows.end());
        view.reset();
    }

    int physical (int v) const
    {
       #if defined (__APPLE__)
        return v;
       #else
        return roundToInt ((double) v * (double) plugin.scale.platform());
       #endif
    }
    int toHost (int v) const { return roundToInt ((double) v * (double) plugin.scale.platform()); }

    // The scale changed: the view is made its size at the new one whether or not the host can
    // be asked (JUCE's scale manager sizes its window itself; Build 895, Linux, no resize given).
    void scaleChanged()
    {
        if (view != nullptr) view->setSize (physical (width), physical (height));
        askForSize();
    }

    // JUCE's requestResize: the host asked for its size, in the host's units.
    void askForSize()
    {
        if (resize == nullptr) return;
        if (resize->ui_resize != nullptr) resize->ui_resize (resize->handle, toHost (width), toHost (height));
        if (view != nullptr) view->setSize (physical (width), physical (height));
    }

    int resized (int w, int h)
    {
        const float s = plugin.scale.platform();
        width = std::max (0, roundToInt ((double) w / (double) s));
        height = std::max (0, roundToInt ((double) h / (double) s));
        if (view != nullptr) view->setSize (physical (width), physical (height));
        return 0;
    }

    uint32_t getOptions (LV2_Options_Option* options)
    {
        if (map.map == nullptr) return LV2_OPTIONS_SUCCESS;
        const auto scaleKey = map.map (map.handle, LV2_UI__scaleFactor), floatType = map.map (map.handle, LV2_ATOM__Float);
        for (auto* o = options; o->key != 0; ++o)
        {
            if (o->context != LV2_OPTIONS_INSTANCE || o->subject != 0 || o->key != scaleKey) continue;
            if (plugin.scale.host)
            {
                given = *plugin.scale.host;
                o->type = floatType;
                o->size = sizeof (float);
                o->value = &given;
            }
        }
        return LV2_OPTIONS_SUCCESS;
    }

    uint32_t setOptions (const LV2_Options_Option* options)
    {
        if (map.map == nullptr) return LV2_OPTIONS_SUCCESS;
        const auto scaleKey = map.map (map.handle, LV2_UI__scaleFactor), floatType = map.map (map.handle, LV2_ATOM__Float);
        for (auto* o = options; o->key != 0; ++o)
        {
            if (o->context != LV2_OPTIONS_INSTANCE || o->subject != 0 || o->key != scaleKey || o->type != floatType || o->size != sizeof (float)) continue;
            plugin.setHostScale (*(const float*) o->value);
        }
        return LV2_OPTIONS_SUCCESS;
    }
};

// A new scale from the host: each window it has asks for its size again (JUCE's peerBoundsDidUpdate).
void Instance::setHostScale (float s)
{
    const auto before = scale.get();
    scale.host = s;
    if (approximatelyEqual (scale.get(), before)) return;
    for (auto* w : std::vector<Ui*> (windows)) w->scaleChanged();
}

// JUCE's turtle_recall: the bundle's files written beside the library.
struct Recall
{
    int (*doRecall) (const char*) = [] (const char* libraryPath) -> int
    {
        std::string folder = libraryPath;
        const auto cut = folder.find_last_of ('/');
        folder = cut == std::string::npos ? std::string (".") : folder.substr (0, cut);
        for (auto [name, text] : { std::pair ("manifest.ttl", lv2ttl::manifest), std::pair ("dsp.ttl", lv2ttl::dsp), std::pair ("ui.ttl", lv2ttl::ui) })
        {
            std::ofstream f (folder + "/" + name, std::ios::binary | std::ios::trunc);
            f << text;
            if (! f) return 1;
        }
        return 0;
    };
};
} // namespace
} // namespace kaltest

using namespace kaltest;

extern "C" __attribute__ ((visibility ("default"))) const LV2_Descriptor* lv2_descriptor (uint32_t index)
{
    if (index != 0) return nullptr;
    static const LV2_Descriptor descriptor
    {
        pluginUri,
        [] (const LV2_Descriptor*, double sampleRate, const char*, const LV2_Feature* const* features) -> LV2_Handle
        {
            const auto* map = featureData<const LV2_URID_Map*> (features, LV2_URID__map);
            if (map == nullptr) return nullptr;
            if (feature (features, LV2_BUF_SIZE__boundedBlockLength) == nullptr) return nullptr;
            const auto* options = featureData<const LV2_Options_Option*> (features, LV2_OPTIONS__options);
            if (options == nullptr) return nullptr;
            const Numbers numbers (*map);
            const auto maxBlockKey = map->map (map->handle, LV2_BUF_SIZE__maxBlockLength);
            const auto maxBlock = numbers.parse<int64_t> (option (options, maxBlockKey));
            if (! maxBlock) return nullptr;
            rememberMessageThread();
            return new Instance (sampleRate, (int) *maxBlock, *map);
        },
        [] (LV2_Handle h, uint32_t port, void* data) { static_cast<Instance*> (h)->connect (port, data); },
        [] (LV2_Handle) {},
        [] (LV2_Handle h, uint32_t n) { static_cast<Instance*> (h)->run (n); },
        [] (LV2_Handle) {},
        [] (LV2_Handle h) { delete static_cast<Instance*> (h); },
        [] (const char* uri) -> const void*
        {
            static Recall recall;
            static const LV2_State_Interface state
            {
                [] (LV2_Handle h, LV2_State_Store_Function store, LV2_State_Handle handle, uint32_t, const LV2_Feature* const*) -> LV2_State_Status
                { return static_cast<Instance*> (h)->store (store, handle); },
                [] (LV2_Handle h, LV2_State_Retrieve_Function retrieve, LV2_State_Handle handle, uint32_t, const LV2_Feature* const*) -> LV2_State_Status
                { return static_cast<Instance*> (h)->retrieve (retrieve, handle); }
            };
            if (std::strcmp (uri, "https://lv2-extensions.juce.com/turtle_recall") == 0) return &recall;
            if (std::strcmp (uri, LV2_STATE__interface) == 0) return &state;
            return nullptr;
        }
    };
    return &descriptor;
}

extern "C" __attribute__ ((visibility ("default"))) const LV2UI_Descriptor* lv2ui_descriptor (uint32_t index)
{
    if (index != 0) return nullptr;
    static const LV2UI_Descriptor descriptor
    {
        uiUri.c_str(),
        [] (const LV2UI_Descriptor*, const char*, const char*, LV2UI_Write_Function, LV2UI_Controller, LV2UI_Widget* widget,
            const LV2_Feature* const* features) -> LV2UI_Handle
        {
            auto* plugin = featureData<Instance*> (features, LV2_INSTANCE_ACCESS_URI);
            if (plugin == nullptr) return nullptr;
            auto* parent = featureData<void*> (features, LV2_UI__parent);
            if (parent == nullptr) return nullptr;
            const auto* resize = featureData<const LV2UI_Resize*> (features, LV2_UI__resize);
            const auto* map = featureData<const LV2_URID_Map*> (features, LV2_URID__map);
            std::optional<float> scale;
            const auto* options = featureData<const LV2_Options_Option*> (features, LV2_OPTIONS__options);
            if (options != nullptr && map != nullptr)
                scale = Numbers (*map).parse<float> (option (options, map->map (map->handle, LV2_UI__scaleFactor)));
            auto* ui = new Ui (*plugin, parent, resize, map);
            *widget = ui->view != nullptr ? ui->view->handle() : nullptr;
            if (scale) plugin->setHostScale (*scale);
            ui->askForSize();
            return ui;
        },
        [] (LV2UI_Handle ui) { delete static_cast<Ui*> (ui); },
        [] (LV2UI_Handle, uint32_t, uint32_t, uint32_t, const void*) {},
        [] (const char* uri) -> const void*
        {
            static const LV2UI_Resize resize { nullptr, [] (LV2UI_Feature_Handle h, int w, int hh) -> int { return static_cast<Ui*> (h)->resized (w, hh); } };
            static const LV2UI_Idle_Interface idle { [] (LV2UI_Handle) -> int { return 0; } };
            static const LV2_Options_Interface options
            {
                [] (LV2_Handle h, LV2_Options_Option* o) -> uint32_t { return static_cast<Ui*> (h)->getOptions (o); },
                [] (LV2_Handle h, const LV2_Options_Option* o) -> uint32_t { return static_cast<Ui*> (h)->setOptions (o); }
            };
            if (std::strcmp (uri, LV2_UI__resize) == 0) return &resize;
            if (std::strcmp (uri, LV2_UI__idleInterface) == 0) return &idle;
            if (std::strcmp (uri, LV2_OPTIONS__interface) == 0) return &options;
            return nullptr;
        }
    };
    return &descriptor;
}
