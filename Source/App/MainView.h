/*
    MainView - the one window's contents (decision 0002), Kalibre's own view in
    Kalibre's own main window (MainWindow.h); MainComponent.h is its JUCE
    carrier, for the tests and tools.

        ┌ menus in the Mac's menu bar (decision 0027) ──────────────────────┐
        │ transport · position · tempo · time · scale · CHORD               │
        │ message line (only when there is something to say)               │
        ├──────────┬────────────────────────────────────────────────────────┤
        │ browser  │ ruler · chord lane · tempo lane                        │
        │ (View >  │ track headers │ clips and automation                   │
        │ Browser) │                                                        │
        │          ├──────────────── divider (drag) ───────────────────────┤
        │          │ Devices · Editor · Mixer                               │
        └──────────┴────────────────────────────────────────────────────────┘

    Keys are the window's own (keyPressed): Space plays, R records, and the
    rest are listed in the menus beside their commands.
*/

#pragma once

#include "Messages.h"
#include "Arrange.h"
#include "Menu.h"
#include "Browser.h"
#include "Controller.h"
#include "LowerZone.h"
#include "PluginManagerView.h"
#include "ArticulationManagerView.h"
#include "LibraryFolders.h"
#include "SettingsWindows.h"
#include "ThemeManager.h"
#include "BattlePass.h"
#include "Surfaces.h"
#include "TopBar.h"
#include "Uikf.h"
#include "Screens.h"
#include "StartScreen.h"
#include "MenuBar.h"

namespace kal
{

// Tells the Controller when the mouse does anything in Kalibre (the top bar's timer,
// 0091): every move, press, drag and wheel in a window of Kalibre's own, as JUCE's
// global listener heard them. As the battle pass does with js_ReaScriptAPI: only
// while Kalibre is the app in front (a move over another app's window lying on top
// of Kalibre's had kept the timer running while the musician was elsewhere).
struct ActivityWatch
{
    static bool inFront() { return kf::ui::inFront(); }
};

// The window's contents: Kalibre's own view (0197, layer 2), in a window of
// Kalibre's own (or carried by MainComponent in a test's JUCE window).
class MainView : public kf::ui::View,
                 private kf::ChangeListener
{
public:
    explicit MainView (Controller&);
    ~MainView() override;

    void paint (kf::draw::Canvas&) override;
    void resized() override;
    bool keyPressed (const kf::ui::Key&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseMove (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseDoubleClick (const kf::ui::Mouse&) override;
    // Told when the song's name or its edited state changes: the window's title.
    std::function<void (const kf::String&)> onTitle;
    // The app's Quit, asking to save first (Main.cpp sets it; nothing where there's no app).
    static inline std::function<void()> askedToQuit;
    // The sizes a double-click on a handle's dots brings back (0095).
    static constexpr int defaultLowerHeight = 320, defaultBrowserWidth = 320;

    // The menu bar's (Menus.cpp): File, Edit, Track, Transport, Automation, View, Scripts, Help,
    // and each one's menu, Kalibre's own (0197 layer 3), made as it opens.
    static std::vector<kf::String> menuBarNames();
    kf::ui::Menu menuFor (int index);
    kf::ui::Menu fileMenu(), editMenu(), trackMenu(), transportMenu(), automationMenu(), viewMenu(), scriptsMenu(), helpMenu();
    // The menu bar along the top on Windows and Linux (Kalibre's own, 0199 layer 7); the Mac's is its own.
    kf::ui::MenuBar* menuBarView() { return menuBar.get(); }
    kf::ui::Menu appMenu();
    // About Kalibre: its version and build (0234).
    static kf::String aboutText();
    static kf::ui::Question aboutQuestion();   // its words and buttons: OK, and Licences... (2)
    static void showAbout();
    // Every library's licence, in one file beside the program (in Kalibre.app's Resources on the Mac; 0199 layer 7).
    static kf::File licencesFile();

    // Asks before throwing away unsaved work; `then` runs if it's fine to go on.
    void checkSaved (std::function<void()> then);
    void openFile();
    // A file opened from outside (the Finder, a file manager, a command line): a project, or a
    // MIDI file or a DAWproject as a new song. False: not one of Kalibre's, nothing done.
    bool openFromOutside (const kf::String& commandLine);
    kf::String songName() const;
    void saveFile (std::function<void()> then = {});
    void saveFileAs (std::function<void()> then = {});   // asks where; the song's where it was till it's answered
    void saveTemplateAs (const kf::String& name, bool withMusic);   // asks before it takes one's place (0247)
    // After a crash: what it hadn't saved is offered (0246).
    void offerAutosave (const Controller::Autosaved&);
    void relinkMissing();        // asks for the folder, then which of a name is meant where that can't be told (0248)
    void relinkFrom (const kf::File& folder);
    void archiveProject();       // with files missing, asks first
    void archiveTo (bool withoutMissing);
    // The missing files being asked about, one after another, and what's been chosen for them.
    struct Asking { std::vector<projecttools::Relinked::Unsure> files; std::map<std::string, std::string> chosen; kf::File folder; };
    void askWhich (std::shared_ptr<Asking>, size_t at, int choice);
    // Asks Record the Tail and Export the Second Pass (0097), then where the file goes.
    void exportAudio (bool stems, double loudnessTarget = 0);
    void exportAudioTo (bool stems, double loudnessTarget, bool ringOut, bool secondPass, int bits);
    void exportMidi();
    void exportBatch();
    // File > Export...: one window holding every export (0181).
    void exportChoices();
    void exportMusicXml();
    void exportDawProject (dawproject::Program);   // Cubase has one of its own (0227)
    void exportFinalCut();
    // File > Import...: one window holding every import, as Export's (0189).
    void importChoices();
    void importMusicXml();
    void openDawProject();
    void importDawProjectTracks();
    void importFinalCut();
    void importVideo();
    void songDetails();
    void setTextSize (float);
    void setTheme (int index, bool said = true);   // View > Theme Manager (decisions 0132, 0244); `said`: in the message line
    ThemeManagerWindow& showThemes();
    void tellEveryView();        // each view's themeChanged: a new theme or text size
    void settingsChanged();      // the settings windows drawn again in the theme's colours and size
    void showBrowser (Browser::Tab);
    StudioWindow& showStudio();   // File > Studio...: sync, control surfaces, OSC, AI agents
    void showAgents();            // the Studio window at AI Agents (0099)
    KeysWindow& showKeys();       // Help > Keys...: every command and its key (0045)
    void randomSong (bool addTo = false);   // the top bar's Random: a new song by chance (0101); Shift: tracks added (0119)
    void hideBrowser() { browserShown = false; browser.setVisible (false); resized(); repaint(); }
    void showPluginManager();
    void showArticulationManager();
    void showLibraryFolders();
    LibraryView& library() { return browser.library(); }
    Browser& browserPanel() { return browser; }   // renders, tests
    // What to drag to widen, narrow, shut or open the browser (0094): its right
    // edge while it's shown; shut, a thin bar at the window's left edge.
    kf::draw::IntRect browserHandle() const;
    kf::draw::IntRect browserBounds() const { return uikf::boundsOf (browser); }
    // The same for the lower zone: the divider above it while it's shown; shut, a bar along the bottom.
    kf::draw::IntRect lowerHandle() const { return dividerArea(); }
    kf::draw::IntRect lowerBounds() const { return uikf::boundsOf (lower); }
    kf::draw::IntRect transportBounds() const { return uikf::boundsOf (transport); }
    TransportBar& transportBar() { return transport; }
    TopBar& topBar() { return top; }
    void showLowerZone();
    void hideLowerZone();
    bool lowerShown = true;
    void firstRun();   // after the window first shows: the questions asked once
    // What Kalibre opens with (0230): a new project, a recent one, a template, a newer Kalibre.
    void showStartScreen (const updates::Ask& = {});
    void hideStartScreen();
    StartScreen* startScreen() { return start.get(); }
    static bool startScreenWanted();   // Show at Start
    static std::vector<kf::File> recentProjects();   // those still there, newest first
    // DAW Battle Pass (0111): started by the app (not by tests or renders), running unseen;
    // the timer's seven clicks show it.
    void startBattlePass (int afterMs = 3000);

    Controller& controller() { return c; }
    bool browserShown = false;
    int lowerHeight = 320;
    int browserWidth = 320;

private:
    Controller& c;
    TopBar top;
    TransportBar transport;   // along the bottom, under the lower zone (0095)
    Arrange arrange;
    LowerZone lower;
    Browser browser;
    Surfaces surfaces;
    // On Linux and Windows, Kalibre's own along the top (0199 layer 7, piece 6); the Mac uses its own.
    std::unique_ptr<kf::ui::MenuBar> menuBar;
    uikf::FilePanels chooser;
    std::unique_ptr<PluginManagerWindow> pluginWindow;
    std::unique_ptr<ArticulationManagerWindow> articulationWindow;
    std::unique_ptr<LibraryFoldersWindow> libraryWindow;
    std::unique_ptr<StudioWindow> studioWindow;
    std::unique_ptr<KeysWindow> keysWindow;
    std::unique_ptr<ThemeManagerWindow> themeWindow;
    std::unique_ptr<StartScreen> start;
    std::function<void()> pluginsBack;   // plug-ins' windows, aside while it's shown
    kf::File songFile;                   // as last seen: another is remembered among the recent ones
    void newProjectSaved (std::function<bool()> begin);
public:
    std::unique_ptr<BattlePass> battlePass;   // DAW Battle Pass, running unseen (0111)
private:
    int dragStartHeight = 0;
    bool draggingDivider = false, draggingBrowserEdge = false, browserDragMoved = false, browserWasShown = false;
    bool lowerDragMoved = false, lowerWasShown = true;
    ZoneTab shownZoneTab = ZoneTab::Devices;
    int dragStartWidth = 0;

    kf::draw::IntRect dividerArea() const;
    void centre (SettingsWindow&) const;   // on the window it's in
    static void forEveryView (kf::ui::View&, const std::function<void (kf::ui::View&)>&);
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);   // for delayed calls
    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void registerKeys();
public:
    // Workspaces (decision 0045): the window's layout, saved by name.
    kf::File workspacesFolder() const;
    bool saveWorkspace (const kf::String& name);
    bool loadWorkspace (const kf::File&);
private:
    void importFiles();
};

} // namespace kal
