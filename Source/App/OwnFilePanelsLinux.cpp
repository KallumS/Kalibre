/*
    OwnFilePanelsLinux.cpp: Linux's own Open and Save panels, made by Kalibre
    (stage 6, 0199 layer 5), run as JUCE's FileChooser ran them
    (juce_FileChooser_linux.cpp): kdialog in a KDE session, or when zenity
    isn't there; zenity otherwise; neither there, JUCE's own drawn browser
    (UiJuce.cpp). The same arguments, in the same order: the title, the
    window it's over, several, saving, folders, the kinds of file, the
    overwrite warning for a zenity before 3.91, and where it starts (zenity
    before 4.1.2 run in the folder to start in, as JUCE's moved there).
    What it prints read as JUCE read it: trimmed, cut at its separator when
    several, each a file; nothing printed, cancelled.

    Run on a thread of its own (JUCE's checked every 100 ms on the message
    thread), as JUCE's ChildProcess ran it: forked, its output in a pipe,
    its errors to /dev/null. Unlike JUCE's, the folder it runs in and the
    window it's over (WINDOWID) are the program's alone: Kalibre's own
    working folder and environment aren't changed. Stopped, it's killed, as
    JUCE's.

    What's run is worked out on every system (linuxPanelCommand), so the
    tests hold it against JUCE's rules on the Mac too; running a program
    works on the Mac and Linux, and a panel is shown on Linux.

    No JUCE.
*/

#include "OwnFilePanels.h"
#include "Messages.h"
#include "System.h"
#include "Threads.h"

#if ! defined (_WIN32)
 #include <cerrno>
 #include <csignal>
 #include <fcntl.h>
 #include <mutex>
 #include <sys/stat.h>
 #include <sys/types.h>
 #include <sys/wait.h>
 #include <unistd.h>
 extern char** environ;
#endif

#include <memory>
#include <string>

namespace kal::uikf
{
namespace
{
using Version = std::array<int, 3>;
}

LinuxPanelCommand linuxPanelCommand (const kf::ui::FilePanel& p, const LinuxPanelFacts& facts)
{
    using Kind = kf::ui::FilePanel::Kind;
    // What FilePanels asks JUCE's FileChooser for (flagsFor), read as JUCE's read it:
    // kdialog and zenity open files or folders, files first.
    const bool isDirectory = p.kind == Kind::folder;
    const bool isSave = p.kind == Kind::save;
    const bool several = p.kind != Kind::save && p.several;
    const bool warnAboutOverwrite = isSave;
    // FileChooser's kinds of file: every file ("*") when none are asked for.
    const kf::String filters = p.patterns.containsNonWhitespaceChars() ? p.patterns : kf::String ("*");
    const auto& start = p.start;
    const auto home = kf::File::getSpecialLocation (kf::File::userHomeDirectory);

    LinuxPanelCommand c;
    c.several = several;
    auto& args = c.args;
    if (facts.kdialog && (facts.kdeSession || ! facts.zenity))
    {
        args.push_back ("kdialog");
        if (p.title.isNotEmpty()) args.push_back ("--title=" + p.title);
        if (facts.window != 0)
        {
            args.push_back ("--attach");
            args.push_back (kf::String ((unsigned long long) facts.window));
        }
        if (several)
        {
            c.separator = "\n";
            args.push_back ("--multiple");
            args.push_back ("--separate-output");
            args.push_back ("--getopenfilename");
        }
        else if (isSave) args.push_back ("--getsavefilename");
        else if (isDirectory) args.push_back ("--getexistingdirectory");
        else args.push_back ("--getopenfilename");

        kf::File startPath;
        if (start.exists()) startPath = start;
        else if (start.getParentDirectory().exists()) startPath = start.getParentDirectory();
        else
        {
            startPath = home;
            if (isSave) startPath = startPath.getChildFile (start.getFileName());
        }
        args.push_back (startPath.getFullPathName());
        args.push_back ("(" + filters.replaceCharacter (';', ' ').trim() + ")");
        return c;
    }

    args.push_back ("zenity");
    args.push_back ("--file-selection");
    const auto& version = facts.zenityVersion;
    // --confirm-overwrite went in zenity 3.91; one whose version wasn't read isn't given it.
    if (warnAboutOverwrite && version != Version {} && version < Version { 3, 91, 0 })
        args.push_back ("--confirm-overwrite");
    if (p.title.isNotEmpty()) args.push_back ("--title=" + p.title);
    if (several)
    {
        c.separator = ":";
        args.push_back ("--multiple");
        args.push_back ("--separator=" + c.separator);
    }
    else if (isSave)
        args.push_back ("--save");
    if (isDirectory) args.push_back ("--directory");
    if (filters.isNotEmpty() && filters != "*" && filters != "*.*")
    {
        std::vector<kf::String> kinds;
        for (auto& t : tokensOf (filters, ";,|", "\""))
            if (t.containsNonWhitespaceChars()) kinds.push_back (t);   // JUCE's removeEmptyStrings: blank ones too
        args.push_back ("--file-filter=" + kf::join (kinds, " "));
    }

    // Where it starts. Before 4.1.2 zenity shows a folder given as --filename
    // chosen in its parent rather than going into it, so (as JUCE's) it's run in
    // the folder to start in and given the name alone; from 4.1.2 the path itself,
    // a folder's with a separator at its end.
    kf::String filename;
    if (version < Version { 4, 1, 2 })
    {
        if (start.isDirectory()) c.folder = start.getFullPathName();
        else if (start.getParentDirectory().exists()) c.folder = start.getParentDirectory().getFullPathName();
        else c.folder = home.getFullPathName();
        filename = start.getFileName();
    }
    else if (start.isDirectory())
        filename = kf::File::addTrailingSeparator (start.getFullPathName());
    else if (start.getParentDirectory().exists())
        filename = start.getFullPathName();
    if (filename.isNotEmpty()) args.push_back ("--filename=" + filename);
    // The window it's over, so zenity comes up in front of it.
    c.windowId = facts.window;
    return c;
}

std::vector<kf::String> describeLinuxPanel (const kf::ui::FilePanel& p, const LinuxPanelFacts& facts)
{
    const auto c = linuxPanelCommand (p, facts);
    std::vector<kf::String> out;
    for (auto& a : c.args) out.push_back (a);
    if (c.folder.isNotEmpty()) out.push_back ("in: " + c.folder);
    if (c.windowId != 0) out.push_back ("WINDOWID=" + kf::String ((unsigned long long) c.windowId));
    if (c.several) out.push_back ("several, cut at: " + c.separator.replace ("\n", "\\n"));
    return out;
}

std::array<int, 3> zenityVersionFrom (const kf::String& said)
{
    Version v {};
    const auto parts = tokensOf (said.trim(), ".", "");
    for (size_t i = 0; i < parts.size() && i < 3; ++i) v[i] = parts[i].getIntValue();
    return v;
}

kf::ui::FilePanel::Chosen linuxPanelChosen (const kf::String& output, const LinuxPanelCommand& c)
{
    kf::ui::FilePanel::Chosen chosen;
    const auto said = output.trim();
    if (said.isEmpty()) return chosen;
    const auto names = c.several ? tokensOf (said, c.separator, "\"") : std::vector<kf::String> { said };
    const auto in = c.folder.isNotEmpty() ? kf::File (c.folder) : kf::File::getCurrentWorkingDirectory();
    for (auto& n : names) chosen.files.push_back (in.getChildFile (n));
    return chosen;
}

#if ! defined (_WIN32)
namespace
{
// Where a program is, as `which` finds it: the first of the PATH's folders (an
// empty one the working folder) with it as a file that may be run. Empty if none.
kf::String onPath (const kf::String& name)
{
    if (name.containsChar ('/')) return name;
    const auto path = kf::system::environment ("PATH");
    if (path.isEmpty()) return {};
    for (auto folder : tokensOf (path, ":", ""))
    {
        if (folder.isEmpty()) folder = ".";
        const auto file = folder + "/" + name;
        struct stat s {};
        if (::stat (file.toRawUTF8(), &s) == 0 && S_ISREG (s.st_mode) && ::access (file.toRawUTF8(), X_OK) == 0) return file;
    }
    return {};
}

// A program running, as JUCE's ChildProcess started it: its output (and, if
// asked, its errors) into a pipe, its errors otherwise to /dev/null.
struct Child
{
    pid_t pid = -1;
    int output = -1;
};

Child start (const LinuxPanelCommand& c, bool errorsToo)
{
    if (c.args.empty()) return {};
    const auto program = onPath (c.args[0]);
    if (program.isEmpty()) return {};
    // Everything the new program is given is made before it's forked: after,
    // only what's safe there (no allocating).
    std::vector<std::string> argText, envText;
    for (auto& a : c.args) if (a.isNotEmpty()) argText.push_back (a.toStdString());   // JUCE's left empty ones out
    for (char** e = environ; e != nullptr && *e != nullptr; ++e)
        if (c.windowId == 0 || std::string (*e).rfind ("WINDOWID=", 0) != 0) envText.push_back (*e);
    if (c.windowId != 0) envText.push_back ("WINDOWID=" + std::to_string (c.windowId));
    std::vector<char*> argv, envp;
    for (auto& a : argText) argv.push_back (a.data());
    argv.push_back (nullptr);
    for (auto& e : envText) envp.push_back (e.data());
    envp.push_back (nullptr);
    const std::string path = program.toStdString(), folder = c.folder.toStdString();

    int pipeEnds[2] = { -1, -1 };
    if (::pipe (pipeEnds) != 0) return {};
    const pid_t pid = ::fork();
    if (pid == 0)
    {
        ::close (pipeEnds[0]);
        ::dup2 (pipeEnds[1], STDOUT_FILENO);
        if (errorsToo) ::dup2 (pipeEnds[1], STDERR_FILENO);
        else ::dup2 (::open ("/dev/null", O_WRONLY), STDERR_FILENO);
        ::close (pipeEnds[1]);
        if (! folder.empty() && ::chdir (folder.c_str()) != 0) {}   // as JUCE's: run anyway
        ::execve (path.c_str(), argv.data(), envp.data());
        ::_exit (-1);
    }
    ::close (pipeEnds[1]);
    if (pid < 0)
    {
        ::close (pipeEnds[0]);
        return {};
    }
    return { pid, pipeEnds[0] };
}

kf::String readAll (int fd)
{
    std::string out;
    char buffer[512];
    for (;;)
    {
        const auto n = ::read (fd, buffer, sizeof (buffer));
        if (n > 0) out.append (buffer, (size_t) n);
        else if (n < 0 && errno == EINTR) continue;
        else break;
    }
    ::close (fd);
    return kf::String (std::move (out));
}

// Waits for it to end without taking it away yet, so it can still be killed by its
// number until `taken` (under the lock) says it's gone.
void waitToEnd (pid_t pid)
{
    siginfo_t info {};
    while (::waitid (P_PID, (id_t) pid, &info, WEXITED | WNOWAIT) != 0 && errno == EINTR) {}
}

void takeAway (pid_t pid)
{
    int status = 0;
    while (::waitpid (pid, &status, 0) < 0 && errno == EINTR) {}
}

// What the message thread and the program's thread share.
struct LinuxShown
{
    std::mutex lock;
    bool cancelled = false;
    pid_t pid = -1;   // while it runs
};

std::function<void()> launch (std::function<LinuxPanelCommand()> command, PanelAnswer answer)
{
    auto shown = std::make_shared<LinuxShown>();
    auto answered = [shown, answer] (kf::ui::FilePanel::Chosen chosen)
    {
        kf::messages::post ([shown, answer, chosen = std::move (chosen)]
        {
            {
                std::lock_guard<std::mutex> held (shown->lock);
                if (shown->cancelled) return;
            }
            if (answer) answer (chosen);
        });
    };
    const bool started = kf::Thread::launch ([command, shown, answered]
    {
        const auto c = command();
        Child child;
        {
            std::lock_guard<std::mutex> held (shown->lock);
            if (shown->cancelled) return;
            child = start (c, false);
            shown->pid = child.pid;
        }
        if (child.pid < 0) { answered ({}); return; }   // not there: nothing chosen, as JUCE's
        const auto output = readAll (child.output);
        waitToEnd (child.pid);
        {
            std::lock_guard<std::mutex> held (shown->lock);
            takeAway (child.pid);
            shown->pid = -1;
        }
        answered (linuxPanelChosen (output, c));
    });
    if (! started) answered ({});   // no thread: as if cancelled
    return [shown]
    {
        std::lock_guard<std::mutex> held (shown->lock);
        shown->cancelled = true;
        if (shown->pid > 0) ::kill (shown->pid, SIGKILL);
    };
}
} // namespace

bool linuxPanelProgramThere()
{
    return onPath ("kdialog").isNotEmpty() || onPath ("zenity").isNotEmpty();
}

LinuxPanelFacts linuxPanelFacts (std::uint64_t window)
{
    LinuxPanelFacts f;
    f.kdialog = onPath ("kdialog").isNotEmpty();
    f.zenity = onPath ("zenity").isNotEmpty();
    f.kdeSession = kf::system::environment ("KDE_FULL_SESSION").equalsIgnoreCase ("true");
    f.window = window;
    // zenity's version, asked only when zenity's the one (as JUCE's): what it
    // prints, its errors too, as JUCE read it.
    if (! (f.kdialog && (f.kdeSession || ! f.zenity)) && f.zenity)
    {
        LinuxPanelCommand ask;
        ask.args = { "zenity", "--version" };
        const auto child = start (ask, true);
        if (child.pid > 0)
        {
            const auto said = readAll (child.output);
            takeAway (child.pid);
            f.zenityVersion = zenityVersionFrom (said);
        }
    }
    return f;
}

std::function<void()> runLinuxPanel (const LinuxPanelCommand& c, PanelAnswer answer)
{
    return launch ([c] { return c; }, std::move (answer));
}

std::function<void()> showLinuxPanel (const kf::ui::FilePanel& p, std::uint64_t window, PanelAnswer answer)
{
    return launch ([p, window] { return linuxPanelCommand (p, linuxPanelFacts (window)); }, std::move (answer));
}
#endif
} // namespace kal::uikf
