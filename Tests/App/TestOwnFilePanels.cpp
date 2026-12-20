// Windows' and Linux's own Open and Save panels (stage 6, 0199 layer 5), held
// against JUCE's FileChooser: what each would set or run for the same request,
// worked out on every system, so the Mac checks them too. JUCE's code that set
// them (juce_FileChooser_windows.cpp, juce_FileChooser_linux.cpp) is built only
// on its own system and kept in a class of its own, so it's ported here, line
// for line on JUCE's own File and String: that's the answer wanted.
//
// JUCE's answers are kept (0199 layer 7, piece 8, step c): Tests/App/References/
// file-panels/, a file per system, the test's scratch folder, the home folder
// and the working folder written as <dir>, <home> and <cwd> (on both sides) so
// they're the same on any computer; while JUCE is here it's asked again (on the
// Mac its answers must be the ones kept).
#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Uikf.h"
#include "OwnFilePanels.h"
#include "Theme.h"
#include "TheLook.h"
#include "KeptUi.h"
#include "References.h"
#include "FileBrowser.h"
#include "Window.h"
#include "Image.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

using P = kf::ui::FilePanel;
using kf::File;
namespace uikf = kal::uikf;
namespace refs = kal::testing::references;

namespace
{

// A title with what could trip a panel up: quotes of both kinds, a semicolon and
// a wildcard, an equals sign, slashes, a tab, letters past ASCII and past 16 bits,
// and what looks like an argument of its own.
const kf::String oddTitle ("Import \xe2\x80\x9c" "Drums\xe2\x80\x9d & Bass \xe2\x80\x94 'Take 2'; *.wav = 100% \\ / | : ?\t\xc3\xa9 \xf0\x9f\x8e\xb9 --title=x");

// The requests Kalibre makes, and the corners: one, several, folders, saving with
// a kind of file and without, a start file in a folder, one not there yet, odd
// characters, nowhere to start.
std::vector<P> requests (const File& dir)
{
    const auto takes = dir.getChildFile ("Takes");
    return {
        { P::Kind::open, "Open Song", dir, "*.kalibre" },
        { P::Kind::open, "Import Audio", dir, "*.wav;*.aif", true },
        { P::Kind::open, "Import MIDI", dir, "*.mid,*.midi|*.smf", true },
        { P::Kind::open, "Gaps", dir, "*.wav; ;*.aif,", true },
        { P::Kind::folder, "Library Folder", dir },
        { P::Kind::folder, "Folders", dir, {}, true },
        { P::Kind::save, "Export", dir.getChildFile ("song.wav"), "*.wav" },
        { P::Kind::save, "Save As", dir.getChildFile ("song"), "" },
        { P::Kind::save, "Save Preset", dir.getChildFile ("lead"), "*.kpreset" },
        { P::Kind::save, "Export", dir.getChildFile ("gone").getChildFile ("mix.flac"), "*.wav;*.flac" },
        { P::Kind::open, "Open Take", takes.getChildFile ("take 1.wav"), "*.wav" },
        { P::Kind::open, "Open", takes.getChildFile ("not yet.wav"), "*" },
        { P::Kind::folder, "Where", takes.getChildFile ("not yet") },
        { P::Kind::open, oddTitle, {}, "  " },
        { P::Kind::save, oddTitle, dir.getChildFile ("Mix \"final\"; v2.wav"), " *.wav ; *.aif " },
        { P::Kind::save, "", takes, "*.*" },
    };
}

std::string joined (const std::vector<kf::String>& lines)
{
    std::string s;
    for (auto& l : lines) s += (s.empty() ? "" : " | ") + l.toStdString();
    return s;
}

// A scratch folder (not Kalibre's own files): a folder of takes with one in it. Its
// name the same each time, as JUCE's answers kept give it (old zenity is given it alone).
File scratch (const char* name)
{
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile (name);
    dir.deleteRecursively();
    dir.getChildFile ("Takes").createDirectory();
    dir.getChildFile ("Takes").getChildFile ("take 1.wav").replaceWithText ("x");
    return dir;
}

// The same words on any computer: the folders that differ written by name, the longest first.
std::string anywhere (std::string s, std::vector<std::pair<std::string, std::string>> folders)
{
    std::sort (folders.begin(), folders.end(), [] (auto& a, auto& b) { return a.first.size() > b.first.size(); });
    for (auto& [path, name] : folders)
        if (! path.empty())
            for (size_t at = s.find (path); at != std::string::npos; at = s.find (path, at + name.size()))
                s.replace (at, path.size(), name);
    return s;
}
std::vector<std::pair<std::string, std::string>> foldersOf (const File& dir)
{
    return { { dir.getFullPathName().toStdString(), "<dir>" },
             { File::getSpecialLocation (File::userHomeDirectory).getFullPathName().toStdString(), "<home>" },
             { File::getCurrentWorkingDirectory().getFullPathName().toStdString(), "<cwd>" } };
}

// Kalibre's lines against JUCE's kept for this system (or JUCE's live ones where none are).
int apartFromJuce (const kf::String& name, const std::vector<std::string>& ours, const std::vector<std::string>& juceLive)
{
    const auto juce = refs::juceWordsOnThisSystem (name, juceLive);
    int n = 0;
    for (size_t i = 0; i < std::max (juce.size(), ours.size()); ++i)
    {
        const auto a = i < juce.size() ? juce[i] : std::string ("(none)");
        const auto b = i < ours.size() ? ours[i] : std::string ("(none)");
        if (a != b) { ++n; std::printf ("    %zu: JUCE \"%s\"\n       Kalibre's \"%s\"\n", i, a.c_str(), b.c_str()); }
    }
    return n;
}


std::string saidChosen (const P::Chosen& c)
{
    std::string s;
    for (auto& f : c.files) s += (s.empty() ? "" : " | ") + f.getFullPathName().toStdString();
    return s;
}

#if ! KF_WINDOWS
// Waits for a program's answer (a few seconds at most).
bool waitFor (const bool& answered, int ms = 5000)
{
    for (int i = 0; i < ms / 10 && ! answered; ++i) kf::messages::runDispatchLoopUntil (10);
    return answered;
}
#endif

// Opened through FilePanels: Kalibre's own by default, held in the tests (none
// can be put on the screen with no one to answer it) and answered with what was
// chosen (JUCE's FileChooser, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7).
void checkOpened (const File& dir)
{
    uikf::FilePanels panels;
    bool answered = false;
    P::Chosen got;
    const auto song = dir.getChildFile ("song.wav");
    panels.open ({ P::Kind::save, "Export", song, "*.wav" }, [&] (const P::Chosen& c) { got = c; answered = true; });
    CHECK (uikf::filePanelOpen());
    CHECK (uikf::heldFilePanel() != nullptr);
    if (auto* held = uikf::heldFilePanel()) CHECK_EQ (held->title, kf::String ("Export"));
    uikf::answerHeldFilePanel ({ { song } });
    CHECK (answered);
    CHECK (got.getResult() == song);
    CHECK (! uikf::filePanelOpen());
}
} // namespace

TEST ("stage 6 (0199, layer 5): on Windows an Open or Save panel is Windows' own dialog made by Kalibre, set as JUCE's FileChooser set it: its options, title, folder, file name, default extension and filter; worked out on every system; held in the tests (JUCE's way back, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7)")
{
    const auto dir = scratch ("kalibre-win-panels");
    const auto folders = foldersOf (dir);
    std::vector<std::string> ours, juce;
    for (auto& p : requests (dir))
    {
        ours.push_back (anywhere (joined (uikf::describeWinPanel (p)), folders));
    }
    CHECK_EQ (apartFromJuce ("file-panels/windows", ours, juce), 0);

    // Two seen whole, to read: saving a song, and opening several.
    const auto path = dir.getFullPathName().toStdString();
    CHECK_EQ (joined (uikf::describeWinPanel ({ P::Kind::save, "Export", dir.getChildFile ("song.wav"), "*.wav" })),
              "save dialog | pick folders: cleared | overwrite prompt: set | allow multiselect: cleared | force preview pane: cleared | title: Export | default folder: "
              + path + " | folder: " + path + " | file name: song.wav | default extension: wav | file types: *.wav = *.wav");
    CHECK_EQ (joined (uikf::describeWinPanel ({ P::Kind::folder, "Library Folder", dir, {}, true })),
              "open dialog | pick folders: set | overwrite prompt: cleared | allow multiselect: set | force preview pane: cleared | title: Library Folder | default folder: "
              + path + " | folder: " + path + " | file name: ");

    // The words given the dialog, UTF-16 as JUCE's toUTF16 made them (each unit in hex).
    std::vector<std::string> ownUnits, juceUnits;
    auto hex = [] (const std::u16string& u)
    {
        std::string s;
        for (auto c : u) s += (s.empty() ? "" : " ") + kf::String::toHexString ((long long) c).toStdString();
        return s;
    };
    for (auto& text : { oddTitle, kf::String ("*.wav;*.aif"), kf::String() })
    {
        ownUnits.push_back (hex (uikf::winText (text)));
    }
    CHECK_EQ (apartFromJuce ("file-panels/utf16", ownUnits, juceUnits), 0);

    checkOpened (dir);
    dir.deleteRecursively();
}

TEST ("stage 6 (0199, layer 5): on Linux an Open or Save panel is kdialog or zenity run by Kalibre, as JUCE's FileChooser ran them: the one JUCE would pick, the same arguments, its answer read as JUCE read it, cancelled when it prints nothing; run apart from the message thread, killed when closed; held in the tests (JUCE's way back, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7)")
{
    const auto dir = scratch ("kalibre-linux-panels");
    const auto folders = foldersOf (dir);
    using Facts = uikf::LinuxPanelFacts;
    // What the computer could have: zenity old and new, kdialog, both in KDE and not;
    // over a window and not.
    const std::vector<Facts> computers {
        { false, true, false, { 4, 1, 2 }, 0 },
        { false, true, false, { 4, 2, 1 }, 77 },
        { false, true, false, { 4, 0, 1 }, 0 },
        { false, true, false, { 4, 1, 1 }, 0 },
        { false, true, false, { 3, 44, 0 }, 12345 },
        { false, true, false, { 3, 91, 0 }, 0 },
        { false, true, false, {}, 0 },
        { true, false, false, {}, 0 },
        { true, true, true, { 4, 0, 1 }, 98765 },
        { true, true, false, { 3, 90, 9 }, 5 },
    };
    std::vector<std::string> ours, juce;
    for (auto& facts : computers)
        for (auto& p : requests (dir))
        {
            ours.push_back (anywhere (joined (uikf::describeLinuxPanel (p, facts)), folders));
        }
    CHECK_EQ (apartFromJuce ("file-panels/linux", ours, juce), 0);

    // One seen whole, to read: saving a song with a new zenity, over a window.
    CHECK_EQ (joined (uikf::describeLinuxPanel ({ P::Kind::save, "Export", dir.getChildFile ("song.wav"), "*.wav" }, { false, true, false, { 4, 1, 2 }, 42 })),
              "zenity | --file-selection | --title=Export | --save | --file-filter=*.wav | --filename=" + dir.getChildFile ("song.wav").getFullPathName().toStdString() + " | WINDOWID=42");

    // zenity's version, read as JUCE read it.
    std::vector<std::string> ownVersions, juceVersions;
    auto said3 = [] (std::array<int, 3> v) { return std::to_string (v[0]) + "." + std::to_string (v[1]) + "." + std::to_string (v[2]); };
    for (auto said : { "4.0.1\n", "3.44.0", "", "4", "4.1.2.3", " 3.91 ", "Gtk-Message: 10:00:00.000: Failed to load module\n4.0.1", "zenity 4.0", "4..2" })
    {
        ownVersions.push_back (said3 (uikf::zenityVersionFrom (said)));
    }
    CHECK_EQ (apartFromJuce ("file-panels/zenity-versions", ownVersions, juceVersions), 0);

    // What it printed, read as JUCE's finish read it: trimmed, cut when several,
    // each against the working folder; then FileChooser's results, each a URL's file.
    struct Printed { const char* output; bool several; const char* separator; };
    std::vector<std::string> ownChosen, juceChosen;
    for (auto& printed : { Printed { "/a/b.wav\n", false, "" }, Printed { "/a/b.wav:/a/c d.wav\n", true, ":" },
                           Printed { "\"/a:b.wav\":/c.wav", true, ":" }, Printed { "/one\n/two\n", true, "\n" },
                           Printed { "/x::/y", true, ":" }, Printed { "  \n", false, "" }, Printed { "", true, ":" },
                           Printed { "relative/name.wav", false, "" }, Printed { "/song #1 100%.wav", false, "" },
                           Printed { "/a/b.wav:/a/c.wav", false, "" } })
    {
        uikf::LinuxPanelCommand c;
        c.several = printed.several;
        c.separator = printed.separator;
        ownChosen.push_back (anywhere (saidChosen (uikf::linuxPanelChosen (printed.output, c)), folders));
    }
    CHECK_EQ (apartFromJuce ("file-panels/linux-chosen", ownChosen, juceChosen), 0);

   #if ! KF_WINDOWS
    // A program run as a panel is (a shell standing in for zenity): apart from the
    // message thread, in its folder, with WINDOWID, its answer read; killed when closed.
    {
        auto run = [] (std::vector<kf::String> args, bool several, kf::String folder = {}, std::uint64_t window = 0)
        {
            uikf::LinuxPanelCommand c;
            c.args = std::move (args);
            c.several = several;
            c.separator = ":";
            c.folder = folder;
            c.windowId = window;
            return c;
        };
        bool answered = false;
        P::Chosen got;
        auto keep = [&] (const P::Chosen& c) { got = c; answered = true; };
        uikf::runLinuxPanel (run ({ "sh", "-c", "printf '/a/b.wav:/a/c.wav\\n'" }, true), keep);
        CHECK (! answered);   // not yet: the message thread didn't wait for it
        CHECK (waitFor (answered));
        CHECK_EQ (saidChosen (got), std::string ("/a/b.wav | /a/c.wav"));

        const auto takes = dir.getChildFile ("Takes");
        answered = false;
        uikf::runLinuxPanel (run ({ "sh", "-c", "ls" }, false, takes.getFullPathName()), keep);
        CHECK (waitFor (answered));
        CHECK (got.getResult() == takes.getChildFile ("take 1.wav"));

        answered = false;
        uikf::runLinuxPanel (run ({ "sh", "-c", "echo \"$WINDOWID\"" }, false, dir.getFullPathName(), 4242), keep);
        CHECK (waitFor (answered));
        CHECK (got.getResult() == dir.getChildFile ("4242"));

        // Cancelled (nothing printed), and a program that isn't there: nothing chosen.
        answered = false;
        uikf::runLinuxPanel (run ({ "sh", "-c", "exit 1" }, false), keep);
        CHECK (waitFor (answered));
        CHECK (got.files.empty());
        answered = false;
        uikf::runLinuxPanel (run ({ "kalibre-no-such-program" }, false), keep);
        CHECK (waitFor (answered));
        CHECK (got.files.empty());

        // Closed while it's open: killed (it never makes its file), and never answers.
        answered = false;
        const auto made = dir.getChildFile ("made");
        auto close = uikf::runLinuxPanel (run ({ "sh", "-c", "sleep 1; echo x > made; echo /late" }, false, dir.getFullPathName()), keep);
        kf::messages::runDispatchLoopUntil (200);
        close();
        CHECK (! waitFor (answered, 2000));
        CHECK (! made.exists());
    }
   #endif

    checkOpened (dir);
    dir.deleteRecursively();
}

//==============================================================================
// Kalibre's drawn Open and Save panel (0199 layer 7, piece 6, step 3): on Linux
// with neither kdialog nor zenity JUCE drew its own (FileBrowserComponent in a
// FileChooserDialogBox); Kalibre draws kf::ui::FileBrowser, JUCE's ported. Both
// are made here, side by side, on the same folder and driven the same way. Its
// files dated the same moment, read in UTC, and the path box's roots the same
// made-up ones on both sides (the home folder and the scratch folder's), so the
// answers are the same on any computer; the roots each gives by itself are held
// to JUCE's apart, while JUCE is here.
namespace
{
using F = kf::ui::FileBrowser;

// The time zone set for a test, and put back.
struct InUtc
{
    InUtc()
    {
        if (const char* v = std::getenv ("TZ")) { had = true; was = v; }
        set ("UTC");
    }
    ~InUtc() { set (had ? was.c_str() : nullptr); }
    static void set (const char* value)
    {
       #if KF_WINDOWS
        _putenv_s ("TZ", value != nullptr ? value : "");
        _tzset();
       #else
        if (value != nullptr) ::setenv ("TZ", value, 1);
        else ::unsetenv ("TZ");
        tzset();
       #endif
    }
    bool had = false;
    std::string was;
};

struct BrowserFolder
{
    BrowserFolder()
    {
        dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("kalibre-file-browser-test");
        dir.deleteRecursively();
        dir.createDirectory();
        auto write = [&] (const char* name, int bytes) { dir.getChildFile (name).replaceWithData (std::string ((size_t) bytes, 'x').data(), (size_t) bytes); };
        write ("a.wav", 1);
        write ("B.WAV", 2000);
        write ("c10.wav", 3 * 1024 * 1024 + 5);
        write ("c9.wav", 512);
        write ("notes.txt", 10);
        write (".hidden.wav", 10);
        dir.getChildFile ("Sub").createDirectory();
        dir.getChildFile ("sub2").createDirectory();
        dir.getChildFile (".hid").createDirectory();
        dir.getChildFile ("Sub").getChildFile ("x.wav").replaceWithData ("xx", 2);
        // All dated 4 March 2026, 13:05 UTC.
        for (auto* name : { "a.wav", "B.WAV", "c10.wav", "c9.wav", "notes.txt", ".hidden.wav", "Sub", "sub2", ".hid" })
            dir.getChildFile (name).setLastModificationTime (1772629500000LL);
        dir.getChildFile ("Sub").getChildFile ("x.wav").setLastModificationTime (1772629500000LL);
        // The roots, the same on both sides.
        rootNames = { "Home folder", "", "Scratch" };
        rootPaths = { File::getSpecialLocation (File::userHomeDirectory).getFullPathName(), "", dir.getParentDirectory().getFullPathName() };
        F::rootsForTests() = [this] (std::vector<kf::String>& names, std::vector<kf::String>& paths) { names = rootNames; paths = rootPaths; };
    }
    ~BrowserFolder()
    {
        F::rootsForTests() = nullptr;
        dir.deleteRecursively();
    }
    std::vector<std::pair<std::string, std::string>> folders() const
    {
        return { { dir.getFullPathName().toStdString(), "<dir>" },
                 { dir.getParentDirectory().getFullPathName().toStdString(), "<scratch>" },
                 { File::getSpecialLocation (File::userHomeDirectory).getFullPathName().toStdString(), "<home>" } };
    }
    InUtc utc;
    File dir;
    std::vector<kf::String> rootNames, rootPaths;
};

std::string rect (kf::draw::IntRect r) { return std::to_string (r.x) + "," + std::to_string (r.y) + " " + std::to_string (r.w) + "x" + std::to_string (r.h); }
std::string rect (kf::draw::Rect r) { return rect (r.toNearestInt()); }
std::string yes (bool b) { return b ? "yes" : "no"; }


std::string seenOwn (kf::ui::FileBrowser& k, const File& dir)
{
    std::string s = "rows:";
    for (int i = 0; i < (int) k.entries().size(); ++i)
    {
        auto& e = k.entries()[(size_t) i];
        s += " " + e.filename.toStdString() + (e.isDirectory ? "/" : "")
           + (e.isDirectory ? "" : " (" + kf::ui::FileBrowser::sizeWords (e.size).toStdString() + ", " + kf::ui::FileBrowser::timeWords (e.modified).toStdString() + ")");
        if (k.list().isRowSelected (i)) s += "*";
    }
    s += " | at " + k.getRoot().getRelativePathFrom (dir).toStdString() + " path '" + k.pathBox().getText().toStdString() + "' items";
    for (int i = 0; i < k.pathBox().getNumItems(); ++i) s += " " + k.pathBox().getItemText (i).toStdString() + ":" + std::to_string (k.pathBox().getItemId (i));
    s += " | name '" + k.filenameBox().getText().toStdString() + "' readonly " + yes (k.filenameBox().isReadOnly()) + " | valid " + yes (k.currentFileIsValid())
       + " chosen " + std::to_string (k.getNumSelectedFiles());
    for (int i = 0; i < k.getNumSelectedFiles(); ++i) s += " " + k.getSelectedFile (i).getRelativePathFrom (dir).toStdString();
    s += " | up " + yes (k.upButton().isEnabledItself());
    s += " | places " + rect (k.pathBox().bounds()) + " " + rect (k.upButton().bounds()) + " " + rect (k.list().bounds()) + " " + rect (k.filenameBox().bounds())
       + " " + rect (k.filenameLabel().bounds()) + " verb " + k.getActionVerb().toStdString();
    return s;
}

int rowNamed (const std::vector<kf::ui::FileBrowser::Entry>& rows, const char* name)
{
    for (int i = 0; i < (int) rows.size(); ++i)
        if (rows[(size_t) i].filename == kf::String (name)) return i;
    return -1;
}

// The look on Kalibre's own views (and JUCE's, while it's here), put back after.
struct Looks
{
    Looks() : before (kf::ui::look()) { kf::ui::setLook (&the.look); }
    ~Looks() { kf::ui::setLook (before); }
    kal::testing::TheLook the;
    kf::ui::Look* before;
};
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's drawn Open and Save panel (Linux with neither kdialog nor zenity) is JUCE's FileBrowserComponent: the folder's rows (sorted, hidden ones and unsuitable files left out, sizes and dates), the path box's places, a click, Return into a folder, up, a path typed in the name box or the path box, Ctrl+H, saving, folders, several, each part's place")
{
    Looks looks;
    BrowserFolder folder;
    const auto dir = folder.dir;
    struct Run { const char* what; int flags; File start; const char* files; const char* folders; };
    const std::vector<Run> runs {
        { "open", F::openMode | F::canSelectFiles, dir, "*.wav", "" },
        { "save", F::saveMode | F::canSelectFiles | F::warnAboutOverwriting, dir.getChildFile ("new.wav"), "*.wav", "" },
        { "save over", F::saveMode | F::canSelectFiles, dir.getChildFile ("c9.wav"), "*.wav", "" },
        { "folder", F::openMode | F::canSelectDirectories, dir, "", "*" },
        { "several", F::openMode | F::canSelectFiles | F::canSelectMultipleItems, dir, "*.wav;*.TXT", "" },
        { "any", F::openMode | F::canSelectFiles, dir, "*.*", "" },
    };
    std::vector<std::string> ours, juce;
    int steps = 0;
    for (auto& run : runs)
        for (bool own : { false, true })
        {
            if (! own) continue;
            std::unique_ptr<kf::ui::FileBrowser::Filter> kfilter;
            std::unique_ptr<kf::ui::FileBrowser> k;
            if (own)
            {
                kfilter = std::make_unique<kf::ui::FileBrowser::Filter> (run.files, run.folders);
                k = std::make_unique<kf::ui::FileBrowser> (run.flags, run.start, kfilter.get());
                k->setBounds (kf::draw::Rect { 0, 0, 600, 400 });
            }
            auto& out = own ? ours : juce;
            auto look = [&] (const char* step)
            {
                std::string seen;
                if (own) seen = seenOwn (*k, dir);
                out.push_back (anywhere (std::string (run.what) + ", " + step + ": " + seen, folder.folders()));
                if (own) ++steps;
            };
            auto row = [&] (const char* name)
            {
                if (own) return rowNamed (k->entries(), name);
                return -1;
            };
            auto select = [&] (int r, int to = -1)
            {
                if (own) { if (to < 0) k->list().selectRow (r); else k->list().selectRangeOfRows (r, to); }
            };
            auto returnKey = [&]
            {
                if (own) k->list().keyPressed (kf::ui::Key (kf::ui::Key::enter));
            };
            auto typeName = [&] (const kf::String& t)
            {
                if (own) { k->filenameBox().setText (t); k->filenameBox().onReturnKey(); }
            };
            auto typePath = [&] (const kf::String& t)
            {
                if (own) k->pathBox().setText (t, kf::ui::ComboBox::Notify::sync);
            };
            auto up = [&]
            {
                if (own) k->upButton().onClick();
            };
            auto ctrlH = [&]
            {
                if (own) k->keyPressed (kf::ui::Key ('h', kf::ui::Modifiers (kf::ui::Modifiers::command)));
            };

            look ("at first");
            const std::string what = run.what;
            if (what == "open" || what == "any")
            {
                select (row ("B.WAV")); look ("B.WAV clicked");
                select (row ("Sub")); look ("Sub clicked");
                returnKey(); look ("Return on Sub");
                up(); look ("up");
                typeName ("Sub/x.wav"); look ("Sub/x.wav typed");
                typeName ("../sub2"); look ("../sub2 typed");
                typePath (dir.getFullPathName()); look ("its path typed");
                typePath (dir.getChildFile ("Sub").getChildFile ("not there").getFullPathName()); look ("a path not there typed");
                up();
                ctrlH(); look ("Ctrl+H");
                ctrlH(); look ("Ctrl+H again");
            }
            else if (what == "save" || what == "save over")
            {
                select (row ("a.wav")); look ("a.wav clicked");
                typeName ("other"); look ("other typed");
                select (row ("Sub")); returnKey(); look ("into Sub");
            }
            else if (what == "folder")
            {
                select (row ("Sub")); look ("Sub clicked");
                returnKey(); look ("Return on Sub");
                up(); look ("up");
            }
            else if (what == "several")
            {
                select (row ("a.wav"), row ("B.WAV")); look ("a.wav to B.WAV");
                select (row ("notes.txt")); look ("notes.txt clicked");
            }
        }
    CHECK_EQ (apartFromJuce ("file-panels/browser", ours, juce), 0);
    const auto kept = refs::juceWordsOnThisSystem ("file-panels/browser", juce);
    if (! kept.empty()) std::printf ("  %s\n", kept[0].substr (0, 700).c_str());
    std::printf ("  %d steps held against JUCE's\n", steps);

}

TEST ("stage 6 (0199, layer 7): the box around Kalibre's drawn Open and Save panel is JUCE's FileChooserDialogBox: its buttons' words, places and keys, Open or Save greyed until there's a file to choose, New Folder when saving, a double-click choosing, asked before writing over a file")
{
    Looks looks;
    BrowserFolder folder;
    const auto dir = folder.dir;
    std::vector<std::string> ours, juce;
    const std::vector<int> ways { F::openMode | F::canSelectFiles, F::saveMode | F::canSelectFiles | F::warnAboutOverwriting };
    auto startFor = [&] (int flags) { return (flags & F::saveMode) != 0 ? dir.getChildFile ("c9.wav") : dir; };
    const auto theirs = refs::juceWordsOnThisSystem ("file-panels/box", juce);
    CHECK_EQ ((int) theirs.size(), 2);
    if (theirs.size() != 2) return;
    for (int flags : ways)
    {
        const bool saving = (flags & F::saveMode) != 0;
        const auto start = startFor (flags);
        // Kalibre's, at the size JUCE's content had.
        const auto& said = theirs[saving ? 1 : 0];
        kf::ui::FileBrowser::Filter filter ("*.wav", {});
        kf::ui::FileBrowser browser (flags, start, &filter);
        kf::ui::FileChooserBox box ("Export Audio", {}, browser, saving);
        const auto size = said.substr (8, said.find (" |") - 8);   // JUCE's content's size
        const auto x = size.find (' '), by = size.find ('x', x);
        box.setBounds (kf::draw::Rect { 0, 0, std::stof (size.substr (x + 1, by - x - 1)), std::stof (size.substr (by + 1)) });
        std::string s = "content " + rect (box.localBounds()) + " | browser " + rect (browser.bounds());
        for (auto* b : { &box.okButton(), &box.cancelButton(), &box.newFolderButton() })
            s += " | " + b->getButtonText().toStdString() + " " + rect (b->bounds()) + " shown " + yes (b->isVisible()) + " on " + yes (b->isEnabledItself());
        ours.push_back (s);

        // What it does: a double-click on a file chooses it (asked first when saving over it).
        int finished = -1, asked = 0;
        box.finished = [&] (bool chose) { finished = chose ? 1 : 0; };
        box.ask = [&] (const kf::ui::FileChooserBox::Asked& q, std::function<void (bool, const kf::String&)> answer)
        {
            ++asked;
            CHECK_EQ (q.okText, kf::String ("Overwrite"));
            answer (true, {});
        };
        box.cancelPressed();
        CHECK_EQ (finished, 0);
        finished = -1;
        const int r = rowNamed (browser.entries(), "c9.wav");
        browser.list().selectRow (r);
        browser.list().keyPressed (kf::ui::Key (kf::ui::Key::enter));
        kf::messages::runDispatchLoopUntil (150);   // the button's click comes a moment later, as JUCE's triggerClick
        CHECK_EQ (finished, 1);
        CHECK_EQ (asked, saving ? 1 : 0);
        if (std::getenv ("KALIBRE_TEST_PICTURES") != nullptr)
        {
            kf::ui::Window w (box);
            w.setSize (box.bounds().w, box.bounds().h);
            const auto picture = kf::draw::Image::drawn ((int) box.bounds().w, (int) box.bounds().h, 1.0f,
                                                         [&] (kf::draw::Canvas& c) { w.paint (c, box.localBounds()); });
            kal::testing::keptUi::show (saving ? "file-panel-save" : "file-panel-open", picture);
        }
    }
    CHECK_EQ (apartFromJuce ("file-panels/box", ours, juce), 0);
    for (auto& l : ours) std::printf ("  %s\n", l.c_str());
}

TEST ("stage 6 (0199, layer 7): a combo box typed into (the drawn panel's path box) is JUCE's setEditableText: its words where JUCE's label is, typed words set and told once a moment later, no item chosen then, an item's words choosing it")
{
    Looks looks;
    std::vector<std::string> said[2];
    for (bool kalibres : { false, true })
    {
        int told = 0;
        std::string s;
        if (kalibres)
        {
            kf::ui::ComboBox box ("path");
            box.addItem ("One", 1);
            box.addItem ("Two", 2);
            box.setBounds (kf::draw::Rect { 0, 0, 300, 22 });
            box.setEditableText (true);
            box.onChange = [&] { ++told; };
            box.setSelectedId (2, kf::ui::ComboBox::Notify::none);
            auto* typed = dynamic_cast<kf::ui::Label*> (box.children().empty() ? nullptr : box.children()[0]);
            CHECK (typed != nullptr);
            if (typed == nullptr) continue;
            s += "editable " + yes (box.isTextEditable()) + " words at " + rect (typed->bounds());
            auto type = [&] (const char* t)
            {
                typed->setText (t);
                if (typed->onTextChange) typed->onTextChange();
                s += " | typed " + std::string (t) + ": '" + box.getText().toStdString() + "' id " + std::to_string (box.getSelectedId()) + " told " + std::to_string (told);
                kf::messages::runDispatchLoopUntil (30);
                s += " then " + std::to_string (told);
            };
            type ("/somewhere");
            type ("One");
        }
        else continue;
        said[kalibres ? 1 : 0].push_back (s);
    }
    CHECK_EQ (apartFromJuce ("file-panels/editable-combo", said[1], said[0]), 0);
    for (auto& l : said[1]) std::printf ("  %s\n", l.c_str());
}
