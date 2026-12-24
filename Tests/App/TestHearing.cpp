// Chords and scales heard in recordings (0232), and a chord typed over the one there with the notes
// and audio under it following (0233), in the app: files listened to in the background, one undo step.
#include "Check.h"
#include "AudioFiles.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Harmony.h"
#include "Maths.h"
#include "Messages.h"
#include "PluginManager.h"

#include <cmath>
#include <cstdio>

using namespace kal;
using kf::File;
using kf::String;

namespace
{
File songFolder (const String& name)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("hearing").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

// Chords of two seconds each (a bar at 120), played by something with harmonics.
File chordsFile (const File& to, const std::vector<std::vector<int>>& bars)
{
    kf::audio::Buffer<float> b (2, 96000 * (int) bars.size());
    b.clear();
    for (size_t bar = 0; bar < bars.size(); ++bar)
        for (int pitch : bars[bar])
        {
            const double hz = 440.0 * std::pow (2.0, (pitch - 69) / 12.0);
            for (int h = 1; h <= 10 && hz * h < 15000; ++h)
                for (int i = 0; i < 96000; ++i)
                {
                    const double s = i / 48000.0, end = std::min (1.0, (2.0 - s) / 0.02);
                    const auto v = (float) (0.08 * std::pow (h, -1.3) * std::exp (-s * (0.5 + 0.2 * h)) * std::min (1.0, s / 0.005) * end * std::sin (6.283185307179586 * hz * h * s));
                    for (int ch = 0; ch < 2; ++ch) b.setSample (ch, (int) bar * 96000 + i, b.getSample (ch, (int) bar * 96000 + i) + v);
                }
        }
    auto w = audiofile::floatWav (to, 48000, 2);
    CHECK (w && audiofile::writeWhole (*w, b, 0, b.getNumSamples()));
    return to;
}

Id addAudio (Controller& c, const File& f, int bars)
{
    Clip clip;
    clip.kind = Clip::Kind::Audio;
    clip.length = PPQ * 4 * bars;
    clip.audio.file = f.getFullPathName().toStdString();
    clip.audio.sourceLength = 2.0 * bars;
    const Id track = edit::addTrack (c.project, TrackKind::Track, "Keys");
    return edit::addClip (c.project, track, clip);
}

// The chords heard, once every file has been listened to.
std::vector<std::string> heard (Controller& c, int bars)
{
    for (int i = 0; i < 1500; ++i)
    {
        bool waiting = false;
        const auto clips = c.heardClips (true, &waiting);
        if (! waiting)
        {
            std::vector<std::string> out;
            const auto along = harmony::chordsAlong (c.project, 0, PPQ * 4 * bars, true, &clips);
            for (int bar = 0; bar < bars; ++bar)
            {
                const Tick middle = PPQ * 4 * bar + PPQ * 2;
                std::string name;
                for (auto& a : along) if (a.start <= middle && middle < a.end) name = a.name;
                out.push_back (name);
                std::printf ("    bar %d: %s\n", bar + 1, name.c_str());
            }
            return out;
        }
        kf::messages::runDispatchLoopUntil (20);
    }
    CHECK (! "listened to in time");
    return {};
}

using Names = std::vector<std::string>;
} // namespace

TEST ("hearing (0232): an audio clip's chords are heard in the background, and its scale found")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songFolder ("Heard");
    c.file = dir.getChildFile ("Heard.kalibre");
    const Id clip = addAudio (c, chordsFile (dir.getChildFile ("keys.wav"), { { 48, 60, 64, 67 }, { 45, 60, 64, 69 }, { 41, 60, 65, 69 }, { 43, 59, 62, 67 } }), 4);
    c.refresh();
    CHECK (harmony::audioToHear (c.project, true).empty());   // not until it's asked for
    c.project.clip (clip)->detectChords = true;
    CHECK (heard (c, 4) == (Names { "C", "Amin", "F", "G" }));
    c.project.scale.root = 6;
    c.findScale();
    for (int i = 0; i < 500 && c.findingScale; ++i) kf::messages::runDispatchLoopUntil (20);
    CHECK (! c.findingScale);
    const auto name = String (harmony::scaleName (c.project.scale));
    CHECK (name.startsWith ("C ") && name.containsIgnoreCase ("major"));
}

TEST ("hearing (0233): a chord typed over a recording's changes that bar alone, in a file of its own, and is one undo step")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songFolder ("Changed");
    c.file = dir.getChildFile ("Changed.kalibre");
    const auto source = chordsFile (dir.getChildFile ("keys.wav"), { { 48, 60, 64, 67 }, { 48, 60, 64, 67 }, { 48, 60, 64, 67 } });
    const auto sizeBefore = source.getSize();
    const Id clip = addAudio (c, source, 3);
    c.project.clip (clip)->detectChords = true;
    c.refresh();
    CHECK (heard (c, 3) == (Names { "C", "C", "C" }));
    const auto before = c.project;

    CHECK (c.changeChord (PPQ * 4, PPQ * 8, "C", "Cm"));
    CHECK (! c.messageIsWarning);
    CHECK_EQ (c.project.tracks[0].clips().size(), size_t (3));
    CHECK_EQ (source.getSize(), sizeBefore);
    // The lane says what was typed; take that away, and what's heard says the same.
    c.project.chords.clear();
    CHECK (heard (c, 3) == (Names { "C", "Cmin", "C" }));

    // The pieces join: what's played at each cut is what was there.
    const auto& clips = c.project.tracks[0].clips();
    for (auto& piece : clips)
    {
        kf::audio::Buffer<float> now, was;
        double rate = 0;
        CHECK (Controller::readAudio (File (kf::String (piece.audio.file)), now, rate));
        CHECK (Controller::readAudio (source, was, rate));
        const double from = c.project.tempo.secondsAt (piece.start), to = c.project.tempo.secondsAt (piece.end());
        const auto at = [&] (double seconds) { return (int) std::lround ((piece.audio.sourceStart + seconds) * 48000); };
        const double skipped = c.project.tempo.secondsAt (piece.offset);
        for (double t : { from, to - 1.0 / 48000 })
        {
            const int n = at (skipped + t - from), o = (int) std::lround (t * 48000);
            CHECK (n >= 0 && n < now.getNumSamples());
            if (n >= 0 && n < now.getNumSamples()) CHECK (std::abs (now.getSample (0, n) - was.getSample (0, o)) < 0.003f);
        }
    }

    c.undo();
    CHECK (c.project.tracks == before.tracks);
    CHECK (c.project.chords == before.chords);
}

TEST ("hearing (0233): a chord typed over MIDI's and audio's together changes both; one that isn't a chord changes nothing")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const auto dir = songFolder ("Both");
    c.file = dir.getChildFile ("Both.kalibre");
    const Id audio = addAudio (c, chordsFile (dir.getChildFile ("keys.wav"), { { 48, 60, 64, 67 }, { 48, 60, 64, 67 } }), 2);
    const Id track = edit::addTrack (c.project, TrackKind::Track, "Pad");
    const Id midi = edit::addMidiClip (c.project, track, 0, PPQ * 8);
    for (int bar : { 0, 1 }) for (int pitch : { 60, 64, 67 })
    {
        Note n;
        n.start = PPQ * 4 * bar; n.length = PPQ * 4 - 10; n.pitch = pitch;
        edit::addNote (c.project, midi, n);
    }
    for (Id id : { audio, midi }) c.project.clip (id)->detectChords = true;
    c.refresh();
    const auto before = c.project;
    CHECK (! c.changeChord (PPQ * 4, PPQ * 8, "C", "Hello"));
    CHECK (c.messageIsWarning);
    CHECK (c.project.tracks == before.tracks);

    // To F: every note of the recording goes as far, so it's only transposed.
    CHECK (c.changeChord (PPQ * 4, PPQ * 8, "C", "F"));
    CHECK (harmony::soundingAt (c.project, PPQ * 5) == (std::vector<int> { 65, 69, 72 }));
    CHECK (harmony::soundingAt (c.project, PPQ) == (std::vector<int> { 60, 64, 67 }));
    int transposed = 0;
    for (auto& cl : c.project.track (c.project.tracks[0].id)->clips()) if (cl.start >= PPQ * 4) { CHECK (std::abs (cl.audio.transpose - 5) < 1e-9); ++transposed; }
    CHECK_EQ (transposed, 1);

    // Chosen clips alone, when some are.
    c.undo();
    c.selectedClips = { midi };
    CHECK (c.changeChord (PPQ * 4, PPQ * 8, "C", "Am"));
    CHECK (harmony::soundingAt (c.project, PPQ * 5) == (std::vector<int> { 57, 60, 64 }));
    CHECK_EQ (c.project.tracks[0].clips().size(), size_t (1));
}
