#include "Threads.h"
#include "Maths.h"
#include "ArticulationManagerView.h"
#include "OwnTypes.h"

#include "Articulations.h"
#include "Browse.h"
#include "Parts.h"
#include "Pen.h"

#include <map>

namespace kal
{

ArticulationManagerView::ArticulationManagerView (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Articulation Manager");
    maps.setModel (&mapsModel);
    arts.setModel (&artsModel);
    maps.setMultipleSelectionEnabled (true);
    maps.setTitle ("Articulation maps");
    arts.setTitle ("Articulations");
    arts.setMultipleSelectionEnabled (true);
    for (auto* l : { &maps, &arts }) l->setCorner (theme::style::cornerPanel);
    delayLabel.setJustificationType (kf::draw::centredRight);
    c.addChangeListener (this);
    refresh();
}

void ArticulationManagerView::chooseFolders()
{
    chooser.open ({ kf::ui::FilePanel::Kind::folder, "Import a Folder of Articulation Maps", kf::File::getSpecialLocation (kf::File::userHomeDirectory), {}, true },
                          [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        std::vector<kf::File> folders;
        for (auto& f : fc.getResults()) if (f.isDirectory()) folders.push_back (f);
        if (! folders.empty()) importFolders (folders);
    });
}

void ArticulationManagerView::chooseMaps()
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Import Articulation Maps", kf::File::getSpecialLocation (kf::File::userHomeDirectory), "*.expressionmap;*.plist;*.reabank", true },
                          [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResults().empty()) return;
        c.importArticulationMaps (fc.getResults());
        refresh();
    });
}

void ArticulationManagerView::useOnTrack()
{
    if (auto* r = chosenRow(); r && c.focus())
    {
        c.useArticulationMap (c.focusTrack, r->map);
        c.say ("The track " + kf::String (c.focus()->name).quoted() + " uses " + kf::String (r->map.name).quoted()
               + ". Give notes articulations in the piano roll's articulation lane.", false, true);
        refresh();
    }
}

void ArticulationManagerView::removeFromLibrary()
{
    auto library = c.articulationLibrary();
    int n = 0;
    for (int i = 0; i < (int) rows.size(); ++i)
        if (maps.isRowSelected (i) && rows[(size_t) i].inLibrary)
        {
            const auto name = rows[(size_t) i].map.name;
            library.erase (std::remove_if (library.begin(), library.end(), [&] (const ArticulationMap& m) { return m.name == name; }), library.end());
            ++n;
        }
    if (n == 0) return;
    c.saveArticulationLibrary (library);
    refresh();
}

ArticulationManagerView::~ArticulationManagerView()
{
    *alive = false;
    c.removeChangeListener (this);
}

void ArticulationManagerView::importFolders (const std::vector<kf::File>& folders)
{
    if (importing) return;
    const int count = Controller::countArticulationFiles (folders);
    auto go = [this, folders, count]
    {
        importing = true;
        update();
        c.say ("Reading " + kf::String (count) + " articulation maps" + kf::String::fromUTF8 ("\xe2\x80\xa6"), false, false, false);
        // Read off the message thread: a folder like Art Conductor's holds thousands.
        kf::Thread::launch ([this, alive = alive, folders]
        {
            auto read = std::make_shared<Controller::ReadMaps> (Controller::readArticulationFiles (folders));
            kf::messages::post ([this, alive, read]
            {
                if (! *alive) return;
                c.addToArticulationLibrary (*read);
                importing = false;
                refresh();
            });
        });
    };
    if (count < 2000) return go();
    // Thousands: each is in the library, and in the piano roll's menu, from then on.
    kf::ui::Question w (own (kf::String::fromUTF8 ("Import ") + kf::String (count) + " Maps?"), own (folders[0].getFileName() + " holds " + kf::String (count) + " articulation maps with its folders. Each will be in the library "
                               "and in the piano roll's menu, under its folder. To use a folder's maps only for the browser's patches, "
                               "add it as a maps folder there instead (right-click a patch, Maps Folders)."));
    w.addButton (own ("Import " + kf::String (count)), 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [go] (int r, const kf::ui::Question& asked) { if (r == 1) go(); });
}

void ArticulationManagerView::changeListenerCallback (kf::ChangeBroadcaster*) { if (isShowing()) refresh(); }

void ArticulationManagerView::refresh()
{
    std::string keep, keepFolder;
    if (auto* r = chosenRow()) { keep = r->map.name; keepFolder = r->map.folder; }
    rows.clear();
    // Only those with every word searched for in their name or folder (0185).
    auto words = kf::fromTokens (sought, " ", "");
    kf::removeEmptyStrings (words);
    auto wanted = [&words] (const ArticulationMap& m)
    {
        const kf::String text = kf::String (m.name) + " " + kf::String (m.folder);
        for (auto& w : words) if (! text.containsIgnoreCase (w)) return false;
        return true;
    };
    std::map<std::pair<std::string, std::string>, size_t> at;
    for (auto& m : c.articulationLibrary())
        if (wanted (m)) { at[{ m.folder, m.name }] = rows.size(); rows.push_back ({ m, true, false }); }
    for (auto& m : c.project.articulationMaps)
    {
        if (! wanted (m)) continue;
        // The song's copy of a library map: the library's, or one of its name when the song's has no folder (older songs).
        Row* found = nullptr;
        if (auto it = at.find ({ m.folder, m.name }); it != at.end()) found = &rows[it->second];
        else if (m.folder.empty())
            for (auto& r : rows) if (r.inLibrary && r.map.name == m.name) { found = &r; break; }
        if (found) found->inSong = true;
        else rows.push_back ({ m, false, true });
    }
    // Those without a folder first, then by folder, then name.
    std::stable_sort (rows.begin(), rows.end(), [] (const Row& a, const Row& b)
    {
        if (a.map.folder != b.map.folder) return browse::before (a.map.folder, b.map.folder);
        return browse::before (a.map.name, b.map.name);
    });
    // Imported or taken out: they come and go. Found by typing: there at once.
    if (std::exchange (searched, sought) == searched) maps.rowsChanged(); else maps.updateContent();
    int sel = rows.empty() ? -1 : 0;
    for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].map.name == keep && rows[(size_t) i].map.folder == keepFolder) sel = i;
    if (sel >= 0) maps.selectRow (sel);
    chosenChanged();
}

void ArticulationManagerView::choose (int row) { maps.selectRow (row); }

const ArticulationManagerView::Row* ArticulationManagerView::chosenRow() const
{
    const int r = maps.getSelectedRow();
    return r >= 0 && r < (int) rows.size() ? &rows[(size_t) r] : nullptr;
}

void ArticulationManagerView::applyDelay (const kf::String& typed)
{
    const auto* r = chosenRow();
    if (! r) return;
    std::set<int> which;
    for (int i = 0; i < (int) r->map.articulations.size(); ++i) if (arts.isRowSelected (i)) which.insert (i);
    if (which.empty()) return;
    const double ms = typed.trim().getDoubleValue();
    bool same = true;
    for (int i : which) same = same && r->map.articulations[(size_t) i].delayMs == ms;
    if (same) return;
    const auto name = r->map.name;
    const auto folder = r->map.folder;
    c.setArticulationDelay (name, which, ms, &folder);
    refresh();
    for (int i : which) arts.selectRow (i, false, i == *which.begin());
}

void ArticulationManagerView::chosenChanged()
{
    arts.updateContent();
    arts.repaint();
    update();
}

void ArticulationManagerView::Maps::paintListBoxItem (int row, Pen& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) owner.rows.size()) return;
    const auto& r = owner.rows[(size_t) row];
    theme::drawRowWash (g, w, h, owner.maps.overness (row), owner.maps.chosenness (row));
    (void) selected;
    g.setColour (theme::text);
    g.setFont (theme::font());
    const int nameW = r.map.folder.empty() ? w * 6 / 10 - 8 : w * 4 / 10 - 8;
    g.drawText (kf::String (r.inLibrary ? r.map.name : owner.c.project.mapShownAs (r.map)), 8, 0, nameW, h, kf::draw::centredLeft, true);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    const kf::String where = r.inLibrary && r.inSong ? "Library, This Song" : r.inLibrary ? "Library" : "This Song";
    const kf::String tail = kf::String ((int) r.map.articulations.size()) + ui::u8 (" \xc2\xb7 ") + where;
    const int tailW = kf::smallest (w * 4 / 10 - 8, kf::draw::textWidthInt (tail, g.getCurrentFont()) + 4);
    g.drawText (tail, w - 8 - tailW, 0, tailW, h, kf::draw::centredRight, true);
    // Its folder (0185), its last parts if it's long: where it is in the library.
    if (! r.map.folder.empty())
    {
        // Its last parts when it's long: the library is what tells maps of one name apart.
        const int room = w - 8 - tailW - 6 - (8 + nameW + 6);
        auto parts = kf::fromTokens (r.map.folder, "/", "");
        kf::removeEmptyStrings (parts);
        kf::String shown = kf::join (parts, ui::u8 (" \xe2\x80\xba "));
        for (int from = 1; from < (int) parts.size() && kf::draw::textWidthInt (shown, g.getCurrentFont()) > room; ++from)
        {
            const std::vector<kf::String> tail (parts.begin() + from, parts.end());
            shown = ui::u8 ("\xe2\x80\xa6 \xe2\x80\xba ") + kf::join (tail, ui::u8 (" \xe2\x80\xba "));
        }
        g.drawText (shown, 8 + nameW + 6, 0, room, h, kf::draw::centredRight, true);
    }
}

kf::String ArticulationManagerView::Maps::getTooltipForRow (int row)
{
    if (row < 0 || row >= (int) owner.rows.size()) return {};
    const auto& m = owner.rows[(size_t) row].map;
    return m.folder.empty() ? kf::String (m.name) : kf::String (articulations::folderWords (m.folder)) + ui::u8 (" \xe2\x80\xba ") + kf::String (m.name);
}

int ArticulationManagerView::Arts::getNumRows()
{
    auto* r = owner.chosenRow();
    return r ? (int) r->map.articulations.size() : 0;
}

void ArticulationManagerView::Arts::paintListBoxItem (int row, Pen& g, int w, int h, bool selected)
{
    auto* r = owner.chosenRow();
    if (! r || row < 0 || row >= (int) r->map.articulations.size()) return;
    const auto& a = r->map.articulations[(size_t) row];
    theme::drawRowWash (g, w, h, owner.arts.overness (row), owner.arts.chosenness (row));
    (void) selected;
    g.setColour (a.colour ? kf::draw::Colour (a.colour) : theme::control);
    g.fillRoundedRectangle (6.0f, (float) h * 0.25f, 6.0f, (float) h * 0.5f, 2.0f);
    g.setColour (theme::text);
    g.setFont (theme::font());
    g.drawText (kf::String (a.name), 18, 0, w * 4 / 10 - 18, h, kf::draw::centredLeft, true);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    kf::String sends = articulations::describe (a);
    if (a.delayMs != 0) sends << ui::u8 (" \xc2\xb7 ") << ui::number (a.delayMs, 0) << " ms";
    g.drawText (sends, w * 4 / 10, 0, w * 6 / 10 - 8, h, kf::draw::centredLeft, true);
}

void ArticulationManagerView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
}

kf::String ArticulationManagerView::about() const
{
    kf::String info;
    if (auto* r = chosenRow())
        info = kf::String (r->map.name) + (r->map.folder.empty() ? kf::String() : " (" + kf::String (articulations::folderWords (r->map.folder)) + ")")
               + ": " + kf::String ((int) r->map.articulations.size()) + " articulations, what each sends before its note. "
               "Choose articulations to set their delay.";
    else
        info = sought.isNotEmpty() ? kf::String ("No map has those words in its name or folder.")
                                                  : kf::String ("No articulation maps yet. Import a Cubase expression map, a Logic articulation set or a Reaticulate bank, or a folder of them.");
    if (auto* t = c.focus())
        info << " The chosen track is " << kf::String (t->name).quoted() << ".";
    return info;
}

kf::draw::IntRect ArticulationManagerView::room() const { return kf::draw::IntRect (0, 0, getWidth(), getHeight()).reduced (theme::px (8), theme::px (6)); }

kf::ui::Part ArticulationManagerView::shows()
{
    using namespace parts;
    for (auto* l : { &maps, &arts }) l->setRowHeight (theme::px (24));   // as the text size is now
    delayLabel.setFont (theme::font (theme::smallPoints));

    const auto* r = chosenRow();
    bool anyLibrary = false;
    for (int i = 0; i < (int) rows.size(); ++i) anyLibrary |= maps.isRowSelected (i) && rows[(size_t) i].inLibrary;
    // The box shows the first chosen articulation's delay.
    const int first = arts.getSelectedRow();
    const bool any = r != nullptr && first >= 0 && first < (int) r->map.articulations.size();
    delayLabel.setEnabled (any);

    Field search;
    search.text = sought;
    search.title = "Search the maps by name or folder";
    search.hint = "Search";
    search.onType = [this] (const kf::String& t) { sought = t; refresh(); };
    Field delay;
    delay.text = any ? ui::number (r->map.articulations[(size_t) first].delayMs, 0) : kf::String();
    delay.title = "Delay of the chosen articulations, in milliseconds";
    delay.tip = "The chosen articulations' delay in milliseconds: how much later they play (negative: earlier), "
                "for a library whose notes speak late. Kept in the library and in this song. Press " + kf::String (ui::words().returnKey) + " to set it.";
    delay.most = 6;
    delay.only = "-0123456789.";
    delay.justify = kf::draw::centredRight;
    delay.enabled = any;
    delay.onDone = [this] (const kf::String& t) { applyDelay (t); };

    const auto press = [&] (const char* text, const char* tip, void (ArticulationManagerView::* what)(), bool can)
    {
        return button ({ kf::String::fromUTF8 (text), tip, [this, what] { (this->*what)(); }, can }).ownWidth();
    };
    const int space6 = theme::px (6);
    return column ({ row ({ press ("Import\xe2\x80\xa6", "Read Cubase expression maps (.expressionmap), Logic articulation sets (.plist) or Reaticulate banks (.reabank) into the library.",
                                   &ArticulationManagerView::chooseMaps, ! importing),
                            gap (space6),
                            press ("Import Folder\xe2\x80\xa6", "Read every map in a folder and the folders inside it, such as Art Conductor's. "
                                                                "Each map keeps its folder, shown beside it and in the piano roll's menu.",
                                   &ArticulationManagerView::chooseFolders, ! importing),
                            gap (space6),
                            press ("Use on Track", "Use the chosen map on the chosen track: its notes can then be given articulations in the piano roll.",
                                   &ArticulationManagerView::useOnTrack, r != nullptr && c.focus() != nullptr && c.focus()->holdsClips()),
                            gap (space6),
                            press ("Remove from Library", "Take the chosen maps out of the library. Songs that use them keep their own copies.",
                                   &ArticulationManagerView::removeFromLibrary, anyLibrary),
                            gap (space6),
                            space(),
                            field (std::move (search)).named ("search").wide (theme::px (220)) }).high (theme::px (24)),
                     gap (theme::px (4)),
                     small (about()).high (theme::px (30)),
                     row ({ held (maps).wide (room().getWidth() * 2 / 5),
                            gap (theme::px (8)),
                            column ({ held (arts).rest(),
                                      gap (theme::px (4)),
                                      row ({ space(),
                                             held (delayLabel).wide (theme::px (90)),
                                             gap (space6),
                                             // One for each articulation: what's typed and not set stays with its own.
                                             field (std::move (delay)).named ("delay " + (any ? r->map.folder + "/" + r->map.name + "/" + std::to_string (first) : std::string()))
                                                 .wide (theme::px (70)) }).high (theme::px (26)) }).rest() }).rest() });
}

//==============================================================================
ArticulationManagerWindow::ArticulationManagerWindow (Controller& c)
    : SettingsWindow ("Articulation Manager", std::make_unique<ArticulationManagerView> (c), 900, 520, 640, 320)
{
    manager = &dynamic_cast<ArticulationManagerView&> (content());
}

} // namespace kal
