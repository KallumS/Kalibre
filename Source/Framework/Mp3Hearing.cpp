// How a frame is made:
//  1. each channel split into 32 bands and each band into 18 lines (the filter bank and the MDCT), or
//     into three short blocks of 6 where something starts sharply, so its noise can't be heard before it;
//  2. a model of hearing works out how much noise each part of the spectrum hides: what's loud hides
//     what's near it (a noise more than a tone), and what's too quiet to hear needs nothing;
//  3. each part is rounded as coarsely as its noise may be. All the frame's parts are let further over
//     or kept further under that by the same amount, until it fits: `ease`, in decibels;
//  4. a frame that needs less leaves what's over to those after it (the bit reservoir).
#include "Mp3Hearing.h"
#include "Mp3EncoderTables.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstring>
#include <deque>
#include <vector>

namespace kf::audio
{
namespace
{
namespace t = mp3tables;

constexpr int lines = 576, slots = 18, subbands = 32;
constexpr double pi = 3.14159265358979323846;
enum Block { longBlock = 0, startBlock = 1, shortBlock = 2, stopBlock = 3 };

constexpr int shortBands[3][14] {
    { 0, 4, 8, 12, 16, 22, 30, 40, 52, 66, 84, 106, 136, 192 },    // 44.1 kHz
    { 0, 4, 8, 12, 16, 22, 28, 38, 50, 64, 80, 100, 126, 192 },    // 48
    { 0, 4, 8, 12, 16, 22, 30, 42, 58, 78, 104, 138, 180, 192 },   // 32
};
constexpr int pretab[22] { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 3, 3, 3, 2, 0 };
constexpr int largest = 8191 + 15;
constexpr double middling = 6.0e-6;   // about what a line's noise is, so an ease of 0 is an ordinary one
constexpr double impossible = 1.0e9, finest = -120.0;

// What was chosen by measuring (docs/framework/audio-files.md, "How an MP3 is written").
constexpr double toneUnder = 18.0, noiseUnder = 12.0;   // how far under a tone, and under a noise, what it hides is
constexpr double shortUnder = 14.0;                     // and in a short block, which can't tell them apart
constexpr double sharpBy = 8.0;                         // how much louder a sharp start is than what's before it
constexpr double leastUsed = 0.85, mostLent = 0.6;      // of a frame's own room, and of what's been saved
double dB (double v) { return std::pow (10.0, v / 10.0); }
double bark (double hz) { return 13.0 * std::atan (0.00076 * hz) + 3.5 * std::atan ((hz / 7500.0) * (hz / 7500.0)); }

// A part of a granule's lines rounded alike: a scale factor band, or one of a short block's three.
struct Band { int from = 0, to = 0, sfb = 0, window = 0; };

struct Tables
{
    std::array<double, 512> window {};
    double cosine[subbands][64] {};
    double longCos[slots][36] {}, shortCos[6][12] {};
    double shape[4][36] {}, shortShape[12] {};
    double cs[8] {}, ca[8] {};
    std::vector<double> fourThirds;   // n^(4/3)
    double step[400] {}, stepBack[400] {};   // 2^(g/4) and its -3/4th power, g from -200

    Tables()
    {
        for (int i = 0; i < 512; ++i) window[(size_t) i] = (double) t::window[i] / 2147483647.0;
        for (int b = 0; b < subbands; ++b) for (int j = 0; j < 64; ++j) cosine[b][j] = std::cos ((2 * b + 1) * (16 - j) * pi / 64.0);
        // One ninth: what's decoded is as loud as what's given.
        for (int k = 0; k < slots; ++k) for (int j = 0; j < 36; ++j) longCos[k][j] = std::cos (pi / 72.0 * (2 * j + 19) * (2 * k + 1)) / 9.0;
        for (int k = 0; k < 6; ++k) for (int j = 0; j < 12; ++j) shortCos[k][j] = std::cos (pi / 24.0 * (2 * j + 7) * (2 * k + 1)) / 3.0;
        for (int j = 0; j < 36; ++j)
        {
            const double whole = std::sin (pi / 36.0 * (j + 0.5));
            shape[longBlock][j] = whole;
            shape[startBlock][j] = j < 18 ? whole : j < 24 ? 1.0 : j < 30 ? std::sin (pi / 12.0 * (j - 18 + 0.5)) : 0.0;
            shape[stopBlock][j] = j < 6 ? 0.0 : j < 12 ? std::sin (pi / 12.0 * (j - 6 + 0.5)) : j < 18 ? 1.0 : whole;
        }
        for (int j = 0; j < 12; ++j) shortShape[j] = std::sin (pi / 12.0 * (j + 0.5));
        constexpr double c[8] { -0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037 };
        for (int i = 0; i < 8; ++i) { cs[i] = 1.0 / std::sqrt (1.0 + c[i] * c[i]); ca[i] = c[i] * cs[i]; }
        fourThirds.resize ((size_t) largest + 2);
        for (size_t i = 0; i < fourThirds.size(); ++i) fourThirds[i] = std::pow ((double) i, 4.0 / 3.0);
        for (int g = 0; g < 400; ++g) { step[g] = std::pow (2.0, (g - 200) / 4.0); stepBack[g] = std::pow (step[g], -0.75); }
    }
};
const Tables& tables() { static const Tables made; return made; }

//==============================================================================
// A real sound's spectrum (its power, and the lines themselves), by a plain radix 2.
struct Fourier
{
    explicit Fourier (int size) : n (size), window ((size_t) size), turn ((size_t) size / 2), work ((size_t) size)
    {
        for (int i = 0; i < n; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * pi * (i + 0.5) / n);
        for (int i = 0; i < n / 2; ++i) turn[(size_t) i] = std::polar (1.0, -2.0 * pi * i / n);
    }
    const std::vector<std::complex<double>>& of (const float* x)
    {
        for (int i = 0, j = 0; i < n; ++i)
        {
            work[(size_t) j] = window[(size_t) i] * x[i];
            int bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1) j ^= bit;
            j ^= bit;
        }
        for (int len = 2; len <= n; len <<= 1)
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < len / 2; ++k)
                {
                    const auto a = work[(size_t) (i + k)], b = work[(size_t) (i + k + len / 2)] * turn[(size_t) (k * (n / len))];
                    work[(size_t) (i + k)] = a + b;
                    work[(size_t) (i + k + len / 2)] = a - b;
                }
        return work;
    }
    int n;
    std::vector<double> window;
    std::vector<std::complex<double>> turn, work;
};

// How much one part of the spectrum hides of another, over parts a third of a critical band wide.
struct Masking
{
    struct Part { int from, to; double bark; };
    std::vector<Part> parts;
    std::vector<std::vector<double>> spread;   // [hidden][hider], each row adding to 1
    std::vector<double> quiet;                 // the quietest noise heard at all, for each part
    Masking (int n, double rate, double fullScale)
    {
        const int half = n / 2 + 1;
        for (int i = 0; i < half;)
        {
            int j = i + 1;
            while (j < half && bark (j * rate / n) - bark (i * rate / n) < 1.0 / 3.0) ++j;
            parts.push_back ({ i, j, bark (0.5 * (i + j - 1) * rate / n) });
            i = j;
        }
        spread.resize (parts.size());
        for (size_t i = 0; i < parts.size(); ++i)
        {
            double all = 0;
            for (const auto& p : parts)
            {
                const double x = 1.05 * (parts[i].bark - p.bark) + 0.474;
                const double v = dB (15.811389 + 7.5 * x - 17.5 * std::sqrt (1.0 + x * x));
                spread[i].push_back (v > 1.0e-7 ? v : 0.0);
                all += spread[i].back();
            }
            for (auto& v : spread[i]) v /= all;
            const auto& p = parts[i];
            double least = 1.0e9;
            for (int k = std::max (1, p.from); k < p.to; ++k)
            {
                const double khz = std::max (0.02, k * rate / n / 1000.0);
                least = std::min (least, 3.64 * std::pow (khz, -0.8) - 6.5 * std::exp (-0.6 * (khz - 3.3) * (khz - 3.3)) + 0.001 * std::pow (khz, 4.0));
            }
            // Full scale taken as 96 dB, and nothing counted on past 60: a sound turned up is heard.
            quiet.push_back (fullScale * dB (std::min (least, 60.0) - 96.0));
        }
    }
    void hidden (const std::vector<double>& energy, std::vector<double>& out) const
    {
        out.assign (parts.size(), 0.0);
        for (size_t i = 0; i < parts.size(); ++i)
            for (size_t j = 0; j < parts.size(); ++j) out[i] += spread[i][j] * energy[j];
    }
};

//==============================================================================
// Which tables could hold a run of pairs, and the bits each takes.
constexpr int plainTables[] { 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 12, 13, 15 };
constexpr int plainCount = 13, choices = plainCount + 2;   // the last two: 16's and 24's codes, with more bits for what's past 14

struct Granule
{
    int block = longBlock;
    int part23 = 0, part2 = 0, bigValues = 0, count1 = 0, globalGain = 0, compress = 0;
    int table[3] {}, region0 = 0, region1 = 0, preflag = 0, scale = 0, count1Table = 0, subGain[3] {};
    int factor[39] {};
    int ix[lines] {};
};

// A channel's lines for a granule, with what its parts may add; rounded at any coarseness once each.
struct Lines
{
    double x[lines] {}, root[lines] {};   // the lines, and their size to the 3/4
    std::vector<Band> bands;
    double allowed[39] {}, aim[39] {}, energy[39] {}, peak[39] {};
    struct Tried { int top = 0; std::vector<double> noise; } tried[39];

    void ready()
    {
        for (int i = 0; i < lines; ++i) { const double a = std::abs (x[i]); root[i] = std::sqrt (a * std::sqrt (a)); }
        for (size_t b = 0; b < bands.size(); ++b)
        {
            double e = 0, p = 0;
            for (int i = bands[b].from; i < bands[b].to; ++i) { e += x[i] * x[i]; p = std::max (p, root[i]); }
            energy[b] = e;
            peak[b] = p;
            // The coarsest step that keeps any of it is just under this.
            tried[b].noise.clear();
            tried[b].top = p > 0 ? (int) std::floor (4.0 * std::log2 (p / 0.59) / 0.75) + 1 : -200;
        }
        // What's aimed for: halfway between the shape of what's hidden and the same everywhere. When
        // there aren't the bits to hide it all, the shape alone gives up whole bands and is worse to hear.
        for (size_t b = 0; b < bands.size(); ++b)
        {
            const double width = bands[b].to - bands[b].from;
            aim[b] = std::sqrt (allowed[b] / width * middling) * width;
        }
    }
    double noise (size_t b, int gain)
    {
        auto& had = tried[b];
        if (gain >= had.top) return energy[b];
        const auto at = (size_t) (had.top - 1 - gain);
        while (had.noise.size() <= at)
        {
            const int g = std::clamp (had.top - 1 - (int) had.noise.size(), -199, 199) + 200;
            const auto& tb = tables();
            const double down = tb.stepBack[g], up = tb.step[g];
            double n = 0;
            if (peak[b] * down > largest - 1) { had.noise.push_back (-1); continue; }
            for (int i = bands[b].from; i < bands[b].to; ++i)
            {
                const double d = std::abs (x[i]) - tb.fourThirds[(size_t) (int) (root[i] * down + 0.4054)] * up;
                n += d * d;
            }
            had.noise.push_back (n);
        }
        return had.noise[at];
    }
};
} // namespace

//==============================================================================
struct Mp3Hearing::State
{
    // How much is kept of what came before the frame being made, and the frame after it.
    static constexpr int past = 2048, held = past + 2 * frame;

    int channels, rate, rateIndex, kbps, bitrateIndex;
    std::uint8_t flags;
    int reservoirMost = 0, reservoir = 0;   // bytes left by the frames before
    long long bytesBySecond; int fraction = 0;
    bool waiting = false;                   // a frame given, not made yet
    double ease = 0;
    std::vector<float> in[2];
    double sub[2][3][slots][subbands] {};   // the last granule's, and the frame's two
    bool canShare = false;                  // two channels, as their middle and sides where that's less
    int cut = lines;
    int block = longBlock;                  // the last granule's
    double thirds[2][12] {};                // how loud each third of a granule is, high up, from three before the frame
    std::vector<Band> longBands, shortBandsOf;
    Fourier wide { 1024 }, narrow { 256 };
    Masking wideMask, narrowMask;
    double wideScale, narrowScale;          // a spectrum's power as the MDCT's lines have it
    struct Was { std::vector<double> size, angle, size2, angle2, limit, limit2; } was[2];

    struct Waiting { std::vector<std::uint8_t> head; int room; };
    std::deque<Waiting> frames;
    std::deque<std::uint8_t> data;
    std::vector<std::uint8_t> out;

    std::vector<std::uint8_t> bits; int free = 0;   // a frame's, as they're written

    static double lineScale (const Fourier& f, double perLine) { double w = 0; for (auto v : f.window) w += v * v; return perLine / w; }

    State (int ch, int sampleRate, int k, std::uint8_t modeAndFlags)
        : channels (ch), rate (sampleRate), kbps (k), flags (modeAndFlags),
          wideMask (1024, sampleRate, 0.5 * 1024 * 0.375 * 1024 * 0.5), narrowMask (256, sampleRate, 0.5 * 256 * 0.375 * 256 * 0.5),
          wideScale (lineScale (wide, linePower)), narrowScale (lineScale (narrow, 3.0 * linePower))
    {
        canShare = channels == 2 && (flags >> 6) == 1;
        rateIndex = rate == 44100 ? 0 : rate == 48000 ? 1 : 2;
        for (bitrateIndex = 1; bitrateIndex < 15 && t::bitRates[bitrateIndex][3] != kbps; ++bitrateIndex) {}
        bytesBySecond = 144000LL * kbps;
        // What a player keeps: 511 bytes back at most, and 1440 for a frame with what's left to it.
        reservoirMost = std::clamp ((int) (1440 - bytesBySecond / rate - 1), 0, 511);
        // What's above is left out: the bits do more below it.
        const double hz = kbps <= 64 ? 11000 : kbps <= 96 ? 14000 : kbps <= 112 ? 15000 : kbps <= 128 ? 16500 : kbps <= 160 ? 17500 : kbps <= 192 ? 19000 : 20000;
        cut = std::min (lines, (int) std::lround (hz / (rate / 2.0) * lines));
        for (auto& i : in) i.assign ((size_t) held, 0.0f);
        const int* l = t::scaleFactorBands[rateIndex];
        for (int b = 0; b < 22; ++b) longBands.push_back ({ l[b], l[b + 1], b, 0 });
        const int* s = shortBands[rateIndex];
        for (int b = 0; b < 13; ++b)
            for (int w = 0; w < 3; ++w) { const int width = s[b + 1] - s[b], from = 3 * s[b] + w * width; shortBandsOf.push_back ({ from, from + width, b, w }); }
        for (auto& w : was)
        {
            w.size.assign (513, 0); w.angle = w.size2 = w.angle2 = w.size;
            w.limit.assign (wideMask.parts.size(), 1.0e30); w.limit2 = w.limit;
        }
    }
    // The mean square of the MDCT's lines for a noise whose own is 1; a short block's are three times that.
    static constexpr double linePower = 1.0 / 288.0;

    //==========================================================================
    // The sound as 32 bands, a slot (32 samples) at a time: `at` is just past the slot's last sample.
    void split (const float* at, double* s) const
    {
        const auto& tb = tables();
        double y[64];
        for (int j = 0; j < 64; ++j)
        {
            double v = 0;
            for (int k = 0; k < 8; ++k) v += tb.window[(size_t) (j + 64 * k)] * (double) at[-1 - (j + 64 * k)];
            y[j] = v;
        }
        for (int b = 0; b < subbands; ++b)
        {
            double v = 0;
            for (int j = 0; j < 64; ++j) v += tb.cosine[b][j] * y[j];
            s[b] = v;
        }
    }

    void transform (int ch, int gr, int type, double* x) const
    {
        const auto& tb = tables();
        double all[subbands][slots];
        for (int b = 0; b < subbands; ++b)
        {
            double v[36];
            for (int k = 0; k < slots; ++k)
            {
                // The bank turns every other band upside down in time.
                const double sign = (b & 1) != 0 && (k & 1) != 0 ? -1.0 : 1.0;
                v[k] = sign * sub[ch][gr][k][b];
                v[k + slots] = sign * sub[ch][gr + 1][k][b];
            }
            if (type == shortBlock)
            {
                for (int w = 0; w < 3; ++w)
                    for (int k = 0; k < 6; ++k)
                    {
                        double sum = 0;
                        for (int j = 0; j < 12; ++j) sum += v[6 + 6 * w + j] * tb.shortShape[j] * tb.shortCos[k][j];
                        all[b][3 * k + w] = sum;
                    }
                continue;
            }
            for (int j = 0; j < 36; ++j) v[j] *= tb.shape[type][j];
            for (int k = 0; k < slots; ++k)
            {
                double sum = 0;
                for (int j = 0; j < 36; ++j) sum += v[j] * tb.longCos[k][j];
                all[b][k] = sum;
            }
            // What leaked over each edge put back.
            if (b > 0)
                for (int i = 0; i < 8; ++i)
                {
                    const double a = all[b][i], c = all[b - 1][17 - i];
                    all[b][i] = a * tb.cs[i] - c * tb.ca[i];
                    all[b - 1][17 - i] = a * tb.ca[i] + c * tb.cs[i];
                }
        }
        if (type != shortBlock) { std::memcpy (x, all, sizeof (all)); std::fill (x + cut, x + lines, 0.0); return; }
        // Band by band, each of the three blocks' lines together.
        for (const auto& b : shortBandsOf)
            for (int i = b.from; i < b.to; ++i)
            {
                const int f = shortBands[rateIndex][b.sfb] + i - b.from;
                x[i] = 3 * f < cut ? all[f / 6][3 * (f % 6) + b.window] : 0.0;
            }
    }

    //==========================================================================
    // Where a granule's middle is in `in`: the bank is 240 samples behind.
    static int middle (int gr) { return past + gr * lines - 240; }

    // The noise each part may have (in the MDCT's own size), spread over the lines, then the bands.
    void limits (const Masking& m, const std::vector<double>& limit, double scale, int n, int from, int to, int of, double& out) const
    {
        // Lines from..to of `of`, on a spectrum of n.
        const double a = (double) from / of * (n / 2), b = (double) to / of * (n / 2);
        double sum = 0;
        for (size_t i = 0; i < m.parts.size(); ++i)
        {
            const double lo = std::max (a, m.parts[i].from - 0.5), hi = std::min (b, m.parts[i].to - 0.5);
            if (hi > lo) sum += limit[i] * (hi - lo) / (m.parts[i].to - m.parts[i].from);
        }
        out = sum * scale * of / (n / 2.0);
    }

    // What a long block hides, kept for the next; `use` false only to keep up.
    void hearLong (int ch, int gr, double* allowed)
    {
        const auto& m = wideMask;
        auto& w = was[ch];
        const auto& s = wide.of (in[ch].data() + middle (gr) - 512);
        std::vector<double> energy (m.parts.size()), surprise (m.parts.size()), e2, c2;
        for (size_t p = 0; p < m.parts.size(); ++p)
            for (int i = m.parts[p].from; i < m.parts[p].to; ++i)
            {
                // A tone goes on as the last two said it would; a noise doesn't.
                const double r = std::abs (s[(size_t) i]), a = std::arg (s[(size_t) i]);
                const double r2 = 2.0 * w.size[(size_t) i] - w.size2[(size_t) i], a2 = 2.0 * w.angle[(size_t) i] - w.angle2[(size_t) i];
                const double off = std::abs (s[(size_t) i] - std::polar (1.0, a2) * r2), size = r + std::abs (r2);
                const double c = size > 0 ? std::min (1.0, off / size) : 1.0;
                energy[p] += r * r;
                surprise[p] += r * r * c;
                w.size2[(size_t) i] = w.size[(size_t) i]; w.size[(size_t) i] = r;
                w.angle2[(size_t) i] = w.angle[(size_t) i]; w.angle[(size_t) i] = a;
            }
        m.hidden (energy, e2);
        m.hidden (surprise, c2);
        std::vector<double> limit (m.parts.size());
        for (size_t p = 0; p < m.parts.size(); ++p)
        {
            const double tone = e2[p] > 0 ? std::clamp (-0.299 - 0.43 * std::log (std::max (1.0e-9, c2[p] / e2[p])), 0.0, 1.0) : 0.0;
            const double under = tone * toneUnder + (1.0 - tone) * noiseUnder;
            const double now = std::max (e2[p] * dB (-under), m.quiet[p]);
            // Not so much more than just before: the block's noise is there before what hides it.
            limit[p] = std::max (m.quiet[p], std::min ({ now, 2.0 * w.limit[p], 16.0 * w.limit2[p] }));
            w.limit2[p] = w.limit[p];
            w.limit[p] = now;
        }
        for (size_t b = 0; b < longBands.size(); ++b)
            limits (m, limit, wideScale, 1024, longBands[b].from, longBands[b].to, lines, allowed[b]);
    }

    void hearShort (int ch, int gr, double* allowed)
    {
        const auto& m = narrowMask;
        std::vector<double> energy (m.parts.size()), e2;
        for (int w = 0; w < 3; ++w)
        {
            const auto& s = narrow.of (in[ch].data() + middle (gr) + (w - 1) * 192 - 128);
            for (size_t p = 0; p < m.parts.size(); ++p)
            {
                energy[p] = 0;
                for (int i = m.parts[p].from; i < m.parts[p].to; ++i) energy[p] += std::norm (s[(size_t) i]);
            }
            m.hidden (energy, e2);
            for (size_t p = 0; p < m.parts.size(); ++p) e2[p] = std::max (e2[p] * dB (-shortUnder), m.quiet[p]);
            for (size_t b = (size_t) w; b < shortBandsOf.size(); b += 3)
                limits (m, e2, narrowScale, 256, shortBands[rateIndex][b / 3], shortBands[rateIndex][b / 3 + 1], 192, allowed[b]);
        }
    }

    // Does something start sharply in this granule (its three thirds, and how loud it was before)?
    bool startsSharply (int gr) const
    {
        for (int ch = 0; ch < channels; ++ch)
            for (int i = 0; i < 3; ++i)
            {
                const double* e = thirds[ch] + 3 + 3 * gr + i;
                const double before = std::max ({ (e[-1] + e[-2] + e[-3]) / 3.0, 0.7 * e[-1] });
                if (*e > 1.0e-7 && *e > sharpBy * before) return true;
            }
        return false;
    }

    //==========================================================================
    // Bits for a granule's lines rounded so its noise is `letBe` times what's allowed; g is filled in.
    double round (Lines& l, double letBe, Granule& g) const
    {
        const auto& tb = tables();
        const size_t count = l.bands.size();
        const bool isShort = g.block == shortBlock;
        constexpr int nothing = 1000;
        int most[39], topOf[3] { -nothing, -nothing, -nothing };
        for (size_t b = 0; b < count; ++b)
        {
            const double limit = l.aim[b] * letBe;
            most[b] = nothing;
            if (l.energy[b] <= limit || l.peak[b] <= 0) continue;
            int gain = l.tried[b].top - 1;
            for (double n; (n = l.noise (b, gain)) > limit; --gain) if (n < 0) return impossible;
            if (l.noise (b, gain) < 0) return impossible;
            most[b] = gain;
            topOf[l.bands[b].window] = std::max (topOf[l.bands[b].window], gain);
        }
        std::memset (g.factor, 0, sizeof (g.factor));
        std::memset (g.subGain, 0, sizeof (g.subGain));
        g.preflag = g.scale = g.compress = g.part2 = 0;
        // The last band has no scale factor of its own: the granule's step is no coarser than it needs.
        const int lastSfb = isShort ? 12 : 21;
        for (size_t b = 0; b < count; ++b) if (l.bands[b].sfb == lastSfb && most[b] != nothing) topOf[l.bands[b].window] = std::min (topOf[l.bands[b].window], most[b]);
        // Nor finer than its scale factors reach down from.
        const auto reach = [&] (int sfb) { return isShort ? (sfb < 6 ? 60 : 28) : sfb < 11 ? 60 : 28 + 4 * pretab[sfb]; };
        for (size_t b = 0; b < count; ++b) if (most[b] != nothing && l.bands[b].sfb != lastSfb) topOf[l.bands[b].window] = std::min (topOf[l.bands[b].window], most[b] + reach (l.bands[b].sfb));
        int global = std::max ({ topOf[0], topOf[1], topOf[2] });
        if (global <= -nothing) { global = 0; }
        if (isShort)
            for (int w = 0; w < 3; ++w)
            {
                if (topOf[w] == -nothing) continue;
                int down = (global - topOf[w] + 7) / 8;
                if (down > 7) { global = std::min (global, topOf[w] + 56); down = 7; }
                g.subGain[w] = down;
            }
        if (global + 210 < 0 || global + 210 > 255) return impossible;
        g.globalGain = global + 210;

        // The scale factors, by the way that takes the fewest bits.
        double best = impossible;
        for (int scale = 0; scale < 2; ++scale)
            for (int pre = 0; pre < (isShort ? 1 : 2); ++pre)
            {
                int factor[39] {}, low = 0, high = 0;
                bool fits = true;
                for (size_t b = 0; b < count && fits; ++b)
                {
                    const int sfb = l.bands[b].sfb;
                    if (sfb == lastSfb || most[b] == nothing) continue;
                    const int from = global - 8 * g.subGain[l.bands[b].window], unit = scale != 0 ? 4 : 2;
                    const int f = std::max (0, (from - most[b] + unit - 1) / unit - (pre != 0 ? pretab[sfb] : 0));
                    factor[b] = f;
                    int& where = sfb < (isShort ? 6 : 11) ? low : high;
                    where = std::max (where, f);
                    fits = low <= 15 && high <= 7;
                }
                if (! fits) continue;
                for (int c = 0; c < 16; ++c)
                {
                    const int s1 = t::slen1Table[c], s2 = t::slen2Table[c];
                    if (low >= 1 << s1 || high >= 1 << s2) continue;
                    const int size = isShort ? 18 * (s1 + s2) : 11 * s1 + 10 * s2;
                    if (size >= best) continue;
                    best = size;
                    g.scale = scale; g.preflag = pre; g.compress = c; g.part2 = size;
                    std::memcpy (g.factor, factor, sizeof (factor));
                }
            }
        if (best >= impossible) return impossible;

        // The lines, each band at its step.
        for (size_t b = 0; b < count; ++b)
        {
            const auto& band = l.bands[b];
            if (most[b] == nothing) { std::fill (g.ix + band.from, g.ix + band.to, 0); continue; }
            const int gain = global - 8 * g.subGain[band.window] - (g.scale != 0 ? 4 : 2) * (g.factor[b] + (g.preflag != 0 ? pretab[band.sfb] : 0));
            if (gain < -199 || gain > 199) return impossible;
            const double down = tb.stepBack[gain + 200];
            if (l.peak[b] * down > largest - 1) return impossible;
            for (int i = band.from; i < band.to; ++i) g.ix[i] = (int) (l.root[i] * down + 0.4054);
        }
        const int size = g.part2 + huffman (g);
        g.part23 = size;
        return size > 4095 ? impossible : size;
    }

    // The bits the lines take: where the big ones end, the three regions and their tables, all the best.
    int huffman (Granule& g) const
    {
        const int* ix = g.ix;
        int end = lines;
        while (end > 1 && ix[end - 1] == 0 && ix[end - 2] == 0) end -= 2;
        int quads = 0;
        while (end > 3 && ix[end - 1] <= 1 && ix[end - 2] <= 1 && ix[end - 3] <= 1 && ix[end - 4] <= 1) { end -= 4; ++quads; }
        g.bigValues = end / 2;
        g.count1 = quads;
        int a = 0, b = 0;
        for (int q = 0; q < quads; ++q)
        {
            const int* v = ix + end + 4 * q;
            const int p = v[0] + 2 * v[1] + 4 * v[2] + 8 * v[3], signs = v[0] + v[1] + v[2] + v[3];
            a += signs + t::huffman[32].hlen[p];
            b += signs + t::huffman[33].hlen[p];
        }
        g.count1Table = b < a ? 1 : 0;
        const int small = std::min (a, b);
        g.table[0] = g.table[1] = g.table[2] = 0;
        g.region0 = g.region1 = 0;
        if (end == 0) return small;

        // Each band's bits by each table.
        struct Run { int bits[choices] {}; int over = 0, most = 0; };
        const int* edge = t::scaleFactorBands[rateIndex];
        Run runs[22];
        const int bands = g.block == longBlock ? 22 : 2;
        const int half = 36;   // where any other block's first region ends
        for (int n = 0; n < bands; ++n)
        {
            const int from = g.block == longBlock ? edge[n] : n * half, to = std::min (end, g.block == longBlock ? edge[n + 1] : n == 0 ? half : lines);
            auto& r = runs[n];
            for (int i = from; i < to; ++i) r.most = std::max (r.most, ix[i]);
            for (int i = from; i < to; i += 2)
            {
                const int x = ix[i], y = ix[i + 1], signs = (x != 0) + (y != 0), cx = std::min (x, 15), cy = std::min (y, 15);
                if (r.most <= 15)
                    for (int k = 0; k < plainCount; ++k)
                    {
                        const auto& h = t::huffman[plainTables[k]];
                        if (r.most < (int) h.xlen) r.bits[k] += h.hlen[(unsigned) x * h.ylen + (unsigned) y] + signs;
                    }
                r.bits[plainCount] += t::huffman[16].hlen[cx * 16 + cy] + signs;
                r.bits[plainCount + 1] += t::huffman[24].hlen[cx * 16 + cy] + signs;
                r.over += (x > 14) + (y > 14);
            }
        }
        const auto best = [&runs] (int from, int to, int& table)
        {
            Run all;
            for (int n = from; n < to; ++n)
            {
                for (int k = 0; k < choices; ++k) all.bits[k] += runs[n].bits[k];
                all.over += runs[n].over;
                all.most = std::max (all.most, runs[n].most);
            }
            table = 0;
            if (all.most == 0) return 0;
            int least = 1 << 30;
            for (int k = 0; k < plainCount; ++k)
                if (all.most < (int) t::huffman[plainTables[k]].xlen && all.bits[k] < least) { least = all.bits[k]; table = plainTables[k]; }
            for (int k = 0; k < 2; ++k)
                for (int h = 16 + 8 * k; h < 24 + 8 * k; ++h)
                    if (all.most <= 15 + (int) t::huffman[h].linmax)
                    {
                        const int n = all.bits[plainCount + k] + all.over * (int) t::huffman[h].linbits;
                        if (n < least) { least = n; table = h; }
                        break;
                    }
            return least;
        };
        if (g.block != longBlock) return small + best (0, 1, g.table[0]) + best (1, 2, g.table[1]);
        int used = 1;
        while (used < 22 && edge[used] < end) ++used;
        // Every way to cut it in three (each run asked for once).
        int run[23][23], table[23][23];
        for (int i = 0; i <= used; ++i) for (int j = i; j <= used; ++j)
            if (i == 0 || j - i <= 8 || j == used) run[i][j] = i == j ? (table[i][j] = 0) : best (i, j, table[i][j]);
        int least = 1 << 30;
        for (int one = 1; one <= std::min (16, used); ++one)
            for (int two = std::min (one + 1, used); two <= std::min (one + 8, used); ++two)
            {
                const int n = run[0][one] + run[one][two] + run[two][used];
                if (n >= least) continue;
                least = n;
                g.region0 = one - 1;
                g.region1 = std::max (0, two - one - 1);
                g.table[0] = table[0][one]; g.table[1] = table[one][two]; g.table[2] = table[two][used];
            }
        return small + least;
    }

    //==========================================================================
    void put (unsigned v, int n)
    {
        while (n > 0)
        {
            if (free == 0) { bits.push_back (0); free = 8; }
            const int now = std::min (n, free);
            bits.back() = (std::uint8_t) (bits.back() | ((v >> (n - now)) & ((1u << now) - 1u)) << (free - now));
            free -= now;
            n -= now;
        }
    }

    void writeLines (const Granule& g, const Lines& l)
    {
        const int end = 2 * g.bigValues;
        const int* edge = t::scaleFactorBands[rateIndex];
        const int one = g.block == longBlock ? edge[g.region0 + 1] : 36, two = g.block == longBlock ? edge[std::min (22, g.region0 + g.region1 + 2)] : lines;
        const auto sign = [&l] (int i) { return l.x[i] < 0 ? 1u : 0u; };
        for (int i = 0; i < end; i += 2)
        {
            const int table = g.table[i < one ? 0 : i < two ? 1 : 2];
            if (table == 0) continue;
            const auto& h = t::huffman[table];
            const int x = g.ix[i], y = g.ix[i + 1], cx = table > 15 ? std::min (x, 15) : x, cy = table > 15 ? std::min (y, 15) : y;
            const unsigned code = (unsigned) cx * h.ylen + (unsigned) cy;
            put (h.table[code], h.hlen[code]);
            if (table > 15 && cx == 15) put ((unsigned) (x - 15), (int) h.linbits);
            if (x != 0) put (sign (i), 1);
            if (table > 15 && cy == 15) put ((unsigned) (y - 15), (int) h.linbits);
            if (y != 0) put (sign (i + 1), 1);
        }
        const auto& h = t::huffman[32 + g.count1Table];
        for (int q = 0; q < g.count1; ++q)
        {
            const int at = end + 4 * q;
            const int* v = g.ix + at;
            const int p = v[0] + 2 * v[1] + 4 * v[2] + 8 * v[3];
            put (h.table[p], h.hlen[p]);
            for (int i = 0; i < 4; ++i) if (v[i] != 0) put (sign (at + i), 1);
        }
    }

    std::vector<std::uint8_t> head (const std::array<std::array<Granule, 2>, 2>& g, bool sides, bool padded)
    {
        bits.clear(); free = 0;
        put (0x7ff, 11); put (3, 2); put (1, 2); put (1, 1);
        put ((unsigned) bitrateIndex, 4); put ((unsigned) rateIndex, 2); put (padded ? 1 : 0, 1); put (0, 1);
        put ((unsigned) flags | (sides ? 0x20u : 0u), 8);
        put ((unsigned) reservoir, 9);
        put (0, channels == 2 ? 3 : 5);
        put (0, 4 * channels);
        for (int gr = 0; gr < 2; ++gr)
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto& q = g[(size_t) gr][(size_t) ch];
                put ((unsigned) q.part23, 12); put ((unsigned) q.bigValues, 9); put ((unsigned) q.globalGain, 8); put ((unsigned) q.compress, 4);
                put (q.block != longBlock ? 1 : 0, 1);
                if (q.block != longBlock)
                {
                    put ((unsigned) q.block, 2); put (0, 1);
                    for (int i = 0; i < 2; ++i) put ((unsigned) q.table[i], 5);
                    for (int i = 0; i < 3; ++i) put ((unsigned) q.subGain[i], 3);
                }
                else
                {
                    for (int i = 0; i < 3; ++i) put ((unsigned) q.table[i], 5);
                    put ((unsigned) q.region0, 4); put ((unsigned) q.region1, 3);
                }
                put ((unsigned) q.preflag, 1); put ((unsigned) q.scale, 1); put ((unsigned) q.count1Table, 1);
            }
        return bits;
    }

    //==========================================================================
    void make()
    {
        // The next frame's thirds, for what starts sharply: high up only, where it's heard.
        for (int ch = 0; ch < channels; ++ch)
        {
            const float* x = in[ch].data() + middle (0) - 288;
            for (int i = -3; i < 9; ++i)
            {
                double e = 0;
                for (int k = 0; k < 192; ++k) { const float* s = x + i * 192 + k; const double v = 0.5 * s[0] - 0.25 * (s[-1] + s[1]) ; e += v * v; }
                thirds[ch][i + 3] = e / 192.0;
            }
            std::memcpy (sub[ch][0], sub[ch][2], sizeof (sub[ch][0]));
            for (int s = 0; s < 2 * slots; ++s) split (in[ch].data() + past + 32 * (s + 1), sub[ch][1 + s / slots][s % slots]);
        }
        const bool sharp[3] { startsSharply (0), startsSharply (1), startsSharply (2) };

        auto lr = std::make_unique<std::array<std::array<Lines, 2>, 2>>(), ms = std::make_unique<std::array<std::array<Lines, 2>, 2>>();
        int type[2];
        for (int gr = 0; gr < 2; ++gr)
        {
            // A start is always followed by a short, and a short by a stop unless there's another.
            type[gr] = sharp[gr] || block == startBlock ? shortBlock
                     : sharp[gr + 1] ? (block == shortBlock ? shortBlock : startBlock)
                     : block == shortBlock ? stopBlock : longBlock;
            block = type[gr];
            for (int ch = 0; ch < channels; ++ch)
            {
                auto& l = (*lr)[(size_t) gr][(size_t) ch];
                transform (ch, gr, type[gr], l.x);
                double allowed[39];
                hearLong (ch, gr, allowed);
                if (type[gr] == shortBlock) hearShort (ch, gr, allowed);
                std::memcpy (l.allowed, allowed, sizeof (allowed));
                l.bands = type[gr] == shortBlock ? shortBandsOf : longBands;
                l.ready();
            }
            if (canShare)
            {
                auto& [m, s] = (*ms)[(size_t) gr];
                const auto& [l, r] = (*lr)[(size_t) gr];
                for (int i = 0; i < lines; ++i) { m.x[i] = (l.x[i] + r.x[i]) * std::sqrt (0.5); s.x[i] = (l.x[i] - r.x[i]) * std::sqrt (0.5); }
                m.bands = s.bands = l.bands;
                for (size_t b = 0; b < l.bands.size(); ++b) m.allowed[b] = s.allowed[b] = std::min (l.allowed[b], r.allowed[b]);
                m.ready();
                s.ready();
            }
        }

        // The frame's room.
        const long long perFrame = bytesBySecond / rate;
        fraction += (int) (bytesBySecond % rate);
        const bool padded = fraction >= rate;
        if (padded) fraction -= rate;
        const int room = (int) perFrame + (padded ? 1 : 0) - 4 - (channels == 2 ? 32 : 17);

        using Four = std::array<std::array<Granule, 2>, 2>;
        const auto fit = [&] (std::array<std::array<Lines, 2>, 2>& from, double e, Four& g)
        {
            double all = 0;
            for (int gr = 0; gr < 2; ++gr)
                for (int ch = 0; ch < channels; ++ch)
                {
                    auto& to = g[(size_t) gr][(size_t) ch];
                    to.block = type[gr];
                    all += round (from[(size_t) gr][(size_t) ch], dB (e), to);
                }
            return all;
        };
        auto made = std::make_unique<Four>(), other = std::make_unique<Four>();
        bool sides = false;
        double now = fit (*lr, ease, *made);
        if (canShare)
        {
            const double n = fit (*ms, ease, *other);
            if (n < now || (n >= impossible && fit (*ms, ease + 12, *other) < fit (*lr, ease + 12, *made))) sides = true;
        }
        auto& from = sides ? *ms : *lr;
        // As much as it asks for at the ease the last frames had, within what's left and what must be used.
        const int all = 8 * (room + reservoir), must = 8 * (room + reservoir - reservoirMost);
        const int most = std::min (all, (int) (8 * (room + (type[0] == shortBlock || type[1] == shortBlock ? 1.0 : mostLent) * reservoir))), least = std::min (most, std::max (must, (int) (8 * leastUsed * room)));
        double e = ease;
        now = fit (from, e, *made);
        if (now > most || now < least)
        {
            // Too much: the finest that fits. Too little: the coarsest that uses enough.
            const double aim = now > most ? most : least - 1;
            const bool tooMuch = now > most;
            double lo = e, hi = e;   // lo takes more than the aim, hi doesn't
            for (double by = 1.5;; by *= 2)
            {
                if (tooMuch) { hi = std::min (90.0, e + by); if (fit (from, hi, *made) <= aim || hi >= 90.0) break; lo = hi; }
                else { lo = std::max (finest, e - by); if (fit (from, lo, *made) > aim || lo <= finest) break; hi = lo; }
            }
            while (hi - lo > 0.1)
            {
                const double mid = 0.5 * (lo + hi);
                if (fit (from, mid, *made) > aim) lo = mid; else hi = mid;
            }
            e = tooMuch ? hi : lo;
            now = fit (from, e, *made);
            if (now > most) { e = hi; now = fit (from, e, *made); }
        }

        // The frame.
        auto headBytes = head (*made, sides, padded);
        bits.clear(); free = 0;
        for (int gr = 0; gr < 2; ++gr)
            for (int ch = 0; ch < channels; ++ch)
            {
                const auto& g = (*made)[(size_t) gr][(size_t) ch];
                const int s1 = t::slen1Table[g.compress], s2 = t::slen2Table[g.compress];
                if (g.block == shortBlock) for (int b = 0; b < 36; ++b) put ((unsigned) g.factor[b], b < 18 ? s1 : s2);
                else for (int b = 0; b < 21; ++b) put ((unsigned) g.factor[b], b < 11 ? s1 : s2);
                writeLines (g, from[(size_t) gr][(size_t) ch]);
            }
        const int needed = room + reservoir - reservoirMost;
        while ((int) bits.size() < needed) bits.push_back (0);
        reservoir += room - (int) bits.size();
        frames.push_back ({ std::move (headBytes), room });
        data.insert (data.end(), bits.begin(), bits.end());

        // The next frame's ease: towards what this one needed, and to keep the reservoir a good part full.
        // Not after a silence, which asked for nothing.
        if (e > finest + 1.0) ease = std::clamp (ease + 0.35 * (e - ease) + (reservoirMost > 0 ? 0.6 - (double) reservoir / reservoirMost : 0.0), finest, 60.0);
        send();
    }

    void send()
    {
        while (! frames.empty() && (int) data.size() >= frames.front().room)
        {
            const auto& f = frames.front();
            out.insert (out.end(), f.head.begin(), f.head.end());
            out.insert (out.end(), data.begin(), data.begin() + f.room);
            data.erase (data.begin(), data.begin() + f.room);
            frames.pop_front();
        }
    }

    void take (const float* const* x)
    {
        for (int ch = 0; ch < channels; ++ch)
        {
            auto& i = in[ch];
            std::copy (i.begin() + frame, i.end(), i.begin());
            if (x != nullptr) std::copy (x[ch], x[ch] + frame, i.end() - frame);
            else std::fill (i.end() - frame, i.end(), 0.0f);
        }
    }
};

Mp3Hearing::Mp3Hearing (int channels, int sampleRate, int kbps, std::uint8_t modeAndFlags) : state (std::make_unique<State> (channels, sampleRate, kbps, modeAndFlags)) {}
Mp3Hearing::~Mp3Hearing() = default;

std::span<const std::uint8_t> Mp3Hearing::encode (const float* const* channels)
{
    state->out.clear();
    state->take (channels);
    if (state->waiting) state->make();
    state->waiting = true;
    return state->out;
}

std::span<const std::uint8_t> Mp3Hearing::flush()
{
    state->out.clear();
    if (state->waiting) { state->take (nullptr); state->make(); state->waiting = false; }
    size_t left = 0;
    for (const auto& f : state->frames) left += (size_t) f.room;
    state->data.resize (left, 0);
    state->send();
    return state->out;
}
} // namespace kf::audio
