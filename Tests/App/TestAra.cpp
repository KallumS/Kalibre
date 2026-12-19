// ARA (decision 0028), and ARA apart (0192, layer 7): Kalibre ARA Test Plugin,
// built with the tests, on a track with a recording and a tempo change. It
// reads the recording and the tempo from Kalibre, plays its regions itself,
// and keeps an edit in the song. In Kalibre's process (JUCE's ARA hosting)
// it's the reference; apart, through Kalibre's own ARA calls between
// processes, it must cancel against it to exact silence and keep the same edit.
#include "Check.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Controller.h"
#include "Engine.h"
#include "AraHost.h"
#include "JuceAra.h"
#include "Edit.h"
#include "PluginApart.h"
#include "PluginManager.h"
#include "Vst3Host.h"
#include "OwnProcessor.h"
#include "Plugin.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#if ! KF_WINDOWS
 #include <signal.h>
#endif

using namespace kal;
using namespace juce;

#if defined (KALIBRE_ARA_TEST_VST3)

namespace
{
constexpr double rate = 48000;
constexpr int block = 512;

File folder()
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile ("Ara");
    f.createDirectory();
    return f;
}

// A second and a half of stereo: a different tone on each side, and a little noise, seeded.
File recording()
{
    const auto file = folder().getChildFile ("recording.wav");
    if (file.existsAsFile()) return file;
    const int n = (int) (1.5 * rate);
    AudioBuffer<float> b (2, n);
    Random noise (7);
    for (int i = 0; i < n; ++i)
    {
        const double t = i / rate;
        b.setSample (0, i, (float) (0.4 * std::sin (2 * MathConstants<double>::pi * 220 * t)) + 0.05f * (noise.nextFloat() - 0.5f));
        b.setSample (1, i, (float) (0.3 * std::sin (2 * MathConstants<double>::pi * 331 * t)) + 0.05f * (noise.nextFloat() - 0.5f));
    }
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> stream (file.createOutputStream().release());
    auto writer = wav.createWriterFor (stream, AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (32));
    writer->writeFromAudioSampleBuffer (b, 0, n);
    return file;
}

// Kalibre's own test plug-in (on ARA's own library, 0199 layer 7), or JUCE's made one when asked.
PluginRef araTestPlugin (const char* path = KALIBRE_ARA_TEST_VST3)
{
    PluginRef r;
    VST3PluginFormat vst3;
    OwnedArray<PluginDescription> found;
    vst3.findAllTypesForFile (found, path);
    if (found.isEmpty()) return r;
    auto& d = *found[0];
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

struct Head final : AudioPlayHead
{
    int64 at = 0;
    Optional<PositionInfo> getPosition() const override
    {
        PositionInfo i;
        i.setIsPlaying (true);
        i.setTimeInSamples (at);
        i.setTimeInSeconds ((double) at / rate);
        return i;
    }
};

bool waitUntil (const std::function<bool()>& done, int ms = 10000)
{
    for (int waited = 0; waited < ms; waited += 10)
    {
        if (done()) return true;
        MessageManager::getInstance()->runDispatchLoopUntil (10);
    }
    return done();
}

struct Played
{
    AudioBuffer<float> sound;
    std::string archive;
    int heard = 0;
    bool apart = false;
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
    p->setPlayHead (&head);
    // Joined to its document before it's made ready to play, as ARA asks.
    // From the device when Kalibre made it (0199 layer 7, piece 5c, step 5), from JUCE's plug-in when JUCE's hosting did.
    auto session = p.device != nullptr ? startAra (*p.device, archive, {}) : testing::startJuceAra (*p, archive, {});
    CHECK (session != nullptr);
    if (session == nullptr) return result;
    CHECK (waitUntil ([&] { return session->ready(); }));
    p->prepareToPlay (rate, block);
    const auto s = araSong();
    session->update (s, s.tracks.back(), folder(), [&] (std::function<void()> change)
    {
        p->releaseResources();
        change();
        p->prepareToPlay (rate, block);
    });
    // Its analysis of the one recording done, and Kalibre told (when it asks for news): twice.
    CHECK (waitUntil ([&] { return session->heard() >= 2; }));
    AudioBuffer<float> buffer (2, block);
    MidiBuffer midi;
    if (edit >= 0.0f)
    {
        auto* knob = p->getParameters()[0];
        CHECK (knob->getName (16) == "Edit");
        const int was = session->heard();
        knob->setValueNotifyingHost (edit);
        buffer.clear();
        p->processBlock (buffer, midi);
        CHECK (waitUntil ([&] { return session->heard() > was; }));
    }
    const int blocks = (int) (6 * rate / block);
    result.sound.setSize (2, blocks * block);
    result.sound.clear();
    for (int b = 0; b < blocks; ++b)
    {
        head.at = (int64) b * block;
        buffer.clear();
        p->processBlock (buffer, midi);
        for (int c = 0; c < 2; ++c) result.sound.copyFrom (c, b * block, buffer, c, 0, block);
    }
    result.archive = session->archive();
    result.heard = session->heard();
    p->releaseResources();   // stopped before its regions are taken away, as ARA asks
    session.reset();
    return result;
}

double leftAfterCancelling (const AudioBuffer<float>& a, const AudioBuffer<float>& b)
{
    if (a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels()) return 1.0;
    double most = 0;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = 0; i < a.getNumSamples(); ++i)
            most = jmax (most, std::abs ((double) a.getSample (c, i) - (double) b.getSample (c, i)));
    return most;
}

float loudestIn (const AudioBuffer<float>& b, double from, double to)
{
    float most = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        most = jmax (most, b.getMagnitude (c, (int) (from * rate), (int) ((to - from) * rate)));
    return most;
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
    vst3::choose (false);
    const auto byJuce = play (false, {}, 0.8f);
    vst3::choose (true);
    const auto ownReopened = play (false, byJuce.archive);
    const auto own = play (false, {}, 0.8f);
    const auto ownApart = play (true, {}, 0.8f);
    vst3::choose (false);
    const auto juceReopened = play (false, own.archive);
    vst3::choose ({});   // back to the default
    std::printf ("  Kalibre's hosting: heard %d times (JUCE's %d), archive %d characters (JUCE's %d); apart heard %d\n", own.heard, byJuce.heard,
                 (int) own.archive.size(), (int) byJuce.archive.size(), ownApart.heard);
    CHECK (loudestIn (byJuce.sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
    CHECK_EQ (leftAfterCancelling (byJuce.sound, own.sound), 0.0);
    CHECK_EQ (leftAfterCancelling (byJuce.sound, ownApart.sound), 0.0);
    CHECK (ownApart.apart);
    CHECK (own.archive == byJuce.archive);
    CHECK (ownApart.archive == byJuce.archive);
    CHECK (own.heard >= 2 && ownApart.heard >= 2);
    CHECK_EQ (leftAfterCancelling (byJuce.sound, ownReopened.sound), 0.0);
    CHECK_EQ (leftAfterCancelling (byJuce.sound, juceReopened.sound), 0.0);
}

#if defined (KALIBRE_JUCE_MADE_ARA_TEST_VST3)
TEST ("ARA (0199, layer 7): Kalibre's own ARA test plug-in plays as JUCE's made one does, in Kalibre and apart: the same sound to the sample, the same edit kept, and either's edit opens in the other")
{
    const auto juce = play (false, {}, 0.8f, KALIBRE_JUCE_MADE_ARA_TEST_VST3);
    const auto own = play (false, {}, 0.8f);
    const auto ownApart = play (true, {}, 0.8f);
    const auto ownFromJuce = play (false, juce.archive);
    const auto juceFromOwn = play (false, own.archive, -1.0f, KALIBRE_JUCE_MADE_ARA_TEST_VST3);
    const auto juceFresh = play (false, {}, -1.0f, KALIBRE_JUCE_MADE_ARA_TEST_VST3);
    const auto ownFresh = play (false);
    std::printf ("  own: heard %d times (JUCE's %d), archive %d characters (JUCE's %d); apart heard %d\n", own.heard, juce.heard,
                 (int) own.archive.size(), (int) juce.archive.size(), ownApart.heard);
    CHECK (loudestIn (juce.sound, 0.5, 1.5) > 0.3f);   // there's sound to cancel
    CHECK_EQ (leftAfterCancelling (juce.sound, own.sound), 0.0);
    CHECK_EQ (leftAfterCancelling (juce.sound, ownApart.sound), 0.0);
    CHECK (ownApart.apart);
    CHECK (own.archive == juce.archive);
    CHECK (ownApart.archive == juce.archive);
    CHECK (own.heard >= 2 && ownApart.heard >= 2);
    CHECK_EQ (leftAfterCancelling (juce.sound, ownFromJuce.sound), 0.0);
    CHECK_EQ (leftAfterCancelling (juce.sound, juceFromOwn.sound), 0.0);
    CHECK_EQ (leftAfterCancelling (juceFresh.sound, ownFresh.sound), 0.0);   // its own gain, untouched
    CHECK (leftAfterCancelling (juce.sound, ownFresh.sound) > 0.01);
}
#endif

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
    auto session = startAra (*p.device, {}, {});   // apart: Kalibre made it
    CHECK (session != nullptr);
    if (session == nullptr) return;
    CHECK (waitUntil ([&] { return session->ready(); }));
    p->prepareToPlay (rate, block);
    const auto s = araSong();
    const auto stopped = [&] (std::function<void()> change) { p->releaseResources(); change(); p->prepareToPlay (rate, block); };
    session->update (s, s.tracks.back(), folder(), stopped);
    CHECK (waitUntil ([&] { return session->heard() >= 2; }));
    p->getParameters()[0]->setValueNotifyingHost (0.8f);
    AudioBuffer<float> buffer (2, block);
    MidiBuffer midi;
    p->processBlock (buffer, midi);
    const auto edited = session->archive();
    CHECK (! edited.empty());

    stand->helperProcess().stop();   // as if it crashed
    const auto t0 = Time::getMillisecondCounterHiRes();
    CHECK (waitUntil ([&] { return ! session->ready(); }, 2000));
    const auto kept = session->archive();
    session->update (s, s.tracks.back(), folder(), stopped);   // nothing to do, and no wait
    p->processBlock (buffer, midi);
    const auto took = Time::getMillisecondCounterHiRes() - t0;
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
    auto settle = [] (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); };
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
    auto session = startAra (*p.device, {}, {});   // apart: Kalibre made it
    CHECK (session != nullptr);
    if (session == nullptr) return;
    CHECK (waitUntil ([&] { return session->ready(); }));
    MemoryBlock stateBefore;
    p->getStateInformation (stateBefore);
    const auto archiveBefore = session->archive();

    const int pid = stand->helperProcess().processId();
    ::kill (pid, SIGSTOP);   // hung: there, but answering nothing
    const auto t0 = Time::getMillisecondCounterHiRes();
    const bool readyWhileHung = session->ready();
    const auto first = Time::getMillisecondCounterHiRes() - t0;
    // Asked again and again, as Kalibre's syncs and timer would: not held each time.
    const auto t1 = Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 20; ++i) { session->ready(); session->heard(); }
    const auto archiveWhileHung = session->archive();
    const auto again = Time::getMillisecondCounterHiRes() - t1;
    std::printf ("  hung: the first question took %.0f ms; 40 more and the archive, %.0f ms\n", first, again);
    CHECK (! readyWhileHung);
    CHECK (first < 600.0);
    CHECK (again < 300.0);
    CHECK (archiveWhileHung == archiveBefore);   // the one it last gave
    CHECK (! stand->hasGone());

    ::kill (pid, SIGCONT);   // answering again: its late answers mustn't be taken for later calls'
    CHECK (waitUntil ([&] { return session->ready(); }, 5000));
    MemoryBlock stateAfter;
    p->getStateInformation (stateAfter);
    CHECK (stateAfter == stateBefore);
    CHECK (session->archive() == archiveBefore);
    p->releaseResources();
    session.reset();
}
#endif

#endif
