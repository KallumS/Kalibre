/*
    GfxTool - a tool drawn with REAPER's gfx rather than ReaImGui
    (decision 0068): Orchestration Helper, its script and its two databases
    unchanged, run by an embedded Lua and drawn by Kalibre into the device's
    window (each frame's drawing kept as a list and drawn by the system's own
    canvas into a picture of Kalibre's own; JUCE's Graphics until 0199 layer 7,
    piece 6, step 9).

    Adapted from the stand-in for REAPER the repo's Mac app carries
    (macos/host.c, macos/mac.m): the same gfx and reaper calls, with the
    same meanings, but one per device instead of one per program, its
    window a picture Kalibre draws, its menus Kalibre's, its settings kept
    with the project, but for its favourites and recent pages, the same in every song.
*/

#pragma once

#include "LuaTool.h"
#include "OwnTypes.h"
#include "Processor.h"
#include "Draw.h"
#include "Image.h"
#include "Ui.h"


#include <map>

struct lua_State;

namespace kal::tools
{

class GfxProcessor;

class GfxSession
{
public:
    explicit GfxSession (GfxProcessor&);
    ~GfxSession();

    // One frame of the script on a surface this many pixels across, at this
    // density; `menuOver` is the window a menu opens over.
    void frame (int pixelWidth, int pixelHeight, double scale, kf::ui::View* menuOver);
    const kf::draw::Image& picture() const { return image; }
    const kf::String& error() const { return failure; }
    kf::String run (const kf::String& lua);

    // input, in pixels (gfx's own: y down)
    struct Input { double x = -10000, y = -10000; int buttons = 0, mods = 0; double wheel = 0; } input;
    void key (int code, int mods);

    int preferredWidth = 760, preferredHeight = 680;

    GfxProcessor& processor;

    // what the gfx calls reach (GfxTool.cpp)
    struct Font { kf::draw::Font font; kf::String face; };
    std::map<int, Font> fonts;
    int currentFont = 1;
    bool needsClear = true, cleared = false, inFrame = false, windowOpen = false, wantRetina = false;
    kf::draw::Image image;               // the last frame, as drawn
    std::unique_ptr<kf::draw::List> g;   // this frame's drawing, while it runs
    double scale = 1;
    kf::ui::View* menuParent = nullptr;
    struct Key { int code, mods; };
    std::vector<Key> keys;
    size_t keyRead = 0;
    kf::String failure;
    std::map<kf::String, kf::String> sharedKnown;   // each shared setting as the script last read or wrote it
    lua_State* L = nullptr;
    int deferredRef = -2, atexitRef = -2;   // LUA_NOREF

    double getnum (const char* field, double fallback);
    void setnum (const char* field, double v);
    void clearIfNeeded();
    void refreshSize();
    bool call (int nargs, int nresults);
};

// Kalibre's own processor (stage 6, 0199 layer 3), held by its DeviceInstance.
class GfxProcessor : public kf::audio::Processor
{
public:
    explicit GfxProcessor (const LuaToolSpec&);
    ~GfxProcessor() override;

    const LuaToolSpec& spec;
    GfxSession* session() { return current.get(); }

    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}   // all of it passes through
    kf::String getName() const override { return spec.name; }
    Layout layout() const override { return { 2, 2 }; }
    Description describe() const override;
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    double getTailLengthSeconds() const override { return 0; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t*, std::size_t) override;

    std::map<kf::String, kf::String> ext;   // REAPER's ExtState, kept with the project
    // Two of them are the same in every song (favourites and recent pages, 0068): the script
    // started again if another's changed the favourites since this one read them.
    void catchUpShared();
    int editorWidth = 0, editorHeight = 0;

private:
    std::unique_ptr<GfxSession> current;
};

} // namespace kal::tools
