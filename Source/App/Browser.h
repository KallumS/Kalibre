/*
    Browser - the panel on the left (View > Browser): plug-ins, files and
    the audio set-up, inside the window like everything else.

    Presets (decision 0039): the saved presets of the chosen track's
    plug-ins; double-click one to load it.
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
    The keys and the studio were tabs here too; they're settings windows of
    their own now (Help > Keys..., File > Studio..., SettingsWindows.h).
*/

#pragma once

#include "Messages.h"
#include "Browse.h"
#include "Controller.h"
#include "LibraryView.h"
#include "AudioSetup.h"
#include "Theme.h"
#include "Uikf.h"


#include <array>

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its lists and buttons JUCE's until layer 4.
class Browser : public kf::ui::View, private kf::ChangeListener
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
    void showTab (Tab);
    Tab shownTab() const { return tab; }
    LibraryView& library() { return *sounds; }
    theme::ListBox& pluginList() { return pluginBox; }   // tests
    theme::ListBox& patchList() { return patchBox; }     // tests
    theme::HouseButton& lookAgainButton() { return readAgain; }   // tests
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
    browse::Settings& patchOrder() { return lists.patches; }
    void orderChanged();   // shown again, and kept
    theme::HouseButton& byTypeButton() { return byType; }            // tests
    theme::HouseButton& byDeveloperButton() { return byDeveloper; }
    theme::HouseButton& favouritesOnlyButton() { return favouritesOnly; }
    kf::ui::Menu orderMenu();                                 // the order button's menu

    AudioSetup* audioSetup() { return audio.get(); }   // the Audio tab's, once it's been shown (tests)
private:
    Controller& c;
    theme::HouseButton pluginsTab { "Plug-ins", "Every plug-in found on this " + kf::String (ui::words().computer) + "." };
    theme::HouseButton filesTab { "Sounds", "Samples and MIDI files from your folders, to hear and drag into the song." };
    theme::HouseButton audioTab { "Audio", "The audio interface, sample rate and buffer size." };
    theme::HouseButton presetsTab { "Presets", "Saved presets for the chosen track's plug-ins." };
    theme::HouseButton patchesTab { "Patches", "Every patch of SINE Player, Kontakt and Engine Player, and every UVI soundbank, each a click from a track of its own." };
    theme::HouseButton readAgain { "Look Again", "Read the players' lists again, for patches installed or removed since. Until then, the patches found before are shown." };
    theme::HouseButton scan { ui::u8 ("Scan"), "Look for plug-ins installed since the last scan." };
    theme::HouseButton picturesButton { "Pictures", "Show each plug-in's picture under its name. Off: names only. "
                                                    "Pictures are taken in the Plug-in Manager, or with the camera button on a plug-in.", true };
    theme::TextBox search;
    // The Plug-ins and Patches tabs' order (0185), as the Sounds tab's buttons.
    theme::HouseButton byType { "By Type", "Under headings by type: instruments and effects, or each player's patches." };
    theme::HouseButton byDeveloper { "By Developer", "Under a heading for each developer, A to Z." };
    theme::HouseButton favouritesOnly { kf::String::fromUTF8 ("\xe2\x98\x85 Only"), "Show only favourites: those marked with a star. Click a star to mark one.", true };
    theme::HouseButton orderButton { kf::String::fromUTF8 ("A to Z \xe2\x96\xbe"), "The order under each heading: A to Z, Z to A, or shuffled." };
    browse::Lists lists;
    kf::File listsFile() const;
    browse::Settings& shownOrder() { return tab == Tab::Patches ? lists.patches : lists.plugins; }
    void showOrder();   // the buttons as the shown tab's order is

    struct PluginList;
    struct PresetList;
    struct PatchList;
    std::unique_ptr<PatchList> patches;
    theme::ListBox patchBox;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // for the patches read in the background
    std::unique_ptr<PresetList> presets;
    theme::ListBox presetBox;
    std::unique_ptr<PluginList> plugins;
    std::unique_ptr<LibraryView> sounds;
    std::unique_ptr<AudioSetup> audio;
    // Every performance core, or the audio thread alone (decision 0078).
    theme::HouseButton cores { "Use Every Core", "Play the tracks on all the " + kf::String (ui::words().computer) + "'s performance cores at once, not one after another. "
                                                  "Off: everything on one core, as before.", true };
    theme::ListBox pluginBox;
    Tab tab = Tab::Plugins;
    // The tabs: names on one sunken strip, the accent under the one shown sliding from one to the
    // next, and the page coming in from that side (0207).
    std::array<theme::HouseButton*, 5> tabButtons() { return { &pluginsTab, &presetsTab, &patchesTab, &filesTab, &audioTab }; }
    theme::HouseButton& buttonOf (Tab);
    std::vector<kf::draw::Rect> tabGrounds;   // one strip, or two when it's too narrow for one
    kf::draw::Rect pillFrom, pillTo;
    kf::draw::Rect pillNow() const;
    kf::ui::Motion pill { *this, 1.0f };
    float pageSide = 1.0f;                    // from the right, or the left
    int pageTop = 0;                          // under the tabs
    kf::ui::Motion page { *this, 1.0f, [this] { placePage(); repaint(); } };
    void placePage();

    void refreshPlugins();
    void changeListenerCallback (kf::ChangeBroadcaster*) override;   // the controller, the plug-in list and the pictures
    uikf::Children jucePart { *this };
};

} // namespace kal
