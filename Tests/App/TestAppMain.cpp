// The window's and the engine's tests, on Kalibre's own loop (0199 layer 7, piece 8,
// step e); no audio device is needed. While JUCE is here to ask (its answers recorded,
// KALIBRE_TESTS_ASK_JUCE), JUCE is up and its loop is the loop, as before: the tests'
// JUCE side needs it (on Linux JUCE's loop is its own, not the system's).
#include "References.h"   // KALIBRE_TESTS_ASK_JUCE
#include "Check.h"
#include "Clock.h"
#include "Editors.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)

#if KALIBRE_TESTS_ASK_JUCE
 #include <juce_gui_basics/juce_gui_basics.h>
 #include "MessageLoop.h"
 #include "UiJuce.h"
#endif

#include "App.h"
#include "Files.h"
#include "PluginManager.h"
#include "Folders.h"
#include "PluginApart.h"
#include "AuHost.h"
#include "CrashReports.h"
#include "CrashContext.h"
#include "Uikf.h"

#include <cstring>

void installTestFormats();   // TestPlugins.cpp
void forgetTestPlugins();    // TestPlugins.cpp: the fake plug-ins a test left
#if KF_WINDOWS
void installTestCrashPrinter();   // TestCrashWin.cpp: how and where, if the tests end early (0129)
void testsFinished();
void testStarting (const char*);
#endif

int main (int argc, char** argv)
{
    // Kalibre's own folders (settings, plug-in list, autosaves...) in a scratch folder of
    // this run's, not the computer's real ones (0191). The helpers this program starts
    // inherit it, so they're set first: the scanner's helper is this program again.
    const bool helper = argc > 1 && (std::strcmp (argv[1], kal::PluginManager::workerFlag) == 0
                                     || std::strcmp (argv[1], kal::PluginApart::helperFlag) == 0
                                     || std::strcmp (argv[1], "--kalibre-crash") == 0);
    const auto scratch = kf::File::getSpecialLocation (kf::File::tempDirectory)
                             .getChildFile (kf::String ("kalibre-app-tests-") + kf::String (std::to_string (kf::time::nowMs())));
    if (! helper && kf::folders::movedTo() == kf::File()) kf::folders::useInstead (scratch);
    // The plug-in scanner runs this program again as its helper (decision 0047).
    installTestFormats();
    if (argc > 1 && std::strcmp (argv[1], kal::PluginManager::workerFlag) == 0)
        return kal::PluginManager::runWorker (argc, argv);
    // The plug-ins-apart tests' helpers are this program again (decision 0192).
    if (argc > 1 && std::strcmp (argv[1], kal::PluginApart::helperFlag) == 0)
    {
       #ifdef KALIBRE_TEST_AU
        // The test AU, known in its helpers as in the tests (an installed one is known to every program).
        kf::plugins::Description d;
        kf::String error;
        kal::au::registerFile (kf::File (KALIBRE_TEST_AU), d, error);
       #endif
        return kal::PluginApart::runHelper (argc, argv);
    }
    // The crash reports' test runs this program again to crash it (on Windows, which can't fork: 0129).
    if (argc > 2 && std::strcmp (argv[1], "--kalibre-crash") == 0)
    {
        kal::crash::install (kf::File (kf::String (argv[2])), "test");
        kal::crashcontext::audioPlugin = "Riffer";
        volatile int* nothing = nullptr;
        *nothing = 1;   // a bad memory access
        return 0;
    }
   #if KF_WINDOWS
    installTestCrashPrinter();
   #endif
   #if KALIBRE_TESTS_ASK_JUCE
    juce::ScopedJuceInitialiser_GUI gui;
    kal::useJuceMessageLoop();   // kf's messages and timers (0194, layer 4)
    // JUCE is up in this program: its start kept from taking the Mac's menu bar
    // (Build 890), as the app did while it started JUCE (0199 layer 7, piece 7). Only
    // that: the rest of what JUCE carries is told when a test first carries a view
    // by JUCE (set from the start, Kalibre's own combo box's menu stays open).
    kal::uikf::guardMacMenuBar();
   #else
    // kf's messages and timers on the system's own loop, this thread the message thread,
    // as the app's start sets them (kf::app::run) and the helpers' (0199 layer 7).
    kf::app::useSystemLoop (argc, const_cast<const char**> (argv));
   #endif
    // The Mac's own menus are held open, not put on the screen: an NSMenu holds the
    // program until a person answers it, and no one answers here (0199 layer 2).
    kal::uikf::holdMenusForTests (true);
    // What Kalibre's own windows ask of the program (the clipboard, the gate while a
    // system's panel is open), as the app sets it at its start: JuceLook did it when a
    // test first made one, and the tests' windows are Kalibre's own now (0199 layer 7,
    // piece 8, step c).
    kal::uikf::setUpSystem();
    kal::uikf::holdFilePanelsForTests (true);   // the same for the Mac's own Open and Save panels
    int ran = 0;
    for (const auto& t : check::all())
    {
        if (argc > 1 && std::strstr (t.name, argv[1]) == nullptr) continue;
        check::current() = t.name;
       #if KF_WINDOWS
        testStarting (t.name);   // a watchdog: a test that hangs says where (0129)
       #endif
        // Each test named as it starts, so a crash in CI's log says where it was.
        std::printf ("- %s\n", t.name);
        std::fflush (stdout);
        forgetTestPlugins();
        t.fn();
        ++ran;
    }
   #if KF_WINDOWS
    testsFinished();
   #endif
    kal::editors::Retired::letGoOfAll();   // closed windows still waiting, before JUCE goes
    if (kf::folders::movedTo() == scratch) scratch.deleteRecursively();
    if (check::failures() > 0)
    {
        std::printf ("%d failure(s) in %d tests\n", check::failures(), ran);
        return 1;
    }
    std::printf ("%d tests passed\n", ran);
    return 0;
}
