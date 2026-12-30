// The plug-in scanner (decision 0047): each plug-in is looked at in a helper
// process, so one that crashes or hangs is turned off and Kalibre carries on.
// The helper here is this test program, run again with --kalibre-scan; it
// knows a "Fake" format whose plug-ins open, crash, hang or hold nothing.
#include "Check.h"
#include "Held.h"   // a view in a window of Kalibre's own (0199 layer 7, piece 8, step c)
#include "Threads.h"
#include "Clock.h"
#include "Messages.h"
#include "MadeDevice.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "PluginManager.h"

#include <ctime>
#include <cstdlib>

using namespace kal;
using kf::String;
using kf::File;

namespace
{
std::vector<kf::String>& fakeFiles()
{
    static std::vector<kf::String> f;
    return f;
}
bool listed (const std::vector<kf::String>& l, const kf::String& s) { return std::find (l.begin(), l.end(), s) != l.end(); }
kf::String joined (std::vector<kf::String> l, const char* between)
{
    kf::String out;
    for (size_t i = 0; i < l.size(); ++i) out << (i == 0 ? "" : between) << l[i];
    return out;
}

// Fake plug-ins taken off the computer since they were scanned (0186).
std::vector<kf::String>& uninstalledFiles()
{
    static std::vector<kf::String> f;
    return f;
}

// What a fake plug-in is when it's opened: "Riffer" sends MIDI and has
// outputs (an instrument that only sends MIDI); "Arp" sends MIDI and has none.
// A knob as a hosted plug-in has one (the report reads its name and unit, 0104).
struct FakeKnob : public kf::plugins::PluginParameter
{
    FakeKnob (const char* n, const char* u) : PluginParameter (n, 0, n, attributes (u)) {}
    static Attributes attributes (const char* unit) { Attributes a; a.label = unit; return a; }
    float getValue() const override { return value; }
    void setValue (float v) override { value = v; }
    float getDefaultValue() const override { return 0.5f; }
    float value = 0.5f;
};

} // namespace

// When a Painter's window and the Painter itself were deleted, and in which
// message (0138: a plug-in let go of with its window crashed the Mac).
std::uint32_t painterWindowGone = 0, painterGone = 0;
int painterWindowGoneIn = -1, painterGoneIn = -1;
int messageNumber = 0;   // counted by the tests as they turn the message loop

namespace
{
// One of Kalibre's own plug-ins (0199 layer 7, piece 5c, step 4, part 3: a format gives
// Kalibre's own devices), answering as the JUCE one did.
struct FakeInstance : public kf::plugins::Plugin
{
    ~FakeInstance() override
    {
        if (desc.name == "Painter") { painterGone = kf::time::msCounter(); painterGoneIn = messageNumber; }
    }
    FakeInstance (kf::plugins::Description d, int outs) : desc (std::move (d)), outputs (outs)
    {
        // "Knobs": the names a synth's controls have, Serum's and Sylenth1's among them.
        if (desc.name == "Knobs")
        {
            kf::plugins::ParameterGroup tree;
            for (auto [n, u] : { std::pair { "MasterVol", "dB" }, { "A Octave", "" }, { "Fil Cutoff", "Hz" }, { "Note A1", "" },
                                 { "Env1 Atk", "ms" }, { "Spread", "ct" }, { "Next Patch", "" } })
                tree.add (std::make_unique<FakeKnob> (n, u));
            setParameterTree (std::move (tree));
        }
    }
    kf::plugins::Description describePlugin() const override { return desc; }
    kf::String getName() const override { return desc.name; }
    Layout layout() const override
    {
        Layout l;
        l.inputs = 0;
        l.outputs = outputs;
        l.outputOnAtFirst = outputs == 2;
        return l;
    }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    // "Painter" has a window of its own (its picture is taken, 0138): blue, a light square in it.
    struct PainterEditor : public DevicePanel
    {
        explicit PainterEditor (DeviceInstance& p) : DevicePanel (p) { setSize (320, 200); }
        ~PainterEditor() override { painterWindowGone = kf::time::msCounter(); painterWindowGoneIn = messageNumber; }
        void paint (kf::draw::Canvas& g) override   // a view of Kalibre's own (an API move)
        {
            g.setColour (kf::draw::Colour (0xff2a7fd4));
            g.fillAll();
            g.setColour (kf::draw::Colour (0xfff0e0a0));
            g.fillRect (getLocalBounds().reduced (100, 60).toFloat());
        }
    };
    // "Kontakt Test" has one too, to load an .nki into (0187).
    bool hasWindow() const override { return desc.name == "Painter" || desc.name == "Kontakt Test"; }
    // And keeps the settings it's given, as Kontakt does (0240): "empty" until then.
    std::vector<std::uint8_t> getState() const override { return { settings.begin(), settings.end() }; }
    void setState (const std::uint8_t* d, std::size_t n) override { settings.assign (d, d + n); }
    std::string settings = "empty";
    kf::plugins::Description desc;
    int outputs;
};

// Kalibre's own format interface (0199 layer 7, piece 5c: JUCE's AudioPluginFormat gone).
struct FakeFormat : public PluginFormat
{
    kf::String getName() const override { return "Fake"; }
    std::vector<kf::String> findAll() override
    {
        std::vector<kf::String> out;
        for (auto& f : fakeFiles()) out.push_back (f);
        return out;
    }
    std::vector<kf::plugins::Description> describe (const kf::String& file) override
    {
        const auto& id = file;
        std::vector<kf::plugins::Description> out;
        if (id == "fake:crash") std::abort();
        if (id == "fake:hang") for (;;) kf::Thread::sleep (1000);
        if (id.startsWith ("fake:ok:"))
        {
            kf::plugins::Description d;
            d.name = id.fromLastOccurrenceOf (":", false, false);
            d.manufacturerName = "Tests";
            d.pluginFormatName = "Fake";
            d.fileOrIdentifier = id;
            d.uniqueId = d.deprecatedUid = d.name.hashCode();
            d.isInstrument = true;
            d.numOutputChannels = 2;
            out.push_back (d);
        }
        return out;
    }
    kf::String nameOf (const kf::String& id) override { return id.fromLastOccurrenceOf (":", false, false); }
    bool stillExists (const kf::plugins::Description& d) override { return ! listed (uninstalledFiles(), d.fileOrIdentifier); }
    std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& own, double, int, kf::String& error) override
    {
        const auto& d = own;
        if (d.name == "Riffer") return std::make_unique<DeviceInstance> (std::make_unique<FakeInstance> (d, 2));
        if (d.name == "Arp") return std::make_unique<DeviceInstance> (std::make_unique<FakeInstance> (d, 0));
        if (d.name == "Knobs" || d.name == "Painter" || d.name == "Kontakt Test" || d.name == "SINE Player") return std::make_unique<DeviceInstance> (std::make_unique<FakeInstance> (d, 2));
        error = "Fake plug-ins don't make sound.";
        return nullptr;
    }
};

// While one of these tests' scans is started, the plug-ins installed on this computer aren't
// found: a musician's two hundred took longer than the test's minute, each opened. The
// Mac's own Audio Units still are. Everything else is as the format it stands for says.
bool leaveInstalledOut = false;
struct WithoutInstalled : public PluginFormat
{
    explicit WithoutInstalled (std::unique_ptr<PluginFormat> f) : real (std::move (f)) {}
    kf::String getName() const override { return real->getName(); }
    std::vector<kf::String> findAll() override
    {
        if (! leaveInstalledOut) return real->findAll();
        std::vector<kf::String> out;
        if (getName() == "AudioUnit")
            for (auto& id : real->findAll()) if (id.endsWith (",appl")) out.push_back (id);
        return out;
    }
    std::vector<kf::plugins::Description> describe (const kf::String& file) override { return real->describe (file); }
    bool needsRescanning (const kf::plugins::Description& d) override { return real->needsRescanning (d); }
    bool stillExists (const kf::plugins::Description& d) override { return real->stillExists (d); }
    kf::String nameOf (const kf::String& file) override { return real->nameOf (file); }
    std::unique_ptr<DeviceInstance> create (const kf::plugins::Description& d, double rate, int block, kf::String& error) override { return real->create (d, rate, block, error); }
    std::unique_ptr<PluginFormat> real;
};

File freshFolder (const String& name)
{
    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("KalibreTests").getChildFile (name);
    f.deleteRecursively();
    f.createDirectory();
    return f;
}

// Runs a scan to the end, the message loop turning, and returns its summary.
String waitFor (PluginManager& pm, std::function<void (PluginManager::Progress)> begin)
{
    bool finished = false;
    String summary;
    leaveInstalledOut = true;   // what to look at is found as the scan starts
    begin ([&] (float p, const kf::String& what) { if (p >= 1.0f) { finished = true; summary = what; } });
    leaveInstalledOut = false;
    const auto until = kf::time::msCounter() + 300000;   // a crowded computer opens each helper slowly; it goes on as soon as it's done
    while (! finished && kf::time::msCounter() < until)
        kf::messages::runDispatchLoopUntil (20);
    CHECK (finished);
    return summary;
}

// Only the fake format's: on the Mac, Apple's own Audio Units are scanned too.
int fakeTypes (PluginManager& pm)
{
    int n = 0;
    for (auto& d : pm.known().getTypes()) n += d.pluginFormatName == "Fake" ? 1 : 0;
    return n;
}

size_t fakeBlocked (PluginManager& pm)
{
    size_t n = 0;
    for (auto& b : pm.blocked()) n += b.format == "Fake" ? 1 : 0;
    return n;
}

const PluginManager::Blocked* find (const std::vector<PluginManager::Blocked>& all, const String& file)
{
    for (auto& b : all) if (b.file == file) return &b;
    return nullptr;
}
} // namespace

// Before every test (TestAppMain.cpp): no fake plug-ins left on the computer by the
// test before, so a later test's scan sees only the real ones (0199 layer 7: the
// Random Settings Report's three were seen by the manager's comparison with JUCE's).
void forgetTestPlugins()
{
    fakeFiles().clear();
    uninstalledFiles().clear();
}

void installTestFormats()
{
    PluginManager::extraFormats() = [] (PluginFormats& formats)
    {
        for (auto& f : formats) f = std::make_unique<WithoutInstalled> (std::move (f));
        formats.push_back (std::make_unique<FakeFormat>());
    };
    // The fake plug-ins' windows, as their JUCE ones were made.
    DeviceInstance::setPanel<FakeInstance> ([] (DeviceInstance& held, FakeInstance&) -> DevicePanel* { return new FakeInstance::PainterEditor (held); });
}

TEST ("plug-ins: one that crashes, hangs or holds nothing is turned off with its reason, and the scan carries on")
{
    const auto folder = freshFolder ("scan");
    fakeFiles() = { "fake:ok:Good Synth", "fake:crash", "fake:hang", "fake:empty", "fake:ok:Second Synth" };
    PluginManager pm (folder);
    pm.timeoutMs = 3000;
    const auto summary = waitFor (pm, [&] (auto p) { pm.scan (p); });

    // Kalibre is still here, and found the two that open.
    CHECK_EQ (fakeTypes (pm), 2);
   #if KF_MAC
    // Apple's own Audio Units, scanned the same way, open: the helper works on the Mac.
    int apple = 0;
    for (auto& d : pm.known().getTypes()) apple += d.pluginFormatName == "AudioUnit" && d.manufacturerName == "Apple" ? 1 : 0;
    CHECK (apple > 5);
   #endif
    if (fakeTypes (pm) != 2 || fakeBlocked (pm) != 3)
    {
        for (auto& b : pm.blocked()) std::printf ("  off: %s (%s): %s\n", b.file.toRawUTF8(), PluginManager::describe (b.reason).toRawUTF8(), b.detail.toRawUTF8());
        std::printf ("  helper's log:\n%s\n", pm.logFile().loadFileAsString().toRawUTF8());
    }
    CHECK (summary.contains ("crash"));
    CHECK (summary.contains ("hang"));
    const auto blocked = pm.blocked();
    CHECK_EQ (fakeBlocked (pm), size_t (3));
    if (auto* b = find (blocked, "fake:crash")) { CHECK (b->reason == PluginManager::Reason::Crashed);
       #if KF_WINDOWS
        // abort() on Windows ends the process with an exception code: "it stopped itself (0xC0000409)".
        CHECK (b->detail.contains ("0xC") || b->detail.contains ("0x8"));
       #else
        CHECK (b->detail.contains ("signal 6"));
       #endif
        if (! b->detail.contains ("signal 6")) std::printf ("    crash detail: %s\n", b->detail.toRawUTF8());
    }
    else CHECK (false);
    if (auto* b = find (blocked, "fake:hang")) CHECK (b->reason == PluginManager::Reason::TookTooLong);
    else CHECK (false);
    if (auto* b = find (blocked, "fake:empty")) CHECK (b->reason == PluginManager::Reason::WouldNotOpen);
    else CHECK (false);

    // Saved as it went: a new start knows all of it.
    PluginManager again (folder);
    CHECK_EQ (fakeTypes (again), 2);
    CHECK_EQ (fakeBlocked (again), size_t (3));
    const auto againBlocked = again.blocked();
    if (auto* b = find (againBlocked, "fake:hang")) CHECK (b->reason == PluginManager::Reason::TookTooLong);
    else CHECK (false);
}

TEST ("plug-ins: a second scan skips what's known and what's turned off")
{
    const auto folder = freshFolder ("rescan");
    fakeFiles() = { "fake:ok:Good Synth", "fake:crash" };
    PluginManager pm (folder);
    waitFor (pm, [&] (auto p) { pm.scan (p); });
    CHECK_EQ (fakeTypes (pm), 1);
    const auto started = kf::time::msCounter();
    const auto summary = waitFor (pm, [&] (auto p) { pm.scan (p); });
    CHECK (kf::time::msCounter() - started < 1000);    // no helper was run
    CHECK (! summary.contains ("Turned off"));
    CHECK_EQ (fakeTypes (pm), 1);
    CHECK_EQ (fakeBlocked (pm), size_t (1));

    // Scanned again by hand: it still crashes, and stays off.
    waitFor (pm, [&] (auto p) { pm.rescan ({ { "Fake", "fake:crash" } }, p); });
    CHECK_EQ (fakeBlocked (pm), size_t (1));
}

TEST ("plug-ins: turned off by hand, it isn't loaded or listed; turned on, it's back without a scan")
{
    const auto folder = freshFolder ("turnoff");
    fakeFiles() = { "fake:ok:Good Synth" };
    PluginManager pm (folder);
    waitFor (pm, [&] (auto p) { pm.scan (p); });
    CHECK_EQ (fakeTypes (pm), 1);
    const auto ref = PluginManager::refFor (*pm.known().getTypeForFile ("fake:ok:Good Synth"));

    pm.turnOff ("Fake", "fake:ok:Good Synth");
    CHECK_EQ (fakeTypes (pm), 0);
    kf::String error;   // Kalibre's text (an API move)
    CHECK (pm.create (ref, 48000, 512, error) == nullptr);
    CHECK (error.contains ("turned off"));
    const auto off = pm.blocked();
    if (auto* b = find (off, "fake:ok:Good Synth")) CHECK_EQ (b->types.size(), size_t (1));
    else CHECK (false);

    PluginManager reopened (folder);
    reopened.turnOn ("fake:ok:Good Synth");
    CHECK_EQ (fakeTypes (reopened), 1);
    CHECK (reopened.known().getTypeForFile ("fake:ok:Good Synth") != nullptr);
    CHECK_EQ (fakeBlocked (reopened), size_t (0));
}

TEST ("plug-ins: one uninstalled since it was scanned leaves the list as Kalibre opens and as a scan starts, turned off or not; one on a drive not connected stays (0186)")
{
    const auto folder = freshFolder ("uninstalled");
    fakeFiles() = { "fake:ok:Good Synth", "fake:ok:Old Synth", "fake:ok:Shelved", "fake:crash" };
    uninstalledFiles().clear();
    PluginManager pm (folder);
    pm.timeoutMs = 3000;
    waitFor (pm, [&] (auto p) { pm.scan (p); });
    CHECK_EQ (fakeTypes (pm), 3);
    pm.turnOff ("Fake", "fake:ok:Shelved");
    CHECK_EQ (fakeTypes (pm), 2);
    CHECK_EQ (fakeBlocked (pm), size_t (2));
   #if ! KF_WINDOWS
    // A plug-in on a drive that isn't plugged in now: away, not uninstalled.
    const String away = "/Volumes/Kalibre Test Drive Not Connected/Far Synth.vst3";
    kf::plugins::Description far = *pm.known().getTypeForFile ("fake:ok:Good Synth");
    far.name = "Far Synth";
    far.fileOrIdentifier = away;
    far.uniqueId = far.deprecatedUid = 12345;
    pm.known().addType (far);
    pm.save();
   #endif
    const int before = fakeTypes (pm);

    // Then Old Synth, Shelved (turned off by hand) and the one that crashed are uninstalled.
    fakeFiles() = { "fake:ok:Good Synth" };
    uninstalledFiles() = { "fake:ok:Old Synth", "fake:ok:Shelved", "fake:crash" };
   #if ! KF_WINDOWS
    uninstalledFiles().push_back (away);   // its format can't find it, as the drive's away
   #endif
    {
        // Kalibre opens.
        PluginManager opened (folder);
        const auto gone = opened.forgetUninstalled();
        const auto has = [&gone] (const char* n) { return std::find (gone.begin(), gone.end(), kf::String (n)) != gone.end(); };
        CHECK (has ("Old Synth"));
        CHECK (has ("Shelved"));
        CHECK (! has ("Good Synth"));
        CHECK_EQ (fakeTypes (opened), before - 1);
        CHECK (opened.known().getTypeForFile ("fake:ok:Good Synth") != nullptr);
        CHECK (opened.known().getTypeForFile ("fake:ok:Old Synth") == nullptr);
        CHECK_EQ (fakeBlocked (opened), size_t (0));
       #if ! KF_WINDOWS
        CHECK (opened.known().getTypeForFile (away) != nullptr);
       #endif
        CHECK (opened.forgetUninstalled().empty());
    }
    // Saved: the next start doesn't list them either.
    PluginManager reopened (folder);
    CHECK (reopened.known().getTypeForFile ("fake:ok:Old Synth") == nullptr);
    CHECK_EQ (fakeBlocked (reopened), size_t (0));

    // A scan forgets them too, and says so (pm still had them).
    const auto summary = waitFor (pm, [&] (auto p) { pm.scan (p); });
    CHECK (summary.contains ("No longer installed"));
    CHECK (summary.contains ("Old Synth"));
    CHECK (pm.known().getTypeForFile ("fake:ok:Old Synth") == nullptr);
    CHECK (pm.known().getTypeForFile ("fake:ok:Good Synth") != nullptr);
    CHECK_EQ (fakeBlocked (pm), size_t (0));
    uninstalledFiles().clear();
}

TEST ("plug-ins: what the old scanner left in Scanning.txt is turned off as a crash")
{
    const auto folder = freshFolder ("pedal");
    folder.getChildFile ("Scanning.txt").replaceWithText ("/Library/Audio/Plug-Ins/VST3/Crashy.vst3\n");
    PluginManager pm (folder);
    CHECK (pm.isBlocked ("/Library/Audio/Plug-Ins/VST3/Crashy.vst3"));
    CHECK (! folder.getChildFile ("Scanning.txt").exists());
    const auto all = pm.blocked();
    if (auto* b = find (all, "/Library/Audio/Plug-Ins/VST3/Crashy.vst3"))
    {
        CHECK (b->reason == PluginManager::Reason::Crashed);
        CHECK_EQ (b->format, String ("VST3"));
    }
    else CHECK (false);
}

TEST ("plug-ins: the scan opens each one; an instrument that only sends MIDI is listed as a MIDI effect too, and any can be filed by hand (0069)")
{
    const auto folder = freshFolder ("traits");
    fakeFiles() = { "fake:ok:Riffer", "fake:ok:Arp", "fake:ok:Good Synth" };
    PluginManager pm (folder);
    waitFor (pm, [&] (auto p) { pm.scan (p); });
    CHECK_EQ (fakeTypes (pm), 3);
    auto get = [&] (const char* f) { auto d = pm.known().getTypeForFile (f); return d ? *d : kf::plugins::Description(); };
    const auto riffer = get ("fake:ok:Riffer"), arp = get ("fake:ok:Arp"), synth = get ("fake:ok:Good Synth");

    // Every fake says it's an instrument; opened, Arp sends MIDI and no sound.
    CHECK (pm.roleOf (arp) == DeviceRole::MidiFx);
    CHECK (pm.roleOf (riffer) == DeviceRole::Instrument);
    CHECK (pm.sendsMidi (riffer));
    CHECK (! pm.sendsMidi (synth));
    CHECK (pm.roleOf (synth) == DeviceRole::Instrument);
    CHECK (pm.traitsOf (riffer).known);
    CHECK_EQ (pm.traitsOf (riffer).audioOuts, 2);
    CHECK_EQ (pm.needingAnotherLook(), 0);

    // Filed by hand, kept on the next start; and given back.
    pm.fileAs (riffer, DeviceRole::MidiFx);
    CHECK (pm.roleOf (riffer) == DeviceRole::MidiFx);
    PluginManager again (folder);
    CHECK (again.roleOf (riffer) == DeviceRole::MidiFx);
    CHECK (again.filedByHand (riffer));
    CHECK (again.sendsMidi (riffer));
    again.fileAs (riffer, std::nullopt);
    CHECK (again.roleOf (riffer) == DeviceRole::Instrument);

    // A list scanned before Kalibre learned this is looked at again by the next scan.
    const auto list = folder.getChildFile ("Plug-ins.xml");
    auto xml = parseXML (list);
    CHECK (xml != nullptr);
    if (! xml) return;
    xml->removeChildElement (xml->getChildByName ("KALIBRE_TRAITS"), true);
    CHECK (xml->writeTo (list));
    PluginManager old (folder);
    CHECK (old.needingAnotherLook() >= 3);     // on the Mac, Apple's own Audio Units too
    CHECK (old.roleOf (arp) == DeviceRole::Instrument);
    waitFor (old, [&] (auto p) { old.scan (p); });
    CHECK_EQ (old.needingAnotherLook(), 0);
    CHECK (old.roleOf (arp) == DeviceRole::MidiFx);
}

#include "Controller.h"
#include "Engine.h"
#include "PluginManagerView.h"
#include "PluginMenu.h"

TEST ("plug-ins: every list to choose from is in three parts, MIDI Effects, Instruments and Audio Effects, each by maker; the Plug-in Manager shows one at a time (0131)")
{
    const auto folder = freshFolder ("kinds");
    fakeFiles() = { "fake:ok:Riffer", "fake:ok:Arp", "fake:ok:Good Synth", "fake:ok:Echo" };
    PluginManager pm (folder);
    waitFor (pm, [&] (auto p) { pm.scan (p); });
    const auto echo = pm.known().getTypeForFile ("fake:ok:Echo");
    CHECK (echo != nullptr);
    if (! echo) return;
    pm.fileAs (*echo, DeviceRole::AudioFx);

    // What a menu holds: each heading, and under it the test maker's plug-ins.
    // Kalibre's own menu (0199 layer 7, piece 8): every item, as JUCE's iterator went through them.
    auto parts = [] (const kf::ui::Menu& m)
    {
        std::vector<std::pair<String, std::vector<String>>> out;
        for (auto& item : m.items())
        {
            if (item.isHeader()) { out.push_back ({ item.text, {} }); continue; }
            if (item.text == "Tests" && item.sub != nullptr && ! out.empty())
                for (auto& sub : item.sub->items()) out.back().second.push_back (sub.text.upToFirstOccurrenceOf ("  (", false, false));
        }
        return out;
    };
    DeviceRole picked = DeviceRole::Instrument;
    String pickedName;
    const auto all = pluginmenu::make (pm, { DeviceRole::MidiFx, DeviceRole::Instrument, DeviceRole::AudioFx },
                                       [&] (const kf::plugins::Description& d, DeviceRole r) { picked = r; pickedName = d.name; });
    const auto found = parts (all);
    CHECK_EQ (found.size(), (size_t) 3);
    if (found.size() == 3)
    {
        CHECK_EQ (found[0].first, String ("MIDI Effects"));
        CHECK (listed (found[0].second, "Arp") && listed (found[0].second, "Riffer"));   // Riffer sends MIDI: here too
        CHECK_EQ (found[1].first, String ("Instruments"));
        CHECK (listed (found[1].second, "Good Synth") && listed (found[1].second, "Riffer") && ! listed (found[1].second, "Arp"));
        CHECK_EQ (found[2].first, String ("Audio Effects"));
        CHECK (listed (found[2].second, "Echo") && ! listed (found[2].second, "Good Synth"));
    }
    // Only the kinds a place takes: the Container's effects.
    const auto effects = parts (pluginmenu::make (pm, { DeviceRole::AudioFx }, [] (const kf::plugins::Description&, DeviceRole) {}));
    CHECK_EQ (effects.size(), (size_t) 1);
    if (! effects.empty()) CHECK_EQ (effects[0].first, String ("Audio Effects"));
    // Choosing Riffer under MIDI Effects says it was chosen as one.
    for (auto& item : all.items())
        if (item.text == "Tests" && item.sub != nullptr)
        {
            for (auto& sub : item.sub->items())
                if (sub.text.startsWith ("Riffer") && sub.action) { sub.action(); break; }
            break;   // the first Tests is under MIDI Effects
        }
    CHECK_EQ (pickedName, String ("Riffer"));
    CHECK (picked == DeviceRole::MidiFx);

    // The Plug-in Manager: All Kinds, or one at a time.
    theme::LookAndFeel look;
    {
        Engine engine (pm);
        Controller c (engine);
        kal::testing::Held<PluginManagerView> view (c);   // in a window of Kalibre's own (0199 layer 7, piece 8)
        view.setSize (1100, 500);
        auto names = [&view]
        {
            std::vector<String> n;
            for (auto& r : view->shownRows()) if (r.format.containsIgnoreCase ("fake")) n.push_back (r.name);
            std::sort (n.begin(), n.end(), [] (const String& a, const String& b) { return a.compareIgnoreCase (b) < 0; });
            return n;
        };
        CHECK_EQ (joined (names(), ","), String ("Arp,Echo,Good Synth,Riffer"));
        auto click = [&view] (const String& text)
        {
            if (auto* b = kal::testing::findIn<theme::HouseButton> (*view, [&] (theme::HouseButton& h) { return h.getButtonText() == text; }))
            {
                b->triggerClick();
                kf::messages::runDispatchLoopUntil (20);
            }
        };
        click ("MIDI Effects");
        CHECK_EQ (joined (names(), ","), String ("Arp,Riffer"));
        click ("Instruments");
        CHECK_EQ (joined (names(), ","), String ("Good Synth,Riffer"));
        click ("Audio Effects");
        CHECK_EQ (joined (names(), ","), String ("Echo"));
        click ("All Kinds");
        CHECK_EQ ((int) names().size(), 4);
    }
}

#include "BuiltinInstruments.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Engine.h"
#include "Theme.h"

TEST ("devices: a plug-in dragged from the browser onto the rack is added to the shown track where it's dropped (0095)")
{
    theme::LookAndFeel look;
    {
        kal::PluginManager plugins;
        kal::Engine engine (plugins);
        kal::Controller c (engine);
        const auto synth = kal::DeviceInstance (std::make_unique<kal::KalibreSynth>()).getPluginDescription();   // as the engine holds them (stage 6)
        const auto sampler = kal::DeviceInstance (std::make_unique<kal::KalibreSampler>()).getPluginDescription();
        plugins.known().addType (synth);
        plugins.known().addType (sampler);
        auto indexOf = [&] (const kf::String& name)
        {
            const auto types = plugins.known().getTypes();
            for (int i = 0; i < (int) types.size(); ++i) if (types[(size_t) i].name == name) return i;
            return -1;
        };
        c.project = kal::Project();
        const kal::Id t = kal::edit::addTrack (c.project, kal::TrackKind::Track, "Keys");
        c.focusTrack = t;
        c.refresh();
        kal::testing::Held<kal::DeviceRack> rack (c);   // in a window of Kalibre's own (0199 layer 7, piece 8)
        rack.setSize (1200, 300);
        rack->rebuild();
        // A drag as Kalibre's own window hands it on (JUCE's SourceDetails before: an API move).
        auto drag = [] (const kf::String& what, float x, float y) { return kf::ui::DragItem { what, nullptr, { x, y } }; };
        CHECK (rack->interestedInDrag (drag ("plugin:" + kf::String (indexOf ("Kalibre Synth")), 600, 150)));
        CHECK (! rack->interestedInDrag (drag ("file:/a.wav", 600, 150)));
        rack->dropped (drag ("plugin:" + kf::String (indexOf ("Kalibre Synth")), 600, 150));
        CHECK_EQ (c.project.track (t)->devices.size(), (size_t) 1);
        rack->rebuild();
        // Dropped at the far left: before the synth.
        rack->dropped (drag ("plugin:" + kf::String (indexOf ("Kalibre Sampler")), 2, 150));
        const auto& devices = c.project.track (t)->devices;
        CHECK_EQ (devices.size(), (size_t) 2);
        if (devices.size() == 2)
        {
            CHECK_EQ (devices[0].plugin.name, std::string ("Kalibre Sampler"));
            CHECK_EQ (devices[1].plugin.name, std::string ("Kalibre Synth"));
        }
    }
}

TEST ("plug-ins: the Random Settings Report reads every plug-in's controls in the helper, and marks each random or kept (0104)")
{
    const auto folder = freshFolder ("controls");
    fakeFiles() = { "fake:ok:Knobs", "fake:crash", "fake:ok:Riffer" };
    PluginManager pm (folder);
    pm.timeoutMs = 5000;
    waitFor (pm, [&] (auto p) { pm.scan (p); });
    bool finished = false;
    std::vector<PluginManager::PluginControls> got;
    pm.readControls ({}, [&] (std::vector<PluginManager::PluginControls> all) { got = std::move (all); finished = true; });
    for (int i = 0; i < 3000 && ! finished; ++i) kf::messages::runDispatchLoopUntil (20);
    CHECK (finished);
    const PluginManager::PluginControls* knobs = nullptr;
    for (auto& pc : got) if (pc.type.name == "Knobs") knobs = &pc;
    CHECK (knobs != nullptr);
    if (! knobs) return;
    CHECK_EQ (knobs->controls.size(), (size_t) 7);
    std::map<String, String> verdict;
    for (auto& ctl : knobs->controls) verdict[ctl.name] = randomVerdict (ctl, knobs->type.name);
    CHECK_EQ (verdict["MasterVol"], String ("volume"));
    CHECK_EQ (verdict["A Octave"], String ("pitch"));
    CHECK_EQ (verdict["Note A1"], String ("pitch"));
    CHECK_EQ (verdict["Spread"], String ("pitch"));          // measured in cents
    CHECK_EQ (verdict["Next Patch"], String ("not sound"));
    CHECK (verdict["Fil Cutoff"].isEmpty());
    CHECK (verdict["Env1 Atk"].isEmpty());
    // The one that crashed the scan is said to be turned off, not left out.
    bool riffer = false;
    for (auto& pc : got) riffer |= pc.type.name == "Riffer" && pc.problem.isEmpty();
    CHECK (riffer);
}

TEST ("plug-ins: the Random Settings Report of a big library (300 plug-ins, 1,500 controls each) is written in seconds, not frozen (0104)")
{
    std::vector<PluginManager::PluginControls> all (300);
    for (size_t p = 0; p < all.size(); ++p)
    {
        all[p].type.name = "Synth " + String ((int) p);
        all[p].type.manufacturerName = "Maker";
        all[p].type.pluginFormatName = "VST3";
        for (int c = 0; c < 1500; ++c)
            all[p].controls.push_back ({ c % 3 == 0 ? "Osc " + String (c) + " Fine" : "Filter " + String (c) + " Cutoff", c % 7 == 0 ? "Hz" : "" });
    }
    const auto started = std::clock();   // its own work, not what else the computer is doing (on Windows, the time gone by)
    int plugins = 0, controls = 0;
    const auto text = randomReportText (all, &plugins, &controls);
    const int took = (int) ((double) (std::clock() - started) * 1000.0 / CLOCKS_PER_SEC);
    std::printf ("    %d plug-ins, %d controls, %d characters, in %d ms\n", plugins, controls, text.length(), took);
    CHECK_EQ (plugins, 300);
    CHECK_EQ (controls, 450000);
    CHECK (text.contains ("== Synth 299 (Maker, VST3) =="));
    CHECK (text.contains ("kept: pitch"));
    CHECK (text.contains ("In all: 300 plug-ins, 450000 controls"));
    CHECK (took < 60000);   // about 5 seconds unoptimised, 20 on a crowded Mac; it never ended before
}
