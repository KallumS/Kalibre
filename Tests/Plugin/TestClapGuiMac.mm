/*
    The test CLAP's window on the Mac (0199 layer 4): an orange view with a
    blue one inside it (the test VST3's colours), so Kalibre's CLAP hosting is
    seen to show it where it should. 300 by 200 when it's made; the first time
    it's shown it asks to be 340 by 220 itself; any size from 200 by 100 up
    after that.
*/
#include <clap/clap.h>

#import <AppKit/AppKit.h>

#include <algorithm>
#include <cstring>
#include <map>

namespace
{
struct Gui
{
    const clap_host_t* host = nullptr;
    NSView* view = nil;
    uint32_t w = 300, h = 200;
    bool shownBefore = false;
};
std::map<const clap_plugin_t*, Gui>& guis()
{
    static std::map<const clap_plugin_t*, Gui> all;
    return all;
}

NSView* makeView (uint32_t w, uint32_t h)
{
    NSView* v = [[NSView alloc] initWithFrame: NSMakeRect (0, 0, w, h)];
    [v setWantsLayer: YES];
    [[v layer] setBackgroundColor: [[NSColor colorWithSRGBRed: 0.90 green: 0.68 blue: 0.29 alpha: 1] CGColor]];
    NSView* inner = [[NSView alloc] initWithFrame: NSInsetRect ([v bounds], 10, 10)];
    [inner setWantsLayer: YES];
    [[inner layer] setBackgroundColor: [[NSColor colorWithSRGBRed: 0.17 green: 0.37 blue: 0.54 alpha: 1] CGColor]];
    [inner setAutoresizingMask: NSViewWidthSizable | NSViewHeightSizable];
    [v addSubview: inner];
    [inner release];
    return v;
}

void sizeTo (Gui& g, uint32_t w, uint32_t h)
{
    g.w = std::max<uint32_t> (200, w);
    g.h = std::max<uint32_t> (100, h);
    if (g.view != nil) [g.view setFrameSize: NSMakeSize (g.w, g.h)];
}

bool supported (const char* api, bool floating) { return ! floating && api != nullptr && std::strcmp (api, CLAP_WINDOW_API_COCOA) == 0; }

const clap_plugin_gui_t gui {
    [] (const clap_plugin_t*, const char* api, bool floating) { return supported (api, floating); },
    [] (const clap_plugin_t*, const char** api, bool* floating) { *api = CLAP_WINDOW_API_COCOA; *floating = false; return true; },
    [] (const clap_plugin_t* p, const char* api, bool floating)
    {
        if (! supported (api, floating)) return false;
        auto& g = guis()[p];
        g.view = makeView (g.w = 300, g.h = 200);
        g.shownBefore = false;
        return true;
    },
    [] (const clap_plugin_t* p)
    {
        auto& g = guis()[p];
        [g.view removeFromSuperview];
        [g.view release];
        g.view = nil;
    },
    [] (const clap_plugin_t*, double) { return false; },
    [] (const clap_plugin_t* p, uint32_t* w, uint32_t* h) { auto& g = guis()[p]; *w = g.w; *h = g.h; return true; },
    [] (const clap_plugin_t*) { return true; },
    [] (const clap_plugin_t*, clap_gui_resize_hints_t*) { return false; },
    [] (const clap_plugin_t*, uint32_t* w, uint32_t* h) { *w = std::max<uint32_t> (200, *w); *h = std::max<uint32_t> (100, *h); return true; },
    [] (const clap_plugin_t* p, uint32_t w, uint32_t h) { sizeTo (guis()[p], w, h); return true; },
    [] (const clap_plugin_t* p, const clap_window_t* window)
    {
        auto& g = guis()[p];
        if (g.view == nil || window == nullptr || window->cocoa == nullptr) return false;
        [g.view setFrameOrigin: NSMakePoint (0, 0)];
        [(NSView*) window->cocoa addSubview: g.view];
        return true;
    },
    [] (const clap_plugin_t*, const clap_window_t*) { return false; },
    [] (const clap_plugin_t*, const char*) {},
    [] (const clap_plugin_t* p)
    {
        auto& g = guis()[p];
        [g.view setHidden: NO];
        if (! g.shownBefore && g.host != nullptr)
        {
            g.shownBefore = true;
            // Its own resize, as a plug-in does when its look changes: done if the host takes it.
            if (auto* hg = static_cast<const clap_host_gui_t*> (g.host->get_extension (g.host, CLAP_EXT_GUI)))
                if (hg->request_resize (g.host, 340, 220)) sizeTo (g, 340, 220);
        }
        return true;
    },
    [] (const clap_plugin_t* p) { [guis()[p].view setHidden: YES]; return true; },
};
} // namespace

const clap_plugin_gui_t* testClapGui() { return &gui; }
void testClapGuiMade (const clap_plugin_t* p, const clap_host_t* host) { guis()[p].host = host; }
void testClapGuiGone (const clap_plugin_t* p) { guis().erase (p); }
