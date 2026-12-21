// kf::ChildProcess, kf::DynamicLibrary and kf::openDocument, on each system's own calls
// (fork and exec, CreateProcess, dlopen and LoadLibrary, NSWorkspace, ShellExecute,
// xdg-open): docs/framework/programs.md.
#include "Programs.h"

#include "Clock.h"
#include "Files.h"
#include "Streams.h"

#include <chrono>
#include <thread>

#if defined (_WIN32)
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <shellapi.h>
#else
 #include <cerrno>
 #include <csignal>
 #include <dlfcn.h>
 #include <fcntl.h>
 #include <sys/stat.h>
 #include <sys/types.h>
 #include <sys/wait.h>
 #include <unistd.h>
#endif

#if defined (__APPLE__)
 #include <CoreFoundation/CoreFoundation.h>
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace kf
{
namespace
{
#if defined (_WIN32)
std::wstring wide (const String& s)
{
    const auto& u = s.toStdString();
    if (u.empty()) return {};
    const int n = MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), nullptr, 0);
    std::wstring w ((size_t) n, L'\0');
    MultiByteToWideChar (CP_UTF8, 0, u.data(), (int) u.size(), w.data(), n);
    return w;
}
#endif
} // namespace

std::vector<String> ChildProcess::tokens (const String& command)
{
    // A token ends at a space, tab or line break outside double quotes (the quotes kept in it;
    // two breaks make an empty token). On the bytes (the breaks and quotes are ASCII): a broken
    // byte is kept as kf::String keeps it.
    std::vector<String> out;
    const char* s = command.toRawUTF8();
    if (*s == 0) return out;
    std::string current;
    bool quoted = false;
    for (; *s != 0; ++s)
    {
        const char c = *s;
        if (! quoted && (c == ' ' || c == '\n' || c == '\r' || c == '\t'))
        {
            out.push_back (String (std::move (current)));
            current.clear();
            continue;
        }
        if (c == '"') quoted = ! quoted;
        current += c;
    }
    out.push_back (String (std::move (current)));
    return out;
}

//==============================================================================
#if defined (_WIN32)
struct ChildProcess::Active
{
    Active (const String& command, int flags)
    {
        SECURITY_ATTRIBUTES atts {};
        atts.nLength = sizeof (atts);
        atts.bInheritHandle = TRUE;
        if (CreatePipe (&readPipe, &writePipe, &atts, 0) && SetHandleInformation (readPipe, HANDLE_FLAG_INHERIT, 0))
        {
            STARTUPINFOW startup {};
            startup.cb = sizeof (startup);
            startup.hStdOutput = (flags & wantStdOut) != 0 ? writePipe : nullptr;
            startup.hStdError = (flags & wantStdErr) != 0 ? writePipe : nullptr;
            startup.dwFlags = STARTF_USESTDHANDLES;
            auto line = wide (command);
            line.push_back (L'\0');
            ok = CreateProcessW (nullptr, line.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                                 nullptr, nullptr, &startup, &info) != FALSE;
        }
    }
    ~Active()
    {
        if (ok) { CloseHandle (info.hThread); CloseHandle (info.hProcess); }
        if (readPipe != nullptr) CloseHandle (readPipe);
        if (writePipe != nullptr) CloseHandle (writePipe);
    }
    bool isRunning() { return WaitForSingleObject (info.hProcess, 0) != WAIT_OBJECT_0; }
    int read (void* dest, int needed)
    {
        int total = 0;
        while (ok && needed > 0)
        {
            DWORD available = 0;
            if (! PeekNamedPipe (readPipe, nullptr, 0, nullptr, &available, nullptr)) break;
            const int toDo = (int) available < needed ? (int) available : needed;
            if (available == 0)
            {
                if (! isRunning()) break;
                std::this_thread::sleep_for (std::chrono::milliseconds (1));
            }
            else
            {
                DWORD numRead = 0;
                if (! ReadFile (readPipe, dest, (DWORD) toDo, &numRead, nullptr)) break;
                total += (int) numRead;
                dest = static_cast<char*> (dest) + numRead;
                needed -= (int) numRead;
            }
        }
        return total;
    }
    bool kill() { return TerminateProcess (info.hProcess, 0) != FALSE; }
    std::uint32_t exitCode()
    {
        DWORD code = 0;
        GetExitCodeProcess (info.hProcess, &code);
        return (std::uint32_t) code;
    }
    bool ok = false;
    HANDLE readPipe = nullptr, writePipe = nullptr;
    PROCESS_INFORMATION info {};
};

bool ChildProcess::start (const String& command, int flags)
{
    active = std::make_unique<Active> (command, flags);
    if (! active->ok) active.reset();
    return active != nullptr;
}

bool ChildProcess::start (const std::vector<String>& args, int flags)
{
    // An argument with a space or a quote quoted, its quotes escaped, as CommandLineToArgv reads them.
    String escaped;
    for (auto arg : args)
    {
        if (arg.containsAnyOf ("\" ")) arg = arg.replace ("\"", "\\\"").quoted();
        escaped << arg << ' ';
    }
    return start (escaped.trim(), flags);
}

#else
struct ChildProcess::Active
{
    Active (const std::vector<String>& arguments, int flags)
    {
        // Everything the program is given is made before it's forked: after, only what's
        // safe there (nothing allocated).
        const auto exe = arguments[0].unquoted().toStdString();
        std::vector<std::string> argText;
        for (auto& a : arguments)
            if (a.isNotEmpty()) argText.push_back (a.toStdString());   // empty ones left out
        std::vector<char*> argv;
        for (auto& a : argText) argv.push_back (a.data());
        argv.push_back (nullptr);

        int ends[2] = {};
        if (::pipe (ends) != 0) return;
        const pid_t result = ::fork();
        if (result < 0)
        {
            ::close (ends[0]);
            ::close (ends[1]);
        }
        else if (result == 0)
        {
            ::close (ends[0]);
            ::dup2 ((flags & wantStdOut) != 0 ? ends[1] : ::open ("/dev/null", O_WRONLY), STDOUT_FILENO);
            ::dup2 ((flags & wantStdErr) != 0 ? ends[1] : ::open ("/dev/null", O_WRONLY), STDERR_FILENO);
            ::close (ends[1]);
            ::execvp (exe.c_str(), argv.data());
            ::_exit (-1);
        }
        else
        {
            pid = result;
            pipe = ends[0];
            ::close (ends[1]);
        }
    }
    ~Active()
    {
        if (pipe >= 0) ::close (pipe);
    }
    // Ended (and taken away) once: its code kept, never asked for again.
    bool isRunning()
    {
        if (pid == 0) return false;
        if (ended) return false;
        int state = 0;
        const auto r = ::waitpid (pid, &state, WNOHANG);
        if (r == 0) return true;
        if (r < 0) { ended = true; return false; }
        if (WIFEXITED (state)) { exitCode = WEXITSTATUS (state); ended = true; return false; }
        if (WIFSIGNALED (state)) { ended = true; return false; }
        return true;
    }
    // As fread: until this many have come, or the end.
    int read (void* dest, int numBytes)
    {
        if (pid == 0 || pipe < 0) return 0;
        int total = 0;
        while (total < numBytes)
        {
            const auto n = ::read (pipe, static_cast<char*> (dest) + total, (size_t) (numBytes - total));
            if (n > 0) total += (int) n;
            else if (n < 0 && errno == EINTR) continue;
            else break;
        }
        return total;
    }
    bool kill() { return ::kill (pid, SIGKILL) == 0; }
    std::uint32_t getExitCode()
    {
        if (exitCode >= 0) return (std::uint32_t) exitCode;
        isRunning();
        return exitCode >= 0 ? (std::uint32_t) exitCode : 0;
    }
    pid_t pid = 0;
    int pipe = -1, exitCode = -1;
    bool ended = false;
};

bool ChildProcess::start (const String& command, int flags)
{
    return start (tokens (command), flags);
}

bool ChildProcess::start (const std::vector<String>& args, int flags)
{
    if (args.empty()) return false;
    active = std::make_unique<Active> (args, flags);
    if (active->pid == 0) active.reset();
    return active != nullptr;
}
#endif

ChildProcess::ChildProcess() = default;
ChildProcess::~ChildProcess() = default;

bool ChildProcess::isRunning() const { return active != nullptr && active->isRunning(); }
int ChildProcess::readProcessOutput (void* dest, int numBytes) { return active != nullptr && numBytes > 0 ? active->read (dest, numBytes) : 0; }
bool ChildProcess::kill() { return active == nullptr || active->kill(); }

std::uint32_t ChildProcess::getExitCode() const
{
   #if defined (_WIN32)
    return active != nullptr ? active->exitCode() : 0;
   #else
    return active != nullptr ? active->getExitCode() : 0;
   #endif
}

bool ChildProcess::waitForProcessToFinish (int timeoutMs) const
{
    const auto until = time::msCounter() + (std::uint32_t) timeoutMs;
    do
    {
        if (! isRunning()) return true;
        std::this_thread::sleep_for (std::chrono::milliseconds (2));
    }
    while (timeoutMs < 0 || time::msCounter() < until);
    return false;
}

String ChildProcess::readAllProcessOutput()
{
    std::string result;
    for (;;)
    {
        char buffer[512];
        const int n = readProcessOutput (buffer, (int) sizeof (buffer));
        if (n <= 0) break;
        result.append (buffer, (size_t) n);
    }
    return textFromBytes (result);
}

//==============================================================================
bool DynamicLibrary::open (const String& name)
{
    close();
   #if defined (_WIN32)
    handle = (void*) LoadLibraryW (wide (name).c_str());
   #else
    handle = ::dlopen (name.isEmpty() ? nullptr : name.toRawUTF8(), RTLD_LOCAL | RTLD_NOW);
   #endif
    return handle != nullptr;
}

void DynamicLibrary::close()
{
    if (handle == nullptr) return;
   #if defined (_WIN32)
    FreeLibrary ((HMODULE) handle);
   #else
    ::dlclose (handle);
   #endif
    handle = nullptr;
}

void* DynamicLibrary::getFunction (const String& functionName) const noexcept
{
    if (handle == nullptr) return nullptr;
   #if defined (_WIN32)
    return (void*) GetProcAddress ((HMODULE) handle, functionName.toRawUTF8());
   #else
    return ::dlsym (handle, functionName.toRawUTF8());
   #endif
}

//==============================================================================
String linuxOpenCommand (const String& fileName, const String& parameters)
{
    const auto path = fileName.toStdString();
   #if defined (_WIN32)
    const bool isFolder = false, executable = false;
   #else
    struct stat s {};
    const bool there = ::stat (path.c_str(), &s) == 0;
    const bool isFolder = there && S_ISDIR (s.st_mode);
    const bool executable = there && S_ISREG (s.st_mode) && ::access (path.c_str(), X_OK) == 0;
   #endif
    if (fileName.startsWithIgnoreCase ("file:") || isFolder || ! executable)
    {
        const auto quoted = fileName.trim().quoted();
        String command;
        for (auto* opener : { "xdg-open", "/etc/alternatives/x-www-browser", "firefox", "mozilla",
                              "google-chrome", "chromium-browser", "opera", "konqueror" })
            command += (command.isEmpty() ? String() : String (" || ")) + opener + " " + quoted;
        return command;
    }
    return (fileName.replace (" ", "\\ ") + " " + parameters).trim();
}

#if defined (__APPLE__)
namespace
{
id objcClass (const char* name) { return (id) objc_getClass (name); }
template <typename R, typename... A>
R send (id to, const char* selector, A... args)
{
    return ((R (*) (id, SEL, A...)) objc_msgSend) (to, sel_registerName (selector), args...);
}
} // namespace
#endif

bool openDocument (const String& fileName, const String& parameters)
{
   #if defined (_WIN32)
    const auto file = wide (fileName), params = wide (parameters);
    const auto result = ShellExecuteW (nullptr, nullptr, file.c_str(), params.c_str(), nullptr, SW_SHOWDEFAULT);
    return (INT_PTR) result > 32;
   #elif defined (__APPLE__)
    // A file that's there by its path, anything else read as a URL; opened by NSWorkspace.
    // (No parameters are given to an app it starts: Kalibre has none to give.)
    (void) parameters;
    id pool = send<id> (send<id> (objcClass ("NSAutoreleasePool"), "alloc"), "init");
    CFStringRef text = CFStringCreateWithCString (nullptr, fileName.toRawUTF8(), kCFStringEncodingUTF8);
    bool ok = false;
    if (text != nullptr)
    {
        id url = File::createFileWithoutCheckingPath (fileName).exists() ? send<id> (objcClass ("NSURL"), "fileURLWithPath:", (id) text)
                                          : send<id> (objcClass ("NSURL"), "URLWithString:", (id) text);
        id ws = send<id> (objcClass ("NSWorkspace"), "sharedWorkspace");
        if (url != nullptr && ws != nullptr) ok = send<BOOL> (ws, "openURL:", url);
        CFRelease (text);
    }
    send<void> (pool, "drain");
    return ok;
   #else
    const auto command = linuxOpenCommand (fileName, parameters).toStdString();
    const char* const argv[] = { "/bin/sh", "-c", command.c_str(), nullptr };
    const auto child = ::fork();
    if (child == 0)
    {
        ::setsid();
        ::execv (argv[0], (char**) argv);
        ::_exit (0);
    }
    return child >= 0;
   #endif
}

} // namespace kf
