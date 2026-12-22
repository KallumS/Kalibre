#include "Threads.h"
#include "Maths.h"
#include "Browser.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "PatchSources.h"
#include "PluginPictures.h"
#include "Pen.h"

#include <array>

namespace kal
{

// The plug-ins under three headings (0125): MIDI Effects, Instruments, Audio
// Effects. A heading folds its plug-ins away when clicked (0138); a plug-in
// with a picture has it under its name, over the rows after it (`slice`).
struct Browser::PluginList : public theme::ListBoxModel
{
    PluginList (Controller& ctrl, browse::Settings& order, theme::ListBox& b) : box (&b), folding (b), c (ctrl), s (order) {}

    // A heading (its group), a plug-in, or a part of the picture under a plug-in.
    struct Line { int heading = -1; int type = -1; int count = 0; int slice = -1; int owner = -1; };
    std::vector<Line> lines;
    std::vector<browse::Group> groups;   // by type (role) or by developer (0185)
    std::array<bool, 3> shut {};   // the roles' headings folded away
    bool searching = false;
    bool showPictures = true;   // the Pictures button: off, names only
    theme::ListBox* box = nullptr;
    theme::Folding folding;
    static constexpr int pictureRows = 4;   // a picture's height, in rows
    // Each plug-in's picture as a kf::draw picture, made once (kept with the image it's of).
    // (Kalibre's own pictures since 0199 layer 7, piece 6: the picture is its pixels; nothing to make.)
    static kf::draw::PictureRef pictureFor (const kf::draw::Image& img) { return img.shared(); }

    static std::string keyOf (const kf::plugins::Description& d) { return d.createIdentifierString().toStdString(); }
    bool isFavourite (const kf::plugins::Description& d) const { return s.favourites.count (keyOf (d)) > 0; }

    void filter (const kf::String& text)
    {
        lines.clear();
        searching = text.isNotEmpty();
        const auto types = c.engine.plugins().known().getTypes();
        std::vector<browse::Entry> entries;
        std::vector<int> which;
        entries.reserve (types.size());
        for (int i = 0; i < (int) types.size(); ++i)
        {
            const auto& d = types[(size_t) i];
            entries.push_back ({ d.name.toStdString(), d.manufacturerName.trim().toStdString(), (int) c.engine.plugins().roleOf (d), keyOf (d), {} });
            if (text.isEmpty() || d.name.containsIgnoreCase (text) || d.manufacturerName.containsIgnoreCase (text)
                || d.pluginFormatName.containsIgnoreCase (text) || d.category.containsIgnoreCase (text))
                which.push_back (i);
        }
        groups = browse::arrange (entries, which, s);
        for (int g = 0; g < (int) groups.size(); ++g)
        {
            lines.push_back ({ g, -1, (int) groups[(size_t) g].items.size() });
            // Folded away: only the heading, unless searching (what's found is always shown).
            if (isShut (g)) continue;
            for (int i : groups[(size_t) g].items)
            {
                const int owner = (int) lines.size();
                lines.push_back ({ -1, i, 0 });
                if (showPictures && pictures::has (types[(size_t) i]))
                    for (int k = 0; k < pictureRows; ++k) lines.push_back ({ -1, i, 0, k, owner });
            }
        }
    }

    bool isShut (int g) const
    {
        if (searching || g < 0 || g >= (int) groups.size()) return false;
        const auto& group = groups[(size_t) g];
        return group.kind >= 0 ? shut[(size_t) group.kind] : s.shut.count (group.developer) > 0;
    }

    // The plug-in's own row, for a row of its picture.
    int ownerOf (int row) const
    {
        if (row < 0 || row >= (int) lines.size()) return row;
        return lines[(size_t) row].slice >= 0 ? lines[(size_t) row].owner : row;
    }

    const kf::plugins::Description* at (int row) const
    {
        if (row < 0 || row >= (int) lines.size() || lines[(size_t) row].type < 0) return nullptr;
        types = c.engine.plugins().known().getTypes();
        return &types[(size_t) lines[(size_t) row].type];
    }

    int getNumRows() override { return (int) lines.size(); }

    static kf::String roleName (int role)
    {
        const char* names[] { "MIDI Effects", "Instruments", "Audio Effects" };
        return role >= 0 && role < 3 ? names[role] : "";
    }
    kf::String headingName (int g) const
    {
        if (g < 0 || g >= (int) groups.size()) return {};
        return groups[(size_t) g].kind >= 0 ? roleName (groups[(size_t) g].kind) : kf::String (groups[(size_t) g].developer);
    }
    static int starWidth() { return theme::px (20); }

    void paintListBoxItem (int row, Pen& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) lines.size()) return;
        const auto& line = lines[(size_t) row];
        if (line.heading >= 0)
        {
            // A chevron that says whether it's open: pointing down, or right when folded.
            const bool open = ! isShut (line.heading);
            if (box != nullptr) theme::drawRowWash (g, w, h, searching ? 0.0f : box->overness (row), 0.0f);
            const float s = (float) theme::px (8);
            theme::drawFold (g, { theme::style::roomy + s * 0.5f, (float) h * 0.5f }, s, folding.openness (headingName (line.heading), open),
                             searching ? theme::textSecondary : theme::text);
            const int x = theme::style::roomy + theme::px (8) + theme::px (6);
            g.setColour (theme::text);
            g.setFont (theme::font (theme::bodyPoints, true));
            g.drawText (headingName (line.heading), x, 0, w - 60 - x, h, kf::draw::centredLeft, true);
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText (kf::String (line.count), w - 60, 0, 60 - theme::style::roomy, h, kf::draw::centredRight, false);
            return;
        }
        const auto* d = at (row);
        if (! d) return;
        if (box != nullptr && line.slice < 0) theme::drawRowWash (g, w, h, box->overness (row), box->chosenness (row));
        (void) selected;
        if (line.slice >= 0)
        {
            // This row's part of the picture: the picture drawn whole, moved up by the rows above.
            const auto img = pictures::of (*d);
            if (img.isNull()) return;
            const kf::draw::Rect room (8.0f, 2.0f, (float) (w - 16), (float) (pictureRows * h - 8));
            const auto shown = kf::draw::Placement (kf::draw::Placement::xLeft | kf::draw::Placement::yTop | kf::draw::Placement::onlyReduceInSize)
                                   .appliedTo (kf::draw::Rect (0.0f, 0.0f, (float) img.getWidth(), (float) img.getHeight()), room);
            // Moved up by the rows above, as kf's picture (made once a picture, kept).
            const auto moved = shown.translated (0.0f, (float) (-line.slice * h));
            g.drawPicture (pictureFor (img), moved);
            g.setColour (theme::rule);
            g.drawRect (moved.expanded (0.5f), 1.0f);
            return;
        }
        // Its star (0185): click it to keep the plug-in as a favourite.
        drawFavouriteStar (g, kf::draw::IntRect (4, 0, starWidth(), h).toFloat(), isFavourite (*d));
        const int x = 4 + starWidth() + 2;
        g.setColour (theme::text);
        g.setFont (theme::font());
        g.drawText (d->name, x, 0, w - 62 - x, h * 3 / 5, kf::draw::bottomLeft, true);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        // Under its maker's heading, what it is instead of who made it.
        const auto under = s.grouping == browse::Grouping::ByDeveloper ? roleName ((int) c.engine.plugins().roleOf (*d)).dropLastCharacters (1)
                                                                       : d->manufacturerName;
        g.drawText (under, x, h * 3 / 5, w - 62 - x, h * 2 / 5, kf::draw::topLeft, true);
        g.drawText (d->pluginFormatName, w - 60, 0, 52, h, kf::draw::centredRight, false);
    }

    // A row of a picture chosen is its plug-in chosen.
    void selectedRowsChanged (int last) override
    {
        if (box == nullptr) return;
        if (last >= 0 && last < (int) lines.size() && lines[(size_t) last].slice >= 0)
        {
            box->selectRow (lines[(size_t) last].owner, true, true);
            return;
        }
        box->repaint();
    }

    kf::String getDragSourceDescription (const kf::ui::RowSet& rows) override
    {
        if (rows.isEmpty() || ! at (rows[0])) return {};
        return "plugin:" + kf::String (lines[(size_t) rows[0]].type);
    }

    void addToChosen (const kf::plugins::Description& d)
    {
        Id track = c.focusTrack;
        if (track == 0) { c.addPluginOnNewTrack (d); return; }
        c.addPlugin (track, d);
    }

    void listBoxItemDoubleClicked (int row, const uikf::Event&) override
    {
        if (const auto* d = at (row)) addToChosen (*d);
    }

    // A heading clicked opens or folds it; a plug-in right-clicked: a new track
    // with it, the chosen track, or where its file is.
    void listBoxItemClicked (int row, const uikf::Event& e) override
    {
        if (row >= 0 && row < (int) lines.size() && lines[(size_t) row].heading >= 0)
        {
            if (! e.mods.isPopupMenu()) toggle (lines[(size_t) row].heading);
            return;
        }
        const auto* found = at (row);
        if (! found) return;
        const auto d = *found;
        if (! e.mods.isPopupMenu())
        {
            if (lines[(size_t) row].slice < 0 && e.x < 4 + starWidth() + 2) toggleFavourite (d);
            return;
        }
        kf::ui::Menu m;
        m.addItem ("Add to a New Track", [this, d] { c.addPluginOnNewTrack (d); });
        m.addItem ("Add to the Chosen Track", c.project.track (c.focusTrack) != nullptr, false, [this, d] { addToChosen (d); });
        m.addSeparator();
        m.addItem (isFavourite (d) ? "Remove from Favourites" : "Add to Favourites", [this, d] { toggleFavourite (d); });
        m.addSeparator();
        const auto file = Controller::pluginFile (d);
        m.addItem (ui::words().showInFiles, file.exists(), false, [file] { file.revealToUser(); });
        const auto picture = pictures::fileFor (d);
        m.addItem (kf::String (ui::words().showInFiles).replace ("Show in", "Show Picture in"), picture.existsAsFile(), false, [picture] { picture.revealToUser(); });
        uikf::show (m);
    }

    std::function<void()> onToggled;
    std::function<void()> onChanged;   // a favourite or a folded maker: kept
    void toggle (int g)
    {
        if (searching || g < 0 || g >= (int) groups.size()) return;   // while searching, everything found is shown
        const auto& group = groups[(size_t) g];
        if (group.kind >= 0) return toggleRole (group.kind);
        const auto name = headingName (g);
        if (! s.shut.erase (group.developer)) s.shut.insert (group.developer);
        if (onChanged) onChanged();
        if (onToggled) onToggled();
        showFolding (name);
    }
    // The heading's chevron turning, and what it had folded away coming in under it (0207).
    void showFolding (const kf::String& name)
    {
        for (int row = 0; row < (int) lines.size(); ++row)
        {
            const int g = lines[(size_t) row].heading;
            if (g < 0 || headingName (g) != name) continue;
            folding.toggled (name, ! isShut (g));
            int end = row + 1;
            while (end < (int) lines.size() && lines[(size_t) end].heading < 0) ++end;
            if (box) box->rowsArrive (row + 1, end - row - 1);
            return;
        }
    }
    void toggleRole (int role)
    {
        if (searching) return;
        shut[(size_t) role] = ! shut[(size_t) role];
        if (onToggled) onToggled();
        showFolding (roleName (role));
    }
    void toggleFavourite (const kf::plugins::Description& d)
    {
        if (! s.favourites.erase (keyOf (d))) s.favourites.insert (keyOf (d));
        if (onChanged) onChanged();
        if (onToggled) onToggled();   // with ★ Only on, it goes
        else if (box) box->repaint();
    }

    kf::String getNameForRow (int row) override
    {
        if (row >= 0 && row < (int) lines.size() && lines[(size_t) row].heading >= 0)
            return headingName (lines[(size_t) row].heading) + (isShut (lines[(size_t) row].heading) ? ", folded" : "");
        if (row >= 0 && row < (int) lines.size() && lines[(size_t) row].slice >= 0)
        {
            const auto* d = at (row);
            return d ? "Picture of " + d->name : kf::String();
        }
        const auto* d = at (row);
        return d ? d->name + (isFavourite (*d) ? ", favourite" : "") : kf::String();
    }

    Controller& c;
    browse::Settings& s;
    mutable std::vector<kf::plugins::Description> types;
};

// Every sampler player's patches (0183), under a heading for each player that
// folds away as the Plug-ins tab's do. A patch's "+ Track" puts it on a track of
// its own; a double-click does too.
struct Browser::PatchList : public theme::ListBoxModel
{
    PatchList (Controller& ctrl, browse::Settings& order, theme::ListBox& b) : box (&b), folding (b), c (ctrl), s (order) {}

    struct Line { int heading = -1; int index = -1; int count = 0; };
    std::vector<patches::Patch> all;
    std::shared_ptr<patchmaps::Index> maps = std::make_shared<patchmaps::Index>();   // the maps folders' maps (0184)
    patchmaps::Links links;                                                         // each patch's map, and the folders
    std::function<void()> readAgain;                                                // the maps folders changed
    uikf::FilePanels chooser;
    std::vector<Line> lines;
    std::vector<browse::Group> groups;   // by player or by developer (0185)
    std::array<bool, patches::players> shut {};
    bool searching = false, reading = false, read = false;
    kf::String said;   // what was read, a line a player
    theme::ListBox* box = nullptr;
    theme::Folding folding;

    bool isFavourite (const patches::Patch& p) const { return s.favourites.count (patchmaps::keyOf (p)) > 0; }

    void filter (const kf::String& text)
    {
        lines.clear();
        searching = text.isNotEmpty();
        const auto words = text.toStdString();
        std::vector<browse::Entry> entries;
        std::vector<int> which;
        entries.reserve (all.size());
        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& p = all[(size_t) i];
            // A to Z: by library, then where in it, then name, so a library's patches stay together.
            entries.push_back ({ p.name, p.developer, (int) p.player, patchmaps::keyOf (p), p.library + "\x01" + p.group + "\x01" + p.name });
            if (patches::matches (p, words)) which.push_back (i);
        }
        groups = browse::arrange (entries, which, s);
        for (int g = 0; g < (int) groups.size(); ++g)
        {
            lines.push_back ({ g, -1, (int) groups[(size_t) g].items.size() });
            if (isShut (g)) continue;
            for (int i : groups[(size_t) g].items) lines.push_back ({ -1, i, 0 });
        }
    }

    bool isShut (int g) const
    {
        if (searching || g < 0 || g >= (int) groups.size()) return false;
        const auto& group = groups[(size_t) g];
        return group.kind >= 0 ? shut[(size_t) group.kind] : s.shut.count (group.developer) > 0;
    }

    kf::String headingName (int g) const
    {
        if (g < 0 || g >= (int) groups.size()) return {};
        return groups[(size_t) g].kind >= 0 ? kf::String (patches::playerName ((patches::Player) groups[(size_t) g].kind)) : kf::String (groups[(size_t) g].developer);
    }
    static int starWidth() { return theme::px (20); }

    const patches::Patch* at (int row) const
    {
        if (row < 0 || row >= (int) lines.size() || lines[(size_t) row].index < 0) return nullptr;
        return &all[(size_t) lines[(size_t) row].index];
    }

    int getNumRows() override { return (int) lines.size() + (lines.empty() ? 1 : 0); }

    static int pillWidth() { return theme::px (58); }

    void paintListBoxItem (int row, Pen& g, int w, int h, bool selected) override
    {
        if (lines.empty())
        {
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawFittedText (reading ? kf::String ("Reading the players' lists") + kf::String::fromUTF8 ("\xe2\x80\xa6")
                              : read ? (searching ? kf::String ("No patch has those words.")
                                       : s.favouritesOnly ? kf::String ("No favourite patches yet. Click a patch's star to keep it here.")
                                                          : kf::String ("No players' patches found."))
                                     : kf::String(), 8, 0, w - 16, h, kf::draw::centredLeft, 2);
            return;
        }
        if (row < 0 || row >= (int) lines.size()) return;
        const auto& line = lines[(size_t) row];
        if (line.heading >= 0)
        {
            const bool open = ! isShut (line.heading);
            if (box != nullptr) theme::drawRowWash (g, w, h, searching ? 0.0f : box->overness (row), 0.0f);
            const float s = (float) theme::px (8);
            theme::drawFold (g, { theme::style::roomy + s * 0.5f, (float) h * 0.5f }, s, folding.openness (headingName (line.heading), open),
                             searching ? theme::textSecondary : theme::text);
            const int x = theme::style::roomy + theme::px (8) + theme::px (6);
            g.setColour (theme::text);
            g.setFont (theme::font (theme::bodyPoints, true));
            g.drawText (headingName (line.heading), x, 0, w - 60 - x, h, kf::draw::centredLeft, true);
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText (kf::String (line.count), w - 60, 0, 60 - theme::style::roomy, h, kf::draw::centredRight, false);
            return;
        }
        const auto* p = at (row);
        if (! p) return;
        if (box != nullptr) theme::drawRowWash (g, w, h, box->overness (row), box->chosenness (row));
        (void) selected;
        drawFavouriteStar (g, kf::draw::IntRect (4, 0, starWidth(), h).toFloat(), isFavourite (*p));
        const int x = 4 + starWidth() + 2;
        const int textW = w - x - 8 - pillWidth() - 6;
        g.setColour (theme::text);
        g.setFont (theme::font());
        g.drawText (kf::String (p->name), x, 0, textW, h * 3 / 5, kf::draw::bottomLeft, true);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        auto where = kf::String (p->library) + (p->group.empty() ? kf::String() : kf::String::fromUTF8 (" \xe2\x80\xba ") + kf::String (p->group));
        // Under its maker's heading, which player too.
        if (s.grouping == browse::Grouping::ByDeveloper) where = kf::String (patches::playerName (p->player)) + kf::String::fromUTF8 ("  \xc2\xb7  ") + where;
        // Its articulation map, when linked (0184), before where it is: it's what was chosen.
        if (const auto map = mapOf (*p); map.isNotEmpty()) where = "Map: " + map + kf::String::fromUTF8 ("  \xc2\xb7  ") + where;
        g.drawText (where, x, h * 3 / 5, textW, h * 2 / 5, kf::draw::topLeft, true);
        // The one click to a track.
        const auto pill = pillArea (w, h).toFloat();
        g.setColour (theme::rule);
        g.drawRoundedRectangle (pill.reduced (0.5f), pill.getHeight() * 0.5f, 1.0f);
        g.setColour (theme::text);
        g.drawText ("+ Track", pill.toNearestInt(), kf::draw::centred, false);
    }

    kf::draw::IntRect pillArea (int w, int h) const
    {
        const int ph = kf::smallest (h - 8, theme::px (20));
        return { w - 8 - pillWidth(), (h - ph) / 2, pillWidth(), ph };
    }

    void add (const patches::Patch& p) { patchsources::addOnNewTrack (c, p); }

    void listBoxItemDoubleClicked (int row, const uikf::Event&) override
    {
        if (const auto* p = at (row)) add (*p);
    }

    void listBoxItemClicked (int row, const uikf::Event& e) override
    {
        if (row >= 0 && row < (int) lines.size() && lines[(size_t) row].heading >= 0)
        {
            if (! e.mods.isPopupMenu()) toggle (lines[(size_t) row].heading);
            return;
        }
        const auto* found = at (row);
        if (! found) return;
        const auto p = *found;
        if (! e.mods.isPopupMenu())
        {
            // The event is the row's own: "+ Track" is at its right, the star at its left.
            if (box != nullptr && pillArea (box->getVisibleRowWidth(), box->getRowHeight()).contains (e.getPosition())) add (p);
            else if (e.x < 4 + starWidth() + 2) toggleFavourite (p);
            return;
        }
        kf::ui::Menu m;
        m.addItem ("Add to a New Track", [this, p] { add (p); });
        m.addSeparator();
        m.addItem (isFavourite (p) ? "Remove from Favourites" : "Add to Favourites", [this, p] { toggleFavourite (p); });
        m.addSeparator();
        m.addSubMenu ("Articulation Map", mapMenu (p));
        m.addItem (ui::u8 ("Link This Library\xe2\x80\x99s Maps\xe2\x80\xa6"), ! maps->maps.empty(), false, [this, p] { linkLibrary (p); });
        m.addSubMenu ("Maps Folders", foldersMenu());
        m.addSeparator();
        const kf::File file (kf::String (p.file));
        m.addItem (ui::words().showInFiles, file.existsAsFile(), false, [file] { file.revealToUser(); });
        uikf::show (m);
    }

    //==========================================================================
    // Articulation maps linked to patches (0184).
    kf::String mapOf (const patches::Patch& p) const
    {
        const auto it = links.maps.find (patchmaps::keyOf (p));
        return it == links.maps.end() ? kf::String() : kf::File (kf::String (it->second)).getFileNameWithoutExtension();
    }

    void link (const patches::Patch& p, const kf::String& mapPath)
    {
        if (mapPath.isEmpty()) links.maps.erase (patchmaps::keyOf (p));
        else links.maps[patchmaps::keyOf (p)] = mapPath.toStdString();
        patchsources::saveLinks (c, links);
        if (box) box->repaint();
    }

    kf::ui::Menu mapMenu (const patches::Patch& p)
    {
        kf::ui::Menu m;
        const auto key = patchmaps::keyOf (p);
        const auto it = links.maps.find (key);
        const kf::String current = it == links.maps.end() ? kf::String() : kf::String (it->second);
        if (current.isNotEmpty()) m.addItem (kf::File (current).getFileNameWithoutExtension(), true, true, [] {});
        if (maps->maps.empty())
        {
            m.addItem (ui::u8 ("Add a Maps Folder\xe2\x80\xa6"), [this] { addFolder(); });
        }
        else
        {
            bool sure = false;
            const auto guesses = patchmaps::guesses (p, *maps, 6, &sure);
            if (! guesses.empty())
            {
                m.addSectionHeader (sure ? "Kalibre's Guess" : "Kalibre's Guesses");
                for (int i : guesses)
                {
                    const auto& f = maps->maps[(size_t) i];
                    const kf::String path (f.path);
                    if (path == current) continue;
                    m.addItem (kf::String (f.name) + "   (" + kf::String (f.folders).fromLastOccurrenceOf ("/", false, false) + ")", [this, p, path] { link (p, path); });
                }
            }
            else m.addItem ("No map has this library's and patch's names", false, false, [] {});
        }
        m.addSeparator();
        m.addItem (ui::u8 ("Choose a Map\xe2\x80\xa6"), [this, p] { chooseMap (p); });
        m.addItem ("None", current.isNotEmpty(), false, [this, p] { link (p, {}); });
        return m;
    }

    void chooseMap (const patches::Patch& p)
    {
        kf::File start = links.folders.empty() ? kf::File::getSpecialLocation (kf::File::userHomeDirectory) : kf::File (kf::String (links.folders.front()));
        chooser.open ({ kf::ui::FilePanel::Kind::open, own ("Choose the articulation map for " + kf::String (p.name)), own (start), "*.expressionmap;*.plist;*.reabank" }, [this, p] (const kf::ui::FilePanel::Chosen& fc)
        {
            const auto f = fc.getResult();
            if (! f.existsAsFile()) return;
            if (! patchsources::readMap (f)) return c.say (f.getFileName() + " isn't an articulation map Kalibre can read.", true);
            link (p, f.getFullPathName());
            c.say (kf::String (p.name) + "'s articulation map is " + f.getFileNameWithoutExtension() + ".");
        });
    }

    kf::ui::Menu foldersMenu()
    {
        kf::ui::Menu m;
        for (auto& f : links.folders)
        {
            const kf::String folder (f);
            m.addItem ("Stop Looking in " + kf::File (folder).getFileName(), [this, folder]
            {
                links.folders.erase (std::remove (links.folders.begin(), links.folders.end(), folder.toStdString()), links.folders.end());
                patchsources::saveLinks (c, links);
                if (readAgain) readAgain();
            });
        }
        if (! links.folders.empty()) m.addSeparator();
        m.addItem (ui::u8 ("Add a Maps Folder\xe2\x80\xa6"), [this] { addFolder(); });
        return m;
    }

    void addFolder()
    {
        chooser.open ({ kf::ui::FilePanel::Kind::folder, "Choose a folder of articulation maps (Cubase expression maps)", own (kf::File::getSpecialLocation (kf::File::userHomeDirectory).getChildFile ("Downloads")) }, [this] (const kf::ui::FilePanel::Chosen& fc)
        {
            const auto f = fc.getResult();
            if (! f.isDirectory()) return;
            if (std::find (links.folders.begin(), links.folders.end(), f.getFullPathName().toStdString()) == links.folders.end())
                links.folders.push_back (f.getFullPathName().toStdString());
            patchsources::saveLinks (c, links);
            if (readAgain) readAgain();
        });
    }

    // Every patch of the library without a map, given Kalibre's guess: shown first, to link the
    // sure ones or every guess.
    void linkLibrary (const patches::Patch& of)
    {
        struct Pick { patches::Patch patch; kf::String map; bool sure; };
        std::vector<Pick> picks;
        int unmatched = 0;
        for (auto& p : all)
        {
            if (p.player != of.player || p.library != of.library || links.maps.count (patchmaps::keyOf (p))) continue;
            bool sure = false;
            const auto g = patchmaps::guesses (p, *maps, 1, &sure);
            if (g.empty()) { ++unmatched; continue; }
            picks.push_back ({ p, kf::String (maps->maps[(size_t) g.front()].path), sure });
        }
        const int sureCount = (int) std::count_if (picks.begin(), picks.end(), [] (const Pick& k) { return k.sure; });
        if (picks.empty())
            return c.say ("Kalibre has no guesses for " + kf::String (of.library).quoted() + "'s patches without maps"
                          + (unmatched > 0 ? kf::String (" (") + kf::String (unmatched) + " have none)." : kf::String (".")));
        kf::String text;
        int shown = 0;
        for (auto& k : picks)
        {
            if (++shown > 60) { text << kf::String::fromUTF8 ("\xe2\x80\xa6" "and ") << kf::String ((int) picks.size() - 60) << " more.\n"; break; }
            text << (k.sure ? kf::String::fromUTF8 ("\xe2\x9c\x93 ") : kf::String ("? ")) << kf::String (k.patch.name) << kf::String::fromUTF8 ("  \xe2\x86\x92  ")
                 << kf::File (k.map).getFileNameWithoutExtension() << "\n";
        }
        kf::ui::Question w (own ("Link " + kf::String (of.library) + kf::String::fromUTF8 ("\xe2\x80\x99s maps?")),
                            own (kf::String ((int) picks.size()) + " of its patches without a map have a guess; Kalibre is sure of the "
                                 + kf::String (sureCount) + kf::String::fromUTF8 (" marked \xe2\x9c\x93.")
                                 + (unmatched > 0 ? " " + kf::String (unmatched) + " have no guess." : kf::String())
                                 + " A link can be changed with a right-click."));
        w.addWords (text);
        w.addButton ("Link the Sure Ones (" + kf::String (sureCount) + ")", 1, kf::ui::Question::Key::returnKey);
        w.addButton ("Link Every Guess (" + kf::String ((int) picks.size()) + ")", 2);
        w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
        uikf::ask (w, [this, picks, library = kf::String (of.library)] (int r, const kf::ui::Question&)
        {
            if (r == 0) return;
            int linked = 0;
            for (auto& k : picks)
                if (r == 2 || k.sure) { links.maps[patchmaps::keyOf (k.patch)] = k.map.toStdString(); ++linked; }
            patchsources::saveLinks (c, links);
            if (box) box->repaint();
            c.say ("Linked " + kf::String (linked) + " of " + library.quoted() + kf::String::fromUTF8 ("\xe2\x80\x99s patches to their articulation maps."));
        });
    }

    std::function<void()> onToggled;
    std::function<void()> onChanged;   // a favourite or a folded maker: kept
    void toggle (int g)
    {
        if (searching || g < 0 || g >= (int) groups.size()) return;
        const auto name = headingName (g);
        const auto& group = groups[(size_t) g];
        if (group.kind >= 0) shut[(size_t) group.kind] = ! shut[(size_t) group.kind];
        else
        {
            if (! s.shut.erase (group.developer)) s.shut.insert (group.developer);
            if (onChanged) onChanged();
        }
        if (onToggled) onToggled();
        for (int row = 0; row < (int) lines.size(); ++row)
        {
            const int now = lines[(size_t) row].heading;
            if (now < 0 || headingName (now) != name) continue;
            folding.toggled (name, ! isShut (now));
            int end = row + 1;
            while (end < (int) lines.size() && lines[(size_t) end].heading < 0) ++end;
            if (box) box->rowsArrive (row + 1, end - row - 1);
            return;
        }
    }
    void toggleFavourite (const patches::Patch& p)
    {
        const auto key = patchmaps::keyOf (p);
        if (! s.favourites.erase (key)) s.favourites.insert (key);
        if (onChanged) onChanged();
        if (onToggled) onToggled();   // with ★ Only on, it goes
    }

    kf::String getNameForRow (int row) override
    {
        if (row >= 0 && row < (int) lines.size() && lines[(size_t) row].heading >= 0)
            return headingName (lines[(size_t) row].heading) + (isShut (lines[(size_t) row].heading) ? ", folded" : "");
        const auto* p = at (row);
        return p ? kf::String (p->name) + ", " + kf::String (p->library) + (isFavourite (*p) ? ", favourite" : "") : kf::String();
    }

    Controller& c;
    browse::Settings& s;
};

struct Browser::PresetList : public theme::ListBoxModel
{
    PresetList (Controller& ctrl) : c (ctrl) {}

    struct Entry { Id device; kf::String plugin; kf::File file; };
    std::vector<Entry> entries;
    theme::ListBox* box = nullptr;

    void refresh (const kf::String& filter)
    {
        entries.clear();
        const auto* t = c.project.track (c.focusTrack);
        if (! t) return;
        for (auto& d : t->devices)
            for (auto& f : c.presetsFor (d.plugin))
                if (filter.isEmpty() || f.getFileNameWithoutExtension().containsIgnoreCase (filter) || kf::String (d.plugin.name).containsIgnoreCase (filter))
                    entries.push_back ({ d.id, kf::String (d.plugin.name), f });
    }

    int getNumRows() override { return (int) entries.size(); }

    void paintListBoxItem (int row, Pen& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) entries.size()) return;
        const auto& e = entries[(size_t) row];
        if (box != nullptr) theme::drawRowWash (g, w, h, box->overness (row), box->chosenness (row));
        (void) selected;
        g.setColour (theme::text);
        g.setFont (theme::font());
        g.drawText (e.file.getFileNameWithoutExtension(), 8, 0, w - 16, h * 3 / 5, kf::draw::bottomLeft, true);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        g.drawText (e.plugin, 8, h * 3 / 5, w - 16, h * 2 / 5, kf::draw::topLeft, true);
    }

    void listBoxItemDoubleClicked (int row, const uikf::Event&) override
    {
        if (row >= 0 && row < (int) entries.size()) c.loadPreset (entries[(size_t) row].device, entries[(size_t) row].file);
    }

    // Right-click, as the Sounds tab (0125): load it, on a new track, show it, delete it.
    void listBoxItemClicked (int row, const uikf::Event& e) override
    {
        if (! e.mods.isPopupMenu() || row < 0 || row >= (int) entries.size()) return;
        const auto en = entries[(size_t) row];
        kf::ui::Menu m;
        m.addItem ("Load", [this, en] { c.loadPreset (en.device, en.file); });
        m.addItem ("Load on a New Track", [this, en] { c.presetOnNewTrack (en.device, en.file); });
        m.addSeparator();
        m.addItem (ui::words().showInFiles, [en] { en.file.revealToUser(); });
        m.addItem (ui::u8 ("Delete\xe2\x80\xa6"), [this, en]
        {
            kf::ui::Question w (own ("Delete the preset " + en.file.getFileNameWithoutExtension().quoted() + "?"), own ("It goes to " + kf::String (ui::words().trash) + "."));
            w.addButton ("Delete", 1, kf::ui::Question::Key::returnKey);
            w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
            uikf::ask (w, [this, en] (int r, const kf::ui::Question& asked)
            {
                if (r != 1) return;
                en.file.moveToTrash();
                c.say ("Deleted the preset " + en.file.getFileNameWithoutExtension().quoted() + ".");
                c.viewChanged();
            });
        });
        uikf::show (m);
    }

    Controller& c;
};

//==============================================================================
Browser::Browser (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::group, "Browser");
    setLively (true);   // the first panel with the new style and its movement (0207)
    for (auto* b : tabButtons()) b->flat = true;
    for (auto* b : { &pluginBox, &patchBox, &presetBox }) b->setCorner (theme::style::cornerPanel);
    for (auto* b : { &pluginsTab, &presetsTab, &patchesTab, &filesTab, &audioTab })
    {
        b->setRadioGroupId (3);
        b->setClickingTogglesState (true);
        jucePart.add (*b);
    }
    pluginsTab.onClick = [this] { showTab (Tab::Plugins); };
    filesTab.onClick = [this] { showTab (Tab::Files); };
    audioTab.onClick = [this] { showTab (Tab::Audio); };
    jucePart.add (cores, false);
    cores.onClick = [this]
    {
        c.engine.setParallel (cores.getToggleState());
        c.say (cores.getToggleState() ? "The tracks play on " + kf::String (c.engine.audioThreads()) + " cores at once."
                                      : kf::String ("Everything plays on one core, one track after another."));
    };
    presetsTab.onClick = [this] { showTab (Tab::Presets); };
    patchesTab.onClick = [this] { showTab (Tab::Patches); };
    jucePart.add (search);
    search.setTextToShowWhenEmpty ("Search", theme::textSecondary);
    search.setTitle ("Search");
    search.onTextChange = [this]
    {
        pictures::letGo();   // the rows shown change (0144)
        plugins->filter (search.getText());
        pluginBox.updateContent();
        sounds->setFilter (search.getText());
        presets->refresh (search.getText());
        presetBox.updateContent();
        patches->filter (search.getText());
        patchBox.updateContent();
        repaint();
    };
    jucePart.add (scan);
    scan.onClick = [this] { c.scanPlugins(); };
    jucePart.add (picturesButton);
    picturesButton.setToggleState (true, false);
    picturesButton.onClick = [this] { showPictures (picturesButton.getToggleState()); };

    // How the two lists are ordered, and their favourites (0185).
    lists = browse::load (listsFile().loadFileAsString().toStdString());
    for (auto* b : { &byType, &byDeveloper })
    {
        b->setRadioGroupId (42);
        b->setClickingTogglesState (true);
    }
    for (auto* b : { &byType, &byDeveloper, &favouritesOnly, &orderButton }) jucePart.add (*b, false);
    byType.onClick = [this] { shownOrder().grouping = browse::Grouping::ByType; orderChanged(); };
    byDeveloper.onClick = [this] { shownOrder().grouping = browse::Grouping::ByDeveloper; orderChanged(); };
    favouritesOnly.onClick = [this] { shownOrder().favouritesOnly = favouritesOnly.getToggleState(); orderChanged(); };
    orderButton.onClick = [this] { uikf::show (orderMenu(), &orderButton); };

    plugins = std::make_unique<PluginList> (c, lists.plugins, pluginBox);
    plugins->onToggled = [this] { refreshPlugins(); };
    plugins->onChanged = [this] { listsFile().replaceWithText (kf::String::fromUTF8 (browse::save (lists).c_str())); };
    plugins->filter ({});
    pluginBox.setModel (plugins.get());
    pluginBox.setRowHeight (theme::px (34));
    pluginBox.setTitle ("Plug-ins");
    jucePart.add (pluginBox);
    sounds = std::make_unique<LibraryView> (c);
    sounds->setVisible (false);
    add (*sounds);
    presets = std::make_unique<PresetList> (c);
    presets->box = &presetBox;
    presetBox.setModel (presets.get());
    presetBox.setRowHeight (theme::px (34));
    presetBox.setTitle ("Presets");
    jucePart.add (presetBox, false);
    patches = std::make_unique<PatchList> (c, lists.patches, patchBox);
    patches->onToggled = [this] { patches->filter (search.getText()); patchBox.updateContent(); patchBox.repaint(); };
    patches->onChanged = plugins->onChanged;
    patches->readAgain = [this] { readPatches(); };
    patchBox.setModel (patches.get());
    patchBox.setRowHeight (theme::px (34));
    patchBox.setTitle ("Patches");
    jucePart.add (patchBox, false);
    jucePart.add (readAgain, false);
    readAgain.onClick = [this] { readPatches(); };
    c.addChangeListener (this);

    c.engine.plugins().known().addChangeListener (this);
    pictures::changes().addChangeListener (this);
    showTab (Tab::Plugins);
}

// Shut (or opened): pictures are held only while they're on screen (0144).
void Browser::visibilityChanged()
{
    if (! isVisible()) pictures::letGo();
}

Browser::~Browser()
{
    *alive = false;
    c.removeChangeListener (this);
    c.engine.plugins().known().removeChangeListener (this);
    pictures::changes().removeChangeListener (this);
}

void Browser::refreshPlugins()
{
    // What's shown changes: the pictures held for rows no longer there go (0144);
    // those still shown are read again as they're drawn.
    pictures::letGo();
    plugins->filter (search.getText());
    pluginBox.updateContent();
    pluginBox.repaint();
}

bool Browser::showKeptPatches()
{
    // As the plug-ins are (0187): the list found before, at once, nothing read or searched, so a
    // new Kalibre doesn't ask again for the drives and folders. Look Again reads them all.
    patches->links = patchsources::loadLinks (c);
    auto kept = patchsources::loadKept (c, patches->links.folders);
    if (! kept) return false;
    patches->all = std::move (kept->patches);
    patches->maps = std::make_shared<patchmaps::Index> (std::move (kept->maps));
    patches->read = true;
    patches->said = kf::join (kept->said, " ");
    patches->filter (search.getText());
    patchBox.updateContent();
    patchBox.repaint();
    return true;
}

void Browser::readPatches()
{
    if (patches->reading) return;
    patches->reading = true;
    readAgain.setEnabled (false);
    patchBox.updateContent();
    patchBox.repaint();
    // The databases and the drives are read off the message thread: seconds, the first time.
    patches->links = patchsources::loadLinks (c);
    kf::Thread::launch ([this, alive = alive, folders = patches->links.folders]
    {
        auto found = std::make_shared<patchsources::Found> (patchsources::scan (folders));
        kf::messages::post ([this, alive, found]
        {
            if (! *alive) return;
            if (found->mapsFolderFound.isNotEmpty())   // Art Conductor's, found: kept as the maps folder
            {
                patches->links.folders.push_back (found->mapsFolderFound.toStdString());
                patchsources::saveLinks (c, patches->links);
            }
            patchsources::keep (c, *found, patches->links.folders);   // shown at once next time, as the plug-ins are (0187)
            patches->all = std::move (found->patches);
            patches->maps = std::make_shared<patchmaps::Index> (std::move (found->maps));
            patches->reading = false;
            patches->read = true;
            patches->said = kf::join (found->said, " ");
            readAgain.setEnabled (true);
            patches->filter (search.getText());
            patchBox.updateContent();
            patchBox.repaint();
            c.say ("Patches: " + patches->said + (patches->links.maps.empty() ? kf::String()
                       : " " + kf::String ((int) patches->links.maps.size()) + " patches linked to maps."), false, false, false);
        });
    });
}

std::array<bool, 3> Browser::shutHeadings() const { return plugins->shut; }
void Browser::setShutHeadings (std::array<bool, 3> shut) { plugins->shut = shut; refreshPlugins(); }
void Browser::toggleHeading (int role) { plugins->toggleRole (role); }

kf::File Browser::listsFile() const
{
    return c.engine.plugins().listFile().getSiblingFile ("Browser.json");
}

void Browser::orderChanged()
{
    listsFile().replaceWithText (kf::String::fromUTF8 (browse::save (lists).c_str()));
    showOrder();
    refreshPlugins();
    patches->filter (search.getText());
    patchBox.updateContent();
    patchBox.repaint();
}

void Browser::showOrder()
{
    const auto& o = shownOrder();
    byType.setButtonText (tab == Tab::Patches ? "By Player" : "By Type");
    byType.setToggleState (o.grouping == browse::Grouping::ByType, false);
    byDeveloper.setToggleState (o.grouping == browse::Grouping::ByDeveloper, false);
    favouritesOnly.setToggleState (o.favouritesOnly, false);
    // Short, to fit its quarter of the row; the menu says them in full.
    const kf::String name = o.shuffled ? "Shuffled" : o.order == browse::Order::ZToA ? "Z to A" : o.order == browse::Order::Listed ? "As Listed" : "A to Z";
    orderButton.setButtonText (name + kf::String::fromUTF8 (" \xe2\x96\xbe"));
}

kf::ui::Menu Browser::orderMenu()
{
    kf::ui::Menu m;
    const bool forPatches = tab == Tab::Patches;
    auto& o = shownOrder();
    auto choose = [this, forPatches] (browse::Order order)
    {
        auto& to = forPatches ? lists.patches : lists.plugins;
        to.shuffled = false;
        to.order = order;
        orderChanged();
    };
    if (forPatches)
        m.addItem ("As Each Library Lists Them", true, ! o.shuffled && o.order == browse::Order::Listed, [choose] { choose (browse::Order::Listed); });
    m.addItem ("A to Z", true, ! o.shuffled && o.order == browse::Order::AToZ, [choose] { choose (browse::Order::AToZ); });
    m.addItem ("Z to A", true, ! o.shuffled && o.order == browse::Order::ZToA, [choose] { choose (browse::Order::ZToA); });
    m.addSeparator();
    m.addItem (o.shuffled ? "Shuffle Again" : "Shuffle", true, o.shuffled, [this, forPatches]
    {
        auto& to = forPatches ? lists.patches : lists.plugins;
        to.shuffled = true;
        to.seed = (std::uint32_t) kf::Random::system().nextInt() | 1u;
        orderChanged();
        c.say (forPatches ? "Shuffled: the patches under each heading in a new order." : "Shuffled: the plug-ins under each heading in a new order.");
    });
    return m;
}
bool Browser::picturesShown() const { return plugins->showPictures; }
void Browser::showPictures (bool on)
{
    plugins->showPictures = on;
    picturesButton.setToggleState (on, false);
    refreshPlugins();
}

void Browser::changeListenerCallback (kf::ChangeBroadcaster* from)
{
    if (from == &c)
    {
        if (tab == Tab::Presets) { presets->refresh (search.getText()); presetBox.updateContent(); presetBox.repaint(); }
        return;
    }
    refreshPlugins();
}

Browser::Tab Browser::tabFromNumber (int n)
{
    switch (n)
    {
        case 1: return Tab::Files;
        case 2: return Tab::Audio;
        case 4: return Tab::Presets;
        case 6: return Tab::Patches;
        default: return Tab::Plugins;   // 3 and 5 were Studio and Keys, windows of their own now
    }
}

theme::HouseButton& Browser::buttonOf (Tab t)
{
    switch (t)
    {
        case Tab::Files: return filesTab;
        case Tab::Audio: return audioTab;
        case Tab::Presets: return presetsTab;
        case Tab::Patches: return patchesTab;
        default: return pluginsTab;
    }
}

kf::draw::Rect Browser::pillNow() const
{
    const float t = pill.now();
    const auto between = [t] (float a, float b) { return a + (b - a) * t; };
    return { between (pillFrom.x, pillTo.x), between (pillFrom.y, pillTo.y), between (pillFrom.w, pillTo.w), between (pillFrom.h, pillTo.h) };
}

// The page a little to one side while it comes in.
void Browser::placePage()
{
    const float dx = std::round ((1.0f - page.now()) * pageSide * theme::style::arriveFrom * 2.0f) * 0.5f;
    const auto buttons = tabButtons();
    for (auto* v : children())
        if (std::none_of (buttons.begin(), buttons.end(), [v] (const kf::ui::View* b) { return b == v; }))
            v->setTransform (kf::draw::Transform().translated (dx, 0.0f));
}

void Browser::showTab (Tab t)
{
    const auto place = [this] (Tab which) { const auto all = tabButtons(); return std::find (all.begin(), all.end(), &buttonOf (which)) - all.begin(); };
    const bool another = t != tab;
    if (another) pageSide = place (t) > place (tab) ? 1.0f : -1.0f;
    pillFrom = pillNow();
    tab = t;
    if (t != Tab::Plugins) pictures::letGo();   // none shown elsewhere (0144)
    pluginsTab.setToggleState (t == Tab::Plugins, false);
    filesTab.setToggleState (t == Tab::Files, false);
    audioTab.setToggleState (t == Tab::Audio, false);
    presetsTab.setToggleState (t == Tab::Presets, false);
    patchesTab.setToggleState (t == Tab::Patches, false);
    patchBox.setVisible (t == Tab::Patches);
    readAgain.setVisible (t == Tab::Patches);
    if (t == Tab::Patches && ! patches->read && ! showKeptPatches()) readPatches();
    presetBox.setVisible (t == Tab::Presets);
    if (t == Tab::Presets) { presets->refresh (search.getText()); presetBox.updateContent(); }
    pluginBox.setVisible (t == Tab::Plugins);
    scan.setVisible (t == Tab::Plugins);
    picturesButton.setVisible (t == Tab::Plugins);
    showOrder();   // the row itself shown by resized(), when there's room
    sounds->setVisible (t == Tab::Files);
    search.setVisible (t != Tab::Audio);
    cores.setVisible (t == Tab::Audio);
    cores.setToggleState (c.engine.isParallel(), false);
    cores.setButtonText ("Use Every Core (" + kf::String (ParallelGraph::coresToUse()) + ")");
    if (t == Tab::Audio && ! audio)
    {
        audio = std::make_unique<AudioSetup> (c.engine.devices(), c.engine.midiInputs());   // Kalibre's own (0199 layer 7, piece 5b)
        audio->onError = [this] (const kf::String& e) { c.say (e); };
        jucePart.add (*audio);
    }
    if (audio) audio->setVisible (t == Tab::Audio);
    const auto from = pillFrom;
    resized();   // the pill at its new place
    if (another)
    {
        pillFrom = from;
        pill.jump (0.0f);
        pill.to (1.0f, theme::style::slide);
        page.jump (0.0f);
        page.to (1.0f, theme::style::arrive);
    }
    repaint();
}

void Browser::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    for (auto& r : tabGrounds) theme::drawTabGround (g, r);
    g.setColour (theme::rule);
    g.fillRect (getWidth() - 1, 0, 1, getHeight());
}

// The accent over the tab that's on; and the page fading in, out of the browser's own ground.
void Browser::paintOver (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    std::vector<const kf::ui::Button*> tabs;
    for (auto* b : tabButtons()) tabs.push_back (b);
    theme::drawTabPill (g, pillNow().reduced (2.0f), tabs, theme::cornerRadius - 1.0f);
    if (page.now() >= 1.0f) return;
    g.setColour (theme::ground.withAlpha (1.0f - page.now()));
    g.fillRect (0, pageTop, getWidth() - 1, getHeight() - pageTop);
}

namespace
{
// A tab's name in the small size (as a button that high draws it), with a little either side.
int tabWidth (const theme::HouseButton& b) { return kf::draw::textWidthInt (b.getButtonText(), theme::font (theme::bodyPoints)) + 2 * theme::px (6); }
}

void Browser::resized()
{
    auto r = uikf::area (*this).reduced (theme::px (8));
    // The tabs on one strip, each as wide as its name wants and what's over shared out; when
    // that's too narrow, three and then two.
    tabGrounds.clear();
    const auto placeRow = [&] (std::vector<theme::HouseButton*> row)
    {
        auto strip = r.removeFromTop (theme::px (28));
        tabGrounds.push_back (strip.toFloat());
        int wanted = 0;
        for (auto* b : row) wanted += tabWidth (*b);
        const int spare = strip.getWidth() - wanted, n = (int) row.size();
        for (int i = 0; i < n; ++i)
            row[(size_t) i]->setBounds (i + 1 == n ? strip : strip.removeFromLeft (tabWidth (*row[(size_t) i]) + spare * (i + 1) / n - spare * i / n));
        r.removeFromTop (theme::style::tight);
    };
    int all = 0;
    for (auto* b : tabButtons()) all += tabWidth (*b);
    if (all <= r.getWidth()) placeRow ({ &pluginsTab, &presetsTab, &patchesTab, &filesTab, &audioTab });
    else
    {
        placeRow ({ &pluginsTab, &presetsTab, &patchesTab });
        placeRow ({ &filesTab, &audioTab });
    }
    for (auto* b : { &pluginBox, &patchBox, &presetBox }) if (b->getRowHeight() != theme::px (34)) b->setRowHeight (theme::px (34));   // as the text size is now
    pillFrom = pillTo = buttonOf (tab).bounds();
    pill.jump (1.0f);
    r.removeFromTop (theme::style::tight);
    pageTop = r.getY();
    if (tab != Tab::Audio)
    {
        auto row = r.removeFromTop (theme::px (26));
        if (tab == Tab::Plugins)
        {
            scan.setBounds (row.removeFromRight (scan.idealWidth (theme::smallControl)));
            row.removeFromRight (4);
            picturesButton.setBounds (row.removeFromRight (picturesButton.idealWidth (theme::smallControl)));
            row.removeFromRight (4);
        }
        if (tab == Tab::Patches)
        {
            readAgain.setBounds (row.removeFromRight (readAgain.idealWidth (theme::smallControl)));
            row.removeFromRight (4);
        }
        search.setBounds (row);
        r.removeFromTop (theme::px (6));
    }
    // The order's row, when there's room for it above at least a few rows of the list.
    const bool orderRow = (tab == Tab::Plugins || tab == Tab::Patches) && r.getHeight() >= theme::px (24) * 4;
    for (auto* b : { &byType, &byDeveloper, &favouritesOnly, &orderButton }) b->setVisible (orderRow);
    if (orderRow)
    {
        // As the Sounds tab's: four in a row (0185), each as wide as its words want, shared out.
        auto line = r.removeFromTop (theme::px (24));
        const std::array<theme::HouseButton*, 4> row { &byType, &byDeveloper, &favouritesOnly, &orderButton };
        int wanted = 0;
        for (auto* b : row) wanted += b->idealWidth (theme::smallControl);
        const int room = line.getWidth() - 4 * 3;
        int left = room;
        for (size_t i = 0; i < row.size(); ++i)
        {
            const int w = i + 1 == row.size() ? left : row[i]->idealWidth (theme::smallControl) * room / kf::largest (1, wanted);
            row[i]->setBounds (line.removeFromLeft (w));
            line.removeFromLeft (4);
            left -= w;
        }
        r.removeFromTop (theme::px (6));
    }
    pluginBox.setBounds (r);
    uikf::place (*sounds, r);
    presetBox.setBounds (r);
    patchBox.setBounds (r);
    if (tab == Tab::Audio)
    {
        cores.setBounds (r.removeFromTop (theme::px (26)).withWidth (cores.idealWidth (theme::smallControl)));
        r.removeFromTop (theme::px (6));
    }
    if (audio) audio->setBounds (r.toFloat());   // Kalibre's own device chooser
}

} // namespace kal
