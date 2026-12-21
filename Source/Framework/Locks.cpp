// kf::CriticalSection and kf::SpinLock (Locks.h; docs/framework/locks.md),
// made as JUCE makes its own.

#include "Locks.h"

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <sched.h>
#endif

namespace kf
{
#if defined (_WIN32)
static_assert (sizeof (CRITICAL_SECTION) <= 64, "kf::CriticalSection's room is too small for a CRITICAL_SECTION");

CriticalSection::CriticalSection() noexcept   { InitializeCriticalSection ((CRITICAL_SECTION*) lock); }
CriticalSection::~CriticalSection() noexcept  { DeleteCriticalSection ((CRITICAL_SECTION*) lock); }
void CriticalSection::enter() const noexcept  { EnterCriticalSection ((CRITICAL_SECTION*) lock); }
bool CriticalSection::tryEnter() const noexcept { return TryEnterCriticalSection ((CRITICAL_SECTION*) lock) != FALSE; }
void CriticalSection::exit() const noexcept   { LeaveCriticalSection ((CRITICAL_SECTION*) lock); }
#else
CriticalSection::CriticalSection() noexcept
{
    pthread_mutexattr_t atts;
    pthread_mutexattr_init (&atts);
    pthread_mutexattr_settype (&atts, PTHREAD_MUTEX_RECURSIVE);
   #if ! defined (__ANDROID__)
    pthread_mutexattr_setprotocol (&atts, PTHREAD_PRIO_INHERIT);   // a waiter lends its priority, as JUCE's
   #endif
    pthread_mutex_init (&lock, &atts);
    pthread_mutexattr_destroy (&atts);
}

CriticalSection::~CriticalSection() noexcept  { pthread_mutex_destroy (&lock); }
void CriticalSection::enter() const noexcept  { pthread_mutex_lock (&lock); }
bool CriticalSection::tryEnter() const noexcept { return pthread_mutex_trylock (&lock) == 0; }
void CriticalSection::exit() const noexcept   { pthread_mutex_unlock (&lock); }
#endif

void SpinLock::enter() const noexcept
{
    if (tryEnter()) return;
    for (int i = 20; --i >= 0;)
        if (tryEnter()) return;
    while (! tryEnter())
    {
       #if defined (_WIN32)
        Sleep (0);   // JUCE's Thread::yield on Windows
       #else
        sched_yield();
       #endif
    }
}
} // namespace kf
