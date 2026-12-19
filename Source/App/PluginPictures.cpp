#include "Clock.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "PluginPictures.h"
#include "PluginViewEditor.h"
#include "PluginWindow.h"
#include "OwnTypes.h"
#include "Folders.h"
#include "Editors.h"
#include "PluginApart.h"
#include "Theme.h"
#include "DrawJuce.h"
#include "Window.h"
#if KF_MAC
 #include "DrawMac.h"
#elif KF_WINDOWS
 #include "DrawWin.h"
#else
 #include "DrawLinux.h"
#endif

namespace kal::pictures
{
using namespace juce;

namespace
{
kf::File& folderOverride()
{
    static kf::File f;
    return f;
}

// Pictures read for the browser: small (the browser's width at twice the screen's
// resolution, four rows tall), only those drawn, at most 12 held, the least lately
// drawn let go of first (0142); all let go of when the browser's list changes (0144).
struct Cache
{
    struct Entry { kf::draw::Image image; uint32 used = 0; };
    std::map<kf::String, Entry> images;     // by file
    std::map<kf::String, bool> exists;      // by file
    uint32 clock = 0;
};
Cache& cache()
{
    static Cache c;
    return c;
}

struct Broadcaster : public kf::ChangeBroadcaster {};
Broadcaster& broadcaster()
{
    static Broadcaster b;
    return b;
}

kf::draw::Image smaller (const kf::draw::Image& img, int widest, int tallest)
{
    if (img.isNull()) return img;
    const float s = kf::smallest (1.0f, (float) widest / (float) img.getWidth(), (float) tallest / (float) img.getHeight());
    if (s >= 0.999f) return img;
    return img.rescaled (kf::largest (1, kf::roundToInt ((float) img.getWidth() * s)), kf::largest (1, kf::roundToInt ((float) img.getHeight() * s)));
}
// Written beside, then moved over: a picture half written is never shown.
bool write (const kf::draw::Image& picture, const kf::File& f)
{
    const auto temp = f.getSiblingFile (f.getFileNameWithoutExtension() + ".writing");
    temp.deleteFile();
    if (! picture.writePng (temp)) { temp.deleteFile(); return false; }
    if (! temp.moveFileTo (f)) { temp.deleteFile(); return false; }
    return true;
}
} // namespace

kf::File folder()
{
    if (folderOverride() != kf::File()) return toJuce (folderOverride());
    return kf::folders::support().getChildFile ("Plug-in Pictures");
}

void setFolder (const kf::File& f)
{
    folderOverride() = f;
    cache() = {};
}

kf::File fileFor (const kf::String& name, const kf::String& maker)
{
    const auto base = (maker.trim().isNotEmpty() ? maker.trim() + " - " : kf::String()) + name.trim();
    return folder().getChildFile (toJuce (kf::File::createLegalFileName (base) + ".png"));
}

kf::File fileFor (const kf::plugins::Description& d) { return fileFor (d.name, d.manufacturerName); }

bool has (const kf::plugins::Description& d)
{
    const auto f = fileFor (d);
    auto& known = cache().exists;
    auto it = known.find (f.getFullPathName());
    if (it == known.end()) it = known.emplace (f.getFullPathName(), f.existsAsFile()).first;
    return it->second;
}

kf::draw::Image of (const kf::plugins::Description& d)
{
    if (! has (d)) return {};
    auto& c = cache();
    const auto f = fileFor (d);
    auto it = c.images.find (f.getFullPathName());
    if (it == c.images.end())
    {
        // At most this many held at once: the least lately drawn go first.
        if (c.images.size() >= 12)   // about 8 MB at most: the browser shows six or so at once (0142, 0144)
        {
            auto oldest = c.images.begin();
            for (auto i = c.images.begin(); i != c.images.end(); ++i) if (i->second.used < oldest->second.used) oldest = i;
            c.images.erase (oldest);
        }
        auto img = kf::draw::Image::readPng (f);
        // Taken before pictures were kept small (0143): written again at the browser's size, once.
        if (img.isValid() && (img.getWidth() > widest || img.getHeight() > tallest))
        {
            img = smaller (img, widest, tallest);
            write (img, f);
        }
        it = c.images.emplace (f.getFullPathName(), Cache::Entry { img }).first;
    }
    it->second.used = ++c.clock;
    return it->second.image;
}

bool keep (const kf::draw::Image& img, const kf::plugins::Description& d)
{
    if (img.isNull() || d.name.isEmpty()) return false;
    const auto f = fileFor (d);
    if (! f.getParentDirectory().createDirectory()) return false;
    if (! write (smaller (img, widest, tallest), f)) return false;
    auto& c = cache();
    c.images.erase (f.getFullPathName());
    c.exists[f.getFullPathName()] = true;
    broadcaster().sendChangeMessage();
    return true;
}

kf::ChangeBroadcaster& changes() { return broadcaster(); }

void letGo() { cache().images.clear(); }
size_t held() { return cache().images.size(); }

bool looksBlank (const kf::draw::Image& img)
{
    if (img.isNull() || img.getWidth() < 2 || img.getHeight() < 2) return true;
    // Each point's colour as JUCE's getPixelColour gives it: not premultiplied.
    struct Rgb { int r, g, b; };
    auto colourAt = [&img] (int x, int y)
    {
        uint8_t a, r, g, b;
        kf::draw::unpremultiplied (img.pixel (x, y), a, r, g, b);
        return Rgb { r, g, b };
    };
    const auto first = colourAt (0, 0);
    auto near = [] (Rgb a, Rgb b) { return std::abs (a.r - b.r) + std::abs (a.g - b.g) + std::abs (a.b - b.b) < 6; };
    // A grid of points: one that differs is enough.
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x)
            if (! near (first, colourAt (x * (img.getWidth() - 1) / 23, y * (img.getHeight() - 1) / 23))) return false;
    return true;
}

kf::draw::Image grab (kf::ui::View& v)
{
    // A plug-in's own view: the view it draws in.
    if (auto* own = dynamic_cast<PluginViewEditor*> (&v); own != nullptr && own->pluginView().area().handle() != nullptr)
        return grabNativeView (own->pluginView().area().handle());
    // In a window of Kalibre's own: the screen where it is there.
    if (auto* w = kf::ui::Window::holding (v); w != nullptr && v.isShowing())
        if (auto* system = w->getSystem())
        {
            const auto a = w->areaOf (v);
            auto img = grabNativeIn (system->nativeParent(), { (int) a.x, (int) a.y, (int) a.w, (int) a.h }, w->content().getWidth());
            if (img.isValid() && ! looksBlank (img)) return img;
            // What Kalibre draws itself (its own devices), where the screen can't be read: the
            // window drawn there, by the system's own drawing off the screen.
            const float scale = kf::largest (1.0f, v.pixelScale());
            const int pw = kf::largest (1, kf::roundToInt (a.w)), ph = kf::largest (1, kf::roundToInt (a.h));
            auto paint = [&] (kf::draw::Canvas& c)
            {
                kf::draw::Moved moved (c, a.x, a.y);
                w->paint (moved, a);
            };
           #if KF_MAC
            auto pixels = kf::draw::macPicture (pw, ph, scale, paint);
           #elif KF_WINDOWS
            auto pixels = kf::draw::windowsPicture (pw, ph, scale, paint);
           #else
            auto pixels = kf::draw::linuxPicture (pw, ph, scale, paint);
           #endif
            auto made = kf::draw::Picture::make (kf::largest (1, kf::roundToInt ((float) pw * scale)), kf::largest (1, kf::roundToInt ((float) ph * scale)));
            if (pixels.size() == made->pixels.size()) made->pixels = std::move (pixels);
            const kf::draw::Image drawn (std::move (made));
            if (! looksBlank (drawn)) return drawn;
            return img.isValid() ? img : drawn;
        }
    // Carried by JUCE: its carrier's.
    if (auto* c = uikf::componentOf (v)) return grab (*c);
    return {};
}

kf::draw::Image grab (Component& c)
{
    // A plug-in's window held straight in a window of Kalibre's own (0199 layer 4): the view it draws in.
    // (A view of Kalibre's own since 0199 layer 7, piece 6: wherever it's carried, the view it draws in.)
    if (auto* own = dynamic_cast<PluginViewEditor*> (editors::panelOf (&c)); own != nullptr && own->pluginView().area().handle() != nullptr)
        return grabNativeView (own->pluginView().area().handle());
    auto img = grabNative (c);
    if (img.isValid() && ! looksBlank (img)) return img;
    // What Kalibre draws itself: its own devices, and windows the screen can't be read for.
    const float scale = kf::largest (1.0f, (float) Component::getApproximateScaleFactorForComponent (&c)
                                    * (float) Desktop::getInstance().getDisplays().getDisplayForRect (c.getScreenBounds())->scale);
    auto drawn = kfImageOf (c.createComponentSnapshot (c.getLocalBounds(), true, scale));
    if (drawn.isValid() && ! looksBlank (drawn)) return drawn;
    return img.isValid() ? img : drawn;
}

//==============================================================================
// A plug-in's window on its own, in front, for as long as its picture takes: a
// window of Kalibre's own with no close button (0197 layer 7), shown first, the
// plug-in's window opened once it's on the screen (0110).
namespace
{
std::unique_ptr<PluginWindow> pictureWindow (DeviceInstance& p)
{
    SettingsWindow::Kind kind;
    kind.resizable = false;
    kind.closable = false;
    kind.inFront = true;
    return std::make_unique<PluginWindow> ("Taking a Picture: " + p.getName(), p, kind);
}
bool generic (const PluginWindow& w)
{
    return dynamic_cast<editors::GenericPanel*> (w.panel()) != nullptr;
}
} // namespace

struct Taker::Current
{
    kf::plugins::Description desc;
    std::unique_ptr<DeviceInstance> instance;
    std::unique_ptr<PluginWindow> window;
};

namespace
{
kf::File marker() { return folder().getChildFile ("Taking.txt"); }
kf::File skippedFile() { return folder().getChildFile ("Skipped.txt"); }
kf::String& lastCrashName()
{
    static kf::String n;
    return n;
}

// The plug-in being photographed when Kalibre last closed is left out from now on.
void noteLastCrash()
{
    if (! marker().existsAsFile()) return;
    const auto lines = kf::fromLines (marker().loadFileAsString());
    auto line = [&lines] (size_t i) { return i < lines.size() ? lines[i].trim() : kf::String(); };   // none past the end, as JUCE's
    const auto id = line (0);
    // Its name, for the message line as Kalibre starts.
    lastCrashName() = line (1);
    marker().deleteFile();
    if (id.isEmpty()) return;
    auto all = kf::fromLines (skippedFile().loadFileAsString());
    kf::removeEmptyStrings (all);
    kf::addIfNotAlreadyThere (all, id);
    skippedFile().replaceWithText (kf::join (all, "\n") + "\n");
}
} // namespace

std::vector<kf::String> Taker::skipped()
{
    noteLastCrash();
    auto all = kf::fromLines (skippedFile().loadFileAsString());
    kf::removeEmptyStrings (all);
    return all;
}

kf::String Taker::closedKalibre()
{
    noteLastCrash();
    auto n = lastCrashName();
    lastCrashName() = {};
    return toJuce (n);
}

Taker::Taker (PluginManager& pm, double sampleRate) : plugins (pm), rate (sampleRate > 0 ? sampleRate : 48000.0) {}

Taker::~Taker()
{
    stopTimer();
    if (current)
    {
        if (current->window) PluginWindow::retire (std::move (current->window), 0);
        letGo (std::move (current->instance));
        current.reset();
    }
    // Kalibre is closing, or the Plug-in Manager with it: what's left goes now.
    leaving.clear();
    marker().deleteFile();
}

void Taker::letGo (std::unique_ptr<DeviceInstance> p)
{
    if (p == nullptr) return;
    p->releaseResources();
    leaving.push_back ({ std::move (p), kf::time::msCounter() + (uint32) letGoAfterMs });
}

void Taker::letGoOfOld (bool all)
{
    const auto now = kf::time::msCounter();
    leaving.erase (std::remove_if (leaving.begin(), leaving.end(), [&] (const Leaving& l) { return all || (int32) (now - l.at) >= 0; }),
                   leaving.end());
}

void Taker::start (std::vector<kf::plugins::Description> list, Progress progress, std::function<void (const Summary&)> finished)
{
    if (busy()) return;
    folder().createDirectory();
    noteLastCrash();
    queue = std::move (list);
    total = (int) queue.size();
    done = 0;
    summary = {};
    onProgress = std::move (progress);
    onFinished = std::move (finished);
    stage = Stage::Next;
    startTimer (10);
}

void Taker::stop()
{
    if (! busy()) return;
    queue.clear();
    if (current)
    {
        if (current->window) PluginWindow::retire (std::move (current->window), 0);
        letGo (std::move (current->instance));
        current.reset();
        marker().deleteFile();
    }
    finish (true);
}

void Taker::timerCallback()
{
    // Plug-ins whose time has come are let go of here, in a message of their own.
    letGoOfOld (false);
    switch (stage)
    {
        case Stage::Shoot: stopTimer(); shoot(); break;
        case Stage::Close: stopTimer(); close(); break;
        case Stage::Next:  stopTimer(); next(); break;
        case Stage::Idle:  if (leaving.empty()) stopTimer(); break;
    }
}

void Taker::next()
{
    if (queue.empty()) { finish (false); return; }
    auto desc = queue.front();
    queue.erase (queue.begin());
    ++done;
    if (onProgress) onProgress (done, total, desc.name);
    stage = Stage::Next;

    if (kf::contains (skipped(), desc.createIdentifierString()))
    {
        ++summary.skipped;
        summary.problems.push_back (desc.name + ": left out, as it closed Kalibre the last time its picture was taken");
        startTimer (10);
        return;
    }
    // Noted before it's opened: if it takes Kalibre down, it's left out next time.
    marker().replaceWithText (toJuce (desc.createIdentifierString() + "\n" + desc.name + "\n"));
    current = std::make_unique<Current>();
    current->desc = desc;
    kf::String error;   // the plug-in manager's, JUCE's for now
    current->instance = plugins.create (PluginManager::refFor (desc), rate, 512, error);
    if (! current->instance)
    {
        ++summary.failed;
        summary.problems.push_back (desc.name + ": " + (error.isNotEmpty() ? error : kf::String ("it didn't open")));
        current.reset();
        marker().deleteFile();
        startTimer (10);
        return;
    }
    current->instance->prepareToPlay (rate, 512);
    if (! current->instance->hasEditor())
    {
        ++summary.noWindow;
        letGo (std::move (current->instance));
        current.reset();
        marker().deleteFile();
        startTimer (10);
        return;
    }
    current->window = pictureWindow (*current->instance);
    stage = Stage::Shoot;
    startTimer (settleMs);
}

const PluginWindow* Taker::window() const { return current != nullptr ? current->window.get() : nullptr; }

void Taker::shoot()
{
    stage = Stage::Next;
    if (! current) { startTimer (10); return; }
    auto& w = *current->window;
    if (generic (w) || w.panel() == nullptr) ++summary.noWindow;
    else
    {
        // A plug-in apart (0192) is shown by its helper, in a window of the helper's own
        // over Kalibre's: on the Mac and Windows asked for, as Kalibre can't read another
        // program's window there (it read its own, under it). X11 gives what's on the
        // screen, the helper's window in front, as it always did.
        kf::draw::Image img;
       #if ! KF_LINUX
        if (auto* apart = dynamic_cast<PluginApartEditor*> (w.panel())) img = apart->picture();
       #endif
        if (img.isNull() || looksBlank (img)) img = grab (*w.panel());
        if (img.isValid() && ! looksBlank (img) && keep (img, current->desc)) ++summary.taken;
        else
        {
            ++summary.failed;
            summary.problems.push_back (current->desc.name + ": its window showed nothing Kalibre could read");
        }
    }
    // The plug-in's window closes now, in a message of its own (0056); the window
    // itself a little later (0115); the plug-in later still (letGo).
    PluginWindow::retire (std::move (current->window), 1000);
    stage = Stage::Close;
    startTimer (250);
}

void Taker::close()
{
    if (current) letGo (std::move (current->instance));
    current.reset();
    marker().deleteFile();
    stage = Stage::Next;
    startTimer (50);
}

void Taker::finish (bool stopped)
{
    stage = Stage::Idle;
    stopTimer();
    if (! leaving.empty()) startTimer (250);   // still to be let go of
    summary.stopped = stopped;
    auto f = onFinished;
    onFinished = nullptr;
    onProgress = nullptr;
    if (f) f (summary);
}

} // namespace kal::pictures
