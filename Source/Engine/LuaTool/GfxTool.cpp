#include "Clock.h"
#include "DevicePanel.h"
#include "DeviceInstance.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Maths.h"
#include "Folders.h"
#include "GfxTool.h"
#include "Uikf.h"
#include "Messages.h"
#include "OwnTypes.h"
#include "Tree.h"
#include "ToolSession.h"
#include "Lively.h"
#include "Theme.h"

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include <cfloat>
#include <optional>

namespace kal::tools
{

static GfxSession* self (lua_State* L) { return static_cast<GfxSession*> (lua_touserdata (L, lua_upvalueindex (1))); }

static int packed (const char* s)
{
    int v = 0;
    for (; *s; ++s) v = v * 256 + (unsigned char) *s;
    return v;
}

// ---- helpers ---------------------------------------------------------------

double GfxSession::getnum (const char* field, double fallback)
{
    lua_getglobal (L, "gfx");
    lua_getfield (L, -1, field);
    const double v = lua_isnumber (L, -1) ? lua_tonumber (L, -1) : fallback;
    lua_pop (L, 2);
    return v;
}

void GfxSession::setnum (const char* field, double v)
{
    lua_getglobal (L, "gfx");
    if (v == std::floor (v) && std::abs (v) < 1e15) lua_pushinteger (L, (lua_Integer) v);
    else lua_pushnumber (L, v);
    lua_setfield (L, -2, field);
    lua_pop (L, 1);
}

static kf::draw::Colour colourNow (GfxSession& s)
{
    auto c = [] (double v) { return (uint8_t) kf::limit (0, 255, (int) std::lround (v * 255)); };
    return kf::draw::Colour::fromRGB (c (s.getnum ("r", 1)), c (s.getnum ("g", 1)), c (s.getnum ("b", 1))).withAlpha ((float) kf::limit (0.0, 1.0, s.getnum ("a", 1)));
}

// The first drawing of a frame clears to gfx.clear as the script set it for
// this frame (REAPER clears after each gfx.update).
void GfxSession::clearIfNeeded()
{
    if (! needsClear || g == nullptr) return;
    needsClear = false;
    const double c = getnum ("clear", 0);
    if (c >= 0)
    {
        cleared = true;
        const auto v = (int64_t) c;
        g->setColour (kf::draw::Colour::fromRGB ((uint8_t) (v & 255), (uint8_t) ((v >> 8) & 255), (uint8_t) ((v >> 16) & 255)));
        g->fillAll();
    }
}

void GfxSession::refreshSize()
{
    if (! windowOpen) return;
    setnum ("w", image.isValid() ? image.getWidth() : preferredWidth);
    setnum ("h", image.isValid() ? image.getHeight() : preferredHeight);
    if (wantRetina) setnum ("ext_retina", scale);
}

static GfxSession::Font& fontAt (GfxSession& s, int slot)
{
    auto it = s.fonts.find (slot);
    if (it != s.fonts.end()) return it->second;
    auto& f = s.fonts[slot];
    f.font = kf::draw::Font { 13.0f * (float) s.scale };
    f.face = "System";
    return f;
}

// Measured by the system that draws them (as JUCE's GlyphArrangement measured what JUCE
// drew), whatever measurer the app has set. A line's height: the font's ascent and
// descent (JUCE's Font::getHeight), rounded up.
static double lineHeight (GfxSession& s, int slot) { return std::ceil (kf::draw::systemMeasurer().layOut ({}, fontAt (s, slot).font).height()); }
static double measure (GfxSession& s, int slot, const kf::String& text)
{
    return text.isEmpty() ? 0.0 : (double) kf::draw::systemMeasurer().layOut (text, fontAt (s, slot).font).width;
}

// ---- gfx ---------------------------------------------------------------------

static int g_init (lua_State* L)
{
    auto& s = *self (L);
    const int w = (int) luaL_optinteger (L, 2, 0), h = (int) luaL_optinteger (L, 3, 0);
    if (! s.windowOpen)
    {
        s.wantRetina = s.getnum ("ext_retina", 0) > 0;
        if (w > 0) s.preferredWidth = w;
        if (h > 0) s.preferredHeight = h;
    }
    s.windowOpen = true;   // the window is the device's; a title is nowhere to show
    s.refreshSize();
    lua_pushinteger (L, 1);
    return 1;
}

static int g_set (lua_State* L)
{
    auto& s = *self (L);
    const double r = luaL_checknumber (L, 1);
    s.setnum ("r", r);
    s.setnum ("g", luaL_optnumber (L, 2, r));
    s.setnum ("b", luaL_optnumber (L, 3, r));
    s.setnum ("a", luaL_optnumber (L, 4, 1));
    return 0;
}

static int g_rect (lua_State* L)
{
    auto& s = *self (L);
    const double x = luaL_checknumber (L, 1), y = luaL_checknumber (L, 2);
    const double w = luaL_checknumber (L, 3), h = luaL_checknumber (L, 4);
    const bool filled = lua_isnoneornil (L, 5) || lua_tonumber (L, 5) != 0;
    if (w <= 0 || h <= 0 || s.g == nullptr) return 0;
    s.clearIfNeeded();
    s.g->setColour (colourNow (s));
    const kf::draw::Rect r ((float) x, (float) y, (float) w, (float) h);
    if (filled) s.g->fillRect (r);
    else s.g->drawRect (r, 1.0f);   // a one-pixel frame inside it
    return 0;
}

static int g_triangle (lua_State* L)
{
    auto& s = *self (L);
    const int n = kf::smallest (32, lua_gettop (L) / 2);
    if (n < 3 || s.g == nullptr) return 0;
    kf::draw::Path p;
    for (int i = 0; i < n; ++i)
    {
        const auto px = (float) luaL_checknumber (L, i * 2 + 1), py = (float) luaL_checknumber (L, i * 2 + 2);
        if (i == 0) p.moveTo (px, py);
        else p.lineTo (px, py);
    }
    p.close();
    s.clearIfNeeded();
    s.g->setColour (colourNow (s));
    s.g->fillPath (p);
    return 0;
}

// gfx.setfont(slot[, face, size, flags]): any face is the system's own (the
// script asks for San Francisco on a Mac, and keeps whatever it is told it got).
static int g_setfont (lua_State* L)
{
    auto& s = *self (L);
    const int slot = (int) luaL_checkinteger (L, 1);
    s.currentFont = slot;
    if (lua_isstring (L, 2))
    {
        const kf::String face = kf::String::fromUTF8 (lua_tostring (L, 2));
        const double size = kf::largest (1.0, luaL_optnumber (L, 3, 14));
        int flags = (int) luaL_optinteger (L, 4, 0);
        bool bold = false, italic = false;
        for (; flags != 0; flags >>= 8)
        {
            bold = bold || (flags & 255) == 'b';
            italic = italic || (flags & 255) == 'i';
        }
        auto& f = s.fonts[slot];
        f.font = kf::draw::Font { (float) size, bold, italic };
        f.face = face;
    }
    s.setnum ("texth", lineHeight (s, slot));
    lua_pushinteger (L, 1);
    return 1;
}

static int g_getfont (lua_State* L)
{
    auto& s = *self (L);
    lua_pushinteger (L, s.currentFont);
    lua_pushstring (L, fontAt (s, s.currentFont).face.toRawUTF8());
    return 2;
}

static int g_measurestr (lua_State* L)
{
    auto& s = *self (L);
    const auto text = kf::String::fromUTF8 (luaL_tolstring (L, 1, nullptr));
    lua_pushnumber (L, measure (s, s.currentFont, text));
    lua_pushnumber (L, lineHeight (s, s.currentFont));
    return 2;
}

// gfx.drawstr(str[, flags, right, bottom]): flags 1 centre across, 2 right,
// 4 centre down, 8 bottom, 256 don't clip to the box. The pen moves to the
// end of what was drawn.
static int g_drawstr (lua_State* L)
{
    auto& s = *self (L);
    const int flags = (int) luaL_optinteger (L, 2, 0);
    const bool box = ! lua_isnoneornil (L, 3) && ! lua_isnoneornil (L, 4);
    const double right = box ? luaL_checknumber (L, 3) : 0, bottom = box ? luaL_checknumber (L, 4) : 0;
    const auto text = kf::String::fromUTF8 (luaL_tolstring (L, 1, nullptr));
    const double x0 = s.getnum ("x", 0), y0 = s.getnum ("y", 0);
    auto& f = fontAt (s, s.currentFont);
    const double w = measure (s, s.currentFont, text), h = lineHeight (s, s.currentFont);
    double x = x0, y = y0;
    if (box)
    {
        if (flags & 1) x = x0 + (right - x0 - w) / 2;
        else if (flags & 2) x = right - w;
        if (flags & 4) y = y0 + (bottom - y0 - h) / 2;
        else if (flags & 8) y = bottom - h;
    }
    if (s.g != nullptr)
    {
        s.clearIfNeeded();
        s.g->save();
        if (box && ! (flags & 256))
            s.g->clipTo (kf::draw::RectOf<double> (x0, y0, right - x0, bottom - y0).toNearestInt().toFloat());
        s.g->setColour (colourNow (s));
        s.g->setFont (f.font);
        // On one line from (x, y), its top there: a box as tall as the line and wide
        // enough for it, the words at its top left, never cut short.
        s.g->drawText (text, kf::draw::Rect ((float) x, (float) y, (float) w + (float) h, (float) h * 3), kf::draw::topLeft, false);
        s.g->restore();
    }
    s.setnum ("x", x + w);
    return 0;
}

static int g_update (lua_State* L)
{
    auto& s = *self (L);
    s.clearIfNeeded();
    s.needsClear = true;
    return 0;
}

static int g_getchar (lua_State* L)
{
    auto& s = *self (L);
    if (! lua_isnoneornil (L, 1)) { lua_pushinteger (L, 7); return 1; }   // open, focused, visible
    if (s.keyRead >= s.keys.size())
    {
        s.keys.clear();
        s.keyRead = 0;
        lua_pushinteger (L, 0);
        return 1;
    }
    const auto k = s.keys[s.keyRead++];
    s.setnum ("mouse_cap", s.input.buttons | k.mods);   // the modifiers as they were when the key went down
    lua_pushinteger (L, k.code);
    return 1;
}

// gfx.showmenu: REAPER's menu string ("!" checked, "#" greyed, ">" opens a
// submenu, "<" ends one, "" a line), at gfx.x, gfx.y. Kalibre's own menu.
static int g_showmenu (lua_State* L)
{
    auto& s = *self (L);
    const auto items = kf::fromTokens (kf::String (luaL_checkstring (L, 1)), "|", "");
    // Kalibre's own menu (0199 layer 7, piece 6, step 9; JUCE's PopupMenu before).
    std::vector<kf::ui::Menu> stack (1);
    std::vector<kf::String> titles (1);   // a submenu's words
    auto closeSub = [&]
    {
        auto m = std::move (stack.back());
        stack.pop_back();
        stack.back().addSubMenu (titles.back(), std::move (m));
        titles.pop_back();
    };
    int n = 0;
    for (const auto& field : items)
    {
        if (field.isEmpty()) { stack.back().addSeparator(); continue; }
        bool grey = false, check = false, sub = false, last = false;
        int i = 0;
        for (; i < field.length(); ++i)
        {
            const auto c = field[i];
            if (c == '#') grey = true;
            else if (c == '!') check = true;
            else if (c == '>') sub = true;
            else if (c == '<') last = true;
            else break;
        }
        const auto label = field.substring (i);
        if (sub) { stack.emplace_back(); titles.push_back (label); }
        else stack.back().addItem (++n, label, ! grey, check);
        if (last && stack.size() > 1) closeSub();
    }
    while (stack.size() > 1) closeSub();
    // Answered before Lua goes on: the message loop runs meanwhile (the Mac's own menu
    // answers as it closes; a drawn one when it's clicked).
    auto pick = std::make_shared<std::optional<int>>();
    const auto answer = [pick] (int chosen) { *pick = chosen; };
    // At gfx.x, gfx.y in the window (its pixels, the screen's points over its density).
    const auto area = s.menuParent != nullptr ? uikf::screenArea (*s.menuParent) : std::nullopt;
    if (area)
    {
        const auto x = area->getX() + (int) (s.getnum ("x", 0) / s.scale), y = area->getY() + (int) (s.getnum ("y", 0) / s.scale);
        uikf::showAt (stack.front(), kf::draw::IntRect (x, y, 1, 1), answer);
    }
    else uikf::show (stack.front(), answer);
    while (! pick->has_value()) kf::messages::runDispatchLoopUntil (10);
    s.input.buttons = 0;   // the mouse went up inside the menu; the window never heard it
    lua_pushinteger (L, **pick);
    return 1;
}

static int g_dock (lua_State* L)
{
    auto& s = *self (L);
    lua_pushinteger (L, 0);
    lua_pushinteger (L, 0);
    lua_pushinteger (L, 0);
    lua_pushinteger (L, s.preferredWidth);
    lua_pushinteger (L, s.preferredHeight);
    return 5;
}

static int g_nothing (lua_State*) { return 0; }

// ---- reaper --------------------------------------------------------------------

static int r_defer (lua_State* L)
{
    auto& s = *self (L);
    luaL_checktype (L, 1, LUA_TFUNCTION);
    luaL_unref (L, LUA_REGISTRYINDEX, s.deferredRef);
    lua_pushvalue (L, 1);
    s.deferredRef = luaL_ref (L, LUA_REGISTRYINDEX);
    return 0;
}

static int r_atexit (lua_State* L)
{
    auto& s = *self (L);
    luaL_checktype (L, 1, LUA_TFUNCTION);
    luaL_unref (L, LUA_REGISTRYINDEX, s.atexitRef);
    lua_pushvalue (L, 1);
    s.atexitRef = luaL_ref (L, LUA_REGISTRYINDEX);
    return 0;
}

static int r_get_action_context (lua_State* L)
{
    const auto& spec = self (L)->processor.spec;
    lua_pushboolean (L, 0);
    lua_pushstring (L, (kf::String ("<embedded>/tools/") + spec.id + "/" + spec.script).toRawUTF8());
    for (int i = 0; i < 5; ++i) lua_pushinteger (L, -1);
    lua_pushstring (L, "");
    return 8;
}

static kf::String extKey (lua_State* L) { return kf::String (luaL_checkstring (L, 1)) + "/" + luaL_checkstring (L, 2); }

// Orchestration Helper's favourites and recent pages are the same in every song (0068): two
// files of Kalibre's own, a page a line (between tabs as the script has them), never in the song.
static const char* const favouritesKey = "OrchestrationHelper/favourites";
static const char* const recentKey = "OrchestrationHelper/recent";
static constexpr std::size_t recentPages = 8;   // as many as the script keeps (RECENT_MAX)
static bool isShared (const kf::String& key) { return key == favouritesKey || key == recentKey; }
static kf::File sharedFile (const kf::String& key)
{
    return kf::folders::support().getChildFile ("Data").getChildFile ("Orchestration Helper")
        .getChildFile (key == recentKey ? "recent.txt" : "favourites.txt");
}

static std::vector<kf::String> pagesIn (const kf::String& list)
{
    std::vector<kf::String> pages;
    for (auto& p : kf::fromTokens (list, "\t\r\n", "")) if (p.isNotEmpty() && kf::indexOf (pages, p) < 0) pages.push_back (p);
    return pages;
}

// As the script has it. Nothing if there's a file and it can't be read.
static std::optional<kf::String> readShared (const kf::String& key)
{
    const auto file = sharedFile (key);
    if (! file.existsAsFile()) return kf::String();
    std::string bytes;
    if (! file.loadFileAsData (bytes)) return std::nullopt;
    return kf::join (pagesIn (kf::String::fromUTF8 (bytes.c_str())), "\t");
}

// The favourites with only what the script changed since it last knew them: another song's
// tool may have changed them too.
static std::vector<kf::String> favouritesNow (const std::vector<kf::String>& now, const std::vector<kf::String>& before, const std::vector<kf::String>& after)
{
    std::vector<kf::String> pages;
    for (auto& p : now) if (kf::indexOf (before, p) < 0 || kf::indexOf (after, p) >= 0) pages.push_back (p);
    for (auto& p : after) if (kf::indexOf (before, p) < 0 && kf::indexOf (pages, p) < 0) pages.push_back (p);
    return pages;
}

// The recent pages, newest first: the script writes them when a page has just been visited,
// which goes before everyone's, or with none (Clear Recent), which clears them all.
static std::vector<kf::String> recentNow (const std::vector<kf::String>& now, const std::vector<kf::String>& after)
{
    if (after.empty()) return {};
    std::vector<kf::String> pages { after.front() };
    for (auto& p : now) if (p != after.front() && pages.size() < recentPages) pages.push_back (p);
    return pages;
}

static bool writeShared (const kf::String& key, const kf::String& knew, const kf::String& wants)
{
    const auto now = readShared (key);
    if (! now) return false;
    const auto pages = key == recentKey ? recentNow (pagesIn (*now), pagesIn (wants))
                                        : favouritesNow (pagesIn (*now), pagesIn (knew), pagesIn (wants));
    if (kf::join (pages, "\t") == *now) return true;
    const auto file = sharedFile (key);
    file.getParentDirectory().createDirectory();
    return file.replaceWithText (pages.empty() ? kf::String() : kf::join (pages, "\n") + "\n");
}

static int r_getext (lua_State* L)
{
    if (const auto key = extKey (L); isShared (key))
    {
        const auto now = readShared (key).value_or (kf::String());
        self (L)->sharedKnown[key] = now;
        lua_pushstring (L, now.toRawUTF8());
        return 1;
    }
    const auto& ext = self (L)->processor.ext;
    const auto it = ext.find (extKey (L));
    lua_pushstring (L, it == ext.end() ? "" : it->second.toRawUTF8());
    return 1;
}

static int r_setext (lua_State* L)
{
    if (const auto key = extKey (L); isShared (key))
    {
        auto& s = *self (L);
        const auto wants = kf::String::fromUTF8 (luaL_checkstring (L, 3));
        const bool saved = writeShared (key, s.sharedKnown[key], wants);
        if (saved) s.sharedKnown[key] = wants;   // not saved: the next change tries this one again
        else if (key == favouritesKey)           // a recent page is written at every visit: nothing said
        {
            kf::ui::Question w (s.processor.spec.name, "Your favourites couldn't be saved.");
            w.addButton ("OK", 1, kf::ui::Question::Key::returnKey);
            uikf::ask (w);
        }
        return 0;
    }
    self (L)->processor.ext[extKey (L)] = kf::String::fromUTF8 (luaL_checkstring (L, 3));
    return 0;
}

static int r_hasext (lua_State* L)
{
    if (const auto key = extKey (L); isShared (key)) { lua_pushboolean (L, readShared (key).value_or (kf::String()).isNotEmpty()); return 1; }
    const auto& ext = self (L)->processor.ext;
    const auto it = ext.find (extKey (L));
    lua_pushboolean (L, it != ext.end() && it->second.isNotEmpty());
    return 1;
}

// REAPER's message box, asked as Kalibre asks (inside the main window, 0002): never
// waiting for the click, which on Windows JUCE's own box did, so a script stopped there.
static int r_message (lua_State* L)
{
    kf::ui::Question w (kf::String (luaL_optstring (L, 2, self (L)->processor.spec.name)), kf::String (luaL_checkstring (L, 1)));
    w.addButton ("OK", 1, kf::ui::Question::Key::returnKey);
    uikf::ask (w);
    lua_pushinteger (L, 1);
    return 1;
}

static int r_time_precise (lua_State* L) { lua_pushnumber (L, kf::time::msCounterHiRes() / 1000.0); return 1; }

static int r_getos (lua_State* L)
{
#if KF_MAC
    lua_pushstring (L, "macOS-arm64");
#elif KF_WINDOWS
    lua_pushstring (L, "Win64");
#else
    lua_pushstring (L, "Other");
#endif
    return 1;
}

static int r_resource (lua_State* L)
{
    const auto d = kf::File::getSpecialLocation (kf::File::userApplicationDataDirectory).getChildFile ("Kalibre").getChildFile (self (L)->processor.spec.name);
    lua_pushstring (L, d.getFullPathName().toRawUTF8());
    return 1;
}

static int r_nothing (lua_State*) { return 0; }

// ---- running it ----------------------------------------------------------------

static int traceback (lua_State* L)
{
    luaL_traceback (L, L, luaL_tolstring (L, 1, nullptr), 1);
    return 1;
}

bool GfxSession::call (int nargs, int nresults)
{
    const int base = lua_gettop (L) - nargs;
    lua_pushcfunction (L, traceback);
    lua_insert (L, base);
    const int rc = lua_pcall (L, nargs, nresults, base);
    lua_remove (L, base);
    if (rc != LUA_OK)
    {
        failure = kf::String::fromUTF8 (lua_tostring (L, -1) ? lua_tostring (L, -1) : "Unknown error.");
        lua_pop (L, 1);
        return false;
    }
    return true;
}

static void reg (lua_State* L, GfxSession* s, const char* name, lua_CFunction f)
{
    lua_pushlightuserdata (L, s);
    lua_pushcclosure (L, f, 1);
    lua_setfield (L, -2, name);
}

GfxSession::GfxSession (GfxProcessor& p) : processor (p)
{
    L = luaL_newstate();
    luaL_openlibs (L);

    lua_getglobal (L, "dofile");
    lua_pushcclosure (L, embeddedDofile, 1);
    lua_setglobal (L, "dofile");

    lua_newtable (L);
    const std::pair<const char*, lua_CFunction> gfxFns[] = {
        { "init", g_init }, { "set", g_set }, { "rect", g_rect }, { "triangle", g_triangle },
        { "setfont", g_setfont }, { "getfont", g_getfont }, { "measurestr", g_measurestr },
        { "drawstr", g_drawstr }, { "update", g_update }, { "getchar", g_getchar },
        { "showmenu", g_showmenu }, { "dock", g_dock }, { "quit", g_nothing } };
    for (auto& [name, fn] : gfxFns) reg (L, this, name, fn);
    for (auto name : { "r", "g", "b", "a" }) { lua_pushnumber (L, 1); lua_setfield (L, -2, name); }
    for (auto name : { "x", "y", "w", "h", "clear", "mouse_x", "mouse_y", "mouse_cap", "mouse_wheel", "ext_retina" })
    {
        lua_pushinteger (L, 0);
        lua_setfield (L, -2, name);
    }
    lua_pushinteger (L, 14);
    lua_setfield (L, -2, "texth");
    lua_setglobal (L, "gfx");

    lua_newtable (L);
    const std::pair<const char*, lua_CFunction> reaperFns[] = {
        { "defer", r_defer }, { "atexit", r_atexit }, { "get_action_context", r_get_action_context },
        { "GetExtState", r_getext }, { "SetExtState", r_setext }, { "HasExtState", r_hasext },
        { "ShowMessageBox", r_message }, { "MB", r_message }, { "ShowConsoleMsg", r_nothing },
        { "time_precise", r_time_precise }, { "GetOS", r_getos }, { "GetResourcePath", r_resource } };
    for (auto& [name, fn] : reaperFns) reg (L, this, name, fn);
    lua_setglobal (L, "reaper");
    if (! theme::scriptsOwnLook()) { lua_pushboolean (L, 1); lua_setglobal (L, "KT_HOST"); }   // as ToolSession (0210)

    const auto path = kf::String ("<embedded>/tools/") + p.spec.id + "/" + p.spec.script;
    lua_pushcfunction (L, [] (lua_State* l) -> int
    {
        lua_getglobal (l, "dofile");
        lua_pushvalue (l, 1);
        lua_call (l, 1, 0);
        return 0;
    });
    lua_pushstring (L, path.toRawUTF8());
    inFrame = true;
    call (1, 0);   // runs the script to its first defer
    inFrame = false;
}

GfxSession::~GfxSession()
{
    if (L == nullptr) return;
    if (atexitRef != LUA_NOREF)
    {
        lua_rawgeti (L, LUA_REGISTRYINDEX, atexitRef);
        call (0, 0);
    }
    g.reset();
    lua_close (L);
}

void GfxSession::key (int code, int mods)
{
    if (keys.size() < 256) keys.push_back ({ code, mods });
}

void GfxSession::frame (int w, int h, double density, kf::ui::View* menuOver)
{
    if (L == nullptr || inFrame || failure.isNotEmpty() || deferredRef == LUA_NOREF) return;
    w = kf::largest (1, w);
    h = kf::largest (1, h);
    if (! image.isValid() || image.getWidth() != w || image.getHeight() != h)
        image = kf::draw::Image (w, h);
    scale = density;
    menuParent = menuOver;
    g = std::make_unique<kf::draw::List>();
    needsClear = true;
    cleared = false;

    refreshSize();
    setnum ("mouse_x", input.x);
    setnum ("mouse_y", input.y);
    setnum ("mouse_cap", input.buttons | input.mods);
    if (input.wheel != 0)
    {
        setnum ("mouse_wheel", getnum ("mouse_wheel", 0) + input.wheel);
        input.wheel = 0;
    }

    // Kept until the script defers another: the window is Kalibre's, so a
    // script that would close itself carries on.
    const int fn = deferredRef;
    deferredRef = LUA_NOREF;
    inFrame = true;
    lua_rawgeti (L, LUA_REGISTRYINDEX, fn);
    const bool ok = call (0, 0);
    inFrame = false;
    if (deferredRef == LUA_NOREF && ok) deferredRef = fn;
    else luaL_unref (L, LUA_REGISTRYINDEX, fn);
    // The frame drawn by the system's own canvas, over the last where the script didn't
    // clear it (REAPER's gfx keeps its picture).
    if (! g->calls.empty())
    {
        const auto last = image;
        auto drawing = std::move (g);
        image = kf::draw::Image::drawn (w, h, 1.0f, [&] (kf::draw::Canvas& c)
        {
            if (last.isValid() && ! cleared) c.drawPicture (last.shared(), { 0, 0, (float) w, (float) h }, 1.0f);
            drawing->playTo (c);
        });
    }
    g.reset();
}

kf::String GfxSession::run (const kf::String& lua)
{
    if (L == nullptr) return "no script";
    if (luaL_loadstring (L, lua.toRawUTF8()) != LUA_OK)
    {
        kf::String e = kf::String::fromUTF8 (lua_tostring (L, -1));
        lua_pop (L, 1);
        return e;
    }
    const auto before = failure;
    if (! call (0, 1)) { auto e = failure; failure = before; return e; }
    kf::String result = kf::String::fromUTF8 (luaL_tolstring (L, -1, nullptr));
    lua_pop (L, 2);
    return result;
}

// ---- the device ----------------------------------------------------------------

DevicePanel* makeGfxEditor (DeviceInstance&, GfxProcessor&);   // below

GfxProcessor::GfxProcessor (const LuaToolSpec& s)
    : spec (s)
{
    // Its panel, by kind (its device asks for it), once.
    static const bool panel = (DeviceInstance::setPanel<GfxProcessor> ([] (DeviceInstance& held, GfxProcessor& p) { return makeGfxEditor (held, p); }), true);
    (void) panel;
    current = std::make_unique<GfxSession> (*this);
}

GfxProcessor::~GfxProcessor() { current.reset(); }

void GfxProcessor::catchUpShared()
{
    // Not for the recent pages: they change at every page, and starting again leaves the page it's on.
    if (current == nullptr || current->inFrame || current->sharedKnown.count (favouritesKey) == 0) return;
    const auto now = readShared (favouritesKey);
    if (! now || *now == current->sharedKnown[favouritesKey]) return;
    current.reset();
    current = std::make_unique<GfxSession> (*this);
}

kf::audio::Processor::Description GfxProcessor::describe() const
{
    Description d;
    d.manufacturer = "Kalibre";
    d.identifier = kf::String ("tool:") + kf::String (spec.id);
    d.category = "MIDI Effect";
    d.descriptiveName = spec.name;
    return d;
}

std::vector<std::uint8_t> GfxProcessor::getState() const
{
    kf::ValueTree root ("KalibreTool");
    root.setProperty ("tool", spec.id, nullptr);
    root.setProperty ("editorWidth", editorWidth, nullptr);
    root.setProperty ("editorHeight", editorHeight, nullptr);
    kf::ValueTree e ("ext");
    for (auto& kv : ext)
    {
        kf::ValueTree item ("item");
        item.setProperty ("key", kv.first, nullptr);
        item.setProperty ("value", kv.second, nullptr);
        e.addChild (item, -1, nullptr);
    }
    root.addChild (e, -1, nullptr);
    const auto bytes = root.toBytes();
    return { bytes.begin(), bytes.end() };
}

void GfxProcessor::setState (const std::uint8_t* data, std::size_t size)
{
    const auto root = kf::ValueTree::readFromData (data, size);
    if (! root.hasType ("KalibreTool")) return;
    editorWidth = root.getProperty ("editorWidth", 0);
    editorHeight = root.getProperty ("editorHeight", 0);
    std::map<kf::String, kf::String> keep;
    for (const auto& item : root.getChildWithName ("ext"))
        keep[item.getProperty ("key").toString()] = item.getProperty ("value").toString();
    // The script reads its settings when it starts, so it starts again.
    auto restart = [this, keep] {
        current.reset();
        ext = keep;
        current = std::make_unique<GfxSession> (*this);
    };
    if (kf::messages::isThisTheMessageThread()) restart();
    else kf::messages::post (restart);
}

namespace
{
// The script's window: a picture it draws each frame, and the mouse and keys
// handed to it as gfx has them. Kalibre's own view (kf::ui, 0197 layer 2).
class GfxView : public kf::ui::View, private kf::Timer
{
public:
    explicit GfxView (GfxProcessor& p) : proc (p)
    {
        describe (kf::ui::Role::none, kf::String (p.spec.name));
        setWantsKeyboardFocus (true);
        startTimerHz (30);
    }

    void paint (kf::draw::Canvas& canvas) override
    {
        canvas.setColour (theme::ground);
        canvas.fillAll();
        if (auto* s = proc.session())
        {
            const kf::draw::Rect all (0, 0, (float) getWidth(), (float) getHeight());
            if (s->picture().isValid())
            {
                // In the theme now: a copy (made as it's changed), each colour turned to the theme's.
                auto themed = s->picture();
                theme::deviceColours (themed);
                canvas.drawPicture (themed.shared(), all, 1.0f);
            }
            if (s->error().isNotEmpty())
            {
                canvas.setColour (theme::control);
                canvas.setFont (kf::draw::ofHeight (14.0f));
                canvas.drawFittedText (kf::String (proc.spec.name) + " stopped:\n\n" + s->error(), all.reduced (16), kf::draw::topLeft, 40, 0.0f);
            }
        }
        passing.paint (canvas);
    }

    void resized() override
    {
        proc.editorWidth = getWidth();
        proc.editorHeight = getHeight();
    }

    void mouseMove (const kf::ui::Mouse& e) override { at (e); }
    void mouseEnter (const kf::ui::Mouse& e) override { at (e); }
    void mouseDrag (const kf::ui::Mouse& e) override { passing.dragged (e.position); at (e); }
    void mouseExit (const kf::ui::Mouse&) override
    {
        if (auto* s = proc.session(); s && s->input.buttons == 0) s->input.x = s->input.y = -10000;
    }
    void mouseDown (const kf::ui::Mouse& e) override
    {
        grabKeyboardFocus();
        passing.pressed (e.position);
        at (e);
        if (auto* s = proc.session())
        {
            const int b = button (e.mods);
            s->input.buttons |= b;
            fresh |= b;
        }
    }
    void mouseUp (const kf::ui::Mouse& e) override
    {
        passing.released();
        at (e);
        // A click can come and go between two frames; the button then stays
        // down until a frame has seen it.
        if (auto* s = proc.session())
        {
            for (int b : { 1, 2, 64 })
                if (s->input.buttons & b)
                {
                    if (fresh & b) letGo |= b;
                    else s->input.buttons &= ~b;
                }
        }
    }
    void mouseWheel (const kf::ui::Mouse& e, const kf::ui::Wheel& w) override
    {
        at (e);
        if (auto* s = proc.session()) s->input.wheel += w.deltaY / 0.14 * 120.0;   // a notch of a mouse wheel is about 0.14
    }
    bool keyPressed (const kf::ui::Key& k) override
    {
        using K = kf::ui::Key;
        auto* s = proc.session();
        if (s == nullptr) return false;
        const int m = mods (k.modifiers());
        s->input.mods = m;
        const int c = k.code();
        int code = 0;
        if (c == K::up) code = packed ("up");
        else if (c == K::down) code = packed ("down");
        else if (c == K::left) code = packed ("left");
        else if (c == K::right) code = packed ("rght");
        else if (c == K::pageUp) code = packed ("pgup");
        else if (c == K::pageDown) code = packed ("pgdn");
        else if (c == K::home) code = packed ("home");
        else if (c == K::end) code = packed ("end");
        else if (c == K::insert) code = packed ("ins");
        else if (c == K::deleteForward) code = packed ("del");
        else if (c == K::backspace) code = 8;
        else if (c == K::enter) code = 13;
        else if (c == K::tab) code = 9;
        else if (c == K::escape) code = 27;
        else if (c >= K::F1 && c < K::F1 + 12) code = packed (("f" + kf::String (c - K::F1 + 1)).toRawUTF8());
        if (code != 0) { s->key (code, m); return true; }
        if (m & (4 | 32))
        {
            // Command or Control: letters arrive as 1..26, as REAPER gives Ctrl+A
            const int l = c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
            if (l >= 'a' && l <= 'z') s->key (l - 'a' + 1, m);
            else s->key (c, m);
            return true;
        }
        const auto t = k.character();
        if (t >= 32 && t < 127) s->key ((int) t, m);
        else if (t >= 160) s->key (0x75000000 + (int) t, m);   // 'u' + code point
        else return false;
        return true;
    }

private:
    GfxProcessor& proc;
    int fresh = 0, letGo = 0;
    theme::Passing passing { *this };   // a click's change fades in (0207)

    double density() const { return pixelScale(); }

    void at (const kf::ui::Mouse& e)
    {
        if (auto* s = proc.session())
        {
            s->input.x = e.position.x * density();
            s->input.y = e.position.y * density();
            s->input.mods = mods (e.mods);
        }
    }

    static int button (kf::ui::Modifiers m)
    {
        if (m.isPopupMenu() || m.isRightButtonDown()) return 2;
        if (m.isMiddleButtonDown()) return 64;
        return 1;
    }

    // gfx's mouse_cap bits: 4 Command (Ctrl elsewhere), 8 Shift, 16 Option, 32 Control
    static int mods (kf::ui::Modifiers m)
    {
        int v = 0;
        if (m.isCommandDown()) v |= 4;
        if (m.isShiftDown()) v |= 8;
        if (m.isAltDown()) v |= 16;
#if KF_MAC
        if (m.isCtrlDown()) v |= 32;
#endif
        return v;
    }

    void timerCallback() override
    {
        auto* s = proc.session();
        if (s == nullptr || ! isShowing()) return;   // nothing to draw off screen (the UAT)
        // The keys held as they change, as JUCE's modifierKeysChanged told it.
        s->input.mods = mods (kf::ui::modifiersNow());
        const double d = density();
        s->frame ((int) std::lround (getWidth() * d), (int) std::lround (getHeight() * d), d, this);
        s->input.buttons &= ~letGo;
        letGo = 0;
        fresh = 0;
        passing.newFrame();
        repaint();
    }
};

// The device's window: the view, filling it.
class GfxEditor : public DevicePanel
{
public:
    // `held` is the tool as the engine holds it (its DeviceInstance), `p` the tool itself.
    GfxEditor (DeviceInstance& held, GfxProcessor& p) : DevicePanel (held), view (p)
    {
        auto* s = p.session();
        const int w = p.editorWidth > 0 ? p.editorWidth : (s ? s->preferredWidth : 760);
        const int h = p.editorHeight > 0 ? p.editorHeight : (s ? s->preferredHeight : 680);
        add (view);
        setResizable (true, true);
        setResizeLimits (460, 360, 4096, 4096);
        setSize (w, h);
    }
    void resized() override { view.setBounds (localBounds()); }

    GfxView view;   // Kalibre's own view (0197)
};
} // namespace

DevicePanel* makeGfxEditor (DeviceInstance& held, GfxProcessor& p)
{
    p.catchUpShared();
    return new GfxEditor (held, p);
}

} // namespace kal::tools
