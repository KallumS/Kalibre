// kf::time and kf::Time (Clock.h; docs/framework/clock.md). On each system the clock
// its own programs time themselves by: mach_absolute_time on the Mac, the performance
// counter (and the multimedia timer, at 1 ms) on Windows, CLOCK_MONOTONIC on Linux.

#include "Clock.h"

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <vector>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <mmsystem.h>
 #include <sys/timeb.h>
 #include <cwchar>
#elif defined (__APPLE__)
 #include <mach/mach_time.h>
 #include <sys/time.h>
#else
 #include <sys/time.h>
 #include <time.h>
#endif

namespace kf
{
namespace time
{
#if defined (__APPLE__)
namespace
{
    // The Mac's ticks: numer / denom nanoseconds each (1 / 1 on Intel, 125 / 3 on Apple silicon).
    struct Base
    {
        Base()
        {
            mach_timebase_info_data_t tb;
            (void) mach_timebase_info (&tb);
            numer = tb.numer;
            denom = tb.denom;
            perSecond = (std::int64_t) ((denom * 1'000'000'000) / numer);
            msRatio = (double) numer / (double) (denom * 1'000'000);
        }
        std::uint64_t numer = 1, denom = 1;
        std::int64_t perSecond = 0;
        double msRatio = 0;
    };
    const Base& base() { static const Base b; return b; }

    // Whole nanoseconds, then whole milliseconds: the same as one division by both, rounded down.
    std::uint64_t nanoseconds (std::uint64_t t) noexcept { return t * base().numer / base().denom; }
}

std::uint32_t msCounter() noexcept { return (std::uint32_t) (nanoseconds (mach_absolute_time()) / 1'000'000); }
double msCounterHiRes() noexcept { return (double) mach_absolute_time() * base().msRatio; }
std::int64_t ticks() noexcept { return (std::int64_t) mach_absolute_time(); }
std::int64_t ticksPerSecond() noexcept { return base().perSecond; }

#elif defined (_WIN32)
namespace
{
    // The multimedia timer asked for 1 ms steps (msCounter reads it), the performance counter's rate.
    struct Base
    {
        Base()
        {
            timeBeginPeriod (1);
            LARGE_INTEGER f;
            QueryPerformanceFrequency (&f);
            perSecond = f.QuadPart;
            msPerTick = 1'000.0 / (double) perSecond;
        }
        std::int64_t perSecond = 1;
        double msPerTick = 0;
    };
    const Base& base() { static const Base b; return b; }
    [[maybe_unused]] const Base& startedEarly = base();   // set at start-up, not at the first call
}

std::uint32_t msCounter() noexcept { return (std::uint32_t) timeGetTime(); }
std::int64_t ticks() noexcept { LARGE_INTEGER t; QueryPerformanceCounter (&t); return t.QuadPart; }
double msCounterHiRes() noexcept { return (double) ticks() * base().msPerTick; }
std::int64_t ticksPerSecond() noexcept { return base().perSecond; }

#else
std::int64_t ticks() noexcept
{
    timespec t;
    clock_gettime (CLOCK_MONOTONIC, &t);
    return (t.tv_sec * (std::int64_t) 1'000'000) + (t.tv_nsec / 1'000);
}
std::int64_t ticksPerSecond() noexcept { return 1'000'000; }
std::uint32_t msCounter() noexcept { return (std::uint32_t) (ticks() / 1'000); }
double msCounterHiRes() noexcept { return (double) ticks() * 0.001; }
#endif

double ticksToSeconds (std::int64_t t) noexcept { return (double) t / (double) ticksPerSecond(); }
std::int64_t secondsToTicks (double s) noexcept { return (std::int64_t) (s * (double) ticksPerSecond()); }

std::int64_t nowMs() noexcept
{
   #if defined (_WIN32)
    struct _timeb t;
    _ftime_s (&t);
    return ((std::int64_t) t.time) * 1000 + t.millitm;
   #else
    struct timeval tv;
    gettimeofday (&tv, nullptr);
    return ((std::int64_t) tv.tv_sec) * 1000 + tv.tv_usec / 1000;
   #endif
}
} // namespace time

//==============================================================================
namespace
{
    std::tm local (std::int64_t millis) noexcept
    {
        std::tm result {};
       #if defined (_WIN32)
        __time64_t secs = millis / 1000;
        if (_localtime64_s (&result, &secs) != 0) result = {};
       #else
        auto secs = (time_t) (millis / 1000);
        if (localtime_r (&secs, &result) == nullptr) result = {};
       #endif
        return result;
    }

    // Whole seconds or milliseconds within the next unit up: C++'s remainder, and below 0
    // that less the unit (so never 0 there: -60 seconds give -60, -1 gives -61). Kept so,
    // because the times Kalibre has always given hold it.
    int within (std::int64_t value, int unit) noexcept
    {
        const auto r = value % unit;
        return (int) (value >= 0 ? r : r - unit);
    }

    // UTC by sums of its own (there's no portable mktime for UTC): Gregorian leap years,
    // the days before a month, before a year, and the seconds of a moment.
    bool isLeapYear (int y) noexcept { return (y % 400 == 0) || ((y % 100 != 0) && (y % 4 == 0)); }

    // Days in the year before the first of `month` (0, January, to 11).
    int daysBeforeMonth (int year, int month) noexcept
    {
        static constexpr int lengths[12] { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
        int days = 0;
        for (int m = 0; m < month; ++m) days += lengths[m];
        return days + (month > 1 && isLeapYear (year) ? 1 : 0);
    }

    // Days before 1 January of `year` since 1 January of year 1 (C++'s division, toward 0,
    // for years before it).
    std::int64_t daysBeforeYear (int year) noexcept
    {
        const std::int64_t y = year - 1;
        return y * 365 + y / 4 - y / 100 + y / 400;
    }

    // Days from 1 January 1970 to the first of a month; a month past 11 or below 0 moves the year.
    std::int64_t daysSince1970 (int year, int month) noexcept
    {
        const int years = month >= 0 ? month / 12 : -((11 - month) / 12);
        year += years;
        month -= 12 * years;
        return daysBeforeYear (year) - daysBeforeYear (1970) + daysBeforeMonth (year, month);
    }

    std::int64_t mktimeUtc (const std::tm& t) noexcept
    {
        std::int64_t seconds = (daysSince1970 (t.tm_year + 1900, t.tm_mon) + (t.tm_mday - 1)) * 86400;
        seconds += t.tm_hour * 3600;
        seconds += t.tm_min * 60;
        seconds += t.tm_sec;
        return seconds;
    }

    // strftime's words, wide on Windows (its narrow one speaks the code page).
    String strftimeWords (const String& format, const std::tm& tm)
    {
        if (format.isEmpty()) return {};
       #if defined (_MSC_VER)
        if (tm.tm_year < -1900 || tm.tm_year > 8099) return {};   // Visual Studio's library: 0 to 9999 AD
       #endif
       #if defined (_WIN32)
        const std::string u = format.toStdString();
        std::wstring f ((std::size_t) MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0), L'\0');
        MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), f.data(), (int) f.size());
        for (std::size_t size = 256; size <= 65536; size += 256)
        {
            std::vector<wchar_t> buffer (size);
            if (auto n = std::wcsftime (buffer.data(), size - 1, f.c_str(), &tm); n > 0)
                return String::fromUTF16 (reinterpret_cast<const char16_t*> (buffer.data()), (int) n);
        }
       #else
        for (std::size_t size = 256; size <= 65536; size += 256)
        {
            std::vector<char> buffer (size);
            if (auto n = std::strftime (buffer.data(), size - 1, format.toRawUTF8(), &tm); n > 0)
                return String (buffer.data(), n);
        }
       #endif
        return {};   // given up at 64 KB (a format whose words are empty never fits)
    }

    const char* const shortMonths[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
    const char* const longMonths[] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
}

Time::Time (int year, int month, int day, int hours, int minutes, int seconds, int milliseconds, bool useLocalTime) noexcept
{
    std::tm t {};
    t.tm_year = year - 1900;
    t.tm_mon = month;
    t.tm_mday = day;
    t.tm_hour = hours;
    t.tm_min = minutes;
    t.tm_sec = seconds;
    t.tm_isdst = useLocalTime ? -1 : 0;
    auto copy = t;
    millis = 1000 * (useLocalTime ? (std::int64_t) std::mktime (&copy) : mktimeUtc (t)) + milliseconds;
}

int Time::getYear() const noexcept       { return local (millis).tm_year + 1900; }
int Time::getMonth() const noexcept      { return local (millis).tm_mon; }
int Time::getDayOfMonth() const noexcept { return local (millis).tm_mday; }
int Time::getDayOfWeek() const noexcept  { return local (millis).tm_wday; }
int Time::getHours() const noexcept      { return local (millis).tm_hour; }
int Time::getMinutes() const noexcept    { return local (millis).tm_min; }
int Time::getSeconds() const noexcept    { return within (millis / 1000, 60); }
int Time::getMilliseconds() const noexcept { return within (millis, 1000); }

int Time::getHoursInAmPmFormat() const noexcept
{
    const auto h = getHours();
    if (h == 0) return 12;
    return h <= 12 ? h : h - 12;
}

int Time::getUTCOffsetSeconds() const noexcept
{
    return (int) (mktimeUtc (local (millis)) - (millis / 1000));
}

String Time::getMonthName (int month, bool threeLetters)
{
    month %= 12;
    return threeLetters ? shortMonths[month] : longMonths[month];
}

String Time::getMonthName (bool threeLetters) const { return getMonthName (getMonth(), threeLetters); }

String Time::toString (bool includeDate, bool includeTime, bool includeSeconds, bool use24HourClock) const
{
    String result;

    if (includeDate)
    {
        result << getDayOfMonth() << ' ' << getMonthName (true) << ' ' << getYear();
        if (includeTime) result << ' ';
    }

    if (includeTime)
    {
        const auto mins = getMinutes();
        result << (use24HourClock ? getHours() : getHoursInAmPmFormat()) << (mins < 10 ? ":0" : ":") << mins;

        if (includeSeconds)
        {
            const auto secs = getSeconds();
            result << (secs < 10 ? ":0" : ":") << secs;
        }

        if (! use24HourClock)
            result << (isAfternoon() ? "pm" : "am");
    }

    return result.trimEnd();
}

String Time::formatted (const String& format) const
{
    const auto t = local (millis);
    return strftimeWords (format, t);
}

String Time::toISO8601 (bool dividers) const
{
    char text[64];
    std::snprintf (text, sizeof (text), dividers ? "%04d-%02d-%02dT%02d:%02d:%06.03f" : "%04d%02d%02dT%02d%02d%06.03f",
                   getYear(), getMonth() + 1, getDayOfMonth(), getHours(), getMinutes(),
                   getSeconds() + getMilliseconds() / 1000.0);
    return String (text) + getUTCOffsetString (dividers);
}

String Time::getUTCOffsetString (bool includeColon) const
{
    if (const auto seconds = getUTCOffsetSeconds())
    {
        const auto minutes = seconds / 60;
        char offset[16];
        std::snprintf (offset, sizeof (offset), includeColon ? "%+03d:%02d" : "%+03d%02d", minutes / 60, std::abs (minutes) % 60);
        return offset;
    }
    return "Z";
}

} // namespace kf
