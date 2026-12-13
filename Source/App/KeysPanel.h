/*
    KeysPanel - the Keys window, Help > Keys... (decision 0045): every command and its
    key. Click one, then press the key it should have; Esc leaves it as it
    was, Delete takes its key away.
*/

#pragma once

#include "UiJuce.h"

#include "Controller.h"
#include "Keys.h"
#include "Theme.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2); its list and buttons JUCE's until layer 4.
class KeysPanel : public kf::ui::View, private juce::ListBoxModel
{
public:
    KeysPanel (Keys&);
    void resized() override;
    void paint (kf::draw::Canvas&) override;
    bool keyPressed (const kf::ui::Key&) override;
    void refresh();

private:
    Keys& keys;
    juce::ListBox list;
    theme::HouseButton resetOne { "Default Key", "Give the chosen command its usual key back." };
    theme::HouseButton resetAll { "All Defaults", "Every command back to its usual key." };
    int capturing = -1;
    uikf::JuceChildren jucePart { *this };

    int getNumRows() override { return (int) keys.all().size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
};

} // namespace kal
