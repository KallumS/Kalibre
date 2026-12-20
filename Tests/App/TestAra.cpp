// ARA (decision 0028), and ARA apart (0192, layer 7): Kalibre ARA Test Plugin,
// built with the tests, on a track with a recording and a tempo change. It
// reads the recording and the tempo from Kalibre, plays its regions itself,
// and keeps an edit in the song. In Kalibre's process (JUCE's ARA hosting)
// it's the reference; apart, through Kalibre's own ARA calls between
// processes, it must cancel against it to exact silence and keep the same edit.
// Piece 8, step d (0199 layer 7): the device driven on Kalibre's own types; what JUCE's
// hosting and JUCE's made plug-in played and kept is kept in Tests/App/References/ara/
// (a file per system), asked again while JUCE is here.
#include "Check.h"
#include "Clock.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "References.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Controller.h"
#include "Engine.h"
#include "AraHost.h"
#include "Edit.h"
#include "PluginApart.h"
#include "PluginManager.h"
#include "Vst3Host.h"
#include "Plugin.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "Files.h"
#include "Maths.h"
#if KALIBRE_TESTS_ASK_JUCE
 #include "JuceAra.h"
 #include "OwnProcessor.h"
 #include <juce_audio_processors/juce_audio_processors.h>
#endif

#include <cmath>
#include <cstring>
#include <string>
#if ! KF_WINDOWS
 #include <signal.h>
#endif

using namespace kal;
using kf::String;

#if defined (KALIBRE_ARA_TEST_VST3)

namespace
{
constexpr double rate = 48000;
constexpr int block = 512;
namespace refs = kal::testing::references;

kf::File folder()
{
    auto f = kf::File::getSpecialLocation (kf::File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Ara");
    f.createDirectory();
    return f;
}

// A second and a half of stereo: a different tone on each side, and a little noise, seeded.
kf::File recording()
{
    const auto file = folder().getChildFile ("recording.wav");
    if (file.existsAsFile()) return file;
    const int n = (int) (1.5 * rate);
    kf::audio::Buffer<float> b (2, n);
    kf::Random noise (7);   // JUCE's, number for number
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        b.setSample (0, i, (float) (0.4 * std::sin (2 * kf::pi<double> * 220 * t)) + 0.05f * (noise.nextFloat() - 0.5f));
        b.setSample (1, i, (float) (0.3 * std::sin (2 * kf::pi<double> * 331 * t)) + 0.05f * (noise.nextFloat() - 0.5f));
    }
    kf::audio::WriterOptions o;
    o.sampleRate = rate;
    o.numChannels = 2;
    o.bitsPerSample = 32;
    auto writer = kf::audio::Writer::wav (file, o);   // JUCE's WAV, byte for byte
    if (writer != nullptr) writer->write (b.getArrayOfReadPointers(), 2, n);
    return file;
}

// Kalibre's own test plug-in (on ARA's own library, 0199 layer 7), or JUCE's made one when asked.
PluginRef araTestPlugin (const char* path = KALIBRE_ARA_TEST_VST3)
{
    PluginRef r;
    const auto found = vst3::describe (String (path));   // as JUCE's scan describes it
    if (found.empty()) return r;
    auto& d = found[0];
    r.format = "VST3";
    r.identifier = d.fileOrIdentifier.toStdString();
    r.name = d.name.toStdString();
    r.manufacturer = d.manufacturerName.toStdString();
    r.uid = d.uniqueId;
    r.description = d.createXml()->toString().toStdString();
    return r;
}

// The recording twice on one track (the second half of it, then all of it), a tempo change between.
Project araSong()
{
    Project p;
    p.tempo.setTempoAt (0, 120);
    p.tempo.setTempoAt (PPQ * 4, 90);
    const Id t = edit::addTrack (p, TrackKind::Track, "Vocal");
    auto clip = [&] (Tick start, double sourceStart, double seconds)
    {
        Clip c;
        c.kind = Clip::Kind::Audio;
        c.name = "Take";
        c.start = start;
        c.length = (Tick) std::llround (seconds * 2 * PPQ);   // at 120 a beat is half a second
        c.audio.file = recording().getFullPathName().toStdString();
        c.audio.sourceStart = sourceStart;
        edit::addClip (p, t, c);
    };
    clip (PPQ, 0.5, 1.0);
    clip (PPQ * 4, 0.0, 1.5);
    return p;
}

struct Head final : kf::audio::PlayHead
{
    std::int64_t at = 0;
    std::optional<kf::audio::Position> getPosition() const override
    {
        kf::audio::Position i;
        i.playing = true;
        i.samples = at;
        i.seconds = (double) at / rate;
        return i;
    }
};

#if KALIBRE_TESTS_ASK_JUCE
struct JuceHead final : juce::AudioPlayHead
{
    const Head& own;
    explicit JuceHead (const Head& h) : own (h) {}
    juce::Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (true);
        i.setTimeInSamples (own.at);
        i.setTimeInSeconds ((double) own.at / rate);
        return i;
    }
};
#endif

bool waitUntil (const std::function<bool()>& done, int ms = 10000)
{
    for (int waited = 0; waited < ms; waited += 10)
    {
        if (done()) return true;
        kf::messages::runDispatchLoopUntil (10);
    }
    return done();
}

struct Played
{
    kf::audio::Buffer<float> sound;
    std::string archive;
    int heard = 0;
    bool apart = false;
};

// A block played through whichever made it: Kalibre's device on Kalibre's types, JUCE's
// hosting's plug-in on JUCE's (while JUCE is here), the same samples out either way.
struct Driven
{
    testing::Made& p;
    Head& head;
   #if KALIBRE_TESTS_ASK_JUCE
    JuceHead juceHead { head };
    juce::AudioBuffer<float> juceBuffer { 2, block };
    juce::MidiBuffer juceMidi;
   #endif
    kf::audio::Buffer<float> buffer { 2, block };
    kf::midi::Buffer midi;
    void start()
    {
        if (p.get() != nullptr) p->setPlayHead (&head);
       #if KALIBRE_TESTS_ASK_JUCE
        else p.juce()->setPlayHead (&juceHead);
       #endif
    }
    void prepare()
    {
        if (p.get() != nullptr) p->prepareToPlay (rate, block);
       #if KALIBRE_TESTS_ASK_JUCE
        else p.juce()->prepareToPlay (rate, block);
       #endif
    }
    void release()
    {
        if (p.get() != nullptr) p->releaseResources();
       #if KALIBRE_TESTS_ASK_JUCE
        else p.juce()->releaseResources();
       #endif
    }
    // The first knob (Edit) moved, its name checked.
    void edit (float v)
    {
        if (p.get() != nullptr)
        {
            auto* knob = p->getParameters()[0];
            CHECK (knob->getName (16) == "Edit");
            knob->setValueNotifyingHost (v);
        }
       #if KALIBRE_TESTS_ASK_JUCE
        else
        {
            auto* knob = p.juce()->getParameters()[0];
            CHECK (knob->getName (16) == "Edit");
            knob->setValueNotifyingHost (v);
        }
       #endif
    }
    // A block played; its sound left in `buffer`.
    void play()
    {
        buffer.clear();
        if (p.get() != nullptr) { p->processBlock (buffer, midi); return; }
       #if KALIBRE_TESTS_ASK_JUCE
        juceBuffer.clear();
        p.juce()->processBlock (juceBuffer, juceMidi);
        for (int c = 0; c < 2; ++c) std::memcpy (buffer.getWritePointer (c), juceBuffer.getReadPointer (c), sizeof (float) * (size_t) block);
       #endif
    }
};

// The test plug-in made (apart or not), given the song (and `archive`, its edit
// kept), its Edit turned to `edit` if asked, then played for six seconds.
Played play (bool apart, const std::string& archive = {}, float edit = -1.0f, const char* path = KALIBRE_ARA_TEST_VST3)
{
    Played result;
    const auto ref = araTestPlugin (path);
    CHECK (! ref.identifier.empty());
    if (ref.identifier.empty()) return result;
    const auto before = PluginApart::rule();
    PluginApart::rule() = [apart] (const PluginRef&) { return apart; };
    PluginManager pm;
    String error;
    testing::Made p = testing::create (pm, ref, rate, block, error);
    PluginApart::rule() = before;
    CHECK (p != nullptr);
    if (p == nullptr) { std::printf ("    couldn't make it: %s\n", error.toRawUTF8()); return result; }
    result.apart = kfOf<PluginApart> (p.get()) != nullptr;
    Head head;
    Driven d { p, head };
    d.start();
    // Joined to its document before it's made ready to play, as ARA asks.
    // From the device when Kalibre made it (0199 layer 7, piece 5c, step 5), from JUCE's plug-in when JUCE's hosting did.
    std::unique_ptr<AraSession> session;
    if (p.get() != nullptr) session = startAra (*p, archive, {});
   #if KALIBRE_TESTS_ASK_JUCE
    else session = testing::startJuceAra (*p.juce(), archive, {});
   #endif
    CHECK (session != nullptr);
    if (session == nullptr) return result;
    CHECK (waitUntil ([&] { return session->ready(); }));
    d.prepare();
    const auto s = araSong();
    session->update (s, s.tracks.back(), folder(), [&] (std::function<void()> change)
    {
        d.release();
        change();
        d.prepare();
    });
    // Its analysis of the one recording done, and Kalibre told (when it asks for news): twice.
    CHECK (waitUntil ([&] { return session->heard() >= 2; }));
    if (edit >= 0.0f)
    {
        const int was = session->heard();
        d.edit (edit);
        d.play();
        CHECK (waitUntil ([&] { return session->heard() > was; }));
    }
    const int blocks = (int) (6 * rate / block);
    result.sound.setSize (2, blocks * block);
    result.sound.clear();
    for (int b = 0; b < blocks; ++b)
    {
        head.at = (std::int64_t) b * block;
        d.play();
        for (int c = 0; c < 2; ++c) result.sound.copyFrom (c, b * block, d.buffer, c, 0, block);
    }
    result.archive = session->archive();
    result.heard = session->heard();
    d.release();   // stopped before its regions are taken away, as ARA asks
    session.reset();
    return result;
}

double leftAfterCancelling (const kf::audio::Buffer<float>& a, const kf::audio::Buffer<float>& b)
{
    if (a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels()) return 1.0;
    double most = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            most = std::max (most, std::abs ((double) a.getSample (c, i) - (double) b.getSample (c, i)));
    return most;
}

float loudestIn (const kf::audio::Buffer<float>& b, double from, double to)
{
    float most = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        most = std::max (most, b.getMagnitude (c, (int) (from * rate), (int) ((to - from) * rate)));
    return most;
}

// A sound as a line: its length and a fingerprint of its samples' bytes (FNV-1a), so the
// very same samples (cancelling to exact silence) are the very same line.
std::string fingerprint (const kf::audio::Buffer<float>& b)
{
    std::uint64_t h = 1469598103934665603ull;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            float f = b.getSample (c, i);
            if (f == 0.0f) f = 0.0f;   // silence is silence, whichever sign
            std::uint32_t bits = 0;
            std::memcpy (&bits, &f, sizeof bits);
            for (int k = 0; k < 4; ++k) { h ^= (bits >> (8 * k)) & 0xff; h *= 1099511628211ull; }
        }
    char text[80];
    std::snprintf (text, sizeof (text), "sound %d x %d %016llx", b.getNumChannels(), b.getNumSamples(), (unsigned long long) h);
    return text;
}

// What JUCE's side played and kept, as lines (kept, or JUCE's own while it's here): the sound's
// fingerprint and the edit it kept, in base 64.
struct JuceAnswer
{
    std::string sound, archive;
};
JuceAnswer juceAnswer (const kf::String& name, const Played* live)
{
    std::vector<std::string> lines;
    if (live != nullptr)
    {
        lines.push_back (fingerprint (live->sound));
        lines.push_back ("archive " + kf::base64::toBase64 (live->archive.data(), live->archive.size()).toStdString());
    }
    const auto kept = refs::juceWordsOnThisSystem (name, lines);
    JuceAnswer a;
    if (kept.size() == 2 && kept[1].rfind ("archive ", 0) == 0)
    {
        a.sound = kept[0];
        kf::base64::fromBase64 (String (kept[1].substr (8).c_str()), a.archive);
    }
    else CHECK (false);
    return a;
}
} // namespace

TEST ("ARA: the test plug-in plays its regions from Kalibre's recording and tempo, and its edit is kept in the song")
{
    const auto edited = play (false, {}, 0.8f);
    std::printf ("  in Kalibre: heard %d times, archive %d characters, loudest %.3f\n", edited.heard, (int) edited.archive.size(),
                 edited.sound.getMagnitude (0, edited.sound.getNumSamples()));
    CHECK (! edited.apart);
    CHECK (loudestIn (edited.sound, 0.0, 0.49) == 0.0f);      // nothing before the first clip (beat 2, at 0.5 s)
    CHECK (loudestIn (edited.sound, 0.5, 1.5) > 0.3f);        // the first clip, its recording at 0.8
    CHECK (loudestIn (edited.sound, 1.51, 1.99) == 0.0f);     // between the clips
    CHECK (loudestIn (edited.sound, 2.0, 3.5) > 0.3f);        // the second
    CHECK (! edited.archive.empty());
    // Opened again from what the song kept: the same edit, the same sound.
    const auto reopened = play (false, edited.archive);
    CHECK_EQ (leftAfterCancelling (edited.sound, reopened.sound), 0.0);
    // Without it, the plug-in's own gain (0.5): not the same.
    const auto fresh = play (false);
    CHECK (leftAfterCancelling (edited.sound, fresh.sound) > 0.01);
}

TEST ("ARA apart: in its helper, the test plug-in cancels against it in Kalibre, keeps the same edit, and Kalibre hears the same news")
{
    const auto together = play (false, {}, 0.8f);
    const auto apart = play (true, {}, 0.8f);
    std::printf ("  apart: heard %d times (in Kalibre %d), archive %d characters (in Kalibre %d)\n", apart.heard, together.heard,
                 (int) apart.archive.size(), (int) together.archive.size());
    CHECK (apart.apart);
    CHECK (loudestIn (together.sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
    CHECK_EQ (leftAfterCancelling (together.sound, apart.sound), 0.0);
    CHECK (apart.archive == together.archive);             // its edit kept the same, byte for byte
    // News reached Kalibre both ways. How many times the plug-in said so is its own timing
    // (progress while it analyses, its timer's ticks), not the same count each run.
    CHECK (apart.heard >= 2);
    CHECK (together.heard >= 2);
    // What either kept opens in the other.
    const auto reopenedApart = play (true, together.archive);
    CHECK_EQ (leftAfterCancelling (together.sound, reopenedApart.sound), 0.0);
    const auto reopenedTogether = play (false, apart.archive);
    CHECK_EQ (leftAfterCancelling (together.sound, reopenedTogether.sound), 0.0);
}

TEST ("ARA (0199, layer 4): through Kalibre's own VST3 hosting, in Kalibre and apart, the test plug-in cancels against JUCE's hosting, keeps the same edit, and either's edit opens in the other")
{
    // The test plug-in applies a move of its Edit knob to the documents open at the
    // time (each copy's document reads moves for the whole program), never a knob left
    // untouched, so a reopened play keeps the edit it was given.
    std::unique_ptr<Played> byJuceLive, juceReopenedLive;
   #if KALIBRE_TESTS_ASK_JUCE
    vst3::choose (false);
    byJuceLive = std::make_unique<Played> (play (false, {}, 0.8f));
    CHECK (loudestIn (byJuceLive->sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
    std::printf ("  JUCE's hosting: heard %d times\n", byJuceLive->heard);
   #endif
    const auto byJuce = juceAnswer ("ara/juce-hosting", byJuceLive.get());
    vst3::choose (true);
    const auto ownReopened = play (false, byJuce.archive);
    const auto own = play (false, {}, 0.8f);
    const auto ownApart = play (true, {}, 0.8f);
   #if KALIBRE_TESTS_ASK_JUCE
    vst3::choose (false);
    const auto juceReopened = play (false, own.archive);
    CHECK_EQ (fingerprint (juceReopened.sound), byJuce.sound);
   #endif
    vst3::choose ({});   // back to the default
    std::printf ("  Kalibre's hosting: heard %d times, archive %d characters (JUCE's %d); apart heard %d\n", own.heard,
                 (int) own.archive.size(), (int) byJuce.archive.size(), ownApart.heard);
    CHECK (loudestIn (own.sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
    CHECK_EQ (fingerprint (own.sound), byJuce.sound);
    CHECK_EQ (fingerprint (ownApart.sound), byJuce.sound);
    CHECK (ownApart.apart);
    CHECK (own.archive == byJuce.archive);
    CHECK (ownApart.archive == byJuce.archive);
    CHECK (own.heard >= 2 && ownApart.heard >= 2);
    CHECK_EQ (fingerprint (ownReopened.sound), byJuce.sound);
}

TEST ("ARA (0199, layer 7): Kalibre's own ARA test plug-in plays as JUCE's made one does, in Kalibre and apart: the same sound to the sample, the same edit kept, and either's edit opens in the other")
{
    // JUCE's made plug-in is built only while JUCE is here: what it played and kept, kept.
    std::unique_ptr<Played> juceLive, juceFreshLive;
   #if defined (KALIBRE_JUCE_MADE_ARA_TEST_VST3)
    juceLive = std::make_unique<Played> (play (false, {}, 0.8f, KALIBRE_JUCE_MADE_ARA_TEST_VST3));
    juceFreshLive = std::make_unique<Played> (play (false, {}, -1.0f, KALIBRE_JUCE_MADE_ARA_TEST_VST3));
    CHECK (loudestIn (juceLive->sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
   #endif
    const auto juce = juceAnswer ("ara/juce-made", juceLive.get());
    const auto juceFresh = juceAnswer ("ara/juce-made-fresh", juceFreshLive.get());
    const auto own = play (false, {}, 0.8f);
    const auto ownApart = play (true, {}, 0.8f);
    const auto ownFromJuce = play (false, juce.archive);
   #if defined (KALIBRE_JUCE_MADE_ARA_TEST_VST3)
    const auto juceFromOwn = play (false, own.archive, -1.0f, KALIBRE_JUCE_MADE_ARA_TEST_VST3);
    CHECK_EQ (fingerprint (juceFromOwn.sound), juce.sound);
   #endif
    const auto ownFresh = play (false);
    std::printf ("  own: heard %d times, archive %d characters (JUCE's %d); apart heard %d\n", own.heard,
                 (int) own.archive.size(), (int) juce.archive.size(), ownApart.heard);
    CHECK (loudestIn (own.sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
    CHECK_EQ (fingerprint (own.sound), juce.sound);
    CHECK_EQ (fingerprint (ownApart.sound), juce.sound);
    CHECK (ownApart.apart);
    CHECK (own.archive == juce.archive);
    CHECK (ownApart.archive == juce.archive);
    CHECK (own.heard >= 2 && ownApart.heard >= 2);
    CHECK_EQ (fingerprint (ownFromJuce.sound), juce.sound);
    CHECK_EQ (fingerprint (ownFresh.sound), juceFresh.sound);   // its own gain, untouched
    CHECK (leftAfterCancelling (own.sound, ownFresh.sound) > 0.01);
}

TEST ("ARA apart: its helper gone, Kalibre doesn't wait, and the edit it last gave is kept")
{
    const auto ref = araTestPlugin();
    if (ref.identifier.empty()) { CHECK (false); return; }
    const auto before = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return true; };
    PluginManager pm;
    String error;
    testing::Made p = testing::create (pm, ref, rate, block, error);
    PluginApart::rule() = before;
    auto* stand = kfOf<PluginApart> (p.get());
    CHECK (stand != nullptr);
    if (stand == nullptr) return;
    Head head;
    p->setPlayHead (&head);
    auto session = startAra (*p, {}, {});   // apart: Kalibre made it
    CHECK (session != nullptr);
    if (session == nullptr) return;
    CHECK (waitUntil ([&] { return session->ready(); }));
    p->prepareToPlay (rate, block);
    const auto s = araSong();
    const auto stopped = [&] (std::function<void()> change) { p->releaseResources(); change(); p->prepareToPlay (rate, block); };
    session->update (s, s.tracks.back(), folder(), stopped);
    CHECK (waitUntil ([&] { return session->heard() >= 2; }));
    p->getParameters()[0]->setValueNotifyingHost (0.8f);
    kf::audio::Buffer<float> buffer (2, block);
    kf::midi::Buffer midi;
    p->processBlock (buffer, midi);
    const auto edited = session->archive();
    CHECK (! edited.empty());

    stand->helperProcess().stop();   // as if it crashed
    const auto t0 = kf::time::msCounterHiRes();
    CHECK (waitUntil ([&] { return ! session->ready(); }, 2000));
    const auto kept = session->archive();
    session->update (s, s.tracks.back(), folder(), stopped);   // nothing to do, and no wait
    p->processBlock (buffer, midi);
    const auto took = kf::time::msCounterHiRes() - t0;
    std::printf ("  gone: noticed and answered in %.0f ms; archive kept: %s\n", took, kept == edited ? "the same" : "not the same");
    CHECK (stand->hasGone());
    CHECK (kept == edited);
    CHECK (took < 2500.0);
    CHECK (buffer.getMagnitude (0, block) == 0.0f);   // silence, at once
    session.reset();                                  // ends without asking its helper
}

TEST ("ARA apart: Load Again after its helper crashed brings back the edit it last gave, not the song's older one")
{
    const auto ref = araTestPlugin();
    if (ref.identifier.empty()) { CHECK (false); return; }
    const auto before = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return true; };
    PluginManager plugins;
    Engine engine (plugins);
    Controller c (engine);
    c.project = araSong();
    const Id t = c.project.tracks.back().id;
    const Id dev = edit::addDevice (c.project, t, ref, DeviceRole::AudioFx);
    c.refresh();
    auto settle = [] (int ms) { kf::messages::runDispatchLoopUntil (ms); };
    auto* stand = kfOf<PluginApart> (engine.deviceInstance (dev));
    CHECK (stand != nullptr);
    if (stand == nullptr) { PluginApart::rule() = before; return; }
    for (int i = 0; i < 100 && engine.araStateOf (dev).empty(); ++i) { settle (50); c.refresh(); }
    const auto first = engine.araStateOf (dev);
    CHECK (! first.empty());
    // An edit, then the helper crashes before the song is saved.
    stand->getParameters()[0]->setValueNotifyingHost (0.8f);
    kf::audio::Buffer<float> buffer (2, block);
    kf::midi::Buffer midi;
    engine.deviceInstance (dev)->processBlock (buffer, midi);   // through its holder, as Kalibre plays it
    settle (300);
    const auto edited = engine.araStateOf (dev);
    CHECK (! edited.empty());
    CHECK (edited != first);
    stand->helperProcess().stop();
    engine.deviceInstance (dev)->processBlock (buffer, midi);   // noticed
    for (int i = 0; i < 100 && c.messageAction != "Load Again"; ++i) settle (20);
    CHECK_EQ (c.messageAction, String ("Load Again"));
    c.loadPluginsAgain();
    const auto* d = c.project.device (dev);
    CHECK (d != nullptr);
    if (d != nullptr) CHECK (d->araState.str() == edited);   // what the new helper's session starts from
    auto* again = kfOf<PluginApart> (engine.deviceInstance (dev));
    CHECK (again != nullptr && again != stand && ! again->hasGone());
    PluginApart::rule() = before;
}

#if ! KF_WINDOWS
TEST ("ARA apart: its helper hung (not gone), Kalibre isn't held, and once it answers again each reply is its own call's")
{
    const auto ref = araTestPlugin();
    if (ref.identifier.empty()) { CHECK (false); return; }
    const auto before = PluginApart::rule();
    PluginApart::rule() = [] (const PluginRef&) { return true; };
    PluginManager pm;
    String error;
    testing::Made p = testing::create (pm, ref, rate, block, error);
    PluginApart::rule() = before;
    auto* stand = kfOf<PluginApart> (p.get());
    CHECK (stand != nullptr);
    if (stand == nullptr) return;
    auto session = startAra (*p, {}, {});   // apart: Kalibre made it
    CHECK (session != nullptr);
    if (session == nullptr) return;
    CHECK (waitUntil ([&] { return session->ready(); }));
    const auto stateBefore = p->getStateInformation();
    const auto archiveBefore = session->archive();

    const int pid = stand->helperProcess().processId();
    ::kill (pid, SIGSTOP);   // hung: there, but answering nothing
    const auto t0 = kf::time::msCounterHiRes();
    const bool readyWhileHung = session->ready();
    const auto first = kf::time::msCounterHiRes() - t0;
    // Asked again and again, as Kalibre's syncs and timer would: not held each time.
    const auto t1 = kf::time::msCounterHiRes();
    for (int i = 0; i < 20; ++i) { session->ready(); session->heard(); }
    const auto archiveWhileHung = session->archive();
    const auto again = kf::time::msCounterHiRes() - t1;
    std::printf ("  hung: the first question took %.0f ms; 40 more and the archive, %.0f ms\n", first, again);
    CHECK (! readyWhileHung);
    CHECK (first < 600.0);
    CHECK (again < 300.0);
    CHECK (archiveWhileHung == archiveBefore);   // the one it last gave
    CHECK (! stand->hasGone());

    ::kill (pid, SIGCONT);   // answering again: its late answers mustn't be taken for later calls'
    CHECK (waitUntil ([&] { return session->ready(); }, 5000));
    const auto stateAfter = p->getStateInformation();
    CHECK (stateAfter == stateBefore);
    CHECK (session->archive() == archiveBefore);
    p->releaseResources();
    session.reset();
}
#endif

#endif
