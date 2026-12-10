/*
    Browser - the panel on the left (View > Browser): plug-ins, files and
    the audio set-up, inside the window like everything else.

    Presets (decision 0039): the saved presets of the chosen track's
    plug-ins; double-click one to load it.
    Plug-ins: search by name or maker; drag one onto a track, or double-click
    to add it to the chosen track; a heading folds its plug-ins away, and a
    plug-in with a picture (0138) shows it under its name. Sounds (decision 0094): the samples and
    MIDI files in the folders chosen, to hear, keep as favourites, and drag
    onto a track (LibraryView). Patches (decision 0183): every sampler player's
    patches (SINE, Kontakt, Engine), each a click from a track of its own
    (PatchSources). Audio: the interface, sample rate and buffer size.
    The keys and the studio were tabs here too; they're settings windows of
    their own now (Help > Keys..., File > Studio..., SettingsWindows.h).
*/

#pragma once

#include "Controller.h"
#include "LibraryView.h"
#include "Theme.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <array>

namespace kal
{

class Browser : public juce::Component, private juce::ChangeListener
{
public:
    explicit Browser (Controller&);
    ~Browser() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    // The numbers are saved in workspaces: 3 and 5 (Studio and Keys, now windows) aren't used again.
    enum class Tab { Plugins = 0, Files = 1, Audio = 2, Presets = 4, Patches = 6 };
    static Tab tabFromNumber (int);
    void showTab (Tab);
    Tab shownTab() const { return tab; }
    LibraryView& library() { return *sounds; }
    juce::ListBox& pluginList() { return pluginBox; }   // tests
    juce::ListBox& patchList() { return patchBox; }     // tests
    // The players' patches read again (in the background); the first time the Patches tab is shown.
    void readPatches();
    // The Plug-ins tab's headings folded away (0138): MIDI Effects, Instruments,
    // Audio Effects. Kept between starts (MainComponent).
    std::array<bool, 3> shutHeadings() const;
    void setShutHeadings (std::array<bool, 3>);
    void toggleHeading (int role);
    // Plug-ins' pictures under their names (0138), or names only. Kept between starts.
    bool picturesShown() const;
    void showPictures (bool);

private:
    Controller& c;
    theme::HouseButton pluginsTab { "Plug-ins", "Every plug-in found on this " + juce::String (ui::words().computer) + "." };
    theme::HouseButton filesTab { "Sounds", "Samples and MIDI files from your folders, to hear and drag into the song." };
    theme::HouseButton audioTab { "Audio", "The audio interface, sample rate and buffer size." };
    theme::HouseButton presetsTab { "Presets", "Saved presets for the chosen track's plug-ins." };
    theme::HouseButton patchesTab { "Patches", "Every patch of SINE Player, Kontakt and Engine Player, and every UVI soundbank, each a click from a track of its own." };
    theme::HouseButton readAgain { "Look Again", "Read the players' lists again, for patches installed since." };
    theme::HouseButton scan { ui::u8 ("Scan"), "Look for plug-ins installed since the last scan." };
    theme::HouseButton picturesButton { "Pictures", "Show each plug-in's picture under its name. Off: names only. "
                                                    "Pictures are taken in the Plug-in Manager, or with the camera button on a plug-in.", true };
    juce::TextEditor search;

    struct PluginList;
    struct PresetList;
    struct PatchList;
    std::unique_ptr<PatchList> patches;
    juce::ListBox patchBox;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // for the patches read in the background
    std::unique_ptr<PresetList> presets;
    juce::ListBox presetBox;
    std::unique_ptr<PluginList> plugins;
    std::unique_ptr<LibraryView> sounds;
    std::unique_ptr<juce::AudioDeviceSelectorComponent> audio;
    // Every performance core, or the audio thread alone (decision 0078).
    theme::HouseButton cores { "Use Every Core", "Play the tracks on all the " + juce::String (ui::words().computer) + "'s performance cores at once, not one after another. "
                                                  "Off: everything on one core, as before.", true };
    juce::ListBox pluginBox;
    Tab tab = Tab::Plugins;

    void refreshPlugins();
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
};

} // namespace kal
