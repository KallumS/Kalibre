#include "ArticulationManagerView.h"
#include "OwnTypes.h"

#include "Articulations.h"
#include "Browse.h"

#include <map>

namespace kal
{
using namespace juce;

ArticulationManagerView::ArticulationManagerView (Controller& ctrl) : c (ctrl)
{
    describe (kf::ui::Role::none, "Articulation Manager");
    maps.setModel (&mapsModel);
    arts.setModel (&artsModel);
    maps.setMultipleSelectionEnabled (true);
    maps.setTitle ("Articulation maps");
    arts.setTitle ("Articulations");
    for (auto* l : { &maps, &arts })
    {
        l->setRowHeight (theme::px (24));
        jucePart.add (*l);
    }
    for (auto* b : { &importButton, &importFolderButton, &useButton, &removeButton }) jucePart.add (*b);
    searchField.setTextToShowWhenEmpty ("Search", theme::textSecondary);
    searchField.setTitle ("Search the maps by name or folder");
    searchField.onTextChange = [this] { refresh(); };
    jucePart.add (searchField);
    importFolderButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Import a Folder of Articulation Maps", juce::File::getSpecialLocation (juce::File::userHomeDirectory));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories | FileBrowserComponent::canSelectMultipleItems,
                              [this] (const FileChooser& fc)
        {
            Array<juce::File> folders;
            for (auto& f : fc.getResults()) if (f.isDirectory()) folders.add (f);
            if (! folders.isEmpty()) importFolders (folders);
        });
    };
    arts.setMultipleSelectionEnabled (true);
    delayLabel.setFont (theme::font (theme::smallPoints));
    delayLabel.setJustificationType (Justification::centredRight);
    jucePart.add (delayLabel);
    delayField.setInputRestrictions (6, "-0123456789.");
    delayField.setTooltip ("The chosen articulations' delay in milliseconds: how much later they play (negative: earlier), "
                           "for a library whose notes speak late. Kept in the library and in this song. Press " + juce::String (ui::words().returnKey) + " to set it.");
    delayField.setTitle ("Delay of the chosen articulations, in milliseconds");
    delayField.setJustification (Justification::centredRight);
    delayField.onReturnKey = [this] { applyDelay(); };
    delayField.onFocusLost = [this] { applyDelay(); };
    jucePart.add (delayField);
    importButton.onClick = [this]
    {
        chooser = std::make_unique<FileChooser> ("Import Articulation Maps", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.expressionmap;*.plist;*.reabank");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                              [this] (const FileChooser& fc)
        {
            if (fc.getResults().isEmpty()) return;
            c.importArticulationMaps (fc.getResults());
            refresh();
        });
    };
    useButton.onClick = [this]
    {
        if (auto* r = chosenRow(); r && c.focus())
        {
            c.useArticulationMap (c.focusTrack, r->map);
            c.say ("The track " + kf::String (c.focus()->name).quoted() + " uses " + kf::String (r->map.name).quoted()
                   + ". Give notes articulations in the piano roll's articulation lane.", false, true);
            refresh();
        }
    };
    removeButton.onClick = [this]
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
    };
    c.addChangeListener (this);
    refresh();
}

ArticulationManagerView::~ArticulationManagerView()
{
    *alive = false;
    c.removeChangeListener (this);
}

void ArticulationManagerView::importFolders (const Array<juce::File>& folders)
{
    if (importing) return;
    const int count = Controller::countArticulationFiles (folders);
    auto go = [this, folders, count]
    {
        importing = true;
        importFolderButton.setEnabled (false);
        importButton.setEnabled (false);
        c.say ("Reading " + kf::String (count) + " articulation maps" + kf::String::fromUTF8 ("\xe2\x80\xa6"), false, false, false);
        // Read off the message thread: a folder like Art Conductor's holds thousands.
        Thread::launch ([this, alive = alive, folders]
        {
            auto read = std::make_shared<Controller::ReadMaps> (Controller::readArticulationFiles (folders));
            MessageManager::callAsync ([this, alive, read]
            {
                if (! *alive) return;
                c.addToArticulationLibrary (*read);
                importing = false;
                importFolderButton.setEnabled (true);
                importButton.setEnabled (true);
                refresh();
            });
        });
    };
    if (count < 2000) return go();
    // Thousands: each is in the library, and in the piano roll's menu, from then on.
    auto* w = new AlertWindow (juce::String::fromUTF8 ("Import ") + juce::String (count) + " Maps?",
                               folders[0].getFileName() + " holds " + juce::String (count) + " articulation maps with its folders. Each will be in the library "
                               "and in the piano roll's menu, under its folder. To use a folder's maps only for the browser's patches, "
                               "add it as a maps folder there instead (right-click a patch, Maps Folders).",
                               MessageBoxIconType::NoIcon);
    w->addButton ("Import " + juce::String (count), 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([go] (int r) { if (r == 1) go(); }), true);
}

void ArticulationManagerView::changeListenerCallback (ChangeBroadcaster*) { if (isShowing()) refresh(); }

void ArticulationManagerView::refresh()
{
    std::string keep, keepFolder;
    if (auto* r = chosenRow()) { keep = r->map.name; keepFolder = r->map.folder; }
    rows.clear();
    // Only those with every word searched for in their name or folder (0185).
    StringArray words;
    words.addTokens (searchField.getText(), " ", {});
    words.removeEmptyStrings();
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
    maps.updateContent();
    int sel = rows.empty() ? -1 : 0;
    for (int i = 0; i < (int) rows.size(); ++i) if (rows[(size_t) i].map.name == keep && rows[(size_t) i].map.folder == keepFolder) sel = i;
    if (sel >= 0) maps.selectRow (sel);
    chosenChanged();
    repaint();
}

void ArticulationManagerView::choose (int row) { maps.selectRow (row); }

const ArticulationManagerView::Row* ArticulationManagerView::chosenRow() const
{
    const int r = maps.getSelectedRow();
    return r >= 0 && r < (int) rows.size() ? &rows[(size_t) r] : nullptr;
}

void ArticulationManagerView::articulationsChosen()
{
    // The field shows the first chosen articulation's delay.
    const auto* r = chosenRow();
    const int first = arts.getSelectedRow();
    const bool any = r != nullptr && first >= 0 && first < (int) r->map.articulations.size();
    delayField.setEnabled (any);
    delayLabel.setEnabled (any);
    delayField.setText (any ? ui::number (r->map.articulations[(size_t) first].delayMs, 0) : juce::String(), dontSendNotification);
}

void ArticulationManagerView::applyDelay()
{
    const auto* r = chosenRow();
    if (! r || ! delayField.isEnabled()) return;
    std::set<int> which;
    for (int i = 0; i < (int) r->map.articulations.size(); ++i) if (arts.isRowSelected (i)) which.insert (i);
    if (which.empty()) return;
    const double ms = delayField.getText().trim().getDoubleValue();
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
    articulationsChosen();
    const auto* r = chosenRow();
    useButton.setEnabled (r != nullptr && c.focus() != nullptr && c.focus()->holdsClips());
    bool anyLibrary = false;
    for (int i = 0; i < (int) rows.size(); ++i) anyLibrary |= maps.isRowSelected (i) && rows[(size_t) i].inLibrary;
    removeButton.setEnabled (anyLibrary);
    repaint (infoArea.getX(), infoArea.getY(), infoArea.getWidth(), infoArea.getHeight());
}

void ArticulationManagerView::Maps::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) owner.rows.size()) return;
    const auto& r = owner.rows[(size_t) row];
    if (selected) { g.setColour (theme::rule); g.fillRect (0, 0, w, h); }
    g.setColour (theme::text);
    g.setFont (theme::font());
    const int nameW = r.map.folder.empty() ? w * 6 / 10 - 8 : w * 4 / 10 - 8;
    g.drawText (juce::String (r.map.name), 8, 0, nameW, h, Justification::centredLeft, true);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    const kf::String where = r.inLibrary && r.inSong ? "Library, This Song" : r.inLibrary ? "Library" : "This Song";
    const kf::String tail = kf::String ((int) r.map.articulations.size()) + ui::u8 (" \xc2\xb7 ") + where;
    const int tailW = jmin (w * 4 / 10 - 8, GlyphArrangement::getStringWidthInt (g.getCurrentFont(), toJuce (tail)) + 4);
    g.drawText (toJuce (tail), w - 8 - tailW, 0, tailW, h, Justification::centredRight, true);
    // Its folder (0185), its last parts if it's long: where it is in the library.
    if (! r.map.folder.empty())
    {
        // Its last parts when it's long: the library is what tells maps of one name apart.
        const int room = w - 8 - tailW - 6 - (8 + nameW + 6);
        StringArray parts;
        parts.addTokens (juce::String (r.map.folder), "/", {});
        parts.removeEmptyStrings();
        kf::String shown = parts.joinIntoString (ui::u8 (" \xe2\x80\xba "));
        for (int from = 1; from < parts.size() && GlyphArrangement::getStringWidthInt (g.getCurrentFont(), toJuce (shown)) > room; ++from)
        {
            StringArray tail (parts);
            tail.removeRange (0, from);
            shown = ui::u8 ("\xe2\x80\xa6 \xe2\x80\xba ") + tail.joinIntoString (ui::u8 (" \xe2\x80\xba "));
        }
        g.drawText (toJuce (shown), 8 + nameW + 6, 0, room, h, Justification::centredRight, true);
    }
}

juce::String ArticulationManagerView::Maps::getTooltipForRow (int row)
{
    if (row < 0 || row >= (int) owner.rows.size()) return {};
    const auto& m = owner.rows[(size_t) row].map;
    return m.folder.empty() ? juce::String (m.name) : juce::String (articulations::folderWords (m.folder)) + ui::u8 (" \xe2\x80\xba ") + juce::String (m.name);
}

int ArticulationManagerView::Arts::getNumRows()
{
    auto* r = owner.chosenRow();
    return r ? (int) r->map.articulations.size() : 0;
}

void ArticulationManagerView::Arts::paintListBoxItem (int row, Graphics& g, int w, int h, bool selected)
{
    auto* r = owner.chosenRow();
    if (! r || row < 0 || row >= (int) r->map.articulations.size()) return;
    const auto& a = r->map.articulations[(size_t) row];
    if (selected) { g.setColour (theme::rule); g.fillRect (0, 0, w, h); }
    g.setColour (a.colour ? Colour (a.colour) : theme::control);
    g.fillRoundedRectangle (6.0f, (float) h * 0.25f, 6.0f, (float) h * 0.5f, 2.0f);
    g.setColour (theme::text);
    g.setFont (theme::font());
    g.drawText (juce::String (a.name), 18, 0, w * 4 / 10 - 18, h, Justification::centredLeft, true);
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    kf::String sends = articulations::describe (a);
    if (a.delayMs != 0) sends << ui::u8 (" \xc2\xb7 ") << ui::number (a.delayMs, 0) << " ms";
    g.drawText (toJuce (sends), w * 4 / 10, 0, w * 6 / 10 - 8, h, Justification::centredLeft, true);
}

void ArticulationManagerView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    kf::String info;
    if (auto* r = chosenRow())
        info = kf::String (r->map.name) + (r->map.folder.empty() ? kf::String() : " (" + kf::String (articulations::folderWords (r->map.folder)) + ")")
               + ": " + kf::String ((int) r->map.articulations.size()) + " articulations, what each sends before its note. "
               "Choose articulations to set their delay.";
    else
        info = searchField.getText().isNotEmpty() ? kf::String ("No map has those words in its name or folder.")
                                                  : kf::String ("No articulation maps yet. Import a Cubase expression map, a Logic articulation set or a Reaticulate bank, or a folder of them.");
    if (auto* t = c.focus())
        info << " The chosen track is " << kf::String (t->name).quoted() << ".";
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawFittedText (toJuce (info), infoArea, Justification::centredLeft, 2);
}

void ArticulationManagerView::resized()
{
    auto r = uikf::area (*this).reduced (theme::px (8), theme::px (6));
    auto bar = r.removeFromTop (theme::px (24));
    for (auto* b : { &importButton, &importFolderButton, &useButton, &removeButton })
    {
        b->setBounds (bar.removeFromLeft (b->idealWidth (theme::smallControl)));
        bar.removeFromLeft (theme::px (6));
    }
    searchField.setBounds (bar.removeFromRight (jmin (bar.getWidth(), theme::px (220))));
    r.removeFromTop (theme::px (4));
    infoArea = r.removeFromTop (theme::px (30));
    maps.setBounds (r.removeFromLeft (r.getWidth() * 2 / 5));
    r.removeFromLeft (theme::px (8));
    auto field = r.removeFromBottom (theme::px (26));
    r.removeFromBottom (theme::px (4));
    delayField.setBounds (field.removeFromRight (theme::px (70)));
    field.removeFromRight (theme::px (6));
    delayLabel.setBounds (field.removeFromRight (theme::px (90)));
    arts.setBounds (r);
}

//==============================================================================
ArticulationManagerWindow::ArticulationManagerWindow (Controller& c)
    : DocumentWindow ("Articulation Manager", theme::ground, DocumentWindow::closeButton)
{
    setUsingNativeTitleBar (true);
    auto* carried = new uikf::Carried<ArticulationManagerView> (c);
    manager = &carried->get();
    setContentOwned (carried, false);
    setResizable (true, false);
    setResizeLimits (640, 320, 10000, 10000);
    setSize (900, 520);
}

bool ArticulationManagerWindow::keyPressed (const KeyPress& k)
{
    if (k == KeyPress ('w', ModifierKeys::commandModifier, 0) || k.getKeyCode() == KeyPress::escapeKey)
    {
        setVisible (false);
        return true;
    }
    return DocumentWindow::keyPressed (k);
}

} // namespace kal
