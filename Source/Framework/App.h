/*
    kf::app - Kalibre's own application: its start, its message loop on each
    system, quitting, and one Kalibre at a time (decision 0199, layer 7, piece 7),
    in place of JUCE's JUCEApplication and MessageManager.
    docs/framework/app.md explains it in full.

    kf::app::run makes the application, gives kf's messages and timers the
    system's own loop (kf::messages::setLoop), calls initialise, runs the loop
    until quit() and then calls shutdown, as JUCE's JUCEApplicationBase::main
    did, step for step:

    - the Mac: NSApplication and its delegate (Quit from the Dock or the menu
      asks systemRequestedQuit; files opened from the Finder come to
      anotherInstanceStarted), messages through a run-loop source, four at a
      time, as JUCE's MessageQueue;
    - Windows: a hidden window for posted messages and the system's message
      pump, WM_QUIT asking systemRequestedQuit, as JUCE's InternalMessageQueue;
    - Linux: a loop polling what's watched (the messages' own socket pair, and
      any watchFile), as JUCE's InternalRunLoop; Ctrl+C quits.

    One at a time (moreThanOneInstanceAllowed false): a lock file in Kalibre's
    own folder (kf::folders, so a test's copy never meets the musician's); the
    second copy hands its command line to the first and ends, on the Mac by a
    distributed notification, on Windows by WM_COPYDATA to the first's hidden
    window, as JUCE's. On Linux the second copy ends with nothing handed on,
    as JUCE's (its broadcast was never written).

    Not for the plug-in scanner's helper, a plug-in apart's helper or the MCP
    bridge: they never start the app.
*/

#pragma once

#include "Messages.h"
#include "Text.h"

#include <functional>
#include <memory>
#include <vector>

namespace kf::app
{
class Application
{
public:
    virtual ~Application() = default;

    virtual String getApplicationName() = 0;
    virtual bool moreThanOneInstanceAllowed() { return true; }

    // The command line as JUCE gave it: the arguments joined by spaces, each
    // with a space in it in quotes (on Windows, the system's own line after the
    // program's name).
    virtual void initialise (const String& commandLine) = 0;
    virtual void shutdown() = 0;

    // Quit from the system (the Mac's Quit, the Dock's, Windows' WM_QUIT).
    // Calls quit() unless overridden (Kalibre asks to save first).
    virtual void systemRequestedQuit();

    // A file opened from the Finder or File Explorer, or a second copy's
    // command line handed on.
    virtual void anotherInstanceStarted (const String& commandLine);
};

// Runs the application made by make: what the program returns.
int run (std::function<std::unique_ptr<Application>()> make, int argc, const char* argv[]);

// The loop ends after the message running now; posts are refused from now on.
void quit();
bool isQuitting();
Application* current();

// The arguments joined as JUCE's getCommandLineParameters joins them.
String joinedArguments (int argc, const char* argv[]);

// A program with no Application (a helper: the plug-in scanner's, a plug-in
// apart's): kf's messages and timers on the system's own loop from now on, the
// calling thread the message thread; it runs with kf::messages::runDispatchLoopUntil.
// (JUCE's ScopedJuceInitialiser_GUI and the program's own loop, before.)
void useSystemLoop (int argc, const char* argv[]);

// The Mac's Dock icon shown or not (a helper's isn't), as JUCE's
// Process::setDockIconVisible; nothing elsewhere.
void setDockIconVisible (bool);

//==============================================================================
// The system's own loop (each system's App file), for run and the tests.
namespace system
{
    // kf's messages on the system's loop (App.cpp).
    messages::Loop& loop();
    // The calling thread is the message thread from now on.
    void becomeMessageThread();

    // Each system's file:
    // Made ready on the message thread (the Mac's NSApplication, Windows' hidden
    // window, Linux's socket pair).
    void start (int argc, const char* argv[]);
    // The command line initialise is given (joinedArguments; Windows' own line).
    String commandLine (int argc, const char* argv[]);
    // Runs the loop until quit() (the app's whole life).
    void runUntilQuit();
    // Runs it for this long (JUCE's runDispatchLoopUntil), or until quit().
    void runFor (int milliseconds);
    // Made to quit: the loop returns (from the message thread or another).
    void stop();
    // Wakes the loop: something was posted.
    void wake();
    // A file watched on the loop (Linux's; elsewhere false).
    bool watch (int descriptor, std::function<void (int)> ready);
    void unwatch (int descriptor);
}

namespace detail
{
    // What's posted, in order, for every system's loop.
    struct Item
    {
        virtual ~Item() = default;
        virtual void run() = 0;
    };
    // Adds one; true if the queue was empty (the system's loop is told once).
    bool push (std::shared_ptr<Item>);
    // The next, or nullptr; empty() says whether more wait. drained: set true
    // when this left the queue empty and no longer told (Linux reads its byte then).
    std::shared_ptr<Item> pop (bool* drained = nullptr);
    bool empty();
    // Every item waiting, taken at once (Windows' way).
    void takeAll (std::vector<std::shared_ptr<Item>>&);
    // Runs one, as JUCE ran a message (an exception caught and dropped).
    void runItem (Item&);
    // A second copy's command line, on the message thread.
    void handOn (const String& commandLine);
    // The Mac's and Windows' ways to tell the first copy (each system's file).
    void broadcast (const String& message);
    void listenForBroadcasts();
    String broadcastName();
    // The app shut down, once (after the loop, or as the Mac ends it by force).
    int finish();

    // The tests': an app and its name without running it, the one-at-a-time
    // lock taken (false: another program holds it) and let go, and quit undone.
    void forTests (Application*, const String& name);
    bool lockForTests();
    void releaseForTests();
    void unquitForTests();
}

namespace system
{
    void unstop();   // each system's: the loop runs again after stop() (the tests')
}
} // namespace kf::app
