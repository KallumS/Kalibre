/*
    kf's locks and lock-free queue, in place of JUCE's CriticalSection,
    SpinLock, ScopedLock, ScopedTryLock and AbstractFifo (stage 6, decision
    0199, layer 6). docs/framework/locks.md explains them.

    Made as JUCE makes them, so nothing about waiting changes:
    - CriticalSection: the system's own lock, which the thread holding it may
      take again; on the Mac and Linux a thread waiting for it lends its
      priority to the one holding it (as JUCE's: PTHREAD_PRIO_INHERIT), on
      Windows a CRITICAL_SECTION.
    - SpinLock: one number swapped; 20 tries, then yielding between tries.
      Not taken again by the thread holding it.
    - ScopedLock, ScopedUnlock, ScopedTryLock: for any lock with enter,
      tryEnter and exit, Kalibre's or JUCE's (a JUCE plug-in's own lock, until
      it goes): `const kf::ScopedLock sl (lock);`.
    - AbstractFifo: one writer and one reader, no lock; for the audio
      thread (written for Kalibre, decision 0201).

    No JUCE.
*/

#pragma once

#include <algorithm>
#include <atomic>
#include <utility>

#if ! defined (_WIN32)
 #include <pthread.h>
#endif

namespace kf
{

//==============================================================================
template <typename Lock>
class ScopedLock
{
public:
    explicit ScopedLock (const Lock& l) noexcept : lock (l) { lock.enter(); }
    ~ScopedLock() noexcept { lock.exit(); }
private:
    const Lock& lock;
    ScopedLock (const ScopedLock&) = delete;
    ScopedLock& operator= (const ScopedLock&) = delete;
};

template <typename Lock>
class ScopedUnlock
{
public:
    explicit ScopedUnlock (const Lock& l) noexcept : lock (l) { lock.exit(); }
    ~ScopedUnlock() noexcept { lock.enter(); }
private:
    const Lock& lock;
    ScopedUnlock (const ScopedUnlock&) = delete;
    ScopedUnlock& operator= (const ScopedUnlock&) = delete;
};

// A value set for as long as this is there, then put back as it was when set (or to
// the value given), as JUCE's ScopedValueSetter (0199 layer 7, piece 5c).
template <typename ValueType>
class ScopedValueSetter
{
public:
    ScopedValueSetter (ValueType& valueToSet, ValueType newValue) : value (valueToSet), originalValue (valueToSet)
    {
        valueToSet = newValue;
    }
    ScopedValueSetter (ValueType& valueToSet, ValueType newValue, ValueType valueWhenDeleted)
        : value (valueToSet), originalValue (valueWhenDeleted)
    {
        valueToSet = newValue;
    }
    ~ScopedValueSetter() { value = originalValue; }
private:
    ValueType& value;
    const ValueType originalValue;
    ScopedValueSetter (const ScopedValueSetter&) = delete;
    ScopedValueSetter& operator= (const ScopedValueSetter&) = delete;
};

// Takes the lock only if it's free; isLocked says whether it did.
template <typename Lock>
class ScopedTryLock
{
public:
    explicit ScopedTryLock (const Lock& l, bool acquireLockOnInitialisation = true) noexcept
        : lock (l), locked (acquireLockOnInitialisation && lock.tryEnter()) {}
    ~ScopedTryLock() noexcept { if (locked) lock.exit(); }
    bool isLocked() const noexcept { return locked; }
    bool retryLock() noexcept { locked = lock.tryEnter(); return locked; }
private:
    const Lock& lock;
    bool locked;
    ScopedTryLock (const ScopedTryLock&) = delete;
    ScopedTryLock& operator= (const ScopedTryLock&) = delete;
};

//==============================================================================
class CriticalSection
{
public:
    CriticalSection() noexcept;
    ~CriticalSection() noexcept;
    void enter() const noexcept;
    bool tryEnter() const noexcept;
    void exit() const noexcept;

    using ScopedLockType = ScopedLock<CriticalSection>;
    using ScopedUnlockType = ScopedUnlock<CriticalSection>;
    using ScopedTryLockType = ScopedTryLock<CriticalSection>;

private:
   #if defined (_WIN32)
    alignas (8) mutable unsigned char lock[64];   // a CRITICAL_SECTION (40 bytes on 64-bit Windows)
   #else
    mutable pthread_mutex_t lock;
   #endif
    CriticalSection (const CriticalSection&) = delete;
    CriticalSection& operator= (const CriticalSection&) = delete;
};

//==============================================================================
class SpinLock
{
public:
    SpinLock() noexcept = default;
    void enter() const noexcept;
    bool tryEnter() const noexcept { int free = 0; return lock.compare_exchange_strong (free, 1); }
    void exit() const noexcept { lock = 0; }

    using ScopedLockType = ScopedLock<SpinLock>;
    using ScopedUnlockType = ScopedUnlock<SpinLock>;
    using ScopedTryLockType = ScopedTryLock<SpinLock>;

private:
    mutable std::atomic<int> lock { 0 };
    SpinLock (const SpinLock&) = delete;
    SpinLock& operator= (const SpinLock&) = delete;
};

//==============================================================================
// The places in a ring of `size` slots that one writer may fill and one reader
// empty at the same time, without a lock (written for Kalibre, decision 0201).
// It holds no data: the caller keeps its own array of `size` and is told where.
// One slot is always left empty, so a full ring and an empty one look different:
// it holds at most size - 1. A read or write of n comes as up to two pieces, the
// first from where it stands to the ring's end, the second from the start.
class AbstractFifo
{
public:
    explicit AbstractFifo (int capacity) noexcept : slots (capacity) {}

    int getTotalSize() const noexcept { return slots; }
    int getNumReady() const noexcept  { return filled (readAt.load(), writeAt.load()); }
    int getFreeSpace() const noexcept { return slots - 1 - getNumReady(); }

    void reset() noexcept { writeAt = 0; readAt = 0; }
    void setTotalSize (int capacity) noexcept { reset(); slots = capacity; }

    void prepareToWrite (int wanted, int& start1, int& size1, int& start2, int& size2) const noexcept
    {
        const int r = readAt.load(), w = writeAt.load();
        split (w, std::min (wanted, slots - 1 - filled (r, w)), start1, size1, start2, size2);
    }
    void finishedWrite (int count) noexcept { writeAt = wrapped (writeAt.load() + count); }

    void prepareToRead (int wanted, int& start1, int& size1, int& start2, int& size2) const noexcept
    {
        const int r = readAt.load(), w = writeAt.load();
        split (r, std::min (wanted, filled (r, w)), start1, size1, start2, size2);
    }
    void finishedRead (int count) noexcept { readAt = wrapped (readAt.load() + count); }

    // A read or a write as one: where it may go now, and finished (by all of it) when it goes.
    template <bool reading>
    class Scoped
    {
    public:
        Scoped (AbstractFifo& owner, int wanted) noexcept : fifo (&owner)
        {
            if constexpr (reading) owner.prepareToRead (wanted, startIndex1, blockSize1, startIndex2, blockSize2);
            else                   owner.prepareToWrite (wanted, startIndex1, blockSize1, startIndex2, blockSize2);
        }
        Scoped (Scoped&& other) noexcept { takeFrom (other); }
        Scoped& operator= (Scoped&& other) noexcept { takeFrom (other); return *this; }
        ~Scoped() noexcept
        {
            if (fifo == nullptr) return;
            if constexpr (reading) fifo->finishedRead (blockSize1 + blockSize2);
            else                   fifo->finishedWrite (blockSize1 + blockSize2);
        }

        // Each slot of it, in order.
        template <typename Fn> void forEach (Fn&& fn) const
        {
            for (int i = 0; i < blockSize1; ++i) fn (startIndex1 + i);
            for (int i = 0; i < blockSize2; ++i) fn (startIndex2 + i);
        }

        int startIndex1 = 0, blockSize1 = 0, startIndex2 = 0, blockSize2 = 0;

    private:
        void takeFrom (Scoped& other) noexcept
        {
            std::swap (fifo, other.fifo);
            std::swap (startIndex1, other.startIndex1);
            std::swap (blockSize1, other.blockSize1);
            std::swap (startIndex2, other.startIndex2);
            std::swap (blockSize2, other.blockSize2);
        }
        AbstractFifo* fifo = nullptr;
    };
    using ScopedRead = Scoped<true>;
    using ScopedWrite = Scoped<false>;
    ScopedRead read (int wanted) noexcept   { return { *this, wanted }; }
    ScopedWrite write (int wanted) noexcept { return { *this, wanted }; }

private:
    int filled (int r, int w) const noexcept { return w >= r ? w - r : slots - r + w; }
    int wrapped (int at) const noexcept      { return at >= slots ? at - slots : at; }

    // `count` slots from `from`: as far as the ring's end, then on from its start.
    void split (int from, int count, int& start1, int& size1, int& start2, int& size2) const noexcept
    {
        start1 = start2 = size1 = size2 = 0;
        if (count <= 0) return;
        start1 = from;
        size1 = std::min (count, slots - from);
        size2 = count - size1;
    }

    int slots;
    std::atomic<int> readAt { 0 }, writeAt { 0 };
    AbstractFifo (const AbstractFifo&) = delete;
    AbstractFifo& operator= (const AbstractFifo&) = delete;
};

} // namespace kf
