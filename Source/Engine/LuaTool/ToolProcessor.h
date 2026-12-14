// The processor behind a Lua tool device (LuaTool.h, decision 0068).
#pragma once

#include "Locks.h"
#include "LuaTool.h"
#include "OwnTypes.h"
#include "Messages.h"
#include "Swap.h"
#include "Processor.h"

#include <array>
#include <memory>
#include <atomic>
#include <map>

namespace kf::ui { class View; }

namespace kal::tools
{

class ToolSession;

struct BlockNote { double start = 0, len = 0; int pitch = 60, vel = 100, chan = 0; };   // quarter notes; chan 0-15

// The block, handed whole to the audio thread.
struct PlayBlock
{
    std::vector<BlockNote> notes;   // sorted by start
    double beats = 0;
    int version = 0;
};

// Notes sounding from one source (the song, or the audition).
struct Voices
{
    struct V { int pitch; double off; int chan = 0; };
    std::array<V, 512> v {};
    int n = 0;
};

// Kalibre's own processor (stage 6, 0199 layer 3), held as a JUCE plug-in by OwnProcessor.
class ToolProcessor : public kf::audio::Processor
{
public:
    explicit ToolProcessor (const LuaToolSpec&);
    ~ToolProcessor() override;

    const LuaToolSpec& spec;
    juce::AudioPluginInstance* owner = nullptr;   // the device holding this one (OwnProcessor)

    void prepareToPlay (double rate, int) override { sampleRate = rate; out.ensureSize (8192); }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override;

    // The script's ImGui as a view of Kalibre's own, for a window of its own (the Battle Pass's).
    std::unique_ptr<kf::ui::View> createView();
    kf::String getName() const override { return spec.name; }
    Layout layout() const override { return { 2, 2 }; }
    Description describe() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t*, std::size_t) override;

    ToolSession* session() { return current.get(); }

    // ---- what the window script reaches through `host` (message thread) ----
    void setBlock (std::vector<BlockNote>, double beats);
    std::atomic<bool> withSong { false }, loop { false };
    void audition (bool on);
    bool auditioning() const { return auditionOn.load(); }
    double auditionFraction() const;
    double tempo() const { return songTempo.load(); }
    double cursor() const { return songPosition.load(); }
    int sigNum() const { return songNum.load(); }
    int sigDen() const { return songDen.load(); }

    std::map<kf::String, kf::String> extState() const;
    void setExt (const kf::String& key, const kf::String& value);

    int editorWidth = 0, editorHeight = 0;

private:
    void restartSession();
    void play (Voices&, const PlayBlock&, double from, double to, double spb, int sample0, int numSamples, bool repeat, juce::MidiBuffer&);
    void release (Voices&, double upTo, double from, double spb, int sample0, juce::MidiBuffer&);
    void releaseAll (Voices&, int sample, juce::MidiBuffer&);

    std::unique_ptr<ToolSession> current;

    mutable kf::CriticalSection extLock;   // message thread only
    std::map<kf::String, kf::String> ext;

    Swap<PlayBlock> block;
    int blockVersion = 0;
    std::unique_ptr<kf::Timer> collector;

    // audio thread
    double sampleRate = 44100;
    Voices songVoices, auditionVoices;
    juce::MidiBuffer out;
    double lastSongEnd = -1;
    int songVersion = -1;
    double auditionAt = 0;
    std::atomic<bool> auditionOn { false };
    std::atomic<int> auditionRequest { 0 };   // 1 start, 2 stop
    std::atomic<double> auditionShown { 0 }, auditionBeats { 0 };
    std::atomic<double> songTempo { 120 }, songPosition { 0 };
    std::atomic<int> songNum { 4 }, songDen { 4 };
};

} // namespace kal::tools
