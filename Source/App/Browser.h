/*
    Browser - the panel on the left (View > Browser): plug-ins, files and
    the audio set-up, inside the window like everything else.

    Presets (decision 0039): the saved presets of the chosen track's
    plug-ins, and under them the track presets (0162, 0217); double-click one
    to load it.
    Plug-ins: search by name or maker; drag one onto a track, or double-click
    to add it to the chosen track; a heading folds its plug-ins away, and a
    plug-in with a picture (0138) shows it under its name. Plug-ins and
    Patches are ordered as the Sounds tab is (0185): by type (or player) or
    by developer, A to Z, Z to A or shuffled, with a star for favourites and
    "★ Only" to show just those. Sounds (decision 0094): the samples and
    MIDI files in the folders chosen, to hear, keep as favourites, and drag
    onto a track (LibraryView). Patches (decision 0183): every sampler player's
    patches (SINE, Kontakt, Engine), each a click from a track of its own
    (PatchSources). Audio: the interface, sample rate and buffer size.
    Map, in all but Audio (0213): what the tab holds as a map to move around,
    in a window of its own (GalaxyMap).
    The keys and the studio were tabs here too; they're settings windows of
    their own now (Help > Keys..., File > Studio..., SettingsWindows.h).
*/

#pragma once

#include "Messages.h"
#include "Browse.h"
#include "Controller.h"
#include "Declared.h"
#include "GalaxyMap.h"
#include "LibraryView.h"
#include "AudioSetup.h"
#include "Lively.h"
#include "Theme.h"
#include "Uikf.h"


#include <array>
#include <optional>

namespace kal
{

// A panel that says what it shows (kf::ui::Declared, 0209): its tabs, and under them the page of
// the one that's on.
class Browser : public kf::ui::Declared, private kf::ChangeListener
{
public:
    explicit Browser (Controller&);
    ~Browser() override;
    void paint (kf::draw::Canvas&) override;
    void paintOver (kf::draw::Canvas&) override;
    void resized() override;
    void visibilityChanged() override;

    // The numbers are saved in workspaces: 3 and 5 (Studio and Keys, now windows) aren't used again.
    enum class Tab { Plugins = 0, Files = 1, Audio = 2, Presets = 4, Patches = 6 };
    static Tab tabFromNumber (int);
    void look (const kf::String& words);   // for these, in every tab's list
    // What's said over a tab's empty list: nothing found, or nothing there yet (UAT 23 December).
    kf::String nothingSaid (Tab) const;
    void showTab (Tab);
    Tab shownTab() const { return tab; }
    LibraryView& library() { return *sounds; }
    theme::ListBox& pluginList() { return pluginBox; }   // tests
    theme::ListBox& patchList() { return patchBox; }     // tests
    theme::ListBox& presetList() { return presetBox; }   // tests
    theme::HouseButton& lookAgainButton() { return *findAs<theme::HouseButton> ("look again"); }   // tests, on the Patches tab
    // The players' patches read again (in the background): by Look Again, and the first time the
    // Patches tab is shown when none were kept. Those kept (Patches.json, 0187) are shown instead
    // when there are some; false when there aren't.
    void readPatches();
    bool showKeptPatches();
    // The Plug-ins tab's headings folded away (0138): MIDI Effects, Instruments,
    // Audio Effects. Kept between starts (MainComponent).
    std::array<bool, 3> shutHeadings() const;
    void setShutHeadings (std::array<bool, 3>);
    void toggleHeading (int role);
    // Plug-ins' pictures under their names (0138), or names only. Kept between starts.
    bool picturesShown() const;
    void showPictures (bool);
    // How the Plug-ins and Patches tabs are ordered, and their favourites (0185); kept in
    // "Browser.json" beside the plug-in list whenever it changes.
    browse::Settings& pluginOrder() { return lists.plugins; }
    void orderChanged();   // shown again, and kept
    theme::HouseButton& byTypeButton() { return *findAs<theme::HouseButton> ("by type"); }   // tests
    theme::HouseButton& byDeveloperButton() { return *findAs<theme::HouseButton> ("by developer"); }
    theme::HouseButton& favouritesOnlyButton() { return *findAs<theme::HouseButton> ("favourites only"); }
    kf::ui::Menu orderMenu();                                 // the order button's menu

    // What a tab holds, as a map in a window of its own (0213): the Map button's. Each kept once
    // it's been opened, and brought up to date while it's open.
    void showMap (Tab);
    GalaxyMapWindow* mapOf (Tab) const;                         // nullptr until it's been shown
    void closeMaps();
    void mapsThemeChanged();
    std::function<void (SettingsWindow&)> onNewWindow;          // told of one just made: where it goes

    AudioSetup* audioSetup() { return audio.get(); }   // the Audio tab's, once it's been shown (tests)
private:
    Controller& c;
    theme::HouseButton pluginsTab { "Plug-ins", "Every plug-in found on this " + kf::String (ui::words().computer) + "." };
    theme::HouseButton filesTab { "Sounds", "Samples and MIDI files from your folders, to hear and drag into the song." };
    theme::HouseButton audioTab { "Audio", "The audio interface, sample rate and buffer size." };
    theme::HouseButton presetsTab { "Presets", "Saved presets for the chosen track's plug-ins, and your track presets." };
    theme::HouseButton patchesTab { "Patches", "Every patch of SINE Player, Kontakt and Engine Player, and every UVI soundbank, each a click from a track of its own." };
    kf::String sought;
    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;   // under the tabs
    kf::ui::Part pageOf (Tab);
    kf::ui::Part searchRow();
    kf::ui::Part orderRow();
    kf::ui::Part mapButton();
    // How the Plug-ins and Patches tabs are ordered, and their favourites (0185).
    browse::Lists lists;
    kf::File listsFile() const;
    browse::Settings& shownOrder() { return tab == Tab::Patches ? lists.patches : lists.plugins; }

    struct PluginList;
    struct PresetList;
    struct PatchList;
    struct Maps;
    std::unique_ptr<PatchList> patches;
    theme::ListBox patchBox;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // for the patches read in the background
    std::unique_ptr<PresetList> presets;
    theme::ListBox presetBox;
    std::unique_ptr<PluginList> plugins;
    std::unique_ptr<LibraryView> sounds;
    std::unique_ptr<AudioSetup> audio;
    theme::ListBox pluginBox;
    Tab tab = Tab::Plugins;
    // The tabs: names on one sunken strip (two when it's narrow), the accent under the one shown
    // sliding from one to the next, and the page coming in from that side (0207).
    std::array<theme::HouseButton*, 5> tabButtons() { return { &pluginsTab, &presetsTab, &patchesTab, &filesTab, &audioTab }; }
    theme::HouseButton& buttonOf (Tab);
    theme::Tabs tabs { *this, { &pluginsTab, &presetsTab, &patchesTab, &filesTab, &audioTab } };
    theme::Page page { *this, [this] (float dx) { placePage (dx); } };
    int pageTop = 0;                          // under the tabs
    void placePage (float dx);

    std::unique_ptr<Maps> maps;
    void mapsChanged (std::optional<Tab> only = std::nullopt);   // those open (or that one) asked again, in a moment
    void forgetMapPictures();                 // read again as they're come to
    GalaxyMap::Subject subjectOf (Tab);

    void refreshPlugins();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;   // the controller, the plug-in list and the pictures
};

} // namespace kal
