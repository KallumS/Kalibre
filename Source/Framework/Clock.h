/*
    kf::time and kf::Time - the clocks and the date, in place of JUCE's Time
    (stage 6, decision 0199, layer 6). docs/framework/clock.md explains them.

    The clocks read what JUCE's read on each system, so a time taken by
    either can be compared with the other while both are in Kalibre: the Mac's
    mach_absolute_time, Linux's monotonic clock, Windows' performance counter
    (and its multimedia timer for the millisecond counter, at 1 ms, as JUCE
    sets it). The date is the system's local time, written as JUCE wrote it:
    `toString`'s "14 Dec 2026 3:05:07pm", `formatted`'s strftime words,
    `toISO8601`'s offset.

    No JUCE. The clocks are safe on the audio thread (no allocation, no lock);
    the date's words are not (they make a string).
*/

#pragma once

#include "Text.h"

#include <cstdint>

namespace kf
{
namespace time
{
std::uint32_t msCounter() noexcept;        // JUCE's getMillisecondCounter: since the computer started
double msCounterHiRes() noexcept;          // getMillisecondCounterHiRes, the same clock to a fraction
std::int64_t ticks() noexcept;             // getHighResolutionTicks
std::int64_t ticksPerSecond() noexcept;    // getHighResolutionTicksPerSecond
double ticksToSeconds (std::int64_t) noexcept;
std::int64_t secondsToTicks (double) noexcept;
std::int64_t nowMs() noexcept;             // currentTimeMillis: since 1 January 1970, UTC
} // namespace time

// A moment, in milliseconds since 1 January 1970 (JUCE's Time).
class Time
{
public:
    Time() noexcept = default;
    explicit Time (std::int64_t ms) noexcept : millis (ms) {}
    // A date and time (month 0 to 11), in the computer's own time zone or UTC, as JUCE's
    // Time made one: the C library's mktime, which puts a day or hour out of range right.
    Time (int year, int month, int day, int hours, int minutes, int seconds = 0, int milliseconds = 0,
          bool useLocalTime = true) noexcept;
    static Time now() noexcept { return Time (time::nowMs()); }

    std::int64_t toMilliseconds() const noexcept { return millis; }

    // In the computer's own time zone.
    int getYear() const noexcept;
    int getMonth() const noexcept;            // 0 to 11
    int getDayOfMonth() const noexcept;       // 1 to 31
    int getDayOfWeek() const noexcept;        // 0 is Sunday
    int getHours() const noexcept;
    int getMinutes() const noexcept;
    int getSeconds() const noexcept;
    int getMilliseconds() const noexcept;
    int getHoursInAmPmFormat() const noexcept;
    bool isAfternoon() const noexcept { return getHours() >= 12; }
    int getUTCOffsetSeconds() const noexcept;
    String getUTCOffsetString (bool includeColon) const;   // "+01:00", or "Z" at UTC

    String toString (bool includeDate, bool includeTime, bool includeSeconds = true, bool use24HourClock = false) const;
    String formatted (const String& format) const;   // strftime's
    String toISO8601 (bool includeDividers) const;
    String getMonthName (bool threeLetters) const;
    static String getMonthName (int month, bool threeLetters);

    Time& operator+= (std::int64_t ms) noexcept { millis += ms; return *this; }
    Time& operator-= (std::int64_t ms) noexcept { millis -= ms; return *this; }
    friend std::int64_t operator- (Time a, Time b) noexcept { return a.millis - b.millis; }   // milliseconds
    friend bool operator== (Time a, Time b) noexcept { return a.millis == b.millis; }
    friend bool operator!= (Time a, Time b) noexcept { return a.millis != b.millis; }
    friend bool operator< (Time a, Time b) noexcept { return a.millis < b.millis; }
    friend bool operator> (Time a, Time b) noexcept { return a.millis > b.millis; }
    friend bool operator<= (Time a, Time b) noexcept { return a.millis <= b.millis; }
    friend bool operator>= (Time a, Time b) noexcept { return a.millis >= b.millis; }

private:
    std::int64_t millis = 0;
};

} // namespace kf
