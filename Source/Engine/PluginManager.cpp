#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Clock.h"
#include "PluginManager.h"
#include "Messages.h"
#include "Threads.h"
#include "MessageLoop.h"
#include "PluginApart.h"
#include "Vst3Host.h"
#include "AuHost.h"
#include "LadspaHost.h"
#if ! KF_WINDOWS
 #include "Lv2Host.h"
#endif
#include "Folders.h"

#include "ClapFormat.h"
#include "MorphProcessor.h"
#include "Platform.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <cstdlib>

#if KF_WINDOWS
 #include "HelperProcess.h"   // decision 0129
#else
 #include <fcntl.h>
 #include <signal.h>
 #include <spawn.h>
 #include <sys/wait.h>
 #include <unistd.h>

extern char** environ;
#endif

namespace kal
{
// Kalibre's own text, files and XML (stage 6, 0199 layer 4); JUCE's only for
// its plug-in formats and the plug-ins they make, until they go too.
using kf::XmlElement;
using kf::parseXML;
using Description = kf::plugins::Description;

static void addOnce (std::vector<kf::String>& names, const kf::String& n)
{
    if (std::find (names.begin(), names.end(), n) == names.end()) names.push_back (n);
}

bool PluginManager::ownScanning()
{
    const char* v = std::getenv ("KALIBRE_JUCE_SCAN");
    return ! (v != nullptr && (kf::String (v).equalsIgnoreCase ("on") || kf::String (v) == "1"));
}

// A format Kalibre scans itself (0199 layer 4): VST3, Audio Units, LADSPA and LV2, unless JUCE's are asked for.
static bool scannedOwn (const kf::String& format)
{
    return PluginManager::ownScanning() && (format == "VST3" || format == "AudioUnit" || format == "LADSPA" || format == "LV2");
}

// A format's own scan, each part (an LV2 in the manager's own world, or the helper's).
static std::vector<Description> describedOwn (const kf::String& format, const kf::String& id, lv2::World* lv2World)
{
    if (format == "VST3") return vst3::describe (id);
    if (format == "LADSPA") return ladspa::describe (id);
   #if ! KF_WINDOWS
    if (format == "LV2") return lv2World != nullptr ? lv2::describe (*lv2World, id) : std::vector<Description> {};
   #else
    (void) lv2World;
   #endif
    return au::describe (id);
}

// Each format's plug-ins: files, or identifiers (an Audio Unit's).
static std::vector<kf::String> pluginsOf (juce::AudioPluginFormat& format, lv2::World* lv2World)
{
    const auto name = own (format.getName());
   #if ! KF_WINDOWS
    if (scannedOwn (name) && name == "LV2") return lv2World != nullptr ? lv2::findFiles (*lv2World) : std::vector<kf::String> {};
   #else
    (void) lv2World;
   #endif
    if (scannedOwn (name)) return name == "VST3" ? vst3::findFiles() : name == "LADSPA" ? ladspa::findFiles() : au::findIdentifiers (false);
    std::vector<kf::String> out;
    for (auto& f : format.searchPathsForPlugins (format.getDefaultLocationsToSearch(), true, false)) out.push_back (own (f));
    return out;
}

static bool needsRescanning (juce::AudioPluginFormat& format, const Description& d)
{
    const auto name = own (format.getName());
   #if ! KF_WINDOWS
    if (scannedOwn (name) && name == "LV2") return lv2::needsRescanning (d);
   #endif
    if (scannedOwn (name)) return name == "VST3" ? vst3::needsRescanning (d) : name == "LADSPA" ? ladspa::needsRescanning (d) : au::needsRescanning (d);
    return format.pluginNeedsRescanning (toJuce (d));
}

static bool stillExists (juce::AudioPluginFormat& format, const Description& d, lv2::World* lv2World)
{
    const auto name = own (format.getName());
   #if ! KF_WINDOWS
    if (scannedOwn (name) && name == "LV2") return lv2World != nullptr && lv2::stillExists (*lv2World, d);
   #else
    (void) lv2World;
   #endif
    if (scannedOwn (name)) return name == "VST3" ? vst3::stillExists (d) : name == "LADSPA" ? ladspa::stillExists (d) : au::stillExists (d);
    return format.doesPluginStillExist (toJuce (d));
}

// What to call a plug-in in messages: a file's name, or what its format says.
static kf::String nameFor (juce::AudioPluginFormat* format, const kf::String& id)
{
    if (kf::File::isAbsolutePath (id)) return kf::File (id).getFileNameWithoutExtension();
    if (format == nullptr) return id;
    if (scannedOwn (own (format->getName()))) return own (format->getName()) == "AudioUnit" ? au::nameOf (id) : id;
    return own (format->getNameOfPluginFromIdentifier (toJuce (id)));
}

static kf::File supportFolder()
{
    auto f = kf::folders::support();
    f.createDirectory();
    return f;
}

std::function<void (juce::AudioPluginFormatManager&)>& PluginManager::extraFormats()
{
    static std::function<void (juce::AudioPluginFormatManager&)> f;
    return f;
}

void PluginManager::addFormats (juce::AudioPluginFormatManager& fm)
{
    // JUCE's default formats, in its order (addDefaultFormatsToManager), LV2 on Linux only:
    // the Mac builds JUCE's LV2 hosting for the tests to hold Kalibre's own against (0199 layer 4).
   #if JUCE_PLUGINHOST_AU && KF_MAC
    fm.addFormat (std::make_unique<juce::AudioUnitPluginFormat>());
   #endif
    fm.addFormat (std::make_unique<juce::VST3PluginFormat>());
   #if JUCE_PLUGINHOST_LADSPA && KF_LINUX
    fm.addFormat (std::make_unique<juce::LADSPAPluginFormat>());
   #endif
   #if JUCE_PLUGINHOST_LV2 && KF_LINUX
    fm.addFormat (std::make_unique<juce::LV2PluginFormat>());
   #endif
    fm.addFormat (std::make_unique<clap::ClapPluginFormat>());
    if (extraFormats()) extraFormats() (fm);
}

kf::String PluginManager::describe (Reason r)
{
    switch (r)
    {
        case Reason::Crashed:      return "Crashed while being scanned";
        case Reason::TookTooLong:  return "Took too long to open";
        case Reason::WouldNotOpen: return "Wouldn't open";
        case Reason::TurnedOff:    return "Turned off by you";
    }
    return {};
}

PluginManager::PluginManager (kf::File folder)
{
    addFormats (formatManager);
   #if JUCE_PLUGINHOST_LV2 && KF_LINUX
    // Kalibre's own LV2 world, made now as JUCE's LV2 format was just made, from LV2_PATH
    // and the usual folders as they are now (0199 layer 4).
    lv2World = lv2::newWorld();
   #endif
    helper = kf::File::getSpecialLocation (kf::File::currentExecutableFile);
    if (folder == kf::File()) folder = supportFolder();
    folder.createDirectory();
    file = folder.getChildFile ("Plug-ins.xml");
    if (auto xml = parseXML (file)) loadFrom (*xml);
    importPedal();
}

PluginManager::~PluginManager()
{
    stopTimer();
    worker.reset();
    controlsReader.reset();
    save();
}

// Before scanning moved into a helper, the plug-in being scanned was written
// to Scanning.txt in case it took Kalibre down. What's left there crashed it.
void PluginManager::importPedal()
{
    const auto pedal = file.getSiblingFile ("Scanning.txt");
    if (! pedal.existsAsFile()) return;
    std::vector<kf::String> lines;
    pedal.readLines (lines);
    for (auto& l : lines)
    {
        if (l.isEmpty()) continue;
        list.addToBlacklist (l);
        Blocked b;
        b.file = l;
        b.format = l.endsWithIgnoreCase (".vst3") ? "VST3" : l.endsWithIgnoreCase (".clap") ? "CLAP" : l.startsWith ("AudioUnit:") ? "AudioUnit" : "";
        b.reason = Reason::Crashed;
        b.detail = "it closed Kalibre while being scanned";
        reasons[l] = b;
    }
    pedal.deleteFile();
    save();
}

void PluginManager::loadFrom (const XmlElement& xml)
{
    list.recreateFromXml (xml);
    reasons.clear();
    if (auto* problems = xml.getChildByName ("KALIBRE_BLOCKED"))
        for (auto* e : problems->getChildIterator())
        {
            Blocked b;
            b.file = e->getStringAttribute ("file");
            b.format = e->getStringAttribute ("format");
            b.reason = (Reason) std::clamp (e->getIntAttribute ("reason"), 0, 3);
            b.detail = e->getStringAttribute ("detail");
            for (auto* t : e->getChildWithTagNameIterator ("PLUGIN"))
            {
                Description d;
                if (d.loadFromXml (*t)) b.types.push_back (d);
            }
            if (b.file.isNotEmpty()) reasons[b.file] = b;
        }
    traits.clear();
    if (auto* t = xml.getChildByName ("KALIBRE_TRAITS"))
        for (auto* e : t->getChildIterator())
        {
            Traits x;
            x.known = e->getBoolAttribute ("known");
            x.sendsMidi = e->getBoolAttribute ("sendsMidi");
            x.midiEffect = e->getBoolAttribute ("midiEffect");
            x.audioIns = e->getIntAttribute ("audioIns");
            x.audioOuts = e->getIntAttribute ("audioOuts");
            traits[e->getStringAttribute ("id")] = x;
        }
    filed.clear();
    if (auto* f = xml.getChildByName ("KALIBRE_FILED"))
        for (auto* e : f->getChildIterator())
            filed[e->getStringAttribute ("id")] = (DeviceRole) std::clamp (e->getIntAttribute ("role"), 0, 2);
}

void PluginManager::save()
{
    const std::lock_guard<std::recursive_mutex> hold (saveLock);
    auto xml = list.createXml();
    if (! xml) return;
    auto* problems = xml->createNewChildElement ("KALIBRE_BLOCKED");
    for (auto& [f, b] : reasons)
    {
        if (! list.isBlacklisted (own (f))) continue;
        auto* e = problems->createNewChildElement ("FILE");
        e->setAttribute ("file", b.file);
        e->setAttribute ("format", b.format);
        e->setAttribute ("reason", (int) b.reason);
        e->setAttribute ("detail", b.detail);
        for (auto& d : b.types)
            if (auto t = d.createXml()) e->addChildElement (t.release());
    }
    auto* t = xml->createNewChildElement ("KALIBRE_TRAITS");
    for (auto& [id, x] : traits)
    {
        auto* e = t->createNewChildElement ("PLUGIN");
        e->setAttribute ("id", id);
        e->setAttribute ("known", x.known);
        e->setAttribute ("sendsMidi", x.sendsMidi);
        e->setAttribute ("midiEffect", x.midiEffect);
        e->setAttribute ("audioIns", x.audioIns);
        e->setAttribute ("audioOuts", x.audioOuts);
    }
    auto* f = xml->createNewChildElement ("KALIBRE_FILED");
    for (auto& [id, role] : filed)
    {
        auto* e = f->createNewChildElement ("PLUGIN");
        e->setAttribute ("id", id);
        e->setAttribute ("role", (int) role);
    }
    // Written beside and moved over, so a crash mid-write can't lose the list.
    const auto temp = file.getSiblingFile (file.getFileName() + ".part");
    if (xml->writeTo (temp)) temp.moveFileTo (file);
}

std::vector<PluginManager::Blocked> PluginManager::blocked() const
{
    std::vector<Blocked> out;
    for (auto& f : list.getBlacklistedFiles())
    {
        auto it = reasons.find (f);
        if (it != reasons.end()) { out.push_back (it->second); continue; }
        Blocked b;
        b.file = f;
        b.reason = Reason::Crashed;
        out.push_back (b);
    }
    return out;
}

static void removeTypesOf (kf::plugins::List& list, const kf::String& file)
{
    for (auto& d : list.getTypes())
        if (d.fileOrIdentifier == file) list.removeType (d);
}

void PluginManager::turnOff (const kf::String& format, const kf::String& f)
{
    Blocked b;
    b.file = f;
    b.format = format;
    b.reason = Reason::TurnedOff;
    for (auto& d : list.getTypes())
        if (d.fileOrIdentifier == f) b.types.push_back (d);
    if (auto it = reasons.find (f); it != reasons.end() && b.types.empty()) b.types = it->second.types;
    removeTypesOf (list, f);
    reasons[f] = b;
    list.addToBlacklist (f);
    save();
}

void PluginManager::turnOn (const kf::String& f)
{
    auto it = reasons.find (f);
    if (it != reasons.end())
        for (auto& d : it->second.types) list.addType (d);
    reasons.erase (f);
    list.removeFromBlacklist (f);
    save();
}

void PluginManager::forget (const kf::String& f)
{
    removeTypesOf (list, f);
    reasons.erase (f);
    list.removeFromBlacklist (f);
    save();
}

//==============================================================================
// On a drive that isn't connected now: /Volumes/Samples on the Mac, E:\ on Windows,
// /media/<user>/Samples on Linux. Its plug-ins aren't uninstalled, only away (0186).
static bool onAbsentDrive (const kf::String& path)
{
    if (! kf::File::isAbsolutePath (path)) return false;
   #if KF_WINDOWS
    if (path.length() >= 3 && path[1] == ':') return ! kf::File (path.substring (0, 3)).isDirectory();
    if (path.startsWith ("\\\\"))   // a share: \\server\share
    {
        const auto parts = kf::fromTokens (path.substring (2), "\\", "");
        return parts.size() >= 2 && ! kf::File ("\\\\" + parts[0] + "\\" + parts[1]).isDirectory();
    }
    return false;
   #else
    for (auto [mounts, depth] : { std::pair { "/Volumes/", 1 }, { "/media/", 2 }, { "/run/media/", 2 }, { "/mnt/", 1 } })
    {
        if (! path.startsWith (mounts)) continue;
        auto drive = kf::File (mounts);
        const auto rest = kf::fromTokens (path.substring ((int) std::strlen (mounts)), "/", "");
        for (int i = 0; i < depth && i < (int) rest.size(); ++i) drive = drive.getChildFile (rest[(size_t) i]);
        return ! drive.isDirectory();
    }
    return false;
   #endif
}

bool PluginManager::stillInstalled (const Description& d)
{
    if (d.fileOrIdentifier.isEmpty() || onAbsentDrive (d.fileOrIdentifier)) return true;
    for (auto* format : formatManager.getFormats())
        if (own (format->getName()) == d.pluginFormatName)
            return stillExists (*format, d, lv2World.get());
    // A format Kalibre doesn't know (its own devices among them): only a file can be looked for.
    return ! kf::File::isAbsolutePath (d.fileOrIdentifier) || kf::File (d.fileOrIdentifier).exists();
}

std::vector<kf::String> PluginManager::forgetUninstalled()
{
    std::vector<kf::String> gone;
    for (auto& d : list.getTypes())
        if (d.pluginFormatName != "Kalibre" && ! stillInstalled (d))
        {
            list.removeType (d);
            addOnce (gone, d.name);
        }
    // Turned off, crashed or turned off by hand: gone from the Plug-in Manager too.
    const auto off = list.getBlacklistedFiles();   // a copy: it changes as they're forgotten
    for (auto& f : off)
    {
        // What it held, if it was turned off by hand: its name, without asking the plug-in.
        Description d;
        d.fileOrIdentifier = f;
        d.name = nameFor (nullptr, f);
        if (auto it = reasons.find (f); it != reasons.end())
        {
            if (! it->second.types.empty()) d = it->second.types.front();
            if (it->second.format.isNotEmpty()) d.pluginFormatName = it->second.format;
        }
        const auto name = d.name;
        if (stillInstalled (d)) continue;
        reasons.erase (f);
        list.removeFromBlacklist (f);
        addOnce (gone, name);
    }
    if (! gone.empty()) save();
    return gone;
}

//==============================================================================
namespace
{
struct Outcome
{
    enum How { Exited, Signalled, TimedOut, Cancelled, CouldNotStart } how = CouldNotStart;
    std::int64_t code = 0;   // a signal, or on Windows the crash's exception code
};

// Runs the helper and waits for it, without a shell, its output thrown away.
Outcome runHelper (const kf::File& exe, const std::vector<kf::String>& args, const kf::File& log, int timeoutMs, kf::Thread& thread)
{
   #if KF_WINDOWS
    std::vector<std::string> a;
    for (auto& s : args) a.push_back (s.toStdString());
    const auto r = helper::run (exe.getFullPathName().toStdString(), a, log.getFullPathName().toStdString(), timeoutMs,
                                [&thread] { return thread.threadShouldExit(); });
    switch (r.how)
    {
        case helper::Result::Exited:        return { Outcome::Exited, (std::int64_t) r.code };
        case helper::Result::Crashed:       return { Outcome::Signalled, (std::int64_t) r.code };
        case helper::Result::TimedOut:      return { Outcome::TimedOut, 0 };
        case helper::Result::Cancelled:     return { Outcome::Cancelled, 0 };
        case helper::Result::CouldNotStart: break;
    }
    return { Outcome::CouldNotStart, (std::int64_t) r.code };
   #else
    std::vector<std::string> strings { exe.getFullPathName().toStdString() };
    for (auto& a : args) strings.push_back (a.toStdString());
    std::vector<char*> argv;
    for (auto& s : strings) argv.push_back (s.data());
    argv.push_back (nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init (&actions);
    posix_spawn_file_actions_addopen (&actions, STDOUT_FILENO, "/dev/null", O_WRONLY, 0);
    // What the helper says goes to a log beside the list, for when something goes wrong.
    const auto logPath = log.getFullPathName().toStdString();
    posix_spawn_file_actions_addopen (&actions, STDERR_FILENO, logPath.c_str(), O_WRONLY | O_CREAT | O_APPEND, 0644);
    pid_t pid = 0;
    const int rc = posix_spawn (&pid, strings[0].c_str(), &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy (&actions);
    if (rc != 0) return { Outcome::CouldNotStart, rc };

    const auto started = std::chrono::steady_clock::now();
    for (;;)
    {
        int status = 0;
        const pid_t r = waitpid (pid, &status, WNOHANG);
        if (r == pid)
        {
            if (WIFSIGNALED (status)) return { Outcome::Signalled, WTERMSIG (status) };
            return { Outcome::Exited, WIFEXITED (status) ? WEXITSTATUS (status) : -1 };
        }
        if (r < 0 && errno != EINTR) return { Outcome::Exited, -1 };
        const bool stop = thread.threadShouldExit();
        if (stop || std::chrono::steady_clock::now() - started > std::chrono::milliseconds (timeoutMs))
        {
            ::kill (pid, SIGKILL);
            while (waitpid (pid, &status, 0) < 0 && errno == EINTR) {}
            return { stop ? Outcome::Cancelled : Outcome::TimedOut, 0 };
        }
        kf::Thread::sleep (15);
    }
   #endif
}

kf::String signalName (std::int64_t sig)
{
   #if KF_WINDOWS
    return helper::crashName ((unsigned long) sig);
   #else
    switch (sig)
    {
        case SIGABRT: return "it aborted, signal 6";
        case SIGSEGV: return "a bad memory access, signal 11";
        case SIGBUS:  return "a bad memory access, signal 10";
        case SIGILL:  return "an illegal instruction, signal 4";
        case SIGTRAP: return "a trap, signal 5";
        case SIGKILL: return "it was killed, signal 9";
        default:      return "signal " + kf::String ((long long) sig);
    }
   #endif
}
} // namespace

class PluginManager::Worker : public kf::Thread
{
public:
    Worker (PluginManager& o, std::vector<Item> i) : Thread ("Kalibre plug-in scan"), owner (o), items (std::move (i)) {}
    ~Worker() override { stopThread (10000); }

    void run() override
    {
        const auto exe = owner.helper;
        const auto log = owner.logFile();
        if (log.getSize() > 1024 * 1024) log.deleteFile();
        const int timeout = owner.timeoutMs;
        for (auto& item : items)
        {
            if (threadShouldExit()) return;
            {
                std::lock_guard<std::mutex> l (owner.resultsLock);
                owner.current = item.format + ": " + item.name;
            }
            const auto out = kf::File::getSpecialLocation (kf::File::tempDirectory).getNonexistentChildFile ("Kalibre scan", ".xml", false);
            const auto how = runHelper (exe, { PluginManager::workerFlag, item.format, item.file, out.getFullPathName() }, log, timeout, *this);
            if (how.how == Outcome::Cancelled) { out.deleteFile(); return; }
            if (how.how == Outcome::CouldNotStart) { helperFailed = true; return; }

            Result r;
            r.item = item;
            auto xml = parseXML (out);
            out.deleteFile();
            if (xml && xml->hasTagName ("KALIBRE_SCAN"))
            {
                for (auto* e : xml->getChildWithTagNameIterator ("PLUGIN"))
                {
                    Description d;
                    if (! d.loadFromXml (*e)) continue;
                    r.types.push_back (d);
                    Traits t;
                    t.known = e->getBoolAttribute ("kalibreKnown");
                    t.sendsMidi = e->getBoolAttribute ("kalibreSendsMidi");
                    t.midiEffect = e->getBoolAttribute ("kalibreMidiEffect");
                    t.audioIns = e->getIntAttribute ("kalibreAudioIns");
                    t.audioOuts = e->getIntAttribute ("kalibreAudioOuts");
                    r.traits.push_back (t);
                }
                r.ok = ! r.types.empty();
                r.reason = Reason::WouldNotOpen;
                r.detail = xml->getStringAttribute ("error");
            }
            else if (how.how == Outcome::TimedOut)
            {
                r.reason = Reason::TookTooLong;
                r.detail = "still opening after " + kf::String (timeout / 1000) + " seconds";
            }
            else
            {
                r.reason = Reason::Crashed;
                r.detail = how.how == Outcome::Signalled ? signalName (how.code)
                                                         : "it quit with code " + kf::String ((long long) how.code);
            }
            std::lock_guard<std::mutex> l (owner.resultsLock);
            owner.results.push_back (std::move (r));
        }
    }

    PluginManager& owner;
    std::vector<Item> items;
    std::atomic<bool> helperFailed { false };
};

//==============================================================================
std::vector<PluginManager::Control> PluginManager::controlsOf (juce::AudioProcessor& p)
{
    std::vector<Control> out;
    auto* bypass = dynamic_cast<juce::AudioPluginInstance*> (&p) ? static_cast<juce::AudioPluginInstance&> (p).getBypassParameter() : nullptr;
    for (auto* prm : p.getParameters())
    {
        Control c;
        c.name = own (prm->getName (100));
        c.unit = own (prm->getLabel());
        c.category = (int) prm->getCategory();
        c.automatable = prm->isAutomatable();
        c.meta = prm->isMetaParameter();
        c.bypass = prm == bypass;
        out.push_back (c);
    }
    return out;
}

class PluginManager::ControlsReader : public kf::Thread
{
public:
    ControlsReader (PluginManager& o, std::vector<Item> i, Progress p)
        : Thread ("Kalibre plug-in controls"), owner (o), items (std::move (i)), progress (std::move (p)), alive (o.alive) {}
    ~ControlsReader() override { stopThread (10000); }

    void run() override
    {
        const auto exe = owner.helper;
        const auto log = owner.logFile();
        for (size_t n = 0; n < items.size(); ++n)
        {
            if (threadShouldExit()) return;
            const auto& item = items[n];
            tell ((float) n / (float) std::max<size_t> (1, items.size()), item.name);
            const auto out = kf::File::getSpecialLocation (kf::File::tempDirectory).getNonexistentChildFile ("Kalibre controls", ".xml", false);
            const auto how = runHelper (exe, { PluginManager::workerFlag, item.format, item.file, out.getFullPathName(), "controls" },
                                        log, owner.timeoutMs, *this);
            if (how.how == Outcome::Cancelled) { out.deleteFile(); return; }
            auto xml = parseXML (out);
            out.deleteFile();
            FileResult r;
            r.file = item.file;
            if (xml && xml->hasTagName ("KALIBRE_SCAN"))
                for (auto* e : xml->getChildWithTagNameIterator ("PLUGIN"))
                {
                    PluginControls pc;
                    if (! pc.type.loadFromXml (*e)) continue;
                    for (auto* x : e->getChildWithTagNameIterator ("KALIBRE_CONTROL"))
                        pc.controls.push_back ({ x->getStringAttribute ("name"), x->getStringAttribute ("unit"), x->getIntAttribute ("category"),
                                                 x->getBoolAttribute ("automatable", true), x->getBoolAttribute ("meta"), x->getBoolAttribute ("bypass") });
                    if (! e->getBoolAttribute ("kalibreKnown")) pc.problem = "it wouldn't open";
                    r.found.push_back (std::move (pc));
                }
            if (r.found.empty())
                r.problem = how.how == Outcome::TimedOut ? "it was still opening after " + kf::String (owner.timeoutMs / 1000) + " seconds"
                          : how.how == Outcome::Signalled ? "it crashed (" + signalName (how.code) + ")"
                          : "it wouldn't open";
            results.push_back (std::move (r));
        }
        tell (1.0f, {});
        kf::messages::post ([a = std::weak_ptr<bool> (alive), &o = owner] { if (a.lock()) o.finishControls(); });
    }

    void tell (float p, const kf::String& what)
    {
        kf::messages::post ([a = std::weak_ptr<bool> (alive), cb = progress, p, what] { if (a.lock() && cb) cb (p, what); });
    }

    PluginManager& owner;
    std::vector<Item> items;
    Progress progress;
    std::shared_ptr<bool> alive;
    struct FileResult { kf::String file; std::vector<PluginControls> found; kf::String problem; };
    std::vector<FileResult> results;
};

void PluginManager::readControls (Progress progress, std::function<void (std::vector<PluginControls>)> done)
{
    if (controlsReader != nullptr) return;
    controlsDone = std::move (done);
    std::vector<Item> items;
    for (auto& d : list.getTypes())
    {
        if (d.pluginFormatName == "Kalibre" || list.isBlacklisted (d.fileOrIdentifier)) continue;
        if (std::none_of (items.begin(), items.end(), [&] (const Item& i) { return i.file == d.fileOrIdentifier; }))
            items.push_back ({ d.pluginFormatName, d.fileOrIdentifier, d.name });
    }
    controlsReader = std::make_unique<ControlsReader> (*this, std::move (items), std::move (progress));
    controlsReader->startThread();
}

void PluginManager::finishControls()
{
    if (! controlsReader) return;
    controlsReader->stopThread (10000);
    auto results = std::move (controlsReader->results);
    controlsReader.reset();
    std::vector<PluginControls> out;
    for (auto& d : list.getTypes())
    {
        PluginControls pc;
        pc.type = d;
        if (d.pluginFormatName == "Kalibre")
        {
            // Kalibre's own devices: read here, they can't crash it.
            kf::String error;
            if (auto inst = create (refFor (d), 48000.0, 512, error)) pc.controls = controlsOf (*inst);
            else pc.problem = error.isNotEmpty() ? error : kf::String ("it wouldn't open");
        }
        else if (list.isBlacklisted (d.fileOrIdentifier)) pc.problem = "it's turned off";
        else
        {
            pc.problem = "it wasn't read";
            for (auto& r : results)
                if (r.file == d.fileOrIdentifier)
                {
                    pc.problem = r.problem;
                    for (auto& f : r.found)
                        if (f.type.isDuplicateOf (d) || f.type.name == d.name) { pc.controls = f.controls; pc.problem = f.problem; break; }
                }
        }
        out.push_back (std::move (pc));
    }
    if (auto cb = std::move (controlsDone)) cb (std::move (out));
}

int PluginManager::runWorker (int argc, char* argv[])
{
    if (argc < 5) return 2;
    useJuceMessageLoop();   // kf's messages, here too (0194, layer 6)
    const bool readingControls = argc > 5 && kf::String::fromUTF8 (argv[5]) == "controls";   // the Random Settings Report (0104)
    const kf::String format = kf::String::fromUTF8 (argv[2]);
    const kf::String id = kf::String::fromUTF8 (argv[3]);
    const kf::File out (kf::String::fromUTF8 (argv[4]));
    auto say = [&] (const kf::String& what)
    {
        std::fprintf (stderr, "%s  %s: %s\n", kf::Time::now().toString (true, true).toRawUTF8(), id.toRawUTF8(), what.toRawUTF8());
        std::fflush (stderr);
    };
    say ("looking at it (" + format + ")");

    juce::ScopedJuceInitialiser_GUI gui;
   #if KF_MAC
    juce::Process::setDockIconVisible (false);
   #endif
    juce::AudioPluginFormatManager fm;
    addFormats (fm);
    // Kalibre's own LV2 world made with JUCE's LV2 format, as in the manager.
    std::shared_ptr<lv2::World> lv2World;
   #if JUCE_PLUGINHOST_LV2 && KF_LINUX
    lv2World = lv2::newWorld();
   #endif
    XmlElement xml ("KALIBRE_SCAN");
    auto writeOut = [&]
    {
        const auto part = out.getSiblingFile (out.getFileName() + ".part");
        if (! (xml.writeTo (part) && part.moveFileTo (out))) { say ("couldn't write " + out.getFullPathName()); std::_Exit (3); }
    };
    bool known = false;
    for (auto* f : fm.getFormats())
        if (own (f->getName()) == format)
        {
            known = true;
            juce::OwnedArray<juce::PluginDescription> found;
            if (scannedOwn (format))
                for (auto& d : describedOwn (format, id, lv2World.get())) found.add (new juce::PluginDescription (toJuce (d)));
            else
                f->findAllTypesForFile (found, toJuce (id));
            for (auto* d : found)
                xml.addChildElement (own (*d).createXml().release());
            say ("found " + kf::String (found.size()));
            // Written now, so a plug-in that crashes as it's opened below is
            // still listed, as it was before Kalibre opened them.
            writeOut();
            // Then each is opened, to learn what its description doesn't say:
            // whether it sends MIDI (Riffer, an instrument that only sends
            // MIDI, is a MIDI effect), and its real channels (a VST3's
            // description has none, decision 0058).
            int i = 0;
            for (auto* d : found)
            {
                auto* e = xml.getChildElement (i++);
                if (e == nullptr) break;
                juce::String error;
                auto p = fm.createPluginInstance (*d, 48000.0, 512, error);
                if (! p) { say ("couldn't open " + own (d->name) + " to learn more: " + own (error)); continue; }
                e->setAttribute ("kalibreKnown", true);
                e->setAttribute ("kalibreSendsMidi", p->producesMidi());
                e->setAttribute ("kalibreMidiEffect", p->isMidiEffect());
                e->setAttribute ("kalibreAudioIns", p->getTotalNumInputChannels());
                e->setAttribute ("kalibreAudioOuts", p->getTotalNumOutputChannels());
                if (readingControls)
                    for (auto& ctl : controlsOf (*p))
                    {
                        auto* x = e->createNewChildElement ("KALIBRE_CONTROL");
                        x->setAttribute ("name", ctl.name);
                        x->setAttribute ("unit", ctl.unit);
                        x->setAttribute ("category", ctl.category);
                        x->setAttribute ("automatable", ctl.automatable);
                        x->setAttribute ("meta", ctl.meta);
                        x->setAttribute ("bypass", ctl.bypass);
                    }
                say (own (d->name) + (p->producesMidi() ? " sends MIDI" : " sends no MIDI") + ", "
                     + kf::String (p->getTotalNumInputChannels()) + " in, " + kf::String (p->getTotalNumOutputChannels()) + " out");
                writeOut();
            }
        }
    if (! known)
    {
        say ("no format called " + format);
        xml.setAttribute ("error", "Kalibre has no format called " + format);
    }
    writeOut();
    // Gone at once: some plug-ins crash or hang as they're unloaded, and
    // what they held has been written down.
    std::_Exit (0);
}

//==============================================================================
void PluginManager::scan (Progress progress)
{
    if (worker) return;
    // What's been uninstalled goes first (0186): a scan only ever added before.
    auto gone = forgetUninstalled();
    start (wouldScan(), std::move (progress));
    uninstalled = std::move (gone);
}

std::vector<PluginManager::Item> PluginManager::wouldScan() const
{
    std::vector<Item> items;
    for (auto* format : formatManager.getFormats())
    {
        if (! format->canScanForPlugins()) continue;
        for (auto& id : pluginsOf (*format, lv2World.get()))
        {
            if (isBlocked (id)) continue;
            // Up to date, and looked at since Kalibre learned what plug-ins send (0069).
            const auto needsAnotherLook = [format] (const Description& d) { return needsRescanning (*format, d); };
            if (list.isListingUpToDate (id, needsAnotherLook) && ! lacksTraits (id)) continue;
            items.push_back ({ own (format->getName()), id, nameFor (format, id) });
        }
    }
    return items;
}

void PluginManager::rescan (const std::vector<std::pair<kf::String, kf::String>>& files, Progress progress)
{
    if (worker) return;
    std::vector<Item> items;
    for (auto& [format, f] : files)
    {
        juce::AudioPluginFormat* fmt = nullptr;
        for (auto* x : formatManager.getFormats())
            if (own (x->getName()) == format) fmt = x;
        items.push_back ({ format, f, nameFor (fmt, f) });
    }
    start (std::move (items), std::move (progress));
}

void PluginManager::start (std::vector<Item> items, Progress progress)
{
    onProgress = std::move (progress);
    total = items.size();
    done = 0;
    found = 0;
    newlyBlocked.clear();
    uninstalled.clear();
    current = {};
    results.clear();
    worker = std::make_unique<Worker> (*this, std::move (items));
    worker->startThread();
    startTimer (50);
}

void PluginManager::cancelScan()
{
    if (! worker) return;
    worker->signalThreadShouldExit();
    worker->stopThread (10000);
    timerCallback();
    finish (true);
}

void PluginManager::apply (const Result& r)
{
    removeTypesOf (list, r.item.file);
    if (r.ok)
    {
        for (size_t i = 0; i < r.types.size(); ++i)
        {
            list.addType (r.types[i]);
            // Even one that couldn't be opened is marked, so it isn't scanned again and again.
            traits[r.types[i].createIdentifierString()] = i < r.traits.size() ? r.traits[i] : Traits {};
        }
        reasons.erase (r.item.file);
        list.removeFromBlacklist (r.item.file);
        found += (int) r.types.size();
        return;
    }
    Blocked b;
    b.file = r.item.file;
    b.format = r.item.format;
    b.reason = r.reason;
    b.detail = r.detail;
    reasons[b.file] = b;
    list.addToBlacklist (b.file);
    newlyBlocked.push_back (r.item.name);
}

void PluginManager::timerCallback()
{
    std::vector<Result> ready;
    kf::String now;
    {
        std::lock_guard<std::mutex> l (resultsLock);
        ready.swap (results);
        now = current;
    }
    for (auto& r : ready) apply (r);
    done += ready.size();
    if (! ready.empty()) save();
    if (! worker) return;
    if (! worker->isThreadRunning())
    {
        bool empty;
        {
            std::lock_guard<std::mutex> l (resultsLock);
            empty = results.empty();
        }
        if (empty) { finish (false); return; }
    }
    if (onProgress && ! ready.empty())
        onProgress (total == 0 ? 0.0f : std::min (0.99f, (float) done / (float) total), now);
}

void PluginManager::finish (bool cancelled)
{
    stopTimer();
    const bool helperFailed = worker && worker->helperFailed;
    worker.reset();
    save();
    kf::String msg;
    if (helperFailed)
        msg = "the scan couldn't start its helper (" + helper.getFullPathName() + "), so nothing new was looked at";
    else
    {
        msg = kf::String (list.getNumTypes()) + " plug-ins" + (cancelled ? " (stopped before the end)" : "");
        if (! newlyBlocked.empty())
            msg << ". Turned off because they crashed, hung or wouldn't open: " << kf::join (newlyBlocked, ", ")
                << ". " << kf::String (platform::inSettings ("Plug-in Manager")) << " shows them";
        if (! uninstalled.empty())
            msg << ". No longer installed, so taken off the list: " << kf::join (uninstalled, ", ");
    }
    auto progress = std::move (onProgress);
    onProgress = nullptr;
    if (progress) progress (1.0f, msg);
}

//==============================================================================
PluginRef PluginManager::refFor (const Description& d)
{
    PluginRef r;
    r.format = d.pluginFormatName.toStdString();
    r.identifier = d.fileOrIdentifier.toStdString();
    r.name = d.name.toStdString();
    r.manufacturer = d.manufacturerName.toStdString();
    r.uid = d.uniqueId;
    r.isInstrument = d.isInstrument;
    if (auto xml = d.createXml()) r.description = xml->toString (XmlElement::TextFormat().singleLine().withoutHeader()).toStdString();
    return r;
}

bool PluginManager::descriptionFor (const PluginRef& r, Description& d)
{
    if (! r.description.empty())
        if (auto xml = parseXML (kf::String (r.description)))
            if (d.loadFromXml (*xml)) return true;
    d.pluginFormatName = kf::String (r.format);
    d.fileOrIdentifier = kf::String (r.identifier);
    d.name = kf::String (r.name);
    d.manufacturerName = kf::String (r.manufacturer);
    d.uniqueId = d.deprecatedUid = r.uid;
    d.isInstrument = r.isInstrument;
    return ! r.identifier.empty();
}

bool PluginManager::lacksTraits (const kf::String& file) const
{
    for (auto& d : list.getTypes())
        if (d.fileOrIdentifier == file && traits.count (d.createIdentifierString()) == 0) return true;
    return false;
}

int PluginManager::needingAnotherLook() const
{
    int n = 0;
    for (auto& d : list.getTypes())
        if (d.pluginFormatName != "Kalibre" && traits.count (d.createIdentifierString()) == 0) ++n;
    return n;
}

PluginManager::Traits PluginManager::traitsOf (const Description& d) const
{
    auto it = traits.find (d.createIdentifierString());
    return it == traits.end() ? Traits {} : it->second;
}

void PluginManager::setTraits (const Description& d, Traits t) { traits[d.createIdentifierString()] = t; }

bool PluginManager::filedByHand (const Description& d) const { return filed.count (d.createIdentifierString()) > 0; }

void PluginManager::fileAs (const Description& d, std::optional<DeviceRole> role)
{
    if (role) filed[d.createIdentifierString()] = *role;
    else filed.erase (d.createIdentifierString());
    save();
}

DeviceRole PluginManager::roleOf (const Description& d) const
{
    if (auto it = filed.find (d.createIdentifierString()); it != filed.end()) return it->second;
    const auto t = traitsOf (d);
    if (t.known)
    {
        // A MIDI effect by its own say, or something that sends MIDI and no sound.
        if (t.midiEffect || (t.sendsMidi && t.audioOuts == 0)) return DeviceRole::MidiFx;
        if (! d.isInstrument && t.audioIns == 0 && t.audioOuts == 0) return DeviceRole::MidiFx;
    }
    return roleFor (d);
}

DeviceRole PluginManager::roleFor (const Description& d)
{
    if (d.isInstrument) return DeviceRole::Instrument;
    const auto cat = d.category.toLowerCase();
    if (cat.contains ("note effect") || cat.contains ("midi")) return DeviceRole::MidiFx;
    // No audio in or out means MIDI only, except for a VST3: JUCE describes one
    // from its moduleinfo.json, which has no channel counts, so every VST3
    // effect looked like that and was filed as a MIDI effect (decision 0058).
    if (d.pluginFormatName != "VST3" && d.numInputChannels == 0 && d.numOutputChannels == 0)
        return DeviceRole::MidiFx;
    return DeviceRole::AudioFx;
}

std::unique_ptr<juce::AudioPluginInstance> PluginManager::create (const PluginRef& ref, double sampleRate, int blockSize,
                                                                  juce::String& error)
{
    kf::String why;
    auto made = create (ref, sampleRate, blockSize, why);
    error = toJuce (why);
    return made;
}

std::unique_ptr<juce::AudioPluginInstance> PluginManager::create (const PluginRef& ref, double sampleRate, int blockSize,
                                                                  kf::String& error)
{
    // A plug-in turned off isn't loaded: one that crashed a scan would crash Kalibre too.
    // Asked here, before a helper is (plug-ins apart): the helper has its own list, and
    // would load it (the turned-off test, run apart, on CI).
    auto turnedOff = [&] (const Description& d)
    {
        if (! isBlocked (d.fileOrIdentifier)) return false;
        auto it = reasons.find (d.fileOrIdentifier);
        const auto why = it != reasons.end() ? it->second.reason : Reason::Crashed;
        error = d.name + (why == Reason::TurnedOff ? kf::String (" is turned off.")
                                                           : " is turned off: it " + describe (why).replace ("Wouldn't", "wouldn't").replace ("Crashed", "crashed").replace ("Took", "took") + ".")
                        + " Turn it on in " + kf::String (platform::inSettings ("Plug-in Manager")) + ".";
        return true;
    };
    Description d;
    const bool known = ref.format != "Kalibre" && descriptionFor (ref, d);
    // The installed copy may have moved since the project was saved: find it by its id.
    const auto exists = [this] (const Description& x)
    {
        for (auto* format : formatManager.getFormats())
            if (own (format->getName()) == x.pluginFormatName) return stillExists (*format, x, lv2World.get());
        return false;
    };
    if (known && ! exists (d))
        for (auto& k : list.getTypes())
            if (k.uniqueId == d.uniqueId && k.pluginFormatName == d.pluginFormatName) { d = k; break; }
    if (known && turnedOff (d)) return nullptr;

    // Plug-ins apart (0192): in a helper of its own, behind a stand-in, when the
    // rule says so (KALIBRE_PLUGINS_APART; off unless set). Never inside a helper.
    if (! PluginApart::inHelper() && PluginApart::rule() && PluginApart::rule() (ref))
        return PluginApart::create (ref, sampleRate, blockSize, error);
    if (ref.format == "Kalibre")
        return makeBuiltIn (ref, *this);
    if (! known)
    {
        error = "Nothing is known about this plug-in.";
        return nullptr;
    }
    // Kalibre's own VST3 hosting, when chosen (0192, layer 6). JUCE's formats, and
    // Kalibre's own made to stand in for them, say why in JUCE's text.
    juce::String why = toJuce (error);
    auto fromJuce = [&] (std::unique_ptr<juce::AudioPluginInstance> made) { error = own (why); return made; };
    if (d.pluginFormatName == "VST3" && vst3::chosen()) return fromJuce (vst3::create (toJuce (d), sampleRate, blockSize, why));
    if (d.pluginFormatName == "AudioUnit" && au::chosen()) return fromJuce (au::create (toJuce (d), sampleRate, blockSize, why));
    if (d.pluginFormatName == "LADSPA" && ladspa::chosen())
    {
        kf::String said;
        auto made = ladspa::create (d, sampleRate, blockSize, said);
        error = said;
        return made;
    }
#if ! KF_WINDOWS
    if (d.pluginFormatName == "LV2" && lv2::chosen())
    {
        kf::String said;
        if (lv2World == nullptr) lv2World = lv2::newWorld();   // the Mac's, made when first needed
        auto made = lv2::create (lv2World, d, sampleRate, blockSize, said);
        error = said;
        return made;
    }
#endif
    return fromJuce (formatManager.createPluginInstance (toJuce (d), sampleRate, blockSize, why));
}

} // namespace kal
