// ARA (decision 0028), and ARA apart (0192, layer 7): Kalibre ARA Test Plugin,
// built with the tests, on a track with a recording and a tempo change. It
// reads the recording and the tempo from Kalibre, plays its regions itself,
// and keeps an edit in the song. In Kalibre's process (JUCE's ARA hosting)
// it's the reference; apart, through Kalibre's own ARA calls between
// processes, it must cancel against it to exact silence and keep the same edit.
#include "Check.h"
#include "AraHost.h"
#include "Edit.h"
#include "PluginApart.h"
#include "PluginManager.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>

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

PluginRef araTestPlugin()
{
    PluginRef r;
    VST3PluginFormat vst3;
    OwnedArray<PluginDescription> found;
    vst3.findAllTypesForFile (found, KALIBRE_ARA_TEST_VST3);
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
Project song()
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
Played play (bool apart, const std::string& archive = {}, float edit = -1.0f)
{
    Played result;
    const auto ref = araTestPlugin();
    CHECK (! ref.identifier.empty());
    if (ref.identifier.empty()) return result;
    const auto before = PluginApart::rule();
    PluginApart::rule() = [apart] (const PluginRef&) { return apart; };
    PluginManager pm;
    String error;
    auto p = pm.create (ref, rate, block, error);
    PluginApart::rule() = before;
    CHECK (p != nullptr);
    if (p == nullptr) { std::printf ("    couldn't make it: %s\n", error.toRawUTF8()); return result; }
    result.apart = dynamic_cast<PluginApart*> (p.get()) != nullptr;
    Head head;
    p->setPlayHead (&head);
    // Joined to its document before it's made ready to play, as ARA asks.
    auto session = startAra (*p, archive, {});
    CHECK (session != nullptr);
    if (session == nullptr) return result;
    CHECK (waitUntil ([&] { return session->ready(); }));
    p->prepareToPlay (rate, block);
    const auto s = song();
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

#endif
