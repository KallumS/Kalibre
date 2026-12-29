#include "Clock.h"
#include "OwnedArray.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "MainView.h"
#include "PluginWindow.h"
#include "GpuView.h"
#include "OwnTypes.h"
#include "Json.h"
#include "Url.h"
#include "Folders.h"
#include "Properties.h"
#include "FilePanels.h"
#include "OrchestraDialogs.h"
#include "Window.h"

#include <set>

namespace kal
{

// Kalibre.settings: Kalibre's own settings file, JUCE's PropertiesFile's to the byte
// (0199 layer 6), where JUCE's put it (kf::folders::settingsFile; moved for a test or
// the benchmark, 0191). Read the first time it's asked for, saved and let go of as the
// window goes (read again by the next), as JUCE's application properties was.
static std::unique_ptr<kf::PropertiesFile>& settingsFile()
{
    static std::unique_ptr<kf::PropertiesFile> p;
    return p;
}

static kf::PropertiesFile* settings()
{
    auto& p = settingsFile();
    if (p == nullptr) p = std::make_unique<kf::PropertiesFile> (own (kf::folders::settingsFile()));
    return p.get();
}

MainView::MainView (Controller& ctrl) : c (ctrl), top (ctrl), transport (ctrl), arrange (ctrl), lower (ctrl), browser (ctrl), surfaces (ctrl)
{
    setLively (true);   // every panel in the new style, with its movement (0207)
    ui::placeFilePanelsAtTop();   // Open and Save near the top, over plug-ins' windows
    // The graphics card made ready once the window is up, not on the first heavy
    // frame (its shaders compiled: 30 ms or so, 0196 layer 6).
    kf::gpu::ViewDrawing::getReady();
    // An export counts up in the message line as it's written (the UAT).
    c.onExportProgress = [this, shownPercent = -1] (float p) mutable
    {
        const int percent = kf::limit (0, 100, (int) (p * 100.0f));
        if (percent == shownPercent) return;
        shownPercent = percent == 100 ? -1 : percent;
        c.say ("Exporting" + kf::String (ui::u8 ("\xe2\x80\xa6 ")) + kf::String (percent) + "%", false, false, false);   // not a line each in the activity log
        top.showNow();
    };
    // The top bar's timer (0091): the mouse moving or clicking in any of Kalibre's
    // windows is someone there; over another app, it isn't.
    kf::ui::Window::setInputWatch ([this] { if (ActivityWatch::inFront()) c.noteActivity(); });
    add (top);
    top.onLayout = [this] { resized(); };
    add (transport);
    transport.onMenu = [this] { top.showMenu(); };
    c.onRandomSong = [this] (bool addTo) { randomSong (addTo); };
    c.soundsIndex = [this] { return &library().scanner().index(); };
    add (arrange);
    add (lower);
    browser.setVisible (false);
    add (browser);
   #if ! KF_MAC
    menuBar = std::make_unique<kf::ui::MenuBar> (kf::ui::MenuBar::Model { [] { return menuBarNames(); },
                                                                         [this] (int i) { return menuFor (i); }, {} });
    add (*menuBar);
   #endif
    if (auto* s = settings())
    {
        lowerHeight = s->getIntValue ("lowerHeight", defaultLowerHeight);
        lowerShown = s->getBoolValue ("lowerShown", true);
        browserWidth = s->getIntValue ("browserWidth", defaultBrowserWidth);
        browserShown = s->getBoolValue ("browser", false);
        {
            // The Plug-ins tab's headings as they were left, folded or open (0138).
            const auto shut = s->getValue ("pluginHeadingsShut");
            browser.setShutHeadings ({ shut.contains ("0"), shut.contains ("1"), shut.contains ("2") });
            browser.showPictures (s->getBoolValue ("pluginPictures", true));
        }
        c.zeroCrossings = s->getBoolValue ("zeroCrossings", false);
        c.workClock.setAwayMinutes (s->getIntValue ("awayMinutes", 3));
        for (auto& name : kf::fromTokens (s->getValue ("hiddenInTopBar"), "|", "")) c.hiddenInTopBar.push_back (name);
        kf::removeEmptyStrings (c.hiddenInTopBar);
        c.cpuEverySeconds = kf::limit (1, 5, s->getIntValue ("cpuEverySeconds", 2));
        c.arrangeGrid = kf::largest<Tick> (PPQ / 32, (Tick) s->getIntValue ("arrangeGrid", PPQ / 4));
        c.followPages = s->getBoolValue ("followPages", false);
        c.engine.setParallel (s->getBoolValue ("everyCore", true));   // decision 0078
        setTextSize ((float) s->getDoubleValue ("textSize", 1.0));
        theme::setOwnThemes (themefiles::load());
        theme::usePalette (theme::paletteKept (s->getValue ("themeName"), s->getIntValue ("theme", 0)));   // 0132, 0243
    }
    browser.setVisible (browserShown);
    lower.setVisible (lowerShown);
    shownZoneTab = c.zoneTab;
    setWantsKeyboardFocus (true);
    describe (kf::ui::Role::none, "Kalibre");
    registerKeys();
    c.onShowPluginManager = [this] { showPluginManager(); };
    c.onShowArticulationManager = [this] { showArticulationManager(); };
    browser.library().onEditFolders = [this] { showLibraryFolders(); };
    browser.onNewWindow = [this] (SettingsWindow& w) { centre (w); };
    c.addChangeListener (this);
    setSize (1440, 900);
}

MainView::~MainView()
{
    top.onSecret = nullptr;
    battlePass.reset();   // its script saves as it goes, while the song is still here
    kf::ui::Window::setInputWatch ({});
    c.onRandomSong = nullptr;
    c.soundsIndex = nullptr;
    c.keys.all().clear();   // their actions point at this window
    c.onShowPluginManager = nullptr;
    c.onShowArticulationManager = nullptr;
    pluginWindow.reset();
    articulationWindow.reset();
    libraryWindow.reset();
    if (themeWindow && themeWindow->view().changed()) themeWindow->view().save();   // quitting while one's being made keeps it
    if (themeWindow) themeWindow->view().cancel();
    themeWindow.reset();
    browser.closeMaps();
    c.removeChangeListener (this);
    if (auto* s = settings())
    {
        s->setValue ("lowerHeight", lowerHeight);
        s->setValue ("lowerShown", lowerShown);
        s->setValue ("browserWidth", browserWidth);
        s->setValue ("browser", browserShown);
        {
            kf::String shut;
            const auto h = browser.shutHeadings();
            for (int i = 0; i < 3; ++i) if (h[(size_t) i]) shut << i;
            s->setValue ("pluginHeadingsShut", shut);
            s->setValue ("pluginPictures", browser.picturesShown());
        }
        s->setValue ("zeroCrossings", c.zeroCrossings);
        s->setValue ("awayMinutes", (int) std::lround (c.workClock.awayAfter / 60.0));
        s->setValue ("hiddenInTopBar", kf::join (c.hiddenInTopBar, "|"));
        s->setValue ("cpuEverySeconds", c.cpuEverySeconds);
        s->setValue ("arrangeGrid", (int) c.arrangeGrid);
        s->setValue ("followPages", c.followPages);
        s->setValue ("everyCore", c.engine.isParallel());
        s->setValue ("textSize", (double) theme::scale());
        s->setValue ("theme", theme::currentPalette() < theme::builtIn() ? theme::currentPalette() : 0);   // for a Kalibre before 1.1.0
        s->setValue ("themeName", kf::String (theme::palettes()[(size_t) theme::currentPalette()].name));
        settingsFile().reset();   // saved as it goes
    }
    if (menuBar) remove (*menuBar);
}

void MainView::changeListenerCallback (kf::ChangeBroadcaster*)
{
    // Shut, the lower zone opens when one of its tabs is asked for (a key, a menu, a new plug-in).
    if (c.zoneTab != shownZoneTab)
    {
        shownZoneTab = c.zoneTab;
        if (! lowerShown) showLowerZone();
    }
    if (c.file != songFile)
    {
        songFile = c.file;
        if (songFile.existsAsFile())
        {
            if (auto* s = settings()) s->setValue ("recentProjects", recent::written (recent::with (recent::read (s->getValue ("recentProjects")), songFile.getFullPathName())));
            hideStartScreen();   // a project opened some other way
        }
    }
    if (onTitle) onTitle (own ((c.file != kf::File() ? c.file.getFileNameWithoutExtension() : kf::String ("Untitled")) + (c.dirty ? ui::u8 (" \xe2\x80\x94 Edited") : kf::String())));
    resized();
}

void MainView::showBrowser (Browser::Tab tab)
{
    browserShown = true;
    browser.setVisible (true);
    browser.showTab (tab);
    resized();
}

// Settings may have a window of their own (decision 0002, amended); the
// plug-ins are managed in one (decision 0047).
void MainView::showPluginManager()
{
    if (! pluginWindow)
    {
        pluginWindow = std::make_unique<PluginManagerWindow> (c);
        centre (*pluginWindow);
    }
    if (auto* view = pluginWindow->manager) view->refresh();
    pluginWindow->setVisible (true);
    pluginWindow->toFront (true);
}

void MainView::showLibraryFolders()
{
    if (! libraryWindow)
    {
        libraryWindow = std::make_unique<LibraryFoldersWindow> (browser.library());
        centre (*libraryWindow);
    }
    libraryWindow->view().refresh();
    libraryWindow->setVisible (true);
    libraryWindow->toFront (true);
}

void MainView::startBattlePass (int afterMs)
{
    // A few seconds after Kalibre opens: making its fonts takes a moment, which opening shouldn't wait for.
    auto start = [this, alive = std::weak_ptr<bool> (alive)]
    {
        if (alive.expired() || battlePass) return;
        battlePass = std::make_unique<BattlePass> (c);
        top.onSecret = [this] { if (battlePass) battlePass->show(); };
    };
    if (afterMs <= 0) start();
    else kf::Timer::callAfterDelay (afterMs, start);
}

void MainView::firstRun()
{
    // Which folders to look in for sounds, asked once (decision 0094).
    browser.library().askOnFirstRun ([this] { showBrowser (Browser::Tab::Files); });
}

bool MainView::startScreenWanted()
{
    auto* s = settings();
    return s == nullptr || s->getBoolValue ("startScreen", true);
}

std::vector<kf::File> MainView::recentProjects()
{
    std::vector<kf::File> out;
    if (auto* s = settings())
        for (auto& p : recent::read (s->getValue ("recentProjects")))
            if (const kf::File f (p); f.existsAsFile()) out.push_back (f);
    return out;
}

// A new project, begun once it's known where it's saved.
void MainView::newProjectSaved (std::function<bool()> begin)
{
    checkSaved ([this, begin]
    {
        chooser.open ({ kf::ui::FilePanel::Kind::save, "Save the new project", own (kf::folders::music().getChildFile ("Untitled.kalibre")), "*.kalibre" },
                      [this, begin] (const kf::ui::FilePanel::Chosen& fc)
        {
            if (fc.getResult() == kf::File()) return;
            if (begin() && c.saveAs (fc.getResult())) hideStartScreen();
        });
    });
}

void MainView::showStartScreen (const updates::Ask& askForUpdates)
{
    if (start) { start->grabKeyboardFocus(); return; }
    StartScreen::Does does;
    does.create = [this] { newProjectSaved ([this] { c.newProject(); return true; }); };
    does.choose = [this] { openFile(); };
    does.close = [this] { hideStartScreen(); };
    does.open = [this] (kf::File f) { checkSaved ([this, f] { if (c.open (f)) hideStartScreen(); }); };
    does.fromTemplate = [this] (kf::File f) { newProjectSaved ([this, f] { return c.newFromTemplate (f); }); };
    does.showAtStart = [] (bool on) { if (auto* s = settings()) s->setValue ("startScreen", on); };
    does.openPage = [] (kf::String page) { kf::URL (page).launchInDefaultBrowser(); };
    start = std::make_unique<StartScreen> (std::move (does), recentProjects(), c.templates(),
                                           startScreenWanted(), KALIBRE_VERSION, askForUpdates);
    add (*start);
    pluginsBack = ui::pluginsAside();
    resized();
    start->grabKeyboardFocus();
}

void MainView::hideStartScreen()
{
    if (! start) return;
    start.reset();
    if (pluginsBack) pluginsBack();
    pluginsBack = nullptr;
    grabKeyboardFocus();
    repaint();
}

void MainView::showArticulationManager()
{
    if (! articulationWindow)
    {
        articulationWindow = std::make_unique<ArticulationManagerWindow> (c);
        centre (*articulationWindow);
    }
    articulationWindow->view().refresh();
    articulationWindow->setVisible (true);
    articulationWindow->toFront (true);
}

ThemeManagerWindow& MainView::showThemes()
{
    if (! themeWindow)
    {
        themeWindow = std::make_unique<ThemeManagerWindow> ([this] (int place, bool said) { setTheme (place, said); }, [this] (kf::String words) { c.say (words); });
        centre (*themeWindow);
    }
    themeWindow->setVisible (true);
    themeWindow->toFront (true);
    return *themeWindow;
}

void MainView::setTheme (int index, bool said)
{
    theme::usePalette (index);
    // Every view told, so what keeps a colour of its own takes the new one (JUCE told
    // them from JuceLook's palette watcher until 0199's piece 7 took JUCE's look out).
    tellEveryView();
    resized();
    repaint();
    settingsChanged();
    if (said) c.say ("Theme: " + kf::String (theme::palettes()[(size_t) theme::currentPalette()].name) + ".");
}

void MainView::setTextSize (float s)
{
    theme::setScale (s);
    tellEveryView();
    resized();
    repaint();
    settingsChanged();
}

// Every view told of a new theme or text size.
void MainView::tellEveryView()
{
    forEveryView (*this, [] (kf::ui::View& v) { v.themeChanged(); });
}

// The settings windows (each a window of its own since 0197 layer 7) drawn in the new colours and size.
void MainView::settingsChanged()
{
    for (SettingsWindow* w : { (SettingsWindow*) pluginWindow.get(), (SettingsWindow*) articulationWindow.get(), (SettingsWindow*) libraryWindow.get(),
                               (SettingsWindow*) studioWindow.get(), (SettingsWindow*) keysWindow.get(), (SettingsWindow*) themeWindow.get() })
        if (w != nullptr) w->themeChanged();
    browser.mapsThemeChanged();
    // And the devices in windows of their own (0205).
    for (auto* w : PluginWindow::all()) w->themeChanged();
}

kf::draw::IntRect MainView::dividerArea() const
{
    const auto arrangeAt = uikf::boundsOf (arrange), lowerAt = uikf::boundsOf (lower), transportAt = uikf::boundsOf (transport);
    // Shut, the zone leaves a bar along the bottom to open it again from (0094).
    if (! lowerShown) return { arrangeAt.getX(), transportAt.getY() - theme::px (6), getWidth() - arrangeAt.getX(), theme::px (6) };
    return { lowerAt.getX(), lowerAt.getY() - theme::px (6), lowerAt.getWidth(), theme::px (6) };
}

void MainView::showLowerZone()
{
    lowerShown = true;
    lower.setVisible (true);
    resized();
    repaint();
}

void MainView::hideLowerZone()
{
    lowerShown = false;
    lower.setVisible (false);
    resized();
    repaint();
}

void MainView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
    const auto d = dividerArea();
    if (! lowerShown)
    {
        g.setColour (theme::sunken);
        g.fillRect (d);
        g.setColour (theme::rule);
        g.fillRect (d.withHeight (1));
    }
    else
    {
        g.setColour (draggingDivider ? theme::control : theme::rule);
        g.fillRect (d.withSizeKeepingCentre (d.getWidth(), 2));
    }
    g.setColour (draggingDivider ? theme::control : theme::edge);
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (kf::draw::Rect (3.0f, 3.0f).withCentre (d.getCentre().toFloat().translated ((float) i * 6.0f, 0.0f)));
    // The browser's handle: three dots down its edge, or, shut, down the bar at the left.
    const auto h = browserHandle();
    if (! browserShown)
    {
        g.setColour (theme::sunken);
        g.fillRect (h);
        g.setColour (theme::rule);
        g.fillRect (h.withLeft (h.getRight() - 1));
    }
    g.setColour (draggingBrowserEdge ? theme::control : theme::edge);
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (kf::draw::Rect (3.0f, 3.0f).withCentre (browserHandle().getCentre().toFloat().translated (0.0f, (float) i * 6.0f)));
}

void MainView::resized()
{
    auto r = uikf::area (*this);
    if (menuBar) uikf::place (*menuBar, r.removeFromTop (theme::px (24)));
    uikf::place (top, kf::draw::IntRect { r.getX(), r.getY(), r.getWidth(), 1 });
    uikf::place (top, r.removeFromTop (top.preferredHeight()));
    // The transport, along the bottom under everything (asked for, 0095).
    uikf::place (transport, r.removeFromBottom (transport.preferredHeight()));
    if (browserShown)
    {
        // Its width is the musician's: drag its edge (decision 0094).
        uikf::place (browser, r.removeFromLeft (kf::limit (theme::px (240), kf::largest (theme::px (240), r.getWidth() / 2), browserWidth)));
        r.removeFromLeft (theme::px (5));
    }
    else r.removeFromLeft (theme::px (6));   // the bar it's opened again from
    // The zone keeps the height it was given; only what's shown is limited by the window.
    if (lowerShown)
    {
        const int zone = kf::limit (theme::px (120), kf::largest (theme::px (120), r.getHeight() - theme::px (160)), lowerHeight);
        uikf::place (lower, r.removeFromBottom (zone));
    }
    r.removeFromBottom (theme::px (6));   // the divider, or shut, the bar
    uikf::place (arrange, r);
    // Over everything but the message line, which stays in sight.
    if (start) uikf::place (*start, uikf::area (*this).withTop (uikf::boundsOf (top).getBottom()));
}

kf::draw::IntRect MainView::browserHandle() const
{
    const auto topAt = uikf::boundsOf (top), browserAt = uikf::boundsOf (browser);
    const int y = topAt.getBottom();
    if (! browserShown) return { 0, y, theme::px (6), uikf::boundsOf (transport).getY() - y };
    return { browserAt.getRight(), browserAt.getY(), theme::px (5), browserAt.getHeight() };
}

void MainView::mouseMove (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    setMouseCursor (dividerArea().expanded (0, 2).contains (e.getPosition()) ? kf::ui::Cursor::Kind::upDownResize
                    : browserHandle().contains (e.getPosition()) ? kf::ui::Cursor::Kind::leftRightResize : kf::ui::Cursor::Kind::normal);
}

void MainView::mouseDown (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    draggingDivider = dividerArea().expanded (0, 2).contains (e.getPosition());
    draggingBrowserEdge = ! draggingDivider && browserHandle().contains (e.getPosition());
    browserWasShown = browserShown;
    browserDragMoved = false;
    lowerWasShown = lowerShown;
    lowerDragMoved = false;
    dragStartHeight = lowerShown ? lower.getHeight() : 0;
    dragStartWidth = browserShown ? browser.getWidth() : 0;
}

void MainView::mouseUp (const kf::ui::Mouse&)
{
    // A click on the bar, not a drag, opens the browser as wide as it was.
    if (draggingBrowserEdge && ! browserDragMoved && ! browserWasShown)
    {
        browserShown = true;
        browser.setVisible (true);
        resized();
        repaint();
    }
    // The same for the lower zone's bar.
    if (draggingDivider && ! lowerDragMoved && ! lowerWasShown) showLowerZone();
    draggingBrowserEdge = false;
    draggingDivider = false;
    repaint();
}

// A double-click on the dots (the divider, or a shut panel's bar) opens that
// panel at its first size (0095): the way back from a drag gone too far.
void MainView::mouseDoubleClick (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (dividerArea().expanded (0, 2).contains (e.getPosition()))
    {
        lowerHeight = defaultLowerHeight;
        showLowerZone();
    }
    else if (browserHandle().contains (e.getPosition()))
    {
        browserWidth = defaultBrowserWidth;
        browserShown = true;
        browser.setVisible (true);
        resized();
        repaint();
    }
}

void MainView::mouseDrag (const kf::ui::Mouse& m)
{
    const uikf::Event e (m);
    if (draggingBrowserEdge)
    {
        // It follows the drag down to its smallest, stops there, and past
        // half of that it shuts, leaving the bar; dragged from the bar, it opens.
        const int least = theme::px (240);
        const int wanted = dragStartWidth + e.getDistanceFromDragStartX();
        if (std::abs (e.getDistanceFromDragStartX()) > 3) browserDragMoved = true;
        if (wanted < least / 2)
        {
            browserShown = false;
            browser.setVisible (false);
        }
        else
        {
            browserWidth = kf::limit (least, kf::largest (least, getWidth() / 2), wanted);
            browserShown = true;
            browser.setVisible (true);
        }
        resized();
        repaint();
        return;
    }
    if (! draggingDivider) return;
    // Every plug-in window in the zone follows its height, down to its smallest;
    // past half of that it shuts, leaving the bar; dragged up from the bar, it opens.
    const int least = theme::px (120);
    const int wanted = dragStartHeight - e.getDistanceFromDragStartY();
    if (std::abs (e.getDistanceFromDragStartY()) > 3) lowerDragMoved = true;
    if (wanted < least / 2)
    {
        lowerShown = false;
        lower.setVisible (false);
    }
    else
    {
        lowerHeight = kf::limit (least, kf::largest (least, getHeight() - theme::px (300)), wanted);
        lowerShown = true;
        lower.setVisible (true);
    }
    resized();
    repaint();
}

//==============================================================================

bool MainView::keyPressed (const kf::ui::Key& k)
{
    c.noteActivity();   // a key is someone there (0091)
    // The song under the start screen isn't played or changed by a key.
    if (start && ! k.modifiers().isCommandDown()) return start->keyPressed (k) || true;
    // Step input takes the numbers while it's on (decision 0076).
    const auto mods = k.modifiers();
    if (c.stepInput && ! mods.isCommandDown() && ! mods.isCtrlDown() && ! mods.isAltDown())
    {
        int digit = -1;
        const auto ch = k.character();
        if (ch >= '0' && ch <= '9') digit = (int) (ch - '0');
        else if (k.code() >= '0' && k.code() <= '9') digit = k.code() - '0';
        else if (k.code() >= kf::ui::Key::numberPad0 && k.code() <= kf::ui::Key::numberPad0 + 9) digit = k.code() - kf::ui::Key::numberPad0;
        if (digit >= 0 && c.stepDigit (digit)) return true;
        // The - key (or the keypad's): a rest.
        if ((ch == '-' || k.code() == '-' || k.code() == kf::ui::Key::numberPadSubtract) && c.stepRest()) return true;
        // Notes played in from anywhere: the idea after them is Tab's too (0224).
        if (k.code() == kf::ui::Key::tab && ! lower.pianoRoll().suggested().empty()) return lower.pianoRoll().keyPressed (k);
    }
    // Every key is the user's to change (decision 0045), in Help > Keys...
    return c.keys.handle (k.withoutCharacter());
}

// A settings window centred on the main window, wherever it is, else in the middle of its screen.
void MainView::centre (SettingsWindow& w) const
{
    if (const auto area = uikf::screenArea (*this)) w.centreAround (*area, w.getWidth(), w.getHeight());
    else w.centreWithSize (w.getWidth(), w.getHeight());
}

void MainView::forEveryView (kf::ui::View& v, const std::function<void (kf::ui::View&)>& f)
{
    f (v);
    for (auto* k : v.children()) forEveryView (*k, f);
}

kf::File MainView::workspacesFolder() const
{
    auto f = c.scriptsFolder().getParentDirectory().getChildFile ("Workspaces");
    f.createDirectory();
    return f;
}

bool MainView::saveWorkspace (const kf::String& name)
{
    // Written as JUCE's JSON wrote it (kf::json, its keys in this order).
    kf::json::Value o = kf::json::Value::object();
    o["browser"] = browserShown;
    o["browserTab"] = (int) browser.shownTab();
    o["lowerHeight"] = lowerHeight;
    o["lowerShown"] = lowerShown;
    o["browserWidth"] = browserWidth;
    o["zoneTab"] = (int) c.zoneTab;
    o["editor"] = (int) c.editor;
    o["textSize"] = (double) theme::scale();
    o["chordLane"] = c.showChordLane;
    o["tempoLane"] = c.showTempoLane;
    o["sectionLane"] = c.showSectionLane;
    o["follow"] = c.followPlayback;
    o["zoom"] = arrange.timeline.pixelsPerTick;
    const auto f = workspacesFolder().getChildFile (kf::File::createLegalFileName (name) + ".json");
    if (! f.replaceWithText (kf::json::toString (o))) { c.say ("The workspace couldn't be saved.", true); return false; }
    c.say ("Saved the workspace " + name.quoted() + ". Open it from View > Workspaces.");
    return true;
}

bool MainView::loadWorkspace (const kf::File& f)
{
    const auto v = kf::json::parse (own (f.loadFileAsString()));
    if (! v.is_object()) return false;
    // Each read as JUCE's var read it, or what it was if it isn't there.
    auto flag = [&v] (const char* name, bool otherwise) { return kf::json::has (v, name) ? kf::json::toBool (kf::json::property (v, name)) : otherwise; };
    auto whole = [&v] (const char* name, int otherwise) { return kf::json::has (v, name) ? kf::json::toInt (kf::json::property (v, name)) : otherwise; };
    auto number = [&v] (const char* name, double otherwise) { return kf::json::has (v, name) ? kf::json::toDouble (kf::json::property (v, name)) : otherwise; };
    browserShown = flag ("browser", browserShown);
    browser.setVisible (browserShown);
    browser.showTab (Browser::tabFromNumber (whole ("browserTab", 0)));
    lowerHeight = whole ("lowerHeight", lowerHeight);
    lowerShown = flag ("lowerShown", true);
    lower.setVisible (lowerShown);
    browserWidth = whole ("browserWidth", browserWidth);
    {
        // A workspace saved with the clip launcher showing (3, taken out, 0098) opens on Devices.
        const int tab = whole ("zoneTab", 0);
        c.zoneTab = tab == 1 || tab == 2 || tab == 4 || tab == 5 ? (ZoneTab) tab : ZoneTab::Devices;
    }
    c.editor = (EditorKind) kf::limit (0, 4, whole ("editor", 0));
    c.showChordLane = flag ("chordLane", c.showChordLane);
    c.showTempoLane = flag ("tempoLane", c.showTempoLane);
    c.showSectionLane = flag ("sectionLane", c.showSectionLane);
    c.followPlayback = flag ("follow", c.followPlayback);
    const double zoom = number ("zoom", 0.0);
    if (zoom > 0) arrange.timeline.pixelsPerTick = zoom;
    setTextSize ((float) number ("textSize", (double) theme::scale()));
    c.viewChanged();
    c.say ("The workspace " + f.getFileNameWithoutExtension().quoted() + ".");
    return true;
}

void MainView::importFiles()
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Import", own (kf::File::getSpecialLocation (kf::File::userMusicDirectory)), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.mid;*.midi", true },
                          [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        Id track = c.focusTrack;
        for (auto& f : fc.getResults()) { c.importFile (f, track, c.cursor); track = 0; }
    });
}

void MainView::registerKeys()
{
    using K = kf::ui::Key;   // Kalibre's own keys (0197)
    const int cmd = kf::ui::Modifiers::command, shift = kf::ui::Modifiers::shift;
    auto& keys = c.keys;
    auto zone = [this] (ZoneTab t) { return [this, t] { c.zoneTab = t; shownZoneTab = t; showLowerZone(); c.viewChanged(); }; };
    keys.add ("play", "Play or Stop", K (K::space), [this] { c.togglePlay(); });
    keys.add ("start", "Go to the Start", K (K::enter), [this] { c.goToStart(); });
    keys.add ("end", "Go to the End", K (K::end), [this] { c.goToEnd(); });
    keys.add ("stopStart", "Stop and Go to the Start", K (K::home), [this] { c.stopAndGoToStart(); });
    keys.add ("record", "Record", K ('r'), [this] { c.record(); });
    keys.add ("loop", "Loop", K ('l'), [this] { c.toggleLoop(); });
    keys.add ("dismiss", "Let Go of the Choice", K (K::escape), [this] { c.selectedNotes.clear(); c.selectedClips.clear(); c.range = {}; c.dismiss(); });
    keys.add ("delete", "Delete", K (K::backspace), [this] { c.deleteSelection(); });
    keys.add ("delete2", "Delete (Forward)", K (K::deleteForward), [this] { c.deleteSelection(); });
    keys.add ("undo", "Undo", K ('z', cmd, 0), [this] { c.undo(); });
    keys.add ("redo", "Redo", K ('z', cmd | shift, 0), [this] { c.redo(); });
    // Linux's Quit, as its programs have it (0139); the Mac's is the system's, Windows' Alt+F4.
    if (platform::linuxOs) keys.add ("quit", "Quit Kalibre", K ('q', cmd, 0), [] { if (askedToQuit) askedToQuit(); });
    if (! platform::macOs) keys.add ("redo2", "Redo (Ctrl+Y)", K ('y', cmd, 0), [this] { c.redo(); });   // Windows' and Linux's own (0129, 0139)
    keys.add ("save", "Save", K ('s', cmd, 0), [this] { saveFile(); });
    keys.add ("saveAs", "Save As", K ('s', cmd | shift, 0), [this] { saveFileAs(); });
    keys.add ("open", "Open", K ('o', cmd, 0), [this] { openFile(); });
    keys.add ("new", "New", K ('n', cmd, 0), [this] { checkSaved ([this] { c.newProject(); }); });
    keys.add ("addTrack", "Add Track", K ('t', cmd, 0), [this] { c.addTrack (TrackKind::Track); });
    keys.add ("addFolder", "Add Folder", K ('t', cmd | shift, 0), [this] { c.addTrack (TrackKind::Folder); });
    keys.add ("duplicate", "Duplicate", K ('d', cmd, 0), [this] { c.duplicateSelection(); });
    keys.add ("split", "Split at the Cursor", K ('e', cmd, 0), [this] { c.splitAtCursor(); });
    keys.add ("join", "Join the Chosen Clips", K ('j', cmd, 0), [this] { c.join (c.selectedClips); });   // 0141
    keys.add ("chooseAll", "Choose Every Note", K ('a', cmd, 0), [this] { c.selectAllNotes(); });
    keys.add ("lowerZone", "Show or Hide the Lower Zone", K(), [this] { if (lowerShown) hideLowerZone(); else showLowerZone(); });
    keys.add ("browser", "Show or Hide the Browser", K ('b', cmd, 0), [this] { browserShown = ! browserShown; browser.setVisible (browserShown); resized(); });
    keys.add ("capture", "Capture MIDI", K ('r', cmd | shift, 0), [this] { c.captureMidi(); });
    keys.add ("learn", "MIDI Learn", K ('l', cmd, 0), [this] { c.learnLastTouched(); });
    // The next of View > Text Size's choices along, either way.
    auto nextSize = [] (int way)
    {
        const auto& sizes = theme::textSizes();
        const int now = kf::roundToInt (theme::scale() * 100.0f);
        if (way > 0) { for (int s : sizes) if (s > now) return (float) s / 100.0f; }
        else for (auto it = sizes.rbegin(); it != sizes.rend(); ++it) if (*it < now) return (float) *it / 100.0f;
        return theme::scale();
    };
    keys.add ("bigger", "Bigger Text", K ('=', cmd, 0), [this, nextSize] { setTextSize (nextSize (1)); });
    keys.add ("smaller", "Smaller Text", K ('-', cmd, 0), [this, nextSize] { setTextSize (nextSize (-1)); });
    keys.add ("actualSize", "Text at 100%", K ('0', cmd, 0), [this] { setTextSize (1.0f); });
    keys.add ("import", "Import Audio or MIDI", K ('i', cmd, 0), [this] { importFiles(); });
    keys.add ("exportMix", "Export the Mix", K ('e', cmd | shift, 0), [this] { exportAudio (false); });
    keys.add ("quantise", "Quantise", K ('q'), [this] { c.quantiseSelection(); });
    keys.add ("contextQuantise", "Context Quantise", K ('q', shift, 0), [this] { c.contextQuantiseSelection(); });   // 0180
    keys.add ("devices", "Devices", K ('d'), zone (ZoneTab::Devices));
    keys.add ("editor", "Editor", K ('e'), zone (ZoneTab::Editor));
    keys.add ("mixer", "Mixer", K ('x'), zone (ZoneTab::Mixer));
    keys.add ("meters", "Meters", K ('y'), zone (ZoneTab::Meters));
    keys.add ("mute", "Mute the Chosen Tracks", K ('m'), [this] { c.apply ("Mute", [this] (Project& p) { for (auto id : c.selectedTracks) if (auto* t = p.track (id)) t->mute = ! t->mute; }); });
    keys.add ("solo", "Solo the Chosen Tracks", K ('s'), [this] { c.apply ("Solo", [this] (Project& p) { for (auto id : c.selectedTracks) if (auto* t = p.track (id)) t->solo = ! t->solo; }); });
    keys.add ("fit", "Zoom to Fit", K ('f'), [this] { arrange.zoomToFit(); });
    // The tools (decision 0092), in Cubase's order on 1 to 9; the rest without a key until given one.
    for (int i = 0; i < tools::toolCount; ++i)
    {
        const auto tool = (tools::Tool) i;
        const kf::String name (tools::info (tool).name);
        keys.add ("tool" + name.removeCharacters (" "), "Tool: " + name, i < 9 ? K ((char32_t) ('1' + i)) : K(),
                  [this, tool] { c.chooseToolEverywhere (tool); });
    }
    keys.file = settings()->getFile().getSiblingFile ("Keys.json");
    keys.load();
}

//==============================================================================
void MainView::checkSaved (std::function<void()> then)
{
    if (! c.dirty) { then(); return; }
    kf::ui::Question w ("Save project?", "Unsaved changes will be lost.");
    w.addButton ("Save", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Don't Save", 2);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, then] (int r, const kf::ui::Question& asked)
    {
        if (r == 1) saveFile (then);
        else if (r == 2) then();
    });
}

void MainView::saveTemplateAs (const kf::String& name, bool withMusic)
{
    if (! c.templateFile (name).existsAsFile()) { c.saveTemplate (name, withMusic); return; }
    kf::ui::Question w ("Replace " + name.quoted() + "?", "There's already a template with that name.");
    w.addButton ("Replace", 1);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, name, withMusic] (int r, const kf::ui::Question&) { if (r == 1) c.saveTemplate (name, withMusic); });
}

void MainView::offerAutosave (const Controller::Autosaved& a)
{
    kf::ui::Question w ("Restore unsaved changes?", a.name.quoted() + " was autosaved on " + a.when.toString (true, true, false) + ", before Kalibre quit.");
    w.addButton ("Restore", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Don't Restore", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, a, alive = std::weak_ptr<bool> (alive)] (int r, const kf::ui::Question&)
    {
        if (alive.expired()) return;
        if (r != 1) { c.say ("Not restored. It's kept in File > Open an Autosave."); return; }
        checkSaved ([this, a] { if (c.openAutosave (a)) hideStartScreen(); });
    });
}

void MainView::relinkMissing()
{
    chooser.open ({ kf::ui::FilePanel::Kind::folder, "Choose the folder the missing files are in (folders inside it are searched too)", own (kf::File::getSpecialLocation (kf::File::userHomeDirectory)) }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult().isDirectory()) relinkFrom (fc.getResult());
    });
}

void MainView::relinkFrom (const kf::File& folder)
{
    c.relinkFrom (folder);
    if (c.unsureFiles.empty()) return;
    auto asking = std::make_shared<Asking>();
    asking->files = std::exchange (c.unsureFiles, {});
    asking->folder = folder;
    askWhich (asking, 0, 0);
}

// Files of one name, or one that's too short to be it: listened to and chosen, never guessed (0248).
void MainView::askWhich (std::shared_ptr<Asking> asking, size_t at, int choice)
{
    if (at >= asking->files.size()) { c.relinkTo (asking->chosen); return; }
    const auto& file = asking->files[at];
    const kf::String name (projecttools::fileNameOf (file.missing));
    const auto lasts = [] (double seconds) { return ui::number (seconds, 1) + " s"; };
    kf::String was = "It was in " + kf::File (kf::File::isAbsolutePath (file.missing) ? kf::File (file.missing) : c.resolve (file.missing)).getParentDirectory().getFileName().quoted() + ".";
    if (const auto needed = projecttools::secondsNeeded (c.project); needed.count (file.missing)) was += " The song plays " + lasts (needed.at (file.missing)) + " of it.";
    std::vector<kf::String> items;
    for (auto& path : file.candidates)
    {
        const kf::File f (path);
        double seconds = 0, rate = 0;
        int channels = 0;
        items.push_back (f.getRelativePathFrom (asking->folder) + (AudioCache::describe (f, seconds, rate, channels) ? " (" + lasts (seconds) + ")" : kf::String()));
    }
    kf::ui::Question w ("Which is " + name.quoted() + "?", was);
    w.addChoice ("file", items, {}, choice);
    w.addButton ("Use This One", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Listen", 2);
    w.addButton ("Skip", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, asking, at, alive = std::weak_ptr<bool> (alive)] (int r, const kf::ui::Question& answered)
    {
        if (alive.expired()) return;
        auto& player = library().player();
        player.stop();
        const auto& file = asking->files[at];
        const int chosen = kf::limit (0, (int) file.candidates.size() - 1, answered.chosen ("file"));
        if (r == 2)
        {
            library::Item sound;
            sound.path = file.candidates[(size_t) chosen];
            player.play (sound, false, 0);
            askWhich (asking, at, chosen);
            return;
        }
        if (r == 1) asking->chosen[file.missing] = file.candidates[(size_t) chosen];
        askWhich (asking, at + 1, 0);
    });
}

void MainView::archiveProject()
{
    std::vector<kf::String> missing;
    for (auto& f : c.missingFiles()) missing.push_back (kf::String (projecttools::fileNameOf (f)));
    if (missing.empty()) { archiveTo (false); return; }
    kf::ui::Question w (missing.size() == 1 ? kf::String ("An audio file is missing") : kf::String ((int) missing.size()) + " audio files are missing", kf::String (projecttools::named (missing)) + ".");
    w.addButton (ui::u8 ("Find Them\xe2\x80\xa6"), 2, kf::ui::Question::Key::returnKey);
    w.addButton ("Archive Without Them", 1);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, alive = std::weak_ptr<bool> (alive)] (int r, const kf::ui::Question&)
    {
        if (alive.expired()) return;
        if (r == 2) relinkMissing();
        else if (r == 1) archiveTo (true);
    });
}

void MainView::archiveTo (bool withoutMissing)
{
    const kf::String song = c.hasPlace() ? c.file.getFileNameWithoutExtension() : kf::String ("Untitled");
    chooser.open ({ kf::ui::FilePanel::Kind::save, "Archive the project and its files", own (c.projectFolder().getParentDirectory().getChildFile (song + ".zip")), "*.zip" }, [this, withoutMissing] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() != kf::File()) c.archive (fc.getResult().withFileExtension (".zip"), withoutMissing);
    });
}

// What an export's called to start with: the song's file's name.
kf::String MainView::songName() const { return c.hasPlace() ? c.file.getFileNameWithoutExtension() : kf::String ("Song"); }

void MainView::openFile()
{
    // Asked for again with a panel open already: that one, brought forward (UAT 23 December).
    if (uikf::systemFilePanelOpen()) { uikf::frontFilePanel(); return; }
    checkSaved ([this]
    {
        chooser.open ({ kf::ui::FilePanel::Kind::open, "Open a project", own (c.projectFolder()), "*.kalibre" }, [this] (const kf::ui::FilePanel::Chosen& fc)
        {
            if (fc.getResult().existsAsFile()) c.open (fc.getResult());
        });
    });
}

bool MainView::openFromOutside (const kf::String& commandLine)
{
    if (commandLine.isEmpty()) return false;
    const auto f = kf::File::getCurrentWorkingDirectory().getChildFile (commandLine.unquoted());
    if (! f.hasFileExtension ("kalibre;mid;midi;dawproject")) return false;
    checkSaved ([this, f]
    {
        const bool opened = f.hasFileExtension ("dawproject") ? c.importDawProject (f)
                          : f.hasFileExtension ("mid;midi")   ? c.openMidiFile (f)
                                                              : c.open (f);
        if (opened) hideStartScreen();
    });
    return true;
}

void MainView::saveFile (std::function<void()> then)
{
    if (c.hasPlace())
    {
        if (c.save() && then) then();
        return;
    }
    saveFileAs (then);
}

void MainView::saveFileAs (std::function<void()> then)
{
    const auto name = c.file == kf::File() ? kf::String ("Untitled") : c.file.getFileNameWithoutExtension();
    chooser.open ({ kf::ui::FilePanel::Kind::save, "Save the project", own (c.projectFolder().getChildFile (name + ".kalibre")), "*.kalibre" }, [this, then] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() == kf::File()) return;
        fc.getResult().getParentDirectory().createDirectory();
        if (c.saveAs (fc.getResult()) && then) then();
    });
}

// Record the Tail and Export the Second Pass (0097): asked before every export
// of audio, remembered for the next.
static void exportTick (kf::ui::Question& w, const kf::String& name, bool on)
{
    w.addTick (name, on, 420);
}

static const char* tailHelp = "Record the Tail: after the end nothing new plays, and what's still sounding (releases, reverbs, delays) "
                              "is recorded until it falls silent. Off: the file stops on the end.";
static const char* passHelp = "Export the Second Pass: the range is played through once unheard, then recorded the second time, "
                              "so what rings past its end is heard at its start: a loop that loops seamlessly.";

void MainView::exportAudio (bool stems, double loudnessTarget)
{
    auto* s = settings();
    const bool tailWas = s ? s->getBoolValue ("exportTail", true) : true;
    const bool passWas = s ? s->getBoolValue ("exportSecondPass", false) : false;
    kf::ui::Question w (stems ? "Export Every Track" : "Export the Mix",
                        kf::String (c.project.loop.on ? "The loop range." : "The whole song.") + "\n\n" + tailHelp + "\n\n" + passHelp);
    const int bitsWere = s ? s->getIntValue ("exportBits", 24) : 24;
    w.addChoice ("bits", { "16-bit", "24-bit", ui::u8 ("32-bit Float (WAV; AIFF and FLAC are 24-bit)") }, "Bit Depth");
    w.choose ("bits", bitsWere == 16 ? 0 : bitsWere == 32 ? 2 : 1);
    exportTick (w, "Record the Tail", tailWas);
    exportTick (w, "Export the Second Pass", passWas);
    w.addButton (ui::u8 ("Choose Where\xe2\x80\xa6"), 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, stems, loudnessTarget] (int r, const kf::ui::Question& asked)
    {
        const bool ringOut = asked.ticked ("Record the Tail"), secondPass = asked.ticked ("Export the Second Pass");
        const int depths[] { 16, 24, 32 }, bits = depths[kf::limit (0, 2, asked.chosen ("bits"))];
        if (r != 1) return;
        if (auto* st = settings()) { st->setValue ("exportTail", ringOut); st->setValue ("exportSecondPass", secondPass); st->setValue ("exportBits", bits); }
        exportAudioTo (stems, loudnessTarget, ringOut, secondPass, bits);
    });
}

void MainView::exportAudioTo (bool stems, double loudnessTarget, bool ringOut, bool secondPass, int bits)
{
    chooser.open ({ kf::ui::FilePanel::Kind::save, kf::String (stems ? "Export every track" : "Export the mix"), own (c.projectFolder().getChildFile ((c.hasPlace() ? c.file.getFileNameWithoutExtension() : kf::String ("Mix")) + ".wav")), "*.wav;*.aiff;*.flac;*.mp3" },
                          [this, stems, loudnessTarget, ringOut, secondPass, bits] (const kf::ui::FilePanel::Chosen& fc)
    {
        auto f = fc.getResult();
        if (f == kf::File()) return;
        Engine::RenderOptions o;
        o.tail = 0;
        o.ringOut = ringOut;
        o.secondPass = secondPass;
        // The loop range when it's on, otherwise the whole song.
        const auto& p = c.project;
        o.start = p.loop.on ? p.tempo.secondsAt (p.loop.start) : 0.0;
        o.end = p.loop.on ? p.tempo.secondsAt (p.loop.end) : p.tempo.secondsAt (p.songEnd());
        o.format = f.getFileExtension().trimCharactersAtStart (".").toLowerCase();
        if (o.format != "aiff" && o.format != "flac" && o.format != "mp3") o.format = "wav";
        o.bitDepth = Engine::depthFor (o.format, bits);
        o.dither = o.bitDepth < 32;
        o.loudnessTarget = loudnessTarget;
        c.say ("Exporting" + ui::u8 ("\xe2\x80\xa6"));
        // After the save panel has gone and the message shows, not inside its callback.
        kf::messages::post ([this, alive = std::weak_ptr<bool> (alive), f, o, stems]
        {
            if (! alive.expired()) c.exportAudio (f, o, stems);
        });
    });
}

// The studio and the keys: settings windows of their own (they were the browser's tabs).
StudioWindow& MainView::showStudio()
{
    if (! studioWindow)
    {
        studioWindow = std::make_unique<StudioWindow> (c);
        centre (*studioWindow);
    }
    studioWindow->setVisible (true);
    studioWindow->toFront (true);
    return *studioWindow;
}

void MainView::showAgents()
{
    showStudio().showAgents();
}

KeysWindow& MainView::showKeys()
{
    if (! keysWindow)
    {
        keysWindow = std::make_unique<KeysWindow> (c.keys);
        centre (*keysWindow);
    }
    keysWindow->refresh();
    keysWindow->setVisible (true);
    keysWindow->toFront (true);
    return *keysWindow;
}

// The Random button (decision 0101): the song as it is kept or let go of, then a new one by chance.
void MainView::randomSong (bool addTo)
{
    const auto seed = (unsigned) kf::Random::system().nextInt (1 << 30) + 1u;
    // Added to this song (Shift-click, 0119): nothing is lost, so nothing to ask.
    if (addTo) { c.randomSong (library().scanner().index(), seed, true); showLowerZone(); return; }
    checkSaved ([this, seed]
    {
        c.randomSong (library().scanner().index(), seed);
        showLowerZone();
    });
}

void MainView::exportMidi()
{
    chooser.open ({ kf::ui::FilePanel::Kind::save, "Export MIDI", own (c.projectFolder().getChildFile (songName() + ".mid")), "*.mid" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() != kf::File()) c.exportMidi (fc.getResult().withFileExtension (".mid"));
    });
}

// Several exports in one go (decision 0041): chosen with ticks, into a folder.
void MainView::exportBatch()
{
    kf::ui::Question w ("Export Several at Once", "Exports the loop range if the loop is on, otherwise the whole song. Files are named after the song.");
    w.addTick ("The Mix as WAV", true, 300);
    w.addTick ("The Mix as MP3 (320 kb/s)", true, 300);
    w.addTick ("Every Track as WAV", false, 300);
    w.addTick ("The MIDI", false, 300);
    w.addTick ("The Mix at -14 LUFS (for streaming)", false, 300);
    auto* kept = settings();
    exportTick (w, "Record the Tail", kept->getBoolValue ("exportTail", true));
    exportTick (w, "Export the Second Pass", kept->getBoolValue ("exportSecondPass", false));
    w.addButton (ui::u8 ("Choose the Folder\xe2\x80\xa6"), 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this] (int r, const kf::ui::Question& asked)
    {
        Controller::Batch b;
        b.ringOut = asked.ticked ("Record the Tail");
        b.secondPass = asked.ticked ("Export the Second Pass");
        if (r == 1)
            if (auto* st = settings()) { st->setValue ("exportTail", b.ringOut); st->setValue ("exportSecondPass", b.secondPass); }
        b.mixWav = asked.ticked ("The Mix as WAV");
        b.mixMp3 = asked.ticked ("The Mix as MP3 (320 kb/s)");
        b.stems = asked.ticked ("Every Track as WAV");
        b.midi = asked.ticked ("The MIDI");
        b.loudness = asked.ticked ("The Mix at -14 LUFS (for streaming)") ? -14.0 : 0.0;
        if (r != 1) return;
        chooser.open ({ kf::ui::FilePanel::Kind::folder, "Choose where the exports go", own (c.projectFolder()) }, [this, b] (const kf::ui::FilePanel::Chosen& fc)
        {
            if (! fc.getResult().isDirectory()) return;
            const kf::String song = c.hasPlace() ? c.file.getFileNameWithoutExtension() : kf::String ("Mix");
            c.say ("Exporting" + ui::u8 ("\xe2\x80\xa6"));
            c.exportBatch (fc.getResult().getChildFile (song + " " + kf::Time::now().formatted ("%Y-%m-%d %H.%M")), b);
        });
    });
}

// File > Export... (0181) and File > Import... (0189): every export, and every import,
// in one window, in groups, instead of a long run of the File menu. A button closes it
// and starts that one, which asks what it asked before.
namespace
{
// Kalibre's own view (kf::ui, 0197, layer 2), its buttons and tick Kalibre's own (layer 4).
struct Choices : kf::ui::View
{
    struct Group { const char* heading; std::vector<std::pair<const char*, int>> choices; };
    // A tick beside one of the buttons (the last of its group, so the row's other half is free).
    struct Tick { int beside = 0; const char* name = ""; const char* tip = ""; bool on = false; std::function<void (bool)> changed; };
    static constexpr int columnWidth = 230, rowHeight = theme::controlHeight, headingHeight = 26, gap = 8;

    Choices (std::vector<Group> g, std::function<void (int)> choose, Tick t, std::set<int> dimmed = {})
        : groups (std::move (g)), tickSpec (std::move (t))
    {
        for (auto& grp : groups)
            for (auto& [name, code] : grp.choices)
            {
                auto* b = buttons.add (new kf::ui::Button (kf::String (name)));
                b->onClick = [choose, code = code] { choose (code); };
                b->setEnabled (dimmed.count (code) == 0);
                add (*b);
            }
        if (tickSpec.beside != 0)
        {
            tick.setButtonText (ui::u8 (tickSpec.name));
            tick.setToggleState (tickSpec.on, false);
            tick.setTooltip (ui::u8 (tickSpec.tip));
            tick.onClick = [this] { if (tickSpec.changed) tickSpec.changed (tick.getToggleState()); };
            tick.setVisible (true);
            add (tick);
        }
        int h = 0;
        for (auto& grp : groups) h += headingHeight + (int) ((grp.choices.size() + 1) / 2) * (rowHeight + gap);
        setSize (2 * columnWidth + gap, h + rowHeight);
    }

    void resized() override
    {
        int y = 0, i = 0;
        headings.clear();
        for (auto& grp : groups)
        {
            headings.push_back ({ grp.heading, y });
            y += headingHeight;
            for (size_t k = 0; k < grp.choices.size(); ++k, ++i)
            {
                const int col = (int) (k % 2);
                buttons[i]->setBounds (col * (columnWidth + gap), y, columnWidth, rowHeight);
                if (col == 1 || k + 1 == grp.choices.size()) y += rowHeight + gap;
                if (tickSpec.beside != 0 && grp.choices[k].second == tickSpec.beside)   // the tick sits beside its button
                    tick.setBounds (columnWidth + gap, (int) buttons[i]->bounds().y, columnWidth, rowHeight);
            }
        }
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setFont (kf::draw::ofHeight (theme::smallPoints, { 0, true }));   // JUCE's FontOptions (11, bold): 11 high, not 11 points
        for (auto& [name, y] : headings)
        {
            g.setColour (theme::textOnRaised);   // 7.8:1 on a raised panel
            g.drawText (name, 0, y + 4, getWidth(), headingHeight - 6, kf::draw::bottomLeft);
            g.setColour (theme::rule);
            g.fillRect (0, y + headingHeight - 2, getWidth(), 1);
        }
    }

    std::vector<Group> groups;
    Tick tickSpec;
    kf::OwnedArray<kf::ui::Button> buttons;
    theme::TickBox tick;
    std::vector<std::pair<const char*, int>> headings;
};
}

void MainView::exportChoices()
{
    kf::ui::Question w ("Export", "Choose a format.");
    std::vector<Choices::Group> groups {
        { "The Mix",            { { "The Mix\xe2\x80\xa6", 1 }, { "For Streaming (-14 LUFS)\xe2\x80\xa6", 2 },
                                  { "For Apple Music (-16 LUFS)\xe2\x80\xa6", 3 }, { "For Broadcast (-23 LUFS)\xe2\x80\xa6", 4 } } },
        { "Tracks and Notes",   { { "Every Track\xe2\x80\xa6", 5 }, { "MIDI\xe2\x80\xa6", 6 }, { "MusicXML\xe2\x80\xa6", 7 } } },
        { "For Other Programs", { { "A DAWproject\xe2\x80\xa6", 8 }, { "A DAWproject for Cubase\xe2\x80\xa6", 12 }, { "Final Cut XML\xe2\x80\xa6", 9 } } },
        { "In One Go",          { { "Several at Once\xe2\x80\xa6", 10 }, { "The Export Queue\xe2\x80\xa6", 11 } } } };
    Choices::Tick clean { 7, "Clean Up MusicXML's Timing",
                          "Clean Up MusicXML's Timing: written beat by beat, straight or triplets as played nearer, with the CC1 line's dynamics. Off: as played, squared to 1/32s.",
                          c.cleanMusicXml, [this] (bool on) { c.cleanMusicXml = on; c.storeEditingChoices(); } };
    w.addView (std::make_shared<Choices> (std::move (groups), w.closer(), std::move (clean)));
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this] (int r, const kf::ui::Question&)
    {
        switch (r)
        {
            case 1:  exportAudio (false); break;
            case 2:  exportAudio (false, -14.0); break;
            case 3:  exportAudio (false, -16.0); break;
            case 4:  exportAudio (false, -23.0); break;
            case 5:  exportAudio (true); break;
            case 6:  exportMidi(); break;
            case 7:  exportMusicXml(); break;
            case 8:  exportDawProject (dawproject::Program::others); break;
            case 9:  exportFinalCut(); break;
            case 10: exportBatch(); break;
            case 11: orchestra::exportQueue (c, chooser); break;   // 0165
            case 12: exportDawProject (dawproject::Program::cubase); break;
            default: break;
        }
    });
}

void MainView::importChoices()
{
    kf::ui::Question w ("Import", "Choose a format.");
    std::vector<Choices::Group> groups {
        { "Audio and Notes",      { { "Audio or MIDI\xe2\x80\xa6", 1 }, { "MusicXML\xe2\x80\xa6", 2 } } },
        { "From Other Programs",  { { "A DAWproject as a New Song\xe2\x80\xa6", 3 }, { "Final Cut XML\xe2\x80\xa6", 4 },
                                    { "DAWproject Tracks\xe2\x80\xa6", 5 } } },
        { "Video",                { { "Video\xe2\x80\xa6", 6 } } } };
    Choices::Tick off { 5, "Bring Them In Turned Off",
                        "DAWproject Tracks: their plug-ins not loaded, so a big template takes no memory or processor time; their settings kept. "
                        "Choose tracks and Track > Activate Plug-ins to hear them.",
                        c.importTurnedOff, [this] (bool on) { c.importTurnedOff = on; c.storeEditingChoices(); } };
    w.addView (std::make_shared<Choices> (std::move (groups), w.closer(), std::move (off)));
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this] (int r, const kf::ui::Question&)
    {
        switch (r)
        {
            case 1: importFiles(); break;
            case 2: importMusicXml(); break;
            case 3: openDawProject(); break;
            case 4: importFinalCut(); break;
            case 5: importDawProjectTracks(); break;
            case 6: importVideo(); break;
            default: break;
        }
    });
}

void MainView::importMusicXml()
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Import a score: each part becomes a track", own (kf::File::getSpecialLocation (kf::File::userDocumentsDirectory)), "*.musicxml;*.xml;*.mxl" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult().existsAsFile()) c.importMusicXml (fc.getResult());
    });
}

void MainView::openDawProject()
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Open a song from Bitwig, Studio One, Cubase or another program, as a new song", own (kf::File::getSpecialLocation (kf::File::userDocumentsDirectory)), "*.dawproject" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult().existsAsFile()) checkSaved ([this, f = fc.getResult()] { c.importDawProject (f); });
    });
}

// Several at once, turned off or on as the Import window's tick says (0188, 0189).
void MainView::importDawProjectTracks()
{
    const bool off = c.importTurnedOff;
    chooser.open ({ kf::ui::FilePanel::Kind::open, kf::String (off ? "Choose one or more DAWprojects: their tracks are added to this song, turned off"
                                                        : "Choose one or more DAWprojects: their tracks are added to this song"), own (kf::File::getSpecialLocation (kf::File::userDocumentsDirectory)), "*.dawproject", true },
                          [this, off] (const kf::ui::FilePanel::Chosen& fc)
    {
        std::vector<kf::File> files;
        for (auto& f : fc.getResults()) if (f.existsAsFile()) files.push_back (f);
        if (! files.empty()) c.importDawProjectTracks (files, off);
    });
}

void MainView::importFinalCut()
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Import a Final Cut XML", own (kf::File::getSpecialLocation (kf::File::userHomeDirectory)), "*.xml;*.fcpxml" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult().existsAsFile()) c.importXml (fc.getResult());
    });
}

void MainView::importVideo()
{
    chooser.open ({ kf::ui::FilePanel::Kind::open, "Import a video", own (kf::File::getSpecialLocation (kf::File::userMoviesDirectory)), "*.mov;*.mp4;*.m4v" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult().existsAsFile()) c.importVideo (fc.getResult(), c.cursor);
    });
}

void MainView::exportMusicXml()
{
    chooser.open ({ kf::ui::FilePanel::Kind::save, "Export the notes as MusicXML, for Dorico, MuseScore, Sibelius or Finale", own (c.projectFolder().getChildFile (songName() + ".musicxml")), "*.musicxml" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() != kf::File()) c.exportMusicXml (fc.getResult().withFileExtension (".musicxml"));
    });
}

void MainView::exportDawProject (dawproject::Program program)
{
    // Each with a name of its own, so one doesn't replace the other.
    const bool cubase = program == dawproject::Program::cubase;
    chooser.open ({ kf::ui::FilePanel::Kind::save, kf::String (cubase ? "Export the song as a DAWproject for Cubase" : "Export the song as a DAWproject, for Bitwig, Studio One and others but Cubase"), own (c.projectFolder().getChildFile (songName() + (cubase ? " for Cubase.dawproject" : ".dawproject"))), "*.dawproject" }, [this, program] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() != kf::File()) c.exportDawProject (fc.getResult().withFileExtension (".dawproject"), program);
    });
}

void MainView::exportFinalCut()
{
    chooser.open ({ kf::ui::FilePanel::Kind::save, "Export the audio clips as Final Cut XML", own (c.projectFolder().getChildFile (songName() + ".xml")), "*.xml" }, [this] (const kf::ui::FilePanel::Chosen& fc)
    {
        if (fc.getResult() != kf::File()) c.exportXml (fc.getResult().withFileExtension (".xml"));
    });
}

// The song's details, written into every export (decision 0041).
void MainView::songDetails()
{
    const auto& m = c.project.metadata;
    kf::ui::Question w ("Song Details", "Added to exported audio files.");
    w.addText ("title", own (kf::String (m.title)), "Title");
    w.addText ("artist", own (kf::String (m.artist)), "Artist");
    w.addText ("album", own (kf::String (m.album)), "Album");
    w.addText ("year", own (m.year > 0 ? kf::String (m.year) : kf::String()), "Year");
    w.addText ("track", own (m.trackNumber > 0 ? kf::String (m.trackNumber) : kf::String()), "Track Number");
    w.addText ("genre", own (kf::String (m.genre)), "Genre");
    w.addText ("isrc", own (kf::String (m.isrc)), "ISRC");
    w.addText ("comment", own (kf::String (m.comment)), "Comment");
    w.addButton ("Keep", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this] (int r, const kf::ui::Question& asked)
    {
        if (r != 1) return;
        Metadata m;
        m.title = asked.text ("title").trim().toStdString();
        m.artist = asked.text ("artist").trim().toStdString();
        m.album = asked.text ("album").trim().toStdString();
        m.year = asked.text ("year").getIntValue();
        m.trackNumber = asked.text ("track").getIntValue();
        m.genre = asked.text ("genre").trim().toStdString();
        m.isrc = asked.text ("isrc").trim().toStdString();
        m.comment = asked.text ("comment").trim().toStdString();
        c.apply ("Song Details", [m] (Project& p) { p.metadata = m; });
    });
}

} // namespace kal
