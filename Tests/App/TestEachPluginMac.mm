// One installed plug-in opened as a person would, by hand (the musician, 22 December:
// "open each of my installed plugins, one at a time … Check the scaling of each one and
// ensure none crash when removed"). It does nothing unless KALIBRE_TRY names one in
// Kalibre's plug-in list ("VST3|its file|its name"), as CI has no plug-ins: tools/each_plugin.py runs it
// for every one, each in a program of its own, so a crash is the right plug-in's.
//
// The plug-in's put on a track of a real main window with the sound running: its window
// in the rack, the rack dragged taller, its window in one of its own (made bigger if it
// can be), back in the rack, then taken out, and the program ended as Kalibre is. What
// was seen is printed a line each ("stage …" as each step starts), pictures kept in
// KALIBRE_TRY_OUT.

#include "Check.h"
#include "Messages.h"
#include "Controller.h"
#include "DeviceRack.h"
#include "Edit.h"
#include "Editors.h"
#include "Engine.h"
#include "MainWindow.h"
#include "PluginManager.h"
#include "PluginViewEditor.h"
#include "PluginWindow.h"
#include "TheLook.h"
#include "Vst3Host.h"
#include "Window.h"

#define GL_SILENCE_DEPRECATION
#import <AppKit/AppKit.h>
#import <OpenGL/OpenGL.h>
#import <QuartzCore/QuartzCore.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <csignal>
#include <dlfcn.h>
#include <execinfo.h>
#include <functional>
#include <string>
#include <thread>
#include <vector>

using namespace kal;
using kf::String;

namespace
{
struct SilentCard final : kf::audio::Device
{
    SilentCard() : kf::audio::Device ("Fake", "Fake") {}
    std::vector<String> getOutputChannelNames() override { return { "1", "2" }; }
    std::vector<String> getInputChannelNames() override { return {}; }
    std::vector<double> getAvailableSampleRates() override { return { 48000 }; }
    std::vector<int> getAvailableBufferSizes() override { return { 512 }; }
    int getDefaultBufferSize() override { return 512; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return false; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return 512; }
    double getCurrentSampleRate() override { return 48000; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { return {}; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
};

void say (const std::string& line) { std::printf ("TRY %s\n", line.c_str()); std::fflush (stdout); }
void run (int ms) { kf::messages::runDispatchLoopUntil (ms); }

// Where a crash was, in the answer itself: the Mac stops writing reports of a program
// that has crashed many times in a day.
void crashed (int sig, siginfo_t* info, void* context)
{
   #if defined (__aarch64__)
    const auto& r = static_cast<ucontext_t*> (context)->uc_mcontext->__ss;
    std::printf ("crashed reading or writing %p, at %p\n", info->si_addr, (void*) r.__pc);
    for (int i = 0; i < 29; ++i) std::printf ("  x%d %llx%s", i, (unsigned long long) r.__x[i], i % 6 == 5 ? "\n" : "");
    Dl_info in {};
    if (dladdr ((void*) r.__pc, &in) != 0) std::printf ("\n  in %s at 0x%llx\n", in.dli_fname, (unsigned long long) (r.__pc - (std::uint64_t) in.dli_fbase));
    std::fflush (stdout);
   #else
    (void) info; (void) context;
   #endif
    void* at[48];
    const int n = backtrace (at, 48);
    backtrace_symbols_fd (at, n, STDOUT_FILENO);
    std::signal (sig, SIG_DFL);
    raise (sig);
}

// Every word in a window, for what a plug-in's own question says: never what's typed in
// it (an account's name, a password).
void wordsIn (NSView* v, std::string& to)
{
    if ([v isKindOfClass: [NSTextField class]] && ! [(NSTextField*) v isEditable] && ! [v isKindOfClass: [NSSecureTextField class]]) to += std::string ([[(NSTextField*) v stringValue] UTF8String]) + " ";
    if ([v isKindOfClass: [NSButton class]]) to += "[" + std::string ([[(NSButton*) v title] UTF8String]) + "] ";
    for (NSView* k in [v subviews]) wordsIn (k, to);
}

// A question a plug-in asks of its own (a licence, a sign-in) holds everything until it's
// answered: its words are said, and it's closed with none of its answers chosen.
NSTimer* closeQuestions()
{
    __block int seen = 0;
    NSTimer* t = [NSTimer timerWithTimeInterval: 0.5 repeats: YES block: ^(NSTimer*)
    {
        NSWindow* w = [NSApp modalWindow];
        if (w == nil) { seen = 0; return; }
        if (++seen != 3) return;
        std::string words;
        wordsIn ([w contentView], words);
        std::replace (words.begin(), words.end(), '\n', ' ');
        say ("asks \"" + std::string ([[w title] UTF8String]) + "\" " + words);
        seen = 0;
        [NSApp abortModal];
    }];
    [[NSRunLoop mainRunLoop] addTimer: t forMode: NSRunLoopCommonModes];
    [[NSRunLoop mainRunLoop] addTimer: t forMode: NSModalPanelRunLoopMode];
    return t;
}

DeviceRack* rackIn (kf::ui::View& v)
{
    if (auto* r = dynamic_cast<DeviceRack*> (&v)) return r;
    for (auto* k : v.children()) if (auto* r = rackIn (*k)) return r;
    return nullptr;
}

// A plug-in's window as it's on the screen: the part showing, in small greys to compare,
// and where that part is in the whole of it (0 to 1).
struct Seen
{
    static constexpr int w = 64, h = 48;
    std::vector<double> greys;
    NSRect of = NSZeroRect;       // the part of its own window showing, 0 to 1
    NSSize points = NSZeroSize;   // the whole, on the screen
    CGImageRef whole = nullptr;   // all its pixels, to compare a part of
    ~Seen() { if (whole != nullptr) CGImageRelease (whole); }
    Seen() = default;
    Seen (Seen&& o) noexcept : greys (std::move (o.greys)), of (o.of), points (o.points), whole (std::exchange (o.whole, nullptr)) {}
    Seen& operator= (Seen&& o) noexcept { std::swap (greys, o.greys); of = o.of; points = o.points; std::swap (whole, o.whole); return *this; }
};

std::vector<double> greysOf (CGImageRef img)
{
    std::vector<std::uint8_t> px ((size_t) (Seen::w * Seen::h));
    auto grey = CGColorSpaceCreateDeviceGray();
    auto ctx = CGBitmapContextCreate (px.data(), Seen::w, Seen::h, 8, Seen::w, grey, kCGImageAlphaNone);
    CGContextSetInterpolationQuality (ctx, kCGInterpolationHigh);
    CGContextDrawImage (ctx, CGRectMake (0, 0, Seen::w, Seen::h), img);
    CGContextRelease (ctx);
    CGColorSpaceRelease (grey);
    return { px.begin(), px.end() };
}

// Every view in a plug-in's window and where it is (KALIBRE_TRY_VIEWS), to see what went wrong.
void sayViews (NSView* v, int in)
{
    const NSRect f = [v frame], b = [v bounds];
    std::printf ("  %*s%s %g,%g %gx%g (own %g,%g %gx%g)%s mask %d%s\n", in, "", [NSStringFromClass ([v class]) UTF8String], f.origin.x, f.origin.y, f.size.width, f.size.height,
                 b.origin.x, b.origin.y, b.size.width, b.size.height, [v isFlipped] ? " flipped" : "", (int) [v autoresizingMask], [v isHidden] ? " hidden" : "");
    const std::function<void (CALayer*, int)> layers = [&layers, in] (CALayer* l, int at)
    {
        if (l == nil || at > 8) return;
        std::string more;
        if ([l respondsToSelector: @selector (drawableSize)])
        {
            const NSSize d = [[l valueForKey: @"drawableSize"] sizeValue];
            more = " drawable " + std::to_string ((int) d.width) + "x" + std::to_string ((int) d.height);
        }
        std::printf ("  %*s~ %s %gx%g x%g gravity %s%s\n", in + at, "", [NSStringFromClass ([l class]) UTF8String], [l bounds].size.width, [l bounds].size.height, [l contentsScale],
                     [[l contentsGravity] UTF8String], more.c_str());
        for (CALayer* k in [l sublayers]) if ([k delegate] == nil || ! [(id) [k delegate] isKindOfClass: [NSView class]]) layers (k, at + 1);
    };
    layers ([v layer], 1);
    if ([v isKindOfClass: [NSOpenGLView class]])
    {
        CGLContextObj ctx = [[(NSOpenGLView*) v openGLContext] CGLContextObj];
        GLint on = 0, now[2] {};
        if (ctx != nullptr) { CGLIsEnabled (ctx, kCGLCESurfaceBackingSize, &on); CGLGetParameter (ctx, kCGLCPSurfaceBackingSize, now); }
        std::printf ("  %*s~ OpenGL surface %s %dx%d best %d\n", in, "", on ? "made" : "its own", now[0], now[1], (int) [(NSOpenGLView*) v wantsBestResolutionOpenGLSurface]);
    }
    if (in < 12) for (NSView* k in [v subviews]) sayViews (k, in + 2);
}

Seen look (PluginViewEditor& e, const std::string& name)
{
    if (std::getenv ("KALIBRE_TRY_VIEWS") != nullptr) sayViews ([(__bridge NSView*) e.pluginView().area().handle() superview], 0);
    Seen s;
    NSView* v = (__bridge NSView*) e.pluginView().area().handle();
    NSWindow* win = [v window];
    using Shot = CGImageRef (*) (CGRect, uint32_t, uint32_t, uint32_t);
    static auto shot = (Shot) dlsym (RTLD_DEFAULT, "CGWindowListCreateImage");
    if (win == nil || shot == nullptr) return s;
    const NSRect all = [v convertRect: [v bounds] toView: nil];
    NSRect part = all;
    for (NSView* p = v; p != nil; p = [p superview]) part = NSIntersectionRect (part, [p convertRect: [p bounds] toView: nil]);
    s.points = all.size;
    if (NSIsEmptyRect (part) || NSIsEmptyRect (all)) return s;
    s.of = NSMakeRect ((part.origin.x - all.origin.x) / all.size.width, (NSMaxY (all) - NSMaxY (part)) / all.size.height,
                       part.size.width / all.size.width, part.size.height / all.size.height);
    CGImageRef img = shot (CGRectNull, kCGWindowListOptionIncludingWindow, (CGWindowID) [win windowNumber], kCGWindowImageBoundsIgnoreFraming);
    if (img == nullptr) return s;
    const double k = CGImageGetWidth (img) / [win frame].size.width;
    s.whole = CGImageCreateWithImageInRect (img, CGRectMake (part.origin.x * k, ([win frame].size.height - NSMaxY (part)) * k, part.size.width * k, part.size.height * k));
    CGImageRelease (img);
    if (s.whole == nullptr) return s;
    s.greys = greysOf (s.whole);
    if (const char* out = std::getenv ("KALIBRE_TRY_OUT"))
    {
        NSBitmapImageRep* rep = [[NSBitmapImageRep alloc] initWithCGImage: s.whole];
        [[rep representationUsingType: NSBitmapImageFileTypeJPEG properties: @{ NSImageCompressionFactor: @0.7 }]
            writeToFile: [NSString stringWithFormat: @"%s/%s.jpg", out, name.c_str()] atomically: YES];
    }
    return s;
}

double spread (const std::vector<double>& g)
{
    if (g.empty()) return 0;
    double m = 0, v = 0;
    for (double x : g) m += x;
    m /= (double) g.size();
    for (double x : g) v += (x - m) * (x - m);
    return std::sqrt (v / (double) g.size());
}

// How alike two pictures of the same window are, 1 the same, whatever size each is: `b`'s
// part that shows in `a`.
double alike (const Seen& a, const Seen& b)
{
    if (a.greys.empty() || b.whole == nullptr || b.of.size.width < 0.98 || b.of.size.height < 0.98) return -1;
    const double w = CGImageGetWidth (b.whole), h = CGImageGetHeight (b.whole);
    CGImageRef part = CGImageCreateWithImageInRect (b.whole, CGRectMake (a.of.origin.x * w, a.of.origin.y * h, a.of.size.width * w, a.of.size.height * h));
    if (part == nullptr) return -1;
    const auto g = greysOf (part);
    CGImageRelease (part);
    double ma = 0, mb = 0, ab = 0, aa = 0, bb = 0;
    for (size_t i = 0; i < g.size(); ++i) { ma += a.greys[i]; mb += g[i]; }
    ma /= (double) g.size(); mb /= (double) g.size();
    for (size_t i = 0; i < g.size(); ++i) { ab += (a.greys[i] - ma) * (g[i] - mb); aa += (a.greys[i] - ma) * (a.greys[i] - ma); bb += (g[i] - mb) * (g[i] - mb); }
    return aa < 1 || bb < 1 ? -1 : ab / std::sqrt (aa * bb);
}

std::string size (double w, double h) { return std::to_string ((int) std::lround (w)) + "x" + std::to_string ((int) std::lround (h)); }
std::string three (double v) { char t[32]; std::snprintf (t, sizeof (t), "%.3f", v); return t; }
} // namespace

TEST ("one by one: the plug-in KALIBRE_TRY names is opened in the rack, scaled, put in a window of its own and taken out (by hand, tools/each_plugin.py)")
{
    const char* asked = std::getenv ("KALIBRE_TRY");
    if (asked == nullptr) return;
    kal::testing::TheLook theLook;
    for (int sig : { SIGSEGV, SIGBUS, SIGABRT, SIGILL, SIGTRAP, SIGFPE })
    {
        struct sigaction a {};
        a.sa_sigaction = crashed;
        a.sa_flags = SA_SIGINFO;
        sigaction (sig, &a, nullptr);
    }
    NSTimer* questions = closeQuestions();
    {
        PluginManager plugins;
        const auto all = plugins.known().getTypes();
        const auto found = std::find_if (all.begin(), all.end(), [asked] (const kf::plugins::Description& p)
        { return p.pluginFormatName + "|" + p.fileOrIdentifier + "|" + p.name == String::fromUTF8 (asked); });
        CHECK (found != all.end());
        if (found == all.end()) return;
        const auto d = *found;
        say ("name " + d.name.toStdString());
        Engine engine (plugins);
        Controller c (engine);
        SilentCard card;
        engine.audioDeviceAboutToStart (&card);
        std::atomic<bool> stop { false };
        std::thread sound ([&]
        {
            kf::audio::Buffer<float> in (2, 512), out (2, 512);
            in.clear();
            const float* const ins[2] { in.getReadPointer (0), in.getReadPointer (1) };
            float* const outs[2] { out.getWritePointer (0), out.getWritePointer (1) };
            while (! stop)
            {
                out.clear();
                engine.audioDeviceIOCallback (ins, 2, outs, 2, 512);
                std::this_thread::sleep_for (std::chrono::milliseconds (10));
            }
        });
        struct Join { std::atomic<bool>& stop; std::thread& t; ~Join() { stop = true; if (t.joinable()) t.join(); } } join { stop, sound };

        c.project = Project();
        const Id t = edit::addTrack (c.project, TrackKind::Track, "Try");
        c.focusTrack = t;
        c.selectedTracks = { t };
        c.zoneTab = ZoneTab::Devices;
        c.refresh();
        MainWindow window (c, false);
        MainView& view = window.view();
        view.showLowerZone();
        run (200);
        const auto mine = [NSSet setWithArray: [NSApp windows]];

        // KALIBRE_TRY_TIMES: put on and taken straight off that many times, for a crash that's only
        // now and then (Melodya's own job, still waiting as it was taken off: 24 December).
        if (const char* times = std::getenv ("KALIBRE_TRY_TIMES"))
        {
            auto* rack = rackIn (view);
            CHECK (rack != nullptr);
            const char* from = std::getenv ("KALIBRE_TRY_FROM");
            const int first = from != nullptr ? std::atoi (from) : 0;
            for (int n = 0; rack != nullptr && n < std::atoi (times); ++n)
            {
                say ("stage time " + std::to_string (n + 1));
                Id dev {};
                @autoreleasepool { c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, PluginManager::refFor (d), plugins.roleOf (d)); }); }
                for (int i = 0; i < 400 && (engine.deviceInstance (dev) == nullptr || rack->editorOf (dev) == nullptr); ++i) run (20);
                run (first + (n * 13) % 260);   // at every moment of its opening, and after
                @autoreleasepool { c.apply ("Remove", [&] (Project& p) { edit::removeDevice (p, dev); }); }
                run (100);
            }
            run (2500);
            say ("stage closing");
            window.setVisible (false);
            engine.audioDeviceStopped();
            [questions invalidate];
            return;
        }

        say ("stage loading");
        const auto t0 = std::chrono::steady_clock::now();
        const auto since = [&t0] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); };
        Id dev {};
        // Each step a turn of its own, as a click is, so nothing of the plug-in's is kept by the check.
        @autoreleasepool { c.apply ("Add", [&] (Project& p) { dev = edit::addDevice (p, t, PluginManager::refFor (d), plugins.roleOf (d)); }); }
        auto* rack = rackIn (view);
        CHECK (rack != nullptr);
        if (rack == nullptr) return;
        for (int i = 0; i < 400 && (engine.deviceInstance (dev) == nullptr || rack->editorOf (dev) == nullptr); ++i) run (50);
        say ("seconds " + three (since()));
        auto* editor = rack->editorOf (dev);
        if (engine.deviceInstance (dev) == nullptr) say ("trouble it didn't load: " + c.message.toStdString());
        else if (editor == nullptr) say ("trouble no window in the rack");
        auto* e = dynamic_cast<PluginViewEditor*> (editor);
        if (editor != nullptr && e == nullptr) say ("generic " + size (editor->getWidth(), editor->getHeight()));
        if (e != nullptr)
        {
            auto* own = window.ownWindow();
            const auto rackIs = [&] (const std::string& what)
            {
                auto* now = dynamic_cast<PluginViewEditor*> (rack->editorOf (dev));
                if (now == nullptr) { say ("trouble no window in the rack, " + what); return Seen(); }
                auto s = look (*now, what);
                const auto shown = own->shownOf (*now);
                say (what + " size " + size (now->getWidth(), now->getHeight()) + " scale " + three (shown.scale) + " on-screen " + size (s.points.width, s.points.height)
                     + " showing " + three (s.of.size.width) + "x" + three (s.of.size.height) + " spread " + three (spread (s.greys)));
                return s;
            };
            say ("stage rack");
            run (2000);
            Seen first, taller, big;
            @autoreleasepool { first = rackIs ("rack"); }
            say ("stage taller");
            @autoreleasepool { view.lowerHeight = 470; view.resized(); }
            run (900);
            @autoreleasepool { taller = rackIs ("taller"); }
            say ("stage window");
            @autoreleasepool { rack->float_ (dev); }   // a click: a turn of its own
            run (1500);
            Seen inOwn;
            if (auto* w = rack->floatingWindow (dev))
                if (auto* now = dynamic_cast<PluginViewEditor*> (w->panel()))
                {
                    @autoreleasepool { inOwn = look (*now, "window"); }
                    say ("window size " + size (now->getWidth(), now->getHeight()) + " holder " + size (w->getWidth(), w->getHeight())
                         + " on-screen " + size (inOwn.points.width, inOwn.points.height) + " showing " + three (inOwn.of.size.width) + "x" + three (inOwn.of.size.height)
                         + " spread " + three (spread (inOwn.greys)) + " resizes " + (now->isResizable() ? "yes" : "no"));
                    say ("alike rack " + three (alike (first, inOwn)) + " taller " + three (alike (taller, inOwn)));
                    if (now->isResizable())
                    {
                        say ("stage bigger");
                        @autoreleasepool { w->setSize (w->getWidth() * 5 / 4, w->getHeight() * 5 / 4); }
                        run (900);
                        @autoreleasepool { big = look (*now, "bigger"); }
                        say ("bigger size " + size (now->getWidth(), now->getHeight()) + " holder " + size (w->getWidth(), w->getHeight())
                             + " on-screen " + size (big.points.width, big.points.height) + " showing " + three (big.of.size.width) + "x" + three (big.of.size.height)
                             + " spread " + three (spread (big.greys)) + " alike " + three (alike (big, inOwn)));
                    }
                }
            say ("stage back");
            @autoreleasepool { rack->dock (dev); }   // a click: a turn of its own
            run (1200);
            @autoreleasepool { rackIs ("back"); }
        }
        for (NSWindow* w in [NSApp windows])
            if (! [mine containsObject: w] && [w isVisible])
                say ("another window " + std::string ([NSStringFromClass ([w class]) UTF8String]) + " \"" + std::string ([[w title] UTF8String]) + "\" "
                     + size ([w frame].size.width, [w frame].size.height));
        if (std::getenv ("KALIBRE_TRY_CLOSE_FIRST") != nullptr)   // its window gone a while before it is
        {
            say ("stage closing its window first");
            c.apply ("Close", [&] (Project& p) { if (auto* x = p.device (dev)) x->windowOff = true; });
            run (1500);
        }
        say ("stage removing");
        c.apply ("Remove", [&] (Project& p) { edit::removeDevice (p, dev); });
        run (1500);
        CHECK (engine.deviceInstance (dev) == nullptr);
        for (NSWindow* w in [NSApp windows])
            if (! [mine containsObject: w] && [w isVisible]) say ("left behind " + std::string ([[w title] UTF8String]));
        say ("stage closing");
        window.setVisible (false);
        engine.audioDeviceStopped();
    }
    editors::Retired::letGoOfAll();
    run (300);
    [questions invalidate];
    say (std::string ("stage ending, files told: ") + (vst3::endFiles() ? "yes" : "no"));
    // From here on it's the plug-in's own clean-up, as the program ends.
}
