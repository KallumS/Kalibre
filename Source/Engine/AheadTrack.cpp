#include "AheadTrack.h"
#include "Threads.h"
#include "TrackProcessors.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <optional>

namespace kal
{
namespace
{
constexpr int fadeSamples = 128;   // what's dropped goes quiet over this, never cut off

// Where the block is, its loop's wrap on the first sample counted as already wrapped.
double secondsOf (const Clock& c) { return c.wrapAt == 0 ? c.wrapTo : c.start; }

struct OwnHead final : kf::audio::PlayHead
{
    kf::audio::Position info;
    std::optional<kf::audio::Position> getPosition() const override { return info; }
};

struct Here
{
    explicit Here (const Clock& c) : was (Clock::here) { Clock::here = &c; }
    ~Here() { Clock::here = was; }
    const Clock* was;
};
} // namespace

void AheadTrack::allowUnlessTold()
{
    const char* e = std::getenv ("KALIBRE_AHEAD");
    allowed = e == nullptr || std::strcmp (e, "off") != 0;
}

AheadTrack::AheadTrack (TrackSource& s, const AheadSong& a, double r, int b, std::atomic<bool>& w)
    : source (s), song (a), rate (r), block (b), pieceSize (pieceFor (b)), depth (pieceFor (b) * piecesAhead), wanted (w)
{
}

AheadTrack::~AheadTrack()
{
    stopping = true;
    while (busy.load()) kf::Thread::yield();   // never let go of while it's played (message thread)
}

void AheadTrack::madeReady()
{
    ring.setSize (kf::largest (1, (int) sounds.size()), depth);
    ring.clear();
    size_t count = 0;
    for (auto& p : parts) count += (size_t) p.chans;
    channels.assign (count * (size_t) pieceSize, 0.0f);
    layOut (block);
}

void AheadTrack::layOut (int each)
{
    if (apart == each) return;
    apart = each;
    float* next = channels.data();
    for (auto& p : parts)
        for (int ch = 0; ch < p.chans; ++ch, next += each)
        {
            p.ptrs[(size_t) ch] = next;
            p.zeroFor[(size_t) ch] = 0;   // whatever was here is another channel's
        }
}

void AheadTrack::forget (bool linesToo)
{
    taken.store (made.load());
    playsOn = false;
    turned = false;
    marksOut.store (marksIn.load());
    if (linesToo) for (auto& l : lines) l.empty();
}

void AheadTrack::trim()
{
    if (previous != nullptr && started.load() && previous->isFinished() && ! previous->isBusy()) previous.reset();
}

AheadTrack* AheadTrack::lastPlayed (AheadTrack* newest)
{
    auto* g = newest;
    while (g != nullptr && ! g->started.load() && g->previous != nullptr) g = g->previous.get();
    return g != nullptr && g->started.load() && ! g->finished.load() ? g : nullptr;
}

//==============================================================================
// Where the block is in the song against where the ring's next samples are.
bool AheadTrack::fits (const Clock& live, int n)
{
    if (live.jumped) return false;
    if (! live.playing) return true;   // stopped: what's been made is played out, not cut off
    const auto here = taken.load (std::memory_order_relaxed);
    const int last = marksIn.load (std::memory_order_acquire);
    int k = marksOut.load (std::memory_order_relaxed);
    while (k != last && marks[(size_t) k % marks.size()].from <= here) at = marks[(size_t) k++ % marks.size()];
    marksOut.store (k, std::memory_order_release);
    const double half = 0.5 / rate;
    if (std::abs (at.seconds + (double) (here - at.from) / rate - secondsOf (live)) >= half) return false;
    // The loop wraps in this block where it did when it was played, or not at all in either.
    const bool wraps = k != last && marks[(size_t) k % marks.size()].from < here + n;
    if (! wraps) return live.wrapAt <= 0;
    const auto& m = marks[(size_t) k % marks.size()];
    return live.wrapAt == (int) (m.from - here) && std::abs (m.seconds - live.wrapTo) < half;
}

void AheadTrack::take (float* const* out, int count, int n)
{
    const auto from = taken.load (std::memory_order_relaxed);
    const int size = ring.getNumSamples(), first = (int) (from % size), one = kf::smallest (n, size - first);
    for (int s = 0; s < count; ++s)
    {
        if (s >= (int) sounds.size()) { kf::audio::vec::clear (out[s], n); continue; }
        kf::audio::vec::copy (out[s], ring.getReadPointer (s, first), one);
        if (n > one) kf::audio::vec::copy (out[s] + one, ring.getReadPointer (s, 0), n - one);
    }
    taken.store (from + n, std::memory_order_release);
}

void AheadTrack::wait()
{
    if (claim()) return;
    waits.fetch_add (1, std::memory_order_relaxed);
    while (! claim())
    {
       #if defined (__aarch64__) || defined (__arm64__)
        __asm__ __volatile__ ("yield");
       #else
        kf::Thread::yield();
       #endif
    }
}

void AheadTrack::pick (int sound, float* to, int n) const
{
    const auto [part, channel] = sounds[(size_t) sound];
    const auto& p = parts[(size_t) part];
    if (p.quiet[(size_t) channel] != 0) kf::audio::vec::clear (to, n);
    else kf::audio::vec::copy (to, p.ptrs[(size_t) channel], n);
}

void AheadTrack::playParts (int n, const kf::audio::PlayHead* head)
{
    layOut (n <= block ? block : pieceSize);
    for (auto& it : parts)
    {
        graph::gather (it, parts, lines, n);
        it.midi.clear();
        for (int src : it.midiFrom) graph::addWithin (it.midi, it.midiRoom, parts[(size_t) src].midi, midiDropped);
        graph::playDevice (it, n, head);
        graph::listen (it, n);
    }
}

// In the block, as if it were never ahead.
void AheadTrack::playLive (const Clock& live, bool jumped, const kf::audio::PlayHead* head, int n, float* const* out)
{
    base = live;
    base.ahead = true;
    base.jumped = jumped;
    base.step = 0;
    {
        const Here here (base);
        playParts (n, head);
    }
    for (int s = 0; s < (int) sounds.size(); ++s) pick (s, out[s], n);
    // The threads ahead go on from here.
    next = live.wrapAt >= 0 ? live.wrapTo + (n - live.wrapAt) / rate : live.start + n / rate;
    at = { made.load (std::memory_order_relaxed), next };
    marksOut.store (marksIn.load());
    playsOn = live.playing;
    started = true;
}

// The song's next samples, into the ring.
void AheadTrack::playOn (int n)
{
    Clock c = base;
    c.playing = true;
    c.jumped = false;
    c.recording = song.recording->load();
    c.start = next;
    c.samples = n;
    c.step = n % block == 0 ? block : n;
    const auto loop = song.loop();
    const auto from = made.load (std::memory_order_relaxed);
    next = c.carryOnBySteps (loop);
    n = c.samples;
    if (c.wrapAt >= 0)
    {
        const int k = marksIn.load (std::memory_order_relaxed);
        marks[(size_t) k % marks.size()] = { from + c.wrapAt, c.wrapTo };
        marksIn.store (k + 1, std::memory_order_release);
    }
    OwnHead head;
    if (const auto* d = source.data.take()) c.tellMusic (d->tempo, loop, head.info);
    {
        const Here here (c);
        playParts (n, &head);
    }
    const int size = ring.getNumSamples(), first = (int) (from % size), one = kf::smallest (n, size - first);
    for (int s = 0; s < (int) sounds.size(); ++s)
    {
        const auto [part, channel] = sounds[(size_t) s];
        const auto& p = parts[(size_t) part];
        const float* x = p.ptrs[(size_t) channel];
        kf::audio::vec::copy (ring.getWritePointer (s, first), x, one);
        if (n > one) kf::audio::vec::copy (ring.getWritePointer (s, 0), x + one, n - one);
    }
    made.store (from + n, std::memory_order_release);
}

int AheadTrack::nextPiece() const
{
    if (stopping.load (std::memory_order_relaxed) || turned.load (std::memory_order_relaxed)
        || ! playsOn.load (std::memory_order_relaxed) || ! song.playing->load (std::memory_order_relaxed)) return 0;
    // No more than it's ahead by already, so it's done before the block comes to it: a block
    // more, then two, then four, to a whole piece.
    const int have = ready();
    int n = kf::limit (block, pieceSize, have / block * block);
    // Its modulators are worked out a block at a time: kept to that, so they sound as they do in the block.
    if (source.steps.load (std::memory_order_relaxed)) n = block;
    // A loop shorter than the piece: a block at a time, as the block itself wraps once at most.
    if (const auto loop = song.loop(); loop.on && (loop.end - loop.start) * rate < n) n = block;
    if (have + n > depth) return 0;
    if (marksIn.load (std::memory_order_relaxed) - marksOut.load (std::memory_order_acquire) >= (int) marks.size() - 1) return 0;
    return n;
}

void AheadTrack::workAhead()
{
    if (const int n = nextPiece(); n > 0) playOn (n);
    let();
}

//==============================================================================
void AheadTrack::play (const Clock& live, const kf::audio::PlayHead* head, int n, float* const* out)
{
    const int count = (int) sounds.size();
    if (live.playing) source.playMix (live, n);
    if (! joined)
    {
        // This track's one before (its plug-ins changed): its ring first, then on from there.
        if (auto* was = lastPlayed (previous.get()))
        {
            if (was->leave (live, n, out, count)) return;
            for (auto& mine : lines) for (const auto& theirs : was->lines) if (mine.same (theirs)) mine.takeOn (theirs);
        }
        joined = true;
    }
    // Not enough made yet: whoever's at it finishes first (it's the block's own work, begun early).
    bool mine = false;
    if (ready() < n) { wait(); mine = true; }
    int have = ready();
    if (have > 0 && ! fits (live, n)) turned = true;
    if (turned.load (std::memory_order_relaxed))
    {
        // Elsewhere: the ring's sound fades under the new place's. While a thread's still at it,
        // the old goes on: a few milliseconds, never a wait.
        if (! mine && ! claim()) { take (out, count, n); return; }
        have = ready();
        const auto from = taken.load (std::memory_order_relaxed);
        playLive (live, true, head, n, out);
        // What was to come is still in the ring: no one adds to it until this is done.
        const int over = kf::smallest (have, n, fadeSamples), size = ring.getNumSamples();
        for (int s = 0; s < count && over > 0; ++s)
        {
            const float* old = ring.getReadPointer (s, 0);
            for (int i = 0; i < over; ++i)
            {
                const float in = (float) (i + 1) / (float) (over + 1);
                out[s][i] = out[s][i] * in + old[(from + i) % size] * (1.0f - in);
            }
        }
        taken.store (made.load());
        turned = false;
        let();
    }
    else if (have == 0) { playLive (live, live.jumped, head, n, out); let(); }
    else
    {
        if (have < n) playOn (n - have);   // blocks of another length: what's short, made now
        if (mine) let();
        take (out, count, n);
        fromRing.fetch_add (1, std::memory_order_relaxed);
    }
    if (nextPiece() > 0) wanted.store (true, std::memory_order_relaxed);
}

bool AheadTrack::leave (const Clock& live, int n, float* const* out, int count)
{
    stopping = true;
    if (ready() < n || ! fits (live, n))
    {
        wait();
        const int have = ready();
        // Played out, or the song went elsewhere as it was changed.
        if (have == 0 || ! fits (live, n))
        {
            if (have > 0) source.startOver = true;
            taken.store (made.load());
            let();
            finished = true;
            return false;
        }
        if (have < n) playOn (n - have);
        let();
    }
    take (out, count, n);
    return true;
}

} // namespace kal
