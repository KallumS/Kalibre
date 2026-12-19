#include "Locks.h"
#include "Gain.h"
#include "Maths.h"
#include "Surfaces.h"

#include "Mackie.h"

namespace kal
{
using namespace juce;
namespace note = mackie::note;

Surfaces::Surfaces (Controller& ctrl) : c (ctrl)
{
    c.engine.surfaceInput = [this] (const kf::String& device, const kf::midi::Message& m)
    {
        bool isMackie = false, isHui = false;
        {
            const kf::SpinLock::ScopedLockType sl (inputLock);
            isMackie = mackieIn.isNotEmpty() && device == mackieIn;
            isHui = huiIn.isNotEmpty() && device == huiIn;
        }
        if (isMackie) MessageManager::callAsync ([this, m] { mackie (m); });
        else if (isHui) MessageManager::callAsync ([this, m] { hui (m); });
        return isMackie || isHui;
    };
    c.onStudioChanged = [this] { configure(); };
    configure();
    startTimerHz (20);
}

Surfaces::~Surfaces()
{
    stopTimer();
    c.engine.surfaceInput = nullptr;
    c.onStudioChanged = nullptr;
    if (oscIn) oscIn->disconnect();
}

void Surfaces::configure()
{
    const auto& s = c.studio;
    {
        const kf::SpinLock::ScopedLockType sl (inputLock);
        mackieIn = kf::String (s.mackieIn);
        huiIn = kf::String (s.huiIn);
    }
    huiOut.reset();
    if (! s.huiOut.empty()) huiOut = ownmidi::openOutput (juce::String (s.huiOut));   // the engine's MIDI takes JUCE's text
    huiShown = {};
    huiPlayShown = huiStopShown = huiRecordShown = -1;
    if (huiOut) huiFeedback (true);
    mackieOut.reset();
    if (! s.mackieOut.empty()) mackieOut = ownmidi::openOutput (juce::String (s.mackieOut));
    shown = {};
    playShown = recordShown = cycleShown = -1;
    timeShown.clear();
    if (mackieOut) feedback (true);

    if (oscIn) { oscIn->disconnect(); oscIn.reset(); }
    oscOut.disconnect();
    oscConnected = false;
    oscShown.clear();
    if (s.oscOn)
    {
        // Each message on the message thread, as a click (a bundle's are left, as they were).
        oscIn = std::make_unique<kf::osc::Receiver>();
        oscIn->onMessage = [this] (const kf::osc::Message& m) { osc (m); };
        if (! oscIn->connect (s.oscPort)) c.say ("OSC couldn't listen on port " + kf::String (s.oscPort) + ": something else is using it.", true);
        oscConnected = oscOut.connect (kf::String (s.oscReplyHost), s.oscReplyPort);
    }

    // AI agents (decision 0099).
    mcp.configure (s.mcpOn, s.mcpPort);
    if (s.mcpOn && ! mcp.listening()) c.say ("AI agents can't reach Kalibre: " + kf::String (mcp.lastError), true);
    c.agentsListening = mcp.listening() ? mcp.listeningPort() : 0;
}

//==============================================================================
std::vector<Id> Surfaces::strips() const
{
    std::vector<Id> visible;
    for (auto& t : c.project.tracks)
        if (! t.hidden && ! c.project.hiddenByFolder (t.id)) visible.push_back (t.id);
    std::vector<Id> out;
    for (int i = 0; i < 8; ++i)
        out.push_back (bank + i < (int) visible.size() ? visible[(size_t) (bank + i)] : 0);
    return out;
}

Track* Surfaces::stripTrack (int strip)
{
    if (strip == 8) return &c.project.master;
    const auto ids = strips();
    return strip >= 0 && strip < 8 ? c.project.track (ids[(size_t) strip]) : nullptr;
}

void Surfaces::send (const kf::midi::Message& m)
{
    if (sendToSurface) sendToSurface (m);
    else if (mackieOut) mackieOut->sendMessageNow (m);
}

void Surfaces::sendBytes (const std::uint8_t* data, int size)
{
    send (kf::midi::Message (data, size));
}

//==============================================================================
void Surfaces::mackie (const kf::midi::Message& m)
{
    if (m.getRawDataSize() > 3) return;
    std::uint8_t bytes[3] {};
    for (int i = 0; i < m.getRawDataSize(); ++i) bytes[i] = m.getRawData()[i];
    const auto in = mackie::decode (bytes);
    switch (in.kind)
    {
        case mackie::Kind::Fader:
        {
            auto* t = stripTrack (in.strip);
            if (! t) break;
            t->volumeDb = mackie::faderToDb (in.value);
            if (auto* f = c.engine.fader (t->id)) f->volumeDb = (float) t->volumeDb;
            c.dirty = true;
            if (! touched[(size_t) kf::limit (0, 8, in.strip)]) c.refresh();   // a surface without touch sensing
            else c.viewChanged();
            c.touchedMix (t->id, AutoTarget::Kind::Volume, "Volume");
            break;
        }
        case mackie::Kind::FaderTouch:
        {
            const auto s = (size_t) kf::limit (0, 8, in.strip);
            if (in.pressed) { touched[s] = true; touchBefore = c.project; }
            else
            {
                touched[s] = false;
                if (! (touchBefore == c.project)) c.history.push (touchBefore, "Fader");
                c.refresh();
            }
            break;
        }
        case mackie::Kind::VPot:
        {
            auto* t = stripTrack (in.strip);
            if (! t) break;
            t->pan = kf::limit (-1.0, 1.0, t->pan + in.delta * 0.02);
            if (auto* f = c.engine.fader (t->id)) f->pan = (float) t->pan;
            c.dirty = true;
            c.viewChanged();
            break;
        }
        case mackie::Kind::Jog:
        {
            // A click of the wheel is a beat.
            c.locate (std::max<Tick> (0, c.playhead() + in.delta * c.project.tempo.meterAt (c.playhead()).beatTicks()));
            break;
        }
        case mackie::Kind::Button:
        {
            if (! in.pressed) break;
            const int b = in.button;
            auto* t = stripTrack (in.strip);
            const Id id = t ? t->id : 0;
            auto toggle = [this, id] (const char* label, bool Track::* field)
            {
                if (id) c.apply (label, [id, field] (Project& p) { if (auto* x = p.track (id)) x->*field = ! (x->*field); });
            };
            if (b >= note::recArm && b < note::recArm + 8) toggle ("Arm", &Track::armed);
            else if (b >= note::solo && b < note::solo + 8) toggle ("Solo", &Track::solo);
            else if (b >= note::mute && b < note::mute + 8) toggle ("Mute", &Track::mute);
            else if (b >= note::select && b < note::select + 8) { if (id) c.selectTracks ({ id }); }
            else if (b >= note::vpotPush && b < note::vpotPush + 8)
            {
                if (t) { t->pan = 0; if (auto* f = c.engine.fader (id)) f->pan = 0; c.refresh(); }
            }
            else if (b == note::bankLeft) bank = std::max (0, bank - 8);
            else if (b == note::bankRight) bank = std::min (std::max (0, (int) c.project.tracks.size() - 1), bank + 8);
            else if (b == note::channelLeft || b == note::left) bank = std::max (0, bank - 1);
            else if (b == note::channelRight || b == note::right) bank = std::min (std::max (0, (int) c.project.tracks.size() - 1), bank + 1);
            else if (b == note::play) c.play();
            else if (b == note::stop) c.stop();
            else if (b == note::record) c.record();
            else if (b == note::cycle) c.toggleLoop();
            else if (b == note::undo) c.undo();
            else if (b == note::save) c.save();
            else if (b == note::rewind || b == note::forward)
            {
                const int bar = c.project.tempo.barAt (c.playhead());
                c.locate (c.project.tempo.barStart (std::max (0, bar + (b == note::forward ? 1 : (c.playhead() > c.project.tempo.barStart (bar) ? 0 : -1)))));
            }
            else if (b == note::up || b == note::down)
            {
                // The track above or below the chosen one.
                const int i = c.project.indexOf (c.focusTrack) + (b == note::up ? -1 : 1);
                if (i >= 0 && i < (int) c.project.tracks.size()) c.selectTracks ({ c.project.tracks[(size_t) i].id });
            }
            feedback (true);
            break;
        }
        case mackie::Kind::None:
            break;
    }
}

void Surfaces::feedback (bool everything)
{
    if (! mackieOut && ! sendToSurface) return;
    const auto ids = strips();
    for (int s = 0; s < 9; ++s)
    {
        auto* t = stripTrack (s);
        auto& was = shown[(size_t) s];
        const int faderPos = t ? (int) std::lround (mackie::dbToFader (t->volumeDb) * 16383.0) : 0;
        if (! touched[(size_t) s] && (everything || faderPos != was.fader))
        {
            const auto f = mackie::fader (s, faderPos / 16383.0);
            sendBytes (f.data(), 3);
            was.fader = faderPos;
        }
        if (s == 8) continue;
        auto light = [&] (int& state, int base, bool on)
        {
            if (everything || state != (int) on)
            {
                const auto l = mackie::led (base + s, on);
                sendBytes (l.data(), 3);
                state = (int) on;
            }
        };
        light (was.arm, note::recArm, t && t->armed);
        light (was.solo, note::solo, t && t->solo);
        light (was.mute, note::mute, t && t->mute);
        light (was.select, note::select, t && t->id == c.focusTrack);
        const int pan = t ? (int) std::lround ((t->pan + 1.0) * 5.0) : -2;
        if (everything || pan != was.pan)
        {
            const auto r = mackie::panRing (s, t ? t->pan : 0.0);
            sendBytes (r.data(), 3);
            was.pan = pan;
        }
        const auto name = mackie::fit (t ? t->name : std::string());
        if (everything || name != was.name)
        {
            const auto d = mackie::display (s * 7, name);
            sendBytes (d.data(), (int) d.size());
            was.name = name;
        }
        const auto value = mackie::fit (t ? kf::String (t->volumeDb, 1).toStdString() : std::string());
        if (everything || value != was.value)
        {
            const auto d = mackie::display (56 + s * 7, value);
            sendBytes (d.data(), (int) d.size());
            was.value = value;
        }
        if (t)
            if (auto* f = c.engine.fader (t->id))
            {
                const auto peak = kf::audio::gainToDecibels (f->level.load(), -100.0f);
                const auto mm = mackie::meter (s, peak);
                if (everything || (int) mm[1] != was.meter) { sendBytes (mm.data(), 2); was.meter = (int) mm[1]; }
            }
    }
    auto light = [&] (int& state, int n, bool on)
    {
        if (everything || state != (int) on) { const auto l = mackie::led (n, on); sendBytes (l.data(), 3); state = (int) on; }
    };
    light (playShown, note::play, c.engine.isPlaying());
    light (recordShown, note::record, c.engine.isRecording());
    light (cycleShown, note::cycle, c.project.loop.on);
    // The timecode display shows bars, beats and sixteenths.
    const auto bb = c.project.tempo.barBeatAt (c.playhead());
    const auto sixteenth = (int) (bb.tick / (PPQ / 4)) + 1;
    const auto digits = kf::String (bb.bar + 1).paddedLeft (' ', 3) + kf::String (bb.beat + 1).paddedLeft ('0', 2)
                      + kf::String (sixteenth).paddedLeft ('0', 2) + kf::String ((int) (bb.tick % (PPQ / 4))).paddedLeft ('0', 3);
    if (everything || digits.toStdString() != timeShown)
    {
        for (auto& m : mackie::timecode (digits.toStdString())) sendBytes (m.data(), 3);
        timeShown = digits.toStdString();
    }
}

//==============================================================================
// HUI (decision 0043): the same controls as Mackie Control, in HUI's words.
void Surfaces::hui (const kf::midi::Message& m)
{
    if (m.getRawDataSize() > 3) return;
    std::uint8_t bytes[3] {};
    for (int i = 0; i < m.getRawDataSize(); ++i) bytes[i] = m.getRawData()[i];
    const auto in = huiDecoder.feed (bytes);
    switch (in.kind)
    {
        case hui::Kind::Fader:
        {
            auto* t = stripTrack (in.strip);
            if (! t) break;
            t->volumeDb = mackie::faderToDb (in.value / 16383.0);
            if (auto* f = c.engine.fader (t->id)) f->volumeDb = (float) t->volumeDb;
            c.dirty = true;
            if (! huiTouched[(size_t) kf::limit (0, 7, in.strip)]) c.refresh();
            else c.viewChanged();
            c.touchedMix (t->id, AutoTarget::Kind::Volume, "Volume");
            break;
        }
        case hui::Kind::Touch:
        {
            const auto s = (size_t) kf::limit (0, 7, in.strip);
            if (in.pressed) { huiTouched[s] = true; touchBefore = c.project; }
            else
            {
                huiTouched[s] = false;
                if (! (touchBefore == c.project)) c.history.push (touchBefore, "Fader");
                c.refresh();
            }
            break;
        }
        case hui::Kind::VPot:
        {
            auto* t = stripTrack (in.strip);
            if (! t) break;
            t->pan = kf::limit (-1.0, 1.0, t->pan + in.delta * 0.02);
            if (auto* f = c.engine.fader (t->id)) f->pan = (float) t->pan;
            c.dirty = true;
            c.viewChanged();
            break;
        }
        case hui::Kind::Switch:
        {
            if (! in.pressed) break;
            if (in.zone < 8)
            {
                auto* t = stripTrack (in.zone);
                const Id id = t ? t->id : 0;
                auto toggle = [this, id] (const char* label, bool Track::* field)
                {
                    if (id) c.apply (label, [id, field] (Project& p) { if (auto* x = p.track (id)) x->*field = ! (x->*field); });
                };
                if (in.port == hui::port::mute) toggle ("Mute", &Track::mute);
                else if (in.port == hui::port::solo) toggle ("Solo", &Track::solo);
                else if (in.port == hui::port::record) toggle ("Arm", &Track::armed);
                else if (in.port == hui::port::select && id) c.selectTracks ({ id });
            }
            else if (in.zone == hui::zone::transport)
            {
                if (in.port == hui::port::play) c.play();
                else if (in.port == hui::port::stop) c.stop();
                else if (in.port == hui::port::recordTransport) c.record();
                else if (in.port == hui::port::rewind || in.port == hui::port::forward)
                {
                    const int bar = c.project.tempo.barAt (c.playhead());
                    c.locate (c.project.tempo.barStart (std::max (0, bar + (in.port == hui::port::forward ? 1 : -1))));
                }
            }
            else if (in.zone == hui::zone::bank)
            {
                const int last = std::max (0, (int) c.project.tracks.size() - 1);
                if (in.port == hui::port::bankLeft) bank = std::max (0, bank - 8);
                else if (in.port == hui::port::bankRight) bank = std::min (last, bank + 8);
                else if (in.port == hui::port::channelLeft) bank = std::max (0, bank - 1);
                else if (in.port == hui::port::channelRight) bank = std::min (last, bank + 1);
            }
            huiFeedback (true);
            break;
        }
        case hui::Kind::Ping:
        case hui::Kind::None:
            break;
    }
}

void Surfaces::huiSend (const std::uint8_t* data, int size)
{
    const kf::midi::Message msg (data, size);
    if (sendToHui) sendToHui (msg);
    else if (huiOut) huiOut->sendMessageNow (msg);
}

void Surfaces::huiFeedback (bool everything)
{
    if (! huiOut && ! sendToHui) return;
    // The surface goes offline without a ping every second.
    if (--huiPingCountdown <= 0) { const auto p = hui::ping(); huiSend (p.data(), 3); huiPingCountdown = 20; }
    for (int s = 0; s < 8; ++s)
    {
        auto* t = stripTrack (s);
        auto& was = huiShown[(size_t) s];
        const int pos = t ? (int) std::lround (mackie::dbToFader (t->volumeDb) * 16383.0) : 0;
        if (! huiTouched[(size_t) s] && (everything || pos != was.fader))
        {
            for (auto& b : hui::fader (s, pos / 16383.0)) huiSend (b.data(), 3);
            was.fader = pos;
        }
        auto light = [&] (int& state, int port, bool on)
        {
            if (everything || state != (int) on) { for (auto& b : hui::light (s, port, on)) huiSend (b.data(), 3); state = (int) on; }
        };
        light (was.mute, hui::port::mute, t && t->mute);
        light (was.solo, hui::port::solo, t && t->solo);
        light (was.arm, hui::port::record, t && t->armed);
        light (was.select, hui::port::select, t && t->id == c.focusTrack);
        const int pan = t ? (int) std::lround ((t->pan + 1.0) * 5.0) : -2;
        if (everything || pan != was.pan) { const auto r = hui::vpotRing (s, t ? t->pan : 0.0); huiSend (r.data(), 3); was.pan = pan; }
        const auto name = hui::fit4 (t ? t->name : std::string());
        if (everything || name != was.name) { const auto d = hui::scribble (s, name); huiSend (d.data(), (int) d.size()); was.name = name; }
        if (t)
            if (auto* f = c.engine.fader (t->id))
                for (int side = 0; side < 2; ++side)
                {
                    const auto mm = hui::meter (s, side, side == 0 ? f->rmsL.load() * 1.41f : f->rmsR.load() * 1.41f);
                    if (everything || side == 1 || (int) mm[2] != was.meter) { huiSend (mm.data(), 3); if (side == 0) was.meter = (int) mm[2]; }
                }
    }
    auto light = [&] (int& state, int port, bool on)
    {
        if (everything || state != (int) on) { for (auto& b : hui::light (hui::zone::transport, port, on)) huiSend (b.data(), 3); state = (int) on; }
    };
    light (huiPlayShown, hui::port::play, c.engine.isPlaying());
    light (huiStopShown, hui::port::stop, ! c.engine.isPlaying());
    light (huiRecordShown, hui::port::recordTransport, c.engine.isRecording());
}

//==============================================================================
void Surfaces::osc (const kf::osc::Message& m)
{
    const auto address = m.getAddressPattern().toString();
    auto number = [&m] (double fallback) -> double
    {
        if (m.isEmpty()) return fallback;
        if (m[0].isFloat32()) return m[0].getFloat32();
        if (m[0].isInt32()) return m[0].getInt32();
        return fallback;
    };
    if (address == "/kalibre/play") { c.play(); return; }
    if (address == "/kalibre/stop") { c.stop(); return; }
    if (address == "/kalibre/record") { c.record(); return; }
    if (address == "/kalibre/undo") { c.undo(); return; }
    if (address == "/kalibre/redo") { c.redo(); return; }
    if (address == "/kalibre/loop") { if ((number (! c.project.loop.on) >= 0.5) != c.project.loop.on) c.toggleLoop(); return; }
    if (address == "/kalibre/tempo")
    {
        const double bpm = number (0);
        if (bpm >= TempoMap::minBpm && bpm <= TempoMap::maxBpm) c.apply ("Tempo", [bpm] (Project& p) { p.tempo.setTempoAt (0, bpm); });
        return;
    }
    if (address == "/kalibre/locate") { c.locate (c.project.tempo.barStart (std::max (0, (int) number (1) - 1))); return; }
    // /kalibre/track/3/volume: tracks counted from 1 as they're shown.
    if (address.startsWith ("/kalibre/track/"))
    {
        const auto rest = address.fromFirstOccurrenceOf ("/kalibre/track/", false, false);
        const int index = rest.upToFirstOccurrenceOf ("/", false, false).getIntValue() - 1;
        const auto what = rest.fromFirstOccurrenceOf ("/", false, false);
        if (index < 0 || index >= (int) c.project.tracks.size()) return;
        auto& t = c.project.tracks[(size_t) index];
        const Id id = t.id;
        if (what == "volume")
        {
            t.volumeDb = mackie::faderToDb (kf::limit (0.0, 1.0, number (0)));
            c.refresh();
        }
        else if (what == "pan")
        {
            t.pan = kf::limit (-1.0, 1.0, number (0));
            c.refresh();
        }
        else if (what == "mute" || what == "solo" || what == "arm")
        {
            const bool on = number (1) >= 0.5;
            bool Track::* field = what == "mute" ? &Track::mute : what == "solo" ? &Track::solo : &Track::armed;
            c.apply (what == "mute" ? "Mute" : what == "solo" ? "Solo" : "Arm", [id, field, on] (Project& p) { if (auto* x = p.track (id)) x->*field = on; });
        }
        else if (what == "select") c.selectTracks ({ id });
    }
}

void Surfaces::oscFeedback()
{
    if (! oscConnected) return;
    auto sendIfChanged = [this] (const kf::String& address, const kf::osc::Argument& value, const kf::String& key)
    {
        if (oscShown[address] == key) return;
        oscShown[address] = key;
        oscOut.send (kf::osc::Message (kf::osc::AddressPattern (kf::String (address)), value));
    };
    sendIfChanged ("/kalibre/playing", kf::osc::Argument ((int32) c.engine.isPlaying()), kf::String ((int) c.engine.isPlaying()));
    sendIfChanged ("/kalibre/recording", kf::osc::Argument ((int32) c.engine.isRecording()), kf::String ((int) c.engine.isRecording()));
    const auto pos = kf::String (c.project.tempo.formatBarBeat (c.playhead()));
    sendIfChanged ("/kalibre/position", kf::osc::Argument (kf::String (pos)), pos);
    const auto bpm = (float) c.project.tempo.bpmAt (c.playhead());
    sendIfChanged ("/kalibre/tempo", kf::osc::Argument (bpm), kf::String (bpm, 2));
    for (size_t i = 0; i < c.project.tracks.size() && i < 32; ++i)
    {
        const auto& t = c.project.tracks[i];
        const kf::String base = "/kalibre/track/" + kf::String ((int) i + 1) + "/";
        sendIfChanged (base + "name", kf::osc::Argument (kf::String (t.name)), kf::String (t.name));
        sendIfChanged (base + "volume", kf::osc::Argument ((float) mackie::dbToFader (t.volumeDb)), kf::String (t.volumeDb, 2));
        sendIfChanged (base + "pan", kf::osc::Argument ((float) t.pan), kf::String (t.pan, 2));
        sendIfChanged (base + "mute", kf::osc::Argument ((int32) t.mute), kf::String ((int) t.mute));
        sendIfChanged (base + "solo", kf::osc::Argument ((int32) t.solo), kf::String ((int) t.solo));
    }
}

void Surfaces::timerCallback()
{
    feedback (false);
    huiFeedback (false);
    oscFeedback();
}

} // namespace kal
