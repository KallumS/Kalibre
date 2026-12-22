// The fader's quick ways (decision 0203) held to its sample-by-sample way: the same sound to
// the bit, the same meters.
#include "Check.h"
#include "Gain.h"
#include "TrackProcessors.h"

#include <cmath>
#include <cstring>
#include <random>
#include <vector>

using namespace kal;

namespace
{
// The stereo fader as it was before 0203, every sample stepped through.
struct Plain
{
    kf::audio::Smoothed<float> gain { 1.0f }, left { 1.0f }, right { 1.0f };
    double meanL = 0, meanR = 0;
    float peakL = 0, peakR = 0, rmsL = 0, rmsR = 0, level = 0;
    bool fresh = true;
    Plain() { gain.reset (48000.0, 0.02); }
    void play (float* l, float* r, int n, float db, float pan, bool audible, bool invert, bool mono)
    {
        float g = audible ? kf::audio::decibelsToGain (db, -100.0f) : 0.0f;
        if (invert) g = -g;
        const auto [pl, pr] = panGains (std::clamp (pan, -1.0f, 1.0f));
        if (fresh) { fresh = false; gain.setCurrentAndTargetValue (g); left.setCurrentAndTargetValue (pl); right.setCurrentAndTargetValue (pr); }
        gain.setTargetValue (g);
        left.setTargetValue (pl);
        right.setTargetValue (pr);
        float ml = 0, mr = 0;
        for (int i = 0; i < n; ++i)
        {
            float a = l[i], c = r[i];
            if (mono) a = c = (a + c) * 0.5f;
            const float s = gain.getNextValue();
            l[i] = a * s * left.getNextValue();
            r[i] = c * s * right.getNextValue();
            ml = std::max (ml, std::abs (l[i]));
            mr = std::max (mr, std::abs (r[i]));
        }
        peakL = std::max (peakL, ml);
        peakR = std::max (peakR, mr);
        level = std::max (ml, mr);
        double sl = 0, sr = 0;
        for (int i = 0; i < n; ++i) { sl += (double) l[i] * l[i]; sr += (double) r[i] * r[i]; }
        const double k = 1.0 - std::exp (-(double) n / (48000.0 * 0.3));
        meanL += (sl / n - meanL) * k;
        meanR += (sr / n - meanR) * k;
        rmsL = (float) std::sqrt (meanL);
        rmsR = (float) std::sqrt (meanR);
    }
};
} // namespace

TEST ("fader (0203): silence, a level standing still and one on the move come out as stepping through every sample gives, to the bit, meters too")
{
    Fader fader;
    fader.prepareToPlay (48000.0, 512);
    Plain plain;
    std::mt19937 random (203);
    const auto upTo = [&] (int n) { return (int) (random() % (unsigned) n); };
    kf::midi::Buffer midi;
    float db = 0, pan = 0;
    bool audible = true, invert = false, mono = false;
    int different = 0, metersOff = 0;
    for (int b = 0; b < 6000; ++b)
    {
        // Long stretches with nothing touched, so the level comes to rest.
        if (upTo (40) == 0)
            switch (upTo (6))
            {
                case 0: db = (float) upTo (660) / 10.0f - 60.0f; break;
                case 1: pan = (float) upTo (201) / 100.0f - 1.0f; break;
                case 2: audible = ! audible; break;
                case 3: invert = ! invert; break;
                case 4: mono = ! mono; break;
                default: db = 0; pan = 0; audible = true; break;
            }
        fader.volumeDb = db;
        fader.pan = pan;
        fader.audible = audible;
        fader.phaseInvert = invert;
        fader.mono = mono;
        const int n = b % 7 == 0 ? 1 + upTo (512) : 64;
        const int kind = b / 50 % 4;   // sound, silence, sound on one side, very quiet sound
        kf::audio::Buffer<float> sound (8, n);
        sound.clear();
        std::vector<float> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i)
        {
            const float x = (float) upTo (20001) / 10000.0f - 1.0f, y = (float) upTo (20001) / 10000.0f - 1.0f;
            l[(size_t) i] = kind == 1 ? 0.0f : kind == 3 ? x * 1.0e-9f : x;
            r[(size_t) i] = kind == 0 ? y : kind == 3 ? -y * 1.0e-9f : 0.0f;
            sound.setSample (0, i, l[(size_t) i]);
            sound.setSample (1, i, r[(size_t) i]);
            for (int c = 2; c < 8; ++c) sound.setSample (c, i, 0.25f);   // what's past the second is cleared
        }
        fader.processBlock (sound, midi);
        plain.play (l.data(), r.data(), n, db, pan, audible, invert, mono);
        different += std::memcmp (sound.getReadPointer (0), l.data(), sizeof (float) * (size_t) n) != 0
                  || std::memcmp (sound.getReadPointer (1), r.data(), sizeof (float) * (size_t) n) != 0;
        for (int c = 2; c < 8; ++c) for (int i = 0; i < n; ++i) different += sound.getSample (c, i) != 0.0f;
        metersOff += fader.peakL.load() != plain.peakL || fader.peakR.load() != plain.peakR || fader.level.load() != plain.level
                  || fader.rmsL.load() != plain.rmsL || fader.rmsR.load() != plain.rmsR;
        if (b % 16 == 0) { fader.takePeak (0); fader.takePeak (1); plain.peakL = plain.peakR = 0; }
    }
    CHECK_EQ (different, 0);
    CHECK_EQ (metersOff, 0);
}
