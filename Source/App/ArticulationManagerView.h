/*
    ArticulationManagerView - File > Articulation Manager... (decision 0072),
    in a window of its own, as the Plug-in Manager (settings may have windows,
    decision 0002 amended).

    The articulation maps kept between songs (the library) and those in this
    song. Import Cubase expression maps, Logic articulation sets and
    Reaticulate banks (what BabylonWaves Art Conductor makes, and REAPER's),
    one by one or a folder with its folders, each map keeping its folder (0185);
    see what each articulation sends; use a map on the chosen track; take
    maps out of the library. A map is chosen for a track in the piano roll's
    Velocity menu too.
*/

#pragma once

#include "Messages.h"
#include "SettingsWindow.h"
#include "Controller.h"
#include "Declared.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

// A panel that says what it shows (kf::ui::Declared, 0209).
class ArticulationManagerView : public kf::ui::Declared, private kf::ChangeListener
{
public:
    explicit ArticulationManagerView (Controller&);
    ~ArticulationManagerView() override;
    void paint (kf::draw::Canvas&) override;
    void refresh();

    struct Row
    {
        ArticulationMap map;
        bool inLibrary = false, inSong = false;
    };
    const std::vector<Row>& shownRows() const { return rows; }
    theme::ListBox& mapList() { return maps; }   // tests
    void choose (int row);
    void chooseArticulation (int row) { arts.selectRow (row); }
    void typeDelay (const kf::String& ms) { applyDelay (ms); }   // tests
    void search (const kf::String& words) { sought = words; refresh(); }   // tests
    void importFolders (const std::vector<kf::File>&);   // asks first when there are thousands; read in the background

private:
    Controller& c;
    struct Maps : public theme::ListBoxModel
    {
        ArticulationManagerView& owner;
        explicit Maps (ArticulationManagerView& o) : owner (o) {}
        int getNumRows() override { return (int) owner.rows.size(); }
        std::uint64_t rowKey (int row) override { const auto& m = owner.rows[(size_t) row].map; return theme::keyFor (m.folder + "/" + m.name); }
        void paintListBoxItem (int row, Pen&, int w, int h, bool selected) override;
        void selectedRowsChanged (int) override { owner.chosenChanged(); }
        kf::String getTooltipForRow (int row) override;
    } mapsModel { *this };
    struct Arts : public theme::ListBoxModel
    {
        ArticulationManagerView& owner;
        explicit Arts (ArticulationManagerView& o) : owner (o) {}
        int getNumRows() override;
        void paintListBoxItem (int row, Pen&, int w, int h, bool selected) override;
        void selectedRowsChanged (int) override { owner.update(); }
    } artsModel { *this };
    theme::ListBox maps, arts;
    kf::String searched;   // what the rows were last found with
    kf::String sought;     // the maps by name or folder (0185)
    // The chosen articulations' delay (decision 0082): later, or earlier when negative.
    theme::Label delayLabel { {}, "Delay (ms):" };
    void applyDelay (const kf::String& ms);
    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
    kf::String about() const;
    void chooseMaps();
    void chooseFolders();
    void useOnTrack();
    void removeFromLibrary();
    uikf::FilePanels chooser;
    std::vector<Row> rows;
    bool importing = false;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // for the maps read in the background
    const Row* chosenRow() const;
    void chosenChanged();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
};

class ArticulationManagerWindow : public SettingsWindow
{
public:
    explicit ArticulationManagerWindow (Controller&);
    ArticulationManagerView& view() { return *manager; }

private:
    ArticulationManagerView* manager = nullptr;
};

} // namespace kal
