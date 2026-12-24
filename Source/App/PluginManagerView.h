/*
    PluginManagerView - Kalibre > Plug-in Manager... (decision 0047), in a
    window of its own: settings may have windows (decision 0002, amended).

    Every plug-in found, and every one turned off: those that crashed, hung or
    wouldn't open while being scanned, and those turned off by hand. Search,
    sort by any column, show only the ones turned off; scan for new ones, scan
    the chosen ones again, turn them off or on, show their files in the Finder.
    Right-click files the chosen ones as MIDI effects, instruments or audio
    effects (decision 0069). Take Pictures photographs each plug-in's window
    for the browser (decision 0138).
*/

#pragma once

#include "Messages.h"
#include "SettingsWindow.h"
#include "Controller.h"
#include "Declared.h"
#include "Text.h"
#include "Theme.h"
#include "PluginPictures.h"
#include "Uikf.h"

#include <optional>

namespace kal
{

// A panel that says what it shows (kf::ui::Declared, 0209).
class PluginManagerView : public kf::ui::Declared, private theme::ListBoxModel, private kf::ChangeListener
{
public:
    explicit PluginManagerView (Controller&);
    ~PluginManagerView() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void refresh();

    struct Row
    {
        kf::String name, maker, format, kind, file;   // read by the tests as JUCE's
        bool on = true;
        PluginManager::Reason reason = PluginManager::Reason::Crashed;
        kf::String detail;
        kf::plugins::Description desc;   // empty for a file turned off before it was read
        std::optional<DeviceRole> role; // unknown for a file turned off before it was read
        bool sendsMidi = false;
    };
    const std::vector<Row>& shownRows() const { return rows; }
    // The right-click's menu for these plug-ins: file them as a kind, take their pictures.
    kf::ui::Menu fileAsMenu (const std::vector<kf::plugins::Description>&);

private:
    Controller& c;
    theme::ListBox list;
    // The column heads over the list, lined up with its columns: click one to sort by it.
    struct Heads : public kf::ui::View
    {
        explicit Heads (PluginManagerView& o) : owner (o) {}
        void paint (kf::draw::Canvas&) override;
        void mouseDown (const kf::ui::Mouse&) override;
        int width() const;   // the list's, its scroll bar aside
        PluginManagerView& owner;
    } heads { *this };
    kf::String sought;
    bool onlyOff = false;
    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
    kf::String about() const;
    void scanAgain();
    void turnOff();
    void turnOn();
    // Pictures of the plug-ins' windows, for the browser (0138).
    void takePictures();
    std::unique_ptr<pictures::Taker> taker;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // the taker's news reaches only a view still here
    kf::String takingNow;   // "3 of 40: Serum" while pictures are taken
    void startPictures (std::vector<kf::plugins::Description>);
    std::optional<DeviceRole> showKind;   // the list in three parts, or all of it (0131)

    std::vector<Row> rows;
    int sortColumn = 0;
    bool sortUp = true;

    std::vector<int> columnEdges (int width) const;
    std::vector<const Row*> chosen() const;
    void showFileAsMenu();

    int getNumRows() override { return (int) rows.size(); }
    std::uint64_t rowKey (int row) override { const auto& r = rows[(size_t) row]; return theme::keyFor ((r.format + "|" + r.file + "|" + r.name).toStdString()); }
    kf::String shownFor;   // the search, kind and order the rows were last found with
    void paintListBoxItem (int row, Pen&, int w, int h, bool selected) override;
    void selectedRowsChanged (int) override;
    void listBoxItemClicked (int row, const uikf::Event&) override;
    kf::ui::RowSet selectionNow, selectionBefore;   // Option-click adds to the one before (decision 0053)
    kf::String getNameForRow (int row) override;
    void changeListenerCallback (kf::ChangeBroadcaster*) override;   // the controller and the plug-in list
};

// The window it's shown in: closed with its close button, Command-W or Esc.
class PluginManagerWindow : public SettingsWindow
{
public:
    explicit PluginManagerWindow (Controller&);
    PluginManagerView* manager = nullptr;   // what it shows
};

} // namespace kal
