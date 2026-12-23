// The Notepad (Notepad.h, decision 0216): its words, kept as JSON, and its panel, a page
// to type into with a scroll bar beside it.
#include "Notepad.h"
#include "DeviceInstance.h"
#include "DevicePanel.h"
#include "Json.h"
#include "Theme.h"

#include <string>

namespace kal
{
PluginRef notepadRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "notepad";
    r.name = "Notepad";
    r.manufacturer = "Kalibre";
    return r;
}

std::unique_ptr<DeviceInstance> makeNotepad() { return std::make_unique<DeviceInstance> (std::make_unique<NotepadDevice>()); }

namespace
{
class NotepadPanel : public DevicePanel, private kf::ui::ScrollBar::Listener
{
public:
    NotepadPanel (DeviceInstance& held, NotepadDevice& d) : DevicePanel (held), notes (d)
    {
        describe (kf::ui::Role::group, "Notepad");
        page.setMultiLine (true);
        page.setIndents (theme::px (8), theme::px (6));
        page.setTitle ("Notes");
        page.setTextToShowWhenEmpty ("Click and type. Your notes are saved with the project.");
        page.setEscapeAndReturnKeysConsumed (true);
        page.onTextChange = [this] { notes.write (page.getText()); seen = notes.changes(); };
        page.onEscapeKey = [this] { page.giveAwayKeyboardFocus(); };   // the keys back to the song: Space plays
        page.onScroll = [this] { showScroll(); };
        addAndMakeVisible (page);
        bar.setSingleStepSize (theme::px (4));
        bar.setAutoHide (true);
        bar.addListener (this);
        addAndMakeVisible (bar);
        setResizable (true, true);
        setResizeLimits (theme::px (200), theme::px (100), theme::px (1600), theme::px (1200));
        setSize (theme::px (470), theme::px (260));   // as wide as its buttons over it in the rack
        look();
        onEachFrame ([this] { look(); });
    }
    ~NotepadPanel() override
    {
        // The last thing typed, if its word hasn't come yet.
        if (seen == notes.changes()) notes.write (page.getText());
        bar.removeListener (this);
    }

    void paint (kf::draw::Canvas& g) override
    {
        g.setColour (theme::ground);
        g.fillAll();
    }
    void resized() override
    {
        page.setFont (theme::font (theme::bodyPoints));
        const float w = (float) getWidth(), h = (float) getHeight(), across = (float) theme::px (10);
        page.setBounds (kf::draw::Rect { 0, 0, w - across, h });
        bar.setBounds (kf::draw::Rect { w - across, 0, across, h - (corner() != nullptr ? 18.0f : 0.0f) });
        showScroll();
    }

private:
    // Its words others than those typed here: a preset, an undo, a song given back.
    void look()
    {
        if (seen == notes.changes()) return;
        seen = notes.changes();
        page.setText (notes.words(), false);
    }
    void showScroll()
    {
        bar.setRangeLimits (0, page.contentHeight(), kf::ui::ScrollBar::Notify::none);
        bar.setCurrentRange (page.scrollPosition(), page.visibleHeight(), kf::ui::ScrollBar::Notify::none);
    }
    void scrollBarMoved (kf::ui::ScrollBar*, double start) override { page.setScrollPosition ((int) start); }

    NotepadDevice& notes;
    theme::TextBox page;
    theme::ScrollBar bar { true };
    int seen = -1;
};
} // namespace

NotepadDevice::NotepadDevice()
{
    // Its window, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<NotepadDevice> ([] (DeviceInstance& held, NotepadDevice& d) -> DevicePanel* { return new NotepadPanel (held, d); }), true);
    (void) panel;
}

void NotepadDevice::write (const kf::String& t)
{
    if (t == text) return;
    text = t;
    ++changeCount;
    tellStateChanged (Changed::settings);
}

std::vector<std::uint8_t> NotepadDevice::getState() const
{
    kf::json::Value v;
    v["kalibreNotepad"] = 1;
    v["text"] = text.toStdString();
    // A character broken in what was pasted is replaced, never a reason not to save.
    const auto bytes = v.dump (-1, ' ', false, kf::json::Value::error_handler_t::replace);
    return { bytes.begin(), bytes.end() };
}

void NotepadDevice::setState (const std::uint8_t* data, std::size_t size)
{
    kf::json::Value v;
    if (! kf::json::parse (kf::String (std::string (reinterpret_cast<const char*> (data), size)), v)) return;
    if (! kf::json::has (v, "kalibreNotepad") || ! kf::json::property (v, "text").is_string()) return;
    text = kf::String (kf::json::property (v, "text").get<std::string>());
    ++changeCount;
}

} // namespace kal
