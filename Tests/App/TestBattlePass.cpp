// DAW Battle Pass inside Kalibre (decision 0111): the musician's script, unchanged,
// on Kalibre's ReaImGui and a `reaper` answered from the song.
#include "Check.h"
#include "Messages.h"
#include "TheLook.h"
#include "Screens.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include <cstdlib>
#include "BattlePass.h"
#include "SettingsWindow.h"
#include "Window.h"
#include "Edit.h"
#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)

using namespace kal;
using kf::String;
using kf::File;

namespace
{
// The game's state, from the script's own locals: `update`'s upvalues.
const char* reach = R"(
    local function up(fn, name)
        for i = 1, 300 do
            local n, v = debug.getupvalue(fn, i)
            if not n then return nil end
            if n == name then return v end
        end
    end
    local loop = debug.getregistry().kal_deferred
    local update = up(loop, "update")
    st, ss, W, G, save, ui = up(update, "st"), up(update, "ss"), up(update, "W"), up(update, "G"), up(update, "save"), up(update, "ui")
    return tostring(st ~= nil and W ~= nil and save ~= nil)
)";

struct Rig
{
    Rig()
    {
        folder = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-battle-pass-" + String (kf::Random::system().nextInt (1 << 30)));
        folder.deleteRecursively();
        BattlePass::resourceFolder() = folder.getChildFile ("Kalibre");
        BattlePass::reaperFolder() = folder.getChildFile ("REAPER");
    }
    ~Rig() { folder.deleteRecursively(); }
    File folder;
};
} // namespace

TEST ("battle pass: the whole script runs inside Kalibre, its pages drawn, nothing missing from ReaImGui or reaper (0111)")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    BattlePass bp (c);
    for (int i = 0; i < 3; ++i) bp.frameNow();
    CHECK_EQ (bp.error(), String());
    CHECK_EQ (bp.run (reach), String ("true"));
    // Every page drawn, each without an error.
    for (auto* page : { "pass", "quests", "shop", "gear", "loot", "ideas", "trophies", "stats" })
    {
        bp.run (String ("ui.modals = {}; ui.tab = '") + page + "'; return 'ok'");
        bp.frameNow();
        bp.frameNow();
        CHECK_EQ (bp.error(), String());
    }
    // Saved in Kalibre's folder, as REAPER's Data folder.
    bp.run ("save(); return 'saved'");
    CHECK (rig.folder.getChildFile ("Kalibre/Data/DAW Battle Pass/progress.lua").existsAsFile());
}

TEST ("battle pass: a new track and notes in the song are seen, and earn XP (0111)")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    BattlePass bp (c);
    bp.frameNow();
    CHECK_EQ (bp.run (reach), String ("true"));
    const auto tracksBefore = bp.run ("return st.stats.tracks").getIntValue();
    const auto notesBefore = bp.run ("return st.stats.notes").getIntValue();
    // A track with a two-note clip, as the musician would make them.
    c.apply ("Add Track", [] (Project& p)
    {
        const Id t = edit::addTrack (p, TrackKind::Track, "Keys");
        Clip cl;
        cl.kind = Clip::Kind::Midi;
        const Id clip = edit::addClip (p, t, cl);
        Note n;
        edit::addNote (p, clip, n);
        n.start = PPQ;
        edit::addNote (p, clip, n);
    });
    // The watcher looks at most twice a second.
    kf::messages::runDispatchLoopUntil (700);
    bp.frameNow();
    CHECK_EQ (bp.error(), String());
    CHECK_EQ (bp.run ("return st.stats.tracks").getIntValue(), tracksBefore + 1);
    CHECK_EQ (bp.run ("return st.stats.notes").getIntValue(), notesBefore + 2);
}

TEST ("battle pass: an idea won goes into the song at the cursor as one undo step, on the chosen track (0111)")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Piano");
    c.focusTrack = t;
    c.cursor = PPQ * 4;
    BattlePass bp (c);
    bp.frameNow();
    CHECK_EQ (bp.run (reach), String ("true"));
    const auto steps = c.history.size();
    CHECK_EQ (bp.run ("return tostring(W.insert({ name = 'Chords: Test', beats = 4, notes = { "
                      "{ start = 0, len = 1, pitch = 60, vel = 90 }, { start = 1, len = 1, pitch = 64, vel = 90 } } }))"),
              String ("0"));   // W.OK
    CHECK_EQ (c.history.size(), steps + 1);
    const auto* track = c.project.track (t);
    CHECK (track != nullptr);
    if (! track) return;
    CHECK_EQ (track->clips().size(), size_t (1));
    if (track->clips().empty()) return;
    const auto& clip = track->clips().front();
    CHECK_EQ (clip.start, PPQ * 4);
    CHECK_EQ (clip.length, PPQ * 4);
    CHECK_EQ (clip.name, std::string ("Chords: Test"));
    CHECK_EQ (clip.midi.notes.size(), size_t (2));
    if (clip.midi.notes.size() == 2)
    {
        CHECK_EQ (clip.midi.notes[0].start, Tick (0));
        CHECK_EQ (clip.midi.notes[1].start, PPQ);
        CHECK_EQ (clip.midi.notes[1].pitch, 64);
    }
    // An arrangement as sections, and a tempo.
    bp.run ("W.addRegions({ { 'Intro', 4 }, { 'Verse', 8 } }); W.setTempo(97); return 'ok'");
    CHECK_EQ (c.project.sections.size(), size_t (2));
    CHECK (std::abs (c.project.tempo.bpmAt (0) - 97.0) < 1.0e-9);
    c.undo();
    CHECK (std::abs (c.project.tempo.bpmAt (0) - 97.0) > 1.0);
}

TEST ("battle pass: progress saved by REAPER's copy is brought over the first time, never over Kalibre's own (0111)")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    // A first run makes a save to borrow from.
    String saved;
    {
        BattlePass bp (c);
        bp.frameNow();
        bp.run (reach);
        bp.run ("st.coins = 4321; save(); return 'ok'");
        saved = rig.folder.getChildFile ("Kalibre/Data/DAW Battle Pass/progress.lua").loadFileAsString();
    }
    CHECK (saved.contains ("4321"));
    // As if it were REAPER's, and Kalibre had none.
    auto reapers = rig.folder.getChildFile ("REAPER/Data/DAW Battle Pass");
    reapers.createDirectory();
    reapers.getChildFile ("progress.lua").replaceWithText (saved);
    rig.folder.getChildFile ("Kalibre").deleteRecursively();
    {
        BattlePass bp (c);
        bp.frameNow();
        bp.run (reach);
        CHECK_EQ (bp.run ("return st.coins").getIntValue(), 4321);
        bp.run ("st.coins = 5; save(); return 'ok'");
    }
    // Kalibre's own is kept from then on.
    {
        BattlePass bp (c);
        bp.frameNow();
        bp.run (reach);
        CHECK_EQ (bp.run ("return st.coins").getIntValue(), 5);
    }
}

TEST ("battle pass: seven left clicks in a row on the Making Music timer open it; a pause starts the count again (0111)")
{
    SecretClicks s;
    std::uint32_t t = 1000;
    for (int i = 0; i < 6; ++i) CHECK (! s.click (t += 300));
    CHECK (s.click (t += 300));
    // A pause of more than a second and a half: counting starts again.
    for (int i = 0; i < 5; ++i) CHECK (! s.click (t += 300));
    t += 2000;
    for (int i = 0; i < 6; ++i) CHECK (! s.click (t += 300));
    CHECK (s.click (t += 300));

    Rig rig;
    testing::TheLook look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        testing::MainHeld w (c);
        w.setSize (1440, 900);
        w->startBattlePass (0);
        CHECK (w->battlePass != nullptr);
        if (w->battlePass)
        {
            CHECK (! w->battlePass->isShown());
            auto& timer = w->topBar().timerReadout();
            auto click = [&]
            {
                kf::ui::Mouse e;
                e.position = e.downPosition = { (float) timer.getWidth() / 2, (float) timer.getHeight() / 2 };
                e.mods.flags = kf::ui::Modifiers::leftButton;
                timer.mouseDown (e);
            };
            for (int i = 0; i < 6; ++i) click();
            CHECK (! w->battlePass->isShown());
            click();
            CHECK (w->battlePass->isShown());
            if (auto* win = w->battlePass->window()) CHECK_EQ (win->getName(), String ("DAW Battle Pass"));
            w->battlePass->hide();
            CHECK (! w->battlePass->isShown());
        }
    }
}


TEST ("battle pass: says Kalibre, song, clip and section, never REAPER, project, item or region; no start-with-REAPER option (0112)")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    BattlePass bp (c);
    bp.frameNow();
    CHECK_EQ (bp.run (reach), String ("true"));
    // Every word the musician can read that the rules make: quests, achievements, the shop.
    const auto words = bp.run (R"(
        local out = {}
        for _, q in ipairs(G.QUESTS) do out[#out + 1] = q.text end
        for _, a in ipairs(G.ACHIEVEMENTS) do out[#out + 1] = (a.name or "") .. " " .. (a.fmt or "") .. " " .. (a.title or "") end
        for _, s in ipairs(G.SHOP) do out[#out + 1] = (s.name or "") .. " " .. (s.desc or "") end
        local function up(fn, name) for i = 1, 300 do local n, v = debug.getupvalue(fn, i); if not n then return end; if n == name then return v end end end
        local frame = up(debug.getregistry().kal_deferred, "frame")
        local welcome = up(up(frame, "MODALS").welcome, "WELCOME")
        for _, l in ipairs(welcome) do out[#out + 1] = l end
        return table.concat(out, "\n"))");
    CHECK (words.contains ("song"));
    CHECK (words.contains ("Kalibre"));
    for (auto* gone : { "REAPER", "project", "media item", "region", "plugin" })
        CHECK (! words.containsIgnoreCase (gone));
    // The Stats page has no start-up option: drawing it never touches REAPER's start-up script.
    bp.run ("ui.modals = {}; ui.tab = 'stats'; W.setAutostart = function() error('asked to start with REAPER') end; return 'ok'");
    bp.frameNow();
    bp.frameNow();
    CHECK_EQ (bp.error(), String());
    CHECK (! BattlePass::resourceFolder().getChildFile ("Scripts/__startup.lua").exists());
}

TEST ("battle pass (0197, layer 7): its window is Kalibre's own, the script's view in it; Command-W closes it, Esc is the game's")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    // The size JUCE's window had, as the script asks (SetNextWindowSize 920 x 780), the
    // Mac shrinking it to a smaller screen (CI's) as it does any window: asked of JUCE
    // while it's here (its size rests on the screen, so it isn't kept).
    int juceWidth = 0, juceHeight = 0;
    BattlePass bp (c);
    bp.show();
    kf::messages::runDispatchLoopUntil (50);
    CHECK (bp.isShown());
    auto* w = bp.window();
    CHECK (w != nullptr);
    if (w == nullptr) return;
    CHECK_EQ (w->getName(), String ("DAW Battle Pass"));
    // JUCE's rule: the size asked, where the screen has room for it (its title bar too).
    const auto screen = kf::ui::mainScreen() ? kf::ui::mainScreen()->usable() : kf::draw::IntRect { 0, 0, 1440, 900 };
    std::printf ("    %d x %d on a screen of %d x %d\n", w->getWidth(), w->getHeight(), screen.w, screen.h);
    if (screen.w >= 960 && screen.h >= 840) CHECK (w->getWidth() == 920 && w->getHeight() == 780);
    else CHECK (w->getWidth() > 0 && w->getWidth() <= 920 && w->getHeight() > 0 && w->getHeight() <= 780);
    if (auto* own = w->ownWindow())
    {
        // Esc skips a celebration in the game, and never closes the window.
        own->key (kf::ui::Key (kf::ui::Key::escape));
        CHECK (bp.isShown());
        CHECK (own->key (kf::ui::Key ('W', kf::ui::Modifiers (kf::ui::Modifiers::command))));
        CHECK (! bp.isShown());
        bp.show();
        CHECK (bp.isShown());
    }
    else CHECK (false);   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
    bp.hide();
    CHECK (! bp.isShown());
}

TEST ("battle pass (UAT 16 December): Command-W closes its window after a click in the game too, the game's view holding the keys (the musician's report: ⌘W did nothing after Not Now)")
{
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    BattlePass bp (c);
    bp.show();
    kf::messages::runDispatchLoopUntil (100);
    auto* w = bp.window();
    CHECK (w != nullptr);
    auto* own = w != nullptr ? w->ownWindow() : nullptr;
    if (own == nullptr) { CHECK (false); bp.hide(); return; }   // always Kalibre's own (JUCE's windows gone, 0199 layer 7)
    // A click in the game: its view takes the keys, as clicking Not Now did.
    const kf::draw::Point middle { (float) w->getWidth() / 2, (float) w->getHeight() / 2 };
    own->mouseDown (middle, kf::ui::Modifiers (kf::ui::Modifiers::leftButton), 10.0);
    own->mouseUp (middle, {}, 10.1);
    kf::messages::runDispatchLoopUntil (50);
    CHECK (own->focused() != nullptr);
    // A letter is still the game's; Esc too.
    own->key (kf::ui::Key ('q'));
    own->key (kf::ui::Key (kf::ui::Key::escape));
    CHECK (bp.isShown());
    CHECK (own->key (kf::ui::Key ('W', kf::ui::Modifiers (kf::ui::Modifiers::command))));
    CHECK (! bp.isShown());
    bp.hide();
}

TEST ("battle pass (0205): it follows the theme while it's open, and its coins and rarities keep the colours that say what they are")
{
    testing::TheLook look;
    Rig rig;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    testing::MainHeld main (c);
    BattlePass bp (c);
    bp.show();
    auto* w = bp.window();
    CHECK (w != nullptr);
    if (w == nullptr) return;
    bp.frameNow();
    CHECK_EQ (bp.run (reach), String ("true"));
    const auto folder = File (String (std::getenv ("KALIBRE_TEST_PICTURES") != nullptr ? std::getenv ("KALIBRE_TEST_PICTURES") : ""));
    // The welcome, put away before the first picture.
    bp.run ("ui.modals = {}; return 'ok'");
    kf::messages::runDispatchLoopUntil (600);
    // Of each picture: pixels of the theme's ground, of what's chosen, and by hue (gold: the coins; orange: Legendary's crate).
    struct Seen { int ground = 0, chosen = 0, gold = 0, orange = 0; };
    const auto see = [] (const kf::draw::Image& im)
    {
        Seen s;
        const auto on = theme::deviceColour (theme::palettes().front().accent), under = theme::deviceColour (theme::palettes().front().ground);
        for (int y = 0; y < im.getHeight(); ++y)
            for (int x = 0; x < im.getWidth(); ++x)
            {
                const theme::Colour c (im.pixel (x, y));
                if (c.getARGB() == on.getARGB()) { ++s.chosen; continue; }
                if (c.getARGB() == under.getARGB()) { ++s.ground; continue; }
                if (c.getSaturation() < 0.6f || c.getBrightness() < 0.4f) continue;
                const float h = c.getHue();
                if (h > 0.105f && h < 0.135f) ++s.gold;
                if (h > 0.065f && h < 0.095f) ++s.orange;
            }
        return s;
    };
    for (int i = 0; i < (int) theme::palettes().size(); ++i)
    {
        main->setTheme (i);
        const auto& p = theme::palettes()[(size_t) i];
        for (auto* page : { "pass", "shop", "loot" })
        {
            bp.run (String ("ui.modals = {}; ui.tab = '") + page + "'; return 'ok'");
            bp.frameNow();   // a slow CI Mac hadn't drawn the page yet, only waited for (Build 948)
            kf::messages::runDispatchLoopUntil (120);
            bp.frameNow();
            const auto im = w->snapshot (1.0f);
            const auto s = see (im);
            std::printf ("    %s, %s: ground %d, chosen %d, gold %d, orange %d\n", p.name, page, s.ground, s.chosen, s.gold, s.orange);
            CHECK (s.ground > 20000);
            CHECK (s.chosen > 400);     // the page's own button
            CHECK (s.gold > 300);       // the coin, and how many: gold in a light theme too, not nearly black
            if (String (page) == "pass") CHECK (s.orange > 100);   // the season's track is Legendary's orange
            if (std::getenv ("KALIBRE_TEST_PICTURES") != nullptr)
            {
                const auto f = folder.getChildFile (String ("bp-") + page + "-" + String (p.name).replaceCharacter (' ', '-') + ".png");
                f.deleteFile();
                im.writePng (f);
            }
        }
    }
    main->setTheme (0);
    bp.hide();
}
