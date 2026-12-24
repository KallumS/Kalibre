#include "Maths.h"
#include "Resampler.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Gain.h"
#include "Denormals.h"
#include "ClipLauncherDevice.h"
#include "AudioFiles.h"

#include "AudioTools.h"
#include "Library.h"

namespace kal
{

std::function<void (ClipLauncherProcessor&, const kf::String&, std::function<void()>)> ClipLauncherProcessor::edit;
std::function<void (ClipLauncherProcessor&, Id, int, int)> ClipLauncherProcessor::dropClip;
std::function<double()> ClipLauncherProcessor::songBpm;
std::function<void (const kf::String&, bool)> ClipLauncherProcessor::say;

PluginRef clipLauncherRef() { return launcher::deviceRef(); }

DevicePanel* makeClipLauncherEditor (DeviceInstance&, ClipLauncherProcessor&);   // ClipLauncherEditor.cpp

ClipLauncherProcessor::ClipLauncherProcessor()
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<ClipLauncherProcessor> ([] (DeviceInstance& held, ClipLauncherProcessor& p) { return makeClipLauncherEditor (held, p); }), true);
    (void) panel;
    for (auto& s : sum) s.assign (8192, 0.0);
    post();
}

kf::audio::Processor::Description ClipLauncherProcessor::describe() const
{
    Description d;
    d.descriptiveName = "Clip Launcher: clips that play in time with the song";
    d.manufacturer = "Kalibre";
    d.identifier = "clip-launcher";
    d.instrument = true;
    return d;
}

void ClipLauncherProcessor::perform (const kf::String& label, std::function<void()> change)
{
    if (edit) edit (*this, label, std::move (change));
    else change();
}

//==============================================================================
std::shared_ptr<const kf::audio::Buffer<float>> ClipLauncherProcessor::readSound (const kf::String& path, double rate, kf::String& error,
                                                                             double* sourceSeconds, double maxSeconds)
{
    const kf::File file (path);
    auto r = audiofile::open (file);
    if (! r || r->sampleRate <= 0 || r->lengthInSamples <= 0) { error = file.getFileName() + " isn't an audio file Kalibre can read."; return nullptr; }
    if ((double) r->lengthInSamples > r->sampleRate * maxSeconds)
    {
        error = file.getFileName() + " is longer than " + kf::String (kf::roundToInt (maxSeconds / 60.0)) + " minutes: too long for a clip that repeats.";
        return nullptr;
    }
    if (sourceSeconds) *sourceSeconds = (double) r->lengthInSamples / r->sampleRate;
    kf::audio::Buffer<float> raw (2, (int) r->lengthInSamples);
    audiofile::read (*r, raw, 0, raw.getNumSamples(), 0, true, true);
    if (r->numChannels == 1) raw.copyFrom (1, 0, raw, 0, 0, raw.getNumSamples());
    auto out = std::make_shared<kf::audio::Buffer<float>>();
    if (std::abs (r->sampleRate - rate) < 0.5) *out = std::move (raw);
    else
    {
        const kf::dsp::Resampler convert (r->sampleRate, rate);
        const int frames = kf::largest (1, (int) convert.outputFor (raw.getNumSamples()));
        out->setSize (2, frames);
        for (int c = 0; c < 2; ++c) convert.process (raw.getReadPointer (c), raw.getNumSamples(), out->getWritePointer (c), frames);
    }
    return out;
}

bool ClipLauncherProcessor::Loaded::meets() const
{
    const int len = audio->getNumSamples(), near = kf::smallest (64, len - 1);
    for (int c = 0; c < 2; ++c)
    {
        const auto* x = audio->getReadPointer (c);
        float beside = 1.0e-4f;
        for (int k = 1; k <= near; ++k)
            beside = kf::largest (beside, std::abs (x[k] - x[k - 1]), std::abs (x[len - k] - x[len - k - 1]));
        if (len > 1 && std::abs (x[0] - x[len - 1]) > 2.0f * beside) return false;
    }
    return true;
}

void ClipLauncherProcessor::post()
{
    auto d = std::make_unique<Data>();
    for (int r = 0; r < launcher::maxRows; ++r)
        for (int c = 0; c < launcher::maxColumns; ++c)
        {
            const auto i = (size_t) (r * launcher::maxColumns + c);
            const auto& s = current.at (c, r);
            const bool shown = c < current.columns && r < current.rows;
            d->sounds[i] = shown && ! s.empty() ? sounds[i] : nullptr;
            d->beats[i] = s.beats;
            d->gain[i] = shown && s.on && ! s.empty() ? kf::audio::decibelsToGain (s.gainDb, -36.01) : 0.0;
        }
    data.post (std::move (d));
}

void ClipLauncherProcessor::setGrid (launcher::Grid g, std::vector<kf::String>* problems)
{
    current = std::move (g);
    for (int r = 0; r < launcher::maxRows; ++r)
        for (int c = 0; c < launcher::maxColumns; ++c)
        {
            const auto i = (size_t) (r * launcher::maxColumns + c);
            const auto& file = current.at (c, r).file;
            if (file == soundFiles[i] && (sounds[i] || file.empty())) continue;
            soundFiles[i] = file;
            sounds[i] = nullptr;
            if (file.empty()) continue;
            if (auto it = cache.find (file); it != cache.end()) { sounds[i] = it->second; continue; }
            kf::String error;
            if (auto s = readSound (kf::String (file), rate, error)) sounds[i] = cache[file] = std::make_shared<const Loaded> (std::move (s));
            else if (problems) problems->push_back (error);
        }
    // Sounds no slot plays any more are let go (the audio thread may still hold them: shared).
    for (auto it = cache.begin(); it != cache.end();)
    {
        bool used = false;
        for (auto& f : soundFiles) used = used || f == it->first;
        it = used ? std::next (it) : cache.erase (it);
    }
    post();
    if (onGridChanged) onGridChanged();
}

bool ClipLauncherProcessor::loaded (int column, int row) const
{
    if (column < 0 || column >= launcher::maxColumns || row < 0 || row >= launcher::maxRows) return false;
    return sounds[(size_t) (row * launcher::maxColumns + column)] != nullptr;
}

void ClipLauncherProcessor::dropFile (int column, int row, const kf::String& path)
{
    kf::String error;
    double seconds = 0;
    auto sound = readSound (path, rate, error, &seconds);
    if (! sound) { if (say) say (error, true); return; }
    // Its tempo: written in its name, else found in its hits when it's a loop.
    double own = library::tempoFromName (kf::File (path).getFileNameWithoutExtension().toStdString());
    if (own <= 0)
    {
        const auto guess = audiotools::tempoOf (sound->getReadPointer (0), sound->getNumSamples(), rate);
        if (guess.loop) own = guess.bpm;
    }
    const double bpm = songBpm ? songBpm() : 120.0;
    launcher::Slot s;
    s.name = kf::File (path).getFileNameWithoutExtension();
    s.file = path;
    s.beats = launcher::beatsFor (seconds, own, bpm);
    s.on = current.at (column, row).on;
    cache[s.file] = std::make_shared<const Loaded> (sound);
    auto g = current;
    g.at (column, row) = s;
    perform ("Put " + kf::String (s.name) + " in the Clip Launcher", [this, g] { setGrid (g); });
}

//==============================================================================
void ClipLauncherProcessor::prepareToPlay (double r, int b)
{
    const bool newRate = std::abs (r - rate) > 0.5;
    rate = r;
    fadeStep = 1.0 / kf::largest (1.0, rate * 0.005);
    const auto room = (size_t) kf::largest (b, 8192);
    for (auto& s : sum) s.assign (room, 0.0);
    if (newRate)
    {
        // Read again at the new rate.
        cache.clear();
        for (auto& f : soundFiles) f.clear();
        setGrid (current);
    }
    reset();
}

void ClipLauncherProcessor::reset()
{
    level.fill (0.0);
    wasPlaying = false;
}

void ClipLauncherProcessor::render (const Data& d, int from, int n, double ppq, double perSample, bool playing)
{
    auto* sl = sum[0].data();
    auto* sr = sum[1].data();
    for (size_t i = 0; i < (size_t) slotCount; ++i)
    {
        const auto& sound = d.sounds[i];
        const double target = playing && sound ? d.gain[i] : 0.0;
        if (target == 0.0 && level[i] == 0.0) continue;
        if (! sound) { level[i] = 0.0; continue; }
        const int len = sound->audio->getNumSamples();
        if (len < 2 || d.beats[i] <= 0) continue;
        // How fast it's read: its own speed when it's as good as that (a file's length is a whole
        // number of samples, its beats needn't be).
        double speed = perSample / d.beats[i] * (double) len;
        if (std::abs (speed - 1.0) < 0.001) speed = 1.0;
        double lv = level[i];
        const double step = fadeStep * kf::largest (d.gain[i], 1.0);
        for (int k = 0; k < n; ++k)
        {
            if (lv < target) lv = kf::smallest (target, lv + step);
            else if (lv > target) lv = kf::largest (target, lv - step);
            if (lv == 0.0) continue;
            const double x = launcher::placeIn (ppq + (double) k * perSample, d.beats[i]) * (double) len;
            float both[2] {};
            sound->reader.read (x, speed, both, kf::dsp::LiveReader::Quality::fine, sound->loopFrom);
            sl[from + k] += lv * (double) both[0];
            sr[from + k] += lv * (double) both[1];
        }
        level[i] = lv;
    }
}

void ClipLauncherProcessor::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    kf::audio::ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = audio.getNumSamples();
    const auto* d = data.take();
    if (d == nullptr || (size_t) n > sum[0].size()) { audio.clear(); return; }
    std::fill (sum[0].begin(), sum[0].begin() + n, 0.0);
    std::fill (sum[1].begin(), sum[1].begin() + n, 0.0);

    bool playing = false;
    double ppq = 0, bpm = 120;
    std::optional<kf::audio::Position> pos;
    if (auto* ph = getPlayHead()) pos = ph->getPosition();
    if (pos && pos->playing && pos->ppq && pos->bpm && *pos->bpm > 0)
    {
        playing = true;
        ppq = *pos->ppq;
        bpm = *pos->bpm;
    }
    playingNow.store (playing);
    if (playing) ppqNow.store (ppq);
    double perSample = bpm / 60.0 / rate;   // quarter notes a sample
    // When the song starts, what's on is there at once: faded in, its first hit was lost (0228).
    // Switched on or off as it plays, or stopped, a clip fades, going on from where it was.
    if (playing && ! wasPlaying)
        for (size_t i = 0; i < (size_t) slotCount; ++i) level[i] = d->sounds[i] ? d->gain[i] : 0.0;
    if (playing) lastPerSample = perSample;
    else { ppq = carryOn; perSample = lastPerSample; }
    wasPlaying = playing;

    // Round the loop if it wraps in this block: the clips go with the song.
    const auto loop = pos ? pos->loop : std::optional<kf::audio::Position::Loop>();
    const double end = ppq + n * perSample;
    if (playing && pos->looping && loop && loop->ppqEnd > loop->ppqStart && ppq < loop->ppqEnd && end > loop->ppqEnd)
    {
        const int k = kf::limit (0, n, (int) std::ceil ((loop->ppqEnd - ppq) / perSample));
        render (*d, 0, k, ppq, perSample, playing);
        const double again = loop->ppqStart + ((double) k * perSample - (loop->ppqEnd - ppq));
        render (*d, k, n - k, again, perSample, playing);
        carryOn = again + (n - k) * perSample;
    }
    else
    {
        render (*d, 0, n, ppq, perSample, playing);
        carryOn = end;
    }

    // Added at 64 bits, rounded once (0081).
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
    {
        auto* w = audio.getWritePointer (ch);
        const auto& s = sum[(size_t) kf::smallest (ch, 1)];
        for (int i = 0; i < n; ++i) w[i] = (float) s[(size_t) i];
    }
}

//==============================================================================
std::vector<std::uint8_t> ClipLauncherProcessor::getState() const
{
    const auto text = launcher::toJson (current);
    return { text.begin(), text.end() };
}

void ClipLauncherProcessor::setState (const std::uint8_t* bytes, std::size_t size)
{
    auto g = launcher::fromJson (std::string (reinterpret_cast<const char*> (bytes), size));
    if (! g) return;
    std::vector<kf::String> problems;
    setGrid (*g, &problems);
    if (! problems.empty() && say) say ("Clip Launcher: " + kf::join (problems, " "), true);
}

} // namespace kal
