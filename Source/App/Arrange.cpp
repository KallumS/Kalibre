#include "Maths.h"
#include "Arrange.h"
#include "OwnMidi.h"
#include "Uikf.h"
#include "OwnTypes.h"

#include <unordered_map>
#include "OrchestraDialogs.h"
#include "TrackPresets.h"
#include "PluginMenu.h"
#include "TransientQuestion.h"
#include "WarpMenu.h"
#include "ToolPicker.h"

#include "Song.h"

#include "Comp.h"
#include "PluginManager.h"

namespace kal
{

static kf::draw::Colour trackColour (const Track& t) { return theme::trackColour (t.colour); }

//==============================================================================
TrackHeader::TrackHeader (Arrange& a, Controller& ctrl, Id track) : id (track), arrange (a), c (ctrl)
{
    for (theme::HouseButton* b : std::initializer_list<theme::HouseButton*> { &version, &io, &mute, &solo, &arm, &keep, &fold }) jucePart.add (*b);
    io.setTitle ("Inputs and Outputs");
    io.onClick = [this] { if (c.optionAdds (id)) { refreshButtons(); return; } routingMenu(); };
    jucePart.add (name);
    name.setEditable (false, true);
    name.setFont (theme::font());
    name.setInterceptsMouseClicks (false, false);
    name.onTextChange = [this]
    {
        const auto text = name.getText().toStdString();
        c.apply ("Rename Track", [this, text] (Project& p) { if (auto* t = p.track (id)) t->name = text; });
    };
    mute.setTitle ("Mute");
    solo.setTitle ("Solo");
    arm.setTitle ("Arm for Recording");
    fold.setTitle ("Fold");
    keep.setTitle ("Keep Loaded");
    keep.onClick = [this]
    {
        if (c.optionAdds (id)) { refreshButtons(); return; }
        c.apply ("Keep Loaded", [this] (Project& p) { if (auto* t = p.track (id)) t->keepLoaded = ! t->keepLoaded; });
    };
    version.setTitle ("Versions");
    // Option-click on any of them adds the track to the selection instead (decision 0053).
    mute.onClick = [this] { if (c.optionAdds (id)) { refreshButtons(); return; } c.apply ("Mute", [this] (Project& p) { if (auto* t = p.track (id)) t->mute = ! t->mute; }); };
    solo.onClick = [this] { if (c.optionAdds (id)) { refreshButtons(); return; } c.apply ("Solo", [this] (Project& p) { if (auto* t = p.track (id)) t->solo = ! t->solo; }); };
    // Click: armed for audio (red); right-click: for MIDI (blue) (decision 0064).
    arm.onClick = [this]
    {
        if (c.optionAdds (id)) { refreshButtons(); return; }
        const bool right = std::exchange (arm.right, false), shift = std::exchange (arm.shift, false);
        c.arm (id, right ? (shift ? ArmFor::MidiInput : ArmFor::Midi) : (shift ? ArmFor::Both : ArmFor::Audio));
        refreshButtons();
    };
    fold.onClick = [this] { if (c.optionAdds (id)) { refreshButtons(); return; } c.apply ("Fold", [this] (Project& p) { if (auto* t = p.track (id)) t->collapsed = ! t->collapsed; }); };
    version.onClick = [this] { if (c.optionAdds (id)) { refreshButtons(); return; } versionMenu(); };
}

// A toggle pressed with Option chose the track instead: its state goes back.
void TrackHeader::refreshButtons()
{
    if (const auto* t = c.project.track (id)) update (*t);
}

void TrackHeader::update (const Track& t)
{
    // Not while it's being typed: setting a label's text closes its editor, and the
    // arrangement refreshes just after the double-click that opened it (found in the UAT).
    if (! name.isBeingEdited()) name.setText (t.name);
    name.setFont (theme::font());
    mute.setToggleState (t.mute, false);
    solo.setToggleState (t.solo, false);
    arm.setToggleState (t.armed, false);
    // Red for audio, blue for MIDI, half each for both; "In" for MIDI input (decisions 0064, 0065).
    const auto how = t.armFor;
    arm.setOnColour (how == ArmFor::Audio || how == ArmFor::Both ? theme::armAudio : theme::armMidi,
                     how == ArmFor::Both ? std::optional<theme::Colour> (theme::armMidi) : std::nullopt);
    arm.setButtonText (t.armed && how == ArmFor::MidiInput ? "In" : "R");
    const kf::String ways = "Click: audio (red). Right-click: MIDI, as the instrument plays it (blue). Shift-click: both. Shift-right-click: MIDI as it comes in.";
    arm.setTip (! t.armed ? "Arm for recording. " + ways
                : how == ArmFor::Audio ? "Armed for audio: records the sound coming in. Click again to disarm. " + ways
                : how == ArmFor::Midi ? "Armed for MIDI: records what the instrument is played, arpeggiators and MIDI effects included. Right-click again to disarm. " + ways
                : how == ArmFor::Both ? "Armed for audio and MIDI: the sound coming in, and what the instrument is played. Shift-click again to disarm. " + ways
                                      : "Armed for MIDI input: records the notes as they come in, before any plug-in. Shift-right-click again to disarm. " + ways);
    arm.repaint();
    arm.setVisible (t.records());   // a Clip Launcher or FX track records nothing (0152, 0172)
    version.setVisible (t.holdsClips());
    version.setButtonText ("v" + kf::String (t.activeVersion + 1));
    version.setTip ("Version " + kf::String (t.activeVersion + 1) + " of " + kf::String ((int) t.versions.size())
                    + ". Click to choose another, or make a new one.");
    io.setVisible (t.kind != TrackKind::Master && ! t.isFx());   // an FX track is on the master bus (0172)
    io.setTip (routingWords (t));
    fold.setVisible (t.isFolder());
    keep.setVisible (c.mayUnload (t));
    keep.setToggleState (t.keepLoaded, false);
    keep.setTip (t.keepLoaded ? "Keep Loaded. On: this track's plug-ins are never unloaded or frozen automatically. Click to turn off."
                              : "Keep Loaded. This track's plug-ins are never unloaded or frozen automatically.");
    fold.setOpen (! t.collapsed);
    depth = c.project.depth (t.id);
    resized();
    repaint();
}

void TrackHeader::FoldButton::setOpen (bool now)
{
    if (std::exchange (told, true) && open == now) return;
    open = now;
    turn.to (open ? 1.0f : 0.0f, theme::style::slide);
}

void TrackHeader::FoldButton::paint (kf::draw::Canvas& canvas)
{
    HouseButton::paint (canvas);
    Pen g (canvas);
    theme::drawFold (g, { (float) getWidth() * 0.5f, (float) getHeight() * 0.5f }, (float) theme::px (9), turn.now(), theme::ink);
}

void TrackHeader::setWhole (int h)
{
    if (std::exchange (whole, h) != h) resized();
}

void TrackHeader::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    const auto* t = c.project.track (id);
    if (! t) return;
    const bool chosen = std::find (c.selectedTracks.begin(), c.selectedTracks.end(), id) != c.selectedTracks.end();
    g.fillAll (chosen ? theme::raised : theme::ground);
    g.setColour (trackColour (*t));
    g.fillRect (depth * theme::px (10), 0, theme::px (4), getHeight());
    if (id == c.focusTrack)
    {
        // The track being played: a bar in the accent, shape and colour.
        g.setColour (theme::accent);
        g.fillRect (getWidth() - 3, 0, 3, getHeight());
    }
    if (const auto words = footnote(); words.isNotEmpty())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (words, full().reduced (6, 2).withTrimmedLeft (depth * theme::px (10) + theme::px (t->isFolder() ? 30 : 10)),
                    kf::draw::bottomLeft, false);
    }
    if (t->delayMs != 0)
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText ((t->delayMs > 0 ? "+" : "") + ui::number (t->delayMs, 0) + " ms", full().reduced (6, 2), kf::draw::bottomRight, false);
    }
    g.setColour (theme::rule);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}

kf::String TrackHeader::footnote() const
{
    return c.trackFootnote (id);
}

void TrackHeader::resized()
{
    auto r = full().reduced (theme::px (4), theme::px (4)).withTrimmedLeft (depth * theme::px (10) + theme::px (6));
    auto top = r.removeFromTop (theme::px (theme::smallControl));
    if (fold.isVisible()) { fold.setBounds (top.removeFromLeft (theme::px (22))); top.removeFromLeft (2); }
    const int b = theme::px (22);
    for (theme::HouseButton* btn : std::initializer_list<theme::HouseButton*> { &arm, &solo, &mute, &keep })
        if (btn->isVisible()) { btn->setBounds (top.removeFromRight (b)); top.removeFromRight (2); }
    if (io.isVisible()) { io.setBounds (top.removeFromRight (theme::px (30))); top.removeFromRight (2); }
    if (version.isVisible()) { version.setBounds (top.removeFromRight (theme::px (30))); top.removeFromRight (4); }
    name.setBounds (top);
}

void TrackHeader::versionMenu()
{
    const auto* t = c.project.track (id);
    if (! t) return;
    kf::ui::Menu m;
    for (size_t i = 0; i < t->versions.size(); ++i)
        m.addItem ((int) i + 1, kf::String (t->versions[i].name.empty() ? "Version " + std::to_string (i + 1) : t->versions[i].name)
                                     + "  (" + kf::String ((int) t->versions[i].clips.size()) + " clips)",
                   true, (int) i == t->activeVersion);
    m.addSeparator();
    const bool room = (int) t->versions.size() < maxVersions;   // four at most (decision 0050)
    m.addItem (1000, "New Version", room);
    m.addItem (1001, "New Empty Version", room);
    m.addItem (1002, ui::u8 ("Rename Version\xe2\x80\xa6"));
    m.addItem (1003, "Delete This Version", t->versions.size() > 1);
    uikf::show (m, &version, [this] (int r)
    {
        if (r <= 0) return;
        if (r < 1000) { c.chooseVersion ({ id }, r - 1); return; }
        if (r == 1000) c.newVersion (id);
        if (r == 1001) { c.storeDeviceStates(); c.apply ("New Version", [this] (Project& p) { edit::newEmptyVersion (p, id); }); }
        if (r == 1002)
        {
            kf::ui::Question w ("Rename Version", {});
            w.addText ("name", own (kf::String (c.project.track (id)->version().name)));
            w.addButton ("Rename", 1, kf::ui::Question::Key::returnKey);
            w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            uikf::ask (w, [this] (int ok, const kf::ui::Question& asked)
            {
                if (ok != 1) return;
                const auto text = asked.text ("name").toStdString();
                c.apply ("Rename Version", [this, text] (Project& p)
                {
                    if (auto* t2 = p.track (id)) edit::renameVersion (p, id, t2->activeVersion, text);
                });
            });
        }
        if (r == 1003)
        {
            const int v = c.project.track (id)->activeVersion;
            c.apply ("Delete Version", [this, v] (Project& p) { edit::deleteVersion (p, id, v); });
            c.say ("Version deleted.", false, true);
        }
    });
}

void TrackHeader::showMenu()
{
    if (c.project.track (id) != nullptr) uikf::show (menu());
}

kf::ui::Menu TrackHeader::menu()
{
    kf::ui::Menu m, colours, autoModes;
    const auto* t = c.project.track (id);
    if (! t) return m;
    if (t->holdsClips())
    {
        m.addItem ("New Version", (int) t->versions.size() < maxVersions, false, [this] { c.newVersion (id); });
        if (! t->version().takes.empty())
            m.addItem (t->version().takesShown ? "Hide Takes" : "Show Takes (" + kf::String ((int) t->version().takes.size()) + ")", [this]
            {
                c.apply ("Takes", [this] (Project& p) { auto& v = p.track (id)->version(); v.takesShown = ! v.takesShown; });
            });
        m.addSeparator();
    }
    m.addItem ("Add Track", [this] { c.addTrack (TrackKind::Track); });
    m.addItem ("Add Folder", [this] { c.addTrack (TrackKind::Folder); });
    m.addItem ("Add Return", [this] { c.addTrack (TrackKind::Return); });
    m.addItem ("Add Summing Track", [this] { c.addTrack (TrackKind::Summing); });
    m.addItem ("Add Clip Launcher Track", [this] { c.addTrack (TrackKind::Launcher); });
    m.addItem ("Add FX Track", [this] { c.addTrack (TrackKind::Fx); });
    m.addItem ("Add Cue Track", c.project.cue.empty(), false, [this] { c.addTrack (TrackKind::Cue); });
    m.addItem ("Put in a Folder", [this] { c.folderFromSelection(); });
    // A folder named for a family gathers that family's tracks from outside folders (0176).
    if (t->isFolder())
        if (const auto family = presets::familyOfFolder (c.project, id); family != presets::Family::None)
            m.addItem ("Move the " + kf::String (presets::familyName (family)) + " Tracks Here", c.gatherable (id) > 0, false,
                       [this] { c.gatherIntoFolder (id); });
    if (t->parent != 0)
        m.addItem ("Take Out of Its Folder", [this]
        {
            c.apply ("Take Out of Folder", [this] (Project& p)
            {
                auto* tr = p.track (id);
                const auto* parent = tr ? p.track (tr->parent) : nullptr;
                const Id grand = parent ? parent->parent : 0;
                edit::moveTrack (p, id, 0, grand);
            });
        });
    m.addSeparator();
    m.addItem (ui::u8 ("Rename\xe2\x80\xa6"), [this] { name.showEditor(); });
    for (int i = 0; i < theme::trackColours().size(); ++i)
    {
        const auto col = theme::trackColours()[i];
        kf::ui::Menu::Item item ("Colour " + kf::String (i + 1));
        item.setColour (theme::trackColour (col).getARGB()).setTicked (col.getARGB() == t->colour).setAction ([this, col]
        {
            c.apply ("Track Colour", [this, col] (Project& p) { if (auto* tr = p.track (id)) tr->colour = col.getARGB(); });
        });
        colours.addItem (item);
    }
    m.addSubMenu ("Colour", colours);
    m.addItem (ui::u8 ("Track Delay\xe2\x80\xa6"), [this]
    {
        kf::ui::Question w ("Track Delay", "In milliseconds. A negative delay plays the track early.");
        w.addText ("ms", own (ui::number (c.project.track (id)->delayMs, 0)));
        w.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
        w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        uikf::ask (w, [this] (int ok, const kf::ui::Question& asked)
        {
            if (ok != 1) return;
            const double ms = kf::limit (-2000.0, 2000.0, asked.text ("ms").getDoubleValue());
            c.apply ("Track Delay", [this, ms] (Project& p) { if (auto* tr = p.track (id)) tr->delayMs = ms; });
        });
    });
    if (t->kind != TrackKind::Master && ! t->isCue())
        m.addItem (ui::u8 ("Save as a Track Preset\xe2\x80\xa6"), [this] { orchestra::saveTrackPreset (c, id); });   // 0217
    const char* modes[] { "Off", "Read", "Touch", "Latch", "Write", "Trim" };
    for (int i = 0; i < 6; ++i)
        autoModes.addItem (modes[i], true, (int) t->autoMode == i, [this, i]
        {
            c.apply ("Automation Mode", [this, i] (Project& p) { if (auto* tr = p.track (id)) tr->autoMode = (AutoMode) i; });
        });
    m.addSubMenu ("Automation", autoModes);
    if (t->holdsClips())
    {
        kf::ui::Menu maps;
        maps.addItem ("None", true, t->articulationMap == 0, [this] { c.apply ("Articulation Map", [this] (Project& p) { if (auto* tr = p.track (id)) tr->articulationMap = 0; }); });
        for (auto& map : c.project.articulationMaps)
            maps.addItem (kf::String (c.project.mapShownAs (map)), true, map.id == t->articulationMap, [this, mid = map.id]
            {
                c.apply ("Articulation Map", [this, mid] (Project& p) { if (auto* tr = p.track (id)) tr->articulationMap = mid; });
            });
        m.addSubMenu ("Articulation Map", maps);
    }
    if (t->kind != TrackKind::Master)
    {
        // Track groups (decision 0037): volume, pan, mute, solo and arm move together.
        kf::ui::Menu groups;
        groups.addItem ("None", true, t->group == 0, [this] { c.apply ("Group", [this] (Project& p) { for (auto tid : c.selectedTracks) if (auto* tr = p.track (tid)) tr->group = 0; if (auto* tr = p.track (id)) tr->group = 0; }); });
        for (int g = 1; g <= 8; ++g)
        {
            int members = 0;
            for (auto& o : c.project.tracks) if (o.group == g) ++members;
            groups.addItem ("Group " + kf::String (g) + (members ? " (" + kf::String (members) + ")" : kf::String()), true, t->group == g, [this, g]
            {
                c.apply ("Group", [this, g] (Project& p)
                {
                    if (auto* tr = p.track (id)) tr->group = g;
                    for (auto tid : c.selectedTracks) if (auto* tr = p.track (tid)) tr->group = g;
                });
            });
        }
        m.addSubMenu ("Group", groups);
    }
    m.addSeparator();
    if (t->holdsClips())
        m.addItem (t->frozen ? "Unfreeze" : "Freeze", [this, frozen = t->frozen] { c.freeze (id, ! frozen); });
    m.addItem ("Lock", true, t->locked, [this] { c.apply ("Lock", [this] (Project& p) { if (auto* tr = p.track (id)) tr->locked = ! tr->locked; }); });
    m.addItem ("Duplicate", [this] { c.duplicateSelectedTracks(); });
    m.addItem ("Delete", [this] { c.deleteSelectedTracks(); });
    return m;
}

// The I/O button beside M, S and R (decision 0074): where the track listens
// and where it plays to, in one menu, each choice ticked.
void TrackHeader::routingMenu()
{
    const auto* t = c.project.track (id);
    if (! t || t->kind == TrackKind::Master) return;
    kf::ui::Menu m;
    if (t->holdsClips())
    {
        m.addSectionHeader ("Audio In");
        const int inputs = c.engine.devices().getCurrentAudioDevice()
                             ? c.engine.devices().getCurrentAudioDevice()->getActiveInputChannels().countNumberOfSetBits() : 2;
        auto setInput = [this] (int ch, bool stereo)
        {
            c.apply ("Input", [this, ch, stereo] (Project& p) { if (auto* tr = p.track (id)) { tr->input.audioChannel = ch; tr->input.stereo = stereo; } });
        };
        m.addItem ("None", true, t->input.audioChannel < 0, [setInput] { setInput (-1, true); });
        for (int ch = 0; ch + 1 < kf::largest (2, inputs); ch += 2)
            m.addItem ("Inputs " + kf::String (ch + 1) + "-" + kf::String (ch + 2) + " (Stereo)", true,
                       t->input.audioChannel == ch && t->input.stereo, [setInput, ch] { setInput (ch, true); });
        kf::ui::Menu mono;
        for (int ch = 0; ch < kf::largest (2, inputs); ++ch)
            mono.addItem ("Input " + kf::String (ch + 1), true, t->input.audioChannel == ch && ! t->input.stereo, [setInput, ch] { setInput (ch, false); });
        m.addSubMenu ("Mono", mono, true, t->input.audioChannel >= 0 && ! t->input.stereo);

        m.addSectionHeader ("MIDI In");
        auto setMidi = [this] (std::string dev)
        {
            c.apply ("MIDI Input", [this, dev] (Project& p) { if (auto* tr = p.track (id)) tr->input.midiDevice = dev; });
        };
        m.addItem ("Every Keyboard", true, t->input.midiDevice == "All", [setMidi] { setMidi ("All"); });
        m.addItem ("None", true, t->input.midiDevice == "None", [setMidi] { setMidi ("None"); });
        for (auto& d : ownmidi::inputPorts())   // Kalibre's own (0199 layer 7, piece 5b)
            m.addItem (kf::String (d.name), true, t->input.midiDevice == d.identifier, [setMidi, idf = d.identifier] { setMidi (idf); });
        kf::ui::Menu midiCh;
        for (int ch = 0; ch <= 16; ++ch)
            midiCh.addItem (ch == 0 ? kf::String ("Every Channel") : "Channel " + kf::String (ch), true, t->input.midiChannel == ch, [this, ch]
            {
                c.apply ("MIDI Channel", [this, ch] (Project& p) { if (auto* tr = p.track (id)) tr->input.midiChannel = ch; });
            });
        m.addSubMenu ("MIDI Channel: " + (t->input.midiChannel == 0 ? kf::String ("Every") : kf::String (t->input.midiChannel)), midiCh);
        m.addItem ("MPE (a Channel for Each Note)", true, t->mpe, [this]
        {
            c.apply ("MPE", [this] (Project& p) { if (auto* tr = p.track (id)) tr->mpe = ! tr->mpe; });
            if (const auto* tr = c.project.track (id); tr && tr->mpe)
                c.say ("MPE on. Each note has its own bend, pressure and slide, drawn in the piano roll's Note lanes.");
        });
        kf::ui::Menu monitor;
        const char* mon[] { "Auto (while armed)", "On", "Off" };
        for (int i = 0; i < 3; ++i)
            monitor.addItem (mon[i], true, (int) t->monitor == i, [this, i]
            {
                c.apply ("Monitoring", [this, i] (Project& p) { if (auto* tr = p.track (id)) tr->monitor = (Monitor) i; });
            });
        m.addSubMenu (kf::String ("Monitor Input: ") + mon[(int) t->monitor], monitor);
    }

    m.addSectionHeader ("Out");
    m.addItem (t->parent ? "Its Folder" : "The Master", true, t->output == 0, [this]
    {
        c.apply ("Output", [this] (Project& p) { if (auto* tr = p.track (id)) tr->output = 0; });
    });
    for (auto& r : c.project.tracks)
        if ((r.kind == TrackKind::Return || r.isFolder()) && r.id != id && r.id != t->parent && edit::canRoute (c.project, id, r.id))
            m.addItem (kf::String (r.name), true, t->output == r.id, [this, rid = r.id]
            {
                c.apply ("Output", [this, rid] (Project& p) { if (auto* tr = p.track (id)) tr->output = rid; });
            });
    kf::ui::Menu sends;
    for (auto& r : c.project.tracks)
        if (r.kind == TrackKind::Return && r.id != id)
            sends.addItem (kf::String (r.name), edit::canRoute (c.project, id, r.id), false, [this, rid = r.id]
            {
                c.sendTo (id, rid);
            });
    if (sends.getNumItems() == 0) sends.addItem ("Add a Return first", false, false, [] {});
    m.addSubMenu ("Send To", sends);
    uikf::show (m, &io);
}

// In words, for the I/O button's tooltip.
kf::String TrackHeader::routingWords (const Track& t) const
{
    kf::String in, out;
    if (t.holdsClips())
    {
        in = t.input.audioChannel < 0 ? kf::String ("no audio")
           : t.input.stereo ? "inputs " + kf::String (t.input.audioChannel + 1) + "-" + kf::String (t.input.audioChannel + 2)
                            : "input " + kf::String (t.input.audioChannel + 1);
        kf::String midi = t.input.midiDevice == "All" ? kf::String ("every keyboard") : t.input.midiDevice == "None" ? kf::String ("no MIDI") : kf::String ("one keyboard");
        if (t.input.midiChannel > 0) midi << ", channel " << t.input.midiChannel;
        in = "In: " + in + "; " + midi + ". ";
    }
    const auto* o = c.project.track (t.output);
    out = "Out: " + (o ? kf::String (o->name) : t.parent ? kf::String ("its folder") : kf::String ("the master")) + ".";
    return in + out + " Click to change.";
}

// The track panel's own menu, under the tracks: a new one goes at the end,
// outside any folder.
// Fix Note Timings and Volume (decision 0085): how, then the track is rendered quietly and its notes fixed.
kf::ui::Question Arrange::fixNotesDialog (const Controller::NoteFixOptions& o)
{
    kf::ui::Question w ("Fix Note Timings and Volume", "Measures when and how loudly each note sounds, then corrects its timing and volume.");
    w.addChoice ("timing", { "Give Each Note Its Own Delay (It Stays on the Grid)", "Move the Notes", "Leave the Timing Alone" }, "Timing");
    w.addChoice ("volume", { "CC7 (Volume)", "CC11 (Expression)", "Velocity", "Leave the Volume Alone" }, "Volume");
    w.addChoice ("align", { "The Attack", "The Very Start of the Sound" }, "Line Up");
    w.choose ("timing", (int) o.timing);
    w.choose ("volume", (int) o.volume);
    w.choose ("align", o.toAttack ? 0 : 1);
    w.addButton ("Fix", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    return w;
}

void Arrange::fixNotes (Id clip)
{
    const auto w = fixNotesDialog (c.lastNoteFix);
    uikf::ask (w, [this, clip] (int ok, const kf::ui::Question& asked)
    {
        if (ok != 1) return;
        Controller::NoteFixOptions chosen;
        chosen.timing = (Controller::NoteFixOptions::Timing) kf::largest (0, asked.chosen ("timing"));
        chosen.volume = (Controller::NoteFixOptions::Volume) kf::largest (0, asked.chosen ("volume"));
        chosen.toAttack = asked.chosen ("align") != 1;
        c.lastNoteFix = chosen;
        c.fixNoteTimingsAndVolume (clip, chosen);
    });
}

void Arrange::trackPanelMenu()
{
    auto add = [this] (TrackKind k) { return [this, k] { c.focusTrack = 0; c.addTrack (k); }; };
    kf::ui::Menu m;
    m.addItem ("Add Track", add (TrackKind::Track));
    m.addItem ("Add Folder", add (TrackKind::Folder));
    m.addItem ("Add Return", add (TrackKind::Return));
    m.addItem ("Add Summing Track", add (TrackKind::Summing));
    m.addItem ("Add Clip Launcher Track", add (TrackKind::Launcher));
    m.addItem ("Add FX Track", add (TrackKind::Fx));
    m.addItem ("Add Cue Track", c.project.cue.empty(), false, add (TrackKind::Cue));
    uikf::show (m);
}

void TrackHeader::mouseDown (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    dragging = false;
    if (e.mods.isPopupMenu())
    {
        if (std::find (c.selectedTracks.begin(), c.selectedTracks.end(), id) == c.selectedTracks.end()) c.selectTracks ({ id });
        showMenu();
        return;
    }
    // Shift-click a range, Option-click adds, Command-click adds or takes away (decision 0053).
    c.chooseTrack (id, m.mods, c.arrangeOrder());
}

void TrackHeader::mouseDrag (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (e.getDistanceFromDragStart() > 6) dragging = true;
}

void TrackHeader::mouseUp (const kf::ui::Mouse& m)
{
    // Where it was let go, down the arrangement: the header sits in its column.
    if (dragging)
    {
        float y = m.position.y;
        for (const kf::ui::View* v = this; v != nullptr && v != &arrange; v = v->parent()) y += v->bounds().y;
        arrange.reorder (id, kf::roundToInt (y));
    }
    dragging = false;
}

void TrackHeader::mouseDoubleClick (const kf::ui::Mouse&) { name.showEditor(); }

//==============================================================================
HeaderEdge::HeaderEdge (Arrange& a, Controller& ctrl) : arrange (a), c (ctrl)
{
    setMouseCursor (kf::ui::Cursor::Kind::leftRightResize);
    setTooltip (theme::wrapTip ("Drag to make the track headers wider or narrower. Double-click for the standard width."));
}

void HeaderEdge::paint (kf::draw::Canvas& g)
{
    if (! over && ! held) return;
    g.setColour (held ? theme::playhead : theme::edge);
    g.fillRect ({ (float) getWidth() - 2.0f, 0.0f, 2.0f, (float) getHeight() });
}

void HeaderEdge::mouseEnter (const kf::ui::Mouse&) { over = true; repaint(); }
void HeaderEdge::mouseExit (const kf::ui::Mouse&) { over = false; repaint(); }

void HeaderEdge::mouseDown (const kf::ui::Mouse& m)
{
    if (m.mods.isPopupMenu()) return;
    from = m.screenPosition.x;
    width = arrange.headerWidth();
    held = true;
    repaint();
}

void HeaderEdge::mouseDrag (const kf::ui::Mouse& m)
{
    if (held) to (kf::roundToInt (((float) width + m.screenPosition.x - from) / theme::scale()));
}

void HeaderEdge::mouseUp (const kf::ui::Mouse& m)
{
    if (! std::exchange (held, false)) return;
    repaint();
    if (m.screenPosition.x != from) c.storeEditingChoices();
}

void HeaderEdge::mouseDoubleClick (const kf::ui::Mouse&)
{
    held = false;
    to (0);
    c.storeEditingChoices();
}

void HeaderEdge::to (int points)
{
    c.trackHeaderWidth = points == 0 ? 0 : kf::limit (Controller::narrowestHeaders, Controller::widestHeaders, points);
    arrange.resized();
    arrange.repaint();
}

int Arrange::headerWidth() const
{
    const int usual = kf::largest (150, theme::px (220));
    if (c.trackHeaderWidth == 0) return usual;
    return kf::limit (150, kf::largest (usual, getWidth() * 2 / 3), theme::px (c.trackHeaderWidth));
}

//==============================================================================
Arrange::Arrange (Controller& ctrl) : headerEdge (*this, ctrl), c (ctrl)
{
    headerColumn.setInterceptsMouseClicks (false, true);
    add (headerColumn);
    add (headerEdge);   // over the headers
    add (vbar);
    add (hbar);
    vbar.setVisible (true);
    hbar.setVisible (true);
    vbar.setAutoHide (false);
    hbar.setAutoHide (false);
    vbar.addListener (this);
    hbar.addListener (this);
    setWantsKeyboardFocus (false);
    describe (kf::ui::Role::none, "Tracks");
    setDrawnOnCard (true);   // on the graphics card when it's quicker (0196)
    c.addChangeListener (this);
    // The playhead follows the screen's own refresh, not a timer of its own: a timer beats
    // against the screen and the audio's blocks, and the playhead stuttered (0121).
    onEachFrame ([this] { timerCallback(); });
    changeListenerCallback (nullptr);
}

Arrange::~Arrange()
{
    c.removeChangeListener (this);
    headers.clear();   // out of the column before it goes
}

void Arrange::scrollBarMoved (kf::ui::ScrollBar* bar, double v)
{
    if (bar == &vbar) { scrollY = (int) v; layoutRows(); }
    else timeline.startTick = v;
    repaint();
}

int Arrange::rulerHeight() const
{
    return theme::px (36) + sectionLaneHeight() + chordLaneHeight() + tempoLaneHeight();
}

kf::draw::IntRect Arrange::laneArea() const
{
    return uikf::area (*this).withTrimmedTop (rulerHeight()).withTrimmedLeft (headerWidth())
                           .withTrimmedRight (theme::px (12)).withTrimmedBottom (theme::px (12));
}

int Arrange::laneHeightOf (const Track& t) const
{
    const int own = theme::px (kf::limit (t.isFolder() ? 28 : 36, 240, t.height));
    const float taller = tallNow (t.id);
    if (taller <= 0.0f) return own;
    const int tall = kf::largest (own, theme::px (2 * (t.isFolder() ? 40 : Track().height)));
    return own + kf::roundToInt ((float) (tall - own) * taller);
}

float Arrange::tallNow (Id id) const
{
    if (id == 0 || (id != tallTrack && tallFrom.empty())) return 0.0f;
    const auto was = tallFrom.find (id);
    const float from = was != tallFrom.end() ? was->second : 0.0f, to = id == tallTrack ? 1.0f : 0.0f;
    return from + (to - from) * tallMove.now();
}

// The chosen track grows, and the one before goes back (0223). Not while the mouse is held on the
// arrangement: what's under it would move as it's clicked or dragged.
void Arrange::followTall()
{
    const Id want = c.tallerChosenTrack ? c.focusTrack : 0;
    if (want == tallTrack) return;
    const std::function<bool (const kf::ui::View&)> held = [&held] (const kf::ui::View& v)
    {
        if (v.isMouseButtonDown()) return true;
        for (auto* k : v.children()) if (held (*k)) return true;
        return false;
    };
    if (held (*this)) return;   // looked at again on the next frame
    std::map<Id, float> now;
    for (auto& [id, from] : tallFrom) if (const float t = tallNow (id); t > 0.0f) now[id] = t;
    if (tallTrack != 0) now[tallTrack] = tallNow (tallTrack);
    tallTop.reset();
    for (auto& r : rows)
        if (r.isClips() && r.track == want && r.y - scrollY + r.h > 0 && r.y - scrollY < laneArea().getHeight()) tallTop = r.y - scrollY;
    tallMove.jump (1.0f);
    tallFrom = std::move (now);
    tallTrack = want;
    tallMove.jump (0.0f);
    if (rowsSeen.empty()) tallMove.jump (1.0f);   // nothing drawn yet to grow from
    else tallMove.to (1.0f, theme::style::slide);
}

void Arrange::layoutRows()
{
    rows.clear();
    int y = 0;
    std::set<Id> shown;
    // Inside a shut folder, as Project::hiddenByFolder says, in one pass: a folder comes
    // before what's in it (0175: thousands of tracks, no search for each one's parents).
    std::unordered_map<Id, bool> shut;   // a track whose contents are out of sight
    auto inShut = [&] (const Track& t)
    {
        if (t.parent == 0) return false;
        const auto it = shut.find (t.parent);
        return it != shut.end() && it->second;
    };
    for (auto& t : c.project.tracks)
    {
        const bool under = inShut (t);
        shut[t.id] = under || t.collapsed;
        if (t.parent != 0 && ! shut.count (t.parent) && c.project.hiddenByFolder (t.id)) continue;   // a folder after its tracks: as before
        if (t.hidden || under) continue;
        shown.insert (t.id);
        const int h = laneHeightOf (t);
        rows.push_back ({ t.id, y, h, -1, -1, h });
        y += h;
        for (size_t i = 0; i < t.automation.size(); ++i)
            if (t.automation[i].shown)
            {
                rows.push_back ({ t.id, y, theme::px (48), (int) i, -1, theme::px (48) });
                y += theme::px (48);
            }
        // Takes, oldest first, when shown (decision 0029).
        if (t.holdsClips() && t.version().takesShown)
            for (size_t i = 0; i < t.version().takes.size(); ++i)
            {
                rows.push_back ({ t.id, y, theme::px (32), -1, (int) i, theme::px (32) });
                y += theme::px (32);
            }
    }
    contentHeight = y;
    openAndClose();
    if (tallMove.now() >= 1.0f && ! tallMove.isMoving()) tallFrom.clear();
    // The chosen track grows where it is, or up as far as it needs to be seen whole.
    if (tallTop)
    {
        for (auto& r : rows)
            if (r.isClips() && r.track == tallTrack)
                scrollY = kf::limit (0, kf::largest (0, contentHeight + theme::px (80) - laneArea().getHeight()),
                                     r.y - kf::largest (0, kf::smallest (*tallTop, laneArea().getHeight() - r.h)));
        if (tallMove.now() >= 1.0f && ! tallMove.isMoving()) tallTop.reset();
    }

    // Headers: one per track row on screen, made or reused; those scrolled out of
    // view are hidden, not updated (5000 tracks, 0175: only what's seen is worked on).
    for (int i = headers.size(); --i >= 0;)
        if (! shown.count (headers[i]->id)) headers.remove (i);
    const int top = rulerHeight();
    headerColumn.setBounds (0.0f, (float) top, (float) headerWidth(), (float) kf::largest (0, getHeight() - top));
    // Its edge to drag (0236), on the headers' own side: a clip at bar 1 keeps its own edge. Clear of their buttons.
    headerEdge.setBounds ((float) (headerWidth() - theme::px (4)), (float) top, (float) theme::px (4), (float) kf::largest (0, getHeight() - top));
    std::unordered_map<Id, TrackHeader*> byTrack;
    for (auto* x : headers) byTrack[x->id] = x;
    std::unordered_map<Id, const Track*> trackById;
    for (auto& t : c.project.tracks) trackById[t.id] = &t;
    for (auto& r : rows)
    {
        if (! r.isClips()) continue;
        const bool onScreen = r.y - scrollY + r.h > 0 && r.y - scrollY < headerColumn.getHeight();
        auto found = byTrack.find (r.track);
        TrackHeader* h = found != byTrack.end() ? found->second : nullptr;
        if (! onScreen) { if (h) h->setVisible (false); continue; }
        if (! h) { h = headers.add (new TrackHeader (*this, c, r.track)); headerColumn.add (*h); byTrack[r.track] = h; }
        h->setBounds (0.0f, (float) (r.y - scrollY), (float) headerWidth(), (float) r.h);
        h->setWhole (r.whole);
        h->setVisible (true);
        if (auto t = trackById.find (r.track); t != trackById.end()) h->update (*t->second);
    }
    const auto lanes = laneArea();
    vbar.setRangeLimits (0, kf::largest (contentHeight + theme::px (80), lanes.getHeight()));
    vbar.setCurrentRange (scrollY, lanes.getHeight(), kf::ui::ScrollBar::Notify::none);
    const double end = (double) kf::largest (c.project.endTick(), c.project.tempo.barStart (8)) + c.project.tempo.barStart (8);
    hbar.setRangeLimits (0, end);
    hbar.setCurrentRange (timeline.startTick, lanes.getWidth() / timeline.pixelsPerTick, kf::ui::ScrollBar::Notify::none);
}

// Rows that weren't here a moment ago open from nothing, and the place of those gone closes (0207).
void Arrange::openAndClose()
{
    const bool same = rowsSeen.size() == rows.size()
                      && std::equal (rows.begin(), rows.end(), rowsSeen.begin(), [] (const Row& r, const auto& was) { return keyOf (r) == was.first; });
    if (! same)
    {
        const float t = rowsMove.now();
        // Not for another song's rows, nor when nobody would see it, nor for thousands at once.
        const bool moves = ! rowsSeen.empty() && ! anotherSong() && isShowing() && kf::ui::motionOn() && rows.size() + rowsSeen.size() < 4000;
        std::map<RowKey, float> wasOpen;
        std::map<RowKey, int> wasClosing;
        if (rowsMove.isMoving())
        {
            for (auto& [key, open] : opening) wasOpen[key] = open + (1.0f - open) * t;
            for (auto& [key, h] : closing) wasClosing[key] = kf::roundToInt ((float) h * (1.0f - t));
        }
        opening.clear();
        closing.clear();
        if (moves)
        {
            std::set<RowKey> here, before;
            for (auto& r : rows) here.insert (keyOf (r));
            RowKey above {};
            if (const auto it = wasClosing.find (above); it != wasClosing.end()) closing[above] += it->second;
            for (auto& [key, h] : rowsSeen)
            {
                before.insert (key);
                const auto open = wasOpen.find (key);
                const float shown = open != wasOpen.end() ? open->second : 1.0f;
                if (here.count (key)) { above = key; if (shown < 1.0f) opening[key] = shown; }
                else closing[above] += kf::roundToInt ((float) h * shown);
                if (const auto it = wasClosing.find (key); it != wasClosing.end()) closing[above] += it->second;
            }
            for (auto& r : rows) if (! before.count (keyOf (r))) opening[keyOf (r)] = 0.0f;
        }
        rowsMove.jump (1.0f);
        if (! opening.empty() || ! closing.empty())
        {
            rowsSeen.clear();
            for (auto& r : rows) rowsSeen.push_back ({ keyOf (r), r.whole });
            rowsMove.jump (0.0f);      // lays the rows out again, as they begin
            rowsMove.to (1.0f, theme::style::slide);
        }
    }
    rowsSeen.clear();
    for (auto& r : rows) rowsSeen.push_back ({ keyOf (r), r.whole });
    const float t = rowsMove.now();
    if (t >= 1.0f || (opening.empty() && closing.empty())) return;
    int y = 0;
    const auto still = [&] (const RowKey& key) { const auto it = closing.find (key); return it != closing.end() ? kf::roundToInt ((float) it->second * (1.0f - t)) : 0; };
    y += still ({});
    for (auto& r : rows)
    {
        const auto key = keyOf (r);
        if (const auto it = opening.find (key); it != opening.end()) r.h = kf::roundToInt ((float) r.whole * (it->second + (1.0f - it->second) * t));
        r.y = y;
        y += r.h + still (key);
    }
    contentHeight = y;
}

void Arrange::resized()
{
    const auto lanes = laneArea();
    uikf::place (vbar, kf::draw::IntRect { getWidth() - theme::px (12), lanes.getY(), theme::px (12), lanes.getHeight() });
    uikf::place (hbar, kf::draw::IntRect { lanes.getX(), getHeight() - theme::px (12), lanes.getWidth(), theme::px (12) });
    layoutRows();
}

void Arrange::changeListenerCallback (kf::ChangeBroadcaster*)
{
    // Another song starts at bar 1 and its first track (UAT 23 December).
    if (std::exchange (songSeen, c.songsOpened) != c.songsOpened) { timeline.startTick = 0; scrollY = 0; }
    // The chord lane is read again only when the notes might have changed.
    const auto heard = c.showChordLane ? c.heardClips (true) : harmony::HeardClips {};   // audio clips: once listened to (0232)
    const auto stamp = (std::uint32_t) c.history.size() * 7919u + (std::uint32_t) c.project.nextId + c.heardCount * 104729u;
    if (stamp != chordsFor && c.showChordLane)
    {
        chordsFor = stamp;
        // What's typed on the harmony lane over what's heard (0158); heard only in the clips asked for (0071).
        chords = c.laneChords (harmony::chordsAlong (c.project, 0, c.project.endTick(), true, &heard));
        chordSounding = -1;   // found again on the next refresh
    }
    if (std::exchange (capturesSeen, c.captured.count) != c.captured.count)
    {
        captured = c.captured.clip;
        capturedComes.jump (0.0f);
        capturedComes.to (1.0f, theme::style::arrive);
    }
    comeAndGo();
    followTall();
    layoutRows();
    repaint();
}

void Arrange::comeAndGo()
{
    const bool atOnce = anotherSong();
    const auto open = [atOnce] (kf::ui::Motion& m, bool on) { if (atOnce) m.jump (on ? 1.0f : 0.0f); else m.to (on ? 1.0f : 0.0f, theme::style::slide); };
    open (sectionLane, c.showSectionLane);
    open (chordLane, c.showChordLane);
    open (tempoLane, c.showTempoLane);
    open (loopOn, c.project.loop.on);
    open (punchOn, c.project.punch.on);

    // Clips, and their warp markers. Not in a song of thousands of them.
    std::map<Id, ClipSeen> clips;
    std::map<std::pair<Id, Tick>, char> warps;
    size_t many = 0;
    for (auto& t : c.project.tracks) many += t.clips().size();
    const auto& seen = clipsCome.present();
    if (many <= 4000)
        for (auto& t : c.project.tracks)
            for (auto& clip : t.clips())
            {
                clips[clip.id] = { t.id, clip.start, clip.end(), clip.colour, clip.muted, clip.name };
                if (! clip.isMidi()) for (auto& m : clip.audio.markers) warps[{ clip.id, m.tick }] = 0;
            }
    // A clip cut in two, joined to the next or put in another's place: what was there and what's
    // there now lie in the same place, so it's simply there.
    std::set<Id> still;
    std::vector<std::pair<Id, const ClipSeen*>> came, went;
    for (auto& [id, clip] : clips) if (seen.count (id) == 0) came.push_back ({ id, &clip });
    for (auto& [id, clip] : seen) if (clips.count (id) == 0) went.push_back ({ id, &clip });
    const bool tooMany = came.size() + went.size() > 200 || (seen.empty() && many > 200);
    if (! atOnce && ! tooMany)
    {
        const auto meet = [] (const ClipSeen& a, const ClipSeen& b) { return a.track == b.track && a.start < b.end && b.start < a.end; };
        const auto took = [&meet] (const ClipSeen& one, const std::map<Id, ClipSeen>& there, const std::map<Id, ClipSeen>& other)
        {
            for (auto& [id, clip] : there)
                if (meet (one, clip))
                    if (const auto it = other.find (id); it == other.end() || ! meet (one, it->second)) return true;
            return false;
        };
        for (auto& [id, clip] : came)
        {
            const auto* t = c.project.track (clip->track);
            if (copiesLanded || (id == captured && capturedComes.isMoving()) || (takeSeen && t != nullptr && t->armed) || took (*clip, seen, clips)) still.insert (id);
        }
        for (auto& [id, clip] : went) if (took (*clip, clips, seen)) still.insert (id);
    }
    if (! came.empty()) copiesLanded = false;
    if (c.recordingTake().first < 0 && ! came.empty()) takeSeen = false;
    clipsCome.now (std::move (clips), atOnce || tooMany, still);

    // A drag changes a point's place at every move: it follows the hand.
    const bool dragging = drag != Drag::None || toolDrag.has_value();
    const bool warpMoved = dragging && warps.size() == warpsCome.present().size();
    warpsCome.now (std::move (warps), atOnce || tooMany || warpMoved);

    std::map<Id, Marker> markers;
    for (auto& m : c.project.markers) markers[m.id] = m;
    markersCome.now (std::move (markers), atOnce);
    std::map<Id, std::pair<Section, size_t>> sections;
    for (size_t i = 0; i < c.project.sections.size(); ++i) sections[c.project.sections[i].id] = { c.project.sections[i], i };
    sectionsCome.now (std::move (sections), atOnce);
    std::map<std::tuple<Tick, Tick, std::string>, char> named;
    if (c.showChordLane) for (auto& ch : chords) if (! ch.name.empty()) named[{ ch.start, ch.end, ch.name }] = 0;
    chordsCome.now (std::move (named), atOnce);

    // The tempo's line and points, and each shown automation lane's.
    const auto points = [] (const TempoMap& t) { std::map<Tick, double> out; for (auto& p : t.tempos()) out[p.tick] = p.bpm; return out; };
    if (! (tempoSeen.tempos() == c.project.tempo.tempos()))
    {
        auto now = points (c.project.tempo);
        const bool follows = dragging && now.size() == temposCome.present().size();
        temposCome.now (std::move (now), atOnce || follows || ! c.showTempoLane);
        tempoFrom = std::exchange (tempoSeen, c.project.tempo);
        tempoMoves.jump (atOnce || dragging ? 1.0f : 0.0f);
        tempoMoves.to (1.0f, { 160 });
    }
    std::map<std::pair<Id, Tick>, double> automation;
    std::map<Id, AutomationLane> lines;
    for (auto& t : c.project.tracks)
        for (auto& lane : t.automation)
            if (lane.shown)
            {
                for (auto& p : lane.points) automation[{ lane.id, p.tick }] = p.value;
                lines[lane.id] = lane;
            }
    const bool follows = dragging && automation.size() == pointsCome.present().size();
    pointsCome.now (std::move (automation), atOnce || follows);
    std::map<Id, AutomationLane> changed;
    for (auto& [id, lane] : lines)
        if (const auto was = linesSeen.find (id); was != linesSeen.end() && ! (was->second.points == lane.points)) changed[id] = was->second;
    linesSeen = std::move (lines);
    if (! changed.empty())
    {
        linesFrom = std::move (changed);
        // While it's drawn by hand, or written as it plays, it's where it's put.
        linesMove.jump (atOnce || dragging || c.engine.isPlaying() ? 1.0f : 0.0f);
        linesMove.to (1.0f, { 160 });
    }
}

// How lit a note is, in the pass of its clip whose content begins at `base`: what's played of it,
// as playback::compile has it.
float Arrange::litOf (const Clip& clip, const Note& n, Tick base) const
{
    if (n.muted || (clip.loopLength > 0 && n.start >= clip.loopLength)) return 0.0f;
    const Tick from = base + n.start;
    if (from < clip.start || from >= clip.end()) return 0.0f;
    const Tick to = std::min (from + n.length, clip.end());
    return playing.lit (from, clip.loopLength > 0 ? std::min (to, base + clip.loopLength) : to);
}

void Arrange::followLit()
{
    playing.at (c.project.tempo, c.playheadExact(), c.engine.isPlaying());
    std::map<Id, Lit> now;
    kf::draw::Rect trail;
    if (playing.any())
    {
        const auto lanes = laneArea();
        const Tick at = (Tick) playing.tick(), still = (Tick) playing.fades();
        for (auto& row : rows)
        {
            const float y = (float) (lanes.getY() + row.y - scrollY);
            if (! row.isClips() || y + (float) row.h < (float) lanes.getY() || y > (float) lanes.getBottom()) continue;
            const auto* t = c.project.track (row.track);
            if (t == nullptr || t->isFx() || ! c.isHeard (t->id)) continue;
            for (auto& clip : t->clips())
            {
                if (clip.muted || clip.start > at || clip.end() < still) continue;
                Lit lit;
                float x0 = 1.0e9f, x1 = -1.0e9f;
                const auto add = [&] (Tick a, Tick b, float howMuch, std::uint64_t which)
                {
                    if (howMuch <= 0.0f) return;
                    lit.howMuch += howMuch;
                    lit.which += (which + 1) * 0x9e3779b97f4a7c15ull;
                    x0 = kf::smallest (x0, xOf (a));
                    x1 = kf::largest (x1, xOf (b));
                };
                if (clip.isMidi())
                {
                    const Tick content = clip.loopLength > 0 ? clip.loopLength : 0;
                    Tick base = clip.start - clip.offset;
                    if (content > 0) base += std::max<Tick> (0, (still - base) / content) * content;
                    for (; base <= at; base += content)
                    {
                        for (auto& n : clip.midi.notes)
                            if (base + n.start <= at) add (base + n.start, base + n.start + n.length, litOf (clip, n, base), (std::uint64_t) n.id);
                        if (content <= 0) break;
                    }
                }
                else
                {
                    add (clip.start, clip.end(), playing.lit (clip.start, clip.end()), 0);
                    const float from = kf::largest (xOf ((Tick) playing.fades()), (float) lanes.getX()), to = kf::smallest (xOf (at), (float) lanes.getRight());
                    const kf::draw::Rect run { from - 4.0f, y, to - from + 8.0f, (float) row.h };
                    if (to >= from) trail = trail.isEmpty() ? run : trail.getUnion (run);
                }
                if (lit.howMuch <= 0) continue;
                lit.where = kf::draw::Rect::leftTopRightBottom (kf::largest (x0 - 4.0f, (float) lanes.getX()), y, kf::smallest (x1 + 4.0f, (float) lanes.getRight()), y + (float) row.h);
                now[clip.id] = lit;
            }
        }
    }
    const auto drawAgain = [this] (const Lit& l) { if (l.where.getWidth() > 0) repaint (l.where); };
    for (auto& [id, was] : litNow) if (now.count (id) == 0) drawAgain (was);
    for (auto& [id, l] : now)
    {
        const auto was = litNow.find (id);
        const bool same = was != litNow.end() && was->second.howMuch == l.howMuch && was->second.which == l.which && was->second.where == l.where;
        if (same) continue;
        if (was != litNow.end()) drawAgain (was->second);
        drawAgain (l);
    }
    litNow = std::move (now);
    if (trail != trailNow)
    {
        if (! trailNow.isEmpty()) repaint (trailNow);
        if (! trail.isEmpty()) repaint (trail);
        trailNow = trail;
    }
}

void Arrange::timerCallback()
{
    followLit();
    followTall();
    // Follow playback: page along when the playhead leaves the view.
    if (c.engine.isPlaying() && c.followPlayback && drag == Drag::None)
    {
        const auto lanes = laneArea();
        const float x = timeline.x (c.playhead());
        // Scrolling (click Follow) keeps the playhead near the left; turning the page
        // (Shift-click) waits for it to reach the right edge, then shows the next screenful (0070).
        const float edge = c.followPages ? 1.0f : 0.85f;
        if (x > (float) lanes.getWidth() * edge || x < 0)
        {
            const double lead = c.followPages ? 0.0 : lanes.getWidth() * 0.1 / timeline.pixelsPerTick;
            timeline.startTick = std::max (0.0, (double) c.playhead() - lead);
            layoutRows();
            repaint();
            return;
        }
    }
    // The chord lane's lit chord: drawn again whole when another sounds, not
    // only in the strips the playhead passes (the UAT: it was in pieces).
    if (c.showChordLane)
    {
        int now = -1;
        if (c.engine.isPlaying())
        {
            const Tick t = c.playhead();
            for (size_t i = 0; i < chords.size(); ++i)
                if (! chords[i].name.empty() && t >= chords[i].start && t < chords[i].end) { now = (int) i; break; }
        }
        if (now != chordSounding)
        {
            chordSounding = now;
            repaint (0, theme::px (36) + sectionLaneHeight(), getWidth(), theme::px (24));
        }
    }
    // Every refresh of the screen, at its place between ticks and blocks (0121).
    const float x = playheadX();
    if (std::abs (x - lastPlayheadX) > 0.05f)
    {
        // While recording, all between, where the take grows.
        if (c.recordingTake().first >= 0)
        {
            takeSeen = true;
            repaint ((int) std::floor (kf::smallest (x, lastPlayheadX)) - 2, 0, (int) std::ceil (std::abs (x - lastPlayheadX)) + 6, getHeight());
        }
        const int top = 0;
        repaint ((int) std::floor (lastPlayheadX) - 2, top, 6, getHeight());
        repaint ((int) std::floor (x) - 2, top, 6, getHeight());
        lastPlayheadX = x;
    }
}

//==============================================================================
const std::vector<float>& Arrange::peaksFor (const kf::String& file)
{
    // Read at the rate the sound's played at: another device's rate, and each is as long as it was (0221).
    if (std::abs (c.engine.sampleRate() - peaksRate) > 0.5) { peaks.clear(); peaksRate = c.engine.sampleRate(); }
    auto it = peaks.find (file);
    if (it != peaks.end()) return it->second;
    // One kept in the song's own folder is told from there. Not there: looked for again, as it may be yet.
    static const std::vector<float> none;
    const auto where = c.resolve (file.toStdString());
    if (! where.existsAsFile()) return none;
    auto& out = peaks[file];
    if (auto audio = c.engine.cache.file (where))
    {
        // One peak per 256 samples.
        const auto& b = audio->buffer;
        const int step = 256;
        for (int i = 0; i < b.getNumSamples(); i += step)
            out.push_back (kf::largest (b.getMagnitude (0, i, kf::smallest (step, b.getNumSamples() - i)),
                                 b.getMagnitude (1, i, kf::smallest (step, b.getNumSamples() - i))));
        // Drawn along its clips now that it's been read (0207).
        auto& along = drawingIn[file];
        along = std::make_unique<kf::ui::Motion> (*this, 0.0f);
        along->to (1.0f, theme::style::arrive);
    }
    return out;
}

void Arrange::drawRuler (Pen& g, kf::draw::IntRect r)
{
    g.setColour (theme::ground);
    g.fillRect (r);
    const auto& tempo = c.project.tempo;
    const auto lanes = laneArea();
    g.saveState();
    g.reduceClipRegion (r.withLeft (lanes.getX()));

    // Loop range: a band along the lower half.
    const auto& loop = c.project.loop;
    auto band = kf::draw::Rect (xOf (loop.start), (float) r.getBottom() - theme::px (12), xOf (loop.end) - xOf (loop.start), (float) theme::px (10));
    const auto offCol = theme::edge.withAlpha (0.6f), onCol = theme::accent.withAlpha (0.9f);
    g.setColour (loopOn.isMoving() ? offCol.interpolatedWith (onCol, loopOn.now()) : loop.on ? onCol : offCol);
    g.fillRoundedRectangle (band, 3.0f);
    if (c.project.punch.on || punchOn.isMoving())
    {
        auto pr = kf::draw::Rect (xOf (c.project.punch.start), (float) r.getY() + 2, xOf (c.project.punch.end) - xOf (c.project.punch.start), 4.0f);
        g.setColour (punchOn.isMoving() ? theme::warn.withAlpha (punchOn.now()) : theme::Colour (theme::warn));
        g.fillRect (pr);
    }

    const Tick from = tickAt ((float) lanes.getX()), to = tickAt ((float) lanes.getRight());
    for (int bar = std::max (0, tempo.barAt (from)); tempo.barStart (bar) <= to; ++bar)
    {
        const auto& m = tempo.meterAtBar (bar);
        const float x = xOf (tempo.barStart (bar));
        const float barWidth = (float) (m.barTicks() * timeline.pixelsPerTick);
        const int every = barWidth < 24 ? 8 : barWidth < 48 ? 4 : barWidth < 80 ? 2 : 1;
        if (bar % every == 0)
        {
            g.setColour (theme::textSecondary);
            g.fillRect (x, (float) r.getY() + theme::px (4), 1.0f, (float) theme::px (16));
            g.setColour (theme::text);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText (kf::String (bar + 1), barNumberArea (bar).withY (r.getY() + theme::px (2)), kf::draw::centredLeft, false);
        }
        if (bar == 0 || tempo.meterAtBar (bar - 1).numerator != m.numerator || tempo.meterAtBar (bar - 1).denominator != m.denominator)
            if (bar > 0 || tempo.meters().size() > 1)
            {
                g.setColour (theme::textSecondary);
                g.drawText (kf::String (m.numerator) + "/" + kf::String (m.denominator), (int) x + 4, r.getY() + theme::px (18), 40, theme::px (12), kf::draw::centredLeft, false);
            }
    }
    // Markers, their flags growing from the ruler's line as they come.
    const auto drawMarker = [&] (const Marker& mk, float there)
    {
        const float x = xOf (mk.tick), mid = (float) r.getY() + (float) theme::px (14), h = (float) theme::px (6) * there;
        g.setColour (theme::control);
        kf::draw::Path p;
        p.addTriangle (x, mid + h, x + 6 * there, mid, x, mid - h);
        g.fillPath (p);
        g.setColour (there < 1.0f ? theme::text.withAlpha (there) : theme::Colour (theme::text));
        g.drawText (kf::String (mk.name), markerNameArea (mk).withY (r.getY() + theme::px (8)), kf::draw::centredLeft, true);
    };
    for (auto& mk : c.project.markers) drawMarker (mk, markersCome.come (mk.id));
    for (auto& [id, mk] : markersCome.going()) drawMarker (mk, markersCome.there (id));
    g.restoreState();
    g.setColour (theme::rule);
    g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);
}

kf::draw::IntRect Arrange::barNumberArea (int bar) const
{
    const auto& tempo = c.project.tempo;
    const auto& m = tempo.meterAtBar (bar);
    const float barWidth = (float) (m.barTicks() * timeline.pixelsPerTick);
    const int every = barWidth < 24 ? 8 : barWidth < 48 ? 4 : barWidth < 80 ? 2 : 1;
    if (bar < 0 || bar % every != 0) return {};
    int x = (int) xOf (tempo.barStart (bar)) + 4;
    // A marker's flag on the bar line: the number after it.
    for (auto& mk : c.project.markers)
        if (const float fx = xOf (mk.tick); fx > (float) x - 8 && fx < (float) x + 4) x = kf::largest (x, (int) fx + 9);
    const int w = kf::draw::textWidthInt (kf::String (bar + 1), theme::drawFont (theme::smallPoints)) + 2;
    return { x, theme::px (2), w, theme::px (16) };
}

kf::draw::IntRect Arrange::markerNameArea (const Marker& mk) const
{
    int x = (int) xOf (mk.tick) + 8;
    // The bar number it would cover, if any: the name goes after it, and
    // stops short of the next one.
    const int bar = c.project.tempo.barAt (mk.tick);
    if (const auto n = barNumberArea (bar); ! n.isEmpty() && n.getRight() > x && n.getX() < x + theme::px (8))
        x = n.getRight() + theme::px (4);
    int w = kf::smallest (theme::px (120), kf::draw::textWidthInt (kf::String (mk.name), theme::drawFont (theme::smallPoints)) + 4);
    if (const auto next = barNumberArea (bar + 1); ! next.isEmpty() && next.getX() < x + w)
        w = kf::largest (theme::px (24), next.getX() - x - 2);
    return { x, theme::px (8), w, theme::px (14) };
}

int Arrange::sectionLaneHeight() const { return kf::roundToInt ((float) theme::px (20) * sectionLane.now()); }
int Arrange::chordLaneHeight() const { return kf::roundToInt ((float) theme::px (24) * chordLane.now()); }
int Arrange::tempoLaneHeight() const { return kf::roundToInt ((float) theme::px (48) * tempoLane.now()); }

void Arrange::drawSectionLane (Pen& g, kf::draw::IntRect r)
{
    g.setColour (theme::sunken);
    g.fillRect (r);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText (c.project.sections.empty() ? "Sections (right-click)" : "Sections", r.withWidth (headerWidth()).reduced (8, 0), kf::draw::centredLeft, false);
    g.saveState();
    g.reduceClipRegion (r.withLeft (headerWidth()));
    const auto drawOne = [&] (const Section& sec, size_t i, float there)
    {
        const auto box = kf::draw::Rect (xOf (sec.start) + 1, (float) r.getY() + 2, xOf (sec.end) - xOf (sec.start) - 2, (float) r.getHeight() - 4);
        const auto col = theme::trackColour (sec.colour ? kf::draw::Colour (sec.colour) : theme::trackColours()[i % theme::trackColours().size()]);
        g.setColour (theme::underWords (col));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (col);
        g.fillRect (box.withWidth (3.0f));
        g.setColour (theme::text);
        g.drawText (kf::String (sec.name), box.toNearestInt().withTrimmedLeft (8), kf::draw::centredLeft, true);
        if (there < 1.0f) { g.setColour (theme::sunken.withAlpha (1.0f - there)); g.fillRect (box); }
    };
    for (auto& [id, was] : sectionsCome.going()) drawOne (was.first, was.second, sectionsCome.there (id));
    for (size_t i = 0; i < c.project.sections.size(); ++i) drawOne (c.project.sections[i], i, sectionsCome.come (c.project.sections[i].id));
    // A section being Shift-dragged: where it would land.
    if (drag == Drag::Section)
        for (auto& sec : c.project.sections)
            if (sec.id == dragSection)
            {
                const auto ghost = kf::draw::Rect (xOf (sectionTo) + 1, (float) r.getY() + 1, xOf (sectionTo + (sec.end - sec.start)) - xOf (sectionTo) - 2, (float) r.getHeight() - 2);
                g.setColour (theme::playhead);
                g.drawRoundedRectangle (ghost, 3.0f, 2.0f);
            }
    // Where the video starts (decision 0046).
    if (! c.project.video.file.empty())
    {
        const float x = xOf (c.project.video.start);
        g.setColour (theme::playhead);
        g.fillRect (x, (float) r.getY() + 2, 2.0f, (float) r.getHeight() - 4);
        g.setColour (theme::text);
        g.drawText (ui::u8 ("\xe2\x96\xb6 Video"), kf::draw::Rect (x + 4, (float) r.getY(), 80, (float) r.getHeight()).toNearestInt(), kf::draw::centredLeft, false);
    }
    g.restoreState();
    g.setColour (theme::rule);
    g.fillRect (r.getX(), r.getBottom() - 1, r.getWidth(), 1);
}

void Arrange::sectionMenu (Id id, Tick at)
{
    kf::ui::Menu m;
    const auto& tempo = c.project.tempo;
    if (id == 0)
    {
        const auto& loop = c.project.loop;
        m.addItem ("Add a Section from the Loop Range", loop.end > loop.start, false, [this]
        {
            const Tick a = c.project.loop.start, b = c.project.loop.end;
            c.apply ("Add Section", [a, b] (Project& p) { song::addSection (p, "Section " + std::to_string (p.sections.size() + 1), a, b); });
        });
        const int bar = tempo.barAt (at);
        m.addItem ("Add a Four-Bar Section Here", [this, bar]
        {
            c.apply ("Add Section", [bar] (Project& p)
            {
                song::addSection (p, "Section " + std::to_string (p.sections.size() + 1), p.tempo.barStart (bar), p.tempo.barStart (bar + 4));
            });
        });
        uikf::show (m);
        return;
    }
    const Section* sec = nullptr;
    size_t index = 0;
    for (size_t i = 0; i < c.project.sections.size(); ++i) if (c.project.sections[i].id == id) { sec = &c.project.sections[i]; index = i; }
    if (! sec) return;
    m.addItem (ui::u8 ("Rename\xe2\x80\xa6"), [this, id]
    {
        const Section* s = nullptr;
        for (auto& x : c.project.sections) if (x.id == id) s = &x;
        if (! s) return;
        kf::ui::Question w ("Rename the Section", {});
        w.addText ("name", own (kf::String (s->name)));
        w.addButton ("Rename", 1, kf::ui::Question::Key::returnKey);
        w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        uikf::ask (w, [this, id] (int ok, const kf::ui::Question& asked)
        {
            if (ok != 1) return;
            const auto name = asked.text ("name").toStdString();
            c.apply ("Rename Section", [id, name] (Project& p) { for (auto& x : p.sections) if (x.id == id) x.name = name; });
        });
    });
    m.addItem ("Loop It", [this, a = sec->start, b = sec->end]
    {
        c.apply ("Loop Section", [a, b] (Project& p) { p.loop.start = a; p.loop.end = b; p.loop.on = true; });
    });
    m.addSeparator();
    m.addItem ("Duplicate", [this, id] { c.apply ("Duplicate Section", [id] (Project& p) { song::duplicateSection (p, id); }); });
    const Id prev = index > 0 ? c.project.sections[index - 1].id : 0;
    const Id next2 = index + 2 < c.project.sections.size() ? c.project.sections[index + 2].id : 0;
    const bool hasNext = index + 1 < c.project.sections.size();
    m.addItem ("Move Earlier", prev != 0, false, [this, id, prev] { c.apply ("Move Section", [id, prev] (Project& p) { song::moveSection (p, id, prev); }); });
    m.addItem ("Move Later", hasNext, false, [this, id, next2] { c.apply ("Move Section", [id, next2] (Project& p) { song::moveSection (p, id, next2); }); });
    m.addSeparator();
    m.addItem ("Delete the Section and Its Bars", [this, id]
    {
        c.apply ("Delete Section", [id] (Project& p) { song::removeSection (p, id, true); });
        c.say ("Section deleted, with its bars.", false, true);
    });
    m.addItem ("Delete the Section Only", [this, id] { c.apply ("Remove Section", [id] (Project& p) { song::removeSection (p, id, false); }); });
    uikf::show (m);
}

int Arrange::chordLaneTop() const { return theme::px (36) + sectionLaneHeight(); }

bool Arrange::inChordLane (kf::draw::IntPoint pos) const
{
    return c.showChordLane && pos.y >= chordLaneTop() && pos.y < chordLaneTop() + theme::px (24) && pos.x >= laneArea().getX();
}

// The harmony lane's menu (0158): type a chord over the chord there (or its bar), give a
// typed one back, revoice the notes under it.
void Arrange::chordLaneMenu (Tick at)
{
    const harmony::ChordSpan* span = nullptr;
    for (auto& ch : chords) if (at >= ch.start && at < ch.end && ! ch.name.empty()) { span = &ch; break; }
    const auto& tempo = c.project.tempo;
    const int bar = tempo.barAt (at);
    const Tick from = span ? span->start : tempo.barStart (bar), to = span ? span->end : tempo.barStart (bar + 1);
    const kf::String name = span ? kf::String (span->name) : kf::String();
    const Id typed = span ? span->typed : 0;
    kf::ui::Menu m;
    m.addItem (ui::u8 (span ? "Change Chord\xe2\x80\xa6" : "Type a Chord Here\xe2\x80\xa6"), [this, from, to, name] { orchestra::typeChord (c, from, to, name); });
    m.addItem ("Type the Detected Chord", span && ! typed, false, [this, from, to, name] { c.typeChord (from, to, name); });
    m.addItem ("Return to the Detected Chord", typed != 0, false, [this, from, to] { c.typeChord (from, to, {}); });
    m.addSeparator();
    m.addSubMenu ("Revoice the Notes Under It", orchestra::revoiceMenu (c, from, to, typed != 0));
    if (c.project.loop.end > c.project.loop.start)
        m.addSubMenu ("Revoice the Notes in the Loop Range", orchestra::revoiceMenu (c, c.project.loop.start, c.project.loop.end, ! c.project.chords.empty()));
    uikf::show (m);
}

void Arrange::drawChordLane (Pen& g, kf::draw::IntRect r)
{
    g.setColour (theme::sunken);
    g.fillRect (r);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText ("Chords", r.withWidth (headerWidth()).reduced (8, 0), kf::draw::centredLeft, false);
    g.saveState();
    g.reduceClipRegion (r.withLeft (laneArea().getX()));
    for (auto& [ch, nothing] : chordsCome.going())
    {
        const auto& [start, end, name] = ch;
        const auto box = kf::draw::Rect (xOf (start), (float) r.getY() + 3, kf::largest (2.0f, xOf (end) - xOf (start) - 2.0f), (float) r.getHeight() - 6);
        const float there = chordsCome.there (ch);
        g.setColour (theme::raised.withAlpha (there));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (theme::text.withAlpha (there));
        g.drawFittedText (kf::String (name), box.toNearestInt().reduced (4, 0), kf::draw::centredLeft, 1, 0.7f);
    }
    for (size_t i = 0; i < chords.size(); ++i)
    {
        const auto& ch = chords[i];
        if (ch.name.empty()) continue;
        auto box = kf::draw::Rect (xOf (ch.start), (float) r.getY() + 3, kf::largest (2.0f, xOf (ch.end) - xOf (ch.start) - 2.0f), (float) r.getHeight() - 6);
        const bool sounding = (int) i == chordSounding;
        g.setColour (sounding ? theme::accent : theme::raised);
        g.fillRoundedRectangle (box, 3.0f);
        // A chord typed on the harmony lane (0158): outlined, so it's told from one heard.
        if (ch.typed != 0)
        {
            g.setColour (sounding ? theme::ink : theme::edge);
            g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
        }
        g.setColour (sounding ? theme::ink : theme::text);
        g.drawFittedText (kf::String (ch.name), box.toNearestInt().reduced (4, 0), kf::draw::centredLeft, 1, 0.7f);
        if (const float there = chordsCome.come ({ ch.start, ch.end, ch.name }); there < 1.0f)
        {
            g.setColour (theme::sunken.withAlpha (1.0f - there));
            g.fillRect (box);
        }
    }
    if (drag == Drag::ChordEdge)
    {
        g.setColour (theme::playhead);
        g.fillRect (xOf (chordEdgeTo) - 1.0f, (float) r.getY(), 2.0f, (float) r.getHeight());
    }
    g.restoreState();
}

void Arrange::drawTempoLane (Pen& g, kf::draw::IntRect r)
{
    g.setColour (theme::sunken);
    g.fillRect (r);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText ("Tempo", r.withWidth (headerWidth()).reduced (8, 0), kf::draw::centredLeft, false);
    const auto& tempo = c.project.tempo;
    const auto range = [] (const TempoMap& t)
    {
        double lo = 1e9, hi = 0;
        for (auto& tp : t.tempos()) { lo = std::min (lo, tp.bpm); hi = std::max (hi, tp.bpm); }
        return std::pair { std::floor (lo - 10), std::ceil (hi + 10) };
    };
    auto [lo, hi] = range (tempo);
    // From the line it had (0207): its scale, and where it is at each place.
    const bool passes = tempoMoves.isMoving() && ! tempoFrom.tempos().empty();
    const float on = tempoMoves.now();
    if (passes)
    {
        const auto [lo0, hi0] = range (tempoFrom);
        lo = lo0 + (lo - lo0) * on;
        hi = hi0 + (hi - hi0) * on;
    }
    auto yOf = [&, lo = lo, hi = hi] (double bpm) { return (float) r.getBottom() - 4 - (float) ((bpm - lo) / (hi - lo)) * (float) (r.getHeight() - 8); };
    const auto bpmAt = [&] (Tick t) { const double now = tempo.bpmAt (t); return passes ? tempoFrom.bpmAt (t) + (now - tempoFrom.bpmAt (t)) * on : now; };
    g.saveState();
    g.reduceClipRegion (r.withLeft (laneArea().getX()));
    kf::draw::Path p;
    const auto lanes = laneArea();
    p.startNewSubPath ((float) lanes.getX(), yOf (bpmAt (tickAt ((float) lanes.getX()))));
    for (float x = (float) lanes.getX(); x < (float) lanes.getRight(); x += 3.0f) p.lineTo (x, yOf (bpmAt (tickAt (x))));
    g.setColour (theme::control);
    g.strokePath (p, kf::draw::Stroke (1.5f));
    for (auto& [tick, bpm] : temposCome.going())
    {
        const float d = 3.5f * temposCome.there (tick);
        g.fillEllipse (xOf (tick) - d, yOf (passes ? bpmAt (tick) : bpm) - d, d * 2.0f, d * 2.0f);
    }
    for (auto& tp : tempo.tempos())
    {
        const float x = xOf (tp.tick), there = temposCome.come (tp.tick), d = 3.5f * there;
        g.fillEllipse (x - d, yOf (passes ? bpmAt (tp.tick) : tp.bpm) - d, d * 2.0f, d * 2.0f);
        g.setColour (there < 1.0f ? theme::text.withAlpha (there) : theme::Colour (theme::text));
        // Kept inside the lane: at small text sizes the top value was cut off.
        g.setFont (theme::font (theme::smallPoints));
        const int labelH = theme::px (12);
        g.drawText (kf::String (tp.bpm, 1), (int) x + 6, kf::largest (r.getY(), (int) yOf (tp.bpm) - labelH - 2), 60, labelH, kf::draw::centredLeft, false);
        g.setColour (theme::control);
    }
    g.restoreState();
}

kf::draw::Rect Arrange::clipArea (Id id) const
{
    for (auto& row : rows)
        if (const auto* t = row.isClips() ? c.project.track (row.track) : nullptr)
            for (auto& clip : t->clips())
                if (clip.id == id)
                    return { xOf (clip.start), (float) (laneArea().getY() + row.y - scrollY) + 2.0f, xOf (clip.end()) - xOf (clip.start), (float) row.h - 4.0f };
    return {};
}

// A clip that's come or going: opening from its middle, out of the lane's ground (0207).
void Arrange::drawComing (Pen& g, const Track& t, const Clip& clip, kf::draw::Rect r, bool chosen, float there)
{
    if (there < 1.0f) r = r.withSizeKeepingCentre (r.getWidth(), r.getHeight() * (0.5f + 0.5f * there));
    drawClip (g, t, clip, r, chosen);
    if (there >= 1.0f) return;
    g.setColour (theme::roll.withAlpha (1.0f - there));
    g.fillRect (r);
}

void Arrange::drawClip (Pen& g, const Track& t, const Clip& clip, kf::draw::Rect r, bool chosen)
{
    const auto col = clip.colour ? theme::trackColour (clip.colour) : trackColour (t);
    const float opacity = theme::clipOpacity (chosen);   // chosen, the grid shows through it
    const auto marks = theme::marks();   // its notes and waveform (0215)
    const bool darkMarks = ! theme::whiteMarks();
    const auto whole = r;
    auto title = r.removeFromTop (kf::smallest (16.0f, r.getHeight() * 0.4f));
    {
        // Under the name bar there's nothing, so the grid shows through that as much.
        Pen::ScopedSaveState keep (g);
        g.reduceClipRegion (whole.toNearestInt().withTop (title.toNearestInt().getBottom()));
        g.setColour ((t.isFx() ? theme::underWords (col, clip.muted ? 0.35f : 0.55f) : theme::clipBody (col, clip.muted)).withAlpha (opacity));
        g.fillRoundedRectangle (whole, 4.0f);
        // Shaded a little, lighter at the top (0212), away from what's on it, so that reads as well.
        g.drawPicture (theme::clipShade (t.isFx()), r.reduced (1.0f, 0.0f).withHeight (r.getHeight() - 1.0f));
    }
    g.setColour (chosen ? theme::accent : col.withMultipliedBrightness (0.9f));
    g.drawRoundedRectangle (whole.reduced (0.5f), 4.0f, chosen ? 2.0f : 1.0f);
    // The name bar, a shade deeper: drag it to move the clip (0141).
    {
        Pen::ScopedSaveState keep (g);
        g.reduceClipRegion (title.toNearestInt());
        g.setColour (theme::underWords (col, clip.muted ? 0.2f : 0.32f).withAlpha (opacity));
        g.fillRoundedRectangle (title.withHeight (title.getHeight() + 6.0f).reduced (1.0f), 3.5f);
    }
    g.setColour (col.withAlpha (0.6f));
    g.fillRect (title.getX() + 1.0f, title.getBottom() - 1.0f, title.getWidth() - 2.0f, 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (theme::smallPoints));
    kf::String label (clip.name);
    if (! clip.isMidi() && clip.audio.warp != WarpMode::Off)
        label << "  " << warpLabel (clip.audio.warp);
    if (! clip.offlineFx.chain.empty()) label << "  fx";
    // An alias clip (decision 0074): two links of a chain at the top right; edits reach every copy.
    if (clip.link != 0 && title.getWidth() > 30.0f)
    {
        auto badge = title.removeFromRight (kf::smallest (22.0f, title.getHeight() + 6.0f)).reduced (3.0f, kf::largest (2.0f, title.getHeight() * 0.22f));
        const float w = badge.getWidth() * 0.62f, h = badge.getHeight();
        g.setColour (theme::text);
        g.drawRoundedRectangle (kf::draw::Rect { badge.getX(), badge.getY(), w, h }, h * 0.5f, 1.3f);
        g.drawRoundedRectangle (kf::draw::Rect { badge.getRight() - w, badge.getY(), w, h }, h * 0.5f, 1.3f);
    }
    g.drawText (label, title.toNearestInt().reduced (4, 0), kf::draw::centredLeft, true);

    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    const bool lighting = playing.any() && ! clip.muted && ! t.isFx() && c.isHeard (t.id);
    // A sample the playhead's on: lighter under its name.
    const float litSample = lighting && ! clip.isMidi() ? playing.lit (clip.start, clip.end()) : 0.0f;
    if (litSample > 0.0f)
    {
        g.setColour (kf::draw::Colour (0xffffffff).withAlpha (0.14f * litSample));
        g.fillRoundedRectangle (r.withTop (r.getY() - 6.0f).reduced (1.0f), 3.5f);
    }
    if (t.isFx())
    {
        // An FX clip (0172): its track's effects, on over the master while it lasts.
        std::vector<kf::String> names;
        for (auto& d : t.devices) if (d.active && ! d.bypassed) names.push_back (d.plugin.name);
        g.setColour (theme::text.withAlpha (clip.muted ? 0.45f : 0.9f));
        g.setFont (theme::font (theme::smallPoints));
        // And what its own automation moves (0173).
        std::vector<kf::String> moves;
        for (auto& l : clip.automation)
            kf::addIfNotAlreadyThere (moves, l.target.paramName.empty() ? kf::String ("a control") : kf::String (l.target.paramName));
        kf::String text = names.empty() ? kf::String ("No Effects") : kf::join (names, ", ");
        if (! moves.empty()) text << "\nAutomated: " << kf::join (moves, ", ");
        g.drawFittedText (text, r.toNearestInt().reduced (6, 4), kf::draw::centredLeft, 3);
    }
    else if (clip.isMidi())
    {
        int lo = 127, hi = 0;
        for (auto& n : clip.midi.notes) { lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); }
        if (lo > hi) { g.restoreState(); return; }
        lo -= 2; hi += 2;
        const float rowH = kf::largest (1.0f, r.getHeight() / (float) (hi - lo + 1));
        g.setColour (marks.withAlpha (clip.muted ? 0.6f : 1.0f));
        const Tick content = clip.loopLength > 0 ? clip.loopLength : std::numeric_limits<Tick>::max() / 4;
        // Only what can be seen (0196): a clip of 100,000 notes drew every one.
        const auto seen = laneArea();
        for (Tick base = clip.start - clip.offset; base < clip.end(); base += content)
        {
            for (auto& n : clip.midi.notes)
            {
                const Tick a = base + n.start;
                if (a + n.length < clip.start || a >= clip.end()) continue;
                const float x0 = xOf (a), x1 = xOf (std::min (a + n.length, clip.end()));
                if (x0 > (float) seen.getRight() + 1.0f || x0 + kf::largest (1.0f, x1 - x0 - 1.0f) < (float) seen.getX() - 1.0f) continue;
                const kf::draw::Rect note (x0, r.getBottom() - (float) (n.pitch - lo + 1) * rowH, kf::largest (1.0f, x1 - x0 - 1.0f), kf::largest (1.0f, rowH - 0.5f));
                if (const float lit = lighting ? litOf (clip, n, base) : 0.0f; lit > 0.0f)
                {
                    // The playhead's on it: lighter, with a little light round it. Black notes stay so,
                    // or they'd be lost in it.
                    g.setColour (kf::draw::Colour (0xffffffff).withAlpha ((darkMarks ? 0.9f : 0.4f) * lit));
                    g.fillRoundedRectangle (note.expanded (2.0f), 2.0f);
                    g.setColour (marks);
                    g.fillRect (note);
                    g.setColour (marks);
                    continue;
                }
                g.fillRect (note);
            }
            if (clip.loopLength <= 0) break;
            g.setColour (marks.withAlpha (0.25f));
            g.fillRect (xOf (base + content), r.getY(), 1.0f, r.getHeight());
            g.setColour (marks.withAlpha (clip.muted ? 0.6f : 1.0f));
        }
    }
    else
    {
        const auto& pk = peaksFor (kf::String (clip.audio.renderedFile.empty() ? clip.audio.file : clip.audio.renderedFile));
        if (! pk.empty())
        {
            const double rate = c.engine.sampleRate();
            const float mid = r.getCentreY(), half = r.getHeight() * 0.5f;
            const double gain = std::pow (10.0, clip.audio.gainDb / 20.0);
            const auto waveColour = marks.withAlpha (clip.muted ? 0.6f : 1.0f);
            const float trailFrom = lighting ? xOf ((Tick) playing.fades()) - 1.0f : 0.0f, trailTo = lighting ? xOf ((Tick) playing.tick()) : 0.0f;
            g.setColour (waveColour);
            const auto& tempo = c.project.tempo;
            const double clipStartSec = tempo.secondsAt (clip.start);
            // The first time it's seen, each part rises as the reading passes it.
            const auto along = drawingIn.find (kf::String (clip.audio.renderedFile.empty() ? clip.audio.file : clip.audio.renderedFile));
            const bool rising = along != drawingIn.end() && along->second->isMoving();
            const auto risen = [&] (float x) { return kf::limit (0.0f, 1.0f, (along->second->now() * 1.3f - (x - r.getX()) / kf::largest (1.0f, r.getWidth())) / 0.3f); };
            for (float x = kf::largest (r.getX(), (float) laneArea().getX()); x < kf::smallest (r.getRight(), (float) laneArea().getRight()); x += 1.0f)
            {
                double src;
                if (clip.audio.warp != WarpMode::Off && clip.audio.sourceBpm > 0)
                    src = clip.audio.sourceStart + (double) (tickAt (x) - (clip.start - clip.offset)) / PPQ * 60.0 / clip.audio.sourceBpm;
                else
                    src = clip.audio.sourceStart + tempo.secondsAt (tickAt (x)) - clipStartSec + (tempo.secondsAt (clip.start) - tempo.secondsAt (clip.start - clip.offset));
                const int i = (int) (src * rate / 256.0);
                if (i < 0 || i >= (int) pk.size()) continue;
                const float h = kf::smallest (1.0f, (float) (pk[(size_t) i] * gain)) * half * (rising ? risen (x) : 1.0f);
                // The part the playhead has just run over, lit as a note is (0212).
                const float just = lighting && x >= trailFrom && x <= trailTo ? playing.lit (tickAt (x), tickAt (x + 1.0f)) : 0.0f;
                if (just > 0.0f)
                {
                    g.setColour (kf::draw::Colour (0xffffffff).withAlpha ((darkMarks ? 0.6f : 0.24f) * just));
                    g.fillRect (x, r.getY(), 1.0f, r.getHeight());
                    g.setColour (kf::draw::Colour (0xffffffff).withAlpha (0.5f * just));
                    g.fillRect (x, mid - h - 2.0f, 1.0f, h * 2.0f + 4.0f);
                    g.setColour (marks);
                }
                g.fillRect (x, mid - h, 1.0f, kf::largest (1.0f, h * 2.0f));
                if (just > 0.0f) g.setColour (waveColour);
            }
        }
        // Warp markers: drag one to move that moment of the audio.
        const auto drawWarp = [&] (Tick tick, float there)
        {
            const float x = xOf (clip.start - clip.offset + tick);
            if (x < r.getX() - 1 || x > r.getRight() + 1) return;
            g.setColour (theme::control);
            g.fillRect (x - 0.5f, r.getY() - 16.0f, 1.5f, (r.getHeight() + 16.0f) * there);
            kf::draw::Path tri;
            tri.addTriangle (x - 4.0f * there, r.getY() - 16.0f, x + 4.0f * there, r.getY() - 16.0f, x, r.getY() - 16.0f + 6.0f * there);
            g.fillPath (tri);
        };
        for (auto& m : clip.audio.markers) drawWarp (m.tick, warpsCome.come ({ clip.id, m.tick }));
        for (auto& [which, nothing] : warpsCome.going()) if (which.first == clip.id) drawWarp (which.second, warpsCome.there (which));
    }
    // Fades: shaded over, with a handle at the top to drag (decision 0030); an FX
    // clip's are how its effects come in and go out (0172).
    if (! clip.isMidi() || t.isFx())
    {
        const auto& tempo = c.project.tempo;
        const float full = r.getRight() - r.getX();
        const float inW = kf::limit (0.0f, full, xOf (tempo.tickAt (tempo.secondsAt (clip.start) + clip.audio.fadeIn)) - xOf (clip.start));
        const float outW = kf::limit (0.0f, full, xOf (clip.end()) - xOf (tempo.tickAt (tempo.secondsAt (clip.end()) - clip.audio.fadeOut)));
        // Away from the waveform's own colour, so it's still seen under it.
        g.setColour (t.isFx() || ! darkMarks ? theme::ink.withAlpha (0.45f) : kf::draw::Colour (0xffffffff).withAlpha (0.45f));
        if (inW > 0.5f)
        {
            kf::draw::Path p;
            p.startNewSubPath (r.getX(), r.getBottom());
            for (int i = 0; i <= 16; ++i)
                p.lineTo (r.getX() + inW * (float) i / 16.0f, r.getBottom() - r.getHeight() * std::sin (kf::halfPi<float> * (float) i / 16.0f));
            p.lineTo (r.getX(), r.getY());
            p.closeSubPath();
            g.fillPath (p);
        }
        if (outW > 0.5f)
        {
            kf::draw::Path p;
            p.startNewSubPath (r.getRight(), r.getBottom());
            for (int i = 0; i <= 16; ++i)
                p.lineTo (r.getRight() - outW * (float) i / 16.0f, r.getBottom() - r.getHeight() * std::sin (kf::halfPi<float> * (float) i / 16.0f));
            p.lineTo (r.getRight(), r.getY());
            p.closeSubPath();
            g.fillPath (p);
        }
        g.setColour (theme::control);
        g.fillRect (kf::draw::Rect (7.0f, 7.0f).withCentre ({ r.getX() + inW, r.getY() + 4.0f }));
        g.fillRect (kf::draw::Rect (7.0f, 7.0f).withCentre ({ r.getRight() - outW, r.getY() + 4.0f }));
    }
    g.restoreState();
}

void Arrange::drawAutomation (Pen& g, const Track& t, const AutomationLane& lane, kf::draw::IntRect r)
{
    g.setColour (theme::sunken);
    g.fillRect (r);
    auto header = kf::draw::IntRect (0, r.getY(), headerWidth(), r.getHeight());
    g.setColour (theme::ground);
    g.fillRect (header);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    kf::String name = lane.target.kind == AutoTarget::Kind::Volume ? "Volume"
                : lane.target.kind == AutoTarget::Kind::Pan ? "Pan"
                : kf::String (lane.target.paramName);
    if (const auto* d = const_cast<Project&> (c.project).device (lane.target.device)) name = kf::String (d->plugin.name) + ": " + name;
    g.drawFittedText (name, header.reduced (theme::px (14) + c.project.depth (t.id) * theme::px (10), 2), kf::draw::centredLeft, 2);
    g.setColour (theme::rule);
    g.fillRect (header.getX(), header.getBottom() - 1, getWidth(), 1);

    g.saveState();
    g.reduceClipRegion (r);
    auto yOf = [&] (double v) { return (float) r.getBottom() - 3 - (float) v * (float) (r.getHeight() - 6); };
    kf::draw::Path p;
    bool first = true;
    const auto before = linesFrom.find (lane.id);
    const auto* was = linesMove.isMoving() && before != linesFrom.end() ? &before->second : nullptr;   // from the line it had (0207)
    const auto valueAt = [&] (Tick t)
    {
        const double v = edit::valueAt (lane, t, 0.5);
        if (was == nullptr) return v;
        const double v0 = edit::valueAt (*was, t, 0.5);
        return v0 + (v - v0) * linesMove.now();
    };
    for (float x = (float) r.getX(); x <= (float) r.getRight(); x += 2.0f)
    {
        const float y = yOf (valueAt (tickAt (x)));
        if (first) { p.startNewSubPath (x, y); first = false; } else p.lineTo (x, y);
    }
    g.setColour (trackColour (t));
    g.strokePath (p, kf::draw::Stroke (1.5f));
    const auto drawPoint = [&] (Tick tick, double value, float there)
    {
        const float d = 3.5f * there;
        g.setColour (theme::control);
        g.fillEllipse (xOf (tick) - d, yOf (was != nullptr ? valueAt (tick) : value) - d, d * 2.0f, d * 2.0f);   // on the line as it goes
    };
    for (auto& pt : lane.points) drawPoint (pt.tick, pt.value, pointsCome.come ({ lane.id, pt.tick }));
    for (auto& [which, value] : pointsCome.going()) if (which.first == lane.id) drawPoint (which.second, value, pointsCome.there (which));
    g.restoreState();
}

void Arrange::drawTake (Pen& g, const Track& t, int index, kf::draw::IntRect r)
{
    const auto& v = t.version();
    const auto& take = v.takes[(size_t) index];
    g.setColour (theme::sunken);
    g.fillRect (r);
    auto header = kf::draw::IntRect (0, r.getY(), headerWidth(), r.getHeight());
    g.setColour (theme::ground);
    g.fillRect (header);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText (kf::String (take.name), header.reduced (theme::px (14) + c.project.depth (t.id) * theme::px (10), 2), kf::draw::centredLeft, true);
    g.setColour (theme::rule);
    g.fillRect (0, r.getBottom() - 1, getWidth(), 1);

    g.saveState();
    g.reduceClipRegion (r);
    for (auto& clip : take.clips)
    {
        kf::draw::Rect box (xOf (clip.start), (float) r.getY() + 3, kf::largest (3.0f, xOf (clip.end()) - xOf (clip.start)), (float) r.getHeight() - 6);
        g.setColour (theme::underWords (trackColour (t), 0.3f));
        g.fillRoundedRectangle (box, 3.0f);
    }
    // Where the comp uses this take: brighter, with the accent along its top (it's "on" there).
    for (auto& seg : v.comp)
    {
        if (seg.take != take.id) continue;
        for (auto& clip : take.clips)
        {
            const Tick a = std::max (seg.start, clip.start), b = std::min (seg.end, clip.end());
            if (b <= a) continue;
            kf::draw::Rect box (xOf (a), (float) r.getY() + 3, kf::largest (2.0f, xOf (b) - xOf (a)), (float) r.getHeight() - 6);
            g.setColour (theme::underWords (trackColour (t), 0.6f));
            g.fillRect (box);
            g.setColour (theme::accent);
            g.fillRect (box.withHeight (3.0f));
        }
    }
    // A swipe in progress.
    if (drag == Drag::Swipe && swipeTake == index && dragTrack == t.id)
    {
        const float a = xOf (std::min (swipeFrom, swipeTo)), b = xOf (std::max (swipeFrom, swipeTo));
        g.setColour (theme::accent.withAlpha (0.25f));
        g.fillRect (kf::draw::Rect (a, (float) r.getY(), kf::largest (2.0f, b - a), (float) r.getHeight()));
    }
    g.restoreState();
}

void Arrange::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    draw (g);
}

void Arrange::draw (Pen& g)
{
    g.fillAll (theme::roll);
    const auto lanes = laneArea();
    int top = 0;
    drawRuler (g, { 0, top, getWidth(), theme::px (36) });
    top += theme::px (36);
    // One that's opening or shutting is drawn whole, and as much of it seen as it's open.
    const auto lane = [&] (int h, int whole, void (Arrange::*drawLane) (Pen&, kf::draw::IntRect))
    {
        if (h <= 0) return;
        Pen::ScopedSaveState keep (g);
        if (h < whole) g.reduceClipRegion (kf::draw::IntRect (0, top, getWidth(), h));
        (this->*drawLane) (g, { 0, top, getWidth(), whole });
        top += h;
    };
    lane (sectionLaneHeight(), theme::px (20), &Arrange::drawSectionLane);
    lane (chordLaneHeight(), theme::px (24), &Arrange::drawChordLane);
    lane (tempoLaneHeight(), theme::px (48), &Arrange::drawTempoLane);

    g.saveState();
    g.reduceClipRegion (kf::draw::IntRect (0, lanes.getY(), getWidth(), lanes.getHeight()));

    // Grid.
    const auto& tempo = c.project.tempo;
    const Tick from = tickAt ((float) lanes.getX()), to = tickAt ((float) lanes.getRight());
    for (int bar = std::max (0, tempo.barAt (from)); tempo.barStart (bar) <= to; ++bar)
    {
        const auto& m = tempo.meterAtBar (bar);
        const Tick start = tempo.barStart (bar);
        // The arrangement's grid (the top bar's Grid), as fine as the zoom lets it be seen.
        const Tick step = std::max<Tick> (c.snap ? c.arrangeGrid : PPQ, timeline.lineStep (m, 14.0f));
        for (Tick t = start; t < start + m.barTicks(); t += step)
        {
            g.setColour (t == start ? theme::rule : theme::lane);
            g.fillRect (xOf (t), (float) lanes.getY(), 1.0f, (float) lanes.getHeight());
        }
    }
    if (c.project.loop.on || loopOn.isMoving())
    {
        g.setColour (theme::accent.withAlpha (loopOn.isMoving() ? 0.04f * loopOn.now() : 0.04f));
        g.fillRect (kf::draw::Rect (xOf (c.project.loop.start), (float) lanes.getY(), xOf (c.project.loop.end) - xOf (c.project.loop.start), (float) lanes.getHeight()));
    }

    for (auto& row : rows)
    {
        // Off screen first: with thousands of tracks only what's seen is looked up (0175).
        kf::draw::IntRect rr (lanes.getX(), lanes.getY() + row.y - scrollY, lanes.getWidth(), row.h);
        if (rr.getBottom() < lanes.getY() || rr.getY() > lanes.getBottom()) continue;
        const auto* t = c.project.track (row.track);
        if (! t) continue;
        // A row that's opening is drawn whole, and as much of it seen as it's open.
        std::optional<Pen::ScopedSaveState> cut;
        if (row.h < row.whole)
        {
            if (row.h <= 0) continue;
            cut.emplace (g);
            g.reduceClipRegion (rr);
            rr = rr.withHeight (row.whole);
        }
        if (row.automation >= 0)
        {
            drawAutomation (g, *t, t->automation[(size_t) row.automation], rr);
            continue;
        }
        if (row.take >= 0)
        {
            drawTake (g, *t, row.take, rr);
            continue;
        }
        const bool chosen = std::find (c.selectedTracks.begin(), c.selectedTracks.end(), t->id) != c.selectedTracks.end();
        if (chosen) { g.setColour (theme::text.withAlpha (0.03f)); g.fillRect (rr); }
        if (t->isFolder())
        {
            // A folder shows where its tracks have clips.
            // Its tracks follow it in the song (edit::moveTrack): read only those.
            g.setColour (trackColour (*t).withAlpha (0.25f));
            std::set<Id> inside { t->id };
            const int from = c.project.indexOf (t->id);
            for (size_t i = (size_t) kf::largest (0, from + 1); from >= 0 && i < c.project.tracks.size(); ++i)
            {
                const auto& x = c.project.tracks[i];
                if (! inside.count (x.parent)) break;
                inside.insert (x.id);
                for (auto& clip : x.clips())
                    g.fillRect (kf::draw::Rect (xOf (clip.start), (float) rr.getY() + 6, xOf (clip.end()) - xOf (clip.start), (float) rr.getHeight() - 12));
            }
        }
        for (auto& clip : t->clips())
        {
            if (clip.id == dragClip && (drag == Drag::MoveClip || drag == Drag::TrimStart || drag == Drag::TrimEnd) && ! copying) continue;
            if (drag == Drag::MoveClip && ! copying && dragClip != 0 && c.selectedClips.count (dragClip) && c.selectedClips.count (clip.id)) continue;
            const float x0 = xOf (clip.start), x1 = xOf (clip.end());
            if (x1 < (float) lanes.getX() || x0 > (float) lanes.getRight()) continue;
            std::optional<Pen::ScopedSaveState> uncovered;
            if (clip.id == captured && capturedComes.isMoving())
            {
                uncovered.emplace (g);
                g.reduceClipRegion (kf::draw::Rect (x0, (float) rr.getY(), kf::largest (1.0f, (x1 - x0) * capturedComes.now()), (float) rr.getHeight()).toNearestInt());
            }
            drawComing (g, *t, clip, { x0, (float) rr.getY() + 2, kf::largest (3.0f, x1 - x0), (float) rr.getHeight() - 4 },
                        c.selectedClips.count (clip.id) > 0, clipsCome.come (clip.id));
        }
        for (auto& [id, was] : clipsCome.going())
            if (was.track == t->id)
            {
                Clip ghost;
                ghost.name = was.name; ghost.start = was.start; ghost.length = was.end - was.start; ghost.colour = was.colour; ghost.muted = was.muted;
                drawComing (g, *t, ghost, { xOf (was.start), (float) rr.getY() + 2, kf::largest (3.0f, xOf (was.end) - xOf (was.start)), (float) rr.getHeight() - 4 },
                            false, clipsCome.there (id));
            }
        // Doubling the note pointed at in the piano roll (0157): lit where it plays it.
        for (auto& d : c.doubling)
            if (d.track == t->id)
            {
                const kf::draw::Rect lit (xOf (c.doublingFrom), (float) rr.getY() + 1, kf::largest (4.0f, xOf (c.doublingTo) - xOf (c.doublingFrom)), (float) rr.getHeight() - 2);
                g.setColour (theme::playhead);
                g.drawRoundedRectangle (lit, 4.0f, 2.0f);
                g.setFont (theme::font (theme::smallPoints));
                const kf::String label = d.exact ? "Doubles it" : "Doubles it in octaves";
                const auto tag = kf::draw::Rect (lit.getX() + 3, lit.getY() + 3, (float) kf::draw::textWidthInt (label, g.getCurrentFont()) + 8.0f, (float) theme::px (16));
                g.setColour (theme::ground);
                g.fillRoundedRectangle (tag, 3.0f);
                g.setColour (theme::text);
                g.drawText (label, tag.toNearestInt(), kf::draw::centred, false);
            }
        // The take being recorded, growing to the playhead in the arm's colour (the UAT).
        if (t->armed && t->holdsClips())
            if (const auto [from, to] = c.recordingTake(); from >= 0)
            {
                const auto colour = t->armFor == ArmFor::Audio || t->armFor == ArmFor::Both ? theme::armAudio : theme::armMidi;
                const kf::draw::Rect take (xOf (from), (float) rr.getY() + 2, kf::largest (3.0f, xOf (to) - xOf (from)), (float) rr.getHeight() - 4);
                g.setColour (theme::underWords (colour, 0.35f));
                g.fillRoundedRectangle (take, 4.0f);
                g.setColour (colour);
                g.drawRoundedRectangle (take.reduced (0.5f), 4.0f, 1.0f);
                g.setColour (theme::text);
                g.setFont (theme::font (theme::smallPoints));
                g.drawText ("Recording", take.reduced (6, 2).toNearestInt(), kf::draw::topLeft, false);
            }
        g.setColour (theme::lane);
        g.fillRect (lanes.getX(), lanes.getY() + row.y - scrollY + row.h - 1, lanes.getWidth(), 1);
    }

    // The others chosen with it, where they'd land.
    for (auto& m : movingTogether())
    {
        if (m.clip == dragClip) continue;
        const auto* clip = c.project.clip (m.clip);
        if (! clip) continue;
        for (auto& row : rows)
            if (row.track == m.track && row.isClips())
            {
                Clip ghost = *clip;
                ghost.start = m.start;
                drawClip (g, *c.project.track (m.track), ghost,
                          { xOf (m.start), (float) (lanes.getY() + row.y - scrollY + 2), xOf (m.start + clip->length) - xOf (m.start), (float) row.h - 4 }, true);
            }
    }
    // A clip being dragged, where it would land.
    if (dragClip != 0 && (drag == Drag::MoveClip || drag == Drag::TrimStart || drag == Drag::TrimEnd))
    {
        const Track* owner = nullptr;
        if (const auto* clip = c.project.clip (dragClip, &owner))
            for (auto& row : rows)
                if (row.track == previewTrack && row.isClips())
                {
                    Clip ghost = *clip;
                    ghost.start = previewStart;
                    ghost.length = previewEnd - previewStart;
                    if (drag == Drag::TrimStart) ghost.offset += previewStart - clip->start;
                    drawClip (g, *c.project.track (previewTrack), ghost,
                              { xOf (previewStart), (float) (lanes.getY() + row.y - scrollY + 2), xOf (previewEnd) - xOf (previewStart), (float) row.h - 4 }, true);
                }
    }
    g.restoreState();

    // The header column's ground under the headers' gaps.
    g.setColour (theme::ground);
    if (rowsMove.isMoving()) g.fillRect (0, lanes.getY(), headerWidth(), lanes.getHeight());   // and where one's closing up
    g.fillRect (0, lanes.getY() + contentHeight - scrollY, headerWidth(), kf::largest (0, lanes.getBottom() - (lanes.getY() + contentHeight - scrollY)));
    g.setColour (theme::rule);
    g.fillRect (headerWidth() - 1, rulerHeight(), 1, getHeight());
}

void Arrange::paintOver (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    drawOver (g);
}

void Arrange::drawOver (Pen& g)
{
    const auto lanes = laneArea();
    // The cursor (where Play starts) and the playhead.
    const float cx = xOf (c.cursor);
    if (cx >= (float) lanes.getX())
    {
        g.setColour (theme::edge);
        g.fillRect (cx, 0.0f, 1.0f, (float) getHeight() - theme::px (12));
    }
    paintTool (g);
    if (drag == Drag::Box)
    {
        // As the piano roll's box (0141).
        const auto r = kf::draw::IntRect (boxFrom, boxTo).toFloat().getIntersection (lanes.toFloat());
        g.setColour (theme::accent.withAlpha (0.15f));
        g.fillRect (r);
        g.setColour (theme::accent);
        g.drawRect (r, 1.0f);
    }
    if (drag == Drag::Section)
    {
        // The bar it would start on, down every track.
        const float x = xOf (sectionTo);
        g.setColour (theme::playhead);
        g.fillRect (x - 1.0f, 0.0f, 2.0f, (float) getHeight() - theme::px (12));
    }
    if (c.engine.isPlaying())
    {
        const float x = lastPlayheadX = playheadX();
        if (x >= (float) lanes.getX())
        {
            g.setColour (theme::playhead);
            g.fillRect (x - 0.5f, 0.0f, 2.0f, (float) getHeight() - theme::px (12));
        }
    }
}

//==============================================================================
const Arrange::Row* Arrange::rowAt (int y) const
{
    const int local = y - laneArea().getY() + scrollY;
    for (auto& r : rows) if (local >= r.y && local < r.y + r.h) return &r;
    return nullptr;
}

const Clip* Arrange::clipAt (kf::draw::IntPoint p, const Track** owner) const
{
    const auto* row = rowAt (p.y);
    if (! row || ! row->isClips()) return nullptr;
    const auto* t = c.project.track (row->track);
    if (! t) return nullptr;
    const Tick at = tickAt ((float) p.x);
    for (auto it = t->clips().rbegin(); it != t->clips().rend(); ++it)
        if (at >= it->start && at < it->end())
        {
            if (owner) *owner = t;
            return &*it;
        }
    return nullptr;
}

kf::String Arrange::getTooltip() const
{
    // The Sections lane says how to move a section.
    const auto pos = lastMouse;
    const int lane = theme::px (36);
    if (sectionLaneHeight() > 0 && pos.y >= lane && pos.y < lane + sectionLaneHeight() && pos.x >= headerWidth())
        return kf::String (theme::wrapTip ("Click a section to go to it. Shift-drag it to move it, with all its music, to another bar: what's there moves out of its way. Right-click for more.").toStdString());
    return {};
}

void Arrange::mouseMove (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    lastMouse = e.getPosition();
    const auto lanes = laneArea();
    // What the pointer is over, for the message line (0070).
    const auto* over = lanes.contains (e.getPosition()) ? clipAt (e.getPosition()) : nullptr;
    c.hover (over ? over->id : 0);
    if (! lanes.contains (e.getPosition())) { setMouseCursor (kf::ui::Cursor::Kind::normal); return; }
    // A tool's own pointer over the lanes (decision 0092).
    if (c.arrangeTool.tool != tools::Tool::Select && ! (c.arrangeTool.tool == tools::Tool::Draw && over))
    {
        setMouseCursor (toolicons::cursor (c.arrangeTool.tool));
        toolMove (e);
        return;
    }
    if (const auto* clip = over)
    {
        const float edge = (float) theme::px (6);
        const float x0 = xOf (clip->start), x1 = xOf (clip->end());
        const auto* row = rowAt (e.y);
        const bool onBar = row && (float) e.y <= (float) (lanes.getY() + row->y - scrollY) + nameBarHeight (row->h);
        if ((float) e.x < x0 + edge || (float) e.x > x1 - edge || e.mods.isShiftDown()) setMouseCursor (kf::ui::Cursor::Kind::leftRightResize);
        else if (onBar || e.mods.isAltDown()) setMouseCursor (kf::ui::Cursor::Kind::draggingHand);
        else setMouseCursor (kf::ui::Cursor::Kind::iBeam);   // a time range (0141)
    }
    else if (const auto* row = rowAt (e.y); row && row->isClips())
        setMouseCursor (e.y < lanes.getY() + row->y - scrollY + row->h / 2 ? kf::ui::Cursor::Kind::crosshair : kf::ui::Cursor::Kind::iBeam);
    else setMouseCursor (kf::ui::Cursor::Kind::normal);
}

void Arrange::mouseExit (const kf::ui::Mouse&) { c.hover (0); }

void Arrange::mouseDown (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    // What the lower zone showed before this press, for a clip dragged out of the
    // arrangement onto it (0152): the press opens the clip in the editor.
    pressFocus = c.focusTrack;
    pressZone = c.zoneTab;
    drag = Drag::None;
    dragClip = 0;
    copying = false;
    toolDrag.reset();
    // Control-right-click: the toolbox (decision 0092). Control-click alone stays the Mac's right-click.
    if (e.mods.isCtrlDown() && e.mods.isRightButtonDown()) { showToolBox (e.getScreenPosition()); return; }
    // A tool takes the left click (ArrangeTools.cpp); Select mostly leaves it to what follows.
    if (! e.mods.isPopupMenu() && toolDown (e)) return;
    if (! c.range.empty() && ! e.mods.isPopupMenu()) { c.range = {}; c.viewChanged(); }
    const auto lanes = laneArea();
    const int rulerTop = 0, rulerBottom = theme::px (36);

    if (e.y >= rulerTop && e.y < rulerBottom && e.x >= lanes.getX())
    {
        // Upper half of the ruler: locate. Lower half: draw the loop range.
        if (e.y > rulerBottom - theme::px (14) || e.mods.isShiftDown())
        {
            drag = Drag::Loop;
            dragOrigin = c.arrangeSnap (tickAt ((float) e.x));
        }
        else
        {
            drag = Drag::Cursor;
            c.locate (c.arrangeSnap (tickAt ((float) e.x)));
        }
        return;
    }
    if (e.y >= rulerBottom && e.y < rulerBottom + sectionLaneHeight() && e.x >= lanes.getX())
    {
        const Tick at = tickAt ((float) e.x);
        const auto* sec = song::sectionAt (c.project, at);
        if (e.mods.isPopupMenu()) sectionMenu (sec ? sec->id : 0, at);
        else if (sec && e.mods.isShiftDown())
        {
            // Shift-drag: the section, and everything in it, to another bar.
            drag = Drag::Section;
            dragSection = sec->id;
            dragOrigin = at;
            sectionTo = sec->start;
        }
        else if (sec) c.locate (sec->start);
        return;
    }
    if (inChordLane (e.getPosition()))
    {
        const Tick at = tickAt ((float) e.x);
        if (e.mods.isPopupMenu()) { chordLaneMenu (at); return; }
        // The line between two typed chords, dragged (0158).
        for (size_t i = 0; i + 1 < chords.size(); ++i)
            if (chords[i].typed != 0 && chords[i + 1].typed != 0 && chords[i].end == chords[i + 1].start
                && std::abs ((float) e.x - xOf (chords[i].end)) <= (float) theme::px (5))
            {
                drag = Drag::ChordEdge;
                chordEdge = chords[i].typed;
                chordEdgeTo = chords[i].end;
                return;
            }
        for (auto& ch : chords) if (at >= ch.start && at < ch.end) { c.locate (ch.start); return; }
        c.locate (c.arrangeSnap (at));
        return;
    }
    if (c.showTempoLane)
    {
        const int tt = theme::px (36) + sectionLaneHeight() + chordLaneHeight();
        if (e.y >= tt && e.y < tt + theme::px (48) && e.x >= lanes.getX())
        {
            drag = Drag::Tempo;
            dragOrigin = c.arrangeSnap (tickAt ((float) e.x));
            return;
        }
    }
    // Right-click under the tracks, in the track panel or the lanes: add one.
    if (e.mods.isPopupMenu() && e.y >= lanes.getY() && e.y < lanes.getBottom() && ! rowAt (e.y)) { trackPanelMenu(); return; }
    if (! lanes.contains (e.getPosition())) return;

    const auto* row = rowAt (e.y);
    if (! row) { c.locate (c.arrangeSnap (tickAt ((float) e.x))); return; }

    if (row->take >= 0)
    {
        if (e.mods.isPopupMenu()) { laneMenu (*row, e.getPosition()); return; }
        // Swiping across a take's lane uses that take there.
        drag = Drag::Swipe;
        dragTrack = row->track;
        swipeTake = row->take;
        swipeFrom = swipeTo = tickAt ((float) e.x);
        return;
    }

    if (row->automation >= 0)
    {
        auto* t = c.project.track (row->track);
        auto& lane = t->automation[(size_t) row->automation];
        kf::draw::IntRect rr (lanes.getX(), lanes.getY() + row->y - scrollY, lanes.getWidth(), row->h);
        dragLane = lane.id;
        dragTrack = t->id;
        dragPoint = -1;
        for (size_t i = 0; i < lane.points.size(); ++i)
        {
            const float px = xOf (lane.points[i].tick);
            const float py = (float) rr.getBottom() - 3 - (float) lane.points[i].value * (float) (rr.getHeight() - 6);
            if (std::abs (px - (float) e.x) < 6 && std::abs (py - (float) e.y) < 6) dragPoint = (int) i;
        }
        if (e.mods.isPopupMenu())
        {
            if (dragPoint > 0)
            {
                const int idx = dragPoint, laneIndex = row->automation;
                const Id tid = t->id;
                c.apply ("Delete Point", [=] (Project& p)
                {
                    auto& l = p.track (tid)->automation[(size_t) laneIndex];
                    l.points.erase (l.points.begin() + idx);
                });
            }
            else laneMenu (*row, e.getPosition());
            return;
        }
        if (dragPoint < 0)
        {
            const double v = kf::limit (0.0, 1.0, (double) ((float) rr.getBottom() - 3 - (float) e.y) / (rr.getHeight() - 6));
            const Tick at = c.arrangeSnap (tickAt ((float) e.x));
            const int laneIndex = row->automation;
            const Id tid = t->id;
            c.apply ("Add Point", [=] (Project& p) { edit::addPoint (p.track (tid)->automation[(size_t) laneIndex], { at, v }); });
            auto& l = c.project.track (tid)->automation[(size_t) laneIndex];
            for (size_t i = 0; i < l.points.size(); ++i) if (l.points[i].tick == at) dragPoint = (int) i;
        }
        drag = Drag::Point;
        dragOrigin = row->automation;
        return;
    }

    const Track* owner = nullptr;
    const auto* clip = clipAt (e.getPosition(), &owner);
    if (clip)
    {
        if (e.mods.isPopupMenu())
        {
            if (! c.selectedClips.count (clip->id)) c.selectClip (clip->id, false);
            clipMenu (clip->id);
            return;
        }
        // Shift-click a range, Option-click adds (Option-drag still copies),
        // Command-click adds or takes away (decision 0053).
        // Select's Click Adds or Takes Away: a plain click is a Command-click (decision 0092).
        const bool adds = c.arrangeTool.tool == tools::Tool::Select && c.arrangeTool.mode() == tools::selectmode::ClickAddsOrRemoves
                          && ! (e.mods.isShiftDown() || e.mods.isAltDown() || e.mods.isCommandDown());
        c.chooseClip (clip->id, kf::ui::Modifiers (e.mods.flags | (adds ? kf::ui::Modifiers::command : 0)));
        c.focusOn (owner->id);
        if (owner->locked || clip->locked) return;
        if (! clip->isMidi() || owner->isFx())
        {
            // The fade handles sit at the top corners of the waveform, under the name.
            const auto& tempo = c.project.tempo;
            const float title = kf::smallest (16.0f, (float) laneHeightOf (*owner) * 0.4f);
            const float top = (float) (laneArea().getY() + rowAt (e.y)->y - scrollY) + 2.0f + title + 4.0f;
            const float inX = xOf (tempo.tickAt (tempo.secondsAt (clip->start) + clip->audio.fadeIn));
            const float outX = xOf (tempo.tickAt (tempo.secondsAt (clip->end()) - clip->audio.fadeOut));
            const float reach = (float) theme::px (6);
            if (std::abs ((float) e.y - top) <= reach && (std::abs ((float) e.x - inX) <= reach || std::abs ((float) e.x - outX) <= reach))
            {
                drag = std::abs ((float) e.x - inX) <= std::abs ((float) e.x - outX) ? Drag::FadeIn : Drag::FadeOut;
                dragClip = clip->id;
                dragBefore = c.project;
                return;
            }
        }
        if (! clip->isMidi())
            for (size_t i = 0; i < clip->audio.markers.size(); ++i)
            {
                const float mx = xOf (clip->start - clip->offset + clip->audio.markers[i].tick);
                if (std::abs (mx - (float) e.x) <= (float) theme::px (4))
                {
                    drag = Drag::WarpMarker;
                    dragClip = clip->id;
                    dragPoint = (int) i;
                    dragBefore = c.project;
                    return;
                }
            }
        dragClip = clip->id;
        dragTrack = owner->id;
        dragOrigin = tickAt ((float) e.x);
        dragOffset = dragOrigin - clip->start;
        previewStart = clip->start;
        previewEnd = clip->end();
        previewTrack = owner->id;
        const float edge = (float) theme::px (6);
        trimShift = 0;
        shiftTrim = false;
        if ((float) e.x < xOf (clip->start) + edge) drag = Drag::TrimStart;
        else if ((float) e.x > xOf (clip->end()) - edge) drag = Drag::TrimEnd;
        else if (e.mods.isShiftDown() && ! e.mods.isAltDown() && ! e.mods.isCommandDown())
        {
            // Shift-drag anywhere on a clip resizes it from its nearer edge, which
            // follows the pointer from where it was (0095). A Shift-click still chooses.
            drag = (float) e.x < (xOf (clip->start) + xOf (clip->end())) / 2.0f ? Drag::TrimStart : Drag::TrimEnd;
            trimShift = (drag == Drag::TrimStart ? clip->start : clip->end()) - dragOrigin;
            shiftTrim = true;
        }
        else if (e.mods.isAltDown() && ! e.mods.isShiftDown()) { drag = Drag::MoveClip; copying = true; }   // Option-drag copies, from anywhere on it
        // By its name bar, it moves; lower down, a drag marks a time range, as in Ableton (0141).
        else if ((float) e.y <= (float) (laneArea().getY() + rowAt (e.y)->y - scrollY) + nameBarHeight (rowAt (e.y)->h))
            drag = Drag::MoveClip;
        else drag = Drag::ClipBody;
        return;
    }

    // Empty lane: choose the track (Shift, Option and Command as on its header), put the cursor here.
    const bool adds = e.mods.isShiftDown() || e.mods.isAltDown() || e.mods.isCommandDown();
    boxBefore = c.selectedClips;
    boxAdds = e.mods.isShiftDown() || e.mods.isCommandDown();
    c.chooseTrack (row->track, kf::ui::Modifiers (e.mods.flags), c.arrangeOrder());
    if (! adds) c.selectedClips.clear();
    if (e.mods.isPopupMenu()) { laneMenu (*row, e.getPosition()); return; }
    c.locate (c.arrangeSnap (tickAt ((float) e.x)));
    // A drag from here: in the upper half, a box choosing clips; in the lower half, a time range (0141).
    dragTrack = row->track;
    drag = e.y < laneArea().getY() + row->y - scrollY + row->h / 2 ? Drag::UpperHalf : Drag::LowerHalf;
    boxFrom = boxTo = e.getPosition();
}

// A time range from where the mouse went down, as the Range tool marks one (0141).
void Arrange::startRange (const uikf::Event& e)
{
    const auto* row = rowAt (e.getMouseDownY());
    if (! row) return;
    ToolDrag d;
    d.tool = tools::Tool::Range;
    d.down = d.at = e.getMouseDownPosition();
    const Tick at = tickAt ((float) e.getMouseDownX());
    d.downTick = d.lastTick = e.mods.isCommandDown() ? at : c.arrangeSnap (std::max<Tick> (0, at));
    d.track = row->track;
    c.selectedClips.clear();
    c.range = { { row->track }, d.downTick, d.downTick };
    toolDrag = d;
    drag = Drag::None;
    toolDragTo (e);
}

std::set<Id> Arrange::clipsInBox (kf::draw::IntRect box) const
{
    std::set<Id> in;
    const auto lanes = laneArea();
    for (const auto& row : rows)
    {
        if (! row.isClips()) continue;
        const int top = lanes.getY() + row.y - scrollY + 2, bottom = top + row.h - 4;
        if (bottom < box.getY() || top > box.getBottom()) continue;
        const auto* t = c.project.track (row.track);
        if (! t) continue;
        for (const auto& clip : t->clips())
        {
            const float x0 = xOf (clip.start), x1 = xOf (clip.end());
            if (x1 >= (float) box.getX() && x0 <= (float) box.getRight()) in.insert (clip.id);
        }
    }
    return in;
}

// The box follows the pointer: everything it touches is chosen, with what was chosen before when adding.
void Arrange::boxTo_ (kf::draw::IntPoint to)
{
    boxTo = to;
    auto chosen = boxAdds ? boxBefore : std::set<Id> {};
    for (auto id : clipsInBox (kf::draw::IntRect (boxFrom, boxTo))) chosen.insert (id);
    c.selectedClips = chosen;
    if (! chosen.empty() && ! chosen.count (c.selectedClip)) c.selectedClip = *chosen.begin();
    c.viewChanged();
    repaint();
}

void Arrange::mouseDrag (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    if (toolDrag) { toolDragTo (e); return; }
    const Tick at = tickAt ((float) e.x);
    // A press that waited to see: once the mouse has moved, a time range or a box (0141).
    const bool moved = e.getDistanceFromDragStart() > 3;
    if ((drag == Drag::ClipBody || drag == Drag::LowerHalf) && moved) { startRange (e); return; }
    if (drag == Drag::UpperHalf && moved) drag = Drag::Box;
    switch (drag)
    {
        case Drag::Box: boxTo_ (e.getPosition()); break;
        case Drag::ClipBody: case Drag::LowerHalf: case Drag::UpperHalf: break;
        case Drag::Cursor: c.locate (c.arrangeSnap (std::max<Tick> (0, at))); break;
        case Drag::Loop:
        {
            const Tick here = c.arrangeSnap (std::max<Tick> (0, at));
            if (here == dragOrigin) break;
            c.project.loop.start = std::min (dragOrigin, here);
            c.project.loop.end = std::max (dragOrigin, here);
            c.project.loop.on = true;
            c.refresh();
            break;
        }
        case Drag::MoveClip:
        {
            const auto* clip = c.project.clip (dragClip);
            if (! clip) break;
            // Dragged down out of the arrangement: the clip goes as a drag of its own, onto
            // what takes clips there (the Clip Launcher's slots, 0152). It stays where it was.
            if (e.y > getHeight() + theme::px (4))
            {
                // The lower zone back as it was before the press, so what it's dragged to is there.
                c.focusOn (pressFocus);
                c.zoneTab = pressZone;
                c.viewChanged();
                if (onClipDraggedOut)
                {
                    const Id id = dragClip;
                    drag = Drag::None;
                    dragClip = 0;
                    repaint();
                    onClipDraggedOut (id);
                }
                else if (auto* carrier = peer())
                {
                    // Its name on a chip, carried by whatever carries the arrangement (JUCE's drag, or Kalibre's own window's).
                    const kf::String name (clip->name.empty() ? (c.project.track (dragTrack) ? c.project.track (dragTrack)->name : std::string()) : clip->name);
                    const int w = theme::px (160), h = theme::px (24);
                    auto chip = std::make_shared<kf::draw::List>();
                    {
                        Pen g (*chip);
                        g.setColour (theme::control);
                        g.fillRoundedRectangle (kf::draw::Rect (0, 0, (float) w, (float) h).reduced (1.0f), 4.0f);
                        g.setColour (theme::ink);
                        g.setFont (theme::font (theme::smallPoints, true));
                        g.drawFittedText (name, kf::draw::IntRect (0, 0, w, h).reduced (theme::px (6), 0), kf::draw::centredLeft, 1);
                    }
                    const Id id = dragClip;
                    drag = Drag::None;
                    dragClip = 0;
                    repaint();
                    // Held where it was pressed, kept on the chip (JUCE's getConstrainedPoint).
                    const kf::draw::Point offset { -std::clamp ((float) e.getMouseDownX(), 0.0f, (float) w), -std::clamp ((float) e.getMouseDownY(), 0.0f, (float) h) };
                    carrier->startDragOf ("clip:" + kf::String ((int64_t) id), chip, { (float) w, (float) h }, offset);
                }
                break;
            }
            previewStart = e.mods.isCommandDown() ? std::max<Tick> (0, at - dragOffset) : std::max<Tick> (0, c.arrangeSnap (at - dragOffset));
            previewEnd = previewStart + clip->length;
            copying = e.mods.isAltDown() && ! e.mods.isShiftDown();
            if (const auto* row = rowAt (e.y))
                if (row->isClips() && c.project.track (row->track)->holdsClips()) previewTrack = row->track;
            repaint();
            break;
        }
        case Drag::TrimStart:
        case Drag::TrimEnd:
        {
            const auto* clip = c.project.clip (dragClip);
            if (! clip) break;
            Tick snapped = e.mods.isCommandDown() ? at + trimShift : c.arrangeSnap (at + trimShift);
            snapped = c.zeroEdge (*clip, snapped).tick;   // onto a zero crossing, when that's on (decision 0054)
            if (drag == Drag::TrimStart) previewStart = kf::limit<Tick> (0, clip->end() - 1, snapped);
            else previewEnd = std::max (clip->start + 1, snapped);
            repaint();
            break;
        }
        case Drag::Point:
        {
            const auto* row = rowAt (e.y);
            auto* t = c.project.track (dragTrack);
            if (! t || dragPoint < 0) break;
            auto& lane = t->automation[(size_t) dragOrigin];
            if (dragPoint >= (int) lane.points.size()) break;
            const auto lanes = laneArea();
            int rowY = 0, rowH = theme::px (48);
            for (auto& r : rows) if (r.track == dragTrack && r.automation == (int) dragOrigin) { rowY = r.y; rowH = r.h; }
            kf::draw::IntRect rr (lanes.getX(), lanes.getY() + rowY - scrollY, lanes.getWidth(), rowH);
            kf::ignoreUnused (row);
            auto& pt = lane.points[(size_t) dragPoint];
            pt.value = kf::limit (0.0, 1.0, (double) ((float) rr.getBottom() - 3 - (float) e.y) / (rr.getHeight() - 6));
            if (dragPoint > 0)
            {
                const Tick lo = lane.points[(size_t) dragPoint - 1].tick + 1;
                const Tick hi = dragPoint + 1 < (int) lane.points.size() ? lane.points[(size_t) dragPoint + 1].tick - 1 : std::numeric_limits<Tick>::max();
                pt.tick = kf::limit (lo, hi, c.arrangeSnap (at));
            }
            c.refresh();
            break;
        }
        case Drag::ChordEdge:
            chordEdgeTo = c.arrangeSnap (tickAt ((float) e.x));
            repaint();
            break;
        case Drag::Tempo:
        {
            const int tt = theme::px (36) + sectionLaneHeight() + chordLaneHeight();
            const double v = 1.0 - kf::limit (0.0, 1.0, (double) (e.y - tt) / theme::px (48));
            double lo = 1e9, hi = 0;
            for (auto& tp : c.project.tempo.tempos()) { lo = std::min (lo, tp.bpm); hi = std::max (hi, tp.bpm); }
            lo = std::floor (lo - 10); hi = std::ceil (hi + 10);
            c.project.tempo.setTempoAt (dragOrigin, std::round ((lo + v * (hi - lo)) * 10.0) / 10.0, e.mods.isAltDown());
            c.refresh();
            break;
        }
        case Drag::Swipe:
            swipeTo = tickAt ((float) e.x);
            repaint();
            break;
        case Drag::FadeIn:
        case Drag::FadeOut:
        {
            auto* clip = c.project.clip (dragClip);
            if (! clip) break;
            const auto& tempo = c.project.tempo;
            const double clipStart = tempo.secondsAt (clip->start), clipEnd = tempo.secondsAt (clip->end());
            const double here = tempo.secondsAt (std::max<Tick> (0, at));
            if (drag == Drag::FadeIn) clip->audio.fadeIn = kf::limit (0.0, clipEnd - clipStart, here - clipStart);
            else clip->audio.fadeOut = kf::limit (0.0, clipEnd - clipStart, clipEnd - here);
            repaint();
            break;
        }
        case Drag::WarpMarker:
        {
            auto* clip = c.project.clip (dragClip);
            if (! clip || dragPoint < 0 || dragPoint >= (int) clip->audio.markers.size()) break;
            const Tick base = clip->start - clip->offset;
            clip->audio.markers[(size_t) dragPoint].tick = std::max<Tick> (0, (e.mods.isCommandDown() ? at : c.arrangeSnap (at)) - base);
            repaint();
            break;
        }
        case Drag::Section:
        {
            const Section* sec = nullptr;
            for (auto& s : c.project.sections) if (s.id == dragSection) sec = &s;
            if (! sec) break;
            // To the nearest bar line.
            const Tick want = std::max<Tick> (0, sec->start + (at - dragOrigin));
            const auto& tempo = c.project.tempo;
            const int b = tempo.barAt (want);
            sectionTo = want - tempo.barStart (b) < tempo.barStart (b + 1) - want ? tempo.barStart (b) : tempo.barStart (b + 1);
            repaint();
            break;
        }
        case Drag::Marker:
        case Drag::None:
            break;
    }
}

std::vector<Arrange::Moving> Arrange::movingTogether() const
{
    std::vector<Moving> out;
    const auto* dragged = c.project.clip (dragClip);
    if (drag != Drag::MoveClip || ! dragged || ! c.selectedClips.count (dragClip) || c.selectedClips.size() < 2) return out;
    Tick shift = previewStart - dragged->start;
    const auto order = c.arrangeOrder();
    auto indexOf = [&order] (Id t) { return (int) (std::find (order.begin(), order.end(), t) - order.begin()); };
    const int trackShift = indexOf (previewTrack) - indexOf (dragTrack);
    for (auto id : c.selectedClips)
        if (const auto* cl = c.project.clip (id)) shift = std::max (shift, -cl->start);   // none before the start
    for (auto id : c.selectedClips)
    {
        const Track* owner = nullptr;
        const auto* cl = c.project.clip (id, &owner);
        if (! cl || ! owner) continue;
        Id to = owner->id;
        const int i = indexOf (owner->id) + trackShift;
        if (trackShift != 0 && i >= 0 && i < (int) order.size())
            if (const auto* t = c.project.track (order[(size_t) i]); t && t->holdsClips()) to = t->id;
        out.push_back ({ id, cl->start + shift, to });
    }
    return out;
}

void Arrange::mouseUp (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    if (toolDrag) { toolUp (e); return; }
    if (drag == Drag::Box)
    {
        drag = Drag::None;
        const auto n = c.selectedClips.size();
        if (n > 1) c.say (kf::String ((int) n) + " clips chosen. Right-click for options.");
        repaint();
        return;
    }
    if (drag == Drag::ClipBody || drag == Drag::LowerHalf || drag == Drag::UpperHalf) { drag = Drag::None; return; }
    if (drag == Drag::ChordEdge)
    {
        drag = Drag::None;
        c.moveChordChange (chordEdge, chordEdgeTo);
        return;
    }
    if (drag == Drag::Section)
    {
        const Id id = dragSection;
        const Tick to = sectionTo;
        drag = Drag::None;
        dragSection = 0;
        for (auto& s : c.project.sections)
            if (s.id == id && s.start != to)
            {
                const kf::String name (s.name);
                c.apply ("Move Section", [id, to] (Project& p) { song::moveSectionTo (p, id, to); });
                c.say (name + " moved to bar " + kf::String (c.project.tempo.barAt (to) + 1) + ".", false, true);
            }
        repaint();
        return;
    }
    if (drag == Drag::MoveClip && dragClip)
    {
        const auto* clip = c.project.clip (dragClip);
        const auto together = movingTogether();
        if (clip && ! together.empty() && (previewStart != clip->start || previewTrack != dragTrack || copying))
        {
            copiesLanded = copying;
            // Every chosen clip, one undo step.
            if (copying)
            {
                std::set<Id> made;
                c.apply ("Copy Clips", [&] (Project& p)
                {
                    for (auto& m : together)
                        if (const auto* from = p.clip (m.clip))
                        {
                            Clip copy = *from;
                            copy.start = m.start;
                            for (auto& n : copy.midi.notes) n.id = 0;
                            made.insert (edit::addClip (p, m.track, copy));
                        }
                });
                c.selectedClips = made;
            }
            else
                c.apply ("Move Clips", [together] (Project& p) { for (auto& m : together) edit::moveClip (p, m.clip, m.start, m.track); });
        }
        else if (clip && (previewStart != clip->start || previewTrack != dragTrack || copying))
        {
            const Id id = dragClip, to = previewTrack;
            const Tick start = previewStart;
            copiesLanded = copying;
            if (copying)
            {
                Clip copy = *clip;
                copy.start = start;
                for (auto& n : copy.midi.notes) n.id = 0;
                Id made = 0;
                c.apply ("Copy Clip", [&] (Project& p) { made = edit::addClip (p, to, copy); });
                c.selectClip (made, false);
            }
            else
                c.apply ("Move Clip", [=] (Project& p) { edit::moveClip (p, id, start, to); });
        }
    }
    else if ((drag == Drag::TrimStart || drag == Drag::TrimEnd) && dragClip && ! (shiftTrim && ! e.mouseWasDraggedSinceMouseDown()))
    {
        const Id id = dragClip;
        const Tick a = previewStart, b = previewEnd;
        // The edge moved lands on the very sample of its zero crossing (or on its tick when that's off).
        const auto* clip = c.project.clip (id);
        const bool start = drag == Drag::TrimStart;
        const double fine = clip ? c.zeroEdge (*clip, start ? a : b).fine : 0.0;
        c.apply ("Trim Clip", [=] (Project& p)
        {
            edit::resizeClip (p, id, a, b);
            if (auto* x = p.clip (id)) (start ? x->audio.startFine : x->audio.endFine) = fine;
        });
    }
    else if (drag == Drag::Swipe)
    {
        const auto* t = c.project.track (dragTrack);
        if (t && swipeTake >= 0 && swipeTake < (int) t->version().takes.size())
        {
            const auto& take = t->version().takes[(size_t) swipeTake];
            Tick a = std::min (swipeFrom, swipeTo), b = std::max (swipeFrom, swipeTo);
            if (b - a < timeline.ticksFor (4.0f))
            {
                // A click uses the take's clip under the pointer, all of it.
                for (auto& cl : take.clips) if (a >= cl.start && a < cl.end()) { a = cl.start; b = cl.end(); }
            }
            else { a = c.arrangeSnap (a); b = c.arrangeSnap (b); }
            const Id tid = dragTrack, takeId = take.id;
            if (b > a) c.apply ("Comp", [=] (Project& p) { comp::choose (p, tid, takeId, a, b); });
        }
        swipeTake = -1;
    }
    else if (drag == Drag::FadeIn || drag == Drag::FadeOut)
    {
        if (! (dragBefore == c.project)) c.history.push (dragBefore, "Fade");
        c.refresh();
    }
    else if (drag == Drag::WarpMarker)
    {
        if (! (dragBefore == c.project)) c.history.push (dragBefore, "Move Warp Marker");
        c.refresh();
    }
    else if (drag == Drag::Loop || drag == Drag::Point || drag == Drag::Tempo)
    {
        // These changed the project live while dragging: now they're one undo step.
        c.refresh();
    }
    drag = Drag::None;
    dragClip = 0;
    repaint();
}

void Arrange::mouseDoubleClick (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    const auto lanes = laneArea();
    if (inChordLane (e.getPosition()))
    {
        // Type a chord over the one there, or its bar (0158).
        const Tick at = tickAt ((float) e.x);
        for (auto& ch : chords)
            if (at >= ch.start && at < ch.end && ! ch.name.empty()) { orchestra::typeChord (c, ch.start, ch.end, kf::String (ch.name)); return; }
        const int bar = c.project.tempo.barAt (at);
        orchestra::typeChord (c, c.project.tempo.barStart (bar), c.project.tempo.barStart (bar + 1), {});
        return;
    }
    if (e.y < theme::px (36) && e.x >= lanes.getX())
    {
        const Tick at = c.arrangeSnap (tickAt ((float) e.x));
        c.apply ("Add Marker", [at] (Project& p)
        {
            p.markers.push_back ({ p.newId(), at, "Marker " + std::to_string (p.markers.size() + 1) });
            std::sort (p.markers.begin(), p.markers.end(), [] (const Marker& a, const Marker& b) { return a.tick < b.tick; });
        });
        return;
    }
    if (! lanes.contains (e.getPosition())) return;
    const auto* row = rowAt (e.y);
    if (! row || ! row->isClips()) return;
    const auto* t = c.project.track (row->track);
    if (! t || ! t->holdsClips() || clipAt (e.getPosition())) return;
    const auto& tempo = c.project.tempo;
    const int bar = tempo.barAt (tickAt ((float) e.x));
    c.newMidiClip (t->id, tempo.barStart (bar), tempo.meterAtBar (bar).barTicks());
}

void Arrange::mouseWheel (const kf::ui::Mouse& mouse, const kf::ui::Wheel& w)
{
    const uikf::Event e (mouse);
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        timeline.zoomAround ((float) (e.x - headerWidth()), w.deltaY > 0 ? 1.15 : 1.0 / 1.15);
    }
    else
    {
        if (std::abs (w.deltaX) > 0.0f || e.mods.isShiftDown())
            timeline.startTick = std::max (0.0, timeline.startTick - (e.mods.isShiftDown() ? w.deltaY : w.deltaX) * 400.0 / timeline.pixelsPerTick * 0.1);
        if (! e.mods.isShiftDown() && std::abs (w.deltaY) > 0.0f)
            scrollY = kf::limit (0, kf::largest (0, contentHeight - laneArea().getHeight() + theme::px (80)), scrollY - (int) (w.deltaY * 300));
    }
    layoutRows();
    repaint();
}

void Arrange::mouseMagnify (const kf::ui::Mouse& mouse, float scale)
{
    const uikf::Event e (mouse);
    timeline.zoomAround ((float) (e.x - headerWidth()), scale);
    layoutRows();
    repaint();
}

void Arrange::zoomToFit()
{
    const auto lanes = laneArea();
    timeline.startTick = 0;
    timeline.pixelsPerTick = kf::limit (0.0005, 2.0, (double) lanes.getWidth() / (double) kf::largest<Tick> (PPQ * 4, c.project.endTick()));
    layoutRows();
    repaint();
}

void Arrange::reorder (Id track, int y)
{
    const auto* row = rowAt (y);
    if (! row || row->track == track) return;
    const auto* target = c.project.track (row->track);
    if (! target) return;
    // Dropped on a folder: into it. Otherwise above the track dropped on, at its level.
    if (target->isFolder() && y > laneArea().getY() + row->y - scrollY + row->h / 3)
        c.apply ("Move Track", [=] (Project& p) { edit::moveTrack (p, track, 0, target->id); });
    else
        c.apply ("Move Track", [=, parent = target->parent, before = target->id] (Project& p) { edit::moveTrack (p, track, before, parent); });
}

//==============================================================================
void Arrange::clipMenu (Id id)
{
    const Track* owner = nullptr;
    const auto* clip = c.project.clip (id, &owner);
    if (! clip) return;
    kf::ui::Menu m;
    // Join, first (0141): what Consolidate was, for clips on several tracks too.
    {
        kf::ui::Menu::Item join ("Join");
        join.setEnabled (c.selectedClips.size() > 1).setAction ([this] { c.join (c.selectedClips); });
        join.keys = c.keys.textFor ("join");
        m.addItem (join);
    }
    m.addItem ("Split at Cursor", clip->start < c.cursor && clip->end() > c.cursor, false, [this] { c.splitAtCursor(); });
    m.addItem ("Duplicate", [this] { c.duplicateSelection(); });
    // Alias clips (decision 0074): copies that share their notes or audio, marked with a chain.
    {
        auto chosen = c.selectedClips;
        if (! chosen.count (id)) chosen = { id };
        bool allAlias = true;
        for (auto cid : chosen) if (const auto* x = c.project.clip (cid)) allAlias &= x->link != 0;
        if (! allAlias)
            m.addItem (chosen.size() > 1 ? "Create Alias Clips" : "Create Alias Clip", [this, chosen]
            {
                c.apply ("Create Alias Clip", [chosen] (Project& p) { song::makeAlias (p, chosen); });
                c.say ("Alias clip on. Duplicate it (" + ui::commandKey ("D") + ", or " + ui::optionClick ("drag") + "): edits to any copy's notes apply to all.", false, true);
            });
        else
            m.addItem ("Make Independent", [this, chosen]
            {
                c.apply ("Make Independent", [chosen] (Project& p) { for (auto cid : chosen) song::unlink (p, cid); });
                c.say ("Alias clip off. Edits apply to this clip only.", false, true);
            });
    }
    m.addItem ("Duplicate as Alias", [this, id]
    {
        Id made = 0;
        c.apply ("Duplicate as Alias", [&] (Project& p) { made = song::duplicateLinked (p, id); });
        if (made) { c.selectedClips = { made }; c.selectedClip = made; }
        c.say ("Alias clips: edits to one apply to every copy.");
    });
    m.addItem ("Delete", [this] { c.deleteSelection(); });
    m.addSeparator();
    // On every chosen clip (Shift-click and Option-click choose several, decision 0053), 0071.
    {
        auto chosen = c.selectedClips;
        if (! chosen.count (id)) chosen = { id };
        bool midi = false, audio = false, allDetected = true;
        for (auto cid : chosen)
            if (const auto* x = c.project.clip (cid)) { (x->isMidi() ? midi : audio) = true; allDetected &= x->detectChords; }
        const bool several = chosen.size() > 1;
        m.addItem (several ? "Set the Loop to the Clips" : "Set the Loop to the Clip", [this, chosen]
        {
            c.apply ("Loop to Clips", [chosen] (Project& p) { song::loopToClips (p, chosen); });
            c.say ("Loop set to " + kf::String (c.project.tempo.formatBarBeat (c.project.loop.start)) + " to "
                   + kf::String (c.project.tempo.formatBarBeat (c.project.loop.end)) + ", and on.", false, true);
        });
        m.addItem ("Explode Chords to Tracks", midi, false, [this, chosen] { c.explodeChords (chosen); });
        if (clip->isMidi())
            m.addItem (ui::u8 ("Fix Note Timings and Volume\xe2\x80\xa6"), [this, id] { fixNotes (id); });
        m.addItem ("Bounce in Place", [this, chosen] { c.bounceInPlace (chosen); });
        m.addItem ("Detect Chords", midi || audio, allDetected, [this, chosen, on = ! allDetected]
        {
            c.apply (on ? "Detect Chords" : "Hide Chords", [chosen, on] (Project& p) { song::detectChords (p, chosen, on); });
            if (on && ! c.showChordLane) { c.showChordLane = true; c.viewChanged(); }
            c.say (on ? kf::String ("Chords shown in the chord lane.")
                      : kf::String ("Chords hidden."), false, true);
        });
        // MIDI clips: their notes up or down, every chosen clip at once (the
        // guide had it; the UAT found it missing, decision 0133).
        if (midi)
        {
            kf::ui::Menu notesTranspose;
            for (int s : { 12, 7, 1, -1, -7, -12 })
                notesTranspose.addItem ((s > 0 ? "Up " : "Down ") + kf::String (std::abs (s)), [this, chosen, s]
                {
                    c.apply ("Transpose", [chosen, s] (Project& p)
                    {
                        for (auto cid : chosen)
                            if (auto* x = p.clip (cid); x && x->isMidi())
                            {
                                std::set<Id> all;
                                for (auto& n : x->midi.notes) all.insert (n.id);
                                edit::transpose (p, cid, all, s);
                            }
                    });
                });
            m.addSubMenu ("Transpose", notesTranspose);
        }
    }
    m.addSeparator();
    m.addItem ("Loop Its Content", true, clip->loopLength > 0, [this, id]
    {
        c.apply ("Loop Clip", [id] (Project& p) { edit::loopContent (p, id); });
    });
    // Reverse and Invert (0095), on every chosen clip: MIDI backwards and upside
    // down (its highest note its lowest); audio backwards and its polarity flipped.
    {
        auto chosen = c.selectedClips;
        if (! chosen.count (id)) chosen = { id };
        const bool audio = ! clip->isMidi();
        m.addItem ("Reverse", true, audio && clip->audio.reversed, [this, chosen]
        {
            c.apply ("Reverse", [chosen] (Project& p) { for (auto cid : chosen) edit::reverseClip (p, cid); });
        });
        m.addItem (audio ? "Invert (Polarity, Upside Down)" : "Invert (Upside Down)", true, audio && clip->audio.inverted, [this, chosen]
        {
            c.apply ("Invert", [chosen] (Project& p) { for (auto cid : chosen) edit::invertClip (p, cid); });
        });
        // Humanise (0124): each note's velocity and timing a little different, by chance.
        if (! audio)
            m.addItem ("Humanise", true, false, [this, chosen]
            {
                const auto seed = (unsigned) kf::Random::system().nextInt (1 << 30) + 1u;
                const Tick grid = c.grid;
                c.apply ("Humanise", [chosen, seed, grid] (Project& p)
                {
                    unsigned k = 0;
                    for (auto cid : chosen) edit::humanise (p, cid, grid, seed + k++);
                });
            });
        if (audio)
            m.addItem (ui::u8 ("Split at Transients\xe2\x80\xa6"), clip->loopLength == 0 && ! clip->audio.reversed, false, [this, chosen]
            {
                // How sensitive, with how many clips it makes (0130).
                std::vector<TransientSource> sources;
                for (auto cid : chosen) sources.push_back ({ cid, {} });
                askTransients (c, "Split at Transients", sources, [this, chosen] (double s) { for (auto cid : chosen) c.splitAtTransients (cid, s); });
            });
    }
    m.addItem ("Mute", true, clip->muted, [this, id] { c.apply ("Mute Clip", [id] (Project& p) { if (auto* cl = p.clip (id)) cl->muted = ! cl->muted; }); });
    m.addItem ("Lock", true, clip->locked, [this, id] { c.apply ("Lock Clip", [id] (Project& p) { if (auto* cl = p.clip (id)) cl->locked = ! cl->locked; }); });
    if (! clip->isMidi())
    {
        kf::ui::Menu transpose, offline;
        m.addSubMenu ("Warp", warpMenu (c, id));
        for (int s : { -12, -7, -5, -2, -1, 0, 1, 2, 5, 7, 12 })
            transpose.addItem ((s > 0 ? "+" : "") + kf::String (s), true, std::abs (clip->audio.transpose - s) < 0.01, [this, id, s]
            {
                c.apply ("Transpose", [id, s] (Project& p)
                {
                    auto* cl = p.clip (id);
                    if (! cl) return;
                    cl->audio.transpose = s;
                    if (cl->audio.warp == WarpMode::Off || cl->audio.warp == WarpMode::Repitch) cl->audio.warp = WarpMode::Spectral;
                });
            });
        m.addSubMenu ("Transpose", transpose);
        m.addItem ("Normalise", [this, id] { c.normaliseClip (id); });
        m.addItem ("Strip Silence", [this, id] { c.stripSilence (id); });
        m.addItem ("Quantise Audio to the Grid", [this, id] { c.quantiseAudio (id); });
        m.addItem ("Context Quantise Audio", [this, id] { c.contextQuantiseAudio (id); });   // 0180
        m.addItem ("Edit Samples", [this, id] { c.selectClip (id); c.zoneTab = ZoneTab::Editor; c.viewChanged(); });
        m.addItem ("Fade In and Out (10 ms)", [this, id] { c.apply ("Fades", [id] (Project& p) { if (auto* cl = p.clip (id)) { cl->audio.fadeIn = 0.01; cl->audio.fadeOut = 0.01; } }); });

        // Offline effects (decision 0026).
        // Audio effects only, under their heading, by maker (0131).
        offline = pluginmenu::forSlot (c.engine.plugins(), { DeviceRole::AudioFx }, [this, id] (const PluginRef& ref, DeviceRole)
        {
            c.apply ("Offline Effect", [id, ref] (Project& p)
            {
                if (auto* cl = p.clip (id))
                {
                    Device dev;
                    dev.id = p.newId();
                    dev.plugin = ref;
                    cl->offlineFx.chain.push_back (dev);
                }
            });
        });
        kf::ui::Menu fxMenu;
        fxMenu.addSubMenu ("Add", offline);
        for (size_t i = 0; i < clip->offlineFx.chain.size(); ++i)
            fxMenu.addItem ("Remove " + kf::String (clip->offlineFx.chain[i].plugin.name), [this, id, i]
            {
                c.apply ("Remove Offline Effect", [id, i] (Project& p) { if (auto* cl = p.clip (id)) cl->offlineFx.chain.erase (cl->offlineFx.chain.begin() + (long) i); });
            });
        fxMenu.addSeparator();
        fxMenu.addItem ("Edit Their Settings", ! clip->offlineFx.chain.empty(), false, [this, id]
        {
            c.offlineClip = id;
            c.zoneTab = ZoneTab::Devices;
            c.viewChanged();
        });
        fxMenu.addItem ("Render", ! clip->offlineFx.chain.empty(), false, [this, id] { c.renderOfflineFx (id); });
        fxMenu.addItem ("Back to the Original", clip->audio.renderedFile.size() > 0, false, [this, id]
        {
            c.apply ("Original Audio", [id] (Project& p) { if (auto* x = p.clip (id)) x->audio.renderedFile.clear(); });
        });
        m.addSubMenu ("Offline Effects", fxMenu);
    }
    uikf::show (m);
}

void Arrange::laneMenu (const Row& row, kf::draw::IntPoint at)
{
    const auto* t = c.project.track (row.track);
    if (! t) return;
    kf::ui::Menu m;
    const Tick tick = c.arrangeSnap (tickAt ((float) at.x));
    if (row.take >= 0)
    {
        const Id tid = t->id;
        const Id takeId = t->version().takes[(size_t) row.take].id;
        m.addItem ("Use This Take Everywhere", [this, tid, takeId]
        {
            c.apply ("Comp", [=] (Project& p)
            {
                const auto& takes = p.track (tid)->version().takes;
                for (auto& tk : takes) if (tk.id == takeId) { const auto [a, b] = comp::extent (tk); comp::choose (p, tid, takeId, a, b); }
            });
        });
        m.addItem ("Delete This Take", [this, tid, takeId] { c.apply ("Delete Take", [=] (Project& p) { comp::removeTake (p, tid, takeId); }); });
        m.addSeparator();
        m.addItem ("Flatten the Comp", [this, tid]
        {
            c.apply ("Flatten Comp", [=] (Project& p) { comp::flatten (p, tid); });
            c.say ("Comp flattened to clips. Takes deleted.", false, true);
        });
        m.addItem ("Hide Takes", [this, tid] { c.apply ("Hide Takes", [=] (Project& p) { p.track (tid)->version().takesShown = false; }); });
        uikf::show (m);
        return;
    }
    if (row.automation >= 0)
    {
        const int laneIndex = row.automation;
        const Id tid = t->id;
        // Copy and paste (decision 0038): the loop range's points, or the bar clicked.
        const auto& loop = c.project.loop;
        const bool useLoop = loop.end > loop.start && tick >= loop.start && tick < loop.end;
        const int clickedBar = c.project.tempo.barAt (tick);
        const Tick from = useLoop ? loop.start : c.project.tempo.barStart (clickedBar);
        const Tick to = useLoop ? loop.end : c.project.tempo.barStart (clickedBar + 1);
        m.addItem (useLoop ? "Copy the Loop Range" : "Copy This Bar", [this, tid, laneIndex, from, to]
        {
            const auto* tr = c.project.track (tid);
            if (! tr || laneIndex >= (int) tr->automation.size()) return;
            c.automationClipboard = edit::copyPoints (tr->automation[(size_t) laneIndex], from, to);
            c.automationClipboardLength = to - from;
            c.say ("Copied " + kf::String ((int) c.automationClipboard.size()) + " points. Right-click a lane and choose Paste.");
        });
        m.addItem ("Paste Here", ! c.automationClipboard.empty(), false, [this, tid, laneIndex, at = c.arrangeSnap (tick)]
        {
            const auto pts = c.automationClipboard;
            const Tick len = c.automationClipboardLength;
            c.apply ("Paste Automation", [=] (Project& p) { edit::pastePoints (p.track (tid)->automation[(size_t) laneIndex], pts, at, len); });
        });
        m.addItem (useLoop ? "Clear the Loop Range" : "Clear This Bar", [this, tid, laneIndex, from, to]
        {
            c.apply ("Clear Automation", [=] (Project& p) { edit::removePointsIn (p.track (tid)->automation[(size_t) laneIndex], from, to - 1); });
        });
        m.addSeparator();
        m.addItem ("Hide This Lane", [this, tid, laneIndex] { c.apply ("Hide Lane", [=] (Project& p) { p.track (tid)->automation[(size_t) laneIndex].shown = false; }); });
        m.addItem ("Delete This Lane", [this, tid, laneIndex] { c.apply ("Delete Lane", [=] (Project& p) { auto& a = p.track (tid)->automation; a.erase (a.begin() + laneIndex); }); });
        uikf::show (m);
        return;
    }
    if (t->holdsClips())
    {
        const auto& tempo = c.project.tempo;
        const int bar = tempo.barAt (tick);
        m.addItem ("New MIDI Clip Here", [this, id = t->id, bar]
        {
            const auto& tm = c.project.tempo;
            c.newMidiClip (id, tm.barStart (bar), tm.meterAtBar (bar).barTicks());
        });
        m.addItem ("Capture MIDI Here", [this, tick] { c.locate (tick); c.captureMidi(); });
        // A sample brought in as a clip for each of its hits (0095).
        m.addItem (ui::u8 ("Import Audio Here, Split at Transients\xe2\x80\xa6"), [this, id = t->id, tick]
        {
            chooser.open ({ kf::ui::FilePanel::Kind::open, "Import, Split at Transients", own (kf::File::getSpecialLocation (kf::File::userMusicDirectory)), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a;*.caf" }, [this, id, tick] (const kf::ui::FilePanel::Chosen& fc)
            {
                const auto f = fc.getResult();
                if (f.existsAsFile())   // how sensitive, with how many clips it makes (0130)
                    askTransients (c, "Import, Split at Transients", { { 0, f } }, [this, f, id, tick] (double s) { c.importSplit (f, id, tick, s); });
            });
        });
    }
    m.addItem ("Show Volume Automation", [this, id = t->id]
    {
        c.apply ("Volume Lane", [id] (Project& p)
        {
            AutoTarget target;
            target.kind = AutoTarget::Kind::Volume;
            auto& lane = edit::laneFor (*p.track (id), target, (p.track (id)->volumeDb + 60.0) / 66.0);
            if (lane.id == 0) lane.id = p.newId();
            lane.shown = true;
        });
    });
    m.addItem ("Show Pan Automation", [this, id = t->id]
    {
        c.apply ("Pan Lane", [id] (Project& p)
        {
            AutoTarget target;
            target.kind = AutoTarget::Kind::Pan;
            auto& lane = edit::laneFor (*p.track (id), target, (p.track (id)->pan + 1.0) / 2.0);
            if (lane.id == 0) lane.id = p.newId();
            lane.shown = true;
        });
    });
    for (size_t i = 0; i < t->automation.size(); ++i)
        if (! t->automation[i].shown)
            m.addItem ("Show " + kf::String (t->automation[i].target.paramName.empty() ? "Lane" : t->automation[i].target.paramName), [this, id = t->id, i]
            {
                c.apply ("Show Lane", [id, i] (Project& p) { p.track (id)->automation[i].shown = true; });
            });
    m.addItem ("Automate the Last Touched Control", c.lastTouched.valid(), false, [this] { c.automateLastTouched(); });
    uikf::show (m);
}

//==============================================================================
bool Arrange::interestedInFiles (const std::vector<kf::String>& files)
{
    for (auto& f : files)
        if (kf::File (f).hasFileExtension ("wav;aif;aiff;flac;mp3;ogg;mid;midi")) return true;
    return false;
}

void Arrange::filesDropped (const std::vector<kf::String>& files, kf::draw::Point at)
{
    filesDropped (files, kf::roundToInt (at.x), kf::roundToInt (at.y));
}

void Arrange::filesDropped (const std::vector<kf::String>& files, int x, int y)
{
    const auto* row = rowAt (y);
    Id track = row && row->isClips() ? row->track : 0;
    Tick at = c.arrangeSnap (std::max<Tick> (0, tickAt ((float) x)));
    for (auto& f : files)
    {
        c.importFile (kf::File (f), track, at);
        track = 0;   // further files on new tracks
    }
}

bool Arrange::interestedInDrag (const kf::ui::DragItem& d)
{
    const auto t = kf::String::fromUTF8 (d.description.toRawUTF8());
    return t.startsWith ("plugin:") || t.startsWith ("file:") || t.startsWith ("drums:");
}

void Arrange::dropped (const kf::ui::DragItem& d)
{
    const kf::draw::IntPoint local (kf::roundToInt (d.at.x), kf::roundToInt (d.at.y));
    const auto* row = rowAt (local.y);
    const auto text = kf::String::fromUTF8 (d.description.toRawUTF8());
    if (text.startsWith ("drums:"))
    {
        // Kalibre Drums' pattern (0105), dragged from its window: a clip where it's let go.
        // The drums themselves (Kalibre's own processor, stage 6), as their window named them.
        const auto* from = reinterpret_cast<const kf::audio::Processor*> ((std::intptr_t) text.fromFirstOccurrenceOf ("drums:", false, false).getHexValue64());
        // A beat is bars long: let go within a beat of a bar line, it starts on the bar (the UAT
        // let go a little after bar 1 and got a sixteenth late); further off, on the grid.
        const Tick at = std::max<Tick> (0, tickAt ((float) local.x));
        const int b = c.project.tempo.barAt (at);
        const Tick before = c.project.tempo.barStart (b), after = c.project.tempo.barStart (b + 1);
        const Tick bar = at - before <= after - at ? before : after;
        c.dropDrumPattern (from, row && row->isClips() ? row->track : 0, std::abs (at - bar) <= PPQ ? bar : c.arrangeSnap (at));
        return;
    }
    if (text.startsWith ("file:"))
    {
        filesDropped (std::vector<kf::String> { text.fromFirstOccurrenceOf ("file:", false, false) }, local.x, local.y);
        return;
    }
    const int index = text.fromFirstOccurrenceOf ("plugin:", false, false).getIntValue();
    const auto types = c.engine.plugins().known().getTypes();
    if (index < 0 || index >= types.size()) return;
    Id track = row ? row->track : 0;
    if (track == 0) track = c.addTrack (TrackKind::Track, types[index].name);
    c.addPlugin (track, types[index]);
}

} // namespace kal
