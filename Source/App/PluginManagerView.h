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
#include "Text.h"
#include "Theme.h"
#include "PluginPictures.h"
#include "Uikf.h"

#include <optional>

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its list, search and buttons JUCE's inside it.
class PluginManagerView : public kf::ui::View, private theme::ListBoxModel, private kf::ChangeListener
{
public:
    explicit PluginManagerView (Controller&);
    ~PluginManagerView() override;
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void mouseDown (const kf::ui::Mouse&) override;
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
    theme::TextBox search;
    theme::HouseButton scanNew { "Scan for New Plug-ins", "Look for plug-ins installed since the last scan. Each is opened in a helper, so one that crashes can't close Kalibre." };
    theme::HouseButton scanAgain { "Scan Again", "Look at the chosen plug-ins again, as if new: for one that crashed before and has been updated since." };
    theme::HouseButton turnOff { "Turn Off", "Leave the chosen plug-ins out of the browser and the menus, and never load them." };
    theme::HouseButton turnOn { "Turn On", "Turn the chosen plug-ins back on. One that crashed or hung is scanned again first, and stays off if it still does." };
    theme::HouseButton reveal { ui::words().showInFiles, "Show the chosen plug-in's file." };
    theme::HouseButton report { "Random Settings Report...", "Write every control of every plug-in to a file on your Desktop, each marked as one a plug-in's Random "
                                                             "changes or leaves alone, and why. Each plug-in is opened in a helper, so this takes a few minutes." };
    // Pictures of the plug-ins' windows, for the browser (0138).
    theme::HouseButton takePictures { "Take Pictures", "Open each plug-in that has no picture yet in a window of its own, take a picture of it once it has drawn, "
                                                       "and close it, one after another. The pictures show in the browser under each plug-in's name. "
                                                       "Right-click chosen plug-ins to take theirs again." };
    std::unique_ptr<pictures::Taker> taker;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // the taker's news reaches only a view still here
    kf::String takingNow;   // "3 of 40: Serum" while pictures are taken
    void startPictures (std::vector<kf::plugins::Description>);
    theme::HouseButton onlyOff { "Only Turned Off", "Show only the plug-ins that are turned off.", true };
    // The list in three parts, or all of it (0131).
    theme::HouseButton allKinds { "All Kinds", "Every plug-in.", true };
    theme::HouseButton midiKind { "MIDI Effects", "Only MIDI effects, and the instruments that send MIDI.", true };
    theme::HouseButton instrumentKind { "Instruments", "Only instruments.", true };
    theme::HouseButton effectKind { "Audio Effects", "Only audio effects.", true };
    std::optional<DeviceRole> showKind;

    std::vector<Row> rows;
    int sortColumn = 0;
    bool sortUp = true;

    kf::draw::IntRect headerArea, infoArea;
    std::vector<int> columnEdges (int width) const;
    std::vector<const Row*> chosen() const;
    void updateButtons();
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
    uikf::Children jucePart { *this };   // last: lets go of the list and buttons first
};

// The window it's shown in: closed with its close button, Command-W or Esc.
class PluginManagerWindow : public SettingsWindow
{
public:
    explicit PluginManagerWindow (Controller&);
    PluginManagerView* manager = nullptr;   // what it shows
};

} // namespace kal
