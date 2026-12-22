#include "Maths.h"
#include "PluginManagerView.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "Parts.h"
#include "Pen.h"
#include <set>

namespace kal
{

namespace
{
const char* columnNames[] { "Name", "Maker", "Format", "Kind", "Status", "File" };
const float columnShares[] { 0.24f, 0.15f, 0.07f, 0.09f, 0.19f, 0.26f };

kf::String formatName (const kf::String& f) { return f == "AudioUnit" ? kf::String ("AU") : f; }

kf::String kindOf (const PluginManager& pm, const kf::plugins::Description& d)
{
    const char* role[] { "MIDI Effect", "Instrument", "Audio Effect" };
    kf::String k = role[(int) pm.roleOf (d)];
    // An instrument that sends MIDI is listed with the MIDI effects too (0069).
    if (pm.roleOf (d) == DeviceRole::Instrument && pm.sendsMidi (d)) k << ", Sends MIDI";
    if (pm.filedByHand (d)) k << " (by you)";
    return k;
}

kf::String status (const PluginManagerView::Row& r) { return r.on ? kf::String ("On") : PluginManager::describe (r.reason); }
} // namespace

PluginManagerView::PluginManagerView (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Plug-in Manager");
    list.setModel (this);
    list.setMultipleSelectionEnabled (true);
    list.setTitle ("Plug-ins");
    c.engine.plugins().known().addChangeListener (this);
    c.addChangeListener (this);
    refresh();
}

void PluginManagerView::scanAgain()
{
    std::vector<std::pair<kf::String, kf::String>> files;
    for (auto* r : chosen())
    {
        const std::pair<kf::String, kf::String> f { r->format == "AU" ? kf::String ("AudioUnit") : r->format, r->file };
        if (std::find (files.begin(), files.end(), f) == files.end()) files.push_back (f);
    }
    if (! files.empty()) c.scanPlugins (files);
}

void PluginManagerView::turnOff()
{
    int n = 0;
    std::set<kf::String> seen;
    for (auto* r : chosen())
        if (r->on && seen.count (r->file) == 0)
        {
            seen.insert (r->file);
            c.engine.plugins().turnOff (r->format == "AU" ? kf::String ("AudioUnit") : r->format, r->file);
            ++n;
        }
    if (n > 0) c.say (n == 1 ? "Turned off " + chosen().front()->name + ". Projects that use it open without it."
                             : "Turned off " + kf::String (n) + " plug-ins. Projects that use them open without them.");
    refresh();
}

void PluginManagerView::turnOn()
{
    std::vector<std::pair<kf::String, kf::String>> again;
    for (auto* r : chosen())
    {
        if (r->on) continue;
        if (r->reason == PluginManager::Reason::TurnedOff) c.engine.plugins().turnOn (r->file);
        else again.push_back ({ r->format == "AU" ? kf::String ("AudioUnit") : r->format, r->file });
    }
    if (! again.empty()) c.scanPlugins (again);
    refresh();
}

void PluginManagerView::takePictures()
{
    if (taker && taker->busy()) { taker->stop(); return; }
    // Every plug-in that's on and has no picture: one of each, its formats share it.
    std::vector<kf::plugins::Description> todo;
    for (auto& d : c.engine.plugins().known().getTypes())
        if (! pictures::has (d)) todo.push_back (d);
    if (todo.empty()) { c.say ("Every plug-in has a picture. To take one again, right-click it here and choose Take Its Picture Again."); return; }
    startPictures (std::move (todo));
}

PluginManagerView::~PluginManagerView()
{
    *alive = false;
    taker.reset();
    c.engine.plugins().known().removeChangeListener (this);
    c.removeChangeListener (this);
}

// The controller, or the plug-in list (both Kalibre's own, 0199 layer 6).
void PluginManagerView::changeListenerCallback (kf::ChangeBroadcaster* from)
{
    if (! isShowing()) return;
    if (from == &c) { update(); return; }
    refresh();
}

void PluginManagerView::startPictures (std::vector<kf::plugins::Description> list)
{
    if (taker && taker->busy()) return;
    // One picture each: a plug-in's VST3, AU and CLAP look the same.
    std::vector<kf::plugins::Description> todo;
    std::vector<kf::String> files;
    for (auto& d : list)
        if (kf::addIfNotAlreadyThere (files, pictures::fileFor (d).getFullPathName())) todo.push_back (d);
    double rate = 48000.0;
    if (auto* dev = c.engine.devices().getCurrentAudioDevice()) rate = dev->getCurrentSampleRate();
    // Kept from one run to the next: the plug-ins it's still to let go of go when their time comes.
    if (taker == nullptr) taker = std::make_unique<pictures::Taker> (c.engine.plugins(), rate);
    auto alive = this->alive;
    auto* safe = this;
    taker->start (std::move (todo),
        [safe, alive] (int done, int total, const kf::String& name)
        {
            if (! *alive) return;
            safe->takingNow = kf::String (done) + " of " + kf::String (total) + ": " + name;
            safe->update();
        },
        [safe, alive] (const pictures::Taker::Summary& s)
        {
            if (! *alive) return;
            safe->takingNow = {};
            safe->update();
            kf::String said = s.stopped ? "Stopped taking pictures. " : kf::String();
            said << "Took " << (s.taken == 1 ? kf::String ("a picture of 1 plug-in") : "pictures of " + kf::String (s.taken) + " plug-ins")
                 << (s.taken > 0 ? ": they're in the browser, under each one's name." : kf::String ("."));
            if (s.noWindow > 0) said << " " << s.noWindow << (s.noWindow == 1 ? " has" : " have") << " no window of its own.";
            if (! s.problems.empty()) said << " No picture of " << kf::join (s.problems, "; ") << ".";
            safe->c.say (said, s.failed + s.skipped > 0);
        });
    update();
}

void PluginManagerView::refresh()
{
    std::set<kf::String> keep;
    for (auto* r : chosen()) keep.insert (r->format + "|" + r->file + "|" + r->name);

    auto& pm = c.engine.plugins();
    std::vector<Row> all;
    for (auto& d : pm.known().getTypes())
        all.push_back ({ d.name, d.manufacturerName, formatName (d.pluginFormatName), kindOf (pm, d), d.fileOrIdentifier, true, {}, {}, d, pm.roleOf (d), pm.sendsMidi (d) });
    for (auto& b : pm.blocked())
    {
        if (! b.types.empty())
        {
            for (auto& d : b.types)
                all.push_back ({ d.name, d.manufacturerName, formatName (d.pluginFormatName), kindOf (pm, d), b.file, false, b.reason, b.detail, d, pm.roleOf (d), pm.sendsMidi (d) });
            continue;
        }
        // A file's name, or what an Audio Unit's identifier says it is.
        kf::String name = kf::File::createFileWithoutCheckingPath (b.file).getFileNameWithoutExtension();
        if (b.file.startsWith ("AudioUnit:"))
        {
            name = b.file.fromFirstOccurrenceOf (":", false, false);
            if (auto* f = findFormat (pm.formats(), b.format)) name = f->nameOf (b.file);
        }
        all.push_back ({ name, {}, formatName (b.format), {}, b.file, false, b.reason, b.detail });
    }

    const auto text = sought.trim();
    rows.clear();
    for (auto& r : all)
    {
        if (onlyOff && r.on) continue;
        // One kind: an instrument that sends MIDI is a MIDI effect too (0069).
        if (showKind && ! (r.role == showKind || (*showKind == DeviceRole::MidiFx && r.role == DeviceRole::Instrument && r.sendsMidi))) continue;
        if (text.isNotEmpty() && ! (r.name.containsIgnoreCase (text) || r.maker.containsIgnoreCase (text)
                                    || r.format.containsIgnoreCase (text) || r.file.containsIgnoreCase (text))) continue;
        rows.push_back (r);
    }
    auto key = [this] (const Row& r) -> kf::String
    {
        switch (sortColumn)
        {
            case 1: return r.maker;
            case 2: return r.format;
            case 3: return r.kind;
            case 4: return r.on ? kf::String ("~") : status (r);    // what's off first
            case 5: return r.file;
            default: return r.name;
        }
    };
    std::stable_sort (rows.begin(), rows.end(), [&] (const Row& a, const Row& b)
    {
        int d = key (a).compareNatural (key (b));
        if (d == 0) d = a.name.compareNatural (b.name);
        return sortUp ? d < 0 : d > 0;
    });

    // Found, turned off or gone since: they come and go. Another search, kind or order: there at once.
    const kf::String asked = text + "|" + kf::String (showKind ? (int) *showKind : -1) + "|" + kf::String (sortColumn) + (sortUp ? "+" : "-") + (onlyOff ? "off" : "");
    if (std::exchange (shownFor, asked) == asked) list.rowsChanged(); else list.updateContent();
    kf::ui::RowSet sel;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (keep.count (rows[(size_t) i].format + "|" + rows[(size_t) i].file + "|" + rows[(size_t) i].name) > 0) sel.addRange (i, i + 1);
    list.setSelectedRows (sel, false);
    selectionNow = selectionBefore = sel;
    list.repaint();
    heads.repaint();
    update();
}

std::vector<const PluginManagerView::Row*> PluginManagerView::chosen() const
{
    std::vector<const Row*> out;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (list.isRowSelected (i)) out.push_back (&rows[(size_t) i]);
    return out;
}

void PluginManagerView::selectedRowsChanged (int)
{
    selectionBefore = selectionNow;
    selectionNow = list.getSelectedRows();
    update();
}

// Shift-click chooses a range and Command-click adds or takes away (the list
// does both); Option-click adds the row to what was chosen (decision 0053).
void PluginManagerView::listBoxItemClicked (int row, const uikf::Event& e)
{
    if (e.mods.isPopupMenu() && row >= 0 && row < (int) rows.size())
    {
        if (! list.isRowSelected (row)) list.selectRow (row);
        showFileAsMenu();
        return;
    }
    if (! e.mods.isAltDown() || row < 0) return;
    auto s = selectionBefore;
    // Shift-Option-click takes it out.
    if (e.mods.isShiftDown()) s.removeRange (row, row + 1);
    else s.addRange (row, row + 1);
    list.setSelectedRows (s);
}

// Right-click: file the chosen plug-ins under MIDI Effects, Instruments or
// Audio Effects, whatever they say they are (0069). Riffer, an instrument
// that only sends MIDI, can be filed as a MIDI effect.
void PluginManagerView::showFileAsMenu()
{
    std::vector<kf::plugins::Description> ds;
    for (auto* r : chosen())
        if (r->desc.name.isNotEmpty()) ds.push_back (r->desc);
    if (ds.empty()) return;
    uikf::show (fileAsMenu (ds));
}

kf::ui::Menu PluginManagerView::fileAsMenu (const std::vector<kf::plugins::Description>& ds)
{
    auto& pm = c.engine.plugins();
    auto fileAs = [this, ds] (std::optional<DeviceRole> role)
    {
        for (auto& d : ds) c.engine.plugins().fileAs (d, role);
        refresh();
        c.sendChangeMessage();
    };
    kf::ui::Menu m;
    m.addSectionHeader (ds.size() == 1 ? "File " + ds.front().name + " As" : "File " + kf::String ((int) ds.size()) + " Plug-ins As");
    const char* names[] { "MIDI Effect", "Instrument", "Audio Effect" };
    for (int i = 0; i < 3; ++i)
    {
        bool all = true;
        for (auto& d : ds) all &= pm.filedByHand (d) && pm.roleOf (d) == (DeviceRole) i;
        m.addItem (names[i], true, all, [fileAs, i] { fileAs ((DeviceRole) i); });
    }
    m.addSeparator();
    bool anyByHand = false;
    for (auto& d : ds) anyByHand |= pm.filedByHand (d);
    m.addItem ("As Kalibre Finds It", anyByHand, false, [fileAs] { fileAs (std::nullopt); });
    // Pictures (0138): taken again, or for the first time, for the chosen ones.
    m.addSeparator();
    bool anyPicture = false;
    for (auto& d : ds) anyPicture |= pictures::has (d);
    m.addItem (ds.size() == 1 ? (anyPicture ? "Take Its Picture Again" : "Take Its Picture") : (anyPicture ? "Take Their Pictures Again" : "Take Their Pictures"),
               ! (taker && taker->busy()), false, [this, ds] { startPictures (ds); });
    return m;
}

kf::String PluginManagerView::getNameForRow (int row)
{
    if (row < 0 || row >= (int) rows.size()) return {};
    const auto& r = rows[(size_t) row];
    return r.name + ", " + r.format + ", " + status (r);
}

std::vector<int> PluginManagerView::columnEdges (int width) const
{
    std::vector<int> x { 0 };
    float at = 0;
    for (auto s : columnShares) { at += s; x.push_back (kf::roundToInt (at * (float) width)); }
    x.back() = width;
    return x;
}

void PluginManagerView::paintListBoxItem (int row, Pen& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) rows.size()) return;
    const auto& r = rows[(size_t) row];
    if (row % 2 == 1) { g.setColour (theme::lane); g.fillRect (0, 0, w, h); }
    theme::drawRowWash (g, w, h, list.overness (row), list.chosenness (row));
    (void) selected;
    const auto x = columnEdges (w);
    const kf::String cells[] { r.name, r.maker.isEmpty() ? ui::u8 ("\xe2\x80\x94") : r.maker, r.format,
                           r.kind.isEmpty() ? ui::u8 ("\xe2\x80\x94") : r.kind, status (r), r.file };
    for (int i = 0; i < 6; ++i)
    {
        kf::draw::Colour col = i == 0 ? theme::text : theme::textSecondary;
        if (i == 4) col = r.on ? theme::textSecondary : r.reason == PluginManager::Reason::TurnedOff ? theme::text : theme::warnText;
        g.setColour (col);
        g.setFont (theme::font (i == 5 ? theme::smallPoints : theme::bodyPoints, i == 4 && ! r.on));
        g.drawText (cells[i], x[(size_t) i] + 8, 0, x[(size_t) i + 1] - x[(size_t) i] - 12, h, kf::draw::centredLeft, true);
    }
}

int PluginManagerView::Heads::width() const
{
    const auto& bar = owner.list.getVerticalScrollBar();
    return getWidth() - (bar.isVisible() ? bar.getWidth() : 0);
}

void PluginManagerView::Heads::mouseDown (const kf::ui::Mouse& m)
{
    const auto x = owner.columnEdges (width());
    const int at = uikf::Event (m).x;
    for (int i = 0; i < 6; ++i)
        if (at >= x[(size_t) i] && at < x[(size_t) i + 1])
        {
            if (owner.sortColumn == i) owner.sortUp = ! owner.sortUp;
            else { owner.sortColumn = i; owner.sortUp = true; }
            owner.refresh();
            return;
        }
}

void PluginManagerView::Heads::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    const int w = width(), h = getHeight();
    g.setColour (theme::sunken);
    g.fillRect (0, 0, w, h);
    const auto x = owner.columnEdges (w);
    g.setFont (theme::font (theme::smallPoints, true));
    for (int i = 0; i < 6; ++i)
    {
        const kf::draw::IntRect cell (x[(size_t) i] + 8, 0, x[(size_t) i + 1] - x[(size_t) i] - 12, h);
        const bool sorts = owner.sortColumn == i;
        g.setColour (sorts ? theme::text : theme::textSecondary);
        g.drawText (kf::String (columnNames[i]) + (sorts ? ui::u8 (owner.sortUp ? " \xe2\x96\xb4" : " \xe2\x96\xbe") : kf::String()), cell, kf::draw::centredLeft, true);
    }
    g.setColour (theme::rule);
    g.fillRect (0, h - 1, w, 1);
}

void PluginManagerView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
}

// What's chosen, or how many there are.
kf::String PluginManagerView::about() const
{
    auto& pm = c.engine.plugins();
    const auto ch = chosen();
    if (takingNow.isNotEmpty()) return "Taking pictures, " + takingNow + ". Each plug-in opens in a window of its own for a moment.";
    if (ch.size() == 1)
    {
        const auto& r = *ch.front();
        return r.name + ": " + (r.on ? kf::String ("on") : PluginManager::describe (r.reason).toLowerCase())
             + (r.detail.isNotEmpty() ? " (" + r.detail + ")" : kf::String()) + ". " + r.file;
    }
    if (ch.size() > 1) return kf::String ((int) ch.size()) + " chosen.";
    const int off = (int) pm.blocked().size();
    return kf::String (pm.known().getNumTypes()) + " plug-ins on" + (off > 0 ? ", " + kf::String (off) + (off == 1 ? " file" : " files") + " turned off" : kf::String())
         + ". A plug-in that crashes, hangs or won't open while being scanned is turned off here, and Kalibre carries on.";
}

kf::draw::IntRect PluginManagerView::room() const { return kf::draw::IntRect (0, 0, getWidth(), getHeight()).reduced (theme::px (8), theme::px (6)); }

void PluginManagerView::resized()
{
    Declared::resized();
    heads.repaint();   // its scroll bar may have come or gone
}

kf::ui::Part PluginManagerView::shows()
{
    using namespace parts;
    list.setRowHeight (theme::px (24));   // as the text size is now
    auto& pm = c.engine.plugins();
    const bool busy = pm.scanning(), taking = taker && taker->busy();
    const auto ch = chosen();
    bool anyOn = false, anyOff = false, aFile = false;
    for (auto* r : ch)
    {
        anyOn |= r->on;
        anyOff |= ! r->on;
        aFile |= kf::File::isAbsolutePath (r->file) && kf::File (r->file).exists();
    }
    const auto kind = [&] (const char* text, const char* tip, std::optional<DeviceRole> which)
    {
        return button ({ text, tip, [this, which] { showKind = which; refresh(); }, true, showKind == which }).ownWidth();
    };
    const auto four = [] { return gap (theme::px (4)); };
    const auto apart = [] { return gap (theme::px (12)); };
    Press only { "Only Turned Off", "Show only the plug-ins that are turned off.", [this] { onlyOff = ! onlyOff; refresh(); }, true, onlyOff };
    only.switches = true;
    Field search;
    search.text = sought;
    search.title = "Search plug-ins";
    search.hint = "Search by name, maker or format";
    search.onType = [this] (const kf::String& t) { sought = t; refresh(); };

    return column ({
        row ({ button ({ busy ? "Stop Scanning" : "Scan for New Plug-ins",
                         "Look for plug-ins installed since the last scan. Each is opened in a helper, so one that crashes can't close Kalibre.",
                         [this] { if (c.engine.plugins().scanning()) c.engine.plugins().cancelScan(); else c.scanPlugins(); } }).ownWidth(),
               apart(),
               button ({ "Scan Again", "Look at the chosen plug-ins again, as if new: for one that crashed before and has been updated since.",
                         [this] { scanAgain(); }, ! busy && ! ch.empty() }).ownWidth(),
               four(),
               button ({ "Turn Off", "Leave the chosen plug-ins out of the browser and the menus, and never load them.", [this] { turnOff(); }, anyOn }).ownWidth(),
               four(),
               button ({ "Turn On", "Turn the chosen plug-ins back on. One that crashed or hung is scanned again first, and stays off if it still does.",
                         [this] { turnOn(); }, anyOff && ! busy }).ownWidth(),
               four(),
               button ({ ui::words().showInFiles, "Show the chosen plug-in's file.",
                         [this] { const auto now = chosen(); if (! now.empty()) kf::File (now.front()->file).revealToUser(); }, ch.size() == 1 && aFile }).ownWidth(),
               apart(),
               button ({ "Random Settings Report...", "Write every control of every plug-in to a file on your Desktop, each marked as one a plug-in's Random "
                                                      "changes or leaves alone, and why. Each plug-in is opened in a helper, so this takes a few minutes.",
                         [this] { c.randomSettingsReport (kf::File::getSpecialLocation (kf::File::userDesktopDirectory).getChildFile ("Kalibre Random Settings Report.txt")); },
                         ! busy && ! pm.readingControls() }).ownWidth(),
               four(),
               button ({ taking ? "Stop Taking Pictures" : "Take Pictures",
                         "Open each plug-in that has no picture yet in a window of its own, take a picture of it once it has drawn, "
                         "and close it, one after another. The pictures show in the browser under each plug-in's name. "
                         "Right-click chosen plug-ins to take theirs again.",
                         [this] { takePictures(); }, taking || ! busy }).ownWidth() }).high (theme::px (24)),
        four(),
        // The second row: which kind, the turned off, the search.
        row ({ kind ("All Kinds", "Every plug-in.", std::nullopt), four(),
               kind ("MIDI Effects", "Only MIDI effects, and the instruments that send MIDI.", DeviceRole::MidiFx), four(),
               kind ("Instruments", "Only instruments.", DeviceRole::Instrument), four(),
               kind ("Audio Effects", "Only audio effects.", DeviceRole::AudioFx), apart(),
               button (std::move (only)).ownWidth(), four(),
               field (std::move (search)).named ("search").rest (theme::px (260)) }).high (theme::px (24)),
        four(),
        small (about()).high (theme::px (30)),
        held (heads).high (theme::px (22)),
        held (list).rest() });
}

//==============================================================================
PluginManagerWindow::PluginManagerWindow (Controller& c)
    : SettingsWindow ("Plug-in Manager", std::make_unique<PluginManagerView> (c), 1040, 600, 720, 360)
{
    manager = &dynamic_cast<PluginManagerView&> (content());
}

} // namespace kal
