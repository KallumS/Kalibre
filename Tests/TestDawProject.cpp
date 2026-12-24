// DAWproject in and out (decision 0077).
#include "Check.h"
#include "DawProject.h"
#include "Edit.h"

#include <cmath>

using namespace kal;

static const Track* named (const Project& p, const std::string& n)
{
    for (auto& t : p.tracks) if (t.name == n) return &t;
    return nullptr;
}

TEST ("dawproject: a song written and read back keeps its tracks, mix, tempo, time signatures, markers, clips and devices")
{
    Project p;
    p.tempo.setTempoAt (0, 96);
    p.tempo.setMeterAt (4, 3, 4);
    p.tempo.setTempoAt (p.tempo.barStart (8), 140, true);
    p.markers.push_back ({ p.newId(), PPQ * 8, "Chorus" });
    const Id band = edit::addTrack (p, TrackKind::Folder, "Band");
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys", 0, band);
    const Id verb = edit::addTrack (p, TrackKind::Return, "Reverb");
    auto* k = p.track (keys);
    k->volumeDb = -6.0;
    k->pan = -0.5;
    k->mute = true;
    k->colour = 0xff336699;
    edit::addSend (p, keys, verb, -12.0);
    const Id synth = edit::addDevice (p, keys, PluginRef { "Kalibre", "synth", "Kalibre Synth" }, DeviceRole::Instrument);
    const Id eq = edit::addDevice (p, keys, PluginRef { "VST3", "/Library/Audio/Plug-Ins/VST3/Pro-Q 3.vst3", "Pro-Q 3", "FabFilter" }, DeviceRole::AudioFx);
    for (auto& d : k->devices) d.state = d.id == synth ? "abc123" : "zzz999";
    const Id clip = edit::addMidiClip (p, keys, PPQ * 4, PPQ * 8);
    auto* c = p.clip (clip);
    c->offset = PPQ;
    c->loopLength = PPQ * 4;
    for (int i = 0; i < 3; ++i) { Note n; n.start = PPQ * i; n.length = PPQ / 2; n.pitch = 60 + i; n.velocity = 100; edit::addNote (p, clip, n); }
    c = p.clip (clip);
    c->midi.events.push_back ({ PPQ, EventType::Controller, 0, 1, 64 });
    const Id vox = edit::addTrack (p, TrackKind::Track, "Vocal");
    Clip a;
    a.kind = Clip::Kind::Audio;
    a.start = PPQ * 16;
    a.length = PPQ * 4;
    a.audio.file = "Audio/take 1.wav";
    a.audio.sourceStart = 1.5;
    a.audio.sourceLength = 2.0;
    a.audio.fadeIn = 0.25;
    edit::addClip (p, vox, a);

    const auto w = dawproject::write (p, "1.0");
    CHECK (w.projectXml.find ("<Project version=\"1.0\">") != std::string::npos);
    CHECK_EQ (w.audio.size(), size_t (1));
    if (! w.audio.empty()) { CHECK_EQ (w.audio[0].first, std::string ("audio/take 1.wav")); CHECK_EQ (w.audio[0].second, std::string ("Audio/take 1.wav")); }
    CHECK_EQ (w.states.size(), size_t (2));
    CHECK (w.metadataXml.find ("<MetaData>") != std::string::npos);

    const auto r = dawproject::read (w.projectXml, w.metadataXml);
    CHECK (r.ok);
    if (! r.ok) return;
    const auto& q = r.project;
    CHECK_EQ (q.tempo.bpmAt (0), 96.0);
    CHECK_EQ (q.tempo.meterAtBar (5).numerator, 3);
    CHECK (std::abs (q.tempo.bpmAt (q.tempo.barStart (8)) - 140.0) < 0.01);
    CHECK_EQ (q.markers.size(), size_t (1));
    const auto* qb = named (q, "Band");
    const auto* qk = named (q, "Keys");
    const auto* qv = named (q, "Reverb");
    CHECK (qb && qk && qv);
    if (! (qb && qk && qv)) return;
    CHECK (qb->isFolder());
    CHECK_EQ (qk->parent, qb->id);
    CHECK (qv->kind == TrackKind::Return);
    CHECK (std::abs (qk->volumeDb + 6.0) < 0.01);
    CHECK (std::abs (qk->pan + 0.5) < 0.001);
    CHECK (qk->mute);
    CHECK_EQ (qk->colour, std::uint32_t (0xff336699));
    CHECK_EQ (qk->sends.size(), size_t (1));
    if (! qk->sends.empty()) { CHECK_EQ (qk->sends[0].target, qv->id); CHECK (std::abs (qk->sends[0].gainDb + 12.0) < 0.01); }
    CHECK_EQ (qk->devices.size(), size_t (2));
    if (qk->devices.size() == 2)
    {
        CHECK_EQ (qk->devices[0].plugin.format, std::string ("Kalibre"));
        CHECK_EQ (qk->devices[0].plugin.identifier, std::string ("synth"));
        CHECK (r.states.count (qk->devices[0].id) == 1);
        CHECK_EQ (qk->devices[1].plugin.name, std::string ("Pro-Q 3"));
        CHECK (qk->devices[1].role == DeviceRole::AudioFx);
        CHECK (r.kalibreStates.count (qk->devices[1].id) == 1);
    }
    CHECK_EQ (qk->clips().size(), size_t (1));
    if (! qk->clips().empty())
    {
        const auto& qc = qk->clips().front();
        CHECK_EQ (qc.start, Tick (PPQ * 4));
        CHECK_EQ (qc.length, Tick (PPQ * 8));
        CHECK_EQ (qc.offset, Tick (PPQ));
        CHECK_EQ (qc.loopLength, Tick (PPQ * 4));
        CHECK_EQ (qc.midi.notes.size(), size_t (3));
        CHECK_EQ (qc.midi.notes[2].pitch, 62);
        CHECK_EQ (qc.midi.notes[2].start, Tick (PPQ * 2));
        CHECK_EQ (qc.midi.notes[2].velocity, 100);
        CHECK_EQ (qc.midi.events.size(), size_t (1));
    }
    const auto* qvox = named (q, "Vocal");
    CHECK (qvox != nullptr);
    if (qvox && ! qvox->clips().empty())
    {
        const auto& ac = qvox->clips().front();
        CHECK (! ac.isMidi());
        CHECK_EQ (ac.audio.file, std::string ("audio/take 1.wav"));
        CHECK (std::abs (ac.audio.sourceStart - 1.5) < 0.0001);
        CHECK (std::abs (ac.audio.fadeIn - 0.25) < 0.0001);
        CHECK_EQ (ac.start, Tick (PPQ * 16));
    }
}

TEST ("dawproject: Bitwig's way of writing it: nested lanes, notes in a clip's lanes, audio in warps, a clip of clips")
{
    const std::string xml = R"(<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Project version="1.0">
  <Application name="Bitwig Studio" version="5.0"/>
  <Transport><Tempo unit="bpm" value="128" id="id0" name="Tempo"/><TimeSignature numerator="4" denominator="4" id="id1"/></Transport>
  <Structure>
    <Track contentType="notes" loaded="true" id="id2" name="Lead" color="#d92e24">
      <Channel audioChannels="2" destination="id9" role="regular" solo="false" id="id3">
        <Devices>
          <ClapPlugin deviceID="com.u-he.Diva" deviceName="Diva" deviceRole="instrument" deviceVendor="u-he" loaded="true" id="id4" name="Diva">
            <Enabled value="true" id="id5" name="On/Off"/>
            <State path="plugins/x.clap-preset"/>
          </ClapPlugin>
          <BuiltinDevice deviceName="EQ+" deviceRole="audioFX" deviceVendor="Bitwig" id="id6" name="EQ+"/>
        </Devices>
        <Mute value="false" id="id7" name="Mute"/>
        <Pan max="1.0" min="0.0" unit="normalized" value="0.5" id="id8" name="Pan"/>
        <Volume max="2.0" min="0.0" unit="linear" value="0.5" id="id10" name="Volume"/>
      </Channel>
    </Track>
    <Track contentType="audio" loaded="true" id="id11" name="Drums">
      <Channel audioChannels="2" destination="id9" role="regular" solo="true" id="id12"/>
    </Track>
    <Track contentType="audio notes" loaded="true" id="id13" name="Master">
      <Channel audioChannels="2" role="master" solo="false" id="id9"/>
    </Track>
  </Structure>
  <Arrangement id="id14">
    <Lanes timeUnit="beats" id="id15">
      <Lanes track="id2" id="id16">
        <Clips id="id17">
          <Clip time="4.0" duration="8.0" playStart="0.0">
            <Clips id="id18">
              <Clip time="0.0" duration="4.0" playStart="0.0">
                <Lanes id="id19">
                  <Notes id="id20"><Note time="0.0" duration="1.0" channel="0" key="69" vel="0.5" rel="0.5"/></Notes>
                </Lanes>
              </Clip>
            </Clips>
          </Clip>
        </Clips>
      </Lanes>
      <Lanes track="id11" id="id21">
        <Clips id="id22">
          <Clip time="0.0" duration="4.0" playStart="0.0" contentTimeUnit="seconds" fadeTimeUnit="beats" fadeInTime="0.5" fadeOutTime="0.0">
            <Warps contentTimeUnit="seconds" timeUnit="beats" id="id23">
              <Audio channels="2" duration="1.875" sampleRate="44100" algorithm="stretch" id="id24"><File path="audio/drums.wav"/></Audio>
              <Warp time="0.0" contentTime="0.0"/>
              <Warp time="4.0" contentTime="1.875"/>
            </Warps>
          </Clip>
        </Clips>
      </Lanes>
    </Lanes>
  </Arrangement>
</Project>)";
    const auto r = dawproject::read (xml);
    CHECK (r.ok);
    const auto& q = r.project;
    CHECK_EQ (q.tempo.bpmAt (0), 128.0);
    const auto* lead = named (q, "Lead");
    const auto* drums = named (q, "Drums");
    CHECK (lead && drums);
    if (! lead || ! drums) return;
    CHECK_EQ (q.tracks.size(), size_t (2));          // the master is Kalibre's own
    CHECK (std::abs (lead->volumeDb + 6.02) < 0.05);
    CHECK_EQ (lead->devices.size(), size_t (1));      // Bitwig's EQ+ left out
    if (! lead->devices.empty()) { CHECK_EQ (lead->devices[0].plugin.format, std::string ("CLAP")); CHECK_EQ (lead->devices[0].plugin.name, std::string ("Diva")); }
    CHECK (! r.leftOut.empty());
    CHECK_EQ (lead->clips().size(), size_t (1));
    if (! lead->clips().empty())
    {
        CHECK_EQ (lead->clips()[0].start, Tick (PPQ * 4));
        CHECK_EQ (lead->clips()[0].midi.notes.size(), size_t (1));
        if (! lead->clips()[0].midi.notes.empty()) CHECK_EQ (lead->clips()[0].midi.notes[0].velocity, 64);
    }
    CHECK (drums->solo);
    CHECK_EQ (drums->clips().size(), size_t (1));
    if (! drums->clips().empty())
    {
        CHECK (! drums->clips()[0].isMidi());
        CHECK_EQ (drums->clips()[0].audio.file, std::string ("audio/drums.wav"));
        CHECK (std::abs (drums->clips()[0].audio.fadeIn - 0.5 * 60.0 / 128.0) < 0.001);
    }
    CHECK (! dawproject::read ("<NotAProject/>").ok);
}

#include "AudioTools.h"

TEST ("dawproject: automation (volume, pan, mute, sends, plug-ins' parameters, the master) and warping, written and read back (0084)")
{
    Project p;
    p.tempo.setTempoAt (0, 120);
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys");
    const Id verb = edit::addTrack (p, TrackKind::Return, "Reverb");
    edit::addSend (p, keys, verb, -12.0);
    const Id synth = edit::addDevice (p, keys, PluginRef { "Kalibre", "synth", "Kalibre Synth" }, DeviceRole::Instrument);
    auto lane = [&] (Track& t, AutoTarget target, std::vector<AutoPoint> pts)
    {
        AutomationLane l;
        l.id = p.newId();
        l.target = target;
        l.points = std::move (pts);
        t.automation.push_back (l);
    };
    AutoTarget vol; vol.kind = AutoTarget::Kind::Volume;
    AutoTarget pan; pan.kind = AutoTarget::Kind::Pan;
    AutoTarget mute; mute.kind = AutoTarget::Kind::Mute;
    AutoTarget send; send.kind = AutoTarget::Kind::SendLevel; send.send = verb;
    AutoTarget param; param.kind = AutoTarget::Kind::DeviceParam; param.device = synth; param.param = 3; param.paramName = "Cutoff";
    lane (*p.track (keys), vol, { { 0, 0.9 }, { PPQ * 4, 0.5 }, { PPQ * 8, 0.75, 0, true } });
    lane (*p.track (keys), pan, { { 0, 0.5 }, { PPQ * 2, 0.0 } });
    lane (*p.track (keys), mute, { { 0, 0.0, 0, true }, { PPQ * 6, 1.0, 0, true } });
    lane (*p.track (keys), send, { { 0, 0.3 }, { PPQ * 4, 0.6 } });
    lane (*p.track (keys), param, { { PPQ, 0.2 }, { PPQ * 3, 0.8 } });
    lane (p.master, vol, { { 0, 0.8 }, { PPQ * 16, 0.6 } });

    // Warped audio: by markers, and by the file's own tempo alone.
    const Id vox = edit::addTrack (p, TrackKind::Track, "Vocal");
    Clip a;
    a.kind = Clip::Kind::Audio;
    a.start = PPQ * 4;
    a.length = PPQ * 4;
    a.offset = PPQ;
    a.audio.file = "Audio/vox.wav";
    a.audio.sourceLength = 3.0;
    a.audio.warp = WarpMode::Spectral;
    a.audio.markers = { { 0.0, 0 }, { 1.0, PPQ * 2 }, { 2.5, PPQ * 5 } };
    edit::addClip (p, vox, a);
    Clip b = a;
    b.start = PPQ * 12;
    b.offset = 0;
    b.audio.markers.clear();
    b.audio.warp = WarpMode::Repitch;
    b.audio.sourceBpm = 100;
    b.audio.sourceStart = 0.5;
    b.loopLength = PPQ * 2;
    b.length = PPQ * 4;
    edit::addClip (p, vox, b);

    const auto w = dawproject::write (p, "1.0");
    CHECK (w.projectXml.find ("<Points") != std::string::npos);
    CHECK (w.projectXml.find ("<Warps") != std::string::npos);
    const auto r = dawproject::read (w.projectXml, w.metadataXml);
    CHECK (r.ok);
    for (auto& s : r.leftOut) CHECK (s.find ("automation") == std::string::npos && s.find ("warping") == std::string::npos);
    const auto& q = r.project;
    const auto* k = named (q, "Keys");
    const auto* rv = named (q, "Reverb");
    CHECK (k && rv);
    if (! k || ! rv) return;
    auto find = [] (const Track& t, AutoTarget::Kind kind) -> const AutomationLane*
    {
        for (auto& l : t.automation) if (l.target.kind == kind) return &l;
        return nullptr;
    };
    auto same = [] (const AutomationLane* l, std::vector<AutoPoint> want)
    {
        if (! l || l->points.size() != want.size()) return false;
        for (size_t i = 0; i < want.size(); ++i)
            if (l->points[i].tick != want[i].tick || std::abs (l->points[i].value - want[i].value) > 1.0e-4 || l->points[i].step != want[i].step) return false;
        return true;
    };
    CHECK (same (find (*k, AutoTarget::Kind::Volume), { { 0, 0.9 }, { PPQ * 4, 0.5 }, { PPQ * 8, 0.75, 0, true } }));
    CHECK (same (find (*k, AutoTarget::Kind::Pan), { { 0, 0.5 }, { PPQ * 2, 0.0 } }));
    CHECK (same (find (*k, AutoTarget::Kind::Mute), { { 0, 0.0, 0, true }, { PPQ * 6, 1.0, 0, true } }));
    const auto* s = find (*k, AutoTarget::Kind::SendLevel);
    CHECK (same (s, { { 0, 0.3 }, { PPQ * 4, 0.6 } }));
    if (s) CHECK_EQ (s->target.send, rv->id);
    const auto* pl = find (*k, AutoTarget::Kind::DeviceParam);
    CHECK (same (pl, { { PPQ, 0.2 }, { PPQ * 3, 0.8 } }));
    if (pl && ! k->devices.empty())
    {
        CHECK_EQ (pl->target.device, k->devices[0].id);
        CHECK_EQ (pl->target.param, 3);
        CHECK_EQ (pl->target.paramName, std::string ("Cutoff"));
    }
    CHECK (same (find (q.master, AutoTarget::Kind::Volume), { { 0, 0.8 }, { PPQ * 16, 0.6 } }));

    const auto* v = named (q, "Vocal");
    CHECK (v != nullptr);
    if (! v || v->clips().size() != 2) { CHECK (false); return; }
    const auto& ca = v->clips()[0];
    CHECK_EQ (ca.audio.warp, WarpMode::Spectral);
    CHECK_EQ (ca.offset, Tick (PPQ));
    CHECK (ca.audio.markers == a.audio.markers);
    const auto& cb = v->clips()[1];
    CHECK_EQ (cb.audio.warp, WarpMode::Repitch);
    CHECK_EQ (cb.loopLength, Tick (PPQ * 2));
    // The same moment of the file at each end of the content.
    for (Tick t : { Tick (0), Tick (PPQ), Tick (PPQ * 2) })
        CHECK (std::abs (audiotools::sourceSecondsAt (cb.audio, t) - audiotools::sourceSecondsAt (b.audio, t)) < 1.0e-6);
}

TEST ("dawproject: automation curves go out as points other programs follow, and come back to Kalibre as the curves they were (0087)")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Pad");
    AutomationLane l;
    l.id = p.newId();
    l.target.kind = AutoTarget::Kind::Pan;
    l.points = { { 0, 0.0, 0.6 }, { PPQ * 4, 1.0, -0.4 }, { PPQ * 8, 0.2 } };
    p.track (t)->automation.push_back (l);
    const auto w = dawproject::write (p, "1.0");
    CHECK (! w.kalibreAutomation.empty());
    // Another program: the bend drawn as straight pieces close to it.
    auto r = dawproject::read (w.projectXml, w.metadataXml);
    const auto* pad = named (r.project, "Pad");
    CHECK (pad && ! pad->automation.empty());
    if (! pad || pad->automation.empty()) return;
    const auto& got = pad->automation.front();
    CHECK (got.points.size() > 6);
    for (Tick at : { PPQ, PPQ * 2, PPQ * 3, PPQ * 5, PPQ * 7 })
        CHECK (std::abs (edit::valueAt (got, at, 0) - edit::valueAt (l, at, 0)) < 0.02);
    // Kalibre, with its own note of them: exactly as they were.
    r = dawproject::read (w.projectXml, w.metadataXml, w.kalibreAutomation);
    pad = named (r.project, "Pad");
    CHECK (pad && ! pad->automation.empty());
    if (pad && ! pad->automation.empty()) CHECK (pad->automation.front().points == l.points);
}

TEST ("dawproject: the song's sections go as markers where each starts, beside the song's own (UAT 23 December)")
{
    Project p;
    edit::addTrack (p, TrackKind::Track, "Keys");
    p.markers.push_back ({ p.newId(), PPQ * 16, "Chorus" });
    p.sections = { { p.newId(), "Intro", 0, PPQ * 16, 0 }, { p.newId(), "Chorus", PPQ * 16, PPQ * 32, 0 }, { p.newId(), "Outro", PPQ * 32, PPQ * 48, 0 } };
    const auto w = dawproject::write (p, "1");
    std::vector<std::string> names;
    size_t at = 0;
    while ((at = w.projectXml.find ("<Marker ", at)) != std::string::npos)
    {
        const auto end = w.projectXml.find ('>', at), n = w.projectXml.find ("name=\"", at) + 6;
        names.push_back (w.projectXml.substr (n, w.projectXml.find ('"', n) - n));
        at = end;
    }
    CHECK (names == (std::vector<std::string> { "Intro", "Chorus", "Outro" }));   // Chorus once
}

//==============================================================================
// So other programs read it (0225): the nine faults the comparison with Cubase found
// (docs/uat/2026-12-24-cubase). `Strict` reads the file as Cubase 15 did, not as Kalibre does.
#include "Xml.h"

#include <cstdlib>
#include <functional>

namespace
{
struct Strict
{
    std::unique_ptr<xml::Node> root;
    explicit Strict (const std::string& text) { auto r = xml::parse (text); root = std::move (r.root); if (! root) root = std::make_unique<xml::Node>(); }

    static void each (const xml::Node& n, const std::string& name, const std::function<void (const xml::Node&)>& f)
    {
        if (n.name == name) f (n);
        for (auto& c : n.children) each (c, name, f);
    }
    const xml::Node* first (const std::string& name, const std::string& attr = {}, const std::string& value = {}) const
    {
        const xml::Node* found = nullptr;
        each (*root, name, [&] (const xml::Node& n) { if (! found && (attr.empty() || n.attr (attr) == value)) found = &n; });
        return found;
    }
    const xml::Node* track (const std::string& name) const { return first ("Track", "name", name); }
    // A track's own lanes in the arrangement.
    const xml::Node* lanes (const std::string& name) const { auto* t = track (name); return t ? first ("Lanes", "track", t->attr ("id")) : nullptr; }
    static double number (const xml::Node& n, const char* a) { return std::strtod (n.attr (a, "nan").c_str(), nullptr); }
};

// An automation line as a program that goes straight from point to point has it, whatever
// "hold" says; at a moment with two points, just before it (`after` false) or from it on.
double straight (const xml::Node& points, double at, bool after = true)
{
    std::vector<std::pair<double, double>> p;
    for (auto& e : points.children) if (e.name == "RealPoint") p.push_back ({ Strict::number (e, "time"), Strict::number (e, "value") });
    if (p.empty()) return std::nan ("");
    double was = p.front().second;
    for (size_t i = 0; i < p.size(); ++i)
    {
        if (p[i].first > at || (! after && p[i].first >= at))
        {
            if (i == 0) return p[0].second;
            const double span = p[i].first - p[i - 1].first;
            return span <= 0 ? was : p[i - 1].second + (p[i].second - p[i - 1].second) * (at - p[i - 1].first) / span;
        }
        was = p[i].second;
    }
    return was;
}

Clip audioAt (Tick start, Tick length, const std::string& file, double from = 0)
{
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.name = file;
    c.start = start;
    c.length = length;
    c.audio.file = file + ".wav";
    c.audio.sourceStart = from;
    c.audio.sourceLength = 1.0;
    return c;
}
Id notesAt (Project& p, Id track, Tick start, Tick length, std::vector<Tick> at)
{
    const Id c = edit::addMidiClip (p, track, start, length);
    for (auto t : at) { Note n; n.start = t; n.length = PPQ / 2; n.pitch = 60; n.velocity = 100; edit::addNote (p, c, n); }
    return c;
}
void addLane (Project& p, Track& t, AutoTarget::Kind kind, std::vector<AutoPoint> pts)
{
    AutomationLane l;
    l.id = p.newId();
    l.target.kind = kind;
    l.points = std::move (pts);
    t.automation.push_back (l);
}
bool says (const std::vector<std::string>& list, const std::string& word)
{
    for (auto& s : list) if (s.find (word) != std::string::npos) return true;
    return false;
}
const dawproject::Options lengths { {}, [] (const std::string&) { return 10.0; } };
} // namespace

TEST ("dawproject for others (0225): a track says whether it holds audio or notes, never both unless it does, and then it's said")
{
    Project p;
    edit::addClip (p, edit::addTrack (p, TrackKind::Track, "Vocal"), audioAt (0, PPQ * 4, "vox"));
    notesAt (p, edit::addTrack (p, TrackKind::Track, "Keys"), 0, PPQ * 4, { 0 });
    const Id bare = edit::addTrack (p, TrackKind::Track, "Synth, nothing yet");
    edit::addDevice (p, bare, PluginRef { "Kalibre", "synth", "Kalibre Synth" }, DeviceRole::Instrument);
    edit::addTrack (p, TrackKind::Track, "Nothing at all");
    edit::addTrack (p, TrackKind::Return, "Hall");
    auto w = dawproject::write (p, "1");
    const Strict x (w.projectXml);
    auto holds = [&] (const char* n) { auto* t = x.track (n); return t ? t->attr ("contentType") : std::string ("(no track)"); };
    CHECK_EQ (holds ("Vocal"), std::string ("audio"));
    CHECK_EQ (holds ("Keys"), std::string ("notes"));
    CHECK_EQ (holds ("Synth, nothing yet"), std::string ("notes"));
    CHECK_EQ (holds ("Nothing at all"), std::string ("audio"));
    CHECK_EQ (holds ("Hall"), std::string ("audio"));
    CHECK (! says (w.leftOut, "both"));
    const Id mixed = edit::addTrack (p, TrackKind::Track, "Everything");
    edit::addClip (p, mixed, audioAt (0, PPQ * 4, "loop"));
    notesAt (p, mixed, PPQ * 4, PPQ * 4, { 0 });
    w = dawproject::write (p, "1");
    CHECK (says (w.leftOut, "both") && says (w.leftOut, "Everything"));
}

TEST ("dawproject for others (0225): plug-ins go by their own ids, with their settings as preset files and their own knob numbers, and come back to Kalibre's")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
    const Id eq = edit::addDevice (p, t, PluginRef { "VST3", "/Library/Audio/Plug-Ins/VST3/Pro-Q 3.vst3", "Pro-Q 3", "FabFilter" }, DeviceRole::AudioFx);
    p.track (t)->devices.front().state = "zzz999";
    AutomationLane l;
    l.id = p.newId();
    l.target.kind = AutoTarget::Kind::DeviceParam;
    l.target.device = eq;
    l.target.param = 3;
    l.target.paramName = "Gain";
    l.points = { { 0, 0.25 }, { PPQ * 4, 0.75 } };
    p.track (t)->automation.push_back (l);
    dawproject::Options o;
    o.plugin = [] (const Device& d)
    {
        CHECK_EQ (d.plugin.name, std::string ("Pro-Q 3"));
        return dawproject::PluginForOthers { "72C4DB717A4D459AB97E51745D84B39D", "vstpreset", std::string ("VST3\0bytes", 10), { { 3, "1234567" } } };
    };
    const auto w = dawproject::write (p, "1", o);
    const Strict x (w.projectXml);
    const auto* d = x.first ("Vst3Plugin");
    CHECK (d != nullptr);
    if (! d) return;
    CHECK_EQ (d->attr ("deviceID"), std::string ("72C4DB717A4D459AB97E51745D84B39D"));
    const auto* s = d->child ("State");
    CHECK (s != nullptr);
    if (s)
    {
        CHECK (s->attr ("path").ends_with (".vstpreset"));
        CHECK_EQ (w.files.size(), size_t (1));
        if (! w.files.empty()) { CHECK_EQ (w.files[0].first, s->attr ("path")); CHECK_EQ (w.files[0].second.size(), size_t (10)); }
    }
    const auto* knob = x.first ("RealParameter");
    CHECK (knob && knob->attr ("parameterID") == "1234567");
    CHECK_EQ (w.states.size(), size_t (1));                     // Kalibre's own copy still there
    const auto r = dawproject::read (w.projectXml, w.metadataXml, w.kalibreAutomation);
    const auto* k = named (r.project, "Keys");
    CHECK (k && k->devices.size() == 1 && k->automation.size() == 1);
    if (k && k->automation.size() == 1) CHECK_EQ (k->automation[0].target.param, 3);
    if (k && k->devices.size() == 1) CHECK_EQ (r.presets.count (k->devices[0].id), size_t (1));
    CHECK (r.leftOut.empty());
}

TEST ("dawproject for others (0225): a clip that starts part of the way into its file is a clip inside a clip, warped or not, and is read back as it was")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Drums");
    edit::addClip (p, t, audioAt (0, PPQ * 4, "whole"));
    edit::addClip (p, t, audioAt (PPQ * 8, PPQ * 4, "trimmed", 0.7));
    auto c = audioAt (PPQ * 16, PPQ * 4, "warped");
    c.offset = PPQ + 480;
    c.audio.warp = WarpMode::Repitch;
    c.audio.markers = { { 0.0, 0 }, { 4.0, PPQ * 6 } };
    c.audio.fadeIn = 0.1;
    edit::addClip (p, t, c);
    const auto w = dawproject::write (p, "1", lengths);
    const Strict x (w.projectXml);
    int seen = 0;
    if (auto* l = x.lanes ("Drums"); l && l->child ("Clips"))
        for (auto& clip : l->child ("Clips")->children)
        {
            ++seen;
            const double from = std::strtod (clip.attr ("playStart", "0").c_str(), nullptr);
            const auto* inside = clip.child ("Clips");
            // Cubase plays nothing of a clip that starts further in unless its file is a clip inside it, from its beginning.
            CHECK (from == 0 || inside != nullptr);
            if (from == 0 || ! inside) continue;
            CHECK_EQ (inside->children.size(), size_t (1));
            const auto& whole = inside->children.front();
            CHECK_EQ (Strict::number (whole, "time"), 0.0);
            CHECK_EQ (whole.attr ("contentTimeUnit"), clip.attr ("contentTimeUnit"));
            CHECK (Strict::number (whole, "duration") >= from + (clip.attr ("contentTimeUnit") == "beats" ? 4.0 : 2.0));
            Strict::each (whole, "Audio", [] (const xml::Node& a) { CHECK_EQ (Strict::number (a, "duration"), 10.0); });
        }
    CHECK_EQ (seen, 3);
    const auto r = dawproject::read (w.projectXml);
    const auto* d = named (r.project, "Drums");
    CHECK (d && d->clips().size() == 3);
    if (! d || d->clips().size() != 3) return;
    CHECK_EQ (d->clips()[1].audio.sourceStart, 0.7);
    CHECK_EQ (d->clips()[1].start, Tick (PPQ * 8));
    CHECK_EQ (d->clips()[1].length, Tick (PPQ * 4));
    CHECK_EQ (d->clips()[1].name, std::string ("trimmed"));
    CHECK_EQ (d->clips()[2].offset, Tick (PPQ + 480));
    CHECK (d->clips()[2].audio.markers == c.audio.markers);
    CHECK_EQ (d->clips()[2].audio.fadeIn, 0.1);
}

TEST ("dawproject for others (0225): a song whose tempo changes has every time in seconds, and plays each note, clip, marker and point at its own moment")
{
    Project p;
    p.tempo.setTempoAt (0, 120);
    p.tempo.setTempoAt (PPQ * 8, 90);
    p.tempo.setTempoAt (PPQ * 16, 100, true);
    p.tempo.setTempoAt (PPQ * 24, 150);
    p.tempo.setMeterAt (3, 3, 4);
    p.markers.push_back ({ p.newId(), PPQ * 20, "Bridge" });
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys");
    std::vector<Tick> at;
    for (int i = 0; i < 28; ++i) at.push_back (i * PPQ + (i % 3) * 320);
    notesAt (p, keys, PPQ * 4, PPQ * 28, at);
    const Id drums = edit::addTrack (p, TrackKind::Track, "Drums");
    edit::addClip (p, drums, audioAt (PPQ * 18 + 7, PPQ * 4, "hit", 0.7));
    // Two beats, over and over, through the first change.
    const Id loops = edit::addTrack (p, TrackKind::Track, "Loop");
    const Id loop = notesAt (p, loops, PPQ * 4, PPQ * 8, { 0, PPQ });
    p.clip (loop)->loopLength = PPQ * 2;
    addLane (p, *p.track (keys), AutoTarget::Kind::Pan, { { PPQ * 4, 0.0 }, { PPQ * 20, 1.0 } });
    const auto w = dawproject::write (p, "1", lengths);
    const Strict x (w.projectXml);

    const auto* all = x.first ("Arrangement");
    CHECK (all && all->child ("Lanes"));
    if (! all || ! all->child ("Lanes")) return;
    CHECK_EQ (all->child ("Lanes")->attr ("timeUnit"), std::string ("seconds"));
    for (auto* name : { "Markers", "TempoAutomation", "TimeSignatureAutomation" })
    {
        const auto* n = all->child (name);
        CHECK (n && n->attr ("timeUnit") == "seconds");
    }
    // Cubase reads every number in seconds, whatever a clip says of its own inside.
    std::vector<double> want, got;
    for (auto a : at) want.push_back (p.tempo.secondsAt (PPQ * 4 + a));
    auto notesOf = [&] (const char* track)
    {
        std::vector<double> out;
        if (auto* l = x.lanes (track); l && l->child ("Clips"))
            for (auto& c : l->child ("Clips")->children)
            {
                const double start = Strict::number (c, "time"), length = Strict::number (c, "duration"), from = std::strtod (c.attr ("playStart", "0").c_str(), nullptr);
                CHECK (c.attr ("contentTimeUnit", "seconds") == "seconds");
                Strict::each (c, "Note", [&] (const xml::Node& n) { const double t = Strict::number (n, "time") - from; if (t > -1e-9 && t < length - 1e-9) out.push_back (start + t); });
            }
        std::sort (out.begin(), out.end());
        return out;
    };
    auto same = [] (const std::vector<double>& a, const std::vector<double>& b)
    {
        if (a.size() != b.size()) return false;
        for (size_t i = 0; i < a.size(); ++i) if (std::abs (a[i] - b[i]) > 1.0e-6) return false;
        return true;
    };
    CHECK (same (notesOf ("Keys"), want));
    want.clear();
    for (int i = 0; i < 8; ++i) want.push_back (p.tempo.secondsAt (PPQ * 4 + PPQ * i));
    CHECK (same (notesOf ("Loop"), want));
    if (auto* l = x.lanes ("Drums"); l && l->child ("Clips")) CHECK (std::abs (Strict::number (l->child ("Clips")->children.front(), "time") - p.tempo.secondsAt (PPQ * 18 + 7)) < 1.0e-9);
    if (auto* m = x.first ("Marker")) CHECK (std::abs (Strict::number (*m, "time") - p.tempo.secondsAt (PPQ * 20)) < 1.0e-9);
    // The line goes on as Kalibre's does, though it's straight in beats and the tempo changes under it.
    const auto* line = x.lanes ("Keys") ? x.lanes ("Keys")->child ("Points") : nullptr;
    CHECK (line != nullptr);
    if (line)
        for (Tick t = PPQ * 4; t <= PPQ * 20; t += 240)
            CHECK (std::abs (straight (*line, p.tempo.secondsAt (t)) - (double) (t - PPQ * 4) / (PPQ * 16)) < 0.002);

    // Read back, from what every program gets: the same song to the tick.
    auto same2 = [&] (const dawproject::Read& r, bool loopKept)
    {
        CHECK (r.ok);
        const auto& q = r.project;
        CHECK_EQ (q.tempo.tempos().size(), size_t (4));
        for (size_t i = 0; i < std::min<size_t> (4, q.tempo.tempos().size()); ++i)
        {
            CHECK_EQ (q.tempo.tempos()[i].tick, p.tempo.tempos()[i].tick);
            CHECK_EQ (q.tempo.tempos()[i].bpm, p.tempo.tempos()[i].bpm);
            CHECK_EQ (q.tempo.tempos()[i].rampToNext, p.tempo.tempos()[i].rampToNext);
        }
        CHECK_EQ (q.tempo.meters().size(), size_t (2));
        CHECK_EQ (q.tempo.meterAtBar (3).numerator, 3);
        CHECK ((q.markers.size() == 1 && q.markers[0].tick == PPQ * 20));
        const auto* k = named (q, "Keys");
        CHECK (k && k->clips().size() == 1);
        if (k && k->clips().size() == 1)
        {
            CHECK_EQ (k->clips()[0].start, Tick (PPQ * 4));
            CHECK_EQ (k->clips()[0].length, Tick (PPQ * 28));
            CHECK_EQ (k->clips()[0].midi.notes.size(), at.size());
            for (size_t i = 0; i < std::min (at.size(), k->clips()[0].midi.notes.size()); ++i)
            {
                CHECK_EQ (k->clips()[0].midi.notes[i].start, at[i]);
                CHECK_EQ (k->clips()[0].midi.notes[i].length, Tick (PPQ / 2));
            }
        }
        const auto* d = named (q, "Drums");
        CHECK (d && d->clips().size() == 1);
        if (d && d->clips().size() == 1) { CHECK_EQ (d->clips()[0].start, Tick (PPQ * 18 + 7)); CHECK_EQ (d->clips()[0].audio.sourceStart, 0.7); }
        const auto* lp = named (q, "Loop");
        if (loopKept) { CHECK (lp && lp->clips().size() == 1 && lp->clips()[0].loopLength == PPQ * 2); }
    };
    same2 (dawproject::read (w.projectXml), false);
    CHECK (! w.kalibreXml.empty());
    same2 (dawproject::read (w.kalibreXml, w.metadataXml, w.kalibreAutomation), true);
    // One tempo: in beats, as before, and no second copy.
    Project one;
    notesAt (one, edit::addTrack (one, TrackKind::Track, "Keys"), 0, PPQ * 4, { 0 });
    const auto v = dawproject::write (one, "1");
    CHECK (v.projectXml.find ("<Lanes timeUnit=\"beats\"") != std::string::npos);
    CHECK (v.kalibreXml.empty());
}

TEST ("dawproject for others (0225): Cubase's own way of writing it is read: a clip's notes, a trimmed and a warped clip, markers and the tempo in seconds")
{
    const std::string xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<Project version="1.0"><Application name="Cubase" version="15.0.40"/>
<Transport><Tempo unit="bpm" value="100"/><TimeSignature numerator="4" denominator="4"/></Transport>
<Structure><Track contentType="notes" loaded="true" id="id1" name="Keys"><Channel role="regular" id="id2"/></Track><Track contentType="audio" loaded="true" id="id3" name="Drums"><Channel role="regular" id="id4"/></Track></Structure>
<Arrangement><Lanes timeUnit="seconds">
<Lanes track="id1"><Clips><Clip time="4.7999999" duration="4.8" playStart="0.6" name="riff" enable="false"><Notes><Note time="0.6" duration="0.3" channel="0" key="60" vel="0.8"/><Note time="1.8000000298" duration="0.6" channel="0" key="62" vel="0.8"/></Notes></Clip></Clips></Lanes>
<Lanes track="id3"><Clips>
<Clip time="0" duration="2.4" playStart="0.75" fadeTimeUnit="seconds" name="trimmed"><Clips><Clip contentTimeUnit="seconds" time="0" duration="8"><Audio sampleRate="48000" channels="1" duration="8"><File path="audio/a.wav" external="false"/></Audio></Clip></Clips></Clip>
<Clip time="4.8" duration="2.4" playStart="0.6" fadeTimeUnit="seconds" name="warped"><Clips><Clip contentTimeUnit="seconds" time="0" duration="4"><Warps contentTimeUnit="seconds" timeUnit="seconds"><Audio sampleRate="48000" channels="1" duration="4"><File path="audio/a.wav" external="false"/></Audio><Warp time="0" contentTime="0"/><Warp time="4.8" contentTime="4"/></Warps></Clip></Clips></Clip>
</Clips></Lanes></Lanes><Markers timeUnit="seconds"><Marker time="9.6" name="Verse"/></Markers></Arrangement></Project>)";
    const auto r = dawproject::read (xml);
    CHECK (r.ok);
    const auto* k = named (r.project, "Keys");
    const auto* d = named (r.project, "Drums");
    CHECK (k && d && k->clips().size() == 1 && d->clips().size() == 2);
    if (! k || ! d || k->clips().size() != 1 || d->clips().size() != 2) return;
    const auto& riff = k->clips()[0];
    CHECK_EQ (riff.start, Tick (PPQ * 8));
    CHECK_EQ (riff.length, Tick (PPQ * 8));
    CHECK_EQ (riff.offset, Tick (PPQ));
    CHECK (riff.muted);
    CHECK ((riff.midi.notes.size() == 2 && riff.midi.notes[0].start == PPQ && riff.midi.notes[1].start == PPQ * 3 && riff.midi.notes[1].length == PPQ));
    CHECK_EQ (d->clips()[0].audio.sourceStart, 0.75);
    CHECK_EQ (d->clips()[0].length, Tick (PPQ * 4));
    CHECK_EQ (d->clips()[1].offset, Tick (PPQ));
    CHECK ((d->clips()[1].audio.markers == std::vector<WarpMarker> { { 0.0, 0 }, { 4.0, PPQ * 8 } }));
    CHECK ((r.project.markers.size() == 1 && r.project.markers[0].tick == PPQ * 16));
}

TEST ("dawproject for others (0225): every note's strength and every controller arrives whole, even where the fraction's cut off")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
    const Id c = edit::addMidiClip (p, t, 0, PPQ * 128);
    for (int v = 1; v < 128; ++v) { Note n; n.start = PPQ * (v - 1); n.length = PPQ / 2; n.pitch = 60; n.velocity = v; edit::addNote (p, c, n); }
    for (int v = 0; v < 128; ++v) p.clip (c)->midi.events.push_back ({ PPQ * v, EventType::Controller, 0, 1, v });
    const Strict x (dawproject::write (p, "1").projectXml);
    int wrong = 0, v = 0;
    Strict::each (*x.root, "Note", [&] (const xml::Node& n) { ++v; wrong += (int) (Strict::number (n, "vel") * 127.0) != v; });
    CHECK_EQ (v, 127);
    CHECK_EQ (wrong, 0);
    v = -1;
    Strict::each (*x.root, "RealPoint", [&] (const xml::Node& n) { ++v; wrong += (int) (Strict::number (n, "value") * 127.0) != v; });
    CHECK_EQ (v, 127);
    CHECK_EQ (wrong, 0);
}

TEST ("dawproject for others (0225): steps stay steps and dB lines keep their shape in a program that only draws straight from point to point, and come back as they were")
{
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
    auto db = [] (double v) { return (v + 60.0) / 66.0; };
    addLane (p, *p.track (t), AutoTarget::Kind::Volume, { { 0, db (0) }, { PPQ * 2, db (-20) }, { PPQ * 4, db (0), 0, true }, { PPQ * 6, db (-12), 0, true }, { PPQ * 8, db (-6), 0.5 }, { PPQ * 12, db (3) } });
    addLane (p, *p.track (t), AutoTarget::Kind::Pan, { { 0, 0.5, 0, true }, { PPQ * 4, 1.0, 0, true }, { PPQ * 8, 0.0 } });
    const auto w = dawproject::write (p, "1");
    const Strict x (w.projectXml);
    std::vector<const xml::Node*> drawn;
    if (auto* l = x.lanes ("Keys")) drawn = l->all ("Points");
    CHECK_EQ (drawn.size(), size_t (2));
    if (drawn.size() != 2) return;
    const auto& lanes = p.track (t)->automation;
    double worst = 0, worstPan = 0;
    for (Tick at = 0; at <= PPQ * 12; at += 30)
        for (bool after : { false, true })
        {
            const double beat = (double) at / PPQ, just = (double) at - (after ? 0.0 : 0.001);
            if (at == 0 && ! after) continue;
            const double want = edit::valueAtTicks (lanes[0], just, 0) * 66.0 - 60.0;
            worst = std::max (worst, std::abs (20.0 * std::log10 (straight (*drawn[0], beat, after)) - want));
            if (at <= PPQ * 8) worstPan = std::max (worstPan, std::abs (straight (*drawn[1], beat, after) - edit::valueAtTicks (lanes[1], just, 0)));
        }
    CHECK (worst < 0.02);        // dB
    CHECK (worstPan < 0.001);
    // Kalibre has them as they were, bend and all.
    const auto r = dawproject::read (w.projectXml, w.metadataXml, w.kalibreAutomation);
    const auto* k = named (r.project, "Keys");
    CHECK (k && k->automation.size() == 2);
    if (k && k->automation.size() == 2) for (int i = 0; i < 2; ++i) CHECK (k->automation[(size_t) i].points == lanes[(size_t) i].points);
}

TEST ("dawproject for others (0225): the master is no track of its own, and its volume, plug-ins and automation still come back")
{
    Project p;
    edit::addTrack (p, TrackKind::Track, "Keys");
    p.master.volumeDb = -3.0;
    p.master.devices.push_back ({});
    p.master.devices.front().id = p.newId();
    p.master.devices.front().plugin = PluginRef { "VST3", "/x/Limiter.vst3", "Limiter", "Maker" };
    addLane (p, p.master, AutoTarget::Kind::Volume, { { 0, 0.8 }, { PPQ * 16, 0.6 } });
    const auto w = dawproject::write (p, "1");
    const Strict x (w.projectXml);
    int tracks = 0;
    Strict::each (*x.root, "Track", [&] (const xml::Node&) { ++tracks; });
    CHECK_EQ (tracks, 1);
    const auto* m = x.first ("Channel", "role", "master");
    CHECK (m != nullptr);
    // Every track that plays into it says so by its name.
    if (m) CHECK_EQ (x.first ("Channel", "role", "regular")->attr ("destination"), m->attr ("id"));
    const auto r = dawproject::read (w.projectXml, w.metadataXml, w.kalibreAutomation);
    CHECK (std::abs (r.project.master.volumeDb + 3.0) < 1.0e-9);
    CHECK_EQ (r.project.master.devices.size(), size_t (1));
    CHECK ((r.project.master.automation.size() == 1 && r.project.master.automation[0].points.size() == 2));
    CHECK (r.leftOut.empty());
}

TEST ("dawproject for others (0225): Track Delay moves the clips, a reversed, louder or upside-down clip has its audio changed, and the rest that can't go is said")
{
    Project p;
    const Id late = edit::addTrack (p, TrackKind::Track, "Late"), early = edit::addTrack (p, TrackKind::Track, "Early");
    p.track (late)->delayMs = 10.0;
    p.track (early)->delayMs = -20.0;
    edit::addClip (p, late, audioAt (PPQ * 4, PPQ * 4, "a"));
    edit::addClip (p, early, audioAt (0, PPQ * 4, "a"));
    edit::addClip (p, early, audioAt (PPQ * 8, PPQ * 4, "a"));
    const Id fx = edit::addTrack (p, TrackKind::Track, "Turned");
    auto back = audioAt (0, PPQ * 4, "a", 0.5);
    back.audio.reversed = true;
    edit::addClip (p, fx, back);
    auto loud = audioAt (PPQ * 4, PPQ * 4, "a");
    loud.audio.gainDb = -6.0;
    loud.audio.inverted = true;
    edit::addClip (p, fx, loud);
    auto quiet = audioAt (PPQ * 8, PPQ * 4, "a");
    quiet.muted = true;
    edit::addClip (p, fx, quiet);
    auto w = dawproject::write (p, "1", lengths);
    const Strict x (w.projectXml);
    auto clips = [&] (const char* n) -> std::vector<const xml::Node*> { auto* l = x.lanes (n); return l && l->child ("Clips") ? l->child ("Clips")->all ("Clip") : std::vector<const xml::Node*>{}; };
    const auto a = clips ("Late"), b = clips ("Early"), c = clips ("Turned");
    CHECK ((a.size() == 1 && b.size() == 2 && c.size() == 3));
    if (a.size() != 1 || b.size() != 2 || c.size() != 3) return;
    const double beat = 0.5;   // seconds, at 120
    CHECK (std::abs (Strict::number (*a[0], "time") * beat - 2.010) < 1.0e-9);
    CHECK (std::abs (Strict::number (*b[1], "time") * beat - 3.980) < 1.0e-9);
    // One that would begin before the song does begins with it, that much further into its file.
    CHECK_EQ (Strict::number (*b[0], "time"), 0.0);
    CHECK (std::abs (Strict::number (*b[0], "playStart") - 0.020) < 1.0e-9);
    CHECK (std::abs (Strict::number (*b[0], "duration") * beat - 1.980) < 1.0e-9);
    auto fileOf = [] (const xml::Node& n) { std::string f; Strict::each (n, "File", [&] (const xml::Node& x) { f = x.attr ("path"); }); return f; };
    const auto plain = fileOf (*a[0]), turned = fileOf (*c[0]), louder = fileOf (*c[1]);
    CHECK_EQ (w.changed.count (plain), size_t (0));
    CHECK ((w.changed.count (turned) == 1 && w.changed[turned].reversed && w.changed[turned].gain == 1.0));
    CHECK ((w.changed.count (louder) == 1 && ! w.changed[louder].reversed && std::abs (w.changed[louder].gain + 0.501187) < 1.0e-5));
    CHECK (plain != turned && turned != louder);
    CHECK_EQ (w.audio.size(), size_t (3));
    CHECK_EQ (Strict::number (*c[0], "playStart"), 0.5);       // counted from the end already, as Kalibre does
    CHECK_EQ (c[2]->attr ("enable"), std::string ("false"));
    CHECK (w.leftOut.empty());
    // Kalibre gets its delays back as delays.
    const auto r = dawproject::read (w.kalibreXml, w.metadataXml, w.kalibreAutomation);
    CHECK (r.ok);
    if (auto* l = named (r.project, "Late")) { CHECK_EQ (l->delayMs, 10.0); CHECK ((l->clips().size() == 1 && l->clips()[0].start == PPQ * 4)); } else CHECK (false);

    p.track (late)->phaseInvert = true;
    p.track (early)->mono = true;
    auto up = audioAt (PPQ * 20, PPQ * 4, "a");
    up.audio.transpose = 3;
    edit::addClip (p, fx, up);
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys");
    p.clip (notesAt (p, keys, 0, PPQ * 4, { 0 }))->midi.events.push_back ({ 0, EventType::PitchBend, 0, 0, 9000 });
    w = dawproject::write (p, "1", lengths);
    CHECK (says (w.leftOut, "Polarity") && says (w.leftOut, "Late"));
    CHECK (says (w.leftOut, "Mono") && says (w.leftOut, "Early"));
    CHECK (says (w.leftOut, "ranspos") && says (w.leftOut, "Turned"));
    CHECK (says (w.leftOut, "itch bend") && says (w.leftOut, "Keys"));
}

// What the second look in Cubase found: it reads no loops, takes a warped clip's length for its
// whole file's, and leaves out the master however it's written. `spelledOut` is the app's export.
namespace
{
const dawproject::Options spelled { {}, [] (const std::string&) { return 10.0; }, true };

// The moment of its file a clip plays, `into` seconds (or beats) after its beginning, as Cubase
// has it: the clip inside runs from the file's beginning to its end, straight, whatever a Warp
// between them says.
double fileMoment (const xml::Node& clip, double into)
{
    const auto* in = clip.child ("Clips");
    const auto* whole = in ? in->child ("Clip") : nullptr;
    const auto* warps = whole ? whole->child ("Warps") : nullptr;
    if (! warps) return std::nan ("");
    const double t = into + std::strtod (clip.attr ("playStart", "0").c_str(), nullptr);
    std::vector<std::pair<double, double>> w;
    for (auto& e : warps->children) if (e.name == "Warp") w.push_back ({ Strict::number (e, "time"), Strict::number (e, "contentTime") });
    if (w.size() != 2 || w.front() != std::pair { 0.0, 0.0 } || std::abs (w.back().second - 10.0) > 1.0e-9
        || std::abs (w.back().first - Strict::number (*whole, "duration")) > 1.0e-9) return std::nan ("");
    return 10.0 * t / w.back().first;
}
// The same at a moment of the song, in whichever clip of a track plays then; how many clips there are.
double fileMomentAt (const Strict& x, const char* track, double when, size_t* clips = nullptr)
{
    const auto* l = x.lanes (track);
    if (! l || ! l->child ("Clips")) return std::nan ("");
    const auto all = l->child ("Clips")->all ("Clip");
    if (clips) *clips = all.size();
    for (auto* c : all)
        if (const double t = when - Strict::number (*c, "time"); t > -1.0e-9 && t < Strict::number (*c, "duration") - 1.0e-9) return fileMoment (*c, t);
    return std::nan ("");
}
} // namespace

TEST ("dawproject for others (0225): spelled out, a loop is a clip each time round, and Kalibre's own copy keeps it one")
{
    Project p;
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys"), drums = edit::addTrack (p, TrackKind::Track, "Drums");
    const Id loop = notesAt (p, keys, PPQ * 4, PPQ * 5, { 0, PPQ });
    p.clip (loop)->loopLength = PPQ * 2;
    p.clip (loop)->offset = PPQ;
    auto c = audioAt (PPQ * 8, PPQ * 4, "beat");
    c.audio.warp = WarpMode::Repitch;
    c.audio.markers = { { 1.0, 0 }, { 2.0, PPQ * 2 } };
    c.loopLength = PPQ * 2;
    edit::addClip (p, drums, c);
    const auto w = dawproject::write (p, "1", spelled);
    CHECK (w.projectXml.find ("loopStart") == std::string::npos);
    const Strict x (w.projectXml);
    std::vector<double> starts, notes;
    if (auto* l = x.lanes ("Keys"); l && l->child ("Clips"))
        for (auto* k : l->child ("Clips")->all ("Clip"))
        {
            const double start = Strict::number (*k, "time"), from = std::strtod (k->attr ("playStart", "0").c_str(), nullptr);
            starts.push_back (start);
            Strict::each (*k, "Note", [&] (const xml::Node& n) { const double t = Strict::number (n, "time") - from; if (t > -1e-9 && t < Strict::number (*k, "duration") - 1e-9) notes.push_back (start + t); });
        }
    CHECK ((starts == std::vector<double> { 4, 5, 7 }));
    CHECK ((notes == std::vector<double> { 4, 5, 6, 7, 8 }));
    const auto beats = x.lanes ("Drums") && x.lanes ("Drums")->child ("Clips") ? x.lanes ("Drums")->child ("Clips")->all ("Clip") : std::vector<const xml::Node*>{};
    CHECK_EQ (beats.size(), size_t (2));
    for (auto* b : beats) { CHECK (std::abs (fileMoment (*b, 0) - 1.0) < 1.0e-9); CHECK (std::abs (fileMoment (*b, 1.0) - 1.5) < 1.0e-9); }
    CHECK (! w.kalibreXml.empty());
    const auto r = dawproject::read (w.kalibreXml, w.metadataXml, w.kalibreAutomation);
    CHECK_EQ (named (r.project, "Keys")->clips().size(), size_t (1));
    CHECK_EQ (named (r.project, "Keys")->clips()[0].loopLength, Tick (PPQ * 2));
    CHECK_EQ (named (r.project, "Drums")->clips()[0].loopLength, Tick (PPQ * 2));
    CHECK (named (r.project, "Drums")->clips()[0].audio.markers == c.audio.markers);
}

TEST ("dawproject for others (0225): spelled out, a warped clip is a clip from bend to bend, its file warped from its beginning to its end, each moment where it was")
{
    for (const bool changing : { false, true })
    {
        Project p;
        if (changing) p.tempo.setTempoAt (PPQ * 6, 90);
        const Id t = edit::addTrack (p, TrackKind::Track, "Drums");
        auto c = audioAt (PPQ * 4, PPQ * 4, "bent");
        const auto bent = std::vector<WarpMarker> { { 2.0, 0 }, { 3.0, PPQ * 2 }, { 3.75, PPQ * 3 }, { 5.5, PPQ * 6 } };
        c.offset = PPQ;
        c.audio.warp = WarpMode::Repitch;
        c.audio.markers = bent;
        c.audio.fadeIn = 0.1;
        c.audio.fadeOut = 0.2;
        edit::addClip (p, t, c);
        const auto w = dawproject::write (p, "1", spelled);
        const Strict x (w.projectXml);
        auto when = [&] (Tick n) { return changing ? p.tempo.secondsAt (PPQ * 4 + n) : 4.0 + (double) n / PPQ; };
        size_t clips = 0;
        for (auto& [n, moment] : std::vector<std::pair<Tick, double>> { { 0, 2.5 }, { PPQ / 2, 2.75 }, { PPQ, 3.0 }, { PPQ * 3 / 2, 3.375 }, { PPQ * 2, 3.75 }, { PPQ * 7 / 2, 4.625 } })
            CHECK (std::abs (fileMomentAt (x, "Drums", when (n), &clips) - moment) < 1.0e-6);
        CHECK_EQ (clips, size_t (3));                                 // cut at beats 1 and 2; the tempo turns at 2 as well
        // Faded in and out once, at its own ends.
        if (const auto* l = x.lanes ("Drums"); l && l->child ("Clips"))
        {
            const auto all = l->child ("Clips")->all ("Clip");
            for (size_t i = 0; i < all.size(); ++i)
            {
                CHECK_EQ (Strict::number (*all[i], "fadeInTime"), i == 0 ? 0.1 : 0.0);
                CHECK_EQ (Strict::number (*all[i], "fadeOutTime"), i + 1 == all.size() ? 0.2 : 0.0);
            }
        }
        // One that goes on past its file's end is warped to that end and no further.
        Project over;
        c.audio.markers = { { 8.0, 0 }, { 12.0, PPQ * 8 } };
        edit::addClip (over, edit::addTrack (over, TrackKind::Track, "Drums"), c);
        const Strict y (dawproject::write (over, "1", spelled).projectXml);
        if (const auto* past = y.lanes ("Drums"); past && past->child ("Clips"))
        {
            CHECK (std::abs (fileMoment (*past->child ("Clips")->child ("Clip"), 0) - 8.5) < 1.0e-6);
            CHECK (std::abs (fileMoment (*past->child ("Clips")->child ("Clip"), 3) - 10.0) < 1.0e-6);
        }
        const auto r = dawproject::read (w.kalibreXml, w.metadataXml, w.kalibreAutomation);
        CHECK (r.ok && named (r.project, "Drums") && named (r.project, "Drums")->clips()[0].audio.markers == bent);
    }
}

TEST ("dawproject for others (0225): spelled out, a master with anything on it is a group every track plays into, and Kalibre's own copy keeps it the master")
{
    Project p;
    const Id folder = edit::addTrack (p, TrackKind::Folder, "Band"), keys = edit::addTrack (p, TrackKind::Track, "Keys");
    edit::addTrack (p, TrackKind::Return, "Hall");
    p.track (keys)->parent = folder;
    p.track (keys)->volumeDb = -1.0;
    const auto still = dawproject::write (p, "1", spelled);
    CHECK (still.kalibreXml.empty());                                 // nothing on it: the master as it is
    CHECK (Strict (still.projectXml).track ("Master") == nullptr);

    p.track (folder)->devices.push_back ({});
    p.track (folder)->devices.front().id = p.newId();
    p.track (folder)->devices.front().plugin = PluginRef { "VST3", "/x/Limiter.vst3", "Limiter", "Maker" };
    p.track (folder)->devices.front().state = "band";
    p.master.volumeDb = -6.0;
    p.master.devices.push_back ({});
    p.master.devices.front().id = p.newId();
    p.master.devices.front().plugin = PluginRef { "VST3", "/x/Limiter.vst3", "Limiter", "Maker" };
    p.master.devices.front().state = "abc";
    addLane (p, p.master, AutoTarget::Kind::Volume, { { 0, 0.8 }, { PPQ * 16, 0.6 } });
    const auto w = dawproject::write (p, "1", spelled);
    const Strict x (w.projectXml);
    const auto* group = x.track ("Master");
    CHECK (group && group->child ("Channel"));
    if (! group || ! group->child ("Channel")) return;
    const auto& ch = *group->child ("Channel");
    CHECK_EQ (group->attr ("contentType"), std::string ("tracks"));
    CHECK_EQ (group->all ("Track").size(), size_t (2));               // the folder and the return, in it
    // As Cubase writes a folder of its own, with its fader and its lines. It takes no plug-ins from
    // there: they're on a group of their own, as it writes those, which plays into the folder.
    CHECK_EQ (ch.attr ("role"), std::string ("master"));
    CHECK_EQ (x.track ("Band")->child ("Channel")->attr ("role"), std::string ("master"));
    CHECK (std::abs (Strict::number (*ch.child ("Volume"), "value") - 0.501187) < 1.0e-5);
    CHECK (ch.child ("Devices") == nullptr);
    const auto bare = x.first ("Structure")->all ("Channel");
    CHECK_EQ (bare.size(), size_t (3));                               // the master's plug-ins, Band's, the real master
    if (bare.size() != 3) return;
    for (int i : { 0, 1 })
    {
        CHECK_EQ (bare[(size_t) i]->attr ("role"), std::string ("submix"));
        CHECK_EQ (bare[(size_t) i]->attr ("name"), std::string (i == 0 ? "Master Plug-ins" : "Band Plug-ins"));
        CHECK (bare[(size_t) i]->child ("Devices") && bare[(size_t) i]->child ("Devices")->children.size() == 1);
        CHECK_EQ (Strict::number (*bare[(size_t) i]->child ("Volume"), "value"), 1.0);
    }
    const auto& band = *x.track ("Band")->child ("Channel");
    CHECK_EQ (bare[1]->attr ("destination"), band.attr ("id"));
    CHECK_EQ (bare[0]->attr ("destination"), ch.attr ("id"));
    CHECK_EQ (x.track ("Keys")->child ("Channel")->attr ("destination"), bare[1]->attr ("id"));
    CHECK_EQ (band.attr ("destination"), bare[0]->attr ("id"));
    CHECK_EQ (x.track ("Hall")->child ("Channel")->attr ("destination"), bare[0]->attr ("id"));
    // The real master after it, with nothing on it: heard once.
    const auto* m = bare[2];
    {
        CHECK_EQ (m->attr ("role"), std::string ("master"));
        CHECK_EQ (ch.attr ("destination"), m->attr ("id"));
        CHECK (m->child ("Devices") == nullptr);
        CHECK_EQ (Strict::number (*m->child ("Volume"), "value"), 1.0);
    }
    const auto* lane = x.lanes ("Master");
    CHECK (lane && lane->child ("Points") && lane->child ("Points")->child ("Target")->attr ("parameter") == ch.child ("Volume")->attr ("id"));

    const auto r = dawproject::read (w.kalibreXml, w.metadataXml, w.kalibreAutomation);
    CHECK (r.ok && r.leftOut.empty());
    CHECK_EQ (r.project.tracks.size(), size_t (3));
    CHECK (std::abs (r.project.master.volumeDb + 6.0) < 1.0e-9);
    CHECK ((r.project.master.automation.size() == 1 && r.project.master.automation[0].points.size() == 2));
    CHECK_EQ (r.project.master.devices.size(), size_t (1));
    CHECK_EQ (named (r.project, "Band")->devices.size(), size_t (1));
    // Their settings are the files of the same names in both.
    CHECK_EQ (w.states.size(), size_t (2));
    for (auto& [path, state] : w.states)
        CHECK_EQ (r.kalibreStates.at (state == "band" ? named (r.project, "Band")->devices[0].id : r.project.master.devices[0].id), path);
    // A knob's line on one of those plug-ins, Cubase doesn't take.
    CHECK (w.leftOut.empty());
    addLane (p, p.master, AutoTarget::Kind::DeviceParam, { { 0, 0.5 } });
    p.master.automation.back().target.device = p.master.devices[0].id;
    p.master.automation.back().target.param = 1;
    CHECK (says (dawproject::write (p, "1", spelled).leftOut, "automated knobs on folders and the master"));
}

TEST ("dawproject for others (0225): a folder written as Cubase writes one, its channel a \"master\", is read as a folder")
{
    const auto r = dawproject::read (R"(<Project version="1.0"><Structure>
      <Track contentType="tracks" id="f" name="Band"><Channel role="master" audioChannels="2" id="fc" destination="m"><Volume value="0.5" unit="linear" id="fv"/></Channel>
        <Track contentType="audio" id="t" name="Drums"><Channel role="regular" audioChannels="2" id="tc" destination="fc"/></Track></Track>
      <Channel role="master" audioChannels="2" id="m" name="Stereo Out"><Volume value="1" unit="linear" id="mv"/></Channel>
      </Structure><Arrangement><Lanes timeUnit="beats"/></Arrangement></Project>)");
    CHECK (r.ok);
    const auto *band = named (r.project, "Band"), *drums = named (r.project, "Drums");
    CHECK (band && drums);
    if (! band || ! drums) return;
    CHECK_EQ (band->kind, TrackKind::Folder);
    CHECK (std::abs (band->volumeDb + 6.0206) < 0.001);
    CHECK_EQ (drums->parent, band->id);
    CHECK_EQ (r.project.master.volumeDb, 0.0);
    // Its group tracks are channels no track goes with: what plays into one is kept, the group said to be left out.
    CHECK (r.leftOut.empty());
    const auto g = dawproject::read (R"(<Project version="1.0"><Structure>
      <Track contentType="audio" id="t" name="Drums"><Channel role="regular" audioChannels="2" id="tc" destination="g"/></Track>
      <Channel role="submix" audioChannels="2" id="g" name="Bus" destination="m"><Volume value="0.5" unit="linear" id="gv"/></Channel>
      <Channel role="master" audioChannels="2" id="m" name="Stereo Out"/></Structure><Arrangement><Lanes timeUnit="beats"/></Arrangement></Project>)");
    CHECK ((g.ok && named (g.project, "Drums") && says (g.leftOut, "groups")));
}

// What Bitwig 6 made of it (docs/uat/2026-12-24-bitwig): it has every time in beats, goes straight from
// tempo to tempo whatever "hold" says, and keeps every song's presets in one folder, by name.
namespace
{
const dawproject::Options forBitwig { {}, [] (const std::string&) { return 10.0; }, false, dawproject::Program::others };

Project turning()
{
    Project p;
    p.tempo.setTempoAt (0, 120);
    p.tempo.setTempoAt (PPQ * 8, 90);
    p.tempo.setTempoAt (PPQ * 16, 100, true);
    p.tempo.setTempoAt (PPQ * 24, 150);
    return p;
}
double beat (Tick t) { return (double) t / PPQ; }
// Where a beat is in seconds, by the song's own tempo.
double secondsAt (const Project& p, double b)
{
    const Tick t = (Tick) std::floor (b * PPQ);
    return p.tempo.secondsAt (t) + (b * PPQ - (double) t) * (p.tempo.secondsAt (t + 1) - p.tempo.secondsAt (t));
}
// The moment of its file a clip begins at, as Bitwig plays it (tried there every way). The outer clip's
// `playStart` it takes for seconds whatever its unit, and makes beats of them at the song's first tempo;
// the clip inside's is seconds of the file.
double heardAt (const Project& p, const xml::Node& clip)
{
    auto into = [] (const xml::Node& n) { return std::strtod (n.attr ("playStart", "0").c_str(), nullptr); };
    const double start = Strict::number (clip, "time"), beats = into (clip) * p.tempo.tempos().front().bpm / 60.0;
    const auto* in = clip.child ("Clips") ? clip.child ("Clips")->child ("Clip") : nullptr;
    return secondsAt (p, start) - secondsAt (p, start - beats) + (in ? into (*in) : 0.0);
}
bool sameTempo (const Project& a, const Project& b)
{
    const auto &x = a.tempo.tempos(), &y = b.tempo.tempos();
    if (x.size() != y.size()) return false;
    for (size_t i = 0; i < x.size(); ++i) if (x[i].tick != y[i].tick || std::abs (x[i].bpm - y[i].bpm) > 1.0e-9 || x[i].rampToNext != y[i].rampToNext) return false;
    return true;
}
} // namespace

TEST ("dawproject for others (0227): a plug-in's preset has a name of its own, never another song's, or another setting's")
{
    // Every song's first plug-in, set as `state` says.
    auto song = [] (const std::string& state, bool onMaster)
    {
        Project p;
        const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
        edit::addDevice (p, onMaster ? p.master.id : t, PluginRef { "VST3", "/x/Pro-Q 3.vst3", "Pro-Q 3", "FabFilter" }, DeviceRole::AudioFx);
        (onMaster ? p.master : *p.track (t)).devices.front().state = state;
        return p;
    };
    for (const auto program : { dawproject::Program::cubase, dawproject::Program::others })
        for (const bool onMaster : { false, true })
        {
            dawproject::Options o;
            o.program = program;
            o.plugin = [] (const Device& d) { return dawproject::PluginForOthers { "72C4DB717A4D459AB97E51745D84B39D", "vstpreset", "VST3" + d.state.str(), {} }; };
            auto nameIn = [&o] (const Project& p)
            {
                const auto w = dawproject::write (p, "1", o);
                CHECK_EQ (w.files.size(), size_t (1));
                const auto name = w.files.empty() ? std::string() : w.files[0].first;
                CHECK (name.starts_with ("plugins/") && name.ends_with (".vstpreset"));
                CHECK (w.projectXml.find ("\"" + name + "\"") != std::string::npos);
                if (! w.kalibreXml.empty()) CHECK (w.kalibreXml.find ("\"" + name + "\"") != std::string::npos);
                return name;
            };
            const auto a = nameIn (song ("warm", onMaster)), b = nameIn (song ("bright", onMaster));
            CHECK (a != b);
            CHECK_EQ (a, nameIn (song ("warm", onMaster)));   // the same settings, the same name
        }
    // Two set alike in one song: two files, as a zip can't have two of one name.
    auto p = song ("warm", false);
    const Id second = edit::addTrack (p, TrackKind::Track, "Pad");
    edit::addDevice (p, second, PluginRef { "VST3", "/x/Pro-Q 3.vst3", "Pro-Q 3", "FabFilter" }, DeviceRole::AudioFx);
    p.track (second)->devices.front().state = "warm";
    dawproject::Options o;
    o.plugin = [] (const Device& d) { return dawproject::PluginForOthers { "72C4DB717A4D459AB97E51745D84B39D", "vstpreset", "VST3" + d.state.str(), {} }; };
    const auto w = dawproject::write (p, "1", o);
    CHECK_EQ (w.files.size(), size_t (2));
    if (w.files.size() == 2) CHECK (w.files[0].first != w.files[1].first);
}

TEST ("dawproject for others (0227): for programs but Cubase, a song whose tempo and time signature change has every time in beats, each note, clip, marker and point at its own")
{
    auto p = turning();
    p.tempo.setMeterAt (3, 3, 4);
    p.markers.push_back ({ p.newId(), PPQ * 20, "Bridge" });
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys");
    std::vector<Tick> at;
    for (int i = 0; i < 28; ++i) at.push_back (i * PPQ + (i % 3) * 320);
    notesAt (p, keys, PPQ * 4, PPQ * 28, at);
    addLane (p, *p.track (keys), AutoTarget::Kind::Pan, { { PPQ * 4, 0.0 }, { PPQ * 20, 1.0 } });
    const Id drums = edit::addTrack (p, TrackKind::Track, "Drums");
    Clip hit = audioAt (PPQ * 18 + 7, PPQ * 4, "hit", 0.7);
    hit.audio.fadeIn = 0.25;
    hit.audio.fadeOut = 0.5;
    edit::addClip (p, drums, hit);
    const Id loops = edit::addTrack (p, TrackKind::Track, "Loop");
    p.clip (notesAt (p, loops, PPQ * 4, PPQ * 8, { 0, PPQ }))->loopLength = PPQ * 2;
    const auto w = dawproject::write (p, "1", forBitwig);
    const Strict x (w.projectXml);

    // Not one time in seconds, but where in a file and fades, which say so themselves.
    CHECK (w.projectXml.find (" timeUnit=\"seconds\"") == std::string::npos);
    const auto* all = x.first ("Arrangement");
    CHECK (all != nullptr);
    if (! all) return;
    for (auto* name : { "Lanes", "Markers", "TempoAutomation", "TimeSignatureAutomation" })
    {
        const auto* n = all->child (name);
        CHECK (n && n->attr ("timeUnit") == "beats");
    }
    if (auto* m = x.first ("Marker")) CHECK_EQ (Strict::number (*m, "time"), 20.0);
    std::vector<double> bars;
    Strict::each (*x.root, "TimeSignaturePoint", [&] (const xml::Node& n) { bars.push_back (Strict::number (n, "time")); });
    CHECK (bars == (std::vector<double> { 0.0, beat (p.tempo.barStart (3)) }));

    std::vector<double> got, want;
    if (auto* l = x.lanes ("Keys"))
        Strict::each (*l, "Note", [&] (const xml::Node& n) { got.push_back (4.0 + Strict::number (n, "time")); CHECK_EQ (Strict::number (n, "duration"), 0.5); });
    for (auto a : at) want.push_back (4.0 + beat (a));
    CHECK_EQ (got.size(), want.size());
    for (size_t i = 0; i < std::min (got.size(), want.size()); ++i) CHECK (std::abs (got[i] - want[i]) < 1.0e-9);
    if (auto* l = x.lanes ("Drums"); l && l->child ("Clips"))
    {
        const auto& c = l->child ("Clips")->children.front();
        CHECK (std::abs (Strict::number (c, "time") - beat (PPQ * 18 + 7)) < 1.0e-9);
        CHECK (std::abs (Strict::number (c, "duration") - 4.0) < 1.0e-9);
        CHECK (std::abs (heardAt (p, c) - 0.7) < 1.0e-6);
        // Fades stay in seconds: in beats, Bitwig still takes them for seconds.
        CHECK (c.attr ("fadeTimeUnit") == "seconds" && Strict::number (c, "fadeInTime") == 0.25 && Strict::number (c, "fadeOutTime") == 0.5);
    }
    // A loop is a loop: a clip each time round is Cubase's alone.
    if (auto* l = x.lanes ("Loop"); l && l->child ("Clips"))
    {
        CHECK_EQ (l->child ("Clips")->children.size(), size_t (1));
        CHECK_EQ (Strict::number (l->child ("Clips")->children.front(), "loopEnd"), 2.0);
    }
    if (auto* l = x.lanes ("Keys"); l && l->child ("Points"))
        for (Tick t = PPQ * 4; t <= PPQ * 20; t += 240) CHECK (std::abs (straight (*l->child ("Points"), beat (t)) - (double) (t - PPQ * 4) / (PPQ * 16)) < 1.0e-9);

    // Read back from what every program gets, and from Kalibre's own copy: the same.
    CHECK (! w.kalibreXml.empty());
    for (auto* text : { &w.projectXml, &w.kalibreXml })
    {
        const auto r = dawproject::read (*text);
        CHECK (r.ok && sameTempo (r.project, p) && r.project.tempo.meters() == p.tempo.meters());
        const auto *k = named (r.project, "Keys"), *d = named (r.project, "Drums"), *l = named (r.project, "Loop");
        CHECK (k && k->clips().size() == 1 && k->clips()[0].start == PPQ * 4 && k->clips()[0].length == PPQ * 28 && k->clips()[0].midi.notes.size() == at.size());
        CHECK (d && d->clips().size() == 1);
        if (d && d->clips().size() == 1) CHECK (std::abs (d->clips()[0].audio.fadeIn - 0.25) < 1.0e-6 && std::abs (d->clips()[0].audio.fadeOut - 0.5) < 1.0e-6);
        if (d && d->clips().size() == 1) { CHECK_EQ (d->clips()[0].start, Tick (PPQ * 18 + 7)); CHECK_EQ (d->clips()[0].length, Tick (PPQ * 4)); CHECK_EQ (std::round (d->clips()[0].audio.sourceStart * 1.0e6), 0.7e6); }
        CHECK (l && l->clips().size() == 1 && l->clips()[0].loopLength == PPQ * 2);
    }
}

TEST ("dawproject for others (0227): the tempo steps and slides for a program that goes straight from point to point as it does in Kalibre, and such a line is read back so")
{
    const auto p = turning();
    const Strict x (dawproject::write (p, "1", forBitwig).projectXml);
    const auto* line = x.first ("TempoAutomation");
    CHECK (line != nullptr);
    if (! line) return;
    for (auto& e : line->children) if (e.name == "RealPoint") CHECK_EQ (e.attr ("interpolation"), std::string ("linear"));
    for (Tick t = 0; t < PPQ * 32; t += 120) CHECK (std::abs (straight (*line, beat (t)) - p.tempo.bpmAt (t)) < 1.0e-9);
    // Just before each step, still the tempo before it.
    CHECK_EQ (straight (*line, 8.0, false), 120.0);
    CHECK_EQ (straight (*line, 16.0, false), 90.0);

    // As Bitwig writes one: steps as two points at a moment, and a slide that ends in a step.
    const auto r = dawproject::read (R"(<Project version="1.0"><Application name="Bitwig Studio" version="6.1"/><Transport>
        <Tempo max="666" min="20" unit="bpm" value="120" id="t"/></Transport><Structure/><Arrangement><Lanes timeUnit="beats"/>
        <TempoAutomation unit="bpm" timeUnit="beats"><Target parameter="t"/>
        <RealPoint time="0" value="120" interpolation="linear"/><RealPoint time="8" value="120" interpolation="linear"/>
        <RealPoint time="8" value="90" interpolation="linear"/><RealPoint time="16" value="150" interpolation="linear"/>
        <RealPoint time="16" value="100" interpolation="linear"/></TempoAutomation></Arrangement></Project>)");
    CHECK (r.ok);
    const auto& t = r.project.tempo;
    CHECK_EQ (t.bpmAt (0), 120.0);
    CHECK_EQ (t.bpmAt (PPQ * 8 - 1), 120.0);
    CHECK_EQ (t.bpmAt (PPQ * 8), 90.0);
    CHECK (std::abs (t.bpmAt (PPQ * 12) - 120.0) < 0.01);
    CHECK (std::abs (t.bpmAt (PPQ * 16 - 1) - 150.0) < 0.01);
    CHECK_EQ (t.bpmAt (PPQ * 16), 100.0);
    CHECK_EQ (t.bpmAt (PPQ * 40), 100.0);
}

TEST ("dawproject for others (0227): in beats under a changing tempo, Track Delay is as long in time all through a clip, and audio plays the same moments of its file")
{
    auto p = turning();
    const Id keys = edit::addTrack (p, TrackKind::Track, "Keys");
    std::vector<Tick> at;
    for (int i = 0; i < 28; ++i) at.push_back (i * PPQ);
    notesAt (p, keys, PPQ * 4, PPQ * 28, at);
    const Id drums = edit::addTrack (p, TrackKind::Track, "Drums");
    // Two beats round and round from the first change on: at 90, not the song's first tempo.
    Clip loop = audioAt (PPQ * 9, PPQ * 6, "hit", 0.7);
    loop.offset = PPQ;
    loop.loopLength = PPQ * 2;
    edit::addClip (p, drums, loop);
    for (const double late : { 0.0, 80.0, -80.0 })
    {
        for (auto& t : p.tracks) t.delayMs = late;
        const auto w = dawproject::write (p, "1", forBitwig);
        const Strict x (w.projectXml);
        auto seconds = [&] (double b) { return secondsAt (p, b); };
        const auto *k = x.lanes ("Keys"), *d = x.lanes ("Drums");
        CHECK (k && k->child ("Clips") && d && d->child ("Clips"));
        if (! k || ! d || ! k->child ("Clips") || ! d->child ("Clips")) return;
        const auto& c = k->child ("Clips")->children.front();
        const double start = Strict::number (c, "time"), from = std::strtod (c.attr ("playStart", "0").c_str(), nullptr);
        size_t i = 0;
        Strict::each (c, "Note", [&] (const xml::Node& n)
        {
            if (i < at.size()) CHECK (std::abs (seconds (start + Strict::number (n, "time") - from) - (p.tempo.secondsAt (PPQ * 4 + at[i]) + late / 1000.0)) < 1.0e-6);
            ++i;
        });
        CHECK_EQ (i, at.size());
        // Its beats, however it's cut up: from 9 on, the file's 0.7 s at beat 8, 10, 12 and 14.
        double covered = 0;
        for (auto* a : d->child ("Clips")->all ("Clip"))
        {
            const double t0 = seconds (Strict::number (*a, "time")) - late / 1000.0, t1 = seconds (Strict::number (*a, "time") + Strict::number (*a, "duration")) - late / 1000.0;
            const Tick round = p.tempo.tickAt (t0 + 0.001) / (PPQ * 2) * (PPQ * 2);
            CHECK (std::abs (heardAt (p, *a) - (0.7 + t0 - p.tempo.secondsAt (round))) < 1.0e-6);
            CHECK (t1 < p.tempo.secondsAt (round + PPQ * 2) + 1.0e-6);
            covered += t1 - t0;
        }
        CHECK (std::abs (covered - (p.tempo.secondsAt (PPQ * 15) - p.tempo.secondsAt (PPQ * 9))) < 1.0e-6);
        // And Kalibre's own copy has the loop as it was.
        const auto r = dawproject::read (w.kalibreXml, w.metadataXml, w.kalibreAutomation);
        const auto* b = named (r.project, "Drums");
        CHECK (b && b->clips().size() == 1);
        if (b && b->clips().size() == 1) { CHECK_EQ (b->clips()[0].loopLength, Tick (PPQ * 2)); CHECK_EQ (b->clips()[0].offset, Tick (PPQ)); CHECK (std::abs (b->clips()[0].audio.sourceStart - 0.7) < 1.0e-9); }
    }
}

// What a song from Fender Studio Pro 8 and Cubase 15 lost on its way in (docs/uat/2026-12-24-studio-pro,
// findings 1 to 3; decision 0229). Their own writing, shortened.
TEST ("dawproject from others (0229): an effect channel with no track of its own is a return, with its plug-ins, fader and what's sent to it")
{
    const auto r = dawproject::read (R"(<Project version="0.1"><Application version="8.2.2" name="Studio Pro"/>
      <Transport><Tempo id="id0" value="120" unit="bpm"/></Transport><Structure>
      <Track id="t" contentType="audio" name="Voice"><Channel id="tc" role="regular" audioChannels="2" destination="m"><Volume id="tv" unit="linear" value="0.316228"/>
        <Sends><Send id="s" type="post" destination="e"><Volume id="sv" unit="linear" value="0.354813"/></Send></Sends></Channel></Track>
      <Channel id="e" name="Echo" color="#112233FF" role="effect" audioChannels="2" solo="true" destination="m"><Volume id="ev" unit="linear" value="0.707946"/>
        <Devices><Vst3Plugin id="d" loaded="true" deviceID="5D9100D0008A45C000C52E1200BB99BF" deviceName="kHs Delay" deviceRole="audioFX" deviceVendor="Kilohearts"><Enabled id="de" value="true"/><Parameters/>
          <State external="false" path="plugins/a.vstpreset"/></Vst3Plugin></Devices></Channel>
      <Channel id="m" role="master" name="Master" audioChannels="2"/></Structure>
      <Arrangement><Lanes timeUnit="beats"><Lanes track="t"><Points unit="linear"><Target parameter="ev"/><RealPoint time="0" value="0.5" interpolation="linear"/></Points></Lanes></Lanes></Arrangement></Project>)");
    CHECK (r.ok);
    CHECK (r.leftOut.empty());
    const auto *echo = named (r.project, "Echo"), *voice = named (r.project, "Voice");
    CHECK (echo && voice);
    if (! echo || ! voice) return;
    CHECK_EQ (echo->kind, TrackKind::Return);
    CHECK (std::abs (echo->volumeDb + 3.0) < 0.001);
    CHECK_EQ (echo->colour, 0xff112233u);
    CHECK_EQ (echo->devices.size(), size_t (1));
    if (! echo->devices.empty()) { CHECK_EQ (echo->devices[0].plugin.name, std::string ("kHs Delay")); CHECK (r.presets.contains (echo->devices[0].id)); }
    // "Solo" on such a channel means it's never silenced by another's; here it would silence them.
    CHECK (! echo->solo);
    CHECK_EQ (echo->automation.size(), size_t (1));
    CHECK_EQ (voice->sends.size(), size_t (1));
    if (! voice->sends.empty()) { CHECK_EQ (voice->sends[0].target, echo->id); CHECK (std::abs (voice->sends[0].gainDb + 9.0) < 0.001); }
}

TEST ("dawproject from others (0229): a clip with no length but where it stops playing is as long as it plays, whatever its times are in")
{
    // At 90 bpm three seconds are 4.5 beats.
    const auto song = [] (const std::string& clip, const char* unit)
    {
        return dawproject::read (std::string (R"(<Project version="0.1"><Transport><Tempo value="90" unit="bpm"/></Transport><Structure>
          <Track id="t" contentType="audio" name="Drums"><Channel id="c" role="regular"/></Track></Structure><Arrangement><Lanes timeUnit=")") + unit
          + "\"><Lanes track=\"t\"><Clips>" + clip + "</Clips></Lanes></Lanes></Arrangement></Project>");
    };
    const std::string inside = R"(<Clips timeUnit="seconds"><Clip contentTimeUnit="seconds" time="0" duration="10"><Audio sampleRate="48000" duration="10" channels="1"><File path="audio/a.wav"/></Audio></Clip></Clips></Clip>)";
    struct Case { std::string clip; const char* unit; Tick start, length; double from; };
    const Case cases[] = {
        { R"(<Clip contentTimeUnit="seconds" time="6" playStop="4" playStart="1">)" + inside, "beats", Tick (PPQ * 6), Tick (PPQ * 9 / 2), 1.0 },
        { R"(<Clip contentTimeUnit="seconds" time="4" playStop="4" playStart="1">)" + inside, "seconds", Tick (PPQ * 6), Tick (PPQ * 9 / 2), 1.0 },
        { R"(<Clip contentTimeUnit="beats" time="4" playStop="6" playStart="1.5">)" + inside, "seconds", Tick (PPQ * 6), Tick (PPQ * 9 / 2), 1.0 },
        { R"(<Clip contentTimeUnit="beats" time="6" playStop="6" playStart="1.5">)" + inside, "beats", Tick (PPQ * 6), Tick (PPQ * 9 / 2), 1.0 },
    };
    for (const auto& x : cases)
    {
        const auto r = song (x.clip, x.unit);
        const auto* t = named (r.project, "Drums");
        CHECK (r.ok && t && t->clips().size() == 1);
        if (! t || t->clips().size() != 1) continue;
        const auto& c = t->clips()[0];
        CHECK (std::abs ((double) (c.start - x.start)) <= 1);
        CHECK (std::abs ((double) (c.length - x.length)) <= 1);
        CHECK (std::abs (c.audio.sourceStart - x.from) < 0.001);
    }
}

TEST ("dawproject from others (0229): only what's really lost is said: not a master with no clips, nor a channel's equaliser that does nothing")
{
    const auto song = [] (const std::string& eq, const std::string& masterClips)
    {
        return dawproject::read (R"(<Project version="1.0"><Structure><Track id="t" contentType="audio" name="Drums"><Channel id="c" role="regular"><Devices>)" + eq
          + R"(</Devices></Channel></Track><Track id="mt" contentType="audio" name="Master"><Channel id="m" role="master"/></Track></Structure><Arrangement><Lanes timeUnit="beats"><Lanes track="mt">)"
          + masterClips + "</Lanes></Lanes></Arrangement></Project>").leftOut;
    };
    const auto eq = [] (const char* gain, const char* bandOn, const char* on, const char* type = "bell")
    {
        return std::string (R"(<Equalizer deviceRole="audioFX" deviceName="EQ"><Band type="highShelf" order="1"><Freq value="12000"/><Gain value="0" unit="decibel"/><Enabled value="false"/></Band><Band type=")") + type
             + R"(" order="2"><Freq value="800"/><Gain value=")" + gain + R"(" unit="decibel"/><Enabled value=")" + bandOn + R"("/></Band><Enabled value=")" + on + R"("/></Equalizer>)";
    };
    CHECK (song ("", "<Clips/>").empty());
    CHECK (song (eq ("0", "false", "true"), "").empty());
    CHECK (song (eq ("0", "true", "true"), "").empty());
    // One that's heard, or would be once turned on, is said; so are clips that are there.
    CHECK (says (song (eq ("6", "true", "true"), ""), "own devices"));
    CHECK (says (song (eq ("6", "true", "false"), ""), "own devices"));
    CHECK (says (song (eq ("0", "true", "true", "highPass"), ""), "own devices"));
    CHECK (says (song ("", R"(<Clips><Clip time="0" duration="4"><Notes/></Clip></Clips>)"), "clips on folders"));
}

TEST ("dawproject: versions that aren't playing are said to be left out, the track's by its name and the song's by its number; the ones playing go, and a song with one of each says nothing")
{
    Project p;
    const Id drums = edit::addTrack (p, TrackKind::Track, "Drums"), bass = edit::addTrack (p, TrackKind::Track, "Bass");
    const auto put = [&p] (Id track, const char* name) { Clip c; c.kind = Clip::Kind::Midi; c.name = name; c.length = PPQ * 4; edit::addClip (p, track, c); };
    put (drums, "First Try");
    put (bass, "Low");
    CHECK (dawproject::write (p, "1").leftOut.empty());

    CHECK (edit::newVersion (p, drums) == 1);   // a copy of the first, playing
    p.track (drums)->clips().front().name = "Second Try";
    auto w = dawproject::write (p, "1");
    CHECK (says (w.leftOut, "versions that aren't playing") && says (w.leftOut, "Drums"));
    CHECK (! says (w.leftOut, "Bass") && ! says (w.leftOut, "song version"));
    CHECK (w.projectXml.find ("Second Try") != std::string::npos);
    CHECK (w.projectXml.find ("First Try") == std::string::npos);

    // The song's other version, whichever is playing.
    p.otherVersion.json = std::make_shared<const std::string> ("{}");
    CHECK (says (dawproject::write (p, "1").leftOut, "song version 2"));
    p.songVersion = 1;
    w = dawproject::write (p, "1");
    CHECK (says (w.leftOut, "song version 1") && ! says (w.leftOut, "song version 2"));
}
