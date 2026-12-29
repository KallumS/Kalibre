// What a second outside review found (0248): an archive and a stem never cost the one before, a long
// MIDI take is whole, a Save As that fails changes nothing, collecting says what happened, relinking
// doesn't guess, and the interface's outputs have their memory before anything plays.
#include "Check.h"
#include "AudioFiles.h"
#include "BuiltFor.h"
#include "Controller.h"
#include "Edit.h"
#include "HardwareInsert.h"
#include "LibraryView.h"
#include "MainView.h"
#include "MainWindow.h"
#include "ProjectFile.h"
#include "ProjectTools.h"
#include "QuestionView.h"
#include "Uikf.h"
#include "Zip.h"

#ifndef _WIN32
 #include <csignal>
 #include <sys/resource.h>
#endif

using namespace kal;
using kf::File;
using kf::String;

namespace
{
struct Place
{
    explicit Place (const char* name) : folder (File::getSpecialLocation (File::tempDirectory).getChildFile (String ("KalibreWhole ") + name)) { folder.deleteRecursively(); folder.createDirectory(); }
    ~Place() { folder.deleteRecursively(); }
    File in (const char* name) const { return folder.getChildFile (name); }
    File folder;
};

File tone (const File& f, double seconds = 1.0, float pitch = 0.05f)
{
    kf::audio::Buffer<float> b (2, (int) (48000 * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.3f * std::sin ((float) i * pitch));
    f.getParentDirectory().createDirectory();
    auto w = audiofile::floatWav (f, 48000, 2);
    CHECK (w != nullptr && audiofile::writeWhole (*w, b, 0, b.getNumSamples()));
    return f;
}

Clip clipOf (const File& f, Tick start = 0, double seconds = 1.0)
{
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.name = f.getFileNameWithoutExtension().toStdString();
    c.start = start;
    c.length = (Tick) (PPQ * 2 * seconds);
    c.audio.file = f.getFullPathName().toStdString();
    c.audio.sourceLength = seconds;
    return c;
}

Engine::RenderOptions second (double from)
{
    Engine::RenderOptions o;
    o.start = from;
    o.end = from + 1;
    o.tail = 0;
    return o;
}

std::string bytesOf (const File& f)
{
    kf::FileInputStream in (f);
    std::string all ((size_t) f.getSize(), 0);
    if (in.openedOk()) in.read (all.data(), (int) all.size());
    return all;
}

void wait (int ms = 40) { kf::messages::runDispatchLoopUntil (ms); }

// A sound card called by hand.
struct Card final : public kf::audio::Device
{
    Card (int n, int o) : kf::audio::Device ("Card", "Test"), size (n), outs (o) {}
    std::vector<String> getOutputChannelNames() override { return std::vector<String> ((size_t) outs, "Out"); }
    std::vector<String> getInputChannelNames() override { return { "L", "R" }; }
    std::vector<double> getAvailableSampleRates() override { return { 48000.0 }; }
    std::vector<int> getAvailableBufferSizes() override { return { size }; }
    int getDefaultBufferSize() override { return size; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return size; }
    double getCurrentSampleRate() override { return 48000.0; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, outs, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    int size, outs;
};

void block (Engine& e, int channels, int n, float* loudest = nullptr)
{
    kf::audio::Buffer<float> in (2, n), out (channels, n);
    in.clear();
    out.clear();
    e.audioDeviceIOCallback (in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), channels, n);
    if (loudest != nullptr) *loudest = std::max (*loudest, out.getMagnitude (0, n));
}
}

TEST ("kept whole (0248): an archive isn't made without its audio unasked, in either version of the song, and the one before stays")
{
    Place at ("archive");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (tone (at.in ("First.wav"))));
    c.apply ("Version", [] (Project& p) { edit::newSongVersion (p); });
    const auto second = tone (at.in ("Second.wav"), 1.0, 0.08f);
    c.apply ("Other", [&] (Project& p) { p.track (t)->clips()[0].audio.file = second.getFullPathName().toStdString(); });
    const auto zip = at.in ("Song.zip");
    CHECK (c.archive (zip));
    const auto good = bytesOf (zip);
    {
        kf::ZipFile z (zip);
        CHECK_EQ (z.getNumEntries(), 3);
    }
    at.in ("First.wav").moveFileTo (at.in ("Away.wav"));   // only the version that isn't playing has it
    CHECK (! c.archive (zip));
    CHECK (bytesOf (zip) == good);
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("First.wav"));
    at.in ("Away.wav").moveFileTo (at.in ("First.wav"));
   #ifndef _WIN32
    {
        // A disk that fills halfway.
        auto was = std::signal (SIGXFSZ, SIG_IGN);
        rlimit before {};
        getrlimit (RLIMIT_FSIZE, &before);
        auto now = before;
        now.rlim_cur = 400000;
        setrlimit (RLIMIT_FSIZE, &now);
        const bool made = c.archive (zip);
        setrlimit (RLIMIT_FSIZE, &before);
        std::signal (SIGXFSZ, was);
        CHECK (! made);
        CHECK (bytesOf (zip) == good);
    }
   #endif
    CHECK_EQ (at.folder.findChildFiles (File::findFiles, false).size(), size_t (3));   // two sounds and the archive: nothing half made
    // Unpacked away from the originals, both versions have their sound.
    CHECK (c.archive (zip));
    kf::ZipFile z (zip);
    for (int i = 0; i < z.getNumEntries(); ++i)
    {
        const auto to = at.in ("Out").getChildFile (z.getEntry (i)->filename);
        to.getParentDirectory().createDirectory();
        std::string bytes;
        if (auto in = z.createStreamForEntry (i)) in->readIntoString (bytes);
        CHECK (to.replaceWithData (bytes.data(), bytes.size()));
    }
    at.in ("First.wav").deleteFile();
    second.deleteFile();
    Controller d (engine);
    CHECK (d.open (at.in ("Out").getChildFile ("Untitled").getChildFile ("Untitled.kalibre")));
    CHECK (d.missingFiles().empty());
    CHECK_EQ (projecttools::referencedFiles (d.project).size(), size_t (2));
}

TEST ("kept whole (0248): a stem with nothing in it doesn't take away the one exported before, and says that one's still there")
{
    Place at ("stems");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav"))));
    const auto out = at.in ("Tracks").getChildFile ("Song.wav");
    out.getParentDirectory().createDirectory();
    const auto stem = out.getSiblingFile ("Song - Vox.wav");
    CHECK (c.exportAudio (out, second (0), true));
    CHECK (stem.existsAsFile());
    const auto good = bytesOf (stem);
    CHECK (c.exportAudio (out, second (20), true));   // nothing sung there
    CHECK (stem.existsAsFile());
    if (stem.existsAsFile()) CHECK (bytesOf (stem) == good);
    CHECK (c.message.contains ("Song - Vox.wav"));   // not taken for part of this export
    // Where there was none, none's made; and a mix of silence is still a mix.
    const auto empty = at.in ("Empty").getChildFile ("Song.wav");
    empty.getParentDirectory().createDirectory();
    CHECK (c.exportAudio (empty, second (20), true));
    CHECK (empty.getParentDirectory().findChildFiles (File::findFiles, false).empty());
    CHECK (c.exportAudio (at.in ("Mix.wav"), second (20), false));
    CHECK (at.in ("Mix.wav").getSize() > 1000);
}

namespace
{
// Records what's played in for `messages` messages, a note first and last; `listening` lets the window look now and then.
struct Take { int events = 0, notes = 0; Tick end = 0, lastLength = 0; String message; bool warned = false, last = false; };
Take longTake (int messages, bool listening)
{
    Place at ("take");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Keys");
    CHECK (c.saveAs (at.in ("Song.kalibre")));
    c.focusTrack = t;
    c.arm (t, ArmFor::MidiInput);
    c.project.metronome.preRollBars = 0;
    Card card (512, 2);
    engine.audioDeviceAboutToStart (&card);
    wait();
    c.refresh();
    wait();
    c.record();
    for (int i = 0; i < 4; ++i) block (engine, 2, 512);
    engine.playIn (kf::midi::Message::noteOn (1, 60, (std::uint8_t) 100));
    block (engine, 2, 512);
    engine.playIn (kf::midi::Message::noteOff (1, 60));
    int sent = 0;
    for (int b = 0; sent < messages; ++b)
    {
        for (int i = 0; i < 40 && sent < messages; ++i, ++sent) engine.playIn (kf::midi::Message::controllerEvent (1, 1, sent % 128));
        block (engine, 2, 512);
        if (listening && b % 60 == 59) wait (50);
    }
    engine.playIn (kf::midi::Message::noteOn (1, 72, (std::uint8_t) 100));
    for (int i = 0; i < 40; ++i) block (engine, 2, 512);
    engine.playIn (kf::midi::Message::noteOff (1, 72));
    for (int i = 0; i < 40; ++i) block (engine, 2, 512);
    c.stop();
    block (engine, 2, 512);
    wait (120);
    Take got;
    for (auto& clip : c.project.track (t)->clips())
    {
        got.events += (int) clip.midi.events.size();
        got.notes += (int) clip.midi.notes.size();
        for (auto& n : clip.midi.notes) if (n.pitch == 72) { got.last = true; got.lastLength = n.length; }
    }
    got.message = c.message;
    got.warned = c.messageIsWarning;
    engine.audioDeviceStopped();
    return got;
}
}

TEST ("kept whole (0248): a long MIDI take full of controller moves keeps its last note, its length and every move")
{
    const auto t = longTake (24000, true);
    std::printf ("  %d moves and %d notes kept, the last %d ticks long\n", t.events, t.notes, (int) t.lastLength);
    CHECK_EQ (t.notes, 2);
    CHECK (t.last);
    CHECK (t.lastLength > PPQ / 2 && t.lastLength < PPQ * 2);   // 40 blocks: 0.43 s, 0.85 of a beat
    CHECK (! t.warned);
}

TEST ("kept whole (0248): a MIDI take the window couldn't keep up with says it isn't whole")
{
    const auto t = longTake (12000, false);
    CHECK (t.warned);
    CHECK (t.message.contains ("Keys"));
}

TEST ("kept whole (0248): a Save As that fails leaves where the song's audio is as it was, in Undo too")
{
    Place at ("save as");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto song = at.in ("Song").getChildFile ("Song.kalibre");
    song.getParentDirectory().createDirectory();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav"))));
    CHECK (c.saveAs (song));
    CHECK (c.collectAndSave());
    c.apply ("Rename", [t] (Project& p) { p.track (t)->name = "Lead"; });
    at.in ("Not a folder").replaceWithText ("x");
    CHECK (! c.saveAs (at.in ("Not a folder").getChildFile ("New Name.kalibre")));
    const auto where = [&] { return c.project.track (t)->clips()[0].audio.file; };
    CHECK_EQ (where(), std::string ("Audio/Vocal.wav"));
    CHECK (c.save());
    CHECK (! song.loadFileAsString().contains (at.folder.getFileName()));
    c.undo();
    CHECK_EQ (where(), std::string ("Audio/Vocal.wav"));
}

TEST ("kept whole (0248): Collect All Files counts what's missing in the song's own folder, and doesn't say saved when it wasn't")
{
    Place at ("collect");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto song = at.in ("Song").getChildFile ("Song.kalibre");
    song.getParentDirectory().createDirectory();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    const auto own = tone (at.in ("Song").getChildFile ("Audio/Take 1.wav"));
    edit::addClip (c.project, t, clipOf (own));
    CHECK (c.saveAs (song));
    own.deleteFile();
    c.collectAndSave();
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("1 could not be found"));
    // The song's file can't be written: its folder's name taken by a folder.
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav")), PPQ * 4));
    song.deleteFile();
    song.createDirectory();
    song.getChildFile ("in the way").replaceWithText ("x");
    CHECK (! c.collectAndSave());
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("couldn't be saved"));
    CHECK (! c.message.contains ("and saved"));
}

TEST ("kept whole (0248): two recordings of one name are never both made the same sound by Relink or a moved folder")
{
    Place at ("relink");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (File ("/gone/Monday/Take 1.wav")));
    edit::addClip (c.project, t, clipOf (File ("/gone/Tuesday/Take 1.wav"), PPQ * 4));
    tone (at.in ("Found").getChildFile ("Monday/Take 1.wav"));
    tone (at.in ("Found").getChildFile ("Tuesday/Take 1.wav"), 1.0, 0.09f);
    CHECK_EQ (c.relinkFrom (at.in ("Found")), 2);
    CHECK (c.project.track (t)->clips()[0].audio.file != c.project.track (t)->clips()[1].audio.file);
    CHECK (String (c.project.track (t)->clips()[0].audio.file).contains ("Monday"));
    // Nothing to tell them apart by: neither's guessed.
    c.undo();
    tone (at.in ("Other").getChildFile ("One/Take 1.wav"));
    tone (at.in ("Other").getChildFile ("Two/Take 1.wav"), 1.0, 0.09f);
    CHECK_EQ (c.relinkFrom (at.in ("Other")), 0);
    CHECK_EQ (c.missingFiles().size(), size_t (2));
    // One file isn't two recordings.
    at.in ("Other").getChildFile ("Two").deleteRecursively();
    CHECK_EQ (c.relinkFrom (at.in ("Other")), 0);
    // A moved song's folder with one of that name in it.
    const auto song = at.in ("Song").getChildFile ("Song.kalibre");
    tone (at.in ("Song").getChildFile ("Audio/Take 1.wav"));
    song.replaceWithText (String (file::save (c.project)));
    CHECK (c.open (song));
    CHECK_EQ (c.missingFiles().size(), size_t (2));
}

TEST ("kept whole (0248): the interface's outputs have their memory before the first block, and a longer block or more channels never ask for more")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    auto& sends = HardwareBus::get().sends;
    sends.setSize (1, 1);
    Card card (6000, 12);
    engine.audioDeviceAboutToStart (&card);
    CHECK (sends.getNumChannels() >= 12);
    CHECK (sends.getNumSamples() >= 6000);
    const auto* room = sends.getReadPointer (0);
    const int samples = sends.getNumSamples(), channels = sends.getNumChannels();
    block (engine, 12, 6000);
    block (engine, 12, samples * 2 + 77);
    block (engine, channels + 4, 512);
    CHECK (sends.getReadPointer (0) == room);
    CHECK_EQ (sends.getNumSamples(), samples);
    CHECK_EQ (sends.getNumChannels(), channels);
    engine.audioDeviceStopped();
}

TEST ("kept whole (0248): which recording of a name is meant is asked, listened to and chosen")
{
    Place at ("asked");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (File ("/gone/Monday/Take 1.wav")));
    edit::addClip (c.project, t, clipOf (File ("/gone/Tuesday/Take 1.wav"), PPQ * 4));
    const auto tuesdays = c.project.track (t)->clips()[1].audio.file;   // Windows puts its drive in front
    tone (at.in ("One").getChildFile ("Take 1.wav"));
    const auto two = tone (at.in ("Two").getChildFile ("Take 1.wav"), 1.0, 0.09f);
    // The next question, once it's up: a window takes a moment, and so does the first sound listened to.
    const auto next = [] { for (int i = 0; i < 100 && uikf::askedOnScreen() == nullptr; ++i) wait (20); return uikf::askedOnScreen(); };
    window.view().relinkFrom (at.folder);
    auto* asked = next();
    CHECK (asked != nullptr);
    if (asked == nullptr) return;
    asked->answer (2);   // Listen: asked again, the same one still
    asked = next();
    CHECK (asked != nullptr);
    if (asked == nullptr) return;
    CHECK (window.view().library().player().playingPath().contains ("Take 1.wav"));
    asked->answer (1);   // Monday's: the first
    asked = next();
    CHECK (asked != nullptr);
    if (asked != nullptr) asked->answer (0);   // Tuesday's: skipped
    wait (200);
    CHECK (uikf::askedOnScreen() == nullptr);
    CHECK_EQ (c.missingFiles().size(), size_t (1));
    CHECK (String (c.project.track (t)->clips()[0].audio.file).endsWith ("One/Take 1.wav") || KF_WINDOWS);
    CHECK_EQ (c.project.track (t)->clips()[1].audio.file, tuesdays);
}

TEST ("kept whole (0248): archiving with audio missing asks first, and one made without it says so")
{
    Place at ("without");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (at.in ("Lost.wav")));
    window.view().archiveProject();
    wait();
    auto* asked = uikf::askedOnScreen();
    CHECK (asked != nullptr);
    if (asked == nullptr) return;
    CHECK (uikf::heldFilePanel() == nullptr);
    asked->answer (1);   // Archive Without Them
    wait();
    CHECK (uikf::heldFilePanel() != nullptr);
    if (uikf::heldFilePanel() == nullptr) return;
    uikf::answerHeldFilePanel ({ { at.in ("Song.zip") } });
    wait();
    CHECK (at.in ("Song.zip").existsAsFile());
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("Lost.wav"));
}

TEST ("kept whole (0248): several exports at once say which weren't made, whatever the last one said")
{
    Place at ("batch");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav"))));
    CHECK (c.saveAs (at.in ("Song.kalibre")));
    const auto out = at.in ("Out");
    out.getChildFile ("Song.wav").getChildFile ("in the way").createDirectory();   // no file can go there
    Controller::Batch b;
    b.mixMp3 = false;
    b.midi = true;
    b.ringOut = false;
    CHECK (! c.exportBatch (out, b));
    CHECK (out.getChildFile ("Song.mid").existsAsFile());
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("Song.wav"));
}

TEST ("kept whole (0248): stems that add up leave out an earlier export's, and say which it is")
{
    Place at ("adding");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox"), other = edit::addTrack (c.project, TrackKind::Track, "Bass");
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav"))));
    edit::addClip (c.project, other, clipOf (tone (at.in ("Bass.wav"), 1.0, 0.02f)));
    ExportJob j;
    j.name = "Stems";
    j.what = ExportJob::What::AddingStems;
    j.ringOut = false;
    CHECK (c.exportJob (j, at.in ("Out")));
    const auto found = at.in ("Out").findChildFiles (File::findFiles, true, "Vox.wav");
    CHECK_EQ (found.size(), size_t (1));
    if (found.empty()) return;
    const auto good = bytesOf (found[0]);
    c.apply ("Mute", [t] (Project& p) { p.track (t)->clips().clear(); });
    CHECK (c.exportJob (j, at.in ("Out")));
    CHECK (bytesOf (found[0]) == good);
    CHECK (c.message.contains ("Vox.wav is from an earlier export"));
}
