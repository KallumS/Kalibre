// The same controls twice, for a screen reader's tests: once carried by JUCE,
// once by a window of Kalibre's own (each system's test compares the two).

#pragma once

#include "Theme.h"

#include <string>

namespace
{
// The same controls twice: once carried by JUCE, once by a window of Kalibre's own.
struct Heard
{
    struct Root : kf::ui::View {} root;
    kal::theme::HouseButton play { "Play" }, loop { "Loop" }, greyed { "Record" };
    kal::theme::TickBox metronome { kf::String ("Metronome") };
    kal::theme::Slider fader { kal::theme::Slider::LinearVertical, kal::theme::Slider::TextBoxBelow };
    kal::theme::ComboBox list { "Frame Rate" };
    kal::theme::Label name { {}, "Delay (ms):" };
    kal::theme::TextBox search;
    struct Box : kf::ui::View { Box() { describe (kf::ui::Role::group, "Transport"); } } box;
    struct Sounds : kal::theme::ListBoxModel
    {
        int getNumRows() override { return 30; }
        void paintListBoxItem (int, kal::Pen&, int, int, bool) override {}
        kf::String getNameForRow (int row) override { return kf::String (("Sound " + std::to_string (row + 1)).c_str()); }
    } sounds;
    kal::theme::ListBox list2 { "Sounds", &sounds };
    kal::theme::HouseButton inBox { "Stop" };
    Heard()
    {
        loop.setClickingTogglesState (true);
        loop.setToggleState (true, juce::dontSendNotification);
        play.setTooltip ("Plays from the cursor.");
        greyed.setEnabled (false);
        fader.setRange (-60, 6, 0.5);
        fader.setValue (-12);
        list.addItem ("Timecode 25", 1);
        list.addItem ("Timecode 30", 2);
        list.setSelectedId (1, kf::ui::ComboBox::Notify::none);
        search.setText ("Cello", false);
        for (kf::ui::View* v : std::initializer_list<kf::ui::View*> { &play, &loop, &greyed, &metronome, &fader, &list, &name, &search, &box, &list2 })
        {
            v->setVisible (true);
            root.add (*v);
        }
        inBox.setVisible (true);
        box.add (inBox);
        root.setBounds ({ 0, 0, 400, 400 });
        play.setBounds (kf::draw::Rect { 10, 10, 80, 28 });
        loop.setBounds (kf::draw::Rect { 100, 10, 80, 28 });
        greyed.setBounds (kf::draw::Rect { 190, 10, 80, 28 });
        metronome.setBounds (kf::draw::Rect { 10, 50, 120, 24 });
        fader.setBounds (kf::draw::Rect { 300, 50, 50, 180 });
        list.setBounds (kf::draw::Rect { 10, 90, 170, 24 });
        name.setBounds (kf::draw::Rect { 10, 130, 120, 24 });
        search.setBounds (kf::draw::Rect { 10, 170, 170, 24 });
        box.setBounds (kf::draw::Rect { 10, 210, 200, 60 });
        inBox.setBounds (kf::draw::Rect { 5, 5, 80, 28 });
        list2.setBounds (kf::draw::Rect { 220, 240, 170, 100 });
        list2.setRowHeight (20);
        list2.selectRow (2);
    }
};
} // namespace
