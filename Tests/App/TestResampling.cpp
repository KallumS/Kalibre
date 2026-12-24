// Sounds brought to another rate, and long ones (decision 0218): tones and clicks whose
// answers are known, through the resampler itself and through everything that uses it.
#include "Check.h"
#include "AudioFiles.h"
#include "AudioFormats.h"
#include "ClipLauncherDevice.h"
#include "DrumMachine.h"
#include "Files.h"
#include "LibraryView.h"
#include "Maths.h"
#include "Mp3Writer.h"
#include "PreviewPlayer.h"
#include "Resampler.h"
#include "TempoMap.h"
#include "Warp.h"

#include <cmath>
#include <functional>
#include <vector>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
using Buffer = kf::audio::Buffer<float>;

File folder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Resampling");
    f.createDirectory();
    return f;
}

Buffer tone (double hz, double rate, double seconds, double level = 0.5)
{
    Buffer b (2, (int) (seconds * rate));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < 2; ++c) b.setSample (c, i, (float) (level * std::sin (2.0 * kf::pi<double> * hz * i / rate)));
    return b;
}

File wav (const Buffer& b, double rate, const char* name)
{
    const auto f = folder().getChildFile (name);
    f.deleteFile();
    auto w = audiofile::floatWav (f, rate, 2);
    CHECK (w != nullptr && audiofile::write (*w, b, 0, b.getNumSamples()));
    return f;
}

// How loud the tone is and how loud everything else, in dB beside the tone that went in; the
// ends, where it starts and stops, left out.
struct Heard { double level, added; };
Heard heard (const float* x, int n, double hz, double rate, double went = 0.5)
{
    const int from = n / 8, to = n - n / 8;
    double sx = 0, cx = 0, ss = 0, cc = 0, sc = 0;
    for (int i = from; i < to; ++i)
    {
        const double a = 2.0 * kf::pi<double> * hz * i / rate, s = std::sin (a), c = std::cos (a);
        sx += x[i] * s; cx += x[i] * c; ss += s * s; cc += c * c; sc += s * c;
    }
    const double d = ss * cc - sc * sc, A = (sx * cc - cx * sc) / d, B = (cx * ss - sx * sc) / d;
    double left = 0;
    for (int i = from; i < to; ++i)
    {
        const double a = 2.0 * kf::pi<double> * hz * i / rate, e = x[i] - A * std::sin (a) - B * std::cos (a);
        left += e * e;
    }
    return { 20.0 * std::log10 (std::sqrt (A * A + B * B) / went + 1.0e-12), 10.0 * std::log10 (2.0 * left / (to - from) / (went * went) + 1.0e-24) };
}
double loudest (const float* x, int n, double went = 0.5)
{
    double most = 0;
    for (int i = n / 8; i < n - n / 8; ++i) most = std::max (most, (double) std::abs (x[i]));
    return 20.0 * std::log10 (most / went + 1.0e-12);
}
int peakAt (const float* x, int n)
{
    int at = 0;
    for (int i = 0; i < n; ++i) if (std::abs (x[i]) > std::abs (x[at])) at = i;
    return at;
}
} // namespace

TEST ("resampling (0218): tones to 20 kHz come through at their own level with nothing added, between every pair of rates; what's too high is gone, not folded down")
{
    double worstLevel = 0, worstAdded = -300, worstGone = -300;
    for (const auto& [in, out] : std::vector<std::pair<double, double>> { { 44100, 48000 }, { 48000, 44100 }, { 96000, 48000 }, { 48000, 96000 }, { 192000, 44100 }, { 88200, 48000 }, { 44100.5, 48000 } })
    {
        const kf::dsp::Resampler r (in, out);
        for (const double hz : { 30.0, 1000.0, 5000.0, 10000.0, 15000.0, 18000.0, 20000.0, 25000.0, 30000.0, 45000.0 })
        {
            if (hz > in * 0.5) continue;
            const auto b = tone (hz, in, 0.12);
            std::vector<float> got ((size_t) r.outputFor (b.getNumSamples()));
            r.process (b.getReadPointer (0), b.getNumSamples(), got.data(), (std::int64_t) got.size());
            if (hz < out * 0.5)
            {
                if (hz > 20000) continue;   // on the slope at some rates
                const auto h = heard (got.data(), (int) got.size(), hz, out);
                worstLevel = std::max (worstLevel, std::abs (h.level));
                worstAdded = std::max (worstAdded, h.added);
            }
            else worstGone = std::max (worstGone, loudest (got.data(), (int) got.size()));
        }
    }
    std::printf ("    levels within %.4f dB; added at most %.1f dB; too high, left at %.1f dB\n", worstLevel, worstAdded, worstGone);
    CHECK (worstLevel < 0.01);
    CHECK (worstAdded < -110.0);
    CHECK (worstGone < -110.0);
}

TEST ("resampling (0218): a click stays at its moment, to the sample, an hour in too; a steady level stays that level; the same rate is the same samples")
{
    for (const auto& [in, out] : std::vector<std::pair<int, int>> { { 441, 480 }, { 480, 441 }, { 960, 480 } })
    {
        std::vector<float> x ((size_t) in * 3601);
        x[(size_t) in * 3600] = 1.0f;
        const kf::dsp::Resampler r (in, out);
        std::vector<float> y ((size_t) r.outputFor ((std::int64_t) x.size()));
        CHECK_EQ (y.size(), (size_t) out * 3601);
        r.process (x.data(), (std::int64_t) x.size(), y.data(), (std::int64_t) y.size());
        CHECK_EQ (peakAt (y.data(), (int) y.size()), out * 3600);
    }
    std::vector<float> flat (4000, 0.25f), got (4000);
    kf::dsp::Resampler (44100, 48000).process (flat.data(), 4000, got.data(), 4000);
    for (int i = 1000; i < 3000; ++i) CHECK (std::abs (got[(size_t) i] - 0.25f) < 1.0e-6f);
    const auto b = tone (997, 48000, 0.05);
    kf::dsp::Resampler (48000, 48000).process (b.getReadPointer (0), b.getNumSamples(), got.data(), b.getNumSamples());
    for (int i = 0; i < b.getNumSamples(); ++i) CHECK (got[(size_t) i] == b.getSample (0, i));
}

TEST ("resampling (0218): a clip, a drum, a launcher's clip, a sound heard in the browser and an MP3 at another rate than the song's are clean, and come on time")
{
    // Each reads a file at `rate`.
    const auto reads = std::vector<std::pair<const char*, std::function<Buffer (const File&, double)>>> {
        { "a clip", [] (const File& f, double rate) { AudioCache cache; cache.setSampleRate (rate); const auto a = cache.file (f); return a != nullptr ? a->buffer : Buffer(); } },
        { "a drum", [] (const File& f, double rate) { String e; const auto b = readDrumSound (f.getFullPathName().toStdString(), rate, e); return b != nullptr ? *b : Buffer(); } },
        { "a launcher's clip", [] (const File& f, double rate) { String e; const auto b = ClipLauncherProcessor::readSound (f.getFullPathName(), rate, e); return b != nullptr ? *b : Buffer(); } },
        { "heard in the browser", [] (const File& f, double rate) { library::Item i; i.path = f.getFullPathName().toStdString(); const auto b = PreviewPlayer::render (i, false, 0, rate); return b != nullptr ? *b : Buffer(); } } };
    const auto high = wav (tone (15000, 44100, 0.4), 44100, "15k.wav"), tooHigh = wav (tone (30000, 96000, 0.4), 96000, "30k.wav");
    Buffer click (2, 44100);
    click.clear();
    for (int c = 0; c < 2; ++c) click.setSample (c, 22050, 0.9f);
    const auto clicked = wav (click, 44100, "click.wav");
    for (const auto& [name, read] : reads)
    {
        const auto a = read (high, 48000), b = read (tooHigh, 48000), k = read (clicked, 48000);
        CHECK (a.getNumSamples() > 19000 && b.getNumSamples() > 19000 && k.getNumSamples() > 47000);
        if (a.getNumSamples() == 0 || b.getNumSamples() == 0 || k.getNumSamples() == 0) continue;
        const auto h = heard (a.getReadPointer (0), a.getNumSamples(), 15000, 48000);
        const double gone = loudest (b.getReadPointer (1), b.getNumSamples());
        std::printf ("    %s: 15 kHz %.3f dB, added %.1f dB; 30 kHz at 96 left at %.1f dB; the click %d late\n", name, h.level, h.added, gone, peakAt (k.getReadPointer (0), k.getNumSamples()) - 24000);
        CHECK (std::abs (h.level) < 0.01);
        CHECK (h.added < -110.0);
        CHECK (gone < -110.0);
        CHECK_EQ (peakAt (k.getReadPointer (0), k.getNumSamples()), 24000);
    }
    // A song at 96 kHz as an MP3 (48 kHz, the most there is): what can't be in it doesn't come back as another note.
    const auto mp3 = folder().getChildFile ("high.mp3");
    mp3.deleteFile();
    String error;
    CHECK (writeMp3 (mp3, tone (30000, 96000, 1.0), 96000, {}, 320, error));
    auto r = audiofile::open (mp3);
    CHECK (r != nullptr);
    if (r == nullptr) return;
    Buffer back (2, (int) r->lengthInSamples);
    audiofile::read (*r, back, 0, back.getNumSamples(), 0, true, true);
    std::printf ("    an MP3: 30 kHz left at %.1f dB\n", loudest (back.getReadPointer (0), back.getNumSamples()));
    CHECK (loudest (back.getReadPointer (0), back.getNumSamples()) < -90.0);
}

TEST ("resampling (0218): Repitch is as clean as a tape: a tone read slower or faster is one tone, and one gone too high is gone")
{
    TempoMap tempo;
    for (const auto& [hz, bpm] : std::vector<std::pair<double, double>> { { 1000, 60 }, { 10000, 60 }, { 10000, 90 }, { 1000, 180 }, { 10000, 180 }, { 18000, 180 }, { 18000, 240 } })
    {
        CachedAudio src;
        src.sampleRate = 48000;
        src.buffer = tone (hz, 48000, 1.0);
        Clip c;
        c.kind = Clip::Kind::Audio;
        c.length = PPQ * 2;
        c.audio.sourceBpm = 120;
        c.audio.warp = WarpMode::Repitch;
        tempo.setTempoAt (0, bpm);
        const auto got = AudioCache::render (src, c, tempo, 48000);
        const auto* x = got->buffer.getReadPointer (0);
        const int n = got->buffer.getNumSamples();
        const double now = hz * bpm / 120.0;
        if (now > 24000)
        {
            std::printf ("    %.0f Hz at %.0f: left at %.1f dB\n", hz, bpm, loudest (x, n));
            CHECK (loudest (x, n) < -100.0);
            continue;
        }
        const auto h = heard (x, n, now, 48000);
        std::printf ("    %.0f Hz at %.0f: %.3f dB, added %.1f dB\n", hz, bpm, h.level, h.added);
        CHECK (std::abs (h.level) < 0.05);
        CHECK (h.added < -100.0);
    }
}

TEST ("long files (0218): a file longer than half an hour is there to its end")
{
    // 45 minutes, a click at 40; at 1 kHz, so it's small.
    const auto f = folder().getChildFile ("long.wav");
    f.deleteFile();
    {
        Buffer b (2, 1000 * 60 * 45);
        b.clear();
        for (int c = 0; c < 2; ++c) b.setSample (c, 1000 * 60 * 40, 0.5f);
        auto w = audiofile::floatWav (f, 1000, 2);
        CHECK (w != nullptr && audiofile::write (*w, b, 0, b.getNumSamples()));
    }
    AudioCache cache;
    cache.setSampleRate (1000);
    const auto a = cache.file (f);
    CHECK (a != nullptr);
    if (a == nullptr) return;
    CHECK_EQ (a->buffer.getNumSamples(), 1000 * 60 * 45);
    CHECK (a->buffer.getNumSamples() > 1000 * 60 * 40 && a->buffer.getSample (0, 1000 * 60 * 40) == 0.5f);
    f.deleteFile();
}
