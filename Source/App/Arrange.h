/*
    Arrange - the tracks along time: the ruler (bars, the loop range, markers,
    the tempo lane), the chord lane, every track's header and lane, its
    automation lanes under it, and the playhead.

    Clips: click to choose (a MIDI clip opens in the editor below), drag by
    the name bar to move (onto another track too), drag an edge to trim,
    Option-drag to copy, double-click empty space for a new MIDI clip a bar
    long. Dragging lower in a clip, or in the lower half of empty space,
    marks a time range; in the upper half of empty space, a box chooses the
    clips it touches (decision 0141). Right-click a clip for what else it can
    do: join, split, loop, warp, offline effects.

    Tools (decision 0092): Control-right-click opens the toolbox; a tool
    other than Select takes the left click in the lanes (ArrangeTools.cpp).

    Tracks: right-click a header for New Version (decision 0006) and the
    rest; the version number on the header chooses between versions.
    Folders fold with their triangle. Audio and MIDI files dropped from the
    Finder land where they are dropped.
*/

#pragma once

#include "Messages.h"
#include "OwnedArray.h"
#include "Maths.h"
#include "Pen.h"
#include "Controller.h"
#include "Harmony.h"
#include "Lively.h"
#include "Motion.h"
#include "Theme.h"
#include "Timeline.h"
#include "Uikf.h"

#include <map>
#include <memory>
#include <tuple>

namespace kal
{

class Arrange;

// Kalibre's own view (kf::ui, 0197, layer 2); its buttons and name JUCE's inside it.
// The track headers' right edge (0236): dragged, they're wider or narrower; double-clicked, as they come.
class HeaderEdge : public kf::ui::View
{
public:
    HeaderEdge (Arrange&, Controller&);
    void paint (kf::draw::Canvas&) override;
    void mouseEnter (const kf::ui::Mouse&) override;
    void mouseExit (const kf::ui::Mouse&) override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseDoubleClick (const kf::ui::Mouse&) override;

private:
    void to (int points);
    Arrange& arrange;
    Controller& c;
    float from = 0;      // where the press was, across the screen: the edge moves under the mouse
    int width = 0;       // how wide they were then
    bool over = false, held = false;
};

class TrackHeader : public kf::ui::View
{
public:
    TrackHeader (Arrange&, Controller&, Id);
    void paint (kf::draw::Canvas&) override;
    void resized() override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseDoubleClick (const kf::ui::Mouse&) override;
    void update (const Track&);
    void refreshButtons();
    void showMenu();
    kf::ui::Menu menu();   // the right-click's
    // The small words under the name: "3 inside" for a folder, "Frozen" for a
    // frozen track (the UAT: a frozen track looked as it did before).
    kf::String footnote() const;

    Id id;
    // Laid out this tall, however much of it can be seen while its row opens (0207).
    int whole = 0;
    void setWhole (int);

private:
    kf::draw::IntRect full() const { return { 0, 0, getWidth(), kf::largest (whole, getHeight()) }; }
    Arrange& arrange;
    Controller& c;
    theme::HouseButton version { "1", "This track's versions: choose one, or make a new one." };
    theme::HouseButton io { "I/O", "Where the track listens, and where it plays to." };
    theme::HouseButton mute { "M", "Mute.", true };
    theme::HouseButton solo { "S", "Solo.", true };
    // Which button pressed it: a click arms for audio, a right-click for MIDI,
    // with Shift for both or for MIDI input (decisions 0064, 0065). A click is acted on as the button comes up, when the
    // mouse no longer says which it was, so it's kept from the press.
    struct ArmButton : theme::HouseButton
    {
        using HouseButton::HouseButton;
        bool right = false, shift = false;
        void mouseDown (const kf::ui::Mouse& e) override { right = e.mods.isPopupMenu(); shift = e.mods.isShiftDown(); HouseButton::mouseDown (e); }
    };
    ArmButton arm { "R", "Arm for recording.", true };
    // Loading and freezing as needed (0167): lit, the track is never unloaded or frozen for you.
    theme::HouseButton keep { "L", "Keep Loaded. Click so this track's plug-ins are never unloaded or frozen for you.", true };
    // Its arrow turns as the folder opens and shuts (0207).
    struct FoldButton : theme::HouseButton
    {
        using HouseButton::HouseButton;
        void setOpen (bool);
        void paint (kf::draw::Canvas&) override;
        bool open = true, told = false;
        kf::ui::Motion turn { *this, 1.0f };
    };
    FoldButton fold { "", "Fold the folder shut, or open it." };
    theme::Label name;
    int depth = 0;
    bool dragging = false;
    void versionMenu();
public:
    void routingMenu();
    kf::String routingWords (const Track&) const;
private:
    uikf::Children jucePart { *this };   // last: lets go of the buttons first
};

// Kalibre's own view (kf::ui, 0197 layer 2), carried by a JuceView in the
// main window (uikf::Carried<Arrange>); on the graphics card when it's quicker.
class Arrange : public kf::ui::View,
                private kf::ChangeListener,
                public kf::ui::FileDropTarget,
                public kf::ui::DropTarget,
                private kf::ui::ScrollBar::Listener
{
public:
    explicit Arrange (Controller&);
    ~Arrange() override;

    void paint (kf::draw::Canvas&) override;
    void paintOver (kf::draw::Canvas&) override;
    // What paint and paintOver draw, onto any canvas (kf::draw, 0196).
    void draw (Pen&);
    void drawOver (Pen&);
    void resized() override;

    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseDoubleClick (const kf::ui::Mouse&) override;
    void mouseMove (const kf::ui::Mouse&) override;
    void mouseExit (const kf::ui::Mouse&) override;
    kf::String getTooltip() const override;
    void mouseWheel (const kf::ui::Mouse&, const kf::ui::Wheel&) override;
    void mouseMagnify (const kf::ui::Mouse&, float) override;

    bool interestedInFiles (const std::vector<kf::String>&) override;
    void filesDropped (const std::vector<kf::String>&, kf::draw::Point) override;
    bool interestedInDrag (const kf::ui::DragItem&) override;
    void dropped (const kf::ui::DragItem&) override;
    // Files dropped at a place (the browser's and the Finder's, and tests).
    void filesDropped (const std::vector<kf::String>&, int x, int y);

    Timeline timeline;
    // How far down the tracks it's scrolled.
    int scrolledDown() const { return scrollY; }
    void scrollDownTo (int y) { scrollY = kf::largest (0, y); layoutRows(); repaint(); }
    float xOfTick (Tick t) const { return xOf (t); }   // where a moment is, across the arrangement
    // The track headers: at small text sizes no narrower than 150 points, so names still fit beside the buttons.
    // As wide as they were dragged (0236), leaving the music a third of the window.
    int headerWidth() const;
    HeaderEdge headerEdge;
    int rulerHeight() const;
    int sectionLaneHeight() const;
    int chordLaneHeight() const;
    int tempoLaneHeight() const;
    void drawSectionLane (Pen&, kf::draw::IntRect);
    void sectionMenu (Id section, Tick at);
    void trackPanelMenu();
    int laneHeightOf (const Track&) const;   // its own height, or taller when it's the chosen one (0223)

    void zoomToFit();
    void reorder (Id track, int y);   // a header was dragged here

    // Where the ruler writes a bar's number (empty when it skips that bar at
    // this zoom), and a marker's name: after the number when they'd meet (the UAT).
    kf::draw::IntRect barNumberArea (int bar) const;
    kf::draw::IntRect markerNameArea (const Marker&) const;
    kf::draw::Rect clipArea (Id clip) const;   // where a clip is drawn, scrolled out of sight or not; empty: in no row (tests)

private:
    Controller& c;
    uikf::FilePanels chooser;   // Import Audio Here, Split at Transients (0095)
    Tick trimShift = 0;        // Shift-drag resizing: how far the edge is from where the drag began (0095)
    bool shiftTrim = false;
    kf::OwnedArray<TrackHeader> headers;
    // The headers' column, below the ruler and its lanes: scrolled headers are cut off at
    // its top, never drawn over the Sections and Chords lanes (0120).
    float playheadX() const { return (float) headerWidth() + timeline.xAt (c.playheadExact()); }
    kf::ui::View headerColumn;
    theme::ScrollBar vbar { true }, hbar { false };   // Kalibre's own (0197 layer 4)
    int scrollY = 0;
    int songSeen = c.songsOpened;

    // A row is a track's clips, one of its automation lanes, or one of its takes.
    struct Row
    {
        Id track; int y, h; int automation = -1; int take = -1;
        int whole = 0;   // its height once it's open: more than h while it opens (0207)
        bool isClips() const { return automation < 0 && take < 0; }
    };
    std::vector<Row> rows;
    int contentHeight = 0;
    // Rows that come open out, and where rows went closes up, those below moving with them (0207):
    // a track added or deleted, a folder opened or shut, automation or takes shown.
    using RowKey = std::tuple<Id, int, int>;
    static RowKey keyOf (const Row& r) { return { r.track, r.automation, r.take }; }
    std::vector<std::pair<RowKey, int>> rowsSeen;    // as they were last laid out, and each one's height then
    std::map<RowKey, float> opening;                 // how open each was when this began
    std::map<RowKey, int> closing;                   // under this row (or {}: at the top), so much still to close
    kf::ui::Motion rowsMove { *this, 1.0f, [this] { layoutRows(); repaint(); } };
    void openAndClose();
    // View > Taller Chosen Track (0223): the chosen track at twice the standard height, or its own
    // if that's more; the one before goes back to its own. The song's heights aren't touched.
    Id tallTrack = 0;
    std::map<Id, float> tallFrom;                    // how much taller each was when this began, 0 to 1
    std::optional<int> tallTop;                      // where the one chosen was on the screen: it stays there
    float tallNow (Id) const;
    void followTall();
    kf::ui::Motion tallMove { *this, 1.0f, [this] { layoutRows(); repaint(); } };
    // A captured clip uncovered from its start, and a file's waveform drawn along each clip of it
    // as it's first read (0207).
    int capturesSeen = 0;
    Id captured = 0;
    kf::ui::Motion capturedComes { *this, 1.0f };
    std::map<kf::String, std::unique_ptr<kf::ui::Motion>> drawingIn;

    // Whatever else is added or taken away comes and goes (0207): clips, warp markers, the ruler's
    // markers, sections, chords, tempo and automation points; a lane's line passes from the one it
    // had to the one it has; and the lanes above the tracks open and shut.
    struct ClipSeen { Id track = 0; Tick start = 0, end = 0; std::uint32_t colour = 0; bool muted = false; std::string name; };
    theme::Comings<Id, ClipSeen> clipsCome { *this };
    theme::Comings<std::pair<Id, Tick>, char> warpsCome { *this };
    theme::Comings<Id, Marker> markersCome { *this };
    theme::Comings<Id, std::pair<Section, size_t>> sectionsCome { *this };   // each with its place in the song, for its colour
    theme::Comings<std::tuple<Tick, Tick, std::string>, char> chordsCome { *this };
    theme::Comings<Tick, double> temposCome { *this };
    theme::Comings<std::pair<Id, Tick>, double> pointsCome { *this };
    std::map<Id, AutomationLane> linesSeen, linesFrom;
    kf::ui::Motion linesMove { *this, 1.0f };
    TempoMap tempoSeen, tempoFrom;
    kf::ui::Motion tempoMoves { *this, 1.0f };
    kf::ui::Motion sectionLane { *this, 1.0f, [this] { resized(); repaint(); } }, chordLane { *this, 1.0f, [this] { resized(); repaint(); } },
                   tempoLane { *this, 0.0f, [this] { resized(); repaint(); } };
    kf::ui::Motion loopOn { *this }, punchOn { *this };
    bool copiesLanded = false;      // copied by dragging: seen on their way, so simply there
    bool takeSeen = false;          // a take was seen growing: its clip is there already
    bool anotherSong() const { return ! c.history.canUndo() && ! c.history.canRedo(); }
    void comeAndGo();

    // What's under the playhead, lighter (0207): each clip's notes, or its sample, that are lit
    // now, and where, to be drawn again only as that changes.
    theme::Playing playing { *this };
    struct Lit { kf::draw::Rect where; double howMuch = 0; std::uint64_t which = 0; };
    std::map<Id, Lit> litNow;
    kf::draw::Rect trailNow;   // the part of the waveforms just run over (0212), to be drawn again as it goes
    void followLit();
    float litOf (const Clip&, const Note&, Tick base) const;

    std::vector<harmony::ChordSpan> chords;
    std::uint32_t chordsFor = 0;

    // Dragging.
    // ClipBody, LowerHalf and UpperHalf wait to see if the press becomes a drag (decision 0141):
    // in a clip under its name bar, or the lower half of empty space, a time range; in the upper
    // half of empty space, a box that chooses the clips it touches.
    enum class Drag { None, Cursor, Loop, MoveClip, TrimStart, TrimEnd, Point, Tempo, Marker, WarpMarker, Swipe, FadeIn, FadeOut, Section,
                      ClipBody, LowerHalf, UpperHalf, Box, ChordEdge };
    Id chordEdge = 0;            // the typed chord whose end is being dragged (decision 0158)
    Tick chordEdgeTo = 0;
    int chordLaneTop() const;
    bool inChordLane (kf::draw::IntPoint) const;
    void chordLaneMenu (Tick at);
    Id dragSection = 0;          // Shift-dragged in the Sections lane (decision 0037)
    Tick sectionTo = 0;          // where it would start, on a bar line
    Drag drag = Drag::None;
    Id dragClip = 0;
    Tick dragOrigin = 0, dragOffset = 0;
    Id dragTrack = 0;
    bool copying = false;
    Tick previewStart = 0, previewEnd = 0;
    // Several chosen clips dragged by one: each moved as far, by as many tracks (the UAT
    // dragged three and moved one). Where each lands, the dragged one's way.
    struct Moving { Id clip; Tick start; Id track; };
    std::vector<Moving> movingTogether() const;
    Id previewTrack = 0;
    // The box dragged in empty space, and what was chosen before it (kept when Shift or Command adds).
    kf::draw::IntPoint boxFrom, boxTo;
    std::set<Id> boxBefore;
    bool boxAdds = false;
    void startRange (const uikf::Event&);
    void boxTo_ (kf::draw::IntPoint);
public:
    // Where a clip's name bar ends, down from the top of its row (dragging there moves the clip, 0141).
    static float nameBarHeight (int rowHeight) { return 2.0f + kf::smallest (16.0f, (float) (rowHeight - 4) * 0.4f); }
    // The clips a box touches, in the arrangement's coordinates (tests).
    std::set<Id> clipsInBox (kf::draw::IntRect) const;
    // Tests: called instead of starting the drag when a clip is dragged down out of the arrangement (0152).
    std::function<void (Id clip)> onClipDraggedOut;
private:
    Id pressFocus = 0;
    ZoneTab pressZone = ZoneTab::Devices;
private:
    int dragPoint = -1;
    Project dragBefore;
    Id dragLane = 0;

    double peaksRate = 0;                            // the rate they were read at
    std::map<kf::String, std::vector<float>> peaks;   // a file's overview, for drawing

    kf::draw::IntRect laneArea() const;
    const Row* rowAt (int y) const;
    float xOf (Tick t) const { return (float) headerWidth() + timeline.x (t); }
    Tick tickAt (float x) const { return timeline.tick (x - (float) headerWidth()); }
    const Clip* clipAt (kf::draw::IntPoint, const Track** owner = nullptr) const;

    void layoutRows();
    void drawRuler (Pen&, kf::draw::IntRect);
    void drawChordLane (Pen&, kf::draw::IntRect);
    void drawTempoLane (Pen&, kf::draw::IntRect);
    void drawClip (Pen&, const Track&, const Clip&, kf::draw::Rect, bool chosen);
    void drawComing (Pen&, const Track&, const Clip&, kf::draw::Rect, bool chosen, float there);
    void drawAutomation (Pen&, const Track&, const AutomationLane&, kf::draw::IntRect);
    void drawTake (Pen&, const Track&, int take, kf::draw::IntRect);
    int swipeTake = -1;
    Tick swipeFrom = 0, swipeTo = 0;
    const std::vector<float>& peaksFor (const kf::String& file);
    void clipMenu (Id clip);
    void fixNotes (Id clip);   // Fix Note Timings and Volume (decision 0085)
public:
    static kf::ui::Question fixNotesDialog (const Controller::NoteFixOptions&);
private:
    void laneMenu (const Row&, kf::draw::IntPoint);

    // The tools (decision 0092; ArrangeTools.cpp). A tool other than Select
    // takes a left click in the lanes; right-clicks keep their menus.
    struct ToolDrag
    {
        tools::Tool tool = tools::Tool::Select;
        int mode = 0;
        kf::draw::IntPoint down, at;
        Tick downTick = 0, lastTick = 0;
        Id track = 0;                  // the track pressed on
        int automation = -1;           // its automation lane pressed on, or -1
        bool option = false, command = false, moved = false;
        bool muteTo = false;           // Mute: what the clips dragged over become
        Project before;                // the project before a drag that shows its change as it goes
        std::vector<AutoPoint> pointsBefore;   // Line: the lane as it was
        double startTick0 = 0;         // Hand: where the view was
        int scrollY0 = 0;
        int changed = 0;               // how many things it changed, for the undo step's name
    };
    std::optional<ToolDrag> toolDrag;
    Tick toolHoverTick = -1;           // Split: where a click would cut
    Id toolHoverClip = 0;
    bool toolDown (const uikf::Event&);
    void toolDragTo (const uikf::Event&);
    void toolUp (const uikf::Event&);
    void toolMove (const uikf::Event&);
    void paintTool (Pen&);
    kf::draw::IntRect rowBounds (const Row&) const;
    double automationValueAt (const Row&, int y) const;
    void eraseAt (kf::draw::IntPoint);
    void muteAt (kf::draw::IntPoint);
    void drawAutomationTo (Tick, double);
    void zoomClick (int x, bool out);
public:
    void showToolBox (kf::draw::IntPoint screen);
private:

    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    void timerCallback();   // each refresh of the screen: the playhead
    kf::draw::IntPoint lastMouse;   // where the pointer was last over it (its tip)
    float lastPlayheadX = -1;
    int chordSounding = -1;   // the chord lane's lit chord: the whole lane drawn again when it changes (the UAT)
    void scrollBarMoved (kf::ui::ScrollBar*, double) override;
};

} // namespace kal
