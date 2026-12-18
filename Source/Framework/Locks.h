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
    - AbstractFifo: JUCE's index sums, one writer and one reader, no lock;
      for the audio thread.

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
// Where one writer may write and one reader read in a ring of `size` places
// (one always left empty), as JUCE's AbstractFifo sums it. Holds no data.
class AbstractFifo
{
public:
    explicit AbstractFifo (int capacity) noexcept : bufferSize (capacity) {}

    int getTotalSize() const noexcept { return bufferSize; }
    int getFreeSpace() const noexcept { return bufferSize - getNumReady() - 1; }
    int getNumReady() const noexcept
    {
        const int vs = validStart.load(), ve = validEnd.load();
        return ve >= vs ? (ve - vs) : (bufferSize - (vs - ve));
    }
    void reset() noexcept { validEnd = 0; validStart = 0; }
    void setTotalSize (int newSize) noexcept { reset(); bufferSize = newSize; }

    void prepareToWrite (int numToWrite, int& startIndex1, int& blockSize1, int& startIndex2, int& blockSize2) const noexcept
    {
        const int vs = validStart.load(), ve = validEnd.load();
        const int freeSpace = ve >= vs ? (bufferSize - (ve - vs)) : (vs - ve);
        numToWrite = std::min (numToWrite, freeSpace - 1);
        if (numToWrite <= 0) { startIndex1 = 0; startIndex2 = 0; blockSize1 = 0; blockSize2 = 0; return; }
        startIndex1 = ve;
        startIndex2 = 0;
        blockSize1 = std::min (bufferSize - ve, numToWrite);
        numToWrite -= blockSize1;
        blockSize2 = numToWrite <= 0 ? 0 : std::min (numToWrite, vs);
    }

    void finishedWrite (int numWritten) noexcept
    {
        int newEnd = validEnd.load() + numWritten;
        if (newEnd >= bufferSize) newEnd -= bufferSize;
        validEnd = newEnd;
    }

    void prepareToRead (int numWanted, int& startIndex1, int& blockSize1, int& startIndex2, int& blockSize2) const noexcept
    {
        const int vs = validStart.load(), ve = validEnd.load();
        const int numReady = ve >= vs ? (ve - vs) : (bufferSize - (vs - ve));
        numWanted = std::min (numWanted, numReady);
        if (numWanted <= 0) { startIndex1 = 0; startIndex2 = 0; blockSize1 = 0; blockSize2 = 0; return; }
        startIndex1 = vs;
        startIndex2 = 0;
        blockSize1 = std::min (bufferSize - vs, numWanted);
        numWanted -= blockSize1;
        blockSize2 = numWanted <= 0 ? 0 : std::min (numWanted, ve);
    }

    void finishedRead (int numRead) noexcept
    {
        int newStart = validStart.load() + numRead;
        if (newStart >= bufferSize) newStart -= bufferSize;
        validStart = newStart;
    }

    // A read or write as one: its places now, finished when it goes.
    template <bool reading>
    class Scoped
    {
    public:
        Scoped (AbstractFifo& f, int num) noexcept : fifo (&f)
        {
            if constexpr (reading) fifo->prepareToRead (num, startIndex1, blockSize1, startIndex2, blockSize2);
            else fifo->prepareToWrite (num, startIndex1, blockSize1, startIndex2, blockSize2);
        }
        Scoped (Scoped&& other) noexcept { swap (other); }
        Scoped& operator= (Scoped&& other) noexcept { swap (other); return *this; }
        ~Scoped() noexcept
        {
            if (fifo == nullptr) return;
            if constexpr (reading) fifo->finishedRead (blockSize1 + blockSize2);
            else fifo->finishedWrite (blockSize1 + blockSize2);
        }
        template <typename Fn> void forEach (Fn&& fn) const
        {
            for (int i = startIndex1, e = startIndex1 + blockSize1; i != e; ++i) fn (i);
            for (int i = startIndex2, e = startIndex2 + blockSize2; i != e; ++i) fn (i);
        }
        int startIndex1 = 0, blockSize1 = 0, startIndex2 = 0, blockSize2 = 0;
    private:
        void swap (Scoped& o) noexcept
        {
            std::swap (o.fifo, fifo);
            std::swap (o.startIndex1, startIndex1); std::swap (o.blockSize1, blockSize1);
            std::swap (o.startIndex2, startIndex2); std::swap (o.blockSize2, blockSize2);
        }
        AbstractFifo* fifo = nullptr;
    };
    using ScopedRead = Scoped<true>;
    using ScopedWrite = Scoped<false>;
    ScopedRead read (int numToRead) noexcept { return { *this, numToRead }; }
    ScopedWrite write (int numToWrite) noexcept { return { *this, numToWrite }; }

private:
    int bufferSize;
    std::atomic<int> validStart { 0 }, validEnd { 0 };
    AbstractFifo (const AbstractFifo&) = delete;
    AbstractFifo& operator= (const AbstractFifo&) = delete;
};

} // namespace kf
