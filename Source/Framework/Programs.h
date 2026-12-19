/*
    kf's other programs - running one and reading what it says
    (kf::ChildProcess), opening a library of code (kf::DynamicLibrary), and a
    file or web page opened in the system's own app for it (kf::openDocument),
    in place of JUCE's ChildProcess, DynamicLibrary and Process::openDocument
    (stage 6, decision 0199, layer 6, piece 5). docs/framework/programs.md
    explains them.

    Made as JUCE's are on each system:
    - ChildProcess: on the Mac and Linux forked, its output (and its errors,
      if asked) into a pipe, what isn't wanted to /dev/null, the program found
      on the PATH (execvp); a command given as one line split as JUCE's
      StringArray::fromTokens splits it (spaces, quotes kept), empty words left
      out. On Windows CreateProcess with the line (a list joined, quoted and
      escaped as JUCE's), no window, its output through a pipe peeked at.
      Killed: SIGKILL, TerminateProcess. The exit code JUCE's: 0 while it runs
      (Windows: 259, STILL_ACTIVE) and once killed on the Mac and Linux. Unlike
      JUCE's, asking whether it's running again after it ended doesn't turn
      its exit code to 0.
    - DynamicLibrary: dlopen (RTLD_LOCAL | RTLD_NOW; an empty name the program
      itself), dlsym, dlclose; LoadLibrary, GetProcAddress, FreeLibrary.
    - openDocument: the Mac's NSWorkspace (a file that's there by its path,
      anything else as a URL), Windows' ShellExecute, Linux's xdg-open (or the
      browsers JUCE tried after it) through /bin/sh, apart from Kalibre
      (setsid).

    Proved against JUCE's in Tests/App/TestOwnNetwork.cpp. No JUCE. Not for
    the audio thread.
*/

#pragma once

#include "Text.h"

#include <cstdint>
#include <memory>
#include <vector>

namespace kf
{

class ChildProcess
{
public:
    enum StreamFlags { wantStdOut = 1, wantStdErr = 2 };

    ChildProcess();
    ~ChildProcess();   // as JUCE's: the program is left running
    ChildProcess (const ChildProcess&) = delete;
    ChildProcess& operator= (const ChildProcess&) = delete;

    bool start (const String& command, int streamFlags = wantStdOut | wantStdErr);
    bool start (const std::vector<String>& arguments, int streamFlags = wantStdOut | wantStdErr);

    bool isRunning() const;
    // Waits for this many bytes or the end of what it says (as JUCE's fread); how many came.
    int readProcessOutput (void* destBuffer, int numBytesToRead);
    String readAllProcessOutput();
    // True once it has ended; a negative time waits for ever.
    bool waitForProcessToFinish (int timeoutMs) const;
    std::uint32_t getExitCode() const;
    bool kill();

    // JUCE's StringArray::fromTokens (command, true): split at spaces, tabs and line ends
    // outside double quotes, the quotes kept, empty words kept.
    static std::vector<String> tokens (const String& command);

private:
    struct Active;
    std::unique_ptr<Active> active;
};

class DynamicLibrary
{
public:
    DynamicLibrary() = default;
    explicit DynamicLibrary (const String& name) { open (name); }
    ~DynamicLibrary() { close(); }
    DynamicLibrary (const DynamicLibrary&) = delete;
    DynamicLibrary& operator= (const DynamicLibrary&) = delete;
    DynamicLibrary (DynamicLibrary&& other) noexcept : handle (other.handle) { other.handle = nullptr; }
    DynamicLibrary& operator= (DynamicLibrary&& other) noexcept
    {
        if (this != &other) { close(); handle = other.handle; other.handle = nullptr; }
        return *this;
    }

    // Closes what was open first. An empty name: the program itself (not on Windows).
    bool open (const String& name);
    void close();
    void* getFunction (const String& functionName) const noexcept;
    void* getNativeHandle() const noexcept { return handle; }

private:
    void* handle = nullptr;
};

// A file in the app the system opens it with, or a web page in the browser; false if the
// system couldn't. Parameters are given to a program (Windows and Linux, as JUCE's).
bool openDocument (const String& fileOrUrl, const String& parameters = {});
// What Linux runs for it (through /bin/sh -c), as JUCE's: the tests.
String linuxOpenCommand (const String& fileOrUrl, const String& parameters);

} // namespace kf
