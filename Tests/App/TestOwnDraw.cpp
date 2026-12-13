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
    // JUCE's own drawing, as paint() is without the graphics card.
    Image direct (Image::ARGB, view.getWidth(), view.getHeight(), true, SoftwareImageType());
    {
        Graphics g (direct);
        JuceCanvas canvas (g);
        Pen pen (canvas);
        view.draw (pen);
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

namespace
{
struct Likeness { int pixels = 0, over8 = 0, over64 = 0, worst = 0; };

// The view drawn by JUCE's software and by the graphics card (with JUCE's
// software text), compared pixel by pixel.
template <typename View> Likeness cardAgainstJuce (View& view, const char* name)
{
    // JUCE's own drawing, as paint() is without the graphics card.
    Image direct (Image::ARGB, view.getWidth(), view.getHeight(), true, SoftwareImageType());
    {
        Graphics g (direct);
        JuceCanvas canvas (g);
        Pen pen (canvas);
        view.draw (pen);
    }
    CardDrawing card;
    kf::gpu::Pixels out;
    Likeness l;
    if (! card.render (view.getWidth(), view.getHeight(), 1.0f, false, [&] (Pen& g) { view.draw (g); }, out)) return l;
    const Image::BitmapData a (direct, Image::BitmapData::readOnly);
    for (int y = 0; y < direct.getHeight(); ++y)
    {
        auto* row = (const uint32_t*) a.getLinePointer (y);
        for (int x = 0; x < direct.getWidth(); ++x)
        {
            const uint32_t p = row[x], q = out.data[(size_t) y * (size_t) out.width + (size_t) x];
            int d = 0;
            for (int k = 0; k < 32; k += 8) d = std::max (d, std::abs ((int) ((p >> k) & 255) - (int) ((q >> k) & 255)));
            ++l.pixels;
            l.over8 += d > 8 ? 1 : 0;
            l.over64 += d > 64 ? 1 : 0;
            l.worst = std::max (l.worst, d);
        }
    }
    std::printf ("    %s: %d pixels, %.3f%% differ by more than 8 of 255, %.3f%% by more than 64, the most %d\n", name, l.pixels,
                 100.0 * l.over8 / l.pixels, 100.0 * l.over64 / l.pixels, l.worst);
    return l;
}
}

TEST ("draw (0196, layer 3): the piano roll, the arrangement and the meters drawn by the graphics card look as JUCE's drawing, within its edges' smoothing")
{
    if (CardDrawing::renderer() == nullptr)
    {
        std::printf ("    no graphics card to draw with here\n");
        CHECK (SystemStats::getEnvironmentVariable ("KALIBRE_EXPECT_CARD", {}) != "on");
        return;
    }
    std::printf ("    drawn by %s\n", CardDrawing::renderer()->name());
    DrawSong s (400);
    PianoRoll roll (s.c);
    roll.setSize (1200, 700);
    roll.timeline.startTick = 0;
    roll.timeline.pixelsPerTick = 100.0 / PPQ;
    roll.rowHeight = 12;
    roll.scrollPitch = 80;
    const auto r = cardAgainstJuce (roll, "piano roll");

    Arrange arrange (s.c);
    arrange.setSize (1400, 600);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;
    s.c.refresh();
    MessageManager::getInstance()->runDispatchLoopUntil (20);
    const auto a = cardAgainstJuce (arrange, "arrangement");

    MetersView meters (s.c);
    meters.setSize (900, 400);
    const auto m = cardAgainstJuce (meters, "meters");
    for (auto* l : { &r, &a, &m })
    {
        CHECK (l->pixels > 0);
        CHECK (l->over8 * 100 < l->pixels);      // 99 in 100 pixels within 8 of 255
        CHECK (l->over64 * 1000 < l->pixels);    // 999 in 1,000 within 64: only edges differ
    }
}
