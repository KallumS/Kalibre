// kf::draw (stage 5, layer 2, decision 0196): the heavy views draw through a
// canvas, the same pictures through a kept list as straight onto Kalibre's own
// canvas, only what's seen, and on the graphics card when that's the quicker, in
// Kalibre's own window (kf::gpu::ViewDrawing). JUCE's pictures of the same views
// kept (0199 layer 7, piece 8, step c): Kalibre's software drawing held to them.

#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "System.h"
#include "Files.h"
#include "Maths.h"
#include "AudioFormats.h"
#include "GpuView.h"
#include "Window.h"
#include "KeptUi.h"   // JUCE's answers kept (0199 layer 7, piece 8, step c)
#include "TheLook.h"

#include <chrono>
#include <map>
#include <thread>
#include "Arrange.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "MetersView.h"
#include "PianoRoll.h"
#include "PluginManager.h"
#include "SampleEditor.h"

using namespace kal;
using kf::draw::Image;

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

// A view's drawing (draw (Pen&)) by Kalibre's own software canvas, as its window
// draws it, at a point a pixel.
template <typename View> Image software (View& view)
{
    return Image::drawn (view.getWidth(), view.getHeight(), 1.0f, [&] (kf::draw::Canvas& c)
    {
        Pen pen (c);
        view.draw (pen);
    });
}

// The same view as JUCE's Graphics drew it (its JuceCanvas), while JUCE is here to ask.
template <typename View> Image juceDrawing (View& view)
{
    (void) view;
    return {};
}

// A view's paint() into a picture, and its calls kept in a list and played back
// onto the same canvas: the two pictures, byte for byte. And Kalibre's picture
// held to JUCE's of the same view, kept: no more than 3 pixels in 1,000 far from
// JUCE's (the meters' honest differences, its words' edges, are 1.6 in 1,000; the
// piano roll's notes drawn hollow, 9.8). `changed`: a place drawn otherwise since,
// left out of the comparison with JUCE's, and of that alone.
template <typename View> bool sameThroughList (View& view, const char* name, kf::draw::IntRect changed = {})
{
    const auto direct = software (view);
    kf::draw::List list;
    {
        Pen pen (list);
        view.draw (pen);
    }
    const auto played = Image::drawn (view.getWidth(), view.getHeight(), 1.0f, [&] (kf::draw::Canvas& c) { list.playTo (c); });
    const bool same = direct.isValid() && played.isValid() && direct.get()->pixels == played.get()->pixels;
    auto held = direct;
    if (! changed.isEmpty())
    {
        // JUCE's own pixels there, so nothing in it can differ; all round it is held as before.
        const auto juce = testing::keptUi::juceDrew (kf::String ("draw/") + name, juceDrawing (view));
        if (juce.getWidth() != direct.getWidth() || juce.getHeight() != direct.getHeight()) return false;
        for (int y = changed.getY(); y < changed.getBottom(); ++y)
            for (int x = changed.getX(); x < changed.getRight(); ++x) held.setPixel (x, y, juce.pixel (x, y));
    }
    const int off = testing::keptUi::offFromJuce (kf::String ("draw/") + name, held, juceDrawing (view), 3);
    return same && off == 0 && list.size() > 0;
}
}

TEST ("draw (0196, layer 2): the piano roll, the arrangement and the meters drawn through a kept list give the same pictures, byte for byte, and JUCE's kept ones")
{
    testing::TheLook look;
    DrawSong s (400);
    PianoRoll roll (s.c);
    roll.setSize (1200, 700);
    roll.timeline.startTick = 0;
    roll.timeline.pixelsPerTick = 100.0 / PPQ;
    roll.rowHeight = 12;
    roll.scrollPitch = 80;
    CHECK (sameThroughList (roll, "piano-roll"));

    Arrange arrange (s.c);
    arrange.setSize (1400, 600);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;
    s.c.refresh();
    kf::messages::runDispatchLoopUntil (20);
    // A clip is its track's full colour with black or white notes now, not JUCE's day's dark
    // one with pale notes (0212, 0215): the clip's place is left out of JUCE's comparison,
    // as the musician chose (23 December). "track colours (0215)" holds what's drawn in it.
    const auto clip = arrange.clipArea (s.clip).getSmallestIntegerContainer().getIntersection ({ 0, 0, arrange.getWidth(), arrange.getHeight() });
    CHECK (! clip.isEmpty());
    CHECK (sameThroughList (arrange, "arrangement", clip));

    MetersView meters (s.c);
    meters.setSize (900, 400);
    CHECK (sameThroughList (meters, "meters"));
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
    kf::messages::runDispatchLoopUntil (20);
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

// The view drawn by Kalibre's own software canvas and by the graphics card (with
// the system's own words, as on screen), compared pixel by pixel.
template <typename View> Likeness cardAgainstSoftware (View& view, const char* name)
{
    const auto direct = software (view);
    kf::gpu::ViewDrawing card;
    kf::gpu::Pixels out;
    Likeness l;
    if (! direct.isValid() || ! card.render (view.getWidth(), view.getHeight(), 1.0f, [&] (kf::draw::Canvas& c) { Pen g (c); view.draw (g); }, out))
        return l;
    if (out.width != direct.getWidth() || out.height != direct.getHeight()) return l;
    const auto& a = direct.get()->pixels;
    for (size_t i = 0; i < a.size(); ++i)
    {
        const uint32_t p = a[i], q = out.data[i];
        int d = 0;
        for (int k = 0; k < 32; k += 8) d = std::max (d, std::abs ((int) ((p >> k) & 255) - (int) ((q >> k) & 255)));
        ++l.pixels;
        l.over8 += d > 8 ? 1 : 0;
        l.over64 += d > 64 ? 1 : 0;
        l.worst = std::max (l.worst, d);
    }
    std::printf ("    %s: %d pixels, %.3f%% differ by more than 8 of 255, %.3f%% by more than 64, the most %d\n", name, l.pixels,
                 100.0 * l.over8 / std::max (1, l.pixels), 100.0 * l.over64 / std::max (1, l.pixels), l.worst);
    return l;
}
}

TEST ("draw (0196, layer 3): the piano roll, the arrangement and the meters drawn by the graphics card look as the software draws them, within its edges' smoothing")
{
    if (kf::gpu::ViewDrawing::renderer() == nullptr)
    {
        std::printf ("    no graphics card to draw with here\n");
        CHECK (kf::system::environment ("KALIBRE_EXPECT_CARD") != "on");
        return;
    }
    testing::TheLook look;
    std::printf ("    drawn by %s\n", kf::gpu::ViewDrawing::renderer()->name());
    DrawSong s (400);
    PianoRoll roll (s.c);
    roll.setSize (1200, 700);
    roll.timeline.startTick = 0;
    roll.timeline.pixelsPerTick = 100.0 / PPQ;
    roll.rowHeight = 12;
    roll.scrollPitch = 80;
    const auto r = cardAgainstSoftware (roll, "piano roll");

    Arrange arrange (s.c);
    arrange.setSize (1400, 600);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 100.0 / PPQ;
    s.c.refresh();
    kf::messages::runDispatchLoopUntil (20);
    const auto a = cardAgainstSoftware (arrange, "arrangement");

    MetersView meters (s.c);
    meters.setSize (900, 400);
    const auto m = cardAgainstSoftware (meters, "meters");
    for (auto* l : { &r, &a, &m })
    {
        CHECK (l->pixels > 0);
        CHECK (l->over8 * 100 < l->pixels);      // 99 in 100 pixels within 8 of 255
        CHECK (l->over64 * 1000 < l->pixels);    // 999 in 1,000 within 64: only edges differ
    }
}

namespace
{
bool cardHere()
{
    if (! kf::gpu::cardDrawing() || kf::gpu::ViewDrawing::renderer() == nullptr || ! kf::gpu::ViewDrawing::renderer()->onCard())
    {
        std::printf ("    the card doesn't draw here (switched off, or software only)\n");
        return false;
    }
    return true;
}

// A view's frame through its card drawing onto Kalibre's own canvas, as its window
// draws it: the picture, and whether the frame was the card's.
template <typename View> Image frameOf (kf::gpu::ViewDrawing& card, View& view, kf::draw::Rect part = { 0, 0, -1, -1 })
{
    const float w = (float) view.getWidth(), h = (float) view.getHeight();
    if (part.w < 0) part = { 0, 0, w, h };
    return Image::drawn (view.getWidth(), view.getHeight(), 1.0f, [&] (kf::draw::Canvas& c)
    {
        c.clipTo (part);
        CHECK (card.paint (c, part, w, h, 1.0f, [&] (kf::draw::Canvas& k) { Pen p (k); view.draw (p); }));
    });
}
}

TEST ("draw (0196, layer 6): a light frame is the software's, nothing kept; after a heavy frame the next are the card's, until one is light again")
{
    if (! cardHere()) return;
    // A view of so many squares, each its own colour call and rectangle.
    struct Squares
    {
        int count = 10;
        int getWidth() const { return 400; }
        int getHeight() const { return 300; }
        void draw (Pen& g)
        {
            for (int i = 0; i < count; ++i)
            {
                g.setColour (kf::draw::Colour (i == 0 ? 0xff3060c0 : 0xff102030));
                g.fillRect (i == 0 ? kf::draw::IntRect (10, 10, 20, 20) : kf::draw::IntRect (100 + i % 200, 100, 1, 1));
            }
        }
    } view;
    kf::gpu::ViewDrawing card;
    card.from = 4000;   // by calls, so the test doesn't depend on this machine's speed
    auto frame = [&]
    {
        const auto image = frameOf (card, view);
        CHECK_EQ (image.pixel (15, 15), (uint32_t) 0xff3060c0);
        return card.lastOnCard;
    };
    const int heavy = (int) card.from / 2 + 1;
    CHECK (! frame());          // light: the software's
    CHECK (! frame());
    view.count = heavy;
    CHECK (! frame());          // the first heavy frame is still the software's: it's only counted
    CHECK (frame());            // the next is the card's
    CHECK (frame());
    view.count = 10;
    CHECK (frame());            // still the card's: the last was heavy
    CHECK (! frame());          // light again: the software's
    view.count = (int) card.from / 3;
    CHECK (! frame());          // a third of the way: the software's
    view.count = heavy;
    CHECK (! frame());
    view.count = (int) card.from / 3;
    CHECK (frame());            // more than half of a heavy frame's after one: still the card's
    view.count = 10;
    CHECK (frame());
    CHECK (! frame());
}

TEST ("draw (0196, layer 6): a view that paints its whole background first is finished by the card on the frame it turns heavy, never all in software")
{
    if (! cardHere()) return;
    struct Covered
    {
        int count = 10;
        int getWidth() const { return 400; }
        int getHeight() const { return 300; }
        void draw (Pen& g)
        {
            g.fillAll (kf::draw::Colour (0xff202020));
            g.saveState();
            g.reduceClipRegion (kf::draw::IntRect (0, 0, 200, 300));
            g.setColour (kf::draw::Colour (0x80ffffff));   // left see-through as the frame stops: the card's picture mustn't be
            for (int i = 0; i < count; ++i)
                g.fillRect (kf::draw::IntRect (100 + i % 50, 200, 1, 1));
            g.restoreState();
            g.setColour (kf::draw::Colour (0xff3060c0));
            g.fillRect (kf::draw::IntRect (300, 10, 20, 20));   // past the clip: drawn whatever the clip was
        }
    } view;
    kf::gpu::ViewDrawing card;
    card.from = 4000;   // by calls, so the test doesn't depend on this machine's speed
    auto frame = [&]
    {
        const auto image = frameOf (card, view);
        CHECK_EQ (image.pixel (310, 20), (uint32_t) 0xff3060c0);
        CHECK_EQ (image.pixel (5, 5), (uint32_t) 0xff202020);
        return card.lastOnCard;
    };
    CHECK (! frame());          // the first frame is the software's all through, whatever it holds
    view.count = (int) card.from + 10;
    CHECK (frame());            // turned heavy part-way: the card finished it
    CHECK (frame());
}

TEST ("draw (0196, layer 6): by default a frame goes to the card when the software takes longer than the card, and comes back when it would be quicker")
{
    using kf::gpu::ViewDrawing;
    CHECK (ViewDrawing::cardFrom() == ViewDrawing::byTime || kf::system::environment ("KALIBRE_CARD_FROM").isNotEmpty());
    // The arrangement: 1.5 ms in software against the card's 4: the software's.
    CHECK (! ViewDrawing::cardIsQuicker (1.5, 4.0, false));
    // The 100,000-note piano roll: 220 ms against 30: the card's.
    CHECK (ViewDrawing::cardIsQuicker (220.0, 30.0, false));
    // Near the line, a margin either way: a frame doesn't go back and forth.
    CHECK (! ViewDrawing::cardIsQuicker (4.5, 4.0, false));   // not yet worth moving to the card
    CHECK (ViewDrawing::cardIsQuicker (4.5, 4.0, true));      // nor worth leaving it
    CHECK (! ViewDrawing::cardIsQuicker (3.0, 4.0, true));    // clearly quicker in software: back
}

TEST ("draw (0196, layer 6): when the window asks for only part of a view, the card draws only that part, in its place, as the software would")
{
    if (! cardHere()) return;
    // Whole-pixel squares in a pattern: the card's are the software's to the value.
    struct Pattern
    {
        int getWidth() const { return 400; }
        int getHeight() const { return 300; }
        void draw (Pen& g)
        {
            g.fillAll (kf::draw::Colour (0xff181818));
            for (int y = 0; y < 30; ++y)
                for (int x = 0; x < 40; ++x)
                {
                    g.setColour (kf::draw::Colour (0xff000000u | (uint32_t) (x * 6) << 16 | (uint32_t) (y * 8) << 8 | 0x40u));
                    g.fillRect (x * 10, y * 10, 7, 7);
                }
        }
    } view;
    const auto direct = software (view);
    kf::gpu::ViewDrawing card;
    card.from = 0;   // every frame on the card
    const kf::draw::Rect part { 123, 47, 101, 59 };
    Image image;
    for (int frame = 0; frame < 2; ++frame) image = frameOf (card, view, part);
    CHECK (card.lastOnCard);
    int differ = 0, outside = 0;
    for (int y = 0; y < 300; ++y)
        for (int x = 0; x < 400; ++x)
        {
            const auto got = image.pixel (x, y);
            if (part.contains ((float) x + 0.5f, (float) y + 0.5f)) differ += got != direct.pixel (x, y) ? 1 : 0;
            else outside += got != 0 ? 1 : 0;
        }
    std::printf ("    %d of %d pixels of the part differ, %d outside it drawn\n", differ, (int) (part.w * part.h), outside);
    CHECK_EQ (differ, 0);
    CHECK_EQ (outside, 0);
}

#include "MainHeld.h"   // the main view in a window of Kalibre's own (0199 layer 7, piece 8, step c)

TEST ("draw (0196, layer 6): the window isn't held while the graphics card gets ready: a message sent as it opens is answered within three frames")
{
    // Making the card's renderer took 45 to 330 ms on the musician's Mac with its
    // shaders compiled afresh, and longer on CI's; done on the message thread, the
    // window froze as it opened. Here a renderer that takes 300 ms to make.
    if (! kf::gpu::cardDrawing()) return;
    kf::gpu::ViewDrawing::remakeWith ([]
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (300));
        return kf::gpu::makeRenderer();
    });
    testing::TheLook look;
    {
        PluginManager plugins;
        Engine engine (plugins);
        Controller c (engine);
        testing::MainHeld w (c);
        std::atomic<bool> answered { false };
        const auto t0 = kf::time::msCounterHiRes();
        kf::messages::post ([&] { answered = true; });
        double ms = 0;
        while (! answered && ms < 2000)
        {
            kf::messages::runDispatchLoopUntil (1);
            ms = kf::time::msCounterHiRes() - t0;
        }
        std::printf ("    answered after %.1f ms\n", ms);
        CHECK (answered.load());
        CHECK (ms < 50.0);
        // The card is there for the views that want it, once it's ready.
        CHECK ((kf::gpu::ViewDrawing::renderer() != nullptr) == (kf::gpu::makeRenderer() != nullptr));
    }
    kf::gpu::ViewDrawing::remakeWith (nullptr);   // the usual way again
}

TEST ("arrangement: audio and MIDI clips are solid, and at 80% opacity when chosen, the grid showing through")
{
    DrawSong s (16);
    Clip audio;
    audio.kind = Clip::Kind::Audio;
    audio.start = PPQ * 8;
    audio.length = PPQ * 8;
    audio.name = "Take";
    audio.audio.file = "/nowhere/take.wav";
    audio.audio.sourceLength = 4.0;
    const Id t2 = edit::addTrack (s.c.project, TrackKind::Track, "Audio");
    const Id a2 = edit::addClip (s.c.project, t2, audio);
    s.c.refresh();
    Arrange arrange (s.c);
    arrange.setSize (1400, 600);
    arrange.timeline.startTick = 0;
    arrange.timeline.pixelsPerTick = 60.0 / PPQ;
    kf::messages::runDispatchLoopUntil (20);
    // Each clip's body (corners of 4) and name bar (3.5): how solid the colour they're filled with is.
    const auto fills = [&]
    {
        kf::draw::List list;
        {
            Pen pen (list);
            arrange.draw (pen);
        }
        using Op = kf::draw::List::Op;
        uint32_t colour = 0;
        std::map<int, int> bodies, bars;   // how solid, and how many
        for (const auto& call : list.calls)
        {
            if (call.op == Op::Colour) colour = call.colour;
            if (call.op != Op::FillRounded) continue;
            if (call.f[4] == 4.0f) ++bodies[(int) (colour >> 24)];
            if (call.f[4] == 3.5f) ++bars[(int) (colour >> 24)];
        }
        return std::pair { bodies, bars };
    };
    // The musician's numbers: 85% until 0212, 75%, 80%, and since 0215 solid but for those chosen.
    s.c.selectedClips.clear();
    const auto [bodies, bars] = fills();
    CHECK (bodies.size() == 1 && bodies.count (255) && bodies.at (255) >= 2);   // the MIDI clip and the audio one
    CHECK (bars.size() == 1 && bars.count (255) && bars.at (255) >= 2);
    s.c.selectedClips = { a2 };
    const auto [chosenBodies, chosenBars] = fills();
    CHECK (chosenBodies.count (204) && chosenBodies.at (204) == 1 && chosenBodies.count (255));   // the one chosen, not the other
    CHECK (chosenBars.count (204) && chosenBars.at (204) == 1 && chosenBars.count (255));
}

TEST ("draw (0197, layer 2): the sample editor is Kalibre's own view: a drag chooses a range, and its waveform and spectrum (a picture) look on the card as the software draws them, and as JUCE drew them")
{
    testing::TheLook look;
    // Two seconds that rise in pitch: a spectrum with something in it.
    const auto dir = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreSampleEditorTest");
    dir.deleteRecursively();
    dir.createDirectory();
    const auto file = dir.getChildFile ("Rise.wav");
    {
        kf::audio::Buffer<float> b (2, 96000);
        double phase = 0;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            phase += kf::twoPi<double> * (200.0 + 4000.0 * i / b.getNumSamples()) / 48000.0;
            for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.5f * (float) std::sin (phase));
        }
        kf::audio::WriterOptions o;
        o.sampleRate = 48000;
        o.numChannels = 2;
        o.bitsPerSample = 24;
        auto w = kf::audio::Writer::wav (file, o);
        CHECK (w != nullptr);
        if (w != nullptr) w->write (b.getArrayOfReadPointers(), 2, b.getNumSamples());
    }
    PluginManager plugins;
    Engine engine { plugins };
    Controller c { engine };
    c.project = Project();
    const auto track = edit::addTrack (c.project, TrackKind::Track, "Audio");
    Clip clip;
    clip.kind = Clip::Kind::Audio;
    clip.start = 0;
    clip.length = PPQ * 4;
    clip.audio.file = file.getFullPathName().toStdString();
    clip.audio.sourceLength = 2.0;
    const auto id = edit::addClip (c.project, track, clip);
    c.refresh();
    c.selectClip (id);

    SampleEditor editor (c);
    editor.setSize (1000, 300);
    editor.load();
    CHECK (editor.chosen().first < 0);

    // A drag across the middle half of the waveform: about the middle second.
    kf::ui::Mouse m;
    m.position = m.downPosition = { 258.0f, 150.0f };
    editor.mouseDown (m);
    m.position = { 742.0f, 150.0f };
    m.movedSinceDown = true;
    editor.mouseDrag (m);
    editor.mouseUp (m);
    const auto [from, to] = editor.chosen();
    CHECK (std::abs (from - 24000) < 600);
    CHECK (std::abs (to - 72000) < 600);

    struct Drawn
    {
        SampleEditor& e;
        int getWidth() const { return e.getWidth(); }
        int getHeight() const { return e.getHeight(); }
        void draw (Pen& g) { e.paint (g.canvas); }
    } drawn { editor };
    CHECK_EQ (testing::keptUi::offFromJuce ("draw/sample-editor-wave", software (drawn), juceDrawing (drawn)), 0);
    if (kf::gpu::ViewDrawing::renderer() == nullptr)
    {
        std::printf ("    no graphics card to draw with here\n");
        return;
    }
    const auto wave = cardAgainstSoftware (drawn, "sample editor, its waveform");
    editor.spectral = true;
    editor.load();
    kf::draw::List list;
    {
        Pen pen (list);
        drawn.draw (pen);
    }
    CHECK_EQ (count (list, kf::draw::List::Op::Picture), 1);
    CHECK_EQ (testing::keptUi::offFromJuce ("draw/sample-editor-spectrum", software (drawn), juceDrawing (drawn)), 0);
    const auto spectrum = cardAgainstSoftware (drawn, "sample editor, its spectrum");
    for (auto* l : { &wave, &spectrum })
    {
        CHECK (l->pixels > 0);
        CHECK (l->over8 * 50 < l->pixels);       // 49 in 50 pixels within 8 of 255 (a stretched picture smooths a little differently)
        CHECK (l->over64 * 500 < l->pixels);
    }
    dir.deleteRecursively();
}

TEST ("draw (0197, layer 2): a view inside another, marked heavy, is drawn on the graphics card in Kalibre's own window; one not marked by the software, as before")
{
    if (! cardHere()) return;
    struct Square : kf::ui::View
    {
        void paint (kf::draw::Canvas& canvas) override
        {
            Pen g (canvas);
            g.setColour (kf::draw::Colour (0xff3060c0));
            g.fillRect (kf::draw::IntRect (10, 10, 20, 20));
        }
    };
    struct Zone : kf::ui::View
    {
        Square heavy, light;
        Zone()
        {
            heavy.setDrawnOnCard (true);
            add (heavy);
            add (light);
            heavy.setBounds ({ 0, 0, 100, 100 });
            light.setBounds ({ 100, 0, 100, 100 });
        }
    } zone;
    kf::ui::Window w (zone);
    w.setSize (200, 100);
    zone.heavy.cardDrawing().from = zone.light.cardDrawing().from = 0;   // every frame the card's, if the view is drawn there
    Image shot;
    for (int i = 0; i < 3; ++i)
        shot = Image::drawn (200, 100, 1.0f, [&] (kf::draw::Canvas& c) { w.paint (c, { 0, 0, 200, 100 }); });
    CHECK (zone.heavy.cardDrawing().lastOnCard);
    CHECK (! zone.light.cardDrawing().lastOnCard);
    CHECK_EQ (shot.pixel (15, 15), (uint32_t) 0xff3060c0);    // the card's square
    CHECK_EQ (shot.pixel (115, 15), (uint32_t) 0xff3060c0);   // the software's
}

