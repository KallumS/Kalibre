// The spectrum of two exports beside each other: spectrum "Name" a.wav b.wav [more names and pairs...]
// clang++ -O2 -std=c++20 spectrum.cpp -o spectrum     (FLAC and MP3 first through: afconvert -f WAVE -d LEF32 in out.wav)
//
// Each is averaged over the whole song (Hann windows of 16384, half over each other, both sides' power added), in third-octave
// bands from 20 Hz to 20 kHz. Lined up first to the sample (the best of -4000 to 4000), and to the last hundredth of a dB of loudness, both said.
// For each band: a's level (dB, a full-scale sine 0), how much louder b is, and what's left when b is taken from a, beside a.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

struct Sound { double rate = 0; std::vector<double> l, r; };

static Sound load (const char* path)
{
    std::ifstream in (path, std::ios::binary);
    std::vector<unsigned char> b ((std::istreambuf_iterator<char> (in)), {});
    Sound s;
    const auto u32 = [&] (size_t p) { return (uint32_t) (b[p] | b[p + 1] << 8 | b[p + 2] << 16 | (uint32_t) b[p + 3] << 24); };
    const auto u16 = [&] (size_t p) { return (unsigned) (b[p] | b[p + 1] << 8); };
    int channels = 0, bits = 0; bool whole = true;
    for (size_t p = 12; p + 8 <= b.size();)
    {
        const size_t size = u32 (p + 4), at = p + 8;
        if (! std::memcmp (&b[p], "fmt ", 4))
        {
            unsigned kind = u16 (at); channels = (int) u16 (at + 2); s.rate = u32 (at + 4); bits = (int) u16 (at + 14);
            if (kind == 0xFFFE) kind = u16 (at + 24);
            whole = kind == 1;
        }
        if (! std::memcmp (&b[p], "data", 4) && channels > 0)
        {
            const size_t bytes = (size_t) bits / 8, frames = std::min (size, b.size() - at) / (bytes * (size_t) channels);
            const auto value = [&] (size_t q) -> double
            {
                if (! whole) { if (bits == 64) { double d; std::memcpy (&d, &b[q], 8); return d; } float f; std::memcpy (&f, &b[q], 4); return f; }
                if (bits == 16) return (int16_t) u16 (q) / 32768.0;
                if (bits == 24) return (double) ((int32_t) ((uint32_t) b[q] << 8 | (uint32_t) b[q + 1] << 16 | (uint32_t) b[q + 2] << 24) >> 8) / 8388608.0;
                return (int32_t) u32 (q) / 2147483648.0;
            };
            for (size_t i = 0; i < frames; ++i)
            {
                const size_t q = at + i * bytes * (size_t) channels;
                s.l.push_back (value (q)); s.r.push_back (channels > 1 ? value (q + bytes) : s.l.back());
            }
        }
        p = at + size + (size & 1);
    }
    return s;
}

static void fft (std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (a[i], a[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        std::vector<std::complex<double>> w (len / 2);
        for (size_t k = 0; k < w.size(); ++k) w[k] = std::polar (1.0, -2 * M_PI * (double) k / (double) len);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k) { const auto u = a[i + k], v = a[i + k + len / 2] * w[k]; a[i + k] = u + v; a[i + k + len / 2] = u - v; }
    }
}

constexpr size_t size = 16384;
// Average power in each bin, a full-scale sine reading 1 when its bins are added.
static std::vector<double> power (const std::vector<double>& l, const std::vector<double>& r)
{
    std::vector<double> window (size), sum (size / 2 + 1);
    double energy = 0;
    for (size_t i = 0; i < size; ++i) { window[i] = 0.5 - 0.5 * std::cos (2 * M_PI * (double) i / size); energy += window[i] * window[i]; }
    size_t count = 0;
    for (size_t at = 0; at + size <= l.size(); at += size / 2, ++count)
    {
        std::vector<std::complex<double>> x (size);   // both sides in one: left real, right imaginary
        for (size_t i = 0; i < size; ++i) x[i] = { l[at + i] * window[i], r[at + i] * window[i] };
        fft (x);
        for (size_t k = 1; k < size / 2; ++k) sum[k] += (std::norm (x[k]) + std::norm (x[size - k]));   // |L|^2 + |R|^2, twice over
    }
    for (auto& v : sum) v *= 2.0 / ((double) std::max<size_t> (1, count) * energy * size);
    return sum;
}

static double db (double p) { return p > 1e-30 ? 10 * std::log10 (p) : -300; }

int main (int argc, char** argv)
{
    for (int arg = 1; arg + 2 < argc; arg += 3)
    {
        auto a = load (argv[arg + 1]), b = load (argv[arg + 2]);
        std::printf ("\n%s\n", argv[arg]);
        if (a.l.empty() || b.l.empty() || a.rate != b.rate) { std::printf ("  can't: %zu and %zu frames, %.0f and %.0f Hz\n", a.l.size(), b.l.size(), a.rate, b.rate); continue; }
        // Lined up, on the loudest two seconds.
        const size_t span = (size_t) (2 * a.rate), n0 = std::min (a.l.size(), b.l.size());
        size_t from = 4000; double most = -1;
        for (size_t at = 4000; at + span + 4000 < n0; at += span / 2) { double e = 0; for (size_t i = 0; i < span; ++i) e += a.l[at + i] * a.l[at + i]; if (e > most) { most = e; from = at; } }
        int late = 0; double best = -1e300;
        for (int lag = -4000; lag <= 4000 && most > 0; ++lag)
        {
            double x = 0, e = 1e-20;
            for (size_t i = 0; i < span; i += 3) { const double v = b.l[(size_t) ((long) (from + i) + lag)] + b.r[(size_t) ((long) (from + i) + lag)]; x += (a.l[from + i] + a.r[from + i]) * v; e += v * v; }
            if (x / std::sqrt (e) > best) { best = x / std::sqrt (e); late = lag; }
        }
        const auto shift = [] (Sound& s, int by) { s.l.erase (s.l.begin(), s.l.begin() + by); s.r.erase (s.r.begin(), s.r.begin() + by); };
        if (late > 0) shift (b, late); else if (late < 0) shift (a, -late);
        const size_t n = std::min (a.l.size(), b.l.size());
        for (auto* s : { &a, &b }) { s->l.resize (n); s->r.resize (n); }
        double ea = 0, eb = 0;
        for (size_t i = 0; i < n; ++i) { ea += a.l[i] * a.l[i] + a.r[i] * a.r[i]; eb += b.l[i] * b.l[i] + b.r[i] * b.r[i]; }
        const double gain = std::sqrt (ea / std::max (eb, 1e-30));
        std::vector<double> dl (n), dr (n);
        for (size_t i = 0; i < n; ++i) { b.l[i] *= gain; b.r[i] *= gain; dl[i] = a.l[i] - b.l[i]; dr[i] = a.r[i] - b.r[i]; }
        std::printf ("  b starts %d samples later; brought %+.3f dB to a's loudness\n", late, 20 * std::log10 (gain));
        const auto pa = power (a.l, a.r), pb = power (b.l, b.r), pd = power (dl, dr);
        std::printf ("  %8s %9s %9s %9s\n", "Hz", "a dB", "b-a dB", "left dB");
        double worst = 0, worstAt = 0, allA = 0, allD = 0;
        for (int k = -17; k <= 13; ++k)
        {
            const double centre = 1000 * std::pow (2, k / 3.0), lo = centre * std::pow (2, -1 / 6.0), hi = std::min (centre * std::pow (2, 1 / 6.0), a.rate / 2);
            double sa = 0, sb = 0, sd = 0;
            for (size_t i = 1; i < size / 2; ++i) { const double f = (double) i * a.rate / size; if (f >= lo && f < hi) { sa += pa[i]; sb += pb[i]; sd += pd[i]; } }
            allA += sa; allD += sd;
            const double off = db (sb) - db (sa);
            std::printf ("  %8.0f %9.2f %+9.3f %9.1f\n", centre, db (sa), off, db (sd) - db (sa));
            if (db (sa) > -90 && std::abs (off) > std::abs (worst)) { worst = off; worstAt = centre; }   // where there's something to hear
        }
        std::printf ("  = most apart %+.3f dB, at %.0f Hz; what's left of the whole is %.1f dB beside it\n", worst, worstAt, db (allD) - db (allA));
    }
}
