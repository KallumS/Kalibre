// What a review of the whole code found (0220), each first as a test that failed.
#include "AudioFormats.h"
#include "Base64.h"
#include "AudioWriting.h"
#include "BuiltinInstruments.h"
#include "Check.h"
#include "ContainerProcessor.h"
#include "Controller.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Folders.h"
#include "Messages.h"
#include "MidiFile.h"
#include "MorphProcessor.h"
#include "PluginManager.h"
#include "ProjectFile.h"
#include "Streams.h"
#include "Swap.h"
#include "Threads.h"
#include "TrackProcessors.h"
#include "Vst3Host.h"
#include "Zip.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <thread>
#include <vector>

namespace kal { int& deviceStatesAsked(); }   // Engine.cpp
using namespace kal;
using kf::File;
using kf::String;

namespace
{
// A sound card that's only called by hand.
struct Card final : public kf::audio::Device
{
    Card() : kf::audio::Device ("Card", "Test") {}
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return { "L", "R" }; }
    std::vector<double> getAvailableSampleRates() override { return { 48000 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 48000; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

File scratch()
{
    const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("review");
    f.createDirectory();
    return f;
}

// A file that takes so many frames and then no more, as a full disk does.
struct FullDisk final : kf::audio::Writer::Encoder
{
    explicit FullDisk (int frames) : room (frames) {}
    bool writeInts (const int* const*, int) override { return false; }
    bool takesFloats() const override { return true; }
    bool writeFloats (const float* const*, int, int n) override { if (n > room) return false; room -= n; return true; }
    int room;
};
std::unique_ptr<kf::audio::Writer> fullDisk (int frames)
{
    return kf::audio::Writer::fromEncoder (std::make_unique<FullDisk> (frames), 2, 32, 48000, true);
}

// A song with one track armed for sound, on the card, about to record into `folder`.
struct Recording
{
    explicit Recording (const File& folder)
    {
        folder.createDirectory();
        c.project = Project();
        c.file = folder.getChildFile ("Song.kalibre");
        c.file.replaceWithText ("{}");
        track = edit::addTrack (c.project, TrackKind::Track, "Vocal");
        c.project.track (track)->armed = true;
        c.focusTrack = track;
        c.refresh();
        engine.audioDeviceAboutToStart (&card);
        kf::messages::runDispatchLoopUntil (20);
        c.refresh();
        c.cursor = 0;
    }
    void play (double seconds)
    {
        const int n = 512;
        kf::audio::Buffer<float> in (2, n), out (2, n);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) in.setSample (ch, i, 0.25f);
        for (int b = 0; b < (int) std::ceil (seconds * 48000 / n); ++b)
        {
            const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
            engine.audioDeviceIOCallback (ins, 2, outs, 2, n);
        }
    }
    PluginManager plugins;
    Engine engine { plugins };
    Card card;
    Controller c { engine };
    Id track = 0;
};
} // namespace

TEST ("review (0220): a take there's no room for loses only that, as silence: what follows stays where it was played")
{
    const auto f = scratch().getChildFile ("gap.wav");
    f.deleteFile();
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = 1;
    o.bitsPerSample = 32;
    const int block = 500, blocks = 400;
    long long lost = 0;
    {
        kf::audio::ThreadedWriter w (kf::audio::Writer::wav (f, o), 2000);
        std::vector<float> x ((size_t) block);
        for (int b = 0; b < blocks; ++b)   // far faster than the disk's thread looks: most won't fit
        {
            for (auto& v : x) v = (float) (b + 1);
            const float* chans[] { x.data() };
            w.record (chans, block);
            if (b % 100 == 99) kf::Thread::sleep (20);
        }
        CHECK (w.finish());
        lost = w.lost();
        CHECK (! w.failed());
    }
    CHECK (lost > 0);
    auto r = kf::audio::Reader::open (f);
    CHECK (r != nullptr);
    if (! r) return;
    CHECK_EQ ((int) r->lengthInSamples, block * blocks);
    kf::audio::Buffer<float> got (1, (int) r->lengthInSamples);
    r->read (got.getArrayOfWritePointers(), 1, 0, got.getNumSamples());
    int wrong = 0;
    long long silent = 0;
    for (int i = 0; i < got.getNumSamples(); ++i)
    {
        const float v = got.getSample (0, i);
        if (v == 0.0f) ++silent;
        else if (v != (float) (i / block + 1)) ++wrong;
    }
    CHECK_EQ (wrong, 0);
    CHECK_EQ (silent, lost);
}

TEST ("review (0220): a disk that takes no more of a take is known, not passed over")
{
    kf::audio::ThreadedWriter w (fullDisk (4000), 1 << 14);
    std::vector<float> x (1000, 0.5f);
    const float* chans[] { x.data(), x.data() };
    for (int i = 0; i < 8; ++i) w.record (chans, 1000);
    CHECK (! w.finish());
    CHECK (w.failed());
}

TEST ("review (0220): recording says so when a take's file can't be made, and doesn't go on as if it were recording")
{
    const auto folder = scratch().getChildFile ("no-room");
    folder.deleteRecursively();
    Recording r (folder);
    CHECK (folder.getChildFile ("Audio").replaceWithText ("a file where the recordings' folder would be"));
    r.c.record();
    CHECK (r.c.messageIsWarning);
    CHECK (r.c.message.contains ("Vocal"));
    CHECK (r.c.message.contains ("couldn't be made"));
    CHECK (! r.engine.isRecording());
    CHECK (! r.engine.isPlaying());
    r.c.stop();
    CHECK (r.c.project.track (r.track)->clips().empty());
    folder.deleteRecursively();
}

TEST ("review (0220): a disk that fills while recording is said while there's still time, and again at the end")
{
    const auto folder = scratch().getChildFile ("full");
    folder.deleteRecursively();
    Recording r (folder);
    r.c.record();
    CHECK (r.engine.isRecording());
    auto* s = r.engine.recordSource (r.track);
    CHECK (s != nullptr);
    if (s == nullptr) return;
    s->stopRecording();
    CHECK (s->startRecording (fullDisk (24000), folder.getChildFile ("Vocal.wav")));
    r.play (1.0);
    kf::Thread::sleep (60);   // the writer's own thread meets the full disk
    r.c.message.clear();
    r.c.messageIsWarning = false;
    r.c.watchRecording();
    CHECK (r.c.messageIsWarning);
    CHECK (r.c.message.contains ("Vocal"));
    CHECK (r.c.message.contains ("disk"));
    // Once is enough while it goes on.
    r.c.message.clear();
    r.c.watchRecording();
    CHECK (r.c.message.isEmpty());
    r.c.stop();
    CHECK (r.c.messageIsWarning);
    CHECK (r.c.message.contains ("Vocal"));
    folder.deleteRecursively();
}

TEST ("review (0220): a recording that goes well says nothing of the kind")
{
    const auto folder = scratch().getChildFile ("well");
    folder.deleteRecursively();
    Recording r (folder);
    r.c.record();
    r.play (1.0);
    r.c.watchRecording();
    r.c.stop();
    CHECK (! r.c.messageIsWarning);
    CHECK_EQ (r.c.project.track (r.track)->clips().size(), size_t (1));
    folder.deleteRecursively();
}

TEST ("review (0220): a song with text in it that isn't UTF-8 is still saved, that text mended")
{
    Project p;
    p.name = "Caf\xe9";
    edit::addTrack (p, TrackKind::Track, "Gro\xdf und \xffweit");
    std::string text;
    bool threw = false;
    try { text = file::save (p); } catch (...) { threw = true; }
    CHECK (! threw);
    if (threw) return;
    const auto back = file::load (text);
    CHECK (back.has_value());
    if (! back) return;
    CHECK_EQ (back->tracks.size(), size_t (1));
    if (! back->tracks.empty()) CHECK_EQ (back->tracks.front().name, std::string ("Gro\xef\xbf\xbd und \xef\xbf\xbdweit"));
}

TEST ("review (0220): a DAWproject whose text isn't UTF-8 opens with its accents, and can be saved")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    edit::addTrack (c.project, TrackKind::Track, "Lead");
    c.refresh();
    const auto good = scratch().getChildFile ("good.dawproject"), bad = scratch().getChildFile ("latin.dawproject");
    good.deleteFile();
    bad.deleteFile();
    CHECK (c.exportDawProject (good));
    {
        // The same, its track's name in the old Windows characters.
        kf::ZipFile zip (good);
        auto* e = zip.getEntry ("project.xml");
        CHECK (e != nullptr);
        if (e == nullptr) return;
        std::string xml;
        zip.createStreamForEntry (*e)->readIntoString (xml);
        const auto at = xml.find ("\"Lead\"");
        CHECK (at != std::string::npos);
        if (at == std::string::npos) return;
        xml.replace (at, 6, "\"Caf\xe9\"");
        kf::ZipFile::Builder b;
        b.addEntry (xml, 9, "project.xml", kf::Time::now());
        kf::FileOutputStream out (bad);
        CHECK (b.writeToStream (out, nullptr));
    }
    CHECK (c.importDawProject (bad));
    bool there = false;
    for (auto& t : c.project.tracks) there = there || t.name == "Caf\xc3\xa9";
    CHECK (there);
    CHECK (c.saveAs (scratch().getChildFile ("latin.kalibre")));
}

TEST ("review (0220): an autosave or a backup that can't be written is said")
{
    if (kf::folders::movedTo() == File()) return;   // never the musician's own folders
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.apply ("Add Track", [] (Project& p) { edit::addTrack (p, TrackKind::Track, "Lead"); });
    CHECK (c.dirty);
    const auto autosaves = kf::folders::support().getChildFile ("Autosave"), backups = scratch().getChildFile ("backups");
    autosaves.deleteRecursively();
    backups.deleteRecursively();
    CHECK (autosaves.replaceWithText ("a file where the folder would be"));
    CHECK (backups.replaceWithText ("a file where the folder would be"));
    c.message.clear();
    c.messageIsWarning = false;
    c.autosave();
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("autosave"));
    c.message.clear();
    c.messageIsWarning = false;
    c.backupsRoot = backups;
    CHECK (! c.backup());
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("backup"));
    // And neither says a word once it can.
    autosaves.deleteFile();
    backups.deleteFile();
    c.message.clear();
    c.messageIsWarning = false;
    c.autosave();
    CHECK (c.backup());
    CHECK (! c.messageIsWarning);
    backups.deleteRecursively();
}

TEST ("review (0220): what was handed to the audio thread last is known at once, taken yet or not")
{
    Swap<int> swap;
    std::atomic<bool> on { true };
    std::thread audio ([&] { while (on) swap.take(); });
    int stale = 0;
    for (int i = 0; i < 400000; ++i)
    {
        swap.post (std::make_unique<int> (i));
        for (int k = 0; k < 4; ++k) if (*swap.latest() != i) ++stale;
    }
    on = false;
    audio.join();
    CHECK_EQ (stale, 0);
}

//==============================================================================
// MIDI files
namespace
{
Note note (Tick start, Tick length, int pitch, int velocity = 100)
{
    Note n;
    n.start = start;
    n.length = length;
    n.pitch = pitch;
    n.velocity = velocity;
    return n;
}
Clip midiClip (Tick start, Tick length)
{
    Clip c;
    c.kind = Clip::Kind::Midi;
    c.start = start;
    c.length = length;
    return c;
}
} // namespace

TEST ("review (0220): a MIDI file out and back in has all that was played: controllers, bends, pressure and programs, on named tracks")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.project.tracks.clear();
    const Id strings = edit::addTrack (c.project, TrackKind::Track, "Strings");
    auto clip = midiClip (PPQ * 4, PPQ * 8);
    clip.midi.notes = { note (0, PPQ, 60), note (PPQ, PPQ, 60, 90) };
    clip.midi.events = { { 0, EventType::ProgramChange, 0, 0, 12 },
                         { 0, EventType::Controller, 0, 1, 20 }, { PPQ / 2, EventType::Controller, 0, 1, 90 },
                         { PPQ, EventType::Controller, 0, 11, 70 }, { PPQ, EventType::PitchBend, 0, 0, 10000 },
                         { PPQ + 10, EventType::ChannelPressure, 0, 0, 55 }, { PPQ + 20, EventType::PolyPressure, 0, 60, 44 } };
    edit::addClip (c.project, strings, clip);
    const Id ride = edit::addTrack (c.project, TrackKind::Track, "Dynamics Ride");
    auto only = midiClip (0, PPQ * 4);
    only.midi.events = { { 0, EventType::Controller, 0, 1, 10 }, { PPQ * 2, EventType::Controller, 0, 1, 99 } };
    edit::addClip (c.project, ride, only);
    const auto wanted = clip.midi.events;

    const auto f = scratch().getChildFile ("all.mid");
    f.deleteFile();
    CHECK (c.exportMidi (f));
    c.project = Project();
    c.project.tracks.clear();
    CHECK (c.importFile (f, 0, 0));
    CHECK_EQ (c.project.tracks.size(), size_t (2));
    if (c.project.tracks.size() != 2) return;
    CHECK_EQ (c.project.tracks[0].name, std::string ("Strings"));
    CHECK_EQ (c.project.tracks[1].name, std::string ("Dynamics Ride"));
    const auto& back = c.project.tracks[0].clips().front();
    CHECK_EQ (back.midi.notes.size(), size_t (2));
    CHECK_EQ (back.midi.events.size(), wanted.size());
    for (auto e : wanted)
    {
        e.tick += PPQ * 4 - back.start;
        CHECK (std::find (back.midi.events.begin(), back.midi.events.end(), e) != back.midi.events.end());
    }
    CHECK_EQ (c.project.tracks[1].clips().front().midi.events.size(), size_t (2));
}

TEST ("review (0220): a MIDI file holds what's heard: no muted notes, none past a loop's end, a controller before the note it's for")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.project.tracks.clear();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Lead");
    auto clip = midiClip (0, PPQ * 4);
    clip.loopLength = PPQ * 2;
    clip.midi.notes = { note (0, PPQ, 60), note (PPQ, PPQ * 3, 62), note (PPQ * 3, PPQ, 64), note (0, PPQ, 72) };
    clip.midi.notes[3].muted = true;
    clip.midi.events = { { PPQ, EventType::Controller, 0, 1, 80 }, { PPQ * 3, EventType::Controller, 0, 1, 5 } };
    edit::addClip (c.project, t, clip);
    const auto f = scratch().getChildFile ("heard.mid");
    f.deleteFile();
    CHECK (c.exportMidi (f));
    kf::FileInputStream in (f);
    kf::midi::MidiFile mf;
    CHECK (mf.readFrom (in));
    CHECK_EQ (mf.getNumTracks(), 2);
    if (mf.getNumTracks() != 2) return;
    auto seq = *mf.getTrack (1);
    seq.updateMatchedPairs();
    std::vector<std::pair<int, int>> notes, controllers;   // where, and which
    int lastWheelAt = -1;
    bool wheelFirst = true;
    for (int i = 0; i < seq.getNumEvents(); ++i)
    {
        const auto& m = seq.getEventPointer (i)->message;
        const int at = (int) m.getTimeStamp();
        if (m.isController()) { controllers.push_back ({ at, m.getControllerValue() }); lastWheelAt = at; }
        if (m.isNoteOn())
        {
            notes.push_back ({ at, m.getNoteNumber() });
            if (m.getNoteNumber() == 62) wheelFirst = wheelFirst && lastWheelAt == at;
            const auto off = seq.getIndexOfMatchingKeyUp (i);
            CHECK (off >= 0);
            if (off >= 0) CHECK_EQ ((int) seq.getEventPointer (off)->message.getTimeStamp() - at, (int) PPQ);   // none rings into the next pass
        }
    }
    CHECK (wheelFirst);
    CHECK (notes == (std::vector<std::pair<int, int>> { { 0, 60 }, { (int) PPQ, 62 }, { (int) PPQ * 2, 60 }, { (int) PPQ * 3, 62 } }));
    CHECK (controllers == (std::vector<std::pair<int, int>> { { (int) PPQ, 80 }, { (int) PPQ * 3, 80 } }));
}

TEST ("review (0220): an MPE track's file has each note's own bend, pressure and slide")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.project.tracks.clear();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Glide");
    c.project.track (t)->mpe = true;
    auto clip = midiClip (0, PPQ * 4);
    clip.midi.notes = { note (0, PPQ * 2, 60), note (0, PPQ * 2, 64) };
    NoteExpression e;
    e.tick = PPQ;
    e.bend = 2;
    e.pressure = 0.5f;
    e.timbre = 1.0f;
    clip.midi.notes[1].expression = { e };
    edit::addClip (c.project, t, clip);
    const auto f = scratch().getChildFile ("mpe.mid");
    CHECK (c.exportMidi (f));
    kf::FileInputStream in (f);
    kf::midi::MidiFile mf;
    CHECK (mf.readFrom (in));
    std::map<int, int> channelOf;   // pitch -> channel
    int bent = 0, slid = 0, pressed = 0;
    for (int i = 0; mf.getNumTracks() == 2 && i < mf.getTrack (1)->getNumEvents(); ++i)
    {
        const auto& m = mf.getTrack (1)->getEventPointer (i)->message;
        if (m.isNoteOn()) channelOf[m.getNoteNumber()] = m.getChannel();
        if ((int) m.getTimeStamp() != (int) PPQ) continue;
        if (m.isPitchWheel() && m.getPitchWheelValue() > 8192) bent = m.getChannel();
        if (m.isControllerOfType (74) && m.getControllerValue() == 127) slid = m.getChannel();
        if (m.isChannelPressure() && m.getChannelPressureValue() == 64) pressed = m.getChannel();
    }
    CHECK (channelOf[60] > 1 && channelOf[64] > 1 && channelOf[60] != channelOf[64]);
    CHECK_EQ (bent, channelOf[64]);
    CHECK_EQ (slid, channelOf[64]);
    CHECK_EQ (pressed, channelOf[64]);
}

TEST ("review (0220): a MIDI file that can't be written leaves the one that was there")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto folder = scratch().getChildFile ("in-the-way.mid");
    folder.deleteRecursively();
    folder.createDirectory();
    CHECK (folder.getChildFile ("kept.txt").replaceWithText ("kept"));
    CHECK (! c.exportMidi (folder));
    CHECK (c.messageIsWarning);
    CHECK (folder.getChildFile ("kept.txt").existsAsFile());
    folder.deleteRecursively();
}

//==============================================================================
// The sustain pedal, and the vibrato
namespace
{
float level (const kf::audio::Buffer<float>& b, int from, int n) { return b.getMagnitude (0, from, n); }

struct Played
{
    template <typename Device> Played (Device& d, double seconds, const std::vector<std::pair<double, kf::midi::Message>>& what, int block = 512)
        : out (2, (int) (seconds * 48000))
    {
        out.clear();
        for (int at = 0; at < out.getNumSamples(); at += block)
        {
            const int n = std::min (block, out.getNumSamples() - at);
            kf::audio::Buffer<float> b (2, n);
            b.clear();
            kf::midi::Buffer m;
            for (auto& [when, msg] : what)
                if (const int s = (int) std::llround (when * 48000); s >= at && s < at + n) m.addEvent (msg, s - at);
            d.processBlock (b, m);
            for (int ch = 0; ch < 2; ++ch) out.copyFrom (ch, at, b, ch, 0, n);
        }
    }
    float at (double seconds) const { return level (out, (int) (seconds * 48000), 2400); }
    kf::audio::Buffer<float> out;
};
using M = kf::midi::Message;

File tone (double seconds)
{
    const auto f = scratch().getChildFile ("tone.wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, (int) (seconds * 48000));
    for (int i = 0; i < b.getNumSamples(); ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.5f * std::sin ((float) i * 0.05f));
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = 2;
    o.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, o)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}

template <typename Device> void pedalHolds (Device& d)
{
    // Held by the pedal after the key's let go, until the pedal is.
    const Played held (d, 3.0, { { 0.0, M::controllerEvent (1, 64, 127) }, { 0.1, M::noteOn (1, 60, (std::uint8_t) 100) }, { 0.5, M::noteOff (1, 60) },
                                 { 1.5, M::controllerEvent (1, 64, 0) } });
    CHECK (held.at (1.3) > 0.02f);
    CHECK (held.at (2.9) < 0.001f);
    // The key still down as the pedal comes up: it goes on.
    const Played down (d, 3.0, { { 0.0, M::controllerEvent (1, 64, 127) }, { 0.1, M::noteOn (1, 60, (std::uint8_t) 100) },
                                 { 0.5, M::controllerEvent (1, 64, 0) }, { 1.5, M::noteOff (1, 60) } });
    CHECK (down.at (1.3) > 0.02f);
    CHECK (down.at (2.9) < 0.001f);
    // Below half way is up; and the pedal down after a key's let go doesn't bring it back.
    const Played half (d, 2.0, { { 0.0, M::controllerEvent (1, 64, 63) }, { 0.1, M::noteOn (1, 60, (std::uint8_t) 100) }, { 0.4, M::noteOff (1, 60) },
                                 { 1.6, M::controllerEvent (1, 64, 127) }, { 1.9, M::controllerEvent (1, 64, 0) } });
    CHECK (half.at (1.7) < 0.001f);
}
} // namespace

TEST ("review (0220): Kalibre Synth holds its notes while the sustain pedal is down")
{
    KalibreSynth s;
    s.prepareToPlay (48000, 512);
    s.parameter (KalibreSynth::AS).setValueNotifyingHost (1.0f);
    s.parameter (KalibreSynth::AR).setValueNotifyingHost (0.2f);
    pedalHolds (s);
}

TEST ("review (0220): Kalibre Sampler holds its notes while the sustain pedal is down")
{
    KalibreSampler s;
    s.prepareToPlay (48000, 512);
    String error;
    CHECK (s.load (tone (4.0), error));
    s.parameter (KalibreSampler::S).setValueNotifyingHost (1.0f);
    s.parameter (KalibreSampler::R).setValueNotifyingHost (0.2f);
    pedalHolds (s);
}

TEST ("review (0220): stopping while the pedal is down stops the notes it holds, their keys already up")
{
    PluginManager plugins;
    Engine engine (plugins);
    Card card;
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Piano");
    edit::addDevice (c.project, t, synthRef(), DeviceRole::Instrument);
    auto clip = midiClip (0, PPQ * 16);
    clip.midi.events = { { 0, EventType::Controller, 0, 64, 127 } };
    clip.midi.notes = { note (0, PPQ / 2, 60) };
    edit::addClip (c.project, t, clip);
    c.refresh();
    engine.audioDeviceAboutToStart (&card);
    kf::messages::runDispatchLoopUntil (20);
    c.refresh();
    const auto run = [&] (double seconds)
    {
        kf::audio::Buffer<float> in (2, 512), out (2, 512), last (2, 512);
        in.clear();
        for (int b = 0; b < (int) (seconds * 48000 / 512); ++b)
        {
            const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
            engine.audioDeviceIOCallback (ins, 2, outs, 2, 512);
            for (int ch = 0; ch < 2; ++ch) last.copyFrom (ch, 0, out, ch, 0, 512);
        }
        return last.getMagnitude (0, 0, 512);
    };
    engine.play();
    CHECK (run (1.0) > 0.001f);   // the key's been up three quarters of a second
    engine.stop();
    CHECK (run (4.0) < 0.0001f);
}

TEST ("review (0220): Kalibre Synth's vibrato is the same whatever the buffer size, and moves smoothly")
{
    const auto played = [] (int block)
    {
        KalibreSynth s;
        s.prepareToPlay (48000, block);
        s.parameter (KalibreSynth::Noise).setValueNotifyingHost (0.0f);
        return Played (s, 1.0, { { 0.0, M::controllerEvent (1, 1, 127) }, { 0.0, M::noteOn (1, 57, (std::uint8_t) 100) } }, block).out;
    };
    const auto small = played (16), big = played (2048);
    float worst = 0;
    for (int i = 0; i < small.getNumSamples(); ++i) worst = std::max (worst, std::abs (small.getSample (0, i) - big.getSample (0, i)));
    CHECK (worst < 1.0e-4f);
}

//==============================================================================
// Sound that isn't a number
namespace
{
struct Broken
{
    explicit Broken (const char* device)
    {
        c.project = Project();
        track = edit::addTrack (c.project, TrackKind::Track, "Bad");
        good = edit::addTrack (c.project, TrackKind::Track, "Good");
        const auto f = tone (4.0);
        for (auto t : { track, good })
        {
            Clip a;
            a.kind = Clip::Kind::Audio;
            a.length = PPQ * 8;
            a.audio.file = f.getFullPathName().toStdString();
            a.audio.sourceLength = 4.0;
            edit::addClip (c.project, t, a);
        }
        PluginRef ref;
        ref.format = "Kalibre";
        ref.identifier = device;
        ref.name = "Bad Filter";
        dev = edit::addDevice (c.project, track, ref, DeviceRole::AudioFx);
        c.refresh();
        engine.audioDeviceAboutToStart (&card);
        kf::messages::runDispatchLoopUntil (20);
        c.refresh();
        for (int tries = 0; tries < 200 && ! engine.cache.forClip (c.project.track (track)->clips().front(), c.project.tempo, scratch()); ++tries) kf::Thread::sleep (20);
        c.refresh();
        engine.play();
    }
    // Plays, the app's timer coming round as it goes. How loud the last tenth of a second was, or -1
    // if anything that isn't a number came out at all.
    float play (double seconds)
    {
        kf::audio::Buffer<float> in (2, 512), out (2, 512);
        in.clear();
        float loud = 0;
        const int blocks = (int) (seconds * 48000 / 512);
        loudest = 0;
        for (int b = 0; b < blocks; ++b)
        {
            const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
            engine.audioDeviceIOCallback (ins, 2, outs, 2, 512);
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) if (! std::isfinite (out.getSample (ch, i))) return -1;
            loudest = std::max ({ loudest, out.getMagnitude (0, 0, 512), out.getMagnitude (1, 0, 512) });
            if (b >= blocks - 10) loud = std::max (loud, out.getMagnitude (0, 0, 512));
            if (b % 8 == 7) kf::messages::runDispatchLoopUntil (5);
        }
        return loud;
    }
    PluginManager plugins;
    Engine engine { plugins };
    Card card;
    Controller c { engine };
    Id track = 0, good = 0, dev = 0;
    float loudest = 0;   // anywhere in what was last played
};
} // namespace

TEST ("review (0220): a device that puts out what isn't a number is silenced, not the song; reset, it plays again, and it's said")
{
    Broken b ("test-broken:24000");
    const float before = b.play (0.4);
    CHECK (before > 0.1f);
    const float after = b.play (1.0);
    CHECK (std::abs (after - before) < before * 0.05f);   // both tracks again
    CHECK (b.c.messageIsWarning);
    CHECK (b.c.message.contains ("Bad Filter"));
}

TEST ("review (0220): one that keeps doing it stays silent, the rest going on, and Load Again is offered")
{
    Broken b ("test-broken:24000:always");
    const float before = b.play (0.4);
    const float after = b.play (1.5);
    CHECK (after > before * 0.4f && after < before * 0.6f);   // the good track alone
    CHECK (b.c.message.contains ("Bad Filter"));
    CHECK_EQ (b.c.messageAction, String ("Load Again"));
}

TEST ("review (0220): an export goes on past a device that breaks, and has nothing in it that isn't a number")
{
    Broken b ("test-broken:24000");
    b.engine.stop();
    const auto f = scratch().getChildFile ("broken.wav");
    f.deleteFile();
    Engine::RenderOptions o;
    o.end = 3.0;
    o.bitDepth = 32;
    o.dither = false;
    CHECK (b.c.exportAudio (f, o, false));
    auto r = kf::audio::Reader::open (f);
    CHECK (r != nullptr);
    if (! r) return;
    kf::audio::Buffer<float> got (2, (int) r->lengthInSamples);
    r->read (got.getArrayOfWritePointers(), 2, 0, got.getNumSamples());
    bool numbers = true;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < got.getNumSamples(); ++i) numbers = numbers && std::isfinite (got.getSample (ch, i));
    CHECK (numbers);
    const float early = level (got, 4800, 9600), late = level (got, 120000, 9600);
    CHECK (std::abs (early - late) < early * 0.05f);
}

//==============================================================================
// Numbers, but far too big to be sound: SINE Player's first block, now and then (0239).
TEST ("loud bursts (0239): a burst no sound could be never leaves its plug-in; the song plays on, and it's said")
{
    Broken b ("test-loud:24000");
    const float before = b.play (0.4);
    CHECK (before > 0.1f);
    const float after = b.play (1.0);
    CHECK (b.loudest < 4.0f);
    CHECK (std::abs (after - before) < before * 0.05f);   // both tracks again
    CHECK (b.c.messageIsWarning);
    CHECK (b.c.message.contains ("Bad Filter"));
    CHECK (b.c.message.contains ("loud"));
}

TEST ("loud bursts (0239): one that keeps sending them stays silent, the rest going on, and Load Again is offered")
{
    Broken b ("test-loud:24000:always");
    const float before = b.play (0.4);
    const float after = b.play (1.5);
    CHECK (b.loudest < 4.0f);
    CHECK (after > before * 0.4f && after < before * 0.6f);   // the good track alone
    CHECK (b.c.message.contains ("Bad Filter"));
    CHECK (b.c.message.contains ("loud"));
    CHECK_EQ (b.c.messageAction, String ("Load Again"));
}

TEST ("loud bursts (0239): an export has none in it, and goes on past it")
{
    Broken b ("test-loud:24000");
    b.engine.stop();
    const auto f = scratch().getChildFile ("loud.wav");
    f.deleteFile();
    Engine::RenderOptions o;
    o.end = 3.0;
    o.bitDepth = 32;
    o.dither = false;
    CHECK (b.c.exportAudio (f, o, false));
    auto r = kf::audio::Reader::open (f);
    CHECK (r != nullptr);
    if (! r) return;
    kf::audio::Buffer<float> got (2, (int) r->lengthInSamples);
    r->read (got.getArrayOfWritePointers(), 2, 0, got.getNumSamples());
    CHECK (got.getMagnitude (0, got.getNumSamples()) < 4.0f);
    const float early = level (got, 4800, 9600), late = level (got, 120000, 9600);
    CHECK (std::abs (early - late) < early * 0.05f);
}

TEST ("loud bursts (0239): sound that's only very hot, 40 dB over, is left alone")
{
    Broken b ("test-gain:40");
    CHECK (b.play (0.6) > 10.0f);
    CHECK (! b.c.messageIsWarning);
}

TEST ("loud bursts (0239): a plug-in inside a Container or an X/Y Morph that breaks is put right too, and plays again")
{
    for (const char* holder : { "container", "xy-morph" })
        for (const char* inside : { "test-loud:24000", "test-broken:24000" })
        {
            Broken b (holder);
            PluginRef ref;
            ref.format = "Kalibre";
            ref.identifier = inside;
            ref.name = "Inside";
            kf::String error;
            auto* held = b.engine.deviceInstance (b.dev);
            CHECK (held != nullptr);
            if (held == nullptr) return;
            // The device in its TimedPlugin's own, whichever it is.
            auto* container = dynamic_cast<ContainerProcessor*> (&held->get());
            auto* morph = dynamic_cast<MorphProcessor*> (&held->get());
            CHECK (container != nullptr || morph != nullptr);
            if (container != nullptr) { container->matchLoudness->setValueNotifyingHost (1.0f); CHECK (container->loadPlugin (0, ref, error)); }
            else if (morph != nullptr) { morph->x->setValueNotifyingHost (0.0f); morph->y->setValueNotifyingHost (1.0f); CHECK (morph->loadPlugin (0, ref, error)); }
            const float before = b.play (0.4);
            CHECK (before > 0.7f);   // both tracks, so the one it is on is heard
            const float after = b.play (2.0);
            CHECK (b.loudest < 4.0f);
            CHECK (std::abs (after - before) < before * 0.05f);
            CHECK (b.c.message.contains ("restarted"));
        }
}

TEST ("review (0220): a sound file with something in it that isn't a number doesn't reach the devices after it")
{
    const auto f = scratch().getChildFile ("not-a-number.wav");
    f.deleteFile();
    {
        kf::audio::Buffer<float> b (2, 48000);
        for (int i = 0; i < 48000; ++i) for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, i == 9600 ? std::numeric_limits<float>::quiet_NaN() : 0.25f);
        kf::audio::WriterOptions o;
        o.sampleRate = 48000;
        o.numChannels = 2;
        o.bitsPerSample = 32;
        kf::audio::Writer::wav (f, o)->write (b.getArrayOfReadPointers(), 2, 48000);
    }
    Broken b ("test-gain:0");
    Clip a;
    a.kind = Clip::Kind::Audio;
    a.length = PPQ * 2;
    a.audio.file = f.getFullPathName().toStdString();
    a.audio.sourceLength = 1.0;
    b.c.project.track (b.track)->clips() = {};
    b.c.project.track (b.good)->clips() = {};
    edit::addClip (b.c.project, b.track, a);
    b.c.refresh();
    for (int tries = 0; tries < 200 && ! b.engine.cache.forClip (b.c.project.track (b.track)->clips().front(), b.c.project.tempo, scratch()); ++tries) kf::Thread::sleep (20);
    b.c.refresh();
    CHECK (b.play (0.6) > 0.1f);
    CHECK (! b.c.messageIsWarning);   // no device's doing
}

//==============================================================================
// Editing with heavy plug-ins: each edit asked every one for all its settings (23 ms for a SINE
// Player, so a third of a second for sixteen).
namespace
{
struct WithPlugins
{
    WithPlugins()
    {
        PluginRef ref;
       #ifdef KALIBRE_TEST_VST3
        if (const auto found = vst3::describe (String (KALIBRE_TEST_VST3)); ! found.empty()) ref = PluginManager::refFor (found[0]);
       #endif
        there = ! ref.identifier.empty();
        c.project = Project();
        c.project.tracks.clear();
        engine.audioDeviceAboutToStart (&card);
        for (int i = 0; i < 3; ++i)
        {
            tracks.push_back (edit::addTrack (c.project, TrackKind::Track, "Strings " + std::to_string (i + 1)));
            devices.push_back (edit::addDevice (c.project, tracks.back(), ref, DeviceRole::Instrument));
        }
        c.refresh();
        kf::messages::runDispatchLoopUntil (50);
        turnFader (-1);   // new to the song: each asked once
        turnFader (-2);
    }
    void turnFader (double db) { c.apply ("Volume", [&] (Project& p) { p.track (tracks[0])->volumeDb = db; }); }
    int asks (double db) { deviceStatesAsked() = 0; turnFader (db); return deviceStatesAsked(); }
    DeviceInstance& at (size_t i) { return *engine.deviceInstance (devices[i]); }
    kf::audio::Parameter& knob (size_t i) { return *at (i).getParameters()[0]; }
    std::string kept (size_t i) { const auto* d = c.project.device (devices[i]); return d != nullptr ? d->state.str() : std::string(); }
    std::string now (size_t i) { const auto s = at (i).getStateInformation(); return kf::base64::blockToText (s.data(), s.size()); }
    // Its settings changed with nobody told, as a plug-in changes its own while it plays.
    void changeUntold (size_t i)
    {
        const float was = knob (i).getValue();
        knob (i).setValueNotifyingHost (was > 0.5f ? 0.1f : 0.9f);
        const auto other = at (i).getStateInformation();
        knob (i).setValueNotifyingHost (was);
        turnFader (-20.0 - (double) i);   // asked, and what it was is what's kept
        at (i).get().setState (other.data(), other.size());
        CHECK (now (i) != kept (i));
    }
    bool there = false;
    PluginManager plugins;
    Engine engine { plugins };
    Card card;
    Controller c { engine };
    std::vector<Id> tracks, devices;
};
} // namespace

TEST ("review (0220): an edit doesn't ask a plug-in for settings that can't have changed; one that was turned, or is open, it does")
{
    WithPlugins w;
    if (! w.there) return;
    CHECK_EQ (w.asks (-3), 0);
    CHECK_EQ (w.asks (-4), 0);
    // A knob turned, in its window or Kalibre's.
    w.knob (1).setValueNotifyingHost (w.knob (1).getValue() > 0.5f ? 0.2f : 0.8f);
    CHECK_EQ (w.asks (-5), 1);
    CHECK_EQ (w.kept (1), w.now (1));
    CHECK_EQ (w.asks (-6), 0);
    // Its window open: anything may be done there.
    auto* panel = w.at (2).createEditorAndMakeActive();
    CHECK (panel != nullptr);
    CHECK_EQ (w.asks (-7), 1);
    CHECK_EQ (w.asks (-8), 1);
    // ...and nothing changed is kept once, not again at every step (a SINE Player's settings are 80 KB).
    auto before = w.c.project;
    w.turnFader (-9);
    CHECK (w.c.project.device (w.devices[2])->state.sharesWith (before.device (w.devices[2])->state));
    delete panel;
    CHECK_EQ (w.asks (-10), 1);
    CHECK_EQ (w.asks (-11), 0);
    // Undo and redo the same.
    deviceStatesAsked() = 0;
    CHECK (w.c.undo());
    CHECK (w.c.redo());
    CHECK_EQ (deviceStatesAsked(), 0);
}

TEST ("review (0220): what a plug-in changed itself, telling nobody, is kept when it's taken away, copied or saved")
{
    WithPlugins w;
    if (! w.there) return;
    // Taken away, and brought back.
    w.changeUntold (0);
    const auto wanted = w.now (0);
    w.c.apply ("Delete Track", [&] (Project& p) { edit::removeTrack (p, w.tracks[0]); });
    CHECK (w.engine.deviceInstance (w.devices[0]) == nullptr);
    CHECK (w.c.undo());
    CHECK_EQ (w.kept (0), wanted);
    CHECK_EQ (w.now (0), wanted);
    // Switched off (unloaded), and on.
    w.changeUntold (1);
    const auto second = w.now (1);
    w.c.apply ("Off", [&] (Project& p) { p.device (w.devices[1])->active = false; });
    CHECK_EQ (w.kept (1), second);
    w.c.apply ("On", [&] (Project& p) { p.device (w.devices[1])->active = true; });
    CHECK_EQ (w.now (1), second);
    // Copied.
    w.changeUntold (2);
    const auto third = w.now (2);
    Id copy = 0;
    w.c.apply ("Copy", [&] (Project& p)
    {
        const auto from = *p.device (w.devices[2]);
        copy = edit::addDevice (p, w.tracks[2], from.plugin, DeviceRole::Instrument);
        p.device (copy)->state = from.state;
    });
    CHECK_EQ (w.c.project.device (copy)->state.str(), third);
    // Saved.
    w.changeUntold (0);
    const auto last = w.now (0);
    CHECK (w.c.saveAs (scratch().getChildFile ("untold.kalibre")));
    auto back = file::load (scratch().getChildFile ("untold.kalibre").loadFileAsString().toStdString());
    CHECK (back.has_value());
    if (back && back->device (w.devices[0]) != nullptr) CHECK_EQ (back->device (w.devices[0])->state.str(), last);
}

//==============================================================================
// A disk that fills while a file is written.
#ifndef _WIN32
#include <csignal>
#include <sys/resource.h>

namespace
{
// While it lives, no file can grow past `bytes`: what a full disk does to a file being written.
struct NoRoomPast
{
    explicit NoRoomPast (rlim_t bytes)
    {
        was = std::signal (SIGXFSZ, SIG_IGN);
        getrlimit (RLIMIT_FSIZE, &before);
        auto now = before;
        now.rlim_cur = bytes;
        setrlimit (RLIMIT_FSIZE, &now);
    }
    ~NoRoomPast() { setrlimit (RLIMIT_FSIZE, &before); std::signal (SIGXFSZ, was); }
    rlimit before {};
    void (*was) (int) = SIG_DFL;
};
} // namespace

TEST ("review (0220): an export the disk has no room for says so, whatever its format, and leaves no half a file")
{
    Broken b ("test-broken:99999999");
    b.engine.stop();
    for (const auto& [format, bits] : std::vector<std::pair<std::string, int>> { { "wav", 32 }, { "wav", 24 }, { "aiff", 16 }, { "flac", 24 }, { "mp3", 16 } })
    {
        const auto f = scratch().getChildFile ("no-room." + String (format));
        f.deleteFile();   // none there before: one that was would stay as it was (0246, TestKeepingSafe.cpp)
        const auto files = scratch().findChildFiles (File::findFiles, false).size();
        Engine::RenderOptions o;
        o.end = 3.0;
        o.format = format;
        o.bitDepth = bits;
        bool ok = true;
        {
            const NoRoomPast full (20000);
            ok = b.c.exportAudio (f, o, false);
        }
        if (ok) std::printf ("  %s %d: said it was exported\n", format.c_str(), bits);
        CHECK (! ok);
        CHECK (b.c.message.contains ("room"));
        CHECK (! f.existsAsFile());
        CHECK_EQ (scratch().findChildFiles (File::findFiles, false).size(), files);   // nor a hidden one
        CHECK (b.c.exportAudio (f, o, false));   // and with room, it's there
        CHECK (f.getSize() > 20000);
    }
}

TEST ("review (0220): sound the disk has no room for is known from the writer, in the last of it too")
{
    kf::audio::Buffer<float> buf (2, 48000);
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 48000; ++i) buf.setSample (ch, i, 0.4f * std::sin ((float) i * 0.05f));
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = 2;
    using W = kf::audio::Writer;
    for (auto [make, name, depth, quality] : { std::tuple { &W::wav, "end.wav", 24, 0 }, { &W::aiff, "end.aiff", 24, 0 }, { &W::flac, "end.flac", 24, 0 },
                                               { &W::oggVorbis, "end.ogg", 32, 5 }, { &W::opus, "end.opus", 32, 5 } })
    {
        const auto f = scratch().getChildFile (name);
        o.bitsPerSample = depth;
        o.qualityOptionIndex = quality;
        long long whole = 0;
        {
            auto w = make (f, o);
            CHECK (w != nullptr);
            if (! w) continue;
            CHECK (w->write (buf.getArrayOfReadPointers(), 2, 48000));
            CHECK (w->finish());
            CHECK (w->finish());   // asked again, the same
            whole = f.getSize();
        }
        CHECK_EQ ((long long) f.getSize(), whole);   // nothing more once it's finished
        // All but the last few bytes fit: only finishing it finds out.
        const NoRoomPast full ((rlim_t) (whole - 16));
        auto w = make (f, o);
        CHECK (w != nullptr);
        if (! w) continue;
        const bool wrote = w->write (buf.getArrayOfReadPointers(), 2, 48000);
        CHECK (! (wrote && w->finish()));
    }
}
#endif
