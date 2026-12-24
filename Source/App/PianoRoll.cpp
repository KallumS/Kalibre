#include "Maths.h"
#include "PianoRoll.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "ByLength.h"
#include "ToolPicker.h"

#include "Mpe.h"

#include "Harmony.h"
#include "Ideas.h"
#include "Platform.h"
#include "Predict.h"
#include "NoteNames.h"
#include "NoteTools.h"

#include <map>

namespace kal
{

static bool isBlack (int pitch)
{
    const int pc = pitch % 12;
    return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

PianoRoll::PianoRoll (Controller& ctrl) : c (ctrl), lanes (ctrl)
{
    add (lanes);
    lanes.xOf = [this] (Tick t) { return xOf (t); };
    lanes.onHeight = [this] { resized(); repaint(); };
    lanes.tickAt = [this] (float x) { return relAt (x); };
    setWantsKeyboardFocus (true);
    describe (kf::ui::Role::none, "Piano roll", "Click to add a note, right-click to remove one, drag to move or stretch. Shift-drag chooses, right-drag removes.");
    timeline.pixelsPerTick = 0.12;
    c.addChangeListener (this);
    startTimerHz (30);
    // The playhead on every refresh of the screen, at its place between ticks and blocks (0121).
    onEachFrame ([this]
    {
        const Track* owner = nullptr;
        c.project.clip (c.selectedClip, &owner);
        playing.at (c.project.tempo, c.playheadExact(), c.engine.isPlaying() && owner != nullptr && c.isHeard (owner->id));
        if (! c.engine.isPlaying()) return;
        const float x = playheadX();
        if (std::abs (x - lastPlayheadX) < 0.05f) return;
        repaint ((int) std::floor (lastPlayheadX) - 2, 0, 6, getHeight());
        repaint ((int) std::floor (x) - 2, 0, 6, getHeight());
        lastPlayheadX = x;
    });
}

PianoRoll::~PianoRoll() { c.removeChangeListener (this); }

bool PianoRoll::hasArticulations() const
{
    const auto* t = const_cast<Controller&> (c).focus();
    return t && c.project.articulationMap (t->articulationMap);
}

int PianoRoll::articulationHeight() const
{
    return articulationLane.isMoving() ? kf::roundToInt ((float) theme::px (22) * articulationLane.now()) : hasArticulations() ? theme::px (22) : 0;
}

void PianoRoll::followArticulations (bool atOnce)
{
    const bool has = hasArticulations();
    if (atOnce) articulationLane.jump (has ? 1.0f : 0.0f);
    else articulationLane.to (has ? 1.0f : 0.0f, theme::style::slide);
    std::map<Id, std::pair<Note, int>> own;
    const auto* clip = c.project.clip (c.selectedClip);
    const bool few = clip && clip->midi.notes.size() <= 4000;
    if (few && has)
        for (auto& n : clip->midi.notes)
            if (n.articulation >= 0) { Note place; place.start = n.start; place.length = n.length; own[n.id] = { place, n.articulation }; }
    articulationsCome.now (std::move (own), atOnce || ! few || ! has);
}

// The notes keep the most room (the UAT found nine keys in a short zone): the velocity
// lane a fifth of the height (32 to 64), the CC lanes at most a third of what's left,
// and never so much that fewer than 160 points of notes remain.
int PianoRoll::velocityHeight() const
{
    return kf::limit (theme::px (32), theme::px (64), (getHeight() - rulerHeight() - articulationHeight()) / 5);
}

int PianoRoll::ccHeight() const
{
    const int left = getHeight() - rulerHeight() - velocityHeight() - articulationHeight();
    return lanes.heightFor (kf::largest (0, kf::smallest (left / 3, left - theme::px (160))));
}

kf::draw::IntRect PianoRoll::noteArea() const
{
    return uikf::area (*this).withTrimmedLeft (keyboardWidth()).withTrimmedTop (rulerHeight())
                           .withTrimmedBottom (velocityHeight() + articulationHeight() + ccHeight());
}

kf::draw::IntRect PianoRoll::velocityArea() const
{
    return uikf::area (*this).withTrimmedLeft (keyboardWidth()).withTrimmedBottom (ccHeight()).removeFromBottom (velocityHeight());
}

kf::draw::IntRect PianoRoll::articulationArea() const
{
    return uikf::area (*this).withTrimmedLeft (keyboardWidth()).withTrimmedBottom (velocityHeight() + ccHeight()).removeFromBottom (articulationHeight());
}

Tick PianoRoll::base() const
{
    const auto* clip = c.project.clip (c.selectedClip);
    return clip ? clip->start - clip->offset : 0;
}

float PianoRoll::xOf (Tick rel) const { return (float) keyboardWidth() + timeline.x (base() + rel); }
Tick PianoRoll::relAt (float x) const { return timeline.tick (x - (float) keyboardWidth()) - base(); }
float PianoRoll::yOf (int pitch) const { return (float) rulerHeight() + (scrollPitch - (float) pitch) * rowHeight; }
int PianoRoll::pitchAt (float y) const { return kf::limit (0, 127, (int) std::ceil (scrollPitch - (y - (float) rulerHeight()) / rowHeight)); }

void PianoRoll::showClip()
{
    const auto* clip = c.project.clip (c.selectedClip);
    shownClip = c.selectedClip;
    if (! clip) { repaint(); return; }
    const auto area = noteArea();
    if (area.getWidth() > 0)
    {
        timeline.pixelsPerTick = kf::limit (0.005, 2.0, (double) area.getWidth() * 0.95 / (double) kf::largest<Tick> (PPQ, clip->length));
        timeline.startTick = (double) clip->start - (double) PPQ * 0.0;
    }
    int lo = 127, hi = 0;
    for (auto& n : clip->midi.notes) { lo = std::min (lo, n.pitch); hi = std::max (hi, n.pitch); }
    if (lo > hi) { lo = 48; hi = 72; }
    const float rows = (float) area.getHeight() / rowHeight;
    scrollPitch = kf::limit (rows, 127.0f, (float) (lo + hi) * 0.5f + rows * 0.5f);
    seenClip = 0;
    arriving.clear();
    leaving.clear();
    come.jump (1.0f);
    go.jump (1.0f);
    followChanges();   // remembers where the notes are, without scrolling
    if (std::exchange (capturesSeen, c.captured.count) != c.captured.count && c.captured.clip == clip->id)
    {
        // What was just captured comes in as it was played, first to last.
        Tick first = std::numeric_limits<Tick>::max(), last = 0;
        for (auto& n : clip->midi.notes) { first = std::min (first, n.start); last = std::max (last, n.start); }
        for (auto& n : clip->midi.notes) arriving[n.id] = last > first ? 0.6f * (float) (n.start - first) / (float) (last - first) : 0.0f;
        come.jump (0.0f);
        inTurn = true;
        come.to (1.0f, { theme::style::arrive.ms, kf::ui::Timing::Curve::even });
    }
    repaint();
}

// Notes moved or added since last seen (by a key, a command, Undo, an agent)
// that are out of view: the view scrolls the least it can to show them,
// their starts and their rows (the UAT, decision 0169). Not while the mouse is
// down here: a drag shows its own notes.
void PianoRoll::followChanges()
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip) { seen.clear(); seenClip = 0; return; }
    const bool same = seenClip == clip->id;
    std::map<Id, Note> now;
    std::vector<Id> added;
    size_t kept = 0;
    Tick lo = std::numeric_limits<Tick>::max(), hi = std::numeric_limits<Tick>::min();
    int low = 128, high = -1;
    for (auto& n : clip->midi.notes)
    {
        auto& as = now[n.id];
        as.id = n.id; as.start = n.start; as.length = n.length; as.pitch = n.pitch; as.velocity = n.velocity; as.muted = n.muted;
        if (! same) continue;
        const auto it = seen.find (n.id);
        if (it == seen.end()) added.push_back (n.id); else ++kept;
        if (it != seen.end() && it->second.start == n.start && it->second.pitch == n.pitch) continue;
        lo = std::min (lo, n.start);
        hi = std::max (hi, n.start + std::min<Tick> (n.length, PPQ / 2));
        low = std::min (low, n.pitch);
        high = std::max (high, n.pitch);
    }
    if (same && kept < seen.size())
    {
        leaving.clear();
        for (auto& [id, n] : seen) if (! now.count (id)) leaving.push_back (n);
        go.jump (0.0f);
        go.to (1.0f, { 160 });
    }
    if (! added.empty())
    {
        entering = clip->id;
        const auto how = std::exchange (nextAdded, Added::grow);
        arriving.clear();
        inTurn = false;
        if (how != Added::there) for (auto id : added) arriving[id] = 0.0f;
        if (how == Added::grow) { come.jump (0.0f); come.to (1.0f, { 160 }); }
    }
    seen = std::move (now);
    seenClip = clip->id;
    const auto area = noteArea();
    if (high < 0 || isMouseButtonDown() || area.isEmpty()) return;

    // Across: the starts, a little in from the edges.
    const double shown = (double) area.getWidth() / timeline.pixelsPerTick, margin = shown * 0.05;
    const double a = (double) (base() + lo), b = (double) (base() + hi);
    double s = timeline.startTick;
    if (a < s || b > s + shown)
        s = (b - a + 2 * margin >= shown || a < s) ? a - margin : b + margin - shown;
    timeline.startTick = std::max (0.0, s);

    // Up and down: their rows, two rows in from the edges.
    const float rows = (float) area.getHeight() / rowHeight;
    float top = scrollPitch;
    if ((float) high > top || (float) low < top - rows + 1)
        top = ((float) (high - low) + 5 >= rows || (float) high > top) ? (float) high + 2 : (float) low - 2 + rows - 1;
    scrollPitch = kf::limit (rows, 127.0f, top);
}

void PianoRoll::resized()
{
    if (shownClip != c.selectedClip) showClip();
    lanes.gutter = keyboardWidth();
    uikf::place (lanes, uikf::area (*this).removeFromBottom (ccHeight()));
}

void PianoRoll::changeListenerCallback (kf::ChangeBroadcaster*)
{
    const bool another = shownClip != c.selectedClip;
    if (another) showClip();
    else followChanges();
    predict();
    followArticulations (another);
    lanes.follow();
    uikf::place (lanes, uikf::area (*this).removeFromBottom (ccHeight()));
    lanes.repaint();
    repaint();
}

void PianoRoll::timerCallback()
{
    if (c.engine.isPlaying()) repaint (noteArea().toFloat());
}

//==============================================================================
float PianoRoll::arrived (Id id) const
{
    if (! come.isMoving()) return 1.0f;
    const auto it = arriving.find (id);
    if (it == arriving.end()) return 1.0f;
    // One after another: each has 0.4 of the whole to itself, from where it begins.
    return inTurn ? kf::limit (0.0f, 1.0f, (come.now() - it->second) / 0.4f) : come.now();
}

kf::draw::Rect PianoRoll::arrivedIn (kf::draw::Rect r, float t) const
{
    const float h = r.getHeight() * (0.4f + 0.6f * t);
    return { r.getX(), r.getCentreY() - h * 0.5f, kf::largest (3.0f, r.getWidth() * (0.5f + 0.5f * t)), h };
}

// Coloured by its track, its velocity or its pitch (View > Note Colours, 0157).
kf::draw::Colour PianoRoll::noteFill (const Note& n, kf::draw::Colour trackCol) const
{
    const auto col = c.noteColours == Controller::NoteColours::Velocity ? theme::velocityColour (n.velocity)
                   : c.noteColours == Controller::NoteColours::Pitch ? theme::pitchColour (n.pitch) : trackCol;
    const float shade = 0.55f + 0.45f * (float) n.velocity / 127.0f;
    return c.noteColours == Controller::NoteColours::Track ? theme::noteBody (col, shade) : theme::underWords (col, 0.85f, theme::marks());
}

void PianoRoll::paint (kf::draw::Canvas& canvas)
{
    Pen pen (canvas);
    draw (pen);
}

void PianoRoll::draw (Pen& g)
{
    g.fillAll (theme::roll);
    const Track* owner = nullptr;
    const auto* clip = c.project.clip (c.selectedClip, &owner);
    // The clip's own track, not the one chosen since (the UAT's bass notes wore Chords' colour).
    const auto* track = owner != nullptr ? owner : const_cast<Controller&> (c).focus();
    drawRows (g, track);
    drawGrid (g);
    if (clip && clip->isMidi()) drawClip (g, *clip, track);
    else
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font());
        g.drawFittedText (clip ? "This is an audio clip. Choose a MIDI clip to edit its notes."
                               : "Choose a MIDI clip, or double-click an empty lane to make one.",
                          noteArea().reduced (20), kf::draw::centred, 3);
    }
    drawKeys (g, track);

    // The playhead.
    if (c.engine.isPlaying() && clip)
    {
        const float x = lastPlayheadX = playheadX();
        if (x >= (float) noteArea().getX())
        {
            g.setColour (theme::playhead);
            g.fillRect (x - 0.5f, 0.0f, 2.0f, (float) getHeight());
        }
    }
    if (hasKeyboardFocus())
    {
        // theme::drawFocusRing's, onto the pen.
        g.setColour (theme::focusRing);
        const auto w = (float) theme::focusRingWidth;
        g.drawRoundedRectangle (uikf::area (*this).toFloat().reduced (w * 0.5f), 2.0f, w);
    }
}

// Rows: the scale's notes shaded, its root more; otherwise the keyboard's colours.
void PianoRoll::drawRows (Pen& g, const Track* track)
{
    const auto area = noteArea();
    const auto& scale = c.project.scale;
    for (int p = 0; p < 128; ++p)
    {
        const float y = yOf (p);
        if (y > (float) area.getBottom() || y + rowHeight < (float) area.getY()) continue;
        kf::draw::Colour row = isBlack (p) ? theme::rowBlack : theme::rowWhite;
        if (scale.highlight)
        {
            if (harmony::isRoot (scale, p)) row = theme::rowRoot;
            else if (harmony::inScale (scale, p)) row = theme::rowInScale;
            else row = theme::rowBlack;
        }
        g.setColour (row);
        g.fillRect ((float) area.getX(), y, (float) area.getWidth(), rowHeight);
        if (p % 12 == 0)
        {
            g.setColour (theme::rule);
            g.fillRect ((float) area.getX(), y + rowHeight - 1, (float) area.getWidth(), 1.0f);
        }
    }

    // Outside what the track's instrument can play (decision 0157): dimmed.
    const auto range = track ? notetools::rangeOf (*track) : notetools::PlayRange {};
    if (range.known())
    {
        g.setColour (theme::veil());
        const float top = kf::largest ((float) area.getY(), yOf (range.high)), bottom = kf::smallest ((float) area.getBottom(), yOf (range.low) + rowHeight);
        if (top > (float) area.getY()) g.fillRect ((float) area.getX(), (float) area.getY(), (float) area.getWidth(), top - (float) area.getY());
        if (bottom < (float) area.getBottom()) g.fillRect ((float) area.getX(), bottom, (float) area.getWidth(), (float) area.getBottom() - bottom);
    }
}

// Grid: bars, beats, grid steps; all counted from each bar line.
void PianoRoll::drawGrid (Pen& g)
{
    const auto area = noteArea();
    const auto& tempo = c.project.tempo;
    const Tick from = base() + relAt ((float) area.getX()), to = base() + relAt ((float) area.getRight());
    for (int bar = std::max (0, tempo.barAt (std::max<Tick> (0, from))); tempo.barStart (bar) <= to; ++bar)
    {
        const auto& m = tempo.meterAtBar (bar);
        const Tick start = tempo.barStart (bar);
        Tick step = c.grid;
        while ((float) (step * timeline.pixelsPerTick) < 6.0f) step *= 2;
        for (Tick t = start; t < start + m.barTicks(); t += step)
        {
            const bool beat = (t - start) % m.beatTicks() == 0;
            g.setColour (t == start ? theme::edge.withAlpha (0.6f) : beat ? theme::rule : theme::lane);
            g.fillRect ((float) keyboardWidth() + timeline.x (t), (float) area.getY(), 1.0f, (float) area.getHeight());
        }
        g.setColour (theme::text);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (kf::String (bar + 1), (int) ((float) keyboardWidth() + timeline.x (start)) + 3, 0, 40, rulerHeight(), kf::draw::centredLeft, false);
    }
    g.setColour (theme::ground);
    g.fillRect (0, 0, keyboardWidth(), rulerHeight());
}

// A MIDI clip: its notes, what's under the mouse, and the lanes below them.
void PianoRoll::drawClip (Pen& g, const Clip& clip, const Track* track)
{
    const auto area = noteArea();
    const auto trackCol = track ? theme::trackColour (track->colour) : theme::control;
    // Outside the clip, faint.
    g.setColour (theme::veil());
    g.fillRect (kf::draw::Rect ((float) area.getX(), (float) area.getY(), kf::largest (0.0f, xOf (clip.offset) - (float) area.getX()), (float) area.getHeight()));
    g.fillRect (kf::draw::Rect (xOf (clip.offset + clip.length), (float) area.getY(), (float) area.getRight(), (float) area.getHeight()));

    g.saveState();
    g.reduceClipRegion (area);
    // What each note is in its chord, when shown (0157): again only when the song or the clip changed.
    if (c.showChordTones)
    {
        const auto stamp = ((std::uint64_t) c.changeCount << 32) ^ ((std::uint64_t) c.project.nextId << 8) ^ (std::uint64_t) clip.id;
        if (stamp != tonesFor) { tones = notetools::chordTones (c.project, clip.id); tonesFor = stamp; }
    }
    else tonesFor = 0;
    for (auto& n : clip.midi.notes) drawNote (g, clip, n, trackCol);
    drawIdea (g, trackCol);
    drawLeaving (g, trackCol);
    if (clip.loopLength > 0) drawRepeats (g, clip, trackCol);
    drawOnTheWay (g, clip);
    g.restoreState();
    paintRuns (g);
    paintTool (g);
    g.saveState();
    g.reduceClipRegion (area);
    if (preview.showArea)
    {
        auto r = kf::draw::Rect::leftTopRightBottom (xOf (preview.areaFrom), yOf (preview.areaHi), xOf (preview.areaTo), yOf (preview.areaLo) + rowHeight);
        g.setColour ((preview.action == roll::Action::RemoveNotes ? theme::warn : theme::accent).withAlpha (0.15f));
        g.fillRect (r);
        g.setColour (preview.action == roll::Action::RemoveNotes ? theme::warn : theme::accent);
        g.drawRect (r, 1.0f);
    }
    g.restoreState();

    // The lane under the notes.
    auto va = velocityArea();
    g.setColour (theme::sunken);
    g.fillRect (va);
    g.setColour (theme::rule);
    g.fillRect (va.getX(), va.getY(), va.getWidth(), 1);
    if (laneKind >= 200) drawExpressionLane (g, clip, trackCol);
    else if (laneKind >= 0) drawControllerLane (g, clip, trackCol);
    else drawNoteValueLane (g, clip, trackCol);
    if (articulationHeight() > 0 && track) drawArticulationLane (g, clip, *track);
}

// How lit a note is as it plays, in the clip's pass that begins at `pass`: what's played of
// it, as playback::compile has it.
float PianoRoll::litNow (const Clip& clip, const Note& n, Tick pass) const
{
    if (! playing.any() || n.muted || clip.muted || (clip.loopLength > 0 && n.start >= clip.loopLength)) return 0.0f;
    const Tick from = base() + pass + n.start;
    if (from < clip.start || from >= clip.end()) return 0.0f;
    const Tick to = std::min (from + n.length, clip.end());
    return playing.lit (from, clip.loopLength > 0 ? std::min (to, base() + pass + clip.loopLength) : to);
}

// One note, as it is or as the drag would leave it.
void PianoRoll::drawNote (Pen& g, const Clip& clip, const Note& n, kf::draw::Colour trackCol)
{
    Note shown = n;
    bool moving = false;
    if (preview.notes.count (n.id))
    {
        if (preview.action == roll::Action::MoveNotes) { shown.start += preview.dt; shown.pitch = kf::limit (0, 127, shown.pitch + preview.dPitch); moving = true; }
        if (preview.action == roll::Action::ResizeNotes) { shown.start += preview.dStart; shown.length += preview.dEnd - preview.dStart; }
    }
    const bool chosen = c.selectedNotes.count (n.id) > 0 || (gesture && gesture->selection().count (n.id) && preview.action != roll::Action::Select);
    const bool doomed = preview.action == roll::Action::RemoveNotes && preview.notes.count (n.id);
    auto r = kf::draw::Rect (xOf (shown.start), yOf (shown.pitch) + 1.0f, kf::largest (3.0f, xOf (shown.end()) - xOf (shown.start) - 1.0f), rowHeight - 2.0f);
    // Only what can be seen (0196): a clip of 100,000 notes drew every one, a
    // frame a second. Two points spare for the outline's half outside the note.
    if (! r.expanded (2.0f).intersects (noteArea().toFloat())) return;
    // A muted note (decision 0092) is hollow: its outline only.
    const bool hollow = shown.muted && ! chosen && ! doomed;
    // On its way in: its shape alone, growing into its place.
    if (const float here = arrived (n.id); here < 1.0f)
    {
        if (here <= 0.0f) return;
        g.setColour ((hollow ? trackCol : chosen ? theme::accent : noteFill (shown, trackCol)).withAlpha (here));
        if (hollow) g.drawRoundedRectangle (arrivedIn (r, here), 2.0f, 1.5f);
        else
        {
            const auto in = arrivedIn (r, here);
            g.fillRoundedRectangle (in, 2.0f);
            if (in.getWidth() > 3.0f && in.getHeight() > 4.0f) g.drawPicture (theme::noteShade(), in.reduced (1.0f), here);
        }
        return;
    }
    const float lit = moving || doomed ? 0.0f : litNow (clip, n, 0);
    if (lit > 0.0f)
    {
        g.setColour (kf::draw::Colour (0xffffffff).withAlpha (0.28f * lit));   // a little light round it
        g.fillRoundedRectangle (r.expanded (1.5f), 3.0f);
    }
    g.setColour (hollow ? theme::roll : doomed ? theme::warn.withAlpha (0.5f) : theme::lit (chosen ? theme::accent : noteFill (shown, trackCol), lit));
    g.fillRoundedRectangle (r, 2.0f);
    if (! hollow && ! doomed && r.getWidth() > 3.0f && r.getHeight() > 4.0f) g.drawPicture (theme::noteShade(), r.reduced (1.0f));
    g.setColour (hollow ? trackCol : theme::ink);
    g.drawRoundedRectangle (r, 2.0f, hollow ? 1.5f : 1.0f);
    if (chosen && r.getWidth() > 4)
    {
        // Chosen is shown by shape as well: a bar along the note's foot.
        g.fillRect (r.getX() + 2, r.getBottom() - 2.5f, r.getWidth() - 4, 1.5f);
    }
    // Its chord tone, a badge at its end: the chord's own tones bright, extensions quieter.
    float badgeWidth = 0;
    if (const auto tone = tones.find (n.id); c.showChordTones && tone != tones.end() && r.getWidth() > 14 && rowHeight >= 9)
    {
        g.setFont (theme::font (kf::smallest (10.0f, rowHeight - 2)));
        const auto label = kf::String (tone->second);
        badgeWidth = kf::smallest (r.getWidth() - 2, (float) kf::draw::textWidthInt (label, g.getCurrentFont()) + 6.0f);
        auto badge = kf::draw::Rect (r.getRight() - badgeWidth - 1, r.getY() + 1, badgeWidth, r.getHeight() - 2);
        g.setColour (theme::ground);   // words are 7:1 on the ground in every theme
        g.fillRoundedRectangle (badge, 2.0f);
        const bool extension = label.containsAnyOf ("19") || label.startsWith ("#1") || label == "6";
        g.setColour (extension ? theme::textSecondary : theme::text);
        g.drawText (label, badge.toNearestInt(), kf::draw::centred, false);
    }
    if (rowHeight >= 11 && r.getWidth() - badgeWidth > 26)
    {
        g.setFont (theme::font (kf::smallest (11.0f, rowHeight - 2)));
        const auto name = kf::String (harmony::noteName (c.project.scale, shown.pitch));
        const auto room = r.withTrimmedRight (badgeWidth);
        const bool plain = ! hollow && ! chosen && ! doomed;
        if (plain && lit > 0.0f && theme::whiteMarks())
        {
            // White on a note that's lighter as it plays: as it was, under its name.
            g.setColour (noteFill (shown, trackCol));
            g.fillRoundedRectangle (room.withWidth (kf::smallest (room.getWidth(), (float) kf::draw::textWidthInt (name, g.getCurrentFont()) + 6.0f)).reduced (0.5f, 1.0f), 2.0f);
        }
        g.setColour (hollow ? theme::text : plain ? theme::marks() : theme::ink);
        g.drawText (name, room.reduced (3, 0).toNearestInt(), kf::draw::centredLeft, false);
    }
}

// Those just taken away, fading where they were.
void PianoRoll::drawLeaving (Pen& g, kf::draw::Colour trackCol)
{
    if (go.isMoving())
        for (auto& n : leaving)
        {
            const auto r = kf::draw::Rect (xOf (n.start), yOf (n.pitch) + 1.0f, kf::largest (3.0f, xOf (n.end()) - xOf (n.start) - 1.0f), rowHeight - 2.0f);
            if (! r.intersects (noteArea().toFloat())) continue;
            const float left = 1.0f - go.now();
            g.setColour (noteFill (n, trackCol).withAlpha (left * (n.muted ? 0.4f : 1.0f)));
            g.fillRoundedRectangle (arrivedIn (r, left).withX (r.getX()), 2.0f);
        }
}

// A looped clip's repeats, faint: what plays again (Loop Its Content).
void PianoRoll::drawRepeats (Pen& g, const Clip& clip, kf::draw::Colour trackCol)
{
    const auto area = noteArea();
    const auto& notes = clip.midi.notes;
    g.setColour (trackCol.withAlpha (0.3f));
    for (Tick pass = clip.loopLength; pass < clip.offset + clip.length; pass += clip.loopLength)
        for (auto& n : notes)
        {
            if (n.start >= clip.loopLength) continue;
            const Tick a = pass + n.start;
            if (a >= clip.offset + clip.length) continue;
            const Tick b = std::min ({ a + n.length, pass + clip.loopLength, clip.offset + clip.length });
            if (xOf (a) > (float) area.getRight() + 2.0f || xOf (a) + kf::largest (3.0f, xOf (b) - xOf (a) - 1.0f) < (float) area.getX() - 2.0f) continue;
            const auto r = kf::draw::Rect (xOf (a), yOf (n.pitch) + 1.0f, kf::largest (3.0f, xOf (b) - xOf (a) - 1.0f), rowHeight - 2.0f);
            if (const float lit = litNow (clip, n, pass); lit > 0.0f)
            {
                g.setColour (theme::lit (trackCol, lit).withAlpha (0.3f + 0.5f * lit));
                g.fillRoundedRectangle (r, 2.0f);
                g.setColour (trackCol.withAlpha (0.3f));
                continue;
            }
            g.fillRoundedRectangle (r, 2.0f);
        }
    g.setColour (theme::edge);
    for (Tick pass = clip.loopLength; pass < clip.offset + clip.length; pass += clip.loopLength)
        g.fillRect (xOf (pass) - 0.5f, (float) area.getY(), 1.0f, (float) area.getHeight());
}

// Notes under the mouse: copies being dragged, and one being added.
void PianoRoll::drawOnTheWay (Pen& g, const Clip& clip)
{
    const auto& notes = clip.midi.notes;
    // Copies being dragged: drawn where they'll land.
    if (preview.action == roll::Action::CopyNotes)
        for (auto& n : notes)
            if (preview.notes.count (n.id))
            {
                auto r = kf::draw::Rect (xOf (n.start + preview.dt), yOf (n.pitch + preview.dPitch) + 1.0f, kf::largest (3.0f, xOf (n.end()) - xOf (n.start) - 1.0f), rowHeight - 2.0f);
                g.setColour (theme::accent.withAlpha (0.6f));
                g.fillRoundedRectangle (r, 2.0f);
            }
    if (preview.action == roll::Action::AddNote && gesture)
    {
        auto& n = preview.added;
        const float here = come.isMoving() ? come.now() : 1.0f;
        g.setColour (theme::accent.withAlpha (here));
        g.fillRoundedRectangle (arrivedIn (kf::draw::Rect (xOf (n.start), yOf (n.pitch) + 1.0f, kf::largest (3.0f, xOf (n.end()) - xOf (n.start) - 1.0f), rowHeight - 2.0f), here), 2.0f);
    }
}

//==============================================================================
// Predictive MIDI (0224).
void PianoRoll::predict()
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (clip == nullptr || entering != clip->id) entering = 0;
    if (! c.predictiveMidi || entering == 0 || ! clip->isMidi() || c.engine.isRecording())
    {
        if (! idea.empty()) repaint();
        idea.clear();
        ideaFor.clear();
        return;
    }
    if (ideaFor == clip->midi.notes && ! idea.empty()) return;
    const auto was = idea;
    ideaFor = clip->midi.notes;
    idea = predict::rest (c.project, clip->id, ideaNumber);
    if (idea == was || idea.empty()) return;
    ideaComes.jump (0.0f);
    ideaComes.to (1.0f, { 220 });
    static bool said = false;
    if (! std::exchange (said, true))
        c.say ("The darker notes are how it might go on. Tab keeps them; " + kf::String (platform::with (platform::words().option, "Tab"))
               + (platform::windows ? " (or Shift+Tab)" : "") + " has another idea; Escape lets them go.");
}

void PianoRoll::anotherIdea()
{
    const auto was = idea;
    for (int i = 0; i < 12; ++i)
    {
        ideaNumber = ideaNumber % ideas::maxSeed + 1;
        idea = predict::rest (c.project, c.selectedClip, ideaNumber);
        if (! (idea == was)) break;
    }
    ideaComes.jump (0.0f);
    ideaComes.to (1.0f, { 220 });
    repaint();
}

bool PianoRoll::ideaKey (const kf::ui::Key& k)
{
    using K = kf::ui::Key;
    if (idea.empty() || gesture || toolDrag) return false;
    const auto mods = k.modifiers();
    if (k.code() == K::escape)
    {
        entering = 0;
        predict();
        return true;
    }
    if (k.code() != K::tab || mods.isCommandDown() || mods.isCtrlDown()) return false;
    if (mods.isAltDown() || mods.isShiftDown()) { anotherIdea(); return true; }
    const auto kept = std::exchange (idea, {});
    nextAdded = Added::there;   // they're where they were drawn
    c.keepIdea (kept);
    return true;
}

// Darker than the notes that are in the clip, with the track's colour round them.
void PianoRoll::drawIdea (Pen& g, kf::draw::Colour trackCol)
{
    if (idea.empty()) return;
    const float here = ideaComes.now();
    for (auto& n : idea)
    {
        const auto r = kf::draw::Rect (xOf (n.start), yOf (n.pitch) + 1.0f, kf::largest (3.0f, xOf (n.end()) - xOf (n.start) - 1.0f), rowHeight - 2.0f);
        if (! r.expanded (2.0f).intersects (noteArea().toFloat())) continue;
        const auto fill = noteFill (n, trackCol);
        const auto in = arrivedIn (r, here);
        g.setColour (fill.interpolatedWith (theme::ink, 0.6f).withAlpha (here));
        g.fillRoundedRectangle (in, 2.0f);
        g.setColour (fill.withAlpha (0.8f * here));
        g.drawRoundedRectangle (in.reduced (0.5f), 2.0f, 1.0f);
    }
}

// Each note's own expression: a line from its start to its end (decision 0042).
void PianoRoll::drawExpressionLane (Pen& g, const Clip& clip, kf::draw::Colour trackCol)
{
    const auto va = velocityArea();
    const auto& notes = clip.midi.notes;
    for (auto& n : notes)
    {
        if (n.expression.empty() && c.selectedNotes.count (n.id) == 0) continue;
        kf::draw::Path line;
        const int steps = kf::largest (2, (int) ((xOf (n.end()) - xOf (n.start)) / 3.0f));
        for (int k = 0; k <= steps; ++k)
        {
            const Tick at = n.length * k / steps;
            const auto e = mpe::expressionAt (n, at);
            const double v = laneKind == 200 ? 0.5 + e.bend / 24.0 : laneKind == 201 ? e.pressure : e.timbre;
            const float x = xOf (n.start + at);
            const float y = (float) va.getBottom() - 3 - (float) (va.getHeight() - 6) * (float) kf::limit (0.0, 1.0, v);
            if (k == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        }
        g.setColour (c.selectedNotes.count (n.id) ? theme::accent : trackCol);
        g.strokePath (line, kf::draw::Stroke (1.5f));
    }
    if (laneKind == 200)
    {
        g.setColour (theme::rule);
        g.fillRect (va.getX(), va.getCentreY(), va.getWidth(), 1);
    }
}

// A controller: a held line between its values.
void PianoRoll::drawControllerLane (Pen& g, const Clip& clip, kf::draw::Colour trackCol)
{
    const auto va = velocityArea();
    const auto type = laneKind == 128 ? EventType::PitchBend : laneKind == 129 ? EventType::ChannelPressure : EventType::Controller;
    const double full = laneKind == 128 ? 16383.0 : 127.0;
    kf::draw::Path line;
    bool started = false;
    float lastY = 0;
    for (auto& ev : clip.midi.events)
    {
        if (ev.type != type || (type == EventType::Controller && ev.number != laneKind)) continue;
        const float x = xOf (ev.tick);
        const float y = (float) va.getBottom() - 3 - (float) (va.getHeight() - 6) * (float) (ev.value / full);
        if (! started) { line.startNewSubPath ((float) va.getX(), y); started = true; }
        else line.lineTo (x, lastY);
        line.lineTo (x, y);
        lastY = y;
        g.setColour (trackCol);
        g.fillEllipse (x - 2.5f, y - 2.5f, 5.0f, 5.0f);
    }
    if (started) line.lineTo ((float) va.getRight(), lastY);
    g.setColour (trackCol);
    g.strokePath (line, kf::draw::Stroke (1.5f));
    if (laneKind == 128)
    {
        g.setColour (theme::rule);
        g.fillRect (va.getX(), va.getCentreY(), va.getWidth(), 1);
    }
}

// Each note's velocity, chance, velocity range or timing range, as a bar.
void PianoRoll::drawNoteValueLane (Pen& g, const Clip& clip, kf::draw::Colour trackCol)
{
    const auto va = velocityArea();
    const auto& notes = clip.midi.notes;
    const auto kind = noteKind();
    const float top = (float) noteopt::highest (kind);
    // A signed value (a note's delay) is drawn up or down from the middle.
    const bool fromMiddle = noteopt::signedValue (kind);
    if (fromMiddle)
    {
        g.setColour (theme::rule);
        g.fillRect ((float) va.getX(), (float) va.getCentreY(), (float) va.getWidth(), 1.0f);
    }
    g.setFont (theme::font (theme::smallPoints));
    float lastLabel = -1.0e9f;
    for (auto& n : notes)
    {
        const float x = xOf (n.start);
        if (x < (float) va.getX() || x > (float) va.getRight()) continue;
        const double v = noteopt::get (n, kind);
        const bool chosen = c.selectedNotes.count (n.id) > 0;
        g.setColour (chosen ? theme::accent : trackCol);
        if (fromMiddle)
        {
            const float mid = (float) va.getCentreY();
            const float y = mid - (float) (va.getHeight() / 2 - 4) * (float) v / top;
            g.fillRect (x, kf::smallest (y, mid), 3.0f, std::abs (mid - y));
            g.fillEllipse (x - 2.0f, y - 3.5f, 7.0f, 7.0f);
        }
        else
        {
            const float h = (float) (va.getHeight() - 6) * (float) v / top;
            g.fillRect (x, (float) va.getBottom() - h - 2, 3.0f, h);
            g.fillEllipse (x - 2.0f, (float) va.getBottom() - h - 5, 7.0f, 7.0f);
        }
        // Its value, where there's room and it's not a plain note's.
        if (kind != noteopt::Kind::Velocity && noteopt::notPlain (kind, v) && x - lastLabel > (float) theme::px (40))
        {
            g.setColour (theme::text);
            g.drawText (noteopt::format (kind, v), kf::draw::Rect (x + 6.0f, (float) va.getY() + 3.0f, (float) theme::px (40), 14.0f).toNearestInt(),
                        kf::draw::topLeft, false);
            lastLabel = x;
        }
    }
}

// Each note's articulation, under it.
void PianoRoll::drawArticulationLane (Pen& g, const Clip& clip, const Track& track)
{
    const auto& notes = clip.midi.notes;
    auto aa = articulationArea();
    g.setColour (theme::ground);
    g.fillRect (aa);
    const auto* map = c.project.articulationMap (track.articulationMap);
    g.setFont (theme::font (theme::smallPoints));
    // Each its note's length; one that's come or going, opening from its middle (0207).
    const auto drawOwn = [&] (Tick start, Tick end, const Articulation& art, float there)
    {
        auto r = kf::draw::Rect (xOf (start), (float) aa.getY() + 2, kf::largest (16.0f, xOf (end) - xOf (start) - 1), (float) aa.getHeight() - 4);
        if (there < 1.0f) r = r.withSizeKeepingCentre (r.getWidth(), r.getHeight() * there);
        g.setColour (articulationFill (art));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (there < 1.0f ? theme::text.withAlpha (there) : theme::Colour (theme::text));
        g.drawFittedText (kf::String (art.name), r.toNearestInt().reduced (3, 0), kf::draw::centredLeft, 1, 0.6f);
    };
    if (map)
        for (auto& [id, was] : articulationsCome.going())
            if (was.second < (int) map->articulations.size()) drawOwn (was.first.start, was.first.end(), map->articulations[(size_t) was.second], articulationsCome.there (id));
    // Picked by length (0179): outlined, so a note's own (filled) stands out.
    const auto picked = bylength::picks (c.project, track, clip);
    for (auto& n : notes)
    {
        int index = n.articulation;
        const bool byLengthPick = index < 0;
        if (byLengthPick) if (auto it = picked.find (n.id); it != picked.end()) index = it->second;
        if (index < 0 || ! map || index >= (int) map->articulations.size()) continue;
        const auto& art = map->articulations[(size_t) index];
        if (! byLengthPick) { drawOwn (n.start, n.end(), art, articulationsCome.come (n.id)); continue; }
        auto r = kf::draw::Rect (xOf (n.start), (float) aa.getY() + 2, kf::largest (16.0f, xOf (n.end()) - xOf (n.start) - 1), (float) aa.getHeight() - 4);
        g.setColour (articulationFill (art));
        g.drawRoundedRectangle (r.reduced (0.5f), 3.0f, 1.5f);
        g.setColour (theme::textSecondary);
        g.drawFittedText (kf::String (art.name), r.toNearestInt().reduced (3, 0), kf::draw::centredLeft, 1, 0.6f);
    }
}

// The keyboard.
void PianoRoll::drawKeys (Pen& g, const Track* track)
{
    const auto area = noteArea();
    const auto& scale = c.project.scale;
    const auto range = track ? notetools::rangeOf (*track) : notetools::PlayRange {};
    auto kb = kf::draw::IntRect (0, rulerHeight(), keyboardWidth(), area.getHeight());
    g.saveState();
    g.reduceClipRegion (kb);
    for (int p = 0; p < 128; ++p)
    {
        const float y = yOf (p);
        if (y > (float) kb.getBottom() || y + rowHeight < (float) kb.getY()) continue;
        const bool black = isBlack (p);
        g.setColour (black ? theme::ink : theme::controlHover);
        g.fillRect (0.0f, y, (float) keyboardWidth() - (black ? 18.0f : 0.0f), rowHeight - 0.5f);
        if (! range.contains (p))
        {
            // A key the instrument can't play, dimmed (0157).
            g.setColour (theme::veil());
            g.fillRect (0.0f, y, (float) keyboardWidth(), rowHeight - 0.5f);
        }
        if (p % 12 == 0 || (rowHeight >= 14 && ! black))
        {
            g.setColour (black ? theme::text : theme::ink);
            g.setFont (theme::font (kf::smallest (11.0f, rowHeight)));
            g.drawText (kf::String (harmony::noteName (scale, p)), kf::draw::Rect (2.0f, y, (float) keyboardWidth() - 6, rowHeight).toNearestInt(), kf::draw::centredRight, false);
        }
    }
    g.restoreState();
    g.setColour (theme::ground);
    g.fillRect (0, lanesTop() - velocityHeight() - articulationHeight(), keyboardWidth(), velocityHeight() + articulationHeight());
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawFittedText (laneName() + ui::u8 (" \xe2\x96\xbe"), kf::draw::IntRect (0, lanesTop() - velocityHeight(), keyboardWidth(), velocityHeight()).reduced (4), kf::draw::topLeft, 3);
    if (articulationHeight() > 0)
        g.drawText ("Artic.", kf::draw::IntRect (0, lanesTop() - velocityHeight() - articulationHeight(), keyboardWidth(), articulationHeight()).reduced (4, 0), kf::draw::centredLeft, false);
}

//==============================================================================
roll::Pointer PianoRoll::pointerFor (const uikf::Event& e) const
{
    roll::Pointer p;
    p.tick = relAt ((float) e.x);
    p.pitch = pitchAt ((float) e.y);
    p.right = e.mods.isPopupMenu();
    // The Range tool's drag chooses an area, as Shift-drag does (decision 0092).
    p.shift = e.mods.isShiftDown() || (c.rollTool.tool == tools::Tool::Range && ! e.mods.isPopupMenu());
    p.option = e.mods.isAltDown();
    p.command = e.mods.isCommandDown();
    return p;
}

roll::Settings PianoRoll::settings() const
{
    roll::Settings s;
    s.edgeTicks = timeline.ticksFor ((float) theme::px (6));
    // As long as the last note added, clicked or stretched; the grid until there's one.
    s.defaultLength = lastLength > 0 ? lastLength : c.grid;
    s.minLength = c.snap ? c.grid : 1;
    const Tick b = base();
    if (c.snap)
    {
        s.snap = [this, b] (Tick t) { return c.snapTick (t + b) - b; };
        s.snapDown = [this, b] (Tick t) { return c.snapDown (t + b) - b; };
    }
    return s;
}

void PianoRoll::mouseDown (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    grabKeyboardFocus();
    toolDrag.reset();
    // Control-right-click: the toolbox (decision 0092). Control-click alone stays the Mac's right-click.
    if (e.mods.isCtrlDown() && e.mods.isRightButtonDown()) { showToolBox (e.getScreenPosition()); return; }
    auto* clip = c.clip();
    if (! clip || ! clip->isMidi()) return;
    downAt = e.getPosition();
    pastThreshold = false;

    if (e.y < rulerHeight()) { c.locate (c.snapTick (base() + relAt ((float) e.x))); return; }
    if (e.x < keyboardWidth() && e.y >= lanesTop() - velocityHeight() && e.y < lanesTop()) { laneMenu(); return; }
    if (e.x < keyboardWidth())
    {
        c.engine.audition (c.focusTrack, pitchAt ((float) e.y), 100, 0.4);
        return;
    }
    if (velocityArea().contains (e.getPosition()))
    {
        velocityDrag = true;
        velocityBefore = c.project;
        lastLaneTick = -1;
        if (laneKind >= 0) drawLaneValue (e); else setVelocityAt (e);
        return;
    }
    if (articulationArea().contains (e.getPosition()))
    {
        const Tick at = relAt ((float) e.x);
        for (auto& n : clip->midi.notes)
            if (at >= n.start && at < std::max (n.end(), n.start + timeline.ticksFor (16.0f))) { articulationMenu (n); return; }
        return;
    }

    // A tool takes the left click (PianoRollTools.cpp); Select leaves it to the rules (0009).
    if (! e.mods.isPopupMenu() && toolDown (e)) return;

    notesCopy = clip->midi.notes;
    gesture = std::make_unique<roll::Gesture> (notesCopy, c.selectedNotes, settings(), noteAnchor);
    preview = gesture->press (pointerFor (e));
    if (preview.action == roll::Action::AddNote) { arriving.clear(); inTurn = false; come.jump (0.0f); come.to (1.0f, { 160 }); }
    if (preview.audition && preview.auditionPitch >= 0) c.engine.audition (c.focusTrack, preview.auditionPitch, 100, 0.25);
    if (preview.selectionChanged) { c.selectedNotes = preview.selection; c.viewChanged(); }
    repaint();
}

void PianoRoll::mouseDrag (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (toolDrag) { toolDragTo (e); return; }
    if (velocityDrag) { if (laneKind >= 0) drawLaneValue (e); else setVelocityAt (e); return; }
    if (e.y < rulerHeight() && ! gesture) { c.locate (c.snapTick (base() + relAt ((float) e.x))); return; }
    if (! gesture) return;
    if (! pastThreshold && e.getPosition().getDistanceFrom (downAt) < 3) return;
    pastThreshold = true;
    const int before = preview.dPitch;
    preview = gesture->drag (pointerFor (e));
    // Hearing the pitch while dragging a note up and down.
    if (preview.action == roll::Action::MoveNotes && preview.dPitch != before && ! preview.notes.empty())
        for (auto& n : notesCopy)
            if (preview.notes.count (n.id)) { c.engine.audition (c.focusTrack, n.pitch + preview.dPitch, 90, 0.15); break; }
    // The view scrolls when dragging past its edge.
    const auto area = noteArea();
    if (e.y < area.getY()) scrollPitch = kf::smallest (127.0f, scrollPitch + 1);
    if (e.y > area.getBottom()) scrollPitch = kf::largest ((float) area.getHeight() / rowHeight, scrollPitch - 1);
    repaint();
}

void PianoRoll::mouseUp (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (toolDrag) { toolUp (e); return; }
    if (velocityDrag)
    {
        velocityDrag = false;
        if (! (velocityBefore == c.project)) c.history.push (velocityBefore, laneKind >= 0 ? "Draw " + laneName().toStdString() : laneName().toStdString());
        c.refresh();
        return;
    }
    if (! gesture) return;
    const auto out = gesture->release (pointerFor (e));
    noteAnchor = gesture->anchor();   // where the next Shift-click range starts (decision 0053)
    if (out.noteLength > 0) lastLength = out.noteLength;
    gesture.reset();
    preview = {};
    commit (out);
    repaint();
}

void PianoRoll::commit (const roll::Outcome& o)
{
    nextAdded = o.action == roll::Action::AddNote ? Added::underWay : o.action == roll::Action::CopyNotes ? Added::there : Added::grow;
    const Id clip = c.selectedClip;
    switch (o.action)
    {
        case roll::Action::AddNote:
        {
            Id made = 0;
            auto note = o.added;
            // In a looped clip, a note drawn on a repeat goes into the loop, where it plays every time.
            const auto* looped = c.project.clip (clip);
            const Tick loop = looped ? looped->loopLength : 0;
            if (loop > 0) note.start = ((note.start % loop) + loop) % loop;
            c.apply ("Add Note", [&] (Project& p) { made = edit::addNote (p, clip, note); });
            c.selectedNotes = { made };
            // A note drawn past the clip's end lengthens the clip.
            if (auto* cl = c.clip(); cl && loop == 0)
                if (note.end() > cl->offset + cl->length)
                {
                    const Tick end = c.project.tempo.barStart (c.project.tempo.barAt (base() + note.end() - 1) + 1) - cl->start;
                    cl->length = std::max (cl->length, end);
                    c.refresh();
                }
            break;
        }
        case roll::Action::RemoveNotes:
        {
            auto ids = o.notes;
            if (ids.empty()) break;
            c.apply (ids.size() == 1 ? "Remove Note" : "Remove Notes", [&] (Project& p) { edit::removeNotes (p, clip, ids); });
            for (auto id : ids) c.selectedNotes.erase (id);
            break;
        }
        case roll::Action::MoveNotes:
        {
            auto ids = o.notes;
            c.apply ("Move Notes", [&] (Project& p) { edit::moveNotes (p, clip, ids, o.dt, o.dPitch); });
            c.selectedNotes = ids;
            break;
        }
        case roll::Action::CopyNotes:
        {
            auto ids = o.notes;
            std::set<Id> made;
            c.apply ("Copy Notes", [&] (Project& p)
            {
                made = edit::duplicateNotes (p, clip, ids, o.dt);
                edit::moveNotes (p, clip, made, 0, o.dPitch);
            });
            c.selectedNotes = made;
            break;
        }
        case roll::Action::ResizeNotes:
        {
            auto ids = o.notes;
            const Tick minLen = c.snap ? c.grid : 1;
            c.apply ("Resize Notes", [&] (Project& p) { edit::resizeNotes (p, clip, ids, o.dStart, o.dEnd, minLen); });
            c.selectedNotes = ids;
            break;
        }
        case roll::Action::Select:
            c.selectedNotes = o.selection;
            break;
        case roll::Action::None:
            break;
    }
    c.viewChanged();
}

void PianoRoll::setVelocityAt (const uikf::Event& e)
{
    auto* clip = c.clip();
    if (! clip) return;
    const auto va = velocityArea();
    const auto kind = noteKind();
    const double v = noteopt::lowest (kind) + (noteopt::highest (kind) - noteopt::lowest (kind))
                   * kf::limit (0.0, 1.0, (double) (va.getBottom() - 2 - e.y) / (va.getHeight() - 6));
    // The note under the pointer, or every chosen note when the pointer is over one of them.
    const Tick at = relAt ((float) e.x);
    const Tick reach = timeline.ticksFor (4.0f);
    for (auto& n : clip->midi.notes)
        if (std::abs (n.start - at) <= reach)
        {
            if (c.selectedNotes.count (n.id))
                for (auto& m : clip->midi.notes) { if (c.selectedNotes.count (m.id)) noteopt::set (m, kind, v); }
            else noteopt::set (n, kind, v);
            break;
        }
    repaint();
}

kf::String PianoRoll::laneName() const
{
    switch (laneKind)
    {
        case -1: case -2: case -3: case -4: case -5: case -6: return noteopt::name (noteKind());
        case 1:   return "Modulation";
        case 2:   return "Breath";
        case 7:   return "Volume";
        case 11:  return "Expression";
        case 64:  return "Sustain";
        case 128: return "Pitch Bend";
        case 129: return "Pressure";
        case 200: return "Note Bend (MPE)";
        case 201: return "Note Pressure (MPE)";
        case 202: return "Note Slide (MPE)";
        default:  return "CC " + kf::String (laneKind);
    }
}

kf::draw::Colour PianoRoll::articulationFill (const Articulation& art)
{
    return art.colour ? theme::underWords (kf::draw::Colour (art.colour)) : theme::raised;
}

void PianoRoll::clearLane()
{
    if (laneKind < 0 || ! c.clip()) return;
    const int kind = laneKind;
    const Id cid = c.selectedClip;
    c.apply ("Clear Lane", [=] (Project& p)
    {
        auto* cl = p.clip (cid);
        if (! cl) return;
        if (kind >= 200)
        {
            // Only this lane's part of each point goes back to neutral; the
            // points left with nothing in them go.
            const NoteExpression neutral;
            for (auto& n : cl->midi.notes)
            {
                auto& ex = n.expression;
                for (auto& x : ex)
                {
                    if (kind == 200) x.bend = neutral.bend;
                    else if (kind == 201) x.pressure = neutral.pressure;
                    else x.timbre = neutral.timbre;
                }
                ex.erase (std::remove_if (ex.begin(), ex.end(), [&] (const NoteExpression& x)
                {
                    return x.bend == neutral.bend && x.pressure == neutral.pressure && x.timbre == neutral.timbre;
                }), ex.end());
            }
            return;
        }
        const auto type = kind == 128 ? EventType::PitchBend : kind == 129 ? EventType::ChannelPressure : EventType::Controller;
        auto& evs = cl->midi.events;
        evs.erase (std::remove_if (evs.begin(), evs.end(), [=] (const MidiEvent& e)
        {
            return e.type == type && (type != EventType::Controller || e.number == kind);
        }), evs.end());
    });
    repaint();
}

void PianoRoll::laneMenu()
{
    kf::ui::Menu m;
    if (laneKind >= 0)
    {
        m.addItem ("Clear Lane", [this] { clearLane(); });
        m.addSeparator();
    }
    // Each note's own (decision 0061), then the controllers.
    noteopt::addTo (m, laneKind < 0 ? noteKind() : (noteopt::Kind) -1, [this] (noteopt::Kind k) { laneKind = -1 - (int) k; repaint(); }, false, true);
    m.addSeparator();
    for (int k : { 1, 11, 64, 128, 129, 2, 7 })
    {
        const int saved = laneKind;
        laneKind = k;
        const auto name = laneName();
        laneKind = saved;
        m.addItem (name, true, laneKind == k, [this, k] { laneKind = k; repaint(); });
    }
    kf::ui::Menu more;
    for (int cc = 0; cc < 128; ++cc)
        if (cc != 1 && cc != 2 && cc != 7 && cc != 11 && cc != 64)
            more.addItem ("CC " + kf::String (cc), true, laneKind == cc, [this, cc] { laneKind = cc; repaint(); });
    m.addSubMenu ("Other Controllers", more);
    // Each note's own expression, for MPE tracks (decision 0042).
    m.addSeparator();
    for (int k : { 200, 201, 202 })
    {
        const int saved = laneKind;
        laneKind = k;
        const auto name = laneName();
        laneKind = saved;
        m.addItem (name, true, laneKind == k, [this, k] { laneKind = k; repaint(); });
    }
    // The track's articulation map (decision 0072): with one, the articulation lane shows above.
    m.addSeparator();
    m.addSubMenu ("Articulation Map", articulationMenu());
    uikf::show (m);
}

kf::ui::Menu PianoRoll::articulationMenu()
{
    kf::ui::Menu maps;
    const auto* t = const_cast<Controller&> (c).focus();
    const Id track = c.focusTrack;
    const bool can = t && t->holdsClips();
    maps.addItem ("None", can, t && t->articulationMap == 0, [this, track]
    {
        c.apply ("Articulation Map", [track] (Project& p) { if (auto* x = p.track (track)) x->articulationMap = 0; });
        resized();
    });
    std::vector<kf::String> inSong;
    for (auto& map : c.project.articulationMaps)
    {
        inSong.push_back (map.name);
        maps.addItem (kf::String (c.project.mapShownAs (map)), can, t && t->articulationMap == map.id, [this, track, map]
        {
            c.useArticulationMap (track, map);
            resized();
        });
    }
    // The library's: those imported from a folder under its folders, a submenu each (0185).
    struct Folder { std::map<std::string, Folder> folders; std::vector<ArticulationMap> maps; };
    Folder top;
    for (auto& map : c.articulationLibrary())
    {
        if (map.folder.empty() && kf::contains (inSong, map.name)) continue;
        auto* at = &top;
        auto parts = kf::fromTokens (map.folder, "/", "");
        kf::removeEmptyStrings (parts);
        for (auto& part : parts) at = &at->folders[part.toStdString()];
        at->maps.push_back (map);
    }
    std::function<void (kf::ui::Menu&, const Folder&)> fill = [&] (kf::ui::Menu& into, const Folder& f)
    {
        for (auto& [name, inner] : f.folders)
        {
            kf::ui::Menu sub;
            fill (sub, inner);
            into.addSubMenu (kf::String (name), sub, can);
        }
        for (auto& map : f.maps)
            into.addItem (kf::String (map.name), can, false, [this, track, map]
            {
                c.useArticulationMap (track, map);
                resized();
            });
    };
    if (! top.folders.empty() || ! top.maps.empty())
    {
        maps.addSectionHeader ("From the Library");
        fill (maps, top);
    }
    maps.addSeparator();
    maps.addItem (ui::u8 ("Articulation Manager\xe2\x80\xa6"), [this] { c.showArticulationManager(); });
    return maps;
}

void PianoRoll::drawLaneValue (const uikf::Event& e)
{
    auto* clip = c.clip();
    if (! clip) return;
    const auto va = velocityArea();
    if (laneKind >= 200)
    {
        // A note's expression, for the notes sounding there (the chosen ones, if any are).
        const Tick step = kf::largest<Tick> (PPQ / 32, c.grid / 4);
        const Tick tick = kf::largest<Tick> (0, (relAt ((float) e.x) / step) * step);
        const double v = kf::limit (0.0, 1.0, (double) (va.getBottom() - 3 - e.y) / (va.getHeight() - 6));
        const Tick from = lastLaneTick < 0 ? tick : kf::smallest (lastLaneTick, tick), to = lastLaneTick < 0 ? tick : kf::largest (lastLaneTick, tick);
        for (auto& n : clip->midi.notes)
        {
            if (tick < n.start || tick >= n.end()) continue;
            if (! c.selectedNotes.empty() && ! c.selectedNotes.count (n.id)) continue;
            auto now = mpe::expressionAt (n, tick - n.start);
            if (laneKind == 200) now.bend = (v - 0.5) * 24.0;          // a lane's height is two octaves of bend
            else if (laneKind == 201) now.pressure = v;
            else now.timbre = v;
            auto& ex = n.expression;
            ex.erase (std::remove_if (ex.begin(), ex.end(), [&] (const NoteExpression& x)
            {
                return x.tick + n.start >= from && x.tick + n.start <= to && x.tick != lastLaneTick - n.start;
            }), ex.end());
            if (! e.mods.isPopupMenu())
            {
                now.tick = tick - n.start;
                ex.push_back (now);
                std::sort (ex.begin(), ex.end(), [] (const NoteExpression& a, const NoteExpression& b) { return a.tick < b.tick; });
            }
        }
        lastLaneTick = tick;
        repaint();
        return;
    }
    const auto type = laneKind == 128 ? EventType::PitchBend : laneKind == 129 ? EventType::ChannelPressure : EventType::Controller;
    const int full = laneKind == 128 ? 16383 : 127;
    const Tick step = kf::largest<Tick> (PPQ / 32, c.grid / 4);
    const Tick tick = kf::largest<Tick> (0, (relAt ((float) e.x) / step) * step);
    const Tick from = lastLaneTick < 0 ? tick : kf::smallest (lastLaneTick, tick);
    const Tick to = lastLaneTick < 0 ? tick : kf::largest (lastLaneTick, tick);
    auto& evs = clip->midi.events;
    // What was there is replaced from the last point to this one; a right-drag only erases.
    evs.erase (std::remove_if (evs.begin(), evs.end(), [&] (const MidiEvent& ev)
    {
        return ev.type == type && (type != EventType::Controller || ev.number == laneKind) && ev.tick >= from && ev.tick <= to
            && (ev.tick != lastLaneTick || lastLaneTick == tick);   // the point just drawn stays
    }), evs.end());
    if (! e.mods.isPopupMenu())
    {
        MidiEvent ev;
        ev.tick = tick;
        ev.type = type;
        ev.number = laneKind;
        ev.channel = 0;
        ev.value = kf::limit (0, full, kf::roundToInt ((double) full * (va.getBottom() - 3 - e.y) / (va.getHeight() - 6)));
        evs.push_back (ev);
        edit::sortNotes (clip->midi);
    }
    lastLaneTick = tick;
    repaint();
}

void PianoRoll::articulationMenu (const Note& n)
{
    const auto* t = c.focus();
    const auto* map = t ? c.project.articulationMap (t->articulationMap) : nullptr;
    if (! map) return;
    std::set<Id> ids = c.selectedNotes.count (n.id) ? c.selectedNotes : std::set<Id> { n.id };
    kf::ui::Menu m;
    m.addItem ("None", true, n.articulation < 0, [this, ids] { c.apply ("Articulation", [&] (Project& p) { edit::setArticulation (p, c.selectedClip, ids, -1); }); });
    for (size_t i = 0; i < map->articulations.size(); ++i)
        m.addItem (kf::String (map->articulations[i].name), true, n.articulation == (int) i, [this, ids, i]
        {
            c.apply ("Articulation", [&] (Project& p) { edit::setArticulation (p, c.selectedClip, ids, (int) i); });
        });
    uikf::show (m);
}

void PianoRoll::mouseMove (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! noteArea().contains (e.getPosition())) { c.hover (0); setMouseCursor (kf::ui::Cursor::Kind::normal); return; }
    roll::Zone zone;
    const auto* note = roll::noteAt (clip->midi.notes, relAt ((float) e.x), pitchAt ((float) e.y), timeline.ticksFor ((float) theme::px (6)), &zone);
    // The note under the pointer, for the message line (0070).
    c.hover (note ? clip->id : 0, note ? note->id : 0);
    if (c.rollTool.tool == tools::Tool::Run)
    {
        // A run's end to drag, its line to move, or empty space to draw a new one.
        const auto part = runAt (e.getPosition()).second;
        setMouseCursor (part == RunStart || part == RunEnd ? kf::ui::Cursor (kf::ui::Cursor::Kind::crosshair)
                        : part == RunLine ? kf::ui::Cursor (kf::ui::Cursor::Kind::draggingHand) : toolicons::cursor (tools::Tool::Run));
        return;
    }
    if (c.rollTool.tool != tools::Tool::Select) { setMouseCursor (toolicons::cursor (c.rollTool.tool)); return; }
    if (chosenRunHandleAt (e.getPosition()).first != 0) { setMouseCursor (kf::ui::Cursor (kf::ui::Cursor::Kind::crosshair)); return; }   // a chosen run's end
    if (note)
        setMouseCursor (zone == roll::Zone::Body ? kf::ui::Cursor (kf::ui::Cursor::Kind::draggingHand) : kf::ui::Cursor (kf::ui::Cursor::Kind::leftRightResize));
    else setMouseCursor (kf::ui::Cursor::Kind::normal);
}

void PianoRoll::mouseExit (const kf::ui::Mouse&) { c.hover (0); }

void PianoRoll::mouseWheel (const kf::ui::Mouse& m, const kf::ui::Wheel& w)
{
    const uikf::Event e (m);
    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        timeline.zoomAround ((float) (e.x - keyboardWidth()), w.deltaY > 0 ? 1.15 : 1 / 1.15);
    else if (e.mods.isAltDown())
        rowHeight = kf::limit (6.0f, 28.0f, rowHeight + (w.deltaY > 0 ? 1.0f : -1.0f));
    else
    {
        if (std::abs (w.deltaX) > 0.0f || e.mods.isShiftDown())
            timeline.startTick = std::max (0.0, timeline.startTick - (e.mods.isShiftDown() ? w.deltaY : w.deltaX) * 40.0 / timeline.pixelsPerTick);
        if (! e.mods.isShiftDown())
            scrollPitch = kf::limit ((float) noteArea().getHeight() / rowHeight, 127.0f, scrollPitch + w.deltaY * 12.0f);
    }
    repaint();
}

void PianoRoll::mouseMagnify (const kf::ui::Mouse& m, float s)
{
    const uikf::Event e (m);
    timeline.zoomAround ((float) (e.x - keyboardWidth()), s);
    repaint();
}

bool PianoRoll::keyPressed (const kf::ui::Key& k)
{
    using K = kf::ui::Key;
    auto* clip = c.clip();
    if (! clip) return false;
    if (ideaKey (k)) return true;
    const auto ids = c.selectedNotes;
    const Id cid = c.selectedClip;
    const int code = k.code();
    const bool shift = k.modifiers().isShiftDown();
    if (code == K::deleteForward || code == K::backspace) { c.deleteSelection(); return true; }
    if (code == K::up || code == K::down)
    {
        if (ids.empty()) return false;
        const int d = (code == K::up ? 1 : -1) * (shift ? 12 : 1);
        c.apply ("Transpose", [=] (Project& p) { edit::transpose (p, cid, ids, d); });
        return true;
    }
    if (code == K::left || code == K::right)
    {
        if (ids.empty()) return false;
        const Tick d = (code == K::right ? 1 : -1) * (shift ? c.project.tempo.meterAt (c.cursor).barTicks() : c.grid);
        c.apply ("Move Notes", [=] (Project& p) { edit::moveNotes (p, cid, ids, d, 0); });
        return true;
    }
    if (code == K::escape)
    {
        if (! c.selectedNotes.empty()) { c.selectedNotes.clear(); c.viewChanged(); return true; }
        giveAwayKeyboardFocus();
        return true;
    }
    return false;
}

} // namespace kal
