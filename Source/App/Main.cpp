// Kalibre: the app, its one window, and opening projects from the Finder.

#include "AheadTrack.h"
#include "App.h"
#include "CrashReports.h"
#include "Editors.h"
#include "Uikf.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "OwnTypes.h"
#include "MainView.h"
#include "MainWindow.h"
#include "SwipeWatch.h"
#include "PluginPictures.h"
#include "McpServer.h"
#include "PluginApart.h"
#include "Vst3Host.h"
#include <iostream>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace kal
{
// Kalibre's own application (kf::app, 0199 layer 7, piece 7; JUCE's JUCEApplication before):
// kf's messages and timers on the system's own loop.
class Application : public kf::app::Application
{
public:
    kf::String getApplicationName() override { return "Kalibre"; }
    static kf::String getApplicationVersion() { return KALIBRE_VERSION; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise (const kf::String& commandLine) override
    {
        MainView::askedToQuit = [] { if (auto* app = kf::app::current()) app->systemRequestedQuit(); };
        // A crash leaves a report of where (decision 0073); the last start's is told of below.
        const auto reports = crash::folder();
        // The last run ended without quitting, and wrote no report: a plug-in had put its own
        // crash handler in Kalibre's place. macOS's report is brought in instead (0140).
        const auto lastStart = crash::markRunning (reports);
        if (lastStart && crash::since (reports, *lastStart).empty())
            crash::bringInSystemReport (reports, crash::systemReports(), *lastStart, getApplicationVersion());
        const auto seenMarker = reports.getChildFile ("Shown.txt");
        const auto unread = crash::since (reports, seenMarker.existsAsFile() ? kf::Time (seenMarker.getLastModificationTime()) : kf::Time());
        crash::install (reports, getApplicationVersion());
        uikf::setUpSystem();   // what Kalibre's own windows ask of the app (the clipboard, the modal gate, the menus)
        edit::newTrackColour() = Controller::randomTrackColour;   // a new track has a colour (0212)
        plugins = std::make_unique<PluginManager>();
        // Plug-ins uninstalled since they were scanned leave the list as Kalibre opens (0186).
        const auto uninstalled = plugins->forgetUninstalled();
        AheadTrack::allowUnlessTold();   // tracks nobody is touching played ahead of the block (0204)
        engine = std::make_unique<Engine> (*plugins);
        const auto error = engine->startAudio();
        controller = std::make_unique<Controller> (*engine);
        window = std::make_unique<MainWindow> (*controller);
        window->view().startBattlePass();   // unseen until its secret (0111)
       #if KF_LINUX
        keepXErrorsQuiet();   // an X error is noted, never the end of Kalibre (0139)
       #endif
       #if KF_MAC
        window->useMenuBar();
       #endif
        if (error.isNotEmpty()) controller->say ("The audio device didn't start: " + error + " Choose one under Audio in the browser.", true);
        else if (plugins->known().getNumTypes() == 0)
            controller->say ("Welcome. Kalibre hasn't looked for your plug-ins yet: choose Plug-in Manager from " + kf::String (ui::words().settingsMenu) + " and click Scan for New Plug-ins.");
        else if (! uninstalled.empty())
            controller->say ("Taken off the plug-in list, as they're no longer installed: " + kf::join (uninstalled, ", ") + ".");
        else if (plugins->needingAnotherLook() > 0)
            controller->say ("Kalibre now opens each plug-in as it scans, to learn which send MIDI (Riffer, Scaler) and file them as MIDI effects. "
                             "Choose Plug-in Manager from " + kf::String (ui::words().settingsMenu) + " and click Scan for New Plug-ins: it looks at yours again.");
        else if (! plugins->blocked().empty())
        {
            // Left by the old scanner, which crashed with the plug-in (decision 0047).
            int crashed = 0;
            for (auto& b : plugins->blocked()) crashed += b.detail == "it closed Kalibre while being scanned" ? 1 : 0;
            if (crashed > 0)
                controller->say ("A plug-in closed Kalibre while it was being scanned. It's turned off now, and scans look at each plug-in "
                                 "in a helper, so a crash can't close Kalibre again. " + kf::String (platform::inSettings ("Plug-in Manager")) + " shows it.");
        }
        // Taking a plug-in's picture when it happened (0138): that plug-in is left out from now on.
        const auto photographing = pictures::Taker::closedKalibre();
        const auto during = photographing.isEmpty() ? kf::String()
                          : " It was taking the picture of " + photographing + ", which Take Pictures leaves out from now on.";
        if (! unread.empty())
        {
            controller->say ("Kalibre quit unexpectedly last time (" + crash::summary (unread.front()) + ")." + during + " Help > Show Crash Reports has the report; "
                             "File > Open a Backup has your song from up to 15 minutes before.", true);
            seenMarker.replaceWithText (unread.front().getFileName());
        }
        else if (lastStart)
            controller->say ("Kalibre quit unexpectedly last time, and no report of it was found." + during
                             + " File > Open a Backup has your song from up to 15 minutes before.", true);
        const auto file = kf::File::getCurrentWorkingDirectory().getChildFile (commandLine.unquoted());
        if (commandLine.isNotEmpty() && file.hasFileExtension ("kalibre")) controller->open (file);
    }

    void shutdown() override
    {
        crash::markQuit (crash::folder());   // quit as asked: not a crash (0140)
        // Leaving can't wait on a plug-in or a driver that won't let go: the
        // project was saved or let go before this, so after five seconds the
        // process ends whatever is still unwinding. A Kalibre still running
        // after it was quit is also one the Mac reopens at login.
        std::thread ([] { std::this_thread::sleep_for (std::chrono::seconds (5)); std::_Exit (0); }).detach();
        window.reset();
        editors::Retired::letGoOfAll();   // closed windows still waiting (JUCE's DeletedAtShutdown did it)
        controller.reset();
        engine.reset();
        plugins.reset();
        vst3::endFiles();   // Kontakt 8 crashed as Kalibre ended, never told it was (UAT 22 December)
    }

    void systemRequestedQuit() override
    {
        if (! window) { kf::app::quit(); return; }
        window->view().checkSaved ([] { kf::app::quit(); });
    }

    void anotherInstanceStarted (const kf::String& commandLine) override
    {
        const kf::File f (commandLine.unquoted());
        if (f.hasFileExtension ("kalibre") && window)
            window->view().checkSaved ([this, f] { controller->open (f); });
    }

private:
    std::unique_ptr<PluginManager> plugins;
    std::unique_ptr<Engine> engine;
    std::unique_ptr<Controller> controller;
    std::unique_ptr<MainWindow> window;
};

} // namespace kal

// Kalibre runs itself as the plug-in scanner's helper (decision 0047): that copy
// never starts the app, so it opens no window and asks for no audio device.
// Kalibre's start: the app, or the scanner's helper, or the MCP bridge. Called by
// main, and on Windows by WinMain (MainWin.cpp), with the arguments in UTF-8.
int kalibreMain (int argc, char* argv[])
{
    if (argc > 1 && std::strcmp (argv[1], kal::PluginManager::workerFlag) == 0)
        return kal::PluginManager::runWorker (argc, argv);
    // A plug-in played apart from Kalibre, in this program run again as its helper (decision 0192).
    if (argc > 1 && std::strcmp (argv[1], kal::PluginApart::helperFlag) == 0)
        return kal::PluginApart::runHelper (argc, argv);
    // An AI agent's MCP server on stdin and stdout, passing on to the open Kalibre (decision 0099).
    if (argc > 1 && std::strcmp (argv[1], kal::McpServer::bridgeFlag) == 0)
        return kal::runMcpBridge (std::cin, std::cout);
    return kf::app::run ([] { return std::make_unique<kal::Application>(); }, argc, (const char**) argv);
}

#if ! KF_WINDOWS
int main (int argc, char* argv[]) { return kalibreMain (argc, argv); }
#endif
