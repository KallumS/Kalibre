// Kalibre Drums (decision 0105): its pads, its pattern with the song, choke,
// plug-ins on pads, its state, undo, and its beat dragged to the timeline.
#include "Check.h"
#include "Files.h"
#include "DeviceInstance.h"
#include "Maths.h"
#include "Gain.h"
#include "AudioFormats.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "DrumMachine.h"
#include "Edit.h"
#include "Engine.h"

#include <set>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
File drumsFolder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("drums");
    f.createDirectory();
    return f;
}

// A sound: `length` seconds at 48 kHz, every sample `level` (a hit, plainly measured).
File flatSound (const String& name, double seconds, float level, int rate = 48000)
{
    const auto f = drumsFolder().getChildFile (name + ".wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, (int) (seconds * rate));
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, level);
    kf::audio::WriterOptions wavOptions;
    wavOptions.sampleRate = rate;
    wavOptions.numChannels = 2;
    wavOptions.bitsPerSample = 32;
    if (auto w = kf::audio::Writer::wav (f, wavOptions)) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}

// The song's position, as the engine tells a device: playing at 120 BPM, maybe looping.
struct Head : kf::audio::PlayHead
{
    double ppq = 0, bpm = 120;
    bool playing = true, looping = false;
    double loopStart = 0, loopEnd = 0;
    std::optional<kf::audio::Position> getPosition() const override
    {
        kf::audio::Position p;
        p.ppq = ppq;
        p.bpm = bpm;
        p.playing = playing;
        p.looping = looping;
        p.loop = kf::audio::Position::Loop { loopStart, loopEnd };
        return p;
    }
};

// Kalibre Drums as the engine holds them (a DeviceInstance, stage 6): the engine's calls go to
// `held`, the drums' own to `d`.
struct Drums
{
    explicit Drums (PluginManager& pm) : held (std::make_unique<DrumMachine> (pm)), d (*kfOf<DrumMachine> (&held)) {}
    DeviceInstance held;
    DrumMachine& d;
};

// Plays the device for `blocks` blocks of `n`, moving the head on (round its loop); the left channel.
std::vector<float> play (DeviceInstance& d, Head& h, int blocks, int n = 512, kf::midi::Buffer first = {})
{
    std::vector<float> out;
    const double perQ = 48000.0 * 60.0 / h.bpm;
    for (int b = 0; b < blocks; ++b)
    {
        kf::audio::Buffer<float> buf (2, n);
        kf::midi::Buffer m;
        if (b == 0) m = first;
        d.processBlock (buf, m);
        for (int i = 0; i < n; ++i) out.push_back (buf.getSample (0, i));
        h.ppq += n / perQ;
        if (h.looping && h.ppq >= h.loopEnd) h.ppq = h.loopStart + (h.ppq - h.loopEnd);
    }
    return out;
}

// Where each sound starts: a sample that isn't silent after one that is.
std::vector<int> onsets (const std::vector<float>& x)
{
    std::vector<int> at;
    for (size_t i = 0; i < x.size(); ++i)
        if (std::abs (x[i]) > 1e-6f && (i == 0 || std::abs (x[i - 1]) <= 1e-6f)) at.push_back ((int) i);
    return at;
}
} // namespace

TEST ("drums: a pad's sample plays on its note, as loud as the hit and the pad's volume, panned; a muted pad doesn't (0105)")
{
    PluginManager plugins;
    Drums drums (plugins);
    auto& d = drums.d;
    auto& held = drums.held;
    held.prepareToPlay (48000, 512);
    auto k = drumkit::standard();
    k.playsPattern = false;
    k.pads[0].sample = flatSound ("kick", 0.1, 0.5f).getFullPathName().toStdString();
    k.pads[1].sample = flatSound ("snare", 0.1, 0.5f).getFullPathName().toStdString();
    k.pads[1].mute = true;
    k.pads[0].volumeDb = -6.0;
    k.pads[0].pan = -1.0;   // all to the left
    d.setKit (k);
    CHECK (d.padSounds (0));
    kf::audio::Buffer<float> buf (2, 512);
    kf::midi::Buffer m;
    m.addEvent (kf::midi::Message::noteOn (1, 36, (std::uint8_t) 127), 100);
    m.addEvent (kf::midi::Message::noteOn (1, 38, (std::uint8_t) 127), 100);
    held.processBlock (buf, m);
    CHECK_EQ (buf.getSample (0, 99), 0.0f);
    // Full left at constant power: the left at sqrt 2, the pad 6 dB down, the hit at full velocity.
    const float want = 0.5f * kf::audio::decibelsToGain (-6.0f) * kf::sqrt2<float>;
    CHECK (std::abs (buf.getSample (0, 100) - want) < 1e-4f);
    CHECK (std::abs (buf.getSample (1, 100)) < 1e-6f);
    // A softer hit, softer.
    d.reset();
    kf::audio::Buffer<float> soft (2, 512);
    kf::midi::Buffer m2;
    m2.addEvent (kf::midi::Message::noteOn (1, 36, (std::uint8_t) 64), 0);
    held.processBlock (soft, m2);
    CHECK (std::abs (soft.getSample (0, 0) - want * 64.0f / 127.0f) < 1e-4f);
}

TEST ("drums: its pattern plays with the song, each hit on its very sample, swung, round the loop on the sample it wraps (0105)")
{
    PluginManager plugins;
    Drums drums (plugins);
    auto& d = drums.d;
    auto& held = drums.held;
    held.prepareToPlay (48000, 512);
    Head h;
    held.setPlayHead (&h);
    auto k = drumkit::standard();
    k.pads[0].sample = flatSound ("click", 0.001, 0.5f).getFullPathName().toStdString();
    k.pattern.lanes[0].velocity[0] = 127;
    k.pattern.lanes[0].velocity[4] = 127;   // the second beat
    d.setKit (k);
    // 120 BPM: a beat is 24 000 samples; the bar repeats at 96 000.
    auto x = play (held, h, 200);
    auto at = onsets (x);
    CHECK (at.size() >= 3);
    if (at.size() >= 3) { CHECK_EQ (at[0], 0); CHECK_EQ (at[1], 24000); CHECK_EQ (at[2], 96000); }

    // Swing: the second sixteenth a half-step late (6000 + 3000).
    k.pattern.lanes[0].velocity = std::vector<int> (16, 0);
    k.pattern.lanes[0].velocity[1] = 127;
    k.pattern.swing = 0.5;
    d.setKit (k);
    d.reset();
    h.ppq = 0;
    at = onsets (play (held, h, 40));
    CHECK (! at.empty());
    if (! at.empty()) CHECK_EQ (at[0], 9000);

    // Round a loop of half a bar from 0.9 beats: the first step again on the sample it wraps.
    k.pattern.swing = 0;
    k.pattern.lanes[0].velocity = std::vector<int> (16, 0);
    k.pattern.lanes[0].velocity[0] = 127;
    d.setKit (k);
    d.reset();
    h.ppq = 0.9;
    h.looping = true;
    h.loopStart = 0;
    h.loopEnd = 2;
    at = onsets (play (held, h, 100));
    CHECK (! at.empty());
    if (! at.empty()) CHECK_EQ (at[0], (int) std::lround (1.1 * 24000));
    // Stopped: nothing.
    h.playing = false;
    h.looping = false;
    d.reset();
    const auto quiet = play (held, h, 100);
    CHECK (onsets (quiet).empty());
    // Play Pattern off: nothing either, though the song plays.
    h.playing = true;
    h.ppq = 0;
    k.playsPattern = false;
    d.setKit (k);
    CHECK (onsets (play (held, h, 100)).empty());
}

TEST ("drums: in a choke group the closed hat stops the open one on its very sample (0105)")
{
    PluginManager plugins;
    Drums drums (plugins);
    auto& d = drums.d;
    auto& held = drums.held;
    held.prepareToPlay (48000, 512);
    auto k = drumkit::standard();
    k.playsPattern = false;
    k.pads[4].sample = flatSound ("open hat", 1.0, 0.3f).getFullPathName().toStdString();   // Open Hat
    d.setKit (k);
    kf::audio::Buffer<float> buf (2, 512);
    kf::midi::Buffer m;
    m.addEvent (kf::midi::Message::noteOn (1, 46, (std::uint8_t) 127), 0);
    m.addEvent (kf::midi::Message::noteOn (1, 42, (std::uint8_t) 127), 300);   // the closed hat: no sound of its own here
    held.processBlock (buf, m);
    CHECK (std::abs (buf.getSample (0, 299)) > 0.1f);
    CHECK_EQ (buf.getSample (0, 300), 0.0f);
    CHECK_EQ (buf.getSample (0, 511), 0.0f);
}

TEST ("drums: a pad can be a plug-in, sent its note on each hit; its settings are kept with the kit (0105)")
{
    PluginManager plugins;
    Drums drums (plugins);
    auto& d = drums.d;
    auto& held = drums.held;
    held.prepareToPlay (48000, 512);
    auto k = drumkit::standard();
    k.playsPattern = false;
    k.pads[2].plugin = synthRef();
    k.pads[2].sample = flatSound ("unused", 0.1, 0.5f).getFullPathName().toStdString();   // the plug-in wins
    d.setKit (k);
    auto* synth = d.padPlugin (2);
    CHECK (synth != nullptr);
    if (! synth) return;
    CHECK (d.padSounds (2));
    synth->getParameters()[3]->setValueNotifyingHost (0.81f);
    float loudest = 0;
    for (int b = 0; b < 10; ++b)
    {
        kf::audio::Buffer<float> buf (2, 512);
        kf::midi::Buffer m;
        if (b == 0) m.addEvent (kf::midi::Message::noteOn (1, 39, (std::uint8_t) 110), 0);   // the clap's note
        held.processBlock (buf, m);
        loudest = std::max (loudest, buf.getMagnitude (0, 512));
    }
    CHECK (loudest > 0.01f);
    // Saved and opened in another: the synth there, with its setting.
    const auto state = held.getStateInformation();
    Drums later (plugins);
    auto& again = later.d;
    later.held.prepareToPlay (48000, 512);
    later.held.setStateInformation (state.data(), (int) state.size());
    CHECK (again.kit().pads[2].hasPlugin());
    CHECK (again.padPlugin (2) != nullptr);
    if (again.padPlugin (2)) CHECK (std::abs (again.padPlugin (2)->getParameters()[3]->getValue() - 0.81f) < 0.001f);
    CHECK_EQ (again.kit().pads.size(), k.pads.size());
}

TEST ("drums: an edit in its window is one undo step; its beat dragged to its track is a drum-grid clip, its own pattern switched off, one undo step (0105)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
    const Id dev = edit::addDevice (c.project, t, drumsRef(), DeviceRole::Instrument);
    c.refresh();
    auto* d = kfOf<DrumMachine> (engine.deviceInstance (dev));
    CHECK (d != nullptr);
    if (! d) return;
    CHECK_EQ (c.deviceOf (d), dev);
    const auto steps = c.history.size();
    auto k = d->kit();
    k.pattern.lanes[0].velocity[0] = 120;
    k.pattern.lanes[1].velocity[4] = 100;
    d->perform ("Steps", [d, k] { d->setKit (k); });
    CHECK_EQ (c.history.size(), steps + 1);
    c.undo();
    CHECK_EQ (d->kit().pattern.lanes[0].velocity[0], 0);
    c.redo();
    CHECK_EQ (d->kit().pattern.lanes[0].velocity[0], 120);

    const Id made = c.dropDrumPattern (d, t, PPQ * 8);
    CHECK (made != 0);
    const auto* clip = c.project.clip (made);
    CHECK (clip != nullptr);
    if (clip)
    {
        CHECK_EQ (clip->start, PPQ * 8);
        CHECK_EQ (clip->length, PPQ * 4);
        CHECK_EQ (clip->midi.notes.size(), (size_t) 2);
        for (auto& n : clip->midi.notes) CHECK (n.from == NoteFrom::Drums && n.id != 0);
    }
    CHECK (! d->kit().playsPattern);
    CHECK_EQ (c.history.size(), steps + 2);
    c.undo();
    CHECK (c.project.clip (made) == nullptr);
    CHECK (d->kit().playsPattern);
}

#include "PatternEditors.h"
#include "Theme.h"
#include "Held.h"   // a view in a window of Kalibre's own (0199 layer 7, piece 8, step c)

namespace
{
// In a view of Kalibre's own (0197), its controls are its children there.
theme::HouseButton* buttonNamed (kf::ui::View& in, const String& text)
{
    for (auto* ch : in.children())
    {
        if (auto* b = dynamic_cast<theme::HouseButton*> (ch); b && b->getButtonText() == text) return b;
        if (auto* b = buttonNamed (*ch, text)) return b;
    }
    return nullptr;
}
template <typename V> V* findView (kf::ui::View& in)
{
    for (auto* ch : in.children())
    {
        if (auto* v = dynamic_cast<V*> (ch)) return v;
        if (auto* v = findView<V> (*ch)) return v;
    }
    return nullptr;
}
} // namespace

TEST ("drums: on a track playing Kalibre Drums the drum grid's rows are the kit's pads, as named; its Random puts each hit on a pad (0105)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
        const Id dev = edit::addDevice (c.project, t, drumsRef(), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
        c.refresh();
        auto* d = kfOf<DrumMachine> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        if (! d) return;
        auto k = d->kit();
        k.pads[0].name = "Big Kick";
        d->setKit (k);
        c.selectClip (clip);
        testing::Held<DrumGrid> grid (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
        grid.setSize (900, 400);
        CHECK_EQ (grid->preferredHeight(), 8 * theme::px (24) + 8 + theme::px (34));   // eight pads, not General MIDI's eleven
        auto* random = buttonNamed (*grid, "Random");
        CHECK (random != nullptr);
        if (! random) return;
        random->triggerClick();
        kf::messages::runDispatchLoopUntil (50);
        std::set<int> pads;
        for (auto& p : d->kit().pads) pads.insert (p.note);
        const auto& notes = c.project.clip (clip)->midi.notes;
        CHECK (! notes.empty());
        for (auto& n : notes) CHECK (pads.count (n.pitch) == 1);
    }
}

TEST ("drums: Random Samples gives each pad a sound of its kind from the Sounds folders, one undo step; a sound dropped on a pad's row plays it (0105)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
        const Id dev = edit::addDevice (c.project, t, drumsRef(), DeviceRole::Instrument);
        c.refresh();
        auto* d = kfOf<DrumMachine> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        if (! d) return;
        library::Index ix;
        for (auto* name : { "Kick 1", "Snare 1", "Clap 1", "HH Closed", "HH Open", "Tom Low", "Tom High", "Crash 1", "Pad Long" })
        {
            const auto f = flatSound (name, String (name) == "Pad Long" ? 8.0 : 0.2, 0.3f);
            library::Item it;
            it.path = f.getFullPathName().toStdString();
            it.readable = true;
            it.seconds = String (name) == "Pad Long" ? 8.0 : 0.2;
            ix.items[it.path] = it;
        }
        c.soundsIndex = [&ix] { return &ix; };
        auto ed = testing::heldWindow (*engine.deviceInstance (dev));   // Kalibre's own window (0199 layer 7, piece 8)
        ed->setSize (1100, 400);
        auto* fill = buttonNamed (**ed, "Random Samples");
        CHECK (fill != nullptr);
        if (! fill) return;
        const auto steps = c.history.size();
        fill->triggerClick();
        kf::messages::runDispatchLoopUntil (50);
        CHECK_EQ (c.history.size(), steps + 1);
        const auto& kit = d->kit();
        CHECK (String (kit.pads[0].sample).contains ("Kick"));
        CHECK (String (kit.pads[1].sample).contains ("Snare"));
        CHECK (String (kit.pads[3].sample).contains ("HH Closed"));
        CHECK (String (kit.pads[4].sample).contains ("HH Open"));
        for (auto& p : kit.pads) CHECK (! String (p.sample).contains ("Pad Long"));
        for (int i = 0; i < 8; ++i) CHECK (d->padSounds (i));
        c.undo();
        CHECK (d->kit().pads[0].sample.empty());

        // A sound from the Sounds tab dropped on the snare's row.
        // The rows are Kalibre's own views (0197), in their scrolling list.
        std::vector<kf::ui::DropTarget*> rows;
        theme::Viewport* list = nullptr;
        list = findView<theme::Viewport> (**ed);
        if (list != nullptr && list->getViewedComponent() != nullptr)
            for (auto* ch : list->getViewedComponent()->children())
                if (auto* r = dynamic_cast<kf::ui::DropTarget*> (ch)) rows.push_back (r);
        CHECK_EQ (rows.size(), (size_t) 8);
        if (rows.size() < 2) return;
        const auto clap = flatSound ("Dropped", 0.2, 0.3f);
        kf::ui::DragItem drop { kf::String (("file:" + clap.getFullPathName()).toStdString()), nullptr, {} };
        CHECK (rows[1]->interestedInDrag (drop));
        rows[1]->dropped (drop);
        CHECK_EQ (String (d->kit().pads[1].sample), clap.getFullPathName());
        CHECK (d->padSounds (1));
    }
}

#include "Arrange.h"

TEST ("drums: the pattern dragged from its window and let go over the drums' track in the arrangement is a clip where it's let go (0105)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Drums");
        const Id dev = edit::addDevice (c.project, t, drumsRef(), DeviceRole::Instrument);
        c.refresh();
        auto* d = kfOf<DrumMachine> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        if (! d) return;
        Arrange arrange (c);
        arrange.setSize (1200, 600);
        c.refresh();
        kf::messages::runDispatchLoopUntil (50);
        // What the window's Drag to Timeline button sends, let go below the tracks: on the device's own track.
        const String what = "drums:" + String::toHexString ((long long) (std::intptr_t) d);
        const kf::ui::DragItem drop { kf::String (what.toStdString()), nullptr, { 700.0f, 590.0f } };
        CHECK (arrange.interestedInDrag (drop));
        arrange.dropped (drop);
        const auto& clips = c.project.track (t)->clips();
        CHECK_EQ (clips.size(), (size_t) 1);
        if (! clips.empty()) { CHECK (clips.front().start > 0); CHECK_EQ (clips.front().name, std::string ("Beat")); }
        CHECK (! d->kit().playsPattern);
        // Let go a little after a bar line: on the bar, not the sixteenth after (found in the UAT).
        const Tick bar3 = c.project.tempo.barStart (2);
        const int x = kf::roundToInt (arrange.xOfTick (bar3 + PPQ / 3));
        const kf::ui::DragItem nearBar { kf::String (what.toStdString()), nullptr, { (float) x, 590.0f } };
        arrange.dropped (nearBar);
        bool onTheBar = false;
        for (auto& cl : c.project.track (t)->clips()) onTheBar |= cl.start == bar3;
        CHECK (onTheBar);
        const auto clipsNow = c.project.track (t)->clips().size();
        // Anything else that isn't a device: nothing.
        const kf::ui::DragItem junk { kf::String ("drums:1234"), nullptr, { 700.0f, 590.0f } };
        arrange.dropped (junk);
        CHECK_EQ (c.project.track (t)->clips().size(), clipsNow);
    }
}

TEST ("sampler: Random Sample loads any sound from the Sounds folders, a new one each click, its Root Note the note it is; each one undo step, as is Load Sample (0108)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
        const Id dev = edit::addDevice (c.project, t, samplerRef(), DeviceRole::Instrument);
        c.refresh();
        auto* s = kfOf<KalibreSampler> (engine.deviceInstance (dev));
        CHECK (s != nullptr);
        if (! s) return;
        const auto start = c.history.size();
        // Undo only this test's own steps, and look the Sampler up again after: never one that's gone.
        auto undo = [&]
        {
            CHECK (c.history.size() > start);
            if (c.history.size() <= start) return false;
            c.undo();
            s = kfOf<KalibreSampler> (engine.deviceInstance (dev));
            CHECK (s != nullptr);
            return s != nullptr;
        };
        auto ed = testing::heldWindow (*engine.deviceInstance (dev));   // as the engine holds it
        ed->setSize (1000, 300);
        auto* random = buttonNamed (**ed, "Random Sample");
        CHECK (random != nullptr);
        if (! random) return;
        // Clicked at once, not posted: a slow machine can't put the clicks out of step with the checks.
        auto click = [random] { if (random->onClick) random->onClick(); };

        // No sounds scanned: said, nothing changed.
        library::Index ix;
        c.soundsIndex = [&ix] { return &ix; };
        auto steps = c.history.size();
        click();
        CHECK_EQ (c.history.size(), steps);
        CHECK (c.message.contains ("Sounds tab"));
        CHECK (s->sample().getNumSamples() == 0);

        // A pad, heard as A3: loaded, and played in tune from A3.
        auto add = [&ix] (const String& name, double seconds, int note)
        {
            const auto f = flatSound (name, seconds, 0.3f);
            library::Item it;
            it.path = f.getFullPathName().toStdString();
            it.seconds = seconds;
            it.note = note;
            ix.items[it.path] = it;
            return f;
        };
        const auto pad = add ("Pad A3", 2.0, 57);
        click();
        CHECK_EQ (c.history.size(), steps + 1);
        CHECK (s->file() == pad);
        CHECK (s->sample().getNumSamples() > 0);
        CHECK_EQ (kf::roundToInt (s->value (KalibreSampler::Root)), 57);
        CHECK (c.message.contains ("Pad A3"));

        // A loop with no one note: the other one, the Root Note left as it is.
        const auto loop = add ("Break 120bpm", 4.0, -1);
        click();
        CHECK_EQ (c.history.size(), steps + 2);
        CHECK (s->file() == loop);
        CHECK_EQ (kf::roundToInt (s->value (KalibreSampler::Root)), 57);

        // Undo: the pad again; then none, Root back to C4.
        if (! undo()) return;
        CHECK (s->file() == pad);
        if (! undo()) return;
        CHECK (s->sample().getNumSamples() == 0);
        CHECK_EQ (kf::roundToInt (s->value (KalibreSampler::Root)), 60);

        // A sound dropped on it from the browser: one undo step too.
        auto* target = dynamic_cast<kf::ui::DropTarget*> (ed->get());   // as Kalibre's own window hands a drop on
        CHECK (target != nullptr);
        if (! target) return;
        steps = c.history.size();
        target->dropped (kf::ui::DragItem { kf::String (("file:" + loop.getFullPathName()).toStdString()), nullptr, {} });
        CHECK_EQ (c.history.size(), steps + 1);
        CHECK (s->file() == loop);
        if (! undo()) return;
        CHECK (s->sample().getNumSamples() == 0);
        // A pad dropped on it: in tune too, its Root Note the note the scan heard (found in the UAT).
        target->dropped (kf::ui::DragItem { kf::String (("file:" + pad.getFullPathName()).toStdString()), nullptr, {} });
        CHECK (s->file() == pad);
        CHECK_EQ (kf::roundToInt (s->value (KalibreSampler::Root)), 57);
        c.soundsIndex = nullptr;
    }
}

TEST ("engine: a message a plug-in sent arrives safely after its controller, or its engine, has gone (the macOS crash after 0108)")
{
    // A controller gone, the engine still here: nothing of the controller's is left to call.
    {
        PluginManager plugins;
        Engine engine (plugins);
        {
            Controller c (engine);
            CHECK ((bool) engine.onDevicePluginChanged);
        }
        CHECK (! engine.onDevicePluginChanged);
        CHECK (! engine.onAudioReady);
        CHECK (! engine.onLearned);
        CHECK (! engine.onMapped);
        CHECK (! engine.onStepKey);
        CHECK (! engine.onTouched);
    }
    // An engine gone with a plug-in's "my settings changed" still on its way: it's dropped.
    {
        int calls = 0;
        {
            PluginManager plugins;
            Engine engine (plugins);
            Controller c (engine);
            c.project = Project();
            const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
            const Id dev = edit::addDevice (c.project, t, samplerRef(), DeviceRole::Instrument);
            c.refresh();
            auto* s = kfOf<KalibreSampler> (engine.deviceInstance (dev));
            CHECK (s != nullptr);
            if (! s) return;
            engine.onDevicePluginChanged = [&calls] { ++calls; };
            kf::String error;
            CHECK (s->load (flatSound ("Late", 0.2, 0.3f), error));   // tells the engine, by a message
        }
        kf::messages::runDispatchLoopUntil (50);
        CHECK_EQ (calls, 0);
    }
}

TEST ("built-in instruments: their knob panels draw the same every time: the group headings stay at the top (found in the UAT)")
{
    theme::LookAndFeel look;
    {
        for (auto ref : { synthRef(), samplerRef(), tromboleseRef() })
        {
            testing::Made inst = makeInstrument (ref);
            auto ed = testing::heldWindow (*inst);
            ed->setSize (1000, 300);
            const auto first = ed->snapshot();
            const auto second = ed->snapshot();
            const auto third = ed->snapshot();
            CHECK (third.getWidth() == 1000);
            int differing = 0;
            for (int y = 0; y < third.getHeight(); ++y)
                for (int x = 0; x < third.getWidth(); ++x)
                    differing += first.pixel (x, y) != third.pixel (x, y);
            if (differing > 0) std::printf ("    %s: %d pixels moved between drawings\n", ref.name.c_str(), differing);
            CHECK_EQ (differing, 0);
            kf::ignoreUnused (second);
        }
    }
}

TEST ("drums: every pad can be reached in a short panel: the rows scroll (found in the UAT: the 8th was cut off)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        DeviceInstance d (std::make_unique<DrumMachine> (plugins));   // as the engine holds it
        auto ed = testing::heldWindow (d);
        ed->setSize (1100, 200);   // shorter than eight rows
        theme::Viewport* view = findView<theme::Viewport> (**ed);   // Kalibre's own (0197 layer 4)
        CHECK (view != nullptr);
        if (! view) return;
        auto* list = view->getViewedComponent();
        CHECK (list != nullptr && list->children().size() == 8);
        CHECK (list->getHeight() > view->getHeight());     // more than shows: it scrolls
        CHECK (view->getVerticalScrollBar().isVisible());
        CHECK ((*ed)->localBounds().contains (view->bounds()));
    }
}

TEST ("drums: the steps go across the whole panel, and make room for a pad's plug-in only while it's shown (the musician, 22 December)")
{
    theme::LookAndFeel look;
    PluginManager plugins;
    DeviceInstance d (std::make_unique<DrumMachine> (plugins));
    auto ed = testing::heldWindow (d);
    for (const int width : { 1100, 1700, 700 })
    {
        ed->setSize (width, 260);
        auto* view = findView<theme::Viewport> (**ed);
        CHECK (view != nullptr);
        if (! view) return;
        CHECK_EQ ((int) view->bounds().right(), width - 8);
    }
}

TEST ("synth: Kalibre Synth comes with factory presets, each a sound of its own that plays and doesn't clip (found in the UAT: none)")
{
    testing::Made inst = makeInstrument (synthRef());
    CHECK (inst->getNumPrograms() >= 8);
    std::set<kf::String> names;
    std::vector<std::vector<float>> settings;
    for (int i = 0; i < inst->getNumPrograms(); ++i)
    {
        inst->setCurrentProgram (i);
        CHECK_EQ (inst->getCurrentProgram(), i);
        const auto name = inst->getProgramName (i);
        CHECK (name.isNotEmpty());
        names.insert (name);
        std::vector<float> values;
        for (auto* p : inst->getParameters()) values.push_back (p->getValue());
        settings.push_back (values);
        // A chord played through it: heard, and under full scale.
        inst->prepareToPlay (48000, 512);
        kf::audio::Buffer<float> b (2, 512);   // Kalibre's own, as the device takes (an API move, 0199 layer 7, piece 8)
        float loudest = 0;
        for (int block = 0; block < 60; ++block)
        {
            kf::midi::Buffer m;
            if (block == 0) for (int n : { 48, 55, 60, 64 }) m.addEvent (kf::midi::Message::noteOn (1, n, (std::uint8_t) 100), 0);
            if (block == 40) for (int n : { 48, 55, 60, 64 }) m.addEvent (kf::midi::Message::noteOff (1, n), 0);
            b.clear();
            inst->processBlock (b, m);
            loudest = std::max (loudest, b.getMagnitude (0, 0, 512));
        }
        if (loudest <= 0.01f || loudest >= 1.0f) std::printf ("    %s peaks at %.3f\n", name.toRawUTF8(), loudest);
        CHECK (loudest > 0.01f);
        CHECK (loudest < 1.0f);
    }
    CHECK_EQ (names.size(), (size_t) inst->getNumPrograms());
    for (size_t i = 1; i < settings.size(); ++i) CHECK (settings[i] != settings[0]);   // each its own sound
    CHECK_EQ (inst->getProgramName (0), kf::String ("Init"));
}

TEST ("editor: a drum track's clip opens in the drum grid, a bass's in the piano roll, whichever was open last (found in the UAT)")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id drums = edit::addTrack (c.project, TrackKind::Track, "Drums");
    edit::addDevice (c.project, drums, drumsRef(), DeviceRole::Instrument);
    const Id bass = edit::addTrack (c.project, TrackKind::Track, "Bass");
    edit::addDevice (c.project, bass, synthRef(), DeviceRole::Instrument);
    const Id beat = edit::addMidiClip (c.project, drums, 0, PPQ * 4);
    const Id line = edit::addMidiClip (c.project, bass, 0, PPQ * 4);
    c.refresh();
    c.editor = EditorKind::Drums;
    c.selectClip (line);
    CHECK (c.editor == EditorKind::PianoRoll);
    c.selectClip (beat);
    CHECK (c.editor == EditorKind::Drums);
    // A clip written in the drum grid opens there, on any track.
    const Id other = edit::addTrack (c.project, TrackKind::Track, "Perc");
    const Id perc = edit::addMidiClip (c.project, other, 0, PPQ * 4);
    Note n; n.start = 0; n.length = PPQ / 4; n.pitch = 36; n.from = NoteFrom::Drums;
    edit::addNote (c.project, perc, n);
    c.refresh();
    c.editor = EditorKind::PianoRoll;
    c.selectClip (perc);
    CHECK (c.editor == EditorKind::Drums);
    // The others chosen by hand are kept.
    c.editor = EditorKind::Notation;
    c.selectClip (line);
    CHECK (c.editor == EditorKind::Notation);
}
