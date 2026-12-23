// The Clip Launcher's window (decision 0152): a grid of clips, a button over
// each column and beside each row, and on each clip. Lit in the accent when
// on; a line along a playing clip shows where in it the song is.
#include "Maths.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "ClipLauncherDevice.h"
#include "Uikf.h"
#include "OwnTypes.h"

#include "Platform.h"
#include "Lively.h"
#include "Theme.h"
#include "Pen.h"

namespace kal
{

namespace
{
kf::String lengthText (double beats)
{
    if (std::abs (beats - std::round (beats)) > 1e-6) return kf::String (beats, 2) + " beats";
    const int b = (int) std::round (beats);
    if (b % 4 == 0) return kf::String (b / 4) + (b == 4 ? " bar" : " bars");
    return kf::String (b) + (b == 1 ? " beat" : " beats");
}
kf::String columnName (int c) { return kf::String (c + 1); }
kf::String rowName (int r) { return kf::String::charToString ((char32_t) ('A' + r)); }

// Kalibre's own view (kf::ui, 0197 layer 2), in the device's window (below).
class ClipLauncherView : public kf::ui::View, public kf::ui::DropTarget, public kf::ui::FileDropTarget, private kf::Timer
{
public:
    // A clip's whole name and length where the pointer rests: in a short rack a long name is cut.
    kf::String getTooltip() const override { return tipAt (lastMouse); }
    kf::String tipAt (kf::draw::IntPoint at) const
    {
        const auto h = hitAt (at);
        if (h.kind == Hit::Cell)
        {
            const auto& s = proc.grid().at (h.column, h.row);
            return s.empty() ? kf::String ("Drag a sample or a clip here, or click to choose a sound.")
                             : kf::String (s.name) + ", " + lengthText (s.beats) + (s.on ? ". Plays with the song: click to stop it." : ". Click to play it with the song.");
        }
        if (h.kind == Hit::Column) return "Column " + columnName (h.column) + ": click for all its clips on or off.";
        if (h.kind == Hit::Row) return "Row " + rowName (h.row) + ": click for all its clips on or off.";
        return isShort() ? about() : kf::String();
    }
    explicit ClipLauncherView (ClipLauncherProcessor& p) : proc (p)
    {
        describe (kf::ui::Role::none, "Clip Launcher");
        proc.onGridChanged = [this, alive = alive] { if (*alive) repaint(); };
        startTimerHz (20);
    }

    static kf::String about()
    {
        return "Drag in samples, or clips from the arrangement. Click a clip, a column's number or a row's letter to choose what plays with the song; "
               + kf::String (ui::words().option) + ui::words().join + "click a number or letter to play only that.";
    }

    ~ClipLauncherView() override { *alive = false; proc.onGridChanged = nullptr; }

    //==========================================================================
    // Where things are.
    // Where it's short, as in the rack at its usual height, the rows have it all: the words above are
    // its tip alone, and the columns' numbers and the edges close up (UAT 23 December).
    bool isShort() const { return getHeight() < theme::px (16 + 34 + 26) + kf::largest (1, proc.grid().rows) * theme::px (24); }
    kf::draw::IntRect gridArea() const
    {
        if (isShort()) return uikf::area (*this).reduced (theme::px (8), theme::px (3));
        return uikf::area (*this).reduced (theme::px (8)).withTrimmedTop (theme::px (34));
    }
    int headerWidth() const { return theme::px (34); }
    int headerHeight() const { return theme::px (isShort() ? 18 : 26); }
    int between() const { return isShort() ? 1 : 2; }
    kf::draw::IntRect columnHeader (int c) const
    {
        const auto g = gridArea();
        const int w = (g.getWidth() - headerWidth()) / kf::largest (1, proc.grid().columns);
        return { g.getX() + headerWidth() + c * w, g.getY(), w, headerHeight() };
    }
    kf::draw::IntRect rowHeader (int r) const
    {
        const auto g = gridArea();
        const int h = (g.getHeight() - headerHeight()) / kf::largest (1, proc.grid().rows);
        return { g.getX(), g.getY() + headerHeight() + r * h, headerWidth(), h };
    }
    kf::draw::IntRect cell (int c, int r) const
    {
        const auto col = columnHeader (c), row = rowHeader (r);
        return { col.getX(), row.getY(), col.getWidth(), row.getHeight() };
    }
    struct Hit { enum Kind { None, Column, Row, Cell } kind = None; int column = -1, row = -1; };
    Hit hitAt (kf::draw::IntPoint p) const
    {
        const auto& g = proc.grid();
        for (int c = 0; c < g.columns; ++c) if (columnHeader (c).contains (p)) return { Hit::Column, c, -1 };
        for (int r = 0; r < g.rows; ++r) if (rowHeader (r).contains (p)) return { Hit::Row, -1, r };
        for (int c = 0; c < g.columns; ++c)
            for (int r = 0; r < g.rows; ++r)
                if (cell (c, r).contains (p)) return { Hit::Cell, c, r };
        return {};
    }

    //==========================================================================
    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.fillAll (theme::sunken);
        const auto& grid = proc.grid();
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        if (! isShort())
            g.drawFittedText (about(), uikf::area (*this).reduced (theme::px (8)).removeFromTop (theme::px (28)),
                          kf::draw::centredLeft, 2);

        auto header = [&] (kf::draw::IntRect r, const kf::String& name, launcher::Lit lit)
        {
            const auto box = r.reduced (between()).toFloat();
            const bool all = lit == launcher::Lit::All;
            g.setColour (all ? theme::accent : lit == launcher::Lit::Empty ? theme::raised : theme::control);
            g.fillRoundedRectangle (box, 4.0f);
            if (lit == launcher::Lit::Some)
            {
                g.setColour (theme::accent);
                g.drawRoundedRectangle (box.reduced (1.0f), 4.0f, 2.0f);
            }
            g.setColour (lit == launcher::Lit::Empty ? theme::textSecondary : theme::ink);
            g.setFont (theme::font (theme::bodyPoints, true));
            g.drawText (name, r, kf::draw::centred, false);
        };
        for (int c = 0; c < grid.columns; ++c) header (columnHeader (c), columnName (c), launcher::state (grid, launcher::Line::Column, c));
        for (int r = 0; r < grid.rows; ++r) header (rowHeader (r), rowName (r), launcher::state (grid, launcher::Line::Row, r));

        const bool playing = proc.songPlaying();
        for (int c = 0; c < grid.columns; ++c)
            for (int r = 0; r < grid.rows; ++r)
            {
                const auto& s = grid.at (c, r);
                auto box = cell (c, r).reduced (between()).toFloat();
                const bool over = dropping && dropAt.column == c && dropAt.row == r;
                if (s.empty())
                {
                    g.setColour (theme::lane);
                    g.fillRoundedRectangle (box, 4.0f);
                    g.setColour (over ? theme::control : theme::rule);
                    g.drawRoundedRectangle (box.reduced (0.5f), 4.0f, over ? 2.0f : 1.0f);
                    continue;
                }
                g.setColour (s.on ? theme::accent : theme::raised);
                g.fillRoundedRectangle (box, 4.0f);
                if (over)
                {
                    g.setColour (theme::control);
                    g.drawRoundedRectangle (box.reduced (1.0f), 4.0f, 2.0f);
                }
                auto words = box.toNearestInt().reduced (theme::px (6), isShort() ? 0 : theme::px (3));
                const kf::String length = proc.loaded (c, r) ? lengthText (s.beats) : kf::String ("Can't Be Read");
                if (words.getHeight() >= theme::px (28))
                {
                    g.setColour (s.on ? theme::ink : theme::text);
                    g.setFont (theme::font (theme::smallPoints, true));
                    g.drawFittedText (kf::String (s.name), words.removeFromTop (words.getHeight() / 2), kf::draw::bottomLeft, 1, 1.0f);
                    g.setColour (s.on ? theme::ink : theme::textSecondary);
                    g.setFont (theme::font (theme::smallPoints));
                    g.drawFittedText (length, words, kf::draw::topLeft, 1);
                }
                else
                {
                    // Too short for two lines: the name, its length at the right.
                    g.setFont (theme::font (theme::smallPoints));
                    const int lw = kf::smallest (words.getWidth() / 2, kf::draw::textWidthInt (length, g.getCurrentFont()) + theme::px (4));
                    g.setColour (s.on ? theme::ink : theme::textSecondary);
                    g.drawFittedText (length, words.removeFromRight (lw), kf::draw::centredRight, 1, 1.0f);
                    g.setColour (s.on ? theme::ink : theme::text);
                    g.setFont (theme::font (theme::smallPoints, true));
                    g.drawFittedText (kf::String (s.name), words, kf::draw::centredLeft, 1, 1.0f);
                }
                // Where in it the song is.
                if (s.on && playing)
                {
                    const float x = box.getX() + box.getWidth() * (float) launcher::placeIn (proc.songPpq(), s.beats);
                    g.setColour (theme::ink);
                    g.fillRect (kf::draw::Rect (box.getX(), box.getBottom() - 3.0f, x - box.getX(), 2.0f));
                }
            }
        passing.paint (canvas);
    }


    //==========================================================================
    void mouseMove (const kf::ui::Mouse& m) override { lastMouse = uikf::Event (m).getPosition(); }
    void mouseDown (const kf::ui::Mouse& mouse) override
    {
        const uikf::Event e (mouse);
        const auto hit = hitAt (e.getPosition());
        if (hit.kind == Hit::None) return;
        if (hit.kind == Hit::Cell)
        {
            const auto& s = proc.grid().at (hit.column, hit.row);
            if (e.mods.isPopupMenu()) { slotMenu (hit.column, hit.row); return; }
            if (s.empty()) { chooseFile (hit.column, hit.row); return; }
            change (s.on ? "Clip Off" : "Clip On", [hit] (launcher::Grid& g) { launcher::toggleSlot (g, hit.column, hit.row); });
            return;
        }
        const auto line = hit.kind == Hit::Column ? launcher::Line::Column : launcher::Line::Row;
        const int index = hit.kind == Hit::Column ? hit.column : hit.row;
        const kf::String what = hit.kind == Hit::Column ? "Column " + columnName (index) : "Row " + rowName (index);
        if (e.mods.isPopupMenu()) { lineMenu (line, index, what); return; }
        if (e.mods.isAltDown()) { change ("Only " + what, [line, index] (launcher::Grid& g) { launcher::only (g, line, index); }); return; }
        change (what + (launcher::state (proc.grid(), line, index) == launcher::Lit::All ? " Off" : " On"),
                [line, index] (launcher::Grid& g) { launcher::toggle (g, line, index); });
    }

    void lineMenu (launcher::Line line, int index, const kf::String& what)
    {
        kf::ui::Menu m;
        const auto lit = launcher::state (proc.grid(), line, index);
        m.addItem ("All On", lit != launcher::Lit::Empty && lit != launcher::Lit::All,
                   false, [this, line, index] { change ("All On", [line, index] (launcher::Grid& g) { launcher::toggle (g, line, index); if (launcher::state (g, line, index) != launcher::Lit::All) launcher::toggle (g, line, index); }); });
        m.addItem ("All Off", lit == launcher::Lit::Some || lit == launcher::Lit::All, false,
                   [this, line, index] { change ("All Off", [line, index] (launcher::Grid& g) { if (launcher::state (g, line, index) != launcher::Lit::All) launcher::toggle (g, line, index); launcher::toggle (g, line, index); }); });
        m.addItem ("Only " + what, lit != launcher::Lit::Empty, false, [this, line, index, what] { change ("Only " + what, [line, index] (launcher::Grid& g) { launcher::only (g, line, index); }); });
        uikf::show (m);
    }

    void slotMenu (int column, int row)
    {
        const auto& s = proc.grid().at (column, row);
        kf::ui::Menu m;
        m.addItem (kf::String (ui::u8 ("Choose a Sound\xe2\x80\xa6")), [this, column, row] { chooseFile (column, row); });
        if (! s.empty())
        {
            kf::ui::Menu length;
            for (double b : { 1.0, 2.0, 4.0, 8.0, 16.0, 32.0, 64.0 })
                length.addItem (lengthText (b), true, std::abs (s.beats - b) < 1e-6,
                                [this, column, row, b] { change ("Clip Length", [column, row, b] (launcher::Grid& g) { g.at (column, row).beats = b; }); });
            m.addSubMenu ("Length", length);
            kf::ui::Menu volume;
            for (double db : { 6.0, 3.0, 0.0, -3.0, -6.0, -12.0, -18.0 })
                volume.addItem ((db > 0 ? "+" : "") + kf::String ((int) db) + " dB", true, std::abs (s.gainDb - db) < 0.05,
                                [this, column, row, db] { change ("Clip Volume", [column, row, db] (launcher::Grid& g) { g.at (column, row).gainDb = db; }); });
            m.addSubMenu ("Volume", volume);
            const kf::File f (kf::String (s.file));
            m.addItem (kf::String (ui::words().showInFiles), f.exists(), false, [f] { f.revealToUser(); });
            m.addSeparator();
            m.addItem ("Remove", [this, column, row] { change ("Remove a Clip", [column, row] (launcher::Grid& g) { g.at (column, row) = {}; }); });
        }
        uikf::show (m);
    }

    void chooseFile (int column, int row)
    {
        chooser.open ({ kf::ui::FilePanel::Kind::open, "Choose a sound for the Clip Launcher", {}, "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg" },
                      [this, alive = alive, column, row] (const kf::ui::FilePanel::Chosen& fc)
        {
            if (*alive && fc.getResult().existsAsFile()) proc.dropFile (column, row, fc.getResult().getFullPathName());
        });
    }

    void change (const kf::String& label, std::function<void (launcher::Grid&)> fn)
    {
        auto g = proc.grid();
        fn (g);
        if (g == proc.grid()) return;
        passing.take();
        proc.perform (label, [this, g] { proc.setGrid (g); });
        passing.go();
    }

    //==========================================================================
    // Drops: a sound from the browser or the Finder, a clip from the arrangement.
    static kf::draw::IntPoint pointOf (kf::draw::Point p) { return { kf::roundToInt (p.x), kf::roundToInt (p.y) }; }
    bool interestedInDrag (const kf::ui::DragItem& d) override
    {
        const auto t = kf::String::fromUTF8 (d.description.toRawUTF8());
        return t.startsWith ("file:") || t.startsWith ("clip:");
    }
    void showDrop (kf::draw::IntPoint p)
    {
        const auto h = hitAt (p);
        const Hit next = h.kind == Hit::Cell ? h : Hit {};
        if (! dropping || next.column != dropAt.column || next.row != dropAt.row) { dropping = true; dropAt = next; repaint(); }
    }
    void endDrop() { dropping = false; dropAt = {}; repaint(); }
    void dragEnter (const kf::ui::DragItem& d) override { showDrop (pointOf (d.at)); }
    void dragMove (const kf::ui::DragItem& d) override { showDrop (pointOf (d.at)); }
    void dragExit (const kf::ui::DragItem&) override { endDrop(); }
    void dropped (const kf::ui::DragItem& d) override
    {
        const auto h = hitAt (pointOf (d.at));
        endDrop();
        if (h.kind != Hit::Cell) return;
        passing.take();
        const auto t = kf::String::fromUTF8 (d.description.toRawUTF8());
        if (t.startsWith ("file:")) proc.dropFile (h.column, h.row, t.fromFirstOccurrenceOf ("file:", false, false));
        else if (t.startsWith ("clip:") && ClipLauncherProcessor::dropClip)
            ClipLauncherProcessor::dropClip (proc, (Id) t.fromFirstOccurrenceOf ("clip:", false, false).getLargeIntValue(), h.column, h.row);
        passing.go();
    }
    bool interestedInFiles (const std::vector<kf::String>&) override { return true; }
    void fileDragEnter (const std::vector<kf::String>&, kf::draw::Point p) override { showDrop (pointOf (p)); }
    void fileDragMove (const std::vector<kf::String>&, kf::draw::Point p) override { showDrop (pointOf (p)); }
    void fileDragExit (const std::vector<kf::String>&) override { endDrop(); }
    void filesDropped (const std::vector<kf::String>& files, kf::draw::Point p) override
    {
        const auto h = hitAt (pointOf (p));
        endDrop();
        if (h.kind != Hit::Cell) return;
        // Several files fill the slots down the column from where they're let go.
        int row = h.row;
        passing.take();
        for (auto& f : files)
        {
            if (row >= proc.grid().rows) break;
            proc.dropFile (h.column, row++, f);
        }
        passing.go();
    }

    void timerCallback() override
    {
        const bool playing = proc.songPlaying();
        if (playing || wasPlaying) repaint();
        wasPlaying = playing;
    }

    ClipLauncherProcessor& proc;
    uikf::FilePanels chooser;
    bool dropping = false, wasPlaying = false;
    Hit dropAt;
    theme::Passing passing { *this };   // what plays, chosen (0207)
    kf::draw::IntPoint lastMouse;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
};

// The device's window: Kalibre's own view, filling it.
class ClipLauncherEditor : public DevicePanel
{
public:
    // `held` is the launcher as the engine holds it (its DeviceInstance), `p` the launcher itself.
    ClipLauncherEditor (DeviceInstance& held, ClipLauncherProcessor& p) : DevicePanel (held), view (p)
    {
        add (view);
        setResizable (true, false);
        // Eight by eight, each clip two lines high: its name and its length.
        setSize (theme::px (34) + 8 * theme::px (96) + theme::px (16),
                 theme::px (16) + theme::px (34) + theme::px (26) + 8 * theme::px (36));
    }
    void resized() override { view.setBounds (localBounds()); }

    ClipLauncherView view;   // Kalibre's own view (0197)
};
} // namespace

// Its panel, given to its DeviceInstance by the launcher (so this file is always linked in).
DevicePanel* makeClipLauncherEditor (DeviceInstance& held, ClipLauncherProcessor& p) { return new ClipLauncherEditor (held, p); }

} // namespace kal
