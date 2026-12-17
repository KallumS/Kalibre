// Plug-ins' pictures in the browser, and its headings folded away (decision 0138).
#include "Check.h"
#include "MadeDevice.h"

#include "Browser.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "KontaktLoad.h"
#include "MainComponent.h"
#include "PatchMaps.h"
#include "PluginApart.h"
#include "PluginWindow.h"
#include "PatchSources.h"
#include "PluginManagerView.h"
#include "PluginPictures.h"
#include "ProjectFile.h"
#include "Theme.h"

using namespace juce;
using namespace kal;

extern juce::uint32 painterWindowGone, painterGone;   // TestPlugins.cpp
extern int painterWindowGoneIn, painterGoneIn, messageNumber;

namespace
{
File pictureFolder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Pictures");
    f.deleteRecursively();
    f.createDirectory();
    pictures::setFolder (f);
    return f;
}

kf::plugins::Description fake (const String& name, const String& format = "Fake", bool instrument = true)
{
    kf::plugins::Description d;
    d.name = name;
    d.manufacturerName = "Tests";
    d.pluginFormatName = format;
    d.fileOrIdentifier = "fake:ok:" + name;
    d.uniqueId = d.deprecatedUid = name.hashCode();
    d.isInstrument = instrument;
    d.category = instrument ? "Instrument" : "Effect";
    d.numInputChannels = instrument ? 0 : 2;
    d.numOutputChannels = 2;
    return d;
}

// A plug-in list of the test's own, never Kalibre's saved one.
File listFolder (const String& name)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

Image twoColours (int w, int h)
{
    Image img (Image::RGB, w, h, true);
    Graphics g (img);
    g.fillAll (Colours::darkblue);
    g.setColour (Colours::orange);
    g.fillRect (w / 4, h / 4, w / 2, h / 2);
    return img;
}

void runFor (int ms, std::function<bool()> until = {})
{
    const auto end = Time::getMillisecondCounter() + (uint32) ms;
    while (Time::getMillisecondCounter() < end && ! (until && until()))
    {
        // Each turn of the loop a message of its own, numbered, so a test can tell whether two things happened in one.
        MessageManager::callAsync ([] { ++messageNumber; });
        MessageManager::getInstance()->runDispatchLoopUntil (20);
    }
}

// Near enough: a picture read back from the screen may be a shade off.
bool near (Colour a, Colour b)
{
    return std::abs (a.getRed() - b.getRed()) + std::abs (a.getGreen() - b.getGreen()) + std::abs (a.getBlue() - b.getBlue()) < 24;
}

Browser* browserOf (MainComponent& w)
{
    return &w->browserPanel();
}
} // namespace

TEST ("pictures: kept by maker and name, one for every format of a plug-in, read back smaller for the browser (0138)")
{
    const auto folder = pictureFolder();
    const auto vst3 = fake ("Serum", "VST3"), clap = fake ("Serum", "CLAP");
    CHECK_EQ (pictures::fileFor (vst3).getFileName(), String ("Tests - Serum.png"));
    CHECK (pictures::fileFor (vst3) == pictures::fileFor (clap));
    CHECK (pictures::fileFor ("A/B: C?", "Maker").getParentDirectory() == folder);   // no folder made of a slash
    CHECK (! pictures::has (vst3));
    CHECK (pictures::of (vst3).isNull());

    CHECK (pictures::keep (twoColours (2400, 1200), vst3));
    CHECK (pictures::has (clap));
    // Kept only as big as the browser shows it (0143): 600 by 280 at most, its shape kept.
    const auto written = ImageFileFormat::loadFrom (toJuce (pictures::fileFor (vst3)));
    CHECK_EQ (written.getWidth(), 560);
    CHECK_EQ (written.getHeight(), 280);
    CHECK (pictures::fileFor (vst3).getSize() < 100 * 1024);
    // One taken big before then is written again at that size when it's first shown.
    {
        const auto big = fake ("Old Big");
        FileOutputStream out (toJuce (pictures::fileFor (big)));
        PNGImageFormat().writeImageToStream (twoColours (1600, 1000), out);
    }
    CHECK (pictures::of (fake ("Old Big")).getHeight() == 280);
    CHECK_EQ (ImageFileFormat::loadFrom (toJuce (pictures::fileFor (fake ("Old Big")))).getWidth(), 448);
    const auto shown = pictures::of (clap);
    CHECK (shown.isValid() && shown.getWidth() <= 600 && shown.getHeight() <= 280);
    CHECK (std::abs (shown.getWidth() - shown.getHeight() * 2) <= 2);

    CHECK (pictures::looksBlank (Image (Image::RGB, 50, 50, true)));
    CHECK (! pictures::looksBlank (twoColours (50, 50)));
    pictures::setFolder ({});
}

TEST ("pictures: Take Pictures opens each plug-in in a window, photographs it, closes it; one with no window is passed over (0138)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    pictureFolder();
    {
        PluginManager plugins (listFolder ("PictureList"));
        const auto painter = fake ("Painter"), riffer = fake ("Riffer"), broken = fake ("Broken");
        for (auto& d : { painter, riffer, broken }) plugins.known().addType (d);
        pictures::Taker::settleMs = 400;
        pictures::Taker taker (plugins, 48000.0);
        bool finished = false;
        pictures::Taker::Summary result;
        std::vector<String> seen;
        taker.start ({ painter, riffer, broken },
                     [&] (int done, int total, const kf::String& name) { CHECK_EQ (total, 3); seen.push_back (String (done) + " " + toJuce (name)); },
                     [&] (const pictures::Taker::Summary& s) { result = s; finished = true; });
        CHECK (taker.busy());
        // Each plug-in's window in a window of Kalibre's own (0197 layer 7): in front, no close button.
        int windows = 0, own = 0, inFront = 0, closable = 0;
        const PluginWindow* last = nullptr;
        runFor (15000, [&]
        {
            if (auto* w = taker.window(); w != nullptr && w != last && w->getContentComponent() != nullptr)
            {
                last = w;
                ++windows;
                if (w->ownWindow() != nullptr || SettingsWindow::juceWindows()) ++own;
                if (w->kind().inFront) ++inFront;
                if (w->kind().closable) ++closable;
            }
            return finished;
        });
        CHECK_EQ (windows, 1);   // Painter's (Riffer has none, Broken doesn't open)
        CHECK_EQ (own, windows);
        CHECK_EQ (inFront, windows);
        CHECK_EQ (closable, 0);
        CHECK (finished);
        CHECK_EQ ((int) seen.size(), 3);
        CHECK_EQ (result.taken, 1);
        CHECK_EQ (result.noWindow, 1);    // Riffer has none
        CHECK_EQ (result.failed, 1);      // Broken doesn't open
        CHECK (! taker.busy());
        // The picture is the plug-in's window as it drew itself: blue, a light square in the middle.
        CHECK (pictures::has (painter));
        const auto img = ImageFileFormat::loadFrom (toJuce (pictures::fileFor (painter)));
        CHECK (img.isValid());
        if (img.isValid())
        {
            CHECK (std::abs (img.getWidth() * 200 - img.getHeight() * 320) <= 400);   // its shape
            CHECK (near (img.getPixelAt (4, 4), Colour (0xff2a7fd4)));
            CHECK (near (img.getPixelAt (img.getWidth() / 2, img.getHeight() / 2), Colour (0xfff0e0a0)));
        }
        CHECK (! pictures::fileFor (riffer).existsAsFile());
        // The plug-in is let go of well after its window, never in the same message: on the Mac
        // the window's last pieces are let go of after the message, and crashed when the
        // plug-in had gone with them (the musician's Mac, 26 November).
        if (PluginApart::rule() && PluginApart::rule() (PluginManager::refFor (painter)))
        {
            // Apart (0192), the plug-in and its window are in its helper, which ends whole
            // (_Exit) once Kalibre lets go of the stand-in: neither is deleted at all, so
            // neither can go with the other.
            runFor (2000);
            CHECK_EQ (painterGone, (juce::uint32) 0);
        }
        else
        {
            runFor (3000, [&] { return painterGone != 0; });
            CHECK (painterWindowGone != 0 && painterGone != 0);
            CHECK (painterGoneIn > painterWindowGoneIn);
            CHECK ((juce::int32) (painterGone - painterWindowGone) >= 1500);
        }
        // Nothing left noted as having closed Kalibre.
        CHECK (pictures::Taker::skipped().empty());

        // One being photographed when Kalibre closed is left out from then on.
        pictures::folder().getChildFile ("Taking.txt").replaceWithText (toJuce (painter.createIdentifierString()));
        CHECK (kf::contains (pictures::Taker::skipped(), painter.createIdentifierString()));
        finished = false;
        taker.start ({ painter }, {}, [&] (const pictures::Taker::Summary& s) { result = s; finished = true; });
        runFor (5000, [&] { return finished; });
        CHECK_EQ (result.skipped, 1);
        CHECK_EQ (result.taken, 0);
        pictures::Taker::settleMs = 1500;
    }
    pictures::setFolder ({});
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("pictures: the camera button on a plug-in's panel photographs its window and puts it back in the rack (0138)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    pictureFolder();
    {
        PluginManager plugins (listFolder ("PictureList"));
        Engine engine (plugins);
        Controller c (engine);
        const auto painter = fake ("Painter");
        plugins.known().addType (painter);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
        c.focusTrack = t;
        c.refresh();
        c.addPlugin (t, painter);
        const auto* track = c.project.track (t);
        CHECK (track != nullptr && track->devices.size() == 1);
        if (track != nullptr && track->devices.size() == 1)
        {
            const Id dev = track->devices.front().id;
            CHECK (engine.deviceInstance (dev) != nullptr);
            uikf::Carried<DeviceRack> rack (c);
            rack.setSize (1200, 320);
            rack->rebuild();
            pictures::Taker::settleMs = 400;
            int told = -1;
            rack->onPhotographed = [&] (bool ok) { told = ok ? 1 : 0; };
            rack->photograph (dev);
            CHECK (rack->isFloating (dev));    // shown at its own size meanwhile
            runFor (8000, [&] { return told >= 0; });
            CHECK_EQ (told, 1);
            CHECK (! rack->isFloating (dev));  // and back in the rack
            CHECK (pictures::has (painter));
            pictures::Taker::settleMs = 1500;
        }
    }
    pictures::setFolder ({});
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("browser: a heading folds its plug-ins away and back; while searching, everything found shows; a picture sits under its plug-in (0138)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    pictureFolder();
    {
        PluginManager plugins (listFolder ("PictureList"));
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        plugins.known().addType (fake ("Alpha Synth"));
        plugins.known().addType (fake ("Zeta Verb", "Fake", false));
        MainComponent w (c);
        w.setSize (1440, 900);
        w->showBrowser (Browser::Tab::Plugins);
        auto* browser = browserOf (w);
        CHECK (browser != nullptr);
        if (! browser) return;
        browser->setShutHeadings ({ false, false, false });
        browser->showPictures (true);
        auto& list = browser->pluginList();
        auto* model = list.getListBoxModel();
        auto rows = [&]
        {
            StringArray r;
            for (int i = 0; i < model->getNumRows(); ++i) r.add (String::fromUTF8 (model->getNameForRow (i).toRawUTF8()));
            return r;
        };
        CHECK_EQ (rows().joinIntoString ("|"), String ("Instruments|Alpha Synth|Audio Effects|Zeta Verb"));

        // Click Instruments: folded away, the heading stays with its count.
        model->listBoxItemClicked (0, uikf::toKf (MouseEvent (Desktop::getInstance().getMainMouseSource(), {}, ModifierKeys (ModifierKeys::leftButtonModifier),
                                                   MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, &list.onScreen(), &list.onScreen(),
                                                   Time::getCurrentTime(), {}, Time::getCurrentTime(), 1, false)));
        CHECK_EQ (rows().joinIntoString ("|"), String ("Instruments, folded|Audio Effects|Zeta Verb"));
        CHECK (browser->shutHeadings()[1]);
        // Searching shows what's found, folded or not.
        for (auto* ch : browser->children())
            if (auto* ed = dynamic_cast<kf::ui::TextBox*> (ch)) { ed->setText ("alpha", true); }
        runFor (200);
        CHECK_EQ (rows().joinIntoString ("|"), String ("Instruments|Alpha Synth"));
        for (auto* ch : browser->children())
            if (auto* ed = dynamic_cast<kf::ui::TextBox*> (ch)) { ed->setText ({}, true); }
        runFor (200);
        browser->toggleHeading (1);
        CHECK_EQ (rows().joinIntoString ("|"), String ("Instruments|Alpha Synth|Audio Effects|Zeta Verb"));

        // A picture kept: shown at once, under its plug-in's name, four rows tall.
        CHECK (pictures::keep (twoColours (600, 400), fake ("Alpha Synth")));
        runFor (200);
        CHECK_EQ (rows().joinIntoString ("|"),
                  String ("Instruments|Alpha Synth|Picture of Alpha Synth|Picture of Alpha Synth|Picture of Alpha Synth|Picture of Alpha Synth|Audio Effects|Zeta Verb"));
        // Choosing the picture chooses the plug-in, and dragging it drags the plug-in.
        list.selectRow (3);
        CHECK (list.isRowSelected (1));
        SparseSet<int> picture;
        picture.addRange ({ 2, 3 });
        CHECK (model->getDragSourceDescription (picture).toString().startsWith ("plugin:"));
        // Pictures off (the Pictures button): names only, and back.
        browser->showPictures (false);
        CHECK_EQ (rows().joinIntoString ("|"), String ("Instruments|Alpha Synth|Audio Effects|Zeta Verb"));
        browser->showPictures (true);
        CHECK (rows().contains ("Picture of Alpha Synth"));
        // Drawn: the picture's colours where it is.
        auto shot = w.createComponentSnapshot (w.getLocalBounds());
        CHECK (shot.isValid());

        // Held in memory only while it's shown (0144): the heading folded lets go of it,
        // and drawing the folded list doesn't read it again; opened, it's read as it's drawn.
        CHECK_EQ (pictures::held(), (size_t) 1);
        browser->toggleHeading (1);
        CHECK_EQ (pictures::held(), (size_t) 0);
        w.createComponentSnapshot (w.getLocalBounds());
        CHECK_EQ (pictures::held(), (size_t) 0);
        browser->toggleHeading (1);
        w.createComponentSnapshot (w.getLocalBounds());
        CHECK_EQ (pictures::held(), (size_t) 1);
        // Another tab, or the browser shut: none held.
        browser->showTab (Browser::Tab::Files);
        CHECK_EQ (pictures::held(), (size_t) 0);
        browser->showTab (Browser::Tab::Plugins);
        w.createComponentSnapshot (w.getLocalBounds());
        CHECK_EQ (pictures::held(), (size_t) 1);
        browser->setVisible (false);
        CHECK_EQ (pictures::held(), (size_t) 0);
        browser->setVisible (true);
        browser->setShutHeadings ({ false, false, false });
        browser->showPictures (true);
    }
    pictures::setFolder ({});
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

#include "CrashReports.h"

TEST ("crash reports: a run that ended without quitting and wrote no report brings in macOS's own; quitting leaves nothing to find (0140)")
{
    const auto base = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("SystemReports");
    base.deleteRecursively();
    const auto reports = base.getChildFile ("Crash Reports"), system = base.getChildFile ("DiagnosticReports");
    system.createDirectory();

    // A first start finds nothing; a quit clears the mark, so the next start finds nothing either.
    CHECK (! crash::markRunning (reports).has_value());
    crash::markQuit (reports);
    CHECK (! crash::markRunning (reports).has_value());
    // Then it ends without quitting: the next start knows, and since when.
    const auto started = crash::markRunning (reports);
    CHECK (started.has_value());

    // macOS's report of it, as the musician's Mac wrote it (an .ips: a line about it, then the report).
    Thread::sleep (1100);   // newer than the start, by the file's clock
    system.getChildFile ("Kalibre-2026-11-26-111219.ips").replaceWithText (
        "{\"app_name\":\"Kalibre\",\"app_version\":\"1.3.0\",\"name\":\"Kalibre\"}\n"
        "{\"procName\":\"Kalibre\",\"exception\":{\"type\":\"EXC_BAD_ACCESS\",\"signal\":\"SIGSEGV\",\"subtype\":\"KERN_INVALID_ADDRESS at 0x0\"},"
        "\"faultingThread\":0,\"threads\":[{\"triggered\":true,\"frames\":[{\"imageIndex\":0,\"symbol\":\"objc_msgSend\"},"
        "{\"imageIndex\":1,\"symbol\":\"objc_autoreleasePoolPop\"},{\"imageIndex\":2,\"symbol\":\"juce::MessageQueue::runLoopCallback()\"}]}],"
        "\"usedImages\":[{\"name\":\"libobjcMsgSend.dylib\"},{\"name\":\"libobjc.A.dylib\"},{\"name\":\"Kalibre\"}]}\n");
    // One older than the start isn't this crash.
    auto old = system.getChildFile ("Kalibre-2026-11-20-090000.ips");
    old.replaceWithText ("{}\n{}");
    old.setLastModificationTime (Time::getCurrentTime() - RelativeTime::days (6));

    const auto report = crash::bringInSystemReport (reports, system, *started - RelativeTime::seconds (1), "1.3.1");
    CHECK (report.existsAsFile());
    CHECK (reports.getChildFile ("Kalibre-2026-11-26-111219.ips").existsAsFile());   // macOS's, beside it
    CHECK (! reports.getChildFile ("Kalibre-2026-11-20-090000.ips").existsAsFile());
    // Told on the next start as any crash is: in Kalibre's words, the version that crashed.
    const auto told = crash::since (reports, Time());
    CHECK (std::find (told.begin(), told.end(), kf::File (report)) != told.end());
    CHECK_EQ (crash::summary (report), String ("a bad memory access"));
    const auto text = report.loadFileAsString();
    CHECK (text.startsWith ("Kalibre 1.3.0 quit unexpectedly"));
    CHECK (text.contains ("objc_autoreleasePoolPop  (libobjc.A.dylib)"));
    // Nothing since: nothing brought in.
    CHECK (crash::bringInSystemReport (reports, system, Time::getCurrentTime() + RelativeTime::minutes (1), "1.3.1") == File());
    base.deleteRecursively();
}

TEST ("crash reports: macOS's report of a plug-in's helper crashing isn't taken for Kalibre's own (0192)")
{
    const auto base = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("HelperReports");
    base.deleteRecursively();
    const auto reports = base.getChildFile ("Crash Reports"), system = base.getChildFile ("DiagnosticReports");
    system.createDirectory();
    const auto since = Time::getCurrentTime() - RelativeTime::seconds (2);
    auto ips = [&] (const String& name, const String& parent, const String& symbol, RelativeTime ago)
    {
        auto f = system.getChildFile (name);
        f.replaceWithText ("{\"app_name\":\"Kalibre\",\"app_version\":\"Build 500\",\"name\":\"Kalibre\"}\n"
                           "{\"procName\":\"Kalibre\",\"parentProc\":\"" + parent + "\",\"exception\":{\"type\":\"EXC_BAD_ACCESS\",\"signal\":\"SIGSEGV\"},"
                           "\"faultingThread\":0,\"threads\":[{\"frames\":[{\"imageIndex\":0,\"symbol\":\"" + symbol + "\"}]}],"
                           "\"usedImages\":[{\"name\":\"Kalibre\"}]}\n");
        f.setLastModificationTime (Time::getCurrentTime() - ago);
    };
    // Kalibre itself, started by the system; then, newer, a helper it started (a plug-in that crashed apart).
    ips ("Kalibre-2026-12-11-100000.ips", "launchd", "kalibreItself", RelativeTime::seconds (1));
    ips ("Kalibre-2026-12-11-100001.ips", "Kalibre", "thePluginsCrash", RelativeTime());
    const auto report = crash::bringInSystemReport (reports, system, since, "Build 500");
    CHECK (report.existsAsFile());
    CHECK (report.loadFileAsString().contains ("kalibreItself"));
    CHECK (! reports.getChildFile ("Kalibre-2026-12-11-100001.ips").existsAsFile());
    // Only a helper's: nothing brought in (its own report is Kalibre's "Plug-in Crash", told when it happened).
    reports.deleteRecursively();
    system.getChildFile ("Kalibre-2026-12-11-100000.ips").deleteFile();
    CHECK (crash::bringInSystemReport (reports, system, since, "Build 500") == File());
    base.deleteRecursively();
}

TEST ("pictures: the plug-in being photographed when Kalibre closed is named once, as Kalibre starts (0140)")
{
    pictureFolder();
    pictures::folder().getChildFile ("Taking.txt").replaceWithText ("VST3-Active Equalizer-1-2\nActive Equalizer\n");
    CHECK_EQ (pictures::Taker::closedKalibre(), String ("Active Equalizer"));
    CHECK (pictures::Taker::closedKalibre().isEmpty());   // once
    CHECK (kf::contains (pictures::Taker::skipped(), "VST3-Active Equalizer-1-2"));
    pictures::setFolder ({});
}

TEST ("devices: Window Off lets go of a plug-in's window, which stays gone, saved with the song, until it's turned on; it's off by default; one undo step (0142)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins (listFolder ("WindowOffList"));
        Engine engine (plugins);
        Controller c (engine);
        const auto painter = fake ("Painter");
        plugins.known().addType (painter);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
        c.focusTrack = t;
        c.refresh();
        c.addPlugin (t, painter);
        const Id dev = c.project.track (t)->devices.front().id;
        CHECK (! c.project.device (dev)->windowOff);   // off by default: the window shows
        // Off the screen here: on the Mac the rack would wait for a window to open the plug-in's (0110).
        const bool needed = DeviceRack::pluginsNeedAWindow;
        DeviceRack::pluginsNeedAWindow = false;
        uikf::Carried<DeviceRack> rack (c);
        rack.setSize (1200, 320);
        rack->rebuild();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (rack->editorOf (dev) != nullptr);
        const auto steps = c.history.size();
        c.apply ("Plug-in Window Off", [dev] (Project& p) { p.device (dev)->windowOff = true; });
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (rack->editorOf (dev) == nullptr);
        CHECK (engine.deviceInstance (dev) != nullptr);              // still loaded, still playing
        CHECK_EQ (c.history.size(), steps + 1);
        // Kept in the song.
        auto back = file::load (file::save (c.project));
        CHECK (back.has_value() && back->device (dev)->windowOff);
        rack->rebuild();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (rack->editorOf (dev) == nullptr);
        c.undo();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (rack->editorOf (dev) != nullptr);
        DeviceRack::pluginsNeedAWindow = needed;
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("devices: a plug-in's window scrolled out of the rack's view isn't shown, so it isn't drawn; scrolled back, it is (0142)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins (listFolder ("OutOfViewList"));
        Engine engine (plugins);
        Controller c (engine);
        const auto painter = fake ("Painter");
        plugins.known().addType (painter);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
        c.focusTrack = t;
        c.refresh();
        for (int i = 0; i < 5; ++i) c.addPlugin (t, painter);
        std::vector<Id> devs;
        for (auto& d : c.project.track (t)->devices) devs.push_back (d.id);
        CHECK_EQ (devs.size(), (size_t) 5);
        // In a window on the screen, only wide enough for two or so of them.
        DocumentWindow win ("Rack", Colours::black, 0);
        auto* rack = new uikf::Carried<DeviceRack> (c);
        rack->setSize (800, 300);
        win.setContentOwned (rack, true);
        win.setVisible (true);
        rack->get().rebuild();
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        theme::Viewport* view = nullptr;   // Kalibre's own (0197 layer 4)
        for (auto* ch : rack->getChildren()) if (auto* v = uikf::viewIn<theme::Viewport> (ch)) view = v;
        CHECK (view != nullptr);
        // Can it be drawn: on the Mac, its own view with nothing above it hidden.
        auto shown = [&] (Id d) { return rack->get().onScreen (d); };
        CHECK (rack->get().editorOf (devs.back()) != nullptr);   // made, but not shown
        CHECK (shown (devs.front()));
        CHECK (! shown (devs.back()));
        if (view != nullptr)
        {
            // Scrolled to the far end: the last shown, the first not.
            view->setViewPosition (view->getViewedComponent()->getWidth(), 0);
            MessageManager::getInstance()->runDispatchLoopUntil (100);
            CHECK (shown (devs.back()));
            CHECK (! shown (devs.front()));
            view->setViewPosition (0, 0);
            MessageManager::getInstance()->runDispatchLoopUntil (100);
            CHECK (shown (devs.front()));
            CHECK (! shown (devs.back()));
        }
        // The rack itself hidden (another tab in the lower zone): none shown.
        rack->setVisible (false);
        MessageManager::getInstance()->runDispatchLoopUntil (400);   // within a moment, on every system
        for (auto d : devs) CHECK (! shown (d));
        win.setVisible (false);
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("browser: plug-ins by developer, a star for favourites, only those, A to Z or Z to A, kept for next time (0185)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    pictureFolder();
    const auto folder = listFolder ("OrderList");
    auto rowsOf = [] (Browser& b)
    {
        auto* model = b.pluginList().getListBoxModel();
        StringArray r;
        for (int i = 0; i < model->getNumRows(); ++i) r.add (String::fromUTF8 (model->getNameForRow (i).toRawUTF8()));
        return r.joinIntoString ("|");
    };
    auto click = [] (theme::ListBox& list, int row, int x, bool right = false)   // Kalibre's own list (0197 layer 4)
    {
        auto* comp = &list.onScreen();
        list.getListBoxModel()->listBoxItemClicked (row, uikf::toKf (MouseEvent (Desktop::getInstance().getMainMouseSource(), { (float) x, 5.0f },
                                                                     ModifierKeys (right ? ModifierKeys::rightButtonModifier : ModifierKeys::leftButtonModifier),
                                                                     MouseInputSource::defaultPressure, 0.0f, 0.0f, 0.0f, 0.0f, comp, comp,
                                                                     Time::getCurrentTime(), { (float) x, 5.0f }, Time::getCurrentTime(), 1, false)));
    };
    {
        PluginManager plugins (folder);
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        auto a = fake ("Alpha Synth"), z = fake ("Zeta Verb", "Fake", false), m = fake ("Mid Synth");
        a.manufacturerName = "Zed Audio";
        m.manufacturerName = "Acme";
        z.manufacturerName = "Acme";
        for (auto& d : { a, z, m }) plugins.known().addType (d);
        MainComponent w (c);
        w.setSize (1440, 900);
        w->showBrowser (Browser::Tab::Plugins);
        auto* browser = browserOf (w);
        CHECK (browser != nullptr);
        if (! browser) return;
        browser->setShutHeadings ({ false, false, false });
        browser->showPictures (false);
        CHECK (browser->byTypeButton().isVisible());
        CHECK (browser->byTypeButton().getToggleState());
        CHECK_EQ (rowsOf (*browser), String ("Instruments|Alpha Synth|Mid Synth|Audio Effects|Zeta Verb"));

        // By developer: a heading for each maker, A to Z; under each, what it is.
        browser->byDeveloperButton().triggerClick();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (browser->byDeveloperButton().getToggleState());
        CHECK_EQ (rowsOf (*browser), String ("Acme|Mid Synth|Zeta Verb|Zed Audio|Alpha Synth"));
        // Z to A: the makers too.
        browser->pluginOrder().order = browse::Order::ZToA;
        browser->orderChanged();
        CHECK_EQ (rowsOf (*browser), String ("Zed Audio|Alpha Synth|Acme|Zeta Verb|Mid Synth"));
        browser->pluginOrder().order = browse::Order::AToZ;
        browser->orderChanged();
        // A maker's heading folds its plug-ins away.
        click (browser->pluginList(), 0, 40);
        CHECK_EQ (rowsOf (*browser), String ("Acme, folded|Zed Audio|Alpha Synth"));
        click (browser->pluginList(), 0, 40);

        // A click on Mid Synth's star keeps it; a click elsewhere on the row doesn't.
        click (browser->pluginList(), 1, theme::px (10));
        CHECK_EQ (rowsOf (*browser), String ("Acme|Mid Synth, favourite|Zeta Verb|Zed Audio|Alpha Synth"));
        click (browser->pluginList(), 2, 200);
        CHECK (! rowsOf (*browser).contains ("Zeta Verb, favourite"));
        // ★ Only: just the favourites.
        browser->favouritesOnlyButton().triggerClick();
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK_EQ (rowsOf (*browser), String ("Acme|Mid Synth, favourite"));
        // The order menu: A to Z, Z to A, Shuffle; As Listed only for patches.
        auto menu = uikf::toJuce (browser->orderMenu());
        StringArray items;
        for (PopupMenu::MenuItemIterator it (menu); it.next();) if (it.getItem().text.isNotEmpty()) items.add (it.getItem().text);
        CHECK_EQ (items.joinIntoString ("|"), String ("A to Z|Z to A|Shuffle"));
        browser->showTab (Browser::Tab::Patches);
        CHECK_EQ (browser->byTypeButton().getButtonText(), String ("By Player"));
        CHECK (browser->byTypeButton().getToggleState());   // the Patches tab's own
        CHECK (! browser->favouritesOnlyButton().getToggleState());
        menu = uikf::toJuce (browser->orderMenu());
        CHECK (PopupMenu::MenuItemIterator (menu).next());
        browser->showTab (Browser::Tab::Plugins);
    }
    // Next time: as it was left.
    {
        PluginManager plugins (folder);
        CHECK (folder.getChildFile ("Browser.json").existsAsFile());
        Engine engine (plugins);
        Controller c (engine);
        c.project = Project();
        auto m = fake ("Mid Synth");
        m.manufacturerName = "Acme";
        plugins.known().addType (m);
        MainComponent w (c);
        w.setSize (1440, 900);
        w->showBrowser (Browser::Tab::Plugins);
        auto* browser = browserOf (w);
        CHECK (browser != nullptr);
        if (browser)
        {
            CHECK (browser->pluginOrder().grouping == browse::Grouping::ByDeveloper);
            CHECK (browser->pluginOrder().favouritesOnly);
            CHECK (browser->favouritesOnlyButton().getToggleState());
            CHECK_EQ (rowsOf (*browser), String ("Acme|Mid Synth, favourite"));
        }
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("browser: the patches found are kept, and shown at once next time with nothing read, as the plug-ins are (0187)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    pictureFolder();
    const auto folder = listFolder ("KeptPatches");
    patchmaps::Kept kept;
    kept.patches = {
        { patches::Player::Sine, "Violins I", "Berlin Symphonic Strings", "", "", "744", "Orchestral Tools" },
        { patches::Player::Engine, "Anvil", "Dark Era 2", "Percussion", "/Volumes/Kalibre Test Drive/Dark Era 2 Library/instruments/Anvil.epi", "", "Best Service" },
    };
    kept.said = { "SINE Player: 1 instruments.", "Engine Player: 1 instruments in 1 library." };
    folder.getChildFile ("Patches.json").replaceWithText (String::fromUTF8 (patchmaps::saveKept (kept).c_str()));

    PluginManager plugins (folder);
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    CHECK (patchsources::keptFile (c) == folder.getChildFile ("Patches.json"));
    MainComponent w (c);
    w.setSize (1440, 900);
    w->showBrowser (Browser::Tab::Patches);
    auto* browser = browserOf (w);
    CHECK (browser != nullptr);
    if (! browser) return;
    // At once: no waiting for the players' lists or the drives (none here has the Engine patch).
    auto* model = browser->patchList().getListBoxModel();
    StringArray rows;
    for (int i = 0; i < model->getNumRows(); ++i) rows.add (String::fromUTF8 (model->getNameForRow (i).toRawUTF8()));
    CHECK (rows.contains ("Violins I, Berlin Symphonic Strings"));
    CHECK (rows.contains ("Anvil, Dark Era 2"));
    CHECK (browser->lookAgainButton().isEnabled());   // not reading

    // Look Again reads them all, and keeps what it found instead.
    browser->lookAgainButton().triggerClick();
    runFor (100);
    runFor (60000, [&] { return browser->lookAgainButton().isEnabled(); });
    const auto again = patchmaps::loadKept (folder.getChildFile ("Patches.json").loadFileAsString().toStdString());
    CHECK (again.has_value());
    if (again) CHECK (std::none_of (again->patches.begin(), again->patches.end(), [] (auto& p) { return p.name == "Anvil"; }));
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("patches: a Kontakt patch dropped on the window the rack opens for its new track; a window the rack closed isn't closed again (Build 473's crash, 0187)")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        const auto folder = listFolder ("KontaktDrop");
        const auto nki = folder.getChildFile ("Test Strings.nki");
        nki.replaceWithText ("hsin, as an .nki is");
        PluginManager plugins (folder);
        Engine engine (plugins);
        Controller c (engine);
        const auto kontakt = fake ("Kontakt Test");
        plugins.known().addType (kontakt);
        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Strings");
        c.focusTrack = t;
        c.refresh();
        c.addPlugin (t, kontakt);
        const Id dev = c.project.track (t)->devices.front().id;
        CHECK_EQ (kontakt::kontaktOn (c, t), dev);

        // As the Patches tab does: the .nki loaded at once, before the rack has shown the new track.
        kontakt::load (c, t, nki, kontakt::Way::Drop);
        CHECK (kontakt::busy());
        const bool needed = DeviceRack::pluginsNeedAWindow;
        DeviceRack::pluginsNeedAWindow = false;
        // Kalibre's own hidden window opened, a second on, as no rack showed Kontakt's (longer on a busy computer).
        auto* inst = engine.deviceInstance (dev);
        CHECK (inst != nullptr);
        runFor (10000, [inst] { return inst == nullptr || testing::activeWindow (*inst) != nullptr; });
        if (inst) CHECK (testing::activeWindow (*inst) != nullptr);
        {
            uikf::Carried<DeviceRack> rack (c);   // then the rack shows the track: its window for Kontakt closes the other
            rack.setSize (1200, 320);
            rack->rebuild();
            runFor (100);
            auto* inRack = rack->editorOf (dev);
            CHECK (inRack != nullptr);
            Component::SafePointer<Component> watch (inRack);
            runFor (60000, [] { return ! kontakt::busy(); });
            CHECK (! kontakt::busy());
            runFor (100);
            // The loader finished (nothing here takes a dropped file) and closed nothing of the rack's.
            CHECK (watch != nullptr);
            CHECK (rack->editorOf (dev) == inRack);
            if (inst) CHECK (testing::activeWindow (*inst) == inRack);
        }
        DeviceRack::pluginsNeedAWindow = needed;
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}

TEST ("stage 6 (0199, layer 6): a right-click in the Plug-in Manager is headed \"File Riffer As\" or \"File 2 Plug-ins As\", in Kalibre's words, not the code's")
{
    theme::LookAndFeel look;
    LookAndFeel::setDefaultLookAndFeel (&look);
    {
        PluginManager plugins (listFolder ("FileAsList"));
        const auto riffer = fake ("Riffer"), echo = fake ("Echo", "Fake", false);
        for (auto& d : { riffer, echo }) plugins.known().addType (d);
        Engine engine (plugins);
        Controller c (engine);
        uikf::Carried<PluginManagerView> view (c);
        view.setSize (1100, 500);
        auto heading = [&view] (const std::vector<kf::plugins::Description>& ds)
        {
            const auto m = view->fileAsMenu (ds);
            return m.items().empty() || ! m.items().front().isHeader() ? kf::String() : m.items().front().text;
        };
        CHECK_EQ (toJuce (heading ({ riffer })), String ("File Riffer As"));
        CHECK_EQ (toJuce (heading ({ riffer, echo })), String ("File 2 Plug-ins As"));
    }
    LookAndFeel::setDefaultLookAndFeel (nullptr);
}
