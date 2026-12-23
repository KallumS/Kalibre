/*
    Resting - whether a plug-in with nothing to play may be left out of a block
    (decision 0202). TimedPlugin asks, on the audio thread, a block at a time.

    Silence is every sample exactly zero, or standing perfectly still at one value too small
    to be anything (below -300 dB): a JSFX's silence is 1e-16, which ysfx adds to every
    sample, and what plays after one is handed that. A resting one hands on the very value
    it stood at, so its samples are the ones it would have given.

    It rests when nothing comes to it (no sound, MIDI, automation, knob, new
    settings, Play, Stop or jump), no note is held, and what it gave has been
    silent for its tail, its delay and ten seconds more. It's played again
    from the very block in which something comes. One that sounds by itself
    (a drum machine, a hiss) never rests.
*/

#pragma once

#include "AudioBuffer.h"
#include "Maths.h"
#include "MidiBuffer.h"
#include "Processor.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace kal
{

class Resting
{
public:
    // Off for all: KALIBRE_RESTING=off, or a test comparing the two.
    static std::atomic<bool>& allowed()
    {
        static std::atomic<bool> on { [] { const char* e = std::getenv ("KALIBRE_RESTING"); return e == nullptr || std::strcmp (e, "off") != 0; }() };
        return on;
    }
    static constexpr double extraSeconds = 10.0;   // for a tail it didn't tell of
    // One still sounding this long after anything came to it plays by itself. An effect, far
    // likelier a long reverb than that, is given a minute.
    void setKind (bool instrument, double rate) { patience.store (instrument ? 0 : (std::int64_t) (50.0 * rate), std::memory_order_relaxed); }

    // Many say their tail never ends to be called for ever (FabFilter's, Kontakt), and are
    // silent all the same: half a minute of it is believed.
    static constexpr double neverEndsSeconds = 30.0;

    // Its tail and delay, as it says them now (any thread).
    void setTail (double seconds, bool neverEnds, int latency, double rate)
    {
        const double tail = neverEnds || ! (seconds < 1.0e6) ? neverEndsSeconds - extraSeconds : kf::largest (0.0, seconds);
        need.store ((std::int64_t) ((tail + extraSeconds) * rate) + latency, std::memory_order_relaxed);
    }

    // Made ready to play, or let go of what it held: awake, and listened to afresh.
    void start() { quietIn = silentOut = 0; resting = false; held = {}; notes = 0; pedals = 0; cameIn = {}; stoodAt = {}; }

    // Before a block: true if it's to be left out of it. `stirred`: a knob, settings, automation,
    // its window open.
    bool rests (const kf::audio::Buffer<float>& audio, int inputs, const kf::midi::Buffer& midi, int n, bool stirred, const kf::audio::PlayHead* head)
    {
        const bool moved = transportMoved (head, n);
        const bool played = ! midi.isEmpty();
        if (played) follow (midi);
        if (stirred || moved || played || notes > 0 || pedals != 0 || ! still (audio, inputs, n, cameIn)) { quietIn = 0; resting = false; }
        return resting && allowed().load (std::memory_order_relaxed);
    }

    // After one it was played in: what it gave. `sleeps`: it said itself it has nothing more (a CLAP).
    void gave (const kf::audio::Buffer<float>& audio, int outputs, const kf::midi::Buffer& midi, int n, bool sleeps)
    {
        const auto wanted = need.load (std::memory_order_relaxed);
        const bool quiet = midi.isEmpty() && still (audio, outputs, n, stoodAt);
        const float most = quiet ? 0.0f : midi.isEmpty() ? loudest (audio, outputs, n) : 1.0f;
        silentOut = quiet ? silentOut + n : 0;
        quietIn += n;
        if (most > 1.0e-6f && quietIn - patience.load (std::memory_order_relaxed) > wanted) playsItself = true;
        resting = ! playsItself && (kf::smallest (quietIn, silentOut) >= wanted || (sleeps && silentOut > 0 && quietIn > n));
    }

    // What a resting one gives: the value it stood still at.
    void handOn (kf::audio::Buffer<float>& audio, int outputs, int n) const
    {
        audio.clear();
        for (int c = 0; c < kf::smallest (outputs, audio.getNumChannels(), mostStill); ++c)
            if (stoodAt[(size_t) c] != 0.0f) std::fill_n (audio.getWritePointer (c), n, stoodAt[(size_t) c]);
    }

    bool isResting() const noexcept { return resting; }

private:
    std::atomic<std::int64_t> need { std::numeric_limits<std::int64_t>::max() }, patience { 0 };
    std::int64_t quietIn = 0, silentOut = 0;   // samples since something came to it, and since it was heard
    bool resting = false, playsItself = false;

    // The notes it holds, and the pedals down, by channel.
    std::array<std::array<std::uint64_t, 2>, 16> held {};
    int notes = 0;
    std::uint32_t pedals = 0;
    void letGo (int channel) { for (auto& half : held[(size_t) channel]) { notes -= std::popcount (half); half = 0; } }
    void follow (const kf::midi::Buffer& midi)
    {
        for (const auto m : midi)
        {
            if (m.numBytes < 3) continue;
            const int kind = m.data[0] & 0xf0, ch = m.data[0] & 0x0f, a = m.data[1] & 0x7f, b = m.data[2] & 0x7f;
            if (kind == 0x90 || kind == 0x80)
            {
                auto& half = held[(size_t) ch][(size_t) (a >> 6)];
                const std::uint64_t bit = 1ull << (a & 63);
                const bool was = (half & bit) != 0, now = kind == 0x90 && b > 0;
                if (now != was) { half ^= bit; notes += now ? 1 : -1; }
            }
            else if (kind == 0xb0 && (a == 64 || a == 66)) { const std::uint32_t bit = 1u << (ch + (a == 66 ? 16 : 0)); pedals = b >= 64 ? pedals | bit : pedals & ~bit; }
            else if (kind == 0xb0 && (a == 120 || a >= 123)) letGo (ch);
            else if (kind == 0xb0 && a == 121) pedals &= ~(0x10001u << ch);
        }
    }

    // Play, Stop or a jump; not a loop coming round to its start.
    bool wasPlaying = false;
    std::int64_t expected = 0;
    bool transportMoved (const kf::audio::PlayHead* head, int n)
    {
        if (head == nullptr) return false;
        const auto at = head->getPosition();
        if (! at) return false;
        const auto now = at->samples.value_or (0);
        const bool changed = at->playing != wasPlaying;
        const bool jumped = std::abs (now - expected) > 2;
        const bool round = jumped && at->playing && at->looping && at->loop && at->ppq && *at->ppq >= at->loop->ppqStart && *at->ppq < at->loop->ppqStart + 1.0;
        wasPlaying = at->playing;
        expected = now + (at->playing ? n : 0);
        return changed || (jumped && ! round);
    }

    static float loudest (const kf::audio::Buffer<float>& b, int channels, int n)
    {
        float most = 0;
        for (int c = 0; c < kf::smallest (channels, b.getNumChannels()); ++c)
        {
            const auto* x = b.getReadPointer (c);
            for (int i = 0; i < n; ++i) if (! (std::fabs (x[i]) <= most)) most = x[i] == x[i] ? std::fabs (x[i]) : 1.0f;   // not a number: heard
            if (most > 1.0e-6f) break;
        }
        return most;
    }

    // Every channel at one value, next to nothing, and the same one as the block before.
    static constexpr float nextToNothing = 1.0e-15f;
    static constexpr int mostStill = 64;   // channels that may stand at something other than zero
    using Values = std::array<float, (size_t) mostStill>;
    Values cameIn {}, stoodAt {};
    static bool still (const kf::audio::Buffer<float>& b, int channels, int n, Values& was)
    {
        bool same = true;
        for (int c = 0; n > 0 && c < kf::smallest (channels, b.getNumChannels()); ++c)
        {
            const auto* x = b.getReadPointer (c);
            const float v = x[0];
            if (! (std::fabs (v) <= (c < mostStill ? nextToNothing : 0.0f))) return false;
            for (int i = 1; i < n; ++i) if (x[i] != v) return false;
            if (c < mostStill && was[(size_t) c] != v) { was[(size_t) c] = v; same = false; }
        }
        return same;
    }
};

} // namespace kal
