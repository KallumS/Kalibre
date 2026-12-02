#include "ClipLauncherDevice.h"

#include "AudioTools.h"
#include "Library.h"

namespace kal
{
using namespace juce;

std::function<void (ClipLauncherProcessor&, const String&, std::function<void()>)> ClipLauncherProcessor::edit;
std::function<void (ClipLauncherProcessor&, Id, int, int)> ClipLauncherProcessor::dropClip;
std::function<double()> ClipLauncherProcessor::songBpm;
std::function<void (const String&, bool)> ClipLauncherProcessor::say;

PluginRef clipLauncherRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "clip-launcher";
    r.name = "Clip Launcher";
    r.manufacturer = "Kalibre";
    r.isInstrument = true;
    return r;
}

ClipLauncherProcessor::ClipLauncherProcessor()
    : AudioPluginInstance (BusesProperties().withOutput ("Output", AudioChannelSet::stereo(), true))
{
    for (auto& s : sum) s.assign (8192, 0.0);
    post();
}

void ClipLauncherProcessor::fillInPluginDescription (PluginDescription& d) const
{
    d.name = getName();
    d.descriptiveName = "Clip Launcher: clips that play in time with the song";
    d.pluginFormatName = "Kalibre";
    d.manufacturerName = "Kalibre";
    d.fileOrIdentifier = "clip-launcher";
    d.isInstrument = true;
    d.numInputChannels = 0;
    d.numOutputChannels = 2;
}

void ClipLauncherProcessor::perform (const String& label, std::function<void()> change)
{
    if (edit) edit (*this, label, std::move (change));
    else change();
}

//==============================================================================
std::shared_ptr<const AudioBuffer<float>> ClipLauncherProcessor::readSound (const String& path, double rate, String& error,
                                                                             double* sourceSeconds, double maxSeconds)
{
    AudioFormatManager fm;
    fm.registerBasicFormats();
    const File file (path);
    std::unique_ptr<AudioFormatReader> r (fm.createReaderFor (file));
    if (! r || r->sampleRate <= 0 || r->lengthInSamples <= 0) { error = file.getFileName() + " isn't an audio file Kalibre can read."; return nullptr; }
    if ((double) r->lengthInSamples > r->sampleRate * maxSeconds)
    {
        error = file.getFileName() + " is longer than " + String (roundToInt (maxSeconds / 60.0)) + " minutes: too long for a clip that repeats.";
        return nullptr;
    }
    if (sourceSeconds) *sourceSeconds = (double) r->lengthInSamples / r->sampleRate;
    AudioBuffer<float> raw (2, (int) r->lengthInSamples);
    r->read (&raw, 0, raw.getNumSamples(), 0, true, true);
    if (r->numChannels == 1) raw.copyFrom (1, 0, raw, 0, 0, raw.getNumSamples());
    auto out = std::make_shared<AudioBuffer<float>>();
    if (std::abs (r->sampleRate - rate) < 0.5) *out = std::move (raw);
    else
    {
        const double ratio = r->sampleRate / rate;
        const int frames = jmax (1, (int) std::ceil (raw.getNumSamples() / ratio));
        out->setSize (2, frames);
        for (int c = 0; c < 2; ++c)
        {
            LagrangeInterpolator interp;
            interp.process (ratio, raw.getReadPointer (c), out->getWritePointer (c), frames, raw.getNumSamples(), 0);
        }
    }
    return out;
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
            d->gain[i] = shown && s.on && ! s.empty() ? Decibels::decibelsToGain (s.gainDb, -36.01) : 0.0;
        }
    data.post (std::move (d));
}

void ClipLauncherProcessor::setGrid (launcher::Grid g, StringArray* problems)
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
            String error;
            if (auto s = readSound (String (file), rate, error)) { cache[file] = s; sounds[i] = s; }
            else if (problems) problems->add (error);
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

void ClipLauncherProcessor::dropFile (int column, int row, const String& path)
{
    String error;
    double seconds = 0;
    auto sound = readSound (path, rate, error, &seconds);
    if (! sound) { if (say) say (error, true); return; }
    // Its tempo: written in its name, else found in its hits when it's a loop.
    double own = library::tempoFromName (File (path).getFileNameWithoutExtension().toStdString());
    if (own <= 0)
    {
        const auto guess = audiotools::tempoOf (sound->getReadPointer (0), sound->getNumSamples(), rate);
        if (guess.loop) own = guess.bpm;
    }
    const double bpm = songBpm ? songBpm() : 120.0;
    launcher::Slot s;
    s.name = File (path).getFileNameWithoutExtension().toStdString();
    s.file = path.toStdString();
    s.beats = launcher::beatsFor (seconds, own, bpm);
    s.on = current.at (column, row).on;
    cache[s.file] = sound;
    auto g = current;
    g.at (column, row) = s;
    perform ("Put " + String (s.name) + " in the Clip Launcher", [this, g] { setGrid (g); });
}

//==============================================================================
void ClipLauncherProcessor::prepareToPlay (double r, int b)
{
    const bool newRate = std::abs (r - rate) > 0.5;
    rate = r;
    fadeStep = 1.0 / jmax (1.0, rate * 0.005);
    const auto room = (size_t) jmax (b, 8192);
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
}

void ClipLauncherProcessor::render (const Data& d, AudioBuffer<float>& out, int from, int n, double ppq, double perSample, bool playing)
{
    auto* sl = sum[0].data();
    auto* sr = sum[1].data();
    for (size_t i = 0; i < (size_t) slotCount; ++i)
    {
        const auto& sound = d.sounds[i];
        const double target = playing && sound ? d.gain[i] : 0.0;
        if (target == 0.0 && level[i] == 0.0) continue;
        if (! sound) { level[i] = 0.0; continue; }
        const int len = sound->getNumSamples();
        if (len < 2 || d.beats[i] <= 0) continue;
        const float* a = sound->getReadPointer (0);
        const float* b = sound->getReadPointer (1);
        double lv = level[i];
        const double step = fadeStep * jmax (d.gain[i], 1.0);
        for (int k = 0; k < n; ++k)
        {
            if (lv < target) lv = jmin (target, lv + step);
            else if (lv > target) lv = jmax (target, lv - step);
            if (lv == 0.0) continue;
            const double x = launcher::placeIn (ppq + (double) k * perSample, d.beats[i]) * (double) len;
            const int j = jmin (len - 1, (int) x);
            const int j2 = j + 1 < len ? j + 1 : 0;   // round to the start: it's a loop
            const double f = x - (double) j;
            sl[from + k] += lv * ((double) a[j] + ((double) a[j2] - (double) a[j]) * f);
            sr[from + k] += lv * ((double) b[j] + ((double) b[j2] - (double) b[j]) * f);
        }
        level[i] = lv;
    }
    ignoreUnused (out);
}

void ClipLauncherProcessor::processBlock (AudioBuffer<float>& audio, MidiBuffer& midi)
{
    ScopedNoDenormals noDenormals;
    midi.clear();
    const int n = audio.getNumSamples();
    const auto* d = data.take();
    if (d == nullptr || (size_t) n > sum[0].size()) { audio.clear(); return; }
    std::fill (sum[0].begin(), sum[0].begin() + n, 0.0);
    std::fill (sum[1].begin(), sum[1].begin() + n, 0.0);

    bool playing = false;
    double ppq = 0, bpm = 120;
    Optional<AudioPlayHead::PositionInfo> pos;
    if (auto* ph = getPlayHead()) pos = ph->getPosition();
    if (pos && pos->getIsPlaying() && pos->getPpqPosition() && pos->getBpm() && *pos->getBpm() > 0)
    {
        playing = true;
        ppq = *pos->getPpqPosition();
        bpm = *pos->getBpm();
    }
    playingNow.store (playing);
    if (playing) ppqNow.store (ppq);
    const double perSample = bpm / 60.0 / rate;   // quarter notes a sample

    // Round the loop if it wraps in this block: the clips go with the song.
    const auto loop = pos ? pos->getLoopPoints() : Optional<AudioPlayHead::LoopPoints>();
    const double end = ppq + n * perSample;
    if (playing && pos->getIsLooping() && loop && loop->ppqEnd > loop->ppqStart && ppq < loop->ppqEnd && end > loop->ppqEnd)
    {
        const int k = jlimit (0, n, (int) std::ceil ((loop->ppqEnd - ppq) / perSample));
        render (*d, audio, 0, k, ppq, perSample, playing);
        render (*d, audio, k, n - k, loop->ppqStart + ((double) k * perSample - (loop->ppqEnd - ppq)), perSample, playing);
    }
    else render (*d, audio, 0, n, ppq, perSample, playing);

    // Added at 64 bits, rounded once (0081).
    for (int ch = 0; ch < audio.getNumChannels(); ++ch)
    {
        auto* w = audio.getWritePointer (ch);
        const auto& s = sum[(size_t) jmin (ch, 1)];
        for (int i = 0; i < n; ++i) w[i] = (float) s[(size_t) i];
    }
}

//==============================================================================
void ClipLauncherProcessor::getStateInformation (MemoryBlock& out)
{
    const auto text = launcher::toJson (current);
    out.replaceAll (text.data(), text.size());
}

void ClipLauncherProcessor::setStateInformation (const void* bytes, int size)
{
    auto g = launcher::fromJson (std::string (static_cast<const char*> (bytes), (size_t) jmax (0, size)));
    if (! g) return;
    StringArray problems;
    setGrid (*g, &problems);
    if (! problems.isEmpty() && say) say ("Clip Launcher: " + problems.joinIntoString (" "), true);
}

} // namespace kal
