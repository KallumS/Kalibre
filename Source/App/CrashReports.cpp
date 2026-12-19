#include "Clock.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "CrashReports.h"
#include "Folders.h"
#include "Json.h"

#include "CrashContext.h"

#include <csignal>
#include <cstring>
#include <ctime>
#if ! KF_WINDOWS   // Windows' handler is in CrashReportsWin.cpp (decision 0129)
 #include <execinfo.h>
 #include <fcntl.h>
 #include <unistd.h>
#endif

namespace kal::crash
{
using namespace juce;

#if ! KF_WINDOWS
namespace
{
char reportFolder[2048] {};
char helperReport[2048] {};   // a helper's: the whole path, Kalibre's choice (0192)
char versionText[64] {};
stack_t altStack {};

// Only calls a signal handler may make: write, open, time, backtrace_symbols_fd.
void put (int fd, const char* s) { if (s) { const auto n = std::strlen (s); auto ignored = ::write (fd, s, n); (void) ignored; } }

void putNumber (int fd, long long v)
{
    char buf[32];
    int i = 31;
    buf[i] = 0;
    const bool negative = v < 0;
    unsigned long long u = negative ? (unsigned long long) (-v) : (unsigned long long) v;
    do { buf[--i] = (char) ('0' + u % 10); u /= 10; } while (u > 0 && i > 1);
    if (negative) buf[--i] = '-';
    put (fd, buf + i);
}

const char* describe (int sig)
{
    switch (sig)
    {
        case SIGSEGV: return "a bad memory access (signal 11)";
        case SIGBUS:  return "a bad memory access (signal 10)";
        case SIGABRT: return "an abort: something found it couldn't go on (signal 6)";
        case SIGILL:  return "an illegal instruction (signal 4)";
        case SIGFPE:  return "a bad arithmetic operation (signal 8)";
        case SIGTRAP: return "a trap (signal 5)";
        default:      return "a signal";
    }
}

void handler (int sig, siginfo_t*, void*)
{
    char path[2200];
    const bool helper = helperReport[0] != 0;
    if (helper)
        std::strcpy (path, helperReport);
    else
    {
        std::strcpy (path, reportFolder);
        std::strcat (path, "/Kalibre Crash ");
        char stamp[32];
        long long t = (long long) ::time (nullptr);
        int i = 31;
        stamp[i] = 0;
        do { stamp[--i] = (char) ('0' + t % 10); t /= 10; } while (t > 0 && i > 0);
        std::strcat (path, stamp + i);
        std::strcat (path, ".txt");
    }
    const int fd = ::open (path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
    {
        put (fd, helper ? "Kalibre's helper for a plug-in (" : "Kalibre ");
        put (fd, versionText);
        put (fd, helper ? ") quit unexpectedly: " : " quit unexpectedly: ");
        put (fd, describe (sig));
        put (fd, ".\n");
        if (helper && crashcontext::helperPlugin[0] != 0)
        {
            put (fd, "In the plug-in: ");
            put (fd, crashcontext::helperPlugin);
            put (fd, " (it played apart, in a helper of its own; Kalibre went on).\n");
        }
        else if (const char* plugin = crashcontext::audioPlugin)
        {
            put (fd, "In the plug-in: ");
            put (fd, plugin);
            put (fd, " (it was making sound when it happened).\n");
        }
        put (fd, "Time: ");
        putNumber (fd, (long long) ::time (nullptr));
        put (fd, " seconds since 1970.\n\nWhere, the newest call first:\n");
        void* frames[128];
        const int n = ::backtrace (frames, 128);
        ::backtrace_symbols_fd (frames, n, fd);
        ::close (fd);
    }
    // On as before: the Mac's own report, and the end of the program.
    ::signal (sig, SIG_DFL);
    ::raise (sig);
}
} // namespace

#endif

kf::File folder()
{
    return kf::folders::support().getChildFile ("Crash Reports");
}

#if ! KF_WINDOWS
void install (const kf::File& f, const kf::String& version)
{
    f.createDirectory();
    f.getFullPathName().copyToUTF8 (reportFolder, sizeof (reportFolder) - 1);
    version.copyToUTF8 (versionText, sizeof (versionText) - 1);
    // A stack of its own, so a crash from running out of stack can still be written down.
    static char stack[64 * 1024];
    altStack.ss_sp = stack;
    altStack.ss_size = sizeof (stack);
    altStack.ss_flags = 0;
    ::sigaltstack (&altStack, nullptr);
    struct sigaction sa {};
    sa.sa_sigaction = handler;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset (&sa.sa_mask);
    for (int sig : { SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGFPE, SIGTRAP })
        ::sigaction (sig, &sa, nullptr);
}

void installForHelper (const kf::File& report, const kf::String& version)
{
    report.getParentDirectory().createDirectory();
    report.getFullPathName().copyToUTF8 (helperReport, sizeof (helperReport) - 1);
    install (report.getParentDirectory(), version);
}

#endif

kf::String what (const kf::File& report)
{
    std::vector<kf::String> lines;
    report.readLines (lines);
    if (lines.empty()) return {};
    return lines[0].fromFirstOccurrenceOf ("quit unexpectedly: ", false, false)
                   .upToLastOccurrenceOf (" (signal", false, false).upToLastOccurrenceOf (" (exception", false, false)
                   .trimCharactersAtEnd (".");
}

std::vector<kf::File> since (const kf::File& f, kf::Time t)
{
    std::vector<kf::File> out;
    for (auto& r : f.findChildFiles (kf::File::findFiles, false, "Kalibre Crash *.txt"))
        if (r.getLastModificationTime() > t.toMilliseconds()) out.push_back (r);
    std::sort (out.begin(), out.end(), [] (const kf::File& a, const kf::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    return out;
}

kf::String summary (const kf::File& report)
{
    std::vector<kf::String> lines;
    report.readLines (lines);
    if (lines.empty()) return {};
    kf::String what = lines[0].fromFirstOccurrenceOf ("quit unexpectedly: ", false, false).upToLastOccurrenceOf (" (signal", false, false).upToLastOccurrenceOf (" (exception", false, false);
    if (what.isEmpty()) what = lines[0];
    what = what.trimCharactersAtEnd (".");
    if (lines.size() > 1 && lines[1].startsWith ("In the plug-in: "))
        what << ", in " << lines[1].fromFirstOccurrenceOf ("In the plug-in: ", false, false).upToFirstOccurrenceOf (" (", false, false);
    return what;
}

//==============================================================================
namespace
{
kf::File runningFile (const kf::File& folder) { return folder.getChildFile ("Running.txt"); }

// macOS's names for what went wrong, in Kalibre's words.
kf::String inWords (const kf::String& signal, const kf::String& type)
{
    if (signal == "SIGSEGV" || signal == "SIGBUS" || type == "EXC_BAD_ACCESS") return "a bad memory access";
    if (signal == "SIGABRT") return "an abort: something found it couldn't go on";
    if (signal == "SIGILL" || type == "EXC_BAD_INSTRUCTION") return "an illegal instruction";
    if (signal == "SIGFPE" || type == "EXC_ARITHMETIC") return "a bad arithmetic operation";
    if (signal == "SIGTRAP" || type == "EXC_BREAKPOINT") return "a trap";
    if (signal == "SIGKILL") return "being stopped by macOS";
    return signal.isNotEmpty() ? signal : type.isNotEmpty() ? type : kf::String ("an unknown cause");
}
} // namespace

std::optional<kf::Time> markRunning (const kf::File& folder)
{
    folder.createDirectory();
    const auto f = runningFile (folder);
    std::optional<kf::Time> unexpected;
    if (f.existsAsFile())
        unexpected = kf::Time (f.loadFileAsString().trim().getLargeIntValue());
    f.replaceWithText (kf::String (kf::time::nowMs()));
    return unexpected;
}

void markQuit (const kf::File& folder) { runningFile (folder).deleteFile(); }

kf::File systemReports()
{
   #if KF_MAC
    return kf::File::getSpecialLocation (kf::File::userHomeDirectory).getChildFile ("Library/Logs/DiagnosticReports");
   #else
    return {};
   #endif
}

namespace
{
// The .ips's JSON, read as JUCE's var read it (kf::json): a property not there, or not an
// object's, is what's given instead.
using Json = kf::json::Value;
Json parseJson (const kf::String& text) { return kf::json::parse (text); }
kf::String textOf (const Json& v, const char* name, const kf::String& otherwise = {})
{
    return kf::json::has (v, name) ? kf::json::toText (kf::json::property (v, name)) : otherwise;
}
int wholeOf (const Json& v, const char* name, int otherwise) { return kf::json::has (v, name) ? kf::json::toInt (kf::json::property (v, name)) : otherwise; }
int count (const Json& list) { return list.is_array() ? (int) list.size() : 0; }
const Json& item (const Json& list, int i)
{
    static const Json none;
    return i >= 0 && i < count (list) ? list[(size_t) i] : none;
}
} // namespace

kf::File bringInSystemReport (const kf::File& folder, const kf::File& systemFolder, kf::Time since, const kf::String& version)
{
    if (systemFolder == kf::File() || ! systemFolder.isDirectory()) return {};
    // The newest of Kalibre's since then: "Kalibre-2026-11-26-111219.ips".
    // A plug-in's helper is Kalibre's own program too (0192): its reports have Kalibre
    // for a parent, where Kalibre's own have the system's launcher; they're left out.
    auto isHelpers = [] (const kf::File& f)
    {
        const auto text = f.loadFileAsString();
        const auto body = parseJson (text.fromFirstOccurrenceOf ("\n", false, false));
        const auto parent = textOf (body, "parentProc");
        return parent.isNotEmpty() && parent == textOf (body, "procName");
    };
    kf::File newest;
    for (auto& f : systemFolder.findChildFiles (kf::File::findFiles, false, "Kalibre*.ips"))
        if (f.getLastModificationTime() > since.toMilliseconds() && (newest == kf::File() || f.getLastModificationTime() > newest.getLastModificationTime()) && ! isHelpers (f))
            newest = f;
    if (newest == kf::File()) return {};

    // An .ips is a line of JSON about the report, then the report as JSON.
    const auto text = newest.loadFileAsString();
    const auto header = parseJson (text.upToFirstOccurrenceOf ("\n", false, false));
    const auto body = parseJson (text.fromFirstOccurrenceOf ("\n", false, false));
    const auto ran = textOf (header, "app_version", version);
    kf::String what = "an unknown cause", where;
    if (body.is_object())
    {
        const auto& exception = kf::json::property (body, "exception");
        what = inWords (textOf (exception, "signal"), textOf (exception, "type"));
        // The crashed thread's first calls, each with the program or plug-in it's in.
        const auto& images = kf::json::property (body, "usedImages");
        const int faulting = wholeOf (body, "faultingThread", 0);
        const auto& threads = kf::json::property (body, "threads");
        if (threads.is_array() && faulting >= 0 && faulting < count (threads))
        {
            const auto& frames = kf::json::property (item (threads, faulting), "frames");
            for (int i = 0; frames.is_array() && i < kf::smallest (12, count (frames)); ++i)
            {
                const auto& frame = item (frames, i);
                const int image = wholeOf (frame, "imageIndex", -1);
                const auto in = images.is_array() && image >= 0 && image < count (images) ? textOf (item (images, image), "name") : kf::String();
                where << "  " << i << "  " << textOf (frame, "symbol", "?") << (in.isNotEmpty() ? "  (" + in + ")" : kf::String()) << "\n";
            }
        }
    }
    folder.createDirectory();
    const auto copy = folder.getChildFile (newest.getFileName());
    newest.copyFileTo (copy);
    const auto report = folder.getChildFile ("Kalibre Crash " + kf::String (newest.getLastModificationTime() / 1000) + ".txt");
    report.replaceWithText ("Kalibre " + ran + " quit unexpectedly: " + what + ".\n"
                            "Kalibre's own report wasn't written (a plug-in may have put its own crash handler in Kalibre's place); "
                            "this is macOS's, " + newest.getFileName() + ", beside this file.\n\n"
                            "Where, the newest call first:\n" + where);
    return report;
}

} // namespace kal::crash
