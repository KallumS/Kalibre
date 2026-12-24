// Kalibre's own controls held to JUCE's answers kept as files (0199 layer 7, piece 8,
// step c): what a screen reader hears of a view, written as a line, and a picture
// drawn, each compared with JUCE's for this system, kept in Tests/App/References/ui/
// (References.h's way). While JUCE is still fetched, the JUCE side is asked live too
// (until JUCE went, 0199 layer 7, piece 9): on the Mac its answers must be the ones kept; on a system
// whose aren't kept yet (Windows' and Linux's, recorded by a CI run before JUCE's
// fetch goes, piece 9), Kalibre's are held to JUCE's live ones, as before.

#pragma once

#include "References.h"
#include "Heard.h"
#include "Image.h"
#include "Ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <cstdlib>
#include <string>
#include <vector>


namespace kal::testing::keptUi
{
namespace refs = kal::testing::references;

// A screen reader's role, by JUCE's AccessibilityRole's names (as its carrier gave Kalibre's).
inline const char* roleName (kf::ui::Role r)
{
    using R = kf::ui::Role;
    switch (r)
    {
        case R::none: return "unspecified";
        case R::group: return "group";
        case R::button: return "button";
        case R::toggle: return "toggleButton";
        case R::radio: return "radioButton";
        case R::slider: return "slider";
        case R::comboBox: return "comboBox";
        case R::text: return "staticText";
        case R::textBox: return "editableText";
        case R::list: return "list";
        case R::listItem: return "listItem";
        case R::tree: return "tree";
        case R::treeItem: return "treeItem";
        case R::table: return "table";
        case R::scrollBar: return "scrollBar";
        case R::menu: return "popupMenu";
        case R::menuItem: return "menuItem";
        case R::image: return "image";
        case R::window: return "window";
        case R::dialog: return "dialogWindow";
        case R::label: return "label";
    }
    return "unspecified";
}

inline std::string flag (const char* name, bool on) { return std::string (" ") + name + "=" + (on ? "1" : "0"); }

// What a screen reader is told of a view of Kalibre's own, as each system's window
// tells it (kf::ui::heard): its role, words, value, tick and what it can do. (Not
// whether it can take a screen reader's focus: to JUCE every view can, unless a
// modal window holds the keys.)
inline std::string heardLine (const kf::ui::View& v)
{
    namespace h = kf::ui::heard;
    const auto r = h::roleOf (v);
    // Its value's words, else a tick's "On" or "Off" (JUCE's order of interfaces; each
    // system's window says a toggle's tick its own way, a button's as these words).
    auto value = h::hasValueInterface (v) ? h::valueWords (v) : std::nullopt;
    const bool hasValue = h::hasValueInterface (v) || h::checkable (v);
    if (! h::hasValueInterface (v) && h::checkable (v)) value = kf::String (v.tickState() > 0 ? "On" : "Off");
    const bool press = h::pressable (v) || (r == kf::ui::Role::textBox && h::textOf (v) == nullptr);
    return std::string ("role=") + roleName (r) + " title=\"" + v.heardTitle().toStdString() + "\" description=\""
         + v.description().toStdString() + "\" help=\"" + v.heardHelp().toStdString() + "\" value="
         + (hasValue ? "\"" + (value ? value->toStdString() : std::string()) + "\"" : std::string ("none"))
         + flag ("checkable", h::checkable (v)) + flag ("checked", v.tickState() > 0)
         + flag ("press", press) + flag ("toggle", h::togglable (v));
}


// Kalibre's lines against JUCE's for this system (kept, or JUCE's live ones while they
// aren't): how many differ, each shown.
inline int linesApart (const kf::String& name, const std::vector<std::string>& ours, const std::vector<std::string>& juceLive)
{
    refs::writeAnswers (refs::perSystem (name), refs::joined (ours).toStdString());
    const auto juces = refs::juceWordsOnThisSystem (name, juceLive);
    int apart = 0;
    for (size_t i = 0; i < std::max (ours.size(), juces.size()); ++i)
    {
        const auto a = i < juces.size() ? juces[i] : std::string ("(none)");
        const auto b = i < ours.size() ? ours[i] : std::string ("(none)");
        if (a != b) { ++apart; std::printf ("    %s %zu: JUCE \"%s\", Kalibre's \"%s\"\n", name.toRawUTF8(), i, a.c_str(), b.c_str()); }
    }
    return apart;
}

// The most any of two pixels' channels differ by (premultiplied, as both are kept).
inline int channelsApart (uint32_t a, uint32_t b)
{
    int most = 0;
    for (int s = 0; s < 32; s += 8) most = std::max (most, std::abs ((int) ((a >> s) & 0xff) - (int) ((b >> s) & 0xff)));
    return most;
}

// Pixels further apart than `by` in any channel (all of them if the sizes differ).
inline int pixelsApart (const kf::draw::Image& a, const kf::draw::Image& b, int by)
{
    if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return std::max (1, std::max (a.getWidth() * a.getHeight(), b.getWidth() * b.getHeight()));
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (channelsApart (a.pixel (x, y), b.pixel (x, y)) > by) ++n;
    return n;
}

// Pixels far apart (by more than `by` in a channel), as the eye sees them: one counts only
// where the other picture has nothing near its colour within a pixel of it, either way
// round. An edge smoothed its own way, or a letter half a pixel over, isn't counted (the
// musician's word: that's fine; Build 911's Linux, its letters' edges); a stroke missing,
// added or moved further is.
inline int pixelsFarApart (const kf::draw::Image& a, const kf::draw::Image& b, int by)
{
    if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return std::max (1, std::max (a.getWidth() * a.getHeight(), b.getWidth() * b.getHeight()));
    auto alone = [by] (const kf::draw::Image& x, const kf::draw::Image& y, int px, int py)
    {
        const auto c = x.pixel (px, py);
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx)
            {
                const int qx = px + dx, qy = py + dy;
                if (qx >= 0 && qy >= 0 && qx < y.getWidth() && qy < y.getHeight() && channelsApart (c, y.pixel (qx, qy)) <= by) return false;
            }
        return true;
    };
    int n = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (channelsApart (a.pixel (x, y), b.pixel (x, y)) > by && (alone (a, b, x, y) || alone (b, a, x, y))) ++n;
    return n;
}

// A picture's ground (its commonest colour) and strongest ink (the colour furthest from
// its ground), which an edge smoothed its own way hardly moves; a greyed control's words
// or a changed colour moves them far; of several as far, the commonest. (Tried in Build 911's wake, on every picture kept:
// the commonest strong colour, a mean of them, or the strongest seen twice, each found
// more pictures apart that the eye sees as the same; this found the fewest.)
struct Colours { uint32_t ground = 0, ink = 0; };
inline Colours coloursOf (const kf::draw::Image& im, int leastPixels = 1)
{
    std::map<uint32_t, int> count;
    for (int y = 0; y < im.getHeight(); ++y)
        for (int x = 0; x < im.getWidth(); ++x) ++count[im.pixel (x, y)];
    Colours c;
    int most = -1, far = -1, inkCount = -1;
    for (auto& [colour, n] : count) if (n > most) { most = n; c.ground = colour; }
    // Of colours of `leastPixels` or more (a picture with none but its ground: of any).
    const int least = std::any_of (count.begin(), count.end(), [&] (auto& e) { return e.first != c.ground && e.second >= leastPixels; }) ? leastPixels : 1;
    for (auto& [colour, n] : count) if (n >= least) far = std::max (far, channelsApart (colour, c.ground));
    // Of the colours as far as that, the commonest: Linux's spectrum had its chosen range's
    // yellow and one pale grey pixel as far, and which came first in the list decided
    // (Builds 911 and 912).
    for (auto& [colour, n] : count)
        if (n >= least && channelsApart (colour, c.ground) == far && n > inkCount) { inkCount = n; c.ink = colour; }
    return c;
}

// How far apart two pictures' grounds or strongest inks are, in 255ths in any channel:
// their inks read from every colour, or from colours of 3 pixels or more, whichever agree
// better. One or two pixels are often a letter's or a line's smoothed edge: on the Mac
// Kalibre's words are drawn as JUCE's were, so even those match and are the truer ink, but
// Build 916's Linux Debug piano roll's farthest colour was one pixel of a letter's edge,
// and Kalibre's, without that pixel, 18 of 255 from it (its 15,000 pixels of grey alike).
// Greyed words or a changed colour move both.
inline int coloursApart (const kf::draw::Image& a, const kf::draw::Image& b)
{
    if (a.getWidth() != b.getWidth() || a.getHeight() != b.getHeight()) return 255;
    int best = 255;
    for (int least : { 1, 3 })
    {
        const auto x = coloursOf (a, least), y = coloursOf (b, least);
        best = std::min (best, std::max (channelsApart (x.ground, y.ground), channelsApart (x.ink, y.ink)));
    }
    return best;
}

inline kf::String pictureName (const kf::String& name) { return name + "-" + refs::systemName() + ".png"; }

// The picture JUCE drew, for this system: kept as a PNG (it rests on the system's fonts
// and drawing), recorded or checked while JUCE is here to ask; JUCE's live one where
// this system's isn't kept (an invalid picture once JUCE has gone).
inline kf::draw::Image juceDrew (const kf::String& name, const kf::draw::Image& juceLive)
{
    const auto f = refs::file (pictureName (name));
    if (! f.existsAsFile())
    {
        std::printf ("  no picture of JUCE's kept for this system (%s): JUCE's live one\n", pictureName (name).toRawUTF8());
        return juceLive;
    }
    const auto kept = kf::draw::Image::readPng (f);
    return kept;
}

// Written to KALIBRE_TEST_PICTURES's folder, to see (on CI KALIBRE_OWN_PICTURES's, kept as
// a download: Build 910's Linux showed only JUCE's side of a difference).
inline void show (const kf::String& name, const kf::draw::Image& im)
{
    const auto* out = std::getenv ("KALIBRE_TEST_PICTURES");
    if (out == nullptr) out = std::getenv ("KALIBRE_OWN_PICTURES");
    if (out == nullptr) return;
    // Each kept: a name shown again (a test's second look, its words changed on purpose) is
    // numbered, not over the first (Build 911 kept only the last).
    static std::map<std::string, int> shown;   // this run's
    const auto base = name.replaceCharacter ('/', '-');
    const int n = ++shown[base.toStdString()];
    im.writePng (kf::File (out).getChildFile (base + (n > 1 ? "-" + kf::String (n) : kf::String()) + ".png"));
}

// Kalibre's picture against JUCE's for this system: 1 if it's off, 0 if not. Drawn by the
// system's own drawing, as Kalibre's windows draw, an edge is smoothed its own way (the
// musician's word: that's fine), so it's the pixels far apart (more than 96 of 255 in a
// channel, nothing as near within a pixel: pixelsFarApart) that are counted, fewer than 1 in 100 allowed, as the system drawing's own
// test allows ("draw (0197, layer 6)"): the shapes, colours and words where JUCE's were.
// And its ground and strongest ink (coloursOf) within 16 of 255 of JUCE's (honest pictures
// are within 11; a greyed control's words, or a control drawn as if the pointer were over
// it, 23 and more): a shade wrong everywhere, which no single pixel shows by 96.
// A big view of many small things (the piano roll's notes, hollow, are 1 in 100 of its
// pixels) allows fewer far pixels: `perThousand` of them.
inline int offFromJuce (const kf::String& name, const kf::draw::Image& ours, const kf::draw::Image& juceLive, int perThousand = 10)
{
    const auto juce = juceDrew (name, juceLive);
    show (name + "-own", ours);
    show (name + "-juce", juce);
    const int far = pixelsFarApart (ours, juce, 96), all = std::max (1, ours.getWidth() * ours.getHeight());
    if (far > 0) std::printf ("    %s: %d of %d pixels far from JUCE's\n", name.toRawUTF8(), far, all);
    if (far * 1000 >= all * perThousand && ours.getWidth() == juce.getWidth() && ours.getHeight() == juce.getHeight())
    {
        // Where: how many in each strip across, for a system whose pictures aren't at hand.
        for (int y = 0; y < ours.getHeight(); y += 20)
        {
            int n = 0, from = ours.getWidth(), to = 0;
            for (int py = y; py < std::min (y + 20, ours.getHeight()); ++py)
                for (int x = 0; x < ours.getWidth(); ++x)
                    if (channelsApart (ours.pixel (x, py), juce.pixel (x, py)) > 96) { ++n; from = std::min (from, x); to = std::max (to, x); }
            if (n > 0) std::printf ("      %d to %d down: %d, from %d to %d across\n", y, y + 20, n, from, to);
        }
    }
    const int colours = coloursApart (ours, juce);
    if (colours > 16) std::printf ("    %s: its ground or strongest ink %d of 255 from JUCE's\n", name.toRawUTF8(), colours);
    return far * 1000 < all * perThousand && colours <= 16 ? 0 : 1;
}
} // namespace kal::testing::keptUi
