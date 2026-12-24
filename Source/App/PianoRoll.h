/*
    PianoRoll - one MIDI clip's notes, in the lower zone.

    The mouse follows the rules in Roll.h (decision 0009): click empty space
    to add a note, right-click a note to remove it, drag a note's body to move
    it and its edge to stretch it, right-drag to remove everything in an area,
    Shift-drag to choose an area. The project's scale shades its rows (the
    root's darker still) when Shade the Scale is on (decision 0015).

    Control-right-click opens the toolbox (decision 0092): with a tool other
    than Select, a left click is the tool's (PianoRollTools.cpp).

    Under the notes, the velocity lane (drag to set how hard each note is
    played; click its name for each note's chance of playing, random velocity
    range or random timing (decision 0061), or to draw a controller there
    instead: modulation, expression, sustain, pitch bend, pressure or any CC) and, on a track with an articulation map, the articulation lane:
    each note's articulation, chosen with a click (decision 0013). Under
    those, the track's CC lanes, one under another (CcLanes, decision 0060).
*/

#pragma once

#include "Maths.h"
#include "Pen.h"
#include "CcLanes.h"
#include "Controller.h"
#include "NoteOptions.h"
#include "Roll.h"
#include "Theme.h"
#include "Lively.h"
#include "Motion.h"
#include "Timeline.h"
#include "Messages.h"
#include "Uikf.h"

namespace kal
{

// Kalibre's own view (kf::ui, 0197, layer 2): on screen in a uikf::JuceView
// (LowerZone's Carried<PianoRoll>), on the graphics card when it's quicker
// (View::setDrawnOnCard). Its mouse code is as it was (0009): the mouse
// comes as Kalibre's and is read through uikf::Event, JUCE's names.
class PianoRoll : public kf::ui::View, private kf::ChangeListener, private kf::Timer
{
public:
    explicit PianoRoll (Controller&);
    ~PianoRoll() override;

    void paint (kf::draw::Canvas&) override;
    // What paint draws, onto any canvas (kf::draw, 0196).
    void draw (Pen&);
    void resized() override;
    void mouseDown (const kf::ui::Mouse&) override;
    void mouseDrag (const kf::ui::Mouse&) override;
    void mouseUp (const kf::ui::Mouse&) override;
    void mouseMove (const kf::ui::Mouse&) override;
    void mouseExit (const kf::ui::Mouse&) override;
    kf::ui::Menu articulationMenu();   // the Velocity menu's Articulation Map (0072)
    void mouseWheel (const kf::ui::Mouse&, const kf::ui::Wheel&) override;
    void mouseMagnify (const kf::ui::Mouse&, float) override;
    bool keyPressed (const kf::ui::Key&) override;
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }

    void showClip();          // fit the view to the chosen clip
    Timeline timeline;
    float rowHeight = 12.0f;
    float scrollPitch = 84;   // the pitch at the top edge

    // Where the notes are drawn, under the ruler and over the lanes.
    kf::draw::IntRect notesShown() const { return noteArea(); }

    // The notes suggested now, in the clip's own ticks (Predictive MIDI, 0224).
    const std::vector<Note>& suggested() const { return idea; }

    // Shows a lane under the notes, as its menu does (the renders).
    void showLane (int kind) { laneKind = kind; repaint(); }
    // Takes every value from the lane shown (a controller, pitch bend, pressure
    // or a note's expression), one undo step; its menu's Clear Lane (the UAT).
    void clearLane();
    // An articulation's pill in its lane: its colour, deep enough that its name reads at 7:1 (the UAT).
    static kf::draw::Colour articulationFill (const Articulation&);

private:
    Controller& c;
    std::unique_ptr<roll::Gesture> gesture;
    Id noteAnchor = 0;   // the note last clicked without Shift
    Tick lastLength = 0; // a new note's length: the last note added, clicked or stretched
    roll::Outcome preview;
    std::vector<Note> notesCopy;
    bool velocityDrag = false;
    // The lane under the notes: -1 velocity, -2 note chance, -3 random velocity
    // range, -4 random timing (decision 0061), -6 note delay (0082), 0-127 a
    // controller, 128 pitch bend, 129 channel pressure, 200-202 MPE.
    int laneKind = -1;
    noteopt::Kind noteKind() const { const int k = kf::limit (0, 5, -laneKind - 1); return (noteopt::Kind) (k == 4 ? 0 : k); }
    Tick lastLaneTick = -1;
    void laneMenu();
    void drawLaneValue (const uikf::Event&);
    kf::String laneName() const;
    Project velocityBefore;
    Id shownClip = 0;
    // What each note is in its chord (0157), worked out when the song or the clip changes, not each repaint.
    std::map<Id, std::string> tones;
    std::uint64_t tonesFor = 0;
    kf::draw::IntPoint downAt;
    bool pastThreshold = false;
    // Where each note was when last seen, so notes moved or added out of view
    // can be scrolled to (the UAT, decision 0169).
    std::map<Id, Note> seen;
    Id seenClip = 0;
    void followChanges();
    // Notes that have just come grow into their places, and those taken away fade where they were
    // (0207). Captured ones come in the order they were played.
    std::map<Id, float> arriving;       // when in the movement each begins, 0 to 1
    bool inTurn = false;                // one after another, not all at once
    std::vector<Note> leaving;
    kf::ui::Motion come { *this, 1.0f, [this] { repaint (noteArea().toFloat()); } };
    kf::ui::Motion go { *this, 1.0f, [this] { repaint (noteArea().toFloat()); } };
    enum class Added { grow, underWay, there };
    Added nextAdded = Added::grow;      // a note drawn by hand is on its way since the press; copies dragged are there
    int capturesSeen = 0;
    theme::Playing playing { *this };   // the notes under the playhead, lighter (0207)
    // The articulation lane opening and shutting, and each note's own articulation coming and going.
    kf::ui::Motion articulationLane { *this, 0.0f, [this] { resized(); repaint(); } };
    theme::Comings<Id, std::pair<Note, int>> articulationsCome { *this };
    // Predictive MIDI (0224): how the notes being put in might go on, drawn darker after them.
    // Not in the song until Tab keeps it; Option-Tab (or Shift-Tab: Windows keeps Alt+Tab for
    // itself) has another; Escape lets it go until the next note.
    std::vector<Note> idea;
    Id entering = 0;                    // the clip notes are being put into
    int ideaNumber = 1;                 // which idea, by Good Idea's number
    std::vector<Note> ideaFor;          // the notes it was made from
    kf::ui::Motion ideaComes { *this, 1.0f, [this] { repaint (noteArea().toFloat()); } };
    void predict();
    void anotherIdea();
    bool ideaKey (const kf::ui::Key&);
    void drawIdea (Pen&, kf::draw::Colour track);
    bool hasArticulations() const;
    void followArticulations (bool atOnce);
    float arrived (Id) const;           // how much of a note has come, 0 to 1
    kf::draw::Rect arrivedIn (kf::draw::Rect whole, float arrived) const;
    kf::draw::Colour noteFill (const Note&, kf::draw::Colour track) const;
    // draw's parts, back to front.
    void drawRows (Pen&, const Track*);
    void drawGrid (Pen&);
    void drawClip (Pen&, const Clip&, const Track*);
    float litNow (const Clip&, const Note&, Tick pass) const;
    void drawNote (Pen&, const Clip&, const Note&, kf::draw::Colour track);
    void drawLeaving (Pen&, kf::draw::Colour track);
    void drawRepeats (Pen&, const Clip&, kf::draw::Colour track);
    void drawOnTheWay (Pen&, const Clip&);
    void drawExpressionLane (Pen&, const Clip&, kf::draw::Colour track);
    void drawControllerLane (Pen&, const Clip&, kf::draw::Colour track);
    void drawNoteValueLane (Pen&, const Clip&, kf::draw::Colour track);
    void drawArticulationLane (Pen&, const Clip&, const Track&);
    void drawKeys (Pen&, const Track*);

    int keyboardWidth() const { return theme::px (56); }
    int rulerHeight() const { return theme::px (20); }
    int velocityHeight() const;
    CcLanes lanes;   // Kalibre's own, a child view
    int ccHeight() const;                      // the CC lanes', at the bottom
    int lanesTop() const { return getHeight() - ccHeight(); }
    int articulationHeight() const;
    kf::draw::IntRect noteArea() const;
    kf::draw::IntRect velocityArea() const;
    kf::draw::IntRect articulationArea() const;

    Tick base() const;                         // the clip's content start, in project ticks
    float xOf (Tick rel) const;                // a note tick (clip's own) to x
    Tick relAt (float x) const;
    float yOf (int pitch) const;
    int pitchAt (float y) const;
    roll::Pointer pointerFor (const uikf::Event&) const;
    roll::Settings settings() const;
    void commit (const roll::Outcome&);
    void setVelocityAt (const uikf::Event&);
    void articulationMenu (const Note&);

    void changeListenerCallback (kf::ChangeBroadcaster*) override;
    float lastPlayheadX = -1;
    float playheadX() const { return (float) keyboardWidth() + timeline.xAt (c.playheadExact()); }
    void timerCallback() override;

    // The tools (decision 0092; PianoRollTools.cpp): with a tool other than
    // Select, a left click in the notes is the tool's; with Select, the rules
    // above (0009). Right-clicks keep theirs.
    struct ToolDrag
    {
        tools::Tool tool = tools::Tool::Select;
        int mode = 0;
        kf::draw::IntPoint down, at;
        Tick downTick = 0;            // the clip's own ticks, snapped
        int downPitch = 60;
        bool option = false, moved = false;
        bool muteTo = false;
        Project before;               // Erase and Mute show their change as they go
        std::vector<Note> adding;     // Draw, Line and Drumstick: the notes to add on letting go
        Id heard = 0;                 // Play: the note last played
        double startTick0 = 0;        // Hand
        float scrollPitch0 = 0;
        int changed = 0;
        Id run = 0;                   // Run: the run whose end or line is dragged (0: a new one)
        int runPart = 0;              //   which: RunPart
        Run runBefore;
        Id made = 0;                  //   the run drawn
        int heardPitch = -1;
        bool fromSelect = false;      //   a chosen run's handle dragged with Select (0171, amended)
    };
    std::optional<ToolDrag> toolDrag;
    bool toolDown (const uikf::Event&);
    void toolDragTo (const uikf::Event&);
    void toolUp (const uikf::Event&);
    void paintTool (Pen&);
    Tick toolSnap (Tick rel, bool free) const;      // to the editors' grid, in the clip's own ticks
    Tick toolSnapDown (Tick rel, bool free) const;
    void eraseNoteAt (kf::draw::IntPoint);
    void muteNoteAt (kf::draw::IntPoint);
    void paintHitAt (kf::draw::IntPoint);
    const Note* noteUnder (kf::draw::IntPoint) const;
    // Runs (decisions 0161, 0171): each drawn as a line from its first note to
    // its end, its ends handles the Run tool drags.
    enum RunPart { NoPart, RunStart, RunEnd, RunLine };
    kf::draw::Point runStartPoint (const Run&) const;
    kf::draw::Point runEndPoint (const Run&) const;
    std::pair<Id, RunPart> runAt (kf::draw::IntPoint) const;
    // With Select: the chosen run's handle under the pointer, if any (its ends drag with Select too).
    std::pair<Id, RunPart> chosenRunHandleAt (kf::draw::IntPoint) const;
    void paintRuns (Pen&);
    void runDragTo (const uikf::Event&);
public:
    void showToolBox (kf::draw::IntPoint screen);
};

} // namespace kal
