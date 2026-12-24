#include "Maths.h"
#include "CcLanes.h"
#include "Uikf.h"
#include "Pen.h"
#include "OwnTypes.h"
#include "Dynamics.h"

#include "Controllers.h"

namespace kal
{

static const Track* ownerOf (const Controller& c)
{
    const Track* owner = nullptr;
    c.project.clip (c.selectedClip, &owner);
    return owner;
}

CcLanes::CcLanes (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Controller lanes", "Drag in a lane to draw its values; right-drag to clear. Click a lane's name to change or remove it.");
}

std::vector<int> CcLanes::shown() const
{
    std::vector<int> out;
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! clip->isMidi()) return out;
    if (const auto* t = ownerOf (c)) for (int cc : t->ccLanes) if (cc >= 0 && cc < 128 && std::find (out.begin(), out.end(), cc) == out.end()) out.push_back (cc);
    std::set<int> used;
    for (auto& e : clip->midi.events) if (e.type == EventType::Controller) used.insert (e.number);
    for (int cc : used) if (std::find (out.begin(), out.end(), cc) == out.end()) out.push_back (cc);
    return out;
}

std::vector<std::pair<int, float>> CcLanes::drawn() const
{
    std::vector<std::pair<int, float>> out;
    for (int cc : shown()) out.push_back ({ cc, come.come (cc) });
    for (auto& [cc, nothing] : come.going()) out.push_back ({ cc, come.there (cc) });
    return out;
}

void CcLanes::follow()
{
    std::map<int, char> now;
    for (int cc : shown()) now[cc] = 0;
    const bool another = std::exchange (followed, c.selectedClip) != c.selectedClip;
    come.now (std::move (now), another);
}

int CcLanes::heightFor (int room) const
{
    const int n = (int) shown().size();
    float open = 0;
    for (auto& [cc, there] : drawn()) open += there;
    if (open <= 0.0f || room <= 0) return 0;
    const int each = kf::limit (theme::px (24), theme::px (44), room / kf::largest (1, n));
    return kf::smallest (room, come.isMoving() ? kf::roundToInt ((float) each * open) : each * n);
}

kf::draw::IntRect CcLanes::laneArea (int index) const
{
    const auto lanes = drawn();
    if (come.isMoving())
    {
        float before = 0, all = 0;
        for (int i = 0; i < (int) lanes.size(); ++i) { if (i < index) before += lanes[(size_t) i].second; all += lanes[(size_t) i].second; }
        if (index >= (int) lanes.size() || all <= 0.0f) return {};
        const int y0 = kf::roundToInt ((float) getHeight() * before / all), y1 = kf::roundToInt ((float) getHeight() * (before + lanes[(size_t) index].second) / all);
        return { 0, y0, getWidth(), y1 - y0 };
    }
    const int n = kf::largest (1, (int) lanes.size());
    const int h = getHeight() / n;
    return { 0, index * h, getWidth(), h };
}

int CcLanes::laneAt (int y) const
{
    const int n = (int) shown().size();
    for (int i = 0; i < n && come.isMoving(); ++i) if (const auto r = laneArea (i); y >= r.getY() && y < r.getBottom()) return i;
    if (n == 0) return -1;
    return kf::limit (0, n - 1, y / kf::largest (1, getHeight() / n));
}

void CcLanes::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    const auto* clip = c.project.clip (c.selectedClip);
    const auto lanes = drawn();
    if (! clip || lanes.empty() || ! xOf) return;
    for (int i = 0; i < (int) lanes.size(); ++i)
    {
        const int cc = lanes[(size_t) i].first;
        const auto r = laneArea (i);
        if (r.getHeight() < 1) continue;
        Pen::ScopedSaveState keep (g);
        if (come.isMoving()) g.reduceClipRegion (r);
        auto values = r.withTrimmedLeft (gutter).reduced (0, 3);
        g.setColour (theme::roll);
        g.fillRect (r.withTrimmedLeft (gutter));
        g.setColour (theme::sunken);
        g.fillRect (r.withWidth (gutter));
        g.setColour (theme::rule);
        g.fillRect (r.getX(), r.getY(), r.getWidth(), 1);
        g.fillRect ((float) values.getX(), (float) values.getCentreY(), (float) values.getWidth(), 1.0f);   // the middle, 64

        // Its name: the number, and what the standard calls it.
        auto name = r.withWidth (gutter).reduced (theme::px (4), 2);
        g.setColour (theme::text);
        g.setFont (theme::font (theme::smallPoints, true));
        g.drawText ("CC " + kf::String (cc) + ui::u8 (" \xe2\x96\xbe"), name.removeFromTop (theme::px (14)), kf::draw::topLeft, false);
        const auto what = controllers::name (cc);
        if (what != "Undefined" && name.getHeight() >= theme::px (12))
        {
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawFittedText (kf::String (what), name, kf::draw::topLeft, 2, 0.8f);
        }

        // Its values: each holds until the next.
        g.saveState();
        g.reduceClipRegion (values.withY (r.getY()).withHeight (r.getHeight()));
        auto yOf = [&] (int v) { return (float) values.getBottom() - (float) values.getHeight() * (float) v / 127.0f; };
        kf::draw::Path line;
        bool started = false;
        float lastY = 0;
        for (auto& e : clip->midi.events)
        {
            if (e.type != EventType::Controller || e.number != cc) continue;
            const float x = xOf (e.tick), y = yOf (e.value);
            if (! started) { line.startNewSubPath ((float) values.getX(), y); started = true; }
            else line.lineTo (x, lastY);
            line.lineTo (x, y);
            lastY = y;
        }
        if (started)
        {
            line.lineTo ((float) values.getRight(), lastY);
            kf::draw::Path fill (line);
            fill.lineTo ((float) values.getRight(), (float) values.getBottom());
            fill.lineTo ((float) values.getX(), (float) values.getBottom());
            fill.closeSubPath();
            const bool asDynamics = cc == 1 && c.cc1AsDynamics;
            g.setColour (theme::control.withAlpha (asDynamics ? 0.08f : 0.18f));
            g.fillPath (fill);
            g.setColour (asDynamics ? theme::rule : theme::control);
            g.strokePath (line, kf::draw::Stroke (asDynamics ? 1.0f : 1.5f));
        }
        if (cc == 1 && c.cc1AsDynamics)
        {
            // The line as a score would write it (0159): pp to ff at its peaks and valleys,
            // hairpins between.
            const auto reading = dynamics::read (dynamics::lineOf (*clip, 1));
            const float mid = (float) values.getCentreY();
            const float half = kf::smallest ((float) values.getHeight() * 0.3f, (float) theme::px (7));
            g.setColour (theme::text);
            for (auto& h : reading.hairpins)
            {
                const float x0 = xOf (h.start) + (float) theme::px (22), x1 = xOf (h.end) - (float) theme::px (4);
                if (x1 - x0 < 8.0f) continue;
                const float open = h.crescendo ? x1 : x0, shut = h.crescendo ? x0 : x1;
                g.drawLine (shut, mid, open, mid - half, 1.2f);
                g.drawLine (shut, mid, open, mid + half, 1.2f);
            }
            auto marks = theme::font (kf::smallest (theme::bodyPoints, (float) values.getHeight() * 0.6f), true);
            marks.italic = true;
            g.setFont (marks);
            for (auto& mk : reading.marks)
                g.drawText (kf::String (mk.mark), kf::draw::Rect (xOf (mk.tick) + 1.0f, (float) values.getY(), (float) theme::px (24), (float) values.getHeight()).toNearestInt(),
                            kf::draw::centredLeft, false);
        }
        g.restoreState();
    }
}

// JUCE's MouseEvent's whole-pixel x and y, as these were.
static int wholeX (const kf::ui::Mouse& m) { return kf::roundToInt (m.position.x); }
static int wholeY (const kf::ui::Mouse& m) { return kf::roundToInt (m.position.y); }

void CcLanes::mouseDown (const kf::ui::Mouse& e)
{
    const auto lanes = shown();
    if (lanes.empty() || ! c.clip()) return;
    const int i = laneAt (wholeY (e));
    if (i < 0) return;
    if (wholeX (e) < gutter) { laneMenu (lanes[(size_t) i]); return; }
    before = c.project;
    drawing = lanes[(size_t) i];
    lastTick = -1;
    drawAt (e);
}

void CcLanes::mouseDrag (const kf::ui::Mouse& e)
{
    if (drawing >= 0) drawAt (e);
}

void CcLanes::mouseUp (const kf::ui::Mouse&)
{
    if (drawing < 0) return;
    drawing = -1;
    lastTick = -1;
    if (! (before == c.project)) c.history.push (before, "Draw CC");
    c.refresh();
}

// What was there is replaced from the last point to this one; a right-drag only clears.
void CcLanes::drawAt (const kf::ui::Mouse& e)
{
    auto* clip = c.clip();
    if (! clip || ! tickAt) return;
    const auto lanes = shown();
    const auto it = std::find (lanes.begin(), lanes.end(), drawing);
    if (it == lanes.end()) return;
    const auto values = laneArea ((int) (it - lanes.begin())).withTrimmedLeft (gutter).reduced (0, 3);
    const Tick step = kf::largest<Tick> (PPQ / 32, c.grid / 4);
    const Tick tick = kf::limit<Tick> (clip->offset, clip->offset + clip->length - 1, (tickAt ((float) wholeX (e)) / step) * step);
    const Tick from = lastTick < 0 ? tick : kf::smallest (lastTick, tick), to = lastTick < 0 ? tick : kf::largest (lastTick, tick);
    auto& evs = clip->midi.events;
    evs.erase (std::remove_if (evs.begin(), evs.end(), [&] (const MidiEvent& ev)
    {
        return ev.type == EventType::Controller && ev.number == drawing && ev.tick >= from && ev.tick <= to
            && (ev.tick != lastTick || lastTick == tick);   // the point just drawn stays
    }), evs.end());
    if (! e.isPopupMenu())
    {
        MidiEvent ev;
        ev.tick = tick;
        ev.type = EventType::Controller;
        ev.number = drawing;
        ev.value = kf::limit (0, 127, kf::roundToInt (127.0 * (values.getBottom() - wholeY (e)) / kf::largest (1, values.getHeight())));
        evs.push_back (ev);
        edit::sortNotes (clip->midi);
    }
    lastTick = tick;
    repaint();
}

void CcLanes::laneMenu (int cc)
{
    const Id cid = c.selectedClip;
    kf::ui::Menu m;
    m.addSectionHeader (controllers::label (cc));
    if (cc == 1)
        m.addItem ("Show as Dynamics", true, c.cc1AsDynamics, [this]   // decision 0159
        {
            c.cc1AsDynamics = ! c.cc1AsDynamics;
            c.storeEditingChoices();
            c.viewChanged();
        });
    m.addItem ("Clear Lane", [this, cid, cc]
    {
        c.apply ("Clear Lane", [=] (Project& p)
        {
            if (auto* cl = p.clip (cid))
                cl->midi.events.erase (std::remove_if (cl->midi.events.begin(), cl->midi.events.end(), [cc] (const MidiEvent& e)
                {
                    return e.type == EventType::Controller && e.number == cc;
                }), cl->midi.events.end());
        });
    });
    // Hiding a lane keeps its values; a lane with values in the clip stays shown.
    m.addItem ("Remove Lane", [this, cid, cc]
    {
        c.apply ("Remove Lane", [=] (Project& p)
        {
            Track* t = nullptr;
            p.clip (cid, &t);
            if (t) t->ccLanes.erase (std::remove (t->ccLanes.begin(), t->ccLanes.end(), cc), t->ccLanes.end());
        });
    });
    m.addSeparator();
    m.addSubMenu ("Show Lanes", lanesOf (c));
    uikf::show (m);
}

void CcLanes::lanesMenu (Controller& c, const kf::ui::View* target)
{
    if (! ownerOf (c)) { c.say ("Choose a MIDI clip to show its controller lanes."); return; }
    uikf::show (lanesOf (c), target);
}

kf::ui::Menu CcLanes::lanesOf (Controller& c)
{
    kf::ui::Menu m;
    const Track* owner = ownerOf (c);
    if (! owner) return m;
    const Id tid = owner->id;
    auto shownOn = [owner] (int cc) { return std::find (owner->ccLanes.begin(), owner->ccLanes.end(), cc) != owner->ccLanes.end(); };
    auto toggle = [&c, tid] (int cc)
    {
        return [&c, tid, cc]
        {
            c.apply ("CC Lanes", [=] (Project& p)
            {
                if (auto* t = p.track (tid))
                {
                    auto& l = t->ccLanes;
                    if (auto it = std::find (l.begin(), l.end(), cc); it != l.end()) l.erase (it);
                    else l.push_back (cc);
                }
            });
        };
    };
    for (int cc : controllers::common()) m.addItem (kf::String (controllers::label (cc)), true, shownOn (cc), toggle (cc));
    kf::ui::Menu all;
    for (int from = 0; from < 128; from += 32)
    {
        kf::ui::Menu part;
        for (int cc = from; cc < from + 32; ++cc) part.addItem (kf::String (controllers::label (cc)), true, shownOn (cc), toggle (cc));
        all.addSubMenu ("CC " + kf::String (from) + ui::u8 ("\xe2\x80\x93") + kf::String (from + 31), part);
    }
    m.addSeparator();
    m.addSubMenu ("Every Controller", all);
    return m;
}

} // namespace kal
