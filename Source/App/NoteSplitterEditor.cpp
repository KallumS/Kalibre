#include "Maths.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "NoteSplitterEditor.h"
#include "Parts.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "Pen.h"

namespace kal
{

kf::String NoteSplitterEditor::noteName (int output, int outputs)
{
    if (output == 0) return outputs == 1 ? "Every note" : "Top note";
    if (output == outputs - 1) return "Bottom note";
    static const char* nth[] { "", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th", "9th", "10th", "11th", "12th", "13th", "14th", "15th", "16th" };
    return kf::String (nth[kf::limit (0, 15, output)]) + " note down";
}

NoteSplitterEditor::NoteSplitterEditor (DeviceInstance& held, NoteSplitterProcessor& p, Controller& ctrl) : DevicePanel (held), proc (p), c (ctrl)
{
    describe (kf::ui::Role::group, "Note Splitter");
    addAndMakeVisible (body);
    c.addChangeListener (this);
    setSize (theme::px (340), theme::px (200));
    refresh();
}

NoteSplitterEditor::~NoteSplitterEditor() { c.removeChangeListener (this); }

void NoteSplitterEditor::refresh()
{
    const auto* d = c.project.device (device());
    const int n = d ? (int) d->midiTo.size() : 0;
    if (n != shown)
    {
        shown = n;
        setSize (getWidth(), theme::px (96) + n * theme::px (30));
    }
    body.update();
}

kf::ui::Part NoteSplitterEditor::shows()
{
    using namespace parts;
    const auto px = [] (int n) { return theme::px (n); };
    Track* owner = nullptr;
    const auto* d = c.project.device (device(), &owner);
    const int n = d ? (int) d->midiTo.size() : 0;
    bool missing = false;
    if (d) for (auto to : d->midiTo) missing |= c.project.track (to) == nullptr;

    Words what;
    what.text = "A chord's notes, top to bottom, each to a track's MIDI input: the top note to output 1. "
                "The chord still goes on to this track's own instruments.";
    what.justify = kf::draw::topLeft;
    what.lines = 3;
    const auto main = [] (const kf::String& text)
    {
        Words w;
        w.text = text;
        w.ink = Words::Ink::main;
        w.points = theme::bodyPoints;
        w.cut = true;
        return words (std::move (w));
    };
    Press fewer { "-", "One output fewer.", [this] { if (auto* x = c.project.device (device())) c.setSplitterOutputs (device(), (int) x->midiTo.size() - 1); }, n > 1 };
    fewer.title = "Fewer Outputs";
    Press more { "+", "One output more, for one more note of the chord.",
                 [this] { if (auto* x = c.project.device (device())) c.setSplitterOutputs (device(), (int) x->midiTo.size() + 1); }, n < NoteSplit::maxOutputs };
    more.title = "More Outputs";

    std::vector<Part> all {
        words (std::move (what)).high (px (40)), gap (px (4)),
        row ({ main (kf::String (n) + (n == 1 ? " output" : " outputs")).wide (px (84)),
               button (std::move (fewer)).wide (px (30)), gap (px (4)), button (std::move (more)).wide (px (30)), gap (px (12)),
               button ({ "New Tracks", "Make a track for every output without one, just under this track.",
                         [this] { c.makeSplitterTracks (device()); }, missing && owner != nullptr }).ownWidth() }).high (px (26)),
        gap (px (6)) };
    // Each output: its number, which note it takes, and the track it plays.
    for (int k = 0; k < n; ++k)
    {
        const auto* t = c.project.track (d->midiTo[(size_t) k]);
        Words note;
        note.text = noteName (k, n);
        note.cut = true;
        Press to { t ? kf::String (t->name) : kf::String ("Choose a Track") + ui::u8 ("\xe2\x80\xa6"),
                   "The track output " + kf::String (k + 1) + " plays: the chord's " + noteName (k, n).toLowerCase() + (k == n - 1 && n > 1 ? " and any below it" : "") + ".",
                   [this, k] { chooseTrack (k); } };
        to.title = "Output " + kf::String (k + 1) + ", " + noteName (k, n) + ": " + (t ? kf::String (t->name) : kf::String ("no track"));
        all.push_back (row ({ main (kf::String (k + 1)).wide (px (22)), words (std::move (note)).wide (px (130) - px (8) - px (22)), gap (px (8)),
                              button (std::move (to)).named ("output " + std::to_string (k)).rest() }).high (px (30) - px (4)));
        all.push_back (gap (px (4)));
    }
    return column (std::move (all)).inset (px (12), px (10));
}

void NoteSplitterEditor::chooseTrack (int k)
{
    Track* own = nullptr;
    const auto* d = c.project.device (device(), &own);
    if (! d || k >= (int) d->midiTo.size()) return;
    kf::ui::Menu m;
    m.addItem ("None", true, d->midiTo[(size_t) k] == 0, [this, k] { c.setSplitterTarget (device(), k, 0); });
    m.addSeparator();
    for (auto& t : c.project.tracks)
        if (t.holdsClips() && t.kind == TrackKind::Track && (! own || t.id != own->id))
            m.addItem (kf::String (t.name), true, d->midiTo[(size_t) k] == t.id, [this, k, id = t.id] { c.setSplitterTarget (device(), k, id); });
    uikf::show (m, body.find ("output " + std::to_string (k)));
}

void NoteSplitterEditor::paint (kf::draw::Canvas& canvas) { Pen (canvas).fillAll (theme::sunken); }

} // namespace kal
