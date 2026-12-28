// View > Theme Manager... and the Theme Creator in it (0244).
#include "Check.h"
#include "Folders.h"
#include "Image.h"
#include "MainHeld.h"
#include "ThemeManager.h"

#include <cmath>
#include <cstdlib>
#include <functional>

using namespace kal;
using kf::String;
using theme::Making;

namespace
{
struct Moved   // Kalibre's own folder, somewhere of the test's
{
    Moved() : was (kf::folders::movedTo()), folder (kf::File::getSpecialLocation (kf::File::tempDirectory).getNonexistentChildFile ("KalibreThemes", ""))
    {
        folder.deleteRecursively();
        folder.createDirectory();
        kf::folders::useInstead (folder);
    }
    ~Moved()
    {
        theme::setOwnThemes ({});
        theme::usePalette (0);
        kf::folders::useInstead (was);
        folder.deleteRecursively();
    }
    kf::File was, folder;
};

Making some (const char* name, std::uint32_t window = 0xff402030, std::uint32_t highlight = 0xff30ffd0)
{
    auto m = theme::makingOf (theme::palettes()[0]);
    m.name = name;
    m.colours[Making::window] = theme::Colour (window);
    m.colours[Making::highlight] = theme::Colour (highlight);
    return m;
}

void everyView (kf::ui::View& v, const std::function<void (kf::ui::View&)>& f)
{
    f (v);
    const auto kids = v.children();
    for (auto* k : kids) everyView (*k, f);
}

kf::ui::View* called (kf::ui::View& in, const String& title, kf::ui::Role role)
{
    kf::ui::View* found = nullptr;
    everyView (in, [&] (kf::ui::View& v) { if (v.isVisible() && v.role() == role && v.title() == title) found = &v; });
    return found;
}

theme::HouseButton* button (kf::ui::View& in, const char* words)
{
    theme::HouseButton* found = nullptr;
    everyView (in, [&] (kf::ui::View& v) { if (auto* b = dynamic_cast<theme::HouseButton*> (&v); b && b->isVisible() && b->getButtonText() == String::fromUTF8 (words)) found = b; });
    return found;
}

void press (kf::ui::View& v, kf::draw::Point at)
{
    kf::ui::Mouse m;
    m.position = m.downPosition = at;
    v.mouseDown (m);
    v.mouseDrag (m);
    v.mouseUp (m);
}

struct Shown   // the view alone, telling the theme as Kalibre's window does
{
    Shown() : window ([this] (int place, bool) { theme::usePalette (place); window.themeChanged(); }, [this] (String s) { said = s; }) { window.setSize (920, 640); }
    ThemeManagerView& view() { return window.view(); }
    ThemeManagerWindow window;
    String said;
};
void keep (const kf::draw::Image& im, const char* name)
{
    if (const char* to = std::getenv ("KALIBRE_TEST_PICTURES"); to && *to) im.writePng (kf::File (String (to)).getChildFile (String (name) + ".png"));
}
}

TEST ("theme manager (0244): whatever colours are chosen, every word reads: 7:1 on what it sits on, buttons too, in two thousand themes made at random")
{
    std::uint32_t seed = 12345;
    const auto next = [&seed] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    int light = 0;
    for (int i = 0; i < 2000; ++i)
    {
        Making m;
        m.name = "Random";
        for (auto& c : m.colours) c = theme::Colour (0xff000000u | next());
        if (i % 4 == 1) for (auto& c : m.colours) c = theme::Colour (0xff000000u | (0x010101u * (next() & 255u)));   // greys
        if (i == 2) m.colours.fill (theme::Colour (0xff000000u));
        if (i == 6) m.colours.fill (theme::Colour (0xffffffffu));
        if (i == 10) m.colours.fill (theme::Colour (0xff777777u));
        const auto p = theme::made (m);
        light += p.light;
        bool good = true;
        const auto ok = [&] (theme::Colour a, theme::Colour b, double least, const char* what)
        {
            if (theme::contrast (a, b) >= least) return;
            std::printf ("    theme %d, %s: %.2f\n", i, what, theme::contrast (a, b));
            good = false;
        };
        for (auto bg : { p.ground, p.roll, p.sunken, p.raised, p.lane }) ok (p.text, bg, 7.0, "text");
        for (auto bg : { p.ground, p.sunken }) ok (p.textSecondary, bg, 7.0, "second text");
        ok (p.textOnRaised, p.raised, 7.0, "second text on a menu");
        ok (p.warnText, p.ground, 7.0, "warning");
        for (auto bg : { p.control, p.accent, p.accentHover, p.armAudio, p.armMidi }) ok (p.ink, bg, 7.0, "a button's words");
        ok (p.ink, p.controlHeld, 4.5, "a held button's words");
        ok (p.text, p.rule, 7.0, "a chosen row's words");
        ok (p.edge, p.ground, 3.0, "edges");
        ok (p.scrollGrab, p.sunken, 3.0, "scroll bars");
        ok (p.playhead, p.roll, 3.0, "playhead");
        CHECK (good);
        if (! good) return;
    }
    CHECK (light > 200 && light < 1800);
}

TEST ("theme manager (0244): a theme made from another is that one, colour for colour where it reads already; its file gives it back")
{
    Moved folders;
    for (auto& p : theme::palettes())
    {
        const auto m = theme::makingOf (p);
        const auto q = theme::made (m);
        CHECK (q.light == p.light);
        const auto near = [&] (theme::Colour a, theme::Colour b, const char* what)
        {
            const int apart = std::max ({ std::abs (a.getRed() - b.getRed()), std::abs (a.getGreen() - b.getGreen()), std::abs (a.getBlue() - b.getBlue()) });
            if (apart > 8) std::printf ("    %s, %s: %d\n", p.name, what, apart);
            CHECK (apart <= 8);
        };
        near (q.ground, p.ground, "window"); near (q.roll, p.roll, "editors"); near (q.accent, p.accent, "highlight");
        near (q.control, p.control, "buttons"); near (q.text, p.text, "text"); near (q.raised, p.raised, "menus");
        const auto back = themefiles::read (themefiles::text (m));
        CHECK (back.has_value());
        if (back) CHECK (*back == m);
    }
    CHECK (! themefiles::read ("").has_value());
    CHECK (! themefiles::read ("Something else\nname X\n").has_value());
    CHECK (! themefiles::read ("Kalibre theme 1\nwindow #102030\n").has_value());   // no name
    const auto part = themefiles::read ("Kalibre theme 1\nname Part\nwindow #102030\nmenus nonsense\nlater #ffffff\n");
    CHECK (part.has_value());
    if (part) { CHECK (part->colours[Making::window] == theme::Colour (0xff102030)); CHECK (part->colours[Making::menus] == theme::palettes()[0].raised); }

    auto cafe = some ("Caf\xc3\xa9: A/B");
    CHECK (themefiles::save (cafe));
    CHECK (themefiles::save (some ("Another")));
    themefiles::folder().getChildFile ("Broken.kalibretheme").replaceWithText ("not one");
    auto all = themefiles::load();
    CHECK_EQ (all.size(), size_t (2));
    if (all.size() == 2) { CHECK_EQ (all[0].name, String ("Another")); CHECK (all[1] == cafe); }
    // One copied by hand has its file's name, never two called the same.
    themefiles::folder().getChildFile ("Copy.kalibretheme").replaceWithText (themefiles::text (some ("Obsidian")));
    all = themefiles::load();
    CHECK_EQ (all.size(), size_t (3));
    theme::setOwnThemes (all);
    CHECK_EQ (themefiles::freeName ("Obsidian"), String ("Obsidian 2"));
    CHECK_EQ (themefiles::freeName ("another"), String ("another 2"));
    CHECK_EQ (themefiles::freeName ("Another", "Another"), String ("Another"));
    CHECK_EQ (themefiles::freeName ("  "), String ("My Theme"));
    CHECK (themefiles::remove (cafe.name));
    CHECK_EQ (themefiles::load().size(), size_t (2));
}

TEST ("theme manager (0244): every theme's a picture, told to a screen reader; a click uses it; New Theme, a colour picked, a name and Save make one that's kept")
{
    theme::LookAndFeel look;
    Moved folders;
    theme::usePalette (0);
    Shown s;
    auto& v = s.view();
    int cards = 0;
    everyView (v, [&] (kf::ui::View& k) { cards += k.role() == kf::ui::Role::radio; });
    CHECK_EQ (cards, theme::builtIn());
    keep (s.window.snapshot (2.0f), "theme-manager");
    auto* lagoon = called (v, "Silver Lagoon", kf::ui::Role::radio);
    CHECK (lagoon != nullptr);
    if (lagoon) { press (*lagoon, { 20, 20 }); CHECK_EQ (lagoon->tickState(), 1); }
    CHECK_EQ (theme::currentPalette(), 20);
    keep (s.window.snapshot (2.0f), "theme-manager-light");
    CHECK (button (v, "Edit\xe2\x80\xa6") != nullptr && ! button (v, "Edit\xe2\x80\xa6")->isEnabled());   // Kalibre's own stay
    CHECK (button (v, "Delete\xe2\x80\xa6") != nullptr && ! button (v, "Delete\xe2\x80\xa6")->isEnabled());

    CHECK (button (v, "New Theme\xe2\x80\xa6") != nullptr);
    v.newTheme();
    CHECK (v.making());
    CHECK (! v.changed());
    CHECK_EQ (theme::currentPalette(), theme::builtIn());
    CHECK (theme::ground == theme::palettes()[20].ground);
    // The window's colour, picked: all of Kalibre follows once it's let go.
    auto* picker = called (v, "Colour Picker", kf::ui::Role::group);
    CHECK (picker != nullptr && picker->getWidth() > 150 && picker->getHeight() > 150);
    if (picker == nullptr) return;
    press (*picker, { (float) picker->getWidth() * 0.6f, (float) picker->getHeight() * 0.65f });
    CHECK (v.changed());
    CHECK (v.beingMade()->colours[Making::window] != theme::palettes()[20].ground);
    CHECK (theme::ground == theme::palettes()[(size_t) theme::builtIn()].ground);
    CHECK (theme::contrast (theme::text, theme::ground) >= 7.0);
    const auto before = theme::accent;
    v.choose (Making::highlight);
    v.setColour (theme::Colour (0xffFF50C0), true);
    CHECK (theme::accent != before);
    keep (s.window.snapshot (2.0f), "theme-creator");
    v.setName ("Obsidian");   // taken: the next free
    CHECK (v.save());
    CHECK (! v.making());
    CHECK_EQ (s.said, String ("Theme saved: Obsidian 2."));
    CHECK_EQ (theme::currentPalette(), theme::builtIn());
    const auto kept = themefiles::load();
    CHECK_EQ (kept.size(), size_t (1));
    if (kept.size() == 1) CHECK (kept[0].colours[Making::highlight] == theme::Colour (0xffFF50C0));
    CHECK (called (v, "Obsidian 2", kf::ui::Role::radio) != nullptr);
    keep (s.window.snapshot (2.0f), "theme-manager-own");
    // The settings keep it by its name.
    CHECK_EQ (theme::paletteKept ("Obsidian 2", 0), theme::builtIn());

    // Changed and named again: one file still. Cancelled: as it was.
    CHECK (button (v, "Edit\xe2\x80\xa6") != nullptr && button (v, "Edit\xe2\x80\xa6")->isEnabled());
    v.edit();
    CHECK (v.making());
    v.choose (Making::buttons);
    v.setColour (theme::Colour (0xffC0E0FF), true);
    v.setName ("Mine");
    CHECK (v.save());
    CHECK_EQ (themefiles::load().size(), size_t (1));
    CHECK_EQ (themefiles::load()[0].name, String ("Mine"));
    const auto mine = theme::control;
    v.edit();
    v.choose (Making::buttons);
    v.setColour (theme::Colour (0xff50FF50), true);
    CHECK (theme::control != mine);
    v.cancel();
    CHECK (theme::control == mine);
    CHECK_EQ (theme::ownThemes().size(), size_t (1));
    v.newTheme();
    v.setColour (theme::Colour (0xff303000), true);
    v.cancel();
    CHECK_EQ (theme::ownThemes().size(), size_t (1));
    CHECK (theme::control == mine);

    v.deleteTheme();
    CHECK_EQ (themefiles::load().size(), size_t (0));
    CHECK_EQ (theme::currentPalette(), 0);
    CHECK_EQ (called (v, "Mine", kf::ui::Role::radio), (kf::ui::View*) nullptr);
}

TEST ("theme manager (0244): nothing's cut off at its smallest or in larger text, the keys go from one to the next, and a device takes a made theme's colours")
{
    theme::LookAndFeel look;
    Moved folders;
    for (const float text : { 1.0f, 1.5f })
    {
        theme::setScale (text);
        theme::usePalette (0);
        Shown s;
        s.window.setSize (text > 1 ? 1100 : 760, text > 1 ? 760 : 480);
        for (const bool making : { false, true })
        {
            if (making) s.view().newTheme();
            everyView (s.view(), [&] (kf::ui::View& b)
            {
                auto* it = dynamic_cast<theme::HouseButton*> (&b);
                if (it == nullptr || ! it->isVisible()) return;
                const auto at = it->boundsInParent();
                const bool in = at.x >= 0 && at.y >= 0 && at.right() <= (float) s.view().getWidth() && at.bottom() <= (float) s.view().getHeight();
                if (! in || it->getWidth() < it->idealWidth (it->getHeight())) std::printf ("    %s at %.1f\n", it->getButtonText().toRawUTF8(), text);
                CHECK (in);
                CHECK (it->getWidth() >= it->idealWidth (it->getHeight()));
            });
            // Fields' words are as large as the rest.
            everyView (s.view(), [&] (kf::ui::View& b) { if (auto* f = dynamic_cast<theme::TextBox*> (&b); f && f->isVisible()) CHECK (std::abs (f->getFont().height - kf::draw::ofHeight (14.0f * text).height) < 0.01f); });
            keep (s.window.snapshot (1.0f), making ? (text > 1 ? "theme-creator-150" : "theme-creator-small") : (text > 1 ? "theme-manager-150" : "theme-manager-small"));
        }
        s.view().cancel();
    }
    theme::setScale (1.0f);
    Shown s;
    auto* first = called (s.view(), "Midnight Yellow", kf::ui::Role::radio);
    CHECK (first != nullptr);
    if (first) { CHECK (first->keyPressed (kf::ui::Key (kf::ui::Key::right))); CHECK_EQ (theme::currentPalette(), 1); }

    // The same place, other colours: a device's pictures aren't kept from before.
    theme::setOwnThemes ({ some ("One") });
    theme::usePalette (theme::builtIn());
    const auto one = theme::deviceColour (theme::Colour (0xff23272E));
    theme::setOwnThemes ({ some ("One", 0xff103060) });
    theme::usePalette (theme::builtIn());
    const auto two = theme::deviceColour (theme::Colour (0xff23272E));
    CHECK (one != two);
    CHECK_EQ (two.getARGB(), theme::ground.getARGB());
}

TEST ("theme manager (0244): Kalibre's window opens it from the View menu, follows what's made, and one that's kept is there next time")
{
    theme::LookAndFeel look;
    Moved folders;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    {
        testing::MainHeld w (c);
        auto& t = w->showThemes();
        CHECK (t.isVisible());
        t.view().newTheme();
        t.view().setColour (theme::Colour (0xff204060), true);
        CHECK_EQ (theme::ground.getARGB(), 0xff204060u);
        t.view().setName ("Deep");
    }   // Kalibre quits while it's being made
    const auto kept = themefiles::load();
    CHECK_EQ (kept.size(), size_t (1));
    if (kept.size() == 1) CHECK_EQ (kept[0].name, String ("Deep"));
}
