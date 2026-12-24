/*
    KeysPanel - the Keys window, Help > Keys... (decision 0045): every command and its
    key. Click one, then press the key it should have; Esc leaves it as it
    was, Delete takes its key away.
*/

#pragma once

#include "Controller.h"
#include "Declared.h"
#include "Keys.h"
#include "Theme.h"
#include "Uikf.h"

namespace kal
{

// A panel that says what it shows (kf::ui::Declared, 0209).
class KeysPanel : public kf::ui::Declared, private theme::ListBoxModel
{
public:
    KeysPanel (Keys&);
    void paint (kf::draw::Canvas&) override;
    bool keyPressed (const kf::ui::Key&) override;
    void refresh();

private:
    Keys& keys;
    theme::ListBox list;
    int capturing = -1;
    kf::ui::Part shows() override;

    int getNumRows() override { return (int) keys.all().size(); }
    void paintListBoxItem (int row, Pen&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const uikf::Event&) override;
};

} // namespace kal
