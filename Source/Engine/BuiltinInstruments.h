/*
    BuiltinInstruments - Kalibre's own synth and sampler (decision 0039).

    Synth: two oscillators (saw, square, triangle, sine) and noise, a
    resonant low-pass filter with its own envelope, an amp envelope, glide,
    16 voices. The mod wheel adds vibrato; pitch bend is two semitones.

    Sampler: one sample, played three ways (0095): Keys, across the keyboard
    from its root note; Slices, cut where its hits are (the sensitivity
    chosen), one a key from the root up; Granular, as many short grains, so its
    speed and its pitch are apart (Speed 0 holds it still). Start, end and a
    loop, Speed, an envelope and a filter, 32 voices. Drop a file on it from
    the browser or the Finder, click Load Sample, or Random Sample for any
    sound from the Sounds tab's folders (0108). Each is one undo step.

    Both are ordinary plug-ins to the rest of Kalibre: their knobs are
    parameters (automation, modulators, last touched, MIDI learn all work),
    their settings are saved with the project, and their windows sit in the
    lower zone like any other.
*/

#pragma once

#include "Resampler.h"
#include "AudioBuffer.h"
#include "Locks.h"
#include "DeviceInstance.h"
#include "Envelope.h"
#include "Maths.h"
#include "Parameter.h"
#include "Processor.h"
#include "Model.h"
#include "AudioTools.h"
#include "Library.h"
#include "XmlElement.h"
#include <array>


namespace kal
{

PluginRef synthRef();
PluginRef samplerRef();
PluginRef tromboleseRef();   // decision 0093
std::unique_ptr<DeviceInstance> makeInstrument (const PluginRef&);

// What all three share: parameters by name, state as XML, a knob editor.
// Kalibre's own processors (stage 6, 0199 layer 3), held by their DeviceInstances;
// their panels' knobs turn their parameters.
class BuiltinInstrument : public kf::audio::Processor
{
public:
    struct Group { kf::String name; std::vector<kf::audio::RangedParameter*> params; };
    std::vector<Group> groups;   // how the editor lays out its knobs

    float value (int index) const { return params[(size_t) index]->convertFrom0to1 (params[(size_t) index]->getValue()); }
    kf::audio::RangedParameter& parameter (int index) const { return *params[(size_t) index]; }

    Layout layout() const override { return { 0, 2 }; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t*, std::size_t) override;

protected:
    std::vector<kf::audio::RangedParameter*> params;
    void addFloat (const kf::String& group, const kf::String& id, const kf::String& name, kf::audio::Range<float>, float def,
                   const kf::String& suffix = {});
    void addChoice (const kf::String& group, const kf::String& id, const kf::String& name, std::vector<kf::String>, int def);
    virtual void writeExtra (kf::XmlElement&) const {}
    virtual void readExtra (const kf::XmlElement&) {}
    static Description described (const char* identifier)
    {
        Description d;
        d.manufacturer = "Kalibre";
        d.identifier = identifier;
        d.instrument = true;
        return d;
    }
};

//==============================================================================
class KalibreSynth : public BuiltinInstrument
{
public:
    KalibreSynth();
    kf::String getName() const override { return "Kalibre Synth"; }
    Description describe() const override { return described ("synth"); }
    void prepareToPlay (double, int) override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    void reset() override;   // every voice silent: an export starts clean (0097)
    double getTailLengthSeconds() const override { return 4.0; }
    // Factory presets (the UAT found none): Init and a sound for each job, in the Presets menu.
    int getNumPrograms() const override;
    int getCurrentProgram() const override;   // -1 once a knob's been turned from it
    void setCurrentProgram (int) override;
    kf::String getProgramName (int) const override;

    enum P { Wave1, Wave2, Detune, Fine, Mix, Noise, Cutoff, Resonance, EnvAmount, KeyTrack,
             FA, FD, FS, FR, AA, AD, AS, AR, Glide, Volume, Count };

private:
    struct Voice
    {
        int note = -1;
        float velocity = 0;
        double phase1 = 0, phase2 = 0, freq = 440, target = 440;
        kf::audio::ADSR amp, filter;
        float ic1 = 0, ic2 = 0, ic1r = 0, ic2r = 0;   // the filter's state, left and right
        std::uint32_t age = 0;
        bool sustained = false;   // its key's up, the pedal holding it (0220)
        kf::Random noise;
    };
    std::array<Voice, 16> voices;
    double rate = 48000;
    std::uint32_t counter = 0;
    float bend = 0, wheel = 0;
    bool pedal = false;
    void setPedal (bool down);
    double vibrato = 0;
    int lastNote = -1;
    int program = 0;

    void noteOn (int note, float velocity);
    void noteOff (int note);
    void render (kf::audio::Buffer<float>&, int start, int n);
};

//==============================================================================
// Trombolese (decision 0093): KallumS/Trombolese's physical model, a trombone
// crossed with an oboe, played one note at a time. Each note finds its partial
// and slide position; a note played while one sounds slides to it. Bore morphs
// cylinder to cone (the mod wheel adds to it), Reed lips to double reed; pitch
// bend moves the slide two semitones.
class TromboleseInstrument : public BuiltinInstrument
{
public:
    TromboleseInstrument();
    ~TromboleseInstrument() override;
    kf::String getName() const override { return "Trombolese"; }
    Description describe() const override { return described ("trombolese"); }
    void prepareToPlay (double, int) override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    double getTailLengthSeconds() const override { return 1.0; }
    void reset() override;

    enum P { Bore, Reed, Breath, Attack, Release, Glide, Volume, Count };

private:
    std::unique_ptr<struct TromboleseVoice> voice;
    double rate = 48000;
    std::array<int, 16> held {};
    int heldCount = 0;
    int note = -1;
    float velocity = 0.8f, bend = 0, wheel = 0;
    double breath = 0, lip = 0, slide = 0, lipTarget = 0, slideTarget = 0, level = 1, levelTarget = 1;
    // The ceiling (found in the UAT): the notes' levels in the table are far from what
    // they sound at, up to thirty times, and a slide sounds the old note's regime at the
    // new note's level. Its peaks are followed and turned down above a ceiling.
    double loudness = 0, ceilingGain = 1;
    std::vector<double> block;
    void start (int note, float velocity, bool legato);
    void render (kf::audio::Buffer<float>&, int start, int n);
};

//==============================================================================
class KalibreSampler : public BuiltinInstrument
{
public:
    KalibreSampler();
    kf::String getName() const override { return "Kalibre Sampler"; }
    Description describe() const override { return described ("sampler"); }
    void prepareToPlay (double, int) override;
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;
    double getTailLengthSeconds() const override { return 4.0; }
    void reset() override;

    enum P { Root, Tune, Start, End, Loop, LoopStart, Cutoff, Resonance, VelSense, A, D, S, R, Volume,
             Mode, Speed, Sensitivity, GrainSize, Density, Spray, Position, Count };
    enum class PlayMode { Keys, Slices, Granular };
    PlayMode mode() const { return (PlayMode) kf::limit (0, 2, kf::roundToInt (value (Mode))); }

    // Where the slices start at the sensitivity chosen, in samples of the
    // sample (the first is Start). Not for the audio thread: it allocates.
    std::vector<int> slicePoints();

    // Message thread.
    bool load (const kf::File&, kf::String& error);
    void unload();
    // Any sound from the scanned folders (0108), not the one it has; its Root
    // set to the note the scan heard, when it heard one. False, with why, when
    // none could be loaded. One undo step through `edit`.
    bool loadRandom (kf::String& said);
    // Loaded, its Root Note set to the note the scan heard in it when it heard one (a file
    // dropped on it or chosen with Load Sample too: found in the UAT).
    bool loadInTune (const kf::File&, kf::String& error);
    int heardNote (const kf::File&) const;
    kf::File file() const { return sampleFile; }
    const kf::audio::Buffer<float>& sample() const { return data; }
    std::function<void()> onLoaded;

    // The waveform clicked (0117): the sample heard from there, as it is, to its end.
    // A new click cuts the last off (a 5 ms fade), never on top of it. Any thread.
    void audition (float fraction);
    // Where it is, 0 to 1 of the sample; -1 when nothing is playing (the window's line).
    float auditionPosition() const { return auditionShown.load(); }

    // Set by the app, as for Kalibre Drums: a change as one undo step (without
    // it, done at once); the musician's scanned sounds; the message line.
    static std::function<void (KalibreSampler&, const kf::String& label, std::function<void()> change)> edit;
    static std::function<const library::Index*()> sounds;
    static std::function<void (const kf::String&, bool warning)> say;
    void perform (const kf::String& label, std::function<void()> change);

private:
    struct Grain { double pos = 0, step = 1; int age = 0, length = 0; bool on = false; };
    struct Voice
    {
        int note = -1;
        float velocity = 0;
        double pos = 0, step = 1;
        double sliceEnd = -1;                  // Slices: where this one's slice ends
        double head = 0, untilGrain = 0;       // Granular: where it's reading, the next grain
        bool released = false;
        bool sustained = false;                // its key's up, the pedal holding it (0220)
        bool round = false;                    // it's been round its loop
        std::array<Grain, 24> grains;
        kf::Random random;
        kf::audio::ADSR env;
        float ic1 = 0, ic2 = 0, ic1r = 0, ic2r = 0;
    };
    std::array<Voice, 32> voices;
    // The waveform's preview (0117): the one playing, and the one cut off fading out.
    struct Preview { double pos = -1; float fade = 1, fadeStep = 0; };
    Preview preview, cutOff;
    std::atomic<float> auditionFrom { 0 }, auditionShown { -1 };
    std::atomic<int> auditionAsked { 0 };
    int auditionSeen = 0;
    void renderPreview (kf::audio::Buffer<float>&, float gain);
    kf::audio::Buffer<float> data;
    kf::dsp::LiveReader reader;              // reads `data`, at any key's speed (0221)
    std::vector<audiotools::HitCandidate> candidates;   // every hit at the highest sensitivity, made on load
    // The slice `index` at the sensitivity chosen: [from, to). False when there's no such slice. No allocation.
    bool sliceBounds (int index, double start, double end, double& from, double& to) const;
    double fileRate = 48000, rate = 48000;
    kf::File sampleFile;
    kf::SpinLock swapLock;
    float bend = 0;
    bool pedal = false;
    void setPedal (bool down);
    void seedGrains();

    void writeExtra (kf::XmlElement&) const override;
    void readExtra (const kf::XmlElement&) override;
};

} // namespace kal
