#include "MainComponent.h"
#include "DrawJuce.h"
#include "UiJuce.h"
#include "OwnTypes.h"
#include "Folders.h"
#include "FilePanels.h"
#include "OrchestraDialogs.h"

#include <set>

namespace kal
{
using namespace juce;

static ApplicationProperties& settingsStore()
{
    static ApplicationProperties p;
    static bool made = false;
    if (! made)
    {
        PropertiesFile::Options o;
        o.applicationName = "Kalibre";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        o.folderName = "Kalibre";
        // Moved for a test or the benchmark (0191): the whole path, which JUCE takes as it is.
        // (Unmoved, Linux keeps this one file in ~/Kalibre, not ~/.config/Kalibre: as it always has.)
        if (kf::folders::movedTo() != juce::File()) o.folderName = kf::folders::support().getFullPathName();
        p.setStorageParameters (o);
        made = true;
    }
    return p;
}

MainComponent::MainComponent (Controller& ctrl) : c (ctrl), top (ctrl), transport (ctrl), arrange (ctrl), lower (ctrl), browser (ctrl), surfaces (ctrl)
{
    ui::setHost (this);
    ui::setQuestionsBelow (&top);
    ui::placeFilePanelsAtTop();   // Open and Save near the top, over plug-ins' windows
    // The graphics card made ready once the window is up, not on the first heavy
    // frame (its shaders compiled: 30 ms or so, 0196 layer 6).
    CardDrawing::getReady();
    // An export counts up in the message line as it's written (the UAT).
    c.onExportProgress = [this, shownPercent = -1] (float p) mutable
    {
        const int percent = jlimit (0, 100, (int) (p * 100.0f));
        if (percent == shownPercent) return;
        shownPercent = percent == 100 ? -1 : percent;
        c.say ("Exporting" + kf::String (ui::u8 ("\xe2\x80\xa6 ")) + kf::String (percent) + "%", false, false, false);   // not a line each in the activity log
        top->showNow();
    };
    // The top bar's timer (0091): the mouse moving or clicking in any of Kalibre's
    // windows is someone there; over another app, it isn't.
    Desktop::getInstance().addGlobalMouseListener (&activity);
    addAndMakeVisible (top);
    top->onLayout = [this] { resized(); };
    addAndMakeVisible (transport);
    transport->onMenu = [this] { top->showMenu(); };
    c.onRandomSong = [this] (bool addTo) { randomSong (addTo); };
    c.soundsIndex = [this] { return &library().scanner().index(); };
    addAndMakeVisible (arrange);
    addAndMakeVisible (lower);
    addChildComponent (browser);
   #if ! JUCE_MAC
    menuBar = std::make_unique<MenuBarComponent> (this);
    addAndMakeVisible (*menuBar);
   #endif
    if (auto* s = settingsStore().getUserSettings())
    {
        lowerHeight = s->getIntValue ("lowerHeight", defaultLowerHeight);
        lowerShown = s->getBoolValue ("lowerShown", true);
        browserWidth = s->getIntValue ("browserWidth", defaultBrowserWidth);
        browserShown = s->getBoolValue ("browser", false);
        {
            // The Plug-ins tab's headings as they were left, folded or open (0138).
            const auto shut = s->getValue ("pluginHeadingsShut");
            browser->setShutHeadings ({ shut.contains ("0"), shut.contains ("1"), shut.contains ("2") });
            browser->showPictures (s->getBoolValue ("pluginPictures", true));
        }
        c.zeroCrossings = s->getBoolValue ("zeroCrossings", false);
        c.workClock.setAwayMinutes (s->getIntValue ("awayMinutes", 3));
        c.hiddenInTopBar.addTokens (s->getValue ("hiddenInTopBar"), "|", {});
        c.hiddenInTopBar.removeEmptyStrings();
        c.cpuEverySeconds = jlimit (1, 5, s->getIntValue ("cpuEverySeconds", 2));
        c.arrangeGrid = jmax<Tick> (PPQ / 32, (Tick) s->getIntValue ("arrangeGrid", PPQ / 4));
        c.followPages = s->getBoolValue ("followPages", false);
        c.engine.setParallel (s->getBoolValue ("everyCore", true));   // decision 0078
        setTextSize ((float) s->getDoubleValue ("textSize", 1.0));
        theme::usePalette (s->getIntValue ("theme", 0));   // View > Themes (0132)
    }
    browser.setVisible (browserShown);
    lower.setVisible (lowerShown);
    shownZoneTab = c.zoneTab;
    setWantsKeyboardFocus (true);
    setTitle ("Kalibre");
    registerKeys();
    c.onShowPluginManager = [this] { showPluginManager(); };
    c.onShowArticulationManager = [this] { showArticulationManager(); };
    browser->library().onEditFolders = [this] { showLibraryFolders(); };
    c.addChangeListener (this);
    setSize (1440, 900);
}

MainComponent::~MainComponent()
{
    top->onSecret = nullptr;
    battlePass.reset();   // its script saves as it goes, while the song is still here
    Desktop::getInstance().removeGlobalMouseListener (&activity);
    c.onRandomSong = nullptr;
    c.soundsIndex = nullptr;
    c.keys.all().clear();   // their actions point at this window
    c.onShowPluginManager = nullptr;
    c.onShowArticulationManager = nullptr;
    pluginWindow.reset();
    articulationWindow.reset();
    libraryWindow.reset();
    c.removeChangeListener (this);
    if (auto* s = settingsStore().getUserSettings())
    {
        s->setValue ("lowerHeight", lowerHeight);
        s->setValue ("lowerShown", lowerShown);
        s->setValue ("browserWidth", browserWidth);
        s->setValue ("browser", browserShown);
        {
            kf::String shut;
            const auto h = browser->shutHeadings();
            for (int i = 0; i < 3; ++i) if (h[(size_t) i]) shut << i;
            s->setValue ("pluginHeadingsShut", toJuce (shut));
            s->setValue ("pluginPictures", browser->picturesShown());
        }
        s->setValue ("zeroCrossings", c.zeroCrossings);
        s->setValue ("awayMinutes", (int) std::lround (c.workClock.awayAfter / 60.0));
        s->setValue ("hiddenInTopBar", c.hiddenInTopBar.joinIntoString ("|"));
        s->setValue ("cpuEverySeconds", c.cpuEverySeconds);
        s->setValue ("arrangeGrid", (int) c.arrangeGrid);
        s->setValue ("followPages", c.followPages);
        s->setValue ("everyCore", c.engine.isParallel());
        s->setValue ("textSize", (double) theme::scale());
        s->setValue ("theme", theme::currentPalette());
        settingsStore().saveIfNeeded();
        settingsStore().closeFiles();
    }
    ui::setHost (nullptr);
    ui::setQuestionsBelow (nullptr);
}

void MainComponent::changeListenerCallback (ChangeBroadcaster*)
{
    // Shut, the lower zone opens when one of its tabs is asked for (a key, a menu, a new plug-in).
    if (c.zoneTab != shownZoneTab)
    {
        shownZoneTab = c.zoneTab;
        if (! lowerShown) showLowerZone();
    }
    if (auto* w = findParentComponentOfClass<DocumentWindow>())
        w->setName ((c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : juce::String ("Untitled")) + (c.dirty ? ui::u8 (" \xe2\x80\x94 Edited") : juce::String()));
    resized();
}

void MainComponent::showBrowser (Browser::Tab tab)
{
    browserShown = true;
    browser.setVisible (true);
    browser->showTab (tab);
    resized();
}

// Settings may have a window of their own (decision 0002, amended); the
// plug-ins are managed in one (decision 0047).
void MainComponent::showPluginManager()
{
    if (! pluginWindow)
    {
        pluginWindow = std::make_unique<PluginManagerWindow> (c);
        if (auto* top = getTopLevelComponent()) pluginWindow->centreAroundComponent (top, pluginWindow->getWidth(), pluginWindow->getHeight());
    }
    if (auto* view = pluginWindow->manager) view->refresh();
    pluginWindow->setVisible (true);
    pluginWindow->toFront (true);
}

void MainComponent::showLibraryFolders()
{
    if (! libraryWindow)
    {
        libraryWindow = std::make_unique<LibraryFoldersWindow> (browser->library());
        if (auto* top = getTopLevelComponent()) libraryWindow->centreAroundComponent (top, libraryWindow->getWidth(), libraryWindow->getHeight());
    }
    libraryWindow->view().refresh();
    libraryWindow->setVisible (true);
    libraryWindow->toFront (true);
}

void MainComponent::startBattlePass (int afterMs)
{
    // A few seconds after Kalibre opens: making its fonts takes a moment, which opening shouldn't wait for.
    Component::SafePointer<MainComponent> safe (this);
    auto start = [safe]
    {
        if (safe == nullptr || safe->battlePass) return;
        safe->battlePass = std::make_unique<BattlePass> (safe->c);
        safe->top->onSecret = [p = safe.getComponent()] { if (p->battlePass) p->battlePass->show(); };
    };
    if (afterMs <= 0) start();
    else Timer::callAfterDelay (afterMs, start);
}

void MainComponent::firstRun()
{
    // Which folders to look in for sounds, asked once (decision 0094).
    browser->library().askOnFirstRun ([this] { showBrowser (Browser::Tab::Files); });
}

void MainComponent::showArticulationManager()
{
    if (! articulationWindow)
    {
        articulationWindow = std::make_unique<ArticulationManagerWindow> (c);
        if (auto* top = getTopLevelComponent()) articulationWindow->centreAroundComponent (top, articulationWindow->getWidth(), articulationWindow->getHeight());
    }
    articulationWindow->view().refresh();
    articulationWindow->setVisible (true);
    articulationWindow->toFront (true);
}

void MainComponent::setTheme (int index)
{
    theme::usePalette (index);
    resized();
    repaint();
    c.say ("Theme: " + kf::String (theme::palettes()[(size_t) theme::currentPalette()].name) + ".");
}

void MainComponent::setTextSize (float s)
{
    theme::setScale (s);
    sendLookAndFeelChange();
    resized();
    repaint();
}

Rectangle<int> MainComponent::dividerArea() const
{
    // Shut, the zone leaves a bar along the bottom to open it again from (0094).
    if (! lowerShown) return { arrange.getX(), transport.getY() - theme::px (6), getWidth() - arrange.getX(), theme::px (6) };
    return { lower.getX(), lower.getY() - theme::px (6), lower.getWidth(), theme::px (6) };
}

void MainComponent::showLowerZone()
{
    lowerShown = true;
    lower.setVisible (true);
    resized();
    repaint();
}

void MainComponent::hideLowerZone()
{
    lowerShown = false;
    lower.setVisible (false);
    resized();
    repaint();
}

void MainComponent::paint (Graphics& g)
{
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
        g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre (d.getCentre().toFloat().translated ((float) i * 6.0f, 0.0f)));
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
        g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre (browserHandle().getCentre().toFloat().translated (0.0f, (float) i * 6.0f)));
}

void MainComponent::resized()
{
    auto r = getLocalBounds();
    if (menuBar) menuBar->setBounds (r.removeFromTop (theme::px (24)));
    top.setBounds (r.getX(), r.getY(), r.getWidth(), 1);
    top.setBounds (r.removeFromTop (top->preferredHeight()));
    // The transport, along the bottom under everything (asked for, 0095).
    transport.setBounds (r.removeFromBottom (transport->preferredHeight()));
    if (browserShown)
    {
        // Its width is the musician's: drag its edge (decision 0094).
        browser.setBounds (r.removeFromLeft (jlimit (theme::px (240), jmax (theme::px (240), r.getWidth() / 2), browserWidth)));
        r.removeFromLeft (theme::px (5));
    }
    else r.removeFromLeft (theme::px (6));   // the bar it's opened again from
    // The zone keeps the height it was given; only what's shown is limited by the window.
    if (lowerShown)
    {
        const int zone = jlimit (theme::px (120), jmax (theme::px (120), r.getHeight() - theme::px (160)), lowerHeight);
        lower.setBounds (r.removeFromBottom (zone));
    }
    r.removeFromBottom (theme::px (6));   // the divider, or shut, the bar
    arrange.setBounds (r);
}

Rectangle<int> MainComponent::browserHandle() const
{
    const int y = top.getBottom();
    if (! browserShown) return { 0, y, theme::px (6), transport.getY() - y };
    return { browser.getRight(), browser.getY(), theme::px (5), browser.getHeight() };
}

void MainComponent::mouseMove (const MouseEvent& e)
{
    setMouseCursor (dividerArea().expanded (0, 2).contains (e.getPosition()) ? MouseCursor::UpDownResizeCursor
                    : browserHandle().contains (e.getPosition()) ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}

void MainComponent::mouseDown (const MouseEvent& e)
{
    draggingDivider = dividerArea().expanded (0, 2).contains (e.getPosition());
    draggingBrowserEdge = ! draggingDivider && browserHandle().contains (e.getPosition());
    browserWasShown = browserShown;
    browserDragMoved = false;
    lowerWasShown = lowerShown;
    lowerDragMoved = false;
    dragStartHeight = lowerShown ? lower.getHeight() : 0;
    dragStartWidth = browserShown ? browser.getWidth() : 0;
}

void MainComponent::mouseUp (const MouseEvent&)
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
void MainComponent::mouseDoubleClick (const MouseEvent& e)
{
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

void MainComponent::mouseDrag (const MouseEvent& e)
{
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
            browserWidth = jlimit (least, jmax (least, getWidth() / 2), wanted);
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
        lowerHeight = jlimit (least, jmax (least, getHeight() - theme::px (300)), wanted);
        lowerShown = true;
        lower.setVisible (true);
    }
    resized();
    repaint();
}

//==============================================================================

bool MainComponent::keyPressed (const KeyPress& k)
{
    c.noteActivity();   // a key is someone there (0091)
    // Step input takes the numbers while it's on (decision 0076).
    if (c.stepInput && ! k.getModifiers().isCommandDown() && ! k.getModifiers().isCtrlDown() && ! k.getModifiers().isAltDown())
    {
        int digit = -1;
        const auto ch = k.getTextCharacter();
        if (ch >= '0' && ch <= '9') digit = (int) (ch - '0');
        else if (k.getKeyCode() >= '0' && k.getKeyCode() <= '9') digit = k.getKeyCode() - '0';
        else if (k.getKeyCode() >= KeyPress::numberPad0 && k.getKeyCode() <= KeyPress::numberPad9) digit = k.getKeyCode() - KeyPress::numberPad0;
        if (digit >= 0 && c.stepDigit (digit)) return true;
        // The - key (or the keypad's): a rest.
        if ((ch == '-' || k.getKeyCode() == '-' || k.getKeyCode() == KeyPress::numberPadSubtract) && c.stepRest()) return true;
    }
    // Every key is the user's to change (decision 0045), in Help > Keys...
    return c.keys.handle (uikf::toKf (k).withoutCharacter());
}

juce::File MainComponent::workspacesFolder() const
{
    auto f = c.scriptsFolder().getParentDirectory().getChildFile ("Workspaces");
    f.createDirectory();
    return f;
}

bool MainComponent::saveWorkspace (const juce::String& name)
{
    DynamicObject::Ptr o = new DynamicObject();
    o->setProperty ("browser", browserShown);
    o->setProperty ("browserTab", (int) browser->shownTab());
    o->setProperty ("lowerHeight", lowerHeight);
    o->setProperty ("lowerShown", lowerShown);
    o->setProperty ("browserWidth", browserWidth);
    o->setProperty ("zoneTab", (int) c.zoneTab);
    o->setProperty ("editor", (int) c.editor);
    o->setProperty ("textSize", (double) theme::scale());
    o->setProperty ("chordLane", c.showChordLane);
    o->setProperty ("tempoLane", c.showTempoLane);
    o->setProperty ("sectionLane", c.showSectionLane);
    o->setProperty ("follow", c.followPlayback);
    o->setProperty ("zoom", arrange.timeline.pixelsPerTick);
    const auto f = workspacesFolder().getChildFile (juce::File::createLegalFileName (name) + ".json");
    if (! f.replaceWithText (JSON::toString (var (o.get())))) { c.say ("The workspace couldn't be saved.", true); return false; }
    c.say ("Saved the workspace " + name.quoted() + ": View > Workspaces brings it back.");
    return true;
}

bool MainComponent::loadWorkspace (const juce::File& f)
{
    const auto v = JSON::parse (f.loadFileAsString());
    if (! v.isObject()) return false;
    browserShown = (bool) v.getProperty ("browser", browserShown);
    browser.setVisible (browserShown);
    browser->showTab (Browser::tabFromNumber ((int) v.getProperty ("browserTab", 0)));
    lowerHeight = (int) v.getProperty ("lowerHeight", lowerHeight);
    lowerShown = (bool) v.getProperty ("lowerShown", true);
    lower.setVisible (lowerShown);
    browserWidth = (int) v.getProperty ("browserWidth", browserWidth);
    {
        // A workspace saved with the clip launcher showing (3, taken out, 0098) opens on Devices.
        const int tab = (int) v.getProperty ("zoneTab", 0);
        c.zoneTab = tab == 1 || tab == 2 || tab == 4 || tab == 5 ? (ZoneTab) tab : ZoneTab::Devices;
    }
    c.editor = (EditorKind) jlimit (0, 4, (int) v.getProperty ("editor", 0));
    c.showChordLane = (bool) v.getProperty ("chordLane", c.showChordLane);
    c.showTempoLane = (bool) v.getProperty ("tempoLane", c.showTempoLane);
    c.showSectionLane = (bool) v.getProperty ("sectionLane", c.showSectionLane);
    c.followPlayback = (bool) v.getProperty ("follow", c.followPlayback);
    const double zoom = (double) v.getProperty ("zoom", 0.0);
    if (zoom > 0) arrange.timeline.pixelsPerTick = zoom;
    setTextSize ((float) (double) v.getProperty ("textSize", (double) theme::scale()));
    c.viewChanged();
    c.say ("The workspace " + f.getFileNameWithoutExtension().quoted() + ".");
    return true;
}

void MainComponent::importFiles()
{
    chooser = std::make_unique<FileChooser> ("Import", juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.mid;*.midi");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [this] (const FileChooser& fc)
    {
        Id track = c.focusTrack;
        for (auto& f : fc.getResults()) { c.importFile (f, track, c.cursor); track = 0; }
    });
}

void MainComponent::registerKeys()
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
    if (platform::linuxOs) keys.add ("quit", "Quit Kalibre", K ('q', cmd, 0), [] { JUCEApplication::getInstance()->systemRequestedQuit(); });
    if (! platform::macOs) keys.add ("redo2", "Redo (Ctrl+Y)", K ('y', cmd, 0), [this] { c.redo(); });   // Windows' and Linux's own (0129, 0139)
    keys.add ("save", "Save", K ('s', cmd, 0), [this] { saveFile(); });
    keys.add ("saveAs", "Save As", K ('s', cmd | shift, 0), [this] { c.file = juce::File(); saveFile(); });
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
        const int now = roundToInt (theme::scale() * 100.0f);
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
        keys.add (toJuce ("tool" + name.removeCharacters (" ")), toJuce ("Tool: " + name), i < 9 ? K ((juce_wchar) ('1' + i)) : K(),
                  [this, tool] { c.chooseToolEverywhere (tool); });
    }
    keys.file = settingsStore().getUserSettings() ? settingsStore().getUserSettings()->getFile().getSiblingFile ("Keys.json") : juce::File();
    keys.load();
}

//==============================================================================
void MainComponent::checkSaved (std::function<void()> then)
{
    if (! c.dirty) { then(); return; }
    auto* w = new AlertWindow ("Save the changes to this project?", "If you don't, they're lost.", MessageBoxIconType::NoIcon);
    w->addButton ("Save", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Don't Save", 2);
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([this, then] (int r)
    {
        if (r == 1) saveFile (then);
        else if (r == 2) then();
    }), true);
}

void MainComponent::openFile()
{
    checkSaved ([this]
    {
        chooser = std::make_unique<FileChooser> ("Open a project", c.projectFolder(), "*.kalibre");
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
        {
            if (fc.getResult().existsAsFile()) c.open (fc.getResult());
        });
    });
}

void MainComponent::saveFile (std::function<void()> then)
{
    if (c.file.existsAsFile())
    {
        if (c.save() && then) then();
        return;
    }
    chooser = std::make_unique<FileChooser> ("Save the project", c.projectFolder().getChildFile ("Untitled.kalibre"), "*.kalibre");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this, then] (const FileChooser& fc)
    {
        if (fc.getResult() == juce::File()) return;
        fc.getResult().getParentDirectory().createDirectory();
        if (c.saveAs (fc.getResult()) && then) then();
    });
}

// Record the Tail and Export the Second Pass (0097): asked before every export
// of audio, remembered for the next.
static ToggleButton* exportTick (AlertWindow* w, const kf::String& name, bool on)
{
    auto* b = new ToggleButton (toJuce (name));
    b->setName ({});   // the window would print its name again above it
    b->setTitle (toJuce (name));
    b->setToggleState (on, dontSendNotification);
    b->setSize (420, 24);
    w->addCustomComponent (b);
    return b;
}

static const char* tailHelp = "Record the Tail: after the end nothing new plays, and what's still sounding (releases, reverbs, delays) "
                              "is recorded until it falls silent. Off: the file stops on the end.";
static const char* passHelp = "Export the Second Pass: the range is played through once unheard, then recorded the second time, "
                              "so what rings past its end is heard at its start: a loop that loops seamlessly.";

void MainComponent::exportAudio (bool stems, double loudnessTarget)
{
    auto* s = settingsStore().getUserSettings();
    const bool tailWas = s ? s->getBoolValue ("exportTail", true) : true;
    const bool passWas = s ? s->getBoolValue ("exportSecondPass", false) : false;
    auto* w = new AlertWindow (stems ? "Export Every Track" : "Export the Mix",
                               juce::String (c.project.loop.on ? "The loop range." : "The whole song.") + "\n\n" + tailHelp + "\n\n" + passHelp,
                               MessageBoxIconType::NoIcon);
    auto* tail = exportTick (w, "Record the Tail", tailWas);
    auto* pass = exportTick (w, "Export the Second Pass", passWas);
    w->addButton (ui::u8 ("Choose Where\xe2\x80\xa6"), 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([this, w, tail, pass, stems, loudnessTarget] (int r)
    {
        const bool ringOut = tail->getToggleState(), secondPass = pass->getToggleState();
        for (int i = w->getNumCustomComponents(); --i >= 0;) delete w->getCustomComponent (i);
        if (r != 1) return;
        if (auto* st = settingsStore().getUserSettings()) { st->setValue ("exportTail", ringOut); st->setValue ("exportSecondPass", secondPass); }
        exportAudioTo (stems, loudnessTarget, ringOut, secondPass);
    }), true);
}

void MainComponent::exportAudioTo (bool stems, double loudnessTarget, bool ringOut, bool secondPass)
{
    chooser = std::make_unique<FileChooser> (stems ? "Export every track" : "Export the mix",
                                             c.projectFolder().getChildFile ((c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : juce::String ("Mix")) + ".wav"),
                                             "*.wav;*.aiff;*.flac;*.mp3");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting,
                          [this, stems, loudnessTarget, ringOut, secondPass] (const FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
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
        if (o.format == "flac") o.bitDepth = 24;
        o.loudnessTarget = loudnessTarget;
        c.say ("Exporting" + kf::String (ui::u8 ("\xe2\x80\xa6")));
        // After the save panel has gone and the message shows, not inside its callback.
        MessageManager::callAsync ([safe = Component::SafePointer<MainComponent> (this), f, o, stems]
        {
            if (safe) safe->c.exportAudio (f, o, stems);
        });
    });
}

// The studio and the keys: settings windows of their own (they were the browser's tabs).
StudioWindow& MainComponent::showStudio()
{
    if (! studioWindow)
    {
        studioWindow = std::make_unique<StudioWindow> (c);
        if (auto* top = getTopLevelComponent()) studioWindow->centreAroundComponent (top, studioWindow->getWidth(), studioWindow->getHeight());
    }
    studioWindow->setVisible (true);
    studioWindow->toFront (true);
    return *studioWindow;
}

void MainComponent::showAgents()
{
    showStudio().showAgents();
}

KeysWindow& MainComponent::showKeys()
{
    if (! keysWindow)
    {
        keysWindow = std::make_unique<KeysWindow> (c.keys);
        if (auto* top = getTopLevelComponent()) keysWindow->centreAroundComponent (top, keysWindow->getWidth(), keysWindow->getHeight());
    }
    keysWindow->refresh();
    keysWindow->setVisible (true);
    keysWindow->toFront (true);
    return *keysWindow;
}

// The Random button (decision 0101): the song as it is kept or let go of, then a new one by chance.
void MainComponent::randomSong (bool addTo)
{
    const auto seed = (unsigned) Random::getSystemRandom().nextInt (1 << 30) + 1u;
    // Added to this song (Shift-click, 0119): nothing is lost, so nothing to ask.
    if (addTo) { c.randomSong (library().scanner().index(), seed, true); showLowerZone(); return; }
    checkSaved ([this, seed]
    {
        c.randomSong (library().scanner().index(), seed);
        showLowerZone();
    });
}

void MainComponent::exportMidi()
{
    chooser = std::make_unique<FileChooser> ("Export MIDI", c.projectFolder().getChildFile ("Song.mid"), "*.mid");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
    {
        if (fc.getResult() != juce::File()) c.exportMidi (fc.getResult().withFileExtension (".mid"));
    });
}

// Several exports in one go (decision 0041): chosen with ticks, into a folder.
void MainComponent::exportBatch()
{
    auto* w = new AlertWindow ("Export Several at Once", "Into one folder, named after the song. The loop range when it's on, otherwise the whole song.", MessageBoxIconType::NoIcon);
    auto tick = [w] (const kf::String& name, bool on)
    {
        auto* b = new ToggleButton (toJuce (name));
        b->setName ({});   // the window would print its name again above it
        b->setTitle (toJuce (name));
        b->setToggleState (on, dontSendNotification);
        b->setSize (300, 24);
        w->addCustomComponent (b);
        return b;
    };
    auto* wav = tick ("The Mix as WAV", true);
    auto* mp3 = tick ("The Mix as MP3 (320 kb/s)", true);
    auto* stems = tick ("Every Track as WAV", false);
    auto* midi = tick ("The MIDI", false);
    auto* loud = tick ("The Mix at -14 LUFS (for streaming)", false);
    auto* settings = settingsStore().getUserSettings();
    auto* tail = exportTick (w, "Record the Tail", settings ? settings->getBoolValue ("exportTail", true) : true);
    auto* pass = exportTick (w, "Export the Second Pass", settings ? settings->getBoolValue ("exportSecondPass", false) : false);
    w->addButton (ui::u8 ("Choose the Folder\xe2\x80\xa6"), 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([this, w, wav, mp3, stems, midi, loud, tail, pass] (int r)
    {
        Controller::Batch b;
        b.ringOut = tail->getToggleState();
        b.secondPass = pass->getToggleState();
        if (r == 1)
            if (auto* st = settingsStore().getUserSettings()) { st->setValue ("exportTail", b.ringOut); st->setValue ("exportSecondPass", b.secondPass); }
        b.mixWav = wav->getToggleState();
        b.mixMp3 = mp3->getToggleState();
        b.stems = stems->getToggleState();
        b.midi = midi->getToggleState();
        b.loudness = loud->getToggleState() ? -14.0 : 0.0;
        for (int i = w->getNumCustomComponents(); --i >= 0;) delete w->getCustomComponent (i);
        if (r != 1) return;
        chooser = std::make_unique<FileChooser> ("Choose where the exports go", c.projectFolder());
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this, b] (const FileChooser& fc)
        {
            if (! fc.getResult().isDirectory()) return;
            const kf::String song = c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : kf::String ("Mix");
            c.say ("Exporting" + kf::String (ui::u8 ("\xe2\x80\xa6")));
            c.exportBatch (fc.getResult().getChildFile (toJuce (song) + " " + Time::getCurrentTime().formatted ("%Y-%m-%d %H.%M")), b);
        });
    }), true);
}

// File > Export... (0181) and File > Import... (0189): every export, and every import,
// in one window, in groups, instead of a long run of the File menu. A button closes it
// and starts that one, which asks what it asked before.
namespace
{
// Kalibre's own view (kf::ui, 0197, layer 2), its buttons JUCE's inside it.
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
                auto* b = buttons.add (new TextButton (ui::u8 (name)));
                b->onClick = [choose, code = code] { choose (code); };
                b->setEnabled (dimmed.count (code) == 0);
                jucePart.add (*b);
            }
        if (tickSpec.beside != 0)
        {
            tick.setButtonText (tickSpec.name);
            tick.setToggleState (tickSpec.on, dontSendNotification);
            tick.setTooltip (tickSpec.tip);
            tick.onClick = [this] { if (tickSpec.changed) tickSpec.changed (tick.getToggleState()); };
            jucePart.add (tick);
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
                    tick.setBounds (columnWidth + gap, buttons[i]->getY(), columnWidth, rowHeight);
            }
        }
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setFont (FontOptions (theme::smallPoints, Font::bold));
        for (auto& [name, y] : headings)
        {
            g.setColour (theme::textOnRaised);   // 7.8:1 on a raised panel
            g.drawText (name, 0, y + 4, getWidth(), headingHeight - 6, Justification::bottomLeft);
            g.setColour (theme::rule);
            g.fillRect (0, y + headingHeight - 2, getWidth(), 1);
        }
    }

    std::vector<Group> groups;
    Tick tickSpec;
    OwnedArray<TextButton> buttons;
    ToggleButton tick;
    std::vector<std::pair<const char*, int>> headings;
    uikf::JuceChildren jucePart { *this };   // last: lets go of the buttons first
};
}

void MainComponent::exportChoices()
{
    auto* w = new AlertWindow ("Export", "Choose what to export: each asks where it goes.", MessageBoxIconType::NoIcon);
    std::vector<Choices::Group> groups {
        { "The Mix",            { { "The Mix\xe2\x80\xa6", 1 }, { "For Streaming (-14 LUFS)\xe2\x80\xa6", 2 },
                                  { "For Apple Music (-16 LUFS)\xe2\x80\xa6", 3 }, { "For Broadcast (-23 LUFS)\xe2\x80\xa6", 4 } } },
        { "Tracks and Notes",   { { "Every Track\xe2\x80\xa6", 5 }, { "MIDI\xe2\x80\xa6", 6 }, { "MusicXML\xe2\x80\xa6", 7 } } },
        { "For Other Programs", { { "A DAWproject\xe2\x80\xa6", 8 }, { "Final Cut XML\xe2\x80\xa6", 9 } } },
        { "In One Go",          { { "Several at Once\xe2\x80\xa6", 10 }, { "The Export Queue\xe2\x80\xa6", 11 } } } };
    Choices::Tick clean { 7, "Clean Up MusicXML's Timing",
                          "Clean Up MusicXML's Timing: written beat by beat, straight or triplets as played nearer, with the CC1 line's dynamics. Off: as played, squared to 1/32s.",
                          c.cleanMusicXml, [this] (bool on) { c.cleanMusicXml = on; c.storeEditingChoices(); } };
    w->addCustomComponent (new uikf::Carried<Choices> (std::move (groups), [w] (int code) { w->exitModalState (code); }, std::move (clean)));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([this, w] (int r)
    {
        for (int i = w->getNumCustomComponents(); --i >= 0;) delete w->getCustomComponent (i);
        switch (r)
        {
            case 1:  exportAudio (false); break;
            case 2:  exportAudio (false, -14.0); break;
            case 3:  exportAudio (false, -16.0); break;
            case 4:  exportAudio (false, -23.0); break;
            case 5:  exportAudio (true); break;
            case 6:  exportMidi(); break;
            case 7:  exportMusicXml(); break;
            case 8:  exportDawProject(); break;
            case 9:  exportFinalCut(); break;
            case 10: exportBatch(); break;
            case 11: orchestra::exportQueue (c, chooser); break;   // 0165
            default: break;
        }
    }), true);
}

void MainComponent::importChoices()
{
    auto* w = new AlertWindow ("Import", "Choose what to bring in: each asks for its files.", MessageBoxIconType::NoIcon);
    std::vector<Choices::Group> groups {
        { "Audio and Notes",      { { "Audio or MIDI\xe2\x80\xa6", 1 }, { "MusicXML\xe2\x80\xa6", 2 } } },
        { "From Other Programs",  { { "A DAWproject as a New Song\xe2\x80\xa6", 3 }, { "Final Cut XML\xe2\x80\xa6", 4 },
                                    { "DAWproject Tracks\xe2\x80\xa6", 5 } } },
        { "Video",                { { "Video\xe2\x80\xa6", 6 } } } };
    Choices::Tick off { 5, "Bring Them In Turned Off",
                        "DAWproject Tracks: their plug-ins not loaded, so a big template takes no memory or processor time; their settings kept. "
                        "Choose tracks and Track > Activate Plug-ins to hear them.",
                        c.importTurnedOff, [this] (bool on) { c.importTurnedOff = on; c.storeEditingChoices(); } };
    w->addCustomComponent (new uikf::Carried<Choices> (std::move (groups), [w] (int code) { w->exitModalState (code); }, std::move (off)));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([this, w] (int r)
    {
        for (int i = w->getNumCustomComponents(); --i >= 0;) delete w->getCustomComponent (i);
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
    }), true);
}

void MainComponent::importMusicXml()
{
    chooser = std::make_unique<FileChooser> ("Import a score: each part becomes a track", juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.musicxml;*.xml;*.mxl");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        if (fc.getResult().existsAsFile()) c.importMusicXml (fc.getResult());
    });
}

void MainComponent::openDawProject()
{
    chooser = std::make_unique<FileChooser> ("Open a song from Bitwig, Studio One, Cubase or another program, as a new song",
                                             juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.dawproject");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        if (fc.getResult().existsAsFile()) checkSaved ([this, f = fc.getResult()] { c.importDawProject (f); });
    });
}

// Several at once, turned off or on as the Import window's tick says (0188, 0189).
void MainComponent::importDawProjectTracks()
{
    const bool off = c.importTurnedOff;
    chooser = std::make_unique<FileChooser> (off ? "Choose one or more DAWprojects: their tracks are added to this song, turned off"
                                                 : "Choose one or more DAWprojects: their tracks are added to this song",
                                             juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.dawproject");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::canSelectMultipleItems,
                          [this, off] (const FileChooser& fc)
    {
        Array<juce::File> files;
        for (auto& f : fc.getResults()) if (f.existsAsFile()) files.add (f);
        if (! files.isEmpty()) c.importDawProjectTracks (files, off);
    });
}

void MainComponent::importFinalCut()
{
    chooser = std::make_unique<FileChooser> ("Import a Final Cut XML", juce::File::getSpecialLocation (juce::File::userHomeDirectory), "*.xml;*.fcpxml");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        if (fc.getResult().existsAsFile()) c.importXml (fc.getResult());
    });
}

void MainComponent::importVideo()
{
    chooser = std::make_unique<FileChooser> ("Import a video", juce::File::getSpecialLocation (juce::File::userMoviesDirectory), "*.mov;*.mp4;*.m4v");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this] (const FileChooser& fc)
    {
        if (fc.getResult().existsAsFile()) c.importVideo (fc.getResult(), c.cursor);
    });
}

void MainComponent::exportMusicXml()
{
    chooser = std::make_unique<FileChooser> ("Export the notes as MusicXML, for Dorico, MuseScore, Sibelius or Finale",
                                             c.projectFolder().getChildFile ((c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : juce::String ("Song")) + ".musicxml"), "*.musicxml");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
    {
        if (fc.getResult() != juce::File()) c.exportMusicXml (fc.getResult().withFileExtension (".musicxml"));
    });
}

void MainComponent::exportDawProject()
{
    chooser = std::make_unique<FileChooser> ("Export the song as a DAWproject, for Bitwig, Studio One, Cubase and others",
                                             c.projectFolder().getChildFile ((c.file.existsAsFile() ? c.file.getFileNameWithoutExtension() : juce::String ("Song")) + ".dawproject"), "*.dawproject");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
    {
        if (fc.getResult() != juce::File()) c.exportDawProject (fc.getResult().withFileExtension (".dawproject"));
    });
}

void MainComponent::exportFinalCut()
{
    chooser = std::make_unique<FileChooser> ("Export the audio clips as Final Cut XML", c.projectFolder().getChildFile ("Song.xml"), "*.xml");
    chooser->launchAsync (FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting, [this] (const FileChooser& fc)
    {
        if (fc.getResult() != juce::File()) c.exportXml (fc.getResult().withFileExtension (".xml"));
    });
}

// The song's details, written into every export (decision 0041).
void MainComponent::songDetails()
{
    const auto& m = c.project.metadata;
    auto* w = new AlertWindow ("Song Details", "Written into exported WAV and MP3 files.", MessageBoxIconType::NoIcon);
    w->addTextEditor ("title", juce::String (m.title), "Title");
    w->addTextEditor ("artist", juce::String (m.artist), "Artist");
    w->addTextEditor ("album", juce::String (m.album), "Album");
    w->addTextEditor ("year", m.year > 0 ? juce::String (m.year) : juce::String(), "Year");
    w->addTextEditor ("track", m.trackNumber > 0 ? juce::String (m.trackNumber) : juce::String(), "Track Number");
    w->addTextEditor ("genre", juce::String (m.genre), "Genre");
    w->addTextEditor ("isrc", juce::String (m.isrc), "ISRC");
    w->addTextEditor ("comment", juce::String (m.comment), "Comment");
    w->addButton ("Keep", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Cancel", 0, KeyPress (KeyPress::escapeKey));
    ui::present (w, ModalCallbackFunction::create ([this, w] (int r)
    {
        if (r != 1) return;
        Metadata m;
        m.title = w->getTextEditorContents ("title").trim().toStdString();
        m.artist = w->getTextEditorContents ("artist").trim().toStdString();
        m.album = w->getTextEditorContents ("album").trim().toStdString();
        m.year = w->getTextEditorContents ("year").getIntValue();
        m.trackNumber = w->getTextEditorContents ("track").getIntValue();
        m.genre = w->getTextEditorContents ("genre").trim().toStdString();
        m.isrc = w->getTextEditorContents ("isrc").trim().toStdString();
        m.comment = w->getTextEditorContents ("comment").trim().toStdString();
        c.apply ("Song Details", [m] (Project& p) { p.metadata = m; });
    }), true);
}

void MainComponent::showShortcuts()
{
    c.say ("Space play/stop " + ui::u8 ("\xc2\xb7") + " R record " + ui::u8 ("\xc2\xb7") + " L loop " + ui::u8 ("\xc2\xb7")
           + " " + ui::words().returnKey + " to start " + ui::u8 ("\xc2\xb7") + " Q quantise " + ui::u8 ("\xc2\xb7") + " D/E/X devices, editor, mixer "
           + ui::u8 ("\xc2\xb7") + " F fit " + ui::u8 ("\xc2\xb7") + " M/S mute, solo " + ui::u8 ("\xc2\xb7") + " " + (! platform::macOs ? kf::String ("Ctrl+Shift+R") : kf::String ("Shift-Command-R")) + " capture MIDI");
}

} // namespace kal
