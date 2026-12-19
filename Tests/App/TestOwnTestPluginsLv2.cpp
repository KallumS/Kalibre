// The test LV2 plug-in on LV2's own interfaces (stage 6, 0199 layer 7, piece 4;
// docs/framework/test-plugins.md), held to the one JUCE's plug-in maker made,
// as a host sees it, line by line: the bundle's files, the plug-in's and its
// window's descriptors, what each answers when made with features missing,
// the URIs it maps, its state, its window's size and what it asks of the host;
// and the sound, MIDI and messages it makes, sample for sample, through notes,
// patch:Set, its "enabled" and "latency" ports, its sidechain and second output
// left unconnected, programs and state. As TestOwnTestPlugins.cpp does for VST3.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#if defined (KALIBRE_JUCE_MADE_TEST_LV2) && defined (KALIBRE_TEST_LV2) && ! KF_WINDOWS
#include "Lv2Ui.h"

#include <juce_events/juce_events.h>

#include <dlfcn.h>
#if KF_MAC
 #include <CoreGraphics/CoreGraphics.h>
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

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
 #include "lv2/parameters/parameters.h"
 #include "lv2/patch/patch.h"
 #include "lv2/state/state.h"
 #include "lv2/time/time.h"
 #include "lv2/ui/ui.h"
 #include "lv2/urid/urid.h"
 #include "lv2/worker/worker.h"
}

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
constexpr double rate = 48000;
constexpr uint32_t block = 256;

std::string num (double v)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.9g", v);
    return b;
}

std::string hex (const void* data, size_t n)
{
    std::string s;
    char b[4];
    for (size_t i = 0; i < n; ++i) { std::snprintf (b, sizeof b, "%02x", ((const uint8_t*) data)[i]); s += b; }
    return s;
}

// The same sum for the same samples, to the bit.
std::string hashOf (const float* d, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i)
    {
        uint32_t bits;
        std::memcpy (&bits, d + i, 4);
        h = (h ^ bits) * 1099511628211ull;
    }
    return hex (&h, 8);
}

void settle (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

// ---- a host's URIDs: each plug-in its own, so what it maps can be listed ----

struct Uris
{
    std::vector<std::string> all;
    std::vector<std::string> asked;   // in the order asked, each once
    LV2_URID_Map map { this, [] (LV2_URID_Map_Handle h, const char* uri) { return static_cast<Uris*> (h)->id (uri); } };
    LV2_URID_Unmap unmap { this, [] (LV2_URID_Unmap_Handle h, LV2_URID u) { return static_cast<Uris*> (h)->name (u); } };
    LV2_URID id (const char* uri)
    {
        if (std::find (asked.begin(), asked.end(), uri) == asked.end()) asked.push_back (uri);
        for (size_t i = 0; i < all.size(); ++i) if (all[i] == uri) return (LV2_URID) i + 1;
        all.push_back (uri);
        return (LV2_URID) all.size();
    }
    const char* name (LV2_URID u) const { return u >= 1 && u <= all.size() ? all[u - 1].c_str() : nullptr; }
    std::string word (LV2_URID u) const
    {
        const char* n = name (u);
        if (n == nullptr) return "urid " + std::to_string (u);
        std::string s = n;
        const auto cut = s.find_last_of ("#/");
        return cut == std::string::npos || s.rfind ("urn:", 0) == 0 ? s : s.substr (cut + 1);
    }
};

// An atom in words.
std::string inWords (const Uris& u, const LV2_Atom* a)
{
    if (a == nullptr) return "nothing";
    const std::string type = u.word (a->type);
    const void* body = a + 1;
    if (type == "Float" && a->size == 4) return "Float " + num (*(const float*) body);
    if (type == "Double" && a->size == 8) return "Double " + num (*(const double*) body);
    if (type == "Int" && a->size == 4) return "Int " + std::to_string (*(const int32_t*) body);
    if (type == "Long" && a->size == 8) return "Long " + std::to_string (*(const int64_t*) body);
    if (type == "Bool" && a->size == 4) return "Bool " + std::to_string (*(const int32_t*) body);
    if (type == "URID" && a->size == 4) return "URID " + u.word (*(const LV2_URID*) body);
    if (type == "MidiEvent") return "MIDI " + hex (body, a->size);
    if (type == "Object" || type == "Blank")
    {
        const auto* o = (const LV2_Atom_Object*) a;
        std::string s = type + " id " + std::to_string (o->body.id) + " " + u.word (o->body.otype) + " {";
        LV2_ATOM_OBJECT_FOREACH (o, p) s += " " + u.word (p->key) + "=" + inWords (u, &p->value) + ";";
        return s + " }";
    }
    return type + " " + std::to_string (a->size) + " bytes " + hex (body, std::min<uint32_t> (a->size, 64));
}

// ---- the plug-in, opened from its bundle ----

struct Library
{
    void* handle = nullptr;
    LV2_Descriptor_Function plugin = nullptr;
    LV2UI_DescriptorFunction ui = nullptr;
    explicit Library (const std::string& bundle)
    {
        handle = dlopen ((bundle + "/libKalibre Test Plugin.so").c_str(), RTLD_NOW | RTLD_LOCAL);
        if (handle == nullptr) return;
        plugin = (LV2_Descriptor_Function) dlsym (handle, "lv2_descriptor");
        ui = (LV2UI_DescriptorFunction) dlsym (handle, "lv2ui_descriptor");
    }
    // Left loaded: a plug-in's Objective-C classes can't be unloaded.
};

std::map<std::string, Library*>& libraries()
{
    static std::map<std::string, Library*> all;
    return all;
}

Library& libraryOf (const std::string& bundle)
{
    auto*& l = libraries()[bundle];
    if (l == nullptr) l = new Library (bundle);
    return *l;
}

// The options and features a host gives, any of them left out.
struct Given
{
    Uris& uris;
    int32_t maxBlock = (int32_t) block, minBlock = 0, sequenceSize = 8624;
    float sampleRate = (float) rate, scale = 2.0f;
    std::vector<LV2_Options_Option> options;
    std::vector<LV2_Feature> features;
    std::vector<const LV2_Feature*> list;
    LV2_Feature mapF { LV2_URID__map, &uris.map }, unmapF { LV2_URID__unmap, &uris.unmap }, optionsF { LV2_OPTIONS__options, nullptr },
        bounded { LV2_BUF_SIZE__boundedBlockLength, nullptr };

    Given (Uris& u, bool withMap, bool withBounded, bool withOptions, bool withMaxBlock) : uris (u)
    {
        const auto i = uris.id (LV2_ATOM__Int), f = uris.id (LV2_ATOM__Float);
        if (withMaxBlock) options.push_back ({ LV2_OPTIONS_INSTANCE, 0, uris.id (LV2_BUF_SIZE__maxBlockLength), 4, i, &maxBlock });
        options.push_back ({ LV2_OPTIONS_INSTANCE, 0, uris.id (LV2_BUF_SIZE__minBlockLength), 4, i, &minBlock });
        options.push_back ({ LV2_OPTIONS_INSTANCE, 0, uris.id (LV2_BUF_SIZE__sequenceSize), 4, i, &sequenceSize });
        options.push_back ({ LV2_OPTIONS_INSTANCE, 0, uris.id (LV2_PARAMETERS__sampleRate), 4, f, &sampleRate });
        options.push_back ({ LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr });
        optionsF.data = options.data();
        if (withMap) list.push_back (&mapF);
        list.push_back (&unmapF);
        if (withBounded) list.push_back (&bounded);
        if (withOptions) list.push_back (&optionsF);
        list.push_back (nullptr);
    }
};

// A sequence of events for its input port, written with LV2's forge.
struct Events
{
    Uris& uris;
    std::vector<uint8_t> buffer = std::vector<uint8_t> (16384);
    LV2_Atom_Forge forge;
    LV2_Atom_Forge_Frame seq;
    explicit Events (Uris& u) : uris (u)
    {
        lv2_atom_forge_init (&forge, &uris.map);
        lv2_atom_forge_set_buffer (&forge, buffer.data(), buffer.size());
        lv2_atom_forge_sequence_head (&forge, &seq, 0);
    }
    void midi (int64_t at, std::vector<uint8_t> bytes)
    {
        lv2_atom_forge_frame_time (&forge, at);
        lv2_atom_forge_atom (&forge, (uint32_t) bytes.size(), uris.id (LV2_MIDI__MidiEvent));
        lv2_atom_forge_write (&forge, bytes.data(), (uint32_t) bytes.size());
    }
    void set (int64_t at, const char* property, float v, bool asDouble = false)
    {
        lv2_atom_forge_frame_time (&forge, at);
        LV2_Atom_Forge_Frame o;
        lv2_atom_forge_object (&forge, &o, 0, uris.id (LV2_PATCH__Set));
        lv2_atom_forge_key (&forge, uris.id (LV2_PATCH__property));
        lv2_atom_forge_urid (&forge, uris.id (property));
        lv2_atom_forge_key (&forge, uris.id (LV2_PATCH__value));
        if (asDouble) lv2_atom_forge_double (&forge, v); else lv2_atom_forge_float (&forge, v);
        lv2_atom_forge_pop (&forge, &o);
    }
    void position (int64_t at, int64_t frame, float bpm, bool rolling)
    {
        lv2_atom_forge_frame_time (&forge, at);
        LV2_Atom_Forge_Frame o;
        lv2_atom_forge_object (&forge, &o, 0, uris.id (LV2_TIME__Position));
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__frame));
        lv2_atom_forge_long (&forge, frame);
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__speed));
        lv2_atom_forge_float (&forge, rolling ? 1.0f : 0.0f);
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__beatsPerMinute));
        lv2_atom_forge_float (&forge, bpm);
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__barBeat));
        lv2_atom_forge_float (&forge, 1.5f);
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__bar));
        lv2_atom_forge_long (&forge, 3);
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__beatUnit));
        lv2_atom_forge_int (&forge, 4);
        lv2_atom_forge_key (&forge, uris.id (LV2_TIME__beatsPerBar));
        lv2_atom_forge_float (&forge, 4.0f);
        lv2_atom_forge_pop (&forge, &o);
    }
    void done() { lv2_atom_forge_pop (&forge, &seq); }
};

// One instance, its ports connected, played block by block.
struct Instance
{
    Library& lib;
    Uris uris;
    const LV2_Descriptor* d = nullptr;
    LV2_Handle h = nullptr;
    std::vector<std::vector<float>> in = std::vector<std::vector<float>> (4, std::vector<float> (block)),
                                    out = std::vector<std::vector<float>> (4, std::vector<float> (block));
    std::vector<uint8_t> outEvents = std::vector<uint8_t> (16384);
    float latency = -1, freeWheeling = 0, enabled = 1;
    std::vector<std::string> mappedAtMaking;
    int64_t played = 0;

    explicit Instance (const std::string& bundle, double sampleRate = rate) : lib (libraryOf (bundle))
    {
        d = lib.plugin != nullptr ? lib.plugin (0) : nullptr;
        if (d == nullptr) return;
        Given g (uris, true, true, true, true);
        const auto before = uris.asked.size();
        h = d->instantiate (d, sampleRate, (bundle + "/").c_str(), g.list.data());
        mappedAtMaking.assign (uris.asked.begin() + (long) before, uris.asked.end());
        if (h == nullptr) return;
        connectAll (true, true);
    }
    ~Instance()
    {
        if (h != nullptr) d->cleanup (h);
    }
    void connectAll (bool side, bool second)
    {
        for (uint32_t p = 0; p < 4; ++p) d->connect_port (h, p, p < 2 || side ? in[p].data() : nullptr);
        for (uint32_t p = 0; p < 4; ++p) d->connect_port (h, 4 + p, p < 2 || second ? out[p].data() : nullptr);
        d->connect_port (h, 10, &latency);
        d->connect_port (h, 11, &freeWheeling);
        d->connect_port (h, 12, &enabled);
    }
    // A block: its input sines; what came out, in words.
    void play (Events& ev, std::vector<std::string>& lines, const std::string& what)
    {
        ev.done();
        d->connect_port (h, 8, ev.buffer.data());
        auto* seq = (LV2_Atom_Sequence*) outEvents.data();
        seq->atom.size = (uint32_t) (outEvents.size() - sizeof (LV2_Atom));
        seq->atom.type = uris.id (LV2_ATOM__Chunk);
        d->connect_port (h, 9, outEvents.data());
        for (size_t c = 0; c < 4; ++c)
            for (uint32_t i = 0; i < block; ++i)
                in[c][i] = 0.3f * (float) std::sin (2.0 * 3.141592653589793 * (110.0 * (double) (c + 1)) * (double) (played + i) / rate);
        for (auto& o : out) std::fill (o.begin(), o.end(), 9.0f);
        d->run (h, block);
        played += block;
        std::string s = what + ": out";
        for (auto& o : out) s += " " + hashOf (o.data(), o.size());
        s += "; latency " + num (latency);
        lines.push_back (s);
        lines.push_back ("  sequence type " + uris.word (seq->atom.type) + ", unit " + std::to_string (seq->body.unit));
        LV2_ATOM_SEQUENCE_FOREACH (seq, e) lines.push_back ("  at " + std::to_string (e->time.frames) + ": " + inWords (uris, &e->body));
    }
};

std::vector<std::string> fileLines (const std::string& path)
{
    std::vector<std::string> lines;
    std::ifstream f (path);
    if (! f) { lines.push_back ("(no " + path.substr (path.find_last_of ('/') + 1) + ")"); return lines; }
    for (std::string l; std::getline (f, l);) lines.push_back (l);
    return lines;
}

// The state a host keeps: each key, its type, flags and value.
struct Kept
{
    struct Value { std::string key, type; uint32_t flags; std::vector<uint8_t> data; };
    std::vector<Value> values;
};

std::vector<std::string> keptInWords (const Uris& u, const Kept& k)
{
    std::vector<std::string> lines;
    for (auto& v : k.values)
    {
        std::string text (v.data.begin(), v.data.end());
        std::replace (text.begin(), text.end(), '\0', '|');
        lines.push_back ("  kept " + v.key + ": " + v.type + ", flags " + std::to_string (v.flags) + ", "
                         + std::to_string (v.data.size()) + " bytes: " + text);
    }
    return lines;
}

LV2_State_Status store (Instance& p, Kept& into)
{
    const auto* state = (const LV2_State_Interface*) p.d->extension_data (LV2_STATE__interface);
    if (state == nullptr) return LV2_STATE_ERR_UNKNOWN;
    struct Ctx { Instance& p; Kept& k; } ctx { p, into };
    return state->save (p.h, [] (LV2_State_Handle hh, uint32_t key, const void* value, size_t size, uint32_t type, uint32_t flags) -> LV2_State_Status
    {
        auto& c = *static_cast<Ctx*> (hh);
        c.k.values.push_back ({ c.p.uris.name (key), c.p.uris.word (type), flags, std::vector<uint8_t> ((const uint8_t*) value, (const uint8_t*) value + size) });
        return LV2_STATE_SUCCESS;
    }, &ctx, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, nullptr);
}

LV2_State_Status restore (Instance& p, const Kept& from)
{
    const auto* state = (const LV2_State_Interface*) p.d->extension_data (LV2_STATE__interface);
    if (state == nullptr) return LV2_STATE_ERR_UNKNOWN;
    struct Ctx { Instance& p; const Kept& k; } ctx { p, from };
    return state->restore (p.h, [] (LV2_State_Handle hh, uint32_t key, size_t* size, uint32_t* type, uint32_t* flags) -> const void*
    {
        auto& c = *static_cast<Ctx*> (hh);
        for (auto& v : c.k.values)
            if (v.key == c.p.uris.name (key))
            {
                *size = v.data.size();
                *type = c.p.uris.id ((std::string (v.type == "Int" ? LV2_ATOM__Int : v.type == "String" ? LV2_ATOM__String : LV2_ATOM__Chunk)).c_str());
                *flags = v.flags;
                return v.data.data();
            }
        return nullptr;
    }, &ctx, LV2_STATE_IS_POD | LV2_STATE_IS_PORTABLE, nullptr);
}

// ---- a parent for its window ----

#if KF_MAC
struct Parent
{
    id view = nil;
    Parent()
    {
        const CGRect r { { 0, 0 }, { 800, 600 } };
        id v = ((id (*) (id, SEL)) objc_msgSend) ((id) objc_getClass ("NSView"), sel_registerName ("alloc"));
        view = ((id (*) (id, SEL, CGRect)) objc_msgSend) (v, sel_registerName ("initWithFrame:"), r);
    }
    ~Parent() { ((void (*) (id, SEL)) objc_msgSend) (view, sel_registerName ("release")); }
    void* handle() const { return (void*) view; }
    int children() const
    {
        id subviews = ((id (*) (id, SEL)) objc_msgSend) (view, sel_registerName ("subviews"));
        return (int) ((unsigned long (*) (id, SEL)) objc_msgSend) (subviews, sel_registerName ("count"));
    }
    std::string sizeOf (void* widget) const
    {
        int w = 0, h = 0;
        kal::lv2::native::frameSize (widget, w, h);
        return std::to_string (w) + "x" + std::to_string (h);
    }
};
#else
struct Parent
{
    kal::lv2::native::HostWindow window;
    Parent() { window.fit (800, 600); }
    void* handle() const { return (void*) (uintptr_t) window.id(); }
    int children() const { return -1; }
    std::string sizeOf (void* widget) const
    {
        int w = 0, h = 0;
        const bool there = kal::lv2::native::windowSize ((unsigned long) (uintptr_t) widget, w, h);
        return there ? std::to_string (w) + "x" + std::to_string (h) : "no window";
    }
};
#endif

// ---- what a host sees, line by line ----

std::vector<std::string> surface (const std::string& bundle)
{
    std::vector<std::string> out;
    for (const char* file : { "manifest.ttl", "dsp.ttl", "ui.ttl" })
        for (auto& l : fileLines (bundle + "/" + file)) out.push_back (std::string (file) + ": " + l);

    auto& lib = libraryOf (bundle);
    out.push_back (std::string ("lv2_descriptor ") + (lib.plugin != nullptr ? "there" : "missing") + ", lv2ui_descriptor " + (lib.ui != nullptr ? "there" : "missing"));
    if (lib.plugin == nullptr || lib.ui == nullptr) return out;
    const auto* d = lib.plugin (0);
    out.push_back (std::string ("plug-in 0: ") + (d != nullptr ? d->URI : "none") + "; 1: " + (lib.plugin (1) != nullptr ? "one" : "none"));
    if (d == nullptr) return out;
    for (const char* uri : { LV2_STATE__interface, "https://lv2-extensions.juce.com/turtle_recall", LV2_OPTIONS__interface, LV2_WORKER__interface,
                             LV2_UI__idleInterface, "http://lv2plug.in/ns/ext/state#threadSafeRestore", "urn:nothing" })
        out.push_back (std::string ("  extension ") + uri + ": " + (d->extension_data (uri) != nullptr ? "given" : "none"));

    // Made with a feature missing.
    struct Case { const char* what; bool map, bounded, options, maxBlock; };
    for (auto c : { Case { "everything", true, true, true, true }, Case { "no map", false, true, true, true }, Case { "no bounded block length", true, false, true, true },
                    Case { "no options", true, true, false, true }, Case { "no maxBlockLength", true, true, true, false } })
    {
        Uris u;
        Given g (u, c.map, c.bounded, c.options, c.maxBlock);
        const auto before = u.asked.size();
        auto* h = d->instantiate (d, rate, (bundle + "/").c_str(), g.list.data());
        std::string s = std::string ("  made with ") + c.what + ": " + (h != nullptr ? "made" : "not made") + "; mapped";
        std::vector<std::string> mapped (u.asked.begin() + (long) before, u.asked.end());
        std::sort (mapped.begin(), mapped.end());
        for (auto& m : mapped) s += " " + m;
        out.push_back (s);
        if (h != nullptr) d->cleanup (h);
    }

    // Its state when made, and after activate.
    {
        Instance p (bundle);
        Kept k;
        out.push_back ("state when made: " + std::to_string (store (p, k)));
        for (auto& l : keptInWords (p.uris, k)) out.push_back (l);
        p.d->activate (p.h);
        out.push_back ("latency port before playing " + num (p.latency));
        p.d->deactivate (p.h);
        // Restored from nothing, from a wrong type, from a program.
        Kept none;
        out.push_back ("restored from nothing: " + std::to_string (restore (p, none)));
        Kept wrong;
        wrong.values.push_back ({ "urn:kalibre:testplugin:StateString", "Chunk", 0, { 1, 2, 3 } });
        out.push_back ("restored from a chunk: " + std::to_string (restore (p, wrong)));
        Kept program;
        const int32_t two = 2;
        program.values.push_back ({ "urn:kalibre:testplugin:Program", "Int", 0, std::vector<uint8_t> ((const uint8_t*) &two, (const uint8_t*) &two + 4) });
        out.push_back ("restored to program 2: " + std::to_string (restore (p, program)));
        Kept after;
        store (p, after);
        for (auto& l : keptInWords (p.uris, after)) out.push_back (l);
    }

    // Its window.
    const auto* ui = lib.ui (0);
    out.push_back (std::string ("window 0: ") + (ui != nullptr ? ui->URI : "none") + "; 1: " + (lib.ui (1) != nullptr ? "one" : "none"));
    if (ui == nullptr) return out;
    for (const char* uri : { LV2_UI__resize, LV2_UI__idleInterface, LV2_OPTIONS__interface, LV2_UI__showInterface, "urn:nothing" })
        out.push_back (std::string ("  window extension ") + uri + ": " + (ui->extension_data (uri) != nullptr ? "given" : "none"));
    Instance p (bundle);
    struct Asked { std::vector<std::string>& lines; Instance& p; } asked { out, p };
    LV2UI_Resize resize { &asked, [] (LV2UI_Feature_Handle hh, int w, int h)
    {
        static_cast<Asked*> (hh)->lines.push_back ("    asked the host for " + std::to_string (w) + "x" + std::to_string (h));
        return 0;
    } };
    const auto write = [] (LV2UI_Controller c, uint32_t port, uint32_t size, uint32_t protocol, const void* buffer)
    {
        auto& a = *static_cast<Asked*> ((void*) c);
        a.lines.push_back ("    wrote port " + std::to_string (port) + ", protocol " + a.p.uris.word (protocol) + ", " + std::to_string (size) + " bytes " + hex (buffer, size));
    };
    for (int round = 0; round < 4; ++round)
    {
        Parent parent;
        Uris& u = p.uris;
        float scale = 2.0f, sr = (float) rate;
        LV2_Options_Option opts[] { { LV2_OPTIONS_INSTANCE, 0, u.id (LV2_UI__scaleFactor), 4, u.id (LV2_ATOM__Float), &scale },
                                    { LV2_OPTIONS_INSTANCE, 0, u.id (LV2_PARAMETERS__sampleRate), 4, u.id (LV2_ATOM__Float), &sr },
                                    { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };
        LV2_Feature fMap { LV2_URID__map, &u.map }, fAccess { LV2_INSTANCE_ACCESS_URI, p.h }, fParent { LV2_UI__parent, parent.handle() },
            fResize { LV2_UI__resize, &resize }, fOptions { LV2_OPTIONS__options, opts };
        std::vector<const LV2_Feature*> fs { &fMap, &fResize, &fOptions };
        const char* what = "everything";
        if (round != 1) fs.push_back (&fAccess); else what = "no instance access";
        if (round != 2) fs.push_back (&fParent); else what = round == 1 ? what : "no parent";
        if (round == 3) { fs.erase (fs.begin() + 1); what = "no resize"; }
        fs.push_back (nullptr);
        out.push_back (std::string ("  window made with ") + what + ":");
        LV2UI_Widget widget = nullptr;
        auto* h = ui->instantiate (ui, "urn:kalibre:testplugin", (bundle + "/").c_str(), write, (LV2UI_Controller) &asked, &widget, fs.data());
        out.push_back (std::string ("    ") + (h != nullptr ? "made" : "not made") + ", " + (widget != nullptr ? "a view" : "no view"));
        if (h == nullptr) continue;
        settle (100);
        out.push_back ("    its view " + parent.sizeOf (widget) + ", the parent's children " + std::to_string (parent.children()));
        if (round != 0) { ui->cleanup (h); settle (50); continue; }
        if (auto* idle = (const LV2UI_Idle_Interface*) ui->extension_data (LV2_UI__idleInterface)) out.push_back ("    idle: " + std::to_string (idle->idle (h)));
        if (auto* o = (const LV2_Options_Interface*) ui->extension_data (LV2_OPTIONS__interface))
        {
            LV2_Options_Option q[] { { LV2_OPTIONS_INSTANCE, 0, u.id (LV2_UI__scaleFactor), 0, 0, nullptr },
                                     { LV2_OPTIONS_INSTANCE, 0, u.id (LV2_PARAMETERS__sampleRate), 0, 0, nullptr },
                                     { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };
            const auto r = o->get (h, q);
            out.push_back ("    options asked: " + std::to_string (r) + "; scale " + (q[0].value != nullptr ? u.word (q[0].type) + " " + num (*(const float*) q[0].value) : "none")
                           + "; rate " + (q[1].value != nullptr ? "given" : "none"));
            float one = 1.0f;
            LV2_Options_Option s[] { { LV2_OPTIONS_INSTANCE, 0, u.id (LV2_UI__scaleFactor), 4, u.id (LV2_ATOM__Float), &one },
                                     { LV2_OPTIONS_INSTANCE, 0, 0, 0, 0, nullptr } };
            out.push_back ("    scale 1 set: " + std::to_string (o->set (h, s)));
            settle (100);
            out.push_back ("    its view " + parent.sizeOf (widget));
            const auto r2 = o->get (h, q);
            out.push_back ("    options asked: " + std::to_string (r2) + "; scale " + (q[0].value != nullptr ? num (*(const float*) q[0].value) : "none"));
        }
        if (auto* r = (const LV2UI_Resize*) ui->extension_data (LV2_UI__resize))
        {
            out.push_back ("    resized to 333x222 by the host: " + std::to_string (r->ui_resize (h, 333, 222)));
            settle (100);
            out.push_back ("    its view " + parent.sizeOf (widget));
        }
       #if KF_MAC
        kal::lv2::native::setFrameSize (widget, 350, 260);
        out.push_back ("    its own view made 350x260");
        settle (100);
        out.push_back ("    its view " + parent.sizeOf (widget));
       #endif
        const float half = 0.5f;
        ui->port_event (h, 12, 4, 0, &half);
        out.push_back ("    told port 12");
        ui->cleanup (h);
        settle (100);
        out.push_back ("    cleaned up; the parent's children " + std::to_string (parent.children()));
    }
    return out;
}

// What it plays, and says, block by block.
std::vector<std::string> played (const std::string& bundle)
{
    std::vector<std::string> out;
    Instance p (bundle);
    if (p.h == nullptr) { out.push_back ("not made"); return out; }
    auto& u = p.uris;
    p.d->activate (p.h);
    const auto blockOf = [&] (const char* what, const std::function<void (Events&)>& with)
    {
        Events e (u);
        with (e);
        p.play (e, out, what);
    };
    blockOf ("nothing", [] (Events&) {});
    blockOf ("notes", [] (Events& e) { e.midi (10, { 0x90, 60, 100 }); e.midi (100, { 0x91, 64, 80 }); e.midi (100, { 0xb0, 7, 90 }); e.midi (120, { 0xc0, 5 }); });
    blockOf ("gain 1.5, mode 1, invert", [] (Events& e)
    {
        e.set (0, "urn:kalibre:testplugin:gain", 1.5f);
        e.set (3, "urn:kalibre:testplugin:mode", 1.0f, true);
        e.set (5, "urn:kalibre:testplugin:invert", 0.7f);
        e.set (6, "urn:kalibre:testplugin:nothing", 0.2f);
    });
    blockOf ("the song's position", [] (Events& e) { e.position (0, 48000, 120.0f, true); e.midi (30, { 0x80, 60, 0 }); });
    blockOf ("note 127, width", [] (Events& e) { e.midi (40, { 0x90, 127, 100 }); });
    blockOf ("note 126", [] (Events& e) { e.midi (20, { 0x90, 126, 64 }); });
    settle (100);
    blockOf ("after note 126", [] (Events&) {});
    // Note 126 asks for Brightness to be set later, on the plug-in's own message thread (on
    // Linux a thread of its own, JUCE's and Kalibre's alike): told the host in the block that
    // asked or the next, as that thread runs in time or not (Build 902: JUCE's in the first,
    // Kalibre's in the next). Kept in the next, so both are compared alike.
    {
        const auto header = [] (const std::string& l) { return ! l.empty() && l[0] != ' '; };
        size_t at = 0;
        while (at < out.size() && out[at].rfind ("after note 126", 0) != 0) ++at;
        std::vector<std::string> early;
        for (size_t i = at; i > 0 && ! header (out[i - 1]);)
        {
            --i;
            if (out[i].find ("urn:kalibre:testplugin:brightness") != std::string::npos) { early.insert (early.begin(), out[i]); out.erase (out.begin() + (std::ptrdiff_t) i); --at; }
        }
        if (at + 1 < out.size()) out.insert (out.begin() + (std::ptrdiff_t) at + 2, early.begin(), early.end());
    }
    blockOf ("the same width again", [] (Events& e) { e.set (0, "urn:kalibre:testplugin:width", 100.0f / 127.0f); });
    p.enabled = 0;
    blockOf ("not enabled", [] (Events& e) { e.midi (5, { 0x90, 62, 90 }); e.midi (7, { 0xf0, 0x7e, 0x01, 0xf7 }); e.midi (9, { 0xe0, 0, 64 }); });
    p.enabled = 1;
    blockOf ("enabled again", [] (Events& e) { e.midi (5, { 0x80, 62, 0 }); });
    blockOf ("latency 300", [] (Events& e) { e.set (0, "urn:kalibre:testplugin:latency", 2.0f); });
    blockOf ("after it", [] (Events&) {});
    p.freeWheeling = 1;
    blockOf ("free wheeling", [] (Events& e) { e.set (0, "urn:kalibre:testplugin:latency", 1.0f); });
    p.freeWheeling = 0;
    p.connectAll (false, false);
    blockOf ("its sidechain and second output not connected", [] (Events& e) { e.midi (0, { 0x90, 72, 127 }); });
    p.connectAll (true, true);
    p.d->deactivate (p.h);
    p.d->activate (p.h);
    blockOf ("activated again", [] (Events&) {});

    // Its state, and a fresh one restored from it, a program, and then it.
    Kept k;
    out.push_back ("kept: " + std::to_string (store (p, k)));
    for (auto& l : keptInWords (u, k)) out.push_back (l);
    {
        Instance q (bundle);
        out.push_back ("restored: " + std::to_string (restore (q, k)));
        q.d->activate (q.h);
        Events e (q.uris);
        q.play (e, out, "restored, its first block");
        Kept program;
        const int32_t one = 1;
        program.values.push_back ({ "urn:kalibre:testplugin:Program", "Int", 0, std::vector<uint8_t> ((const uint8_t*) &one, (const uint8_t*) &one + 4) });
        out.push_back ("program 1: " + std::to_string (restore (q, program)));
        Events e2 (q.uris);
        q.play (e2, out, "program 1, its first block");
        Kept again;
        store (q, again);
        for (auto& l : keptInWords (q.uris, again)) out.push_back (l);
    }
    {
        Instance r (bundle, 44100);
        out.push_back (std::string ("made at 44.1k: ") + (r.h != nullptr ? "made" : "not made"));
        Events e (r.uris);
        e.midi (0, { 0x90, 69, 127 });
        r.play (e, out, "at 44.1k, not activated");
    }
    return out;
}

// The lists side by side: every line that differs, and how many.
int compare (const char* what, const std::vector<std::string>& juce, const std::vector<std::string>& own)
{
    int differ = 0;
    if (std::getenv ("KALIBRE_SHOW_SURFACE") != nullptr)
        for (auto& line : juce) std::printf ("    | %s\n", line.c_str());
    for (size_t i = 0; i < std::max (juce.size(), own.size()); ++i)
    {
        const auto a = i < juce.size() ? juce[i] : std::string ("(nothing)");
        const auto b = i < own.size() ? own[i] : std::string ("(nothing)");
        if (a != b && ++differ <= 40) std::printf ("    %s line %d\n      JUCE's: %s\n      own:    %s\n", what, (int) i + 1, a.c_str(), b.c_str());
    }
    std::printf ("    %s: %d lines, %d differ\n", what, (int) juce.size(), differ);
    return differ;
}
} // namespace

TEST ("test plug-ins (0199, layer 7): Kalibre's own test LV2 shows a host everything as JUCE's made one does: its files, descriptors, features, state and window")
{
    const auto juce = surface (KALIBRE_JUCE_MADE_TEST_LV2), own = surface (KALIBRE_TEST_LV2);
    CHECK (juce.size() > 300);
    CHECK_EQ (compare ("surface", juce, own), 0);
}

TEST ("test plug-ins (0199, layer 7): Kalibre's own test LV2 plays as JUCE's made one does, sample for sample: sound, notes, messages out, latency, bypass, programs and state")
{
    const auto juce = played (KALIBRE_JUCE_MADE_TEST_LV2), own = played (KALIBRE_TEST_LV2);
    CHECK (juce.size() > 20);
    CHECK_EQ (compare ("played", juce, own), 0);
}
#endif
