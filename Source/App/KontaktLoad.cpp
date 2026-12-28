#include "Clock.h"
#include "KontaktLoad.h"
#include "OwnTypes.h"
#include "Controller.h"
#include "Messages.h"
#include "Patches.h"
#include "PatchSources.h"
#include "Players.h"
#include "Editors.h"
#include "SettingsWindow.h"


namespace kal::kontakt
{
namespace
{
kf::String kb (size_t bytes) { return kf::String ((bytes + 512) / 1024) + " KB"; }

std::string stateBytes (DeviceInstance& p)
{
    const auto m = p.getStateInformation();
    return std::string (m.begin(), m.end());
}

// Kontakt's state is a little different each time it's read, loaded or not (a few bytes, seen
// on the musician's Mac), so it's judged by its size: an .nki loaded makes it far bigger.
bool grown (const std::string& now, const std::string& from) { return now.size() > from.size() + 2048; }
bool sameSize (const std::string& a, const std::string& b) { return std::abs ((long long) a.size() - (long long) b.size()) <= 64; }

void setState (DeviceInstance& p, const std::string& bytes)
{
    p.setStateInformation (bytes.data(), (int) bytes.size());
}

// Kontakt's window where it can't be seen: a window of its own, far off the screen, opened only
// when Kontakt has no window at all. Its view may be closed by others: the rack, opening Kontakt's
// window for the new track, closes any other first, as a plug-in has one at a time. So it's
// watched, not owned: Build 473 crashed closing a view the rack had closed already (0187).
// Its holder, as big as Kontakt's view: Kontakt 8 says how big only once its view is open.
struct HiddenHolder final : kf::ui::View, kf::ui::View::Watcher
{
    std::function<void (int, int)> follow;
    void viewMovedOrResized (kf::ui::View& v, bool, bool wasResized) override { if (wasResized && follow) follow (v.getWidth(), v.getHeight()); }
};
struct HiddenWindow
{
    kf::WeakReference<DevicePanel> editor;
    HiddenHolder* holder = nullptr;
    std::unique_ptr<SettingsWindow> window;
    ~HiddenWindow()
    {
        // Still ours: closed while it's still in its window, as VST3 asks (0186).
        if (auto* e = editor.get()) { e->removeWatcher (holder); editors::close (e); }
        window.reset();
    }
};

class Loader : private kf::Timer
{
public:
    Loader (Controller& c_, Id device_, kf::File nki_, Way way_, std::function<void (bool)> then_ = {})
        : c (c_), device (device_), nki (std::move (nki_)), way (way_), then (std::move (then_)) {}

    void start()
    {
        auto* p = plugin();
        if (! p) return finish ("Kontakt isn't loaded on this track.");
        format = p->getPluginDescription().pluginFormatName;
        baseline = stateBytes (*p);
        began = kf::time::msCounterHiRes();
        if (way != Way::Wrap)
            if (auto kept = keptStateFor (folder(), nki, format); kept.existsAsFile() && way == Way::Drop)
            {
                std::string m;
                kept.loadFileAsData (m);
                setState (*p, m);
                return done ("Kept state", true, "loaded at once from the state kept when it was dropped before (" + kb (m.size()) + ")");
            }
        if (way == Way::Drop) startDrop();
        else startWrap();
    }

private:
    Controller& c;
    Id device;
    kf::File nki;
    Way way;
    std::function<void (bool loaded)> then;   // one of several (0240): told, in place of the message line
    kf::String format;
    std::string baseline, last;
    double began = 0, droppedAt = 0;
    bool dropping = false;
    int stable = 0, ticks = 0, drops = 0, shownAt = 0;
    kf::WeakReference<DevicePanel> target;   // the window dropped on
    enum class Phase { Wrap, Opening, Settling } phase = Phase::Wrap;
    std::unique_ptr<HiddenWindow> hidden;
    std::vector<kf::String> results;
    bool anyLoaded = false;

    DeviceInstance* plugin() const { return c.engine.deviceInstance (device); }
    kf::File folder() const { return c.engine.plugins().listFile().getParentDirectory().getChildFile ("Kontakt States"); }

    //==========================================================================
    void startWrap()
    {
        auto* p = plugin();
        std::string bytes;
        if (! nki.loadFileAsData (bytes)) return finish ("The .nki couldn't be read.");
        if (format == "VST3") bytes = players::wrapVst3Component (bytes);   // as JUCE's VST3 host hands a state on
        setState (*p, bytes);
        phase = Phase::Wrap;
        ticks = 0;
        startTimer (250);
    }

    // The drop (0187): on Kontakt's window where the musician sees it (the rack's, or its own),
    // or, when it has none, one opened where it can't be seen; Kontakt's view given two seconds
    // in its window before the file is dropped on it, and dropped again when Kontakt's state
    // hasn't moved within eight seconds (twice at most).
    void startDrop()
    {
        phase = Phase::Opening;
        ticks = 0;
        drops = 0;
        target = nullptr;
        startTimer (100);
    }

    void openHidden()
    {
        auto* p = plugin();
        hidden = std::make_unique<HiddenWindow>();
        auto* e = p->createEditorAndMakeActive();
        if (e == nullptr) return;
        hidden->editor = e;
        auto content = std::make_unique<HiddenHolder>();
        hidden->holder = content.get();
        content->add (*e);   // watched, not owned
        e->addWatcher (content.get());
        // A window of Kalibre's own, without a close button, never given the keys.
        hidden->window = std::make_unique<SettingsWindow> ("Kontakt", std::move (content), e->getWidth(), e->getHeight(), 1, 1,
                                                           SettingsWindow::Kind { false, false, false });
        hidden->holder->follow = [w = hidden->window.get()] (int width, int height) { w->setSize (width, height); };
        hidden->window->setTopLeftPosition ({ -30000, -30000 });
        hidden->window->setVisible (true);
    }

    // Kontakt's window, there to drop on, given its time: nothing until then.
    DevicePanel* readyWindow()
    {
        auto* p = plugin();
        auto* ed = p->getActiveEditor();
        // None at all after a second (the rack hasn't one, its window isn't open): one of Kalibre's own.
        if (ed == nullptr && hidden == nullptr && ticks >= 10) { openHidden(); ed = p->getActiveEditor(); }
        if (ed == nullptr || ! ed->isShowing()) return nullptr;
        if (ed != target.get()) { target = ed; shownAt = ticks; }   // a new one: its view given time
        return ticks - shownAt >= 20 ? ed : nullptr;
    }

    bool dropOn (DevicePanel& ed)
    {
        kf::String said;   // the window is JUCE's
        // Kontakt loads it before this returns, a big one under a loading window that keeps the
        // timers going: none of them is to drop it again meanwhile (0240: dropped until it crashed).
        dropping = true;
        const bool took = dropWith (ed, nki, { 0.75f, 0.5f }, said);
        dropping = false;
        if (! took) { dropNote = own (said); return false; }
        ++drops;
        dropNote = own (said);
        droppedAt = kf::time::msCounterHiRes();
        return true;
    }

    void timerCallback() override
    {
        if (dropping) return;
        auto* p = plugin();
        if (! p) { stopTimer(); return finish ("Kontakt went while it was loading."); }
        ++ticks;
        if (phase == Phase::Wrap)
        {
            if (ticks < 8) return;   // two seconds for Kontakt to read it
            stopTimer();
            const auto now = stateBytes (*p);
            const bool took = now != baseline && now.size() > baseline.size() + 2048;
            return step ("Wrap", took, took ? "Kontakt took the file as its state (" + kb (baseline.size()) + " to " + kb (now.size()) + ")"
                                            : "Kontakt didn't take the file as its state (" + kb (now.size()) + " after)");
        }
        if (phase == Phase::Opening)
        {
            auto* ed = readyWindow();
            if (ed == nullptr)
            {
                if (ticks < 100) return;   // ten seconds
                stopTimer();
                closeHidden();
                return step ("Drop", false, p->getActiveEditor() != nullptr ? kf::String ("Kontakt's window is open where a file can't be dropped on it; show the track's devices and try again")
                                                                             : kf::String ("Kontakt's window didn't open"));
            }
            if (! dropOn (*ed))
            {
                stopTimer();
                closeHidden();
                return step ("Drop", false, dropNote.isNotEmpty() ? dropNote : kf::String ("nothing in Kontakt's window takes a dropped file"));
            }
            last = stateBytes (*p);
            stable = 0;
            phase = Phase::Settling;
            ticks = 0;
            return startTimer (250);
        }
        // Settling: the state grew, then kept its size twice running.
        const auto now = stateBytes (*p);
        if (grown (now, baseline) && sameSize (now, last)) ++stable;
        else stable = 0;
        last = now;
        const double seconds = (kf::time::msCounterHiRes() - droppedAt) / 1000.0;
        if (stable >= 2)
        {
            stopTimer();
            closeHidden();
            keep (now);
            return step ("Drop", true, "loaded in " + kf::String (seconds, 1) + " s (" + kb (baseline.size()) + " to " + kb (now.size()) + "); kept, so it loads at once next time");
        }
        // Not taken yet: dropped again, on the window there now.
        if (! grown (now, baseline) && seconds > 8 && drops < 3)
            if (auto* ed = plugin()->getActiveEditor(); ed != nullptr && ed->isShowing() && dropOn (*ed))
                return;
        if (seconds > 30)
        {
            stopTimer();
            closeHidden();
            return step ("Drop", false, "Kontakt didn't load it in 30 s, dropped " + kf::String (drops) + (drops == 1 ? " time (" : " times (") + dropNote + ")");
        }
    }

    kf::String dropNote;

    void closeHidden() { hidden = nullptr; }

    void keep (const std::string& state)
    {
        auto f = keptStateFor (folder(), nki, format);
        f.getParentDirectory().createDirectory();
        f.replaceWithData (state.data(), state.size());
    }

    // One way tried: Compare goes on to the drop, from where Kontakt was.
    void step (const kf::String& name, bool loaded, const kf::String& what)
    {
        results.push_back (name + ": " + what);
        anyLoaded = anyLoaded || loaded;
        if (way == Way::Compare && name == "Wrap")
        {
            if (auto* p = plugin()) setState (*p, baseline);
            return startDrop();
        }
        done (name, loaded, {});
    }

    void done (const kf::String& name, bool loaded, const kf::String& what)
    {
        if (what.isNotEmpty()) { results.push_back (name + ": " + what); anyLoaded = anyLoaded || loaded; }
        if (anyLoaded)
        {
            const auto state = c.engine.stateOf (device);
            const auto dev = device;
            c.apply ("Load " + nki.getFileNameWithoutExtension(), [dev, state] (Project& p)
            {
                for (auto& t : p.tracks)
                    for (auto& d : t.devices)
                        if (d.id == dev) { d.state = state; ++d.stateVersion; }
            });
        }
        finish (nki.getFileName() + ". " + kf::join (results, ". ") + ".", ! anyLoaded);
    }

    void finish (const kf::String& message, bool warning = true);
};

std::unique_ptr<Loader> running;

void afterOne (Controller&);

void Loader::finish (const kf::String& message, bool warning)
{
    closeHidden();
    if (! then) c.say (message, warning);
    c.sendChangeMessage();
    // Let go of this loader once its own call has returned.
    kf::messages::post ([after = then, loaded = anyLoaded, &controller = c]
    {
        running = nullptr;
        if (after) after (loaded);
        else afterOne (controller);   // several may be waiting for it (0240)
    });
}

//==============================================================================
// Several Kontakts, each to be given the instrument its track is named after (0240).
struct Batch
{
    struct Job { Id device; std::string name; kf::File nki; };
    std::vector<Job> jobs;
    size_t next = 0;
    int loaded = 0;
    std::vector<kf::String> failed, notFound, several, away;
};
std::unique_ptr<Batch> batch;

// The first three, and how many more.
kf::String someOf (const std::vector<kf::String>& names)
{
    std::vector<kf::String> shown (names.begin(), names.begin() + (std::ptrdiff_t) std::min<size_t> (3, names.size()));
    if (names.size() == 4) shown.push_back (names[3]);
    else if (names.size() > 4) shown.push_back (kf::String ((int) names.size() - 3) + " more");
    return kf::join (shown, ", ");
}

void sayBatch (Controller& c)
{
    const auto done = std::move (batch);
    kf::String msg;
    if (done->loaded == 1 && done->jobs.size() == 1) msg << "Kontakt loaded " << kf::String (done->jobs.front().name) << ", found by its track's name.";
    else if (done->loaded > 0) msg << "Kontakt loaded " << done->loaded << (done->loaded == 1 ? " instrument" : " instruments") << ", found by the tracks' names.";
    auto add = [&msg] (const char* what, const std::vector<kf::String>& names)
    {
        if (! names.empty()) msg << (msg.isEmpty() ? "" : " ") << what << someOf (names) << ".";
    };
    add ("Not in the Patches tab, so left empty: ", done->notFound);
    add ("In more than one library, so left empty (choose it in the Patches tab): ", done->several);
    add ("Files not found (is their drive connected?): ", done->away);
    add ("Kontakt didn't load: ", done->failed);
    const bool wrong = ! (done->notFound.empty() && done->several.empty() && done->away.empty() && done->failed.empty());
    if (msg.isNotEmpty()) c.say (msg, wrong);
}

void nextOfBatch (Controller& c)
{
    while (batch != nullptr && batch->next < batch->jobs.size())
    {
        const auto job = batch->jobs[batch->next++];
        // Still there, on, and the same track's: an undo or another song may have come between.
        Track* track = nullptr;
        const auto* d = c.project.device (job.device, &track);
        if (d == nullptr || track == nullptr || ! d->active || track->name != job.name
            || ! kf::String (d->plugin.name).containsIgnoreCase ("Kontakt")) continue;
        if (c.parked.count (track->id) > 0) continue;   // unloaded meanwhile (0167): given it when it's chosen again
        if (c.engine.deviceInstance (job.device) == nullptr) { batch->failed.push_back (kf::String (job.name)); continue; }
        kf::String msg = "Loading " + kf::String (job.name) + " into Kontakt";
        if (batch->jobs.size() > 1) msg << " (" << (int) batch->next << " of " << (int) batch->jobs.size() << ")";
        c.say (msg + kf::String::fromUTF8 ("\xe2\x80\xa6"), false, false, false);
        running = std::make_unique<Loader> (c, job.device, job.nki, Way::Drop, [&c, name = job.name, device = job.device] (bool loaded)
        {
            if (batch == nullptr) return;
            if (loaded) ++batch->loaded;
            else if (Track* t = nullptr; c.project.device (device, &t) != nullptr && t != nullptr && c.parked.count (t->id) == 0) batch->failed.push_back (kf::String (name));
            nextOfBatch (c);
        });
        running->start();
        return;
    }
    if (batch != nullptr) sayBatch (c);
}

void afterOne (Controller& c) { if (batch != nullptr && running == nullptr) nextOfBatch (c); }
} // namespace

bool isEmptyKontakt (const Device& d)
{
    // Turned on with nothing in it and off again, it has settings all the same: some 8,000
    // characters, where the least of 80 with an instrument had 63,000.
    return d.role == DeviceRole::Instrument && d.state.size() < 20000 && kf::String (d.plugin.name).containsIgnoreCase ("Kontakt");
}

void loadByTrackName (Controller& c, const std::vector<Id>& devices, bool asked)
{
    if (devices.empty()) return;
    const auto list = patchsources::instruments (c, patches::Player::Kontakt);
    const bool going = batch != nullptr;
    if (! going) batch = std::make_unique<Batch>();
    for (const Id id : devices)
    {
        Track* track = nullptr;
        if (c.project.device (id, &track) == nullptr || track == nullptr) continue;
        std::vector<std::string> folders;
        for (const auto* f = c.project.track (track->parent); f != nullptr && folders.size() < 64; f = c.project.track (f->parent)) folders.push_back (f->name);
        const auto found = list->named (track->name, folders);
        const kf::String name (track->name);
        if (! asked && (found.size() != 1 || ! kf::File (kf::String (found.front().file)).existsAsFile())) continue;
        if (found.empty()) batch->notFound.push_back (name);
        else if (found.size() > 1) batch->several.push_back (name);
        else if (const kf::File nki (kf::String (found.front().file)); ! nki.existsAsFile()) batch->away.push_back (name);
        else batch->jobs.push_back ({ id, track->name, nki });
    }
    if (going || running != nullptr) return;   // carried on with as the one before ends
    // Once the edit that turned them on is all done.
    kf::messages::post ([&c] { afterOne (c); });
}

std::function<bool (DevicePanel&, const kf::File&, kf::draw::Point, kf::String&)> dropWith = dropFile;

Id kontaktOn (const Controller& c, Id track)
{
    if (const auto* t = c.project.track (track))
        for (auto& d : t->devices)
            if (d.role == DeviceRole::Instrument && d.active && kf::String (d.plugin.name).containsIgnoreCase ("Kontakt"))
                return d.id;
    return 0;
}

bool busy() { return running != nullptr || batch != nullptr; }

void load (Controller& c, Id track, const kf::File& nki, Way way)
{
    if (busy()) return c.say ("An .nki is still loading.", true);
    const auto device = kontaktOn (c, track);
    if (device == 0) return c.say ("Add Kontakt to the track first.", true);
    if (! nki.existsAsFile()) return c.say ("The .nki wasn't found.", true);
    c.say ("Loading " + nki.getFileName() + " into Kontakt" + kf::String::fromUTF8 ("\xe2\x80\xa6"), false, false, false);
    running = std::make_unique<Loader> (c, device, nki, way);
    running->start();
}

kf::File keptStateFor (const kf::File& folder, const kf::File& nki, const kf::String& pluginFormat)
{
    // By the file and when it was last changed, as the orchestral DAW keeps its: a changed .nki is loaded again.
    const auto key = kf::String::toHexString (nki.getFullPathName().hashCode64()) + "_"
                   + kf::String (nki.getLastModificationTime()) + "_" + pluginFormat;
    return folder.getChildFile (key + ".state");
}

} // namespace kal::kontakt
