#include "Surround.h"

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace kal::surround
{

int channels (SurroundFormat f)
{
    switch (f)
    {
        case SurroundFormat::Stereo:     return 2;
        case SurroundFormat::Quad:       return 4;
        case SurroundFormat::Surround51: return 6;
        case SurroundFormat::Surround71: return 8;
    }
    return 2;
}

const char* name (SurroundFormat f)
{
    switch (f)
    {
        case SurroundFormat::Stereo:     return "Stereo";
        case SurroundFormat::Quad:       return "Quad";
        case SurroundFormat::Surround51: return "5.1";
        case SurroundFormat::Surround71: return "7.1";
    }
    return "Stereo";
}

namespace
{
struct Speaker { int channel; double degrees; };
// Kept in place: the audio thread asks for it, and doesn't allocate (0228).
struct Ring
{
    std::array<Speaker, 7> all {};
    size_t count = 0;
    Ring() = default;
    Ring (std::initializer_list<Speaker> from) { for (const auto& s : from) all[count++] = s; }
    size_t size() const { return count; }
    const Speaker& operator[] (size_t i) const { return all[i]; }
    Speaker* begin() { return all.data(); }
    Speaker* end() { return all.data() + count; }
};

// Directions: 0 straight ahead, positive to the right.
Ring ring (SurroundFormat f)
{
    switch (f)
    {
        case SurroundFormat::Stereo:     return { { 0, -30 }, { 1, 30 } };
        case SurroundFormat::Quad:       return { { 0, -45 }, { 1, 45 }, { 3, 135 }, { 2, -135 } };
        case SurroundFormat::Surround51: return { { 0, -30 }, { 2, 0 }, { 1, 30 }, { 5, 110 }, { 4, -110 } };
        case SurroundFormat::Surround71: return { { 0, -30 }, { 2, 0 }, { 1, 30 }, { 7, 90 }, { 5, 150 }, { 4, -150 }, { 6, -90 } };
    }
    return {};
}

double wrap (double d)
{
    while (d < 0) d += 360.0;
    while (d >= 360.0) d -= 360.0;
    return d;
}

// The direction of (pan, frontBack): 0 ahead, 90 right, 180 behind. The corners of the two
// controls are 45 degrees off ahead and behind; the speakers there may be nearer or further, so
// what's between a corner and its speaker is that speaker, and the rest of the way is shared out.
double directionOf (SurroundFormat f, double pan, double frontBack)
{
    const double raw = std::atan2 (std::clamp (pan, -1.0, 1.0), std::clamp (frontBack, -1.0, 1.0)) * 180.0 / 3.141592653589793;
    const double front = f == SurroundFormat::Quad ? 45.0 : 30.0, back = f == SurroundFormat::Quad ? 135.0 : f == SurroundFormat::Surround51 ? 110.0 : 150.0;
    double a = std::abs (raw);
    if (a <= 90.0) { if (a > front) a = a <= 45.0 ? front : front + (a - 45.0) * (90.0 - front) / 45.0; }
    else if (back < 135.0) { if (a > back) a = a <= 135.0 ? back : back + (a - 135.0) * (180.0 - back) / 45.0; }
    else if (a < back) a = a >= 135.0 ? back : 90.0 + (a - 90.0) * (back - 90.0) / 45.0;
    return raw < 0 ? -a : a;
}

std::array<float, 8> towards (SurroundFormat, double degrees);
} // namespace

std::array<float, 8> gains (SurroundFormat f, double pan, double frontBack)
{
    std::array<float, 8> g {};
    if (f == SurroundFormat::Stereo)
    {
        // The stereo pan law (-3 dB in the middle), as the fader has always done.
        const double angle = (std::clamp (pan, -1.0, 1.0) + 1.0) * 3.141592653589793 * 0.25;
        g[0] = (float) (std::cos (angle) * std::sqrt (2.0));
        g[1] = (float) (std::sin (angle) * std::sqrt (2.0));
        return g;
    }
    return towards (f, directionOf (f, pan, frontBack));
}

Sides sides (SurroundFormat f, double pan, double frontBack)
{
    const double direction = directionOf (f, pan, frontBack), apart = f == SurroundFormat::Quad ? 45.0 : 30.0;
    // Behind, the left is further round: it stays on the listener's left.
    const double turn = std::abs (direction) > 90.0 ? -apart : apart;
    return { towards (f, direction - turn), towards (f, direction + turn) };
}

std::array<double, 8> loudnessWeights (SurroundFormat f)
{
    std::array<double, 8> w {};
    for (const auto& s : ring (f)) w[(size_t) s.channel] = std::abs (s.degrees) >= 60.0 && std::abs (s.degrees) <= 120.0 ? 1.41 : 1.0;
    return w;
}

Fold foldDown (SurroundFormat f)
{
    Fold fold;
    for (const auto& s : ring (f))
    {
        const double by = std::abs (s.degrees) > 1.0 && std::abs (s.degrees) <= 45.0 ? 1.0 : std::sqrt (0.5);
        if (s.degrees < 1.0) fold.left[(size_t) s.channel] = by;
        if (s.degrees > -1.0) fold.right[(size_t) s.channel] = by;
    }
    return fold;
}

namespace
{
std::array<float, 8> towards (SurroundFormat f, double degrees)
{
    std::array<float, 8> g {};
    const double direction = wrap (degrees);
    auto speakers = ring (f);
    // The two either side of it, going round the ring in order.
    std::sort (speakers.begin(), speakers.end(), [] (const Speaker& a, const Speaker& b) { return wrap (a.degrees) < wrap (b.degrees); });
    for (size_t i = 0; i < speakers.size(); ++i)
    {
        const auto& a = speakers[i];
        const auto& b = speakers[(i + 1) % speakers.size()];
        const double from = wrap (a.degrees);
        double span = wrap (b.degrees) - from;
        if (span <= 0) span += 360.0;
        const double into = wrap (direction - from);
        if (into > span) continue;
        const double t = into / span * 3.141592653589793 * 0.5;
        g[(size_t) a.channel] = (float) std::cos (t);
        g[(size_t) b.channel] = (float) std::sin (t);
        break;
    }
    return g;
}
} // namespace

} // namespace kal::surround
