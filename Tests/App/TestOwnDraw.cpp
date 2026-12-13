// kf::draw (stage 5, layer 2, decision 0196): the heavy views draw through a
// canvas, the same pictures as JUCE's Graphics drew, and only what's seen.

#include "Check.h"
#include "Arrange.h"
#include "Controller.h"
#include "DrawJuce.h"
#include "Edit.h"
#include "Engine.h"
#include "MetersView.h"
#include "PianoRoll.h"
#include "PluginManager.h"

using namespace juce;
using namespace kal;

namespace
{
struct DrawSong
{
    PluginManager plugins;
    Engine engine { plugins };
    Controller c { engine };
    Id track = 0, clip = 0;
    // One clip of many notes: a sixteenth each, walking up and down two octaves.
    explicit DrawSong (int notes)
    {
        c.project = Project();
        track = edit::addTrack (c.project, TrackKind::Track, "Many");
        clip = edit::addMidiClip (c.project, track, 0, (Tick) notes * PPQ / 4);
        auto* cl = c.project.clip (clip);
        for (int i = 0; i < notes; ++i)
        {
            Note n;
            n.id = c.project.newId();
            n.start = (Tick) i * PPQ / 4;
            n.length = PPQ / 4;
            n.pitch = 48 + std::abs (i % 48 - 24);
            n.velocity = 100;
            cl->midi.notes.push_back (n);
        }
        c.refresh();
        c.selectClip (clip);
    }
};

int count (const kf::draw::List& list, kf::draw::List::Op op)
{
    int n = 0;
    for (auto& call : list.calls) n += call.op == op ? 1 : 0;
    return n;
}

// A view's paint() into a picture, and its calls kept in a list and played
// back through JUCE: the two pictures, byte for byte.
template <typename View> bool sameThroughList (View& view)
{
    Image direct (Image::ARGB, view.getWidth(), view.getHeight(), true, SoftwareImageType());
    {
        Graphics g (direct);
        view.paint (g);
    }
    kf::draw::List list;
    {
        Pen pen (list);
        view.draw (pen);
    }
    Image played (Image::ARGB, view.getWidth(), view.getHeight(), true, SoftwareImageType());
    {
        Graphics g (played);
        JuceCanvas canvas (g);
        list.playTo (canvas);
    }
    const Image::BitmapData a (direct, Image::BitmapData::readOnly), b (played, Image::BitmapData::readOnly);
    for (int y = 0; y < direct.getHeight(); ++y)
        if (std::memcmp (a.getLinePointer (y), b.getLinePointer (y), (size_t) (direct.getWidth() * a.pixelStride)) != 0)
            return false;
    return list.size() > 0;
}
}

TEST ("draw (0196, layer 2): the piano roll, the arrangement and the meters drawn through a kept list give JUCE's own pictures, byte for byte")
{
    DrawSong s (400);
    PianoRoll roll (s.c);
    roll.setSize (1200, 700);
    roll.timeline.startTick = 0;
    roll.timeline.pixelsPerTick = 100.0 / PPQ;
    roll.rowHeight = 12;
    roll.scrollPitch = 80;
    CHECK (sameThroughList (roll));

    Arrange arrange (s.c);
    arrange.setSize (1400, 600);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;
    s.c.refresh();
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    CHECK (sameThroughList (arrange));

    MetersView meters (s.c);
    meters.setSize (900, 400);
    CHECK (sameThroughList (meters));
}

TEST ("draw (0196, layer 2): the piano roll and the arrangement draw only the notes that can be seen, however many the clip has")
{
    // 20,000 notes; about 11 beats (44 notes) can be seen at a time.
    DrawSong s (20000);
    PianoRoll roll (s.c);
    roll.setSize (1200, 700);
    roll.timeline.startTick = PPQ * 1000;   // the middle of the clip
    roll.timeline.pixelsPerTick = 100.0 / PPQ;
    roll.rowHeight = 12;
    roll.scrollPitch = 80;
    kf::draw::List list;
    {
        Pen pen (list);
        roll.draw (pen);
    }
    // Each note seen is a filled and an outlined rounded rectangle.
    const int notes = count (list, kf::draw::List::Op::FillRounded);
    std::printf ("    piano roll: %d notes drawn of 20000, %d calls\n", notes, (int) list.size());
    CHECK (notes > 20);
    CHECK (notes < 200);

    Arrange arrange (s.c);
    arrange.setSize (1400, 600);
    arrange.timeline.startTick = PPQ * 1000;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;
    s.c.refresh();
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    kf::draw::List lanes;
    {
        Pen pen (lanes);
        arrange.draw (pen);
    }
    // The clip's notes are small filled rectangles: fewer than a screen's worth of them.
    const int rects = count (lanes, kf::draw::List::Op::FillRect);
    std::printf ("    arrangement: %d rectangles drawn, %d calls\n", rects, (int) lanes.size());
    CHECK (rects < 2000);
}
