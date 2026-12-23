#include "AheadTrack.h"
#include "Clock.h"
#include "Gain.h"
#include "Denormals.h"
#include "AudioBuffer.h"
#include "Maths.h"
#include "BuiltFor.h"
#include "XmlElement.h"
#include "Engine.h"
#include "Base64.h"
#include "Messages.h"
#include "Threads.h"
#include "Folders.h"
#include "OwnAudioDevice.h"
#include "OwnMidi.h"
#include "Events.h"
#include "PluginApartWorkgroup.h"

#include <unordered_map>
#include "NetworkMidi.h"
#include "JsfxDevice.h"

#include "Edit.h"
#include "AudioFiles.h"
#include "TimedPlugin.h"
#include "HardwareInsert.h"
#include "Surround.h"
#include "Mp3Writer.h"
#include "NoteSplitter.h"
#include "MorphProcessor.h"
#include "SplitProcessor.h"


namespace kal
{

bool mustRunAlone (DeviceInstance& p)
{
    if (auto* t = kfOf<TimedPlugin> (&p)) return kfOf<HardwareInsert> (&t->deviceInstance()) != nullptr;
    return kfOf<HardwareInsert> (&p) != nullptr;
}

namespace
{
// The sound card's audio workgroup (an os_workgroup_t, retained), for the graph's workers.
void* workgroupOf (const kf::audio::Device& d)
{
   #if KF_MAC
    return d.copyWorkgroup();
   #else
    kf::ignoreUnused (d);
    return nullptr;
   #endif
}


// The song's tracks by id, for the engine's sync: Project::track is a search of the
// track list, and the sync asks for every track's output, place and folder. With
// thousands of tracks (0175) that was a search inside a loop over them all.
struct TrackLookup
{
    std::unordered_map<Id, const Track*> byId;
    std::unordered_map<Id, int> place;
    explicit TrackLookup (const Project& p)
    {
        for (size_t i = 0; i < p.tracks.size(); ++i) { byId[p.tracks[i].id] = &p.tracks[i]; place[p.tracks[i].id] = (int) i; }
        byId[p.master.id] = &p.master;
        for (auto& c : p.cue) byId[c.id] = &c;
    }
    const Track* track (Id id) const
    {
        if (id == 0) return nullptr;
        const auto it = byId.find (id);
        return it != byId.end() ? it->second : nullptr;
    }
    int indexOf (Id id) const { const auto it = place.find (id); return it != place.end() ? it->second : -1; }
    // As Project::isInside and Project::outputOf, without the searching.
    bool isInside (Id id, Id folder) const
    {
        const auto* t = track (id);
        int guard = 0;
        while (t && t->parent != 0 && guard++ < 1000)
        {
            if (t->parent == folder) return true;
            t = track (t->parent);
        }
        return false;
    }
    Id outputOf (Id id) const
    {
        const auto* t = track (id);
        if (! t || t->kind == TrackKind::Master || t->isCue()) return 0;
        if (t->output != 0 && t->output != id && track (t->output) && ! isInside (t->output, id)) return t->output;
        return t->parent;
    }
};
} // namespace
using IOProc = GraphEnd;

Engine::Engine (PluginManager& pm) : pluginManager (pm)
{
    syncInput = [this] (const kf::String& device, const kf::midi::Message& m) { syncDevices.input (device, m); };
    // Kalibre's own network MIDI session (off the Mac, 0129): played in as a port of its own.
    networkmidi::setReceiver ([this] (const kf::midi::Message& m) { incoming (networkmidi::portId, m); });
    graph.setPlayHead (this);
    // The hardware insert shares the interface's bus: one at a time (decision 0078).
    graph.midiRoomOf = [] (DeviceInstance& p) { auto* s = kfOf<TrackSource> (&p); return s != nullptr ? s->midiRoom.load() : 0; };
    graph.madeMidiRoom = [] (DeviceInstance& p, int room)
    {
        if (auto* t = kfOf<TimedPlugin> (&p)) t->makeMidiRoom (room);
    };
    graph.runsAlone = [] (DeviceInstance& p) { return mustRunAlone (p); };
    // Tracks played ahead of the block (0204): not one whose modulator follows a sound, or that
    // keeps what comes in; nor a plug-in with its window open, whose knobs are heard at once,
    // or one apart, ARA's, tapped for recording, or sharing the interface.
    graph.setSong ({ &shared.clock, &playing, &recording, &loopOn, &loopStart, &loopEnd });
    graph.aheadSource = [] (DeviceInstance& p) -> TrackSource*
    {
        auto* s = kfOf<TrackSource> (&p);
        return s != nullptr && ! s->follows.load() && ! s->keepsInput() ? s : nullptr;
    };
    graph.mayPlayAhead = [] (DeviceInstance& p)
    {
        if (auto* t = kfOf<TimedPlugin> (&p))
            return ! t->isApart() && ! t->stayWithBlock.load() && t->tap.load() == nullptr && ! mustRunAlone (p)
                && t->deviceInstance().getActiveEditor() == nullptr;
        return kfOf<HeldDelay> (&p) != nullptr;
    };
    tempo.post (std::make_unique<TempoMap>());
    // After every rebuild: how late each fader, send and plug-in hears its track (0096).
    graph.onRebuilt = [this] { lineUpAutomation(); };
    // The graph's own ends exist from the start, so a project can be synced
    // (and rendered) with no audio device at all. Its channels are set first:
    // a connection to a channel the end doesn't have yet is refused.
    graph.setPlayConfigDetails (2, 2, rate, blockSize);
    audioIn = graph.addNode (std::make_unique<IOProc> (IOProc::audioInputNode));
    audioOut = graph.addNode (std::make_unique<IOProc> (IOProc::audioOutputNode));
    midiIn = graph.addNode (std::make_unique<IOProc> (IOProc::midiInputNode));
    metronomeNode = graph.addNode (std::make_unique<Metronome> (shared));
    playerOwn.setGraph (&graph);   // ready for whatever sound card calls it
    startTimerHz (20);
}

Engine::~Engine()
{
    graph.onRebuilt = nullptr;   // nothing to line up while it goes (0096)
    networkmidi::setReceiver (nullptr);
    stopTimer();
    deviceManager.removeChangeListener (this);
    deviceManager.removeAudioCallback (this);
    ownMidiInputs.reset();
    playerOwn.setGraph (nullptr);
    while (! araSessions.empty()) endAra (araSessions.begin()->first, true);
    for (auto& [id, node] : allDevices)
        if (auto* d = deviceInstanceOf (node)) d->removeListener (this);
    graph.clear();
}

kf::String Engine::startAudio (bool withInputs)
{
    return startAudioWith (owndevices::makeTypes(), withInputs);
}

kf::String Engine::startAudioWith (std::vector<std::unique_ptr<kf::audio::DeviceType>> kinds, bool withInputs)
{
    // Kalibre's own kinds of device, the only ones (0199 layer 7, piece 5b), in Kalibre's own
    // manager: what Audio.xml last saved, else the system's default. An Audio.xml from JUCE's
    // kinds ("CoreAudio") names the same devices by the same names, so they're found by name.
    auto saved = kf::parseXML (kf::folders::support().getChildFile ("Audio.xml"));
    for (auto& t : kinds)
        deviceManager.addAudioDeviceType (std::move (t));
    if (saved != nullptr && saved->hasAttribute ("deviceType")) saved->setAttribute ("deviceType", owndevices::ownTypeFor (saved->getStringAttribute ("deviceType")));
    auto error = deviceManager.initialise (withInputs ? 2 : 0, 2, saved.get(), true);
    deviceManager.addChangeListener (this);

    // Every MIDI keyboard plugged in is listened to (Kalibre's own ports, 0193 layer 6), each
    // port by JUCE's identifier. Every message comes here first: learned controllers, control
    // surfaces and sync are taken out; the rest is played into the tracks.
    if (ownmidi::wanted())
        ownMidiInputs = std::make_unique<ownmidi::Inputs> ([this] (const kf::String& from, const kf::midi::Message& m) { incoming (from, m); });

    playerOwn.setGraph (&graph);
    deviceManager.addAudioCallback (this);
    shape.clear();   // rewire with the device's inputs known
    return error;
}

void Engine::changeListenerCallback (kf::ChangeBroadcaster*)
{
    // Only what was chosen (JUCE's lastExplicitSettings): nothing is written while the
    // system's default is all there's been.
    if (auto state = deviceManager.createStateXml())
    {
        const auto file = kf::folders::support().getChildFile ("Audio.xml");
        const auto now = state->toString().toStdString();
        if (! file.existsAsFile() || file.loadFileAsString().toStdString() != now)
            file.replaceWithText (kf::String::fromUTF8 (now.c_str()));
    }
}

//==============================================================================
void Engine::audioDeviceAboutToStart (kf::audio::Device* device)
{
    rate = device->getCurrentSampleRate();
    blockSize = device->getCurrentBufferSizeSamples();
    startedInputs = device->getActiveInputChannels().countNumberOfSetBits();
    cardLatency = device->getOutputLatencyInSamples();
    graph.setWorkgroup (workgroupOf (*device));   // the workers are audio threads too (decision 0078)
    apartworkgroup::setDevice (device->getName());   // and plug-ins' helpers' playing threads (0192, layer 5)
    shared.clock.rate = rate;
    cache.setSampleRate (rate);
    playerOwn.aboutToStart (rate, blockSize, startedInputs, device->getActiveOutputChannels().countNumberOfSetBits());
    // The interface's channels may have changed: wire the outputs again.
    kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken)]
    {
        if (alive.expired()) return;
        shape.clear();
        if (onAudioReady) onAudioReady();
    });
}

void Engine::audioDeviceStopped()
{
    playerOwn.stopped();
}

void Engine::audioDeviceIOCallback (const float* const* ins, int numIns, float* const* outs, int numOuts, int n)
{
    // Very quiet numbers (a reverb's tail dying away) flushed to zero: computed as they are,
    // they slow every processor that meets them many times over (0142).
    const kf::audio::ScopedNoDenormals noDenormals;
    const auto callbackStart = kf::time::ticks();
    auto& c = shared.clock;
    const auto* map = tempo.take();
    double p = pos.load();
    c.jumped = false;
    // seekTo holds noJump unless a jump is asked for. Positions can be below
    // zero (a count-in starts before the song), so "none" is far below any.
    if (const double s = seekTo.exchange (noJump); s > noJump / 2)
    {
        p = s;
        c.jumped = true;
    }
    c.playing = playing.load();
    // With others in a Link session, playing starts on the session's next bar.
    const int quantum = map ? map->meterAt (map->tickAt (p)).numerator * 4 / map->meterAt (map->tickAt (p)).denominator : 4;
    if (c.playing && waitingForLink.load() && map)
    {
        if (syncDevices.holdStartForLink (*map, kf::largest (1, quantum))) c.playing = false;
        else waitingForLink = false;
    }
    c.recording = recording.load();
    c.recordFrom = recordFrom.load();
    c.start = p;
    c.samples = n;
    c.rate = rate;
    c.wrapAt = -1;
    double next = p;
    if (c.playing)
    {
        next = c.carryOn ({ loopOn.load(), loopStart.load(), loopEnd.load() });
    }
    if (map)
    {
        const double ticks = c.tellMusic (*map, { loopOn.load(), loopStart.load(), loopEnd.load() }, info);
        shared.songTicks = c.playing ? ticks : -1.0;
    }
    // Hardware inserts (decision 0040) read the inputs and add to the outputs.
    auto& hw = HardwareBus::get();
    hw.inputs = ins;
    hw.numInputs = numIns;
    hw.numOutputs = numOuts;
    hw.samples = n;
    hw.live = true;
    if (hw.sends.getNumChannels() < numOuts || hw.sends.getNumSamples() < n) hw.sends.setSize (kf::largest (numOuts, 2), kf::largest (n, 4096), false, false, true);
    hw.sends.clear();
    playerOwn.play (ins, numIns, outs, numOuts, n);
    for (int ch = 0; ch < numOuts; ++ch)
        if (outs[ch])
        {
            kf::audio::vec::add (outs[ch], hw.sends.getReadPointer (ch), n);
            // The last guard: what isn't a number never reaches the card (0220).
            if (! kf::audio::vec::allFinite (outs[ch], n)) std::fill_n (outs[ch], n, 0.0f);
        }
    hw.live = false;
    if (map)
    {
        // Sync messages are timed to when this block is heard.
        double latencyMs = 0;
        latencyMs = cardLatency.load (std::memory_order_relaxed) * 1000.0 / rate;
        syncDevices.block (c, *map, kf::time::msCounterHiRes() + latencyMs, kf::largest (1, quantum));
    }
    if (c.playing)
    {
        // When and where this block began, for the playhead between blocks (0121).
        stampSeq.fetch_add (1, std::memory_order_acq_rel);
        stampPos.store (p, std::memory_order_relaxed);
        stampMs.store (kf::time::ticksToSeconds (callbackStart) * 1000.0, std::memory_order_relaxed);
        stampSeq.fetch_add (1, std::memory_order_acq_rel);
        pos.store (next);
    }
    else pos.store (p);
    // A block that took longer than it lasts is a dropout (decision 0038).
    if (kf::time::ticksToSeconds (kf::time::ticks() - callbackStart) > n / rate) ++late;
}

//==============================================================================
double Engine::cpu()
{
    const double now = kf::time::msCounterHiRes() / 1000.0;
    if (const double since = now - aheadAsked; since > 0.5)
    {
        const double busy = graph.aheadBusySeconds();
        aheadShare = graph.aheadThreads() > 0 && since < 5.0 ? (busy - aheadSeconds) / (since * (graph.aheadThreads() + 1)) : 0.0;
        aheadSeconds = busy;
        aheadAsked = now;
    }
    return kf::smallest (1.0, deviceManager.getCpuUsage() + aheadShare);
}

void Engine::play()
{
    if (countInSeconds > 0 && ! playing)
    {
        // A count-in starts that much earlier with the clicks forced on.
        if (auto* m = kfOf<Metronome> (metronomeNode ? metronomeNode->getProcessor() : nullptr))
            m->countInUntil = pos.load();
        seekTo = pos.load() - countInSeconds;
        recordFrom = pos.load();
    }
    else if (! playing) recordFrom = noJump;
    waitingForLink = syncDevices.linkOn() && syncDevices.linkPeers() > 0;
    playing = true;
}

void Engine::stop()
{
    playing = false;
    recording = false;
}

void Engine::setRecording (bool r) { recording = r; }

void Engine::locate (double seconds)
{
    if (playing) seekTo = seconds;
    else { pos = seconds; seekTo = seconds; }
}

double Engine::heardPosition()
{
    return playing ? pos.load() - graph.getLatencySamples() / rate : pos.load();
}

double Engine::smoothPosition() const
{
    if (! playing.load()) return pos.load();
    double at = 0, ms = 0;
    for (int tries = 0; tries < 8; ++tries)
    {
        const auto before = stampSeq.load (std::memory_order_acquire);
        if (before & 1u) continue;
        at = stampPos.load (std::memory_order_relaxed);
        ms = stampMs.load (std::memory_order_relaxed);
        if (stampSeq.load (std::memory_order_acquire) == before) break;
    }
    if (ms <= 0) return pos.load() - graph.getLatencySamples() / rate;
    // Never further than a few blocks on: if the audio stops coming, neither does the playhead.
    const double since = kf::limit (0.0, 0.25, kf::time::ticksToSeconds (kf::time::ticks()) - ms / 1000.0);
    double x = at + since;
    const double le = loopEnd.load(), ls = loopStart.load();
    if (loopOn.load() && le > ls && at < le && x >= le) x = ls + (x - le);
    return x - graph.getLatencySamples() / rate;
}

void Engine::setLoop (bool on, double start, double end)
{
    loopStart = start;
    loopEnd = end;
    loopOn = on;
}

int Engine::latencySamples() { return graph.getLatencySamples(); }

//==============================================================================
void Engine::setMappings (std::vector<MidiMapping> maps)
{
    const std::lock_guard<std::mutex> lock (mappingLock);
    mappings = std::move (maps);
}

void Engine::incoming (const kf::String& from, const kf::midi::Message& m)
{
    if (m.isActiveSense()) return;
    if (m.isNoteOn()) notesPlayedIn.fetch_add (1, std::memory_order_relaxed);
    // A control surface's own port (decision 0034).
    if (surfaceInput && surfaceInput (from, m)) return;
    // Sync from another device (decision 0033).
    if (m.isMidiClock() || m.isMidiStart() || m.isMidiStop() || m.isMidiContinue() || m.isSongPositionPointer()
        || m.isQuarterFrame() || m.isFullFrame()
        || (m.isSysEx() && m.getSysExDataSize() >= 4 && m.getSysExData()[0] == 0x7F && m.getSysExData()[2] == 0x06))   // MMC
    {
        if (syncInput) syncInput (from, m);
        return;
    }
    if (m.getRawDataSize() > 3) return;
    std::uint8_t bytes[3] {};
    for (int i = 0; i < m.getRawDataSize(); ++i) bytes[i] = m.getRawData()[i];

    // MIDI learn (decision 0032): the next controller is learned; learned ones move their control.
    {
        int channel = 0, controller = 0;
        if (learning.load() && midimap::keyOf (bytes, channel, controller))
        {
            learning = false;
            kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken), channel, controller] { if (! alive.expired() && onLearned) onLearned (channel, controller); });
            return;
        }
        const std::lock_guard<std::mutex> lock (mappingLock);
        const int index = midimap::match (mappings, bytes);
        if (index >= 0)
        {
            const auto map = mappings[(size_t) index];
            const double value = midimap::normalised (bytes);
            kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken), map, value] { if (! alive.expired() && onMapped) onMapped (map, value); });
            return;
        }
    }

    // Step input (decision 0076): the window writes the notes; they're still heard.
    if (stepInputOn.load() && (m.isNoteOn() || m.isNoteOff()))
    {
        const int pitch = m.getNoteNumber(), velocity = m.getVelocity();
        const bool on = m.isNoteOn();
        kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken), pitch, velocity, on] { if (! alive.expired() && onStepKey) onStepKey (pitch, velocity, on); });
    }

    if (chordInputOn.load() && (m.isNoteOn() || m.isNoteOff()))
    {
        const int pitch = m.getNoteNumber(), velocity = m.getVelocity();
        const bool on = m.isNoteOn();
        kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken), pitch, velocity, on] { if (! alive.expired() && onChordKey) onChordKey (pitch, velocity, on); });
    }

    collect (m);

    capture::Event e;
    e.wallSeconds = kf::time::msCounterHiRes() / 1000.0;
    e.songTicks = shared.songTicks.load();
    for (int i = 0; i < m.getRawDataSize(); ++i) e.bytes[i] = m.getRawData()[i];
    shared.midiCapture.push (e);
}

void Engine::audition (Id track, int pitch, int velocity, double seconds)
{
    auto it = tracks.find (track);
    if (it == tracks.end() || ! it->second.source) return;
    // The track's source passes on whatever arrives at the MIDI input node only
    // for the live track, so an audition goes through the collector to the live one,
    // which the window makes the track being edited.
    collect (kf::midi::Message::noteOn (1, pitch, (std::uint8_t) kf::limit (1, 127, velocity)));
    // The note-off comes later: only if this engine is still there then.
    kf::Timer::callAfterDelay ((int) (seconds * 1000), [this, pitch, life = std::weak_ptr<bool> (aliveToken)]
    {
        if (life.expired()) return;
        collect (kf::midi::Message::noteOff (1, pitch));
    });
}

void Engine::collect (const kf::midi::Message& m)
{
    playerOwn.getCollector().add (m.getRawData(), m.getRawDataSize());
}

//==============================================================================
Id Engine::deviceOf (const kf::audio::Processor* p) const
{
    for (auto& [id, node] : deviceNodes)
        if (node)
            if (auto* d = deviceInstanceOf (node); d != nullptr && &d->get() == p) return id;
    return 0;
}

Id Engine::deviceIdOf (const DeviceInstance* d) const
{
    for (auto& [id, node] : deviceNodes)
        if (node && deviceInstanceOf (node) == d) return id;
    return 0;
}

void Engine::touched (DeviceInstance* p, int index, float value, int gesture)
{
    auto send = [this, alive = std::weak_ptr<bool> (aliveToken), p, index, value, gesture]
    {
        if (alive.expired()) return;   // sent from another thread, arrived after this engine had gone
        const Id dev = deviceIdOf (p);
        if (dev == 0 || ! onTouched) return;
        Touch t;
        t.device = dev;
        t.param = index;
        t.value = value;
        t.gesture = gesture;
        if (const auto& all = p->getParameters(); index >= 0 && index < (int) all.size()) t.name = all[(size_t) index]->getName (64);
        onTouched (t);
    };
    if (kf::messages::isThisTheMessageThread())
    {
        if (quietTouches > 0) return;   // a state being put back, not a hand (0133)
        if (gesture == 1) settling.erase (p);
        send();
    }
    else kf::messages::post (send);
}

void Engine::audioProcessorParameterChanged (DeviceInstance* p, int index, float value) { touched (p, index, value, 0); }
void Engine::audioProcessorParameterChangeGestureBegin (DeviceInstance* p, int index)
{
    const auto& all = p->getParameters();
    touched (p, index, index >= 0 && index < (int) all.size() ? all[(size_t) index]->getValue() : 0.0f, 1);
}
void Engine::audioProcessorParameterChangeGestureEnd (DeviceInstance* p, int index)
{
    const auto& all = p->getParameters();
    touched (p, index, index >= 0 && index < (int) all.size() ? all[(size_t) index]->getValue() : 0.0f, 2);
}

void Engine::audioProcessorChanged (DeviceInstance* p, const DeviceInstance::ChangeDetails& d)
{
    if (d.latencyChanged)
        kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken), p]
        {
            if (alive.expired()) return;
            // The wrapper takes on the plug-in's new latency before the graph lines things up again.
            for (auto& [id, node] : deviceNodes)
                if (deviceInstanceOf (node) == p)
                    if (auto* t = kfOf<TimedPlugin> (node->getProcessor())) t->latencyChanged();
            graph.rebuild();
        });
    if (d.nonParameterStateChanged && onDevicePluginChanged)
        // Only while this engine lives: a message can arrive after it has gone (a test's engine, or a song closed).
        kf::messages::post ([this, alive = std::weak_ptr<bool> (aliveToken), p] { if (! alive.expired() && ! stillSettling (p) && onDevicePluginChanged) onDevicePluginChanged(); });
}

// Whether a plug-in that says it's changed is only finishing loading.
bool Engine::stillSettling (const DeviceInstance* p)
{
    const auto it = settling.find (p);
    if (it == settling.end()) return false;
    const auto now = kf::time::msCounter();
    // Not for ever, for one that never stops saying so.
    if (now - it->second.last >= settleMs || now - it->second.made >= settleMs * 4) { settling.erase (it); return false; }
    it->second.last = now;
    return true;
}

// Delay compensation and automation (0096): a track's lanes are drawn for the
// song position its Source is playing, but the sound reaches its plug-ins,
// fader and sends later, by the delay of what's before each. Each is told
// how much later, so it reads its lane for the sound it's hearing.
void Engine::lineUpAutomation()
{
    const auto into = graph.latencyInto();
    auto at = [&into] (const Node::Ptr& n) { auto it = n ? into.find (n->nodeID.uid) : into.end(); return it != into.end() ? it->second : 0; };
    std::map<Id, int> sourceOut;   // how late each track's Source plays, as the graph counts it
    for (auto& [id, tn] : tracks)
    {
        if (! tn.source) continue;
        const int base = at (tn.source) + tn.source->getProcessor()->getLatencySamples();
        sourceOut[id] = base;
        if (tn.fader)
            if (auto* f = kfOf<Fader> (tn.fader->getProcessor())) f->automationDelay = kf::largest (0, at (tn.fader) - base);
        for (auto& [to, node] : tn.sends)
            if (auto* g = node ? kfOf<SendGain> (node->getProcessor()) : nullptr) g->automationDelay = kf::largest (0, at (node) - base);
        if (auto* gate = tn.gate ? kfOf<FxGate> (tn.gate->getProcessor()) : nullptr) gate->automationDelay = at (tn.gate);
    }
    for (auto& [id, node] : deviceNodes)
        if (auto* tp = node ? kfOf<TimedPlugin> (node->getProcessor()) : nullptr)
        {
            const auto t = trackOf.find (id);
            const auto s = t != trackOf.end() ? sourceOut.find (t->second) : sourceOut.end();
            tp->automationDelay = s != sourceOut.end() ? kf::largest (0, at (node) - s->second) : 0;
        }
}

// Ended with its plug-in stopped, as ARA asks (its regions leave the plug-in's renderers). When
// the plug-in goes too, it isn't started again, and its document waits for it.
void Engine::endAra (Id device, bool pluginGoes)
{
    const auto it = araSessions.find (device);
    if (it == araSessions.end()) return;
    const auto of = araOwner.find (device);
    auto* owner = of != araOwner.end() ? of->second : nullptr;
    graph.suspendProcessing (true);
    if (owner != nullptr) owner->releaseResources();
    if (pluginGoes && owner != nullptr && it->second && it->second->leavePlugin()) araLeaving.push_back ({ owner, std::move (it->second) });
    araOwner.erase (device);
    araSessions.erase (it);
    if (auto* tp = owner != nullptr ? kfOf<TimedPlugin> (owner) : nullptr) tp->stayWithBlock = false;
    if (owner != nullptr && ! pluginGoes) owner->prepareToPlay (rate, graph.preparedBlock());
    graph.suspendProcessing (false);
}

void Engine::newSong()
{
    while (! araSessions.empty()) endAra (araSessions.begin()->first, true);
    for (auto& [vid, node] : allDevices)
    {
        if (auto* d = deviceInstanceOf (node)) d->removeListener (this);
        bury (node);
    }
    allDevices.clear();
    allKeys.clear();
    deviceNodes.clear();
    trackOf.clear();
    shape.clear();
}

void Engine::bury (Node::Ptr node)
{
    if (! node) return;
    settling.erase (deviceInstanceOf (node));
    // An X/Y Morph's corners' windows go with it, not when it's finally let go of (0114).
    if (auto* morph = kfOf<MorphProcessor> (deviceInstanceOf (node)))
        for (int c = 0; c < 4; ++c) morph->closeCornerWindow (c);
    // So do the Multiband's and Stereo Split's parts' (0126, 0127).
    if (auto* parts = kfOf<SplitProcessor> (deviceInstanceOf (node))) parts->closeWindows();
    graph.removeNode (node->nodeID);
    graveyard.push_back ({ node, kf::time::msCounter() });
}

// A removed node is deleted here, on a timer of the engine's own, and only when
// nothing else holds it: JUCE's graph keeps one until its next block on the audio
// thread, the plan until it's replaced. Once ours was let go after a second and a
// half whatever else held it, so a plug-in was deleted whenever JUCE's graph
// happened to let go (Groove Agent SE crashed inside its own clean-up there, on
// the Mac). And never while a window of it is open: a plug-in is told its window
// is going before it goes (0056).
bool Engine::readyToGo (const Node& node, std::uint32_t buried, std::uint32_t now)
{
    if (now - buried < 1500) return false;
    if (node.stillHeld()) return false;   // by the graph, a plan, or a caller
    if (auto* t = kfOf<TimedPlugin> (node.getProcessor()))
        if (t->deviceInstance().getActiveEditor() != nullptr) return false;
    if (auto* p = node.getProcessor(); p != nullptr && p->getActiveEditor() != nullptr) return false;
    return true;
}

void Engine::letGoOfOld (std::uint32_t now)
{
    // One at a time, each deleted before the next is looked at.
    for (size_t i = 0; i < graveyard.size();)
    {
        if (! readyToGo (*graveyard[i].first, graveyard[i].second, now)) { ++i; continue; }
        auto node = std::move (graveyard[i].first);
        graveyard.erase (graveyard.begin() + (long) i);
        const auto* was = deviceInstanceOf (node);
        node = nullptr;
        std::erase_if (araLeaving, [was] (const auto& a) { return was != nullptr && a.first == was; });
    }
}

void Engine::timerCallback()
{
    if (++loadCountdown >= 10) { loadCountdown = 0; measureLoad(); }
    // How late the card plays can change as it runs (JACK's connections): asked here, never on
    // the audio thread, where each block's asking was most of an idle Kalibre's work (UAT 23 December).
    if (++latencyCountdown >= 100)
    {
        latencyCountdown = 0;
        if (auto* d = deviceManager.getCurrentAudioDevice(); d != nullptr && d->isPlaying()) cardLatency = d->getOutputLatencyInSamples();
    }
    letGoOfOld (kf::time::msCounter());
    for (auto& [id, t] : tracks)
        if (auto* s = kfOf<TrackSource> (t.source ? t.source->getProcessor() : nullptr)) s->data.collect();
    tempo.collect();
}

//==============================================================================
DeviceInstance* Engine::deviceInstanceOf (const Node::Ptr& node)
{
    if (! node) return nullptr;
    if (auto* t = kfOf<TimedPlugin> (node->getProcessor())) return &t->deviceInstance();
    return nullptr;
}

kf::audio::Parameter* Engine::parameterOf (Id device, int index) const
{
    auto* d = deviceInstance (device);
    if (d == nullptr) return nullptr;
    const auto& all = d->getParameters();
    return index >= 0 && index < (int) all.size() ? all[(size_t) index] : nullptr;
}

DeviceInstance* Engine::deviceInstance (Id device) const
{
    auto it = deviceNodes.find (device);
    return it == deviceNodes.end() ? nullptr : deviceInstanceOf (it->second);
}

void Engine::measureLoad()
{
    // Each plug-in's tail, as it says it now (0202): a few at a time.
    for (int k = 0; k < 32 && ! deviceNodes.empty(); ++k)
    {
        auto it = deviceNodes.upper_bound (tailRead);
        if (it == deviceNodes.end()) { tailRead = 0; break; }
        tailRead = it->first;
        if (auto* t = it->second ? kfOf<TimedPlugin> (it->second->getProcessor()) : nullptr; t != nullptr && t->deviceInstance().asPlugin() != nullptr) t->readTail();
    }
    // Each track's plug-ins' share of real time since the last look (decision 0038).
    const auto now = kf::time::ticks();
    const double elapsed = kf::time::ticksToSeconds (now - lastLoadTicks);
    lastLoadTicks = now;
    if (elapsed <= 0) return;
    std::map<Id, double> load;
    for (auto& [track, devices] : trackDevices)
    {
        double busy = 0;
        for (auto d : devices)
        {
            auto it = deviceNodes.find (d);
            if (it == deviceNodes.end() || ! it->second) continue;
            if (auto* t = kfOf<TimedPlugin> (it->second->getProcessor()))
            {
                const auto total = t->busyTicks.load();
                busy += kf::time::ticksToSeconds (total - lastBusy[d]);
                lastBusy[d] = total;
            }
        }
        load[track] = busy / elapsed;
    }
    trackLoad = std::move (load);
}

float Engine::matchingDb (Id device) const
{
    auto it = deviceNodes.find (device);
    if (it == deviceNodes.end() || ! it->second) return 0;
    auto* tp = kfOf<TimedPlugin> (it->second->getProcessor());
    return tp ? tp->match.appliedDb.load() : 0.0f;
}

double Engine::secondsIn (Id device) const
{
    const auto it = deviceNodes.find (device);
    if (it == deviceNodes.end() || ! it->second) return 0;
    const auto* t = kfOf<TimedPlugin> (it->second->getProcessor());
    return t != nullptr ? kf::time::ticksToSeconds (t->busyTicks.load()) : 0.0;
}

bool Engine::isResting (Id device) const
{
    const auto it = deviceNodes.find (device);
    const auto* t = it != deviceNodes.end() && it->second ? kfOf<TimedPlugin> (it->second->getProcessor()) : nullptr;
    return t != nullptr && t->isResting();
}

double Engine::trackCpu (Id track) const
{
    auto it = trackLoad.find (track);
    return it == trackLoad.end() ? 0.0 : it->second;
}

int Engine::dropouts() const
{
    int xruns = 0;
    if (auto* d = deviceManager.getCurrentAudioDevice()) xruns = kf::largest (0, d->getXRunCount());
    return late.load() + xruns - dropoutBase;
}

void Engine::resetDropouts()
{
    late = 0;
    dropoutBase = 0;
    dropoutBase = dropouts();
}

Fader* Engine::fader (Id track) const
{
    auto it = tracks.find (track);
    return it == tracks.end() || ! it->second.fader ? nullptr : kfOf<Fader> (it->second.fader->getProcessor());
}

TrackSource* Engine::recordSource (Id track) const
{
    auto it = tracks.find (track);
    if (it != tracks.end() && it->second.recorder) return kfOf<TrackSource> (it->second.recorder->getProcessor());
    return source (track);
}

TrackSource* Engine::source (Id track) const
{
    auto it = tracks.find (track);
    return it == tracks.end() || ! it->second.source ? nullptr : kfOf<TrackSource> (it->second.source->getProcessor());
}

std::string Engine::araStateOf (Id device) const
{
    auto it = araSessions.find (device);
    return it == araSessions.end() || ! it->second ? std::string() : it->second->archive();
}

// How many times a device has been asked for its settings (the tests').
int& deviceStatesAsked() { static int asked = 0; return asked; }

std::string Engine::stateOf (Id device, Id version) const
{
    auto it = allDevices.find ({ version, device });
    auto* inst = it == allDevices.end() ? nullptr : deviceInstanceOf (it->second);
    if (! inst) return {};
    ++deviceStatesAsked();
    inst->settingsKnown();
    const auto m = inst->getStateInformation();
    if (m.empty()) return {};   // nothing to keep: what the song has stays (a plug-in whose helper had gone, 0192)
    return kf::base64::blockToText (m.data(), m.size());
}

bool Engine::settingsMayDiffer (Id device) const
{
    const auto* p = deviceInstance (device);
    return p != nullptr && p->settingsMayDiffer();
}

bool Engine::settingsMayDiffer (Id device, Id version) const
{
    const auto it = allDevices.find ({ version, device });
    const auto* p = it == allDevices.end() ? nullptr : deviceInstanceOf (it->second);
    return p != nullptr && p->settingsMayDiffer();
}

void Engine::remake (Id device)
{
    for (auto& [vid, key] : allKeys)
        if (vid.second == device) key.clear();   // no longer what the device is: made again, the old one let go
}

std::vector<Id> Engine::brokenDevices()
{
    std::vector<Id> broken;
    const auto now = TimedPlugin::anyBroken.load (std::memory_order_acquire);
    if (now == brokenSeen) return broken;
    brokenSeen = now;
    for (auto& [id, node] : deviceNodes)
        if (auto* t = node ? kfOf<TimedPlugin> (node->getProcessor()) : nullptr; t != nullptr && t->brokenBlocks.exchange (0) > 0) broken.push_back (id);
    return broken;
}

std::string Engine::stateOf (Id device) const
{
    auto* p = deviceInstance (device);
    if (! p) return {};
    ++deviceStatesAsked();
    p->settingsKnown();
    const auto m = p->getStateInformation();
    if (m.empty()) return {};   // nothing to keep: what the song has stays (a plug-in whose helper had gone, 0192)
    return kf::base64::blockToText (m.data(), m.size());
}

// A plug-in with a second input (a sidechain) gets it switched on, stereo if
// it takes stereo, otherwise mono (decision 0031).
bool Engine::enableSidechain (DeviceInstance& p)
{
    if (p.getBusCount (true) < 2) return false;
    auto layout = p.getBusesLayout();
    for (int channels : { 2, 1 })   // stereo, else mono, as JUCE's sets were tried
    {
        layout.inputs[1] = channels;
        if (p.checkBusesLayoutSupported (layout) && p.setBusesLayout (layout)) return true;
    }
    return false;
}

int Engine::sidechainChannels (Id device) const
{
    auto* p = deviceInstance (device);
    if (! p || p->getBusCount (true) < 2) return 0;
    if (auto* bus = p->getBus (true, 1)) return bus->isEnabled() ? bus->getNumberOfChannels() : 0;
    return 0;
}

Engine::Node::Ptr Engine::nodeForDevice (const Device& d, Id version, kf::String& error)
{
    const auto key = d.plugin.format + "|" + d.plugin.identifier + "|" + std::to_string (d.plugin.uid);
    const VersionedId vid { version, d.id };
    if (auto it = allDevices.find (vid); it != allDevices.end() && allKeys[vid] == key)
        return it->second;
    auto instance = pluginManager.create (d.plugin, rate, blockSize, error);
    if (! instance) return nullptr;
    if (! d.state.empty())
    {
        std::string m;
        if (kf::base64::blockFromText (kf::String (d.state.str()), m))
        {
            const QuietTouches quiet (*this);
            instance->setStateInformation (m.data(), (int) m.size());
            instance->settingsKnown();   // the song's own
        }
    }
    // A ScaleView new to the song shows the song's scale (the UAT: "No scale selected", 0133).
    else if (d.plugin.format == "Kalibre" && d.plugin.identifier == scaleViewRef().identifier)
        startScaleViewOn (*instance, songRoot, songScale);
    enableSidechain (*instance);
    // An instrument with more outputs than two has them all switched on (decision 0040).
    if (d.role == DeviceRole::Instrument)
        for (int i = 1; i < instance->getBusCount (false); ++i)
            if (auto* bus = instance->getBus (false, i)) bus->enable (true);
    instance->addListener (this);
    if (instance->asPlugin() != nullptr) { const auto now = kf::time::msCounter(); settling[instance.get()] = { now, now }; }
    auto node = graph.addNode (std::make_unique<TimedPlugin> (std::move (instance)));
    if (auto old = allDevices[vid]) { if (auto* d = deviceInstanceOf (old)) d->removeListener (this); bury (old); }
    allDevices[vid] = node;
    allKeys[vid] = key;
    return node;
}

void Engine::sync (const Project& project, Id live, const kf::File& folder)
{
    songRoot = project.scale.root;
    songScale = project.scale.scale;
    using Kind = ParallelGraph::UpdateKind;
    liveTrack = live;
    tempoCopy = project.tempo;
    tempo.post (std::make_unique<TempoMap> (project.tempo));
    if (auto* m = kfOf<Metronome> (metronomeNode ? metronomeNode->getProcessor() : nullptr))
    {
        auto s = std::make_unique<Metronome::Settings>();
        s->m = project.metronome;
        s->tempo = project.tempo;
        m->settings.post (std::move (s));
    }
    if (! audioIn) return;

    std::vector<const Track*> all;
    for (auto& t : project.tracks) all.push_back (&t);
    all.push_back (&project.master);
    for (auto& c : project.cue) all.push_back (&c);   // after the master, heard but not exported (decision 0051)
    const Track* cue = project.cue.empty() || rendering ? nullptr : &project.cue.front();
    const TrackLookup lookup (project);

    // Nodes for every track, and for the playing version's active devices. The
    // other versions' plug-ins aren't loaded: their settings wait in the song (0103).
    std::set<Id> wantedTracks, wantedDevices;
    std::set<VersionedId> wantedNodes;
    std::map<Id, Node::Ptr> playing;
    trackDevices.clear();
    for (auto* t : all)
    {
        wantedTracks.insert (t->id);
        for (auto& d : t->devices) trackDevices[t->id].push_back (d.id);
        auto& nodes = tracks[t->id];
        if (! nodes.source) nodes.source = graph.addNode (std::make_unique<TrackSource> (shared, t->id), {}, Kind::none);
        if (! nodes.fader) nodes.fader = graph.addNode (std::make_unique<Fader>(), {}, Kind::none);
        if (t->kind == TrackKind::Summing && ! nodes.recorder)
            nodes.recorder = graph.addNode (std::make_unique<TrackSource> (shared, t->id), {}, Kind::none);
        if (t->isFx() && ! nodes.gate)
        {
            nodes.gate = graph.addNode (std::make_unique<FxGate> (shared), {}, Kind::none);
            nodes.blend = graph.addNode (std::make_unique<FxBlend>(), {}, Kind::none);
        }
        if (t->frozen) continue;   // a frozen track's plug-ins are unloaded
        const Id active = t->version().id;
        for (auto& d : t->devices)
        {
            if (! d.active) continue;
            kf::String error;
            if (auto node = nodeForDevice (d, active, error))
            {
                wantedDevices.insert (d.id);
                wantedNodes.insert ({ active, d.id });
                playing[d.id] = node;
                trackOf[d.id] = t->id;
                if (auto* tp = kfOf<TimedPlugin> (node->getProcessor()))
                {
                    tp->matchLoudness = d.matchLoudness;
                    tp->setPerNote (t->mpe);   // told of each note by itself, if it can be (0208)
                }
            }
            else if (onMessage) onMessage (kf::String (d.plugin.name) + " couldn't be loaded. " + error);
        }
    }
    for (auto it = tracks.begin(); it != tracks.end();)
    {
        if (wantedTracks.count (it->first)) { ++it; continue; }
        bury (it->second.source);
        bury (it->second.fader);
        bury (it->second.recorder);
        bury (it->second.gate);
        bury (it->second.blend);
        for (auto& s : it->second.sends) bury (s.second);
        it = tracks.erase (it);
    }
    // An ARA document goes before its plug-in, and with it when another version's takes over.
    for (auto it = araSessions.begin(); it != araSessions.end();)
    {
        const auto p = playing.find (it->first);
        if (p != playing.end() && deviceInstanceOf (p->second) == araOwner[it->first]) { ++it; continue; }
        const Id device = it->first;
        ++it;
        // Whether its plug-in stays (in another version, or on without ARA).
        bool stays = false;
        for (auto& [vid, node] : allDevices)
            stays = stays || (vid.second == device && wantedNodes.count (vid) && deviceInstanceOf (node) == araOwner[device]);
        endAra (device, ! stays);
    }
    for (auto it = allDevices.begin(); it != allDevices.end();)
    {
        if (wantedNodes.count (it->first)) { ++it; continue; }
        if (auto* d = deviceInstanceOf (it->second)) d->removeListener (this);
        bury (it->second);
        allKeys.erase (it->first);
        it = allDevices.erase (it);
    }
    deviceNodes = playing;

    // Solo: a track is heard when nothing is soloed, or it is, or a folder
    // around it is, or something inside it is. Returns are always heard.
    std::set<Id> soloed;
    for (auto* t : all) if (t->solo) soloed.insert (t->id);
    const bool anySolo = ! soloed.empty();
    auto heard = [&] (const Track& t)
    {
        if (t.mute) return false;
        if (! anySolo || t.kind == TrackKind::Master || t.kind == TrackKind::Return || t.isCue() || t.isFx()) return true;
        if (soloed.count (t.id)) return true;
        for (auto id : soloed) if (lookup.isInside (t.id, id) || lookup.isInside (id, t.id)) return true;
        // Something soloed sends to... no: only routing up the tree counts.
        return false;
    };

    // Exporting with something soloed (a file per track): a track not heard goes nowhere, so an
    // offline plan doesn't play it at all; only its sends before the fader, still heard, are
    // (UAT 23 December: every file took as long as the whole song, every plug-in played).
    const auto unplayed = [&] (const Track& t) { return rendering && renderHeardOnly && anySolo && ! heard (t); };

    // The wiring, as numbers: rebuilt only when it changes. Each part after a mark of its
    // own (no id or setting is ever one), so no two wirings give the same list. Numbers,
    // not text: with thousands of tracks the text took longer than all the rest (layer 3).
    std::vector<std::int64_t> newShape;
    newShape.reserve (all.size() * 24 + 16);
    constexpr std::int64_t mark = std::numeric_limits<std::int64_t>::min();
    struct M { enum : std::int64_t { format = mark, source, trackStart, device, off, split, splitTo, send, trackEnd }; };
    const int busChannels = surround::channels (project.surround);
    const bool surroundMix = busChannels > 2;
    // Rendering one track (freeze, bounce, decision 0080): only it goes out, straight from its fader.
    const Id only = rendering ? renderOnlyTrack : 0;
    newShape.insert (newShape.end(), { M::format, busChannels, graph.getTotalNumOutputChannels(), cue ? 1 : 0, (std::int64_t) only });
    for (auto* t : all)
    {
        if (t->sourceDevice != 0)
            if (auto it = deviceNodes.find (t->sourceDevice); it != deviceNodes.end() && it->second)
                newShape.insert (newShape.end(), { M::source, (std::int64_t) t->sourceDevice, t->sourcePair, (std::int64_t) it->second->nodeID.uid });
        newShape.insert (newShape.end(), { M::trackStart, (std::int64_t) t->id, (int) t->kind, (std::int64_t) lookup.outputOf (t->id), t->id == live ? 1 : 0,
                                           t->armed ? 1 : 0, t->armed ? (int) t->armFor : 0, (int) t->monitor, t->input.audioChannel, unplayed (*t) ? 1 : 0 });
        // The node's own number too: a device replaced by another under the same id is rewired.
        for (auto& d : t->devices)
            if (d.active && wantedDevices.count (d.id))
                newShape.insert (newShape.end(), { M::device, (std::int64_t) d.id, (std::int64_t) deviceNodes[d.id]->nodeID.uid, (int) d.role, d.bypassed ? 1 : 0, (std::int64_t) d.sidechainFrom });
        for (auto& d : t->devices)
            if (! d.active && d.role == DeviceRole::AudioFx && d.offLatency > 0) newShape.insert (newShape.end(), { M::off, (std::int64_t) d.id, heldSamples (d) });
        // The Note Splitter's outputs (decision 0083).
        for (auto& d : t->devices)
            if (! d.midiTo.empty() && d.active && wantedDevices.count (d.id))
            {
                newShape.insert (newShape.end(), { M::split, (std::int64_t) d.id });
                for (auto to : d.midiTo) newShape.insert (newShape.end(), { M::splitTo, (std::int64_t) to });
            }
        for (auto& s : t->sends) newShape.insert (newShape.end(), { M::send, (std::int64_t) s.target, s.preFader ? 1 : 0 });
        newShape.push_back (M::trackEnd);
    }
    const bool rewired = newShape != shape;
    if (rewired)
    {
        shape = std::move (newShape);
        for (auto& c : graph.getConnections()) graph.removeConnection (c, Kind::none);

        auto connectAudio = [&] (NodeID from, NodeID to)
        {
            for (int ch = 0; ch < 2; ++ch) graph.addConnection ({ { from, ch }, { to, ch } }, Kind::none);
        };
        auto connectChannels = [&] (NodeID from, NodeID to, int count)
        {
            for (int ch = 0; ch < count; ++ch) graph.addConnection ({ { from, ch }, { to, ch } }, Kind::none);
        };
        auto connectMidi = [&] (NodeID from, NodeID to)
        {
            graph.addConnection ({ { from, ParallelGraph::midiChannelIndex }, { to, ParallelGraph::midiChannelIndex } }, Kind::none);
        };

        // Where sound going into a track goes: its first audio effect, or its fader.
        std::set<Id> keepHeld;
        std::map<Id, NodeID> entry;
        std::map<Id, NodeID> preFader;
        for (auto* t : all)
        {
            auto& nodes = tracks[t->id];
            std::vector<NodeID> fx;
            for (auto& d : t->devices)
            {
                if (d.active && d.role == DeviceRole::AudioFx && wantedDevices.count (d.id)) fx.push_back (deviceNodes[d.id]->nodeID);
                // A switched-off effect's delay stands in its place (0086).
                if (! d.active && d.role == DeviceRole::AudioFx && heldSamples (d) > 0)
                {
                    auto& held = heldDelays[d.id];
                    auto* now = held ? kfOf<HeldDelay> (held->getProcessor()) : nullptr;
                    if (! now || now->length != heldSamples (d))
                    {
                        if (held) bury (held);
                        held = graph.addNode (std::make_unique<HeldDelay> (heldSamples (d)), {}, Kind::none);
                    }
                    keepHeld.insert (d.id);
                    fx.push_back (held->nodeID);
                }
            }
            entry[t->id] = fx.empty() ? nodes.fader->nodeID : fx.front();
            for (size_t i = 0; i + 1 < fx.size(); ++i) connectAudio (fx[i], fx[i + 1]);
            if (! fx.empty()) connectAudio (fx.back(), nodes.fader->nodeID);
            preFader[t->id] = fx.empty() ? nodes.source->nodeID : fx.back();
        }

        // FX tracks (0172): one after another on the master bus, before the master's own
        // effects. What goes to the master goes into the first one's gate; the last one's
        // blend goes on to the master.
        std::vector<Id> fxChain;
        for (auto* t : all) if (t->isFx() && tracks[t->id].gate && tracks[t->id].blend) fxChain.push_back (t->id);
        const NodeID masterEntry = entry[project.master.id];
        if (! fxChain.empty()) entry[project.master.id] = tracks[fxChain.front()].gate->nodeID;

        const int inputs = deviceManager.getCurrentAudioDevice()
                             ? deviceManager.getCurrentAudioDevice()->getActiveInputChannels().countNumberOfSetBits()
                             : startedInputs.load();   // a device started without the manager (the tests')
        for (auto* t : all)
        {
            auto& nodes = tracks[t->id];
            const auto src = nodes.source->nodeID;
            // Live input.
            // Armed for audio, the sound coming in; armed for MIDI, not (decision 0064).
            const bool armedAudio = t->armedAudio();
            const bool monitorIn = t->monitor == Monitor::In || (armedAudio && t->monitor == Monitor::Auto);
            if ((armedAudio || monitorIn) && t->input.audioChannel >= 0 && inputs > 0)
                for (int ch = 0; ch < 2; ++ch)
                {
                    const int inCh = kf::smallest (inputs - 1, t->input.audioChannel + (t->input.stereo ? ch : 0));
                    graph.addConnection ({ { audioIn->nodeID, inCh }, { src, ch } }, Kind::none);
                }
            if ((t->id == live || t->armed) && ! t->isCue() && t->kind != TrackKind::Summing) connectMidi (midiIn->nodeID, src);
            // A Summing track's recorder hears the master's first two channels (decision 0052).
            if (nodes.recorder)
                for (int ch = 0; ch < 2; ++ch)
                    graph.addConnection ({ { tracks[project.master.id].fader->nodeID, ch }, { nodes.recorder->nodeID, ch } }, Kind::none);

            // MIDI effects in a line, then every instrument fed from the last.
            NodeID midiFrom = src;
            std::vector<NodeID> instruments;
            for (auto& d : t->devices)
            {
                if (! d.active || ! wantedDevices.count (d.id)) continue;
                const auto id = deviceNodes[d.id]->nodeID;
                deviceNodes[d.id]->setBypassed (d.bypassed);
                if (d.role == DeviceRole::MidiFx) { connectMidi (midiFrom, id); midiFrom = id; }
                else if (d.role == DeviceRole::Instrument) instruments.push_back (id);
            }
            for (auto id : instruments)
            {
                connectMidi (midiFrom, id);
                connectAudio (id, entry[t->id]);
            }
            // The clips' own audio joins the instruments' (audio and MIDI on one track).
            connectAudio (src, entry[t->id]);
            // Audio effects that want MIDI (a vocoder, a gate) get the notes too.
            for (auto& d : t->devices)
                if (d.active && d.role == DeviceRole::AudioFx && wantedDevices.count (d.id)
                    && deviceNodes[d.id]->getProcessor()->acceptsMidi())
                    connectMidi (midiFrom, deviceNodes[d.id]->nodeID);

            // Sidechains: another track's sound, after its fader, into a plug-in's second input.
            for (auto& d : t->devices)
            {
                if (! d.active || d.sidechainFrom == 0 || ! wantedDevices.count (d.id)) continue;
                const auto from = tracks.find (d.sidechainFrom);
                if (from == tracks.end() || ! from->second.fader || ! edit::canRoute (project, d.sidechainFrom, t->id)) continue;
                auto* proc = deviceNodes[d.id]->getProcessor();
                const int sc = sidechainChannels (d.id);
                if (sc <= 0) continue;
                if (const auto* key = lookup.track (d.sidechainFrom); key != nullptr && unplayed (*key)) continue;   // it'd hear silence
                const int first = proc->getChannelIndexInProcessBlockBuffer (true, 1, 0);
                for (int ch = 0; ch < sc; ++ch)
                    graph.addConnection ({ { from->second.fader->nodeID, kf::smallest (ch, 1) }, { deviceNodes[d.id]->nodeID, first + ch } }, Kind::none);
                if (sc == 1)   // a mono sidechain hears both sides
                    graph.addConnection ({ { from->second.fader->nodeID, 1 }, { deviceNodes[d.id]->nodeID, first } }, Kind::none);
            }

            // Out: to its folder, the track it is routed to, or the master. In a
            // surround mix every channel goes; a bus's plug-ins take the front two
            // and the rest go straight to its fader (decision 0040).
            // The master goes out through the Cue track when there is one, except
            // when exporting (decision 0051); the Cue track goes out.
            const bool toOut = t->isCue() || (t->kind == TrackKind::Master && cue == nullptr);
            if (t->isFx() && nodes.gate && nodes.blend)
            {
                // The master's sound into its effects, and past them to be blended in.
                const auto gate = nodes.gate->nodeID, blend = nodes.blend->nodeID;
                connectAudio (gate, entry[t->id]);
                for (int ch = 0; ch < 2; ++ch)
                {
                    graph.addConnection ({ { gate, ch }, { blend, ch + 2 } }, Kind::none);
                    graph.addConnection ({ { nodes.fader->nodeID, ch }, { blend, ch } }, Kind::none);
                }
                graph.addConnection ({ { gate, 2 }, { blend, 4 } }, Kind::none);
                const auto at = std::find (fxChain.begin(), fxChain.end(), t->id);
                const bool last = at == fxChain.end() || std::next (at) == fxChain.end();
                connectAudio (blend, last ? masterEntry : tracks[*std::next (at)].gate->nodeID);
            }
            else if (only != 0 && t->id == only)
            {
                // Rendering one track: it alone goes out. The rest are wired as ever, the
                // master to nowhere, so an offline plan plays only what this track hears:
                // a folder or return feeding one of its sidechains, and what feeds those.
                connectChannels (nodes.fader->nodeID, audioOut->nodeID, kf::smallest (busChannels, graph.getTotalNumOutputChannels()));
            }
            else if (unplayed (*t)) {}
            else if (toOut)
            {
                if (only == 0 && ! (t->isCue() && cue == nullptr))
                    connectChannels (nodes.fader->nodeID, audioOut->nodeID, kf::smallest (busChannels, graph.getTotalNumOutputChannels()));
            }
            else
            {
                Id out = lookup.outputOf (t->id);
                if (const auto* o = lookup.track (out); o && o->isFx()) out = 0;   // nothing routes into an FX track (0172)
                const Id target = t->kind == TrackKind::Master ? cue->id : out == 0 ? project.master.id : out;
                const auto targetEntry = entry[target];
                const auto targetFader = tracks[target].fader->nodeID;
                if (targetEntry == targetFader) connectChannels (nodes.fader->nodeID, targetFader, busChannels);
                else
                {
                    connectAudio (nodes.fader->nodeID, targetEntry);
                    for (int ch = 2; ch < busChannels; ++ch) graph.addConnection ({ { nodes.fader->nodeID, ch }, { targetFader, ch } }, Kind::none);
                }
            }

            // An instrument's further outputs, each on a track of its own.
            if (t->sourceDevice != 0)
                if (auto it = deviceNodes.find (t->sourceDevice); it != deviceNodes.end() && it->second)
                {
                    const int first = t->sourcePair * 2;
                    if (first + 1 < it->second->getProcessor()->getTotalNumOutputChannels())
                        for (int ch = 0; ch < 2; ++ch)
                            graph.addConnection ({ { it->second->nodeID, first + ch }, { entry[t->id], ch } }, Kind::none);
                }

            // Sends.
            std::set<Id> keep;
            for (auto& s : t->sends)
            {
                if ((only != 0 && t->id == only) || t->isFx()) break;
                if (! lookup.track (s.target) || lookup.track (s.target)->isFx() || ! edit::canRoute (project, t->id, s.target)) continue;
                keep.insert (s.target);
                auto& sendNode = nodes.sends[s.target];
                if (! sendNode) sendNode = graph.addNode (std::make_unique<SendGain>(), {}, Kind::none);
                if (! s.preFader && unplayed (*t)) continue;
                // In surround the fader's output is many channels: a post-fader send takes the
                // stereo sound before it and follows the fader's level instead.
                connectAudio (s.preFader || surroundMix ? preFader[t->id] : nodes.fader->nodeID, sendNode->nodeID);
                connectAudio (sendNode->nodeID, entry[s.target]);
            }
            for (auto it = nodes.sends.begin(); it != nodes.sends.end();)
            {
                if (keep.count (it->first)) { ++it; continue; }
                bury (it->second);
                it = nodes.sends.erase (it);
            }
        }
        // The Note Splitter's outputs (decision 0083): each a node reading what the
        // splitter sent it, into a track's MIDI input. Wired last, so a route that
        // would feed back into its own splitter is seen, and left out.
        std::set<std::pair<Id, int>> keepSplits;
        for (auto* t : all)
            for (auto& d : t->devices)
            {
                if (! d.active || d.midiTo.empty() || ! wantedDevices.count (d.id)) continue;
                auto* timed = kfOf<TimedPlugin> (deviceNodes[d.id]->getProcessor());
                auto* splitter = timed ? kfOf<NoteSplitterProcessor> (&timed->deviceInstance()) : nullptr;
                if (! splitter) continue;
                for (int k = 0; k < (int) d.midiTo.size(); ++k)
                {
                    const auto target = tracks.find (d.midiTo[(size_t) k]);
                    if (d.midiTo[(size_t) k] == 0 || d.midiTo[(size_t) k] == t->id || target == tracks.end() || ! target->second.source) continue;
                    const auto to = target->second.source->nodeID, from = deviceNodes[d.id]->nodeID;
                    if (graph.isAnInputTo (to, from)) continue;
                    auto& node = splitNodes[{ d.id, k }];
                    if (! node) node = graph.addNode (std::make_unique<NoteSplitOutput>(), {}, Kind::none);
                    if (auto* o = kfOf<NoteSplitOutput> (node->getProcessor())) o->set (splitter, k);
                    connectMidi (from, node->nodeID);
                    connectMidi (node->nodeID, to);
                    keepSplits.insert ({ d.id, k });
                }
            }
        for (auto it = heldDelays.begin(); it != heldDelays.end();)
        {
            if (keepHeld.count (it->first)) { ++it; continue; }
            bury (it->second);
            it = heldDelays.erase (it);
        }
        for (auto it = splitNodes.begin(); it != splitNodes.end();)
        {
            if (keepSplits.count (it->first)) { ++it; continue; }
            bury (it->second);
            it = splitNodes.erase (it);
        }
        if (only == 0) connectAudio (metronomeNode->nodeID, audioOut->nodeID);
        graph.rebuild();
    }

    // Each Note Splitter knows its device and how many outputs it has (decision 0083).
    for (auto* t : all)
        for (auto& d : t->devices)
            if (d.active && wantedDevices.count (d.id))
                if (auto* timed = kfOf<TimedPlugin> (deviceNodes[d.id]->getProcessor()))
                    if (auto* splitter = kfOf<NoteSplitterProcessor> (&timed->deviceInstance()))
                    {
                        splitter->outputCount = kf::largest (1, (int) d.midiTo.size());
                        splitter->deviceId = d.id;
                    }

    // The master reaches a Summing track's recorder this long after the song
    // position it belongs to: the graph's delay, less the Cue track's after it.
    {
        int afterMaster = 0;
        if (cue)
            for (auto& d : cue->devices)
                if (d.active && ! d.bypassed)
                    if (auto it = deviceNodes.find (d.id); it != deviceNodes.end())
                        afterMaster += it->second->getProcessor()->getLatencySamples();
        const double seconds = kf::largest (0, graph.getLatencySamples() - afterMaster) / rate;
        for (auto& [id, nodes] : tracks)
            if (nodes.recorder)
                if (auto* r = kfOf<TrackSource> (nodes.recorder->getProcessor())) r->recordLatencySeconds = seconds;
    }

    // ARA plug-ins (decision 0028): started once, then kept matching their track's audio clips.
    // Each JSFX told where it is, as REAPER's get_host_placement says (decision 0153): its
    // track's place in the song from 0 (-1 the master), and its place in the track's chain.
    for (auto* t : all)
    {
        const int index = t->id == project.master.id ? -1 : lookup.indexOf (t->id);
        int chain = 0;
        for (auto& d : t->devices)
        {
            if (auto* inst = deviceInstance (d.id)) setJsfxPlacement (*inst, index, chain);
            ++chain;
        }
    }
    araTracks.clear();
    for (auto* t : all)
        for (auto& d : t->devices)
        {
            if (! d.active || ! d.useAra || ! wantedDevices.count (d.id)) continue;
            auto* inst = deviceInstance (d.id);   // ARA from the device's own plug-in (0199 layer 7, piece 5c, step 5)
            if (! inst) continue;
            // A change ARA asks to be made with the plug-in stopped: joining it, its regions.
            const auto whileStopped = [this, inst] (std::function<void()> change)
            {
                graph.suspendProcessing (true);
                inst->releaseResources();
                change();
                inst->prepareToPlay (rate, graph.preparedBlock());
                graph.suspendProcessing (false);
            };
            auto& session = araSessions[d.id];
            if (! session) { session = startAra (*inst, d.araState, [this] { if (onAudioReady) onAudioReady(); }, whileStopped); araOwner[d.id] = inst; }
            const bool joined = session && session->ready();
            if (auto* tp = kfOf<TimedPlugin> (inst)) tp->stayWithBlock = joined;   // never ahead of the block (0204)
            if (! joined) continue;
            session->update (project, *t, folder, whileStopped);
            araTracks.insert (t->id);
        }
    for (auto it = araSessions.begin(); it != araSessions.end();)
        it = it->second ? std::next (it) : araSessions.erase (it);

    // What every track plays, and how its fader and sends are set.
    shared.anySolo = anySolo;
    // What every track's playing data is made with besides the track itself: unchanged, a
    // track that is too keeps its data (layer 3).
    const bool sameAround = project.tempo == syncedTempo && project.articulationMaps == syncedMaps && folder == syncedFolder;
    if (! sameAround) syncedTracks.clear();
    // The parts of the graph a track's data points at: its fader, its sends, the plug-ins
    // its lanes and modulators move, the faders its envelope followers hear. Rewiring
    // the song leaves most tracks' the same, and those keep their data.
    const auto usesOf = [&] (const Track& t, const TrackNodes& nodes)
    {
        std::vector<const void*> uses { nodes.fader.get() };
        for (auto& [target, send] : nodes.sends) uses.insert (uses.end(), { (const void*) (intptr_t) target, send.get() });
        const auto device = [&] (Id id)
        {
            const auto it = deviceNodes.find (id);
            uses.push_back (it == deviceNodes.end() ? nullptr : it->second.get());
        };
        for (auto& lane : t.automation) device (lane.target.device);
        for (auto& m : t.modulators)
        {
            for (auto& target : m.targets) device (target.device);
            if (m.sourceTrack != 0)
                if (auto it = tracks.find (m.sourceTrack); it != tracks.end()) uses.push_back (it->second.fader.get());
        }
        for (auto& d : t.devices) device (d.id);
        return uses;
    };
    // A track's audio, as the cache has it now: asked for again, so it's kept, and compared
    // with what its data holds (audio still being made when the data was is ready later).
    const auto regionAudioOf = [&] (const Track& t, const TrackSource::Data& had)
    {
        std::vector<std::shared_ptr<const CachedAudio>> audio;
        if (t.frozen && ! t.frozenFile.empty())
        {
            if (had.compiled.audio.empty()) return audio;
            Clip frozen;
            frozen.id = t.id;
            frozen.kind = Clip::Kind::Audio;
            frozen.audio.file = t.frozenFile;
            audio.push_back (cache.forClip (frozen, project.tempo, folder));
            return audio;
        }
        for (auto& r : had.compiled.audio)
        {
            const Clip* clip = project.clip (r.clip);
            audio.push_back (clip ? cache.forClip (*clip, project.tempo, folder) : nullptr);
        }
        return audio;
    };
    // Where a track's live input goes, and which plug-in records what it's played.
    const auto setUpSource = [&] (TrackSource& src, const Track& t)
    {
        src.keepInput (t.armedAudio() || t.monitor == Monitor::In);
        // Armed for MIDI (decision 0064): the tap goes on the first instrument (what
        // it's played, or what it sends), else the last MIDI effect.
        TimedPlugin* tapAt = nullptr;
        if (t.armedPlugins())
        {
            for (auto& d : t.devices)
            {
                if (! d.active || d.role == DeviceRole::AudioFx) continue;
                auto it = deviceNodes.find (d.id);
                if (it == deviceNodes.end() || ! it->second) continue;
                auto* tp = kfOf<TimedPlugin> (it->second->getProcessor());
                if (! tp) continue;
                tapAt = tp;
                if (d.role == DeviceRole::Instrument) break;
            }
        }
        for (auto& d : t.devices)
            if (auto it = deviceNodes.find (d.id); it != deviceNodes.end() && it->second)
                if (auto* tp = kfOf<TimedPlugin> (it->second->getProcessor()))
                    tp->tap = tp == tapAt ? static_cast<MidiTap*> (&src) : nullptr;
        src.recordOutput = tapAt != nullptr;
    };
    bool roomChanged = false;   // a track's MIDI needing more room, or less: a new plan now (below)
    for (auto* t : all)
    {
        auto& nodes = tracks[t->id];
        if (auto* f = kfOf<Fader> (nodes.fader->getProcessor()))
        {
            f->measureLoudness = t->kind == TrackKind::Master;
            f->volumeDb = (float) t->volumeDb;
            f->pan = (float) t->pan;
            f->audible = heard (*t) && t->enabled;
            if (unplayed (*t)) f->level = 0.0f;   // what follows it hears silence
            f->phaseInvert = t->phaseInvert;
            f->mono = t->mono;
            f->format = (int) project.surround;
            f->tap = t->kind == TrackKind::Master || t->id == live;   // the analysers and the tuner (decision 0044)
            f->bus = t->kind == TrackKind::Master || t->isFolder() || t->isCue();
            f->frontBack = (float) t->frontBack;
        }
        if (auto* gate = nodes.gate ? kfOf<FxGate> (nodes.gate->getProcessor()) : nullptr)
        {
            gate->on = ! t->mute && t->enabled;
            gate->spans.post (std::make_unique<std::vector<fxtracks::Span>> (fxtracks::spansOf (project, *t)));
        }
        for (auto& s : t->sends)
            if (auto it = nodes.sends.find (s.target); it != nodes.sends.end())
                if (auto* g = kfOf<SendGain> (it->second->getProcessor()))
                {
                    g->gainDb = (float) s.gainDb;
                    g->automatedDb = std::numeric_limits<float>::quiet_NaN();   // a lane sets it again below
                    g->follow = project.surround != SurroundFormat::Stereo && ! s.preFader
                                  ? kfOf<Fader> (nodes.fader->getProcessor()) : nullptr;
                    g->on = ! s.muted;
                }

        // A track whose playing data would come out the same keeps what it has (layer 3):
        // the same track, tempo, articulation maps, song folder, plug-ins and wiring, and
        // the same audio ready for it. A note moved on one track of thousands remakes one.
        auto* source = kfOf<TrackSource> (nodes.source->getProcessor());
        if (const auto* had = source ? source->data.latest() : nullptr; had != nullptr && sameAround)
            if (auto last = syncedTracks.find (t->id); last != syncedTracks.end() && last->second.track == *t
                && araTracks.count (t->id) == syncedAra.count (t->id) && last->second.uses == usesOf (*t, nodes)
                && regionAudioOf (*t, *had) == had->regionAudio)
            {
                setUpSource (*source, *t);
                continue;
            }
        syncedTracks[t->id] = { *t, usesOf (*t, nodes) };
        auto data = std::make_unique<TrackSource::Data>();
        data->compiled = playback::compile (project, *t);
        if (t->frozen && ! t->frozenFile.empty())
        {
            // A frozen track plays its render, from the song's start, instead of its clips.
            data->compiled.midi.clear();
            data->compiled.audio.clear();
            Clip frozen;
            frozen.id = t->id;
            frozen.kind = Clip::Kind::Audio;
            frozen.audio.file = t->frozenFile;
            double seconds = 0, sr = 0;
            int ch = 0;
            if (AudioCache::describe (kf::File (t->frozenFile), seconds, sr, ch))
            {
                frozen.length = project.tempo.tickAt (seconds);
                playback::AudioRegion r;
                r.clip = t->id;
                r.startSeconds = 0;
                r.endSeconds = seconds;
                r.file = t->frozenFile;
                data->compiled.audio.push_back (r);
                data->regionAudio.push_back (cache.forClip (frozen, project.tempo, folder));
            }
        }
        if (araTracks.count (t->id)) data->compiled.audio.clear();   // the ARA plug-in plays them
        if (! t->frozen)
            for (auto& r : data->compiled.audio)
            {
                const Clip* clip = project.clip (r.clip);
                data->regionAudio.push_back (clip ? cache.forClip (*clip, project.tempo, folder) : nullptr);
            }
        data->tempo = project.tempo;
        const bool armedAudio = t->armedAudio();
        data->monitor = t->monitor == Monitor::In || (armedAudio && t->monitor == Monitor::Auto);
        data->armed = t->armed;
        // MIDI played in is kept when armed for MIDI of either kind (decisions 0064, 0065).
        data->armedMidi = t->armedPlugins() || t->armedMidiIn();
        data->summing = t->kind == TrackKind::Summing;
        data->readAutomation = t->autoMode != AutoMode::Off;
        data->fader = kfOf<Fader> (nodes.fader->getProcessor());
        auto mix = std::make_unique<TrackSource::Mix>();   // its fader's and sends' lanes
        mix->tempo = project.tempo;
        mix->readAutomation = data->readAutomation;
        mix->fader = data->fader;
        for (auto& lane : t->automation)
        {
            switch (lane.target.kind)
            {
                case AutoTarget::Kind::Volume: mix->hasVolume = lane.points.size() > 1; mix->volume = lane; break;
                case AutoTarget::Kind::Pan:    mix->hasPan = lane.points.size() > 1; mix->pan = lane; break;
                case AutoTarget::Kind::DeviceParam:
                case AutoTarget::Kind::MorphX:
                case AutoTarget::Kind::MorphY:
                {
                    if (! deviceInstance (lane.target.device)) break;
                    const int index = lane.target.kind == AutoTarget::Kind::MorphX ? 0
                                    : lane.target.kind == AutoTarget::Kind::MorphY ? 1 : lane.target.param;
                    if (auto* p = parameterOf (lane.target.device, index))
                        if (lane.points.size() > 1)
                        {
                            auto node = deviceNodes.find (lane.target.device);
                            auto* host = node != deviceNodes.end() && node->second ? kfOf<TimedPlugin> (node->second->getProcessor()) : nullptr;
                            data->params.push_back ({ lane, p, host });
                        }
                    break;
                }
                case AutoTarget::Kind::Mute: mix->hasMute = ! lane.points.empty(); mix->mute = lane; break;
                case AutoTarget::Kind::SendLevel:
                    if (auto it = nodes.sends.find (lane.target.send); it != nodes.sends.end() && lane.points.size() > 1)
                        mix->sends.push_back ({ lane, kfOf<SendGain> (it->second->getProcessor()) });
                    break;
            }
        }
        for (auto& m : t->modulators)
        {
            if (! m.on) continue;   // switched off, or printed (0148)
            TrackSource::ModulatorRun run;
            run.mod = m;
            for (auto& target : m.targets)
            {
                auto* p = parameterOf (target.device, target.param);
                run.params.push_back (p);
                {
                    auto node = deviceNodes.find (target.device);
                    run.hosts.push_back (node != deviceNodes.end() && node->second ? kfOf<TimedPlugin> (node->second->getProcessor()) : nullptr);
                }
                // The base is where the parameter sits before any modulation;
                // a parameter already modulated keeps the base it had.
                float base = p ? p->getValue() : 0.5f;
                if (auto* old = kfOf<TrackSource> (nodes.source->getProcessor())->data.latest())
                    for (auto& om : old->modulators)
                        for (size_t k = 0; k < om.mod.targets.size() && k < om.bases.size(); ++k)
                            if (om.mod.targets[k].device == target.device && om.mod.targets[k].param == target.param)
                                base = om.bases[k];
                run.bases.push_back (base);
            }
            if (m.kind == ModKind::EnvelopeFollower && m.sourceTrack != 0)
                if (auto* f = fader (m.sourceTrack)) run.followLevel = &f->level;
            data->modulators.push_back (std::move (run));
        }
        if (auto* src = source)
        {
            setUpSource (*src, *t);
            // A parameter no longer modulated (its modulator removed, switched off or
            // printed, 0148) goes back to where it sat, not where the last block left it.
            if (const auto* old = src->data.latest())
                for (const auto& om : old->modulators)
                    for (size_t k = 0; k < om.mod.targets.size() && k < om.bases.size(); ++k)
                    {
                        const auto& ot = om.mod.targets[k];
                        bool still = false;
                        for (const auto& nm : data->modulators)
                            for (const auto& nt : nm.mod.targets)
                                still = still || (nt.device == ot.device && nt.param == ot.param);
                        if (still) continue;
                        if (auto* p = parameterOf (ot.device, ot.param))
                            p->setValue (om.bases[k]);
                    }
            {
                // Room for its busiest stretch of MIDI (layer 5), a block as long as any
                // device gives (4,096 samples at its rate) and doubled for a loop's wrap,
                // which plays two stretches in a block; and a little for notes played late.
                std::vector<double> times;
                times.reserve (data->compiled.midi.size());
                for (const auto& m : data->compiled.midi) times.push_back (m.seconds);
                const double window = 4096.0 / (rate > 0 ? rate : 44100.0);
                const int room = (int) kf::events::room (2 * kf::events::densest (times.data(), times.size(), window) + 256);
                if (src->midiRoom.exchange (room) != room) roomChanged = true;
            }
            src->steps = ! data->modulators.empty();
            src->follows = std::any_of (data->modulators.begin(), data->modulators.end(), [] (auto& m) { return m.mod.kind == ModKind::EnvelopeFollower; });
            src->data.post (std::move (data));
            src->mix.post (std::move (mix));
        }
    }
    // The room is made by the graph's plan, which is made again now rather than when the
    // graph's timer next looks (up to a tenth of a second): a burst played before then was
    // left out (layer 5; CI's Mac, the burst test, now and then).
    if (roomChanged) graph.rebuild();
    syncedTempo = project.tempo;
    syncedMaps = project.articulationMaps;
    syncedFolder = folder;
    syncedAra = araTracks;
    for (auto it = syncedTracks.begin(); it != syncedTracks.end();)
        it = tracks.count (it->first) ? std::next (it) : syncedTracks.erase (it);
    // Audio no clip of this song asked for (the other song version's, an old warp) is let go of (0103).
    cache.forgetUnused();
}

//==============================================================================
bool Engine::render (const Project& project, const kf::File& folder, const kf::File& out, const RenderOptions& o,
                     std::function<bool (float)> progress, kf::String& error)
{
    const bool wasPlaying = playing.load();
    const Id wasLive = liveTrack;
    playing = false;
    deviceManager.removeAudioCallback (this);
    // Every channel of the mix's format is rendered (decision 0040).
    const int outChannels = surround::channels (project.surround);
    graph.setPlayConfigDetails (0, outChannels, rate, 512);
    graph.prepareToPlay (rate, 512);   // the graph's ends take on the channels before wiring
    rendering = true;   // the Cue track isn't in what's exported (decision 0051)
    renderHeardOnly = ! o.playEverything;
    sync (project, 0, folder);

    // Clips still loading are waited for (a render must not miss them).
    for (int tries = 0; tries < 600; ++tries)
    {
        bool waiting = false;
        for (auto& t : project.tracks)
            for (auto& c : t.clips())
                if (! c.isMidi() && ! cache.forClip (c, project.tempo, folder)) waiting = true;
        if (! waiting) break;
        kf::Thread::sleep (50);
    }
    sync (project, 0, folder);

    const double renderRate = rate;
    const int block = 512;
    // Every fader and send starts at its level, not faded from where the last play left it.
    for (auto& [id, n] : tracks)
    {
        if (n.fader) if (auto* f = kfOf<Fader> (n.fader->getProcessor())) f->snap = true;
        for (auto& [to, s] : n.sends) if (auto* g = kfOf<SendGain> (s->getProcessor())) g->snap = true;
    }
    graph.setNonRealtime (true);
    graph.setPlayConfigDetails (0, outChannels, renderRate, block);
    graph.prepareToPlay (renderRate, block);

    out.deleteFile();
    const bool mp3 = o.format == "mp3";
    std::unique_ptr<kf::audio::Writer> writer;
    if (! mp3)
    {
        // The song's details: RIFF INFO and ISRC in a WAV (decision 0041).
        kf::audio::Metadata tags;
        const auto& m = o.metadata;
        if (o.format == "wav")
        {
            auto put = [&tags] (const char* key, const std::string& v) { if (! v.empty()) tags[key] = kf::String (v); };
            put (kf::audio::tags::riffInfoTitle, m.title);
            put (kf::audio::tags::riffInfoArtist, m.artist);
            put (kf::audio::tags::riffInfoProductName, m.album);
            put (kf::audio::tags::riffInfoGenre, m.genre);
            put (kf::audio::tags::riffInfoComment, m.comment);
            if (m.year > 0) put (kf::audio::tags::riffInfoDateCreated, std::to_string (m.year));
            if (m.trackNumber > 0) put (kf::audio::tags::riffInfoTrackNumber, std::to_string (m.trackNumber));
            put (kf::audio::tags::internationalStandardRecordingCode, m.isrc);
        }
        writer = audiofile::writer (o.format == "aiff" || o.format == "flac" ? kf::String (o.format) : kf::String ("wav"),
                                    out, renderRate, outChannels, o.bitDepth, tags);
    }
    if (! writer && ! mp3)
    {
        error = "The file couldn't be written.";
        graph.setNonRealtime (false);
        deviceManager.addAudioCallback (this);
        rendering = false;
        shape.clear();
        sync (project, wasLive, folder);
        return false;
    }

    // The whole render is kept so it can be normalised and dithered at the end.
    // The range, sample-exact; then the fixed tail (the song played on), or, with
    // Record the Tail, as much as rings on until it's silent (0097).
    const int passFrames = kf::largest (1, (int) std::ceil ((o.end - o.start) * renderRate - 1.0e-6));
    int frames = kf::largest (passFrames, (int) std::ceil (((o.end - o.start) + o.tail) * renderRate - 1.0e-6));
    const int ringCap = o.ringOut ? (int) std::ceil (kf::largest (0.0, o.ringOutMax) * renderRate) : 0;
    const int capacity = frames + ringCap;
    // How late the output is: the plan's count (what can be heard), else the graph's.
    int latency = graph.outputLatency();
    if (latency < 0) latency = graph.getLatencySamples();
    kf::audio::Buffer<float> result (outChannels, capacity);
    result.clear();
    kf::audio::Buffer<float> buf (outChannels, block);
    kf::midi::Buffer midi;
    auto& c = shared.clock;
    // Nothing the last play or export left ringing is carried in (0097).
    graph.reset();
    // The Second Pass (0097): the range played once unheard first, wrapping back to
    // its start as the loop does, so what rings past the end is heard at the start.
    const int unheard = o.secondPass ? passFrames : 0;
    std::int64_t pos = 0;                  // samples into the range, this pass
    bool wrapped = ! o.secondPass;
    const int songFrames = frames;        // what's played of the song before ringing out
    const float silent = kf::audio::decibelsToGain (-96.0f);
    const int quietFor = (int) (0.25 * renderRate);
    int lastLoud = -1;
    bool cancelled = false, first = true;
    for (int done = -latency - unheard; done < frames;)
    {
        int n = block;
        c.wrapAt = -1;
        // In the tail of a Record the Tail export: nothing new plays, the sound rings on.
        const bool ringing = o.ringOut && wrapped && pos >= songFrames;
        // Played up to the range's end exactly, then (the next block) ringing.
        if (o.ringOut && wrapped && pos < songFrames) n = (int) kf::smallest<std::int64_t> (n, songFrames - pos);
        if (! wrapped && pos + n > passFrames)
        {
            c.wrapAt = (int) (passFrames - pos);
            c.wrapTo = o.start;
        }
        c.playing = ! ringing;
        c.recording = false;
        c.start = o.start + (double) pos / renderRate;
        c.samples = n;
        c.rate = renderRate;
        c.jumped = first;
        first = false;
        c.ppq = project.tempo.ticksAt (c.start) / PPQ;
        c.bpm = project.tempo.bpmAt ((Tick) (c.ppq * PPQ));
        info.bpm = c.bpm;
        info.ppq = c.ppq;
        info.playing = ! ringing;
        info.seconds = c.start;
        kf::audio::Buffer<float> piece (buf.getArrayOfWritePointers(), outChannels, n);
        piece.clear();
        midi.clear();
        graph.playOwn (piece, midi);
        for (int i = 0; i < n; ++i)
        {
            const int at = done + i;
            if (at < 0 || at >= capacity) continue;
            bool loud = false;
            for (int ch = 0; ch < outChannels; ++ch)
            {
                const float v = piece.getSample (ch, i);
                result.setSample (ch, at, v);
                loud |= std::abs (v) > silent;
            }
            if (loud) lastLoud = at;
        }
        if (c.wrapAt >= 0) { pos = n - c.wrapAt; wrapped = true; }
        else pos += n;
        done += n;
        // Ringing out: on until it's been silent a quarter of a second, or the most allowed.
        if (o.ringOut && done >= songFrames)
        {
            if (done - kf::largest (lastLoud + 1, songFrames) >= quietFor || done >= capacity)
            {
                frames = kf::limit (songFrames, capacity, lastLoud + 1);
                break;
            }
            frames = kf::smallest (capacity, done + block);   // keep going
        }
        if (progress && ! progress ((float) kf::limit (0.0, 1.0, (double) (done + latency + unheard) / (frames + latency + unheard))))
        {
            cancelled = true;
            break;
        }
    }

    // Exactly what's kept: the range, and its tail when there is one.
    if (! cancelled && result.getNumSamples() != frames) result.setSize (outChannels, frames, true, false, true);

    if (! cancelled)
    {
        if (o.loudnessTarget < 0)
        {
            // To a loudness, but never past the true-peak ceiling.
            const auto found = loudness::measure (result.getReadPointer (0), result.getReadPointer (1), frames, renderRate);
            if (found.integrated > loudness::silence + 1)
            {
                double gainDb = o.loudnessTarget - found.integrated;
                gainDb = std::min (gainDb, o.truePeakCeiling - found.truePeak);
                result.applyGain (kf::audio::decibelsToGain ((float) gainDb));
                lastExportLoudness = found.integrated + gainDb;
            }
        }
        else if (o.normalise)
        {
            const float peak = result.getMagnitude (0, frames);
            if (peak > 0) result.applyGain (kf::audio::decibelsToGain (-0.3f) / peak);
        }
        if (o.dither && (o.bitDepth < 32 || mp3))
        {
            // Triangular dither at the last bit.
            kf::Random r;
            const float lsb = 1.0f / (float) (1 << ((mp3 ? 16 : o.bitDepth) - 1));
            for (int ch = 0; ch < outChannels; ++ch)
                for (int i = 0; i < frames; ++i)
                    result.addSample (ch, i, (r.nextFloat() - r.nextFloat()) * lsb);
        }
        lastExportPeak = result.getMagnitude (0, frames);
        lastExportWhole = mp3 || ! writer->isFloatingPoint();
        if (mp3)
        {
            if (! writeMp3 (out, result, renderRate, o.metadata, o.mp3Kbps, error)) cancelled = true;
        }
        else if (writer->isFloatingPoint()) audiofile::write (*writer, result, 0, frames);
        else
        {
            // Whole words, each the nearest step of the file's word length (the audio
            // engine's document: the least distortion a shorter word allows; JUCE's own
            // conversion truncates, a step off for half the samples). A word as long
            // as the source's, or longer, holds it exactly.
            const int bits = kf::limit (8, 32, writer->getBitsPerSample());
            const double steps = std::ldexp (1.0, bits - 1);
            const double low = -steps, high = steps - 1;
            std::vector<std::vector<int>> words ((size_t) outChannels, std::vector<int> ((size_t) kf::smallest (frames, 65536)));
            std::vector<const int*> chans ((size_t) outChannels + 1, nullptr);
            for (int from = 0; from < frames; from += 65536)
            {
                const int count = kf::smallest (65536, frames - from);
                for (int ch = 0; ch < outChannels; ++ch)
                {
                    const float* x = result.getReadPointer (ch, from);
                    auto& w = words[(size_t) ch];
                    for (int i = 0; i < count; ++i)
                    {
                        const double q = kf::limit (low, high, std::round ((double) x[i] * steps));
                        w[(size_t) i] = (int) ((long long) q * (1LL << (32 - bits)));
                    }
                    chans[(size_t) ch] = w.data();
                }
                writer->write (chans.data(), count);
            }
        }
    }
    writer.reset();
    if (cancelled) out.deleteFile();

    graph.setNonRealtime (false);
    c.playing = false;
    playing = wasPlaying;
    deviceManager.addAudioCallback (this);
    // Wired again for the interface's channels.
    rendering = false;
    shape.clear();
    sync (project, wasLive, folder);
    return ! cancelled;
}

bool Engine::renderTrack (const Project& project, Id track, const kf::File& folder, const kf::File& out,
                          double start, double end, double tail, kf::String& error)
{
    renderOnlyTrack = track;
    RenderOptions o;
    o.start = start;
    o.end = end;
    o.tail = tail;
    o.bitDepth = 32;           // 32-bit float WAV (decision 0079)
    o.dither = false;
    o.format = "wav";
    const bool ok = render (project, folder, out, o, {}, error);
    renderOnlyTrack = 0;
    shape.clear();
    sync (project, liveTrack, folder);
    return ok;
}

bool Engine::renderClips (const Project& project, Id trackId, const std::set<Id>& chosen, Tick from, Tick to,
                          const kf::File& folder, const kf::File& out, double& peak, kf::String& error)
{
    const auto* original = project.track (trackId);
    if (! original) { error = "The track isn't there."; return false; }
    Track t = *original;
    t.delayMs = 0;
    std::erase_if (t.clips(), [&] (const Clip& c) { return ! chosen.count (c.id) || c.isMidi(); });
    for (auto& c : t.clips()) c.muted = false;
    const auto compiled = playback::compile (project, t);
    const double start = project.tempo.secondsAt (from), end = project.tempo.secondsAt (to);
    const auto first = (long long) std::llround (start * rate);
    const int frames = (int) kf::largest<long long> (1, (long long) std::llround (end * rate) - first);
    std::vector<double> l ((size_t) frames, 0.0), r ((size_t) frames, 0.0);
    for (auto& region : compiled.audio)
    {
        const Clip* clip = nullptr;
        for (auto& c : t.clips()) if (c.id == region.clip) clip = &c;
        if (! clip) continue;
        const auto& a = clip->audio;
        const auto& name = a.renderedFile.empty() ? a.file : a.renderedFile;
        const kf::File f = kf::File::isAbsolutePath (name) ? kf::File (name) : folder.getChildFile (name);
        auto plain = cache.file (f);
        if (! plain) { error = "The audio of " + kf::String (clip->name) + " couldn't be read."; return false; }
        const bool warped = a.warp != WarpMode::Off || a.reversed || std::abs (a.transpose) > 1e-6;
        const auto played = warped ? std::shared_ptr<const CachedAudio> (AudioCache::render (*plain, *clip, project.tempo, rate)) : plain;
        mixRegion (region, played->buffer, rate, first, frames, l.data(), r.data());
    }
    peak = 0;
    for (int i = 0; i < frames; ++i) peak = std::max ({ peak, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) });
    const double scale = peak > 0 ? 1.0 / peak : 1.0;
    kf::audio::Buffer<float> b (2, frames);
    for (int i = 0; i < frames; ++i)
    {
        b.setSample (0, i, (float) (l[(size_t) i] * scale));
        b.setSample (1, i, (float) (r[(size_t) i] * scale));
    }
    out.deleteFile();
    auto w = audiofile::floatWav (out, rate, 2);
    if (! w || ! audiofile::write (*w, b, 0, frames)) { error = "The file couldn't be written."; return false; }
    if (peak <= 0) peak = 1;
    return true;
}

bool Engine::renderOfflineFx (const Clip& clip, const kf::File& source, const kf::File& out, kf::String& error)
{
    auto audio = cache.file (source);
    if (! audio) { error = "The clip's audio couldn't be read."; return false; }
    const int block = 512;
    std::vector<std::unique_ptr<DeviceInstance>> chain;
    for (auto& d : clip.offlineFx.chain)
    {
        if (! d.active) continue;
        auto inst = pluginManager.create (d.plugin, rate, block, error);
        if (! inst) return false;
        if (! d.state.empty())
        {
            std::string m;
            if (kf::base64::blockFromText (kf::String (d.state.str()), m))
            {
                const QuietTouches quiet (*this);
                inst->setStateInformation (m.data(), (int) m.size());
            }
        }
        inst->setNonRealtime (true);
        inst->setPlayConfigDetails (2, 2, rate, block);
        inst->prepareToPlay (rate, block);
        chain.push_back (std::move (inst));
    }
    int latency = 0;
    double tail = 0;
    for (auto& p : chain) { latency += p->getLatencySamples(); tail = kf::largest (tail, p->getTailLengthSeconds()); }
    const int frames = audio->buffer.getNumSamples();
    const int extra = clip.offlineFx.includeTail ? (int) (kf::smallest (tail, 10.0) * rate) : 0;
    kf::audio::Buffer<float> result (2, frames + extra);
    result.clear();
    kf::audio::Buffer<float> buf (2, block);   // Kalibre's own devices, played straight (0199 layer 7, piece 5c)
    kf::midi::Buffer midi;
    const kf::audio::ScopedNoDenormals noDenormals;   // as when playing (0142)
    for (int done = 0; done < frames + extra + latency; done += block)
    {
        buf.clear();
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < block; ++i)
                if (done + i < frames) buf.setSample (ch, i, audio->buffer.getSample (ch, done + i));
        for (auto& p : chain) { midi.clear(); p->processBlock (buf, midi); }
        for (int i = 0; i < block; ++i)
        {
            const int at = done + i - latency;
            if (at >= 0 && at < result.getNumSamples())
                for (int ch = 0; ch < 2; ++ch) result.setSample (ch, at, buf.getSample (ch, i));
        }
    }
    auto writer = audiofile::floatWav (out, rate, 2);   // decision 0079
    if (! writer) { error = "The file couldn't be written."; return false; }
    audiofile::write (*writer, result, 0, result.getNumSamples());
    return true;
}


//==============================================================================
float Engine::modulationBase (Id track, Id device, int param, float fallback) const
{
    if (auto it = tracks.find (track); it != tracks.end() && it->second.source)
        if (auto* src = kfOf<TrackSource> (it->second.source->getProcessor()))
            if (const auto* d = src->data.latest())
                for (const auto& run : d->modulators)
                    for (size_t k = 0; k < run.mod.targets.size() && k < run.bases.size(); ++k)
                        if (run.mod.targets[k].device == device && run.mod.targets[k].param == param)
                            return run.bases[k];
    if (auto* p = parameterOf (device, param))
        return p->getValue();
    return fallback;
}

} // namespace kal
