#include "NoteHearing.h"

#include <algorithm>
#include <cmath>
#include <complex>
namespace kal::harmony
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr int lowest = HeardNotes::lowest, perNote = 3, notes = HeardNotes::count;   // E1 to E7
constexpr int bins = (notes + 24) * perNote;   // and two octaves of harmonics over the top
constexpr double aRoot = 0.4;    // the spectrum squeezed, so what's quiet is heard too
constexpr double aHarmonic = 0.56;    // each harmonic to the one before
constexpr double aFloor = 0.7;   // how much of what's all around a pitch is taken off it
constexpr int aRounds = 30;

void transform (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t b = n >> 1; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        std::vector<std::complex<double>> w (len / 2);
        for (size_t i = 0; i < len / 2; ++i) w[i] = std::polar (1.0, -2 * pi * (double) i / (double) len);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * w[k]; a[i + k] = u + v; a[i + k + len / 2] = u - v; }
    }
}
}

HeardNotes hearEachNote (const float* mono, int samples, double rate, const std::function<bool()>& stop)
{
    HeardNotes out;
    if (samples <= 0 || rate <= 0) return out;
    // Down to 12 kHz or so: nothing above 5 kHz helps.
    const int down = std::max (1, (int) (rate / 11000.0));
    const double sr = rate / down;
    std::vector<double> x ((size_t) (samples / down + 1), 0.0);
    if (down == 1) for (int i = 0; i < samples; ++i) x[(size_t) i] = mono[i];
    else
    {
        const int half = down * 8;
        std::vector<double> h ((size_t) (2 * half + 1));
        double t = 0;
        for (int i = -half; i <= half; ++i)
        {
            const double p = 0.85 * i / down, s = i == 0 ? 1.0 : std::sin (pi * p) / (pi * p);
            t += h[(size_t) (i + half)] = s * (0.5 + 0.5 * std::cos (pi * i / (half + 1)));
        }
        for (size_t o = 0; o < x.size(); ++o)
        {
            const long at = (long) o * down;
            double v = 0;
            for (int i = -half; i <= half; ++i) if (at + i >= 0 && at + i < samples) v += h[(size_t) (i + half)] * mono[at + i];
            x[o] = v / t;
        }
    }
    int size = 1024;
    while (size < sr * 0.3) size *= 2;
    const int hop = (int) (sr * 0.1);
    out.hop = hop / sr;
    std::vector<double> window ((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * pi * i / size);

    const int frames = (int) x.size() / hop + 1;
    std::vector<std::vector<double>> spectra ((size_t) frames);
    std::vector<std::complex<double>> a ((size_t) size);
    double tx = 0, ty = 0, loudest = 0;
    for (int f = 0; f < frames; f += 2)   // two at once: one in the real half, one in the other
    {
        if (stop && stop()) return {};
        for (int i = 0; i < size; ++i)
        {
            const long p = (long) f * hop - size / 2 + i, q = p + hop;
            a[(size_t) i] = { p >= 0 && p < (long) x.size() ? x[(size_t) p] * window[(size_t) i] : 0.0, q >= 0 && q < (long) x.size() ? x[(size_t) q] * window[(size_t) i] : 0.0 };
        }
        transform (a);
        for (int two = 0; two < 2 && f + two < frames; ++two)
        {
            auto& s = spectra[(size_t) (f + two)];
            s.resize ((size_t) size / 2);
            for (size_t k = 1; k < (size_t) size / 2; ++k)
            {
                const auto u = a[k], v = std::conj (a[(size_t) size - k]);
                s[k] = std::abs (two == 0 ? 0.5 * (u + v) : 0.5 * (u - v));
                loudest = std::max (loudest, s[k]);
            }
            // The tuning: where the peaks fall between the notes.
            for (size_t k = 2; k + 1 < (size_t) size / 2; ++k)
                if (s[k] > s[k - 1] && s[k] >= s[k + 1])
                {
                    const double l = std::log (s[k - 1] + 1e-12), m = std::log (s[k] + 1e-12), r = std::log (s[k + 1] + 1e-12);
                    const double hz = ((double) k + 0.5 * (l - r) / (l - 2 * m + r)) * sr / size;
                    if (hz < 200 || hz > 2000) continue;
                    const double n = 12 * std::log2 (hz / 440.0), w = s[k];
                    tx += w * std::cos (2 * pi * n);
                    ty += w * std::sin (2 * pi * n);
                }
        }
    }
    out.tuning = std::atan2 (ty, tx) / (2 * pi);
    if (loudest <= 0) { out.frames.resize ((size_t) frames, std::vector<float> ((size_t) notes)); return out; }

    // The spectrum along the keyboard, three places a semitone.
    struct Share { int bin, k; double w; };
    std::vector<Share> map;
    for (int b = 0; b < bins; ++b)
    {
        const auto hz = [&] (double at) { return 440.0 * std::pow (2.0, (lowest + out.tuning + (at - 1) / perNote - 69) / 12.0) * size / sr; };
        const double c = hz (b), l = std::min (hz (b - 1.0), c - 1), r = std::max (hz (b + 1.0), c + 1);
        for (int k = std::max (1, (int) std::ceil (l)); k <= r && k < size / 2; ++k)
            if (const double w = k < c ? (k - l) / (c - l) : (r - k) / (r - c); w > 0) map.push_back ({ b, k, w });
    }
    // Each note as it should look there: its harmonics, each a little wide.
    std::vector<std::vector<std::pair<int, double>>> looks ((size_t) notes);
    for (int n = 0; n < notes; ++n)
        for (int h = 1; h <= 12; ++h)
        {
            const double at = perNote * (n + 12 * std::log2 ((double) h)) + 1;
            for (int b = (int) at - 1; b <= (int) at + 2; ++b)
                if (const double w = 1 - std::abs (b - at) / 1.6; w > 0 && b < bins) looks[(size_t) n].push_back ({ b, w * std::pow (aHarmonic, h - 1) });
        }
    std::vector<double> level ((size_t) bins), clean ((size_t) bins), made ((size_t) bins), note ((size_t) notes);
    out.frames.resize ((size_t) frames);
    for (int f = 0; f < frames; ++f)
    {
        if (stop && stop()) return {};
        std::fill (level.begin(), level.end(), 0.0);
        for (auto& m : map) level[(size_t) m.bin] += m.w * spectra[(size_t) f][(size_t) m.k] / loudest;
        for (auto& v : level) v = v < 1e-4 ? 0 : std::pow (v, aRoot);
        // What's all around taken off: drums, breath, the smear of an attack.
        const int wide = 9 * perNote / 2;
        for (int b = 0; b < bins; ++b)
        {
            double s = 0; int c = 0;
            for (int i = std::max (0, b - wide); i <= std::min (bins - 1, b + wide); ++i) { s += level[(size_t) i]; ++c; }
            clean[(size_t) b] = std::max (0.0, level[(size_t) b] - aFloor * s / c);
        }
        // The notes that, sounding together, look most like it: none below nothing.
        for (int n = 0; n < notes; ++n) { double u = 0; for (auto& [b, w] : looks[(size_t) n]) u += w * clean[(size_t) b]; note[(size_t) n] = u; }
        for (int round = 0; round < aRounds; ++round)
        {
            std::fill (made.begin(), made.end(), 1e-9);
            for (int n = 0; n < notes; ++n) if (note[(size_t) n] > 1e-7) for (auto& [b, w] : looks[(size_t) n]) made[(size_t) b] += w * note[(size_t) n];
            for (int n = 0; n < notes; ++n)
                if (note[(size_t) n] > 1e-7)
                {
                    double up = 0, dn = 1e-12;
                    for (auto& [b, w] : looks[(size_t) n]) { up += w * clean[(size_t) b]; dn += w * made[(size_t) b]; }
                    note[(size_t) n] *= up / dn;
                }
        }
        out.frames[(size_t) f].assign (note.begin(), note.end());
    }
    return out;
}

HeardSound hearNotes (const float* mono, int samples, double rate, const std::function<bool()>& stop)
{
    const auto each = hearEachNote (mono, samples, rate, stop);
    HeardSound out;
    out.hop = each.hop;
    out.tuning = each.tuning;
    out.frames.resize (each.frames.size());
    for (size_t f = 0; f < each.frames.size(); ++f)
        for (int n = 0; n < notes; ++n)
        {
            const int p = lowest + n;
            const double v = each.frames[f][(size_t) n], low = std::clamp ((56.0 - p) / 8.0, 0.0, 1.0), up = std::clamp ((p - 40.0) / 12.0, 0.25, 1.0) * std::clamp ((92.0 - p) / 14.0, 0.0, 1.0);
            out.frames[f].notes[(size_t) (p % 12)] += (float) (v * up);
            out.frames[f].low[(size_t) (p % 12)] += (float) (v * low);
        }
    return out;
}
}
