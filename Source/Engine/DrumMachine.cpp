#include "Locks.h"
#include "Dsp.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "MidiMessage.h"
#include "Denormals.h"
#include "Maths.h"
#include "DrumMachine.h"
#include "Gain.h"
#include "AudioFiles.h"
#include "Base64.h"
#include "OwnTypes.h"
#include "XmlElement.h"

#include "Editors.h"
#include "Ideas.h"
#include "PluginManager.h"
#include "Theme.h"

#include <cmath>

namespace kal
{

PluginRef drumsRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "drums";
    r.name = "Kalibre Drums";
    r.manufacturer = "Kalibre";
    r.isInstrument = true;
    return r;
}

std::function<void (DrumMachine&, const kf::String&, std::function<void()>)> DrumMachine::edit;
std::function<const library::Index*()> DrumMachine::sounds;
std::function<void (const kf::String&, bool)> DrumMachine::say;

DevicePanel* makeDrumMachineEditor (DeviceInstance&, DrumMachine&);   // DrumMachineEditor.cpp

DrumMachine::DrumMachine (PluginManager& pm)
    : plugins (pm), current (drumkit::standard())
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<DrumMachine> ([] (DeviceInstance& held, DrumMachine& p) { return makeDrumMachineEditor (held, p); }), true);
    (void) panel;
}

DrumMachine::~DrumMachine()
{
    for (auto& p : pads) if (p.plugin) editors::close (p.plugin->getActiveEditor());
}

kf::audio::Processor::Description DrumMachine::describe() const
{
    Description d;
    d.descriptiveName = "Kalibre Drums: a kit of samples and plug-ins, and a step pattern";
    d.manufacturer = "Kalibre";
    d.identifier = "drums";
    d.instrument = true;
    return d;
}

void DrumMachine::perform (const kf::String& label, std::function<void()> change)
{
    if (edit) edit (*this, label, std::move (change));
    else change();
}

//==============================================================================
std::shared_ptr<const kf::audio::Buffer<float>> readDrumSound (const std::string& path, double rate, kf::String& error)
{
    if (path.empty()) return nullptr;
    auto r = audiofile::open (kf::File (kf::String (path)));
    if (! r || r->sampleRate <= 0) { error = kf::File (kf::String (path)).getFileName() + " isn't an audio file Kalibre can read."; return nullptr; }
    if (r->lengthInSamples > (std::int64_t) r->sampleRate * 30) { error = kf::File (kf::String (path)).getFileName() + " is longer than 30 seconds: a drum is a short sound."; return nullptr; }
    kf::audio::Buffer<float> raw (2, (int) r->lengthInSamples);
    audiofile::read (*r, raw, 0, raw.getNumSamples(), 0, true, true);
    if (r->numChannels == 1) raw.copyFrom (1, 0, raw, 0, 0, raw.getNumSamples());
    auto out = std::make_shared<kf::audio::Buffer<float>>();
    if (std::abs (r->sampleRate - rate) < 0.5)
        *out = std::move (raw);
    else
    {
        // Read once at the device's rate, so playing is a copy.
        const double ratio = r->sampleRate / rate;
        const int frames = (int) std::ceil (raw.getNumSamples() / ratio);
        out->setSize (2, frames);
        for (int c = 0; c < 2; ++c)
        {
            kf::dsp::LagrangeInterpolator interp;
            interp.process (ratio, raw.getReadPointer (c), out->getWritePointer (c), frames, raw.getNumSamples(), 0);
        }
    }
    return out;
}

DrumMachine::Sample DrumMachine::loadSample (const std::string& path, kf::String& error)
{
    if (path.empty()) return nullptr;
    if (auto it = sampleCache.find (path); it != sampleCache.end()) return it->second;
    Sample s = readDrumSound (path, rate, error);
    if (s) sampleCache[path] = s;
    return s;
}

void DrumMachine::setKit (drumkit::Kit k, std::vector<kf::String>* problems, bool changed)
{
    drumkit::matchLanes (k);
    // What each pad needs, made before the audio thread is held up.
    std::array<Sample, drumkit::maxPads> samples;
    std::array<std::unique_ptr<DeviceInstance>, drumkit::maxPads> made;
    std::array<bool, drumkit::maxPads> reuse {};
    std::array<int, drumkit::maxPads> from;
    from.fill (-1);
    std::array<bool, drumkit::maxPads> taken {};
    for (size_t i = 0; i < k.pads.size(); ++i)
    {
        auto& pad = k.pads[i];
        kf::String error;
        if (! pad.sample.empty())
        {
            samples[i] = loadSample (pad.sample, error);
            if (! samples[i] && problems) problems->push_back (error);
        }
        if (pad.hasPlugin())
        {
            // The same plug-in where it was, or moved with its pad: kept, not made again.
            for (size_t j = 0; j < pads.size(); ++j)
                if (! taken[j] && pads[j].plugin && pads[j].pluginRef == pad.plugin && (j == i || from[i] < 0))
                {
                    from[i] = (int) j;
                    if (j == i) break;
                }
            if (from[i] >= 0) { taken[(size_t) from[i]] = true; reuse[i] = true; }
            else
            {
                auto inst = plugins.create (pad.plugin, rate, block, error);
                if (inst)
                {
                    inst->setPlayConfigDetails (inst->getTotalNumInputChannels(), 2, rate, block);
                    inst->prepareToPlay (rate, block);
                    made[i] = std::move (inst);
                }
                else if (problems) problems->push_back (kf::String (pad.plugin.name) + " couldn't be loaded: " + error);
            }
        }
    }
    std::array<Pad, drumkit::maxPads> next;
    {
        const kf::ScopedLock sl (lock);
        for (size_t i = 0; i < k.pads.size(); ++i)
        {
            auto& n = next[i];
            n.sample = samples[i];
            n.samplePath = k.pads[i].sample;
            n.pluginRef = k.pads[i].plugin;
            if (reuse[i]) n.plugin = std::move (pads[(size_t) from[i]].plugin);
            else n.plugin = std::move (made[i]);
            n.midi.ensureSize (2048);
        }
        std::swap (pads, next);
        current = std::move (k);
    }
    // What isn't used any more goes, off the audio thread.
    for (auto& old : next) if (old.plugin) editors::close (old.plugin->getActiveEditor());
    next = {};
    for (auto it = sampleCache.begin(); it != sampleCache.end();)
    {
        bool used = false;
        for (auto& p : current.pads) used |= p.sample == it->first;
        it = used ? std::next (it) : sampleCache.erase (it);
    }
    // A plug-in's settings, as kept with the kit (on Undo, or opening the song).
    for (size_t i = 0; i < current.pads.size(); ++i)
        if (pads[i].plugin && ! current.pads[i].pluginState.empty() && ! reuse[i])
        {
            std::string m;
            if (kf::base64::blockFromText (kf::String (current.pads[i].pluginState), m)) pads[i].plugin->setStateInformation (m.data(), (int) m.size());
        }
    if (changed) tellStateChanged (Changed::settings);
    if (onKitChanged) onKitChanged();
}

DeviceInstance* DrumMachine::padPlugin (int i) const { return i >= 0 && i < drumkit::maxPads ? pads[(size_t) i].plugin.get() : nullptr; }

bool DrumMachine::padSounds (int i) const
{
    if (i < 0 || i >= (int) current.pads.size()) return false;
    return current.pads[(size_t) i].hasPlugin() ? pads[(size_t) i].plugin != nullptr : pads[(size_t) i].sample != nullptr;
}

void DrumMachine::audition (int pad, int velocity)
{
    auditionVelocity = velocity;
    auditionPad = pad;
}

//==============================================================================
void DrumMachine::prepareToPlay (double r, int b)
{
    const bool newRate = std::abs (r - rate) > 0.5;
    rate = r;
    block = b;
    scratch.setSize (4, kf::largest (b, 4096));
    if (newRate)
    {
        sampleCache.clear();
        auto k = current;
        for (auto& p : pads) { p.sample = nullptr; p.samplePath.clear(); }
        setKit (k, nullptr, false);   // the samples read again at the new rate
    }
    for (auto& p : pads)
        if (p.plugin)
        {
            p.plugin->setPlayConfigDetails (p.plugin->getTotalNumInputChannels(), 2, rate, block);
            p.plugin->prepareToPlay (rate, block);
        }
    reset();
}

void DrumMachine::releaseResources()
{
    for (auto& p : pads) if (p.plugin) p.plugin->releaseResources();
}

void DrumMachine::reset()
{
    for (auto& p : pads)
    {
        p.pos = -1;
        p.offIn = -1;
        p.heldNote = -1;
        if (p.plugin) p.plugin->reset();
    }
    playingStep = -1;
}

void DrumMachine::addTrigger (const Trigger& t)
{
    if (triggerCount < (int) triggers.size()) triggers[(size_t) triggerCount++] = t;
}

// The pattern's hits in this block: the song's position in quarter notes, round
// the loop if it wraps in the block; each hit on its very sample.
void DrumMachine::schedulePattern (int n)
{
    auto* ph = getPlayHead();
    if (ph == nullptr) { playingStep = -1; return; }
    const auto pos = ph->getPosition();
    if (! pos || ! pos->playing) { playingStep = -1; return; }
    const auto q = pos->ppq;
    const auto bpm = pos->bpm;
    if (! q || ! bpm || *bpm <= 0) return;
    const auto& g = current.pattern;
    const double len = (double) drumkit::patternLength (current);
    if (len <= 0) return;
    const double perQ = rate * 60.0 / *bpm;
    const int gate = kf::largest (1, (int) std::lround (g.gate * (double) g.stepTicks / PPQ * perQ));
    constexpr double eps = 0.01;   // ticks: a hit on the edge of two blocks plays once
    auto segment = [&] (double qa, double qb, int base)
    {
        const double a = qa * PPQ - eps, b = qb * PPQ - eps;
        for (auto c = (std::int64_t) std::floor (a / len); (double) c * len < b; ++c)
            for (int s = 0; s < g.steps; ++s)
            {
                double t = (double) c * len + (double) s * (double) g.stepTicks;
                if (s % 2 == 1) t += std::round (g.swing * (double) g.stepTicks);
                if (t < a || t >= b) continue;
                const int at = kf::limit (0, n - 1, base + (int) std::lround ((t / PPQ - qa) * perQ));
                playingStep = s;
                for (size_t l = 0; l < g.lanes.size() && l < current.pads.size(); ++l)
                {
                    const int v = (size_t) s < g.lanes[l].velocity.size() ? g.lanes[l].velocity[(size_t) s] : 0;
                    if (v > 0 && ! current.pads[l].mute) addTrigger ({ at, (int) l, v, gate, false });
                }
            }
    };
    const double qEnd = *q + n / perQ;
    const auto loop = pos->loop;
    if (pos->looping && loop && loop->ppqEnd > loop->ppqStart && *q < loop->ppqEnd && qEnd > loop->ppqEnd)
    {
        const int k = (int) std::lround ((loop->ppqEnd - *q) * perQ);
        segment (*q, loop->ppqEnd, 0);
        segment (loop->ppqStart, loop->ppqStart + (qEnd - loop->ppqEnd), k);
    }
    else segment (*q, qEnd, 0);
}

void DrumMachine::renderSamples (kf::audio::Buffer<float>& out, int from, int to)
{
    if (to <= from) return;
    for (size_t i = 0; i < current.pads.size(); ++i)
    {
        auto& p = pads[i];
        if (p.pos < 0 || ! p.sample || current.pads[i].hasPlugin()) continue;
        const auto& pad = current.pads[i];
        const float g = p.gain * kf::audio::decibelsToGain ((float) pad.volumeDb);
        const float angle = (float) ((pad.pan + 1.0) * kf::pi<double> / 4.0);   // constant power
        const float gl = g * std::cos (angle) * kf::sqrt2<float>, gr = g * std::sin (angle) * kf::sqrt2<float>;
        const auto& s = *p.sample;
        int at = (int) p.pos;
        const int count = kf::smallest (to - from, s.getNumSamples() - at);
        if (count > 0)
        {
            out.addFrom (0, from, s.getReadPointer (0, at), count, gl);
            out.addFrom (1, from, s.getReadPointer (1, at), count, gr);
        }
        at += kf::largest (0, count);
        p.pos = at >= s.getNumSamples() ? -1 : (double) at;
    }
}

void DrumMachine::processBlock (kf::audio::Buffer<float>& audio, kf::midi::Buffer& midi)
{
    kf::audio::ScopedNoDenormals noDenormals;
    audio.clear();
    const int n = audio.getNumSamples();
    const kf::ScopedTryLock sl (lock);
    if (! sl.isLocked()) { midi.clear(); return; }
    triggerCount = 0;
    const int padCount = (int) current.pads.size();

    if (const int a = auditionPad.exchange (-1); a >= 0 && a < padCount)
        addTrigger ({ 0, a, auditionVelocity.load(), (int) (rate * 0.2), false });
    // Notes played to it: the pads on those notes.
    for (const auto m : midi)
    {
        const kf::midi::Message msg (m.data, m.numBytes, (double) m.samplePosition);
        const int at = kf::limit (0, n - 1, m.samplePosition);
        if (msg.isNoteOn())
        {
            for (int i = 0; i < padCount; ++i)
                if (current.pads[(size_t) i].note == msg.getNoteNumber() && ! current.pads[(size_t) i].mute)
                    addTrigger ({ at, i, msg.getVelocity(), -1, false });
        }
        else if (msg.isNoteOff())
        {
            for (int i = 0; i < padCount; ++i)
                if (current.pads[(size_t) i].note == msg.getNoteNumber()) addTrigger ({ at, i, 0, 0, true });
        }
        else if (msg.isAllNotesOff() || msg.isAllSoundOff())
            for (int i = 0; i < padCount; ++i) addTrigger ({ at, i, 0, 0, true });
    }
    midi.clear();
    if (current.playsPattern) schedulePattern (n);
    else playingStep = -1;
    // In time order: an insertion sort, as stable_sort may allocate (few hits a block).
    for (int i = 1; i < triggerCount; ++i)
        for (int j = i; j > 0 && triggers[(size_t) j - 1].at > triggers[(size_t) j].at; --j)
            std::swap (triggers[(size_t) j - 1], triggers[(size_t) j]);

    // The plug-ins' notes: each hit, and its note-off after its step (or when the note played in ends).
    for (int i = 0; i < padCount; ++i)
    {
        auto& p = pads[(size_t) i];
        p.midi.clear();
        if (p.offIn >= 0 && p.offIn < n && p.heldNote >= 0) { p.midi.addEvent (kf::midi::Message::noteOff (1, p.heldNote), p.offIn); p.heldNote = -1; p.offIn = -1; }
        else if (p.offIn >= n) p.offIn -= n;
    }
    for (int t = 0; t < triggerCount; ++t)
    {
        const auto& tr = triggers[(size_t) t];
        auto& p = pads[(size_t) tr.pad];
        const auto& pad = current.pads[(size_t) tr.pad];
        if (tr.off)
        {
            if (p.heldNote >= 0 && p.offIn < 0) { p.midi.addEvent (kf::midi::Message::noteOff (1, p.heldNote), tr.at); p.heldNote = -1; }
            continue;
        }
        // A choke group: the others in it stop here.
        if (pad.choke > 0)
            for (int j = 0; j < padCount; ++j)
                if (j != tr.pad && current.pads[(size_t) j].choke == pad.choke)
                {
                    auto& o = pads[(size_t) j];
                    if (o.heldNote >= 0) { o.midi.addEvent (kf::midi::Message::noteOff (1, o.heldNote), tr.at); o.heldNote = -1; o.offIn = -1; }
                }
        if (p.heldNote >= 0) p.midi.addEvent (kf::midi::Message::noteOff (1, p.heldNote), tr.at);
        p.heldNote = pad.pluginNote;
        p.midi.addEvent (kf::midi::Message::noteOn (1, pad.pluginNote, (std::uint8_t) kf::limit (1, 127, tr.velocity)), tr.at);
        if (tr.gate >= 0)
        {
            const int off = tr.at + tr.gate;
            if (off < n) { p.midi.addEvent (kf::midi::Message::noteOff (1, pad.pluginNote), off); p.heldNote = -1; p.offIn = -1; }
            else p.offIn = off - n;
        }
        else p.offIn = -1;   // played in: its own note-off ends it
    }

    // The samples, a stretch at a time between hits.
    int at = 0;
    for (int t = 0; t < triggerCount; ++t)
    {
        const auto& tr = triggers[(size_t) t];
        if (tr.off) continue;
        renderSamples (audio, at, tr.at);
        at = tr.at;
        const auto& pad = current.pads[(size_t) tr.pad];
        if (pad.choke > 0)
            for (int j = 0; j < padCount; ++j)
                if (j != tr.pad && current.pads[(size_t) j].choke == pad.choke) pads[(size_t) j].pos = -1;
        auto& p = pads[(size_t) tr.pad];
        if (p.sample && ! pad.hasPlugin()) { p.pos = 0; p.gain = (float) tr.velocity / 127.0f; }
    }
    renderSamples (audio, at, n);

    // The plug-ins, each on its own and mixed in.
    for (int i = 0; i < padCount; ++i)
    {
        auto& p = pads[(size_t) i];
        if (! p.plugin || n > scratch.getNumSamples()) continue;
        const auto& pad = current.pads[(size_t) i];
        const int channels = kf::smallest (scratch.getNumChannels(), kf::largest (2, p.plugin->getTotalNumInputChannels(), p.plugin->getTotalNumOutputChannels()));
        kf::audio::Buffer<float> view (scratch.getArrayOfWritePointers(), channels, n);
        view.clear();
        p.plugin->processBlock (view, p.midi);
        if (pad.mute) continue;
        const float g = kf::audio::decibelsToGain ((float) pad.volumeDb);
        const float angle = (float) ((pad.pan + 1.0) * kf::pi<double> / 4.0);
        audio.addFrom (0, 0, view.getReadPointer (0), n, g * std::cos (angle) * kf::sqrt2<float>);
        audio.addFrom (1, 0, view.getReadPointer (view.getNumChannels() > 1 ? 1 : 0), n, g * std::sin (angle) * kf::sqrt2<float>);
    }
}

//==============================================================================
std::vector<std::uint8_t> DrumMachine::getState() const
{
    auto k = current;
    for (size_t i = 0; i < k.pads.size(); ++i)
        if (auto* plug = pads[i].plugin.get())
        {
            const auto m = plug->getStateInformation();
                        k.pads[i].pluginState = kf::base64::blockToText (m.data(), m.size());
        }
    const auto text = drumkit::toJson (k);
    return { text.begin(), text.end() };
}

void DrumMachine::setState (const std::uint8_t* data, std::size_t size)
{
    auto k = drumkit::fromJson (std::string (reinterpret_cast<const char*> (data), size));
    if (! k) return;
    // A plug-in kept by setKit gets its settings put back too (Undo of a change inside it).
    auto kit = *k;
    setKit (kit);
    for (size_t i = 0; i < kit.pads.size(); ++i)
        if (pads[i].plugin && ! kit.pads[i].pluginState.empty())
        {
            std::string m;
            if (kf::base64::blockFromText (kf::String (kit.pads[i].pluginState), m)) pads[i].plugin->setStateInformation (m.data(), (int) m.size());
        }
}

} // namespace kal
