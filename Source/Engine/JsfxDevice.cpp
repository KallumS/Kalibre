#include "Locks.h"
#include "OwnedArray.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "Denormals.h"
#include "Maths.h"
#include "JsfxDevice.h"
#include "Messages.h"
#include "Base64.h"
#include "OwnTypes.h"
#include "Tree.h"
#include "Folders.h"
#include "Theme.h"
#include "Uikf.h"

#include "EmbeddedLua.h"
#include "JsfxView.h"
#include "ysfx.h"
#include "Pen.h"

#include <array>
#include <atomic>
#include <mutex>
#include <cmath>

// ysfx's own: the shared memory a JSFX is attached to (sources/ysfx_gmem.hpp), and
// EEL2's allocator for it, which makes a slot as the JSFX's `gmem[i]` does.
void** get_gmem_address (ysfx_t*);
std::string get_gmem_identifier (ysfx_t*);
extern "C" double* __NSEEL_RAMAllocGMEM (double*** blocks, unsigned int w);
// ysfx's export_buffer_to_project, filled in by cmake/App.cmake to call this.
extern "C" int (*kalibre_export_buffer_to_project) (void* fx, const double* interleaved, long long frames, int channels, double rate, int track);
// ysfx's get_host_placement, filled in by cmake/App.cmake to call this (decision 0153).
extern "C" double (*kalibre_get_host_placement) (void* fx, double* chain, double* flags);

namespace kal
{

const std::vector<JsfxSpec>& jsfxDevices()
{
    static const std::vector<JsfxSpec> list {
        { "midi-evolver", "Midi Evolver", "Midi Evolver.jsfx", DeviceRole::MidiFx, 0, 430, 390, 0xff23272e,
          "Held chords grow into evolving motion: a bass, a drifting pad, repeated notes, an arpeggio." },
        { "transient-shuffler", "Transient Shuffler", "Transient Shuffler.jsfx", DeviceRole::AudioFx, 2, 410, 352, 0xff23272e,
          "One sample with the attack of another: drop two samples on it." },
        { "reese-basser", "Reese Basser", "Reese Basser.jsfx", DeviceRole::Instrument, 10, 480, 342, 0xff1c1f24,
          "Reese basses, eight ways of making one, tempo-locked beating.", false, true },
        { "reverberator", "Reverberator", "Reverberator.jsfx", DeviceRole::AudioFx, 30, 560, 360, 0xff23272e,
          "A reverb through odd materials instead of a room." },
        { "instrument-creator", "Instrument Creator", "Instrument Creator.jsfx", DeviceRole::Instrument, 10, 800, 480, 0xff1b1c20,
          "Instruments that don't exist, built from parts: a glass trumpet, a violin of ice." },
        // Asked for on 19 November (decision 0093): each a folder, its imports beside it.
        { "midular", "Midular", "midular/Midular.jsfx", DeviceRole::MidiFx, 0, 920, 600, 0xff23272e,
          "A MIDI sampler: a phrase played from the keys, looped, sliced or in grains. Load a chosen MIDI clip from its menu." },
        { "midi-production-center", "MIDI Production Center", "midi-production-center/MIDI_Production_Center.jsfx", DeviceRole::MidiFx, 0, 1000, 660, 0xff23272e,
          "Sixteen pads of MIDI: a phrase chopped onto pads, with filters, delay and stutter for notes. Load Item takes the chosen MIDI clip." },
        // Asked for on 29 November (decision 0147): CC curves played while keys are held, so no third hand rides the mod wheel.
        { "autocc", "AutoCC", "AutoCC.jsfx", DeviceRole::MidiFx, 0, 400, 360, 0xff23272e,
          "Plays CC curves while keys are held: CC1, CC11 and more rise, sustain and fall with each note, as an orchestral player's would." },
        // Asked for on 2 December (decision 0153): legato from a library's own sound, in two halves either
        // side of the instrument, which find each other by track; and a sound drawn like a picture.
        { "legato-creator-midi", "Legato Creator MIDI", "legato-creator/Legato Creator MIDI.jsfx", DeviceRole::MidiFx, 0, 420, 64, 0xff23272e,
          "Before the instrument: hands notes to Legato Creator, after it, on this track." },
        { "legato-creator", "Legato Creator", "legato-creator/Legato Creator.jsfx", DeviceRole::AudioFx, 1, 640, 300, 0xff23272e,
          "After the instrument: legato for a library without it, from the library's own sound. Put Legato Creator MIDI before the instrument." },
        { "audio-drawer", "Audio Drawer", "audio-drawer/Audio Drawer.jsfx", DeviceRole::Instrument, 5, 1040, 680, 0xff23272e,
          "Draw a sound with Photoshop's tools, as one cycle of an oscillator or a sample, and play it from the keys." },
        // Asked for on 3 December (decision 0154): a filter, an EQ and a distortion, each drawn as a curve.
        { "filter-drawer", "Filter Drawer", "filter-drawer/Filter Drawer.jsfx", DeviceRole::AudioFx, 1, 1040, 640, 0xff23272e,
          "Draw a filter: how loud each frequency comes through, pencilled, painted and smudged with Photoshop's tools.", true },
        { "eq-drawer", "EQ Drawer", "eq-drawer/EQ Drawer.jsfx", DeviceRole::AudioFx, 1, 1100, 680, 0xff23272e,
          "Draw an EQ curve and it finds the bands that make it, bells, shelves and cuts, to move by hand or automate.", true, true },
        { "waveshape-drawer", "Waveshape Drawer", "waveshape-drawer/Waveshape Drawer.jsfx", DeviceRole::AudioFx, 0.1, 1040, 640, 0xff23272e,
          "Draw a distortion: what each level coming in comes out as, saturation, clipping or folding, as a curve.", true, true },
        // Asked for on 31 December (decision 0250): draws the music, and leaves the sound alone.
        { "audio-visualizer", "Audio Visualizer", "audio-visualizer/Audio Visualizer.jsfx", DeviceRole::AudioFx, 0, 1040, 640, 0xff23272e,
          "Twenty-five pictures that move with the music on the track. The sound is unchanged.", true, true },
        // Asked for on 4 December (decision 0156): a drum machine whose sixteen sounds are equations.
        { "audio-gen", "Audio Gen", "audio-gen/Audio Gen.jsfx", DeviceRole::Instrument, 10, 1100, 720, 0xff23272e,
          "A drum machine of sixteen sounds, each an equation: Generate a loop, edit any number, or drop a drum loop on it to hear it as equations." },
    };
    return list;
}

PluginRef instantVirtualInstrumentRef()
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = "instant-virtual-instrument";
    r.name = "Instant Virtual Instrument";
    r.manufacturer = "Kalibre";
    r.isInstrument = true;
    return r;
}

PluginRef jsfxRef (const JsfxSpec& s)
{
    PluginRef r;
    r.format = "Kalibre";
    r.identifier = std::string ("jsfx:") + s.id;
    r.name = s.name;
    r.manufacturer = "Kalibre";
    r.isInstrument = s.role == DeviceRole::Instrument;
    return r;
}

namespace
{
class JsfxProcessor;

JsfxHand& jsfxHand() { static JsfxHand handler; return handler; }
bool tellingSliders = false;   // message thread

//==============================================================================
// One host parameter per slider the JSFX declares, hidden ones included, so
// automation and last-touched reach everything the window can change. The
// value the host sees is 0..1 along the slider's own curve.
class SliderParameter : public kf::audio::Parameter
{
public:
    SliderParameter (JsfxProcessor& owner, ysfx_t* fx, int index)
        : Parameter ("slider" + kf::String (index + 1), 0, sliderName (fx, index)), owner (owner), index (index)
    {
        ysfx_slider_get_curve (fx, (uint32_t) index, &curve);
        if (ysfx_slider_is_enum (fx, (uint32_t) index))
        {
            const uint32_t n = ysfx_slider_get_enum_size (fx, (uint32_t) index);
            for (uint32_t i = 0; i < n; ++i) names.push_back (kf::String::fromUTF8 (ysfx_slider_get_enum_name (fx, (uint32_t) index, i)));
        }
        def = (float) fromYsfx (curve.def);
        value = toYsfx (def);
    }

    double toYsfx (double norm) const
    {
        double v = ysfx_normalized_to_ysfx_value (kf::limit (0.0, 1.0, norm), &curve);
        if (curve.inc > 0) v = curve.min + std::round ((v - curve.min) / curve.inc) * curve.inc;
        return kf::limit (kf::smallest (curve.min, curve.max), kf::largest (curve.min, curve.max), v);
    }
    double fromYsfx (double v) const { return kf::limit (0.0, 1.0, (double) ysfx_ysfx_value_to_normalized (v, &curve)); }

    float getValue() const override { return (float) fromYsfx (value.load()); }
    void setValue (float v) override;
    double sliderValue() const { return value.load(); }
    void setSliderValue (double v) { value.store (v); }
    float getDefaultValue() const override { return def; }
    bool isDiscrete() const override { return ! names.empty(); }
    int getNumSteps() const override
    {
        if (! names.empty()) return (int) names.size();
        if (curve.inc > 0) return kf::largest (2, (int) std::round (std::abs (curve.max - curve.min) / curve.inc) + 1);
        return defaultNumSteps();
    }
    kf::String getText (float norm, int maxLen) const override
    {
        const double v = toYsfx (norm);
        kf::String s;
        if (! names.empty()) s = names[(size_t) kf::limit (0, (int) names.size() - 1, (int) std::lround (v))];
        else s = ui::number (v, curve.inc >= 1 ? 0 : curve.inc >= 0.1 ? 1 : 2);
        return maxLen > 0 ? s.substring (0, maxLen) : s;
    }
    float getValueForText (const kf::String& said) const override
    {
        const int i = kf::indexOf (names, said.trim(), true);
        return (float) fromYsfx (i >= 0 ? (double) i : said.getDoubleValue());
    }

    const std::vector<kf::String>& choices() const { return names; }   // an enum's names, or none
    bool syncing = false;   // set while the device itself moves it, so it isn't sent back

private:
    static kf::String sliderName (ysfx_t* fx, int index)
    {
        kf::String n = kf::String::fromUTF8 (ysfx_slider_get_name (fx, (uint32_t) index)).trimCharactersAtStart ("-").trim();
        return n.isEmpty() ? "Slider " + kf::String (index + 1) : n;
    }

    JsfxProcessor& owner;
    int index;
    ysfx_slider_curve_t curve {};
    std::vector<kf::String> names;
    float def = 0;
    std::atomic<double> value { 0 };
};

//==============================================================================
class JsfxProcessor;
std::mutex liveLock;
std::vector<JsfxProcessor*> live;   // every JSFX open, for their shared memory
thread_local JsfxProcessor* running = nullptr;   // the one this thread is running now (no lock: the audio thread asks)

// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class JsfxProcessor : public kf::audio::Processor, private kf::Timer
{
public:
    explicit JsfxProcessor (const JsfxSpec& s) : spec (s)
    {
        { const std::lock_guard<std::mutex> g (liveLock); live.push_back (this); }
        const kf::File path = writeJsfx();
        ysfx_config_u config { ysfx_config_new() };
        ysfx_register_builtin_audio_formats (config.get());
        // Its imports beside it; its data (a demo phrase) in JSFX/Data, as REAPER's resource folder has them.
        ysfx_set_import_root (config.get(), (path.getParentDirectory().getFullPathName() + "/").toRawUTF8());
        ysfx_set_data_root (config.get(), (jsfxFolder().getChildFile ("Data").getFullPathName() + "/").toRawUTF8());
        auto log = [] (intptr_t user, ysfx_log_level level, const char* message)
        {
            if (level == ysfx_log_error) *(kf::String*) user += kf::String::fromUTF8 (message) + "\n";
        };
        ysfx_set_log_reporter (config.get(), +log);
        ysfx_set_user_data (config.get(), (intptr_t) &error);
        fx = ysfx_new (config.get());
        const bool ok = path.existsAsFile() && ysfx_load_file (fx, path.getFullPathName().toRawUTF8(), 0) && ysfx_compile (fx, 0);
        if (! ok && error.isEmpty()) error = kf::String (spec.name) + " couldn't be loaded.";
        if (ok)
        {
            ysfx_set_sample_rate (fx, 48000);
            ysfx_set_block_size (fx, 512);
            ysfx_init (fx);
            // The scripts' own theme and fades, for REAPER, are no parameters here (0210): the theme is Kalibre's.
            const auto looksOnly = [] (const char* name) { const auto n = kf::String::fromUTF8 (name).trimCharactersAtStart ("-").trim(); return n == "Theme" || n == "Fades"; };
            // Not run through @serialize until a song gives it a state, as in REAPER: a
            // new one starts as @init leaves it (MIDI Production Center's demo on its pads, 0093).
            for (int i = 0; i < ysfx_max_sliders; ++i)
            {
                if (! ysfx_slider_exists (fx, (uint32_t) i)) continue;
                if (looksOnly (ysfx_slider_get_name (fx, (uint32_t) i))) continue;
                auto param = std::make_unique<SliderParameter> (*this, fx, i);
                params[(size_t) i] = param.get();
                addParameter (std::move (param));
                syncFromSlider (i);
            }
        }
        startTimerHz (30);
    }

    ~JsfxProcessor() override
    {
        { const std::lock_guard<std::mutex> g (liveLock); live.erase (std::remove (live.begin(), live.end(), this), live.end()); }
        stopTimer();
        ysfx_free (fx);
    }

    ysfx_t* effect() const { return fx; }
    DeviceInstance* holder = nullptr;   // the device holding it, set by makeJsfx
    const kf::String& loadError() const { return error; }
    // Where it is, as REAPER's get_host_placement says (decision 0153): its track, from 0
    // (-1 the master), and its place in the track's chain. Set by the engine on each sync.
    std::atomic<int> placeTrack { 0 }, placeChain { 0 };
    const JsfxSpec& specification() const { return spec; }
    int editorWidth = 0, editorHeight = 0;   // the window's size, kept with the project (its drawing's, without the sliders)
    int slidersShown = -1;                   // the slider panel open (1) or folded (0); -1: as its kind starts (0154)
    SliderParameter* slider (int i) const { return i >= 0 && i < ysfx_max_sliders ? params[(size_t) i] : nullptr; }

    void markHostChange (int slider)
    {
        const uint8_t g = ysfx_fetch_slider_group_index ((uint32_t) slider);
        hostChanged[g].fetch_or (ysfx_slider_mask ((uint32_t) slider, g));
        wake();   // to hear of it, if it's resting (0202)
    }

    //==========================================================================
    kf::String getName() const override { return spec.name; }
    // A MIDI effect: nothing in or out; an instrument: stereo out; an effect: stereo in and out.
    Layout layout() const override
    {
        if (spec.role == DeviceRole::MidiFx) return { 0, 0 };
        return { spec.role == DeviceRole::Instrument ? 0 : 2, 2 };
    }
    Description describe() const override
    {
        Description d;
        d.manufacturer = "Kalibre";
        d.identifier = kf::String ("jsfx:") + spec.id;
        d.instrument = spec.role == DeviceRole::Instrument;
        d.descriptiveName = spec.name;
        return d;
    }

    void prepareToPlay (double rate, int block) override
    {
        const kf::ScopedLock sl (lock);
        if (error.isNotEmpty()) return;
        ysfx_set_sample_rate (fx, rate);
        ysfx_set_block_size (fx, (uint32_t) block);
        ysfx_init (fx);
        setLatencySamples ((int) std::lround (ysfx_get_pdc_delay (fx)));
    }
    void processBlock (kf::audio::Buffer<float>& buffer, kf::midi::Buffer& midi) override
    {
        kf::audio::ScopedNoDenormals noDenormals;
        const kf::ScopedTryLock sl (lock);
        if (! sl.isLocked() || error.isNotEmpty()) { buffer.clear(); midi.clear(); return; }
        applyHostChanges();
        // Where the song is, for the JSFX's play_state, tempo and beat_position.
        if (auto* ph = getPlayHead())
            if (auto pos = ph->getPosition())
            {
                const auto t = pos->samples;
                if (pos->recording) time.playback_state = ysfx_playback_recording;
                else if (pos->playing) time.playback_state = ysfx_playback_playing;
                else time.playback_state = (t && *t == lastPosition) ? ysfx_playback_stopped : ysfx_playback_paused;
                if (t) lastPosition = *t;
                if (pos->bpm) time.tempo = *pos->bpm;
                if (pos->seconds) time.time_position = *pos->seconds;
                if (pos->ppq) time.beat_position = *pos->ppq;
                if (pos->metre) { time.time_signature[0] = (uint32_t) pos->metre->numerator; time.time_signature[1] = (uint32_t) pos->metre->denominator; }
            }
        ysfx_set_time_info (fx, &time);
        for (const auto md : midi)
        {
            ysfx_midi_event_t ev {};
            ev.offset = (uint32_t) md.samplePosition;
            ev.size = (uint32_t) md.numBytes;
            ev.data = md.data;
            ysfx_send_midi (fx, &ev);
        }
        midi.clear();
        running = this;
        ysfx_process_float (fx, buffer.getArrayOfReadPointers(), buffer.getArrayOfWritePointers(),
                            (uint32_t) layout().inputs, (uint32_t) layout().outputs, (uint32_t) buffer.getNumSamples());
        running = nullptr;
        // What it sends goes on: Midi Evolver's notes to the instrument after it.
        ysfx_midi_event_t out;
        while (ysfx_receive_midi (fx, &out)) midi.addEvent (out.data, (int) out.size, (int) kf::smallest<uint32_t> (out.offset, (uint32_t) kf::largest (0, buffer.getNumSamples() - 1)));
        for (uint8_t g = 0; g < ysfx_max_slider_groups; ++g)
            scriptChanged[g].fetch_or (ysfx_fetch_slider_automations (fx, g) | ysfx_fetch_slider_changes (fx, g));
    }

    double getTailLengthSeconds() const override { return spec.tailSeconds; }
    bool mayRest() const override { return spec.rests; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return spec.role == DeviceRole::MidiFx; }

    // Every slider and the JSFX's own @serialize data, as REAPER keeps them, and the window's size.
    std::vector<std::uint8_t> getState() const override
    {
        if (error.isNotEmpty()) return {};
        ysfx_state_u state;
        {
            const kf::ScopedLock sl (lock);
            applyHostChanges();
            state.reset (ysfx_save_state (fx));
        }
        kf::ValueTree root ("jsfx");
        root.setProperty ("version", 1, nullptr);
        root.setProperty ("editorWidth", editorWidth, nullptr);
        root.setProperty ("editorHeight", editorHeight, nullptr);
        root.setProperty ("slidersShown", slidersShown, nullptr);
        if (state)
        {
            kf::ValueTree sliders ("sliders");
            for (uint32_t i = 0; i < state->slider_count; ++i) sliders.setProperty (kf::String ((unsigned int) state->sliders[i].index), (double) state->sliders[i].value, nullptr);
            root.addChild (sliders, -1, nullptr);
            root.setProperty ("data", kf::base64::toBase64 (state->data, state->data_size), nullptr);
        }
        const auto bytes = root.toBytes();
        return { bytes.begin(), bytes.end() };
    }

    void setState (const std::uint8_t* data, std::size_t size) override
    {
        if (error.isNotEmpty()) return;
        const auto root = kf::ValueTree::readFromData (data, size);
        if (! root.hasType ("jsfx") || (int) root.getProperty ("version") != 1) return;
        editorWidth = root.getProperty ("editorWidth", 0);
        editorHeight = root.getProperty ("editorHeight", 0);
        slidersShown = root.getProperty ("slidersShown", -1);
        std::vector<ysfx_state_slider_t> sliders;
        const auto st = root.getChildWithName ("sliders");
        for (int i = 0; i < ysfx_max_sliders; ++i)
            if (const kf::var* v = st.getPropertyPointer (kf::String (i))) sliders.push_back ({ (uint32_t) i, (ysfx_real) (double) *v });
        std::string blob;
        kf::base64::fromBase64 (root.getProperty ("data").toString(), blob);
        ysfx_state_t state {};
        state.sliders = sliders.data();
        state.slider_count = (uint32_t) sliders.size();
        state.data = (uint8_t*) blob.data();
        state.data_size = blob.size();
        {
            const kf::ScopedLock sl (lock);
            ysfx_load_state (fx, &state);
            for (auto& bits : hostChanged) bits.store (0);
        }
        for (int i = 0; i < ysfx_max_sliders; ++i) syncFromSlider (i);
        tellStateChanged (Changed::all);
    }

private:
    const JsfxSpec& spec;
    ysfx_t* fx = nullptr;
    kf::String error;
    mutable kf::CriticalSection lock;   // the effect: the audio thread against state calls
    std::array<SliderParameter*, ysfx_max_sliders> params {};
    mutable std::array<std::atomic<uint64_t>, ysfx_max_slider_groups> hostChanged {}, scriptChanged {};
    std::array<int, ysfx_max_sliders> drift {};
    int tick = 0;
    int64_t lastPosition = -1;
    ysfx_time_info_t time {};

    static kf::File jsfxFolder()
    {
        return own (kf::folders::support()).getChildFile ("JSFX");
    }

    // ysfx loads from a path (where it looks for imports and data), so the
    // file carried in the app is written to Kalibre's own folder first: with
    // the files beside it when it has a folder of its own, and the data.
    kf::File writeJsfx() const
    {
        const kf::String file ("jsfx/" + kf::String (spec.file));
        const kf::String folder = file.upToLastOccurrenceOf ("/", true, false);
        const bool ownFolder = folder != "jsfx/";
        bool found = false;
        for (auto& f : embedded::files())
        {
            const kf::String name (f.name);
            const bool wanted = name == file || (ownFolder && name.startsWith (folder)) || name.startsWith ("jsfx/Data/");
            if (! wanted) continue;
            found = found || name == file;
            const auto out = jsfxFolder().getChildFile (name.fromFirstOccurrenceOf ("/", false, false));
            out.getParentDirectory().createDirectory();
            const std::string want ((const char*) f.data, (size_t) f.size);
            std::string have;
            if (! out.loadFileAsData (have) || have != want) out.replaceWithData (f.data, f.size);
        }
        return found ? jsfxFolder().getChildFile (spec.file) : kf::File();
    }

    void syncFromSlider (int i)
    {
        if (auto* p = params[(size_t) i]) p->setSliderValue (ysfx_slider_get_value (fx, (uint32_t) i));
    }

    // The host's changes become slider changes (and run @slider). With the lock held.
    void applyHostChanges() const
    {
        for (uint8_t g = 0; g < ysfx_max_slider_groups; ++g)
        {
            uint64_t bits = hostChanged[g].exchange (0);
            for (int b = 0; bits && b < 64; ++b, bits >>= 1)
                if ((bits & 1) != 0)
                    if (auto* p = params[(size_t) (g * 64 + b)]) ysfx_slider_set_value (fx, (uint32_t) (g * 64 + b), p->sliderValue(), true);
        }
    }

    // Thirty times a second: sliders the window moved are told to the host,
    // so automation records them and the project saves them.
    void timerCallback() override
    {
        if (error.isNotEmpty()) return;
        for (uint8_t g = 0; g < ysfx_max_slider_groups; ++g)
        {
            uint64_t bits = scriptChanged[g].exchange (0);
            for (int b = 0; bits && b < 64; ++b, bits >>= 1)
            {
                if ((bits & 1) == 0) continue;
                const int i = g * 64 + b;
                auto* p = params[(size_t) i];
                if (! p) continue;
                const double v = ysfx_slider_get_value (fx, (uint32_t) i);
                if (v != p->sliderValue())
                {
                    p->syncing = true;
                    tellingSliders = true;
                    p->beginChangeGesture();
                    p->setValueNotifyingHost ((float) p->fromYsfx (v));
                    p->endChangeGesture();
                    tellingSliders = false;
                    p->setSliderValue (v);
                    p->syncing = false;
                }
                drift[(size_t) i] = 0;
            }
        }
        if (++tick % 5 != 0) return;
        for (int i = 0; i < ysfx_max_sliders; ++i)
        {
            auto* p = params[(size_t) i];
            if (! p) continue;
            const uint8_t g = ysfx_fetch_slider_group_index ((uint32_t) i);
            const bool pending = (hostChanged[g].load() & ysfx_slider_mask ((uint32_t) i, g)) != 0;
            const double v = ysfx_slider_get_value (fx, (uint32_t) i);
            if (pending || v == p->sliderValue()) { drift[(size_t) i] = 0; continue; }
            if (++drift[(size_t) i] >= 2)
            {
                p->syncing = true;
                p->setValueNotifyingHost ((float) p->fromYsfx (v));
                p->setSliderValue (v);
                p->syncing = false;
                drift[(size_t) i] = 0;
            }
        }
        const int latency = (int) std::lround (ysfx_get_pdc_delay (fx));
        if (latency != getLatencySamples()) setLatencySamples (latency);
    }
};

void SliderParameter::setValue (float v)
{
    value.store (toYsfx (v));
    if (! syncing) owner.markHostChange (index);
}

//==============================================================================
// The window: the JSFX's @gfx and nothing else, at the size it asks for.
// The sliders a JSFX shows (not hidden with "-"), as REAPER shows them above its
// window (decision 0153): Legato Creator's settings are there and nowhere else. A row
// each, its name, the control (a list for a choice) and its value; each moves the
// slider's parameter, so automation, MIDI learn and last touched follow.
// Kalibre's own view (kf::ui, 0197, layer 2); its button and the list that scrolls JUCE's inside it.
class SliderPanel : public kf::ui::View, private kf::Timer
{
public:
    explicit SliderPanel (JsfxProcessor& p) : proc (p)
    {
        for (int i = 0; i < ysfx_max_sliders; ++i)
        {
            auto* param = p.slider (i);
            if (param == nullptr || ! ysfx_slider_is_initially_visible (p.effect(), (uint32_t) i)) continue;
            auto* row = rows.add (new Row());
            row->param = param;
            row->name.setText (param->getName (64));
            row->name.setTextColour (theme::textSecondary);
            row->name.setFont (theme::font (theme::smallPoints));
            row->name.setVisible (true);
            content.add (row->name);
            if (! param->choices().empty())
            {
                row->list = std::make_unique<theme::ComboBox>();
                row->list->setTitle (param->getName (64));
                for (int k = 0; k < (int) param->choices().size(); ++k) row->list->addItem (param->choices()[(size_t) k], k + 1);
                row->list->onChange = [row]
                {
                    const int k = row->list->getSelectedItemIndex();
                    if (k < 0 || row->syncing) return;
                    row->param->beginChangeGesture();
                    row->param->setValueNotifyingHost ((float) row->param->fromYsfx ((double) k));
                    row->param->endChangeGesture();
                };
                row->list->setVisible (true);
                content.add (*row->list);
            }
            else
            {
                row->knob = std::make_unique<theme::Slider> (theme::Slider::LinearHorizontal, theme::Slider::TextBoxRight);
                auto* s = row->knob.get();
                s->setTitle (param->getName (64));
                s->setRange (0.0, 1.0, 0.0);
                s->setTextBoxStyle (theme::Slider::TextBoxRight, false, theme::px (64), theme::px (20));
                s->textFromValueFunction = [row] (double v) { return kf::String (row->param->getText ((float) v, 0)); };
                s->valueFromTextFunction = [row] (const kf::String& t) { return (double) row->param->getValueForText (t); };
                s->setDoubleClickReturnValue (true, row->param->getDefaultValue());
                s->onDragStart = [row] { row->param->beginChangeGesture(); };
                s->onValueChange = [row] { if (! row->syncing) row->param->setValueNotifyingHost ((float) row->knob->getValue()); };
                s->onDragEnd = [row] { row->param->endChangeGesture(); };
                s->setVisible (true);
                content.add (*s);
            }
        }
        // Folded or open (0154): the Drawers draw their own controls for these, so they start folded.
        open = p.slidersShown >= 0 ? p.slidersShown == 1 : ! p.specification().ownControls;
        fold.setTitle ("Sliders");
        fold.onClick = [this]
        {
            open = ! open;
            proc.slidersShown = open ? 1 : 0;
            update();
            if (onFolded) onFolded();
        };
        jucePart.add (fold);
        viewport.setViewedComponent (&content);
        viewport.setScrollBarsShown (true, false);
        jucePart.add (viewport, false);
        update();
        pull();
        startTimerHz (15);
    }

    std::function<void()> onFolded;   // its window grows or shrinks with it
    int count() const { return rows.size(); }
    static int rowHeight() { return theme::px (26); }
    static constexpr int mostRows = 8;   // more than this scroll (EQ Drawer's 52)
    int idealHeight() const
    {
        if (rows.isEmpty()) return 0;
        const int strip = theme::px (28);
        return open ? strip + kf::smallest (rows.size(), mostRows) * rowHeight() + theme::px (8) : strip;
    }

    void paint (kf::draw::Canvas& canvas) override { Pen g (canvas); g.fillAll (theme::sunken); }
    void themeChanged() override { for (auto* row : rows) row->name.setTextColour (theme::textSecondary); }
    void resized() override
    {
        auto r = uikf::area (*this).reduced (theme::px (8), 0);
        auto strip = r.removeFromTop (theme::px (28));
        fold.setBounds (strip.withSizeKeepingCentre (fold.idealWidth(), theme::px (22)).withX (strip.getX()));
        viewport.setBounds (r.withTrimmedBottom (theme::px (4)));
        const int w = viewport.getWidth() - (rows.size() > mostRows ? viewport.getScrollBarThickness() : 0);
        content.setSize (kf::largest (0, w), rows.size() * rowHeight());
        auto c = uikf::area (content);
        const int nameWidth = kf::smallest (theme::px (170), c.getWidth() / 3);
        for (auto* row : rows)
        {
            auto line = c.removeFromTop (rowHeight());
            row->name.setBounds (line.removeFromLeft (nameWidth));
            if (row->list) row->list->setBounds (line.withSizeKeepingCentre (kf::smallest (line.getWidth(), theme::px (220)), theme::px (22)).withX (line.getX()));
            if (row->knob) row->knob->setBounds (line);
        }
    }

private:
    struct Row
    {
        SliderParameter* param = nullptr;
        theme::Label name;
        std::unique_ptr<theme::Slider> knob;
        std::unique_ptr<theme::ComboBox> list;
        bool syncing = false;
    };
    JsfxProcessor& proc;
    kf::ui::View content;       // the sliders, one under another
    kf::OwnedArray<Row> rows;       // after it: they go first
    theme::Viewport viewport;   // Kalibre's own (0197 layer 4)
    theme::HouseButton fold { "Show Sliders", "REAPER's sliders for this effect. Each can be automated; a Drawer's window has the same controls." };
    bool open = true;

    void update()
    {
        fold.setButtonText (open ? "Hide Sliders" : "Show Sliders (" + kf::String (rows.size()) + ")");
        viewport.setVisible (open);
        resized();
    }

    // What the slider is now (automation, the JSFX itself, undo), shown unless held.
    void pull()
    {
        if (! open) return;
        for (auto* row : rows)
        {
            row->syncing = true;
            if (row->knob && ! row->knob->isMouseButtonDown()) row->knob->setValue (row->param->getValue(), kf::ui::Slider::Notify::none);
            if (row->list) row->list->setSelectedItemIndex ((int) std::lround (row->param->toYsfx (row->param->getValue())), kf::ui::ComboBox::Notify::none);
            row->syncing = false;
        }
    }
    void timerCallback() override { pull(); }
    uikf::Children jucePart { *this };   // last: lets go of its JUCE controls first
};

// The keys each script uses itself with Command: its alone while its window has the keys, where
// Kalibre would have them too (0251). A test reads the Drawers' and Audio Gen's from the scripts.
const char* commandKeysOf (const kf::String& id)
{
    if (id == "audio-drawer") return "ZYXCVADJIN=+-0";
    if (id == "eq-drawer") return "ZYCVADIFN=+-0";
    if (id == "filter-drawer" || id == "waveshape-drawer") return "ZYCVADIN=+-0";
    if (id == "audio-gen") return "ZYG=+-0";
    if (id == "legato-creator" || id == "audio-visualizer") return "=+-0";
    if (id == "autocc") return "ZY";
    return "";
}

class JsfxEditor : public DevicePanel, public kf::ui::DropTarget
{
public:
    // A sound dragged from the browser's Sounds tab arrives as a dropped file,
    // as one from the Finder does (Transient Shuffler's samples, 0094).
    bool interestedInDrag (const kf::ui::DragItem& d) override
    {
        return view != nullptr && d.description.startsWith ("file:");
    }

    void dropped (const kf::ui::DragItem& d) override
    {
        if (! view) return;
        // Under the slider panel, when there is one: where the JSFX's own drawing is.
        // During Kalibre's own drag the mouse belongs to where it started, so the
        // window hasn't followed it: told where it was let go, so a JSFX that puts
        // a file where it lands (Transient Shuffler's rows) puts it there.
        const kf::draw::Point p { d.at.x - view->bounds().x, d.at.y - view->bounds().y };
        view->filesDropped ({ d.description.fromFirstOccurrenceOf ("file:", false, false) }, kf::draw::Point { (float) kf::roundToInt (p.x), (float) kf::roundToInt (p.y) });
    }

    // `held` is the JSFX as the engine holds it (its DeviceInstance), `p` the JSFX itself.
    JsfxEditor (DeviceInstance& held, JsfxProcessor& p) : DevicePanel (held), proc (p)
    {
        const auto& s = p.specification();
        uint32_t dim[2] { (uint32_t) s.minWidth, (uint32_t) s.minHeight };
        if (p.loadError().isEmpty())
        {
            sliders = std::make_unique<SliderPanel> (p);
            if (sliders->count() > 0) addAndMakeVisible (*sliders);
            sliders->onFolded = [this]
            {
                const int drawing = drawingHeight;   // kept: the limits may resize the window first
                setResizeLimits (proc.specification().minWidth, proc.specification().minHeight + panelHeight(), 4096, 4096);
                setSize (getWidth(), drawing + panelHeight());
            };
            view = std::make_unique<JsfxView>();   // Kalibre's own (0199 layer 7, piece 6, step 9)
            addAndMakeVisible (*view);
            view->setEffect (p.effect());
            view->setCommandKeys (commandKeysOf (s.id));
            view->onHand = [this] (bool down) { if (jsfxHand() && proc.holder != nullptr) jsfxHand() (*proc.holder, down); };
            ysfx_get_gfx_dim (p.effect(), dim);
        }
        else
        {
            message.setText (p.loadError());
            message.setJustificationType (kf::draw::centred);
            message.setTextColour (theme::text);
            addAndMakeVisible (message);
        }
        const int top = panelHeight();
        const int w = p.editorWidth > 0 ? p.editorWidth : (int) kf::largest<uint32_t> (dim[0], (uint32_t) s.minWidth);
        drawingHeight = p.editorHeight > 0 ? p.editorHeight : (int) kf::largest<uint32_t> (dim[1], (uint32_t) s.minHeight);
        const int h = drawingHeight + top;
        setResizable (true, false);
        setResizeLimits (s.minWidth, s.minHeight + top, 4096, 4096);
        setSize (w, h);
    }

    void paint (kf::draw::Canvas& c) override
    {
        c.setColour (theme::deviceColour (kf::draw::Colour (proc.specification().background)));
        c.fillAll();
    }
    // Another theme (0132): the words in it.
    void themeChanged() override { message.setTextColour (theme::text); }
    void resized() override
    {
        auto r = getLocalBounds();
        if (sliders && sliders->count() > 0) sliders->setBounds (r.removeFromTop (panelHeight()).toFloat());
        if (view) view->setBounds (r.toFloat());
        drawingHeight = r.getHeight();
        message.setBounds (getLocalBounds().reduced (24));
    }

    int panelHeight() const { return sliders ? sliders->idealHeight() : 0; }

private:
    JsfxProcessor& proc;
    std::unique_ptr<SliderPanel> sliders;   // Kalibre's own view (0197)
    std::unique_ptr<JsfxView> view;   // the JSFX's own drawing, Kalibre's own view
    int drawingHeight = 0;   // the JSFX's own window, under the sliders
    theme::Label message;
};


// Its panel, for every JSFX (its device asks for it by kind).
const bool jsfxPanel = (DeviceInstance::setPanel<JsfxProcessor> ([] (DeviceInstance& held, JsfxProcessor& p) -> DevicePanel* { return new JsfxEditor (held, p); }), true);

JsfxExport exportHandler;

// From the JSFX's @gfx thread: its buffer copied, then handed over on the message thread.
int exportBuffer (void* fx, const double* interleaved, long long frames, int channels, double rate, int)
{
    JsfxProcessor* owner = nullptr;
    {
        const std::lock_guard<std::mutex> g (liveLock);
        for (auto* p : live) if (p->effect() == fx) owner = p;
    }
    if (! owner || frames <= 0 || channels <= 0) return 0;
    auto buffer = std::make_shared<kf::audio::Buffer<float>> (kf::smallest (channels, 2), (int) frames);
    for (int c = 0; c < buffer->getNumChannels(); ++c)
        for (int i = 0; i < (int) frames; ++i)
            buffer->setSample (c, i, (float) interleaved[(size_t) i * (size_t) channels + (size_t) c]);
    kf::messages::post ([owner, buffer, rate]
    {
        {
            const std::lock_guard<std::mutex> g (liveLock);
            if (std::find (live.begin(), live.end(), owner) == live.end()) return;   // gone since
        }
        if (exportHandler && owner->holder != nullptr) exportHandler (*owner->holder, *buffer, rate);
    });
    return 1;
}
} // namespace

namespace
{
// Which track a JSFX is on (decision 0153). On the audio thread it's the one running
// there; from its window (the message thread) it's looked up.
double placementOf (void* fx, double* chain, double* flags)
{
    JsfxProcessor* p = running != nullptr && (void*) running->effect() == fx ? running : nullptr;
    if (p == nullptr && ! kf::messages::isThisTheMessageThread()) return 0;
    if (p == nullptr)
    {
        const std::lock_guard<std::mutex> g (liveLock);
        for (auto* x : live) if ((void*) x->effect() == fx) p = x;
    }
    if (p == nullptr) return 0;
    *chain = p->placeChain.load();
    *flags = 0;
    return p->placeTrack.load();
}
// In place before any JSFX runs: ysfx's pointer is constant-initialised to null, ours set here.
const bool placementHooked = (kalibre_get_host_placement = &placementOf, true);
} // namespace

void setJsfxPlacement (DeviceInstance& p, int track, int chain)
{
    kf::ignoreUnused (placementHooked);
    if (auto* j = kfOf<JsfxProcessor> (&p))
    {
        j->placeTrack = track;
        j->placeChain = chain;
    }
}

kf::String jsfxLoadError (DeviceInstance& p)
{
    auto* j = kfOf<JsfxProcessor> (&p);
    return j != nullptr ? j->loadError() : kf::String();
}

int jsfxPlacement (DeviceInstance& p)
{
    auto* j = kfOf<JsfxProcessor> (&p);
    return j != nullptr ? j->placeTrack.load() : -100;
}

void setJsfxHandHandler (JsfxHand handler) { jsfxHand() = std::move (handler); }
bool jsfxTellingSliders() { return tellingSliders; }

void setJsfxExportHandler (JsfxExport handler)
{
    exportHandler = std::move (handler);
    kalibre_export_buffer_to_project = &exportBuffer;
}

double* jsfxGmem (const kf::String& name, unsigned int index)
{
    const std::lock_guard<std::mutex> g (liveLock);
    for (auto* p : live)
        if (auto* fx = p->effect(); fx && kf::String (get_gmem_identifier (fx)) == name)
            if (auto** blocks = get_gmem_address (fx)) return __NSEEL_RAMAllocGMEM ((double***) blocks, index);
    return nullptr;
}

bool jsfxSliderValue (kf::audio::Parameter& p, double& value, double& min, double& max)
{
    auto* s = dynamic_cast<SliderParameter*> (&p);
    if (! s) return false;
    value = s->sliderValue();
    min = s->toYsfx (0.0);
    max = s->toYsfx (1.0);
    return true;
}

bool setJsfxSlider (kf::audio::Parameter& p, double value)
{
    auto* s = dynamic_cast<SliderParameter*> (&p);
    if (! s) return false;
    // Set as the plug-in's own value, not as a hand on a control: not "last touched".
    s->setValue ((float) s->fromYsfx (value));
    return true;
}

ysfx_s* jsfxEffect (DeviceInstance& p)
{
    auto* j = kfOf<JsfxProcessor> (&p);
    return j != nullptr ? j->effect() : nullptr;
}

double jsfxVariable (DeviceInstance& p, const char* name)
{
    auto* j = kfOf<JsfxProcessor> (&p);
    if (! j || ! j->effect()) return 0.0;
    // A name the effect hasn't got is 0 (ysfx_read_var would read through nothing).
    const auto* v = ysfx_find_var (j->effect(), name);
    return v != nullptr ? (double) *v : 0.0;
}

double jsfxMemory (DeviceInstance& p, unsigned int address)
{
    auto* j = kfOf<JsfxProcessor> (&p);
    return j && j->effect() ? (double) ysfx_read_vmem_single (j->effect(), address) : 0.0;
}

kf::String jsfxIdOf (DeviceInstance& p)
{
    if (auto* j = kfOf<JsfxProcessor> (&p)) return j->specification().id;
    return {};
}

std::unique_ptr<DeviceInstance> makeJsfx (const PluginRef& ref)
{
    const kf::String id (ref.identifier);
    if (! id.startsWith ("jsfx:")) return nullptr;
    for (auto& s : jsfxDevices())
        if (id.fromFirstOccurrenceOf (":", false, false) == s.id)
        {
            auto j = std::make_unique<JsfxProcessor> (s);
            auto* raw = j.get();
            auto held = std::make_unique<DeviceInstance> (std::move (j));
            raw->holder = held.get();
            return held;
        }
    return nullptr;
}

} // namespace kal
