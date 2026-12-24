/*
    AheadTrack - a track's plug-ins played ahead of the block (decision 0204).

    At a low buffer a block is over in a millisecond or two, and every plug-in of every track
    has to be played in it. But only what someone's playing, or watching, needs to answer that
    fast: the rest of the song is known beforehand. So a track nobody's touching has its source
    and its plug-ins played a little ahead, in bigger pieces, by threads with time to spare, and
    its sound kept in a ring. The block takes its samples from there, and only the faders, sends,
    folders and the master are played in it, so those answer at once as ever.

    It's never worse than playing in the block: when the ring is empty the block plays the
    track itself, just as it would have, and the threads get ahead of it again from there, a
    little more each time. When the song goes elsewhere (a jump, a loop changed) what's in the
    ring is dropped, over a couple of milliseconds, and the block plays on from the new place.

    Two sides: the block's (`play`, on the audio thread or a helper) takes from the ring; one
    thread ahead at a time (`workAhead`) adds to it. Whoever plays the plug-ins holds `busy`.
    Nothing here allocates or locks once made.
*/

#pragma once

#include "GraphParts.h"
#include "SongClock.h"

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace kal
{
class TrackSource;

// The song as the engine has it: read by the threads ahead.
struct AheadSong
{
    const Clock* live = nullptr;                                   // the block's (audio thread)
    const std::atomic<bool>* playing = nullptr;
    const std::atomic<bool>* recording = nullptr;
    const std::atomic<bool>* loopOn = nullptr;
    const std::atomic<double>* loopStart = nullptr;
    const std::atomic<double>* loopEnd = nullptr;
    SongLoop loop() const { return { loopOn->load(), loopStart->load(), loopEnd->load() }; }
};

class AheadTrack
{
public:
    static constexpr int leastPiece = 512;    // samples played at a time, once there's time enough
    static constexpr int piecesAhead = 4;     // and how many of those are kept
    static constexpr int mostBlock = 256;     // a longer block has time enough as it is

    // On (the app, the benchmark) or off (tests, unless they ask): before any audio starts.
    static inline std::atomic<bool> allowed { false };
    static void allowUnlessTold();            // on, unless KALIBRE_AHEAD=off
    // The piece for a block this long, a whole number of blocks; 0 when it isn't worth it.
    static int pieceFor (int block)
    {
        if (block <= 0 || block > mostBlock) return 0;
        return (leastPiece + block - 1) / block * block;
    }

    AheadTrack (TrackSource&, const AheadSong&, double rate, int block, std::atomic<bool>& wanted);
    ~AheadTrack();

    // Made by the graph (message thread), before anyone plays it: its parts, in order, the
    // source first; the lines between them; and the channels heard outside, (part, channel).
    std::vector<graph::Part> parts;
    std::vector<graph::Line> lines;
    std::vector<std::pair<int, int>> sounds;
    std::vector<std::int64_t> signature;      // what it was made of: the same, and it's kept
    std::shared_ptr<AheadTrack> previous;     // this track's one before, whose ring is played out first
    std::atomic<int>* midiDropped = nullptr;
    void madeReady();                         // its ring made
    int piece() const { return pieceSize; }

    //==========================================================================
    // The block's side. `n` samples of each of its sounds into `out`.
    void play (const Clock& live, const kf::audio::PlayHead*, int n, float* const* out);
    // It's not to play any more: what's left in its ring for this block into `out` (`count`
    // channels), or false when it's played out and whoever follows it carries on from here.
    bool leave (const Clock& live, int n, float* const* out, int count);
    // The one to be played out before whoever comes after `newest`: the last that played.
    static AheadTrack* lastPlayed (AheadTrack* newest);
    TrackSource& trackSource() const { return source; }

    //==========================================================================
    // The threads ahead. How far ahead it is, in samples; whether there's something to add.
    int ready() const { return (int) (made.load (std::memory_order_acquire) - taken.load (std::memory_order_acquire)); }
    int nextPiece() const;                    // 0: nothing to add now
    bool claim() { return ! busy.load (std::memory_order_relaxed) && ! busy.exchange (true, std::memory_order_acquire); }
    void workAhead();                         // claimed already: one piece added, and let go of
    bool isBusy() const { return busy.load(); }
    bool wouldWait (int n) const { return ready() < n && busy.load (std::memory_order_relaxed); }
    int blockLength() const { return block; }

    // Everything it holds dropped, to start again from the block (nothing playing, and no thread at it).
    void forget (bool linesToo);
    void retire() { stopping = true; finished = true; }
    bool isFinished() const { return finished.load(); }
    bool isLeaving() const { return stopping.load(); }
    bool hasStarted() const { return started.load(); }
    void trim();                              // message thread: the one before, once it's been played out

    std::atomic<int> waits { 0 };             // blocks that had to wait for a thread ahead (tests, the benchmark)

    std::atomic<int> fromRing { 0 };            // and those that found their sound there

private:
    TrackSource& source;
    const AheadSong song;
    const double rate;
    const int block, pieceSize, depth;
    std::atomic<bool>& wanted;

    // Its parts' channels, one after another in one place, as far apart as what's being played
    // is long: a block's stay close together. A buffer each, a piece long, spread hundreds of
    // tracks over so much memory that playing them in the block took a third longer.
    std::vector<float> channels;
    int apart = 0;                            // samples from one channel to the next, now
    void layOut (int each);

    // The ring: `made` samples put in since the start, `taken` of them played.
    kf::audio::Buffer<float> ring;
    std::atomic<std::int64_t> made { 0 }, taken { 0 };
    // Where the song is in it: from sample `from` it's at `seconds`, moving on in real time.
    // One more only where the loop wraps.
    struct Mark { std::int64_t from = 0; double seconds = 0; };
    std::array<Mark, 64> marks {};
    std::atomic<int> marksIn { 0 }, marksOut { 0 };
    Mark at {};                               // the block's side: the one it's in

    // Whoever holds `busy`:
    std::atomic<bool> busy { false };
    std::atomic<bool> playsOn { false };      // the song was playing at `next`
    double next = 0;                          // the seconds after the last sample made
    Clock base;                               // the last block's

    std::atomic<bool> started { false }, stopping { false }, finished { false };
    std::atomic<bool> turned { false };       // the song went elsewhere: the ring's of no use
    bool joined = false;                      // the block's side: done with the one before

    void wait();                              // the block needs it, and a thread's at it
    void let() { busy.store (false, std::memory_order_release); }
    bool fits (const Clock& live, int n);
    void take (float* const* out, int count, int n);
    void playParts (int n, const kf::audio::PlayHead*);
    void playLive (const Clock& live, bool jumped, const kf::audio::PlayHead*, int n, float* const* out);
    void playOn (int n);                      // the song's next `n` samples into the ring
    void pick (int sound, float* to, int n) const;
};

} // namespace kal
