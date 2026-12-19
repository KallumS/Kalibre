#include "Clock.h"
#include "KontaktLoad.h"
#include "OwnTypes.h"
#include "Controller.h"
#include "Players.h"
#include "Editors.h"
#include "SettingsWindow.h"

using namespace juce;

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
    Loader (Controller& c_, Id track_, Id device_, kf::File nki_, Way way_)
        : c (c_), track (track_), device (device_), nki (std::move (nki_)), way (way_) {}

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
    Id track, device;
    kf::File nki;
    Way way;
    kf::String format;
    std::string baseline, last;
    double began = 0, droppedAt = 0;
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
        if (! dropFile (ed, nki, { 0.75f, 0.5f }, said)) { dropNote = own (said); return false; }
        ++drops;
        dropNote = own (said);
        droppedAt = kf::time::msCounterHiRes();
        return true;
    }

    void timerCallback() override
    {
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

void Loader::finish (const kf::String& message, bool warning)
{
    closeHidden();
    c.say (message, warning);
    c.sendChangeMessage();
    // Let go of this loader once its own call has returned.
    MessageManager::callAsync ([] { running = nullptr; });
}
} // namespace

Id kontaktOn (const Controller& c, Id track)
{
    if (const auto* t = c.project.track (track))
        for (auto& d : t->devices)
            if (d.role == DeviceRole::Instrument && d.active && kf::String (d.plugin.name).containsIgnoreCase ("Kontakt"))
                return d.id;
    return 0;
}

bool busy() { return running != nullptr; }

void load (Controller& c, Id track, const kf::File& nki, Way way)
{
    if (running) return c.say ("An .nki is still loading. Wait for it to finish.", true);
    const auto device = kontaktOn (c, track);
    if (device == 0) return c.say ("This track's instrument isn't Kontakt. Add Kontakt to it first.", true);
    if (! nki.existsAsFile()) return c.say ("That .nki isn't there.", true);
    c.say ("Loading " + nki.getFileName() + " into Kontakt" + kf::String::fromUTF8 ("\xe2\x80\xa6"), false, false, false);
    running = std::make_unique<Loader> (c, track, device, nki, way);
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
