/*
    Swap - handing a whole new object from the message thread to the audio
    thread without a lock or an allocation on the audio side.

    The message thread `post`s a new object. The audio thread `take`s it at
    the start of a block (if there is one) and the one it replaces goes into
    a small lock-free bin, which the message thread empties (`collect`) on a
    timer. The audio thread never deletes and never waits.
*/

#pragma once

#include "Locks.h"

#include <array>
#include <atomic>
#include <memory>

namespace kal
{

template <typename T>
class Swap
{
public:
    ~Swap()
    {
        delete pending.exchange (nullptr);
        delete current.load();
        collect();
    }

    // Message thread.
    void post (std::unique_ptr<T> next)
    {
        newest = next.get();
        delete pending.exchange (next.release());
        collect();
    }

    void collect()
    {
        int s1, n1, s2, n2;
        fifo.prepareToRead (fifo.getNumReady(), s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) { delete bin[(size_t) (s1 + i)]; bin[(size_t) (s1 + i)] = nullptr; }
        for (int i = 0; i < n2; ++i) { delete bin[(size_t) (s2 + i)]; bin[(size_t) (s2 + i)] = nullptr; }
        fifo.finishedRead (n1 + n2);
    }

    // Audio thread: the object to use for this block (nullptr until the first post).
    T* take() noexcept
    {
        auto* now = current.load (std::memory_order_relaxed);   // only this thread changes it
        if (pending.load (std::memory_order_relaxed) == nullptr) return now;
        // Room in the bin first, before the new one's taken: with none it stays where it is,
        // where a newer one can still take its place, and is tried again next block (0220).
        int s1 = 0, n1 = 0, s2 = 0, n2 = 0;
        if (now != nullptr)
        {
            fifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 + n2 == 0) return now;
        }
        auto* next = pending.exchange (nullptr);
        if (next == nullptr) return now;
        if (now != nullptr)
        {
            bin[(size_t) (n1 > 0 ? s1 : s2)] = now;
            fifo.finishedWrite (1);
        }
        current.store (next, std::memory_order_release);
        return next;
    }

    // Either thread, read only: what the audio thread used last.
    const T* peek() const noexcept { return current.load (std::memory_order_acquire); }

    // Message thread, read only: the newest posted, taken yet or not. Safe because only the
    // message thread deletes (post and collect), and never the newest.
    const T* latest() const noexcept { return newest; }

private:
    std::atomic<T*> pending { nullptr };
    std::atomic<T*> current { nullptr };
    const T* newest = nullptr;   // the message thread's own note of what it posted last
    kf::AbstractFifo fifo { 64 };
    std::array<T*, 64> bin {};
};

} // namespace kal
