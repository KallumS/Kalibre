#include "PluginManagerView.h"
#include "OwnTypes.h"
#include <set>

namespace kal
{
using namespace juce;

namespace
{
const char* columnNames[] { "Name", "Maker", "Format", "Kind", "Status", "File" };
const float columnShares[] { 0.24f, 0.15f, 0.07f, 0.09f, 0.19f, 0.26f };

kf::String formatName (const kf::String& f) { return f == "AudioUnit" ? kf::String ("AU") : f; }

kf::String kindOf (const PluginManager& pm, const PluginDescription& d)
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
    list.setRowHeight (theme::px (24));
    list.setMultipleSelectionEnabled (true);
    list.setTitle ("Plug-ins");
    jucePart.add (list);
    search.setTitle ("Search plug-ins");
    search.setTextToShowWhenEmpty ("Search by name, maker or format", theme::textSecondary);
    search.onTextChange = [this] { refresh(); };
    jucePart.add (search);
    for (auto* b : { &scanNew, &scanAgain, &turnOff, &turnOn, &reveal, &onlyOff, &report, &takePictures, &allKinds, &midiKind, &instrumentKind, &effectKind }) jucePart.add (*b);
    for (auto [b, kind] : { std::pair<theme::HouseButton*, std::optional<DeviceRole>> { &allKinds, std::nullopt }, { &midiKind, DeviceRole::MidiFx },
                            { &instrumentKind, DeviceRole::Instrument }, { &effectKind, DeviceRole::AudioFx } })
    {
        b->setClickingTogglesState (false);
        b->onClick = [this, kind = kind] { showKind = kind; refresh(); };
    }

    scanNew.onClick = [this]
    {
        if (c.engine.plugins().scanning()) c.engine.plugins().cancelScan();
        else c.scanPlugins();
        updateButtons();
    };
    report.onClick = [this]
    {
        c.randomSettingsReport (kf::File::getSpecialLocation (kf::File::userDesktopDirectory).getChildFile ("Kalibre Random Settings Report.txt"));
        updateButtons();
    };
    scanAgain.onClick = [this]
    {
        std::vector<std::pair<kf::String, kf::String>> files;
        for (auto* r : chosen())
        {
            const std::pair<kf::String, kf::String> f { r->format == "AU" ? kf::String ("AudioUnit") : r->format, r->file };
            if (std::find (files.begin(), files.end(), f) == files.end()) files.push_back (f);
        }
        if (! files.empty()) c.scanPlugins (files);
    };
    turnOff.onClick = [this]
    {
        int n = 0;
        std::set<kf::String> seen;
        for (auto* r : chosen())
            if (r->on && seen.count (r->file) == 0)
            {
                seen.insert (r->file);
                c.engine.plugins().turnOff (toJuce (r->format == "AU" ? kf::String ("AudioUnit") : r->format), toJuce (r->file));
                ++n;
            }
        if (n > 0) c.say (n == 1 ? "Turned off " + chosen().front()->name + ". Projects that use it open without it."
                                 : "Turned off " + kf::String (n) + " plug-ins. Projects that use them open without them.");
        refresh();
    };
    turnOn.onClick = [this]
    {
        std::vector<std::pair<kf::String, kf::String>> again;
        for (auto* r : chosen())
        {
            if (r->on) continue;
            if (r->reason == PluginManager::Reason::TurnedOff) c.engine.plugins().turnOn (toJuce (r->file));
            else again.push_back ({ r->format == "AU" ? kf::String ("AudioUnit") : r->format, r->file });
        }
        if (! again.empty()) c.scanPlugins (again);
        refresh();
    };
    reveal.onClick = [this]
    {
        auto ch = chosen();
        if (! ch.empty()) kf::File (ch.front()->file).revealToUser();
    };
    onlyOff.onClick = [this] { refresh(); };
    takePictures.onClick = [this]
    {
        if (taker && taker->busy()) { taker->stop(); return; }
        // Every plug-in that's on and has no picture: one of each, its formats share it.
        std::vector<PluginDescription> todo;
        for (auto& d : c.engine.plugins().known().getTypes())
            if (! pictures::has (d)) todo.push_back (d);
        if (todo.empty()) { c.say ("Every plug-in has a picture. To take one again, right-click it here and choose Take Its Picture Again."); return; }
        startPictures (std::move (todo));
    };

    c.engine.plugins().known().addChangeListener (this);
    c.addChangeListener (this);
    refresh();
}

PluginManagerView::~PluginManagerView()
{
    *alive = false;
    taker.reset();
    c.engine.plugins().known().removeChangeListener (this);
    c.removeChangeListener (this);
}

void PluginManagerView::changeListenerCallback (ChangeBroadcaster* from)
{
    if (! isShowing()) return;
    if (from == &c) { updateButtons(); return; }
    refresh();
}

void PluginManagerView::startPictures (std::vector<PluginDescription> list)
{
    if (taker && taker->busy()) return;
    // One picture each: a plug-in's VST3, AU and CLAP look the same.
    std::vector<PluginDescription> todo;
    StringArray files;
    for (auto& d : list)
        if (files.addIfNotAlreadyThere (pictures::fileFor (d).getFullPathName())) todo.push_back (d);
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
            safe->takingNow = juce::String (done) + " of " + juce::String (total) + ": " + name;
            safe->updateButtons();
        },
        [safe, alive] (const pictures::Taker::Summary& s)
        {
            if (! *alive) return;
            safe->takingNow = {};
            safe->updateButtons();
            kf::String said = s.stopped ? "Stopped taking pictures. " : kf::String();
            said << "Took " << (s.taken == 1 ? kf::String ("a picture of 1 plug-in") : "pictures of " + kf::String (s.taken) + " plug-ins")
                 << (s.taken > 0 ? ": they're in the browser, under each one's name." : kf::String ("."));
            if (s.noWindow > 0) said << " " << s.noWindow << (s.noWindow == 1 ? " has" : " have") << " no window of its own.";
            if (! s.problems.isEmpty()) said << " No picture of " << s.problems.joinIntoString ("; ") << ".";
            safe->c.say (said, s.failed + s.skipped > 0);
        });
    updateButtons();
}

void PluginManagerView::refresh()
{
    std::set<kf::String> keep;
    for (auto* r : chosen()) keep.insert (r->format + "|" + r->file + "|" + r->name);

    auto& pm = c.engine.plugins();
    std::vector<Row> all;
    for (auto& d : pm.known().getTypes())
        all.push_back ({ d.name, d.manufacturerName, toJuce (formatName (d.pluginFormatName)), toJuce (kindOf (pm, d)), d.fileOrIdentifier, true, {}, {}, d, pm.roleOf (d), pm.sendsMidi (d) });
    for (auto& b : pm.blocked())
    {
        if (! b.types.empty())
        {
            for (auto& d : b.types)
                all.push_back ({ d.name, d.manufacturerName, toJuce (formatName (d.pluginFormatName)), toJuce (kindOf (pm, d)), b.file, false, b.reason, b.detail, d, pm.roleOf (d), pm.sendsMidi (d) });
            continue;
        }
        // A file's name, or what an Audio Unit's identifier says it is.
        kf::String name = kf::File::createFileWithoutCheckingPath (b.file).getFileNameWithoutExtension();
        if (b.file.startsWith ("AudioUnit:"))
        {
            name = b.file.fromFirstOccurrenceOf (":", false, false);
            for (auto* f : pm.formats().getFormats())
                if (f->getName() == b.format) name = f->getNameOfPluginFromIdentifier (b.file);
        }
        all.push_back ({ toJuce (name), {}, toJuce (formatName (b.format)), {}, b.file, false, b.reason, b.detail });
    }

    const auto text = search.getText().trim();
    rows.clear();
    for (auto& r : all)
    {
        if (onlyOff.getToggleState() && r.on) continue;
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

    allKinds.setToggleState (! showKind, dontSendNotification);
    midiKind.setToggleState (showKind == DeviceRole::MidiFx, dontSendNotification);
    instrumentKind.setToggleState (showKind == DeviceRole::Instrument, dontSendNotification);
    effectKind.setToggleState (showKind == DeviceRole::AudioFx, dontSendNotification);
    list.updateContent();
    SparseSet<int> sel;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (keep.count (rows[(size_t) i].format + "|" + rows[(size_t) i].file + "|" + rows[(size_t) i].name) > 0) sel.addRange ({ i, i + 1 });
    list.setSelectedRows (sel, dontSendNotification);
    selectionNow = selectionBefore = sel;
    updateButtons();
    list.repaint();
    repaint();
}

std::vector<const PluginManagerView::Row*> PluginManagerView::chosen() const
{
    std::vector<const Row*> out;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (list.isRowSelected (i)) out.push_back (&rows[(size_t) i]);
    return out;
}

void PluginManagerView::updateButtons()
{
    const bool busy = c.engine.plugins().scanning();
    scanNew.setButtonText (busy ? "Stop Scanning" : "Scan for New Plug-ins");
    const auto ch = chosen();
    bool anyOn = false, anyOff = false, aFile = false;
    for (auto* r : ch)
    {
        anyOn |= r->on;
        anyOff |= ! r->on;
        aFile |= kf::File::isAbsolutePath (r->file) && kf::File (r->file).exists();
    }
    scanAgain.setEnabled (! busy && ! ch.empty());
    turnOff.setEnabled (anyOn);
    turnOn.setEnabled (anyOff && ! busy);
    reveal.setEnabled (ch.size() == 1 && aFile);
    report.setEnabled (! busy && ! c.engine.plugins().readingControls());
    const bool taking = taker && taker->busy();
    takePictures.setButtonText (taking ? "Stop Taking Pictures" : "Take Pictures");
    takePictures.setEnabled (taking || ! busy);
    resized();
    repaint (uikf::toKf (infoArea));
}

void PluginManagerView::selectedRowsChanged (int)
{
    selectionBefore = selectionNow;
    selectionNow = list.getSelectedRows();
    updateButtons();
}

// Shift-click chooses a range and Command-click adds or takes away (the list
// does both); Option-click adds the row to what was chosen (decision 0053).
void PluginManagerView::listBoxItemClicked (int row, const MouseEvent& e)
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
    if (e.mods.isShiftDown()) s.removeRange ({ row, row + 1 });
    else s.addRange ({ row, row + 1 });
    list.setSelectedRows (s);
}

// Right-click: file the chosen plug-ins under MIDI Effects, Instruments or
// Audio Effects, whatever they say they are (0069). Riffer, an instrument
// that only sends MIDI, can be filed as a MIDI effect.
void PluginManagerView::showFileAsMenu()
{
    std::vector<PluginDescription> ds;
    for (auto* r : chosen())
        if (r->desc.name.isNotEmpty()) ds.push_back (r->desc);
    if (ds.empty()) return;
    auto& pm = c.engine.plugins();
    auto fileAs = [this, ds] (std::optional<DeviceRole> role)
    {
        for (auto& d : ds) c.engine.plugins().fileAs (d, role);
        refresh();
        c.sendChangeMessage();
    };
    PopupMenu m;
    m.addSectionHeader (ds.size() == 1 ? "juce::File " + ds.front().name + " As" : "juce::File " + juce::String ((int) ds.size()) + " Plug-ins As");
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
    m.showMenuAsync (PopupMenu::Options().withMousePosition());
}

juce::String PluginManagerView::getNameForRow (int row)
{
    if (row < 0 || row >= (int) rows.size()) return {};
    const auto& r = rows[(size_t) row];
    return toJuce (r.name + ", " + r.format + ", " + status (r));
}

std::vector<int> PluginManagerView::columnEdges (int width) const
{
    std::vector<int> x { 0 };
    float at = 0;
    for (auto s : columnShares) { at += s; x.push_back (roundToInt (at * (float) width)); }
    x.back() = width;
    return x;
}

void PluginManagerView::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) rows.size()) return;
    const auto& r = rows[(size_t) row];
    if (selected) { g.setColour (theme::rule); g.fillRect (0, 0, w, h); }
    else if (row % 2 == 1) { g.setColour (theme::lane); g.fillRect (0, 0, w, h); }
    const auto x = columnEdges (w);
    const kf::String cells[] { r.name, r.maker.isEmpty() ? ui::u8 ("\xe2\x80\x94") : r.maker, r.format,
                           r.kind.isEmpty() ? ui::u8 ("\xe2\x80\x94") : r.kind, status (r), r.file };
    for (int i = 0; i < 6; ++i)
    {
        Colour col = i == 0 ? theme::text : theme::textSecondary;
        if (i == 4) col = r.on ? theme::textSecondary : r.reason == PluginManager::Reason::TurnedOff ? theme::text : theme::warnText;
        g.setColour (col);
        g.setFont (theme::font (i == 5 ? theme::smallPoints : theme::bodyPoints, i == 4 && ! r.on));
        g.drawText (toJuce (cells[i]), x[(size_t) i] + 8, 0, x[(size_t) i + 1] - x[(size_t) i] - 12, h, Justification::centredLeft, true);
    }
}

void PluginManagerView::mouseDown (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (! headerArea.contains (e.getPosition())) return;
    const auto x = columnEdges (headerArea.getWidth());
    const int at = e.x - headerArea.getX();
    for (int i = 0; i < 6; ++i)
        if (at >= x[(size_t) i] && at < x[(size_t) i + 1])
        {
            if (sortColumn == i) sortUp = ! sortUp;
            else { sortColumn = i; sortUp = true; }
            refresh();
            return;
        }
}

void PluginManagerView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);

    // What's chosen, or how many there are.
    auto& pm = c.engine.plugins();
    const auto ch = chosen();
    kf::String info;
    if (takingNow.isNotEmpty()) info = "Taking pictures, " + takingNow + ". Each plug-in opens in a window of its own for a moment.";
    else if (ch.size() == 1)
    {
        const auto& r = *ch.front();
        info = r.name + ": " + (r.on ? kf::String ("on") : PluginManager::describe (r.reason).toLowerCase())
             + (r.detail.isNotEmpty() ? " (" + r.detail + ")" : kf::String()) + ". " + r.file;
    }
    else if (ch.size() > 1) info = kf::String ((int) ch.size()) + " chosen.";
    else
    {
        const int off = (int) pm.blocked().size();
        info = kf::String (pm.known().getNumTypes()) + " plug-ins on" + (off > 0 ? ", " + kf::String (off) + (off == 1 ? " file" : " files") + " turned off" : kf::String())
             + ". A plug-in that crashes, hangs or won't open while being scanned is turned off here, and Kalibre carries on.";
    }
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawFittedText (toJuce (info), infoArea, Justification::centredLeft, 2);

    // The column heads: click one to sort by it.
    g.setColour (theme::sunken);
    g.fillRect (headerArea);
    const auto x = columnEdges (headerArea.getWidth());
    g.setFont (theme::font (theme::smallPoints, true));
    for (int i = 0; i < 6; ++i)
    {
        const auto cell = Rectangle<int> (headerArea.getX() + x[(size_t) i] + 8, headerArea.getY(), x[(size_t) i + 1] - x[(size_t) i] - 12, headerArea.getHeight());
        g.setColour (sortColumn == i ? theme::text : theme::textSecondary);
        g.drawText (juce::String (columnNames[i]) + (sortColumn == i ? ui::u8 (sortUp ? " \xe2\x96\xb4" : " \xe2\x96\xbe") : juce::String()), cell, Justification::centredLeft, true);
    }
    g.setColour (theme::rule);
    g.fillRect (headerArea.getX(), headerArea.getBottom() - 1, headerArea.getWidth(), 1);
}

void PluginManagerView::resized()
{
    auto r = uikf::area (*this).reduced (theme::px (8), theme::px (6));
    auto bar = r.removeFromTop (theme::px (24));
    auto place = [&] (theme::HouseButton& b) { b.setBounds (bar.removeFromLeft (b.idealWidth (theme::smallControl))); bar.removeFromLeft (theme::px (4)); };
    place (scanNew);
    bar.removeFromLeft (theme::px (8));
    place (scanAgain);
    place (turnOff);
    place (turnOn);
    place (reveal);
    bar.removeFromLeft (theme::px (8));
    place (report);
    place (takePictures);
    // The second row: which kind, the turned off, the search.
    r.removeFromTop (theme::px (4));
    bar = r.removeFromTop (theme::px (24));
    for (auto* b : { &allKinds, &midiKind, &instrumentKind, &effectKind }) place (*b);
    bar.removeFromLeft (theme::px (8));
    place (onlyOff);
    search.setBounds (bar.withWidth (jmin (bar.getWidth(), theme::px (260))));
    r.removeFromTop (theme::px (4));
    infoArea = r.removeFromTop (theme::px (30));
    headerArea = r.removeFromTop (theme::px (22));
    list.setBounds (r);
    // The list's columns line up with the heads, its scroll bar aside.
    headerArea.setWidth (r.getWidth() - (list.getVerticalScrollBar().isVisible() ? list.getVerticalScrollBar().getWidth() : 0));
}

//==============================================================================
PluginManagerWindow::PluginManagerWindow (Controller& c)
    : DocumentWindow ("Plug-in Manager", theme::ground, DocumentWindow::closeButton)
{
    setUsingNativeTitleBar (true);
    auto* carried = new uikf::Carried<PluginManagerView> (c);
    manager = &carried->get();
    setContentOwned (carried, false);
    setResizable (true, false);
    setResizeLimits (720, 360, 10000, 10000);
    setSize (1040, 600);
}

bool PluginManagerWindow::keyPressed (const KeyPress& k)
{
    if (k == KeyPress ('w', ModifierKeys::commandModifier, 0) || k.getKeyCode() == KeyPress::escapeKey)
    {
        setVisible (false);
        return true;
    }
    return DocumentWindow::keyPressed (k);
}

} // namespace kal
