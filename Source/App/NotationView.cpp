#include "Maths.h"
#include "NotationView.h"
#include "Pen.h"
#include "OwnTypes.h"

namespace kal
{
using notation::Value;

NotationView::NotationView (Controller& ctrl) : c (ctrl), lanes (ctrl)
{
    describe (kf::ui::Role::none, "Notation");
    setVisible (false);   // as a JUCE Component begins: the lower zone shows it
    add (lanes);   // Kalibre's own (0197)
    lanes.xOf = [this] (Tick t) { return xOfClipTick (t); };
    lanes.tickAt = [this] (float x) { return clipTickAt (x); };
    lanes.onHeight = [this] { resized(); repaint(); };
    const char* names[] { "1", "1/2", "1/4", "1/8", "1/16", "1/32" };
    const char* tips[] { "Whole note", "Half note", "Quarter note", "Eighth note", "Sixteenth note", "Thirty-second note" };
    for (int i = 0; i < 6; ++i)
    {
        auto* b = values.add (new theme::HouseButton (names[i], tips[i], false));
        b->setRadioGroupId (77);
        b->setClickingTogglesState (true);
        b->onClick = [this, i] { value = (Value) i; valueTabs.settle (values[i]); repaint(); };
        jucePart.add (*b);
        valueTabs.add (*b);
    }
    values[2]->setToggleState (true, false);
    for (auto* b : { &dotted, &triplet, &rest }) jucePart.add (*b);
    rest.onClick = [this]
    {
        c.locate (c.cursor + notation::ticksOf (value, dotted.getToggleState(), triplet.getToggleState()));
    };
    c.addChangeListener (this);
    changeListenerCallback (nullptr);
    startTimerHz (30);
}

NotationView::~NotationView() { c.removeChangeListener (this); }

// The playhead moves while playing, as in the piano roll; it never did here.
void NotationView::timerCallback()
{
    if (c.engine.isPlaying() || shownPlayheadX >= 0) repaint();
}

float NotationView::playheadX() const
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! c.engine.isPlaying() || ! clip || ! clip->isMidi() || tickX.empty()) return -1;
    const Tick at = c.playhead();
    if (at < clip->start || at >= clip->end()) return -1;
    Tick t = at - clip->start + clip->offset;
    // A looped clip's content comes round again (Loop Its Content).
    if (clip->loopLength > 0) t = (at - clip->start + clip->offset) % clip->loopLength;
    const float x = xOfClipTick (t);
    return x > (float) getWidth() ? -1.0f : x;
}

void NotationView::changeListenerCallback (kf::ChangeBroadcaster*)
{
    const auto* clip = c.project.clip (c.selectedClip);
    std::vector<notation::Bar> now;
    auto nowClef = clef;
    if (clip && clip->isMidi())
    {
        nowClef = notation::clefFor (clip->midi.notes);
        now = notation::layout (*clip, c.project.tempo, c.project.scale, nowClef);
    }
    const bool same = std::exchange (barsOf, c.selectedClip) == c.selectedClip;
    if (! same) passing.drop();
    else if (! (now == bars)) passing.take();   // the staff as it is now: its bars are still the old ones
    bars = std::move (now);
    clef = nowClef;
    lanes.follow();
    resized();
    if (passing.isTaken()) passing.go();
    repaint();
}

int NotationView::lanesHeight() const
{
    return lanes.heightFor (kf::largest (0, getHeight() - theme::px (40) - theme::px (150)));
}

// The glyphs' ticks count from where the clip starts playing (its offset).
float NotationView::xOfClipTick (Tick t) const
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || tickX.empty()) return (float) lanes.gutter;
    const Tick rel = t - clip->offset;
    if (rel <= tickX.front().first) return tickX.front().second;
    for (size_t i = 1; i < tickX.size(); ++i)
        if (rel <= tickX[i].first)
        {
            const auto& [t0, x0] = tickX[i - 1];
            const auto& [t1, x1] = tickX[i];
            return t1 == t0 ? x1 : x0 + (x1 - x0) * (float) (rel - t0) / (float) (t1 - t0);
        }
    return (float) getWidth() + 1.0f;   // past what's shown
}

Tick NotationView::clipTickAt (float x) const
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || tickX.empty()) return 0;
    if (x <= tickX.front().second) return clip->offset + tickX.front().first;
    for (size_t i = 1; i < tickX.size(); ++i)
        if (x <= tickX[i].second)
        {
            const auto& [t0, x0] = tickX[i - 1];
            const auto& [t1, x1] = tickX[i];
            return clip->offset + (x1 <= x0 ? t1 : t0 + (Tick) ((float) (t1 - t0) * (x - x0) / (x1 - x0)));
        }
    return clip->offset + tickX.back().first;
}

void NotationView::resized()
{
    auto top = uikf::area (*this).reduced (theme::px (8)).removeFromTop (theme::px (24));
    valueTabs.start();
    valueTabs.row ({ values.begin(), values.end() }, top.removeFromLeft (theme::px (40) * values.size()));
    valueTabs.settle (values[(int) value]);
    top.removeFromLeft (4);
    top.removeFromLeft (8);
    for (auto* b : { &dotted, &triplet }) { b->setBounds (top.removeFromLeft (theme::px (30))); top.removeFromLeft (4); }
    rest.setBounds (top.removeFromLeft (rest.idealWidth (theme::smallControl)));
    lanes.gutter = theme::px (16) + 36;
    uikf::place (lanes, uikf::area (*this).removeFromBottom (lanesHeight()));
}

kf::draw::IntRect NotationView::staffArea() const
{
    return uikf::area (*this).withTrimmedTop (theme::px (40)).withTrimmedBottom (lanesHeight()).reduced (theme::px (16), 0);
}

float NotationView::yOfStep (int step) const
{
    // Step 0 is the bottom line; the staff sits in the middle of the area.
    const auto a = staffArea();
    const float bottomLine = (float) a.getCentreY() + lineGap() * 2.0f;
    return bottomLine - (float) step * lineGap() * 0.5f;
}

int NotationView::stepAt (float y) const
{
    const auto a = staffArea();
    const float bottomLine = (float) a.getCentreY() + lineGap() * 2.0f;
    return (int) std::round ((bottomLine - y) / (lineGap() * 0.5f));
}

Tick NotationView::tickAtX (float x) const
{
    Tick best = 0;
    for (auto& [t, gx] : tickX) if (gx <= x + 4) best = t;
    return best;
}

void NotationView::paintOver (kf::draw::Canvas& canvas) { Pen g (canvas); valueTabs.paintPill (g); }

void NotationView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::roll);
    valueTabs.paintGround (g);
    placed.clear();
    tickX.clear();
    const auto* clip = c.project.clip (c.selectedClip);
    const auto a = staffArea();
    if (! clip || ! clip->isMidi())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font());
        g.drawFittedText ("Choose a MIDI clip to see and write it as notation.", a, kf::draw::centred, 2);
        return;
    }
    // The staff.
    g.setColour (theme::edge);
    for (int line = 0; line < 5; ++line) g.fillRect ((float) a.getX(), yOfStep (line * 2), (float) a.getWidth(), 1.0f);
    g.setColour (theme::text);
    g.setFont (theme::font (28.0f));
    g.drawText (clef == notation::Clef::Treble ? kf::String::fromUTF8 ("\xf0\x9d\x84\x9e") : kf::String::fromUTF8 ("\xf0\x9d\x84\xa2"),
                kf::draw::Rect ((float) a.getX(), yOfStep (8) - 10, 30, yOfStep (0) - yOfStep (8) + 20).toNearestInt(), kf::draw::centred, false);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText (clef == notation::Clef::Treble ? "Treble" : "Bass", a.getX(), (int) yOfStep (-4), 60, 14, kf::draw::centredLeft, false);

    float x = (float) a.getX() + 40;
    // A quarter note's width: at least 34 points, more so up to four bars
    // fill the staff, rather than a bar in a tenth of it (the UAT).
    double quarters = 0;
    for (size_t i = 0; i < bars.size() && i < 4; ++i) quarters += (double) bars[i].length / PPQ;
    const float room = (float) a.getRight() - x - 24.0f - 8.0f;
    const float unit = kf::largest ((float) theme::px (34), quarters > 0 ? room / (float) quarters : 0.0f);
    for (auto& bar : bars)
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (kf::String (bar.index + 1), (int) x, (int) yOfStep (12), 30, 12, kf::draw::centredLeft, false);
        if (bar.index == bars.front().index || bar.numerator != bars.front().numerator)
        {
            g.setColour (theme::text);
            g.setFont (theme::font (16.0f, true));
            g.drawText (kf::String (bar.numerator), (int) x, (int) yOfStep (8) - 2, 18, (int) lineGap() * 2, kf::draw::centred, false);
            g.drawText (kf::String (bar.denominator), (int) x, (int) yOfStep (4) - 2, 18, (int) lineGap() * 2, kf::draw::centred, false);
            x += 24;
        }
        for (auto& gl : bar.glyphs)
        {
            const float w = kf::largest ((float) theme::px (24), unit * (float) gl.duration.ticks / (float) PPQ);
            tickX.push_back ({ gl.start, x });
            const bool filled = gl.duration.value != Value::Whole && gl.duration.value != Value::Half;
            if (gl.rest)
            {
                g.setColour (theme::textSecondary);
                g.setFont (theme::font (18.0f));
                const char* restGlyph = gl.duration.value == Value::Whole ? "\xf0\x9d\x84\xbb" : gl.duration.value == Value::Half ? "\xf0\x9d\x84\xbc"
                                      : gl.duration.value == Value::Quarter ? "\xf0\x9d\x84\xbd" : gl.duration.value == Value::Eighth ? "\xf0\x9d\x84\xbe" : "\xf0\x9d\x84\xbf";
                g.drawText (kf::String::fromUTF8 (restGlyph), kf::draw::Rect (x, yOfStep (6), 18, yOfStep (2) - yOfStep (6)).toNearestInt(), kf::draw::centred, false);
            }
            else
            {
                const bool chosen = std::any_of (clip->midi.notes.begin(), clip->midi.notes.end(), [&] (const Note& n)
                {
                    return c.selectedNotes.count (n.id) && notation::shown (n.start - clip->offset) == gl.start;
                });
                g.setColour (chosen ? theme::accent : theme::text);
                float stemTop = 1e9f, stemBottom = -1e9f;
                for (size_t i = 0; i < gl.pitches.size(); ++i)
                {
                    const int step = gl.steps[i];
                    const float y = yOfStep (step);
                    // Ledger lines.
                    for (int l = step <= -2 ? -2 : 10; step <= -2 ? l >= step : l <= step; l += step <= -2 ? -2 : 2)
                        g.fillRect (x - 4, yOfStep (l), 18.0f, 1.0f);
                    auto head = kf::draw::Rect (x, y - lineGap() * 0.45f, lineGap() * 1.3f, lineGap() * 0.9f);
                    if (filled) g.fillEllipse (head); else g.drawEllipse (head.reduced (0.75f), 1.5f);
                    if (gl.spelled[i].accidental != 0)
                    {
                        g.setFont (theme::font (14.0f));
                        const auto acc = gl.spelled[i].accidental;
                        g.drawText (acc > 1 ? kf::String ("x") : acc == 1 ? kf::String::fromUTF8 ("\xe2\x99\xaf") : acc == -1 ? kf::String::fromUTF8 ("\xe2\x99\xad") : kf::String::fromUTF8 ("\xe2\x99\xad\xe2\x99\xad"),
                                    kf::draw::Rect (x - 13, y - 9, 12, 18).toNearestInt(), kf::draw::centredRight, false);
                    }
                    if (gl.duration.dotted) g.fillEllipse (x + lineGap() * 1.6f, y - 1.5f, 3.0f, 3.0f);
                    stemTop = kf::smallest (stemTop, y);
                    stemBottom = kf::largest (stemBottom, y);
                    placed.push_back ({ gl.start, gl.pitches[i], head });
                }
                if (gl.duration.value != Value::Whole)
                {
                    const bool up = gl.steps.front() < 4;
                    const float sx = up ? x + lineGap() * 1.25f : x;
                    g.fillRect (sx, up ? stemTop - lineGap() * 3.5f : stemTop, 1.2f, (stemBottom - stemTop) + lineGap() * 3.5f);
                    // Flags.
                    const int flags = gl.duration.value == Value::Eighth ? 1 : gl.duration.value == Value::Sixteenth ? 2 : gl.duration.value == Value::ThirtySecond ? 3 : 0;
                    for (int f = 0; f < flags; ++f)
                    {
                        const float fy = up ? stemTop - lineGap() * 3.5f + (float) f * 5 : stemBottom + lineGap() * 3.5f - (float) f * 5;
                        g.drawLine (sx, fy, sx + 7, fy + (up ? 7.0f : -7.0f), 1.5f);
                    }
                }
                if (gl.tieToNext)
                {
                    kf::draw::Shape tie;
                    const float ty = yOfStep (gl.steps.front()) + lineGap();
                    tie.startNewSubPath (x + lineGap(), ty);
                    tie.quadraticTo (x + w * 0.5f, ty + 6, x + w, ty);
                    g.strokePath (tie, kf::draw::Stroke (1.0f));
                }
            }
            x += w;
        }
        g.setColour (theme::edge);
        g.fillRect (x - 6, yOfStep (8), 1.0f, yOfStep (0) - yOfStep (8));
        tickX.push_back ({ bar.start + bar.length, x });
        if (x > (float) a.getRight()) break;
    }
    // The cursor, where the next note goes.
    const Tick rel = c.cursor - (clip->start - clip->offset);
    float cx = -1;
    for (auto& [t, gx] : tickX) if (t <= rel) cx = gx;
    if (cx > 0)
    {
        g.setColour (theme::accent);
        g.fillRect (cx - 3, yOfStep (10), 2.0f, yOfStep (-2) - yOfStep (10));
    }
    // The playhead, while playing.
    shownPlayheadX = playheadX();
    if (shownPlayheadX >= 0)
    {
        g.setColour (theme::playhead);
        g.fillRect (shownPlayheadX - 0.5f, 0.0f, 2.0f, (float) getHeight());
    }
    passing.paint (canvas);
}

void NotationView::mouseDown (const kf::ui::Mouse& m)
{
    // JUCE's whole-pixel place, as the click was before (0197: the same rules).
    const kf::draw::Point position (m.position.x, m.position.y);
    const kf::draw::IntPoint at = position.roundToInt();   // as JUCE's MouseEvent's x, y and getPosition
    auto* clip = c.clip();
    if (! clip || ! clip->isMidi() || ! staffArea().contains (at)) return;
    const Id cid = clip->id;
    if (m.isPopupMenu())
    {
        for (auto& p : placed)
            if (p.r.expanded (3).contains (position))
            {
                std::set<Id> gone;
                for (auto& n : clip->midi.notes)
                    if (notation::shown (n.start - clip->offset) == p.start && n.pitch == p.pitch) gone.insert (n.id);
                c.apply ("Remove Note", [=] (Project& pr) { edit::removeNotes (pr, cid, gone); });
                return;
            }
        return;
    }
    // A click on a note chooses it.
    for (auto& p : placed)
        if (p.r.expanded (2).contains (position))
        {
            c.selectedNotes.clear();
            for (auto& n : clip->midi.notes)
                if (notation::shown (n.start - clip->offset) == p.start && n.pitch == p.pitch) c.selectedNotes.insert (n.id);
            c.engine.audition (c.focusTrack, p.pitch, 100, 0.3);
            c.viewChanged();
            return;
        }
    // Otherwise a new note at the cursor (or where clicked, if past the last note).
    const int step = stepAt ((float) at.y);
    const int nudge = m.mods.isAltDown() ? 1 : m.mods.isShiftDown() ? -1 : 0;
    const int pitch = notation::pitchAtStep (step, clef, c.project.scale, nudge);
    const Tick len = notation::ticksOf (value, dotted.getToggleState(), triplet.getToggleState());
    Tick when = c.cursor - (clip->start - clip->offset);
    const Tick clicked = tickAtX ((float) at.x);
    if (when < clip->offset || when >= clip->offset + clip->length) when = clicked;
    Note n;
    n.start = when;
    n.length = len;
    n.pitch = pitch;
    c.apply ("Add Note", [&] (Project& p) { edit::addNote (p, cid, n); });
    c.engine.audition (c.focusTrack, pitch, 100, 0.3);
    c.locate (clip->start - clip->offset + when + len);
}

} // namespace kal
