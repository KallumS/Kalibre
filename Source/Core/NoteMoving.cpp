#include "NoteMoving.h"
#include "AudioTools.h"
#include "NoteHearing.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace kal::harmony
{
namespace
{
constexpr double pi = 3.14159265358979323846;
constexpr int harmonics = 40;
}

void moveNotes (float* const* channels, int numChannels, int samples, double rate, const std::array<int, 12>& by)
{
    if (samples <= 0 || rate <= 0 || std::all_of (by.begin(), by.end(), [] (int b) { return b == 0; })) return;
    std::vector<float> mono ((size_t) samples, 0.0f);
    for (int c = 0; c < numChannels; ++c) for (int i = 0; i < samples; ++i) mono[(size_t) i] += channels[c][i];
    const auto heard = hearEachNote (mono.data(), samples, rate);
    if (heard.frames.empty()) return;

    int size = 1024;
    while (size < rate * 0.12) size *= 2;
    const int hop = size / 4, half = size / 2;
    std::vector<double> window ((size_t) size);
    for (int i = 0; i < size; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2 * pi * i / size);
    double overlap = 0;   // the window twice over, added up at every hop
    for (int i = 0; i < size; i += hop) overlap += window[(size_t) i] * window[(size_t) i];

    // Every place a note's harmonic is, in bins, and how far it goes when its note moves.
    struct Place { int note; double bin, hz; float strength; };
    std::vector<Place> places;
    const double perBin = rate / size;
    for (int n = 0; n < HeardNotes::count; ++n)
    {
        const int pitch = HeardNotes::lowest + n;
        const double f0 = 440.0 * std::pow (2.0, (pitch + heard.tuning - 69) / 12.0);
        const double ratio = std::pow (2.0, by[(size_t) (pitch % 12)] / 12.0) - 1;
        for (int h = 1; h <= harmonics && f0 * h < rate * 0.45; ++h)
            places.push_back ({ n, f0 * h / perBin, f0 * h * ratio, (float) std::pow (h, -1.3) });
    }
    std::vector<double> whose ((size_t) half + 1);
    std::vector<std::complex<float>> in ((size_t) size), out ((size_t) size);
    std::vector<std::vector<float>> made ((size_t) numChannels, std::vector<float> ((size_t) samples, 0.0f));   // what's added: the moved notes, less where they were
    std::vector<float> sounding ((size_t) HeardNotes::count);
    std::vector<bool> quiet ((size_t) HeardNotes::count);   // not plainly a note: it stays where it is
    for (long at = -half; at < samples + half; at += hop)
    {
        const double t = (double) at / rate, frame = std::clamp (t / heard.hop, 0.0, (double) heard.frames.size() - 1);
        const size_t f0 = (size_t) frame, f1 = std::min (f0 + 1, heard.frames.size() - 1);
        float top = 0;
        bool any = false;
        for (size_t n = 0; n < sounding.size(); ++n)
        {
            const float part = (float) (frame - (double) f0);
            sounding[n] = heard.frames[f0][n] * (1 - part) + heard.frames[f1][n] * part;
            top = std::max (top, sounding[n]);
        }
        // Only what's plainly a note: not some 40 dB under the loudest, a harmonic's leavings; nor heard for
        // a moment only, or beside a far louder one, which is the noise of something struck.
        const auto frameNow = (size_t) std::lround (frame);
        const auto& before = heard.frames[frameNow > 0 ? frameNow - 1 : 0];
        const auto& now = heard.frames[frameNow];
        const auto& after = heard.frames[std::min (frameNow + 1, heard.frames.size() - 1)];
        const auto plainly = [&] (size_t n)
        {
            if (sounding[n] < top * 0.15f || std::max (before[n], after[n]) < now[n] * 0.4f) return false;
            return (n == 0 || now[n - 1] < 2 * now[n]) && (n + 1 == now.size() || now[n + 1] < 2 * now[n]);
        };
        for (size_t n = 0; n < sounding.size(); ++n)
        {
            quiet[n] = ! plainly (n);
            any = any || (! quiet[n] && by[(HeardNotes::lowest + n) % 12] != 0);
        }
        if (! any) continue;
        // Bins near no note's harmonic are nobody's, and stay.
        std::fill (whose.begin(), whose.end(), 0.0);
        const auto near = [&] (const Place& p, auto&& each)
        {
            const double s = std::pow ((double) sounding[(size_t) p.note], 2.2) * p.strength;   // the listening's scale squeezes loudness
            const double wide = 3.0 + p.bin * 0.006;
            for (int k = std::max (1, (int) std::ceil (p.bin - wide)); k <= std::min (half - 1, (int) (p.bin + wide)); ++k)
            {
                const double d = (k - p.bin) / wide;
                each (k, s * (1 - d * d) * (1 - d * d));
            }
        };
        for (auto& p : places) if (sounding[(size_t) p.note] > 0) near (p, [&] (int k, double w) { whose[(size_t) k] += w; });
        for (int c = 0; c < numChannels; ++c)
        {
            for (int i = 0; i < size; ++i)
            {
                const long s = at - half + i;
                in[(size_t) ((i + half) % size)] = { s >= 0 && s < samples ? (float) (channels[c][s] * window[(size_t) i]) : 0.0f, 0.0f };   // the middle first, so a phase is the middle's
            }
            audiotools::fft (in);
            std::fill (out.begin(), out.end(), std::complex<float> {});
            for (auto& p : places)
            {
                if (quiet[(size_t) p.note] || by[(size_t) ((HeardNotes::lowest + p.note) % 12)] == 0) continue;
                const int shift = (int) std::lround (p.hz / perBin);
                const auto turn = std::polar (1.0, 2 * pi * std::fmod (p.hz * t, 1.0));
                near (p, [&] (int k, double w)
                {
                    if (whose[(size_t) k] <= 0) return;
                    const auto x = in[(size_t) k] * (float) (w / whose[(size_t) k]);
                    out[(size_t) k] -= x;
                    if (k + shift > 0 && k + shift < half) out[(size_t) (k + shift)] += std::complex<float> (std::complex<double> (x) * turn);
                });
            }
            for (int k = 1; k < half; ++k) out[(size_t) (size - k)] = std::conj (out[(size_t) k]);
            audiotools::fft (out, true);
            for (int i = 0; i < size; ++i)
                if (const long s = at - half + i; s >= 0 && s < samples)
                    made[(size_t) c][(size_t) s] += (float) (out[(size_t) ((i + half) % size)].real() * window[(size_t) i] / overlap);
        }
    }
    for (int c = 0; c < numChannels; ++c) for (int i = 0; i < samples; ++i) channels[c][i] += made[(size_t) c][(size_t) i];
}
}
