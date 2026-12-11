#include "KontaktLoad.h"
#include "Controller.h"
#include "Players.h"
#include "Editors.h"

using namespace juce;

namespace kal::kontakt
{
namespace
{
String kb (size_t bytes) { return String ((bytes + 512) / 1024) + " KB"; }

std::string stateBytes (AudioPluginInstance& p)
{
    MemoryBlock m;
    p.getStateInformation (m);
    return std::string ((const char*) m.getData(), m.getSize());
}

// Kontakt's state is a little different each time it's read, loaded or not (a few bytes, seen
// on the musician's Mac), so it's judged by its size: an .nki loaded makes it far bigger.
bool grown (const std::string& now, const std::string& from) { return now.size() > from.size() + 2048; }
bool sameSize (const std::string& a, const std::string& b) { return std::abs ((long long) a.size() - (long long) b.size()) <= 64; }

void setState (AudioPluginInstance& p, const std::string& bytes)
{
    p.setStateInformation (bytes.data(), (int) bytes.size());
}

// Kontakt's window where it can't be seen: a window of its own, far off the screen, opened only
// when Kontakt has no window at all. Its view may be closed by others: the rack, opening Kontakt's
// window for the new track, closes any other first, as a plug-in has one at a time. So it's
// watched, not owned: Build 473 crashed closing a view the rack had closed already (0187).
struct HiddenWindow : Component
{
    Component::SafePointer<AudioProcessorEditor> editor;
    // As big as Kontakt's view: Kontakt 8 says how big only once its view is open.
    void childBoundsChanged (Component* child) override
    {
        if (child != nullptr && child == editor.getComponent()) setSize (child->getWidth(), child->getHeight());
    }
    ~HiddenWindow() override
    {
        // Still ours: closed while it's still in its window, as VST3 asks (0186).
        if (auto* e = editor.getComponent()) editors::close (e);
    }
};

class Loader : private Timer
{
public:
    Loader (Controller& c_, Id track_, Id device_, File nki_, Way way_)
        : c (c_), track (track_), device (device_), nki (std::move (nki_)), way (way_) {}

    void start()
    {
        auto* p = plugin();
        if (! p) return finish ("Kontakt isn't loaded on this track.");
        format = p->getPluginDescription().pluginFormatName;
        baseline = stateBytes (*p);
        began = Time::getMillisecondCounterHiRes();
        if (way != Way::Wrap)
            if (auto kept = keptStateFor (folder(), nki, format); kept.existsAsFile() && way == Way::Drop)
            {
                MemoryBlock m;
                kept.loadFileAsData (m);
                setState (*p, std::string ((const char*) m.getData(), m.getSize()));
                return done ("Kept state", true, "loaded at once from the state kept when it was dropped before (" + kb (m.getSize()) + ")");
            }
        if (way == Way::Drop) startDrop();
        else startWrap();
    }

private:
    Controller& c;
    Id track, device;
    File nki;
    Way way;
    String format;
    std::string baseline, last;
    double began = 0, droppedAt = 0;
    int stable = 0, ticks = 0, drops = 0, shownAt = 0;
    Component::SafePointer<AudioProcessorEditor> target;   // the window dropped on
    enum class Phase { Wrap, Opening, Settling } phase = Phase::Wrap;
    std::unique_ptr<HiddenWindow> hidden;
    StringArray results;
    bool anyLoaded = false;

    AudioPluginInstance* plugin() const { return c.engine.instance (device); }
    File folder() const { return c.engine.plugins().listFile().getParentDirectory().getChildFile ("Kontakt States"); }

    //==========================================================================
    void startWrap()
    {
        auto* p = plugin();
        MemoryBlock file;
        if (! nki.loadFileAsData (file)) return finish ("The .nki couldn't be read.");
        std::string bytes ((const char*) file.getData(), file.getSize());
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
        hidden->setSize (e->getWidth(), e->getHeight());
        hidden->addAndMakeVisible (*e);
        hidden->setOpaque (true);
        hidden->addToDesktop (ComponentPeer::windowIsTemporary | ComponentPeer::windowIgnoresKeyPresses);
        hidden->setTopLeftPosition (-30000, -30000);
        hidden->setVisible (true);
    }

    // Kontakt's window, there to drop on, given its time: nothing until then.
    AudioProcessorEditor* readyWindow()
    {
        auto* p = plugin();
        auto* ed = p->getActiveEditor();
        // None at all after a second (the rack hasn't one, its window isn't open): one of Kalibre's own.
        if (ed == nullptr && hidden == nullptr && ticks >= 10) { openHidden(); ed = p->getActiveEditor(); }
        if (ed == nullptr || ! ed->isShowing()) return nullptr;
        if (ed != target.getComponent()) { target = ed; shownAt = ticks; }   // a new one: its view given time
        return ticks - shownAt >= 20 ? ed : nullptr;
    }

    bool dropOn (AudioProcessorEditor& ed)
    {
        String said;
        if (! dropFile (ed, nki, { 0.75f, 0.5f }, said)) { dropNote = said; return false; }
        ++drops;
        dropNote = said;
        droppedAt = Time::getMillisecondCounterHiRes();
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
                return step ("Drop", false, p->getActiveEditor() != nullptr ? String ("Kontakt's window is open where a file can't be dropped on it; show the track's devices and try again")
                                                                             : String ("Kontakt's window didn't open"));
            }
            if (! dropOn (*ed))
            {
                stopTimer();
                closeHidden();
                return step ("Drop", false, dropNote.isNotEmpty() ? dropNote : String ("nothing in Kontakt's window takes a dropped file"));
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
        const double seconds = (Time::getMillisecondCounterHiRes() - droppedAt) / 1000.0;
        if (stable >= 2)
        {
            stopTimer();
            closeHidden();
            keep (now);
            return step ("Drop", true, "loaded in " + String (seconds, 1) + " s (" + kb (baseline.size()) + " to " + kb (now.size()) + "); kept, so it loads at once next time");
        }
        // Not taken yet: dropped again, on the window there now.
        if (! grown (now, baseline) && seconds > 8 && drops < 3)
            if (auto* ed = plugin()->getActiveEditor(); ed != nullptr && ed->isShowing() && dropOn (*ed))
                return;
        if (seconds > 30)
        {
            stopTimer();
            closeHidden();
            return step ("Drop", false, "Kontakt didn't load it in 30 s, dropped " + String (drops) + (drops == 1 ? " time (" : " times (") + dropNote + ")");
        }
    }

    String dropNote;

    void closeHidden() { hidden = nullptr; }

    void keep (const std::string& state)
    {
        auto f = keptStateFor (folder(), nki, format);
        f.getParentDirectory().createDirectory();
        f.replaceWithData (state.data(), state.size());
    }

    // One way tried: Compare goes on to the drop, from where Kontakt was.
    void step (const String& name, bool loaded, const String& what)
    {
        results.add (name + ": " + what);
        anyLoaded = anyLoaded || loaded;
        if (way == Way::Compare && name == "Wrap")
        {
            if (auto* p = plugin()) setState (*p, baseline);
            return startDrop();
        }
        done (name, loaded, {});
    }

    void done (const String& name, bool loaded, const String& what)
    {
        if (what.isNotEmpty()) { results.add (name + ": " + what); anyLoaded = anyLoaded || loaded; }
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
        finish (nki.getFileName() + ". " + results.joinIntoString (". ") + ".", ! anyLoaded);
    }

    void finish (const String& message, bool warning = true);
};

std::unique_ptr<Loader> running;

void Loader::finish (const String& message, bool warning)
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
            if (d.role == DeviceRole::Instrument && d.active && String (d.plugin.name).containsIgnoreCase ("Kontakt"))
                return d.id;
    return 0;
}

bool busy() { return running != nullptr; }

void load (Controller& c, Id track, const File& nki, Way way)
{
    if (running) return c.say ("An .nki is still loading. Wait for it to finish.", true);
    const auto device = kontaktOn (c, track);
    if (device == 0) return c.say ("This track's instrument isn't Kontakt. Add Kontakt to it first.", true);
    if (! nki.existsAsFile()) return c.say ("That .nki isn't there.", true);
    c.say ("Loading " + nki.getFileName() + " into Kontakt" + String::fromUTF8 ("\xe2\x80\xa6"), false, false, false);
    running = std::make_unique<Loader> (c, track, device, nki, way);
    running->start();
}

File keptStateFor (const File& folder, const File& nki, const String& pluginFormat)
{
    // By the file and when it was last changed, as the orchestral DAW keeps its: a changed .nki is loaded again.
    const auto key = String::toHexString (nki.getFullPathName().hashCode64()) + "_"
                   + String (nki.getLastModificationTime().toMilliseconds()) + "_" + pluginFormat;
    return folder.getChildFile (key + ".state");
}

} // namespace kal::kontakt
