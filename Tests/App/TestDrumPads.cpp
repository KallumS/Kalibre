// Drum Pads (decision 0128): 128 pads, a note each; samples and plug-ins;
// volume, pan, mute, solo and choke groups; its window of sixteen; undo.
#include "Check.h"
#include "WaitUntil.h"
#include "AudioFormats.h"
#include "DeviceInstance.h"
#include "Files.h"
#include "Gain.h"
#include "Maths.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "BuiltinInstruments.h"
#include "Controller.h"
#include "DrumPadsDevice.h"
#include "Edit.h"
#include "Engine.h"
#include "PatternEditors.h"
#include "Theme.h"
#include "Held.h"   // a view in a window of Kalibre's own (0199 layer 7, piece 8, step c)

using namespace kal;
using kf::File;
using kf::String;

namespace
{
File padsFolder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("drum pads");
    f.createDirectory();
    return f;
}

// A sound: `seconds` at 48 kHz, every sample `level`.
File flat (const String& name, double seconds, float level)
{
    const auto f = padsFolder().getChildFile (name + ".wav");
    f.deleteFile();
    kf::audio::Buffer<float> b (2, (int) (seconds * 48000));
    for (int c = 0; c < 2; ++c) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, level);
    kf::audio::WriterOptions options;
    options.sampleRate = 48000;
    options.numChannels = 2;
    options.bitsPerSample = 32;
    auto w = kf::audio::Writer::wav (f, options);
    w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    return f;
}

std::string path (const File& f) { return f.getFullPathName().toStdString(); }

// Drum Pads as the engine holds them (a DeviceInstance, stage 6): the engine's calls go
// to `held`, the pads' own to `d`.
struct Pads
{
    explicit Pads (PluginManager& pm) : held (std::make_unique<DrumPadsProcessor> (pm)), d (*kfOf<DrumPadsProcessor> (&held)) {}
    DeviceInstance held;
    DrumPadsProcessor& d;
};

// One block of 512 with these notes on, at these samples.
kf::audio::Buffer<float> hit (DeviceInstance& d, std::vector<std::pair<int, int>> notesAt, int velocity = 127)
{
    kf::audio::Buffer<float> buf (2, 512);
    kf::midi::Buffer m;
    for (auto [note, at] : notesAt) m.addEvent (kf::midi::Message::noteOn (1, note, (std::uint8_t) velocity), at);
    d.processBlock (buf, m);
    return buf;
}

// The pads' tiles: the panel's children that take drops (Kalibre's own views since 0199 layer 7,
// piece 6, step 4, where they were JUCE's components carrying them: an API move).
std::vector<kf::ui::View*> tilesOf (kf::ui::View& ed)
{
    std::vector<kf::ui::View*> out;
    for (auto* ch : ed.children()) if (dynamic_cast<kf::ui::DropTarget*> (ch) != nullptr) out.push_back (ch);
    return out;
}
// A drag from within Kalibre (the Sounds tab's, the browser's), as Kalibre's own windows hand it on.
kf::ui::DragItem dragOf (const String& description, kf::draw::Point at = {})
{
    kf::ui::DragItem item;
    item.description = kf::String (description.toStdString());
    item.at = at;
    return item;
}
// Its centre to the nearest whole point, as JUCE's roundToInt (a half to the even one).
kf::draw::IntPoint centreOf (const kf::ui::View* v)
{
    const auto b = v->bounds();
    return { (int) std::nearbyint (b.x + b.w * 0.5f), (int) std::nearbyint (b.y + b.h * 0.5f) };
}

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
} // namespace

TEST ("drum pads: each of the 128 pads plays on its own note, as loud as the hit and its volume, panned (0128)")
{
    PluginManager plugins;
    Pads pads (plugins);
    auto& d = pads.d;
    auto& held = pads.held;
    held.prepareToPlay (48000, 512);
    auto k = d.kit();
    k.pads[0].sample = path (flat ("low", 0.1, 0.5f));
    k.pads[36].sample = path (flat ("kick", 0.1, 0.5f));
    k.pads[36].volumeDb = -6.0;
    k.pads[36].pan = -1.0;
    k.pads[127].sample = path (flat ("high", 0.1, 0.25f));
    d.setKit (k);
    CHECK (d.padSounds (0) && d.padSounds (36) && d.padSounds (127));
    CHECK (! d.padSounds (37));
    auto buf = hit (held, { { 36, 100 } });
    CHECK_EQ (buf.getSample (0, 99), 0.0f);
    const float want = 0.5f * kf::audio::decibelsToGain (-6.0f) * kf::sqrt2<float>;   // full left, constant power
    CHECK (std::abs (buf.getSample (0, 100) - want) < 1e-5f);
    CHECK (std::abs (buf.getSample (1, 100)) < 1e-7f);
    d.reset();
    buf = hit (held, { { 127, 0 } }, 64);
    CHECK (std::abs (buf.getSample (0, 0) - 0.25f * 64.0f / 127.0f) < 1e-6f);
    CHECK (std::abs (buf.getSample (1, 0) - 0.25f * 64.0f / 127.0f) < 1e-6f);
    d.reset();
    buf = hit (held, { { 0, 0 } });
    CHECK_EQ (buf.getSample (0, 0), 0.5f);
    // A note with no sound on its pad: nothing.
    d.reset();
    buf = hit (held, { { 60, 0 } });
    CHECK_EQ (buf.getMagnitude (0, 512), 0.0f);
}

TEST ("drum pads: a muted pad is silent; soloed pads are the only ones heard (0128)")
{
    PluginManager plugins;
    Pads pads (plugins);
    auto& d = pads.d;
    auto& held = pads.held;
    held.prepareToPlay (48000, 512);
    auto k = d.kit();
    k.pads[36].sample = path (flat ("kick", 0.1, 0.5f));
    k.pads[38].sample = path (flat ("snare", 0.1, 0.25f));
    k.pads[38].mute = true;
    d.setKit (k);
    auto buf = hit (held, { { 36, 0 }, { 38, 0 } });
    CHECK_EQ (buf.getSample (0, 10), 0.5f);          // the kick alone
    k.pads[38].mute = false;
    k.pads[38].solo = true;
    d.setKit (k);
    d.reset();
    buf = hit (held, { { 36, 0 }, { 38, 0 } });
    CHECK_EQ (buf.getSample (0, 10), 0.25f);         // the snare alone
    k.pads[36].solo = true;
    d.setKit (k);
    d.reset();
    buf = hit (held, { { 36, 0 }, { 38, 0 } });
    CHECK_EQ (buf.getSample (0, 10), 0.75f);         // both
}

TEST ("drum pads: a pad in a choke group stops the others in it, fading out in 2 ms; a pad outside it plays on (0128)")
{
    PluginManager plugins;
    Pads pads (plugins);
    auto& d = pads.d;
    auto& held = pads.held;
    held.prepareToPlay (48000, 512);
    auto k = d.kit();
    CHECK (k.pads[42].choke > 0 && k.pads[42].choke == k.pads[46].choke);
    k.pads[46].sample = path (flat ("open hat", 1.0, 0.25f));
    k.pads[42].sample = path (flat ("closed hat", 0.001, 0.0f));   // silent: what's heard is the open hat
    k.pads[49].sample = path (flat ("crash", 1.0, 0.5f));
    d.setKit (k);
    auto buf = hit (held, { { 46, 0 }, { 49, 0 }, { 42, 200 } });
    CHECK_EQ (buf.getSample (0, 199), 0.75f);
    const float during = buf.getSample (0, 230) - 0.5f;               // fading
    CHECK (during > 0.0f && during < 0.25f);
    CHECK_EQ (buf.getSample (0, 200 + 96), 0.5f);                    // 2 ms on: the crash alone
    CHECK_EQ (buf.getSample (0, 511), 0.5f);
    // The fade falls all the way: never louder later than earlier.
    for (int i = 201; i < 296; ++i) CHECK (buf.getSample (0, i) <= buf.getSample (0, i - 1));
    // Out of the group: the open hat rings on.
    k.pads[46].choke = 0;
    d.setKit (k);
    d.reset();
    buf = hit (held, { { 46, 0 }, { 42, 200 } });
    CHECK_EQ (buf.getSample (0, 400), 0.25f);
}

TEST ("drum pads: a pad can be a plug-in, sent its note on each hit; its settings are kept with the kit (0128)")
{
    PluginManager plugins;
    Pads pads (plugins);
    auto& d = pads.d;
    auto& held = pads.held;
    held.prepareToPlay (48000, 512);
    auto k = d.kit();
    k.pads[39].plugin = synthRef();
    k.pads[39].sample = path (flat ("unused", 0.1, 0.5f));   // the plug-in wins
    d.setKit (k);
    auto* synth = d.padPlugin (39);
    CHECK (synth != nullptr);
    if (! synth) return;
    CHECK (d.padSounds (39));
    synth->getParameters()[3]->setValueNotifyingHost (0.81f);
    float loudest = 0;
    for (int b = 0; b < 10; ++b)
    {
        auto buf = hit (held, b == 0 ? std::vector<std::pair<int, int>> { { 39, 0 } } : std::vector<std::pair<int, int>> {}, 110);
        loudest = std::max (loudest, buf.getMagnitude (0, 512));
    }
    CHECK (loudest > 0.01f);
    // Muted, the plug-in is silent.
    k.pads[39].mute = true;
    d.setKit (k);
    CHECK (d.padPlugin (39) == synth);   // the same instance kept
    d.reset();
    float muted = 0;
    for (int b = 0; b < 10; ++b) muted = std::max (muted, hit (held, b == 0 ? std::vector<std::pair<int, int>> { { 39, 0 } } : std::vector<std::pair<int, int>> {}).getMagnitude (0, 512));
    CHECK_EQ (muted, 0.0f);
    // Saved and opened in another: the synth there, with its setting.
    const auto state = held.getStateInformation();
    Pads later (plugins);
    auto& again = later.d;
    later.held.prepareToPlay (48000, 512);
    later.held.setStateInformation (state.data(), (int) state.size());
    CHECK (again.kit().pads[39].hasPlugin());
    CHECK (again.kit().pads[39].mute);
    CHECK (again.padPlugin (39) != nullptr);
    if (again.padPlugin (39)) CHECK (std::abs (again.padPlugin (39)->getParameters()[3]->getValue() - 0.81f) < 0.001f);
}

TEST ("drum pads: an edit is one undo step; on its track the drum grid's rows are the pads with sounds, and its clips open there (0128)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pads");
        const Id dev = edit::addDevice (c.project, t, drumPadsRef(), DeviceRole::Instrument);
        const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
        c.refresh();
        auto* d = kfOf<DrumPadsProcessor> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        if (! d) return;
        CHECK_EQ (c.deviceOf (d), dev);
        const auto steps = c.history.size();
        auto k = d->kit();
        k.pads[36].sample = path (flat ("kick", 0.1, 0.5f));
        k.pads[38].sample = path (flat ("snare", 0.1, 0.5f));
        k.pads[60].sample = path (flat ("perc", 0.1, 0.5f));
        k.pads[60].name = "Shaker Loop Hit";
        d->perform ("Pad Sample", [d, k] { d->setKit (k); });
        CHECK_EQ (c.history.size(), steps + 1);
        c.undo();
        CHECK (d->kit().pads[36].sample.empty());
        c.redo();
        CHECK (d->padSounds (60));

        const auto kit = c.drumKitOn (t);
        CHECK (kit.has_value());
        if (kit)
        {
            CHECK_EQ (kit->pads.size(), (size_t) 3);
            CHECK_EQ (kit->pads[0].note, 36);
            CHECK_EQ (kit->pads[2].name, std::string ("Shaker Loop Hit"));
        }
        c.editor = EditorKind::PianoRoll;
        c.selectClip (clip);
        CHECK (c.editor == EditorKind::Drums);
        testing::Held<DrumGrid> grid (c);   // Kalibre's own view (0197) in a window of its own (0199 layer 7, piece 8)
        grid.setSize (900, 400);
        CHECK_EQ (grid->preferredHeight(), 3 * theme::px (24) + 8 + theme::px (34));
    }
}

TEST ("drum pads: its window shows sixteen pads, the lowest at the bottom left; any of the 128 can be shown; sounds dropped on a pad play it (0128)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pads");
        const Id dev = edit::addDevice (c.project, t, drumPadsRef(), DeviceRole::Instrument);
        c.refresh();
        auto* d = kfOf<DrumPadsProcessor> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        if (! d) return;
        auto ed = testing::heldWindow (*engine.deviceInstance (dev));   // Kalibre's own window (0199 layer 7, piece 8)
        ed->setSize (1120, 300);
        auto tiles = tilesOf (**ed);
        CHECK_EQ (tiles.size(), (size_t) 16);
        if (tiles.size() != 16) return;
        auto* first = tiles[0];
        auto* last = tiles[15];
        CHECK ((first->bounds().y > last->bounds().y && first->bounds().x < last->bounds().x));   // 36 at the bottom left, 51 at the top right

        // A sound from the Sounds tab dropped on the snare (the third pad shown: 38).
        const auto steps = c.history.size();
        const auto snare = flat ("Dropped Snare", 0.2, 0.3f);
        const auto drop = dragOf ("file:" + snare.getFullPathName());
        CHECK (dynamic_cast<kf::ui::DropTarget*> (tiles[2])->interestedInDrag (drop));
        dynamic_cast<kf::ui::DropTarget*> (tiles[2])->dropped (drop);
        CHECK_EQ (String (d->kit().pads[38].sample), snare.getFullPathName());
        CHECK (d->padSounds (38));
        CHECK_EQ (c.history.size(), steps + 1);
        CHECK_EQ (d->selected, 38);

        // The top sixteen: the last pad shown is 127; three sounds from the Finder fill it and those above it, as far as there are pads.
        d->setView (200);
        CHECK_EQ (d->kit().view, 112);
        auto* fd = dynamic_cast<kf::ui::FileDropTarget*> (tiles[13]);
        CHECK (fd != nullptr);
        if (! fd) return;
        std::vector<kf::String> three;
        for (const char* n : { "a", "b", "c", "d" }) three.emplace_back (flat (n, 0.1, 0.1f).getFullPathName().toStdString());
        fd->filesDropped (three, {});
        CHECK (String (d->kit().pads[125].sample).endsWith ("a.wav"));
        CHECK (String (d->kit().pads[127].sample).endsWith ("c.wav"));
        CHECK_EQ (c.history.size(), steps + 2);
        // The view isn't an undo step, but goes with the song.
        const auto state = engine.deviceInstance (dev)->getStateInformation();
        Pads others (plugins);
        auto& other = others.d;
        others.held.setStateInformation (state.data(), (int) state.size());
        CHECK_EQ (other.kit().view, 112);

        // M and S on a tile: one undo step each.
        d->setView (36);
        (*ed)->resized();
        auto* m = buttonNamed (*tiles[0], "M");
        CHECK (m != nullptr);
        if (m) { m->triggerClick(); kf::messages::runDispatchLoopUntil (20); }
        kal::testing::waitUntil ([&] { return d->kit().pads[36].mute; });
        CHECK (d->kit().pads[36].mute);
        CHECK_EQ (c.history.size(), steps + 3);
        auto* unsolo = buttonNamed (**ed, "Unsolo All");
        CHECK (unsolo != nullptr && ! unsolo->isEnabled());
    }
}

TEST ("drum pads: Random Samples gives each of the sixteen pads shown a drum of its kind, one undo step (0128)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pads");
        const Id dev = edit::addDevice (c.project, t, drumPadsRef(), DeviceRole::Instrument);
        c.refresh();
        auto* d = kfOf<DrumPadsProcessor> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        if (! d) return;
        library::Index ix;
        for (auto* name : { "Kick 1", "Snare 1", "HH Closed", "HH Open", "Pad Long" })
        {
            const auto f = flat (name, String (name) == "Pad Long" ? 8.0 : 0.2, 0.3f);
            library::Item it;
            it.path = f.getFullPathName().toStdString();
            it.readable = true;
            it.seconds = String (name) == "Pad Long" ? 8.0 : 0.2;
            ix.items[it.path] = it;
        }
        c.soundsIndex = [&ix] { return &ix; };
        auto ed = testing::heldWindow (*engine.deviceInstance (dev));
        auto* fill = buttonNamed (**ed, "Random Samples");
        CHECK (fill != nullptr);
        if (! fill) return;
        const auto steps = c.history.size();
        fill->triggerClick();
        kf::messages::runDispatchLoopUntil (50);
        CHECK_EQ (c.history.size(), steps + 1);
        const auto& kit = d->kit();
        CHECK (String (kit.pads[36].sample).contains ("Kick"));
        CHECK (String (kit.pads[38].sample).contains ("Snare"));
        CHECK (String (kit.pads[42].sample).contains ("HH Closed"));
        CHECK (String (kit.pads[46].sample).contains ("HH Open"));
        for (auto& p : kit.pads) CHECK (! String (p.sample).contains ("Pad Long"));
        c.undo();
        CHECK (d->kit().pads[36].sample.empty());
    }
}

#include "DeviceRack.h"
#include "Window.h"

TEST ("drum pads: a sound dragged from the browser onto its window in the rack plays the pad it's let go over, handed on by the panel (the Mac's native views, 0116, 0128)")
{
    theme::LookAndFeel look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Pads");
        c.focusTrack = t;
        c.refresh();
        // The window itself takes the drop, for the pad under the point: on the Mac it's all the panel can hand on to.
        {
            DeviceInstance held (std::make_unique<DrumPadsProcessor> (plugins));   // as the engine holds it
            auto& d = *kfOf<DrumPadsProcessor> (&held);
            auto ed = testing::heldWindow (held);
            ed->setSize (1120, 300);
            auto* target = dynamic_cast<kf::ui::DropTarget*> (ed->get());
            CHECK (target != nullptr);
            auto tiles = tilesOf (**ed);
            if (target && tiles.size() == 16)
            {
                const auto snare = flat ("Window Snare", 0.1, 0.3f);
                const auto at = centreOf (tiles[2]);   // pad 38
                const auto drop = dragOf ("file:" + snare.getFullPathName(), { (float) at.x, (float) at.y });
                CHECK (target->interestedInDrag (drop));
                target->dropped (drop);
                CHECK_EQ (String (d.kit().pads[38].sample), snare.getFullPathName());
                // Between the pads: nothing.
                target->dropped (dragOf ("file:" + snare.getFullPathName(), { 2.0f, 2.0f }));
                CHECK_EQ (drumpads::sounding (d.kit()).size(), (size_t) 1);
            }
        }
        // In the rack: its panel hands the drop on.
        testing::OnScreen<DeviceRack> rack ({ 100, 100, 1400, 360 }, c);
        Id dev = 0;
        c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, drumPadsRef(), DeviceRole::Instrument); });
        kf::messages::runDispatchLoopUntil (300);   // on the Mac its window waits until the panel is on the screen
        auto* d = kfOf<DrumPadsProcessor> (engine.deviceInstance (dev));
        CHECK (d != nullptr);
        // The point is found through the views that show the window (placed and shrunk in the
        // panel's clip), as the panel will turn it back; the drop goes to the panel, as Kalibre's own window hands it on.
        auto* ownPanel = rack->panelOf (dev);
        auto* panel = ownPanel != nullptr ? dynamic_cast<kf::ui::DropTarget*> (ownPanel) : nullptr;
        DevicePanel* ed = d != nullptr ? engine.deviceInstance (dev)->getActiveEditor() : nullptr;
        CHECK (panel != nullptr);
        CHECK (ed != nullptr);
        if (panel && ed && d)
        {
            auto tiles = tilesOf (*ed);
            CHECK_EQ (tiles.size(), (size_t) 16);
            if (tiles.size() == 16)
            {
                // The kick's pad: its centre in the window's units, then in the panel.
                const auto centre = centreOf (tiles[0]);
                const kf::draw::Point c { (float) centre.x, (float) centre.y };
                const auto inTop = kf::ui::Window::toWindow (*ed, { c.x, c.y });
                const auto panelTop = kf::ui::Window::toWindow (*ownPanel, { 0.0f, 0.0f });
                const kf::draw::IntPoint at { (int) std::nearbyint (inTop.x - panelTop.x), (int) std::nearbyint (inTop.y - panelTop.y) };
                const auto wav = flat ("Rack Kick", 0.1, 0.3f);
                const auto drop = dragOf ("file:" + wav.getFullPathName(), { (float) at.x, (float) at.y });
                CHECK (panel->interestedInDrag (drop));
                panel->dropped (drop);
                CHECK_EQ (String (d->kit().pads[36].sample), wav.getFullPathName());
            }
        }
    }
}
