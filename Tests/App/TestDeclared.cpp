// The settings windows, each a panel that says what it shows (kf::ui::Declared, 0209): the
// same windows, to look at and to use, as before.
#include "Check.h"
#include "ArticulationManagerView.h"
#include "Browser.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Folders.h"
#include "Held.h"
#include "KeptUi.h"
#include "PatchMaps.h"
#include "PatchSources.h"
#include "LibraryFolders.h"
#include "BuiltinInstruments.h"
#include "MorphProcessor.h"
#include "NoteSplitter.h"
#include "Mixer.h"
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
    // Its made-up plug-ins in a folder of its own, not in the other tests' list.
    static kf::File ownFolder()
    {
        const auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreDeclaredTests");
        f.deleteRecursively();
        f.createDirectory();
        return f;
    }
    Rig() : plugins (ownFolder()), engine (plugins), c (engine) { c.project = Project(); c.setStudio ({}); }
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

TEST ("declared (0209): the browser, each tab at three widths, two heights, two themes and two text sizes: every control in it, none over another")
{
    Rig r;
    r.plugins.known().clear();
    const auto type = [&] (const char* name, bool instrument)
    {
        kf::plugins::Description d;
        d.name = name;
        d.pluginFormatName = "Kalibre";
        d.fileOrIdentifier = "test-gain:0";
        d.manufacturerName = "Tests";
        d.isInstrument = instrument;
        d.category = instrument ? "Instrument" : "Effect";
        d.numInputChannels = instrument ? 0 : 2;
        d.numOutputChannels = 2;
        d.uniqueId = d.name.hashCode();
        r.plugins.known().addType (d);
    };
    for (const char* n : { "Abacus", "Bellows", "Carillon", "Dulcimer" }) type (n, n[0] < 'C');
    // Patches kept from before, so nothing on this computer is looked through.
    patchmaps::Kept kept;
    kept.patches = { { patches::Player::Sine, "Violins I", "Berlin Symphonic Strings", "", "", "744", "Orchestral Tools" } };
    kept.said = { "SINE Player: 1 instruments." };
    patchsources::keptFile (r.c).replaceWithText (String::fromUTF8 (patchmaps::saveKept (kept).c_str()));
    const auto store = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreDeclaredStore");
    store.deleteRecursively();
    kf::ui::setMotionOn (false);

    const auto was = theme::currentPalette();
    for (int palette : { 0, 6 })
        for (int big = 0; big < 2; ++big)
        {
            theme::usePalette (palette);
            theme::setScale (big != 0 ? 1.25f : 1.0f);
            testing::Held<Browser> browser (r.c);
            browser->library().useStore (store);
            for (int width : { 230, 330, 480 })
                for (int height : { 600, 190 })
                {
                    browser.setSize (width, height);
                    for (auto tab : { Browser::Tab::Plugins, Browser::Tab::Presets, Browser::Tab::Patches, Browser::Tab::Files })
                        for (int folders = 0; folders < (tab == Browser::Tab::Files ? 2 : 1); ++folders)
                        {
                            browser->library().settings().folders = folders != 0 ? std::vector<std::string> { "/Samples/Strings" } : std::vector<std::string>();
                            browser->library().refreshRows();
                            browser->showTab (tab);
                            const auto name = String ("browser-") + String ((int) tab) + (folders != 0 ? "f" : "") + "-" + String (width) + "x" + String (height) + "-" + String (palette) + (big != 0 ? "-big" : "");
                            testing::keptUi::show (name, browser.snapshot (2.0f));
                            std::vector<kf::ui::View*> all;
                            every<kf::ui::View> (*browser, [&] (kf::ui::View& v)
                            {
                                bool shown = v.bounds().w > 0 && v.bounds().h > 0;
                                for (auto* p = &v; p != nullptr; p = p->parent()) shown = shown && p->isVisible();
                                if (shown && (dynamic_cast<kf::ui::Button*> (&v) || dynamic_cast<kf::ui::TextBox*> (&v))) all.push_back (&v);
                            });
                            CHECK (all.size() >= 6);
                            for (size_t i = 0; i < all.size(); ++i)
                                for (size_t j = i + 1; j < all.size(); ++j)
                                    if (all[j]->parent() == all[i]->parent() && all[i]->bounds().intersects (all[j]->bounds()))
                                    {
                                        std::printf ("    %s: %s over %s\n", name.toRawUTF8(), all[i]->title().toRawUTF8(), all[j]->title().toRawUTF8());
                                        CHECK (false);
                                    }
                        }
                }
        }
    kf::ui::setMotionOn (true);
    theme::setScale (1.0f);
    theme::usePalette (was);
    store.deleteRecursively();
}

namespace
{
// A song with every kind of strip: sends (none, one, three), versions, a folder, a return, the Cue track.
struct MixerRig : Rig
{
    MixerRig()
    {
        kf::ui::setMotionOn (false);
        auto& p = c.project;
        folder = edit::addTrack (p, TrackKind::Folder, "Strings");
        one = edit::addTrack (p, TrackKind::Track, "Violins", 0, folder);
        two = edit::addTrack (p, TrackKind::Track, "Cellos and Basses", 0, folder);
        three = edit::addTrack (p, TrackKind::Track, "Choir");
        for (const char* n : { "Hall", "Plate", "Echo" }) returns.push_back (edit::addTrack (p, TrackKind::Return, n));
        cue = edit::addCue (p);
        edit::addSend (p, two, returns[0], -6.0);
        for (size_t i = 0; i < 3; ++i) edit::addSend (p, three, returns[i], -3.0 - 9.0 * (double) i);
        p.track (one)->mute = true;
        p.track (two)->solo = p.track (two)->mono = true;
        p.track (three)->phaseInvert = true;
        p.track (three)->pan = -0.4;
        p.track (one)->volumeDb = -14.0;
        c.refresh();
        wait();
    }
    ~MixerRig() { kf::ui::setMotionOn (true); }
    // A track's strip: known by its place in the row, or beside it.
    kf::ui::View* strip (Mixer& m, size_t at)
    {
        for (auto* ch : m.children()) if (auto* v = dynamic_cast<theme::Viewport*> (ch)) return v->getViewedComponent()->children()[at];
        return nullptr;
    }
    static theme::Slider* knob (kf::ui::View& in, const char* title) { return named<theme::Slider> (in, title); }
    static theme::HouseButton* press (kf::ui::View& in, const char* title)
    {
        theme::HouseButton* found = nullptr;
        every<theme::HouseButton> (in, [&] (theme::HouseButton& b) { if (found == nullptr && b.getTitle() == title) found = &b; });
        return found;
    }
    Id folder = 0, one = 0, two = 0, three = 0, cue = 0;
    std::vector<Id> returns;
};
}

TEST ("declared (0209): the mixer, every kind of strip in it, at two heights, two themes, two text sizes, stereo and surround: every control in its strip, none over another")
{
    MixerRig r;
    const auto was = theme::currentPalette();
    for (int palette : { 0, 6 })
        for (int big = 0; big < 2; ++big)
            for (int surround = 0; surround < 2; ++surround)
            {
                theme::usePalette (palette);
                theme::setScale (big != 0 ? 1.25f : 1.0f);
                r.c.project.surround = surround != 0 ? SurroundFormat::Surround51 : SurroundFormat::Stereo;
                testing::Held<Mixer> mixer (r.c);
                for (int height : { 420, 620 })
                {
                    mixer.setSize (1300, height);
                    const auto name = String ("mixer-") + String (height) + "-" + String (palette) + (big != 0 ? "-big" : "") + (surround != 0 ? "-surround" : "");
                    testing::keptUi::show (name, mixer.snapshot (2.0f));
                    std::vector<kf::ui::View*> all;
                    every<kf::ui::View> (*mixer, [&] (kf::ui::View& v)
                    {
                        if (v.isVisible() && (dynamic_cast<kf::ui::Button*> (&v) || dynamic_cast<kf::ui::Slider*> (&v))) all.push_back (&v);
                    });
                    CHECK (all.size() > 60);
                    for (size_t i = 0; i < all.size(); ++i)
                    {
                        CHECK (all[i]->bounds().w > 0 && all[i]->bounds().h > 0);
                        for (size_t j = i + 1; j < all.size(); ++j)
                            if (all[j]->parent() == all[i]->parent() && all[i]->bounds().intersects (all[j]->bounds()))
                            {
                                std::printf ("    %s: %s over %s\n", name.toRawUTF8(), all[i]->title().toRawUTF8(), all[j]->title().toRawUTF8());
                                CHECK (false);
                            }
                    }
                }
            }
    theme::setScale (1.0f);
    theme::usePalette (was);
}

TEST ("declared (0209): a strip's buttons and knobs do what they say, each a single undo step; and a send's knob is held to the end of a drag, however long it takes")
{
    MixerRig r;
    testing::Held<Mixer> mixer (r.c);
    mixer.setSize (1300, 620);
    auto& s = *r.strip (*mixer, 3);   // Choir
    const auto track = [&]() -> Track& { return *r.c.project.track (r.three); };
    const auto flip = [&] (const char* title, bool Track::* which)
    {
        const bool before = track().*which;
        auto* b = MixerRig::press (s, title);
        CHECK (b != nullptr);
        if (b == nullptr) return;
        CHECK (b->getToggleState() == before);
        b->click();
        wait();
        CHECK (track().*which == ! before);
        CHECK (MixerRig::press (s, title)->getToggleState() == ! before);
        r.c.undo();
        wait();
        CHECK (track().*which == before);
        CHECK (MixerRig::press (s, title)->getToggleState() == before);
    };
    flip ("Mute", &Track::mute);
    flip ("Solo", &Track::solo);
    flip ("Invert Polarity", &Track::phaseInvert);
    flip ("Mono", &Track::mono);
    CHECK (MixerRig::press (s, "Version 1")->getToggleState());
    CHECK (! MixerRig::press (s, "Version 2")->isEnabled());

    // Dragged up slowly, the messages of each move heard before the next.
    double time = 1;
    const kf::ui::Modifiers left { kf::ui::Modifiers::leftButton };
    const auto drag = [&] (const char* title, const std::function<double()>& value)
    {
        auto* k = MixerRig::knob (s, title);
        CHECK (k != nullptr);
        if (k == nullptr) return;
        const double was = value();
        auto place = mixer.window.areaOf (*k);
        if (k->isVertical()) place.h = k->getPositionOfValue (was) * 2.0f;   // from its thumb
        auto at = place.getCentre();
        mixer.window.mouseMove (at, {}, time += 0.02);
        mixer.window.mouseDown (at, left, time += 0.02);
        double last = was;
        for (int i = 0; i < 6; ++i)
        {
            at.y -= 6.0f;
            mixer.window.mouseDrag (at, left, time += 0.02);
            wait (10);
            if (! (value() > last)) std::printf ("    %s stopped at %.2f, after %d of 6 moves\n", title, value(), i);
            CHECK (value() > last);
            last = value();
        }
        mixer.window.mouseUp (at, left, time += 0.02);
        wait();
        CHECK (std::abs (MixerRig::knob (s, title)->getValue() - last) < 1.0e-6);
        CHECK (last > was);
        r.c.undo();   // one step, back to where it was
        wait();
        CHECK (std::abs (value() - was) < 1.0e-6);
        CHECK (std::abs (MixerRig::knob (s, title)->getValue() - was) < 1.0e-6);
        time += 5;
    };
    drag ("Pan", [&] { return track().pan; });
    drag ("Volume", [&] { return track().volumeDb; });
    drag ("Send to Plate", [&] { return track().sends[1].gainDb; });

    // A send taken away goes; the others are the same ones.
    auto* hall = MixerRig::knob (s, "Send to Hall");
    r.c.apply ("Remove Send", [&] (Project& p) { p.track (r.three)->sends.pop_back(); });
    wait();
    CHECK (MixerRig::knob (*r.strip (*mixer, 3), "Send to Echo") == nullptr);
    CHECK (MixerRig::knob (*r.strip (*mixer, 3), "Send to Hall") == hall);
}

TEST ("declared (0209): a mixer of a thousand tracks, how long it takes to open, and to follow a change")
{
    MixerRig r;
    for (int i = 0; i < 1000; ++i) edit::addTrack (r.c.project, TrackKind::Track, "Track " + std::to_string (i + 1));
    r.c.refresh();
    wait();
    using Clock = std::chrono::steady_clock;
    const auto ms = [] (Clock::time_point from) { return std::chrono::duration<double, std::milli> (Clock::now() - from).count(); };
    auto from = Clock::now();
    testing::Held<Mixer> mixer (r.c);
    mixer.setSize (1300, 420);
    const double opened = ms (from);
    std::vector<double> all;
    for (int i = 0; i < 30; ++i)
    {
        r.c.project.track (r.one)->volumeDb = -20.0 + 0.5 * i;
        from = Clock::now();
        r.c.sendSynchronousChangeMessage();
        all.push_back (ms (from));
    }
    std::sort (all.begin(), all.end());
    std::printf ("    opened in %.0f ms; a change followed in %.2f ms\n", opened, all[15]);
    CHECK (all[15] < 100.0);
}

namespace
{
struct RackRig : Rig
{
    RackRig()
    {
        kf::ui::setMotionOn (false);
        t = edit::addTrack (c.project, TrackKind::Track, "Bass");
        voice = edit::addTrack (c.project, TrackKind::Track, "Violas");
        c.focusTrack = t;
        c.refresh();
    }
    ~RackRig() { kf::ui::setMotionOn (true); }
    Id add (const PluginRef& ref, DeviceRole role) { const Id d = edit::addDevice (c.project, t, ref, role); c.refresh(); return d; }
    Modulator& mod (size_t i) { return c.project.track (t)->modulators[i]; }
    Id t = 0, voice = 0;
};

// Every control in a view, by its title; those it shows.
template <typename V>
V* titled (kf::ui::View& in, const char* title)
{
    V* found = nullptr;
    every<V> (in, [&] (V& v) { if (found == nullptr && v.isVisible() && v.title() == title) found = &v; });
    return found;
}

int over (kf::ui::View& in, const String& name)
{
    int n = 0;
    std::vector<kf::ui::View*> all;
    every<kf::ui::View> (in, [&] (kf::ui::View& v)
    {
        bool shown = v.bounds().w > 0 && v.bounds().h > 0;
        for (auto* p = &v; p != nullptr; p = p->parent()) shown = shown && p->isVisible();
        if (shown && (dynamic_cast<kf::ui::Button*> (&v) || dynamic_cast<kf::ui::Slider*> (&v))) all.push_back (&v);
    });
    CHECK (all.size() >= 3);
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t j = i + 1; j < all.size(); ++j)
            if (all[j]->parent() == all[i]->parent() && all[i]->bounds().intersects (all[j]->bounds()))
            {
                std::printf ("    %s: %s over %s\n", name.toRawUTF8(), all[i]->title().toRawUTF8(), all[j]->title().toRawUTF8());
                ++n;
            }
    return n;
}
}

TEST ("declared (0209): the device rack, a modulator of each kind and a panel of each sort, at two heights, two themes, two text sizes: no control over another")
{
    RackRig r;
    const Id synth = r.add (synthRef(), DeviceRole::Instrument);
    const Id splitter = r.add (noteSplitterRef(), DeviceRole::MidiFx);
    const Id off = r.add (morphRef(), DeviceRole::Instrument);
    PluginRef away { "VST3", "/none/Away.vst3", "Away Compressor", "Tests" };
    r.add (away, DeviceRole::AudioFx);
    r.c.project.device (off)->active = false;
    r.c.project.device (splitter)->midiTo = { r.voice, 0, 0 };
    for (auto k : { ModKind::Lfo, ModKind::Adsr, ModKind::EnvelopeFollower, ModKind::Wavetable }) r.c.addModulator (r.t, k);
    r.c.addModulatorTarget (r.t, r.mod (0).id, synth, 6, "Cutoff");
    r.mod (0).targets.front().amount = 0.35;
    r.mod (1).on = false;
    r.mod (3).table = std::vector<float> (256, 0.25f);
    r.c.refresh();
    wait (100);
    const auto was = theme::currentPalette();
    for (int palette : { 0, 6 })
        for (int big = 0; big < 2; ++big)
        {
            theme::usePalette (palette);
            theme::setScale (big != 0 ? 1.25f : 1.0f);
            testing::Held<DeviceRack> rack (r.c);
            for (int height : { 300, 460 })
            {
                rack.setSize (4200, height);
                wait (100);
                const auto name = String ("rack-") + String (height) + "-" + String (palette) + (big != 0 ? "-big" : "");
                testing::keptUi::show (name, rack.snapshot (2.0f));
                CHECK_EQ (over (*rack, name), 0);
            }
        }
    theme::setScale (1.0f);
    theme::usePalette (was);
}

TEST ("declared (0209): a modulator's knobs and buttons do what they say, a drag one undo step; and Undo is seen in its panel")
{
    RackRig r;
    const Id synth = r.add (synthRef(), DeviceRole::Instrument);
    r.c.addModulator (r.t, ModKind::Lfo);
    r.c.addModulatorTarget (r.t, r.mod (0).id, synth, 6, "Cutoff");
    r.mod (0).sync = false;
    wait (50);
    testing::Held<DeviceRack> rack (r.c);
    rack.setSize (1600, 460);
    wait (100);
    double time = 1;
    const kf::ui::Modifiers left { kf::ui::Modifiers::leftButton };
    const auto drag = [&] (const char* title, const std::function<double()>& value)
    {
        auto* k = titled<theme::Slider> (*rack, title);
        CHECK (k != nullptr);
        if (k == nullptr) return;
        const double was = value(), shown = k->getValue();
        auto place = rack.window.areaOf (*k);
        place.h *= 0.6f;   // the dial, over its box
        auto at = place.getCentre();
        rack.window.mouseMove (at, {}, time += 0.02);
        rack.window.mouseDown (at, left, time += 0.02);
        double last = was;
        for (int i = 0; i < 6; ++i)
        {
            at.y -= 5.0f;
            rack.window.mouseDrag (at, left, time += 0.02);
            wait (10);
            if (! (value() > last)) std::printf ("    %s stopped at %.3f, after %d of 6 moves\n", title, value(), i);
            CHECK (value() > last);
            last = value();
        }
        rack.window.mouseUp (at, left, time += 0.02);
        wait();
        r.c.undo();
        wait();
        CHECK (std::abs (value() - was) < 1.0e-6);
        k = titled<theme::Slider> (*rack, title);
        CHECK (k != nullptr);
        if (k != nullptr && std::abs (k->getValue() - shown) > 0.002) std::printf ("    %s shows %.3f after Undo, not %.3f\n", title, k->getValue(), shown);
        CHECK ((k != nullptr && std::abs (k->getValue() - shown) <= 0.002));
        time += 5;
    };
    r.mod (0).phase = 0.2;
    r.mod (0).targets.front().amount = 0.1;
    r.c.refresh();
    wait();
    r.c.setModulatorKind (r.t, r.mod (0).id, ModKind::Adsr);   // made again, so it shows them
    wait();
    r.c.setModulatorKind (r.t, r.mod (0).id, ModKind::Lfo);
    wait();
    drag ("Rate", [&] { return r.mod (0).rateHz; });
    drag ("Phase", [&] { return r.mod (0).phase; });
    drag ("Amount", [&] { return r.mod (0).targets.front().amount; });
    const auto on = [&] { return titled<theme::HouseButton> (*rack, "Modulator On"); };
    CHECK ((on() != nullptr && on()->getToggleState()));
    on()->click();
    wait();
    CHECK (! r.mod (0).on);
    CHECK ((on() != nullptr && ! on()->getToggleState()));
    titled<theme::HouseButton> (*rack, "Remove")->click();
    wait();
    CHECK (r.c.project.track (r.t)->modulators.empty());
    CHECK (titled<theme::HouseButton> (*rack, "Modulator On") == nullptr);
}

TEST ("declared (0209): the Note Splitter's outputs come and go by its buttons, each called by its note and its track; and the buttons over a device do what they say")
{
    RackRig r;
    const Id splitter = r.add (noteSplitterRef(), DeviceRole::MidiFx);
    const Id synth = r.add (synthRef(), DeviceRole::Instrument);
    r.c.project.device (splitter)->midiTo = { r.voice, 0, 0 };
    r.c.refresh();
    testing::Held<DeviceRack> rack (r.c);
    rack.setSize (2400, 460);
    wait (100);
    const auto outputs = [&]
    {
        std::vector<std::string> all;
        every<theme::HouseButton> (*rack, [&] (theme::HouseButton& b) { if (b.isVisible() && b.title().startsWith ("Output ")) all.push_back ((b.title() + "|" + b.getButtonText()).toStdString()); });
        return all;
    };
    const auto dots = String::fromUTF8 ("\xe2\x80\xa6").toStdString();
    CHECK ((outputs() == std::vector<std::string> { "Output 1, Top note: Violas|Violas", "Output 2, 2nd note down: no track|Choose a Track" + dots,
                                                    "Output 3, Bottom note: no track|Choose a Track" + dots }));
    titled<theme::HouseButton> (*rack, "More Outputs")->click();
    wait();
    CHECK_EQ (r.c.project.device (splitter)->midiTo.size(), size_t (4));
    CHECK_EQ (outputs().size(), size_t (4));
    CHECK_EQ (outputs()[2], "Output 3, 3rd note down: no track|Choose a Track" + dots);
    for (int i = 0; i < 3; ++i) { titled<theme::HouseButton> (*rack, "Fewer Outputs")->click(); wait(); }
    CHECK_EQ (outputs().size(), size_t (1));
    CHECK (! titled<theme::HouseButton> (*rack, "Fewer Outputs")->isEnabled());
    CHECK (! titled<theme::HouseButton> (*rack, "New Tracks")->isEnabled());   // its one output has a track

    auto& panel = *rack->panelOf (synth);
    const auto b = [&] (const char* title) { return titled<theme::HouseButton> (panel, title); };
    CHECK ((b ("Bypass") != nullptr && b ("Settings A") != nullptr && b ("Plug-in On") != nullptr));
    CHECK (b ("Match Loudness") == nullptr);   // an instrument
    b ("Bypass")->click();
    wait();
    CHECK (r.c.project.device (synth)->bypassed);
    CHECK (b ("Bypass")->getToggleState());
    b ("Settings A")->click();
    wait();
    CHECK (r.c.project.device (synth)->onB);
    CHECK ((b ("Settings B") != nullptr && b ("Settings B")->getButtonText() == "Set B"));
    CHECK (rack->editorOf (synth) != nullptr);
    b ("Plug-in On")->click();
    wait();
    CHECK (! r.c.project.device (synth)->active);
    auto& now = *rack->panelOf (synth);
    CHECK (! titled<theme::HouseButton> (now, "Plug-in On")->getToggleState());
    CHECK (! titled<theme::HouseButton> (now, "Random Settings")->isEnabled());
    CHECK (rack->editorOf (synth) == nullptr);
}
