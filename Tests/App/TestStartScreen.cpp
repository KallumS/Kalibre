// What Kalibre opens with (0230): recent projects, templates, a new project, a newer release.
#include "Check.h"
#include "Folders.h"
#include "MainView.h"
#include "MainWindow.h"
#include "ProjectFile.h"
#include "StartScreen.h"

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

theme::HouseButton* button (kf::ui::View& in, const char* words)
{
    theme::HouseButton* found = nullptr;
    every<theme::HouseButton> (in, [&] (theme::HouseButton& b) { if (b.isVisible() && b.getButtonText() == String::fromUTF8 (words)) found = &b; });
    return found;
}

struct Places
{
    Places() : folder (kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreStartScreen")) { folder.deleteRecursively(); folder.createDirectory(); }
    ~Places() { folder.deleteRecursively(); }
    kf::File song (const char* name)
    {
        const auto f = folder.getChildFile (String (name) + ".kalibre");
        Project p;
        edit::addTrack (p, TrackKind::Track, name);
        f.replaceWithText (String (file::save (p)));
        return f;
    }
    kf::File folder;
};
void wait (int ms = 60) { kf::messages::runDispatchLoopUntil (ms); }
// Until it's so, 10 s at most: a first run in a new folder, or CI's slow Mac, takes longer than a fixed wait.
template <typename F> void waitUntil (F so) { for (int i = 0; i < 500 && ! so(); ++i) wait (20); }
}

TEST ("start screen (0230): the projects last worked on, newest first, each once, ten at most, kept as they were")
{
    std::vector<String> all;
    for (int i = 0; i < 12; ++i) all = recent::with (all, "/songs/" + String (i) + ".kalibre");
    CHECK_EQ (all.size(), size_t (10));
    CHECK_EQ (all.front(), String ("/songs/11.kalibre"));
    all = recent::with (all, "/songs/5.kalibre");
    CHECK_EQ (all.size(), size_t (10));
    CHECK_EQ (all.front(), String ("/songs/5.kalibre"));
    CHECK_EQ (std::count (all.begin(), all.end(), String ("/songs/5.kalibre")), 1);
    all.front() = String::fromUTF8 ("/songs/A \"quoted\" | caf\xc3\xa9.kalibre");
    CHECK ((recent::read (recent::written (all)) == all));
    CHECK (recent::read ("").empty());
    CHECK (recent::read ("{ not a list").empty());
}

TEST ("start screen (0230): a release is read from GitHub's answer, and nothing else is taken for one")
{
    const auto r = updates::read (R"({"tag_name":"v1.0.12","html_url":"https://github.com/KallumS/Kalibre/releases/tag/v1.0.12","draft":false,"prerelease":false})");
    CHECK (r.has_value());
    if (r) { CHECK_EQ (r->version, String ("1.0.12")); CHECK_EQ (r->page, String ("https://github.com/KallumS/Kalibre/releases/tag/v1.0.12")); }
    CHECK (! updates::read ("").has_value());
    CHECK (! updates::read (R"({"message":"Not Found"})").has_value());
    for (const char* tag : { "v2", "v1.0", "v1.0.", "v1..0", "v1.0.0.1", "v1.0.x", "v", "1.0.1", "build-1002", "MacOS", "v1.0.123456789" })
        CHECK (! updates::read (String (R"({"tag_name":")") + tag + R"(","html_url":"https://github.com/KallumS/Kalibre/releases/"})").has_value());
    CHECK (! updates::read (R"({"tag_name":"v1.0.5","html_url":"https://example.com/"})").has_value());
    CHECK (! updates::read (R"({"tag_name":"v1.0.5","html_url":"https://github.com/KallumS/Kalibre/releases/tag/v1.0.5","prerelease":true})").has_value());
}

TEST ("start screen (0234): versions are told apart by number, not by their letters")
{
    CHECK (updates::newer ("1.0.1", "1.0.0"));
    CHECK (updates::newer ("1.0.10", "1.0.9"));
    CHECK (updates::newer ("1.1.0", "1.0.99"));
    CHECK (updates::newer ("2.0.0", "1.9.9"));
    CHECK (! updates::newer ("1.0.0", "1.0.0"));
    CHECK (! updates::newer ("1.0.9", "1.0.10"));
    CHECK (! updates::newer ("", "1.0.0"));
}

TEST ("start screen (0230): a newer version is said with its page to open; the same, an older one or none, only this one's number")
{
    String opened;
    const auto made = [&] (const char* version, const char* found)
    {
        StartScreen::Does d;
        d.openPage = [&] (String p) { opened = p; };
        auto s = std::make_unique<StartScreen> (d, std::vector<kf::File>(), std::vector<kf::File>(), true, version,
                                                [found] (std::function<void (updates::Release)> told) { if (*found) told ({ found, "https://github.com/KallumS/Kalibre/x" }); });
        s->setSize (1000, 700);
        return s;
    };
    const char* view = "View Release\xe2\x80\xa6";
    CHECK (button (*made ("1.0.9", ""), view) == nullptr);
    CHECK (button (*made ("1.0.9", "1.0.9"), view) == nullptr);
    CHECK (button (*made ("1.0.9", "1.0.8"), view) == nullptr);
    auto s = made ("1.0.9", "1.0.10");
    auto* b = button (*s, view);
    CHECK (b != nullptr);
    if (b) b->click();
    wait();
    CHECK_EQ (opened, String ("https://github.com/KallumS/Kalibre/x"));
}

TEST ("start screen (0230): a recent project is opened with a click and the screen goes; Close and Esc leave an empty one; the message line stays in sight")
{
    Places at;
    const auto a = at.song ("First Song"), b = at.song ("Second Song");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    MainView& view = window.view();
    CHECK (c.open (a));
    waitUntil ([&] { const auto r = MainView::recentProjects(); return ! r.empty() && r.front() == a; });
    CHECK (c.open (b));
    waitUntil ([&] { const auto r = MainView::recentProjects(); return ! r.empty() && r.front() == b; });
    CHECK ((MainView::recentProjects() == std::vector<kf::File> { b, a }));
    c.newProject();
    view.showStartScreen();
    wait();
    CHECK (view.startScreen() != nullptr);
    if (! view.startScreen()) return;
    CHECK (view.startScreen()->isVisible());
    CHECK (uikf::boundsOf (*view.startScreen()).getY() >= uikf::boundsOf (view.topBar()).getBottom());
    CHECK_EQ (view.startScreen()->projectList().getListBoxModel()->getNumRows(), 2);
    // A letter's key does nothing to the song under it.
    const auto before = c.zoneTab;
    CHECK (view.keyPressed (kf::ui::Key ('m')));
    CHECK (c.zoneTab == before);
    view.startScreen()->projectList().getListBoxModel()->returnKeyPressed (1);
    waitUntil ([&] { return view.startScreen() == nullptr && MainView::recentProjects() == std::vector<kf::File> { a, b }; });
    CHECK (view.startScreen() == nullptr);
    CHECK_EQ (c.file, a);
    wait();
    CHECK ((MainView::recentProjects() == std::vector<kf::File> { a, b }));

    // A project that's gone isn't offered.
    b.deleteFile();
    CHECK ((MainView::recentProjects() == std::vector<kf::File> { a }));

    view.showStartScreen();
    CHECK (view.keyPressed (kf::ui::Key (kf::ui::Key::escape)));
    waitUntil ([&] { return view.startScreen() == nullptr; });
    CHECK (view.startScreen() == nullptr);
    view.showStartScreen();
    if (auto* close = button (*view.startScreen(), "Close")) close->click();
    waitUntil ([&] { return view.startScreen() == nullptr; });
    CHECK (view.startScreen() == nullptr);
    // Opened some other way (the Finder): the screen goes too.
    c.newProject();
    wait();
    view.showStartScreen();
    CHECK (c.open (a));
    waitUntil ([&] { return view.startScreen() == nullptr; });
    CHECK (view.startScreen() == nullptr);
}

TEST ("start screen (0230): the templates are listed; Show at Start is kept; a backup opened isn't a recent project")
{
    Places at;
    const auto a = at.song ("Kept Song");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    MainView& view = window.view();
    c.newProject();
    CHECK (c.saveTemplate ("Strings", false));
    view.showStartScreen();
    CHECK_EQ (view.startScreen()->templateList().getListBoxModel()->getNumRows(), 1);
    CHECK_EQ (view.startScreen()->templateList().getListBoxModel()->getNameForRow (0), String ("Strings"));
    CHECK (MainView::startScreenWanted());
    every<theme::TickBox> (*view.startScreen(), [] (theme::TickBox& t) { t.click(); });
    wait();
    CHECK (! MainView::startScreenWanted());
    every<theme::TickBox> (*view.startScreen(), [] (theme::TickBox& t) { t.click(); });
    wait();
    CHECK (MainView::startScreenWanted());
    view.hideStartScreen();
    CHECK (c.open (a));
    wait();
    const auto backup = at.song ("Backup");
    CHECK (c.openBackup (backup));
    wait();
    CHECK_EQ (MainView::recentProjects().front(), a);
}

TEST ("start screen (0230): templates are in the order of their names, 2 before 10, on the screen and in the File menu alike")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    MainView& view = window.view();
    c.newProject();
    const auto before = c.templatesFolder().findChildFiles (kf::File::findFiles, false, "*.kalibre");
    for (const char* name : { "Order 10", "order 3", "Order Zither", "Order 2", "Order Alto", "Order 1" }) CHECK (c.saveTemplate (name, false));
    view.showStartScreen();
    auto* rows = view.startScreen()->templateList().getListBoxModel();
    std::vector<String> shown, listed;
    for (int i = 0; i < rows->getNumRows(); ++i) if (rows->getNameForRow (i).startsWithIgnoreCase ("Order ")) shown.push_back (rows->getNameForRow (i));
    CHECK ((shown == std::vector<String> { "Order 1", "Order 2", "order 3", "Order 10", "Order Alto", "Order Zither" }));
    for (auto& f : c.templates()) if (f.getFileName().startsWithIgnoreCase ("Order ")) listed.push_back (f.getFileNameWithoutExtension());
    CHECK ((listed == shown));
    view.hideStartScreen();
    for (auto& f : c.templatesFolder().findChildFiles (kf::File::findFiles, false, "*.kalibre"))
        if (std::find (before.begin(), before.end(), f) == before.end()) f.deleteFile();
}

// After 1.0.1: only .kalibre was taken, so any other file started Kalibre without it.
TEST ("files from outside: a MIDI file or a DAWproject opens as a new song, the start screen gone; unsaved work is asked about first; anything else is left alone")
{
    Places at;
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    MainView& view = window.view();
    const auto quoted = [] (const kf::File& f) { return f.getFullPathName().quoted(); };   // as a system hands it over

    // The files, written from a song of two parts.
    c.newProject();
    const auto fill = [&c] (const char* name, int pitch)
    {
        const Id t = edit::addTrack (c.project, TrackKind::Track, name);
        const Id clip = edit::addMidiClip (c.project, t, 0, PPQ * 4);
        Note n; n.pitch = pitch; n.length = PPQ;
        edit::addNote (c.project, clip, n);
    };
    c.project = Project();
    fill ("Flute", 72);
    const auto one = at.folder.getChildFile ("One Part.mid");
    CHECK (c.exportMidi (one));
    fill ("Cello", 48);
    const auto two = at.folder.getChildFile ("Two Parts.MIDI");
    CHECK (c.exportMidi (two));
    const auto daw = at.folder.getChildFile ("From Bitwig.dawproject");
    CHECK (c.exportDawProject (daw));
    const auto names = [&c] { std::vector<std::string> out; for (auto& t : c.project.tracks) out.push_back (t.name); return out; };

    // Kalibre just opened, its start screen up: the song's there, and the screen has gone.
    for (const auto& f : { one, two, daw })
    {
        c.newProject();
        view.showStartScreen();
        CHECK (view.openFromOutside (quoted (f)));
        CHECK (view.startScreen() == nullptr);
        CHECK (c.file == kf::File());   // a new song: the file itself is never saved over
        CHECK (c.dirty);
        if (f == one) CHECK ((names() == std::vector<std::string> { "One Part" }));
        else          CHECK ((names() == std::vector<std::string> { "Flute", "Cello" }));
        CHECK (! c.project.tracks.empty() && c.project.tracks.front().clips().size() == 1);
        view.hideStartScreen();
    }

    // Unsaved work: asked about first, and Cancel leaves the song as it was.
    const auto before = names();
    CHECK (view.openFromOutside (quoted (one)));
    CHECK (uikf::askedOnScreen() != nullptr);
    CHECK (names() == before);
    if (auto* asked = uikf::askedOnScreen()) asked->answer (0);
    waitUntil ([] { return uikf::askedOnScreen() == nullptr; });
    CHECK (names() == before);

    // A MIDI file that can't be read: said, and the song kept.
    c.dirty = false;
    const auto broken = at.folder.getChildFile ("Broken.mid");
    broken.replaceWithText ("not a MIDI file");
    CHECK (view.openFromOutside (quoted (broken)));
    CHECK (names() == before);
    CHECK (c.messageIsWarning);

    // Nothing of Kalibre's: false, so the start screen shows as ever.
    CHECK (! view.openFromOutside ({}));
    CHECK (! view.openFromOutside (quoted (at.folder.getChildFile ("Notes.txt"))));
    CHECK (names() == before);

    // A project, as before.
    const auto song = at.song ("Kept");
    CHECK (view.openFromOutside (quoted (song)));
    CHECK_EQ (c.file, song);
}
