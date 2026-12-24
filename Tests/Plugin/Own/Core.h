/*
    Kalibre Test Plugin's insides (stage 6, 0199 layer 7, piece 4;
    docs/framework/test-plugins.md), written so each format's own wrapper
    (Vst3.cpp, Au.mm, Lv2.cpp) can carry it. It is the plug-in Kalibre's
    tests have always used, and a host sees it as it always has: its
    parameters' rules to the bit (ranges stepped by 0.01, their words, the
    real value stored), its sound the same sums in the same order, its state
    the same bytes (the kept answers in Tests/App/References hold them).

    What it is: sound in and out, a sidechain and a
    second output; a voice per note, notes echoed an octave up; Gain, Mode,
    Invert, Latency, and Brightness and Width in a group of their own; three
    programs; a window; note 127 turns Width, note 126 asks the host for a
    menu (VST3), note 124 keeps its window wide
    (VST3), note 125 has its window say its size only once it's put in
    the host's, as Kontakt 8's does (VST3; UAT 22 December).
*/
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <cstdio>

namespace kaltest
{
// ---- small rules ----

inline int roundToInt (double v) { return (int) std::nearbyint (v); }   // to the nearest, halves to even
inline float clamp01 (float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float limit (float lo, float hi, float v) { return v < lo ? lo : (hi < v ? hi : v); }

inline bool approximatelyEqual (float a, float b)
{
    if (! (std::isfinite (a) && std::isfinite (b))) return a == b;
    const auto d = std::abs (a - b);
    return d <= std::numeric_limits<float>::min() || d <= std::numeric_limits<float>::epsilon() * std::max (std::abs (a), std::abs (b));
}

inline bool approximatelyEqual (double a, double b)
{
    if (! (std::isfinite (a) && std::isfinite (b))) return a == b;
    const auto d = std::abs (a - b);
    return d <= std::numeric_limits<double>::min() || d <= std::numeric_limits<double>::epsilon() * std::max (std::abs (a), std::abs (b));
}

// String::hashCode: 31 times, wrapping, of each character.
inline int32_t hashCode (const std::string& s)
{
    uint32_t h = 0;
    for (unsigned char c : s) h = 31u * h + c;
    return (int32_t) h;
}

// String (float, places).
inline std::string text (double v, int places)
{
    char b[64];
    std::snprintf (b, sizeof b, "%.*f", places, v);
    return b;
}

// String::getFloatValue and getIntValue: the number at the start, else 0.
inline double numberIn (const std::string& s) { return std::strtod (s.c_str(), nullptr); }
inline int intIn (const std::string& s) { return (int) std::strtol (s.c_str(), nullptr, 10); }

// ---- parameters: a real number, a choice, on or off, a whole number ----

struct Param
{
    enum class Kind { real, choice, boolean, integer };
    Kind kind;
    std::string id, name;
    int index = -1, group = 0;            // group 0: the top; 1: Tone
    float start = 0, end = 1, interval = 0;
    std::vector<std::string> choices;
    std::atomic<float> value { 0 };       // the real value (a bool's 0 or 1)
    float initial = 0;                    // its default, the same way

    // Told when it changes (the host's wrapper listens), from whatever thread changed it.
    std::function<void (Param&, float)> changed;

    Param (Kind k, std::string i, std::string n) : kind (k), id (std::move (i)), name (std::move (n)) {}

    float snap (float v) const
    {
        if (kind == Kind::choice || kind == Kind::integer) return (float) roundToInt (limit (start, end, v));
        if (interval > 0) v = start + interval * std::floor ((v - start) / interval + 0.5f);
        return (v <= start || end <= start) ? start : (v >= end ? end : v);
    }
    float from01raw (float p) const
    {
        if (kind == Kind::choice) return limit (0.0f, end, p * end);
        if (kind == Kind::integer) return limit (start, end, p * (end - start) + start);
        return start + (end - start) * p;
    }
    float to01raw (float v) const
    {
        if (kind == Kind::choice) return clamp01 (limit (0.0f, 1.0f, v / end));
        if (kind == Kind::integer) return clamp01 (limit (0.0f, 1.0f, (v - start) / (end - start)));
        return clamp01 ((v - start) / (end - start));
    }
    float convertTo0to1 (float v) const { return to01raw (snap (v)); }
    float convertFrom0to1 (float p) const { return snap (from01raw (clamp01 (p))); }

    float getValue() const { return kind == Kind::boolean ? value.load() : convertTo0to1 (value); }
    void setValue (float v) { value = kind == Kind::boolean ? v : convertFrom0to1 (v); }
    float getDefaultValue() const { return kind == Kind::boolean ? initial : convertTo0to1 (initial); }
    void setValueNotifyingHost (float v)
    {
        setValue (v);
        if (changed) changed (*this, v);
    }

    int getNumSteps() const
    {
        switch (kind)
        {
            case Kind::real: return 0x7fffffff;
            case Kind::choice: return (int) choices.size();
            case Kind::boolean: return 2;
            case Kind::integer: return (int) (end - start) + 1;
        }
        return 0x7fffffff;
    }
    bool isDiscrete() const { return kind != Kind::real; }
    bool isBoolean() const { return kind == Kind::boolean; }
    std::string getName (int most) const { return most > 0 && (int) name.size() > most ? name.substr (0, (size_t) most) : name; }

    std::string getText (float v, int most) const
    {
        std::string s;
        switch (kind)
        {
            case Kind::real:
            {
                int places = 7;
                if (interval != 0)
                {
                    if (std::abs (interval - std::floor (interval)) == 0) places = 0;
                    else
                    {
                        auto n = std::abs (roundToInt (interval * std::pow (10, places)));
                        while ((n % 10) == 0 && places > 0) { --places; n /= 10; }
                    }
                }
                s = text (convertFrom0to1 (v), places);
                break;
            }
            case Kind::choice:
            {
                const int i = (int) convertFrom0to1 (v);
                s = i >= 0 && i < (int) choices.size() ? choices[(size_t) i] : std::string();
                break;
            }
            case Kind::boolean: return v >= 0.5f ? "On" : "Off";
            case Kind::integer: s = std::to_string ((int) convertFrom0to1 (v)); break;
        }
        return most > 0 && (int) s.size() > most ? s.substr (0, (size_t) most) : s;
    }

    float getValueForText (const std::string& t) const
    {
        switch (kind)
        {
            case Kind::real: return convertTo0to1 ((float) numberIn (t));
            case Kind::choice:
            {
                int i = -1;
                for (size_t k = 0; k < choices.size(); ++k) if (choices[k] == t) { i = (int) k; break; }
                return convertTo0to1 ((float) i);
            }
            case Kind::boolean:
            {
                std::string low = t;
                for (auto& c : low) c = (char) std::tolower ((unsigned char) c);
                for (auto* on : { "on", "yes", "true" }) if (low == on) return 1.0f;
                for (auto* off : { "off", "no", "false" }) if (low == off) return 0.0f;
                return intIn (t) != 0 ? 1.0f : 0.0f;
            }
            case Kind::integer: return convertTo0to1 ((float) intIn (t));
        }
        return 0;
    }

    // Set in its own units: told only when it changes.
    void setReal (float v) { if (! approximatelyEqual (value, v)) setValueNotifyingHost (convertTo0to1 (v)); }
    void setIndex (int v) { if (getIndex() != v) setValueNotifyingHost (convertTo0to1 ((float) v)); }
    void setBool (bool v) { if ((value >= 0.5f) != v) setValueNotifyingHost (v ? 1.0f : 0.0f); }
    int getIndex() const { return roundToInt (value.load()); }
    bool on() const { return value.load() >= 0.5f; }
};

inline std::unique_ptr<Param> realParam (const char* id, const char* name, float lo, float hi, float initial, int group = 0)
{
    auto p = std::make_unique<Param> (Param::Kind::real, id, name);
    p->start = lo; p->end = hi; p->interval = 0.01f; p->value = initial; p->initial = initial; p->group = group;
    return p;
}
inline std::unique_ptr<Param> choiceParam (const char* id, const char* name, std::vector<std::string> choices, int initial)
{
    auto p = std::make_unique<Param> (Param::Kind::choice, id, name);
    p->choices = std::move (choices);
    p->start = 0; p->end = (float) p->choices.size() - 1.0f; p->interval = 1; p->value = (float) initial; p->initial = (float) initial;
    return p;
}
inline std::unique_ptr<Param> boolParam (const char* id, const char* name, bool initial)
{
    auto p = std::make_unique<Param> (Param::Kind::boolean, id, name);
    p->value = initial ? 1.0f : 0.0f; p->initial = p->value;
    return p;
}
inline std::unique_ptr<Param> intParam (const char* id, const char* name, int lo, int hi, int initial)
{
    auto p = std::make_unique<Param> (Param::Kind::integer, id, name);
    p->start = (float) lo; p->end = (float) hi; p->interval = 1; p->value = (float) initial; p->initial = (float) initial;
    return p;
}

// ---- bytes: numbers little-endian, text ended by a 0, a squeezed whole number its byte count (and sign) then its bytes ----

struct Out
{
    std::vector<char> bytes;
    void raw (const void* d, size_t n) { bytes.insert (bytes.end(), (const char*) d, (const char*) d + n); }
    void string (const std::string& s) { raw (s.c_str(), s.size() + 1); }
    void int32 (int32_t v) { uint8_t b[4] = { (uint8_t) v, (uint8_t) (v >> 8), (uint8_t) (v >> 16), (uint8_t) (v >> 24) }; raw (b, 4); }
    void int64 (int64_t v) { for (int i = 0; i < 8; ++i) { uint8_t b = (uint8_t) ((uint64_t) v >> (8 * i)); raw (&b, 1); } }
    void real (float v) { int32_t i; std::memcpy (&i, &v, 4); int32 (i); }
    void boolean (bool v) { uint8_t b = v ? 1 : 0; raw (&b, 1); }
    void compressedInt (int v)
    {
        auto un = (unsigned int) std::abs (v);
        uint8_t data[5];
        int n = 0;
        while (un > 0) { data[++n] = (uint8_t) un; un >>= 8; }
        data[0] = (uint8_t) n;
        if (v < 0) data[0] |= 0x80;
        raw (data, (size_t) n + 1);
    }
};

struct In
{
    const char* data;
    size_t size, at = 0;
    In (const void* d, size_t n) : data ((const char*) d), size (n) {}
    bool done() const { return at >= size; }
    std::string string()
    {
        std::string s;
        while (at < size && data[at] != 0) s += data[at++];
        if (at < size) ++at;
        return s;
    }
    int32_t int32()
    {
        if (at + 4 > size) { at = size; return 0; }
        const auto* b = (const uint8_t*) data + at;
        at += 4;
        return (int32_t) ((uint32_t) b[0] | ((uint32_t) b[1] << 8) | ((uint32_t) b[2] << 16) | ((uint32_t) b[3] << 24));
    }
    float real() { const auto i = int32(); float v; std::memcpy (&v, &i, 4); return v; }
    bool boolean() { return at < size ? data[at++] != 0 : false; }
};

// ---- a job for the host's message thread ----

void later (std::function<void()>);      // each system's own (Later*.cpp/.mm)
bool onMessageThread();                  // the thread that loaded it (the host's)
void rememberMessageThread();
#if ! defined (__APPLE__) && ! defined (_WIN32)
int laterFd();                           // readable while jobs wait for the host's run loop
void hostLoopAttached (bool attached);   // a host's run loop given (the thread calling its message thread) or none left
void runLaterJobs();                     // the jobs waiting, run on the thread calling (the host's)
#endif

// ---- the plug-in ----

struct MidiEvent
{
    int position = 0;
    uint8_t bytes[3] {};
    // A note's number (VST3's noteId), and expression said of it (0208): no bytes then.
    enum class Move { none, tuning, pressure, brightness };
    int number = -1;
    Move move = Move::none;
    double value = 0;
    int channel() const { return (bytes[0] & 0x0f) + 1; }
    bool noteOn() const { return (bytes[0] & 0xf0) == 0x90 && bytes[2] != 0; }
    bool noteOff() const { return (bytes[0] & 0xf0) == 0x80 || ((bytes[0] & 0xf0) == 0x90 && bytes[2] == 0); }
    int note() const { return bytes[1]; }
    float velocity() const { return bytes[2] * (1.0f / 127.0f); }
};

// Sound in a block: each channel's samples; a bus is a run of channels.
struct Bus
{
    float** channels = nullptr;
    int count = 0;
};

class TestPlugin
{
public:
    std::vector<std::unique_ptr<Param>> params;
    Param *gain, *mode, *invert, *latency, *brightness, *width;
    std::string dropped;   // the last file dropped on its window
    std::atomic<bool> staysWide { false };  // note 124: its next window is never narrower than 390
    std::atomic<bool> sizeLate { false };   // note 125: its next window gives no size till it's attached

    // Told to its host's wrapper.
    std::function<void()> latencyChanged;
    std::function<void()> askForMenu;    // note 126 (the VST3 wrapper asks for the host's menu)

    TestPlugin()
    {
        params.push_back (realParam ("gain", "Gain", 0.0f, 2.0f, 1.0f));
        params.push_back (choiceParam ("mode", "Mode", { "Through", "Square", "Half" }, 0));
        params.push_back (boolParam ("invert", "Invert", false));
        params.push_back (choiceParam ("latency", "Latency", { "0", "100", "300" }, 0));
        params.push_back (realParam ("brightness", "Brightness", 0.0f, 1.0f, 0.5f, 1));
        params.push_back (realParam ("width", "Width", 0.0f, 1.0f, 0.25f, 1));
        for (size_t i = 0; i < params.size(); ++i) params[i]->index = (int) i;
        gain = params[0].get(); mode = params[1].get(); invert = params[2].get();
        latency = params[3].get(); brightness = params[4].get(); width = params[5].get();
    }

    static constexpr const char* groupId = "tone";
    static constexpr const char* groupName = "Tone";

    int latencyNow() const { return std::array<int, 3> { 0, 100, 300 }[(size_t) latency->getIndex()]; }
    int latencySamples() const { return told; }

    void setLatencySamples (int n)
    {
        if (reported != n)
        {
            reported = n;
            if (latencyChanged) latencyChanged();
        }
    }
    int reportedLatency() const { return reported; }

    void prepareToPlay (double rate)
    {
        sampleRate = rate;
        voices = {};
        ring.assign (2 * 512, 0.0f);
        at = 0;
        told = latencyNow();
        setLatencySamples (told);
    }
    void reset() { voices = {}; std::fill (ring.begin(), ring.end(), 0.0f); at = 0; }

    // One block: the buses as the host's wrapper laid them out in one buffer of
    // `total` channels (inputs and outputs sharing them);
    // MIDI in, replaced by MIDI out.
    void processBlock (float** channels, int total, int n, int inChannels, int sideChannels, int outChannels, int secondChannels,
                       std::optional<double> ppq, std::vector<MidiEvent>& midi)
    {
        if (latencyNow() != told) { told = latencyNow(); setLatencySamples (told); }
        double beat = 0;
        if (ppq) beat = *ppq;
        const float g = gain->value.load(), sign = invert->on() ? -1.0f : 1.0f;
        const int m = mode->getIndex();
        // getBusBuffer: the main output is the first channels; the sidechain follows the main input's.
        const int mainCount = std::min (outChannels, total);
        float** side = sideChannels > 0 ? channels + inChannels : nullptr;
        std::vector<MidiEvent> out;
        size_t it = 0;
        for (int i = 0; i < n; ++i)
        {
            for (; it < midi.size() && midi[it].position <= i; ++it)
            {
                const auto& msg = midi[it];
                if (msg.move != MidiEvent::Move::none)
                {
                    for (auto& v : voices)
                        if (v.on && v.number >= 0 && v.number == msg.number)
                            (msg.move == MidiEvent::Move::tuning ? v.tuning : msg.move == MidiEvent::Move::pressure ? v.pressure : v.brightness) = msg.value;
                    continue;
                }
                if (msg.noteOn() && msg.note() == 127) { width->setValueNotifyingHost (msg.velocity()); continue; }
                if (msg.noteOn() && msg.note() == 124) { staysWide = true; continue; }
                if (msg.noteOn() && msg.note() == 125) { sizeLate = true; continue; }
                if (msg.noteOn() && msg.note() == 126) { if (askForMenu) later ([this] { askForMenu(); }); continue; }
                if (msg.noteOn())
                {
                    voices[(size_t) msg.note()] = { true, 0, msg.velocity(), msg.number };
                    MidiEvent e;
                    e.position = i;
                    e.bytes[0] = (uint8_t) (0x90 | (msg.channel() - 1)); e.bytes[1] = (uint8_t) std::min (127, msg.note() + 12); e.bytes[2] = msg.bytes[2];
                    out.push_back (e);
                }
                else if (msg.noteOff())
                {
                    voices[(size_t) msg.note()].on = false;
                    MidiEvent e;
                    e.position = i;
                    e.bytes[0] = (uint8_t) (0x80 | (msg.channel() - 1)); e.bytes[1] = (uint8_t) std::min (127, msg.note() + 12); e.bytes[2] = 0;
                    out.push_back (e);
                }
            }
            float voice = 0;
            for (int k = 0; k < 128; ++k)
                if (auto& v = voices[(size_t) k]; v.on)
                {
                    if (v.tuning == 0 && v.pressure == 0 && v.brightness == 0)
                    {
                        // As it was before notes could move by themselves, to the bit: its kept answers.
                        const double hz = 440.0 * std::pow (2.0, (k - 69) / 12.0);
                        voice += 0.1f * v.velocity * (float) std::sin (twoPi * hz * (double) v.samples++ / sampleRate);
                        continue;
                    }
                    const double hz = 440.0 * std::pow (2.0, (k + v.tuning - 69) / 12.0);
                    const double turn = twoPi * hz * (double) v.samples++ / sampleRate;
                    if (v.pressure == 0 && v.brightness == 0) voice += 0.1f * v.velocity * (float) std::sin (turn);
                    else voice += 0.1f * v.velocity * (float) ((1.0 + v.pressure) * std::sin (turn) + v.brightness * std::sin (2.0 * turn));
                }
            for (int ch = 0; ch < mainCount; ++ch)
            {
                float x = channels[ch][i];
                if (sideChannels > ch) x += 0.5f * side[ch][i];
                if (m == 1) x = x * x;
                else if (m == 2) x *= 0.5f;
                x = sign * g * (x + voice) + 1.0e-4f * (float) std::fmod (beat, 1.0);
                const size_t len = (size_t) told + 1;
                auto& r = ring[(size_t) ch * 512 + (at + (size_t) i) % len];
                const float delayed = told > 0 ? r : x;
                r = x;
                channels[ch][i] = delayed;
            }
        }
        at = told > 0 ? (at + (size_t) n) % (size_t) (told + 1) : 0;
        // The second output: the first, halved.
        for (int ch = 0; ch < secondChannels && ch < mainCount; ++ch)
        {
            float* d = channels[outChannels + ch];
            for (int i = 0; i < n; ++i) d[i] = channels[ch][i];
            for (int i = 0; i < n; ++i) d[i] *= 0.5f;
        }
        midi.swap (out);
    }

    // Bypassed: the main input through, the rest of the outputs cleared, MIDI as it came.
    void processBlockBypassed (float** channels, int outputChannels, int n, int inChannels)
    {
        for (int ch = inChannels; ch < outputChannels; ++ch) std::fill (channels[ch], channels[ch] + n, 0.0f);
    }

    // Three programs, each its own gain and mode.
    int getNumPrograms() const { return 3; }
    int getCurrentProgram() const { return program; }
    void setCurrentProgram (int i)
    {
        program = std::max (0, std::min (2, i));
        gain->setReal (std::array<float, 3> { 1.0f, 0.5f, 1.5f }[(size_t) program]);
        mode->setIndex (program);
    }
    std::string getProgramName (int i) const { return i >= 0 && i < 3 ? std::array<const char*, 3> { "Plain", "Quiet", "Loud" }[(size_t) i] : ""; }

    std::vector<char> getState() const
    {
        Out o;
        o.string ("Kalibre Test Plugin state");
        o.real (gain->value);
        o.int32 (mode->getIndex());
        o.boolean (invert->on());
        o.int32 (latency->getIndex());
        o.int32 (program);
        if (! dropped.empty()) o.string (dropped);
        return o.bytes;
    }
    void setState (const void* d, size_t size)
    {
        In in (d, size);
        if (in.string() != "Kalibre Test Plugin state") return;
        gain->setReal (in.real());
        mode->setIndex (in.int32());
        invert->setBool (in.boolean());
        latency->setIndex (in.int32());
        program = in.int32();
        dropped = in.done() ? std::string() : in.string();
    }

private:
    static constexpr double twoPi = 6.283185307179586476925286766559;
    struct Voice { bool on = false; int64_t samples = 0; float velocity = 0; int number = -1; double tuning = 0, pressure = 0, brightness = 0; };
    std::array<Voice, 128> voices {};
    std::vector<float> ring = std::vector<float> (2 * 512, 0.0f);
    size_t at = 0;
    int told = 0, reported = 0, program = 0;
    double sampleRate = 48000;
};
} // namespace kaltest
