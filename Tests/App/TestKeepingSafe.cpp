// What an outside review found (0246): work kept safe. An export that fails leaves the one before,
// nothing's exported without its sound, two songs of one name have an autosave each, a Save As that's
// cancelled changes nothing, a long export isn't held in memory, and a crash's autosave is offered.
#include "Check.h"
#include "AudioFiles.h"
#include "BuiltFor.h"
#include "Controller.h"
#include "Edit.h"
#include "Folders.h"
#include "MainView.h"
#include "MainWindow.h"
#include "Mp3Writer.h"
#include "ProjectFile.h"
#include "ProjectTools.h"
#include "QuestionView.h"
#include "Resampler.h"
#include "Uikf.h"

#if KF_MAC
 #include <mach/mach.h>
#endif
#if KF_LINUX
 #include <fstream>
 #include <unistd.h>
#endif

using namespace kal;
using kf::File;
using kf::String;

namespace
{
struct Place
{
    explicit Place (const char* name) : folder (File::getSpecialLocation (File::tempDirectory).getChildFile (String ("KalibreSafe ") + name)) { folder.deleteRecursively(); folder.createDirectory(); }
    ~Place() { folder.deleteRecursively(); }
    File in (const char* name) const { return folder.getChildFile (name); }
    File folder;
};

File tone (const File& f, double seconds = 1.0)
{
    kf::audio::Buffer<float> b (2, (int) (48000 * seconds));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int ch = 0; ch < 2; ++ch) b.setSample (ch, i, 0.3f * std::sin ((float) i * 0.05f));
    f.getParentDirectory().createDirectory();
    auto w = audiofile::floatWav (f, 48000, 2);
    CHECK (w != nullptr && audiofile::writeWhole (*w, b, 0, b.getNumSamples()));
    return f;
}

Clip clipOf (const File& f, Tick start = 0)
{
    Clip c;
    c.kind = Clip::Kind::Audio;
    c.name = f.getFileNameWithoutExtension().toStdString();
    c.start = start;
    c.length = PPQ * 2;
    c.audio.file = f.getFullPathName().toStdString();
    c.audio.sourceLength = 1.0;
    return c;
}

Engine::RenderOptions aSecond (const char* format = "wav")
{
    Engine::RenderOptions o;
    o.end = 1;
    o.tail = 0;
    o.format = format;
    return o;
}

// What the program holds in memory now, in MB; 0 where it isn't asked.
double heldNow()
{
   #if KF_MAC
    task_vm_info_data_t t {};
    mach_msg_type_number_t n = TASK_VM_INFO_COUNT;
    return task_info (mach_task_self(), TASK_VM_INFO, (task_info_t) &t, &n) == KERN_SUCCESS ? (double) t.phys_footprint / 1048576.0 : 0.0;
   #elif KF_LINUX
    std::ifstream f ("/proc/self/statm");
    double all = 0, resident = 0;
    f >> all >> resident;
    return resident * (double) sysconf (_SC_PAGESIZE) / 1048576.0;
   #else
    return 0;
   #endif
}

void wait (int ms = 40) { kf::messages::runDispatchLoopUntil (ms); }
}

TEST ("kept safe (0246): an export that's stopped or can't be made leaves the one before as it was, and nothing half made beside it")
{
    Place at ("exports");
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    const Id t = edit::addTrack (p, TrackKind::Track, "Vox");
    edit::addClip (p, t, clipOf (tone (at.in ("Vocal.wav"))));
    for (const char* format : { "wav", "aiff", "flac", "mp3" })
    {
        const auto out = at.in ("Out").getChildFile (String ("Mix.") + format);
        out.getParentDirectory().createDirectory();
        out.replaceWithText ("the mix from before");
        String error;
        CHECK (! engine.render (p, at.folder, out, aSecond (format), [] (float) { return false; }, error));   // stopped
        CHECK_EQ (out.loadFileAsString(), String ("the mix from before"));
        CHECK_EQ (out.getParentDirectory().findChildFiles (File::findFiles, false).size(), size_t (1));
        CHECK (engine.render (p, at.folder, out, aSecond (format), {}, error));   // and made, takes its place
        CHECK (out.getSize() > 1000);
        CHECK (kf::audio::Reader::openAny (out) != nullptr);
        CHECK_EQ (out.getParentDirectory().findChildFiles (File::findFiles, false).size(), size_t (1));
        out.getParentDirectory().deleteRecursively();
    }
}

TEST ("kept safe (0246): a song isn't exported without its sound: what's missing is named and the export before stays; a muted clip or track, or one outside the range, isn't missed")
{
    Place at ("missing");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox"), other = edit::addTrack (c.project, TrackKind::Track, "Gone");
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav"))));
    const Id gone = edit::addClip (c.project, other, clipOf (at.in ("Lost Take.wav")));
    const auto out = at.in ("Mix.wav");
    out.replaceWithText ("the mix from before");
    const auto before = kf::time::msCounter();
    CHECK (! c.exportAudio (out, aSecond(), false));
    CHECK (kf::time::msCounter() - before < 10000);   // known at once, not after half a minute
    CHECK_EQ (out.loadFileAsString(), String ("the mix from before"));
    CHECK (c.message.contains ("Lost Take.wav"));
    CHECK (c.messageIsWarning);
    // Damaged: there, but it can't be read.
    at.in ("Lost Take.wav").replaceWithText ("not a sound");
    CHECK (! c.exportAudio (out, aSecond(), false));
    CHECK (c.message.contains ("Lost Take.wav"));
    if (auto* x = c.project.clip (gone)) x->muted = true;
    CHECK (c.exportAudio (out, aSecond(), false));
    if (auto* x = c.project.clip (gone)) x->muted = false;
    if (auto* x = c.project.track (other)) x->mute = true;
    CHECK (c.exportAudio (out, aSecond(), false));
    if (auto* x = c.project.track (other)) x->mute = false;
    if (auto* x = c.project.clip (gone)) x->start = PPQ * 4 * 100;   // far past the end
    CHECK (c.exportAudio (out, aSecond(), false));
    // And found again: exported, though it couldn't be read before.
    if (auto* x = c.project.clip (gone)) x->start = 0;
    tone (at.in ("Lost Take.wav"));
    CHECK (c.exportAudio (out, aSecond(), false));
}

TEST ("kept safe (0246): two songs of one name in different folders, and two never saved, have an autosave each")
{
    Place at ("autosaves");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto one = at.in ("One").getChildFile ("Song.kalibre"), two = at.in ("Two").getChildFile ("Song.kalibre");
    one.getParentDirectory().createDirectory();
    two.getParentDirectory().createDirectory();
    CHECK (c.saveAs (one));
    const auto first = c.autosaveFile();
    CHECK (first.getFileName().startsWith ("Song"));
    CHECK (c.saveAs (two));
    CHECK (c.autosaveFile() != first);
    CHECK (c.open (one));
    CHECK (c.autosaveFile() == first);   // the same each time it's opened
    c.newProject();
    const auto untitled = c.autosaveFile();
    CHECK (c.autosaveFile() == untitled);
    c.newProject();
    CHECK (c.autosaveFile() != untitled);
}

TEST ("kept safe (0246): Save As cancelled, or that can't be written, leaves the song where it was")
{
    Place at ("save as");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    const auto song = at.in ("Song.kalibre");
    CHECK (c.saveAs (song));
    CHECK (window.view().keyPressed (kf::ui::Key ('s', kf::ui::Modifiers::command | kf::ui::Modifiers::shift, 0)));
    CHECK (uikf::heldFilePanel() != nullptr);
    CHECK (c.file == song);   // while it's asked, too: what plays is found beside it
    uikf::answerHeldFilePanel ({});
    CHECK (c.file == song);
    // A place that isn't a folder: nothing can be written in it.
    at.in ("Not a folder").replaceWithText ("x");
    CHECK (! c.saveAs (at.in ("Not a folder").getChildFile ("New Name.kalibre")));
    CHECK (c.file == song);
    CHECK_EQ (c.project.name, std::string ("Song"));
    CHECK (c.save());
}

TEST ("kept safe (0246): a song with its files collected still finds them once it's saved somewhere else, and after Undo")
{
    Place at ("elsewhere");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const auto song = at.in ("Here").getChildFile ("Song.kalibre");
    song.getParentDirectory().createDirectory();
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    edit::addClip (c.project, t, clipOf (tone (at.in ("Vocal.wav"))));
    CHECK (c.saveAs (song));
    CHECK (c.collectAndSave());
    CHECK_EQ (c.project.track (t)->clips()[0].audio.file, std::string ("Audio/Vocal.wav"));
    c.apply ("Rename", [t] (Project& p) { p.track (t)->name = "Lead"; });
    at.in ("There").createDirectory();
    CHECK (c.saveAs (at.in ("There").getChildFile ("Song.kalibre")));
    CHECK (c.missingFiles().empty());
    c.undo();
    CHECK (c.missingFiles().empty());
    CHECK (c.open (at.in ("There").getChildFile ("Song.kalibre")));
    CHECK (c.missingFiles().empty());
}

TEST ("kept safe (0246): a long export isn't held in memory, whatever it's written as")
{
    if (heldNow() <= 0) return;   // not asked on this system
    Place at ("long");
    PluginManager plugins;
    Engine engine (plugins);
    Project p;
    edit::addTrack (p, TrackKind::Track, "Empty");
    auto o = aSecond();
    o.end = 600;   // ten minutes, 220 MB at 32 bits
    o.loudnessTarget = -14;   // and it's gone through for its loudness
    const double before = heldNow();
    double most = before;
    int calls = 0;
    String error;
    CHECK (engine.render (p, at.folder, at.in ("Long.wav"), o, [&] (float) { if (++calls % 500 == 0) most = std::max (most, heldNow()); return true; }, error));
    most = std::max (most, heldNow());
    std::printf ("    ten minutes: %.0f MB more held\n", most - before);
    CHECK (most - before < 80);
}

TEST ("kept safe (0246): after a crash, the newest autosave that wasn't saved since is offered, and opens as its own song")
{
    Place at ("crash");
    CHECK (kf::folders::movedTo() != File());   // the tests' own folders, never the musician's
    const auto song = at.in ("Song.kalibre");
    wait();
    const auto began = kf::Time (kf::time::nowMs());   // what other tests autosaved is from before
    wait();
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    MainWindow window (c, false);
    CHECK (! Controller::unsavedSince (began));
    CHECK (c.saveAs (song));
    c.apply ("Rename", [] (Project& p) { p.tracks.front().name = "Not Saved"; });
    c.autosave();
    song.setLastModificationTime (kf::time::nowMs() - 60000);   // saved a minute before the autosave
    auto left = Controller::unsavedSince (began);
    CHECK (left.has_value());
    if (! left) return;
    CHECK (left->song == song);
    CHECK_EQ (left->name, String ("Song"));
    CHECK (! Controller::unsavedSince (kf::Time (kf::time::nowMs() + 60000)));   // written before that run: not its doing
    // Offered, and turned down: nothing's lost, nothing's opened.
    c.newProject();
    window.view().offerAutosave (*left);
    wait();
    CHECK (uikf::askedOnScreen() != nullptr);
    if (auto* asked = uikf::askedOnScreen()) asked->answer (0);
    wait();
    CHECK (c.file == File());
    CHECK (left->copy.existsAsFile());
    // Offered again and taken: the song, as it was, to be saved where it is.
    window.view().offerAutosave (*left);
    wait();
    if (auto* asked = uikf::askedOnScreen()) asked->answer (1);
    wait();
    CHECK (c.file == song);
    CHECK (c.dirty);
    CHECK_EQ (c.project.tracks.front().name, std::string ("Not Saved"));
    CHECK (c.save());
    CHECK (! Controller::unsavedSince (began));   // saved since
    left->copy.deleteFile();
    left->copy.withFileExtension ("song").deleteFile();
    // One never saved: opened as it was, never saved still, and its autosave gone once it's saved.
    c.newProject();
    c.apply ("Rename", [] (Project& p) { p.tracks.front().name = "An Idea"; });
    c.autosave();
    left = Controller::unsavedSince (began);
    CHECK (left.has_value());
    if (! left) return;
    CHECK (left->song == File());
    CHECK_EQ (left->name, String ("Untitled"));
    c.newProject();
    CHECK (c.openAutosave (*left));
    CHECK (c.file == File());
    CHECK_EQ (c.project.tracks.front().name, std::string ("An Idea"));
    CHECK (c.autosaveFile() == left->copy);
    CHECK (c.saveAs (at.in ("Idea.kalibre")));
    CHECK (! left->copy.existsAsFile());
}

TEST ("kept safe (0246): a frozen track plays, and is exported, once the song's files are collected")
{
    Place at ("frozen");
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    const Id t = edit::addTrack (c.project, TrackKind::Track, "Vox");
    if (auto* x = c.project.track (t)) { x->frozen = true; x->frozenFile = tone (at.in ("Vox frozen.wav")).getFullPathName().toStdString(); }
    at.in ("Song").createDirectory();
    CHECK (c.saveAs (at.in ("Song").getChildFile ("Song.kalibre")));
    CHECK (c.collectAndSave());
    CHECK_EQ (c.project.track (t)->frozenFile, std::string ("Audio/Vox frozen.wav"));
    CHECK (c.exportAudio (at.in ("Mix.wav"), aSecond(), false));
    CHECK (engine.lastExportPeak > 0.2f);
}

TEST ("kept safe (0246): a sound is brought to another rate a part at a time to the bit, and an MP3 made of it is the same")
{
    Place at ("parts");
    kf::Random dice (5);
    for (const auto& [from, to] : { std::pair { 96000.0, 48000.0 }, std::pair { 88200.0, 48000.0 }, std::pair { 44100.0, 48000.0 }, std::pair { 48000.0, 48000.0 }, std::pair { 48000.5, 44100.0 } })
    {
        std::vector<float> in (100001);
        for (auto& x : in) x = dice.nextFloat() * 2.0f - 1.0f;
        const kf::dsp::Resampler convert (from, to);
        const auto count = convert.outputFor ((std::int64_t) in.size());
        std::vector<float> whole ((size_t) count), parts ((size_t) count);
        convert.process (in.data(), (std::int64_t) in.size(), whole.data(), count);
        for (std::int64_t i = 0; i < count; i += 7777)
        {
            const auto n = std::min<std::int64_t> (7777, count - i);
            const auto needs = convert.inputFor (i, n);
            const auto b = std::min (needs.second, (std::int64_t) in.size()), a = std::min (needs.first, b);
            convert.processPart (in.data() + a, a, b - a, parts.data() + i, i, n);
        }
        CHECK (whole == parts);
    }
    for (const double rate : { 48000.0, 96000.0 })
    {
        kf::audio::Buffer<float> b (2, 200001);
        for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (ch, i, dice.nextFloat() - 0.5f);
        // As it was made before: the whole of it at the new rate first.
        kf::audio::Buffer<float> ready = b;
        if (rate != 48000.0)
        {
            const kf::dsp::Resampler convert (rate, 48000.0);
            ready.setSize (2, (int) convert.outputFor (b.getNumSamples()));
            for (int ch = 0; ch < 2; ++ch) convert.process (b.getReadPointer (ch), b.getNumSamples(), ready.getWritePointer (ch), ready.getNumSamples());
        }
        String error;
        CHECK (writeMp3 (at.in ("a.mp3"), ready, 48000, {}, 320, error));
        CHECK (writeMp3 (at.in ("b.mp3"), b, rate, {}, 320, error));
        std::string one, two;
        CHECK (at.in ("a.mp3").loadFileAsData (one) && at.in ("b.mp3").loadFileAsData (two));
        CHECK (one == two);
    }
}
