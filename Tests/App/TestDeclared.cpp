// The settings windows, each a panel that says what it shows (kf::ui::Declared, 0209): the
// same windows, to look at and to use, as before.
#include "Check.h"
#include "ArticulationManagerView.h"
#include "KeptUi.h"
#include "LibraryFolders.h"
#include "PluginManagerView.h"
#include "SettingsWindows.h"
#include "TheLook.h"
#include "Theme.h"

using namespace kal;
using kf::String;

namespace
{
template <typename V>
void every (kf::ui::View& v, const std::function<void (V&)>& f)
{
    if (auto* it = dynamic_cast<V*> (&v)) f (*it);
    const auto kids = v.children();
    for (auto* k : kids) every<V> (*k, f);
}

// The one with these words, or this title.
template <typename V>
V* named (kf::ui::View& in, const String& name)
{
    V* found = nullptr;
    every<V> (in, [&] (V& v)
    {
        String words = v.title();
        if constexpr (std::is_base_of_v<kf::ui::Button, V>) words = v.getButtonText();
        if (found == nullptr && words == name) found = &v;
    });
    return found;
}

struct Rig
{
    Rig() : engine (plugins), c (engine) { c.project = Project(); c.setStudio ({}); }
    ~Rig() { c.setStudio ({}); }
    PluginManager plugins;
    Engine engine;
    Controller c;
    testing::TheLook look;
};

void wait (int ms = 30) { kf::messages::runDispatchLoopUntil (ms); }
}

TEST ("declared (0209): the Studio window's ticks, choices and boxes set the studio, and show what it is however it was changed")
{
    Rig r;
    StudioWindow w (r.c);
    auto& in = w.content();
    const auto flip = [&] (const char* name, bool ControlSettings::* which)
    {
        auto* t = named<theme::TickBox> (in, name);
        CHECK (t != nullptr);
        if (t == nullptr) return;
        const bool was = r.c.studio.*which;
        CHECK (t->getToggleState() == was);
        t->click();
        CHECK (r.c.studio.*which == ! was);
        t = named<theme::TickBox> (in, name);
        CHECK ((t != nullptr && t->getToggleState() == ! was));
        if (t != nullptr) t->click();
        CHECK (r.c.studio.*which == was);
    };
    flip ("Clock and Song Position", &ControlSettings::sendClock);
    flip ("Timecode (MTC)", &ControlSettings::sendMtc);
    flip ("Machine Control (MMC)", &ControlSettings::sendMmc);
    flip ("Obey Machine Control", &ControlSettings::followMmc);
    flip ("Share Start and Stop", &ControlSettings::linkStartStop);

    std::vector<theme::ComboBox*> boxes;
    every<theme::ComboBox> (in, [&] (theme::ComboBox& b) { boxes.push_back (&b); });
    CHECK_EQ ((int) boxes.size(), 7);
    CHECK_EQ (boxes[0]->getText().toStdString(), std::string ("25 fps"));
    boxes[0]->setSelectedItemIndex (3, kf::ui::ComboBox::Notify::sync);
    CHECK_EQ (r.c.studio.mtcRate, 3);
    for (size_t i = 1; i < boxes.size(); ++i) CHECK_EQ (boxes[i]->getText().toStdString(), std::string ("None"));

    const auto type = [&] (const char* name, const char* words)
    {
        auto* f = named<theme::TextBox> (in, name);
        CHECK (f != nullptr);
        if (f == nullptr) return;
        f->setText (words, false);
        if (f->onReturnKey) f->onReturnKey();
    };
    type ("OSC port", "8123");
    type ("Reply to", " 10.0.0.7 ");
    type ("Reply port", "99999");
    type ("AI agents' port", "80");
    CHECK_EQ (r.c.studio.oscPort, 8123);
    CHECK_EQ (r.c.studio.oscReplyHost, std::string ("10.0.0.7"));
    CHECK_EQ (r.c.studio.oscReplyPort, 65535);
    CHECK_EQ (r.c.studio.mcpPort, 1024);
}

TEST ("declared (0209): a port that's not plugged in just now is still the one chosen after something else in the Studio window is changed")
{
    Rig r;
    ControlSettings s;
    s.clockOut = { "a port that's away" };
    s.followClock = s.mackieIn = s.mackieOut = s.huiIn = s.huiOut = s.followMtc = "a port that's away";
    r.c.setStudio (s);
    StudioWindow w (r.c);
    auto* t = named<theme::TickBox> (w.content(), "Timecode (MTC)");
    CHECK (t != nullptr);
    if (t == nullptr) return;
    t->click();
    s.sendMtc = true;
    CHECK (r.c.studio == s);
}

TEST ("declared (0209): the settings windows, drawn in two themes and two text sizes: every control in its window, none over another")
{
    Rig r;
    Keys keys;
    for (int i = 0; i < 40; ++i) keys.add (("c" + String (i)).toRawUTF8(), "Command " + String (i), kf::ui::Key ('a' + i % 26, kf::ui::Modifiers::command), [] {});
    const auto type = [&] (const char* name, bool instrument)
    {
        kf::plugins::Description d;
        d.name = name;
        d.pluginFormatName = "Kalibre";
        d.fileOrIdentifier = "test-gain:0";
        d.manufacturerName = "Tests";
        d.isInstrument = instrument;
        d.uniqueId = d.name.hashCode();
        r.plugins.known().addType (d);
    };
    for (const char* n : { "Abacus", "Bellows", "Carillon", "Dulcimer" }) type (n, n[0] < 'C');
    ArticulationMap map;
    map.name = "Strings";
    for (const char* n : { "Long", "Staccato", "Pizzicato" }) { Articulation a; a.name = n; map.articulations.push_back (a); }
    r.c.project.articulationMaps.push_back (map);

    LibraryView library (r.c);
    library.settings().folders = { "/Samples/Strings", "/Samples/Drums" };

    using Make = std::function<std::unique_ptr<SettingsWindow>()>;
    const std::vector<std::pair<std::string, Make>> windows {
        { "Studio", [&] { return std::make_unique<StudioWindow> (r.c); } },
        { "Keys", [&] { return std::make_unique<KeysWindow> (keys); } },
        { "PluginManager", [&] { return std::make_unique<PluginManagerWindow> (r.c); } },
        { "ArticulationManager", [&] { return std::make_unique<ArticulationManagerWindow> (r.c); } },
        { "LibraryFolders", [&] { return std::make_unique<LibraryFoldersWindow> (library); } },
    };
    const auto was = theme::currentPalette();
    for (int palette : { 0, 6 })
        for (int big = 0; big < 2; ++big)
        {
            theme::usePalette (palette);
            theme::setScale (big != 0 ? 1.25f : 1.0f);
            for (auto& [name, make] : windows)
            {
                auto w = make();
                const auto at = kf::ui::pointerNow();
                w->setTopLeftPosition ({ (int) at.x + 40, (int) at.y + 40 });
                w->setVisible (true);
                wait (60);
                testing::keptUi::show (String ("declared-") + name + "-" + String (palette) + (big != 0 ? "-big" : ""), w->snapshot (2.0f));
                std::vector<kf::ui::View*> all;
                every<kf::ui::View> (w->content(), [&] (kf::ui::View& v)
                {
                    const bool control = dynamic_cast<kf::ui::Button*> (&v) || dynamic_cast<kf::ui::ComboBox*> (&v) || dynamic_cast<kf::ui::TextBox*> (&v)
                                      || dynamic_cast<kf::ui::ListBox*> (&v);
                    if (control && v.isVisible()) all.push_back (&v);
                });
                CHECK (! all.empty());
                for (size_t i = 0; i < all.size(); ++i)
                {
                    const auto a = all[i]->bounds();
                    CHECK ((a.x >= 0 && a.y >= 0 && a.right() <= (float) all[i]->parent()->getWidth() && a.bottom() <= (float) all[i]->parent()->getHeight()));
                    for (size_t j = i + 1; j < all.size(); ++j)
                        if (all[j]->parent() == all[i]->parent() && a.intersects (all[j]->bounds()))
                        {
                            std::printf ("    %s: %s over %s\n", name.c_str(), all[i]->title().toRawUTF8(), all[j]->title().toRawUTF8());
                            CHECK (false);
                        }
                }
            }
        }
    theme::setScale (1.0f);
    theme::usePalette (was);
}

TEST ("declared (0209): the Plug-in Manager finds by its search, its kinds and Only Turned Off, and sorts by the head clicked")
{
    Rig r;
    const auto type = [&] (const char* name, const char* maker, bool instrument)
    {
        kf::plugins::Description d;
        d.name = name;
        d.pluginFormatName = "Kalibre";
        d.fileOrIdentifier = "test-gain:0";
        d.manufacturerName = maker;
        d.isInstrument = instrument;
        d.category = instrument ? "Instrument" : "Effect";
        d.numInputChannels = instrument ? 0 : 2;
        d.numOutputChannels = 2;
        d.uniqueId = d.name.hashCode();
        r.plugins.known().addType (d);
    };
    r.plugins.known().clear();
    type ("Abacus", "Zed", true);
    type ("Bellows", "Young", false);
    type ("Carillon", "Xylo", true);
    PluginManagerView view (r.c);
    view.setSize (1040, 560);
    view.refresh();
    const auto names = [&] { String all; for (auto& row : view.shownRows()) all << row.name << " "; return all.trim().toStdString(); };
    const auto click = [&] (const char* text)
    {
        auto* b = named<theme::HouseButton> (view, text);
        CHECK (b != nullptr);
        if (b != nullptr) b->click();
        return b != nullptr && b->getToggleState();
    };
    CHECK_EQ (names(), std::string ("Abacus Bellows Carillon"));
    CHECK (click ("Instruments"));
    CHECK_EQ (names(), std::string ("Abacus Carillon"));
    CHECK (click ("Audio Effects"));
    CHECK_EQ (names(), std::string ("Bellows"));
    auto* instruments = named<theme::HouseButton> (view, "Instruments");
    CHECK ((instruments != nullptr && ! instruments->getToggleState()));
    CHECK (click ("All Kinds"));
    CHECK (click ("Only Turned Off"));
    CHECK_EQ (names(), std::string());
    CHECK (! click ("Only Turned Off"));
    auto* search = named<theme::TextBox> (view, "Search plug-ins");
    CHECK (search != nullptr);
    if (search == nullptr) return;
    search->setText ("xyl");
    wait();   // typing is told a message later
    CHECK_EQ (names(), std::string ("Carillon"));
    CHECK (named<theme::TextBox> (view, "Search plug-ins") == search);   // still the one being typed in
    search->setText ({});
    wait();
    // Maker, the second head: a click sorts by it, another turns it over.
    auto* list = named<theme::ListBox> (view, "Plug-ins");
    CHECK (list != nullptr);
    if (list == nullptr) return;
    kf::ui::View* heads = nullptr;
    for (auto* v : view.children()) if (v->bounds().bottom() == list->bounds().y && v->bounds().w == list->bounds().w) heads = v;
    CHECK (heads != nullptr);
    if (heads == nullptr) return;
    kf::ui::Mouse m;
    m.position = m.downPosition = { (float) heads->getWidth() * 0.3f, 8 };
    heads->mouseDown (m);
    CHECK_EQ (names(), std::string ("Carillon Bellows Abacus"));
    heads->mouseDown (m);
    CHECK_EQ (names(), std::string ("Abacus Bellows Carillon"));
    // What's chosen is what the buttons are for.
    auto* off = named<theme::HouseButton> (view, "Turn Off");
    CHECK ((off != nullptr && ! off->isEnabled()));
    list->selectRow (1);
    CHECK ((off != nullptr && off->isEnabled()));
}

TEST ("declared (0209): the Articulation Manager's delay box shows the chosen articulation's and sets it; what's typed and not set isn't given to the next one chosen")
{
    Rig r;
    ArticulationMap map;
    map.name = "Strings";
    for (const char* n : { "Long", "Staccato", "Pizzicato" }) { Articulation a; a.name = n; map.articulations.push_back (a); }
    map.articulations[1].delayMs = 40;
    r.c.project.articulationMaps.push_back (map);
    ArticulationManagerView view (r.c);
    view.setSize (900, 500);
    const auto box = [&] { return named<theme::TextBox> (view, "Delay of the chosen articulations, in milliseconds"); };
    const auto delays = [&]
    {
        std::vector<double> d;
        for (auto& a : view.shownRows().front().map.articulations) d.push_back (a.delayMs);
        return d;
    };
    CHECK ((box() != nullptr && ! box()->isEnabled() && box()->getText().isEmpty()));
    view.chooseArticulation (1);
    CHECK ((box() != nullptr && box()->isEnabled()));
    CHECK_EQ (box()->getText().toStdString(), std::string ("40"));
    box()->setText ("25", false);
    box()->onReturnKey();
    CHECK (delays() == (std::vector<double> { 0, 25, 0 }));
    // Typed, then another row chosen: the box that had it is told its keys went elsewhere after.
    auto* typed = box();
    typed->setText ("77", false);
    const auto after = typed->onFocusLost;
    view.chooseArticulation (2);
    CHECK_EQ (box()->getText().toStdString(), std::string ("0"));
    after();
    CHECK (delays() == (std::vector<double> { 0, 25, 0 }));
}
