/*  Engine::sync: what's played made to match the song, after every change.

    In order: a node for every track and every playing device (syncNodes); the wires
    between them, only when they'd come out different (wiringOf, rewire); each device
    told its place, and ARA (syncPlaces, syncAra); then each track's fader, sends and
    what it plays (syncTracks). `Syncing` is what those steps share. Taken out of one
    function of 738 lines, their code as it was (0220).
*/
#include "Engine.h"
#include "Edit.h"
#include "Events.h"
#include "JsfxDevice.h"
#include "Maths.h"
#include "NoteSplitter.h"
#include "Surround.h"
#include "TimedPlugin.h"

#include <limits>
#include <unordered_map>

namespace kal
{

using Kind = ParallelGraph::UpdateKind;

namespace
{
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

// One sync's own working: the song, what it asks for, and the wires as they're made.
struct Engine::Syncing
{
    Syncing (Engine& e, const Project& p, Id liveId, const kf::File& f)
        : engine (e), project (p), live (liveId), folder (f), lookup (p),
          cue (p.cue.empty() || e.rendering ? nullptr : &p.cue.front()),
          busChannels (surround::channels (p.surround)), only (e.rendering ? e.renderOnlyTrack : 0)
    {
        for (auto& t : p.tracks) all.push_back (&t);
        all.push_back (&p.master);
        for (auto& c : p.cue) all.push_back (&c);   // after the master, heard but not exported (decision 0051)
        for (auto* t : all) if (t->solo) soloed.insert (t->id);
        anySolo = ! soloed.empty();
    }

    Engine& engine;
    const Project& project;
    const Id live;
    const kf::File& folder;
    const TrackLookup lookup;
    const Track* const cue;
    const int busChannels;
    // Rendering one track (freeze, bounce, decision 0080): only it goes out, straight from its fader.
    const Id only;
    std::vector<const Track*> all;
    std::set<Id> wantedDevices;
    std::set<Id> soloed;
    bool anySolo = false;

    // The wires, while they're made (rewire).
    std::map<Id, NodeID> entry;      // where sound going into a track goes: its first audio effect, or its fader
    std::map<Id, NodeID> preFader;   // where a track's sound is before its fader
    std::vector<Id> fxChain;         // the FX tracks on the master bus, in order (0172)
    NodeID masterEntry;              // the master's own first effect, after them
    int inputs = 0;                  // the interface's channels coming in

    // Solo: a track is heard when nothing is soloed, or it is, or a folder
    // around it is, or something inside it is. Returns are always heard.
    bool heard (const Track& t) const
    {
        if (t.mute) return false;
        if (! anySolo || t.kind == TrackKind::Master || t.kind == TrackKind::Return || t.isCue() || t.isFx()) return true;
        if (soloed.count (t.id)) return true;
        for (auto id : soloed) if (lookup.isInside (t.id, id) || lookup.isInside (id, t.id)) return true;
        // Something soloed sends to... no: only routing up the tree counts.
        return false;
    }

    // Exporting with something soloed (a file per track): a track not heard goes nowhere, so an
    // offline plan doesn't play it at all; only its sends before the fader, still heard, are
    // (UAT 23 December: every file took as long as the whole song, every plug-in played).
    bool unplayed (const Track& t) const { return engine.rendering && engine.renderHeardOnly && anySolo && ! heard (t); }

    void connectAudio (NodeID from, NodeID to) { connectChannels (from, to, 2); }
    void connectChannels (NodeID from, NodeID to, int count)
    {
        for (int ch = 0; ch < count; ++ch) engine.graph.addConnection ({ { from, ch }, { to, ch } }, Kind::none);
    }
    void connectMidi (NodeID from, NodeID to)
    {
        engine.graph.addConnection ({ { from, ParallelGraph::midiChannelIndex }, { to, ParallelGraph::midiChannelIndex } }, Kind::none);
    }
};

void Engine::sync (const Project& project, Id live, const kf::File& folder)
{
    songRoot = project.scale.root;
    songScale = project.scale.scale;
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

    Syncing s (*this, project, live, folder);
    syncNodes (s);
    if (auto wanted = wiringOf (s); wanted != shape)
    {
        shape = std::move (wanted);
        rewire (s);
    }
    syncPlaces (s);
    syncAra (s);
    syncTracks (s);
    // Audio no clip of this song asked for (the other song version's, an old warp) is let go of (0103).
    cache.forgetUnused();
}

// Nodes for every track, and for the playing version's active devices. The
// other versions' plug-ins aren't loaded: their settings wait in the song (0103).
void Engine::syncNodes (Syncing& s)
{
    auto& all = s.all;
    auto& wantedDevices = s.wantedDevices;
    std::set<Id> wantedTracks;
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
        const Id active = t->version().id;
        if (t->frozen)   // a frozen track's plug-ins are unloaded
        {
            for (auto& d : t->devices)
                if (keepFrozenLoaded && allDevices.count ({ active, d.id })) wantedNodes.insert ({ active, d.id });
            continue;
        }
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
        for (auto& send : it->second.sends) bury (send.second);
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
}

// The wiring, as numbers: rebuilt only when it changes. Each part after a mark of its
// own (no id or setting is ever one), so no two wirings give the same list. Numbers,
// not text: with thousands of tracks the text took longer than all the rest (layer 3).
std::vector<std::int64_t> Engine::wiringOf (Syncing& s)
{
    auto& all = s.all;
    auto& wantedDevices = s.wantedDevices;
    const auto& lookup = s.lookup;
    const auto live = s.live;
    std::vector<std::int64_t> newShape;
    newShape.reserve (all.size() * 24 + 16);
    constexpr std::int64_t mark = std::numeric_limits<std::int64_t>::min();
    struct M { enum : std::int64_t { format = mark, source, trackStart, device, off, split, splitTo, send, trackEnd }; };
    newShape.insert (newShape.end(), { M::format, s.busChannels, graph.getTotalNumOutputChannels(), s.cue ? 1 : 0, (std::int64_t) s.only });
    for (auto* t : all)
    {
        if (t->sourceDevice != 0)
            if (auto it = deviceNodes.find (t->sourceDevice); it != deviceNodes.end() && it->second)
                newShape.insert (newShape.end(), { M::source, (std::int64_t) t->sourceDevice, t->sourcePair, (std::int64_t) it->second->nodeID.uid });
        newShape.insert (newShape.end(), { M::trackStart, (std::int64_t) t->id, (int) t->kind, (std::int64_t) lookup.outputOf (t->id), t->id == live ? 1 : 0,
                                           t->armed ? 1 : 0, t->armed ? (int) t->armFor : 0, (int) t->monitor, t->input.audioChannel, s.unplayed (*t) ? 1 : 0 });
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
        for (auto& send : t->sends) newShape.insert (newShape.end(), { M::send, (std::int64_t) send.target, send.preFader ? 1 : 0 });
        newShape.push_back (M::trackEnd);
    }
    return newShape;
}

// The song's nodes wired afresh: each track's effects, the FX tracks on the master bus,
// then what goes into each track and where it goes, and the Note Splitters last.
void Engine::rewire (Syncing& s)
{
    for (auto& c : graph.getConnections()) graph.removeConnection (c, Kind::none);
    wireEffects (s);
    for (auto* t : s.all)
    {
        wireInto (s, *t);
        wireSidechains (s, *t);
        wireOut (s, *t);
        wireFurtherOutputs (s, *t);
        wireSends (s, *t);
    }
    wireSplitters (s);
    if (s.only == 0) s.connectAudio (metronomeNode->nodeID, audioOut->nodeID);
    graph.rebuild();
}

// Each track's audio effects in a line, to its fader; and where the FX tracks and the inputs are.
void Engine::wireEffects (Syncing& s)
{
    auto& all = s.all;
    auto& wantedDevices = s.wantedDevices;
    const auto& project = s.project;
    std::set<Id> keepHeld;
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
        s.entry[t->id] = fx.empty() ? nodes.fader->nodeID : fx.front();
        for (size_t i = 0; i + 1 < fx.size(); ++i) s.connectAudio (fx[i], fx[i + 1]);
        if (! fx.empty()) s.connectAudio (fx.back(), nodes.fader->nodeID);
        s.preFader[t->id] = fx.empty() ? nodes.source->nodeID : fx.back();
    }
    for (auto it = heldDelays.begin(); it != heldDelays.end();)
    {
        if (keepHeld.count (it->first)) { ++it; continue; }
        bury (it->second);
        it = heldDelays.erase (it);
    }

    // FX tracks (0172): one after another on the master bus, before the master's own
    // effects. What goes to the master goes into the first one's gate; the last one's
    // blend goes on to the master.
    for (auto* t : all) if (t->isFx() && tracks[t->id].gate && tracks[t->id].blend) s.fxChain.push_back (t->id);
    s.masterEntry = s.entry[project.master.id];
    if (! s.fxChain.empty()) s.entry[project.master.id] = tracks[s.fxChain.front()].gate->nodeID;

    s.inputs = deviceManager.getCurrentAudioDevice()
                 ? deviceManager.getCurrentAudioDevice()->getActiveInputChannels().countNumberOfSetBits()
                 : startedInputs.load();   // a device started without the manager (the tests')
}

// What goes into a track: the sound and MIDI coming in, and its notes through its
// plug-ins.
void Engine::wireInto (Syncing& s, const Track& t)
{
    auto& wantedDevices = s.wantedDevices;
    auto& nodes = tracks[t.id];
    const auto src = nodes.source->nodeID;
    // Live input.
    // Armed for audio, the sound coming in; armed for MIDI, not (decision 0064).
    const bool armedAudio = t.armedAudio();
    const bool monitorIn = t.monitor == Monitor::In || (armedAudio && t.monitor == Monitor::Auto);
    if ((armedAudio || monitorIn) && t.input.audioChannel >= 0 && s.inputs > 0)
        for (int ch = 0; ch < 2; ++ch)
        {
            const int inCh = kf::smallest (s.inputs - 1, t.input.audioChannel + (t.input.stereo ? ch : 0));
            graph.addConnection ({ { audioIn->nodeID, inCh }, { src, ch } }, Kind::none);
        }
    if ((t.id == s.live || t.armed) && ! t.isCue() && t.kind != TrackKind::Summing) s.connectMidi (midiIn->nodeID, src);
    // A Summing track's recorder hears the master's first two channels (decision 0052).
    if (nodes.recorder)
        for (int ch = 0; ch < 2; ++ch)
            graph.addConnection ({ { tracks[s.project.master.id].fader->nodeID, ch }, { nodes.recorder->nodeID, ch } }, Kind::none);

    // MIDI effects in a line, then every instrument fed from the last.
    NodeID midiFrom = src;
    std::vector<NodeID> instruments;
    for (auto& d : t.devices)
    {
        if (! d.active || ! wantedDevices.count (d.id)) continue;
        const auto id = deviceNodes[d.id]->nodeID;
        deviceNodes[d.id]->setBypassed (d.bypassed);
        if (d.role == DeviceRole::MidiFx) { s.connectMidi (midiFrom, id); midiFrom = id; }
        else if (d.role == DeviceRole::Instrument) instruments.push_back (id);
    }
    for (auto id : instruments)
    {
        s.connectMidi (midiFrom, id);
        s.connectAudio (id, s.entry[t.id]);
    }
    // The clips' own audio joins the instruments' (audio and MIDI on one track).
    s.connectAudio (src, s.entry[t.id]);
    // Audio effects that want MIDI (a vocoder, a gate) get the notes too.
    for (auto& d : t.devices)
        if (d.active && d.role == DeviceRole::AudioFx && wantedDevices.count (d.id)
            && deviceNodes[d.id]->getProcessor()->acceptsMidi())
            s.connectMidi (midiFrom, deviceNodes[d.id]->nodeID);
}

// Another track's sound, after its fader, into a plug-in's second input.
void Engine::wireSidechains (Syncing& s, const Track& t)
{
    auto& wantedDevices = s.wantedDevices;
    const auto& lookup = s.lookup;
    const auto& project = s.project;
    for (auto& d : t.devices)
    {
        if (! d.active || d.sidechainFrom == 0 || ! wantedDevices.count (d.id)) continue;
        const auto from = tracks.find (d.sidechainFrom);
        if (from == tracks.end() || ! from->second.fader || ! edit::canRoute (project, d.sidechainFrom, t.id)) continue;
        auto* proc = deviceNodes[d.id]->getProcessor();
        const int sc = sidechainChannels (d.id);
        if (sc <= 0) continue;
        if (const auto* key = lookup.track (d.sidechainFrom); key != nullptr && s.unplayed (*key)) continue;   // it'd hear silence
        const int first = proc->getChannelIndexInProcessBlockBuffer (true, 1, 0);
        for (int ch = 0; ch < sc; ++ch)
            graph.addConnection ({ { from->second.fader->nodeID, kf::smallest (ch, 1) }, { deviceNodes[d.id]->nodeID, first + ch } }, Kind::none);
        if (sc == 1)   // a mono sidechain hears both sides
            graph.addConnection ({ { from->second.fader->nodeID, 1 }, { deviceNodes[d.id]->nodeID, first } }, Kind::none);
    }
}

// Out: to its folder, the track it is routed to, or the master. In a
// surround mix every channel goes; a bus's plug-ins take the front two
// and the rest go straight to its fader (decision 0040).
// The master goes out through the Cue track when there is one, except
// when exporting (decision 0051); the Cue track goes out.
void Engine::wireOut (Syncing& s, const Track& t)
{
    const auto& lookup = s.lookup;
    const auto& project = s.project;
    auto& nodes = tracks[t.id];
    const bool toOut = t.isCue() || (t.kind == TrackKind::Master && s.cue == nullptr);
    if (t.isFx() && nodes.gate && nodes.blend)
    {
        // The master's sound into its effects, and past them to be blended in.
        const auto gate = nodes.gate->nodeID, blend = nodes.blend->nodeID;
        s.connectAudio (gate, s.entry[t.id]);
        for (int ch = 0; ch < 2; ++ch)
        {
            graph.addConnection ({ { gate, ch }, { blend, ch + 2 } }, Kind::none);
            graph.addConnection ({ { nodes.fader->nodeID, ch }, { blend, ch } }, Kind::none);
        }
        graph.addConnection ({ { gate, 2 }, { blend, 4 } }, Kind::none);
        const auto at = std::find (s.fxChain.begin(), s.fxChain.end(), t.id);
        const bool last = at == s.fxChain.end() || std::next (at) == s.fxChain.end();
        s.connectAudio (blend, last ? s.masterEntry : tracks[*std::next (at)].gate->nodeID);
    }
    else if (s.only != 0 && t.id == s.only)
    {
        // Rendering one track: it alone goes out. The rest are wired as ever, the
        // master to nowhere, so an offline plan plays only what this track hears:
        // a folder or return feeding one of its sidechains, and what feeds those.
        s.connectChannels (nodes.fader->nodeID, audioOut->nodeID, kf::smallest (s.busChannels, graph.getTotalNumOutputChannels()));
    }
    else if (s.unplayed (t)) {}
    else if (toOut)
    {
        if (s.only == 0 && ! (t.isCue() && s.cue == nullptr))
            s.connectChannels (nodes.fader->nodeID, audioOut->nodeID, kf::smallest (s.busChannels, graph.getTotalNumOutputChannels()));
    }
    else
    {
        Id out = lookup.outputOf (t.id);
        if (const auto* o = lookup.track (out); o && o->isFx()) out = 0;   // nothing routes into an FX track (0172)
        const Id target = t.kind == TrackKind::Master ? s.cue->id : out == 0 ? project.master.id : out;
        const auto targetEntry = s.entry[target];
        const auto targetFader = tracks[target].fader->nodeID;
        if (targetEntry == targetFader) s.connectChannels (nodes.fader->nodeID, targetFader, s.busChannels);
        else
        {
            s.connectAudio (nodes.fader->nodeID, targetEntry);
            for (int ch = 2; ch < s.busChannels; ++ch) graph.addConnection ({ { nodes.fader->nodeID, ch }, { targetFader, ch } }, Kind::none);
        }
    }
}

// An instrument's further outputs, each on a track of its own.
void Engine::wireFurtherOutputs (Syncing& s, const Track& t)
{
    if (t.sourceDevice != 0)
        if (auto it = deviceNodes.find (t.sourceDevice); it != deviceNodes.end() && it->second)
        {
            const int first = t.sourcePair * 2;
            if (first + 1 < it->second->getProcessor()->getTotalNumOutputChannels())
                for (int ch = 0; ch < 2; ++ch)
                    graph.addConnection ({ { it->second->nodeID, first + ch }, { s.entry[t.id], ch } }, Kind::none);
        }
}

// A track's sends, and those it has no more let go of.
void Engine::wireSends (Syncing& s, const Track& t)
{
    const auto& lookup = s.lookup;
    const auto& project = s.project;
    auto& nodes = tracks[t.id];
    const bool surroundMix = s.busChannels > 2;
    std::set<Id> keep;
    for (auto& send : t.sends)
    {
        if ((s.only != 0 && t.id == s.only) || t.isFx()) break;
        if (! lookup.track (send.target) || lookup.track (send.target)->isFx() || ! edit::canRoute (project, t.id, send.target)) continue;
        keep.insert (send.target);
        auto& sendNode = nodes.sends[send.target];
        if (! sendNode) sendNode = graph.addNode (std::make_unique<SendGain>(), {}, Kind::none);
        if (! send.preFader && s.unplayed (t)) continue;
        // In surround the fader's output is many channels: a post-fader send takes the
        // stereo sound before it and follows the fader's level instead.
        s.connectAudio (send.preFader || surroundMix ? s.preFader[t.id] : nodes.fader->nodeID, sendNode->nodeID);
        s.connectAudio (sendNode->nodeID, s.entry[send.target]);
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
void Engine::wireSplitters (Syncing& s)
{
    auto& all = s.all;
    auto& wantedDevices = s.wantedDevices;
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
                s.connectMidi (from, node->nodeID);
                s.connectMidi (node->nodeID, to);
                keepSplits.insert ({ d.id, k });
            }
        }
    for (auto it = splitNodes.begin(); it != splitNodes.end();)
    {
        if (keepSplits.count (it->first)) { ++it; continue; }
        bury (it->second);
        it = splitNodes.erase (it);
    }
}

// What the devices, and a Summing track's recorder, are told of the song around them.
void Engine::syncPlaces (Syncing& s)
{
    auto& all = s.all;
    auto& wantedDevices = s.wantedDevices;
    const auto& project = s.project;
    const auto& lookup = s.lookup;
    const auto* cue = s.cue;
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
        afterMaster = 0;
        if (cue)
            for (auto& d : cue->devices)
                if (d.active && ! d.bypassed)
                    if (auto it = deviceNodes.find (d.id); it != deviceNodes.end())
                        afterMaster += it->second->getProcessor()->getLatencySamples();
        tellRecorders();
    }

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
}

// ARA plug-ins (decision 0028): started once, then kept matching their track's audio clips.
void Engine::syncAra (Syncing& s)
{
    auto& all = s.all;
    auto& wantedDevices = s.wantedDevices;
    const auto& project = s.project;
    const auto& folder = s.folder;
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
}

// The parts of the graph a track's data points at: its fader, its sends, the plug-ins
// its lanes and modulators move, the faders its envelope followers hear. Rewiring
// the song leaves most tracks' the same, and those keep their data.
std::vector<const void*> Engine::usesOf (const Track& t, const TrackNodes& nodes) const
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
}

// A track's audio, as the cache has it now: asked for again, so it's kept, and compared
// with what its data holds (audio still being made when the data was is ready later).
std::vector<std::shared_ptr<const CachedAudio>> Engine::regionAudioOf (const Syncing& s, const Track& t, const TrackSource::Data& had)
{
    const auto& project = s.project;
    const auto& folder = s.folder;
    std::vector<std::shared_ptr<const CachedAudio>> audio;
    if (t.frozen && ! t.frozenFile.empty())
    {
        if (had.compiled.audio.empty()) return audio;
        Clip frozen;
        frozen.id = t.id;
        frozen.kind = Clip::Kind::Audio;
        frozen.audio.file = t.frozenFile;
        frozen.audio.warp = WarpMode::Off;
        audio.push_back (cache.forClip (frozen, project.tempo, folder));
        return audio;
    }
    for (auto& r : had.compiled.audio)
    {
        const Clip* clip = project.clip (r.clip);
        audio.push_back (clip ? cache.forClip (*clip, project.tempo, folder) : nullptr);
    }
    return audio;
}

// Where a track's live input goes, and which plug-in records what it's played.
void Engine::setUpSource (TrackSource& src, const Track& t)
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
}

// A track's fader, gate and sends, set as the song has them.
void Engine::setMixer (Syncing& s, const Track& t)
{
    const auto& project = s.project;
    const Id live = s.live;
    auto& nodes = tracks[t.id];
    if (auto* f = kfOf<Fader> (nodes.fader->getProcessor()))
    {
        f->measureLoudness = t.kind == TrackKind::Master;
        f->volumeDb = (float) t.volumeDb;
        f->pan = (float) t.pan;
        f->audible = s.heard (t) && t.enabled;
        if (s.unplayed (t)) f->level = 0.0f;   // what follows it hears silence
        f->phaseInvert = t.phaseInvert;
        f->mono = t.mono;
        f->format = (int) project.surround;
        f->tap = t.kind == TrackKind::Master || t.id == live;   // the analysers and the tuner (decision 0044)
        f->bus = t.kind == TrackKind::Master || t.isFolder() || t.isCue() || t.isFx();
        f->frontBack = (float) t.frontBack;
    }
    if (auto* gate = nodes.gate ? kfOf<FxGate> (nodes.gate->getProcessor()) : nullptr)
    {
        gate->on = ! t.mute && t.enabled;
        gate->spans.post (std::make_unique<std::vector<fxtracks::Span>> (fxtracks::spansOf (project, t)));
    }
    for (auto& send : t.sends)
        if (auto it = nodes.sends.find (send.target); it != nodes.sends.end())
            if (auto* g = kfOf<SendGain> (it->second->getProcessor()))
            {
                g->gainDb = (float) send.gainDb;
                g->automatedDb = std::numeric_limits<float>::quiet_NaN();   // a lane sets it again below
                g->follow = project.surround != SurroundFormat::Stereo && ! send.preFader
                              ? kfOf<Fader> (nodes.fader->getProcessor()) : nullptr;
                g->on = ! send.muted;
            }
}

// What a track plays, made from the song: its notes and audio, its lanes and modulators.
std::unique_ptr<TrackSource::Data> Engine::playingData (Syncing& s, const Track& t)
{
    const auto& project = s.project;
    const auto& folder = s.folder;
    auto data = std::make_unique<TrackSource::Data>();
    data->compiled = playback::compile (project, t);
    if (t.frozen && ! t.frozenFile.empty())
    {
        // A frozen track plays its render, from the song's start, instead of its clips.
        data->compiled.midi.clear();
        data->compiled.audio.clear();
        Tick ends = 0;
        for (const auto& c : t.clips()) ends = std::max (ends, c.end());
        data->frozenEnds = project.tempo.secondsAt (ends) + kf::largest (0.0, t.delayMs * 0.001);
        Clip frozen;
        frozen.id = t.id;
        frozen.kind = Clip::Kind::Audio;
        frozen.audio.file = t.frozenFile;
        double seconds = 0, sr = 0;
        int ch = 0;
        if (AudioCache::describe (kf::File::isAbsolutePath (t.frozenFile) ? kf::File (t.frozenFile) : folder.getChildFile (t.frozenFile), seconds, sr, ch))   // beside the song once collected (0246)
        {
            frozen.length = project.tempo.tickAt (seconds);
            playback::AudioRegion r;
            r.clip = t.id;
            r.startSeconds = 0;
            r.endSeconds = seconds;
            r.file = t.frozenFile;
            data->compiled.audio.push_back (r);
            data->regionAudio.push_back (cache.forClip (frozen, project.tempo, folder));
        }
    }
    if (araTracks.count (t.id)) data->compiled.audio.clear();   // the ARA plug-in plays them
    if (! t.frozen)
        for (auto& r : data->compiled.audio)
        {
            const Clip* clip = project.clip (r.clip);
            data->regionAudio.push_back (clip ? cache.forClip (*clip, project.tempo, folder) : nullptr);
        }
    data->tempo = project.tempo;
    const bool armedAudio = t.armedAudio();
    data->monitor = t.monitor == Monitor::In || (armedAudio && t.monitor == Monitor::Auto);
    data->armed = t.armed;
    // MIDI played in is kept when armed for MIDI of either kind (decisions 0064, 0065).
    data->armedMidi = t.armedPlugins() || t.armedMidiIn();
    data->summing = t.kind == TrackKind::Summing;
    data->readAutomation = t.autoMode != AutoMode::Off;
    data->fader = kfOf<Fader> (tracks[t.id].fader->getProcessor());
    return data;
}

// A track's lanes: its fader's and sends' (what's given back), and its plug-ins' (into `data`).
std::unique_ptr<TrackSource::Mix> Engine::lanesOf (Syncing& s, const Track& t, TrackSource::Data& data)
{
    const auto& project = s.project;
    auto& nodes = tracks[t.id];
    auto mix = std::make_unique<TrackSource::Mix>();   // its fader's and sends' lanes
    mix->tempo = project.tempo;
    mix->readAutomation = data.readAutomation;
    mix->fader = data.fader;
    for (auto& lane : t.automation)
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
                        data.params.push_back ({ lane, p, host });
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
    return mix;
}

// A track's modulators, set going; one that was going keeps the settings its controls had before it.
void Engine::modulatorsOf (const Track& t, const TrackSource::Data* before, TrackSource::Data& data)
{
    for (auto& m : t.modulators)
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
            if (auto* old = before)
                for (auto& om : old->modulators)
                    for (size_t k = 0; k < om.mod.targets.size() && k < om.bases.size(); ++k)
                        if (om.mod.targets[k].device == target.device && om.mod.targets[k].param == target.param)
                            base = om.bases[k];
            run.bases.push_back (base);
        }
        if (m.kind == ModKind::EnvelopeFollower && m.sourceTrack != 0)
            if (auto* f = fader (m.sourceTrack)) run.followLevel = &f->level;
        run.changed = true;
        if (before != nullptr)
            for (const auto& om : before->modulators) if (om.mod == run.mod) run.changed = false;
        data.hasEnvelopes = data.hasEnvelopes || m.kind == ModKind::Adsr || m.kind == ModKind::Adr;
        data.modulators.push_back (std::move (run));
    }
}

// A parameter no longer modulated (its modulator removed, switched off or
// printed, 0148) goes back to where it sat, not where the last block left it.
void Engine::letGoOfModulated (const TrackSource::Data* old, const TrackSource::Data& now)
{
    if (old == nullptr) return;
    for (const auto& om : old->modulators)
        for (size_t k = 0; k < om.mod.targets.size() && k < om.bases.size(); ++k)
        {
            const auto& ot = om.mod.targets[k];
            bool still = false;
            for (const auto& nm : now.modulators)
                for (const auto& nt : nm.mod.targets)
                    still = still || (nt.device == ot.device && nt.param == ot.param);
            if (still) continue;
            if (auto* p = parameterOf (ot.device, ot.param))
                p->setValue (om.bases[k]);
        }
}

// Room for its busiest stretch of MIDI (layer 5), a block as long as any
// device gives (4,096 samples at its rate) and doubled for a loop's wrap,
// which plays two stretches in a block; and a little for notes played late.
int Engine::midiRoomFor (const TrackSource::Data& data) const
{
    std::vector<double> times;
    times.reserve (data.compiled.midi.size());
    for (const auto& m : data.compiled.midi) times.push_back (m.seconds);
    const double window = 4096.0 / (rate > 0 ? rate : 44100.0);
    return (int) kf::events::room (2 * kf::events::densest (times.data(), times.size(), window) + 256);
}

// What a track plays; true when its MIDI needs more room, or less, than it did.
bool Engine::syncPlaying (Syncing& s, const Track& t, bool sameAround)
{
    auto& nodes = tracks[t.id];
    // A track whose playing data would come out the same keeps what it has (layer 3):
    // the same track, tempo, articulation maps, song folder, plug-ins and wiring, and
    // the same audio ready for it. A note moved on one track of thousands remakes one.
    auto* source = kfOf<TrackSource> (nodes.source->getProcessor());
    if (const auto* had = source ? source->data.latest() : nullptr; had != nullptr && sameAround)
        if (auto last = syncedTracks.find (t.id); last != syncedTracks.end() && last->second.track == t
            && araTracks.count (t.id) == syncedAra.count (t.id) && last->second.uses == usesOf (t, nodes)
            && regionAudioOf (s, t, *had) == had->regionAudio)
        {
            setUpSource (*source, t);
            return false;
        }
    syncedTracks[t.id] = { t, usesOf (t, nodes) };
    auto data = playingData (s, t);
    auto mix = lanesOf (s, t, *data);
    if (source == nullptr) return false;
    const auto* before = source->data.latest();
    modulatorsOf (t, before, *data);
    setUpSource (*source, t);
    letGoOfModulated (before, *data);
    const int room = midiRoomFor (*data);
    const bool roomChanged = source->midiRoom.exchange (room) != room;
    source->steps = ! data->modulators.empty();
    source->follows = std::any_of (data->modulators.begin(), data->modulators.end(), [] (auto& m) { return m.mod.kind == ModKind::EnvelopeFollower; });
    source->data.post (std::move (data));
    source->mix.post (std::move (mix));
    return roomChanged;
}

// What every track plays, and how its fader and sends are set.
void Engine::syncTracks (Syncing& s)
{
    const auto& project = s.project;
    const auto& folder = s.folder;
    shared.anySolo = s.anySolo;
    // What every track's playing data is made with besides the track itself: unchanged, a
    // track that is too keeps its data (layer 3).
    const bool sameAround = project.tempo == syncedTempo && project.articulationMaps == syncedMaps && folder == syncedFolder;
    if (! sameAround) syncedTracks.clear();
    bool roomChanged = false;   // a track's MIDI needing more room, or less: a new plan now (below)
    for (auto* t : s.all)
    {
        setMixer (s, *t);
        if (syncPlaying (s, *t, sameAround)) roomChanged = true;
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
}

} // namespace kal
