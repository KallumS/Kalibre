// What a review of the whole code found (0220), each first as a test that failed.
#include "AudioFormats.h"
#include "AudioWriting.h"
#include "Check.h"
#include "Controller.h"
#include "Edit.h"
#include "Engine.h"
#include "Files.h"
#include "Folders.h"
#include "Messages.h"
#include "PluginManager.h"
#include "ProjectFile.h"
#include "Streams.h"
#include "Swap.h"
#include "Threads.h"
#include "TrackProcessors.h"
#include "Zip.h"

#include <atomic>
#include <cmath>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

using namespace kal;
using kf::File;
using kf::String;

namespace
{
// A sound card that's only called by hand.
struct Card final : public kf::audio::Device
{
    Card() : kf::audio::Device ("Card", "Test") {}
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return { "L", "R" }; }
    std::vector<double> getAvailableSampleRates() override { return { 48000 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 48000; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

File scratch()
{
    const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("review");
    f.createDirectory();
    return f;
}

// A file that takes so many frames and then no more, as a full disk does.
struct FullDisk final : kf::audio::Writer::Encoder
{
    explicit FullDisk (int frames) : room (frames) {}
    bool writeInts (const int* const*, int) override { return false; }
    bool takesFloats() const override { return true; }
    bool writeFloats (const float* const*, int, int n) override { if (n > room) return false; room -= n; return true; }
    int room;
};
std::unique_ptr<kf::audio::Writer> fullDisk (int frames)
{
    return kf::audio::Writer::fromEncoder (std::make_unique<FullDisk> (frames), 2, 32, 48000, true);
}

// A song with one track armed for sound, on the card, about to record into `folder`.
struct Recording
{
    explicit Recording (const File& folder)
    {
        folder.createDirectory();
        c.project = Project();
        c.file = folder.getChildFile ("Song.kalibre");
        c.file.replaceWithText ("{}");
        track = edit::addTrack (c.project, TrackKind::Track, "Vocal");
        c.project.track (track)->armed = true;
        c.focusTrack = track;
        c.refresh();
        engine.audioDeviceAboutToStart (&card);
        kf::messages::runDispatchLoopUntil (20);
        c.refresh();
        c.cursor = 0;
    }
    void play (double seconds)
    {
        const int n = 512;
        kf::audio::Buffer<float> in (2, n), out (2, n);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) in.setSample (ch, i, 0.25f);
        for (int b = 0; b < (int) std::ceil (seconds * 48000 / n); ++b)
        {
            const float* ins[] { in.getReadPointer (0), in.getReadPointer (1) };
            float* outs[] { out.getWritePointer (0), out.getWritePointer (1) };
            engine.audioDeviceIOCallback (ins, 2, outs, 2, n);
        }
    }
    PluginManager plugins;
    Engine engine { plugins };
    Card card;
    Controller c { engine };
    Id track = 0;
};
} // namespace

TEST ("review (0220): a take there's no room for loses only that, as silence: what follows stays where it was played")
{
    const auto f = scratch().getChildFile ("gap.wav");
    f.deleteFile();
    kf::audio::WriterOptions o;
    o.sampleRate = 48000;
    o.numChannels = 1;
    o.bitsPerSample = 32;
    const int block = 500, blocks = 400;
    long long lost = 0;
    {
        kf::audio::ThreadedWriter w (kf::audio::Writer::wav (f, o), 2000);
        std::vector<float> x ((size_t) block);
        for (int b = 0; b < blocks; ++b)   // far faster than the disk's thread looks: most won't fit
        {
            for (auto& v : x) v = (float) (b + 1);
            const float* chans[] { x.data() };
            w.record (chans, block);
            if (b % 100 == 99) kf::Thread::sleep (20);
        }
        CHECK (w.finish());
        lost = w.lost();
        CHECK (! w.failed());
    }
    CHECK (lost > 0);
    auto r = kf::audio::Reader::open (f);
    CHECK (r != nullptr);
    if (! r) return;
    CHECK_EQ ((int) r->lengthInSamples, block * blocks);
    kf::audio::Buffer<float> got (1, (int) r->lengthInSamples);
    r->read (got.getArrayOfWritePointers(), 1, 0, got.getNumSamples());
    int wrong = 0;
    long long silent = 0;
    for (int i = 0; i < got.getNumSamples(); ++i)
    {
        const float v = got.getSample (0, i);
        if (v == 0.0f) ++silent;
        else if (v != (float) (i / block + 1)) ++wrong;
    }
    CHECK_EQ (wrong, 0);
    CHECK_EQ (silent, lost);
}

TEST ("review (0220): a disk that takes no more of a take is known, not passed over")
{
    kf::audio::ThreadedWriter w (fullDisk (4000), 1 << 14);
    std::vector<float> x (1000, 0.5f);
    const float* chans[] { x.data(), x.data() };
    for (int i = 0; i < 8; ++i) w.record (chans, 1000);
    CHECK (! w.finish());
    CHECK (w.failed());
}

TEST ("review (0220): recording says so when a take's file can't be made, and doesn't go on as if it were recording")
{
    const auto folder = scratch().getChildFile ("no-room");
    folder.deleteRecursively();
    Recording r (folder);
    CHECK (folder.getChildFile ("Audio").replaceWithText ("a file where the recordings' folder would be"));
    r.c.record();
    CHECK (r.c.messageIsWarning);
    CHECK (r.c.message.contains ("Vocal"));
    CHECK (r.c.message.contains ("couldn't be made"));
    CHECK (! r.engine.isRecording());
    CHECK (! r.engine.isPlaying());
    r.c.stop();
    CHECK (r.c.project.track (r.track)->clips().empty());
    folder.deleteRecursively();
}

TEST ("review (0220): a disk that fills while recording is said while there's still time, and again at the end")
{
    const auto folder = scratch().getChildFile ("full");
    folder.deleteRecursively();
    Recording r (folder);
    r.c.record();
    CHECK (r.engine.isRecording());
    auto* s = r.engine.recordSource (r.track);
    CHECK (s != nullptr);
    if (s == nullptr) return;
    s->stopRecording();
    CHECK (s->startRecording (fullDisk (24000), folder.getChildFile ("Vocal.wav")));
    r.play (1.0);
    kf::Thread::sleep (60);   // the writer's own thread meets the full disk
    r.c.message.clear();
    r.c.messageIsWarning = false;
    r.c.watchRecording();
    CHECK (r.c.messageIsWarning);
    CHECK (r.c.message.contains ("Vocal"));
    CHECK (r.c.message.contains ("disk"));
    // Once is enough while it goes on.
    r.c.message.clear();
    r.c.watchRecording();
    CHECK (r.c.message.isEmpty());
    r.c.stop();
    CHECK (r.c.messageIsWarning);
    CHECK (r.c.message.contains ("Vocal"));
    folder.deleteRecursively();
}

TEST ("review (0220): a recording that goes well says nothing of the kind")
{
    const auto folder = scratch().getChildFile ("well");
    folder.deleteRecursively();
    Recording r (folder);
    r.c.record();
    r.play (1.0);
    r.c.watchRecording();
    r.c.stop();
    CHECK (! r.c.messageIsWarning);
    CHECK_EQ (r.c.project.track (r.track)->clips().size(), size_t (1));
    folder.deleteRecursively();
}

TEST ("review (0220): a song with text in it that isn't UTF-8 is still saved, that text mended")
{
    Project p;
    p.name = "Caf\xe9";
    edit::addTrack (p, TrackKind::Track, "Gro\xdf und \xffweit");
    std::string text;
    bool threw = false;
    try { text = file::save (p); } catch (...) { threw = true; }
    CHECK (! threw);
    if (threw) return;
    const auto back = file::load (text);
    CHECK (back.has_value());
    if (! back) return;
    CHECK_EQ (back->tracks.size(), size_t (1));
    if (! back->tracks.empty()) CHECK_EQ (back->tracks.front().name, std::string ("Gro\xef\xbf\xbd und \xef\xbf\xbdweit"));
}

TEST ("review (0220): a DAWproject whose text isn't UTF-8 opens with its accents, and can be saved")
{
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    edit::addTrack (c.project, TrackKind::Track, "Lead");
    c.refresh();
    const auto good = scratch().getChildFile ("good.dawproject"), bad = scratch().getChildFile ("latin.dawproject");
    good.deleteFile();
    bad.deleteFile();
    CHECK (c.exportDawProject (good));
    {
        // The same, its track's name in the old Windows characters.
        kf::ZipFile zip (good);
        auto* e = zip.getEntry ("project.xml");
        CHECK (e != nullptr);
        if (e == nullptr) return;
        std::string xml;
        zip.createStreamForEntry (*e)->readIntoString (xml);
        const auto at = xml.find ("\"Lead\"");
        CHECK (at != std::string::npos);
        if (at == std::string::npos) return;
        xml.replace (at, 6, "\"Caf\xe9\"");
        kf::ZipFile::Builder b;
        b.addEntry (xml, 9, "project.xml", kf::Time::now());
        kf::FileOutputStream out (bad);
        CHECK (b.writeToStream (out, nullptr));
    }
    CHECK (c.importDawProject (bad));
    bool there = false;
    for (auto& t : c.project.tracks) there = there || t.name == "Caf\xc3\xa9";
    CHECK (there);
    CHECK (c.saveAs (scratch().getChildFile ("latin.kalibre")));
}

TEST ("review (0220): an autosave or a backup that can't be written is said")
{
    if (kf::folders::movedTo() == File()) return;   // never the musician's own folders
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = Project();
    c.apply ("Add Track", [] (Project& p) { edit::addTrack (p, TrackKind::Track, "Lead"); });
    CHECK (c.dirty);
    const auto autosaves = kf::folders::support().getChildFile ("Autosave"), backups = scratch().getChildFile ("backups");
    autosaves.deleteRecursively();
    backups.deleteRecursively();
    CHECK (autosaves.replaceWithText ("a file where the folder would be"));
    CHECK (backups.replaceWithText ("a file where the folder would be"));
    c.message.clear();
    c.messageIsWarning = false;
    c.autosave();
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("autosave"));
    c.message.clear();
    c.messageIsWarning = false;
    c.backupsRoot = backups;
    CHECK (! c.backup());
    CHECK (c.messageIsWarning);
    CHECK (c.message.contains ("backup"));
    // And neither says a word once it can.
    autosaves.deleteFile();
    backups.deleteFile();
    c.message.clear();
    c.messageIsWarning = false;
    c.autosave();
    CHECK (c.backup());
    CHECK (! c.messageIsWarning);
    backups.deleteRecursively();
}

TEST ("review (0220): what was handed to the audio thread last is known at once, taken yet or not")
{
    Swap<int> swap;
    std::atomic<bool> on { true };
    std::thread audio ([&] { while (on) swap.take(); });
    int stale = 0;
    for (int i = 0; i < 400000; ++i)
    {
        swap.post (std::make_unique<int> (i));
        for (int k = 0; k < 4; ++k) if (*swap.latest() != i) ++stale;
    }
    on = false;
    audio.join();
    CHECK_EQ (stale, 0);
}
