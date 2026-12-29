#include "Maths.h"
#include "TrackProcessors.h"
#include "Messages.h"
#include "Threads.h"
#include "ParallelGraph.h"
#include "AudioFiles.h"

#include "Edit.h"
#include "Surround.h"

namespace kal
{

//==============================================================================
namespace
{
// The loudest of a block, `most` to begin with; one that's not a number is passed over, as
// std::max does. In eights, so the processor takes several at a time.
float loudestOf (const float* x, int n, float most)
{
    float each[8] { most, most, most, most, most, most, most, most };
    int i = 0;
    for (; i + 8 <= n; i += 8)
        for (int k = 0; k < 8; ++k) { const float a = std::fabs (x[i + k]); each[k] = each[k] < a ? a : each[k]; }
    for (; i < n; ++i) { const float a = std::fabs (x[i]); each[0] = each[0] < a ? a : each[0]; }
    for (int k = 1; k < 8; ++k) each[0] = each[0] < each[k] ? each[k] : each[0];
    return each[0];
}
} // namespace

// Where a surround mix's track is among the speakers: worked out again only when it's moved.
void Fader::place (SurroundFormat f, float p, bool atOnce)
{
    const float front = frontBack.load();
    if (! atOnce && (int) f == placedFormat && p == placedPan && front == placedFront) return;
    placedFormat = (int) f; placedPan = p; placedFront = front;
    loudnessWeights = surround::loudnessWeights (f);
    const auto point = surround::gains (f, p, front);
    const auto two = surround::sides (f, p, front);
    const auto set = [atOnce] (auto& to, const std::array<float, 8>& from)
    {
        for (size_t ch = 0; ch < 8; ++ch) if (atOnce) to[ch].setCurrentAndTargetValue (from[ch]); else to[ch].setTargetValue (from[ch]);
    };
    set (speaker, point);
    set (speakerL, two.left);
    set (speakerR, two.right);
}

// A track among a surround mix's speakers (0040). What's the same on both its sides is a point;
// a stereo sound's left and right are each put where they belong, not mixed into one (0228: one
// only on its left came out 6 dB quieter than in a stereo song, and opposite sides vanished).
// Each side alone is as loud, beside a sound in the middle, as in a stereo song. Which it is, is
// heard: a sound becomes stereo the moment its sides differ, and a point again only after a
// second of being the same, or of silence, so nothing moves about as it plays.
void Fader::placeSides (kf::audio::Buffer<float>& b, int chans, int n)
{
    constexpr float half = 0.70710678f;
    const int aSecond = (int) sampleRate;
    const float step = (float) (1.0 / std::max (1.0, 0.01 * sampleRate));
    const bool onePoint = mono.load();
    for (int i = 0; i < n; ++i)
    {
        const float g = smoothedGain.getNextValue(), l = b.getSample (0, i), r = b.getSample (1, i);
        const float loud = std::max (std::abs (l), std::abs (r));
        if (onePoint) sidesWanted = 0;
        else if (loud > 1.0e-6f)
        {
            const bool differ = std::abs (l - r) > loud * 0.001f;
            if (differ) { sidesWanted = 1; sameFor = 0; }
            else if (quietFor >= aSecond || ++sameFor > aSecond) sidesWanted = 0;
            if (quietFor >= aSecond) sidesNow = (float) sidesWanted;   // it begins there
            quietFor = 0;
        }
        else if (quietFor < aSecond) ++quietFor;
        const auto to = (float) sidesWanted;
        if (sidesNow < to) sidesNow = std::min (to, sidesNow + step);
        else if (sidesNow > to) sidesNow = std::max (to, sidesNow - step);
        const float m = (l + r) * 0.5f * g, one = 1.0f - sidesNow, two = sidesNow * half * g;
        for (int ch = 0; ch < chans; ++ch)
        {
            const auto c = (size_t) ch;
            const float at = speaker[c].getNextValue(), left = speakerL[c].getNextValue(), right = speakerR[c].getNextValue();
            b.getWritePointer (ch)[i] = sidesNow <= 0 ? m * at : m * at * one + (l * left + r * right) * two;
        }
    }
}

void Fader::processBlock (kf::audio::Buffer<float>& b, kf::midi::Buffer& m)
{
    // What comes out goes to the analysers too, once the block is done.
    struct Tap
    {
        Fader& f; kf::audio::Buffer<float>& b;
        ~Tap()
        {
            if (! f.tap.load() || b.getNumChannels() < 2) return;
            int w = f.tapWrite.load();
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                f.tapL[(size_t) w].store (b.getSample (0, i), std::memory_order_relaxed);
                f.tapR[(size_t) w].store (b.getSample (1, i), std::memory_order_relaxed);
                w = (w + 1) % tapSize;
            }
            f.tapWrite = w;
        }
    } tapOnExit { *this, b };
    m.clear();
    const int n = b.getNumSamples();
    if (b.getNumChannels() < 2) return;
    const float autoVol = automatedVolume.load();
    const float autoPan = automatedPan.load();
    const float db = std::isnan (autoVol) ? volumeDb.load() : autoVol;
    const float p = std::clamp (std::isnan (autoPan) ? pan.load() : autoPan, -1.0f, 1.0f);
    const auto fmt = (SurroundFormat) format.load();
    const bool stereo = ! (fmt != SurroundFormat::Stereo && b.getNumChannels() >= surround::channels (fmt));
    // A mute lane drawn sample by sample (0089): the fader's own level, cut on the very sample.
    const bool mutePerSample = muteCurveSamples.exchange (0) == n && stereo && automatedMute.load() >= 0;
    float gain = audible && (mutePerSample || automatedMute.load() != 1) ? gainOf (db) : 0.0f;
    if (phaseInvert) gain = -gain;
    lastGain = gain;
    if (fresh || snap.exchange (false))
    {
        fresh = false;
        const auto [fl, fr] = panGains (p);
        smoothedGain.setCurrentAndTargetValue (gain);
        smoothedL.setCurrentAndTargetValue (fl);
        smoothedR.setCurrentAndTargetValue (fr);
        if (! stereo) place (fmt, p, true);
        sidesWanted = 0; sidesNow = 0; sameFor = 0;
        quietFor = std::numeric_limits<int>::max() / 2;
    }
    if (fmt != SurroundFormat::Stereo && b.getNumChannels() >= surround::channels (fmt))
    {
        // Surround: a bus passes every channel at its level; a track is placed among the speakers.
        const int chans = surround::channels (fmt);
        smoothedGain.setTargetValue (gain);
        place (fmt, p, false);
        if (bus.load())
            for (int i = 0; i < n; ++i)
            {
                const float g = smoothedGain.getNextValue();
                for (int ch = 0; ch < chans; ++ch) b.getWritePointer (ch)[i] *= g;
            }
        else placeSides (b, chans, n);
        float pk[2] {};
        for (int i = 0; i < n; ++i)
        {
            pk[0] = std::max (pk[0], std::abs (b.getSample (0, i)));
            pk[1] = std::max (pk[1], std::abs (b.getSample (1, i)));
        }
        for (int ch = chans; ch < b.getNumChannels(); ++ch) b.clear (ch, 0, n);
        float old = peakL.load();
        while (pk[0] > old && ! peakL.compare_exchange_weak (old, pk[0])) {}
        old = peakR.load();
        while (pk[1] > old && ! peakR.compare_exchange_weak (old, pk[1])) {}
        level = std::max (pk[0], pk[1]);
        if (measureLoudness.load()) measure (b, chans, n);
        return;
    }
    for (int ch = 2; ch < b.getNumChannels(); ++ch) b.clear (ch, 0, n);
    // Constant power, sine curves: 0 dB in the middle (exactly 1, so it is
    // neutral), +3 dB fully to one side.
    if (! (p == panWas)) { panWas = p; pansWere = panGains (p); }
    const auto [panL, panR] = pansWere;
    smoothedGain.setTargetValue (gain);
    smoothedL.setTargetValue (panL);
    smoothedR.setTargetValue (panR);

    // Volume and pan automation, sample by sample, when the Source has drawn this block's curves.
    const int curve = volumeCurveSamples.exchange (0);
    const bool perSample = curve == n && ! std::isnan (autoVol) && audible && (mutePerSample || automatedMute.load() != 1);
    const bool panPerSample = panCurveSamples.exchange (0) == n && ! std::isnan (autoPan);
    const float sign = phaseInvert ? -1.0f : 1.0f;

    auto* l = b.getWritePointer (0);
    auto* r = b.getWritePointer (1);
    float pl = 0, pr = 0;
    // Nothing on the move, as a fader nearly always is (0203): the same three numbers for every
    // sample, so the processor takes several samples at a time. What comes out is the same to
    // the bit (the test "fader (0203)").
    const bool still = ! perSample && ! panPerSample && ! mutePerSample && ! smoothedGain.isSmoothing() && ! smoothedL.isSmoothing() && ! smoothedR.isSmoothing();
    if (still)
    {
        const float g = smoothedGain.getTargetValue(), gl = smoothedL.getTargetValue(), gr = smoothedR.getTargetValue();
        if (mono) for (int i = 0; i < n; ++i) l[i] = r[i] = (l[i] + r[i]) * 0.5f;
        for (int i = 0; i < n; ++i) l[i] = l[i] * g * gl;
        for (int i = 0; i < n; ++i) r[i] = r[i] * g * gr;
        pl = loudestOf (l, n, 0.0f);
        pr = loudestOf (r, n, 0.0f);
    }
    // A lane standing still at a level asks for the same gain again and again: worked out once.
    float dbWas = std::numeric_limits<float>::quiet_NaN(), gainThere = 0;
    for (int i = 0; ! still && i < n; ++i)
    {
        float a = l[i], c = r[i];
        if (mono) a = c = (a + c) * 0.5f;
        if (perSample && ! (volumeCurve[(size_t) i] == dbWas)) { dbWas = volumeCurve[(size_t) i]; gainThere = kf::audio::decibelsToGain (dbWas, -100.0f); }
        float g = perSample ? sign * gainThere : smoothedGain.getNextValue();
        if (mutePerSample && muteCurve[(size_t) i] != 0) g = 0.0f;
        if (panPerSample)
        {
            const auto [gl, gr] = panGains (panCurve[(size_t) i]);
            l[i] = a * g * gl;
            r[i] = c * g * gr;
        }
        else
        {
            l[i] = a * g * smoothedL.getNextValue();
            r[i] = c * g * smoothedR.getNextValue();
        }
        pl = std::max (pl, std::abs (l[i]));
        pr = std::max (pr, std::abs (r[i]));
    }
    if (panPerSample)
    {
        const auto [gl, gr] = panGains (panCurve[(size_t) n - 1]);
        smoothedL.setCurrentAndTargetValue (gl);
        smoothedR.setCurrentAndTargetValue (gr);
    }
    if (perSample)
    {
        const float end = sign * kf::audio::decibelsToGain (volumeCurve[(size_t) n - 1], -100.0f);
        smoothedGain.setCurrentAndTargetValue (end);
        lastGain = end;
    }
    if (mutePerSample && muteCurve[(size_t) n - 1] != 0) lastGain = 0.0f;
    // The meters keep the highest since they were last read.
    float old = peakL.load();
    while (pl > old && ! peakL.compare_exchange_weak (old, pl)) {}
    old = peakR.load();
    while (pr > old && ! peakR.compare_exchange_weak (old, pr)) {}
    level = std::max (pl, pr);
    // RMS over about 300 ms: a block's mean square into a running average.
    if (n > 0)
    {
        double sl = 0, sr = 0;
        if (pl > 0 || pr > 0 || ! still)
            for (int i = 0; i < n; ++i) { sl += (double) l[i] * l[i]; sr += (double) r[i] * r[i]; }
        if (averagedOver != n) { averagedOver = n; averageShare = 1.0 - std::exp (-(double) n / (sampleRate > 0 ? sampleRate * 0.3 : 14400.0)); }
        const double k = averageShare;
        meanL += (sl / n - meanL) * k;
        meanR += (sr / n - meanR) * k;
        rmsL = (float) std::sqrt (meanL);
        rmsR = (float) std::sqrt (meanR);
    }
    if (measureLoudness.load()) measure (b, 2, n);
}

//==============================================================================
TrackSource::TrackSource (Shared& s, Id track)
    : trackId (track), shared (s)
{
    // The writing thread starts with the first recording, not here: with thousands of
    // tracks, a thread each sat idle, and stopping them all took minutes on Windows (0175).
}

TrackSource::~TrackSource()
{
    letGoOfWriter();
    writer.reset();
}

// An export starts clean (0097), its modulators too: one with Sync off went on from where it was
// left, so no two exports were the same (0228).
void TrackSource::reset() { startModulatorsAfresh(); }

void TrackSource::startModulatorsAfresh()
{
    for (auto& r : runners) r.reset();
    modulatorsFresh = true;
}

void TrackSource::prepareToPlay (double r, int block)
{
    rate = r;
    live.setSize (2, block);
    place.prepare (block);
    mixPlace.prepare (block);
    mixL.assign ((size_t) kf::largest (block, 8192), 0.0);
    mixR.assign ((size_t) kf::largest (block, 8192), 0.0);
    for (auto& r : runners) r.prepare (rate);
    modValues.assign ((size_t) kf::largest (block, 8192), 0.0f);
    modCuts.assign ((size_t) kf::largest (block, 8192), 0);
    modulatorsFresh = true;
    if (keeping) history.setSize (2, (int) (rate * 60));
}

void TrackSource::keepInput (bool keep)
{
    if (keep && history.getNumSamples() == 0)
    {
        history.setSize (2, (int) (kf::largest (8000.0, rate) * 60));
        history.clear();
        historyWrite = 0;
    }
    keeping = keep;
}

kf::audio::Buffer<float> TrackSource::recentInput (double seconds) const
{
    const int size = history.getNumSamples();
    const int n = kf::smallest (size, (int) (seconds * rate));
    kf::audio::Buffer<float> out (2, kf::largest (0, n));
    const int end = historyWrite.load();
    for (int i = 0; i < n; ++i)
    {
        const int p = (end - n + i + size) % size;
        out.setSample (0, i, history.getSample (0, p));
        out.setSample (1, i, history.getSample (1, p));
    }
    return out;
}

bool TrackSource::startRecording (const kf::File& f, double rate)
{
    // Recordings are 32-bit float WAV, as all Kalibre's own audio (decision 0079).
    return startRecording (audiofile::floatWav (f, rate, 2), f);
}

TrackSource::RecordingTrouble TrackSource::recordingTrouble() const
{
    if (writer == nullptr) return lastTrouble;
    return { writer->failed(), (double) writer->lost() / writerRate };
}

// The audio thread says it's using the writer before it looks whether it may, and this
// says it may not before looking whether it is: one of the two always sees the other.
void TrackSource::letGoOfWriter()
{
    writing = false;
    while (inWriter.load()) kf::Thread::sleep (1);
}

bool TrackSource::startRecording (std::unique_ptr<kf::audio::Writer> w, const kf::File& f)
{
    letGoOfWriter();
    writer.reset();
    lastTrouble = {};
    if (! w) return false;
    recordFile = f;
    writerRate = w->getSampleRate() > 0 ? w->getSampleRate() : 48000.0;
    recordStart = recordLead = 0;
    recordBegun = false;
    writer = std::make_unique<kf::audio::ThreadedWriter> (std::move (w), 1 << 17);
    writing = true;
    return true;
}

kf::File TrackSource::stopRecording()
{
    letGoOfWriter();
    if (writer != nullptr)
    {
        const bool whole = writer->finish();
        lastTrouble = { ! whole, (double) writer->lost() / writerRate };
        writer.reset();
    }
    return recordFile;
}

void TrackSource::caught (const kf::midi::Buffer& midi, bool fromOutput)
{
    const auto& clock = shared.now();
    if (! recordOutput.load (std::memory_order_relaxed) || ! clock.recording || ! clock.playing) return;
    for (const auto m : midi)
    {
        if (m.numBytes > 3 || m.numBytes <= 0 || m.data[0] == 0xf0) continue;   // a system exclusive, or longer: not kept
        int s1, n1, s2, n2;
        tappedFifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 + n2 == 0) { midiLost.fetch_add (1, std::memory_order_relaxed); continue; }
        auto& slot = tapped[(size_t) (n1 > 0 ? s1 : s2)];
        slot.seconds = clock.secondsAt (m.samplePosition);
        for (int i = 0; i < 3; ++i) slot.bytes[i] = i < m.numBytes ? m.data[i] : 0;
        slot.fromOutput = fromOutput;
        tappedFifo.finishedWrite (1);
    }
}

void TrackSource::stopAll (kf::midi::Buffer& midi, int at)
{
    waitingCount = 0;      // notes played late that hadn't started yet: not now
    skipped.fill (0);
    for (int ch = 0; ch < 16; ++ch)
    {
        bool any = false;
        for (int note = 0; note < 128; ++note)
        {
            auto& count = sounding[(size_t) (ch * 128 + note)];
            if (count > 0)
            {
                const std::uint8_t off[] { (std::uint8_t) (0x80 | ch), (std::uint8_t) note, 0 };
                midi.addEvent (off, 3, at);
                count = 0;
                any = true;
            }
        }
        const std::uint8_t pedalUp[] { (std::uint8_t) (0xB0 | ch), 64, 0 };
        if (any || pedalDown[(size_t) ch]) midi.addEvent (pedalUp, 3, at);   // held notes' keys may all be up already
        pedalDown[(size_t) ch] = false;
    }
}

// Sends one message, keeping count of the notes sounding so each is ended once.
void TrackSource::emit (const Data& d, const std::uint8_t* bytes, int size, int at, kf::midi::Buffer& midi)
{
    // Only within the room the graph made for this block (stage 2, layer 5): the rest
    // is left out and counted, not made room for on the audio thread.
    if (! midiFits (midi, size)) { midiDropped.fetch_add (1, std::memory_order_relaxed); return; }
    const int status = bytes[0] & 0xF0, ch = bytes[0] & 15;
    if (status == 0x90 && bytes[2] > 0)
    {
        if (! d.audible) return;
        ++sounding[(size_t) (ch * 128 + bytes[1])];
    }
    else if (status == 0x80 || status == 0x90)
    {
        auto& c = sounding[(size_t) (ch * 128 + bytes[1])];
        if (c == 0) return;
        --c;
    }
    if (status == 0xB0 && bytes[1] == 64) pedalDown[(size_t) ch] = bytes[2] >= 64;
    midi.addEvent (bytes, size, at);
}

void mixRegion (const playback::AudioRegion& r, const kf::audio::Buffer<float>& buf, double rate,
                long long first, int length, double* mixL, double* mixR)
{
    if (buf.getNumChannels() == 0) return;
    const auto kStart = (long long) std::llround (r.startSeconds * rate), kEnd = (long long) std::llround (r.endSeconds * rate);
    const double shift = r.sourceSeconds * rate - r.startSeconds * rate;
    const double regionLength = r.endSeconds - r.startSeconds;
    const bool plainGain = r.gain == 1.0 && r.fadeIn <= 0 && r.fadeOut <= 0;
    const auto* l = buf.getReadPointer (0);
    const auto* rr = buf.getReadPointer (kf::smallest (1, buf.getNumChannels() - 1));
    const int s0 = (int) kf::limit<long long> (0, length, kStart - first), s1 = (int) kf::limit<long long> (0, length, kEnd - first);
    for (int s = s0; s < s1; ++s)
    {
        const long long k = first + s;
        const auto p = (long long) std::llround ((double) k + shift);
        if (p < 0 || p >= buf.getNumSamples()) continue;
        double g = 1.0;
        if (! plainGain)
        {
            const double into = (double) k / rate - r.startSeconds;
            g = r.gain * playback::fadeGain (into, r.fadeIn) * playback::fadeGain (regionLength - into, r.fadeOut);
        }
        mixL[s] += g * (double) l[p];
        mixR[s] += g * (double) rr[p];
    }
}

// The song's changed as it plays: a note that's sounding and has no end to come any more (it was
// taken out, or cut short to before now) is ended here, or it would sound till everything stops.
void TrackSource::letGoOfGone (const Data& d, int at, kf::midi::Buffer& midi)
{
    int left = 0;
    for (const auto count : sounding) left += count > 0 ? 1 : 0;
    if (left == 0) return;
    std::array<bool, 16 * 128> ends {};
    const auto& list = d.compiled.midi;
    std::array<bool, 16 * 128> met {};
    for (size_t i = nextMidi; i < list.size() && left > 0; ++i)
    {
        const int status = list[i].bytes[0] & 0xF0;
        if (status != 0x80 && status != 0x90) continue;
        const auto key = (size_t) ((list[i].bytes[0] & 15) * 128 + (list[i].bytes[1] & 127));
        if (sounding[key] <= 0 || met[key]) continue;
        met[key] = true;
        ends[key] = status == 0x80 || list[i].bytes[2] == 0;
        --left;
    }
    for (size_t key = 0; key < sounding.size(); ++key)
        if (sounding[key] > 0 && ! ends[key])
        {
            const std::uint8_t off[] { (std::uint8_t) (0x80 | (key / 128)), (std::uint8_t) (key % 128), 0 };
            midi.addEvent (off, 3, at);
            sounding[key] = 0;
        }
}

void TrackSource::playSegment (const Data& d, double from, double to, int offset, int length,
                               kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    const double rate = shared.now().rate > 0 ? shared.now().rate : this->rate;
    // MIDI from the compiled list.
    const auto& list = d.compiled.midi;
    // One block's end and the next's start are the same moment, but not the same number to the last
    // bit: a note on the edge is the next block's, whichever side of either it falls (0221).
    const double hair = 1.0e-3 / rate;
    const bool another = std::exchange (playingFrom, d.made) != d.made;
    if (std::abs (from - lastEnd) <= 1e-6)
    {
        if (another)
        {
            nextMidi = playback::firstAtOrAfter (list, from - hair);
            letGoOfGone (d, offset, midi);
        }
    }
    else
    {
        nextMidi = playback::firstAtOrAfter (list, from - hair);
        waitingCount = 0;       // a jump: what was waiting belonged to where it was
        skipped.fill (0);
        // A note that starts here had its bend, or its articulation's switch, just before: told now (0208).
        for (size_t i = playback::firstAtOrAfter (list, from - playback::longestLead); i < nextMidi; ++i)
            if (playback::owedAt (list[i], from)) emit (d, list[i].bytes, list[i].size, offset, midi);
    }
    auto sampleOf = [&] (double s) { return offset + kf::limit (0, length - 1, (int) std::floor ((s - from) * rate + 1.0e-3)); };
    // Notes played late, whose moment has come.
    auto flushWaiting = [&] (double until)
    {
        for (int i = 0; i < waitingCount;)
        {
            if (waiting[(size_t) i].seconds < until)
            {
                const auto w = waiting[(size_t) i];
                waiting[(size_t) i] = waiting[(size_t) --waitingCount];
                emit (d, w.bytes, 3, sampleOf (std::max (from, w.seconds)), midi);
            }
            else ++i;
        }
    };
    while (nextMidi < list.size() && list[nextMidi].seconds < to - hair)
    {
        const auto& m = list[nextMidi++];
        const int status = m.bytes[0] & 0xF0, key = (m.bytes[0] & 15) * 128 + (m.bytes[1] & 127);
        if (status == 0x90 && m.bytes[2] > 0 && (m.chance < 100 || m.velocityRange > 0 || m.jitter > 0))
        {
            // Played differently each time (decision 0061).
            const auto r = playback::roll (m, dice);
            if (! r.plays) { ++skipped[(size_t) key]; continue; }
            std::uint8_t bytes[3] { m.bytes[0], m.bytes[1], r.velocity };
            if (r.delay > 0 && waitingCount < (int) waiting.size())
            {
                waiting[(size_t) waitingCount++] = { m.seconds + r.delay, { bytes[0], bytes[1], bytes[2] } };
                continue;
            }
            emit (d, bytes, 3, sampleOf (m.seconds), midi);
            continue;
        }
        if ((status == 0x80 || (status == 0x90 && m.bytes[2] == 0)) && skipped[(size_t) key] > 0)
        {
            --skipped[(size_t) key];   // the end of a note that didn't play this time
            continue;
        }
        // A note's end waits for its start, if that's still waiting.
        flushWaiting (m.seconds + 1e-9);
        emit (d, m.bytes, m.size, sampleOf (m.seconds), midi);
    }
    flushWaiting (to);
    lastEnd = to;

    // Audio regions overlapping [from, to), mixed with what came in at 64 bits
    // (the audio engine's document: double precision wherever signals meet).
    if (! d.audible || length > (int) mixL.size()) return;
    bool any = false;
    // Each sample of the timeline belongs to one region at most: the one whose
    // edges, each rounded to its nearest sample, hold it. Two halves of a split
    // meet on one sample, never both playing it or neither.
    const auto first = (long long) std::llround (from * rate);
    for (size_t i = 0; i < d.compiled.audio.size(); ++i)
    {
        const auto& r = d.compiled.audio[i];
        if (r.endSeconds <= from - 1.0 / rate || r.startSeconds >= to + 1.0 / rate) continue;
        const auto& src = d.regionAudio[i];
        if (! src) continue;
        if (! any)
        {
            any = true;
            for (int s = 0; s < length; ++s)
            {
                mixL[(size_t) s] = audio.getSample (0, offset + s);
                mixR[(size_t) s] = audio.getSample (1, offset + s);
            }
        }
        mixRegion (r, src->buffer, rate, first, length, mixL.data(), mixR.data());
    }
    if (any)
        for (int s = 0; s < length; ++s)
        {
            audio.setSample (0, offset + s, (float) mixL[(size_t) s]);
            audio.setSample (1, offset + s, (float) mixR[(size_t) s]);
        }
    // A sound file can hold samples that aren't numbers: each is silence, or it would stay
    // in every device after it (0220).
    for (int ch = 0; any && ch < 2; ++ch)
        if (auto* x = audio.getWritePointer (ch, offset); ! kf::audio::vec::allFinite (x, length))
            for (int s = 0; s < length; ++s) if (! std::isfinite (x[s])) x[s] = 0.0f;
}

// Every lane of its plug-ins, sample by sample (decision 0089): read at the song's ticks at each
// sample of the block, for them to use in this block, after this one in the graph.
void TrackSource::drawAutomation (const Data& d, const kf::midi::Buffer& midi, int n)
{
    if (! place.fits (n) || ((! d.readAutomation || d.params.empty()) && d.modulators.empty())) return;
    place.draw (d.tempo, n);
    if (! d.readAutomation) return;
    // Plug-ins' parameters: each value at each sample, and where a point of the lane
    // falls (the plug-in's block is cut there, so the change lands on that sample).
    // (`drawn` counts blocks: processBlock moves it on.)
    for (auto& pl : d.params)
    {
        auto* host = pl.host;
        pl.curve = -1;
        if (! host || ! pl.param || ! claim (*host, d, midi, n)) continue;
        if (host->curveCount >= (int) host->curves.size()) continue;
        pl.curve = host->curveCount;
        auto& curve = host->curves[(size_t) host->curveCount++];
        curve.param = pl.param;
        // Read as late as the sound reaching this plug-in: the plug-ins before it (0096).
        const auto& ticks = place.ticksFor (d.tempo, host->automationDelay.load(), n);
        const auto& pts = pl.lane.points;
        // The first point after the block's first sample, as a walk from the lane's start
        // would find it (layer 4: not walked to from the start every block).
        size_t next = (size_t) (std::upper_bound (pts.begin(), pts.end(), ticks[0], [] (double t, const AutoPoint& p) { return t < (double) p.tick; }) - pts.begin());
        // None in this block, as nearly always (a sixteenth is some fifty blocks long): nothing to look for.
        if (place.goesOn (host->automationDelay.load()) && (next >= pts.size() || (double) pts[next].tick > ticks[(size_t) n - 1])) continue;
        for (int i = 1; i < n; ++i)
        {
            const double a = ticks[(size_t) i - 1], b = ticks[(size_t) i];
            if (b < a) { host->breaks[(size_t) i] = 1; continue; }   // the loop's wrap, or a jump: a break
            while (next < pts.size() && (double) pts[next].tick <= a) ++next;
            if (next < pts.size() && (double) pts[next].tick <= b) host->breaks[(size_t) i] = 1;
        }
    }
    // Each value where a piece of the plug-in's block starts, which is all it's played with
    // (layer 4: not every sample's), once each plug-in's cuts are all known.
    for (auto& pl : d.params)
    {
        auto* host = pl.host;
        if (! host || ! pl.param || n > host->curveCapacity() || host->curveOwner != this || host->curveSerial != drawn) continue;
        if (pl.curve < 0 || pl.curve >= host->curveCount) continue;
        auto& curve = host->curves[(size_t) pl.curve];
        const float now = pl.lane.points.empty() ? pl.param->getValue() : 0.0f;   // asked for only when it'll be used
        const auto& ticks = place.ticksFor (d.tempo, host->automationDelay.load(), n);
        edit::LaneReader lane (pl.lane, now, pl.hint);
        for (int from = 0; from < n;)
        {
            curve.values[(size_t) from] = (float) lane.at (ticks[(size_t) from]);
            int to = kf::smallest (n, from + TimedPlugin::rampPiece);
            for (int i = from + 1; i < to; ++i) if (host->breaks[(size_t) i] != 0) { to = i; break; }
            from = to;
        }
    }
    for (auto& pl : d.params) if (pl.host && pl.host->curveOwner == this && pl.host->curveSerial == drawn) pl.host->curveSamples = n;
}

//==============================================================================
void LanePlace::prepare (int block)
{
    blockTicks.assign ((size_t) kf::largest (block, 8192), 0.0);
    lateTicks.assign ((size_t) kf::largest (block, 8192), 0.0);
    spanCount = 0;
    spanNewest = -1;
    played = 0;
}

// Where the song was: a span from the first sample of each block that didn't
// carry straight on from the one before (a start, a jump, the loop's wrap).
void LanePlace::begin (const Clock& c, int n)
{
    clock = c;
    lateFor = -1;
    auto add = [this] (std::int64_t from, double seconds)
    {
        if (spanNewest >= 0)
        {
            const auto& last = spans[(size_t) spanNewest];
            const double expected = last.seconds + (double) (from - last.from) / kf::largest (1.0, clock.rate);
            if (std::abs (expected - seconds) < 0.5 / kf::largest (1.0, clock.rate)) return;   // carries on
        }
        spanNewest = (spanNewest + 1) % (int) spans.size();
        spans[(size_t) spanNewest] = { from, seconds };
        spanCount = kf::smallest (spanCount + 1, (int) spans.size());
    };
    add (played, clock.start);
    if (clock.wrapAt >= 0 && clock.wrapAt < n) add (played + clock.wrapAt, clock.wrapTo);
}

void LanePlace::draw (const TempoMap& tempo, int n)
{
    // To a millionth of a tick: a point that falls exactly on a sample isn't missed
    // by the last bit of the seconds-to-ticks sums.
    clock.eachStretch (n, [&] (int at, int length, double from, double, bool)
    {
        tempo.ticksAlong (from, 0.0, clock.rate, length, blockTicks.data() + at);
    });
    blockGoesOn = ! (clock.wrapAt >= 0 && clock.wrapAt < n);
    lateFor = -1;
}

// The span a sample is in: the newest that began by then.
int LanePlace::spanOf (std::int64_t sample) const
{
    int k = spanNewest;
    for (int left = spanCount; left > 1 && spans[(size_t) k].from > sample; --left)
        k = (k - 1 + (int) spans.size()) % (int) spans.size();
    return k;
}

double LanePlace::secondsAt (std::int64_t sample) const
{
    if (spanNewest < 0) return clock.start;
    const double rate = kf::largest (1.0, clock.rate);
    const int k = spanOf (sample);
    // Before the oldest span (or the start): the song as if it had been playing up to it.
    return spans[(size_t) k].seconds + (double) (sample - spans[(size_t) k].from) / rate;
}

const std::vector<double>& LanePlace::ticksFor (const TempoMap& tempo, int delay, int n)
{
    if (delay <= 0 || n > (int) lateTicks.size()) return blockTicks;
    if (lateFor != delay)
    {
        const auto first = played - delay;
        const int k = spanNewest < 0 ? -1 : spanOf (first);
        lateGoesOn = k >= 0 && k == spanOf (first + n - 1);
        if (lateGoesOn)
            tempo.ticksAlong (spans[(size_t) k].seconds, (double) (first - spans[(size_t) k].from), kf::largest (1.0, clock.rate), n, lateTicks.data());
        else
            for (int i = 0; i < n; ++i)
                lateTicks[(size_t) i] = std::round (tempo.ticksAt (secondsAt (first + i)) * 1.0e6) / 1.0e6;
        lateFor = delay;
    }
    return lateTicks;
}

//==============================================================================
// Its fader's and its sends' lanes: they hear the sound after the track's plug-ins, so
// theirs are read that much later (0096), and each change lands under its sound.
void TrackSource::playMix (const Clock& c, int n)
{
    const Mix* m = mix.take();
    if (m == nullptr) return;
    const auto& d = *m;
    mixPlace.begin (c, n);
    // Where the song is, in ticks, is asked of the tempo map only for a track with a lane (0203).
    const bool lanes = d.hasVolume || d.hasPan || d.hasMute || ! d.sends.empty();
    auto* f = d.fader;
    if (d.readAutomation)
    {
        const Tick tick = lanes ? mixPlace.tickAt (d.tempo, f ? f->automationDelay.load() : 0) : Tick {};
        if (f)
        {
            // Volume lanes run 0-1 over -60..+6 dB; pan over -1..1.
            f->automatedVolume = d.hasVolume ? (float) (edit::valueAtTicks (d.volume, (double) tick, 0.9, d.volumeHint) * 66.0 - 60.0)
                                             : std::numeric_limits<float>::quiet_NaN();
            f->automatedPan = d.hasPan ? (float) (edit::valueAtTicks (d.pan, (double) tick, 0.5, d.panHint) * 2.0 - 1.0)
                                       : std::numeric_limits<float>::quiet_NaN();
            f->automatedMute = d.hasMute ? (edit::valueAtTicks (d.mute, (double) tick, 0.0, d.muteHint) >= 0.5 ? 1 : 0) : -1;
        }
        // Send levels run over -60..+6 dB like the fader.
        for (auto& sl : d.sends)
            if (sl.send) sl.send->automatedDb = (float) (edit::valueAtTicks (sl.lane, (double) tick, 0.9, sl.hint) * 66.0 - 60.0);
    }
    else if (f)
    {
        // Automation off: the controls are as they're set.
        f->automatedVolume = std::numeric_limits<float>::quiet_NaN();
        f->automatedPan = std::numeric_limits<float>::quiet_NaN();
        f->automatedMute = -1;
        for (auto& sl : d.sends) if (sl.send) sl.send->automatedDb = std::numeric_limits<float>::quiet_NaN();
    }
    // And sample by sample (0089), for them to use in this block.
    if (d.readAutomation && lanes && mixPlace.fits (n))
    {
        mixPlace.draw (d.tempo, n);
        const auto& ticks = mixPlace.ticksFor (d.tempo, f ? f->automationDelay.load() : 0, n);
        if (f && d.hasVolume && n <= (int) f->volumeCurve.size())
        {
            edit::LaneReader lane (d.volume, 0.9, d.volumeHint);
            for (int i = 0; i < n; ++i) f->volumeCurve[(size_t) i] = (float) (lane.at (ticks[(size_t) i]) * 66.0 - 60.0);
            f->volumeCurveSamples = n;
        }
        if (f && d.hasPan && n <= (int) f->panCurve.size())
        {
            edit::LaneReader lane (d.pan, 0.5, d.panHint);
            for (int i = 0; i < n; ++i) f->panCurve[(size_t) i] = (float) kf::limit (-1.0, 1.0, lane.at (ticks[(size_t) i]) * 2.0 - 1.0);
            f->panCurveSamples = n;
        }
        if (f && d.hasMute && n <= (int) f->muteCurve.size())
        {
            edit::LaneReader lane (d.mute, 0.0, d.muteHint);
            for (int i = 0; i < n; ++i) f->muteCurve[(size_t) i] = lane.at (ticks[(size_t) i]) >= 0.5 ? 1 : 0;
            f->muteCurveSamples = n;
        }
        for (auto& sl : d.sends)
            if (auto* send = sl.send; send && n <= (int) send->curve.size())
            {
                const auto& at = mixPlace.ticksFor (d.tempo, send->automationDelay.load(), n);
                edit::LaneReader lane (sl.lane, 0.9, sl.hint);
                for (int i = 0; i < n; ++i) send->curve[(size_t) i] = (float) (lane.at (at[(size_t) i]) * 66.0 - 60.0);
                send->curveSamples = n;
            }
    }
    mixPlace.end (n);
}

void TrackSource::applyAutomation (const Data& d)
{
    if (! d.readAutomation) return;
    // Each read for the sound reaching it now, which left here as late as what's before it (0096).
    for (auto& pl : d.params)
    {
        if (! pl.param) continue;
        const int delay = pl.host ? pl.host->automationDelay.load() : d.fader ? d.fader->automationDelay.load() : 0;
        const auto v = (float) edit::valueAtTicks (pl.lane, (double) place.tickAt (d.tempo, delay), pl.param->getValue(), pl.hint);
        if (std::abs (v - pl.param->getValue()) > 1.0e-5f) pl.param->setValue (v);
    }
}

void TrackSource::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    const int n = audio.getNumSamples();
    const Data* d = data.take();
    ++drawn;   // this block's: curves drawn for a plug-in carry it
    const auto& clock = shared.now();

    // What comes in live, copied when it's kept (Capture Audio) or recorded. Asked once: either
    // turned on from here on starts with the next block, which has its copy.
    const bool keepIt = keeping, writeIt = writing;
    if (n <= live.getNumSamples() && (keepIt || writeIt))
        for (int c = 0; c < 2; ++c) live.copyFrom (c, 0, audio.getReadPointer (kf::smallest (c, audio.getNumChannels() - 1)), n);

    if (keepIt && history.getNumSamples() > 0)
    {
        const int size = history.getNumSamples();
        int w = historyWrite.load();
        for (int i = 0; i < n; ++i)
        {
            history.setSample (0, w, live.getSample (0, i));
            history.setSample (1, w, live.getSample (1, i));
            w = (w + 1) % size;
        }
        historyWrite = w;
    }

    if (writeIt) inWriter = true;   // before `writing` is asked (letGoOfWriter)
    if (writeIt && writing && writer && clock.recording && clock.playing)
    {
        // During a count-in nothing is written: the take starts on the sample
        // where the count-in ends (decision 0133).
        int from = 0;
        if (clock.start < clock.recordFrom)
            from = (int) std::ceil ((clock.recordFrom - clock.start) * clock.rate - 1.0e-6);
        if (from < n)
        {
            // Its own flag: a take from the song's start, less the master's delay,
            // starts below zero, and was started again every block (decision 0133).
            if (! recordBegun.load (std::memory_order_relaxed))
            {
                recordLead = recordLatencySeconds.load();
                recordStart = clock.start + from / clock.rate - recordLead;
                recordBegun.store (true);
            }
            const float* chans[2] { live.getReadPointer (0, from), live.getReadPointer (1, from) };
            writer->record (chans, n - from);
        }
    }
    if (writeIt) inWriter = false;

    // Live MIDI: kept (it only arrives when this track is the one played),
    // and remembered with its place in the song when recording.
    if (d && d->armedMidi && clock.recording && clock.playing)
        for (const auto m : midi)
        {
            if (m.numBytes > 3) continue;
            int s1, n1, s2, n2;
            playedFifo.prepareToWrite (1, s1, n1, s2, n2);
            if (n1 + n2 == 0) { midiLost.fetch_add (1, std::memory_order_relaxed); continue; }
            auto& slot = played[(size_t) (n1 > 0 ? s1 : s2)];
            slot.ticks = d->tempo.ticksAt (clock.secondsAt (m.samplePosition));
            for (int i = 0; i < 3; ++i) slot.bytes[i] = i < m.numBytes ? m.data[i] : 0;
            playedFifo.finishedWrite (1);
        }

    if (! d || ! d->monitor) audio.clear();

    if (! d)
    {
        midi.clear();
        return;
    }

    if (clock.jumped || startOver.exchange (false, std::memory_order_relaxed) || (! clock.playing && lastEnd >= 0))
    {
        stopAll (midi, 0);
        lastEnd = -1;
    }

    // A Summing track recording the master doesn't play into it too (decision 0052).
    const bool recordingMix = d->summing && d->armed && clock.recording;
    if (clock.playing && ! recordingMix)
    {
        place.begin (clock, n);
        applyAutomation (*d);
        if (! clock.ahead) playMix (clock, n);
        // A piece played ahead (0204) goes a block at a time here, so every note and clip falls
        // on the sample it would have; anything else is the one block.
        clock.eachStretch (n, [&] (int at, int length, double from, double to, bool wrapped)
        {
            if (wrapped)
            {
                stopAll (midi, at);
                lastEnd = -1;
            }
            playSegment (*d, from, to, at, length, audio, midi);
        });
    }

    else if (! clock.playing && clock.ringsFrom >= 0 && d->frozenEnds >= 0 && d->frozenEnds <= clock.ringsFrom + 1.0e-3)
        playSegment (*d, clock.start, clock.start + n / clock.rate, 0, n, audio, midi);

    // After its notes, as an envelope starts on one.
    if (clock.playing && ! recordingMix) drawAutomation (*d, midi, n);
    modulate (*d, midi, n);
    if (clock.playing && ! recordingMix) place.end (n);
}

// A plug-in's curves for this block, begun by whoever draws the first: it's called afresh where
// the loop wraps, where each block would start when it's played ahead (0204), and at a note when
// an envelope starts on one (0228). False when the block's longer than there's room for.
bool TrackSource::claim (TimedPlugin& host, const Data& d, const kf::midi::Buffer& midi, int n)
{
    if (n > host.curveCapacity()) return false;
    if (host.curveOwner == this && host.curveSerial == drawn) return true;
    host.curveOwner = this;
    host.curveSerial = drawn;
    host.curveCount = 0;
    std::fill (host.breaks.begin(), host.breaks.begin() + n, (std::uint8_t) 0);
    const auto& clock = shared.now();
    if (clock.playing && clock.wrapAt > 0 && clock.wrapAt < n) host.breaks[(size_t) clock.wrapAt] = 1;
    for (int i = clock.step; i > 0 && i < n; i += clock.step) host.breaks[(size_t) i] = 1;
    if (d.hasEnvelopes)
        for (const auto m : midi) if (m.samplePosition > 0 && m.samplePosition < n) host.breaks[(size_t) m.samplePosition] = 1;
    return true;
}

// Its modulators, each worked out where every piece of the block starts and put there on its
// targets, as their lanes are (0089). They were worked out once a block and glided to: one in
// time with the song came a buffer late, an envelope began before its note, and an export began
// with a glide from wherever the knob was left (0228). A parameter a lane moves is the lane's.
void TrackSource::modulate (const Data& d, const kf::midi::Buffer& midi, int n)
{
    const bool fresh = std::exchange (modulatorsFresh, false), newData = std::exchange (modulatedFrom, d.made) != d.made;
    if (d.modulators.empty() || n > (int) modValues.size()) return;
    const auto& clock = shared.now();
    std::fill (modCuts.begin(), modCuts.begin() + n, (std::uint8_t) 0);
    for (int i = clock.step; i > 0 && i < n; i += clock.step) modCuts[(size_t) i] = 1;
    if (d.hasEnvelopes)
        for (const auto m : midi) if (m.samplePosition > 0 && m.samplePosition < n) modCuts[(size_t) m.samplePosition] = 1;
    const auto pieceEnd = [n] (const std::vector<std::uint8_t>& cuts, int start)
    {
        const int end = kf::smallest (n, start + TimedPlugin::rampPiece);
        for (int i = start + 1; i < end; ++i) if (cuts[(size_t) i] != 0) return i;
        return end;
    };
    for (size_t i = 0; i < d.modulators.size() && i < runners.size(); ++i)
    {
        auto& run = d.modulators[i];
        auto& runner = runners[i];
        if (runnerIds[i] != run.mod.id) { runner.reset(); runnerIds[i] = run.mod.id; }
        const bool envelope = run.mod.kind == ModKind::Adsr || run.mod.kind == ModKind::Adr;
        const bool songs = clock.playing && ! (d.summing && d.armed && clock.recording) && place.fits (n) && modulation::inTime (run.mod);
        if (songs)
            runner.advance (run.mod, { clock.rate, n, true, d.tempo.ticksAt (clock.secondsAt (n)) / PPQ, clock.bpm }, 0);   // where it goes on from if the song stops
        else if (run.mod.kind == ModKind::EnvelopeFollower)
        {
            // Heard once a block, so it goes there through it.
            const double from = runner.value();
            const double to = runner.advance (run.mod, { clock.rate, n, clock.playing, clock.ppq, clock.bpm },
                                              run.followLevel ? run.followLevel->load() : (d.fader ? d.fader->level.load() : 0.0f));
            for (int at = 0; at < n; ++at) modValues[(size_t) at] = (float) (from + (to - from) * std::min (n, at + TimedPlugin::rampPiece) / n);
        }
        else
        {
            auto note = midi.begin();
            for (int at = 0; at < n;)
            {
                const int end = pieceEnd (modCuts, at);
                for (; envelope && note != midi.end() && (*note).samplePosition < end; ++note)
                {
                    const auto m = *note;
                    if (m.numBytes < 3) continue;
                    const int status = m.data[0] & 0xF0;   // as JUCE's isNoteOn() and isNoteOff()
                    if (status == 0x90 && m.data[2] != 0) runner.noteOn();
                    else if (status == 0x80 || status == 0x90) runner.noteOff();
                }
                const auto v = (float) runner.advance (run.mod, { clock.rate, end - at, clock.playing, clock.ppq, clock.bpm }, 0);
                std::fill (modValues.begin() + at, modValues.begin() + end, v);
                at = end;
            }
        }
        for (size_t t = 0; t < run.params.size() && t < run.mod.targets.size(); ++t)
        {
            auto* p = run.params[t];
            if (p == nullptr) continue;
            auto* host = t < run.hosts.size() ? run.hosts[t] : nullptr;
            const int delay = host != nullptr ? host->automationDelay.load() : 0;
            // In time with the song: read where the sound reaching the plug-in is in it (0096), in the piece's middle.
            const auto* ticks = songs ? &place.ticksFor (d.tempo, delay, n) : nullptr;
            const auto valueIn = [&] (int start, int end)
            {
                double v = 0;
                if (ticks != nullptr)
                {
                    const double a = (*ticks)[(size_t) start], b = (*ticks)[(size_t) end - 1];
                    v = modulation::valueAt (run.mod, (b >= a ? (a + b) * 0.5 : a) / PPQ);
                }
                else v = modValues[(size_t) start];
                return (float) modulation::applied (run.bases[t], v, run.mod.targets[t].amount);
            };
            bool taken = host == nullptr || ! claim (*host, d, midi, n) || host->curveCount >= (int) host->curves.size();
            for (int k = 0; ! taken && k < host->curveCount; ++k) taken = host->curves[(size_t) k].param == p;
            if (taken) { p->setValue (valueIn (kf::largest (0, n - TimedPlugin::rampPiece), n)); continue; }
            auto& curve = host->curves[(size_t) host->curveCount++];
            curve.param = p;
            // Just changed as it plays (its amount turned, or it's new): it goes there through this block.
            float off = 0;
            for (int at = 0; at < n;)
            {
                const int end = pieceEnd (host->breaks, at);
                const float v = valueIn (at, end);
                if (at == 0 && run.changed && newData && ! fresh && ! clock.jumped) off = p->getValue() - v;
                curve.values[(size_t) at] = v + off * (1.0f - (float) end / (float) n);
                at = end;
            }
            host->curveSamples = n;
        }
    }
}

//==============================================================================
void Metronome::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    midi.clear();
    audio.clear();
    const auto* s = settings.take();
    const auto& clock = shared.clock;
    if (! s) return;
    // A count-in clicks whatever the settings say, until the song starts.
    const bool counting = clock.playing && clock.start < countInUntil.load();
    if (! counting && (! s->m.on || ! clock.playing || (s->m.onlyWhileRecording && ! clock.recording))) return;

    const int n = audio.getNumSamples();
    const double rate = clock.rate;
    const float gain = kf::audio::decibelsToGain ((float) s->m.volumeDb);
    for (int i = 0; i < n; ++i)
    {
        // A click starts on every beat (or subdivision) crossed in this sample.
        {
            const double t0 = clock.secondsAt (i), t1 = clock.secondsAt (i + 1);
            const double q0 = s->tempo.ticksAt (t0), q1 = s->tempo.ticksAt (t1);
            const auto& meter = s->tempo.meterAt ((Tick) q0);
            const Tick step = meter.beatTicks() / std::max (1, s->m.subdivision);
            const Tick barStart = s->tempo.barStart (s->tempo.barAt ((Tick) q1));
            const Tick nextClick = (Tick) std::ceil ((q0 - (double) barStart) / (double) step) * step + barStart;
            if ((double) nextClick >= q0 && (double) nextClick < q1)
            {
                clickLeft = (int) (rate * 0.03);
                phase = 0;
                accent = s->m.accentFirst && nextClick == barStart;
            }
        }
        if (clickLeft > 0)
        {
            const double f = accent ? 1760.0 : 1320.0;
            const auto env = (float) clickLeft / (float) (rate * 0.03);
            const auto v = gain * env * env * (float) std::sin (phase);
            phase += static_cast<double> (2 * 3.141592653589793238L) * f / rate;   // JUCE's twoPi
            audio.setSample (0, i, v);
            audio.setSample (1, i, v);
            --clickLeft;
        }
    }
}

} // namespace kal
