/*
    PluginManager - which plug-ins are installed, and making them.

    AU (on the Mac), VST3 and CLAP side by side (decision 0021). The list of
    plug-ins found is kept in Application Support, so scanning happens once
    and then only for what's new.

    Each plug-in is looked at in a helper process of its own: Kalibre runs
    itself again with `--kalibre-scan`, and that copy loads the one plug-in,
    writes down what it found and quits (decision 0047). A plug-in that
    crashes, hangs or won't open takes only the helper with it: Kalibre keeps
    going, turns that plug-in off and says why. The list is saved after every
    plug-in, so a scan that stops halfway keeps what it found.

    The Plug-in Manager (Kalibre > Plug-in Manager...) shows the list, why a
    plug-in was turned off, and turns plug-ins on and off and scans them again.
*/

#pragma once

#include "Model.h"
#include "Messages.h"
#include "OwnPlugins.h"
#include "PluginFormats.h"
#include "PluginList.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <optional>

namespace kal
{
namespace lv2 { class World; }   // Lv2Host.h

class PluginManager : private kf::Timer
{
public:
    // `folder` holds the saved list; empty means Application Support/Kalibre.
    explicit PluginManager (kf::File folder = {});
    ~PluginManager() override;

    const PluginFormats& formats() const { return formatList; }
    kf::plugins::List& known() { return list; }

    // Scans every format's usual folders for what's new. `progress` is told
    // what is being looked at (0-1) and called with 1 and a summary when done.
    using Progress = std::function<void (float, const kf::String&)>;
    void scan (Progress);
    // Scans these files (format name, file or identifier) again, whatever is known of them.
    void rescan (const std::vector<std::pair<kf::String, kf::String>>& files, Progress);
    bool scanning() const { return worker != nullptr; }
    void cancelScan();

    // Why a plug-in's file is turned off.
    enum class Reason { Crashed, TookTooLong, WouldNotOpen, TurnedOff };
    struct Blocked
    {
        kf::String format, file;
        Reason reason = Reason::Crashed;
        kf::String detail;                                // "signal 6", the error, ...
        std::vector<kf::plugins::Description> types;       // what it held, when turned off by hand
    };
    std::vector<Blocked> blocked() const;
    bool isBlocked (const kf::String& file) const { return list.isBlacklisted (file); }
    static kf::String describe (Reason);

    // Turning off by hand keeps what the file held, so turning it on needs no scan.
    void turnOff (const kf::String& format, const kf::String& file);
    void turnOn (const kf::String& file);       // a crashed one is scanned again instead (rescan)
    // Forgets a file: it's looked at again by the next scan.
    void forget (const kf::String& file);
    // Forgets the plug-ins uninstalled since they were scanned (0186), listed or turned
    // off, and returns their names. One on a drive that isn't connected is kept.
    // Kalibre does this as it opens and as every scan starts.
    std::vector<kf::String> forgetUninstalled();

    // A device of Kalibre's own (0199 layer 7, piece 5c, step 4, part 3).
    std::unique_ptr<DeviceInstance> create (const PluginRef&, double sampleRate, int blockSize, kf::String& error);
    // The same, saying why in JUCE's text (the tests, which keep JUCE's until layer 7).
    std::unique_ptr<DeviceInstance> create (const PluginRef&, double sampleRate, int blockSize, juce::String& error);

    static PluginRef refFor (const kf::plugins::Description&);
    static bool descriptionFor (const PluginRef&, kf::plugins::Description&);
    // What a plug-in's description says it is, before anything Kalibre has learned.
    static DeviceRole roleFor (const kf::plugins::Description&);

    // What the helper found when it opened the plug-in: whether it sends
    // MIDI, and its audio channels. Instruments like Riffer are MIDI
    // generators: they send MIDI and are listed as MIDI effects too.
    struct Traits
    {
        bool known = false;          // opened; false when it couldn't be
        bool sendsMidi = false, midiEffect = false;
        int audioIns = 0, audioOuts = 0;
    };
    Traits traitsOf (const kf::plugins::Description&) const;
    bool sendsMidi (const kf::plugins::Description& d) const { return traitsOf (d).sendsMidi; }
    // The role Kalibre files a plug-in under: the user's choice, else what
    // the helper learned, else its description.
    DeviceRole roleOf (const kf::plugins::Description&) const;
    // File a plug-in under a role by hand, or (nullopt) as Kalibre would.
    void fileAs (const kf::plugins::Description&, std::optional<DeviceRole>);
    bool filedByHand (const kf::plugins::Description&) const;
    // Plug-ins scanned before Kalibre learned their traits: Scan looks at them again.
    int needingAnotherLook() const;
    void setTraits (const kf::plugins::Description&, Traits);   // tests

    void save();
    kf::File listFile() const { return file; }
    kf::File logFile() const { return file.getSiblingFile ("Plug-in Scan.log"); }

    // The Random Settings Report (decision 0104): every scanned plug-in's controls,
    // read by opening each in the helper again, so one that crashes can't close
    // Kalibre; Kalibre's own devices are read here. `done` is called on the
    // message thread with every plug-in, in the list's order.
    struct Control
    {
        kf::String name, unit;
        int category = 0;               // juce::AudioProcessorParameter::Category
        bool automatable = true, meta = false, bypass = false;
    };
    struct PluginControls
    {
        kf::plugins::Description type;
        std::vector<Control> controls;
        kf::String problem;             // why it couldn't be read
    };
    void readControls (Progress, std::function<void (std::vector<PluginControls>)> done);
    bool readingControls() const { return controlsReader != nullptr; }
    static std::vector<Control> controlsOf (juce::AudioProcessor&);

    // The helper. main() hands over when the first argument is workerFlag:
    //   Kalibre --kalibre-scan <format> <file or identifier> <result file> [controls]
    static constexpr const char* workerFlag = "--kalibre-scan";
    static int runWorker (int argc, char* argv[]);
    // Every format, in the app and in the helper (Kalibre's own, 0199 layer 7,
    // piece 5c). Tests add their own here.
    static PluginFormats makeFormats (std::shared_ptr<lv2::World>&);
    static std::function<void (PluginFormats&)>& extraFormats();
    // JUCE's hosting, for a test to compare with: the test program hands it in. Never
    // set in Kalibre itself.
    using JuceHosting = std::function<std::unique_ptr<juce::AudioPluginInstance> (const kf::plugins::Description&, double sampleRate,
                                                                                    int blockSize, kf::String& error)>;
    static JuceHosting& juceHostingForTests();
    // JUCE's hosting of one, when a test has asked for JUCE's for its format
    // (vst3::choose (false), ...) and it isn't to be apart: null otherwise, and always in
    // Kalibre itself. For the tests' comparisons and the helpers they start (0199 layer 7,
    // piece 5c: create gives Kalibre's own devices only).
    std::unique_ptr<juce::AudioPluginInstance> createByJuceIfAsked (const PluginRef&, double sampleRate, int blockSize, kf::String& error);
    bool juceAskedFor (const PluginRef&) const;   // whether it would be JUCE's (then null is JUCE's answer, not Kalibre's turn)
    // How long a plug-in may take to be looked at before it's given up on.
    int timeoutMs = 120000;
    // The program run as the helper: this one, unless a test says otherwise.
    kf::File helper;

    // What a scan would look at now: each format's plug-ins, less those turned
    // off or known and up to date. Nothing is opened.
    struct Item { kf::String format, file, name; };
    std::vector<Item> wouldScan() const;

private:
    PluginFormats formatList;
    // Kalibre's own LV2 hosting's lilv world (Lv2Host.h), the manager's own as JUCE's LV2
    // format is its format manager's: made with it on Linux; on the Mac, which lists no
    // LV2s, when one is first opened. None on Windows.
    std::shared_ptr<lv2::World> lv2World;
    kf::plugins::List list;
    kf::File file;
    std::map<kf::String, Blocked> reasons;        // by file; only blacklisted files
    std::map<kf::String, Traits> traits;          // by description's identifier string
    std::map<kf::String, DeviceRole> filed;       // by hand, by identifier string
    std::recursive_mutex saveLock;

    struct Result
    {
        Item item;
        bool ok = false;
        Reason reason = Reason::Crashed;
        kf::String detail;
        std::vector<kf::plugins::Description> types;
        std::vector<Traits> traits;
    };
    class Worker;
    std::unique_ptr<Worker> worker;
    class ControlsReader;
    std::unique_ptr<ControlsReader> controlsReader;
    std::function<void (std::vector<PluginControls>)> controlsDone;
    void finishControls();
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    std::mutex resultsLock;
    std::vector<Result> results;
    size_t total = 0, done = 0;
    kf::String current;
    std::vector<kf::String> newlyBlocked, uninstalled;
    int found = 0;
    Progress onProgress;

    void start (std::vector<Item>, Progress);
    void apply (const Result&);
    void finish (bool cancelled);
    void timerCallback() override;
    void loadFrom (const kf::XmlElement&);
    bool lacksTraits (const kf::String& file) const;
    bool stillInstalled (const kf::plugins::Description&);
    void importPedal();
};

} // namespace kal
