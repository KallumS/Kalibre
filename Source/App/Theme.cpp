#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Theme.h"
#include "Pen.h"

#include <atomic>
#include <optional>
#include <unordered_map>
#include "OwnTypes.h"
#include "Uikf.h"
#include "PluginWindow.h"
#include "Editors.h"
#include "Window.h"
#if KF_MAC
 #include "WindowMac.h"
#elif KF_WINDOWS
 #include "WindowWin.h"
#elif KF_HAS_OWN_WINDOW_LINUX
 #include "WindowLinux.h"
#endif

namespace kal::theme
{

namespace
{
float textScale = 1.0f;
}

float scale() { return textScale; }

//==============================================================================
// Themes (decision 0132).
namespace
{
int paletteNow = 0;

// A colour moved lighter or darker, its hue kept, until it reads at `ratio` on `bg`.
Colour reach (Colour fg, Colour bg, double ratio)
{
    const bool up = luminance (fg) >= luminance (bg);
    float h = fg.getHue(), s = fg.getSaturation(), l = fg.getLightness();
    for (int i = 0; i < 200 && contrast (fg, bg) < ratio; ++i)
    {
        l = kf::limit (0.0f, 1.0f, l + (up ? 0.01f : -0.01f));
        fg = Colour::fromHSL (h, s, l, 1.0f);
    }
    return fg;
}

struct Spec
{
    const char* name;
    float hue, saturation;          // the greys' lean, and how strongly
    Colour accent, warnText;
    bool light = false;
    float depth = 1.0f;             // how light a dark theme's grounds are (lower: darker); how far a light one's are from white
};

Palette build (const Spec& t)
{
    Palette p {};
    p.name = t.name;
    p.light = t.light;
    auto grey = [&t] (float l, float satShare) { return Colour::fromHSL (t.hue, kf::limit (0.0f, 1.0f, t.saturation * satShare), kf::limit (0.0f, 1.0f, l), 1.0f); };
    const float accentHue = t.accent.getHue();
    if (! t.light)
    {
        const float d = t.depth;
        p.roll = grey (0.075f * d, 1.0f);   p.rowBlack = grey (0.085f * d, 1.0f);   p.rowWhite = grey (0.105f * d, 1.0f);
        p.sunken = grey (0.115f * d, 1.0f); p.lane = grey (0.135f * d, 1.0f);       p.frameHover = grey (0.15f * d, 1.0f);
        p.ground = grey (0.16f * d, 1.0f);  p.raised = grey (0.195f * d, 0.9f);     p.rule = grey (0.26f * d, 0.8f);
        p.scrollGrab = grey (0.47f, 0.5f);  p.edge = grey (0.58f, 0.4f);
        p.controlHeld = grey (0.60f, 0.25f); p.control = grey (0.70f, 0.25f);       p.controlHover = grey (0.78f, 0.25f);
        p.ink = grey (0.09f, 0.5f);
        p.textSecondary = grey (0.73f, 0.2f); p.textOnRaised = grey (0.78f, 0.2f);  p.text = grey (0.88f, 0.2f);
        p.playhead = grey (0.955f, 0.2f);
        p.rowInScale = Colour::fromHSL (accentHue, 0.25f, 0.15f * d + 0.02f, 1.0f);
        p.rowRoot = Colour::fromHSL (accentHue, 0.25f, 0.19f * d + 0.03f, 1.0f);
        p.warn = Colour (0xffD2483F);
        p.meterGreen = Colour (0xff7FD29A);
        p.meterAmber = Colour (0xffF2C46D);
        p.armAudio = Colour (0xffFF8577);
        p.armMidi = Colour (0xff7DB4E6);
    }
    else
    {
        const auto paper = [&t] (float l) { return 1.0f - (1.0f - l) * t.depth; };   // Porcelain's own, or further from white (0238)
        p.roll = grey (paper (0.985f), 1.0f);  p.rowWhite = grey (paper (0.975f), 1.0f); p.rowBlack = grey (paper (0.935f), 1.0f);
        p.sunken = grey (paper (0.945f), 1.0f); p.lane = grey (paper (0.925f), 1.0f);    p.frameHover = grey (paper (0.915f), 1.0f);
        p.ground = grey (paper (0.96f), 1.0f); p.raised = grey (paper (0.995f), 0.5f);   p.rule = grey (0.80f - 0.08f * (t.depth - 1.0f), 0.8f);
        p.scrollGrab = grey (0.55f, 0.5f); p.edge = grey (0.50f, 0.4f);
        p.controlHeld = grey (0.72f, 0.4f); p.control = grey (0.82f, 0.4f); p.controlHover = grey (0.88f, 0.4f);
        p.ink = grey (0.10f, 0.5f);
        p.textSecondary = grey (0.32f, 0.3f); p.textOnRaised = grey (0.32f, 0.3f); p.text = grey (0.12f, 0.3f);
        p.playhead = grey (0.18f, 0.3f);
        p.rowInScale = Colour::fromHSL (accentHue, 0.45f, paper (0.90f), 1.0f);
        p.rowRoot = Colour::fromHSL (accentHue, 0.45f, paper (0.85f), 1.0f);
        p.warn = Colour (0xffD2483F);
        p.meterGreen = Colour (0xff2E9E52);
        p.meterAmber = Colour (0xffC98A10);
        p.armAudio = Colour (0xffFF8577);
        p.armMidi = Colour (0xff7DB4E6);
    }
    p.accent = t.accent;
    p.accentHover = t.accent.interpolatedWith (Colour (0xffffffffu), 0.15f);   // toward white
    p.accentHeld = t.accent.darker (0.25f);
    p.warnText = t.warnText;
    // Every word 7:1 on what it sits on; things to see and grab 3:1 (0023's rule, every theme).
    for (auto bg : { p.ground, p.sunken, p.roll, p.raised, p.lane }) p.text = reach (p.text, bg, 7.2);
    for (auto bg : { p.ground, p.sunken, p.lane }) p.textSecondary = reach (p.textSecondary, bg, 7.1);
    p.textOnRaised = reach (p.textOnRaised, p.raised, 7.1);
    p.warnText = reach (p.warnText, p.ground, 7.1);
    for (auto bg : { p.control, p.accent, p.accentHover, p.armAudio, p.armMidi }) p.ink = reach (p.ink, bg, 7.1);
    // Still short (a dark accent): the fill moves, not the ink.
    for (auto* fill : { &p.control, &p.accent, &p.accentHover, &p.armAudio, &p.armMidi }) *fill = reach (*fill, p.ink, 7.1);
    p.controlHeld = reach (p.controlHeld, p.ink, 4.6);
    p.edge = reach (p.edge, p.ground, 3.2);
    p.scrollGrab = reach (p.scrollGrab, p.sunken, 3.2);
    p.focusRing = p.playhead;
    return p;
}

// The first, as Kalibre has always looked: these very values.
Palette house()
{
    return { "Midnight Yellow", accent, control, ground, ink, controlHover, controlHeld, accentHover, accentHeld, armAudio, armMidi,
             roll, sunken, lane, frameHover, raised, rule, scrollGrab, edge, playhead,
             text, textSecondary, textOnRaised, warnText, focusRing, warn, meterGreen, meterAmber,
             rowWhite, rowBlack, rowInScale, rowRoot, false };
}
} // namespace

const std::vector<Palette>& palettes()
{
    static const std::vector<Palette> all = []
    {
        std::vector<Palette> v { house() };
        const Spec specs[] {
            { "Violet Lime",   0.77f, 0.32f, Colour (0xff9BFF5A), Colour (0xffFFB08F) },
            { "Crimson Night", 0.99f, 0.40f, Colour (0xffFF7E6E), Colour (0xffFFD27A) },
            { "Obsidian",      0.70f, 0.08f, Colour (0xffC9B6FF), Colour (0xffFF9E96), false, 0.45f },
            { "Porcelain",     0.60f, 0.10f, Colour (0xff7CC6FF), Colour (0xffA3261C), true },
            { "Cobalt Flare",  0.62f, 0.42f, Colour (0xffFF8A70), Colour (0xffFFD86E) },
            { "Emerald Glow",  0.38f, 0.32f, Colour (0xff6CFF8E), Colour (0xffFFA796) },
            { "Ember Gold",    0.03f, 0.34f, Colour (0xffFFCB45), Colour (0xffFF9E96) },
            { "Frostbite",     0.55f, 0.34f, Colour (0xff8FF3FF), Colour (0xffFFA99E) },
            { "Copper Tide",   0.47f, 0.38f, Colour (0xffFFA04D), Colour (0xffFFA9C9) },
            { "Plum Gold",     0.86f, 0.24f, Colour (0xffFFD166), Colour (0xffFFA99E) },
            // Four more, making fifteen (0238): at the end, as the theme chosen is kept by its place.
            { "Charcoal Pink",  0.92f, 0.02f, Colour (0xffFF6FB5), Colour (0xffFFD27A), false, 1.35f },
            { "Olive Orchid",   0.17f, 0.48f, Colour (0xffE58CFF), Colour (0xffFFB08F), false, 0.90f },
            { "Bronze Teal",    0.09f, 0.45f, Colour (0xff3FE6D0), Colour (0xffFF9E96), false, 1.10f },
            { "Sandstone Jade", 0.11f, 0.55f, Colour (0xff38DB96), Colour (0xffA3261C), true, 1.8f },
        };
        for (auto& s : specs) v.push_back (build (s));
        return v;
    }();
    return all;
}

int currentPalette() { return paletteNow; }

Colour fade (Colour c, float depth)
{
    return palettes()[(size_t) paletteNow].light ? c.interpolatedWith (ground, 0.9f * (1.0f - depth)) : c.withMultipliedBrightness (depth);
}

namespace
{
// A device's colour in the theme now, worked out once (deviceColour keeps them).
Colour themedForDevice (Colour c, bool keepGolds)
{
    const auto& house = palettes().front();
    const auto& now = palettes()[(size_t) paletteNow];
    // Nothing is swapped for the theme's colour of the same name: a grey is a button's
    // fill in one tool and words in another (Orchestration Helper writes its families in
    // Kalibre's control grey), and Porcelain's light accent wants dark words where the
    // ramp makes them light. The ramp keeps every pair as far apart as they were.
    // The ramp: the house greys by brightness, each standing for the same in the theme now;
    // past its ends, toward black and white (swapped in a light theme).
    struct Stop { double y; Colour now; };
    std::vector<Stop> ramp;
    // Grounds and words only (not the ink on the accent, nor raised menus, which a
    // light theme makes lighter than its ground), each one further from the ground
    // than the last in the theme now too, so edges between them stay smooth.
    const Colour Palette::* roles[] { &Palette::roll, &Palette::sunken, &Palette::lane, &Palette::ground,
                                      &Palette::rule, &Palette::scrollGrab, &Palette::edge,
                                      &Palette::textSecondary, &Palette::text, &Palette::playhead };
    std::vector<Stop> all;
    for (auto role : roles) all.push_back ({ luminance (house.*role), now.*role });
    std::sort (all.begin(), all.end(), [] (const Stop& a, const Stop& b) { return a.y < b.y; });
    ramp.push_back ({ 0.0, now.light ? Colour (0xffffffffu) : Colour (0xff000000u) });   // white, black
    for (const auto& stop : all)
    {
        const double was = luminance (ramp.back().now), is = luminance (stop.now);
        if (ramp.size() == 1 || (now.light ? is <= was : is >= was)) ramp.push_back (stop);
    }
    ramp.push_back ({ 1.0, now.light ? Colour (0xff000000u) : Colour (0xffffffffu) });

    const double y = luminance (c);
    size_t i = 1;
    while (i + 1 < ramp.size() && ramp[i].y < y) ++i;
    const auto& lo = ramp[i - 1];
    const auto& hi = ramp[i];
    const double t = hi.y > lo.y ? kf::limit (0.0, 1.0, (y - lo.y) / (hi.y - lo.y)) : 0.0;
    const Colour grey = lo.now.interpolatedWith (hi.now, (float) t);
    double target = luminance (lo.now) + t * (luminance (hi.now) - luminance (lo.now));

    // A colour: its hue, the house accent's yellow turned to the theme's accent, as bright as the ramp says.
    float h, sat, l;
    c.getHSL (h, sat, l);
    const float chroma = (float) (std::max ({ c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() })
                                - std::min ({ c.getFloatRed(), c.getFloatGreen(), c.getFloatBlue() }));
    float dh = std::abs (h - house.accent.getHue());
    dh = std::min (dh, 1.0f - dh);
    // All the way or not at all: part of the way round the wheel is a hue neither
    // chose (Reverberator's orange came out olive in Porcelain, on its way to blue).
    // The family's highlights run from Kalibre's yellow to Reverberator's orange.
    // And no brighter than the theme's accent is: yellow is nearly as bright as white, so at its
    // brightness another accent was washed out to nothing (Crimson Night's coral came out a pale
    // pink, 0205). In a light theme, where a script's words on it come out light, no darker than
    // a clear blue is: as dark as yellow is bright, it was nearly black.
    if (dh < (keepGolds ? 0.01f : 0.08f) && sat >= 0.3f)
    {
        float ah, asat, al;
        now.accent.getHSL (ah, asat, al);
        h = ah;
        sat *= asat;
        target = now.light ? std::max (target, 0.13) : std::min (target, luminance (now.accent));
    }
    // A gold kept gold, in a light theme: as dark as it was bright, it was nearly black.
    else if (keepGolds && now.light && dh < 0.06f && sat >= 0.3f) target = 0.13 + target * 0.5;
    float a = 0, b = 1;
    for (int k = 0; k < 20; ++k)
    {
        const float m = (a + b) * 0.5f;
        (luminance (Colour::fromHSL (h, sat, m, 1.0f)) < target ? a : b) = m;
    }
    const Colour tinted = Colour::fromHSL (h, sat, (a + b) * 0.5f, 1.0f);
    // Greys (and near) are the ramp's own; colours keep theirs.
    const float colourful = kf::limit (0.0f, 1.0f, (chroma - 0.05f) / 0.10f);
    return grey.interpolatedWith (tinted, colourful).withAlpha (c.getAlpha());
}

struct DeviceColours
{
    bool keepGolds = false;
    int palette = -1;
    std::unordered_map<std::uint32_t, std::uint32_t> made;
    // In front of it, a table of the last colour met at each of 64K places (a frame
    // meets the same few thousand over and over): most pixels found in one look.
    std::vector<std::uint64_t> quick = std::vector<std::uint64_t> (65536, 0);
    void fresh()
    {
        if (palette == paletteNow) return;
        made.clear();
        std::fill (quick.begin(), quick.end(), 0);
        palette = paletteNow;
    }
    std::uint32_t get (std::uint32_t argb)   // opaque
    {
        const std::uint32_t slot = ((argb * 2654435761u) >> 16) & 0xffffu;
        const std::uint64_t q = quick[slot];
        if ((std::uint32_t) (q >> 32) == argb) return (std::uint32_t) q;
        if (made.size() > 65536) made.clear();
        std::uint32_t out;
        if (auto it = made.find (argb); it != made.end()) out = it->second;
        else made.emplace (argb, out = themedForDevice (Colour (argb), keepGolds).getARGB());
        quick[slot] = ((std::uint64_t) argb << 32) | out;
        return out;
    }
};

DeviceColours& deviceColourCache()
{
    // The message thread's (where devices draw); another thread has its own.
    thread_local DeviceColours cache;
    return cache;
}
} // namespace

namespace { std::atomic<bool> theirOwn { false }; }
bool scriptsOwnLook() { return theirOwn.load(); }
void setScriptsOwnLook (bool on) { theirOwn = on; }

Colour deviceColour (Colour c)
{
    if (c.getAlpha() == 0 || scriptsOwnLook()) return c;
    // Kept without their alpha, which stays as it was.
    auto& cache = deviceColourCache();
    cache.fresh();
    return Colour (cache.get (c.getARGB() | 0xff000000u)).withAlpha (c.getAlpha());
}

Colour deviceColourKeepingGolds (Colour c)
{
    if (c.getAlpha() == 0 || scriptsOwnLook()) return c;
    thread_local DeviceColours cache { true };
    cache.fresh();
    return Colour (cache.get (c.getARGB() | 0xff000000u)).withAlpha (c.getAlpha());
}

void deviceColours (kf::draw::Image& image)
{
    if (! image.isValid() || scriptsOwnLook()) return;
    auto& cache = deviceColourCache();
    cache.fresh();
    std::uint32_t lastIn = 0, lastOut = 0;
    for (auto& word : image.edit().pixels)
    {
        // Opaque (nearly all): the word as it is (0xAARRGGBB, premultiplied).
        if ((word >> 24) == 0xffu)
        {
            if (word != lastIn) { lastIn = word; lastOut = cache.get (word); }
            word = lastOut | 0xff000000u;
            continue;
        }
        if ((word >> 24) == 0) continue;
        uint8_t a, r, g, b;
        kf::draw::unpremultiplied (word, a, r, g, b);
        const std::uint32_t in = 0xff000000u | ((std::uint32_t) r << 16) | ((std::uint32_t) g << 8) | b;
        if (in != lastIn) { lastIn = in; lastOut = cache.get (in); }
        word = kf::draw::premultiplied (a, (uint8_t) ((lastOut >> 16) & 255), (uint8_t) ((lastOut >> 8) & 255), (uint8_t) (lastOut & 255));
    }
}

Colour veil()
{
    return palettes()[(size_t) paletteNow].light ? textSecondary.withAlpha (0.22f) : ink.withAlpha (0.45f);
}

Colour underWords (Colour c, float depth, Colour words)
{
    return reach (fade (c, depth), words, 7.1);
}

static const Colour black (0xff000000), white (0xffffffff);
static bool light() { return palettes()[(size_t) paletteNow].light; }
bool whiteMarks() { return light(); }
Colour marks() { return light() ? white : black; }

Colour trackColour (Colour kept)
{
    if (! light()) return reach (kept, black, 4.5);   // those offered are as they are; one from elsewhere stays nearer its own
    // The same sixteen, deeper.
    static constexpr std::uint32_t deep[] { 0xff4E5562, 0xff0050C0, 0xff00605C, 0xff386000, 0xff7A4C00, 0xff983600, 0xffB00040, 0xff8A00AC,
                                            0xff4030E0, 0xff005A86, 0xff00663A, 0xff5A5600, 0xffA80078, 0xffB00808, 0xff7000D0, 0xff6A4030 };
    const auto& all = trackColours();
    for (size_t i = 0; i < std::size (deep); ++i) if (all[i].getARGB() == kept.getARGB()) return Colour (deep[i]);
    return reach (contrast (kept, white) < 1.1 ? Colour (0xfff0f0f0) : kept, white, 4.5);   // white itself has no way down
}

// Toward the grey that's as light as it is, so what's written on it reads as well.
static Colour greyer (Colour c, float howMuch)
{
    const double y = luminance (c);
    const auto v = (std::uint8_t) kf::roundToInt (255.0 * (y <= 0.0031308 ? 12.92 * y : 1.055 * std::pow (y, 1.0 / 2.4) - 0.055));
    return c.interpolatedWith (Colour (0xff000000u | ((std::uint32_t) v << 16) | ((std::uint32_t) v << 8) | v), howMuch);
}

Colour noteBody (Colour c, float shade) { return shade >= 1.0f ? c : reach (greyer (fade (c, shade), 1.2f * (1.0f - shade)), marks(), std::min (7.0, contrast (c, marks()))); }
Colour clipBody (Colour c, bool muted) { return muted ? greyer (c, 0.75f) : c; }

Colour clearOf (Colour c, Colour behind, double ratio) { return reach (c, behind, ratio); }

Colour galaxyColour (int which)
{
    static constexpr float along[] { 0.0f, 0.8f, 0.4f, 0.2f, 0.6f }, light[] { 0.62f, 0.76f, 0.54f };
    const float from = roll.getHue(), to = accent.getHue();
    float turn = to - from;
    turn -= std::round (turn);                                            // the short way round
    if (std::abs (turn) < 0.28f) turn = turn < 0.0f ? -0.28f : 0.28f;     // the ground and the accent much alike: further, to tell them apart
    const float start = to - turn;
    const float hue = start + turn * along[which % 5] + 0.05f * turn * (float) ((which / 5) % 3);
    return clearOf (Colour::fromHSL (hue - std::floor (hue), 0.78f, light[(which / 5) % 3], 1.0f), roll);
}

std::uint32_t savedTrackColour (std::uint32_t colour)
{
    static constexpr std::uint32_t before[] { 0xffA9AFBA, 0xff6FA8DC, 0xff7FC8B6, 0xff9DCB7A, 0xffE3C26F, 0xffE89A6B, 0xffE07A86, 0xffB892D9,
                                              0xff7387F2, 0xff45C4E0, 0xff55C96B, 0xffA9B545, 0xffF285C6, 0xffF0605A, 0xffA07DF0, 0xffB5835A };
    for (size_t i = 0; i < std::size (before); ++i) if (before[i] == colour) return trackColours()[i].getARGB();
    return colour;
}

// Four across: stretched, a picture one across fades out at its sides.
static kf::draw::PictureRef shade (Colour c, float top, float foot)
{
    auto p = kf::draw::Picture::make (4, 64);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 4; ++x)
            p->pixels[(size_t) (y * 4 + x)] = kf::draw::premultiplied ((std::uint8_t) kf::roundToInt (255.0f * (top + (foot - top) * (float) y / 63.0f)), c.getRed(), c.getGreen(), c.getBlue());
    return p;
}

const kf::draw::PictureRef& clipShade (bool words)
{
    static const auto darker = shade (black, 0.0f, 0.2f), lighter = shade (white, 0.26f, 0.0f), paler = shade (white, 0.0f, 0.45f);
    if (words) return light() ? paler : darker;
    return light() ? darker : lighter;
}

const kf::draw::PictureRef& noteShade()
{
    static const auto darker = shade (black, 0.0f, 0.2f), lighter = shade (white, 0.3f, 0.0f);
    return light() ? darker : lighter;
}

kf::draw::PictureRef waveShade (Colour ground)
{
    static Colour of;
    static kf::draw::PictureRef made;
    if (made == nullptr || of != ground) { of = ground; made = shade (ground, 0.0f, 0.2f); }
    return made;
}

Colour lit (Colour c, float howMuch)
{
    return howMuch <= 0.0f ? c : c.interpolatedWith (Colour (0xffffffff).withAlpha (c.getFloatAlpha()), 0.5f * howMuch);
}

void usePalette (int index)
{
    const auto& all = palettes();
    index = kf::limit (0, (int) all.size() - 1, index);
    paletteNow = index;
    const auto& p = all[(size_t) index];
    accent = p.accent; control = p.control; ground = p.ground; ink = p.ink;
    controlHover = p.controlHover; controlHeld = p.controlHeld; accentHover = p.accentHover; accentHeld = p.accentHeld;
    armAudio = p.armAudio; armMidi = p.armMidi;
    roll = p.roll; sunken = p.sunken; lane = p.lane; frameHover = p.frameHover; raised = p.raised; rule = p.rule;
    scrollGrab = p.scrollGrab; edge = p.edge; playhead = p.playhead;
    text = p.text; textSecondary = p.textSecondary; textOnRaised = p.textOnRaised; warnText = p.warnText; focusRing = p.focusRing;
    warn = p.warn; meterGreen = p.meterGreen; meterAmber = p.meterAmber;
    rowWhite = p.rowWhite; rowBlack = p.rowBlack; rowInScale = p.rowInScale; rowRoot = p.rowRoot;
}

void setScale (float s) { textScale = kf::limit (textSizes().front() / 100.0f, textSizes().back() / 100.0f, s); }

double luminance (Colour c)
{
    auto lin = [] (std::uint8_t v)
    {
        const auto s = v / 255.0;
        return s <= 0.04045 ? s / 12.92 : std::pow ((s + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin (c.getRed()) + 0.7152 * lin (c.getGreen()) + 0.0722 * lin (c.getBlue());
}

double contrast (Colour a, Colour b)
{
    auto la = luminance (a), lb = luminance (b);
    if (la < lb) std::swap (la, lb);
    return (la + 0.05) / (lb + 0.05);
}

kf::draw::Font font (float points, bool bold) { return { points * textScale, bold }; }

void drawFocusRing (Pen& g, kf::draw::Rect area, float radius)
{
    g.setColour (focusRing);
    const auto w = (float) focusRingWidth;
    g.drawRoundedRectangle (area.reduced (w * 0.5f), radius, w);
}

kf::String wrapTip (const kf::String& text)
{
    // The same few tips over and over (a thousand strips, a dozen buttons each): kept once wrapped.
    static thread_local std::unordered_map<std::string, kf::String> kept;
    const auto key = text.toStdString();
    if (const auto it = kept.find (key); it != kept.end()) return it->second;
    std::vector<kf::String> lines;
    for (auto& paragraph : kf::fromLines (text))
    {
        kf::String line;
        for (auto& word : kf::fromTokens (paragraph, " ", ""))
        {
            if (line.isNotEmpty() && line.length() + 1 + word.length() > tooltipColumns)
            {
                lines.push_back (line);
                line.clear();
            }
            line << (line.isEmpty() ? "" : " ") << word;
        }
        lines.push_back (line);
    }
    if (kept.size() >= 512) kept.clear();
    return kept[key] = kf::join (lines, "\n");
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    kf::ui::setLook (this);
    // Kalibre's words are measured by the system's own (Core Text, DirectWrite, Pango:
    // what Kalibre's windows draw them with, 0199 layer 7, piece 6, step 8).
    kf::draw::setMeasurer (&kf::draw::systemMeasurer());
}

LookAndFeel::~LookAndFeel()
{
    if (kf::ui::look() == this) kf::ui::setLook (nullptr);
}

// A button (0197 layer 4): rounded, its fill the theme's control (the accent, or its own
// colour, when on; a second "on" colour in its right half), lighter under the pointer and
// darker held; its words centred, smaller in a short button.
void drawTabGround (Pen& g, kf::draw::Rect r, float corner, bool onSunken)
{
    g.setColour (onSunken ? roll : sunken);
    g.fillRoundedRectangle (r, corner);
}

void drawTabPill (Pen& g, kf::draw::Rect r, const std::vector<const kf::ui::Button*>& tabs, float corner)
{
    // A soft shadow under it, so it sits on the ground it slides along.
    for (int k = 3; k >= 1; --k)
    {
        g.setColour (Colour (0xff000000u).withAlpha (palettes()[(size_t) paletteNow].light ? 0.04f : 0.10f));
        g.fillRoundedRectangle (r.translated (0.0f, 1.0f).expanded ((float) k * 0.7f), corner + (float) k * 0.7f);
    }
    g.setColour (accent);
    g.fillRoundedRectangle (r, corner);
    // The names it's over, in the ink, cut at its edges: readable all the way along.
    g.saveState();
    g.reduceClipRegion (r.toNearestInt());
    g.setColour (ink);
    for (auto* b : tabs)
    {
        const auto at = b->bounds();
        if (at.right() <= r.x || at.x >= r.right() || at.bottom() <= r.y || at.y >= r.bottom()) continue;
        g.setFont (font (b->getHeight() < px (24) ? smallPoints : bodyPoints));
        g.setColour (ink);
        g.drawText (b->getButtonText(), at.toNearestInt().reduced (2, 0), kf::draw::centred, true);
        if (b->hasKeyboardFocus()) drawFocusRing (g, at.reduced (1.0f), cornerRadius);
    }
    g.restoreState();
}

void drawRowWash (Pen& g, int w, int h, float over, float chosen)
{
    const auto r = kf::draw::Rect (0.0f, 0.0f, (float) w, (float) h).reduced ((float) style::tight, 1.0f);
    if (over > 0.0f && chosen < 1.0f) { g.setColour (frameHover.interpolatedWith (rule, 0.35f).withAlpha (over)); g.fillRoundedRectangle (r, style::cornerSmall); }
    if (chosen > 0.0f) { g.setColour (rule.withAlpha (chosen)); g.fillRoundedRectangle (r, style::cornerSmall); }
}

void drawFavouriteStar (Pen& g, kf::draw::Rect r, float on)
{
    const auto star = [&] (float size)
    {
        kf::draw::Shape p;   // a star's points, as JUCE's addStar
        p.addStar (r.getCentre(), 5, size * 0.45f, size, 0);
        return p;
    };
    const float size = kf::smallest (r.getWidth(), r.getHeight()) * 0.42f;
    // Halfway there it's a fifth larger, and back to its size as it arrives.
    const float swell = 1.0f + 0.2f * 4.0f * on * (1.0f - on);
    if (on < 1.0f) { g.setColour (edge); g.strokePath (star (size * swell), kf::draw::Stroke (1.2f)); }
    if (on > 0.0f) { g.setColour (accent); g.fillPath (star (size * swell * on)); }
}

void drawFold (Pen& g, kf::draw::Point c, float size, float open, Colour colour)
{
    // Pointing right, turned a quarter to point down. A chevron: a triangle this near to even sides
    // looks to point backwards halfway round.
    const float turn = open * 1.5707963f, cs = std::cos (turn), sn = std::sin (turn);
    const auto at = [&] (float x, float y) { return kf::draw::Point { c.x + (x * cs - y * sn) * size, c.y + (x * sn + y * cs) * size }; };
    kf::draw::Shape chevron;
    chevron.startNewSubPath (at (-0.22f, -0.45f));
    chevron.lineTo (at (0.23f, 0.0f));
    chevron.lineTo (at (-0.22f, 0.45f));
    g.setColour (colour);
    g.strokePath (chevron, kf::draw::Stroke (kf::largest (1.5f, size * 0.2f)));
}

// A button's words in its middle: squeezed a little when there isn't the room, then cut short.
static void drawButtonWords (Pen& g, const kf::ui::Button& b)
{
    const auto area = kf::draw::IntRect (0, 0, b.getWidth(), b.getHeight()).reduced (2, 0);
    if (kf::draw::textWidthInt (b.getButtonText(), g.getCurrentFont()) > area.getWidth()) g.drawFittedText (b.getButtonText(), area, kf::draw::centred, 1, 0.75f);
    else g.drawText (b.getButtonText(), area, kf::draw::centred, true);
}

namespace
{
// A button in a lively panel (0207): the same colours, one passing into the next, and pressed in
// by a hair as it's held.
void drawLivelyButton (Pen& g, const kf::ui::Button& b)
{
    const auto s = b.shown();
    const bool enabled = b.isEnabled();
    const auto onIs = b.onFill.has_value() ? Colour (b.onFill->argb) : accent;
    const auto onOver = b.onFill.has_value() ? onIs.brighter (0.08f) : accentHover, onHeld = b.onFill.has_value() ? onIs.darker (0.2f) : accentHeld;
    const auto area = kf::draw::Rect (0.0f, 0.0f, (float) b.getWidth(), (float) b.getHeight()).reduced (1.0f + s.down * 0.75f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    auto words = ink;
    if (b.flat)
    {
        // One of a set of tabs: a wash under the pointer where it isn't on. What says which is
        // on goes over it, with the words under it in the ink (drawTabPill).
        if (enabled && s.over > 0.0f && s.on < 1.0f) { g.setColour (rule.withAlpha (s.over * (1.0f - s.on) * 0.8f)); g.fillRoundedRectangle (area, radius); }
        words = text;
    }
    else
    {
        g.setColour (enabled ? control.interpolatedWith (controlHover, s.over).interpolatedWith (controlHeld, s.down) : rule);
        g.fillRoundedRectangle (area, radius);
        // Lit from its middle outwards.
        if (enabled && s.on > 0.0f)
        {
            const auto light = [&] (Colour is, Colour over, Colour held) { g.setColour (is.interpolatedWith (over, s.over).interpolatedWith (held, s.down).withAlpha (s.on)); };
            const auto lit = area.reduced (area.getWidth() * 0.5f * (1.0f - s.on), 0.0f);
            light (onIs, onOver, onHeld);
            g.fillRoundedRectangle (lit, radius);
            if (b.onFill.has_value() && b.onFillRight.has_value())
            {
                const Colour two (b.onFillRight->argb);
                g.saveState();
                g.reduceClipRegion (area.withLeft (area.getCentreX()).toNearestInt());
                light (two, two.brighter (0.08f), two.darker (0.2f));
                g.fillRoundedRectangle (lit, radius);
                g.restoreState();
            }
        }
    }
    if (b.hasKeyboardFocus()) drawFocusRing (g, area, radius);
    g.setFont (font (b.getHeight() < px (24) ? smallPoints : bodyPoints));
    g.setColour (enabled ? words : edge);
    drawButtonWords (g, b);
}
} // namespace

void LookAndFeel::drawButton (kf::draw::Canvas& c, const kf::ui::Button& b, bool highlighted, bool down)
{
    Pen g (c);
    const auto on = b.getToggleState();
    if (b.isLively()) { drawLivelyButton (g, b); return; }
    const bool ownOn = on && b.onFill.has_value();
    const auto onFill = ownOn ? Colour (b.onFill->argb) : accent;
    auto fill = on ? onFill : control;
    if (! b.isEnabled()) fill = rule;
    else if (down) fill = on ? (ownOn ? onFill.darker (0.2f) : accentHeld) : controlHeld;
    else if (highlighted) fill = on ? (ownOn ? onFill.brighter (0.08f) : accentHover) : controlHover;

    const auto area = kf::draw::Rect (0.0f, 0.0f, (float) b.getWidth(), (float) b.getHeight()).reduced (1.0f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    g.setColour (fill);
    g.fillRoundedRectangle (area, radius);
    if (ownOn && b.onFillRight.has_value() && b.isEnabled())
    {
        Colour two (b.onFillRight->argb);
        if (down) two = two.darker (0.2f); else if (highlighted) two = two.brighter (0.08f);
        g.saveState();
        g.reduceClipRegion (area.withLeft (area.getCentreX()).toNearestInt());
        g.setColour (two);
        g.fillRoundedRectangle (area, radius);
        g.restoreState();
    }
    if (b.hasKeyboardFocus()) drawFocusRing (g, area, radius);

    g.setFont (font (b.getHeight() < px (24) ? smallPoints : bodyPoints));
    g.setColour (b.isEnabled() ? ink : edge);
    drawButtonWords (g, b);
}

float LookAndFeel::buttonWidth (const kf::ui::Button& b, float height)
{
    const auto w = kf::draw::textWidthInt (b.getButtonText(), drawFont());
    return (float) kf::largest (kf::roundToInt (height), w + 2 * px (buttonPadding));
}

// A tick box (0197 layer 4): a rounded square, the accent with a tick when ticked; its
// words beside it.
void LookAndFeel::drawTickBox (kf::draw::Canvas& c, const kf::ui::TickBox& b, bool highlighted, bool)
{
    Pen g (c);
    const auto w = (float) kf::smallest (px (16), b.getHeight() - 4), h = w;
    kf::draw::Rect box (2.0f, ((float) b.getHeight() - w) * 0.5f, w, h);
    const bool ticked = b.getToggleState(), enabled = b.isEnabled();
    g.setColour (ticked ? accent : (highlighted ? frameHover : sunken));
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (ticked ? accentHeld : edge);
    g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
    if (ticked)
    {
        kf::draw::Shape p;
        p.startNewSubPath (box.getX() + w * 0.22f, box.getCentreY());
        p.lineTo (box.getX() + w * 0.43f, box.getBottom() - h * 0.25f);
        p.lineTo (box.getRight() - w * 0.2f, box.getY() + h * 0.25f);
        g.setColour (enabled ? ink : edge);
        g.strokePath (p, kf::draw::Stroke (2.0f));
    }
    if (b.hasKeyboardFocus()) drawFocusRing (g, box.expanded (3.0f), 4.0f);
    g.setColour (enabled ? text : textSecondary);
    g.setFont (font());
    g.drawFittedText (b.getButtonText(), kf::draw::IntRect (0, 0, b.getWidth(), b.getHeight()).withTrimmedLeft (kf::roundToInt (w) + 8),
                      kf::draw::centredLeft, 1);
}

// ---- the drawn menu (0199 layer 5) ----

namespace
{
// A menu item's words fit its height: the font at most the height over 1.3.
kf::draw::Font menuFontFor (kf::draw::Font f, float height)
{
    return kf::draw::heightOf (f) > height / 1.3f ? kf::draw::ofHeight (height / 1.3f, f) : f;
}
} // namespace

// An item: as high as asked (else 1.3 times its font), as wide as its words and twice its
// height. A separator: 50 wide, a tenth of the height asked (else 10).
kf::draw::Point LookAndFeel::menuItemSize (const kf::String& measured, bool separator, int standardHeight)
{
    const bool asked = standardHeight > 0;
    if (separator) return { 50.0f, (float) (asked ? standardHeight / 10 : 10) };
    const auto f = asked ? menuFontFor (font(), (float) standardHeight) : font();
    const int h = asked ? standardHeight : kf::roundToInt (kf::draw::heightOf (f) * 1.3f);
    return { (float) (kf::draw::textWidthInt (measured, f) + h * 2), (float) h };
}

// A heading: an item's size, half again as high and a quarter wider (in whole points).
kf::draw::Point LookAndFeel::menuHeaderSize (const kf::String& t)
{
    const auto item = menuItemSize (t, false, -1);
    const int w = (int) item.x, h = (int) item.y;
    return { (float) (w + w / 4), (float) (h + h / 2) };
}

int LookAndFeel::menuBorder() { return 2; }
int LookAndFeel::menuColumnGap() { return 0; }

void LookAndFeel::drawMenuBackground (kf::draw::Canvas& c, float w, float h)
{
    Pen g (c);
    g.fillAll (raised);
    g.setColour (rule);
    g.drawRect (kf::draw::IntRect (0, 0, (int) w, (int) h), 1);
}

// The tick: a check mark of eight points (a short stroke down and a long one up, each a
// little over a unit thick, as the kept pictures of the menus show it), fitted twice as
// wide as it's high.
kf::draw::Shape tickShape (float height)
{
    static const float points[][2] = { { 6.3381500244140625f, 4.647398948669434f }, { 7.74855375289917f, 3.94219708442688f },
                                       { 9.71965217590332f, 7.884394645690918f }, { 8.309248924255371f, 7.884394645690918f },
                                       { 12.251445770263672f, -2.980232238769531e-07f }, { 13.661849975585938f, 0.7052014470100403f },
                                       { 9.014450073242188f, 10.0f }, { 6.3381500244140625f, 4.647398948669434f } };
    kf::draw::Shape tick;
    tick.startNewSubPath (points[0][0], points[0][1]);
    for (size_t i = 1; i < std::size (points); ++i) tick.lineTo (points[i][0], points[i][1]);
    tick.closeSubPath();
    tick.scaleToFit ({ 0, 0, height * 2.0f, height }, true);
    return tick;
}

// An item: a separator a faint line across its middle; else lit (when it can be chosen)
// with the theme's rule, greyed at half; a tick before its words when ticked, an arrow
// at its right when it opens a submenu, and its keys' words at its right.
void LookAndFeel::drawMenuItem (kf::draw::Canvas& c, kf::draw::Rect a, const kf::ui::Menu::Item& item, bool highlighted, bool hasSubMenu)
{
    Pen g (c);
    const kf::draw::IntRect area ((int) a.x, (int) a.y, (int) a.w, (int) a.h);
    if (item.isSeparator())
    {
        auto r = area.reduced (5, 0);
        r.removeFromTop (kf::roundToInt (((float) r.getHeight() * 0.5f) - 0.5f));
        g.setColour (text.withAlpha (0.3f));
        g.fillRect (r.removeFromTop (1));
        return;
    }
    const auto textColour = item.coloured ? Colour (item.colour) : text;
    auto r = area.reduced (1);
    if (highlighted && item.enabled)
    {
        g.setColour (rule);
        g.fillRect (r);
        g.setColour (text);
    }
    else
        g.setColour (textColour.withMultipliedAlpha (item.enabled ? 1.0f : 0.5f));
    r.reduce (kf::smallest (5, area.getWidth() / 20), 0);
    const auto maxFontHeight = (float) r.getHeight() / 1.3f;
    const auto f = menuFontFor (font(), (float) r.getHeight());
    g.setFont (f);
    const auto iconArea = r.removeFromLeft (kf::roundToInt (maxFontHeight)).toFloat();
    if (item.ticked)
    {
        auto tick = tickShape (1.0f);
        // The tick fitted, its shape kept, to the icon's place less a fifth each side.
        const auto box = iconArea.reduced (iconArea.getWidth() / 5, 0);
        tick.applyTransform (tick.transformToFit (box, true));
        g.fillPath (tick);
    }
    if (hasSubMenu)
    {
        const auto arrowH = 0.6f * kf::draw::ascentOf (font());
        const auto x = (float) r.removeFromRight ((int) arrowH).getX();
        const auto halfH = (float) r.getCentreY();
        kf::draw::Shape path;
        path.startNewSubPath (x, halfH - arrowH * 0.5f);
        path.lineTo (x + arrowH * 0.6f, halfH);
        path.lineTo (x, halfH + arrowH * 0.5f);
        g.strokePath (path, kf::draw::Stroke (2.0f));
    }
    r.removeFromRight (3);
    g.drawFittedText (item.text, r, kf::draw::centredLeft, 1);
    if (item.keys.isNotEmpty())
    {
        // The keys' words three quarters of the item's, at its right.
        g.setFont (kf::draw::ofHeight (kf::draw::heightOf (f) * 0.75f, f));
        g.drawText (item.keys, r, kf::draw::centredRight, true);
    }
}

void LookAndFeel::drawMenuHeader (kf::draw::Canvas& c, kf::draw::Rect a, const kf::String& t)
{
    Pen g (c);
    g.setFont (font (bodyPoints, true));   // the menu's font, bold
    g.setColour (textOnRaised);
    g.drawFittedText (t, (int) a.x + 12, (int) a.y, (int) a.w - 16, (int) (a.h * 0.8f), kf::draw::bottomLeft, 1);
}

void LookAndFeel::drawMenuScrollArrow (kf::draw::Canvas& c, kf::draw::Rect a, bool up)
{
    Pen g (c);
    // A band of the menu's colour, see-through, and a triangle the way it scrolls.
    g.setColour (raised.withAlpha (0.8f));
    g.fillRect (a.x + 1.0f, a.y + 1.0f, a.w - 2.0f, a.h - 2.0f);
    const auto hw = a.x + a.w * 0.5f, arrowW = a.h * 0.3f;
    const auto y1 = a.y + a.h * (up ? 0.6f : 0.3f), y2 = a.y + a.h * (up ? 0.3f : 0.6f);
    kf::draw::Shape p;
    p.addTriangle (hw - arrowW, y1, hw + arrowW, y1, hw, y2);
    g.setColour (text.withAlpha (0.5f));
    g.fillPath (p);
}

void LookAndFeel::drawFileBrowserRow (kf::draw::Canvas& c, float w, float h, const kf::String& filename, const kf::String& size,
                                      const kf::String& time, bool isDirectory, bool chosen)
{
    kf::ui::Look::drawFileBrowserRowPlain (c, w, h, filename, size, time, isDirectory, chosen, rule, text, textOnRaised, text);
}

kf::draw::Colour LookAndFeel::fileBrowserArrow() { return text; }

void LookAndFeel::drawFileChooserHeader (kf::draw::Canvas& c, kf::draw::Rect area, const kf::String& title, const kf::String& instructions)
{
    kf::ui::Look::drawFileChooserHeaderPlain (c, area, title, instructions, text);
}

// The menu bar (Windows and Linux): a name as wide as its words and the bar's height; the
// bar the theme's ground with a rule under it; a name raised under the pointer or open.
int LookAndFeel::menuBarItemWidth (const kf::String& t, int barHeight)
{
    return kf::draw::textWidthInt (t, drawFont()) + barHeight;
}

void LookAndFeel::drawMenuBarBackground (kf::draw::Canvas& c, float w, float h, bool)
{
    Pen g (c);
    g.fillAll (ground);
    g.setColour (rule);
    g.fillRect (0, (int) h - 1, (int) w, 1);
}

void LookAndFeel::drawMenuBarItem (kf::draw::Canvas& c, float w, float h, int, const kf::String& t, bool over, bool open, bool)
{
    Pen g (c);
    if (open || over)
    {
        g.setColour (raised);
        g.fillRect (0, 0, (int) w, (int) h - 1);
    }
    g.setColour (text);
    g.setFont (font());
    g.drawFittedText (t, kf::draw::IntRect (0, 0, (int) w, (int) h), kf::draw::centred, 1);
}

// A question's window (0197 layer 6): the title 18 high and bold, the message 16, a
// field's label 14, its buttons 40 high; the theme's colours.
kf::ui::QuestionStyle LookAndFeel::questionStyle()
{
    kf::ui::QuestionStyle s;
    s.titleHeight = 18.0f;
    s.messageHeight = 16.0f;
    s.labelHeight = 14.0f;
    s.message = kf::draw::ofHeight (s.messageHeight);
    s.title = kf::draw::ofHeight (s.titleHeight, { 0.0f, true });
    s.label = kf::draw::ofHeight (s.labelHeight);
    s.background = raised;
    s.text = text;
    s.outline = rule;
    s.fieldOutline = edge;
    s.buttonHeight = 40.0f;
    return s;
}

// A tip, never wrapped (wrapTip breaks its lines): a line at each new line, each the font's
// height below the last, as wide as its words without the spaces after them; the whole as
// wide as its widest line and as high as its lines with words in, the union of their
// areas: begun from the first line's, then each joined on, where a line of nothing is left
// out but for the first, kept until a line with words comes (so a tip of spaces alone is a
// line high, and none wide).
TipLayout layOutTip (const kf::String& t)
{
    TipLayout out;
    const auto f = font();
    const auto ascent = kf::draw::ascentOf (f), lineHeight = kf::draw::heightOf (f), descent = lineHeight - ascent;
    auto lines = kf::fromTokens (t, "\n", "");
    if (! lines.empty() && lines.back().isEmpty() && t.endsWith ("\n")) lines.pop_back();
    if (t.isEmpty()) lines.clear();
    float baseline = ascent;
    std::optional<kf::draw::Rect> bounds;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        const auto words = lines[i].trimEnd();
        const auto top = baseline - ascent, bottom = baseline + descent;
        const kf::draw::Rect line { 0.0f, top, words.isEmpty() ? 0.0f : kf::draw::textWidth (words, f), bottom - top };
        out.lines.push_back ({ lines[i], line });
        const auto nextTop = baseline + descent;
        baseline = nextTop + ascent;
        // An empty area adds nothing; joined to an empty one, the other.
        bounds = bounds ? bounds->getUnion (line) : line;
    }
    if (bounds)
    {
        out.width = bounds->w;
        out.height = bounds->h;
    }
    return out;
}

// The same tip in a window of Kalibre's own (0197 layer 6): laid out by the same rules, drawn on its canvas.
kf::draw::Point LookAndFeel::tipSize (const kf::String& tip)
{
    const auto layout = layOutTip (tip);
    return { std::ceil (layout.width) + 20.0f, std::ceil (layout.height) + 12.0f };
}

void LookAndFeel::drawTip (kf::draw::Canvas& c, const kf::String& t, kf::draw::Rect area)
{
    Pen g (c);
    const auto bounds = kf::draw::Rect (area.x, area.y, area.w, area.h);
    g.setColour (raised);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (rule);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
    g.setColour (text);
    g.setFont (font());
    for (const auto& line : layOutTip (t).lines)
        c.drawText (line.words, { area.x + 10.0f, area.y + 6.0f + line.area.y, area.w - 20.0f, line.area.h }, kf::draw::Justify::centredLeft, false);
}

// A slider (0197 layer 4): a thin sunken rail and a rounded thumb with a line across it,
// the accent while held. A knob: an arc, filled from its start (a pan knob's from the
// middle) to its value, and a line to it.
void LookAndFeel::drawLinearSlider (kf::draw::Canvas& c, const kf::ui::Slider& s, kf::draw::Rect a, float pos)
{
    Pen g (c);
    const bool vertical = s.isVertical();
    const auto r = kf::draw::IntRect ((int) a.x, (int) a.y, (int) a.w, (int) a.h).toFloat();
    const float track = 4.0f;
    auto rail = vertical ? kf::draw::Rect (track, r.getHeight()).withCentre (r.getCentre())
                         : kf::draw::Rect (r.getWidth(), track).withCentre (r.getCentre());
    g.setColour (sunken);
    g.fillRoundedRectangle (rail, 2.0f);
    g.setColour (edge);
    g.drawRoundedRectangle (rail, 2.0f, 1.0f);
    const float thumbLong = 10.0f, thumbShort = vertical ? kf::smallest (r.getWidth(), 22.0f) : kf::smallest (r.getHeight(), 18.0f);
    auto thumb = vertical ? kf::draw::Rect (thumbShort, thumbLong).withCentre ({ r.getCentreX(), pos })
                          : kf::draw::Rect (thumbLong, thumbShort).withCentre ({ pos, r.getCentreY() });
    const bool held = s.isMouseButtonDown();
    g.setColour (held ? accent : (s.isOver() ? controlHover : control));
    g.fillRoundedRectangle (thumb, 3.0f);
    g.setColour (ink);
    if (vertical) g.fillRect (thumb.withSizeKeepingCentre (thumb.getWidth() - 6.0f, 1.5f));
    else g.fillRect (thumb.withSizeKeepingCentre (1.5f, thumb.getHeight() - 6.0f));
    if (s.hasKeyboardFocus()) drawFocusRing (g, thumb.expanded (3.0f), 4.0f);
}

void LookAndFeel::drawRotarySlider (kf::draw::Canvas& canvas, const kf::ui::Slider& s, kf::draw::Rect a, float pos, float start, float end)
{
    Pen g (canvas);
    const auto r = kf::draw::IntRect ((int) a.x, (int) a.y, (int) a.w, (int) a.h).toFloat().reduced (3.0f);
    const auto size = kf::smallest (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const auto radius = size * 0.5f;
    const auto angle = start + pos * (end - start);
    kf::draw::Shape back;
    back.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, start, end, true);
    g.setColour (rule);
    g.strokePath (back, kf::draw::Stroke (3.0f, kf::draw::Stroke::Joint::Curved, kf::draw::Stroke::End::Rounded));
    // A pan knob fills from the centre.
    const bool centred = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = centred ? (start + end) * 0.5f : start;
    kf::draw::Shape value;
    value.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, kf::smallest (from, angle), kf::largest (from, angle), true);
    g.setColour (s.isMouseButtonDown() ? accent : control);
    g.strokePath (value, kf::draw::Stroke (3.0f, kf::draw::Stroke::Joint::Curved, kf::draw::Stroke::End::Rounded));
    g.setColour (text);
    g.drawLine (c.x, c.y, c.x + (radius - 5.0f) * std::sin (angle), c.y - (radius - 5.0f) * std::cos (angle), 2.0f);
    if (s.hasKeyboardFocus()) drawFocusRing (g, r.withSizeKeepingCentre (size + 4, size + 4), size * 0.5f);
}

// A slider's value in its box, small, centred, inside 5 and 1 of its edges; greyed at half.
void LookAndFeel::drawSliderValue (kf::draw::Canvas& c, const kf::ui::Slider& s, kf::draw::Rect box, const kf::String& words)
{
    Pen g (c);
    const auto f = font (smallPoints);
    g.setColour (text.withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.5f));
    g.setFont (f);
    const auto area = kf::draw::IntRect ((int) box.x, (int) box.y, (int) box.w, (int) box.h).reduced (5, 1);
    g.drawFittedText (words, area, kf::draw::centred, kf::largest (1, (int) ((float) area.getHeight() / kf::draw::heightOf (f))), 0.0f);
}

// A combo box: rounded like a button, a small triangle at its right.
void LookAndFeel::drawComboBox (kf::draw::Canvas& c, const kf::ui::ComboBox& box, bool down)
{
    Pen g (c);
    const auto area = kf::draw::IntRect (box.getWidth(), box.getHeight()).toFloat().reduced (1.0f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    g.setColour (down ? controlHeld : (box.isOver() ? controlHover : control));
    g.fillRoundedRectangle (area, radius);
    kf::draw::Shape arrow;
    const auto ax = area.getRight() - 12.0f, ay = area.getCentreY();
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (ink);
    g.fillPath (arrow);
    if (box.hasKeyboardFocus()) drawFocusRing (g, area, radius);
}

// Its words' place: 4 in from the left, 22 short of the right for the triangle.
kf::draw::Rect LookAndFeel::comboBoxTextArea (const kf::ui::ComboBox& box)
{
    return { 4.0f, 0.0f, (float) (box.getWidth() - 22), (float) box.getHeight() };
}

// Its words inside 5 and 1 of their place, centred left, small in a short box; faint when
// nothing is chosen (then placed from the box's corner, not their place's).
void LookAndFeel::drawComboBoxText (kf::draw::Canvas& c, const kf::ui::ComboBox& box, kf::draw::Rect at, const kf::String& words, bool nothingChosen)
{
    Pen g (c);
    const auto f = font (box.getHeight() < px (24) ? smallPoints : bodyPoints);
    const auto alpha = nothingChosen ? 0.5f : (box.isEnabled() ? 1.0f : 0.5f);
    g.setColour (ink.withMultipliedAlpha (alpha));
    g.setFont (f);
    const auto area = (nothingChosen ? kf::draw::IntRect ((int) at.w, (int) at.h) : kf::draw::IntRect ((int) at.x, (int) at.y, (int) at.w, (int) at.h)).reduced (5, 1);
    g.drawFittedText (words, area, kf::draw::centredLeft, kf::largest (1, (int) ((float) area.getHeight() / kf::draw::heightOf (f))), 0.0f);
}

// A label: its ground, its words fitted in their place (as many lines as fit), its outline;
// where it has no colours of its own, the ground and outline clear and the words the
// theme's text; greyed at half.
void LookAndFeel::drawLabel (kf::draw::Canvas& c, const kf::ui::Label& l)
{
    Pen g (c);
    const auto bounds = kf::draw::IntRect (l.getWidth(), l.getHeight());
    g.setColour (l.getBackgroundColour() ? Colour (l.getBackgroundColour()->argb) : Colour (0u));   // none: transparent
    g.fillRect (bounds);
    const auto alpha = l.isEnabled() ? 1.0f : 0.5f;
    const auto f = l.getFont();
    g.setColour ((l.getTextColour() ? Colour (l.getTextColour()->argb) : text).withMultipliedAlpha (alpha));
    g.setFont (f);
    const auto a = l.textArea();
    const auto area = kf::draw::IntRect ((int) a.x, (int) a.y, (int) a.w, (int) a.h);
    if (! l.isBeingEdited())   // the box typed into covers it
        g.drawFittedText (l.getText(), area, l.getJustificationType(),
                          kf::largest (1, (int) ((float) area.getHeight() / kf::draw::heightOf (f))), l.getMinimumHorizontalScale());
    g.setColour ((l.getOutlineColour() ? Colour (l.getOutlineColour()->argb) : Colour (0u)).withMultipliedAlpha (alpha));
    g.drawRect (bounds);
}

// A list's ground and outline, the theme's (read when drawn: themes change them).
kf::draw::Colour LookAndFeel::listBackground() { return kf::draw::Colour (sunken.getARGB()); }
kf::draw::Colour LookAndFeel::listOutline() { return kf::draw::Colour (rule.getARGB()); }
// A tree: its ground sunken, a chosen row the rule, the rest (lines, rows) clear.
kf::ui::Look::TreeColours LookAndFeel::treeColours()
{
    const kf::draw::Colour clear (0x00000000u);
    return { sunken, rule, clear, clear, clear };
}

// A text box (0197 layer 5): sunken, rounded; its outline the focus ring's colour (2 wide)
// while typed into.
void LookAndFeel::drawTextBoxBackground (kf::draw::Canvas& c, const kf::ui::TextBox& b)
{
    c.setColour (kf::draw::Colour (sunken.getARGB()));
    c.fillRoundedRect ({ 0.0f, 0.0f, (float) b.getWidth(), (float) b.getHeight() }, b.isLively() ? cornerRadius : 4.0f);
}

void LookAndFeel::drawTextBoxOutline (kf::draw::Canvas& c, const kf::ui::TextBox& b)
{
    const bool focused = b.hasKeyboardFocus();
    c.setColour (kf::draw::Colour ((focused ? focusRing : edge).getARGB()));
    c.drawRoundedRect (kf::draw::Rect { 0.5f, 0.5f, (float) b.getWidth() - 1.0f, (float) b.getHeight() - 1.0f }, b.isLively() ? cornerRadius : 4.0f, focused ? 2.0f : 1.0f);
}

// A text box's own font: 14 high (not 14 points).
kf::draw::Font LookAndFeel::textBoxFont() { return kf::draw::ofHeight (14.0f); }

// A text box's colours: sunken, the theme's text, its edge, the focus ring; chosen words on
// the rule in the theme's text; no shadow.
kf::ui::Look::TextBoxColours LookAndFeel::textBoxColours()
{
    TextBoxColours c;
    c.background = sunken;
    c.text = text;
    c.outline = edge;
    c.focusedOutline = focusRing;
    c.highlight = rule;
    c.highlightedText = text;
    c.caret = text;
    c.shadow = kf::draw::Colour (0x00000000u);
    return c;
}

void ListBoxModel::paintListBoxItem (int row, kf::draw::Canvas& c, int w, int h, bool s)
{
    Pen g (c);
    paintListBoxItem (row, g, w, h, s);
}
void ListBoxModel::listBoxItemClicked (int row, const kf::ui::Mouse& m) { listBoxItemClicked (row, uikf::Event (m)); }
void ListBoxModel::listBoxItemDoubleClicked (int row, const kf::ui::Mouse& m) { listBoxItemDoubleClicked (row, uikf::Event (m)); }

// A scroll bar: a sunken track, its thumb rounded, 2 in, lighter under the pointer.
void LookAndFeel::drawScrollbar (kf::draw::Canvas& c, const kf::ui::ScrollBar& bar, kf::draw::Rect a, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    Pen g (c);
    const int x = (int) a.x, y = (int) a.y, w = (int) a.w, h = (int) a.h;
    if (! bar.isLively()) { g.setColour (sunken); g.fillRect (kf::draw::IntRect (x, y, w, h)); }
    const auto thumb = vertical ? kf::draw::IntRect (x, thumbStart, w, thumbSize) : kf::draw::IntRect (thumbStart, y, thumbSize, h);
    g.setColour (down ? control : (over ? edge : scrollGrab));
    g.fillRoundedRectangle (thumb.toFloat().reduced (2.0f), 3.0f);
}

// How far a slider's track stops short of its ends: half its thickness, at most 12.
int LookAndFeel::sliderThumbRadius (const kf::ui::Slider& s)
{
    return kf::smallest (12, s.isHorizontal() ? (int) ((float) s.getHeight() * 0.5f) : (int) ((float) s.getWidth() * 0.5f));
}

kf::ui::TextEditStyle LookAndFeel::sliderTyping (const kf::ui::Slider&)
{
    kf::ui::TextEditStyle t;
    t.font = { smallPoints * textScale };
    // The theme's text on sunken, the rule round it; chosen words on the control at 0.4.
    t.text = text;
    t.background = sunken;
    t.outline = rule;
    t.highlight = control.withAlpha (0.4f);
    t.numbers = true;
    return t;
}

//==============================================================================
HouseButton::HouseButton (const kf::String& label, const kf::String& tip, bool toggles) : AppControl (label)
{
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (true);
    setClickingTogglesState (toggles);
    setTip (tip.isEmpty() ? label : tip);
}

HouseButton::~HouseButton() = default;

void HouseButton::setTip (const kf::String& tip)
{
    setTooltip (wrapTip (tip));
    setDescription (tip);
    setTitle (getButtonText().length() <= 2 ? tip.upToFirstOccurrenceOf (".", false, false) : getButtonText());
    setHelp (wrapTip (tip));   // a screen reader's help is the tip
}


void HouseButton::setOnColour (std::optional<Colour> left, std::optional<Colour> right)
{
    setOnColours (left, right);
}

int HouseButton::idealWidth (int height)
{
    return kf::roundToInt (kf::ui::Button::idealWidth ((float) px (height)));
}

void HouseButton::focusGained()
{
    byKeyboard = focusCause() == Focus::tab;
    kf::ui::Button::focusGained();
}

void HouseButton::focusLost()
{
    byKeyboard = false;
    kf::ui::Button::focusLost();
}

void HouseButton::mouseDown (const kf::ui::Mouse& e)
{
    if (e.isPopupMenu() && onRightClick) { onRightClick(); return; }
    kf::ui::Button::mouseDown (e);
}

void HouseButton::mouseUp (const kf::ui::Mouse& e)
{
    if (e.isPopupMenu() && onRightClick) return;
    kf::ui::Button::mouseUp (e);
}

bool HouseButton::keyPressed (const kf::ui::Key& key)
{
    using K = kf::ui::Key;
    const bool plain = ! key.modifiers().isAnyKeyDown();
    if (plain && (key.code() == K::space || key.code() == K::enter))
    {
        if (byKeyboard && isEnabled()) { triggerClick(); return true; }
        return false;   // the window's: Play, Go to the Start
    }
    if (plain && key.code() == K::escape && hasKeyboardFocus()) { giveAwayKeyboardFocus(); return true; }
    return kf::ui::Button::keyPressed (key);
}

} // namespace kal::theme

namespace kal::theme
{
Colour velocityColour (int velocity)
{
    static const Colour stops[] { Colour (0xff6FA8DC), Colour (0xff7FC8B6), Colour (0xff9DCB7A), Colour (0xffE3C26F), Colour (0xffE89A6B), Colour (0xffE07A86) };
    const float at = kf::limit (0.0f, 1.0f, (float) (velocity - 1) / 126.0f) * 5.0f;
    const int i = kf::smallest (4, (int) at);
    return stops[i].interpolatedWith (stops[i + 1], at - (float) i);
}

Colour pitchColour (int pitch)
{
    const int pc = ((pitch % 12) + 12) % 12;
    // Round the circle by semitone: a chord's third and fifth are far from its root.
    return Colour::fromHSV ((float) pc / 12.0f, 0.42f, 0.9f, 1.0f);
}
} // namespace kal::theme

namespace kal::ui
{
static kf::ui::View* hostOwn = nullptr;
static kf::ui::View* aboveOwn = nullptr;
void setHostView (kf::ui::View* host, kf::ui::View* below) { hostOwn = host; aboveOwn = below; }
kf::ui::View* hostView() { return hostOwn; }

kf::draw::IntRect questionBounds (kf::draw::IntRect host, kf::draw::IntRect above, kf::draw::IntRect question)
{
    // Near the top, across the middle (the musician's choice: a plug-in's window
    // lower down covered the Save question): just under the top bar.
    const int top = above.isEmpty() ? host.getY() + 24 : above.getBottom() + 12;
    auto r = question.withCentre ({ host.getCentreX(), 0 }).withY (top);
    if (r.getBottom() > host.getBottom()) r.setY (kf::largest (host.getY(), host.getBottom() - r.getHeight()));
    return r;
}

namespace
{
// Plug-ins' windows step aside while a question is asked: on the Mac each is a
// native view, drawn over anything Kalibre draws, so it could cover the
// question ("Save the changes?" when quitting) with no way to bring it forward.
struct PluginsAside
{
    std::vector<PluginWindow*> hiddenWindows;   // Kalibre's own (0197 layer 7): shown again if they're still there
    // Devices' windows in the rack's views (0199 layer 7, piece 6): shown again if they're still there.
    struct HiddenViews : kf::ui::View::Watcher
    {
        std::vector<kf::ui::View*> views;
        ~HiddenViews() override { for (auto* v : views) v->removeWatcher (this); }
        void add (kf::ui::View& v) { v.setVisible (false); v.addWatcher (this); views.push_back (&v); }
        void viewMovedOrResized (kf::ui::View&, bool, bool) override {}
        void viewBeingDeleted (kf::ui::View& v) override { views.erase (std::remove (views.begin(), views.end(), &v), views.end()); }
        void showAgain()
        {
            for (auto* v : views) { v->removeWatcher (this); v->setVisible (true); }
            views.clear();
        }
    } hiddenViews;

    // In Kalibre's own window (0197 layer 7): a device's window in the rack, its
    // plug-in's own view in it, cut by the rack (0058).
    void hideIn (kf::ui::View& v)
    {
        for (auto* child : v.children())
        {
            if (! child->isVisible()) continue;
            if (dynamic_cast<DevicePanel*> (child) != nullptr) { hiddenViews.add (*child); continue; }
            hideIn (*child);
        }
    }

    // Plug-ins moved into windows of their own (0056) step aside too: they're in
    // front of Kalibre's window, wherever on the screen the question is.
    void hideOwnWindows()
    {
        for (auto* w : PluginWindow::all())
            if (w->isVisible())
            {
                w->setVisible (false);
                hiddenWindows.push_back (w);
            }
    }

    void showAgain()
    {
        hiddenViews.showAgain();
        const auto& still = PluginWindow::all();
        for (auto* w : hiddenWindows)
            if (std::find (still.begin(), still.end(), w) != still.end()) w->setVisible (true);
        hiddenWindows.clear();
    }
};

} // namespace

std::optional<kf::draw::IntRect> ownQuestionPlace (int width, int height)
{
    auto* hv = hostView();
    if (hv == nullptr) return std::nullopt;
    const auto area = uikf::screenArea (*hv);
    if (! area) return std::nullopt;
    std::optional<kf::draw::IntRect> above;
    if (aboveOwn != nullptr && aboveOwn->isShowing()) above = uikf::screenArea (*aboveOwn);
    return questionBounds (*area, above.value_or (kf::draw::IntRect()), { 0, 0, width, height });
}

std::function<void()> pluginsAside()
{
    auto aside = std::make_shared<PluginsAside>();
    if (auto* hv = hostView()) aside->hideIn (*hv);
    aside->hideOwnWindows();
    return [aside] { aside->showAgain(); };
}
} // namespace kal::ui
