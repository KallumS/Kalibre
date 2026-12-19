// Windows' and Linux's own Open and Save panels (stage 6, 0199 layer 5), held
// against JUCE's FileChooser: what each would set or run for the same request,
// worked out on every system, so the Mac checks them too. JUCE's code that set
// them (juce_FileChooser_windows.cpp, juce_FileChooser_linux.cpp) is built only
// on its own system and kept in a class of its own, so it's ported here, line
// for line on JUCE's own File and String: that's the answer wanted.
#include "Check.h"
#include "OwnTypesJuce.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnTypes.h"
#include "UiJuce.h"
#include "Theme.h"
#include "JuceLook.h"
#include "FileBrowser.h"
#include "Window.h"
#include "DrawJuce.h"

#include <array>
#include <cstdlib>
#include <string>

using namespace juce;
using P = kf::ui::FilePanel;
namespace uikf = kal::uikf;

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
        { P::Kind::open, "Open Song", kal::own (dir), "*.kalibre" },
        { P::Kind::open, "Import Audio", kal::own (dir), "*.wav;*.aif", true },
        { P::Kind::open, "Import MIDI", kal::own (dir), "*.mid,*.midi|*.smf", true },
        { P::Kind::open, "Gaps", kal::own (dir), "*.wav; ;*.aif,", true },
        { P::Kind::folder, "Library Folder", kal::own (dir) },
        { P::Kind::folder, "Folders", kal::own (dir), {}, true },
        { P::Kind::save, "Export", kal::own (dir.getChildFile ("song.wav")), "*.wav" },
        { P::Kind::save, "Save As", kal::own (dir.getChildFile ("song")), "" },
        { P::Kind::save, "Save Preset", kal::own (dir.getChildFile ("lead")), "*.kpreset" },
        { P::Kind::save, "Export", kal::own (dir.getChildFile ("gone").getChildFile ("mix.flac")), "*.wav;*.flac" },
        { P::Kind::open, "Open Take", kal::own (takes.getChildFile ("take 1.wav")), "*.wav" },
        { P::Kind::open, "Open", kal::own (takes.getChildFile ("not yet.wav")), "*" },
        { P::Kind::folder, "Where", kal::own (takes.getChildFile ("not yet")) },
        { P::Kind::open, oddTitle, {}, "  " },
        { P::Kind::save, oddTitle, kal::own (dir.getChildFile ("Mix \"final\"; v2.wav")), " *.wav ; *.aif " },
        { P::Kind::save, "", kal::own (takes), "*.*" },
    };
}

String joined (const std::vector<kf::String>& lines)
{
    StringArray a;
    for (auto& l : lines) a.add (kal::toJuce (l));
    return a.joinIntoString (" | ");
}

// A scratch folder (not Kalibre's own files): a folder of takes with one in it.
File scratch (const char* name)
{
    const auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile (String (name) + "-" + String (Time::currentTimeMillis()));
    dir.getChildFile ("Takes").createDirectory();
    dir.getChildFile ("Takes").getChildFile ("take 1.wav").replaceWithText ("x");
    return dir;
}

//==============================================================================
// juce_FileChooser_windows.cpp: FileChooser's constructor, then Win32NativeFileChooser's
// and its showDialog (no preview), as it sets the dialog, in describeWinPanel's words.
String juceWinPanel (const P& p)
{
    using F = FileBrowserComponent;
    const int flags = uikf::FilePanels::flagsFor (p);
    // FileChooser (title, startingFile, filters)
    const String title = kal::toJuce (p.title);
    const File startingFile = kal::toJuce (p.start);
    String filters = kal::toJuce (p.patterns);
    if (! filters.containsNonWhitespaceChars()) filters = "*";
    // Win32NativeFileChooser
    const String filtersString = filters.replaceCharacter (',', ';');
    const bool selectsDirectories = (flags & F::canSelectDirectories) != 0;
    const bool isSave = (flags & F::saveMode) != 0 && ! selectsDirectories;
    const bool warnAboutOverwrite = (flags & F::warnAboutOverwriting) != 0;
    const bool selectMultiple = (flags & F::canSelectMultipleItems) != 0;
    String initialPath, files;
    if (startingFile.isDirectory() || startingFile.isRoot())
        initialPath = startingFile.getFullPathName();
    else
    {
        files = startingFile.getFileName();
        initialPath = startingFile.getParentDirectory().getFullPathName();
    }
    auto getDefaultFileExtension = [&] (const String& filename) -> String
    {
        const auto extension = filename.contains (".") ? filename.fromLastOccurrenceOf (".", false, false) : String();
        if (! extension.isEmpty()) return extension;
        auto tokens = StringArray::fromTokens (filtersString, ";,", "\"'");
        tokens.trim();
        tokens.removeEmptyStrings();
        if (tokens.size() == 1 && tokens[0].removeCharacters ("*.").isNotEmpty())
            return tokens[0].fromFirstOccurrenceOf (".", false, false);
        return {};
    };
    // showDialog
    auto bit = [] (bool on) { return String (on ? "set" : "cleared"); };
    StringArray lines;
    lines.add (isSave ? "save dialog" : "open dialog");
    lines.add ("pick folders: " + bit (selectsDirectories));
    lines.add ("overwrite prompt: " + bit (warnAboutOverwrite));
    lines.add ("allow multiselect: " + bit (selectMultiple));
    lines.add ("force preview pane: " + bit (false));
    lines.add ("title: " + title);
    lines.add ("default folder: " + initialPath);   // SetDefaultFolder
    if (! initialPath.isEmpty()) lines.add ("folder: " + initialPath);   // SetFolder
    const String filename (files);
    lines.add ("file name: " + filename);
    const auto extension = getDefaultFileExtension (filename);
    if (extension.isNotEmpty()) lines.add ("default extension: " + extension);
    if (! selectsDirectories) lines.add ("file types: " + filtersString + " = " + filtersString);
    return lines.joinIntoString (" | ");
}

//==============================================================================
// juce_FileChooser_linux.cpp: FileChooser's constructor, then Native's, its
// addKDialogArgs or addZenityArgs, in describeLinuxPanel's words. What JUCE asked
// the computer is the facts given (exeIsAvailable, isKdeFullSession, zenity
// --version, getTopWindowID); the folder its old-zenity way moved Kalibre into
// and the WINDOWID it set in Kalibre's environment are noted, not done.
String juceLinuxPanel (const P& p, const uikf::LinuxPanelFacts& facts)
{
    using F = FileBrowserComponent;
    const int flags = uikf::FilePanels::flagsFor (p);
    struct Owner { String title, filters; File startingFile; } owner;
    owner.title = kal::toJuce (p.title);
    owner.startingFile = kal::toJuce (p.start);
    owner.filters = kal::toJuce (p.patterns);
    if (! owner.filters.containsNonWhitespaceChars()) owner.filters = "*";
    auto isSet = [] (int f, int toCheck) { return (f & toCheck) != 0; };
    const bool isDirectory = isSet (flags, F::canSelectDirectories) && ! isSet (flags, F::canSelectFiles);
    const bool isSave = isSet (flags, F::saveMode);
    const bool selectMultipleFiles = isSet (flags, F::canSelectMultipleItems);
    const bool warnAboutOverwrite = isSet (flags, F::warnAboutOverwriting);
    const uint64 topWindowID = facts.window;
    StringArray args;
    String separator, movedTo;
    uint64 windowIdSet = 0;

    if (facts.kdialog && (facts.kdeSession || ! facts.zenity))
    {
        args.add ("kdialog");
        if (owner.title.isNotEmpty()) args.add ("--title=" + owner.title);
        if (topWindowID != 0)
        {
            args.add ("--attach");
            args.add (String (topWindowID));
        }
        if (selectMultipleFiles)
        {
            separator = "\n";
            args.add ("--multiple");
            args.add ("--separate-output");
            args.add ("--getopenfilename");
        }
        else
        {
            if (isSave)             args.add ("--getsavefilename");
            else if (isDirectory)   args.add ("--getexistingdirectory");
            else                    args.add ("--getopenfilename");
        }
        File startPath;
        if (owner.startingFile.exists())
            startPath = owner.startingFile;
        else if (owner.startingFile.getParentDirectory().exists())
            startPath = owner.startingFile.getParentDirectory();
        else
        {
            startPath = File::getSpecialLocation (File::userHomeDirectory);
            if (isSave) startPath = startPath.getChildFile (owner.startingFile.getFileName());
        }
        args.add (startPath.getFullPathName());
        args.add ("(" + owner.filters.replaceCharacter (';', ' ').trim() + ")");
    }
    else
    {
        args.add ("zenity");
        args.add ("--file-selection");
        const auto zenityVersion = facts.zenityVersion;
        const auto getUnderstandsConfirmOverwrite = [zenityVersion]
        {
            if (zenityVersion == std::array<int, 3>{}) return false;
            return zenityVersion < std::array<int, 3> { 3, 91 };
        };
        if (warnAboutOverwrite && getUnderstandsConfirmOverwrite()) args.add ("--confirm-overwrite");
        if (owner.title.isNotEmpty()) args.add ("--title=" + owner.title);
        if (selectMultipleFiles)
        {
            separator = ":";
            args.add ("--multiple");
            args.add ("--separator=" + separator);
        }
        else
        {
            if (isSave) args.add ("--save");
        }
        if (isDirectory) args.add ("--directory");
        if (owner.filters.isNotEmpty() && owner.filters != "*" && owner.filters != "*.*")
        {
            StringArray tokens;
            tokens.addTokens (owner.filters, ";,|", "\"");
            tokens.removeEmptyStrings();
            args.add ("--file-filter=" + tokens.joinIntoString (" "));
        }
        const auto pre421WorkaroundToEnterStartingDirectory = [&]
        {
            if (owner.startingFile.isDirectory())
                movedTo = owner.startingFile.getFullPathName();
            else if (owner.startingFile.getParentDirectory().exists())
                movedTo = owner.startingFile.getParentDirectory().getFullPathName();
            else
                movedTo = File::getSpecialLocation (File::userHomeDirectory).getFullPathName();
            return owner.startingFile.getFileName();
        };
        const auto getFilename = [&]() -> String
        {
            if (owner.startingFile.isDirectory())
                return File::addTrailingSeparator (owner.startingFile.getFullPathName());
            if (owner.startingFile.getParentDirectory().exists())
                return owner.startingFile.getFullPathName();
            return {};
        };
        const auto filename = zenityVersion < std::array<int, 3> { 4, 1, 2 } ? pre421WorkaroundToEnterStartingDirectory()
                                                                             : getFilename();
        if (! filename.isEmpty()) args.add ("--filename=" + filename);
        if (topWindowID != 0) windowIdSet = topWindowID;
    }
    StringArray lines (args);
    if (movedTo.isNotEmpty()) lines.add ("in: " + movedTo);
    if (windowIdSet != 0) lines.add ("WINDOWID=" + String (windowIdSet));
    if (selectMultipleFiles) lines.add ("several, cut at: " + separator.replace ("\n", "\\n"));
    return lines.joinIntoString (" | ");
}

String saidChosen (const P::Chosen& c)
{
    StringArray a;
    for (auto& f : c.files) a.add (kal::toJuce (f.getFullPathName()));
    return a.joinIntoString (" | ");
}

#if ! KF_WINDOWS
// Waits for a program's answer (a few seconds at most).
bool waitFor (const bool& answered, int ms = 5000)
{
    for (int i = 0; i < ms / 10 && ! answered; ++i) MessageManager::getInstance()->runDispatchLoopUntil (10);
    return answered;
}
#endif

// Opened through FilePanels: Kalibre's own by default, held in the tests (none
// can be put on the screen with no one to answer it) and answered with what was
// chosen (JUCE's FileChooser, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7).
void checkOpened (const File& dir)
{
    {
        uikf::FilePanels panels;
        bool answered = false;
        P::Chosen got;
        const auto song = kal::own (dir.getChildFile ("song.wav"));
        panels.open ({ P::Kind::save, "Export", song, "*.wav" }, [&] (const P::Chosen& c) { got = c; answered = true; });
        CHECK (uikf::filePanelOpen());
        CHECK (uikf::heldFilePanel() != nullptr);
        if (auto* held = uikf::heldFilePanel()) CHECK_EQ (String (held->title), String ("Export"));
        uikf::answerHeldFilePanel ({ { song } });
        CHECK (answered);
        CHECK (got.getResult() == song);
        CHECK (! uikf::filePanelOpen());
    }
}
} // namespace

TEST ("stage 6 (0199, layer 5): on Windows an Open or Save panel is Windows' own dialog made by Kalibre, set as JUCE's FileChooser set it: its options, title, folder, file name, default extension and filter; worked out on every system; held in the tests (JUCE's way back, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7)")
{
    const auto dir = scratch ("kalibre-win-panels");
    for (auto& p : requests (dir))
        CHECK_EQ (joined (uikf::describeWinPanel (p)), juceWinPanel (p));

    // Two seen whole, to read: saving a song, and opening several.
    const auto path = dir.getFullPathName();
    CHECK_EQ (joined (uikf::describeWinPanel ({ P::Kind::save, "Export", kal::own (dir.getChildFile ("song.wav")), "*.wav" })),
              "save dialog | pick folders: cleared | overwrite prompt: set | allow multiselect: cleared | force preview pane: cleared | title: Export | default folder: "
              + path + " | folder: " + path + " | file name: song.wav | default extension: wav | file types: *.wav = *.wav");
    CHECK_EQ (joined (uikf::describeWinPanel ({ P::Kind::folder, "Library Folder", kal::own (dir), {}, true })),
              "open dialog | pick folders: set | overwrite prompt: cleared | allow multiselect: set | force preview pane: cleared | title: Library Folder | default folder: "
              + path + " | folder: " + path + " | file name: ");

    // The words given the dialog, UTF-16 as JUCE's toUTF16 made them.
    for (auto& text : { oddTitle, kf::String ("*.wav;*.aif"), kf::String() })
    {
        const auto juceText = kal::toJuce (text);
        const auto utf16 = juceText.toUTF16();   // JUCE's own copy, kept while the String is
        std::u16string theirs;
        for (auto* c = utf16.getAddress(); *c != 0; ++c) theirs += (char16_t) *c;
        CHECK (uikf::winText (text) == theirs);
    }

    checkOpened (dir);
    dir.deleteRecursively();
}

TEST ("stage 6 (0199, layer 5): on Linux an Open or Save panel is kdialog or zenity run by Kalibre, as JUCE's FileChooser ran them: the one JUCE would pick, the same arguments, its answer read as JUCE read it, cancelled when it prints nothing; run apart from the message thread, killed when closed; held in the tests (JUCE's way back, KALIBRE_JUCE_FILE_PANELS=on, gone in layer 7)")
{
    const auto dir = scratch ("kalibre-linux-panels");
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
    for (auto& facts : computers)
        for (auto& p : requests (dir))
            CHECK_EQ (joined (uikf::describeLinuxPanel (p, facts)), juceLinuxPanel (p, facts));

    // One seen whole, to read: saving a song with a new zenity, over a window.
    const auto path = dir.getFullPathName();
    CHECK_EQ (joined (uikf::describeLinuxPanel ({ P::Kind::save, "Export", kal::own (dir.getChildFile ("song.wav")), "*.wav" }, { false, true, false, { 4, 1, 2 }, 42 })),
              "zenity | --file-selection | --title=Export | --save | --file-filter=*.wav | --filename=" + dir.getChildFile ("song.wav").getFullPathName() + " | WINDOWID=42");

    // zenity's version, read as JUCE read it.
    for (auto said : { "4.0.1\n", "3.44.0", "", "4", "4.1.2.3", " 3.91 ", "Gtk-Message: 10:00:00.000: Failed to load module\n4.0.1", "zenity 4.0", "4..2" })
    {
        const auto version = StringArray::fromTokens (String (said).trim(), ".", "");
        std::array<int, 3> theirs {};
        for (int i = 0; i < std::min (version.size(), 3); ++i) theirs[(size_t) i] = version[i].getIntValue();
        CHECK (uikf::zenityVersionFrom (said) == theirs);
    }

    // What it printed, read as JUCE's finish read it: trimmed, cut when several,
    // each against the working folder; then FileChooser's results, each a URL's file.
    struct Printed { const char* output; bool several; const char* separator; };
    for (auto& printed : { Printed { "/a/b.wav\n", false, "" }, Printed { "/a/b.wav:/a/c d.wav\n", true, ":" },
                           Printed { "\"/a:b.wav\":/c.wav", true, ":" }, Printed { "/one\n/two\n", true, "\n" },
                           Printed { "/x::/y", true, ":" }, Printed { "  \n", false, "" }, Printed { "", true, ":" },
                           Printed { "relative/name.wav", false, "" }, Printed { "/song #1 100%.wav", false, "" },
                           Printed { "/a/b.wav:/a/c.wav", false, "" } })
    {
        uikf::LinuxPanelCommand c;
        c.several = printed.several;
        c.separator = printed.separator;
        Array<File> theirs;
        const auto result = String (printed.output).trim();
        if (result.isNotEmpty())
        {
            StringArray tokens;
            if (printed.several) tokens.addTokens (result, printed.separator, "\"");
            else tokens.add (result);
            for (auto& token : tokens)
            {
               #if KF_WINDOWS
                theirs.add (File::getCurrentWorkingDirectory().getChildFile (token));   // a Windows path as a URL isn't Linux's question
               #else
                const URL url (File::getCurrentWorkingDirectory().getChildFile (token));
                if (url.isLocalFile()) theirs.add (url.getLocalFile());
               #endif
            }
        }
        StringArray wanted;
        for (auto& f : theirs) wanted.add (f.getFullPathName());
        CHECK_EQ (saidChosen (uikf::linuxPanelChosen (printed.output, c)), wanted.joinIntoString (" | "));
    }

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
        CHECK_EQ (saidChosen (got), String ("/a/b.wav | /a/c.wav"));

        const auto takes = dir.getChildFile ("Takes");
        answered = false;
        uikf::runLinuxPanel (run ({ "sh", "-c", "ls" }, false, kal::own (takes).getFullPathName()), keep);
        CHECK (waitFor (answered));
        CHECK (got.getResult() == kal::own (takes.getChildFile ("take 1.wav")));

        answered = false;
        uikf::runLinuxPanel (run ({ "sh", "-c", "echo \"$WINDOWID\"" }, false, kal::own (dir).getFullPathName(), 4242), keep);
        CHECK (waitFor (answered));
        CHECK (got.getResult() == kal::own (dir.getChildFile ("4242")));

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
        auto close = uikf::runLinuxPanel (run ({ "sh", "-c", "sleep 1; echo x > made; echo /late" }, false, kal::own (dir).getFullPathName()), keep);
        MessageManager::getInstance()->runDispatchLoopUntil (200);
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
// are made here, side by side, on the same folder and driven the same way.
namespace
{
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
    }
    ~BrowserFolder() { dir.deleteRecursively(); }
    File dir;
};

std::string rect (Rectangle<int> r) { return std::to_string (r.getX()) + "," + std::to_string (r.getY()) + " " + std::to_string (r.getWidth()) + "x" + std::to_string (r.getHeight()); }
std::string rect (kf::draw::Rect r) { return rect (Rectangle<float> (r.x, r.y, r.w, r.h).toNearestInt()); }
std::string yes (bool b) { return b ? "yes" : "no"; }

// JUCE's, and its parts found among its children.
struct JuceBrowser
{
    JuceBrowser (int flags, const File& start, const String& files, const String& folders)
        : filter (files, folders, {}), browser (flags, start, &filter, nullptr)
    {
        browser.setSize (600, 400);
        for (auto* c : browser.getChildren())
        {
            if (auto* b = dynamic_cast<ComboBox*> (c)) path = b;
            else if (auto* t = dynamic_cast<TextEditor*> (c)) name = t;
            else if (auto* l = dynamic_cast<FileListComponent*> (c)) list = l;
            else if (auto* u = dynamic_cast<Button*> (c)) up = u;
            else if (auto* lb = dynamic_cast<juce::Label*> (c)) label = lb;
        }
        settle();
    }
    void settle()
    {
        // Its list is read on a thread, a piece at a time; then a message tells the list.
        for (int i = 0; i < 200 && list->directoryContentsList.isStillLoading(); ++i)
            MessageManager::getInstance()->runDispatchLoopUntil (10);
        MessageManager::getInstance()->runDispatchLoopUntil (30);
    }
    WildcardFileFilter filter;
    FileBrowserComponent browser;
    ComboBox* path = nullptr;
    TextEditor* name = nullptr;
    FileListComponent* list = nullptr;
    Button* up = nullptr;
    juce::Label* label = nullptr;
};

// What's shown and what it would answer, as words.
std::string seenJuce (JuceBrowser& j, const File& dir)
{
    std::string s = "rows:";
    for (int i = 0; i < j.list->directoryContentsList.getNumFiles(); ++i)
    {
        DirectoryContentsList::FileInfo info;
        j.list->directoryContentsList.getFileInfo (i, info);
        s += " " + info.filename.toStdString() + (info.isDirectory ? "/" : "")
           + (info.isDirectory ? "" : " (" + File::descriptionOfSizeInBytes (info.fileSize).toStdString() + ", "
                                     + info.modificationTime.formatted ("%d %b '%y %H:%M").toStdString() + ")");
        if (j.list->isRowSelected (i)) s += "*";
    }
    s += " | at " + j.browser.getRoot().getRelativePathFrom (dir).toStdString() + " path '" + j.path->getText().toStdString() + "' items";
    for (int i = 0; i < j.path->getNumItems(); ++i) s += " " + j.path->getItemText (i).toStdString() + ":" + std::to_string (j.path->getItemId (i));
    s += " | name '" + j.name->getText().toStdString() + "' readonly " + yes (j.name->isReadOnly()) + " | valid " + yes (j.browser.currentFileIsValid())
       + " chosen " + std::to_string (j.browser.getNumSelectedFiles());
    for (int i = 0; i < j.browser.getNumSelectedFiles(); ++i) s += " " + j.browser.getSelectedFile (i).getRelativePathFrom (dir).toStdString();
    s += " | up " + yes (j.up->isEnabled());
    s += " | places " + rect (j.path->getBounds()) + " " + rect (j.up->getBounds()) + " " + rect (j.list->getBounds()) + " " + rect (j.name->getBounds())
       + " " + rect (j.label->getBounds()) + " verb " + j.browser.getActionVerb().toStdString();
    return s;
}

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
    const auto root = kal::toJuce (k.getRoot());
    s += " | at " + root.getRelativePathFrom (dir).toStdString() + " path '" + k.pathBox().getText().toStdString() + "' items";
    for (int i = 0; i < k.pathBox().getNumItems(); ++i) s += " " + k.pathBox().getItemText (i).toStdString() + ":" + std::to_string (k.pathBox().getItemId (i));
    s += " | name '" + k.filenameBox().getText().toStdString() + "' readonly " + yes (k.filenameBox().isReadOnly()) + " | valid " + yes (k.currentFileIsValid())
       + " chosen " + std::to_string (k.getNumSelectedFiles());
    for (int i = 0; i < k.getNumSelectedFiles(); ++i) s += " " + kal::toJuce (k.getSelectedFile (i)).getRelativePathFrom (dir).toStdString();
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
} // namespace

TEST ("stage 6 (0199, layer 7): Kalibre's drawn Open and Save panel (Linux with neither kdialog nor zenity) is JUCE's FileBrowserComponent: the folder's rows (sorted, hidden ones and unsuitable files left out, sizes and dates), the path box's places, a click, Return into a folder, up, a path typed in the name box or the path box, Ctrl+H, saving, folders, several, each part's place")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    auto* lookBefore = kf::ui::look();
    kf::ui::setLook (&look);
    {
        BrowserFolder folder;
        const auto dir = folder.dir;
        using F = FileBrowserComponent;
        struct Run { const char* what; int flags; File start; const char* files; const char* folders; };
        const std::vector<Run> runs {
            { "open", F::openMode | F::canSelectFiles, dir, "*.wav", "" },
            { "save", F::saveMode | F::canSelectFiles | F::warnAboutOverwriting, dir.getChildFile ("new.wav"), "*.wav", "" },
            { "save over", F::saveMode | F::canSelectFiles, dir.getChildFile ("c9.wav"), "*.wav", "" },
            { "folder", F::openMode | F::canSelectDirectories, dir, "", "*" },
            { "several", F::openMode | F::canSelectFiles | F::canSelectMultipleItems, dir, "*.wav;*.TXT", "" },
            { "any", F::openMode | F::canSelectFiles, dir, "*.*", "" },
        };
        int steps = 0;
        for (auto& run : runs)
        {
            std::string said[2];
            for (bool own : { false, true })
            {
                std::unique_ptr<JuceBrowser> j;
                std::unique_ptr<kf::ui::FileBrowser::Filter> kfilter;
                std::unique_ptr<kf::ui::FileBrowser> k;
                if (own)
                {
                    kfilter = std::make_unique<kf::ui::FileBrowser::Filter> (run.files, run.folders);
                    k = std::make_unique<kf::ui::FileBrowser> (run.flags, kal::own (run.start), kfilter.get());
                    k->setBounds (kf::draw::Rect { 0, 0, 600, 400 });
                }
                else j = std::make_unique<JuceBrowser> (run.flags, run.start, run.files, run.folders);
                auto& out = said[own ? 1 : 0];
                auto look = [&] (const char* step) { out += std::string ("\n  ") + step + ": " + (own ? seenOwn (*k, dir) : seenJuce (*j, dir)); if (! own) ++steps; };
                auto rows = [&] { return own ? k->entries() : std::vector<kf::ui::FileBrowser::Entry>(); };
                auto row = [&] (const char* name)
                {
                    if (own) return rowNamed (k->entries(), name);
                    for (int i = 0; i < j->list->directoryContentsList.getNumFiles(); ++i)
                        if (j->list->directoryContentsList.getFile (i).getFileName() == name) return i;
                    return -1;
                };
                auto select = [&] (int r, int to = -1)
                {
                    if (own) { if (to < 0) k->list().selectRow (r); else k->list().selectRangeOfRows (r, to); }
                    else { if (to < 0) j->list->selectRow (r); else j->list->selectRangeOfRows (r, to); }
                };
                auto returnKey = [&]
                {
                    if (own) k->list().keyPressed (kf::ui::Key (kf::ui::Key::enter));
                    else j->list->keyPressed (KeyPress (KeyPress::returnKey));
                    if (! own) j->settle();
                };
                auto typeName = [&] (const String& t)
                {
                    if (own) { k->filenameBox().setText (kal::own (t)); k->filenameBox().onReturnKey(); }
                    else { j->name->setText (t); j->name->onReturnKey(); j->settle(); }
                };
                auto typePath = [&] (const String& t)
                {
                    if (own) k->pathBox().setText (kal::own (t), kf::ui::ComboBox::Notify::sync);
                    else { j->path->setText (t, sendNotificationSync); j->settle(); }
                };
                auto up = [&] { if (own) k->upButton().onClick(); else { j->up->onClick(); j->settle(); } };
                auto ctrlH = [&]
                {
                    if (own) k->keyPressed (kf::ui::Key ('h', kf::ui::Modifiers (kf::ui::Modifiers::command)));
                    else { j->browser.keyPressed (KeyPress ('h', ModifierKeys::commandModifier, 0)); j->settle(); }
                };
                (void) rows;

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
            CHECK_EQ (said[1], said[0]);
            std::printf ("  %s: %s\n", run.what, said[0].substr (0, 700).c_str());
        }
        std::printf ("  %d steps held against JUCE's\n", steps);
    }
    kf::ui::setLook (lookBefore);
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("stage 6 (0199, layer 7): the box around Kalibre's drawn Open and Save panel is JUCE's FileChooserDialogBox: its buttons' words, places and keys, Open or Save greyed until there's a file to choose, New Folder when saving, a double-click choosing, asked before writing over a file")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    auto* lookBefore = kf::ui::look();
    kf::ui::setLook (&look);
    {
        BrowserFolder folder;
        const auto dir = folder.dir;
        using F = FileBrowserComponent;
        for (int flags : { F::openMode | F::canSelectFiles, F::saveMode | F::canSelectFiles | F::warnAboutOverwriting })
        {
            const bool saving = (flags & F::saveMode) != 0;
            const auto start = saving ? dir.getChildFile ("c9.wav") : dir;
            std::string said[2];
            // JUCE's.
            {
                WildcardFileFilter filter ("*.wav", {}, {});
                FileBrowserComponent browser (flags, start, &filter, nullptr);
                FileChooserDialogBox box ("Export Audio", {}, browser, saving, Colours::grey, nullptr);
                box.setSize (600, 500);
                auto* content = box.getContentComponent();
                std::string s = "content " + rect (content->getLocalBounds());
                for (auto* c : content->getChildren())
                {
                    if (auto* b = dynamic_cast<TextButton*> (c))
                        s += " | " + b->getButtonText().toStdString() + " " + rect (b->getBounds()) + " shown " + yes (b->isVisible()) + " on " + yes (b->isEnabled());
                    else s += " | browser " + rect (c->getBounds());
                }
                said[0] = s;
            }
            // Kalibre's, at the size JUCE's content had.
            {
                kf::ui::FileBrowser::Filter filter ("*.wav", {});
                kf::ui::FileBrowser browser (flags, kal::own (start), &filter);
                kf::ui::FileChooserBox box ("Export Audio", {}, browser, saving);
                const auto size = said[0].substr (8, said[0].find (" |") - 8);   // JUCE's content's size
                const auto x = size.find (' '), by = size.find ('x', x);
                box.setBounds (kf::draw::Rect { 0, 0, std::stof (size.substr (x + 1, by - x - 1)), std::stof (size.substr (by + 1)) });
                std::string s = "content " + rect (box.localBounds()) + " | browser " + rect (browser.bounds());
                for (auto* b : { &box.okButton(), &box.cancelButton(), &box.newFolderButton() })
                    s += " | " + b->getButtonText().toStdString() + " " + rect (b->bounds()) + " shown " + yes (b->isVisible()) + " on " + yes (b->isEnabledItself());
                said[1] = s;

                // What it does: a double-click on a file chooses it (asked first when saving over it).
                int finished = -1, asked = 0;
                box.finished = [&] (bool chose) { finished = chose ? 1 : 0; };
                box.ask = [&] (const kf::ui::FileChooserBox::Asked& q, std::function<void (bool, const kf::String&)> answer)
                {
                    ++asked;
                    CHECK_EQ (String (q.okText), String ("Overwrite"));
                    answer (true, {});
                };
                box.cancelPressed();
                CHECK_EQ (finished, 0);
                finished = -1;
                const int r = rowNamed (browser.entries(), "c9.wav");
                browser.list().selectRow (r);
                browser.list().keyPressed (kf::ui::Key (kf::ui::Key::enter));
                MessageManager::getInstance()->runDispatchLoopUntil (150);   // the button's click comes a moment later, as JUCE's triggerClick
                CHECK_EQ (finished, 1);
                CHECK_EQ (asked, saving ? 1 : 0);
                if (auto* dirPictures = std::getenv ("KALIBRE_TEST_PICTURES"))
                {
                    Image img (Image::ARGB, (int) box.bounds().w, (int) box.bounds().h, true);
                    {
                        Graphics g (img);
                        kal::JuceCanvas c (g);
                        kf::ui::Window w (box);
                        w.setSize (box.bounds().w, box.bounds().h);
                        w.paint (c, box.localBounds());
                    }
                    File f (String (dirPictures) + (saving ? "/file-panel-save.png" : "/file-panel-open.png"));
                    f.deleteFile();
                    FileOutputStream out (f);
                    PNGImageFormat().writeImageToStream (img, out);
                }
            }
            CHECK_EQ (said[1], said[0]);
            std::printf ("  %s\n", said[0].c_str());
        }
    }
    kf::ui::setLook (lookBefore);
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("stage 6 (0199, layer 7): a combo box typed into (the drawn panel's path box) is JUCE's setEditableText: its words where JUCE's label is, typed words set and told once a moment later, no item chosen then, an item's words choosing it")
{
    kal::theme::JuceLook look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    auto* lookBefore = kf::ui::look();
    kf::ui::setLook (&look);
    {
        std::string said[2];
        for (bool own : { false, true })
        {
            int told = 0;
            std::string s;
            if (own)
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
                    MessageManager::getInstance()->runDispatchLoopUntil (30);
                    s += " then " + std::to_string (told);
                };
                type ("/somewhere");
                type ("One");
            }
            else
            {
                ComboBox box ("path");
                box.addItem ("One", 1);
                box.addItem ("Two", 2);
                box.setBounds (0, 0, 300, 22);
                box.setEditableText (true);
                box.onChange = [&] { ++told; };
                box.setSelectedId (2, dontSendNotification);
                auto* label = dynamic_cast<juce::Label*> (box.getChildComponent (0));
                s += "editable " + yes (box.isTextEditable()) + " words at " + rect (label->getBounds());
                auto type = [&] (const char* t)
                {
                    label->setText (t, sendNotification);
                    s += " | typed " + std::string (t) + ": '" + box.getText().toStdString() + "' id " + std::to_string (box.getSelectedId()) + " told " + std::to_string (told);
                    MessageManager::getInstance()->runDispatchLoopUntil (30);
                    s += " then " + std::to_string (told);
                };
                type ("/somewhere");
                type ("One");
            }
            said[own ? 1 : 0] = s;
        }
        CHECK_EQ (said[1], said[0]);
        std::printf ("  %s\n", said[0].c_str());
    }
    kf::ui::setLook (lookBefore);
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}
