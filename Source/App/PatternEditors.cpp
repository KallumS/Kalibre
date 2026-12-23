#include "Maths.h"
#include "PatternEditors.h"
#include "Uikf.h"
#include "OwnTypes.h"

#include "Harmony.h"
#include "Ideas.h"
#include "Pen.h"

#include <utility>

namespace kal
{

// The menu of what to set, on the button that shows it (decisions 0061, 0063).
static void optionMenu (theme::HouseButton& b, noteopt::Kind now, std::function<void()> relayout, std::function<void (noteopt::Kind)> pick)
{
    kf::ui::Menu m;
    noteopt::addTo (m, now, [&b, pick, relayout] (noteopt::Kind k)
    {
        b.setButtonText (noteopt::name (k) + kf::String::fromUTF8 (" \xe2\x96\xbe"));
        b.setTip (noteopt::tip (k));
        b.setSize (b.idealWidth (theme::smallControl), b.getHeight());   // the new name, whole
        relayout();                                                       // what's beside it moves along
        pick (k);
    }, true);
    uikf::show (m, &b);
}

//==============================================================================
FeelControls::FeelControls()
{
    auto setUp = [this] (theme::Slider& s, double lo, double hi, const kf::String& name, const kf::String& tip)
    {
        s.setSliderStyle (theme::Slider::LinearHorizontal);
        s.setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
        s.setRange (lo, hi, 1.0);
        s.setTitle (name);
        s.setTooltip (tip);
        s.onDragStart = [this] { if (began) began(); };
        s.onValueChange = [this] { repaint(); if (changed) changed (swing.getValue() / 100.0, gate.getValue() / 100.0); };
        s.onDragEnd = [this] { if (ended) ended(); };
        jucePart.add (s);
    };
    setUp (swing, 0, 75, "Swing", "Swing: every second step played late, by up to three quarters of a step.");
    setUp (gate, 5, 100, "Gate", "Gate: how long each note sounds, as a share of its step.");
}

void FeelControls::set (const PatternFeel& f)
{
    swing.setValue (std::round (f.swing * 100.0), kf::ui::Slider::Notify::none);
    gate.setValue (std::round (f.gate * 100.0), kf::ui::Slider::Notify::none);
    repaint();
}

int FeelControls::idealWidth() const { return 2 * (labelWidth() + sliderWidth() + valueWidth()) + theme::px (12); }

void FeelControls::resized()
{
    auto r = uikf::area (*this);
    for (auto* s : { &swing, &gate })
    {
        r.removeFromLeft (labelWidth());
        s->setBounds (r.removeFromLeft (sliderWidth()));
        r.removeFromLeft (valueWidth() + theme::px (12));
    }
}

void FeelControls::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.setFont (theme::font (theme::smallPoints));
    for (auto* s : { &swing, &gate })
    {
        g.setColour (theme::textSecondary);
        g.drawText (s->getTitle(), kf::draw::IntRect (s->getX() - labelWidth(), 0, labelWidth() - theme::px (4), getHeight()), kf::draw::centredRight, false);
        g.setColour (theme::text);
        g.drawText (kf::String (kf::roundToInt (s->getValue())) + "%", kf::draw::IntRect (s->getRight() + theme::px (4), 0, valueWidth(), getHeight()), kf::draw::centredLeft, false);
    }
}

static double stepValue (const patterns::Step& s, noteopt::Kind k)
{
    return k == noteopt::Kind::Chance ? s.chance : k == noteopt::Kind::VelocityRange ? s.velocityRange
         : k == noteopt::Kind::Timing ? s.timingMs : k == noteopt::Kind::Repeat ? s.repeat : s.velocity;
}

static void setStepValue (patterns::Step& s, noteopt::Kind k, double v)
{
    const int i = kf::limit (noteopt::lowest (k), noteopt::highest (k), kf::roundToInt (v));
    if (k == noteopt::Kind::Chance) s.chance = i;
    else if (k == noteopt::Kind::VelocityRange) s.velocityRange = i;
    else if (k == noteopt::Kind::Timing) s.timingMs = i;
    else if (k == noteopt::Kind::Repeat) s.repeat = i;
    else s.velocity = i;
}

// A drag of `dy` pixels up, in the option's own units: its whole range over 127 pixels.
// The chosen clip's track's colour: its hits' (0215), as its notes are in the piano roll.
static kf::draw::Colour hitsColour (Controller& c)
{
    const Track* owner = nullptr;
    c.project.clip (c.selectedClip, &owner);
    return theme::trackColour (owner != nullptr ? kf::draw::Colour (owner->colour) : theme::control);
}

// Words on a hit: black, or white in a light theme, then on the hit's own colour while it's lighter as it plays.
static void hitWords (Pen& g, const kf::String& words, kf::draw::IntRect r, kf::draw::Colour body, bool lit)
{
    g.setFont (theme::font (theme::smallPoints));
    if (lit && theme::whiteMarks())
    {
        const float w = kf::smallest ((float) r.getWidth(), (float) kf::draw::textWidthInt (words, g.getCurrentFont()) + 6.0f);
        const float h = kf::smallest ((float) r.getHeight(), (float) theme::px (14));
        g.setColour (body);
        g.fillRoundedRectangle (r.toFloat().withSizeKeepingCentre (w, h), 2.0f);
    }
    g.setColour (theme::marks());
    g.drawText (words, r, kf::draw::centred, false);
}

static double perPixel (noteopt::Kind k) { return (noteopt::highest (k) - noteopt::lowest (k)) / 127.0; }

static void emptyMessage (Pen& g, kf::draw::IntRect r, const kf::String& text)
{
    g.setColour (theme::textSecondary);
    g.setFont (theme::font());
    g.drawFittedText (text, r.reduced (20), kf::draw::centred, 3);
}

// The step of a pattern `steps` long being played in the chosen clip, or -1.
// Counted from where the patterns are written (the clip's offset), round
// its loop, as they repeat.
static int playingStep (Controller& c, Tick stepTicks, int steps)
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! c.engine.isPlaying() || steps <= 0 || stepTicks <= 0) return -1;
    const Tick at = c.playhead();
    if (at < clip->start || at >= clip->end()) return -1;
    // From the start of what the editors show: the clip's window (a loop from 0).
    const auto w = patterns::windowOf (*clip);
    Tick rel = at - clip->start + clip->offset - w.from;
    if (clip->loopLength > 0) rel = (at - clip->start + clip->offset) % clip->loopLength;
    return (int) ((rel % (stepTicks * steps)) / stepTicks);
}

// Told where the song is, for what's lit in the chosen clip; true while its pattern is to be
// drawn again: its playhead is in it, or what it lit is still fading.
static bool follow (Controller& c, theme::Playing& playing, const kf::ui::View& view)
{
    const Track* owner = nullptr;
    const auto* clip = c.project.clip (c.selectedClip, &owner);
    playing.at (c.project.tempo, c.playheadExact(), c.engine.isPlaying() && clip != nullptr && ! clip->muted && owner != nullptr && c.isHeard (owner->id));
    return playing.any() && clip != nullptr && playing.tick() >= (double) clip->start && playing.fades() < (double) clip->end() && view.isShowing();
}

// How lit a step of a pattern `steps` long is (0207): while it's played, and fading after, this
// time round or the last.
static float litStep (Controller& c, const theme::Playing& playing, Tick stepTicks, int steps, int step)
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! playing.any() || clip == nullptr || steps <= 0 || stepTicks <= 0) return 0.0f;
    // Counted as playingStep counts.
    const Tick at = (Tick) playing.tick(), from = clip->start - clip->offset + patterns::windowOf (*clip).from;
    Tick rel = at - from;
    if (clip->loopLength > 0) rel = (at - clip->start + clip->offset) % clip->loopLength;
    const Tick whole = stepTicks * steps, pass = at - ((rel % whole) + whole) % whole;
    float most = 0.0f;
    for (const Tick round : { pass, pass - whole })
    {
        const Tick a = std::max (round + step * stepTicks, clip->start), b = std::min (round + (step + 1) * stepTicks, clip->end());
        if (b > a) most = std::max (most, playing.lit (a, b));
    }
    return most;
}

// The column being played: lit behind its cells.
static void lightColumn (Pen& g, kf::draw::Rect column)
{
    g.setColour (theme::playhead.withAlpha (0.22f));
    g.fillRoundedRectangle (column, 4.0f);
}

//==============================================================================
DrumGrid::DrumGrid (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Drum grid");
    // Swing and gate: a drag is one undo step (decision 0063).
    feel.began = [this] { before = c.project; };
    feel.changed = [this] (double sw, double gt) { grid.swing = sw; grid.gate = gt; if (c.project.clip (c.selectedClip)) write ({}); };
    feel.ended = [this] { if (! (before == c.project)) c.history.push (before, "Swing and Gate"); c.refresh(); };
    jucePart.add (option);
    option.onClick = [this] { optionMenu (option, kind, [this] { resized(); }, [this] (noteopt::Kind k) { kind = k; repaint(); }); };
    jucePart.add (randomise);
    randomise.onClick = [this] { random(); };
    add (feel);
    c.addChangeListener (this);
    read();
    startTimer (33);
}

DrumGrid::~DrumGrid() { c.removeChangeListener (this); }

void DrumGrid::timerCallback()
{
    const int now = playingStep (c, grid.stepTicks, grid.steps);
    if (follow (c, light, *this) || now != lit) { lit = now; repaint(); }
}

int DrumGrid::stepsFor (const Clip& clip) const
{
    return kf::limit (1, 64, (int) (patterns::windowOf (clip).length / kf::largest<Tick> (1, c.grid)));
}

// The rows: the pads of the track's Kalibre Drums, named as they're named there (0105); else General MIDI's usual kit.
std::vector<patterns::Lane> DrumGrid::kitLanes (int steps) const
{
    const Track* owner = nullptr;
    if (c.project.clip (c.selectedClip, &owner) && owner)
        if (const auto kit = c.drumKitOn (owner->id))
        {
            std::vector<patterns::Lane> lanes;
            for (auto& p : kit->pads) lanes.push_back ({ p.name, p.note, std::vector<int> ((size_t) steps, 0), {}, {}, {}, {} });
            return lanes;
        }
    return patterns::standardKit (steps);
}

void DrumGrid::read()
{
    const auto* clip = c.project.clip (c.selectedClip);
    grid = {};
    if (! clip || ! clip->isMidi()) return;
    grid.stepTicks = c.grid;
    grid.steps = stepsFor (*clip);
    grid.swing = clip->drumsFeel.swing;
    grid.gate = clip->drumsFeel.gate;
    grid.lanes = kitLanes (grid.steps);
    grid = patterns::readGrid (clip->midi, grid, patterns::windowOf (*clip).from, NoteFrom::Drums);
    feel.set (clip->drumsFeel);
    settle();
}

// The hits as they are now: those that have come grow in and those gone shrink out, if it's still
// the same clip's grid.
void DrumGrid::settle()
{
    std::map<int, float> all;
    std::vector<std::int64_t> of { (std::int64_t) c.selectedClip, grid.steps, grid.stepTicks };
    for (size_t l = 0; l < grid.lanes.size(); ++l)
    {
        of.push_back (grid.lanes[l].pitch);
        for (size_t i = 0; i < grid.lanes[l].velocity.size(); ++i)
            if (const int v = grid.lanes[l].velocity[i]; v > 0) all[(int) (l * 64 + i)] = (float) v;
    }
    const bool other = std::exchange (hitsOf_, of) != of;
    hits.now (std::move (all), other);
}

void DrumGrid::write (const kf::String& label)
{
    settle();
    const Id id = c.selectedClip;
    auto g = grid;
    auto doWrite = [id, g] (Project& p)
    {
        auto* clip = p.clip (id);
        if (! clip) return;
        unsigned next = p.nextId;
        clip->drumsFeel = { g.swing, g.gate };
        patterns::writeGrid (clip->midi, g, patterns::windowOf (*clip).from, patterns::windowOf (*clip).length, next, NoteFrom::Drums);
        p.nextId = std::max (p.nextId, (Id) next);
    };
    if (label.isEmpty()) { doWrite (c.project); c.refresh(); }
    else c.apply (label, doWrite);
}

kf::draw::IntRect DrumGrid::cellArea() const { return uikf::area (*this).withTrimmedTop (topHeight()).withTrimmedLeft (nameWidth()).reduced (0, 4); }

void DrumGrid::resized()
{
    option.setBounds (theme::px (6), theme::px (4), option.idealWidth (theme::smallControl), theme::px (26));
    randomise.setBounds (option.getRight() + theme::px (6), theme::px (4), randomise.idealWidth (theme::smallControl), theme::px (26));
    feel.setBounds (randomise.getRight() + theme::px (18), theme::px (4), feel.idealWidth(), theme::px (26));
}

// A new idea number each click (decision 0062): Good Idea's numbers run 1 to 99,999.
static int newSeed() { return kf::Random::system().nextInt (ideas::maxSeed) + 1; }

static kf::String said (const ideas::Idea& idea)
{
    kf::String s = "Random: " + kf::String (idea.name);
    if (! idea.summary.empty()) s << " (" << kf::String (idea.summary).replace ("  /  ", ", ") << ")";
    return s + ". Click Random again for another.";
}

// Good Idea's drums for as many bars as the grid shows, snapped onto its steps.
// The hits a grid plays, by pitch and step: what a click of Random must change.
static std::vector<std::pair<int, int>> hitsOf (const patterns::Grid& g)
{
    std::vector<std::pair<int, int>> hits;
    for (auto& lane : g.lanes)
        for (size_t i = 0; i < lane.velocity.size(); ++i)
            if (lane.velocity[i] > 0) hits.push_back ({ lane.pitch, (int) i });
    std::sort (hits.begin(), hits.end());
    return hits;
}

void DrumGrid::random()
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! clip->isMidi()) { c.say ("Choose a MIDI clip to draw drums into."); return; }
    const auto& meter = c.project.tempo.meterAt (clip->start);
    const int bars = kf::limit (1, 16, (int) (grid.stepTicks * grid.steps / kf::largest<Tick> (1, meter.barTicks())));
    const Track* owner = nullptr;
    c.project.clip (clip->id, &owner);
    const auto kit = owner ? c.drumKitOn (owner->id) : std::nullopt;
    auto layout = grid;
    layout.lanes = kitLanes (grid.steps);
    // A new groove every click, as it says: two of Good Idea's ideas can make the same
    // one (about one click in a thousand for a bar), so another is asked for then.
    const auto had = hitsOf (grid);
    ideas::Idea idea;
    patterns::Grid next;
    for (int tries = 0; tries < 20; ++tries)
    {
        idea = ideas::drums (bars, meter.numerator, meter.denominator, newSeed());
        if (! idea.error.empty()) { c.say ("Good Idea's engine failed: " + kf::String (idea.error), true); return; }
        MidiData made;
        for (auto n : idea.notes)
        {
            n.from = NoteFrom::Drums;
            // Played by Kalibre Drums: each hit on the pad nearest its kind (0105).
            if (kit)
            {
                const int pad = drumkit::padFor (*kit, n.pitch);
                if (pad < 0) continue;
                n.pitch = kit->pads[(size_t) pad].note;
            }
            made.notes.push_back (n);
        }
        next = patterns::readGrid (made, layout, 0, NoteFrom::Drums);
        if (hitsOf (next) != had) break;
    }
    grid = next;
    write ("Random Drums");
    c.say (said (idea), false, true);
    if (onTaller) onTaller();
    repaint();
}

double DrumGrid::valueAt (int l, int s) const
{
    const auto& lane = grid.lanes[(size_t) l];
    const auto i = (size_t) s;
    switch (kind)
    {
        case noteopt::Kind::Chance:        return i < lane.chance.size() ? lane.chance[i] : 100;
        case noteopt::Kind::VelocityRange: return i < lane.velocityRange.size() ? lane.velocityRange[i] : 0;
        case noteopt::Kind::Timing:        return i < lane.timingMs.size() ? lane.timingMs[i] : 0;
        case noteopt::Kind::Repeat:        return i < lane.repeat.size() ? lane.repeat[i] : 1;
        default:                           return lane.velocity[i];
    }
}

void DrumGrid::setValueAt (int l, int s, double v)
{
    auto& lane = grid.lanes[(size_t) l];
    const auto i = (size_t) s;
    const int n = kf::limit (noteopt::lowest (kind), noteopt::highest (kind), kf::roundToInt (v));
    const auto steps = lane.velocity.size();
    if (lane.chance.size() < steps) lane.chance.resize (steps, 100);
    if (lane.velocityRange.size() < steps) lane.velocityRange.resize (steps, 0);
    if (lane.timingMs.size() < steps) lane.timingMs.resize (steps, 0.0);
    if (lane.repeat.size() < steps) lane.repeat.resize (steps, 1);
    switch (kind)
    {
        case noteopt::Kind::Chance:        lane.chance[i] = n; break;
        case noteopt::Kind::VelocityRange: lane.velocityRange[i] = n; break;
        case noteopt::Kind::Timing:        lane.timingMs[i] = n; break;
        case noteopt::Kind::Repeat:        lane.repeat[i] = n; break;
        default:                           lane.velocity[i] = n; break;
    }
}

void DrumGrid::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::roll);
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! clip->isMidi()) { emptyMessage (g, uikf::area (*this), "Choose a MIDI clip to draw drums into."); return; }
    const auto area = cellArea();
    const int lanes = (int) grid.lanes.size();
    if (lanes == 0) return;
    const auto colour = hitsColour (c);
    const float rowH = (float) theme::px (24);
    const float colW = (float) area.getWidth() / (float) grid.steps;
    const int stepsPerBeat = (int) kf::largest<Tick> (1, c.project.tempo.meterAt (clip->start).beatTicks() / grid.stepTicks);
    // Where the playhead is, step-wise.
    const int playing = playingStep (c, grid.stepTicks, grid.steps);
    if (playing >= 0)
        lightColumn (g, kf::draw::Rect ((float) area.getX() + (float) playing * colW, (float) area.getY(), colW, rowH * (float) lanes));
    for (int l = 0; l < lanes; ++l)
    {
        const auto& lane = grid.lanes[(size_t) l];
        const float y = (float) area.getY() + (float) l * rowH;
        g.setColour (theme::text);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (lane.name, kf::draw::Rect (6.0f, y, (float) nameWidth() - 10.0f, rowH).toNearestInt(), kf::draw::centredLeft, true);
        for (int s = 0; s < grid.steps; ++s)
        {
            auto cell = kf::draw::Rect ((float) area.getX() + (float) s * colW, y, colW, rowH).reduced (1.5f);
            const int v = lane.velocity[(size_t) s];
            const bool beat = s % stepsPerBeat == 0;
            const auto hitColour = [colour] (float velocity) { return theme::noteBody (colour, 0.55f + 0.45f * velocity / 127.0f); };
            const float here = hits.there (l * 64 + s);
            const float litBy = v > 0 ? litStep (c, light, grid.stepTicks, grid.steps, s) : 0.0f;
            g.setColour (here >= 1.0f ? theme::lit (hitColour ((float) v), litBy) : beat ? theme::raised : theme::sunken);
            g.fillRoundedRectangle (cell, 3.0f);
            if (here >= 1.0f) g.drawPicture (theme::noteShade(), cell.reduced (1.0f));
            if (here > 0.0f && here < 1.0f)
            {
                // On its way in or out: from its middle.
                g.setColour (hitColour (hits.value (l * 64 + s)).withAlpha (here));
                g.fillRoundedRectangle (cell.withSizeKeepingCentre (cell.getWidth() * (0.4f + 0.6f * here), cell.getHeight() * (0.4f + 0.6f * here)), 3.0f);
            }
            if (v > 0 && here >= 1.0f)
            {
                // The chosen option's value, as a bar (velocity, as a shape too), and in figures where there's room.
                const double value = valueAt (l, s);
                g.setColour (theme::marks());
                const float h = (cell.getHeight() - 4) * (float) (value / noteopt::highest (kind));
                g.fillRect (cell.getX() + 2, cell.getBottom() - 2 - h, 2.0f, h);
                // Repeats: the cell cut into as many (decision 0063).
                const int times = (size_t) s < lane.repeat.size() ? lane.repeat[(size_t) s] : 1;
                for (int k = 1; k < times; ++k)
                    g.fillRect (cell.getX() + cell.getWidth() * (float) k / (float) times - 0.5f, cell.getY() + 4.0f, 1.0f, cell.getHeight() - 8.0f);
                if (kind != noteopt::Kind::Velocity && noteopt::notPlain (kind, value) && colW >= (float) theme::px (34))
                    hitWords (g, noteopt::format (kind, value), cell.withTrimmedLeft (5).toNearestInt(), hitColour ((float) v), litBy > 0.0f);
            }
            if (s == playing)
            {
                g.setColour (theme::playhead);
                g.drawRoundedRectangle (cell, 3.0f, 1.5f);
            }
        }
    }
    // Chosen hits (Select, decision 0075): ringed.
    if (! c.selectedNotes.empty())
    {
        const auto w = patterns::windowOf (*clip);
        g.setColour (theme::text);
        for (auto& n : clip->midi.notes)
        {
            if (n.from != NoteFrom::Drums || ! c.selectedNotes.count (n.id) || grid.stepTicks <= 0) continue;
            const int s = (int) (((n.start - w.from) / grid.stepTicks) % kf::largest (1, grid.steps));
            for (int l = 0; l < lanes; ++l)
                if (grid.lanes[(size_t) l].pitch == n.pitch)
                    g.drawRoundedRectangle (kf::draw::Rect ((float) area.getX() + (float) s * colW, (float) area.getY() + (float) l * rowH, colW, rowH).reduced (0.5f), 3.0f, 2.0f);
        }
    }
}

void DrumGrid::mouseDown (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    const auto area = cellArea();
    const int lanes = (int) grid.lanes.size();
    if (lanes == 0 || ! area.contains (e.getPosition())) return;
    const float rowH = (float) theme::px (24);
    const int l = (int) ((float) (e.y - area.getY()) / rowH);
    const int s = (int) ((float) (e.x - area.getX()) / ((float) area.getWidth() / (float) grid.steps));
    if (l < 0 || l >= lanes || s < 0 || s >= grid.steps) return;
    auto& v = grid.lanes[(size_t) l].velocity[(size_t) s];
    before = c.project;
    if (e.mods.isPopupMenu()) v = 0;
    else if (v > 0 && ! e.mods.isShiftDown()) { dragLane = l; dragStep = s; dragStartValue = valueAt (l, s); return; }
    else
    {
        v = e.mods.isShiftDown() ? 127 : 100;
        c.engine.audition (c.focusTrack, grid.lanes[(size_t) l].pitch, v, 0.2);
    }
    write ("Drum Pattern");
    repaint();
}

void DrumGrid::mouseDrag (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    if (dragLane < 0) return;
    setValueAt (dragLane, dragStep, dragStartValue - e.getDistanceFromDragStartY() * perPixel (kind));
    write ({});
    repaint();
}

void DrumGrid::mouseUp (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    if (dragLane >= 0)
    {
        if (e.getDistanceFromDragStart() < 3)
        {
            // A click on a hit (not a drag) clears it.
            grid.lanes[(size_t) dragLane].velocity[(size_t) dragStep] = 0;
            write ({});
        }
        if (! (before == c.project)) c.history.push (before, "Drum Pattern");
        c.refresh();
    }
    dragLane = -1;
}

void DrumGrid::changeListenerCallback (kf::ChangeBroadcaster*)
{
    read();
    repaint();
}

//==============================================================================
StepSequencer::StepSequencer (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Step sequencer");
    // Swing, and a gate every step takes: a drag is one undo step (decision 0063).
    feel.began = [this] { before = c.project; };
    feel.changed = [this] (double sw, double gt)
    {
        seq.swing = sw;
        gateSetting = gt;
        for (auto& st : seq.steps) st.gate = gt;
        if (c.project.clip (c.selectedClip)) write ({});
    };
    feel.ended = [this] { if (! (before == c.project)) c.history.push (before, "Swing and Gate"); c.refresh(); };
    jucePart.add (option);
    option.onClick = [this] { optionMenu (option, kind, [this] { resized(); }, [this] (noteopt::Kind k) { kind = k; repaint(); }); };
    jucePart.add (randomise);
    randomise.onClick = [this] { random(); };
    add (feel);
    c.addChangeListener (this);
    read();
    startTimer (33);
}

StepSequencer::~StepSequencer() { c.removeChangeListener (this); }

void StepSequencer::timerCallback()
{
    const int now = playingStep (c, seq.stepTicks, (int) seq.steps.size());
    if (follow (c, light, *this) || now != lit) { lit = now; repaint(); }
}

void StepSequencer::read()
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! clip->isMidi()) { seq = {}; return; }
    const int count = kf::limit (1, 64, (int) (patterns::windowOf (*clip).length / kf::largest<Tick> (1, c.grid)));
    seq = patterns::readSteps (clip->midi, c.grid, count, patterns::windowOf (*clip).from, NoteFrom::Steps);
    seq.swing = clip->stepsFeel.swing;
    gateSetting = clip->stepsFeel.gate;
    for (auto& s : seq.steps) if (! s.on) s.gate = gateSetting;
    feel.set (clip->stepsFeel);
    settle();
}

// The steps that are on now, each with its note: those that have come rise, those gone sink away.
void StepSequencer::settle()
{
    std::map<int, float> all;
    for (size_t i = 0; i < seq.steps.size(); ++i) if (seq.steps[i].on) all[(int) i] = (float) seq.steps[i].pitch;
    std::vector<std::int64_t> of { (std::int64_t) c.selectedClip, (std::int64_t) seq.steps.size(), seq.stepTicks };
    const bool other = std::exchange (barsOf, of) != of;
    bars.now (std::move (all), other);
}

void StepSequencer::write (const kf::String& label)
{
    settle();
    const Id id = c.selectedClip;
    auto s = seq;
    const double gt = gateSetting;
    auto doWrite = [id, s, gt] (Project& p)
    {
        auto* clip = p.clip (id);
        if (! clip) return;
        unsigned next = p.nextId;
        clip->stepsFeel = { s.swing, gt };
        patterns::writeSteps (clip->midi, s, patterns::windowOf (*clip).from, patterns::windowOf (*clip).length, next, NoteFrom::Steps);
        p.nextId = std::max (p.nextId, (Id) next);
    };
    if (label.isEmpty()) { doWrite (c.project); c.refresh(); }
    else c.apply (label, doWrite);
}

kf::draw::IntRect StepSequencer::cellsArea() const
{
    return uikf::area (*this).reduced (theme::px (12), theme::px (12)).withTrimmedTop (theme::px (30));
}

void StepSequencer::resized()
{
    option.setBounds (theme::px (12), theme::px (8), option.idealWidth (theme::smallControl), theme::px (26));
    randomise.setBounds (option.getRight() + theme::px (6), theme::px (8), randomise.idealWidth (theme::smallControl), theme::px (26));
    feel.setBounds (randomise.getRight() + theme::px (18), theme::px (8), feel.idealWidth(), theme::px (26));
}

// Good Idea's motif in the song's key, one note a step (the top one where it plays two).
void StepSequencer::random()
{
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! clip->isMidi() || seq.steps.empty()) { c.say ("Choose a MIDI clip to sequence."); return; }
    const auto& meter = c.project.tempo.meterAt (clip->start);
    const int bars = kf::limit (1, 4, (int) (seq.stepTicks * (Tick) seq.steps.size() / kf::largest<Tick> (1, meter.barTicks())));
    const auto idea = ideas::motif (c.project.scale, bars, meter.numerator, meter.denominator, newSeed());
    if (! idea.error.empty()) { c.say ("Good Idea's engine failed: " + kf::String (idea.error), true); return; }
    // Moved by whole octaves to where the track already plays: a bass's tune stays
    // down with the bass (the UAT). Its other notes, not the steps about to be replaced.
    std::vector<int> track;
    Track* owner = nullptr;
    c.project.clip (clip->id, &owner);
    if (owner)
        for (auto& cl : owner->clips())
            if (cl.isMidi())
                for (auto& n : cl.midi.notes)
                    if (! (cl.id == clip->id && n.from == NoteFrom::Steps)) track.push_back (n.pitch);
    MidiData made;
    for (auto n : idea.notes) { n.from = NoteFrom::Steps; made.notes.push_back (n); }
    seq = patterns::stepsToward (made, track, seq.stepTicks, (int) seq.steps.size(), NoteFrom::Steps);
    write ("Random Steps");
    c.say (said (idea), false, true);
    repaint();
}

int StepSequencer::stepAt (int x) const
{
    const int n = (int) seq.steps.size();
    if (n == 0) return -1;
    const auto area = cellsArea();
    const int s = (int) ((float) (x - area.getX()) / ((float) area.getWidth() / (float) n));
    return s >= 0 && s < n ? s : -1;
}

void StepSequencer::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::roll);
    const auto* clip = c.project.clip (c.selectedClip);
    if (! clip || ! clip->isMidi()) { emptyMessage (g, uikf::area (*this), "Choose a MIDI clip to sequence."); return; }
    const auto area = cellsArea();
    const int n = (int) seq.steps.size();
    const float w = (float) area.getWidth() / (float) n;
    const auto& scale = c.project.scale;
    const int playing = playingStep (c, seq.stepTicks, n);
    const auto full = hitsColour (c);
    for (int i = 0; i < n; ++i)
    {
        const auto& s = seq.steps[(size_t) i];
        auto cell = kf::draw::Rect ((float) area.getX() + (float) i * w, (float) area.getY(), w, (float) area.getHeight()).reduced (2.0f);
        g.setColour (theme::sunken);
        g.fillRoundedRectangle (cell, 4.0f);
        // A chosen step (Select, decision 0075): ringed.
        if (! c.selectedNotes.empty() && seq.stepTicks > 0)
        {
            const auto win = patterns::windowOf (*clip);
            for (auto& n : clip->midi.notes)
                if (n.from == NoteFrom::Steps && c.selectedNotes.count (n.id)
                    && (int) ((n.start - win.from) / seq.stepTicks) % kf::largest (1, (int) seq.steps.size()) == i)
                {
                    g.setColour (theme::text);
                    g.drawRoundedRectangle (cell.expanded (1.0f), 4.0f, 2.0f);
                    break;
                }
        }
        if (i == playing)
        {
            lightColumn (g, cell);
            g.setColour (theme::playhead);
            g.drawRoundedRectangle (cell, 4.0f, 1.5f);
        }
        // Height is pitch; the bar inside is velocity.
        const auto barOf = [&cell] (float pitch)
        {
            const float h = cell.getHeight() * (0.15f + 0.85f * (pitch - 24.0f) / 84.0f);
            return cell.withTop (cell.getBottom() - kf::limit (8.0f, cell.getHeight(), h));
        };
        if (const float here = bars.there (i); here > 0.0f && here < 1.0f)
        {
            // On its way in or out: up from its foot, or back down.
            auto bar = barOf (bars.value (i));
            bar = bar.withTop (bar.getBottom() - bar.getHeight() * here);
            g.setColour (full.withAlpha (here));
            g.fillRoundedRectangle (bar, 4.0f);
        }
        else if (s.on)
        {
            auto bar = barOf ((float) s.pitch);
            const float litBy = litStep (c, light, seq.stepTicks, n, i);
            g.setColour (theme::lit (full, litBy));
            g.fillRoundedRectangle (bar, 4.0f);
            g.drawPicture (theme::noteShade(), bar.reduced (1.5f));
            // The chosen option's value, as a bar inside (velocity unless another is chosen), and in figures.
            const float share = (float) (stepValue (s, kind) / noteopt::highest (kind));
            g.setColour (theme::marks());
            g.fillRect (bar.getX() + 3, bar.getBottom() - 4 - (bar.getHeight() - 8) * share, 3.0f, (bar.getHeight() - 8) * share);
            // Repeats: the bar cut into as many (decision 0063).
            for (int k = 1; k < s.repeat; ++k)
                g.fillRect (bar.getX() + bar.getWidth() * (float) k / (float) s.repeat - 0.5f, bar.getY() + 18.0f, 1.0f, kf::largest (0.0f, bar.getHeight() - 22.0f));
            if (kind != noteopt::Kind::Velocity)
                hitWords (g, noteopt::format (kind, stepValue (s, kind)), bar.withTrimmedBottom (4).toNearestInt().removeFromBottom (16), full, litBy > 0.0f);
            hitWords (g, kf::String (harmony::noteName (scale, s.pitch)), bar.removeFromTop (16).toNearestInt(), full, litBy > 0.0f);
            if (s.tie)
            {
                g.setColour (full);
                g.fillRect (cell.getRight() - 1, cell.getBottom() - 10, 6.0f, 4.0f);
            }
        }
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (kf::String (i + 1), cell.toNearestInt().removeFromTop (14), kf::draw::centred, false);
    }
}

void StepSequencer::mouseDown (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    const int s = stepAt (e.x);
    if (s < 0) return;
    // A double-click's second press: the tie, in mouseDoubleClick.
    if (e.getNumberOfClicks() > 1 && ! e.mods.isPopupMenu()) return;
    historyAtClick = c.history.size();
    before = c.project;
    changed = false;
    dragStep = s;
    auto& step = seq.steps[(size_t) s];
    if (e.mods.isPopupMenu()) { step.on = false; write ("Step"); return; }
    if (! step.on)
    {
        step.on = true;
        step.gate = gateSetting;
        // A new step starts on the note before it, so a line can be drawn quickly.
        for (int k = s - 1; k >= 0; --k) if (seq.steps[(size_t) k].on) { step.pitch = seq.steps[(size_t) k].pitch; break; }
        changed = true;
        c.engine.audition (c.focusTrack, step.pitch, step.velocity, 0.2);
        write ({});
    }
    dragPitch = step.pitch;
    dragVelocity = step.velocity;
    dragValue = stepValue (step, kind);
}

void StepSequencer::mouseDrag (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    if (dragStep < 0) return;
    auto& step = seq.steps[(size_t) dragStep];
    const int d = -e.getDistanceFromDragStartY() / 6;
    if (e.mods.isAltDown() || kind != noteopt::Kind::Velocity)
        setStepValue (step, kind, dragValue - e.getDistanceFromDragStartY() * perPixel (kind));
    else
    {
        int p = kf::limit (0, 127, dragPitch + d);
        // In the scale, when it is shaded.
        if (c.project.scale.highlight)
        {
            int steps = 0, q = dragPitch;
            const int dir = d > 0 ? 1 : -1;
            while (steps < std::abs (d) && q > 0 && q < 127)
            {
                q += dir;
                if (harmony::inScale (c.project.scale, q)) ++steps;
            }
            p = q;
        }
        if (p != step.pitch) { step.pitch = p; c.engine.audition (c.focusTrack, p, step.velocity, 0.12); }
    }
    changed = true;
    write ({});
    repaint();
}

void StepSequencer::mouseUp (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    if (dragStep >= 0 && ! changed && e.getDistanceFromDragStart() < 3)
    {
        seq.steps[(size_t) dragStep].on = false;
        write ({});
    }
    if (! (before == c.project)) c.history.push (before, "Steps");
    dragStep = -1;
    c.refresh();
}

void StepSequencer::mouseDoubleClick (const kf::ui::Mouse& mouse)
{
    const uikf::Event e (mouse);
    const int s = stepAt (e.x);
    if (s < 0) return;
    // What the first click did (on or off) is undone: the tie is the one step.
    if (c.history.size() > historyAtClick)
    {
        while (c.history.size() > historyAtClick) c.history.undo (c.project);
        c.refresh();
        read();
    }
    seq.steps[(size_t) s].on = true;
    seq.steps[(size_t) s].tie = ! seq.steps[(size_t) s].tie;
    write ("Tie");
}

void StepSequencer::changeListenerCallback (kf::ChangeBroadcaster*)
{
    if (dragStep < 0) read();
    repaint();
}

//==============================================================================
EuclidEditor::EuclidEditor (Controller& ctrl) : c (ctrl)
{
    c.addChangeListener (this);
    // Swing and gate for every drum's rhythm: a drag is one undo step (decision 0063).
    feel.began = [this] { before = c.project; };
    feel.changed = [this] (double sw, double gt)
    {
        if (auto* clip = c.project.clip (c.selectedClip)) { clip->euclidFeel = { sw, gt }; applyAll ({}); }
    };
    feel.ended = [this] { if (! (before == c.project)) c.history.push (before, "Swing and Gate"); c.refresh(); };
    describe (kf::ui::Role::none, "Euclidean sequencer");
    jucePart.add (addRow);
    jucePart.add (randomise);
    randomise.onClick = [this] { random(); };
    add (feel);
    addRow.onClick = [this]
    {
        auto r = std::make_unique<Row>();
        const int pitches[] { 36, 38, 42, 39, 46, 37, 45, 50 };
        r->pitch = pitches[rows.size() % 8];
        rows.push_back (std::move (r));
        build();
        if (onTaller) onTaller();
        if (onAdded) onAdded();
        rowComes.jump (0.0f);
        rowComes.to (1.0f, theme::style::arrive);
    };
    // Kick, snare and hat to start.
    for (auto [p, steps, pulses, rot] : { std::tuple { 36, 16, 4, 0 }, { 38, 16, 2, 4 }, { 42, 16, 7, 0 } })
    {
        auto r = std::make_unique<Row>();
        r->pitch = p; r->steps = steps; r->pulses = pulses; r->rotation = rot;
        rows.push_back (std::move (r));
    }
    build();
    startTimer (33);
}

EuclidEditor::~EuclidEditor() { c.removeChangeListener (this); }

void EuclidEditor::changeListenerCallback (kf::ChangeBroadcaster*)
{
    if (const auto* clip = c.project.clip (c.selectedClip)) feel.set (clip->euclidFeel);
}

std::vector<int> EuclidEditor::litSteps() const
{
    std::vector<int> v;
    for (auto& r : rows) v.push_back (playingStep (c, c.grid, r->steps));
    return v;
}

void EuclidEditor::timerCallback()
{
    auto now = litSteps();
    if (follow (c, light, *this) || now != lit) { lit = std::move (now); repaint(); }
}

void EuclidEditor::build()
{
    const auto kit = patterns::standardKit (1);
    for (auto& rp : rows)
    {
        auto& r = *rp;
        for (auto& k : kit) if (k.pitch == r.pitch) r.name = k.name;
        if (r.name.isEmpty()) r.name = "Note " + kf::String (r.pitch);
        if (! r.stepsKnob)
        {
            auto make = [this, &r] (int lo, int hi, int value, const kf::String& name)
            {
                auto s = std::make_unique<theme::Slider> (theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::TextBoxBelow);
                s->setRange (lo, hi, 1);
                s->setValue (value, kf::ui::Slider::Notify::none);
                s->setTitle (name);
                s->setTooltip (name);
                s->setTextBoxStyle (theme::Slider::TextBoxBelow, false, theme::px (40), theme::px (16));
                s->onDragEnd = [this, &r] { apply (r); };
                s->onValueChange = [this, &r] { r.steps = (int) r.stepsKnob->getValue(); r.pulses = kf::smallest ((int) r.pulsesKnob->getValue(), r.steps); r.rotation = (int) r.rotationKnob->getValue(); settle(); repaint(); };
                jucePart.add (*s);
                return s;
            };
            r.stepsKnob = make (1, 32, r.steps, "Steps");
            r.pulsesKnob = make (0, 32, r.pulses, "Hits");
            r.rotationKnob = make (0, 31, r.rotation, "Rotate");
            r.drum = std::make_unique<theme::HouseButton> (r.name, "Choose the drum this rhythm plays.");
            r.drum->onClick = [this, &r]
            {
                kf::ui::Menu m;
                for (auto& k : patterns::standardKit (1))
                    m.addItem (k.name, true, k.pitch == r.pitch, [this, &r, k] { r.pitch = k.pitch; r.name = k.name; r.drum->setButtonText (k.name); apply (r); });
                uikf::show (m, r.drum.get());
            };
            jucePart.add (*r.drum);
        }
    }
    settle();
    resized();
    repaint();
}

// Every circle on its way from how it's drawn to how its rhythm is now (0207).
void EuclidEditor::settle()
{
    std::map<int, float> all;
    for (size_t k = 0; k < rows.size(); ++k)
    {
        auto& r = *rows[k];
        auto now = patterns::euclid (r.steps, r.pulses, r.rotation);
        for (size_t i = 0; i < now.size(); ++i) if (now[i]) all[(int) (k * 64 + i)] = 1.0f;
        if (! r.count)
        {
            r.count = std::make_unique<kf::ui::Motion> (*this, (float) r.steps);
            r.shape = std::make_unique<kf::ui::Motion> (*this, 1.0f);
        }
        r.count->to ((float) r.steps, { 160 });
        std::vector<bool> hits (now.begin(), now.end());
        if (hits != r.hits)
        {
            r.hitsBefore = std::exchange (r.hits, hits);
            r.shape->jump (0.0f);
            r.shape->to (1.0f, { 160 });
        }
    }
    dots.now (std::move (all));
}

// Every drum's rhythm rolled afresh (decision 0062), written as one undo step.
void EuclidEditor::random()
{
    if (! c.project.clip (c.selectedClip)) { c.say ("Choose a MIDI clip for the rhythms to go into."); return; }
    const unsigned seed = (unsigned) newSeed();
    for (auto& rp : rows)
    {
        const auto e = patterns::randomEuclid (rp->pitch, seed);
        rp->steps = e.steps;
        rp->pulses = e.pulses;
        rp->rotation = e.rotation;
        rp->stepsKnob->setValue (e.steps, kf::ui::Slider::Notify::none);
        rp->pulsesKnob->setValue (e.pulses, kf::ui::Slider::Notify::none);
        rp->rotationKnob->setValue (e.rotation, kf::ui::Slider::Notify::none);
    }
    settle();
    applyAll ("Random Rhythms");
    c.say ("Random: new rhythms for every drum. Click Random again for others.", false, true);
    repaint();
}

// A row's rhythm as a one-row grid, with the clip's swing and gate (decision 0063).
patterns::Grid EuclidEditor::gridFor (const Row& r, const PatternFeel& f) const
{
    patterns::Grid one;
    one.stepTicks = c.grid;
    one.steps = r.steps;
    one.swing = f.swing;
    one.gate = f.gate;
    patterns::Lane lane { r.name.toStdString(), r.pitch, {}, {}, {}, {}, {} };
    patterns::euclidLane (lane, r.steps, r.pulses, r.rotation, r.velocity, r.pulses > 3 ? r.pulses : 0);
    one.lanes = { lane };
    return one;
}

void EuclidEditor::applyAll (const kf::String& label)
{
    const Id id = c.selectedClip;
    const auto* clip = c.project.clip (id);
    if (! clip) return;
    const auto f = clip->euclidFeel;
    std::vector<patterns::Grid> grids;
    for (auto& rp : rows) grids.push_back (gridFor (*rp, f));
    auto doWrite = [id, grids, f] (Project& p)
    {
        auto* cl = p.clip (id);
        if (! cl) return;
        cl->euclidFeel = f;
        unsigned next = p.nextId;
        for (auto& one : grids)
            patterns::writeGrid (cl->midi, one, patterns::windowOf (*cl).from, patterns::windowOf (*cl).length, next, NoteFrom::Euclid);
        p.nextId = std::max (p.nextId, (Id) next);
    };
    if (label.isEmpty()) { doWrite (c.project); c.refresh(); }
    else c.apply (label.toStdString(), doWrite);
}

void EuclidEditor::apply (Row& r)
{
    const Id id = c.selectedClip;
    if (! c.project.clip (id)) { c.say ("Choose a MIDI clip for the rhythm to go into."); return; }
    const auto g = gridFor (r, c.project.clip (id)->euclidFeel);
    c.apply ("Euclidean Rhythm", [id, g] (Project& p)
    {
        auto* clip = p.clip (id);
        if (! clip) return;
        unsigned next = p.nextId;
        patterns::writeGrid (clip->midi, g, patterns::windowOf (*clip).from, patterns::windowOf (*clip).length, next, NoteFrom::Euclid);
        p.nextId = std::max (p.nextId, (Id) next);
    });
}

void EuclidEditor::resized()
{
    auto area = uikf::area (*this).reduced (theme::px (12));
    auto top = area.removeFromTop (theme::px (28));
    addRow.setBounds (top.removeFromRight (addRow.idealWidth()));
    top.removeFromRight (theme::px (6));
    randomise.setBounds (top.removeFromRight (randomise.idealWidth()));
    top.removeFromRight (theme::px (18));
    uikf::place (feel, top.removeFromRight (feel.idealWidth()));
    area.removeFromTop (theme::px (8));
    const int rowH = theme::px (90);
    for (auto& rp : rows)
    {
        auto r = area.removeFromTop (rowH);
        rp->drum->setBounds (r.removeFromLeft (theme::px (110)).withSizeKeepingCentre (theme::px (110), theme::px (28)));
        r.removeFromLeft (theme::px (8));
        // The circle as wide as a row, whatever is left of this one, so every row's
        // dials line up (the UAT: the last row's sat to the left, 0133).
        r.removeFromLeft (rowH + theme::px (8));
        // Each dial with its name over it: Steps, Hits, Rotate.
        for (auto* k : { rp->stepsKnob.get(), rp->pulsesKnob.get(), rp->rotationKnob.get() })
            k->setBounds (r.removeFromLeft (theme::px (64)).withTrimmedTop (theme::px (16)));
    }
}

void EuclidEditor::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::roll);
    auto area = uikf::area (*this).reduced (theme::px (12));
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText (c.project.clip (c.selectedClip) ? "Turn a dial and let go: the rhythm is written into the chosen clip, one step per grid line."
                                                : "Choose a MIDI clip for the rhythms to go into.",
                area.removeFromTop (theme::px (28)).withRight ((int) feel.bounds().x - theme::px (8)), kf::draw::centredLeft, true);
    area.removeFromTop (theme::px (8));
    const int rowH = theme::px (90);
    const auto playing = litSteps();
    const auto colour = theme::clearOf (hitsColour (c), theme::ground, 3.0);
    size_t row = 0;
    for (auto& rp : rows)
    {
        const int now = row < playing.size() ? playing[row] : -1;
        ++row;
        auto r = area.removeFromTop (rowH);
        r.removeFromLeft (theme::px (118));
        auto circle = r.removeFromLeft (rowH).withHeight (rowH).toFloat().reduced (6.0f);
        // The dials' names, over each (the UAT: they had none, 0133).
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        for (auto* k : { rp->stepsKnob.get(), rp->pulsesKnob.get(), rp->rotationKnob.get() })
            if (k) g.drawText (k->getTitle(), k->getX(), k->getY() - theme::px (16), k->getWidth(), theme::px (16), kf::draw::centred, false);
        const auto centre = circle.getCentre();
        const float radius = circle.getWidth() * 0.5f;
        // Steps that come open the circle out for themselves, and those that go close it up.
        const float count = rp->count->now();
        const auto placeOf = [&] (int i)
        {
            const float a = kf::twoPi<float> * (float) i / count - kf::halfPi<float>;
            return kf::draw::Point (centre.x + radius * std::cos (a), centre.y + radius * std::sin (a));
        };
        g.setColour (theme::rule);
        g.drawEllipse (circle, 1.0f);
        for (int i = 0; (float) i < count; ++i)
        {
            const auto p = placeOf (i);
            const float hit = dots.there ((int) (row - 1) * 64 + i), room = kf::smallest (1.0f, count - (float) i);
            g.setColour (hit >= 1.0f ? colour : hit <= 0.0f ? theme::edge : theme::edge.interpolatedWith (colour, hit));
            const float litBy = hit >= 1.0f ? litStep (c, light, c.grid, rp->steps, i) : 0.0f;
            if (litBy > 0.0f) g.setColour (theme::lit (colour, litBy));
            const float d = (4.0f + 3.0f * hit + 2.0f * litBy) * room;
            g.fillEllipse (p.x - d / 2, p.y - d / 2, d, d);
            if (i == now)
            {
                // The step being played: ringed, with a hand from the middle.
                g.setColour (theme::playhead);
                g.drawEllipse (p.x - 7.0f, p.y - 7.0f, 14.0f, 14.0f, 1.5f);
                g.drawLine (kf::draw::Line (centre, p), 1.0f);
            }
        }
        const auto shape = [&] (const std::vector<bool>& hits, float shown)
        {
            kf::draw::Path poly;
            bool first = true;
            for (int i = 0; i < (int) hits.size() && (float) i < count; ++i)
                if (hits[(size_t) i]) { if (first) { poly.startNewSubPath (placeOf (i)); first = false; } else poly.lineTo (placeOf (i)); }
            poly.closeSubPath();
            g.setColour (colour.withAlpha (0.4f * shown));
            g.strokePath (poly, kf::draw::Stroke (1.0f));
        };
        const float passed = rp->shape->now();
        if (passed < 1.0f) shape (rp->hitsBefore, 1.0f - passed);
        shape (rp->hits, passed);
    }
}

// A drum just added, coming out of the ground: its dials and its button too.
void EuclidEditor::paintOver (kf::draw::Canvas& canvas)
{
    if (! rowComes.isMoving() || rows.empty()) return;
    Pen g (canvas);
    g.setColour (theme::roll.withAlpha (1.0f - rowComes.now()));
    const int rowH = theme::px (90);
    g.fillRect (0, theme::px (12) + theme::px (28) + theme::px (8) + ((int) rows.size() - 1) * rowH, getWidth(), rowH);
}

} // namespace kal
