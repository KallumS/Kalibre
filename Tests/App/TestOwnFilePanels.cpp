// Windows' and Linux's own Open and Save panels (stage 6, 0199 layer 5), held
// against JUCE's FileChooser: what each would set or run for the same request,
// worked out on every system, so the Mac checks them too. JUCE's code that set
// them (juce_FileChooser_windows.cpp, juce_FileChooser_linux.cpp) is built only
// on its own system and kept in a class of its own, so it's ported here, line
// for line on JUCE's own File and String: that's the answer wanted.
#include "Check.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnTypes.h"
#include "UiJuce.h"

#include <array>
#include <cstdlib>
#include <string>

using namespace juce;
using P = kf::ui::FilePanel;
namespace uikf = kal::uikf;

namespace
{
// Sets a switch for the test, and puts back what was there.
struct PanelSwitch
{
    PanelSwitch (const char* n, const char* value) : name (n)
    {
        if (const char* v = std::getenv (name)) { had = true; was = v; }
        set (value);
    }
    ~PanelSwitch() { set (had ? was.c_str() : nullptr); }
    void set (const char* value)
    {
       #if KF_WINDOWS
        _putenv_s (name, value != nullptr ? value : "");
       #else
        if (value != nullptr) ::setenv (name, value, 1);
        else ::unsetenv (name);
       #endif
    }
    const char* name;
    bool had = false;
    std::string was;
};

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
// chosen; JUCE's FileChooser with KALIBRE_JUCE_FILE_PANELS=on.
void checkOpened (const File& dir)
{
    PanelSwitch theirs ("KALIBRE_JUCE_FILE_PANELS", nullptr);
    CHECK (uikf::ownFilePanels());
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
    theirs.set ("on");
    CHECK (! uikf::ownFilePanels());
}
} // namespace

TEST ("stage 6 (0199, layer 5): on Windows an Open or Save panel is Windows' own dialog made by Kalibre, set as JUCE's FileChooser set it: its options, title, folder, file name, default extension and filter; worked out on every system; held in the tests; KALIBRE_JUCE_FILE_PANELS=on brings JUCE's back")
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

TEST ("stage 6 (0199, layer 5): on Linux an Open or Save panel is kdialog or zenity run by Kalibre, as JUCE's FileChooser ran them: the one JUCE would pick, the same arguments, its answer read as JUCE read it, cancelled when it prints nothing; run apart from the message thread, killed when closed; held in the tests; KALIBRE_JUCE_FILE_PANELS=on brings JUCE's back")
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
