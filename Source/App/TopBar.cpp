#include "Clock.h"
#include "Maths.h"
#include "TopBar.h"
#include "Uikf.h"
#include "Pen.h"
#include "OwnTypes.h"
#include "Window.h"

#include "Harmony.h"
#include "ScaleModel.h"

namespace kal
{

void TopBar::Readout::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    auto r = uikf::area (*this).toFloat().reduced (1.0f);
    g.setColour (theme::sunken);
    g.fillRoundedRectangle (r, 5.0f);
    if (over) { g.setColour (theme::edge); g.drawRoundedRectangle (r, 5.0f, 1.0f); }
    auto area = uikf::area (*this).reduced (8, 2);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText (label, area.removeFromTop (area.getHeight() * 2 / 5), kf::draw::centredLeft, false);
    g.setColour (theme::text);
    g.setFont (theme::font (big ? 20.0f : 15.0f, true));
    g.drawFittedText (value, area, kf::draw::centredLeft, 1, 0.8f);
}

TopBar::TopBar (Controller& ctrl) : c (ctrl)
{
    for (auto* b : { &playChords, &follow, &tap, &random })
    {
        jucePart.add (*b);
        b->onRightClick = [this] { showMenu(); };
    }
    for (int i = 0; i < 2; ++i)
    {
        auto& b = i == 0 ? songOne : songTwo;
        jucePart.add (b);
        b.setTitle ("Song Version " + kf::String (i + 1));
        b.setClickingTogglesState (false);
        b.onClick = [this, i] { c.chooseSongVersion (i); };
        b.onRightClick = [this, i] { songVersionMenu (i); };
    }
    jucePart.add (undoMessage);
    jucePart.add (actMessage, false);
    for (auto* r : { &position, &tempo, &signature, &grid, &scale, &chord, &timer, &cpu, &load })
    {
        add (*r);
        r->onRightClick = [this] { showMenu(); };
    }
    grid.label = "Grid";
    grid.setTooltip (theme::wrapTip ("The arrangement's grid: where clips, the cursor and the loop snap to. Click to choose. The editors have their own, in the lower zone."));
    grid.onDown = [this] (const uikf::Event&) { chooseGrid(); };
    position.label = "Position";
    tempo.label = "Tempo";
    signature.label = "Time";
    scale.label = "Scale";
    chord.label = "Chord";
    chord.big = true;
    timer.label = "Making Music";
    timer.setTooltip (theme::wrapTip ("How long you've been making music in this song: it counts while you edit, play, record or move the mouse in Kalibre, "
                                      "and pauses after 3 minutes with nothing happening (8 minutes while the song plays), or the minutes you choose: right-click the bar. "
                                      "The mouse counts only while Kalibre is the app in front. Saved with the song."));
    // Nothing says so: seven left clicks in a row open DAW Battle Pass (0111).
    timer.onDown = [this] (const uikf::Event& e)
    {
        if (e.mods.isLeftButtonDown() && ! e.mods.isPopupMenu() && secret.click (kf::time::msCounter()) && onSecret) onSecret();
    };
    cpu.label = "Delay";
    load.label = "CPU";
    load.setTooltip (theme::wrapTip ("How busy the audio is: how much of the time it has for each block it uses, the highest in the last few seconds. "
                                     "Right-click to change how often it changes. The mixer shows each track's share."));
    position.setTooltip ("Click to show bars and beats, minutes, samples or timecode.");
    tempo.setTooltip (theme::wrapTip ("Drag up or down to change the tempo, double-click to type it. Tempo changes and ramps are drawn in the tempo lane (View > Tempo Lane)."));
    signature.setTooltip ("Double-click to change the time signature from the bar the cursor is in.");
    scale.setTooltip (theme::wrapTip ("The scale the song is in. Its notes are shaded in the piano roll, and chords are spelled for it."));
    chord.setTooltip (theme::wrapTip ("The chord you're playing on a MIDI keyboard. The chords of clips are shown in the chord lane: right-click clips > Detect Chords."));
    cpu.setTooltip (theme::wrapTip ("How much the plug-ins delay the sound in all. Kalibre lines every track up by this much (plug-in delay compensation)."));

    follow.onClick = [this]
    {
        // Click: scroll along (or stop following); Shift-click: turn the page at the edge (0070).
        const bool pages = kf::ui::modifiersNow().isShiftDown();
        if (pages) { c.followPlayback = ! (c.followPlayback && c.followPages); c.followPages = c.followPlayback; }
        else { c.followPlayback = ! (c.followPlayback && ! c.followPages); c.followPages = false; }
        c.viewChanged();
        update();
    };
    tap.onClick = [this] { c.tapTempo(); };
    playChords.onClick = [this] { c.setPlayChords (! c.playChords); update(); };
    // A click: a new song by chance; Shift-click: random tracks added to this one (0119).
    random.onClick = [this] { if (c.onRandomSong) c.onRandomSong (kf::ui::modifiersNow().isShiftDown()); };
    undoMessage.onClick = [this] { c.undo(); };
    actMessage.onClick = [this] { if (auto act = c.onMessageAction) act(); };

    position.onDown = [this] (const uikf::Event&)
    {
        timeFormat = (TimeFormat) (((int) timeFormat + 1) % 4);
        update();
    };
    tempo.onDown = [this] (const uikf::Event&) { dragStartBpm = c.project.tempo.bpmAt (c.cursor); };
    tempo.onDrag = [this] (const uikf::Event& e)
    {
        const double step = e.mods.isShiftDown() ? 0.01 : 0.1;
        const double bpm = kf::limit (TempoMap::minBpm, TempoMap::maxBpm, std::round ((dragStartBpm - e.getDistanceFromDragStartY() * step * 2) * 100.0) / 100.0);
        c.project.tempo.setTempoAt (c.project.tempo.tempos().size() == 1 ? 0 : c.project.tempo.tempos().front().tick, bpm);
        c.refresh();
    };
    tempo.onWheel = [this] (const kf::ui::Wheel& w)
    {
        const double bpm = std::round (c.project.tempo.bpmAt (0) + (w.deltaY > 0 ? 1 : -1));
        c.apply ("Tempo", [bpm] (Project& p) { p.tempo.setTempoAt (0, bpm); });
    };
    tempo.onDouble = [this] (const uikf::Event&) { editTempo(); };
    signature.onDouble = [this] (const uikf::Event&) { editSignature(); };
    scale.onDown = [this] (const uikf::Event&) { chooseScale(); };
    chord.onDown = [this] (const uikf::Event&)
    {
        // Clicking the chord plays it.
        for (int p : heldPitches()) c.engine.audition (c.focusTrack, p, 90, 0.8);
    };

    c.addChangeListener (this);
    startTimer (50);
    update();
}

TopBar::~TopBar() { c.removeChangeListener (this); }

// What can be hidden from the bar (right-click it), by name (0070).
const std::vector<kf::String>& TopBar::hideable()
{
    static const std::vector<kf::String> names { "Loop", "Punch", "Click", "Count-in", "Position", "Tempo", "Tap", "Time Signature",
                                     "Grid", "Scale", "Chord", "Timer", "Play Chords", "Follow", "CPU", "Delay", "Song Versions", "Random" };
    return names;
}

// Each item's width on the bar, by name (the scale and chord at their narrowest).
static int widthOf (const kf::String& name)
{
    static const std::map<kf::String, int> w { { "Loop", 52 }, { "Punch", 64 }, { "Click", 56 }, { "Count-in", 82 }, { "Position", 130 },
                                           { "Tempo", 80 }, { "Tap", 46 }, { "Time Signature", 56 }, { "Grid", 64 }, { "Scale", 150 },
                                           { "Chord", 170 }, { "Timer", 104 }, { "Play Chords", 104 }, { "Follow", 70 }, { "CPU", 56 }, { "Delay", 76 }, { "Song Versions", 64 }, { "Random", 80 } };
    auto it = w.find (name);
    return it == w.end() ? 0 : it->second;
}

// The bar's width on one row; narrower than this, it takes two (wrapped, never cropped).
static int oneRowWidth (const std::vector<kf::String>& hidden)
{
    int w = 0, n = 1;
    for (auto& name : TopBar::hideable())
        if (! kf::contains (hidden, name) && ! TopBar::inTransport (name)) { w += widthOf (name); ++n; }
    return theme::px (w) + theme::px (6) * n;
}

// The message line: always there, a little smaller than the bar's words (0070).
int TopBar::lineHeight() const { return theme::px (24); }

int TopBar::preferredHeight() const
{
    const int rows = getWidth() > 0 && getWidth() < oneRowWidth (c.hiddenInTopBar) ? 2 : 1;
    return rows * theme::px (48) + lineHeight();
}

void TopBar::showNow()
{
    update();
    repaint();
    if (auto* own = kf::ui::Window::holding (*this))
    {
        lineComes.jump (1.0f);   // no frames to come in by while it's busy
        if (auto* system = own->getSystem()) system->drawNow();   // Kalibre's own window (0197 layer 7)
    }
}

void TopBar::mouseDown (const kf::ui::Mouse& e)
{
    if (e.isPopupMenu()) { showMenu(); return; }
    // Clicking the message line puts the message away (it shows what's chosen instead).
    if (e.y() >= (float) (getHeight() - lineHeight()) && c.message.isNotEmpty()) c.dismiss();
}

void TopBar::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    const int barsHeight = getHeight() - lineHeight();
    g.setColour (theme::rule);
    g.fillRect (0, barsHeight - 1, getWidth(), 1);
    if (line.isNotEmpty())
    {
        auto r = uikf::area (*this).withTop (barsHeight).reduced (theme::px (12), 0);
        const theme::Colour words = lineIsMessage ? (c.messageIsWarning ? theme::warnText : theme::text) : theme::textSecondary;
        g.setColour (lineComes.isMoving() ? words.withAlpha (lineComes.now()) : words);
        g.setFont (theme::font (theme::smallPoints));
        auto textArea = r.withTrimmedRight ((undoMessage.isVisible() ? undoMessage.getWidth() + theme::px (12) : 0)
                                            + (actMessage.isVisible() ? actMessage.getWidth() + theme::px (12) : 0));
        g.drawFittedText (line, textArea, kf::draw::centredLeft, 1);
    }
    g.setColour (theme::rule);
    g.fillRect (0, getHeight() - 1, getWidth(), 1);
}

TopBar::Item TopBar::itemNamed (const kf::String& name)
{
    static const char* names[] { "Position", "Tempo", "Tap", "Time Signature", "Grid", "Scale", "Chord", "Timer", "Play Chords", "Follow", "CPU", "Delay", "Random" };
    const Item items[] { { &position }, { &tempo }, { nullptr, &tap }, { &signature }, { &grid }, { &scale }, { &chord }, { &timer },
                         { nullptr, &playChords }, { nullptr, &follow }, { &load }, { &cpu }, { nullptr, &random } };
    if (name == "Song Versions") return { nullptr, &songOne };   // songTwo follows it
    for (size_t i = 0; i < std::size (names); ++i) if (name == names[i]) return items[i];
    return {};
}

void TopBar::resized()
{
    const auto& hidden = c.hiddenInTopBar;
    const bool twoRows = getWidth() < oneRowWidth (hidden);
    const int rowH = theme::px (48);
    auto r = uikf::area (*this).removeFromTop (rowH).reduced (theme::px (8), theme::px (6));
    const int h = r.getHeight();
    const int gap = theme::px (6);
    const int ch = kf::smallest (h, theme::px (28));
    auto shown = [&] (const char* name) { return ! kf::contains (hidden, name); };
    auto place = [&] (auto& comp, int w) { comp.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, ch)); r.removeFromLeft (gap); };
    auto readout = [&] (kf::ui::View& v, int w) { uikf::place (v, r.removeFromLeft (w)); r.removeFromLeft (gap); };
    // The Random button, at the very top right, on the first row however many there are (0101).
    if (shown ("Random"))
    {
        const int rw = random.idealWidth();
        random.setBounds (r.removeFromRight (rw).withSizeKeepingCentre (rw, ch));
        r.removeFromRight (gap * 2);
    }
    // Song versions 1 and 2 (0103), beside it.
    if (shown ("Song Versions"))
    {
        const int side = ch + theme::px (4);
        songTwo.setBounds (r.removeFromRight (side).withSizeKeepingCentre (side, ch));
        r.removeFromRight (theme::px (3));
        songOne.setBounds (r.removeFromRight (side).withSizeKeepingCentre (side, ch));
        r.removeFromRight (gap * 2);
    }
    // Where the song is, and what it's in (the transport is at the bottom of the window, 0095).
    if (shown ("Position")) readout (position, theme::px (130));
    // Wide enough for "Tempo (changes)" when the song has them (the UAT saw "Tempo (chan", 0133).
    if (shown ("Tempo")) { uikf::place (tempo, r.removeFromLeft (theme::px (tempo.label == "Tempo" ? 80 : 116))); r.removeFromLeft (gap / 2); }
    if (shown ("Tap")) place (tap, tap.idealWidth());
    if (shown ("Time Signature")) readout (signature, theme::px (56));
    if (shown ("Grid")) readout (grid, theme::px (64));
    // Too narrow for one row: the scale, the chord and the rest take a second.
    if (twoRows) r = uikf::area (*this).withTop (rowH).removeFromTop (rowH).reduced (theme::px (8), theme::px (6));
    else r.removeFromLeft (gap);

    if (shown ("Delay")) { uikf::place (cpu, r.removeFromRight (theme::px (76))); r.removeFromRight (gap); }
    if (shown ("CPU")) { uikf::place (load, r.removeFromRight (theme::px (56))); r.removeFromRight (gap); }
    if (shown ("Follow"))
    {
        const int fw = follow.idealWidth();
        follow.setBounds (r.removeFromRight (fw).withSizeKeepingCentre (fw, ch));
        r.removeFromRight (gap);
    }
    if (shown ("Play Chords"))
    {
        const int pw = playChords.idealWidth();
        playChords.setBounds (r.removeFromRight (pw).withSizeKeepingCentre (pw, ch));
        r.removeFromRight (gap);
    }
    // The timer just right of the chord (0091), its room kept before the chord takes the rest.
    const int timerWidth = shown ("Timer") ? theme::px (104) + gap : 0;
    const int each = kf::largest (theme::px (100), (r.getWidth() - gap - timerWidth) / 2);
    if (shown ("Scale")) { uikf::place (scale, r.removeFromLeft (kf::smallest (each, theme::px (190)))); r.removeFromLeft (gap); }
    if (shown ("Chord")) { uikf::place (chord, r.removeFromLeft (kf::largest (0, kf::smallest (r.getWidth() - timerWidth, theme::px (220))))); r.removeFromLeft (gap); }
    if (shown ("Timer")) uikf::place (timer, r.removeFromLeft (kf::smallest (r.getWidth(), theme::px (104))));

    // Hidden by choice; and anything that still can't fit is hidden rather than squashed.
    for (auto& name : hideable())
    {
        const auto item = itemNamed (name);
        const auto fits = [&] (int right, int width) { return shown (name.toRawUTF8()) && right <= getWidth() - theme::px (4) && width >= theme::px (24); };
        if (item.view) item.view->setVisible (fits ((int) item.view->bounds().right(), (int) item.view->bounds().w));
        else if (item.button) item.button->setVisible (fits (item.button->getRight(), item.button->getWidth()));
    }
    songTwo.setVisible (songOne.isVisible());

    const int barsHeight = (twoRows ? 2 : 1) * rowH;
    auto m = uikf::area (*this).withTop (barsHeight).reduced (theme::px (12), theme::px (2));
    const int uw = undoMessage.idealWidth (theme::smallControl);
    undoMessage.setBounds (m.withLeft (m.getRight() - uw).withSizeKeepingCentre (uw, theme::px (20)));
    if (undoMessage.isVisible()) m.removeFromRight (uw + theme::px (8));   // Load Again beside Undo, or at the end
    const int aw = actMessage.idealWidth (theme::smallControl);
    actMessage.setBounds (m.removeFromRight (aw).withSizeKeepingCentre (aw, theme::px (20)));
}

void TopBar::changeListenerCallback (kf::ChangeBroadcaster*)
{
    resized();
    if (onLayout) onLayout();
    update();
}

void TopBar::timerCallback() { update(); }

void TopBar::update()
{
    const auto& p = c.project;
    const Tick now = c.playhead();
    const double seconds = p.tempo.secondsAt (now);
    switch (timeFormat)
    {
        case TimeFormat::BarsBeats: position.label = "Bar.Beat"; position.value = p.tempo.formatBarBeat (now); break;
        case TimeFormat::Minutes:   position.label = "Minutes";  position.value = TempoMap::formatMinutes (seconds); break;
        case TimeFormat::Samples:   position.label = "Samples";  position.value = kf::String ((std::int64_t) std::llround (seconds * c.engine.sampleRate())); break;
        case TimeFormat::Timecode:  position.label = "Timecode"; position.value = TempoMap::formatTimecode (seconds, 25.0); break;
    }
    tempo.value = kf::String (p.tempo.bpmAt (now), p.tempo.bpmAt (now) == std::floor (p.tempo.bpmAt (now)) ? 0 : 2);
    if (const kf::String label = p.tempo.tempos().size() > 1 ? "Tempo (changes)" : "Tempo"; label != tempo.label)
    {
        tempo.label = label;
        resized();
    }
    const auto& m = p.tempo.meterAt (now);
    signature.value = kf::String (m.numerator) + "/" + kf::String (m.denominator);
    scale.value = harmony::scaleName (p.scale);

    // The chord: what's played on a MIDI keyboard, only (0070); clips' chords are in the chord lane.
    const auto pitches = heldPitches();
    auto name = kf::String (harmony::chordName (pitches, p.scale));
    if (name.isEmpty() && pitches.size() == 1) name = kf::String (harmony::noteName (p.scale, pitches.front()));
    chord.value = name.isEmpty() ? ui::u8 ("\xe2\x80\x94") : name;
    {
        // The timer (0091): a stopwatch of the song's music-making; "Paused" while away.
        const kf::String shown (WorkClock::format (c.workClock.active));
        const kf::String label = c.workClock.idle ? "Paused" : "Making Music";
        if (timer.value != shown || timer.label != label) { timer.value = shown; timer.label = label; timer.repaint(); }
    }
    chord.describe (kf::ui::Role::none, "Chord: " + (name.isEmpty() ? kf::String ("none") : name));
    {
        // Song versions (0103): the one playing lit; 2 in the quieter grey until it's made.
        const int playing = p.songVersion;
        const bool two = p.songVersions() == 2;
        songOne.setToggleState (playing == 0, false);
        songTwo.setToggleState (playing == 1, false);
        const kf::String tipOne = playing == 0 ? "Song version 1, playing." : "Song version 1. Click to play it: its plug-ins load again as they were, and version 2's are unloaded.";
        const kf::String tipTwo = ! two ? "Song version 2. Click to make it: a copy of the whole song to change freely, with 1 kept as it is. "
                                      "The version not playing has its plug-ins unloaded and its audio let go of, so it costs almost nothing."
                            : playing == 1 ? "Song version 2, playing."
                                           : "Song version 2. Click to play it: its plug-ins load again as they were, and version 1's are unloaded.";
        if (songOne.getTooltip() != theme::wrapTip (tipOne + " Right-click for more.")) songOne.setTip (tipOne + " Right-click for more.");
        if (songTwo.getTooltip() != theme::wrapTip (tipTwo + " Right-click for more.")) songTwo.setTip (tipTwo + " Right-click for more.");
    }

    const int latency = c.engine.latencySamples();
    cpu.value = kf::String (latency * 1000.0 / kf::largest (1.0, c.engine.sampleRate()), 1) + " ms";
    // Measured as often as before; shown as the highest of the last few seconds, changed only that often.
    cpuPeak = kf::largest (cpuPeak, c.engine.cpu());
    const auto nowMs = kf::time::msCounter();
    if (cpuSince == 0 || nowMs - cpuSince >= (std::uint32_t) (1000 * kf::largest (1, c.cpuEverySeconds)))
    {
        cpuShown = cpuPeak;
        cpuPeak = 0;
        cpuSince = nowMs;
    }
    load.value = kf::String (kf::roundToInt (cpuShown * 100.0)) + "%";

    // The message line: a message until things move on, then what's chosen or pointed at.
    c.retireMessage();
    const bool wasMessage = std::exchange (lineIsMessage, c.message.isNotEmpty());
    if (lineIsMessage && ! wasMessage) { lineComes.jump (0.0f); lineComes.to (1.0f, theme::style::arrive); }
    line = lineIsMessage ? c.message : c.infoLine();
    const bool undoable = lineIsMessage && c.messageCanUndo && c.history.canUndo();
    if (undoMessage.isVisible() != undoable) { undoMessage.setVisible (undoable); resized(); }
    const bool acts = lineIsMessage && c.messageAction.isNotEmpty() && c.onMessageAction != nullptr;
    if (acts && actMessage.getButtonText() != c.messageAction) { actMessage.setButtonText (c.messageAction); resized(); }
    if (actMessage.isVisible() != acts) { actMessage.setVisible (acts); resized(); }

    follow.setToggleState (c.followPlayback, false);
    playChords.setToggleState (c.playChords, false);
    const auto followText = c.followPlayback && c.followPages ? kf::String ("Follow: Page") : kf::String ("Follow");
    if (follow.getButtonText() != followText) { follow.setButtonText (followText); resized(); }
    {
        const char* names[] { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
        kf::String g = kf::String (c.arrangeGrid) + " ticks";
        for (int i = 0; i < 7; ++i)
        {
            const Tick v = PPQ * 4 >> i;
            if (v == c.arrangeGrid) g = names[i];
            else if (v * 2 / 3 == c.arrangeGrid) g = kf::String (names[i]) + "T";
        }
        grid.value = c.snap ? g : kf::String ("Off");
    }
    // Twenty times a second: only what reads differently is drawn again (UAT 23 December: the
    // whole bar was each time, a third of an idle Kalibre's work).
    for (auto* r : { &position, &tempo, &signature, &grid, &scale, &chord, &cpu, &load }) r->repaintIfChanged();
    if (const auto now = lineNow(); now != lineDrawn) { lineDrawn = now; repaint(); }
}

std::tuple<kf::String, bool, bool, bool, bool> TopBar::lineNow() const
{
    return { line, lineIsMessage, c.messageIsWarning, undoMessage.isVisible(), actMessage.isVisible() };
}

std::vector<int> TopBar::heldPitches() const
{
    std::array<int, 128> held {};
    for (auto& e : c.engine.shared.midiCapture.snapshot())
    {
        const int type = e.bytes[0] & 0xF0;
        if (type == 0x90 && e.bytes[2] > 0) held[e.bytes[1] & 127] = 1;
        else if (type == 0x80 || type == 0x90) held[e.bytes[1] & 127] = 0;
    }
    std::vector<int> out;
    for (int k = 0; k < 128; ++k) if (held[(size_t) k]) out.push_back (k);
    return out;
}

// Right-click the bar: what it shows, and how often the CPU reading changes (0070).
void TopBar::songVersionMenu (int index)
{
    kf::ui::Menu m;
    const bool two = c.project.songVersions() == 2;
    m.addItem (index == 0 ? "Play Song Version 1" : two ? "Play Song Version 2" : "New Song Version", index != c.project.songVersion,
               false, [this, index] { c.chooseSongVersion (index); });
    m.addItem ("Delete Song Version " + kf::String (index + 1), two, false, [this, index] { c.deleteSongVersion (index); });
    m.addSeparator();
    m.addItem ("Show in the Bar...", [this] { showMenu(); });
    uikf::show (m, index == 0 ? &songOne : &songTwo);
}

void TopBar::showMenu()
{
    kf::ui::Menu m;
    m.addSectionHeader ("Show in the Bar");
    for (auto& name : hideable())
        m.addItem (name, true, ! kf::contains (c.hiddenInTopBar, name), [this, name]
        {
            if (kf::contains (c.hiddenInTopBar, name)) kf::removeString (c.hiddenInTopBar, name);
            else c.hiddenInTopBar.push_back (name);
            resized();
            if (onLayout) onLayout();
            repaint();
        });
    m.addItem ("Show Everything", ! c.hiddenInTopBar.empty(), false, [this]
    {
        c.hiddenInTopBar.clear();
        resized();
        if (onLayout) onLayout();
    });
    kf::ui::Menu every;
    for (int s : { 1, 2, 5 })
        every.addItem (s == 1 ? kf::String ("Every Second") : "Every " + kf::String (s) + " Seconds", true, c.cpuEverySeconds == s,
                       [this, s] { c.cpuEverySeconds = s; cpuSince = 0; update(); });
    m.addSeparator();
    m.addSubMenu ("Change the CPU Reading", every);
    // The timer's "minutes before you count as away", as the battle pass's Stats page has it (0091).
    kf::ui::Menu away;
    const int now = (int) std::lround (c.workClock.awayAfter / 60.0);
    for (int mins : { 1, 2, 3, 5, 10, 15 })
        away.addItem (mins == 1 ? kf::String ("1 Minute") : kf::String (mins) + " Minutes", true, now == mins,
                      [this, mins] { c.workClock.setAwayMinutes (mins); update(); });
    m.addSubMenu ("Pause the Timer After", away);
    uikf::show (m);
}

//==============================================================================
bool TopBar::inTransport (const kf::String& name)
{
    return name == "Loop" || name == "Punch" || name == "Click" || name == "Count-in";
}

TransportBar::TransportBar (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Transport");
    for (auto* b : { &start, &end, &stopButton, &playButton, &recordButton, &loop, &punch, &click, &countIn })
    {
        jucePart.add (*b);
        b->onRightClick = [this] { if (onMenu) onMenu(); };
    }
    playButton.setTitle ("Play");
    recordButton.setTitle ("Record");
    start.setTitle ("Go to Start");
    start.onClick = [this] { c.goToStart(); };
    end.setTitle ("Go to End");
    end.onClick = [this] { c.goToEnd(); };
    stopButton.setTitle ("Stop");
    stopButton.onClick = [this] { c.stopAndGoToStart(); };
    playButton.onClick = [this] { c.togglePlay(); };
    recordButton.onClick = [this] { c.record(); };
    loop.onClick = [this] { c.toggleLoop(); };
    punch.onClick = [this] { c.apply ("Punch", [] (Project& p) { p.punch.on = ! p.punch.on; }); };
    click.onClick = [this] { c.apply ("Metronome", [] (Project& p) { p.metronome.on = ! p.metronome.on; }); };
    countIn.onClick = [this] { c.apply ("Count-in", [] (Project& p) { p.metronome.countIn = ! p.metronome.countIn; }); };
    c.addChangeListener (this);
    startTimer (50);
    update();
}

TransportBar::~TransportBar() { c.removeChangeListener (this); }

void TransportBar::mouseDown (const kf::ui::Mouse& m)
{
    if (m.isPopupMenu() && onMenu) onMenu();
}

void TransportBar::update()
{
    const auto& p = c.project;
    playButton.setToggleState (c.engine.isPlaying(), false);
    playButton.setTitle ("Play");   // always ▶, lit while playing: Stop (■) is its own button (0107)
    const bool recording = c.engine.isRecording();
    if (recordButton.getToggleState() != recording) { recordButton.setToggleState (recording, false); ring.to (recording ? 1.0f : 0.0f, theme::style::arrive); repaint(); }
    loop.setToggleState (p.loop.on, false);
    punch.setToggleState (p.punch.on, false);
    click.setToggleState (p.metronome.on, false);
    countIn.setToggleState (p.metronome.countIn, false);
    bool changed = false;
    for (auto* b : { &loop, &punch, &click, &countIn })
        changed |= b->isVisible() == kf::contains (c.hiddenInTopBar, b->getButtonText());
    if (changed) resized();
}

void TransportBar::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    g.setColour (theme::rule);
    g.fillRect (0, 0, getWidth(), 1);
    // The record button is red while recording: shape (a ring) and colour.
    if (const float shown = ring.now(); shown > 0.0f)
    {
        g.setColour (theme::warn.withAlpha (shown));
        g.drawRoundedRectangle (recordButton.getBounds().toFloat().expanded (1.5f + 4.0f * (1.0f - shown)), 6.0f, 2.0f);
    }
}

void TransportBar::resized()
{
    // In the middle: Go to Start, Go to End, Stop, Play, Record; a gap; Loop, Punch, Click, Count-in.
    const int gap = theme::px (6);
    const int ch = theme::px (28);
    std::vector<std::pair<theme::HouseButton*, int>> row { { &start, theme::px (32) }, { &end, theme::px (32) }, { &stopButton, theme::px (32) },
                                                  { &playButton, theme::px (40) }, { &recordButton, theme::px (32) } };
    std::vector<std::pair<theme::HouseButton*, int>> toggles;
    for (auto* b : { &loop, &punch, &click, &countIn })
    {
        const bool shown = ! kf::contains (c.hiddenInTopBar, b->getButtonText());
        b->setVisible (shown);
        if (shown) toggles.push_back ({ b, b->idealWidth() });
    }
    auto width = [&]
    {
        int total = 0;
        for (auto& [comp, w] : row) total += w + gap;
        if (! toggles.empty()) total += gap * 2;
        for (auto& [comp, w] : toggles) total += w + gap;
        return total - gap;
    };
    // Too narrow (a small window, large text): the toggles go from the right, rather
    // than off the edge; they're in the Transport menu still.
    while (! toggles.empty() && width() > getWidth() - theme::px (8))
    {
        toggles.back().first->setVisible (false);
        toggles.pop_back();
    }
    const int total = width();
    int x = (getWidth() - total) / 2;
    const int y = (getHeight() - ch) / 2 + 1;
    for (auto& [comp, w] : row) { comp->setBounds (x, y, w, ch); x += w + gap; }
    x += gap * 2;
    for (auto& [comp, w] : toggles) { comp->setBounds (x, y, w, ch); x += w + gap; }
}

// The arrangement's grid (0070): 1/1 to 1/64, triplets, or off.
void TopBar::chooseGrid()
{
    kf::ui::Menu m, triplets;
    const char* names[] { "1/1", "1/2", "1/4", "1/8", "1/16", "1/32", "1/64" };
    auto set = [this] (Tick v) { c.arrangeGrid = v; c.snap = true; c.viewChanged(); update(); };
    for (int i = 0; i < 7; ++i)
    {
        const Tick v = PPQ * 4 >> i;
        m.addItem (names[i], true, c.snap && c.arrangeGrid == v, [set, v] { set (v); });
        if (i > 0) triplets.addItem (kf::String (names[i]) + " Triplet", true, c.snap && c.arrangeGrid == v * 2 / 3, [set, v] { set (v * 2 / 3); });
    }
    m.addSubMenu ("Triplets", triplets);
    m.addSeparator();
    m.addItem ("Snap to the Grid", true, c.snap, [this] { c.snap = ! c.snap; c.viewChanged(); update(); });
    uikf::show (m, &grid);
}

void TopBar::editTempo()
{
    kf::ui::Question w ("Tempo", "BPM at the cursor (a change from there on):");
    w.addText ("bpm", own (kf::String (c.project.tempo.bpmAt (c.cursor), 2)));
    w.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this] (int r, const kf::ui::Question& asked)
    {
        if (r == 1)
        {
            const double bpm = asked.text ("bpm").getDoubleValue();
            if (bpm >= TempoMap::minBpm && bpm <= TempoMap::maxBpm)
            {
                const Tick at = c.cursor <= 0 ? 0 : c.snapDown (c.cursor);
                c.apply ("Tempo", [=] (Project& p) { p.tempo.setTempoAt (at, bpm); });
            }
        }
    });
}

void TopBar::editSignature()
{
    kf::ui::Question w ("Time Signature", "From the bar the cursor is in:");
    const auto& m = c.project.tempo.meterAt (c.cursor);
    w.addText ("sig", own (kf::String (m.numerator) + "/" + kf::String (m.denominator)));
    w.addButton ("Set", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this] (int r, const kf::ui::Question& asked)
    {
        if (r != 1) return;
        const auto t = asked.text ("sig");
        const int num = t.upToFirstOccurrenceOf ("/", false, false).getIntValue();
        const int den = t.fromFirstOccurrenceOf ("/", false, false).getIntValue();
        const int bar = c.project.tempo.barAt (c.cursor);
        c.apply ("Time Signature", [=] (Project& p) { p.tempo.setMeterAt (bar, num, den); });
        if (c.project.tempo.meterAtBar (bar).numerator != num)
            c.say ("Write it as beats/note value, like 7/8. The note value is 1, 2, 4, 8, 16 or 32.", true);
    });
}

void TopBar::randomScale (unsigned seed)
{
    kf::Random rng (seed != 0 ? (std::int64_t) seed : kf::time::nowMs());
    const auto was = c.project.scale;
    auto now = was;
    for (int tries = 0; tries < 20 && now.root == was.root && now.scale == was.scale; ++tries)
    {
        now.root = rng.nextInt ((int) scaleview::roots.size());
        now.scale = rng.nextInt ((int) scaleview::scales.size());
    }
    c.apply ("Random Scale", [now] (Project& p) { p.scale.root = now.root; p.scale.scale = now.scale; });
    c.say ("The scale is now " + kf::String (harmony::scaleName (c.project.scale)) + ".", false, true);
}

void TopBar::chooseScale()
{
    kf::ui::Menu m, roots, scales;
    for (size_t i = 0; i < scaleview::roots.size(); ++i)
        roots.addItem ((int) i + 1, scaleview::roots[i].name, true, (int) i == c.project.scale.root);
    for (size_t i = 0; i < scaleview::scales.size(); ++i)
        scales.addItem (1000 + (int) i, scaleview::scales[i].name, true, (int) i == c.project.scale.scale);
    m.addSectionHeader ("Key");
    m.addSubMenu ("Root", roots);
    m.addSubMenu ("Scale", scales);
    m.addSeparator();
    m.addItem (2000, "Shade the Scale in the Piano Roll", true, c.project.scale.highlight);
    m.addItem (2001, "Find the Scale from the Notes");
    m.addItem (2002, "Random Scale");   // any root, any scale (0102)
    uikf::show (m, &scale, [this] (int r)
    {
        if (r <= 0) return;
        if (r < 1000) c.apply ("Scale", [r] (Project& p) { p.scale.root = r - 1; });
        else if (r < 2000) c.apply ("Scale", [r] (Project& p) { p.scale.scale = r - 1000; });
        else if (r == 2000) c.apply ("Scale Shading", [] (Project& p) { p.scale.highlight = ! p.scale.highlight; });
        else if (r == 2002) randomScale();
        else
        {
            const auto ranked = harmony::rankKeys (harmony::collect (c.project, 0, c.project.endTick()));
            if (ranked.empty() || harmony::collect (c.project, 0, c.project.endTick()).empty())
            {
                c.say ("There are no notes to find a scale from yet.");
                return;
            }
            const auto best = ranked.front();
            c.apply ("Find Scale", [best] (Project& p) { p.scale.root = best.root; p.scale.scale = best.scale; });
            c.say ("The notes fit " + kf::String (harmony::scaleName (c.project.scale)) + " best.", false, true);
        }
    });
}

} // namespace kal
