#include "Maths.h"
#include "LowerZone.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "ByLength.h"
#include "OrchestraDialogs.h"

namespace kal
{

LowerZone::LowerZone (Controller& ctrl)
    : c (ctrl), devices (ctrl), roll (ctrl), drums (ctrl), steps (ctrl), euclid (ctrl), notation (ctrl), mixer (ctrl), samplePtr (std::make_unique<SampleEditor> (ctrl)), sample (*samplePtr), offline (ctrl), meters (ctrl), videoView (ctrl)
{
    for (auto* b : { &devicesTab, &editorTab, &mixerTab, &metersTab, &videoTab })
    {
        b->setRadioGroupId (1);
        b->setClickingTogglesState (true);
        jucePart.add (*b);
    }
    for (auto* b : { &rollTab, &drumsTab, &stepsTab, &euclidTab, &notationTab })
    {
        b->setRadioGroupId (2);
        b->setClickingTogglesState (true);
        jucePart.add (*b, false);
    }
    for (theme::HouseButton* b : std::initializer_list<theme::HouseButton*> { &gridButton, &snapButton, &quantise, &legato, &selectButton, &ccLanes, &autoCc }) jucePart.add (*b, false);
    selectButton.onClick = [this] { selectMenu(); };
    jucePart.add (stepButton, false);
    jucePart.add (byLength, false);
    byLength.setTitle ("Articulations by Length");
    byLength.onClick = [this]
    {
        const auto* t = c.focus();
        if (! t || ! bylength::usable (c.project.articulationMap (t->articulationMap)))
        {
            c.say ("By Length needs an articulation map on the track with short and long articulations: File > Articulation Manager, or the track's library settings.", true);
            show();
            return;
        }
        const Id id = t->id;
        const bool on = ! t->articulateByLength;
        c.apply ("Articulations by Length", [id, on] (Project& p) { if (auto* x = p.track (id)) x->articulateByLength = on; });
        c.say (on ? kf::String ("By Length: notes with no articulation of their own play one by how long they sound (shown outlined in the articulation lane). A note's own always wins.")
                  : kf::String ("By Length is off: notes play only the articulations chosen for them."), false, true);
    };
    stepButton.onClick = [this] { c.setStepInput (stepButton.getToggleState()); };
    ccLanes.onClick = [this] { CcLanes::lanesMenu (c, &ccLanes); };
    autoCc.onClick = [this] { c.autoCc(); };
    meters.setDrawnOnCard (true);   // on the graphics card when it's quicker (0196)
    roll.setDrawnOnCard (true);
    jucePart.add (devices, false);
    for (auto* v : { &drumsView, &euclidView }) jucePart.add (*v, false);
    for (auto* v : std::initializer_list<kf::ui::View*> { &roll, &steps, &notation, &mixer, &sample, &offline, &meters, &videoView })
    {
        v->setVisible (false);
        add (*v);
    }
    drumsView.setViewedComponent (&drums);
    euclidView.setViewedComponent (&euclid);
    drums.onTaller = euclid.onTaller = [this] { resized(); };
    euclid.onAdded = [this] { euclidView.setViewPosition (0, euclid.getHeight()); };   // it was added out of sight
    for (auto* v : { &drumsView, &euclidView }) v->setScrollBarsShown (true, false);

    devicesTab.onClick = [this] { c.zoneTab = ZoneTab::Devices; show(); };
    editorTab.onClick = [this] { c.zoneTab = ZoneTab::Editor; show(); };
    mixerTab.onClick = [this] { c.zoneTab = ZoneTab::Mixer; show(); };
    metersTab.onClick = [this] { c.zoneTab = ZoneTab::Meters; show(); };
    videoTab.onClick = [this] { c.zoneTab = ZoneTab::Video; show(); };
    rollTab.onClick = [this] { c.editor = EditorKind::PianoRoll; show(); };
    drumsTab.onClick = [this] { c.editor = EditorKind::Drums; show(); };
    stepsTab.onClick = [this] { c.editor = EditorKind::Steps; show(); };
    euclidTab.onClick = [this] { c.editor = EditorKind::Euclid; show(); };
    notationTab.onClick = [this] { c.editor = EditorKind::Notation; show(); };
    gridButton.onClick = [this] { gridMenu(); };
    snapButton.onClick = [this] { c.snap = snapButton.getToggleState(); c.viewChanged(); };
    quantise.onClick = [this] { c.quantiseSelection(); };
    quantise.onRightClick = [this]
    {
        kf::ui::Menu m;
        m.addItem ("Quantise", [this] { c.quantiseSelection(); });
        m.addItem ("Context Quantise", [this] { c.contextQuantiseSelection(); });
        uikf::show (m, &quantise);
    };
    legato.onClick = [this]
    {
        const Id cid = c.selectedClip;
        auto ids = c.selectedNotes;
        c.apply ("Legato", [=] (Project& p) { edit::legato (p, cid, ids); });
    };
    c.addChangeListener (this);
    show();
}

theme::HouseButton* LowerZone::shownTabButton()
{
    switch (c.zoneTab)
    {
        case ZoneTab::Editor: return &editorTab;
        case ZoneTab::Mixer: return &mixerTab;
        case ZoneTab::Meters: return &metersTab;
        case ZoneTab::Video: return &videoTab;
        default: return &devicesTab;
    }
}

theme::HouseButton* LowerZone::shownEditorButton()
{
    switch (c.editor)
    {
        case EditorKind::Drums: return &drumsTab;
        case EditorKind::Steps: return &stepsTab;
        case EditorKind::Euclid: return &euclidTab;
        case EditorKind::Notation: return &notationTab;
        default: return &rollTab;
    }
}

LowerZone::~LowerZone() { c.removeChangeListener (this); }

void LowerZone::changeListenerCallback (kf::ChangeBroadcaster*)
{
    // By Length comes and goes with the focused track's articulation map (0179).
    const auto* t = c.focus();
    const bool wantsByLength = c.zoneTab == ZoneTab::Editor && ! audioChosen()
                               && (c.editor == EditorKind::PianoRoll || c.editor == EditorKind::Notation)
                               && t && c.project.articulationMap (t->articulationMap) != nullptr;
    if (c.zoneTab != shownTab || c.editor != shownEditor || audioChosen() != shownAudio || c.offlineClip != offline.shown()
        || videoTab.isVisible() == c.project.video.file.empty() || byLength.isVisible() != wantsByLength) show();
    byLength.setToggleState (t && t->articulateByLength, false);
    snapButton.setToggleState (c.snap, false);
    stepButton.setToggleState (c.stepInput, false);
    updateAuto();
}

// Auto works only on a track that names an instrument AutoCC knows (decision 0060).
void LowerZone::updateAuto()
{
    const auto found = c.autoCcFor();
    autoCc.setEnabled (found.family != autocc::Family::None);
    autoCc.setTip (found.family != autocc::Family::None
                       ? "Auto: draw CC1, CC11, CC7 and CC21 as AutoCC plays " + kf::String (autocc::familyName (found.family))
                             + " (from " + kf::String (found.from).quoted() + "), replacing what those lanes have."
                       : kf::String ("Auto draws the CC lanes as AutoCC would play the notes. It needs a track named for its instrument, such as Violins, Horns or Flute."));
}

bool LowerZone::audioChosen() const
{
    const auto* cl = c.project.clip (c.selectedClip);
    return cl && ! cl->isMidi();
}

void LowerZone::show()
{
    const bool another = shownTab != c.zoneTab || (c.zoneTab == ZoneTab::Editor && (shownEditor != c.editor || shownAudio != audioChosen()));
    shownTab = c.zoneTab;
    shownEditor = c.editor;
    shownAudio = audioChosen();
    devicesTab.setToggleState (c.zoneTab == ZoneTab::Devices, false);
    editorTab.setToggleState (c.zoneTab == ZoneTab::Editor, false);
    mixerTab.setToggleState (c.zoneTab == ZoneTab::Mixer, false);
    metersTab.setToggleState (c.zoneTab == ZoneTab::Meters, false);
    meters.setVisible (c.zoneTab == ZoneTab::Meters);
    // The Video tab is there when the song has a video (decision 0046).
    if (c.zoneTab == ZoneTab::Video && c.project.video.file.empty()) c.zoneTab = ZoneTab::Devices;
    videoTab.setVisible (! c.project.video.file.empty());
    videoTab.setToggleState (c.zoneTab == ZoneTab::Video, false);
    videoView.setVisible (c.zoneTab == ZoneTab::Video);
    // An audio clip is edited in the sample editor; the note editors are for MIDI.
    const bool audio = c.zoneTab == ZoneTab::Editor && shownAudio;
    const bool editing = c.zoneTab == ZoneTab::Editor && ! audio;
    for (theme::HouseButton* b : std::initializer_list<theme::HouseButton*> { &rollTab, &drumsTab, &stepsTab, &euclidTab, &notationTab, &gridButton, &snapButton, &quantise, &legato, &selectButton })
        b->setVisible (editing);
    const bool withLanes = editing && (c.editor == EditorKind::PianoRoll || c.editor == EditorKind::Notation);
    // Step input in the piano roll, notation and drum grid (decision 0076); off elsewhere.
    const bool stepping = editing && (withLanes || c.editor == EditorKind::Drums);
    stepButton.setVisible (stepping);
    // By Length, for a track with an articulation map (0179).
    {
        const auto* t = c.focus();
        const bool mapped = t && c.project.articulationMap (t->articulationMap) != nullptr;
        byLength.setVisible (withLanes && mapped);
        byLength.setToggleState (t && t->articulateByLength, false);
    }
    if (! stepping && c.stepInput) c.setStepInput (false);
    stepButton.setToggleState (c.stepInput, false);
    ccLanes.setVisible (withLanes);
    autoCc.setVisible (withLanes);
    updateAuto();
    sample.setVisible (audio);
    if (audio) sample.load();
    rollTab.setToggleState (c.editor == EditorKind::PianoRoll, false);
    drumsTab.setToggleState (c.editor == EditorKind::Drums, false);
    stepsTab.setToggleState (c.editor == EditorKind::Steps, false);
    euclidTab.setToggleState (c.editor == EditorKind::Euclid, false);
    notationTab.setToggleState (c.editor == EditorKind::Notation, false);
    snapButton.setToggleState (c.snap, false);

    // A clip's offline effects take the Devices tab while they're being set (decision 0039).
    if (c.offlineClip != 0 && ! c.project.clip (c.offlineClip)) c.offlineClip = 0;
    const bool offlineShown = c.zoneTab == ZoneTab::Devices && c.offlineClip != 0;
    if (offlineShown) offline.open (c.offlineClip);
    else if (offline.shown() != 0) offline.close();
    offline.setVisible (offlineShown);
    devices.setVisible (c.zoneTab == ZoneTab::Devices && ! offlineShown);
    mixer.setVisible (c.zoneTab == ZoneTab::Mixer);
    roll.setVisible (editing && c.editor == EditorKind::PianoRoll);
    drumsView.setVisible (editing && c.editor == EditorKind::Drums);
    steps.setVisible (editing && c.editor == EditorKind::Steps);
    euclidView.setVisible (editing && c.editor == EditorKind::Euclid);
    notation.setVisible (editing && c.editor == EditorKind::Notation);

    const char* names[] { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
    const Tick values[] { PPQ * 4, PPQ * 2, PPQ, PPQ / 2, PPQ / 4, PPQ / 8, PPQ / 16 };
    kf::String label = kf::String (c.grid) + " ticks";
    for (int i = 0; i < 7; ++i)
    {
        if (values[i] == c.grid) label = names[i];
        if (values[i] * 2 / 3 == c.grid) label = kf::String (names[i]) + "T";
    }
    gridButton.setButtonText (label);
    resized();
    // Not the devices: a plug-in's own window can't be faded, so it would stand there alone.
    if (another && c.zoneTab != ZoneTab::Devices) page.arrive (1.0f);
    repaint();
}

void LowerZone::gridMenu()
{
    kf::ui::Menu m;
    const char* names[] { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
    const Tick values[] { PPQ * 4, PPQ * 2, PPQ, PPQ / 2, PPQ / 4, PPQ / 8, PPQ / 16 };
    for (int i = 0; i < 7; ++i)
        m.addItem (names[i], true, c.grid == values[i], [this, v = values[i]] { c.grid = v; show(); c.viewChanged(); });
    m.addSeparator();
    for (int i = 1; i < 7; ++i)
        m.addItem (kf::String (names[i]) + " Triplet", true, c.grid == values[i] * 2 / 3, [this, v = values[i] * 2 / 3] { c.grid = v; show(); c.viewChanged(); });
    uikf::show (m, &gridButton);
}

// Select (decision 0075): the piano roll and notation by chord, beat and line;
// the pattern editors their own notes by beat.
void LowerZone::selectMenu()
{
    using W = noteselect::What;
    kf::ui::Menu m;
    std::optional<NoteFrom> only;
    if (c.editor == EditorKind::Drums) only = NoteFrom::Drums;
    if (c.editor == EditorKind::Steps) only = NoteFrom::Steps;
    if (c.editor == EditorKind::Euclid) only = NoteFrom::Euclid;
    auto add = [&] (const kf::String& name, W w) { m.addItem (name, [this, w, only] { c.selectNotes (w, only); }); };
    const bool chordsToo = c.editor == EditorKind::PianoRoll || c.editor == EditorKind::Notation;
    if (chordsToo)
    {
        m.addSectionHeader ("In Each Chord");
        add ("Select Roots", W::Root);
        add ("Select 3rds", W::Third);
        add ("Select 5ths", W::Fifth);
        add ("Select 7ths", W::Seventh);
        add ("Select 9ths", W::Ninth);
        add ("Select 11ths", W::Eleventh);
        add ("Select 13ths", W::Thirteenth);
        m.addSectionHeader ("In Time");
    }
    add ("Select Every Beat", W::OnBeat);
    add ("Select Every Off Beat", W::OffBeat);
    if (chordsToo)
    {
        m.addSectionHeader ("Along the Clip");
        add ("Select the Bottom Notes", W::Bottom);
        add ("Select the Top Notes", W::Top);
    }
    m.addSeparator();
    m.addItem ("Select All", c.clip() != nullptr, false, [this, only]
    {
        c.selectedNotes.clear();
        if (auto* cl = c.clip()) for (auto& n : cl->midi.notes) if (! only || n.from == *only) c.selectedNotes.insert (n.id);
        c.sendChangeMessage();
    });
    m.addItem ("Select None", ! c.selectedNotes.empty(), false, [this] { c.selectedNotes.clear(); c.sendChangeMessage(); });
    if (chordsToo)
    {
        m.addSeparator();
        m.addItem ("Explode Chords to Tracks", c.clip() != nullptr, false, [this] { c.explodeChords ({ c.selectedClip }); });
        // The chosen notes (a line, a voice, a chord) given to other tracks (0178).
        m.addItem (kf::String::fromUTF8 ("Give the Chosen Notes To\xe2\x80\xa6"), ! c.selectedNotes.empty() && c.clip() != nullptr, false,
                   [this] { orchestra::giveNotes (c); });
    }
    uikf::show (m, &selectButton);
}

void LowerZone::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    g.setColour (theme::rule);
    g.fillRect (0, barHeight - 1, getWidth(), 1);
    zoneTabs.paintGround (g);
    editorTabs.paintGround (g);
}

void LowerZone::paintOver (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    zoneTabs.paintPill (g);
    editorTabs.paintPill (g);
    page.paintVeil (g, { 0, barHeight, getWidth(), getHeight() - barHeight });
}

void LowerZone::resized()
{
    auto r = uikf::area (*this);
    const int rowH = theme::px (36), gap = theme::px (4), part = theme::px (12);
    const bool editing = c.zoneTab == ZoneTab::Editor && ! shownAudio;
    std::vector<theme::HouseButton*> tabs { &devicesTab, &editorTab, &mixerTab, &metersTab };
    if (videoTab.isVisible()) tabs.push_back (&videoTab);
    std::vector<theme::HouseButton*> editors, tools;
    if (editing)
    {
        editors = { &rollTab, &drumsTab, &stepsTab, &euclidTab, &notationTab };
        tools = { &gridButton, &snapButton, &quantise, &legato, &selectButton };
        if (stepButton.isVisible()) tools.push_back (&stepButton);
        if (byLength.isVisible()) tools.push_back (&byLength);
    }
    const bool lanes = editing && ccLanes.isVisible();
    auto widthOf = [&] (const std::vector<theme::HouseButton*>& bs)
    {
        int w = 0;
        for (auto* b : bs) w += b->idealWidth (theme::smallControl) + gap;
        return w;
    };
    const int all = theme::Tabs::width (tabs) + part + theme::Tabs::width (editors) + part + widthOf (tools)
                  + (lanes ? part + ccLanes.idealWidth (theme::smallControl) + gap + autoCc.idealWidth (theme::smallControl) : 0);
    // Too wide for one row (a 1440-point window with the browser open): the
    // editor's tools go on a second row, none pushed off the end (the UAT, 0133).
    const bool twoRows = editing && all > getWidth() - 2 * theme::px (8);
    barHeight = twoRows ? 2 * rowH : rowH;
    auto bar = r.removeFromTop (rowH).reduced (theme::px (8), theme::px (4));
    auto place = [&] (theme::HouseButton& b) { const int w = b.idealWidth (theme::smallControl); b.setBounds (bar.removeFromLeft (w)); bar.removeFromLeft (gap); };
    zoneTabs.start();
    editorTabs.start();
    const auto strip = [&] (theme::Tabs& t, const std::vector<theme::HouseButton*>& bs) { t.row (bs, bar.removeFromLeft (theme::Tabs::width (bs))); };
    strip (zoneTabs, tabs);
    zoneTabs.settle (shownTabButton());
    bar.removeFromLeft (part);
    if (editing)
    {
        strip (editorTabs, editors);
        if (twoRows) bar = r.removeFromTop (rowH).reduced (theme::px (8), theme::px (4));
        else bar.removeFromLeft (part);
        for (auto* b : tools) place (*b);
        if (lanes)
        {
            bar.removeFromLeft (part);
            place (ccLanes);
            place (autoCc);
        }
    }
    editorTabs.settle (editing ? shownEditorButton() : nullptr);
    uikf::place (devices, r);
    for (auto* v : { &drumsView, &euclidView }) uikf::place (*v, r);
    for (auto* v : std::initializer_list<kf::ui::View*> { &roll, &steps, &notation, &mixer, &sample, &offline, &meters, &videoView })
        uikf::place (*v, r);
    // These two scroll when there's more than fits.
    const int inner = r.getWidth() - drumsView.getScrollBarThickness();
    drums.setSize (inner, kf::largest (r.getHeight(), drums.preferredHeight()));
    euclid.setSize (inner, kf::largest (r.getHeight(), euclid.preferredHeight()));
}

} // namespace kal
