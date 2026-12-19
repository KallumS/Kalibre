// The piano roll's tools (decision 0092): what a left click in the notes does
// when a tool other than Select is chosen from the toolbox (Control-right-click).
// With Select, the piano roll's own rules (decision 0009) are unchanged.
#include "Maths.h"
#include "PianoRoll.h"
#include "ToolPicker.h"
#include "OrchestraDialogs.h"
#include "Runs.h"

using namespace juce;

namespace kal
{

using tools::Tool;

void PianoRoll::showToolBox (kf::draw::IntPoint screen)
{
    toolDrag.reset();
    ToolBox::show (c, tools::Area::Roll, screen);
}

Tick PianoRoll::toolSnap (Tick rel, bool free) const
{
    if (free || ! c.snap) return rel;
    const Tick b = base();
    return c.snapTick (rel + b) - b;
}

Tick PianoRoll::toolSnapDown (Tick rel, bool free) const
{
    if (free || ! c.snap) return rel;
    const Tick b = base();
    return c.snapDown (rel + b) - b;
}

const Note* PianoRoll::noteUnder (kf::draw::IntPoint p) const
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip) return nullptr;
    return roll::noteAt (clip->midi.notes, relAt ((float) p.x), pitchAt ((float) p.y), timeline.ticksFor ((float) theme::px (6)));
}

//==============================================================================
bool PianoRoll::toolDown (const uikf::Event& e)
{
    auto* clip = c.clip();
    if (! clip || ! clip->isMidi() || ! noteArea().contains (e.getPosition())) return false;
    const auto& state = c.rollTool;
    const Id cid = clip->id;
    const auto* note = noteUnder (e.getPosition());
    const Tick rel = relAt ((float) e.x);
    const bool free = e.mods.isCommandDown();

    ToolDrag d;
    d.tool = state.tool;
    d.mode = state.mode();
    d.down = d.at = e.getPosition();
    d.downTick = toolSnap (rel, free);
    d.downPitch = pitchAt ((float) e.y);
    d.option = e.mods.isAltDown();

    switch (state.tool)
    {
        case Tool::Select:
        {
            // A chosen run's ends drag with Select too (0171, amended): its handles sit over
            // its first and last notes' edges, and win over them while the run is chosen.
            if (const auto [rid, part] = chosenRunHandleAt (e.getPosition()); rid != 0)
                if (const auto* r = runs::find (*clip, rid))
                {
                    d.tool = Tool::Run;
                    d.before = c.project;
                    d.run = rid;
                    d.runPart = part;
                    d.runBefore = *r;
                    d.fromSelect = true;
                    toolDrag = d;
                    return true;
                }
            if (d.mode == tools::selectmode::EverythingAtClick)
            {
                c.selectedNotes = tools::notesAt (clip->midi.notes, rel);
                c.viewChanged();
                return true;
            }
            if (d.mode == tools::selectmode::ClickAddsOrRemoves && note && ! (e.mods.isShiftDown() || e.mods.isAltDown()))
            {
                if (c.selectedNotes.count (note->id)) c.selectedNotes.erase (note->id);
                else c.selectedNotes.insert (note->id);
                noteAnchor = note->id;
                c.viewChanged();
                return true;
            }
            return false;
        }
        case Tool::Range:
            return false;   // pointerFor makes the drag Shift's: choosing an area
        case Tool::Split:
        {
            if (! note) return true;
            const Id nid = note->id;
            const Tick at = toolSnap (rel, free);
            if (d.option)
            {
                const auto cuts = tools::repeatedCuts (note->start, note->end(), at);
                std::set<Id> made;
                c.apply ("Split Into Pieces", [&] (Project& p) { made = tools::splitNoteAt (p, cid, nid, cuts); });
                c.selectedNotes = made;
                c.selectedNotes.insert (nid);
            }
            else
            {
                std::set<Id> ids { nid };
                if (d.mode == tools::splitmode::EveryChosen && c.selectedNotes.count (nid)) ids = c.selectedNotes;
                c.apply (ids.size() == 1 ? "Split Note" : "Split Notes", [&] (Project& p) { edit::splitNotes (p, cid, ids, at); });
            }
            return true;
        }
        case Tool::Glue:
        {
            if (! note) return true;
            const Id nid = note->id;
            Project trial = c.project;
            if (tools::glueNote (trial, cid, nid))
            {
                c.apply ("Glue Notes", [&] (Project& p) { tools::glueNote (p, cid, nid); });
                c.selectedNotes = { nid };
            }
            else c.say ("There's no later note of this pitch to glue it to.");
            return true;
        }
        case Tool::Erase:
        case Tool::Mute:
        {
            if (state.tool == Tool::Mute && ! note) return true;
            d.before = c.project;
            if (note) d.muteTo = ! note->muted;
            toolDrag = d;
            if (state.tool == Tool::Erase) eraseNoteAt (e.getPosition()); else muteNoteAt (e.getPosition());
            return true;
        }
        case Tool::Zoom:
        {
            if (d.mode == tools::zoommode::Vertically)
            {
                rowHeight = kf::limit (6.0f, 28.0f, rowHeight + (d.option ? -2.0f : 2.0f));
                repaint();
                return true;
            }
            toolDrag = d;
            return true;
        }
        case Tool::Draw:
        {
            // A note where clicked, even over another; drag to lengthen it.
            Note n;
            n.start = toolSnapDown (rel, free);
            n.pitch = d.downPitch;
            n.length = lastLength > 0 ? lastLength : c.grid;
            n.velocity = 100;
            d.downTick = n.start;
            d.adding = { n };
            toolDrag = d;
            c.engine.audition (c.focusTrack, n.pitch, 100, 0.25);
            repaint();
            return true;
        }
        case Tool::Line:
        {
            d.downTick = toolSnapDown (rel, free);
            d.adding = tools::lineNotes (d.downTick, d.downPitch, d.downTick, d.downPitch, (tools::Shape) d.mode, c.grid, 100);
            toolDrag = d;
            repaint();
            return true;
        }
        case Tool::Play:
        {
            if (note)
            {
                d.heard = note->id;
                c.engine.audition (c.focusTrack, note->pitch, note->velocity, 0.4);
                toolDrag = d;
                return true;
            }
            if (d.mode == tools::playmode::FromClick && c.engine.isPlaying()) { c.stop(); return true; }
            if (c.engine.isPlaying()) c.stop();
            c.locate (base() + rel);
            c.play();
            toolDrag = d;
            return true;
        }
        case Tool::Hand:
            d.startTick0 = timeline.startTick;
            d.scrollPitch0 = scrollPitch;
            toolDrag = d;
            return true;
        case Tool::Drumstick:
        {
            if (note)
            {
                // A hit clicked is taken away.
                const Id nid = note->id;
                c.apply ("Remove Hit", [&] (Project& p) { edit::removeNotes (p, cid, { nid }); });
                c.selectedNotes.erase (nid);
                return true;
            }
            toolDrag = d;
            paintHitAt (e.getPosition());
            return true;
        }
        case Tool::Run:
        {
            // A run's end or line to drag, or a new run from here.
            d.before = c.project;
            const auto [rid, part] = runAt (e.getPosition());
            if (const auto* r = rid != 0 ? runs::find (*clip, rid) : nullptr)
            {
                d.run = rid;
                d.runPart = part;
                d.runBefore = *r;
            }
            else d.downTick = toolSnapDown (rel, free);
            toolDrag = d;
            return true;
        }
        case Tool::TimeWarp:
            return false;
    }
    return false;
}

// The Run tool's drag (0171): the run made again as it goes, through the
// scale, so what's heard is what's seen; one undo step when let go.
void PianoRoll::runDragTo (const uikf::Event& e)
{
    auto& d = *toolDrag;
    if (! d.moved) return;
    const Id cid = c.selectedClip;
    const bool free = e.mods.isCommandDown();
    const Tick shortest = c.snap && ! free ? std::max<Tick> (c.grid, 1) : PPQ / 16;
    const Tick at = toolSnap (relAt ((float) e.x), free);
    const int pitch = pitchAt ((float) e.y);
    c.project = d.before;
    Run r = d.runBefore;
    if (d.run == 0)
    {
        // From where the drag began to here; drawn leftwards, the left end is still its start.
        r = Run();
        r.scale = runs::allScales[kf::limit (0, 6, d.mode)];
        const bool left = at < d.downTick;
        r.start = left ? at : d.downTick;
        r.length = std::max (shortest, std::abs (at - d.downTick));
        r.from = left ? pitch : d.downPitch;
        r.to = left ? d.downPitch : pitch;
        d.made = runs::add (c.project, cid, r);
    }
    else
    {
        const Tick end = d.runBefore.start + d.runBefore.length;
        if (d.runPart == RunStart)
        {
            r.start = kf::limit<Tick> (0, end - shortest, at);
            r.length = end - r.start;
            r.from = pitch;
        }
        else if (d.runPart == RunEnd)
        {
            r.length = std::max (shortest, at - r.start);
            r.to = pitch;
        }
        else
        {
            // The whole run, by whole grid steps and rows.
            Tick dt = relAt ((float) e.x) - relAt ((float) d.down.x);
            if (c.snap && ! free && c.grid > 0) dt = (Tick) std::llround ((double) dt / (double) c.grid) * c.grid;
            const int dp = kf::roundToInt ((float) (d.down.y - e.y) / rowHeight);
            r.start = std::max<Tick> (0, d.runBefore.start + dt);
            const int shift = kf::limit (-std::min (r.from, r.to), 127 - std::max (r.from, r.to), dp);
            r.from += shift;
            r.to += shift;
        }
        runs::change (c.project, cid, r);
    }
    // The end being dragged, heard as it moves to a new note.
    const int heard = d.runPart == RunLine ? -1 : pitch;
    if (heard >= 0 && heard != d.heardPitch) { d.heardPitch = heard; c.engine.audition (c.focusTrack, heard, 90, 0.15); }
    repaint();
}

void PianoRoll::toolDragTo (const uikf::Event& e)
{
    if (! toolDrag) return;
    auto& d = *toolDrag;
    const auto prev = d.at;
    d.at = e.getPosition();
    d.moved = d.moved || e.getDistanceFromDragStart() > 3;
    const Tick rel = relAt ((float) e.x);
    const bool free = e.mods.isCommandDown();
    switch (d.tool)
    {
        case Tool::Erase:
        case Tool::Mute:
        case Tool::Drumstick:
        {
            // Every point along the way, so a quick drag misses nothing.
            const auto to = e.getPosition();
            const int steps = kf::largest (1, kf::roundToInt (prev.getDistanceFrom (to) / 3.0f));
            for (int i = 1; i <= steps; ++i)
            {
                const auto p = prev + (to - prev) * i / steps;
                if (d.tool == Tool::Erase) eraseNoteAt (p);
                else if (d.tool == Tool::Mute) muteNoteAt (p);
                else paintHitAt ({ p.x, to.y });
            }
            break;
        }
        case Tool::Draw:
        {
            auto& n = d.adding.front();
            n.length = std::max (c.snap ? c.grid : Tick (1), toolSnap (rel, free) - n.start);
            repaint();
            break;
        }
        case Tool::Line:
            d.adding = tools::lineNotes (d.downTick, d.downPitch, toolSnapDown (rel, free), pitchAt ((float) e.y), (tools::Shape) d.mode, c.grid, 100);
            repaint();
            break;
        case Tool::Run:
            runDragTo (e);
            break;
        case Tool::Play:
            if (d.heard)
                if (const auto* n = noteUnder (e.getPosition()); n && n->id != d.heard)
                {
                    d.heard = n->id;
                    c.engine.audition (c.focusTrack, n->pitch, n->velocity, 0.3);
                }
            break;
        case Tool::Zoom:
            if (d.mode == tools::zoommode::Horizontally)
                timeline.zoomAround ((float) (d.down.x - keyboardWidth()), std::exp ((double) (e.x - prev.x) * 0.01));
            repaint();
            break;
        case Tool::Hand:
            timeline.startTick = std::max (0.0, d.startTick0 - (double) (e.x - d.down.x) / timeline.pixelsPerTick);
            scrollPitch = kf::limit ((float) noteArea().getHeight() / rowHeight, 127.0f, d.scrollPitch0 + (float) (e.y - d.down.y) / rowHeight);
            repaint();
            break;
        case Tool::Select:
        case Tool::Range:
        case Tool::Split:
        case Tool::Glue:
        case Tool::TimeWarp:
            break;
    }
}

void PianoRoll::toolUp (const uikf::Event& e)
{
    if (! toolDrag) return;
    auto d = *toolDrag;
    toolDrag.reset();
    const Id cid = c.selectedClip;
    switch (d.tool)
    {
        case Tool::Erase:
            c.applyLive (d.before, d.changed == 1 ? "Erase Note" : "Erase Notes");
            break;
        case Tool::Mute:
            c.applyLive (d.before, d.muteTo ? "Mute Notes" : "Unmute Notes");
            break;
        case Tool::Draw:
        {
            roll::Outcome o;
            o.action = roll::Action::AddNote;
            o.added = d.adding.front();
            lastLength = o.added.length;
            commit (o);   // as a click in empty space adds one: into a loop, lengthening the clip
            break;
        }
        case Tool::Line:
        case Tool::Drumstick:
        {
            if (d.adding.empty()) break;
            std::set<Id> made;
            const auto notes = d.adding;
            c.apply (d.tool == Tool::Line ? "Draw a Line of Notes" : "Paint Hits", [&] (Project& p)
            {
                for (auto n : notes) made.insert (edit::addNote (p, cid, n));
            });
            c.selectedNotes = made;
            break;
        }
        case Tool::Zoom:
        {
            if (d.mode == tools::zoommode::DraggedArea && d.moved && std::abs (e.x - d.down.x) > 4)
            {
                const auto area = noteArea();
                const Tick a = relAt ((float) std::min (d.down.x, e.x)), b = relAt ((float) std::max (d.down.x, e.x));
                timeline.pixelsPerTick = kf::limit (0.0005, 2.0, (double) area.getWidth() / (double) kf::largest<Tick> (1, b - a));
                timeline.startTick = std::max (0.0, (double) (a + base()));
                const int hi = pitchAt ((float) std::min (d.down.y, e.y)), lo = pitchAt ((float) std::max (d.down.y, e.y));
                rowHeight = kf::limit (6.0f, 28.0f, (float) area.getHeight() / (float) kf::largest (1, hi - lo + 1));
                scrollPitch = kf::limit ((float) area.getHeight() / rowHeight, 127.0f, (float) hi + 1.0f);
            }
            else if (! d.moved) timeline.zoomAround ((float) (e.x - keyboardWidth()), d.option ? 0.5 : 2.0);
            break;
        }
        case Tool::Play:
            if (! d.heard && d.mode == tools::playmode::WhileHeld) c.stop();
            break;
        case Tool::Run:
        {
            const Id rid = d.run != 0 ? d.run : d.made;
            if (! d.moved)
            {
                c.project = d.before;
                if (d.run == 0) { c.say ("Drag from the run's first note to its last."); break; }
                if (d.fromSelect) break;   // a click on a chosen run's handle: it stays chosen
                // A click on a run: its notes chosen, and its settings asked.
                c.selectedNotes.clear();
                if (const auto* clip = c.clip()) for (auto& n : clip->midi.notes) if (n.run == rid) c.selectedNotes.insert (n.id);
                c.viewChanged();
                orchestra::runDialog (c, true);
                break;
            }
            c.applyLive (d.before, d.run == 0 ? "Draw a Run" : d.runPart == RunLine ? "Move Run" : "Change Run");
            c.selectedNotes.clear();
            if (const auto* clip = c.clip()) for (auto& n : clip->midi.notes) if (n.run == rid) c.selectedNotes.insert (n.id);
            c.viewChanged();
            break;
        }
        case Tool::Hand:
        case Tool::Select:
        case Tool::Range:
        case Tool::Split:
        case Tool::Glue:
        case Tool::TimeWarp:
            break;
    }
    repaint();
}

//==============================================================================
void PianoRoll::eraseNoteAt (kf::draw::IntPoint p)
{
    auto& d = *toolDrag;
    const auto* note = noteUnder (p);
    if (! note) return;
    const Id nid = note->id;
    edit::removeNotes (c.project, c.selectedClip, { nid });
    c.selectedNotes.erase (nid);
    ++d.changed;
    repaint();
}

void PianoRoll::muteNoteAt (kf::draw::IntPoint p)
{
    auto& d = *toolDrag;
    const auto* note = noteUnder (p);
    if (! note || note->muted == d.muteTo) return;
    std::set<Id> ids { note->id };
    if (c.selectedNotes.count (note->id)) ids = c.selectedNotes;   // a chosen note mutes every chosen one with it
    if (auto* clip = c.clip())
        for (auto& n : clip->midi.notes) if (ids.count (n.id)) n.muted = d.muteTo;
    ++d.changed;
    repaint();
}

void PianoRoll::paintHitAt (kf::draw::IntPoint p)
{
    auto& d = *toolDrag;
    const auto* clip = c.clip();
    if (! clip || ! noteArea().contains (p)) return;
    const Tick at = toolSnapDown (relAt ((float) p.x), false);
    const int pitch = pitchAt ((float) p.y);
    // One hit a grid step a row: none where one starts already.
    for (auto& n : clip->midi.notes) if (n.pitch == pitch && n.start == at) return;
    for (auto& n : d.adding) if (n.pitch == pitch && n.start == at) return;
    Note n;
    n.start = at;
    n.pitch = pitch;
    n.length = c.grid;
    n.velocity = 100;
    d.adding.push_back (n);
    c.engine.audition (c.focusTrack, pitch, 100, 0.15);
    repaint();
}

kf::draw::Point PianoRoll::runStartPoint (const Run& r) const { return { xOf (r.start), yOf (r.from) + rowHeight * 0.5f }; }
kf::draw::Point PianoRoll::runEndPoint (const Run& r) const { return { xOf (r.start + r.length), yOf (r.to) + rowHeight * 0.5f }; }

std::pair<Id, PianoRoll::RunPart> PianoRoll::chosenRunHandleAt (kf::draw::IntPoint p) const
{
    const auto* chosen = c.chosenRun();
    if (! chosen) return { 0, NoPart };
    const auto at = p.toFloat();
    const float handle = (float) theme::px (7);
    if (at.getDistanceFrom (runEndPoint (*chosen)) <= handle) return { chosen->id, RunEnd };
    if (at.getDistanceFrom (runStartPoint (*chosen)) <= handle) return { chosen->id, RunStart };
    return { 0, NoPart };
}

std::pair<Id, PianoRoll::RunPart> PianoRoll::runAt (kf::draw::IntPoint p) const
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip) return { 0, NoPart };
    const auto at = p.toFloat();
    const float handle = (float) theme::px (7), near = (float) theme::px (6);
    // The ends first, the last drawn on top, then the lines.
    for (auto it = clip->midi.runs.rbegin(); it != clip->midi.runs.rend(); ++it)
    {
        if (at.getDistanceFrom (runEndPoint (*it)) <= handle) return { it->id, RunEnd };
        if (at.getDistanceFrom (runStartPoint (*it)) <= handle) return { it->id, RunStart };
    }
    for (auto it = clip->midi.runs.rbegin(); it != clip->midi.runs.rend(); ++it)
    {
        const kf::draw::Line line (runStartPoint (*it), runEndPoint (*it));
        kf::draw::Point nearest;
        if (line.getDistanceFromPoint (at, nearest) <= near) return { it->id, RunLine };
    }
    return { 0, NoPart };
}

void PianoRoll::paintRuns (Pen& g)
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || clip->midi.runs.empty()) return;
    const bool tool = c.rollTool.tool == Tool::Run;
    const auto* chosen = c.chosenRun();
    g.saveState();
    g.reduceClipRegion (noteArea());
    for (auto& r : clip->midi.runs)
    {
        const bool lit = tool || (chosen && chosen->id == r.id);
        const auto a = runStartPoint (r), b = runEndPoint (r);
        g.setColour (lit ? theme::playhead : theme::edge);
        g.drawLine (kf::draw::Line (a, b), lit ? 2.0f : 1.2f);
        if (! lit) continue;
        // Its ends, to drag: hollow, as the orchestral DAW's.
        const float rad = (float) theme::px (4);
        for (auto p : { a, b })
        {
            g.setColour (theme::roll);
            g.fillEllipse (p.x - rad, p.y - rad, rad * 2, rad * 2);
            g.setColour (theme::playhead);
            g.drawEllipse (p.x - rad, p.y - rad, rad * 2, rad * 2, 1.6f);
        }
    }
    g.restoreState();
}

void PianoRoll::paintTool (Pen& g)
{
    if (! toolDrag) return;
    const auto& d = *toolDrag;
    const auto area = noteArea();
    g.saveState();
    g.reduceClipRegion (area);
    g.setColour (theme::accent);
    for (auto& n : d.adding)
        g.fillRoundedRectangle (kf::draw::Rect (xOf (n.start), yOf (n.pitch) + 1.0f, kf::largest (3.0f, xOf (n.end()) - xOf (n.start) - 1.0f), rowHeight - 2.0f), 2.0f);
    if (d.tool == Tool::Zoom && d.mode == tools::zoommode::DraggedArea && d.moved)
    {
        const auto box = kf::draw::IntRect (d.down, d.at).toFloat();
        g.setColour (theme::playhead.withAlpha (0.12f));
        g.fillRect (box);
        g.setColour (theme::playhead);
        g.drawRect (box, 1.0f);
    }
    g.restoreState();
}

} // namespace kal
