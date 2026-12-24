// enc in.f32 rate kbps out.mp3 [shine16]: 32-bit floats, two channels in turn, through Kalibre's encoder.
#include "Mp3Encoder.h"
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include <cmath>
int main (int c, char** v)
{
    auto* f = std::fopen (v[1], "rb"); std::vector<float> x; float b[4096]; size_t n;
    while ((n = std::fread (b, 4, 4096, f)) > 0) x.insert (x.end(), b, b + n);
    kf::audio::Mp3Encoder::Settings s; s.sampleRate = std::atoi (v[2]); s.kbps = std::atoi (v[3]);
    kf::audio::Mp3Encoder e (s); const int p = e.samplesPerPass();
    auto* o = std::fopen (v[4], "wb"); const size_t len = x.size() / 2; x.resize (x.size() + 8 * p);
    const auto put = [o] (std::span<const std::uint8_t> d) { std::fwrite (d.data(), 1, d.size(), o); };
    for (size_t at = 0; at < len + 1100; at += p)
    {
#ifdef FLOATS
        std::vector<float> l (p), r (p); for (int i = 0; i < p; ++i) { l[i] = std::clamp (x[2 * (at + i)], -1.f, 1.f); r[i] = std::clamp (x[2 * (at + i) + 1], -1.f, 1.f); }
        const float* ch[2] { l.data(), r.data() };
#else
        std::vector<std::int16_t> l (p), r (p); for (int i = 0; i < p; ++i) { l[i] = (std::int16_t) std::lround (std::clamp (x[2 * (at + i)], -1.f, 1.f) * 32767); r[i] = (std::int16_t) std::lround (std::clamp (x[2 * (at + i) + 1], -1.f, 1.f) * 32767); }
        const std::int16_t* ch[2] { l.data(), r.data() };
#endif
        put (e.encode (ch));
    }
    put (e.flush());
}
