#include "KeysPanel.h"
#include "OwnTypes.h"
#include "Parts.h"
#include "Pen.h"
#include "Uikf.h"

namespace kal
{

KeysPanel::KeysPanel (Keys& k) : keys (k)
{
    describe (kf::ui::Role::none, "Keys");
    setWantsKeyboardFocus (true);
    list.setModel (this);
    list.setCorner (theme::style::cornerPanel);
    list.setTitle ("Commands and their keys");
    list.setWantsKeyboardFocus (false);
    update();
}

kf::ui::Part KeysPanel::shows()
{
    using namespace parts;
    list.setRowHeight (theme::px (24));   // as the text size is now
    Words how;
    how.text = "Click a command, then press its new key. Esc leaves it; Delete takes its key away.";
    how.justify = kf::draw::topLeft;
    const auto resetOne = [this]
    {
        const int row = list.getSelectedRow();
        if (row >= 0 && row < (int) keys.all().size()) keys.reset (keys.all()[(size_t) row].id);
        refresh();
    };
    return column ({ words (std::move (how)).high (theme::px (34)),
                     gap (theme::px (36) - theme::px (34)),
                     held (list).rest(),
                     gap (6),
                     row ({ button ({ "Default Key", "Give the chosen command its usual key back.", resetOne }).ownWidth(),
                            gap (6),
                            button ({ "All Defaults", "Every command back to its usual key.", [this] { keys.resetAll(); refresh(); } }).ownWidth() }).high (theme::px (28)) });
}

void KeysPanel::refresh()
{
    list.updateContent();
    list.repaint();
}

void KeysPanel::paintListBoxItem (int row, Pen& g, int w, int h, bool selected)
{
    if (row < 0 || row >= (int) keys.all().size()) return;
    const auto& c = keys.all()[(size_t) row];
    theme::drawRowWash (g, w, h, list.overness (row), list.chosenness (row));
    (void) selected;
    g.setColour (theme::text);
    g.setFont (theme::font());
    g.drawText (c.name, 8, 0, w - 90, h, kf::draw::centredLeft, true);
    g.setColour (row == capturing ? theme::text : theme::textSecondary);
    const auto key = row == capturing ? kf::String ("Press a key") + ui::u8 ("\xe2\x80\xa6") : keys.textFor (c.id);
    g.drawText (key.isEmpty() ? ui::u8 ("\xe2\x80\x94") : key, w - 88, 0, 80, h, kf::draw::centredRight, false);
}

void KeysPanel::listBoxItemClicked (int row, const uikf::Event&)
{
    capturing = row;
    grabKeyboardFocus();
    refresh();
}

bool KeysPanel::keyPressed (const kf::ui::Key& k)
{
    using K = kf::ui::Key;
    if (capturing < 0 || capturing >= (int) keys.all().size()) return false;
    const auto id = keys.all()[(size_t) capturing].id;
    capturing = -1;
    if (k.code() == K::escape) { refresh(); return true; }
    if (k.code() == K::deleteForward || k.code() == K::backspace) keys.set (id, {});
    else keys.set (id, k.withoutCharacter());
    refresh();
    return true;
}

void KeysPanel::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
}

} // namespace kal
