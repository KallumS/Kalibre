#include "KontaktLoad.h"
#include "Controller.h"
#include "Players.h"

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

void setState (AudioPluginInstance& p, const std::string& bytes)
{
    p.setStateInformation (bytes.data(), (int) bytes.size());
}

// Kontakt's window where it can't be seen: a window of its own, far off the screen.
struct HiddenWindow : Component
{
    std::unique_ptr<AudioProcessorEditor> editor;
    ~HiddenWindow() override { editor = nullptr; }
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
    int stable = 0, ticks = 0;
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

    void startDrop()
    {
        auto* p = plugin();
        phase = Phase::Opening;
        ticks = 0;
        if (auto* open = p->getActiveEditor(); open && open->isShowing())
            return startTimer (100);   // its window is open: dropped on that one
        hidden = std::make_unique<HiddenWindow>();
        hidden->editor.reset (p->createEditorAndMakeActive());
        if (! hidden->editor) { hidden = nullptr; return step ("Drop", false, "Kontakt has no window to drop on"); }
        hidden->setSize (hidden->editor->getWidth(), hidden->editor->getHeight());
        hidden->addAndMakeVisible (*hidden->editor);
        hidden->setOpaque (true);
        hidden->addToDesktop (ComponentPeer::windowIsTemporary | ComponentPeer::windowIgnoresKeyPresses);
        hidden->setTopLeftPosition (-30000, -30000);
        hidden->setVisible (true);
        startTimer (100);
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
            if (ticks < 10) return;   // a second for Kontakt's view to be in its window
            auto* ed = p->getActiveEditor();
            String said;
            const bool dropped = ed && dropFile (*ed, nki, { 0.75f, 0.5f }, said);
            if (! ed || ! dropped)
            {
                stopTimer();
                closeHidden();
                return step ("Drop", false, ed ? (said.isNotEmpty() ? said : String ("nothing in Kontakt's window takes a dropped file")) : String ("Kontakt's window didn't open"));
            }
            dropNote = said;
            droppedAt = Time::getMillisecondCounterHiRes();
            last = stateBytes (*p);
            stable = 0;
            phase = Phase::Settling;
            ticks = 0;
            return startTimer (250);
        }
        // Settling: the state moved off where it was, then the same twice running.
        const auto now = stateBytes (*p);
        if (now != baseline && now == last) ++stable;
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
        if (seconds > 30)
        {
            stopTimer();
            closeHidden();
            return step ("Drop", false, "Kontakt's state didn't change in 30 s (" + dropNote + ")");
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
