#include "Maths.h"
#include "BuiltFor.h"   // KF_MAC, KF_WINDOWS, KF_LINUX (0199 layer 7)
#include "Theme.h"

#include <unordered_map>
#include "OwnTypes.h"
#include "DrawJuce.h"
#include "UiJuce.h"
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

#include <juce_gui_basics/juce_gui_basics.h>

namespace kal::theme
{
using namespace juce;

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
    float depth = 1.0f;             // how dark the darkest greys are (lower: darker)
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
        p.roll = grey (0.985f, 1.0f);  p.rowWhite = grey (0.975f, 1.0f); p.rowBlack = grey (0.935f, 1.0f);
        p.sunken = grey (0.945f, 1.0f); p.lane = grey (0.925f, 1.0f);    p.frameHover = grey (0.915f, 1.0f);
        p.ground = grey (0.96f, 1.0f); p.raised = grey (0.995f, 0.5f);   p.rule = grey (0.80f, 0.8f);
        p.scrollGrab = grey (0.55f, 0.5f); p.edge = grey (0.50f, 0.4f);
        p.controlHeld = grey (0.72f, 0.4f); p.control = grey (0.82f, 0.4f); p.controlHover = grey (0.88f, 0.4f);
        p.ink = grey (0.10f, 0.5f);
        p.textSecondary = grey (0.32f, 0.3f); p.textOnRaised = grey (0.32f, 0.3f); p.text = grey (0.12f, 0.3f);
        p.playhead = grey (0.18f, 0.3f);
        p.rowInScale = Colour::fromHSL (accentHue, 0.45f, 0.90f, 1.0f);
        p.rowRoot = Colour::fromHSL (accentHue, 0.45f, 0.85f, 1.0f);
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
Colour themedForDevice (Colour c)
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
    const double target = luminance (lo.now) + t * (luminance (hi.now) - luminance (lo.now));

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
    if (dh < 0.08f && sat >= 0.3f) h = now.accent.getHue();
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
    int palette = -1;
    std::unordered_map<uint32, uint32> made;
    // In front of it, a table of the last colour met at each of 64K places (a frame
    // meets the same few thousand over and over): most pixels found in one look.
    std::vector<uint64> quick = std::vector<uint64> (65536, 0);
    void fresh()
    {
        if (palette == paletteNow) return;
        made.clear();
        std::fill (quick.begin(), quick.end(), 0);
        palette = paletteNow;
    }
    uint32 get (uint32 argb)   // opaque
    {
        const uint32 slot = ((argb * 2654435761u) >> 16) & 0xffffu;
        const uint64 q = quick[slot];
        if ((uint32) (q >> 32) == argb) return (uint32) q;
        if (made.size() > 65536) made.clear();
        uint32 out;
        if (auto it = made.find (argb); it != made.end()) out = it->second;
        else made.emplace (argb, out = themedForDevice (Colour (argb)).getARGB());
        quick[slot] = ((uint64) argb << 32) | out;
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

Colour deviceColour (Colour c)
{
    if (c.getAlpha() == 0) return c;
    // Kept without their alpha, which stays as it was.
    auto& cache = deviceColourCache();
    cache.fresh();
    return Colour (cache.get (c.getARGB() | 0xff000000u)).withAlpha (c.getAlpha());
}

void deviceColours (juce::Image& image)
{
    if (! image.isValid()) return;
    static_assert (sizeof (PixelARGB) == 4);
    if (image.getFormat() != Image::ARGB)
    {
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
            {
                const auto c = image.getPixelAt (x, y);
                image.setPixelAt (x, y, juceColour (deviceColour (ownColour (c))));
            }
        return;
    }
    auto& cache = deviceColourCache();
    cache.fresh();
    const Image::BitmapData bits (image, Image::BitmapData::readWrite);
    uint32 lastIn = 0, lastOut = 0;
    for (int y = 0; y < bits.height; ++y)
    {
        auto* line = bits.getLinePointer (y);
        for (int x = 0; x < bits.width; ++x)
        {
            auto* px = reinterpret_cast<PixelARGB*> (line + x * bits.pixelStride);
            // Opaque (nearly all): read and written as the 32-bit word it is (0xAARRGGBB).
            auto* word = reinterpret_cast<uint32*> (px);
            const uint32 raw = *word;
            if ((raw >> 24) == 0xffu)
            {
                if (raw != lastIn) { lastIn = raw; lastOut = cache.get (raw); }
                *word = lastOut | 0xff000000u;
                continue;
            }
            const uint8 alpha = px->getAlpha();
            if (alpha == 0) continue;
            PixelARGB plain = *px;
            plain.unpremultiply();
            const uint32 in = (plain.getNativeARGB() & 0x00ffffffu) | 0xff000000u;
            if (in != lastIn) { lastIn = in; lastOut = cache.get (in); }
            PixelARGB out (alpha, (uint8) ((lastOut >> 16) & 255), (uint8) ((lastOut >> 8) & 255), (uint8) (lastOut & 255));
            out.premultiply();
            *px = out;
        }
    }
}

void deviceColours (kf::draw::Image& image)
{
    if (! image.isValid()) return;
    auto& cache = deviceColourCache();
    cache.fresh();
    uint32 lastIn = 0, lastOut = 0;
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
        const uint32 in = 0xff000000u | ((uint32) r << 16) | ((uint32) g << 8) | b;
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
    // What JUCE draws, and every window, drawn again.
    if (auto* look = dynamic_cast<LookAndFeel*> (&juce::LookAndFeel::getDefaultLookAndFeel())) look->useThemeColours();
    auto& desktop = Desktop::getInstance();
    for (int i = 0; i < desktop.getNumComponents(); ++i)
        if (auto* comp = desktop.getComponent (i))
        {
            if (auto* w = dynamic_cast<ResizableWindow*> (comp)) w->setBackgroundColour (juceColour (ground));
            comp->sendLookAndFeelChange();
            comp->repaint();
        }
}
void setScale (float s) { textScale = kf::limit (textSizes().front() / 100.0f, textSizes().back() / 100.0f, s); }

double luminance (Colour c)
{
    auto lin = [] (uint8 v)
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

// The same as JUCE's font, for the JUCE half of the look below (the tests' JUCE controls).
static Font jf (float points = bodyPoints, bool bold = false)
{
    auto f = Font (FontOptions().withPointHeight (points * textScale));
    return bold ? f.boldened() : f;
}

void drawFocusRing (Graphics& g, Rectangle<float> area, float radius)
{
    g.setColour (juceColour (focusRing));
    const auto w = (float) focusRingWidth;
    g.drawRoundedRectangle (area.reduced (w * 0.5f), radius, w);
}

void drawFocusRing (Pen& g, kf::draw::Rect area, float radius)
{
    g.setColour (focusRing);
    const auto w = (float) focusRingWidth;
    g.drawRoundedRectangle (area.reduced (w * 0.5f), radius, w);
}

kf::String wrapTip (const kf::String& text)
{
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
    return kf::join (lines, "\n");
}

//==============================================================================
LookAndFeel::LookAndFeel()
{
    useThemeColours();
    kf::ui::setLook (this);
    // Kalibre's words are measured by the system's own (Core Text, DirectWrite, Pango:
    // what Kalibre's windows draw them with, held to JUCE's shaper, 0199 layer 7, piece 6,
    // step 8); its text box copies through the system's clipboard (JUCE's, until piece 7).
    kf::draw::setMeasurer (&kf::draw::systemMeasurer());
    struct SystemClip : kf::ui::Clipboard
    {
        void copyText (const kf::String& t) override { juce::SystemClipboard::copyTextToClipboard (kal::toJuce (t)); }
        kf::String text() override { return kal::own (juce::SystemClipboard::getTextFromClipboard()); }
    };
    static SystemClip clip;
    kf::ui::setClipboard (&clip);
    // The keys held now, as JUCE knows them while its windows carry the views.
    kf::ui::setModifiersSource ([] { return kf::ui::Modifiers (juce::ModifierKeys::currentModifiers.getRawFlags()); });
    kf::ui::setKeysHeldSource ([] (const kf::ui::Key& k) { return uikf::toJuce (k).isCurrentlyDown(); });
    // A window of Kalibre's own shows its menus as Kalibre's other menus are shown (0197 layer 6).
    auto menus = [] (const kf::ui::Menu& menu, kf::draw::Rect area, const kf::ui::MenuShape& shape, std::function<void (int)> answer)
    {
        const auto at = juce::Rectangle<float> (area.x, area.y, area.w, area.h).getSmallestIntegerContainer();
        if (shape.oneColumn) uikf::showList (menu, at, shape, std::move (answer));   // a combo box's list
        else uikf::showAt (menu, at, std::move (answer));
    };
    // While JUCE has something modal open (a question, the toolbox, a menu), a
    // window of Kalibre's own gives it the press and the keys, as JUCE's own
    // windows did (0197 layer 7): a click elsewhere closes the toolbox; the
    // question's keys stay the question's.
    kf::ui::Window::setGate ({
        [] { return juce::Component::getCurrentlyModalComponent() != nullptr || uikf::systemFilePanelOpen(); },
        []
        {
           #if KF_MAC
            if (uikf::systemFilePanelOpen()) { uikf::frontMacPanel(); return; }   // the Mac's own Open or Save panel (0199 layer 5)
           #elif KF_WINDOWS
            if (uikf::systemFilePanelOpen()) { uikf::frontWinPanel(); return; }   // Windows' own (0199 layer 5)
           #endif
            if (auto* modal = juce::Component::getCurrentlyModalComponent())
            {
                juce::ModalComponentManager::getInstance()->bringModalComponentsToFront();
                modal->inputAttemptWhenModal();
            }
        },
        [] (const kf::ui::Key& k)
        {
            if (uikf::systemFilePanelOpen()) return true;
            const auto key = uikf::toJuce (k);
            for (auto* comp = juce::Component::getCurrentlyModalComponent(); comp != nullptr; comp = comp->getParentComponent())
                if (comp->keyPressed (key)) return true;
            return true;   // used either way: the windows it's held back from don't get it
        } });
   #if KF_MAC
    kf::ui::MacWindow::setMenuShower (menus);
   #elif KF_WINDOWS
    kf::ui::WindowsWindow::setMenuShower (menus);
   #elif KF_HAS_OWN_WINDOW_LINUX
    kf::ui::LinuxWindow::setMenuShower (menus);
   #else
    (void) menus;
   #endif
}

LookAndFeel::~LookAndFeel()
{
    if (kf::ui::look() == this) kf::ui::setLook (nullptr);
}

// Kalibre's own button (0197 layer 4), drawn as JUCE's TextButton was in this look.
void LookAndFeel::drawButton (kf::draw::Canvas& c, const kf::ui::Button& b, bool highlighted, bool down)
{
    Pen g (c);
    const auto on = b.getToggleState();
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
    g.drawText (toJuce (b.getButtonText()), kf::draw::IntRect (0, 0, b.getWidth(), b.getHeight()).reduced (2, 0), kf::draw::centred, true);
}

float LookAndFeel::buttonWidth (const kf::ui::Button& b, float height)
{
    const auto w = kf::draw::textWidthInt (b.getButtonText(), drawFont());
    return (float) kf::largest (kf::roundToInt (height), w + 2 * px (buttonPadding));
}

void LookAndFeel::useThemeColours()
{
    auto scheme = palettes()[(size_t) currentPalette()].light ? getLightColourScheme() : getDarkColourScheme();
    scheme.setUIColour (ColourScheme::windowBackground, juceColour (ground));
    scheme.setUIColour (ColourScheme::widgetBackground, juceColour (sunken));
    scheme.setUIColour (ColourScheme::menuBackground, juceColour (raised));
    scheme.setUIColour (ColourScheme::outline, juceColour (rule));
    scheme.setUIColour (ColourScheme::defaultText, juceColour (text));
    scheme.setUIColour (ColourScheme::defaultFill, juceColour (control));
    scheme.setUIColour (ColourScheme::highlightedText, juceColour (text));
    scheme.setUIColour (ColourScheme::highlightedFill, juceColour (rule));
    scheme.setUIColour (ColourScheme::menuText, juceColour (text));
    setColourScheme (scheme);

    setColour (ResizableWindow::backgroundColourId, juceColour (ground));
    setColour (DocumentWindow::textColourId, juceColour (text));
    setColour (TextButton::buttonColourId, juceColour (control));
    setColour (TextButton::buttonOnColourId, juceColour (accent));
    setColour (TextButton::textColourOffId, juceColour (ink));
    setColour (TextButton::textColourOnId, juceColour (ink));
    setColour (ToggleButton::textColourId, juceColour (text));
    setColour (ToggleButton::tickColourId, juceColour (ink));
    setColour (ToggleButton::tickDisabledColourId, juceColour (edge));
    setColour (juce::Label::textColourId, juceColour (text));
    setColour (PopupMenu::backgroundColourId, juceColour (raised));
    setColour (PopupMenu::textColourId, juceColour (text));
    setColour (PopupMenu::headerTextColourId, juceColour (textOnRaised));
    setColour (PopupMenu::highlightedBackgroundColourId, juceColour (rule));
    setColour (PopupMenu::highlightedTextColourId, juceColour (text));
    setColour (TooltipWindow::backgroundColourId, juceColour (raised));
    setColour (TooltipWindow::textColourId, juceColour (text));
    setColour (TooltipWindow::outlineColourId, juceColour (rule));
    setColour (juce::ScrollBar::thumbColourId, juceColour (scrollGrab));
    setColour (juce::ScrollBar::trackColourId, juceColour (sunken));
    setColour (AlertWindow::backgroundColourId, juceColour (raised));
    setColour (AlertWindow::textColourId, juceColour (text));
    setColour (AlertWindow::outlineColourId, juceColour (rule));
    setColour (juce::ComboBox::backgroundColourId, juceColour (control));
    setColour (juce::ComboBox::textColourId, juceColour (ink));
    setColour (juce::ComboBox::arrowColourId, juceColour (ink));
    setColour (juce::ComboBox::outlineColourId, juceColour (edge));
    setColour (TextEditor::backgroundColourId, juceColour (sunken));
    setColour (TextEditor::textColourId, juceColour (text));
    setColour (TextEditor::outlineColourId, juceColour (edge));
    setColour (TextEditor::focusedOutlineColourId, juceColour (focusRing));
    setColour (TextEditor::highlightColourId, juceColour (rule));
    setColour (CaretComponent::caretColourId, juceColour (text));
    setColour (juce::Slider::thumbColourId, juceColour (control));
    setColour (juce::Slider::trackColourId, juceColour (rule));
    setColour (juce::Slider::backgroundColourId, juceColour (sunken));
    setColour (juce::Slider::textBoxTextColourId, juceColour (text));
    setColour (juce::Slider::textBoxBackgroundColourId, juceColour (sunken));
    setColour (juce::Slider::textBoxOutlineColourId, juceColour (rule));
    setColour (juce::Slider::rotarySliderFillColourId, juceColour (control));
    setColour (juce::Slider::rotarySliderOutlineColourId, juceColour (rule));
    setColour (juce::ListBox::backgroundColourId, juceColour (sunken));
    setColour (juce::ListBox::outlineColourId, juceColour (rule));
    setColour (juce::ListBox::textColourId, juceColour (text));
    setColour (TreeView::backgroundColourId, juceColour (sunken));
    setColour (TreeView::selectedItemBackgroundColourId, juceColour (rule));
    setColour (TableHeaderComponent::backgroundColourId, juceColour (raised));
    setColour (TableHeaderComponent::textColourId, juceColour (text));
    setColour (TableHeaderComponent::outlineColourId, juceColour (rule));
    setColour (TabbedButtonBar::tabOutlineColourId, juceColour (rule));
    setColour (TabbedButtonBar::frontOutlineColourId, juceColour (rule));
    setColour (FileTreeComponent::highlightColourId, juceColour (rule));
    setColour (DirectoryContentsDisplayComponent::highlightColourId, juceColour (rule));
    setColour (DirectoryContentsDisplayComponent::textColourId, juceColour (text));
    setColour (ProgressBar::backgroundColourId, juceColour (sunken));
    setColour (ProgressBar::foregroundColourId, juceColour (control));
}

Font LookAndFeel::getTextButtonFont (TextButton&, int) { return jf(); }
Font LookAndFeel::getLabelFont (juce::Label& l) { return l.getFont().withHeight (l.getFont().getHeight()); }

int LookAndFeel::getTextButtonWidthToFitText (TextButton& b, int buttonHeight)
{
    const auto w = kf::draw::textWidthInt (own (b.getButtonText()), drawFont());
    return kf::largest (buttonHeight, w + 2 * px (buttonPadding));
}

void LookAndFeel::drawButtonBackground (Graphics& g, Button& b, const juce::Colour& base, bool highlighted, bool down)
{
    const auto on = b.getToggleState();
    // A button may have an "on" colour of its own (an armed track's, decision 0064).
    const auto own = b.getProperties()["onColour"];
    const bool ownOn = on && ! own.isVoid();
    const auto onFill = ownOn ? Colour ((uint32) (int64) own) : accent;
    auto fill = on ? onFill : (base == findColour (TextButton::buttonColourId) ? control : ownColour (base));
    if (! b.isEnabled()) fill = rule;
    else if (down) fill = on ? (ownOn ? onFill.darker (0.2f) : accentHeld) : controlHeld;
    else if (highlighted) fill = on ? (ownOn ? onFill.brighter (0.08f) : accentHover) : (fill == control ? controlHover : fill.brighter (0.1f));

    const auto area = b.getLocalBounds().toFloat().reduced (1.0f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    g.setColour (juceColour (fill));
    g.fillRoundedRectangle (area, radius);
    // A second "on" colour fills the right half (armed for audio and MIDI, decision 0065).
    if (const auto second = b.getProperties()["onColour2"]; ownOn && ! second.isVoid() && b.isEnabled())
    {
        Colour two ((uint32) (int64) second);
        if (down) two = two.darker (0.2f); else if (highlighted) two = two.brighter (0.08f);
        g.saveState();
        g.reduceClipRegion (area.withLeft (area.getCentreX()).toNearestInt());
        g.setColour (juceColour (two));
        g.fillRoundedRectangle (area, radius);
        g.restoreState();
    }
    if (b.hasKeyboardFocus (false)) drawFocusRing (g, area, radius);
}

void LookAndFeel::drawButtonText (Graphics& g, TextButton& b, bool, bool)
{
    const auto f = jf (b.getHeight() < px (24) ? smallPoints : bodyPoints);
    g.setFont (f);
    g.setColour (juceColour (b.isEnabled() ? ink : edge));
    const auto area = b.getLocalBounds();
    g.drawText (b.getButtonText(), area.reduced (2, 0), kf::draw::centred, true);
    // No bar under a chosen button's label: the user didn't want it (16 November).
}

void LookAndFeel::drawTickBox (Graphics& g, Component& c, float x, float y, float w, float h, bool ticked, bool enabled,
                               bool highlighted, bool)
{
    Rectangle<float> box (x, y, w, h);
    g.setColour (juceColour (ticked ? accent : (highlighted ? frameHover : sunken)));
    g.fillRoundedRectangle (box, 3.0f);
    g.setColour (juceColour (ticked ? accentHeld : edge));
    g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
    if (ticked)
    {
        Path p;
        p.startNewSubPath (box.getX() + w * 0.22f, box.getCentreY());
        p.lineTo (box.getX() + w * 0.43f, box.getBottom() - h * 0.25f);
        p.lineTo (box.getRight() - w * 0.2f, box.getY() + h * 0.25f);
        g.setColour (juceColour (enabled ? ink : edge));
        g.strokePath (p, PathStrokeType (2.0f));
    }
    if (c.hasKeyboardFocus (false)) drawFocusRing (g, box.expanded (3.0f), 4.0f);
}

// Kalibre's own tick box (0197 layer 4), drawn as JUCE's ToggleButton was in this look.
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
    g.drawFittedText (toJuce (b.getButtonText()), kf::draw::IntRect (0, 0, b.getWidth(), b.getHeight()).withTrimmedLeft (kf::roundToInt (w) + 8),
                      kf::draw::centredLeft, 1);
}

void LookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool highlighted, bool down)
{
    const auto boxSize = (float) kf::smallest (px (16), b.getHeight() - 4);
    drawTickBox (g, b, 2.0f, ((float) b.getHeight() - boxSize) * 0.5f, boxSize, boxSize, b.getToggleState(), b.isEnabled(),
                 highlighted, down);
    g.setColour (juceColour (b.isEnabled() ? text : textSecondary));
    g.setFont (jf());
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (kf::roundToInt (boxSize) + 8), kf::draw::centredLeft, 1);
}

Font LookAndFeel::getPopupMenuFont() { return jf(); }

void LookAndFeel::drawPopupMenuBackgroundWithOptions (Graphics& g, int w, int h, const PopupMenu::Options&)
{
    g.fillAll (juceColour (raised));
    g.setColour (juceColour (rule));
    g.drawRect (0, 0, w, h, 1);
}

Font LookAndFeel::getMenuBarFont (MenuBarComponent&, int, const juce::String&) { return jf(); }

// Kalibre's drawn menu (0199 layer 5), as JUCE's PopupMenu asked this look:
// the sizes from JUCE's own sums with the same font, the drawing
// LookAndFeel_V4's, through Kalibre's own canvas.
kf::draw::Point LookAndFeel::menuItemSize (const kf::String& measured, bool separator, int standardHeight)
{
    int w = 80, h = 16;
    getIdealPopupMenuItemSizeWithOptions (toJuce (measured), separator, standardHeight, w, h, PopupMenu::Options());
    return { (float) w, (float) h };
}

kf::draw::Point LookAndFeel::menuHeaderSize (const kf::String& t)
{
    int w = 80, h = 16;
    getIdealPopupMenuSectionHeaderSizeWithOptions (toJuce (t), -1, w, h, PopupMenu::Options());
    return { (float) w, (float) h };
}

int LookAndFeel::menuBorder() { return getPopupMenuBorderSizeWithOptions (PopupMenu::Options()); }
int LookAndFeel::menuColumnGap() { return getPopupMenuColumnSeparatorWidthWithOptions (PopupMenu::Options()); }

void LookAndFeel::drawMenuBackground (kf::draw::Canvas& c, float w, float h)
{
    Pen g (c);
    g.fillAll (raised);
    g.setColour (rule);
    g.drawRect (kf::draw::IntRect (0, 0, (int) w, (int) h), 1);
}

// JUCE's tick (LookAndFeel_V4::getTickShape): its points as JUCE's packed data holds
// them (floats, exactly), fitted 2 wide to 1 high as JUCE's.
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

void LookAndFeel::drawMenuItem (kf::draw::Canvas& c, kf::draw::Rect a, const kf::ui::Menu::Item& item, bool highlighted, bool hasSubMenu)
{
    Pen g (c);
    const kf::draw::IntRect area ((int) a.x, (int) a.y, (int) a.w, (int) a.h);
    if (item.isSeparator())
    {
        auto r = area.reduced (5, 0);
        r.removeFromTop (roundToInt (((float) r.getHeight() * 0.5f) - 0.5f));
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
    r.reduce (jmin (5, area.getWidth() / 20), 0);
    auto f = font();   // getPopupMenuFont's
    const auto maxFontHeight = (float) r.getHeight() / 1.3f;
    if (kf::draw::heightOf (f) > maxFontHeight) f = kf::draw::ofHeight (maxFontHeight, f);
    g.setFont (f);
    const auto iconArea = r.removeFromLeft (roundToInt (maxFontHeight)).toFloat();
    if (item.ticked)
    {
        auto tick = tickShape (1.0f);
        // JUCE's tick shape, fitted as JUCE fits it.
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
    g.drawFittedText (toJuce (item.text), r, Justification::centredLeft, 1);
    if (item.keys.isNotEmpty())
    {
        // (JUCE squeezes the keys' words to 95% wide; Kalibre's canvas writes them as they are.)
        g.setFont (kf::draw::ofHeight (kf::draw::heightOf (f) * 0.75f, f));
        g.drawText (toJuce (item.keys), r, Justification::centredRight, true);
    }
}

void LookAndFeel::drawMenuHeader (kf::draw::Canvas& c, kf::draw::Rect a, const kf::String& t)
{
    Pen g (c);
    g.setFont (font (bodyPoints, true));   // getPopupMenuFont, bold
    g.setColour (textOnRaised);
    g.drawFittedText (toJuce (t), (int) a.x + 12, (int) a.y, (int) a.w - 16, (int) (a.h * 0.8f), Justification::bottomLeft, 1);
}

void LookAndFeel::drawMenuScrollArrow (kf::draw::Canvas& c, kf::draw::Rect a, bool up)
{
    Pen g (c);
    // (JUCE fades the band to nothing toward the edge; here it's the menu's colour, see-through.)
    g.setColour (raised.withAlpha (0.8f));
    g.fillRect (a.x + 1.0f, a.y + 1.0f, a.w - 2.0f, a.h - 2.0f);
    const auto hw = a.x + a.w * 0.5f, arrowW = a.h * 0.3f;
    const auto y1 = a.y + a.h * (up ? 0.6f : 0.3f), y2 = a.y + a.h * (up ? 0.3f : 0.6f);
    kf::draw::Shape p;
    p.addTriangle (hw - arrowW, y1, hw + arrowW, y1, hw, y2);
    g.setColour (text.withAlpha (0.5f));
    g.fillPath (p);
}

void LookAndFeel::drawMenuBarBackground (Graphics& g, int w, int h, bool, MenuBarComponent&)
{
    g.fillAll (juceColour (ground));
    g.setColour (juceColour (rule));
    g.fillRect (0, h - 1, w, 1);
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

// Kalibre's own menu bar: JUCE's LookAndFeel_V2's width (the menu bar's font, its
// words' width, and the bar's height), and the drawing above through Kalibre's canvas.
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

void LookAndFeel::drawMenuBarItem (Graphics& g, int w, int h, int, const juce::String& t, bool over, bool open, bool,
                                   MenuBarComponent& bar)
{
    if (open || over)
    {
        g.setColour (juceColour (raised));
        g.fillRect (0, 0, w, h - 1);
    }
    g.setColour (juceColour (text));
    g.setFont (getMenuBarFont (bar, 0, t));
    g.drawFittedText (t, 0, 0, w, h, kf::draw::centred, 1);
}

static TextLayout layoutTip (const kf::String& t)
{
    AttributedString s;
    s.setJustification (kf::draw::topLeft);
    s.append (toJuce (t), jf(), juceColour (text));
    TextLayout layout;
    layout.createLayoutWithBalancedLineLengths (s, 10000.0f);
    return layout;
}

Rectangle<int> LookAndFeel::getTooltipBounds (const juce::String& tip, Point<int> pos, Rectangle<int> parent)
{
    const auto layout = layoutTip (tip);
    const auto w = (int) std::ceil (layout.getWidth()) + 20;
    const auto h = (int) std::ceil (layout.getHeight()) + 12;
    return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 24,
                           pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h).constrainedWithin (parent);
}

void LookAndFeel::drawTooltip (Graphics& g, const juce::String& t, int w, int h)
{
    const auto bounds = Rectangle<int> (w, h).toFloat();
    g.setColour (juceColour (raised));
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (juceColour (rule));
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
    layoutTip (t).draw (g, bounds.reduced (10.0f, 6.0f));
}

// A question's window of Kalibre's own (0197 layer 6): JUCE's AlertWindow's
// fonts (LookAndFeel_V4's) and the theme's colours, as it had them.
kf::ui::QuestionStyle LookAndFeel::questionStyle()
{
    kf::ui::QuestionStyle s;
    auto points = [] (const juce::Font& f) { return kf::draw::Font { f.getHeightInPoints(), f.isBold() }; };
    s.title = points (getAlertWindowTitleFont());
    s.message = points (getAlertWindowMessageFont());
    s.label = points (getAlertWindowFont());
    s.titleHeight = getAlertWindowTitleFont().getHeight();
    s.messageHeight = getAlertWindowMessageFont().getHeight();
    s.labelHeight = getAlertWindowFont().getHeight();
    s.background = kf::draw::Colour (findColour (AlertWindow::backgroundColourId).getARGB());
    s.text = kf::draw::Colour (findColour (AlertWindow::textColourId).getARGB());
    s.outline = kf::draw::Colour (findColour (AlertWindow::outlineColourId).getARGB());
    s.fieldOutline = kf::draw::Colour (findColour (juce::ComboBox::outlineColourId).getARGB());
    s.buttonHeight = (float) getAlertWindowButtonHeight();
    return s;
}

// The same tip in a window of Kalibre's own (0197 layer 6): laid out by the same rules, drawn on its canvas.
kf::draw::Point LookAndFeel::tipSize (const kf::String& tip)
{
    const auto layout = layoutTip (tip);
    return { std::ceil (layout.getWidth()) + 20.0f, std::ceil (layout.getHeight()) + 12.0f };
}

void LookAndFeel::drawTip (kf::draw::Canvas& c, const kf::String& t, kf::draw::Rect area)
{
    Pen g (c);
    const auto bounds = kf::draw::Rect (area.x, area.y, area.w, area.h);
    g.setColour (raised);
    g.fillRoundedRectangle (bounds, 4.0f);
    g.setColour (rule);
    g.drawRoundedRectangle (bounds.reduced (0.5f), 4.0f, 1.0f);
    const auto layout = layoutTip (t);
    const auto lines = kf::fromLines (t);
    g.setColour (text);
    g.setFont (font());
    for (int i = 0; i < layout.getNumLines() && i < (int) lines.size(); ++i)
    {
        const auto y = layout.getLine (i).getLineBoundsY();
        c.drawText (lines[(size_t) i], { area.x + 10.0f, area.y + 6.0f + y.getStart(), area.w - 20.0f, y.getLength() }, kf::draw::Justify::centredLeft, false);
    }
}

void LookAndFeel::drawScrollbar (Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    g.setColour (juceColour (sunken));
    g.fillRect (x, y, w, h);
    const auto thumb = vertical ? Rectangle<int> (x, thumbStart, w, thumbSize) : Rectangle<int> (thumbStart, y, thumbSize, h);
    g.setColour (juceColour (down ? control : (over ? edge : scrollGrab)));
    g.fillRoundedRectangle (thumb.toFloat().reduced (2.0f), 3.0f);
}

void LookAndFeel::drawCornerResizer (Graphics& g, int w, int h, bool over, bool dragging)
{
    g.setColour (juceColour (dragging || over ? control : edge));
    for (float i = 0.3f; i < 1.0f; i += 0.3f)
        g.drawLine ((float) w * i, (float) h, (float) w, (float) h * i, 1.5f);
}

void LookAndFeel::drawStretchableLayoutResizerBar (Graphics& g, int w, int h, bool vertical, bool over, bool dragging)
{
    g.fillAll (juceColour (ground));
    g.setColour (juceColour (dragging ? control : (over ? edge : rule)));
    if (vertical) g.fillRect (w / 2 - 1, 0, 2, h);
    else g.fillRect (0, h / 2 - 1, w, 2);
    // A grip in the middle, so it reads as something to drag.
    g.setColour (juceColour (dragging || over ? control : edge));
    const auto c = Point<float> ((float) w * 0.5f, (float) h * 0.5f);
    for (int i = -1; i <= 1; ++i)
        g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre (vertical ? c.translated (0, (float) i * 6) : c.translated ((float) i * 6, 0)));
}

void LookAndFeel::drawComboBox (Graphics& g, int w, int h, bool down, int, int, int, int, juce::ComboBox& box)
{
    const auto area = Rectangle<int> (w, h).toFloat().reduced (1.0f);
    const auto radius = kf::smallest (cornerRadius, area.getHeight() * 0.3f);
    g.setColour (juceColour (down ? controlHeld : (box.isMouseOver (true) ? controlHover : control)));
    g.fillRoundedRectangle (area, radius);
    Path arrow;
    const auto ax = area.getRight() - 12.0f, ay = area.getCentreY();
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (juceColour (ink));
    g.fillPath (arrow);
    if (box.hasKeyboardFocus (true)) drawFocusRing (g, area, radius);
}

Font LookAndFeel::getComboBoxFont (juce::ComboBox& b) { return jf (b.getHeight() < px (24) ? smallPoints : bodyPoints); }

void LookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (4, 0, box.getWidth() - 22, box.getHeight());
    label.setFont (getComboBoxFont (box));
    label.setColour (juce::Label::textColourId, juceColour (ink));
}

void LookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                    juce::Slider::SliderStyle style, juce::Slider& s)
{
    const bool vertical = style == juce::Slider::LinearVertical;
    const auto r = Rectangle<int> (x, y, w, h).toFloat();
    const float track = 4.0f;
    auto rail = vertical ? Rectangle<float> (track, r.getHeight()).withCentre (r.getCentre())
                         : Rectangle<float> (r.getWidth(), track).withCentre (r.getCentre());
    g.setColour (juceColour (sunken));
    g.fillRoundedRectangle (rail, 2.0f);
    g.setColour (juceColour (edge));
    g.drawRoundedRectangle (rail, 2.0f, 1.0f);
    const float thumbLong = 10.0f, thumbShort = vertical ? kf::smallest (r.getWidth(), 22.0f) : kf::smallest (r.getHeight(), 18.0f);
    auto thumb = vertical ? Rectangle<float> (thumbShort, thumbLong).withCentre ({ r.getCentreX(), pos })
                          : Rectangle<float> (thumbLong, thumbShort).withCentre ({ pos, r.getCentreY() });
    const bool held = s.isMouseButtonDown();
    g.setColour (juceColour (held ? accent : (s.isMouseOver() ? controlHover : control)));
    g.fillRoundedRectangle (thumb, 3.0f);
    g.setColour (juceColour (ink));
    if (vertical) g.fillRect (thumb.withSizeKeepingCentre (thumb.getWidth() - 6.0f, 1.5f));
    else g.fillRect (thumb.withSizeKeepingCentre (1.5f, thumb.getHeight() - 6.0f));
    if (s.hasKeyboardFocus (false)) drawFocusRing (g, thumb.expanded (3.0f), 4.0f);
}

void LookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    const auto r = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const auto size = kf::smallest (r.getWidth(), r.getHeight());
    const auto c = r.getCentre();
    const auto radius = size * 0.5f;
    const auto angle = start + pos * (end - start);
    Path back;
    back.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, start, end, true);
    g.setColour (juceColour (rule));
    g.strokePath (back, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    // A pan knob fills from the centre.
    const bool centred = s.getMinimum() < 0 && s.getMaximum() > 0;
    const float from = centred ? (start + end) * 0.5f : start;
    Path value;
    value.addCentredArc (c.x, c.y, radius - 2.0f, radius - 2.0f, 0.0f, kf::smallest (from, angle), kf::largest (from, angle), true);
    g.setColour (juceColour (s.isMouseButtonDown() ? accent : control));
    g.strokePath (value, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (juceColour (text));
    g.drawLine (c.x, c.y, c.x + (radius - 5.0f) * std::sin (angle), c.y - (radius - 5.0f) * std::cos (angle), 2.0f);
    if (s.hasKeyboardFocus (false)) drawFocusRing (g, r.withSizeKeepingCentre (size + 4, size + 4), size * 0.5f);
}

// Kalibre's own slider (0197 layer 4), drawn as JUCE's was in this look.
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

// A slider's value as JUCE's Label drew it (LookAndFeel_V2::drawLabel) in this look.
void LookAndFeel::drawSliderValue (kf::draw::Canvas& c, const kf::ui::Slider& s, kf::draw::Rect box, const kf::String& words)
{
    Pen g (c);
    const auto f = font (smallPoints);
    g.setColour (text.withMultipliedAlpha (s.isEnabled() ? 1.0f : 0.5f));
    g.setFont (f);
    const auto area = kf::draw::IntRect ((int) box.x, (int) box.y, (int) box.w, (int) box.h).reduced (5, 1);
    g.drawFittedText (toJuce (words), area, kf::draw::centred, kf::largest (1, (int) ((float) area.getHeight() / kf::draw::heightOf (f))), 0.0f);
}

// A combo box as drawComboBox drew JUCE's, above.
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

// positionComboBoxText's place, above.
kf::draw::Rect LookAndFeel::comboBoxTextArea (const kf::ui::ComboBox& box)
{
    return { 4.0f, 0.0f, (float) (box.getWidth() - 22), (float) box.getHeight() };
}

// Its words as JUCE's Label drew them (LookAndFeel_V2::drawLabel, its border
// 1, 5, 1, 5, centred left), in getComboBoxFont's size; faint, as
// drawComboBoxTextWhenNothingSelected, when nothing is chosen.
void LookAndFeel::drawComboBoxText (kf::draw::Canvas& c, const kf::ui::ComboBox& box, kf::draw::Rect at, const kf::String& words, bool nothingChosen)
{
    Pen g (c);
    const auto f = font (box.getHeight() < px (24) ? smallPoints : bodyPoints);
    const auto alpha = nothingChosen ? 0.5f : (box.isEnabled() ? 1.0f : 0.5f);
    g.setColour (ink.withMultipliedAlpha (alpha));
    g.setFont (f);
    // JUCE's draws the nothing-chosen words in the label's own place from the box's corner.
    const auto area = (nothingChosen ? kf::draw::IntRect ((int) at.w, (int) at.h) : kf::draw::IntRect ((int) at.x, (int) at.y, (int) at.w, (int) at.h)).reduced (5, 1);
    g.drawFittedText (toJuce (words), area, kf::draw::centredLeft, kf::largest (1, (int) ((float) area.getHeight() / kf::draw::heightOf (f))), 0.0f);
}

// A label as JUCE's LookAndFeel_V2::drawLabel drew it in this look (its
// colours where it has none: the background and outline clear, the words
// the theme's text).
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
    if (! l.isBeingEdited())   // the box typed into covers it, as JUCE's Label
        g.drawFittedText (toJuce (l.getText()), area, l.getJustificationType(),
                          kf::largest (1, (int) ((float) area.getHeight() / kf::draw::heightOf (f))), l.getMinimumHorizontalScale());
    g.setColour ((l.getOutlineColour() ? Colour (l.getOutlineColour()->argb) : Colour (0u)).withMultipliedAlpha (alpha));
    g.drawRect (bounds);
}

// A list's ground and outline, the theme's (read when drawn: themes change them).
kf::draw::Colour LookAndFeel::listBackground() { return kf::draw::Colour (sunken.getARGB()); }
kf::draw::Colour LookAndFeel::listOutline() { return kf::draw::Colour (rule.getARGB()); }
kf::ui::Look::TreeColours LookAndFeel::treeColours()
{
    auto of = [this] (int id) { return kf::draw::Colour (findColour (id).getARGB()); };
    return { of (TreeView::backgroundColourId), of (TreeView::selectedItemBackgroundColourId), of (TreeView::linesColourId),
             of (TreeView::oddItemsColourId), of (TreeView::evenItemsColourId) };
}

// Kalibre's own text box (0197 layer 5), drawn as JUCE's TextEditor was in this look.
void LookAndFeel::drawTextBoxBackground (kf::draw::Canvas& c, const kf::ui::TextBox& b)
{
    c.setColour (kf::draw::Colour (sunken.getARGB()));
    c.fillRoundedRect ({ 0.0f, 0.0f, (float) b.getWidth(), (float) b.getHeight() }, 4.0f);
}

void LookAndFeel::drawTextBoxOutline (kf::draw::Canvas& c, const kf::ui::TextBox& b)
{
    const bool focused = b.hasKeyboardFocus();
    c.setColour (kf::draw::Colour ((focused ? focusRing : edge).getARGB()));
    c.drawRoundedRect (kf::draw::Rect { 0.5f, 0.5f, (float) b.getWidth() - 1.0f, (float) b.getHeight() - 1.0f }, 4.0f, focused ? 2.0f : 1.0f);
}

// JUCE's TextEditor's own font: 14 high (not 14 points).
kf::draw::Font LookAndFeel::textBoxFont() { return { juce::Font (juce::FontOptions (14.0f)).getHeightInPoints() }; }

kf::ui::Look::TextBoxColours LookAndFeel::textBoxColours()
{
    const auto k = [this] (int id) { return kf::draw::Colour (findColour (id).getARGB()); };
    TextBoxColours c;
    c.background = k (juce::TextEditor::backgroundColourId);
    c.text = k (juce::TextEditor::textColourId);
    c.outline = k (juce::TextEditor::outlineColourId);
    c.focusedOutline = k (juce::TextEditor::focusedOutlineColourId);
    c.highlight = k (juce::TextEditor::highlightColourId);
    c.highlightedText = k (juce::TextEditor::highlightedTextColourId);
    c.caret = k (juce::CaretComponent::caretColourId);
    c.shadow = k (juce::TextEditor::shadowColourId);
    return c;
}

void ListBoxModel::paintListBoxItem (int row, kf::draw::Canvas& c, int w, int h, bool s)
{
    Pen g (c);
    paintListBoxItem (row, g, w, h, s);
}
void ListBoxModel::listBoxItemClicked (int row, const kf::ui::Mouse& m) { listBoxItemClicked (row, uikf::Event (m)); }
void ListBoxModel::listBoxItemDoubleClicked (int row, const kf::ui::Mouse& m) { listBoxItemDoubleClicked (row, uikf::Event (m)); }

static juce::SparseSet<int> toJuce (const kf::ui::RowSet& r)
{
    juce::SparseSet<int> s;
    for (auto& run : r.ranges()) s.addRange ({ run.first, run.second });
    return s;
}

kf::String ListBoxModel::getDragSourceDescription (const kf::ui::RowSet& r)
{
    const auto v = getDragSourceDescription (toJuce (r));
    return v.isString() ? kf::String (v.toString().toStdString()) : kf::String();
}

bool ListBox::keyPressed (const juce::KeyPress& k) { return keyPressed (uikf::toKf (k)); }

void ListBox::setSelectedRows (const juce::SparseSet<int>& s, juce::NotificationType n)
{
    kf::ui::RowSet r;
    for (int i = 0; i < s.getNumRanges(); ++i) r.addRange (s.getRange (i).getStart(), s.getRange (i).getEnd());
    kf::ui::ListBox::setSelectedRows (r, n != juce::dontSendNotification);
}

juce::SparseSet<int> ListBox::getSelectedRows() const { return toJuce (kf::ui::ListBox::getSelectedRows()); }

// A scroll bar as drawScrollbar drew JUCE's, above.
void LookAndFeel::drawScrollbar (kf::draw::Canvas& c, const kf::ui::ScrollBar&, kf::draw::Rect a, bool vertical,
                                 int thumbStart, int thumbSize, bool over, bool down)
{
    Pen g (c);
    const int x = (int) a.x, y = (int) a.y, w = (int) a.w, h = (int) a.h;
    g.setColour (sunken);
    g.fillRect (kf::draw::IntRect (x, y, w, h));
    const auto thumb = vertical ? kf::draw::IntRect (x, thumbStart, w, thumbSize) : kf::draw::IntRect (thumbStart, y, thumbSize, h);
    g.setColour (down ? control : (over ? edge : scrollGrab));
    g.fillRoundedRectangle (thumb.toFloat().reduced (2.0f), 3.0f);
}

// JUCE's LookAndFeel_V4's, which this look was.
int LookAndFeel::sliderThumbRadius (const kf::ui::Slider& s)
{
    return kf::smallest (12, s.isHorizontal() ? (int) ((float) s.getHeight() * 0.5f) : (int) ((float) s.getWidth() * 0.5f));
}

kf::ui::TextEditStyle LookAndFeel::sliderTyping (const kf::ui::Slider&)
{
    kf::ui::TextEditStyle t;
    t.font = { smallPoints * textScale };
    t.text = kf::draw::Colour (findColour (juce::Slider::textBoxTextColourId).getARGB());
    t.background = kf::draw::Colour (findColour (juce::Slider::textBoxBackgroundColourId).getARGB());
    t.outline = kf::draw::Colour (findColour (juce::Slider::textBoxOutlineColourId).getARGB());
    t.highlight = kf::draw::Colour (findColour (juce::Slider::textBoxHighlightColourId).getARGB());
    t.numbers = true;
    return t;
}

juce::Label* LookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (jf (smallPoints));
    l->setColour (juce::Label::textColourId, juceColour (text));
    l->setColour (juce::Label::backgroundColourId, Colours::transparentBlack);
    l->setColour (juce::Label::outlineColourId, Colours::transparentBlack);
    return l;
}

void LookAndFeel::fillTextEditorBackground (Graphics& g, int w, int h, TextEditor&)
{
    g.setColour (juceColour (sunken));
    g.fillRoundedRectangle (Rectangle<int> (w, h).toFloat(), 4.0f);
}

void LookAndFeel::drawTextEditorOutline (Graphics& g, int w, int h, TextEditor& e)
{
    g.setColour (juceColour (e.hasKeyboardFocus (true) ? focusRing : edge));
    g.drawRoundedRectangle (Rectangle<int> (w, h).toFloat().reduced (0.5f), 4.0f, e.hasKeyboardFocus (true) ? 2.0f : 1.0f);
}

//==============================================================================
Carrier::Carrier() = default;
Carrier::~Carrier() = default;

juce::Component& Carrier::of (kf::ui::View& v)
{
    if (held == nullptr) held = std::make_unique<uikf::JuceView> (v);
    return *held;
}

HouseButton::HouseButton (const kf::String& label, const kf::String& tip, bool toggles) : JuceNamed (label)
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
    setHelp (wrapTip (tip));   // a screen reader's help is the tip, as JUCE's buttons'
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
static juce::Component::SafePointer<juce::Component> hostComponent, aboveQuestions;

void setHost (juce::Component* c) { hostComponent = c; }
juce::Component* host() { return hostComponent.getComponent(); }
void setQuestionsBelow (juce::Component* c) { aboveQuestions = c; }

static kf::ui::View* hostOwn = nullptr;
static kf::ui::View* aboveOwn = nullptr;
void setHostView (kf::ui::View* host, kf::ui::View* below) { hostOwn = host; aboveOwn = below; }
kf::ui::View* hostView() { return hostOwn; }

juce::Rectangle<int> questionBounds (juce::Rectangle<int> host, juce::Rectangle<int> above, juce::Rectangle<int> question)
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
struct PluginsAside : public juce::ModalComponentManager::Callback
{
    std::unique_ptr<juce::ModalComponentManager::Callback> inner;
    std::vector<juce::Component::SafePointer<juce::Component>> hidden;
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

    void hideIn (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isVisible()) continue;
            // A plug-in's window, or what shows one in the rack (decision 0058:
            // on the Mac that holds it in a native view of its own, outside this tree).
            if (editors::isDeviceWindow (child))
            {
                child->setVisible (false);
                hidden.emplace_back (child);
            }
            else hideIn (*child);
        }
    }

    // The same in Kalibre's own window (0197 layer 7): JUCE's parts are held by
    // uikf::Foreign views, each on the screen in a native view of its own.
    void hideIn (kf::ui::View& v)
    {
        for (auto* child : v.children())
        {
            if (! child->isVisible()) continue;
            // A device's window in the rack: its plug-in's own view is in it, cut by the rack (0058).
            if (dynamic_cast<DevicePanel*> (child) != nullptr) { hiddenViews.add (*child); continue; }
            if (auto* f = dynamic_cast<uikf::Foreign*> (child))
            {
                hideIn (f->component);
                auto* c = &f->component;
                if (c->isVisible() && (editors::isDeviceWindow (c)))
                {
                    c->setVisible (false);
                    hidden.emplace_back (c);
                }
            }
            else hideIn (*child);
        }
    }

    // Plug-ins moved into windows of their own (0056) step aside too: they're in
    // front of Kalibre's window, wherever on the screen the question is.
    void hideOwnWindows()
    {
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i)
            if (auto* w = dynamic_cast<juce::DocumentWindow*> (desktop.getComponent (i)))
                if (w->isVisible() && editors::isDeviceWindow (w->getContentComponent()))
                {
                    w->setVisible (false);
                    hidden.emplace_back (w);
                }
        // Windows of Kalibre's own holding a plug-in (0197 layer 7), and JUCE's with KALIBRE_JUCE_WINDOWS=on.
        for (auto* w : PluginWindow::all())
            if (w->isVisible())
            {
                w->setVisible (false);
                hiddenWindows.push_back (w);
            }
    }

    void modalStateFinished (int result) override
    {
        for (auto& h : hidden) if (h) h->setVisible (true);
        hiddenViews.showAgain();
        const auto& still = PluginWindow::all();
        for (auto* w : hiddenWindows)
            if (std::find (still.begin(), still.end(), w) != still.end()) w->setVisible (true);
        if (inner) inner->modalStateFinished (result);
    }
};
} // namespace

std::optional<juce::Rectangle<int>> ownQuestionPlace (juce::Rectangle<int> size)
{
    if (host() != nullptr) return std::nullopt;
    auto* hv = hostView();
    if (hv == nullptr) return std::nullopt;
    const auto area = uikf::screenArea (*hv);
    if (! area) return std::nullopt;
    std::optional<juce::Rectangle<int>> above;
    if (aboveOwn != nullptr && aboveOwn->isShowing()) above = uikf::screenArea (*aboveOwn);
    return questionBounds (*area, above.value_or (juce::Rectangle<int>()), size);
}

std::function<void()> pluginsAside()
{
    auto aside = std::make_shared<PluginsAside>();
    if (auto* h = host()) aside->hideIn (*h);
    else if (auto* hv = hostView()) aside->hideIn (*hv);
    aside->hideOwnWindows();
    return [aside] { aside->modalStateFinished (0); };
}

void present (juce::Component* w, juce::ModalComponentManager::Callback* cb, bool deleteWhenDismissed)
{
    auto aside = std::make_unique<PluginsAside>();
    aside->inner.reset (cb);
    if (auto* h = host())
    {
        aside->hideIn (*h);
        aside->hideOwnWindows();
        h->addAndMakeVisible (w);
        w->setAlwaysOnTop (true);
        auto* a = aboveQuestions.getComponent();
        const auto above = a != nullptr && a->isVisible() && h->isParentOf (a) ? h->getLocalArea (a, a->getLocalBounds()) : juce::Rectangle<int>();
        w->setBounds (questionBounds (h->getLocalBounds(), above, w->getBounds()));
    }
    else if (auto* hv = hostView())
    {
        // Over Kalibre's own main window: a small window of its own, placed as it
        // would be inside it; the window waits meanwhile (kf::ui::Window's gate).
        aside->hideIn (*hv);
        aside->hideOwnWindows();
        if (const auto area = uikf::screenArea (*hv))
        {
            std::optional<juce::Rectangle<int>> above;
            if (aboveOwn != nullptr && aboveOwn->isShowing()) above = uikf::screenArea (*aboveOwn);
            w->setBounds (questionBounds (*area, above.value_or (juce::Rectangle<int>()), w->getBounds()));
        }
        w->setAlwaysOnTop (true);
        w->addToDesktop (juce::ComponentPeer::windowHasDropShadow);
        w->setVisible (true);
        w->toFront (true);
    }
    w->enterModalState (true, aside.release(), deleteWhenDismissed);
    // A field to type in is ready, its text chosen, so typing replaces it:
    // otherwise the keys went to the window's shortcuts (the UAT typed a
    // section's name, and R started recording, decision 0133).
    for (auto* child : w->getChildren())
        if (auto* field = dynamic_cast<juce::TextEditor*> (child); field != nullptr && field->isVisible())
        {
            field->grabKeyboardFocus();
            field->selectAll();
            break;
        }
}
} // namespace kal::ui
