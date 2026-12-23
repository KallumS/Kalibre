/*
    SongClock - where the song is in a block: what every part of the graph reads its time from.

    The engine makes one at the start of each block (Engine::audioDeviceIOCallback); a track
    played ahead of it (decision 0204, AheadTrack) makes its own by the same rules, so what
    it plays is what it would have played in that block.
*/

#pragma once

#include "Processor.h"
#include "TempoMap.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace kal
{

struct SongLoop { bool on = false; double start = 0, end = 0; };   // seconds

// What every node needs to know about time, written at the start of each block by whoever plays
// it, read by the nodes in that block.
struct Clock
{
    bool playing = false;
    bool recording = false;
    double start = 0;          // seconds at the block's first sample
    int samples = 0;
    int wrapAt = -1;           // the loop wraps at this sample, or -1
    double wrapTo = 0;         // to this many seconds
    bool jumped = false;       // the position moved by itself (a locate): stop held notes
    bool ahead = false;        // a track's own, played by AheadTrack: its fader's lanes are played apart (0204)
    int step = 0;              // played ahead: the blocks it's as long as several of, each placed as it would be alone
    double rate = 48000;
    double ppq = 0;            // quarter notes at the block's start
    double bpm = 120;
    double ringsFrom = -1;     // an export's tail: where the song ended, everything only ringing on from there (0221); -1 otherwise
    double recordFrom = -1.0e9; // nothing before this is recorded: a count-in's clicks (decision 0133)

    // The clock of the part this thread is playing, when that isn't the block's (0204).
    static inline thread_local const Clock* here = nullptr;

    double secondsAt (int sample) const
    {
        if (wrapAt >= 0 && sample >= wrapAt) return wrapTo + (sample - wrapAt) / rate;
        return start + sample / rate;
    }

    // Playing on from `start` for `samples`: where the loop wraps, if it does, and the seconds
    // the next block starts at.
    double carryOn (const SongLoop& loop)
    {
        wrapAt = -1;
        double next = start + samples / rate;
        // On the first sample at or after the loop's end (0096). Rounded down, a pass
        // of a one-second loop came out a sample short now and then; and a loop ending
        // on a block's last sample wrapped one early. Ending just after this block, it
        // wraps on the next block's first sample.
        if (loop.on && loop.end > loop.start && start < loop.end + 0.5 / rate && next > loop.end)
        {
            const int w = std::max (0, (int) std::ceil ((loop.end - start) * rate - 1.0e-6));
            if (w < samples)
            {
                wrapAt = w;
                wrapTo = loop.start;
                next = loop.start + (samples - w) / rate;
            }
        }
        return next;
    }

    // The same, a block (`step`) at a time, to the bit as so many blocks would go: rounding and
    // all. Cut short before a second wrap, as a clock has room for one.
    double carryOnBySteps (const SongLoop& loop)
    {
        Clock one = *this;
        one.samples = step;
        int wrapped = -1, done = 0;
        while (done < samples)
        {
            const double to = one.carryOn (loop);
            if (one.wrapAt >= 0)
            {
                if (wrapped >= 0) break;
                wrapped = done + one.wrapAt;
                wrapTo = one.wrapTo;
            }
            one.start = to;
            done += step;
        }
        samples = done;
        wrapAt = wrapped;
        return one.start;
    }

    // Each stretch the song goes straight through in `n` samples, in order: (at, length, from, to,
    // whether the loop has just wrapped), `from` and `to` in seconds. One, or two where it wraps;
    // played ahead (`step`), so for each block.
    template <typename Stretch> void eachStretch (int n, Stretch stretch) const
    {
        double from = start;
        for (int at = 0, each = step > 0 ? step : n; at < n; at += each)
        {
            const int length = std::min (each, n - at), wrap = wrapAt - at;
            if (wrapAt < at || wrap >= length)
            {
                stretch (at, length, from, from + length / rate, false);
                from += length / rate;
                continue;
            }
            stretch (at, wrap, from, from + wrap / rate, false);
            from = wrapTo;
            stretch (wrapAt, length - wrap, from, from + (length - wrap) / rate, true);
            from += (length - wrap) / rate;
        }
    }

    // Its beats and tempo, and all of it told to plug-ins (`info`). Gives the ticks at its start.
    double tellMusic (const TempoMap& map, const SongLoop& loop, kf::audio::Position& info)
    {
        const double ticks = map.ticksAt (start);
        ppq = ticks / PPQ;
        bpm = map.bpmAt ((Tick) ticks);
        const auto& m = map.meterAt ((Tick) ticks);
        info.bpm = bpm;
        info.metre = kf::audio::Position::Metre { m.numerator, m.denominator };
        info.ppq = ppq;
        const int bar = map.barAt ((Tick) ticks);
        info.barStartPpq = (double) map.barStart (bar) / PPQ;
        info.barCount = bar;
        info.seconds = start;
        info.samples = (std::int64_t) (start * rate);
        info.playing = playing;
        info.recording = recording && playing;
        info.looping = loop.on;
        info.loop = kf::audio::Position::Loop { map.ticksAt (loop.start) / PPQ, map.ticksAt (loop.end) / PPQ };
        return ticks;
    }
};

} // namespace kal
