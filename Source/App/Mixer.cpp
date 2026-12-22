#include "Maths.h"
#include "OwnedArray.h"
#include "Gain.h"
#include "Mixer.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "Pen.h"

namespace kal
{

class ChannelStrip : public kf::ui::View
{
public:
    ChannelStrip (Controller& ctrl, Id track) : c (ctrl), id (track)
    {
        fader.setSliderStyle (theme::Slider::LinearVertical);
        fader.setTextBoxStyle (theme::Slider::TextBoxBelow, false, theme::px (60), theme::px (16));
        fader.setRange (-60.0, 6.0, 0.1);
        fader.setSkewFactorFromMidPoint (-12.0);
        fader.setDoubleClickReturnValue (true, 0.0);
        fader.setTextValueSuffix (" dB");
        fader.setTitle ("Volume");
        pan.setSliderStyle (theme::Slider::RotaryHorizontalVerticalDrag);
        pan.setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
        pan.setRange (-1.0, 1.0, 0.01);
        pan.setDoubleClickReturnValue (true, 0.0);
        pan.setTitle ("Pan");
        pan.setTooltip ("Pan. Double-click for the centre.");
        for (auto* s : { &fader, &pan })
        {
            jucePart.add (*s);
            // Moved while playing, it writes automation (Touch, Latch, Write, Trim).
            auto target = [s, this]
            {
                AutoTarget a;
                a.kind = s == &pan ? AutoTarget::Kind::Pan : AutoTarget::Kind::Volume;
                return a;
            };
            auto normal = [s, this] { return s == &pan ? (pan.getValue() + 1.0) / 2.0 : (fader.getValue() + 60.0) / 66.0; };
            s->onDragStart = [this, s, target, normal]
            {
                before = c.project;
                c.touchedMix (id, s == &pan ? AutoTarget::Kind::Pan : AutoTarget::Kind::Volume, s == &pan ? "Pan" : "Volume");
                c.writeAutomation (id, target(), normal(), 1);
            };
            s->onValueChange = [this, s, target, normal]
            {
                if (auto* t = c.project.track (id)) { t->volumeDb = fader.getValue(); t->pan = pan.getValue(); }
                if (auto* f = c.engine.fader (id)) { f->volumeDb = (float) fader.getValue(); f->pan = (float) pan.getValue(); }
                c.dirty = true;
                if (s->isMouseButtonDown()) c.writeAutomation (id, target(), normal(), 0);
            };
            s->onDragEnd = [this, target, normal]
            {
                if (! (before == c.project)) c.history.push (before, "Mix");
                c.writeAutomation (id, target(), normal(), 2);
                c.refresh();
            };
        }
        // Front to back, in a surround mix (decision 0040).
        depth.setSliderStyle (theme::Slider::RotaryHorizontalVerticalDrag);
        depth.setTextBoxStyle (theme::Slider::NoTextBox, false, 0, 0);
        depth.setRange (-1.0, 1.0, 0.01);
        depth.setDoubleClickReturnValue (true, 1.0);
        depth.setTitle ("Front to Back");
        depth.setTooltip ("Where the track is from front (right) to back (left) in the surround mix. Pan is left to right.");
        depth.onDragStart = [this] { before = c.project; };
        depth.onValueChange = [this] { if (auto* t = c.project.track (id)) t->frontBack = depth.getValue(); if (auto* f = c.engine.fader (id)) f->frontBack = (float) depth.getValue(); c.dirty = true; };
        depth.onDragEnd = [this] { if (! (before == c.project)) c.history.push (before, "Surround Position"); c.refresh(); };
        jucePart.add (depth, false);
        for (auto* b : { &mute, &solo, &phase, &mono }) jucePart.add (*b);
        mono.onClick = [this] { if (c.optionAdds (id)) { update(); return; } c.apply ("Mono", [this] (Project& p) { if (auto* t = p.track (id)) t->mono = ! t->mono; }); };
        mono.setTitle ("Mono");
        // Versions 1 to 4 (decision 0050): click one to hear it; with several
        // tracks chosen, each of them that has it switches.
        for (int i = 0; i < maxVersions; ++i)
        {
            auto* b = versions.add (new theme::HouseButton (kf::String (i + 1), "Play version " + kf::String (i + 1)
                                                            + ". With several tracks chosen (Shift-click the first and the last), they all switch.", true));
            b->setTitle ("Version " + kf::String (i + 1));
            b->setClickingTogglesState (false);
            b->onClick = [this, i]
            {
                if (c.optionAdds (id)) { update(); return; }
                const auto& sel = c.selectedTracks;
                const bool many = sel.size() > 1 && std::find (sel.begin(), sel.end(), id) != sel.end();
                c.chooseVersion (many ? sel : std::vector<Id> { id }, i);
            };
            jucePart.add (*b, false);
        }
        // Option-click on any button adds the track to the selection instead (decision 0053).
        mute.onClick = [this]
        {
            if (c.optionAdds (id)) { update(); return; }
            c.apply ("Mute", [this] (Project& p) { if (auto* t = p.track (id)) t->mute = ! t->mute; });
            c.touchedMix (id, AutoTarget::Kind::Mute, "Mute");
            AutoTarget a;
            a.kind = AutoTarget::Kind::Mute;
            const bool on = c.project.track (id) && c.project.track (id)->mute;
            c.writeAutomation (id, a, on ? 1.0 : 0.0, 1);
            c.writeAutomation (id, a, on ? 1.0 : 0.0, 2);
        };
        solo.onClick = [this] { if (c.optionAdds (id)) { update(); return; } c.apply ("Solo", [this] (Project& p) { if (auto* t = p.track (id)) t->solo = ! t->solo; }); };
        phase.onClick = [this] { if (c.optionAdds (id)) { update(); return; } c.apply ("Polarity", [this] (Project& p) { if (auto* t = p.track (id)) t->phaseInvert = ! t->phaseInvert; }); };
        mute.setTitle ("Mute");
        solo.setTitle ("Solo");
        phase.setTitle ("Invert Polarity");
        update();
    }

    void update()
    {
        const auto* t = c.project.track (id);
        if (! t) return;
        fader.setValue (t->volumeDb, kf::ui::Slider::Notify::none);
        pan.setValue (t->pan, kf::ui::Slider::Notify::none);
        depth.setValue (t->frontBack, kf::ui::Slider::Notify::none);
        depth.setVisible (c.project.surround != SurroundFormat::Stereo && t->kind != TrackKind::Master && ! t->isFolder());
        mute.setToggleState (t->mute, false);
        solo.setToggleState (t->solo, false);
        phase.setToggleState (t->phaseInvert, false);
        mono.setToggleState (t->mono, false);
        solo.setVisible (t->kind != TrackKind::Master && ! t->isCue());
        phase.setVisible (! t->isCue());
        for (int i = 0; i < versions.size(); ++i)
        {
            auto* b = versions[i];
            b->setVisible (t->holdsClips());
            b->setEnabled (i < (int) t->versions.size());
            b->setToggleState (i == t->activeVersion, false);
        }
        if (t->isCue())
        {
            setTooltip (theme::wrapTip ("The Cue track: after the master. Its plug-ins, volume, pan and mono are heard while you work and never exported."));
            mono.setTip ("Mono, heard only: exports stay stereo.");
        }
        // Sends, as small knobs.
        for (auto* k : sends) jucePart.remove (*k);
        sends.clear();
        for (auto& s : t->sends)
        {
            auto* k = sends.add (new theme::Slider (theme::Slider::RotaryHorizontalVerticalDrag, theme::Slider::NoTextBox));
            k->setRange (-60.0, 6.0, 0.1);
            k->setValue (s.gainDb, kf::ui::Slider::Notify::none);
            const auto* target = c.project.track (s.target);
            k->setTitle ("Send to " + kf::String (target ? target->name : "?"));
            k->setTooltip (k->getTitle());
            auto sendTarget = [target = s.target] { AutoTarget a; a.kind = AutoTarget::Kind::SendLevel; a.send = target; return a; };
            k->onDragStart = [this, k, sendTarget] { before = c.project; c.writeAutomation (id, sendTarget(), (k->getValue() + 60.0) / 66.0, 1); };
            k->onValueChange = [this, k, target = s.target, sendTarget]
            {
                if (auto* tr = c.project.track (id))
                    for (auto& x : tr->sends) if (x.target == target) x.gainDb = k->getValue();
                if (k->isMouseButtonDown()) c.writeAutomation (id, sendTarget(), (k->getValue() + 60.0) / 66.0, 0);
                c.refresh();
            };
            k->onDragEnd = [this, k, sendTarget] { if (! (before == c.project)) c.history.push (before, "Send"); c.writeAutomation (id, sendTarget(), (k->getValue() + 60.0) / 66.0, 2); };
            jucePart.add (*k);
        }
        if (sendsOpen.target() < 0.0f) sendsOpen.jump ((float) sends.size());
        else sendsOpen.to ((float) sends.size(), theme::style::slide);
        resized();
        repaint();
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        const auto* t = c.project.track (id);
        if (! t) return;
        const bool focused = c.focusTrack == id;
        const bool chosen = focused || std::find (c.selectedTracks.begin(), c.selectedTracks.end(), id) != c.selectedTracks.end();
        g.setColour (chosen ? theme::raised : theme::sunken);
        g.fillRoundedRectangle (uikf::area (*this).toFloat(), 5.0f);
        if (focused)
        {
            g.setColour (theme::edge);
            g.drawRoundedRectangle (uikf::area (*this).toFloat().reduced (0.5f), 5.0f, 1.0f);
        }
        g.setColour (kf::draw::Colour (t->colour));
        g.fillRect (uikf::area (*this).removeFromTop (3).reduced (4, 0));
        g.setColour (theme::text);
        g.setFont (theme::font (theme::smallPoints, true));
        g.drawFittedText (kf::String (t->name), uikf::area (*this).removeFromTop (theme::px (22)).reduced (4, 2), kf::draw::centred, 1);
        // The meter, beside the fader.
        auto m = meterArea();
        g.setColour (theme::roll);
        g.fillRect (m);
        auto level = [] (float peak) { return kf::limit (0.0f, 1.0f, (kf::audio::gainToDecibels (peak, -60.0f) + 60.0f) / 66.0f); };
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = m.withWidth (m.getWidth() / 2).translated (ch * m.getWidth() / 2, 0).reduced (1, 0);
            const float v = level (meter[ch]);
            const auto filled = bar.withTop (bar.getBottom() - kf::roundToInt ((float) bar.getHeight() * v));
            const float db = kf::audio::gainToDecibels (meter[ch], -60.0f);
            g.setColour (db > -0.1f ? theme::warn : db > -6.0f ? theme::meterAmber : theme::meterGreen);
            g.fillRect (filled);
            // RMS (decision 0038): the average level, a light line across the peak bar.
            const float rv = level (rms[ch]);
            if (rv > 0.0f)
            {
                g.setColour (theme::playhead);
                g.fillRect (bar.getX(), bar.getBottom() - kf::roundToInt ((float) bar.getHeight() * rv), bar.getWidth(), 2);
            }
        }
        // The track's plug-ins' share of the processor (decision 0038).
        if (t->kind != TrackKind::Master || ! t->devices.empty())
        {
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText ("CPU " + ui::number (cpu * 100.0, cpu < 0.1 ? 1 : 0) + "%", uikf::area (*this).removeFromBottom (theme::px (16)).reduced (4, 0),
                        kf::draw::centredLeft, false);
        }
        if (held > 1.0f)
        {
            // Clipping: red mark at the top of the meter (a shape too: it fills the top cell).
            g.setColour (theme::warn);
            g.fillRect (m.withHeight (4));
        }
    }

    kf::draw::IntRect meterArea() const
    {
        auto r = uikf::area (*this).reduced (4).withTrimmedTop (topHeight());
        r.removeFromBottom (theme::px (32));
        return r.removeFromRight (theme::px (10));
    }

    // Name, pan, the buttons, the versions and the sends: what's above the fader.
    int topHeight() const
    {
        const auto* t = c.project.track (id);
        const bool hasVersions = t && t->holdsClips();
        return theme::px (22) + theme::px (40) + theme::px (24) + theme::px (22) + (hasVersions ? theme::px (22) : 0)
             + kf::roundToInt (kf::largest (0.0f, sendsOpen.now()) * (float) theme::px (28));
    }

    void resized() override
    {
        auto r = uikf::area (*this).reduced (4);
        r.removeFromTop (theme::px (22));
        auto knobs = r.removeFromTop (theme::px (40));
        if (depth.isVisible())
        {
            pan.setBounds (knobs.removeFromLeft (knobs.getWidth() / 2).withSizeKeepingCentre (theme::px (34), theme::px (34)));
            depth.setBounds (knobs.withSizeKeepingCentre (theme::px (34), theme::px (34)));
        }
        else pan.setBounds (knobs.withSizeKeepingCentre (theme::px (40), theme::px (40)));
        auto row = r.removeFromTop (theme::px (24));
        std::vector<theme::HouseButton*> shown;
        for (auto* b : std::initializer_list<theme::HouseButton*> { &mute, &solo, &phase }) if (b->isVisible()) shown.push_back (b);
        const int bw = (row.getWidth() - 4) / kf::largest (1, (int) shown.size());
        for (auto* b : shown) b->setBounds (row.removeFromLeft (bw).reduced (1));
        mono.setBounds (r.removeFromTop (theme::px (22)).reduced (1));
        if (versions.getFirst() && versions.getFirst()->isVisible())
        {
            // Four small squares.
            auto vr = r.removeFromTop (theme::px (22));
            const int side = kf::smallest (vr.getHeight() - 2, (vr.getWidth() - 3 * 2) / 4);
            vr = vr.withSizeKeepingCentre (side * 4 + 3 * 2, side);
            for (auto* b : versions) { b->setBounds (vr.removeFromLeft (side)); vr.removeFromLeft (2); }
        }
        auto knobsArea = r.removeFromTop (kf::roundToInt (kf::largest (0.0f, sendsOpen.now()) * (float) theme::px (28)));
        for (int i = 0; i < sends.size(); ++i)
        {
            const int side = kf::roundToInt ((float) theme::px (28) * kf::limit (0.0f, 1.0f, sendsOpen.now() - (float) i));
            sends[i]->setBounds (knobsArea.removeFromTop (side).withSizeKeepingCentre (side, side));
        }
        r.removeFromRight (theme::px (12));
        r.removeFromBottom (theme::px (16));   // the CPU reading
        fader.setBounds (r);
    }

    void tick()
    {
        if (auto* f = c.engine.fader (id))
            for (int ch = 0; ch < 2; ++ch)
            {
                const float p = f->takePeak (ch);
                meter[ch] = kf::largest (p, meter[ch] * 0.85f);
                if (p > 1.0f) held = 2.0f;
            }
        held *= 0.98f;
        if (auto* f = c.engine.fader (id)) { rms[0] = f->rmsL.load(); rms[1] = f->rmsR.load(); }
        const double now = c.engine.trackCpu (id);
        if (std::abs (now - cpu) > 0.0005) { cpu = now; repaint(); }
        const auto m = meterArea().expanded (2);
        repaint (m.getX(), m.getY(), m.getWidth(), m.getHeight());
    }

    // Shift-click chooses every strip from the last one clicked to this one;
    // Command-click adds or takes away one.
    void mouseDown (const kf::ui::Mouse& mouse) override
    {
        const uikf::Event e (mouse);
        const auto* t = c.project.track (id);
        if (e.mods.isPopupMenu() && t && t->isCue())
        {
            kf::ui::Menu m;
            m.addItem ("Remove the Cue Track", [this] { c.apply ("Remove the Cue Track", [] (Project& p) { p.cue.clear(); }); });
            uikf::show (m, this);
            return;
        }
        if (onChosen) onChosen (id, mouse.mods); else c.focusOn (id);
    }
    std::function<void (Id, kf::ui::Modifiers)> onChosen;

    Controller& c;
    Id id;
    theme::Slider fader, pan, depth;
    theme::HouseButton mute { "M", "Mute.", true }, solo { "S", "Solo.", true }, phase { ui::u8 ("\xc3\x98"), "Invert the polarity.", true };
    theme::HouseButton mono { "Mono", "Mono: both sides play the two mixed together.", true };
    kf::OwnedArray<theme::HouseButton> versions;
    kf::OwnedArray<theme::Slider> sends;
    kf::ui::Motion sendsOpen { *this, -1.0f, [this] { resized(); repaint(); } };   // how many there's room for: one added opens, one gone closes up (0207)
    float meter[2] {}, rms[2] {};
    float held = 0;
    double cpu = 0;
    Project before;
    uikf::Children jucePart { *this };
};

//==============================================================================
LoudnessPanel::LoudnessPanel (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Loudness");
    jucePart.add (reset);
    reset.onClick = [this]
    {
        if (auto* f = c.engine.fader (c.project.master.id)) f->resetLoudness = true;
        history.clear();
        heldPeak = -100;
    };
}

void LoudnessPanel::tick()
{
    if (auto* f = c.engine.fader (c.project.master.id))
    {
        const auto& meter = f->loudnessMeter;
        m = meter.momentary(); s = meter.shortTerm(); i = meter.integrated();
        lra = meter.range(); tp = meter.truePeakDb(); corr = meter.correlation();
        heldPeak = kf::largest (heldPeak, (float) tp);
        if (c.engine.isPlaying())
        {
            history.push_back ((float) s);
            if (history.size() > 600) history.erase (history.begin());   // a minute at ten a second
        }
    }
    repaint();
}

void LoudnessPanel::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.setColour (theme::sunken);
    g.fillRoundedRectangle (uikf::area (*this).toFloat(), 5.0f);
    auto r = uikf::area (*this).reduced (theme::px (10), theme::px (8));
    g.setColour (theme::text);
    g.setFont (theme::font (theme::bodyPoints, true));
    g.drawText ("Loudness", r.removeFromTop (theme::px (20)), kf::draw::centredLeft, false);
    r.removeFromTop (theme::px (4));
    auto value = [] (double v, int places = 1) { return v <= -99.0 ? ui::u8 ("\xe2\x80\x94") : ui::number (v, places); };
    struct Line { const char* name; kf::String text; const char* unit; };
    const Line lines[] {
        { "Momentary", value (m), "LUFS" }, { "Short-term", value (s), "LUFS" }, { "Integrated", value (i), "LUFS" },
        { "Range", value (lra), "LU" }, { "True peak", value (heldPeak), "dBTP" }, { "Correlation", kf::String (corr, 2), "" },
    };
    for (auto& line : lines)
    {
        auto row = r.removeFromTop (theme::px (20));
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (line.name, row, kf::draw::centredLeft, false);
        g.setColour (kf::String (line.name) == "True peak" && heldPeak > -1.0f ? theme::warnText : theme::text);
        g.setFont (theme::font (theme::bodyPoints, true));
        const bool none = line.text == ui::u8 ("\xe2\x80\x94");
        g.drawText (line.text + (kf::String (line.unit).isEmpty() || none ? kf::String() : " " + kf::String (line.unit)), row, kf::draw::centredRight, false);
    }
    // Correlation: a bar from -1 to +1; left of centre is out of phase.
    r.removeFromTop (theme::px (4));
    auto bar = r.removeFromTop (theme::px (8)).toFloat();
    g.setColour (theme::roll);
    g.fillRoundedRectangle (bar, 3.0f);
    g.setColour (theme::rule);
    g.fillRect (bar.getCentreX(), bar.getY(), 1.0f, bar.getHeight());
    const float cx = bar.getX() + bar.getWidth() * (float) (corr + 1.0) * 0.5f;
    g.setColour (corr < 0 ? theme::warn : theme::control);
    g.fillRect (kf::draw::Rect (kf::smallest (cx, bar.getCentreX()), bar.getY() + 1, std::abs (cx - bar.getCentreX()), bar.getHeight() - 2));

    // The short-term history, against lines at -14 (streaming) and -23 (broadcast).
    r.removeFromTop (theme::px (8));
    auto graph = r.withTrimmedBottom (theme::px (36)).toFloat();
    if (graph.getHeight() < 30) return;
    g.setColour (theme::roll);
    g.fillRect (graph);
    auto yOf = [&] (float lufs) { return graph.getBottom() - (kf::limit (-40.0f, 0.0f, lufs) + 40.0f) / 40.0f * graph.getHeight(); };
    g.setFont (theme::font (theme::smallPoints));
    for (float ref : { -14.0f, -23.0f })
    {
        g.setColour (theme::rule);
        g.fillRect (graph.getX(), yOf (ref), graph.getWidth(), 1.0f);
        g.setColour (theme::textSecondary);
        g.drawText (kf::String ((int) ref), graph.withY (yOf (ref) - 13).withHeight (12).toNearestInt(), kf::draw::topRight, false);
    }
    if (history.size() > 1)
    {
        kf::draw::Path p;
        const float step = graph.getWidth() / 600.0f;
        float x = graph.getRight() - step * (float) history.size();
        bool started = false;
        for (float v : history)
        {
            if (v > -70.0f) { if (! started) { p.startNewSubPath (x, yOf (v)); started = true; } else p.lineTo (x, yOf (v)); }
            x += step;
        }
        g.setColour (theme::control);
        g.strokePath (p, kf::draw::Stroke (1.5f));
    }
}

void LoudnessPanel::resized()
{
    reset.setBounds (uikf::area (*this).reduced (theme::px (10), theme::px (8)).removeFromBottom (theme::px (28)).removeFromLeft (reset.idealWidth()));
}

//==============================================================================
Mixer::Mixer (Controller& ctrl) : c (ctrl), loudness (ctrl)
{
    add (loudness);
    describe (kf::ui::Role::none, "Mixer");
    jucePart.add (viewport);
    viewport.setViewedComponent (&strip);
    viewport.setScrollBarsShown (false, true);
    c.addChangeListener (this);
    rebuild();
    startTimer (1000 / 24);
}

Mixer::~Mixer() { c.removeChangeListener (this); }

void Mixer::rebuild()
{
    // The strips already made are kept, by track: adding one track to thousands makes one strip (0175).
    std::map<Id, std::unique_ptr<Strip>> kept;
    std::map<Id, float> wereAt;
    for (auto* x : strips) if (x->parent() == &strip) wereAt[x->id] = x->bounds().x;
    while (! strips.isEmpty())
    {
        std::unique_ptr<Strip> s (strips.removeAndReturn (strips.size() - 1));
        if (auto* p = s->parent()) p->remove (*s);   // the master and Cue's beside the viewport, the rest in it
        const Id id = s->id;
        if (id != c.project.master.id) kept[id] = std::move (s);
    }
    shape.clear();
    shape.preallocateBytes (c.project.tracks.size() * 24 + 64);
    const auto take = [&] (const Track& t) -> Strip*
    {
        auto it = kept.find (t.id);
        if (it != kept.end()) { auto* s = it->second.release(); kept.erase (it); stale.insert (t.id); return s; }
        return new Strip (c, t.id);
    };
    for (auto& t : c.project.tracks)
    {
        if (t.hidden) continue;
        strip.add (*strips.add (take (t)));
        shape << (std::int64_t) t.id << (int) t.sends.size() << ",";
    }
    // The master, and the Cue track after it (decision 0051), stay in sight
    // beside the loudness, however many tracks scroll (the UAT: the master's
    // strip had gone past the end, its meter with it).
    jucePart.add (*strips.add (new Strip (c, c.project.master.id)));
    for (auto& t : c.project.cue) { jucePart.add (*strips.add (take (t))); shape << "cue"; }
    kept.clear();   // tracks gone
    for (auto* s : strips) s->onChosen = [this] (Id id, kf::ui::Modifiers mods) { choose (id, mods); };
    std::set<Id> now, before;
    for (auto* s : strips) if (s->parent() == &strip) now.insert (s->id);
    for (auto& [id, x] : wereAt) before.insert (id);
    if (now != before)
    {
        arriving.clear();
        slidFrom = std::move (wereAt);
        const bool another = before.empty() || (! c.history.canUndo() && ! c.history.canRedo());   // another song: nothing slides
        if (! another) for (auto id : now) if (! before.count (id)) arriving.insert (id);
        slide.jump (another ? 1.0f : 0.0f);
        slide.to (1.0f, theme::style::slide);
    }
    resized();
    for (auto* s : strips) if (stale.count (s->id) && inSight (*s)) { s->update(); stale.erase (s->id); }
}

bool Mixer::inSight (const Strip& s) const
{
    if (s.parent() != &strip) return true;   // the master and Cue, always
    const auto seen = viewport.getViewArea();
    const auto b = s.bounds().getSmallestIntegerContainer();
    return b.getRight() >= seen.getX() && b.getX() <= seen.getRight();
}

void Mixer::changeListenerCallback (kf::ChangeBroadcaster*)
{
    // Room made first: JUCE's String grew by exactly what's added, copying itself
    // each time, and thousands of tracks made that the mixer's slowest part (0175).
    kf::String s;
    s.preallocateBytes (c.project.tracks.size() * 24 + 64);
    for (auto& t : c.project.tracks) if (! t.hidden) s << (std::int64_t) t.id << (int) t.sends.size() << ",";
    for (auto& t : c.project.cue) { (void) t; s << "cue"; }
    if (s != shape) rebuild();
    else
        for (auto* x : strips)
        {
            if (inSight (*x)) { x->update(); stale.erase (x->id); }
            else stale.insert (x->id);
        }
    repaint();
}

void Mixer::choose (Id id, kf::ui::Modifiers mods)
{
    // As in the arrangement (decision 0053), in the mixer's own order.
    std::vector<Id> order;
    for (auto* s : strips) order.push_back (s->id);
    c.chooseTrack (id, mods, order);
}

void Mixer::timerCallback()
{
    // Only the strips in sight meter; those scrolled into sight catch up first.
    for (auto* s : strips)
    {
        if (! inSight (*s)) continue;
        if (stale.count (s->id)) { s->update(); stale.erase (s->id); }
        s->tick();
    }
    loudness.tick();
}

void Mixer::paint (kf::draw::Canvas& canvas) { Pen (canvas).fillAll (theme::ground); }

kf::draw::IntRect Mixer::stripShown (Id id) const
{
    for (auto* s : strips)
        if (s->id == id)
        {
            auto r = s->bounds().getSmallestIntegerContainer();   // beside the viewport: in the mixer's own place
            if (s->parent() == &strip)
                r = r.translated (viewport.getX() - viewport.getViewPositionX(), viewport.getY() - viewport.getViewPositionY())
                     .getIntersection (viewport.getBounds());
            return r.getIntersection (uikf::area (*this));
        }
    return {};
}

void Mixer::resized()
{
    auto area = uikf::area (*this).reduced (theme::px (8), theme::px (6));
    uikf::place (loudness, area.removeFromRight (theme::px (220)));
    area.removeFromRight (theme::px (8));
    const int w = theme::px (84);
    const int h = kf::largest (theme::px (200), area.getHeight() - viewport.getScrollBarThickness());
    // The master and Cue strips, from the right; the tracks scroll in what's left.
    std::vector<Strip*> pinned;
    for (auto* s : strips) if (s->parent() != &strip) pinned.push_back (s);
    for (auto it = pinned.rbegin(); it != pinned.rend(); ++it)
    {
        uikf::place (**it, area.removeFromRight (w).withHeight (h));
        area.removeFromRight (theme::px (12));   // each stands apart
    }
    viewport.setBounds (area);
    placeStrips();
}

void Mixer::placeStrips()
{
    const int w = theme::px (84);
    const int h = kf::largest (theme::px (200), getHeight() - theme::px (6) * 2 - viewport.getScrollBarThickness());
    const float t = slide.now();
    int x = 0;
    for (auto* s : strips)
    {
        if (s->parent() != &strip) continue;
        const auto from = slidFrom.find (s->id);
        s->setBounds (t < 1.0f && from != slidFrom.end() ? kf::roundToInt (from->second + ((float) x - from->second) * t) : x, 0, w, h);
        x += w + theme::px (4);
    }
    strip.setSize (kf::largest (x, viewport.getWidth()), h);
}

void Mixer::paintOver (kf::draw::Canvas& canvas)
{
    if (! slide.isMoving()) return;
    Pen g (canvas);
    g.setColour (theme::ground.withAlpha (1.0f - slide.now()));
    for (auto id : arriving) g.fillRect (stripShown (id));
}

} // namespace kal
