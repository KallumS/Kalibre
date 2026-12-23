#include "Maths.h"
#include "OwnedArray.h"
#include "Gain.h"
#include "Mixer.h"
#include "Parts.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "Pen.h"

namespace kal
{

// A track's strip: a panel that says what it shows (kf::ui::Declared, 0209), over its colour, name and meter.
class ChannelStrip : public kf::ui::Declared
{
public:
    ChannelStrip (Controller& ctrl, Id track) : c (ctrl), id (track) { follow(); }

    // The track changed.
    void follow()
    {
        const auto* t = c.project.track (id);
        if (! t) return;
        if (t->isCue()) setTooltip (theme::wrapTip ("The Cue track: after the master. Its plug-ins, volume, pan and mono are heard while you work and never exported."));
        const auto sends = (float) t->sends.size();
        if (sendsOpen.target() < 0.0f) sendsOpen.jump (sends);
        else sendsOpen.to (sends, theme::style::slide);
        if (getWidth() > 0) update();   // else once, when it's placed: thousands are made at once (0175)
        repaint();
    }
    void resized() override { update(); }

    kf::ui::Part shows() override
    {
        using namespace parts;
        const auto* t = c.project.track (id);
        if (! t) return {};
        const int across = getWidth() - 4 * 2;
        const bool master = t->kind == TrackKind::Master, cue = t->isCue();
        const auto px = [] (int n) { return theme::px (n); };

        // Front to back, in a surround mix (decision 0040), beside the pan.
        const bool surround = c.project.surround != SurroundFormat::Stereo && ! master && ! t->isFolder();
        // Sends, as small knobs: one added opens, one gone closes up (0207). Where there isn't the
        // height for a row each, the first is beside the pan and the rest three or four to a row, so
        // the fader keeps its room (UAT 23 December).
        const auto place = sendsPlaced();
        std::vector<Part> sends;
        const auto many = [&] (int from) { return centred (small ("+" + kf::String ((int) t->sends.size() - from)), across / 4, px (14), px (14)); };
        Part knobs = surround ? row ({ centred (panKnob (*t), px (34), px (34), px (40)).wide (across / 2), centred (depthKnob (*t), px (34), px (34), px (40)).rest() })
                   : place.beside ? row ({ centred (panKnob (*t), px (40), px (40), px (40)).wide (across - px (30)), centred (sendKnob (t->sends.front()), px (28), px (28), px (40)).rest() })
                              : centred (panKnob (*t), px (40), px (40), px (40));

        Press mute { "M", "Mute.", [this] { muted(); } };
        mute.on = t->mute;
        mute.title = "Mute";
        const bool solos = ! master && ! cue;
        const int each = (across - 4) / (1 + (solos ? 1 : 0) + (cue ? 0 : 1));
        const auto third = [&] (Press p) { p.switches = true; return button (std::move (p)).inset (1, 1).wide (each); };

        // Versions 1 to 4 (decision 0050): click one to hear it; with several
        // tracks chosen, each of them that has it switches.
        std::vector<Part> four;
        const int side = kf::smallest (px (22) - 2, (across - 3 * 2) / 4);
        if (t->holdsClips())
            for (int i = 0; i < maxVersions; ++i)
            {
                Press p { kf::String (i + 1), "Play version " + kf::String (i + 1) + ". With several tracks chosen (Shift-click the first and the last), they all switch.",
                          [this, i] { version (i); }, i < (int) t->versions.size(), i == t->activeVersion };
                p.title = "Version " + kf::String (i + 1);
                if (i > 0) four.push_back (gap (2));
                four.push_back (button (std::move (p)).wide (side));
            }

        const float open = kf::largest (0.0f, sendsOpen.now());
        if (! place.close)
            for (size_t i = 0; i < t->sends.size(); ++i)
            {
                const int high = kf::roundToInt ((float) px (28) * kf::limit (0.0f, 1.0f, open - (float) i));
                sends.push_back (row ({ space(), sendKnob (t->sends[i]).wide (high), space() }).high (high));
            }
        else
            for (int r = 0, at = place.beside ? 1 : 0; r < place.rows; ++r)
            {
                std::vector<Part> some;
                some.push_back (space());
                for (int k = 0; k < place.each && at < (int) t->sends.size(); ++k, ++at)
                {
                    // The last place says how many more there are, if there isn't room for them all.
                    const bool last = r == place.rows - 1 && k == place.each - 1 && at + 1 < (int) t->sends.size();
                    some.push_back ((last ? many (at) : centred (sendKnob (t->sends[(size_t) at]), kf::smallest (place.high, across / place.each), place.high, place.high)).wide (across / place.each));
                    if (last) at = (int) t->sends.size();
                }
                some.push_back (space());
                sends.push_back (row (std::move (some)).high (place.high));
            }

        // Which argument is worked out first is the compiler's choice: asked before it's given away.
        const bool switches = ! four.empty();
        return column ({ gap (px (22)),   // its name
                         std::move (knobs).high (px (40)),
                         row ({ third (std::move (mute)),
                                when (solos, third (switched ("S", "Solo.", "Solo", &Track::solo, t->solo))),
                                when (! cue, third (switched (ui::u8 ("\xc3\x98"), "Invert the polarity.", "Invert Polarity", &Track::phaseInvert, t->phaseInvert))) }).high (px (24)),
                         button (switched ("Mono", cue ? "Mono, heard only: exports stay stereo." : "Mono: both sides play the two mixed together.", "Mono", &Track::mono, t->mono)).inset (1, 1).high (px (22)),
                         when (switches, centred (row (std::move (four)), side * 4 + 3 * 2, side, px (22)).high (px (22))),
                         column (std::move (sends)).high (place.total),
                         row ({ faderOf (*t).rest(), gap (px (12)) }).rest(),   // the meter beside it
                         gap (px (16)) });   // the CPU reading
    }

    kf::draw::IntRect room() const override { return kf::draw::IntRect (0, 0, getWidth(), getHeight()).reduced (4); }

    // Option-click on any button adds the track to the selection instead (decision 0053).
    parts::Press switched (const kf::String& words, const kf::String& tip, const kf::String& name, bool Track::* which, bool on)
    {
        parts::Press p { words, tip, [this, which, step = name == "Invert Polarity" ? kf::String ("Polarity") : name]
        {
            if (c.optionAdds (id)) return;
            c.apply (step, [this, which] (Project& pr) { if (auto* t = pr.track (id)) t->*which = ! (t->*which); });
        } };
        p.title = name;
        p.on = on;
        p.switches = true;
        return p;
    }

    void muted()
    {
        if (c.optionAdds (id)) return;
        c.apply ("Mute", [this] (Project& p) { if (auto* t = p.track (id)) t->mute = ! t->mute; });
        c.touchedMix (id, AutoTarget::Kind::Mute, "Mute");
        AutoTarget a;
        a.kind = AutoTarget::Kind::Mute;
        const bool on = c.project.track (id) && c.project.track (id)->mute;
        c.writeAutomation (id, a, on ? 1.0 : 0.0, 1);
        c.writeAutomation (id, a, on ? 1.0 : 0.0, 2);
    }

    void version (int i)
    {
        if (c.optionAdds (id)) return;
        const auto& sel = c.selectedTracks;
        const bool many = sel.size() > 1 && std::find (sel.begin(), sel.end(), id) != sel.end();
        c.chooseVersion (many ? sel : std::vector<Id> { id }, i);
    }

    // The volume or the pan: moved while playing, it writes automation (Touch, Latch, Write, Trim).
    parts::Part mixKnob (parts::Knob k, AutoTarget::Kind kind, double Track::* which)
    {
        AutoTarget target;
        target.kind = kind;
        const auto along = [least = k.least, range = k.most - k.least] (double v) { return (v - least) / range; };
        k.onStart = [this, kind, target, along, which, name = k.title]
        {
            before = c.project;
            c.touchedMix (id, kind, name);
            if (const auto* t = c.project.track (id)) c.writeAutomation (id, target, along (t->*which), 1);
        };
        k.onMove = [this, target, along, which] (double v, bool held)
        {
            if (auto* t = c.project.track (id))
            {
                t->*which = v;
                if (auto* f = c.engine.fader (id)) { f->volumeDb = (float) t->volumeDb; f->pan = (float) t->pan; }
            }
            c.dirty = true;
            if (held) c.writeAutomation (id, target, along (v), 0);
        };
        k.onEnd = [this, target, along, which]
        {
            if (! (before == c.project)) c.history.push (before, "Mix");
            if (const auto* t = c.project.track (id)) c.writeAutomation (id, target, along (t->*which), 2);
            c.refresh();
        };
        return parts::knob (std::move (k));
    }

    parts::Part faderOf (const Track& t)
    {
        parts::Knob k;
        k.style = theme::Slider::LinearVertical;
        k.least = -60.0; k.most = 6.0; k.step = 0.1; k.middle = -12.0;
        k.value = t.volumeDb;
        k.title = "Volume";
        k.unit = " dB";
        k.boxWide = theme::px (60);
        k.boxHigh = theme::px (16);
        return mixKnob (std::move (k), AutoTarget::Kind::Volume, &Track::volumeDb).named ("volume");
    }

    parts::Part panKnob (const Track& t)
    {
        parts::Knob k;
        k.least = -1.0;
        k.value = t.pan;
        k.title = "Pan";
        k.tip = "Pan. Double-click for the centre.";
        return mixKnob (std::move (k), AutoTarget::Kind::Pan, &Track::pan).named ("pan");
    }

    parts::Part depthKnob (const Track& t)
    {
        parts::Knob k;
        k.least = -1.0;
        k.home = 1.0;
        k.value = t.frontBack;
        k.title = "Front to Back";
        k.tip = "Where the track is from front (right) to back (left) in the surround mix. Pan is left to right.";
        k.onStart = [this] { before = c.project; };
        k.onMove = [this] (double v, bool)
        {
            if (auto* tr = c.project.track (id)) tr->frontBack = v;
            if (auto* f = c.engine.fader (id)) f->frontBack = (float) v;
            c.dirty = true;
        };
        k.onEnd = [this] { if (! (before == c.project)) c.history.push (before, "Surround Position"); c.refresh(); };
        return parts::knob (std::move (k)).named ("depth");
    }

    parts::Part sendKnob (const Send& s)
    {
        parts::Knob k;
        k.least = -60.0; k.most = 6.0; k.step = 0.1;
        k.goesHome = false;
        k.value = s.gainDb;
        const auto* to = c.project.track (s.target);
        k.title = k.tip = "Send to " + kf::String (to ? to->name : "?");
        AutoTarget target;
        target.kind = AutoTarget::Kind::SendLevel;
        target.send = s.target;
        const auto along = [] (double v) { return (v + 60.0) / 66.0; };
        const auto now = [this, to = s.target]() -> double
        {
            if (const auto* t = c.project.track (id)) for (auto& x : t->sends) if (x.target == to) return x.gainDb;
            return 0.0;
        };
        k.onStart = [this, target, along, now] { before = c.project; c.writeAutomation (id, target, along (now()), 1); };
        k.onMove = [this, target, along, to = s.target] (double v, bool held)
        {
            if (auto* t = c.project.track (id)) for (auto& x : t->sends) if (x.target == to) x.gainDb = v;
            if (held) c.writeAutomation (id, target, along (v), 0);
            c.refresh();
        };
        k.onEnd = [this, target, along, now] { if (! (before == c.project)) c.history.push (before, "Send"); c.writeAutomation (id, target, along (now()), 2); };
        return parts::knob (std::move (k)).named ("send " + std::to_string (s.target));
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
        g.setColour (theme::trackColour (t->colour));
        g.fillRect (uikf::area (*this).removeFromTop (3).reduced (4, 0));
        g.setColour (theme::text);
        g.setFont (theme::font (theme::smallPoints, true));
        g.drawFittedText (kf::String (t->name), uikf::area (*this).removeFromTop (theme::px (22)).reduced (4, 2), kf::draw::centred, 1);
        // The meter, beside the fader.
        auto m = meterArea();
        g.setColour (theme::roll);
        g.fillRect (m);
        const auto shown = metered (m.getHeight());
        metersDrawn = shown;
        for (int ch = 0; ch < 2; ++ch)
        {
            auto bar = m.withWidth (m.getWidth() / 2).translated (ch * m.getWidth() / 2, 0).reduced (1, 0);
            const auto filled = bar.withTop (bar.getBottom() - shown.peak[ch]);
            g.setColour (shown.colour[ch] == 2 ? theme::warn : shown.colour[ch] == 1 ? theme::meterAmber : theme::meterGreen);
            g.fillRect (filled);
            // RMS (decision 0038): the average level, a light line across the peak bar.
            if (shown.average[ch] >= 0)
            {
                g.setColour (theme::playhead);
                g.fillRect (bar.getX(), bar.getBottom() - shown.average[ch], bar.getWidth(), 2);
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
        if (shown.clipped)
        {
            // Clipping: red mark at the top of the meter (a shape too: it fills the top cell).
            g.setColour (theme::warn);
            g.fillRect (m.withHeight (4));
        }
    }

    // What the meter shows, in points: drawn again only when it's different (UAT 23 December).
    struct Metered
    {
        int peak[2] {}, average[2] { -1, -1 }, colour[2] {};
        bool clipped = false;
        bool operator== (const Metered&) const = default;
    };
    Metered metered (int high) const
    {
        const auto level = [] (float peak) { return kf::limit (0.0f, 1.0f, (kf::audio::gainToDecibels (peak, -60.0f) + 60.0f) / 66.0f); };
        Metered m;
        for (int ch = 0; ch < 2; ++ch)
        {
            m.peak[ch] = kf::roundToInt ((float) high * level (meter[ch]));
            const float db = kf::audio::gainToDecibels (meter[ch], -60.0f);
            m.colour[ch] = db > -0.1f ? 2 : db > -6.0f ? 1 : 0;
            if (const float a = level (rms[ch]); a > 0.0f) m.average[ch] = kf::roundToInt ((float) high * a);
        }
        m.clipped = held > 1.0f;
        return m;
    }
    Metered metersDrawn;

    kf::draw::IntRect meterArea() const
    {
        auto r = uikf::area (*this).reduced (4).withTrimmedTop (topHeight());
        r.removeFromBottom (theme::px (32));
        return r.removeFromRight (theme::px (10));
    }

    // Name, pan, the buttons and the versions: what's above the sends.
    int fixedHeight() const
    {
        const auto* t = c.project.track (id);
        const bool hasVersions = t && t->holdsClips();
        return theme::px (22) + theme::px (40) + theme::px (24) + theme::px (22) + (hasVersions ? theme::px (22) : 0);
    }
    int topHeight() const { return fixedHeight() + sendsPlaced().total; }

    // Where the sends go in the height there is: a row each, or close together.
    struct SendsPlaced
    {
        bool close = false, beside = false;   // beside: the first is beside the pan
        int rows = 0, each = 3, high = 0, total = 0;   // each: so many to a row
    };
    SendsPlaced sendsPlaced() const
    {
        SendsPlaced p;
        const auto* t = c.project.track (id);
        const int n = t ? (int) t->sends.size() : 0;
        const float open = kf::largest (0.0f, sendsOpen.now());
        p.total = kf::roundToInt (open * (float) theme::px (28));
        // The fader: its box, and no less than this of it to move along.
        const int room = getHeight() - 4 * 2 - fixedHeight() - theme::px (16) - theme::px (16 + 44);
        if (n == 0 || n * theme::px (28) <= room) return p;
        p.close = true;
        p.beside = c.project.surround == SurroundFormat::Stereo || t->isFolder();
        const int left = n - (p.beside ? 1 : 0);
        const int least = theme::px (15);
        const int most = kf::largest (p.beside ? 0 : 1, room / least);
        if (left > most * 3) p.each = 4;
        p.rows = kf::smallest ((left + p.each - 1) / p.each, most);
        p.high = p.rows > 0 ? kf::limit (least, theme::px (28), room / p.rows) : 0;
        p.total = kf::roundToInt ((float) (p.rows * p.high) * kf::limit (0.0f, 1.0f, open / (float) n));
        return p;
    }

    void tick()
    {
        // Come into sight: what's been waiting since it was last seen is old (UAT 23 December).
        if (! std::exchange (seen, true))
            if (auto* f = c.engine.fader (id)) for (int ch = 0; ch < 2; ++ch) { f->takePeak (ch); meter[ch] = 0; }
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
        const auto shown = [] (double x) { return kf::roundToInt (x * (x < 0.1 ? 1000.0 : 100.0)); };   // as it's written
        if (shown (now) != shown (cpu)) { cpu = now; repaint(); }
        const auto m = meterArea().expanded (2);
        if (! (metered (meterArea().getHeight()) == metersDrawn)) repaint (m.getX(), m.getY(), m.getWidth(), m.getHeight());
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
    kf::ui::Motion sendsOpen { *this, -1.0f, [this] { if (getWidth() > 0) update(); repaint(); } };   // how many there's room for (0207)
    float meter[2] {}, rms[2] {};
    float held = 0;
    bool seen = false;   // in sight at the last look
    double cpu = 0;
    Project before;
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
        repaint();
    };
}

void LoudnessPanel::tick()
{
    if (std::exchange (songSeen, c.songsOpened) != c.songsOpened) { history.clear(); repaint(); }   // another song's
    const auto reads = [this] { return std::array { kf::roundToInt (m * 10), kf::roundToInt (s * 10), kf::roundToInt (i * 10), kf::roundToInt (lra * 10), kf::roundToInt (tp * 10), kf::roundToInt (corr * 100) }; };
    const auto before = reads();
    bool more = false;
    if (auto* f = c.engine.fader (c.project.master.id))
    {
        const auto& meter = f->loudnessMeter;
        m = meter.momentary(); s = meter.shortTerm(); i = meter.integrated();
        lra = meter.range(); tp = meter.truePeakDb(); corr = meter.correlation();
        if (c.engine.isPlaying())
        {
            more = true;
            history.push_back ((float) s);
            if (history.size() > 600) history.erase (history.begin());   // a minute at ten a second
        }
    }
    if (more || reads() != before) repaint();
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
        { "Range", value (lra), "LU" }, { "True peak", value (tp), "dBTP" }, { "Correlation", kf::String (corr, 2), "" },
    };
    for (auto& line : lines)
    {
        auto row = r.removeFromTop (theme::px (20));
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (line.name, row, kf::draw::centredLeft, false);
        g.setColour (kf::String (line.name) == "True peak" && tp > -1.0 ? theme::warnText : theme::text);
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
    for (auto* s : strips) if (stale.count (s->id) && inSight (*s)) { s->follow(); stale.erase (s->id); }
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
    if (std::exchange (songSeen, c.songsOpened) != c.songsOpened) viewport.setViewPosition (0, 0);   // another song's first strip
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
            if (inSight (*x)) { x->follow(); stale.erase (x->id); }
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
        if (! inSight (*s)) { s->seen = false; continue; }
        if (stale.count (s->id)) { s->follow(); stale.erase (s->id); }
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

Id Mixer::stripIdOf (const kf::ui::View& v) const
{
    for (auto* s : strips) if (s == &v) return s->id;
    return 0;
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
