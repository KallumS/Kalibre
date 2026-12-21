// One time zone for the tests whose answers rest on the computer's own time (0199 layer 7,
// piece 8: zips' dates, the clock's days and hours), so the answers kept are every
// computer's. Moved here from TestOwnStreams.cpp.
#pragma once

#include "BuiltFor.h"

#include <cstdlib>
#include <ctime>
#include <string>

namespace
{
// One time zone for the tests whose answers rest on the computer's own time (a zip's
// dates): London's rules, summer time and all, whatever this computer's (CI's are UTC).
// Windows' C library reads only "GMT0BST" of it, with its own rule for the summer: its
// answers are its own file.
struct OneZone
{
    std::string before;
    bool had = false;
    OneZone()
    {
        if (const char* z = std::getenv ("TZ")) { before = z; had = true; }
        set ("GMT0BST,M3.5.0/1,M10.5.0");
    }
    ~OneZone()
    {
        if (had) set (before.c_str());
        else
        {
           #if KF_WINDOWS
            _putenv_s ("TZ", "");
            _tzset();
           #else
            unsetenv ("TZ");
            tzset();
           #endif
        }
    }
    static void set (const char* z)
    {
       #if KF_WINDOWS
        _putenv_s ("TZ", z);
        _tzset();
       #else
        setenv ("TZ", z, 1);
        tzset();
       #endif
    }
};

} // namespace
