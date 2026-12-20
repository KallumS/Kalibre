// How much stack the thread the tests run on has (0199 layer 7, piece 9): Build 911's
// Windows ran out at the 1 MB Windows gives a program, where the Mac and Linux give 8 MB.
#include <cstddef>

#if defined (_WIN32)
 #include <windows.h>
#else
 #include <pthread.h>
 #include <sys/resource.h>
#endif

namespace kal::testing
{
std::size_t mainThreadStack()
{
   #if defined (_WIN32)
    ULONG_PTR low = 0, high = 0;
    GetCurrentThreadStackLimits (&low, &high);   // what the program reserved (the linker's /STACK)
    return (std::size_t) (high - low);
   #elif defined (__APPLE__)
    return pthread_get_stacksize_np (pthread_self());
   #else
    rlimit limit {};   // the main thread's stack grows to the limit
    if (getrlimit (RLIMIT_STACK, &limit) != 0) return 0;
    return limit.rlim_cur == RLIM_INFINITY ? (std::size_t) -1 : (std::size_t) limit.rlim_cur;
   #endif
}
} // namespace kal::testing
