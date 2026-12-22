#include "KeysPanel.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "Pen.h"

namespace kal
{

KeysPanel::KeysPanel (Keys& k) : keys (k)
{
    describe (kf::ui::Role::none, "Keys");
    setWantsKeyboardFocus (true);
    list.setModel (this);
    list.setRowHeight (theme::px (24));
    list.setCorner (theme::style::cornerPanel);
    list.setTitle ("Commands and their keys");
    list.setWantsKeyboardFocus (false);
    jucePart.add (list);
    for (auto* b : { &resetOne, &resetAll }) jucePart.add (*b);
    resetOne.onClick = [this]
    {
        const int row = list.getSelectedRow();
        if (row >= 0 && row < (int) keys.all().size()) keys.reset (keys.all()[(size_t) row].id);
        refresh();
    };
    resetAll.onClick = [this] { keys.resetAll(); refresh(); };
}

void KeysPanel::refresh()
{
    list.updateContent();
    list.repaint();
    repaint();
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
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawFittedText ("Click a command, then press its new key. Esc leaves it; Delete takes its key away.",
                      uikf::area (*this).removeFromTop (theme::px (34)), kf::draw::topLeft, 2);
}

void KeysPanel::resized()
{
    if (list.getRowHeight() != theme::px (24)) list.setRowHeight (theme::px (24));   // as the text size is now
    auto r = uikf::area (*this);
    r.removeFromTop (theme::px (36));
    auto bottom = r.removeFromBottom (theme::px (28));
    resetOne.setBounds (bottom.removeFromLeft (resetOne.idealWidth (theme::smallControl)));
    bottom.removeFromLeft (6);
    resetAll.setBounds (bottom.removeFromLeft (resetAll.idealWidth (theme::smallControl)));
    r.removeFromBottom (6);
    list.setBounds (r);
}

} // namespace kal
