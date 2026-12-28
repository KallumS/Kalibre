#include "ThemeManager.h"
#include "Folders.h"
#include "OwnTypes.h"
#include "Parts.h"
#include "Pen.h"

#include <algorithm>
#include <cmath>

namespace kal
{

using theme::Making;

//==============================================================================
namespace themefiles
{
static const char* const ending = ".kalibretheme";

kf::File folder() { return kf::folders::support().getChildFile ("Themes"); }
static kf::File fileFor (const kf::String& name) { return folder().getChildFile (kf::File::createLegalFileName (name) + ending); }
static kf::String hex (theme::Colour c) { return kf::String::formatted ("#%06X", (unsigned) (c.getARGB() & 0xffffffu)); }
static std::optional<theme::Colour> colour (const kf::String& typed)
{
    auto t = typed.trim().toStdString();
    if (! t.empty() && t[0] == '#') t.erase (0, 1);
    if (t.size() == 3) t = { t[0], t[0], t[1], t[1], t[2], t[2] };
    if (t.size() != 6 || t.find_first_not_of ("0123456789abcdefABCDEF") != std::string::npos) return std::nullopt;
    return theme::Colour (0xff000000u | (std::uint32_t) std::stoul (t, nullptr, 16));
}

kf::String text (const Making& m)
{
    kf::String s;
    s << "Kalibre theme 1\nname " << m.name << "\n";
    for (int i = 0; i < Making::count; ++i) s << Making::said (i).key << " " << hex (m.colours[(size_t) i]) << "\n";
    return s;
}

std::optional<Making> read (const kf::String& words)
{
    const auto lines = kf::fromLines (words);
    if (lines.empty() || ! lines[0].startsWith ("Kalibre theme")) return std::nullopt;
    Making m = theme::makingOf (theme::palettes().front());   // a colour a later Kalibre adds, or one that's missing: the first theme's
    m.name = {};
    for (auto& l : lines)
    {
        const auto key = l.upToFirstOccurrenceOf (" ", false, false), rest = l.fromFirstOccurrenceOf (" ", false, false).trim();
        if (key == "name") m.name = rest;
        for (int i = 0; i < Making::count; ++i)
            if (key == Making::said (i).key) if (const auto c = colour (rest)) m.colours[(size_t) i] = *c;
    }
    if (m.name.isEmpty()) return std::nullopt;
    return m;
}

static bool sameName (const kf::String& a, const kf::String& b)
{
    return a.equalsIgnoreCase (b) || kf::File::createLegalFileName (a).equalsIgnoreCase (kf::File::createLegalFileName (b));
}

kf::String freeName (const kf::String& wanted, const kf::String& but)
{
    kf::String base = wanted.trim();
    if (kf::File::createLegalFileName (base).trim().isEmpty()) base = "My Theme";
    const auto taken = [&but] (const kf::String& n)
    {
        for (int i = 0; i < (int) theme::palettes().size(); ++i)
        {
            const kf::String has (theme::palettes()[(size_t) i].name);
            if (sameName (has, n) && ! (i >= theme::builtIn() && but.isNotEmpty() && has == but)) return true;
        }
        return false;
    };
    kf::String n = base;
    for (int i = 2; taken (n); ++i) n = base + " " + kf::String (i);
    return n;
}

std::vector<Making> load()
{
    std::vector<Making> all;
    if (! folder().isDirectory()) return all;
    for (auto& f : folder().findChildFiles (kf::File::findFiles, false, "*" + kf::String (ending)))
        if (auto m = f.getSize() < 65536 ? read (f.loadFileAsString()) : std::nullopt)
        {
            bool twice = false;
            for (int i = 0; i < theme::builtIn(); ++i) twice = twice || sameName (theme::palettes()[(size_t) i].name, m->name);
            for (auto& o : all) twice = twice || sameName (o.name, m->name);
            // One copied by hand, its name still another's: its file's.
            if (twice) m->name = f.getFileNameWithoutExtension();
            for (auto& o : all) if (sameName (o.name, m->name)) m->name.clear();
            for (int i = 0; i < theme::builtIn(); ++i) if (sameName (theme::palettes()[(size_t) i].name, m->name)) m->name.clear();
            if (m->name.isNotEmpty()) all.push_back (*m);
        }
    std::sort (all.begin(), all.end(), [] (const Making& a, const Making& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    return all;
}

bool save (const Making& m)
{
    return folder().createDirectory() && fileFor (m.name).replaceWithText (text (m), false, false, nullptr);
}

bool remove (const kf::String& name)
{
    // Whichever file says it's this one: its own, or one given another name by hand.
    if (const auto f = fileFor (name); f.existsAsFile())
        if (const auto m = read (f.loadFileAsString()); m && m->name == name) return f.deleteFile();
    for (auto& f : folder().findChildFiles (kf::File::findFiles, false, "*" + kf::String (ending)))
        if (const auto m = read (f.loadFileAsString()); m && (m->name == name || f.getFileNameWithoutExtension() == name)) return f.deleteFile();
    return false;
}
} // namespace themefiles

//==============================================================================
namespace
{
constexpr int ringed = 3;

// Kalibre's window, small, in a theme's own colours.
void drawSmallWindow (Pen& g, kf::draw::Rect r, const theme::Palette& p)
{
    const float u = r.h / 100.0f;   // a hundredth of its height
    const float corner = theme::style::cornerSmall;
    g.setColour (p.ground);
    g.fillRoundedRectangle (r, corner);
    const auto part = [&] (float x, float y, float w, float h, theme::Colour c, float round = 0.0f)
    {
        g.setColour (c);
        g.fillRoundedRectangle ({ r.x + x * r.w, r.y + y * u, w * r.w, h * u }, round * u);
    };
    // The top bar: words, buttons, one that's on.
    part (0.04f, 7, 0.14f, 5, p.text, 2);
    part (0.21f, 7, 0.09f, 5, p.textSecondary, 2);
    for (int i = 0; i < 3; ++i) part (0.56f + 0.135f * (float) i, 4, 0.115f, 11, i == 1 ? p.accent : p.control, 3);
    // The tracks: names on the window's colour, clips on the editors'.
    part (0.27f, 20, 0.73f, 45, p.roll);
    part (0.0f, 19, 1.0f, 1.2f, p.rule);
    for (int i = 1; i < 4; ++i) part (0.27f + 0.1825f * (float) i, 20, 0.004f, 45, p.rule);
    for (int i = 0; i < 3; ++i)
    {
        const float y = 25.0f + 14.0f * (float) i;
        part (0.04f, y + 2, 0.11f, 4, p.text, 2);
        part (0.18f, y, 0.055f, 8, p.control, 2);
        static constexpr float from[] { 0.27f, 0.45f, 0.27f }, wide[] { 0.36f, 0.42f, 0.55f };
        static constexpr int which[] { 1, 3, 4 };
        const bool chosen = i == 1;
        theme::Colour c = theme::trackColours()[(size_t) which[i]];
        if (p.light) c = c.interpolatedWith (theme::Colour (0xff000000u), 0.38f);
        if (chosen) part (from[i] - 0.008f, y - 1.6f, wide[i] + 0.016f, 13.2f, p.accent, 2);
        part (from[i], y, wide[i], 10, c, 1.5f);
    }
    part (0.62f, 20, 0.006f, 45, p.playhead);
    // The editor below: rows, notes, a button that's on.
    part (0.0f, 65, 1.0f, 1.2f, p.rule);
    part (0.04f, 69, 0.13f, 8, p.accent, 3);
    part (0.19f, 69, 0.13f, 8, p.control, 3);
    part (0.87f, 69, 0.09f, 8, p.warn, 3);
    part (0.0f, 80, 1.0f, 14, p.sunken);
    for (int i = 0; i < 6; ++i) part (0.06f + 0.15f * (float) i, 82.0f + (float) ((i * 5) % 9), 0.11f, 3, i == 2 ? p.accent : p.control, 1);
    g.setColour (p.edge);
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}
} // namespace

//==============================================================================
// One theme: its picture and its name. A click or Space uses it.
class ThemeManagerView::Card : public kf::ui::View
{
public:
    Card (ThemeManagerView& v, int p) : owner (v), place (p)
    {
        const kf::String name (theme::palettes()[(size_t) p].name);
        describe (kf::ui::Role::radio, name, "Uses this theme.");
        setWantsKeyboardFocus (true);
    }
    void paint (kf::draw::Canvas& canvas) override
    {
        if (place >= (int) theme::palettes().size()) return;
        Pen g (canvas);
        const auto& p = theme::palettes()[(size_t) place];
        const bool on = theme::currentPalette() == place;
        const int names = theme::px (22);
        const kf::draw::Rect picture { (float) ringed + 1, (float) ringed + 1, (float) getWidth() - 2 * ringed - 2, (float) (getHeight() - names - 2 * ringed - 2) };
        if (on || over)
        {
            g.setColour (on ? theme::accent : theme::edge);
            g.fillRoundedRectangle (picture.expanded (on ? (float) ringed : 1.5f), theme::style::cornerSmall + (float) ringed);
        }
        drawSmallWindow (g, picture, p);
        // The chosen one's told by a tick too, not by colour alone.
        g.setColour (theme::text);
        g.setFont (theme::font (theme::bodyPoints, on));
        g.drawText ((on ? kf::String::fromUTF8 ("\xe2\x9c\x93 ") : kf::String()) + p.name, 2, getHeight() - names, getWidth() - 4, names, kf::draw::centred, true);
        if (hasKeyboardFocus() && focusCause() == Focus::tab) theme::drawFocusRing (g, localBounds());
    }
    void mouseDown (const kf::ui::Mouse&) override { owner.use (place, true); }
    void mouseDoubleClick (const kf::ui::Mouse&) override { if (place >= theme::builtIn()) owner.edit(); }
    void mouseEnter (const kf::ui::Mouse&) override { over = true; repaint(); }
    void mouseExit (const kf::ui::Mouse&) override { over = false; repaint(); }
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }
    bool activate() override { owner.use (place, true); return true; }
    int tickState() const override { return theme::currentPalette() == place ? 1 : 0; }
    bool keyPressed (const kf::ui::Key& k) override;

private:
    ThemeManagerView& owner;
    const int place;
    bool over = false;
};

// Every card, Kalibre's then the user's, as many across as there's room for.
class ThemeManagerView::Grid : public kf::ui::View
{
public:
    explicit Grid (ThemeManagerView& v) : owner (v) { describe (kf::ui::Role::group, "Themes"); }
    // As many cards as there are themes, laid out so wide; how high that comes to.
    int lay (int width)
    {
        const int n = (int) theme::palettes().size();
        std::string now;
        for (auto& p : theme::palettes()) now += std::string (p.name) + "\n";
        if (now != names)
        {
            names = now;
            cards.clear();
            for (int i = 0; i < n; ++i) { cards.push_back (std::make_unique<Card> (owner, i)); add (*cards.back()); }
        }
        across = std::max (1, width / theme::px (172));
        const int w = width / across, h = theme::px (128), head = theme::px (28);
        int y = 0;
        const auto group = [&] (int from, int to)
        {
            y += head;
            for (int i = from; i < to; ++i) uikf::place (*cards[(size_t) i], kf::draw::IntRect (((i - from) % across) * w, y + ((i - from) / across) * h, w, h).reduced (theme::px (4)));
            y += ((to - from + across - 1) / across) * h;
        };
        heads.clear();
        // The user's own first: they're why the list's longer.
        if (n > theme::builtIn()) { heads.push_back ({ y, "Your Themes" }); group (theme::builtIn(), n); }
        heads.push_back ({ y, "Kalibre's Themes" });
        group (0, theme::builtIn());
        return y;
    }
    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        g.setColour (theme::text);
        g.setFont (theme::font (theme::bodyPoints, true));
        for (auto& [y, words] : heads) g.drawText (words, theme::px (6), y, getWidth() - theme::px (12), theme::px (26), kf::draw::centredLeft, true);
    }
    // An arrow key's: the card that way in the same group, or none.
    void go (int from, int dx, int dy)
    {
        const int to = from + dx + dy * across, first = from < theme::builtIn() ? 0 : theme::builtIn(), last = from < theme::builtIn() ? theme::builtIn() : (int) cards.size();
        if (to < first || to >= last) return;
        owner.use (to, true);
        if (to < (int) cards.size()) { cards[(size_t) to]->grabKeyboardFocus(); see (to); }
    }
    void see (int card)
    {
        if (card < 0 || card >= (int) cards.size()) return;
        const auto b = cards[(size_t) card]->bounds();
        const auto seen = owner.scroll.getViewArea();
        if ((int) b.y < seen.y) owner.scroll.setViewPosition (0, (int) b.y - theme::px (30));
        else if ((int) b.bottom() > seen.getBottom()) owner.scroll.setViewPosition (0, (int) b.bottom() - seen.h + theme::px (4));
    }

private:
    ThemeManagerView& owner;
    std::vector<std::unique_ptr<Card>> cards;
    std::vector<std::pair<int, const char*>> heads;
    std::string names;
    int across = 1;
};

bool ThemeManagerView::Card::keyPressed (const kf::ui::Key& k)
{
    if (k.modifiers().isAnyKeyDown()) return false;
    if (k.code() == kf::ui::Key::left)  { owner.grid->go (place, -1, 0); return true; }
    if (k.code() == kf::ui::Key::right) { owner.grid->go (place, 1, 0); return true; }
    if (k.code() == kf::ui::Key::up)    { owner.grid->go (place, 0, -1); return true; }
    if (k.code() == kf::ui::Key::down)  { owner.grid->go (place, 0, 1); return true; }
    if (k.code() == kf::ui::Key::space || k.code() == kf::ui::Key::enter) { owner.use (place, true); return true; }
    return false;
}

//==============================================================================
// The Creator's list: each part of Kalibre, its colour beside it; the one the picker's changing is lit.
class ThemeManagerView::Roles : public kf::ui::View
{
public:
    explicit Roles (ThemeManagerView& v)
    {
        describe (kf::ui::Role::group, "Colours");
        for (int i = 0; i < Making::count; ++i) { rows.push_back (std::make_unique<Row> (v, i)); add (*rows.back()); }
    }
    void resized() override
    {
        for (int i = 0; i < (int) rows.size(); ++i)
        {
            const int top = getHeight() * i / (int) rows.size(), foot = getHeight() * (i + 1) / (int) rows.size();
            uikf::place (*rows[(size_t) i], { 0, top, getWidth(), foot - top });
        }
    }

private:
    struct Row : kf::ui::View
    {
        Row (ThemeManagerView& v, int r) : owner (v), role (r)
        {
            describe (kf::ui::Role::radio, Making::said (r).name, Making::said (r).tip);
            setTooltip (Making::said (r).tip);
            setWantsKeyboardFocus (true);
        }
        void paint (kf::draw::Canvas& canvas) override
        {
            if (! owner.draft) return;
            Pen g (canvas);
            const bool on = owner.role == role;
            theme::drawRowWash (g, getWidth(), getHeight(), over ? 1.0f : 0.0f, on ? 1.0f : 0.0f);
            const float s = (float) std::min (getHeight() - 8, theme::px (18));
            const kf::draw::Rect at { 10.0f, ((float) getHeight() - s) * 0.5f, s * 1.7f, s };
            g.setColour (owner.draft->colours[(size_t) role]);
            g.fillRoundedRectangle (at, theme::style::cornerSmall);
            g.setColour (theme::edge);
            g.drawRoundedRectangle (at.reduced (0.5f), theme::style::cornerSmall, 1.0f);
            g.setColour (theme::text);
            g.setFont (theme::font (theme::bodyPoints, on));
            g.drawText (Making::said (role).name, (int) at.right() + 10, 0, getWidth() - (int) at.right() - 16, getHeight(), kf::draw::centredLeft, true);
            if (hasKeyboardFocus() && focusCause() == Focus::tab) theme::drawFocusRing (g, localBounds());
        }
        void mouseDown (const kf::ui::Mouse&) override { owner.choose (role); }
        void mouseEnter (const kf::ui::Mouse&) override { over = true; repaint(); }
        void mouseExit (const kf::ui::Mouse&) override { over = false; repaint(); }
        void focusGained() override { repaint(); }
        void focusLost() override { repaint(); }
        bool activate() override { owner.choose (role); return true; }
        int tickState() const override { return owner.role == role ? 1 : 0; }
        bool keyPressed (const kf::ui::Key& k) override
        {
            if (k.modifiers().isAnyKeyDown()) return false;
            const int to = k.code() == kf::ui::Key::up ? role - 1 : k.code() == kf::ui::Key::down ? role + 1 : -1;
            if (k.code() == kf::ui::Key::space || k.code() == kf::ui::Key::enter) { owner.choose (role); return true; }
            if (to < 0 || to >= Making::count) return k.code() == kf::ui::Key::up || k.code() == kf::ui::Key::down;
            owner.choose (to);
            owner.roles->rows[(size_t) to]->grabKeyboardFocus();
            return true;
        }
        ThemeManagerView& owner;
        const int role;
        bool over = false;
    };
    std::vector<std::unique_ptr<Row>> rows;
};

// The picker: how strong across and how bright up, and the hue along a strip below.
class ThemeManagerView::Picker : public kf::ui::View
{
public:
    explicit Picker (ThemeManagerView& v) : owner (v)
    {
        describe (kf::ui::Role::group, "Colour Picker", "Drag for the shade; drag the strip below for the hue. The arrow keys move the shade, with Shift the hue.");
        setWantsKeyboardFocus (true);
    }
    // The colour from elsewhere: a grey keeps the hue that was there, or it would jump to red.
    void take (kf::draw::Colour c)
    {
        if (c.getARGB() == now().getARGB()) { repaint(); return; }
        float h, s, b;
        c.getHSB (h, s, b);
        if (s > 0.001f && b > 0.001f) hue = h;
        if (b > 0.001f) strong = s;
        bright = b;
        repaint();
    }
    kf::draw::Colour now() const { return kf::draw::Colour::fromHSV (hue, strong, bright, 1.0f); }
    kf::draw::Rect square() const { return { 9, 9, (float) getWidth() - 18, (float) getHeight() - 18 - (float) theme::px (30) }; }
    kf::draw::Rect strip() const { return { 9, (float) getHeight() - 9 - (float) theme::px (18), (float) getWidth() - 18, (float) theme::px (18) }; }
    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        const auto a = square(), b = strip();
        if (a.w < 4 || a.h < 4) return;
        if (! shades || shadesHue != hue)
        {
            const auto fresh = kf::draw::Picture::make (64, 64);
            shadesHue = hue;
            for (int y = 0; y < 64; ++y)
                for (int x = 0; x < 64; ++x)
                    fresh->pixels[(size_t) (y * 64 + x)] = kf::draw::Colour::fromHSV (hue, (float) x / 63.0f, 1.0f - (float) y / 63.0f, 1.0f).getARGB();
            shades = fresh;
        }
        if (! hues)
        {
            const auto fresh = kf::draw::Picture::make (360, 4);
            for (int i = 0; i < 360 * 4; ++i) fresh->pixels[(size_t) i] = kf::draw::Colour::fromHSV ((float) (i % 360) / 360.0f, 1.0f, 1.0f, 1.0f).getARGB();
            hues = fresh;
        }
        g.drawPicture (shades, a);
        g.drawPicture (hues, b);
        g.setColour (theme::edge);
        g.drawRect (a, 1.0f);
        g.drawRect (b, 1.0f);
        const auto ring = [&g] (float x, float y, float r, kf::draw::Colour inside)
        {
            g.setColour (inside);
            g.fillEllipse (x - r, y - r, 2 * r, 2 * r);
            g.setColour (kf::draw::Colour (0xff000000u));
            g.drawEllipse (x - r, y - r, 2 * r, 2 * r, 3.5f);
            g.setColour (kf::draw::Colour (0xffffffffu));
            g.drawEllipse (x - r, y - r, 2 * r, 2 * r, 1.6f);
        };
        ring (a.x + strong * a.w, a.y + (1.0f - bright) * a.h, 7.0f, now());
        ring (b.x + hue * b.w, b.y + b.h * 0.5f, b.h * 0.5f, kf::draw::Colour::fromHSV (hue, 1.0f, 1.0f, 1.0f));
        if (hasKeyboardFocus() && focusCause() == Focus::tab) theme::drawFocusRing (g, localBounds());
    }
    void mouseDown (const kf::ui::Mouse& m) override { onStrip = m.y() > square().bottom() + 4; moved (m); }
    void mouseDrag (const kf::ui::Mouse& m) override { moved (m); }
    void mouseUp (const kf::ui::Mouse&) override { owner.setColour (now(), true); }
    void focusGained() override { repaint(); }
    void focusLost() override { repaint(); }
    bool keyPressed (const kf::ui::Key& k) override
    {
        const int dx = k.code() == kf::ui::Key::left ? -1 : k.code() == kf::ui::Key::right ? 1 : 0, dy = k.code() == kf::ui::Key::down ? -1 : k.code() == kf::ui::Key::up ? 1 : 0;
        if (dx == 0 && dy == 0) return false;
        if (k.modifiers().isShiftDown()) hue = kf::limit (0.0f, 0.999f, hue + 0.01f * (float) (dx + dy));
        else { strong = kf::limit (0.0f, 1.0f, strong + 0.02f * (float) dx); bright = kf::limit (0.0f, 1.0f, bright + 0.02f * (float) dy); }
        owner.setColour (now(), true);
        repaint();
        return true;
    }

private:
    void moved (const kf::ui::Mouse& m)
    {
        const auto a = square(), b = strip();
        if (onStrip) hue = kf::limit (0.0f, 0.999f, (m.x() - b.x) / b.w);
        else
        {
            strong = kf::limit (0.0f, 1.0f, (m.x() - a.x) / a.w);
            bright = kf::limit (0.0f, 1.0f, 1.0f - (m.y() - a.y) / a.h);
        }
        owner.setColour (now(), false);
        repaint();
    }
    ThemeManagerView& owner;
    float hue = 0, strong = 0, bright = 0, shadesHue = -1;
    bool onStrip = false;
    kf::draw::PictureRef shades, hues;
};

// What it'll look like, as it's dragged; all of Kalibre follows when it's let go.
class ThemeManagerView::Preview : public kf::ui::View
{
public:
    explicit Preview (ThemeManagerView& v) : owner (v) { describe (kf::ui::Role::image, "Preview"); }
    void paint (kf::draw::Canvas& canvas) override
    {
        if (! owner.draft) return;
        Pen g (canvas);
        drawSmallWindow (g, localBounds(), theme::made (*owner.draft));
    }
private:
    ThemeManagerView& owner;
};

//==============================================================================
ThemeManagerView::ThemeManagerView (Use u, Say s)
    : use (std::move (u)), say (std::move (s)), grid (std::make_unique<Grid> (*this)), roles (std::make_unique<Roles> (*this)),
      picker (std::make_unique<Picker> (*this)), preview (std::make_unique<Preview> (*this))
{
    describe (kf::ui::Role::none, "Theme Manager");
    scroll.setViewedComponent (grid.get());
    scroll.setScrollBarsShown (true, false);
    update();
}

ThemeManagerView::~ThemeManagerView() { scroll.setViewedComponent (nullptr); }

void ThemeManagerView::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::ground);
}

kf::draw::IntRect ThemeManagerView::room() const { return uikf::area (*this).reduced (theme::px (16)); }

void ThemeManagerView::resized() { refresh(); }
void ThemeManagerView::themeChanged() { refresh(); }

void ThemeManagerView::refresh()
{
    kf::ui::Declared::resized();
    if (! draft)
    {
        const int w = scroll.getWidth() - scroll.getScrollBarThickness();
        if (w > 0) grid->setSize (w, grid->lay (w));
    }
    for (auto* v : std::initializer_list<kf::ui::View*> { grid.get(), roles.get(), picker.get(), preview.get() })
    {
        v->repaint();
        for (auto* k : v->children()) k->repaint();
    }
    repaint();
}

int ThemeManagerView::place (const kf::String& name) const
{
    for (int i = theme::builtIn(); i < (int) theme::palettes().size(); ++i) if (name == theme::palettes()[(size_t) i].name) return i;
    return -1;
}

void ThemeManagerView::newTheme()
{
    if (draft) return;
    auto m = theme::makingOf (theme::palettes()[(size_t) theme::currentPalette()]);
    m.name = themefiles::freeName ("My Theme");
    begin (std::move (m), {});
}

void ThemeManagerView::edit()
{
    const int at = theme::currentPalette() - theme::builtIn();
    if (draft || at < 0 || at >= (int) theme::ownThemes().size()) return;
    const auto m = theme::ownThemes()[(size_t) at];
    begin (m, m.name);
}

void ThemeManagerView::begin (Making m, const kf::String& savedAs)
{
    before = theme::currentPalette();
    editing = savedAs;
    draft = opened = std::move (m);
    role = 0;
    picker->take (draft->colours[0]);
    show();
}

// The draft among the user's (in its own place, or at the end), and used: all of Kalibre in it.
void ThemeManagerView::show()
{
    if (! draft) return;
    auto all = theme::ownThemes();
    if (shownAt >= 0 && shownAt < (int) all.size()) all[(size_t) shownAt] = *draft;
    else if (editing.isNotEmpty() && place (editing) >= 0) { shownAt = place (editing) - theme::builtIn(); all[(size_t) shownAt] = *draft; }
    else { shownAt = (int) all.size(); all.push_back (*draft); }
    theme::setOwnThemes (std::move (all));
    use (theme::builtIn() + shownAt, false);
    refresh();
}

void ThemeManagerView::choose (int r)
{
    if (! draft) return;
    role = kf::limit (0, (int) Making::count - 1, r);
    picker->take (draft->colours[(size_t) role]);
    refresh();
}

void ThemeManagerView::setColour (kf::draw::Colour c, bool settled)
{
    if (! draft) return;
    draft->colours[(size_t) role] = c.withAlpha (1.0f);
    picker->take (c.withAlpha (1.0f));
    if (settled) show();
    else { preview->repaint(); roles->repaint(); for (auto* k : roles->children()) k->repaint(); update(); }
}

void ThemeManagerView::setName (const kf::String& n)
{
    if (draft && n.trim().isNotEmpty()) draft->name = n.trim();
    update();
}

bool ThemeManagerView::save()
{
    if (! draft) return true;
    // Its own name, or the next one free; what it was called before isn't in its way.
    const int mine = shownAt;
    auto all = theme::ownThemes();
    if (mine >= 0 && mine < (int) all.size()) all.erase (all.begin() + mine);
    auto m = *draft;
    theme::setOwnThemes (all);
    m.name = themefiles::freeName (m.name);
    if (! themefiles::save (m))
    {
        shownAt = -1;
        const auto was = editing;
        editing = {};
        show();
        editing = was;
        say ("Theme not saved: the Themes folder can't be written to.");
        return false;
    }
    if (editing.isNotEmpty() && editing != m.name) themefiles::remove (editing);
    all.push_back (m);
    std::sort (all.begin(), all.end(), [] (const Making& a, const Making& b) { return a.name.compareIgnoreCase (b.name) < 0; });
    theme::setOwnThemes (std::move (all));
    draft.reset();
    shownAt = -1;
    use (place (m.name), false);
    refresh();
    grid->see (place (m.name));
    say ("Theme saved: " + m.name + ".");
    return true;
}

void ThemeManagerView::cancel()
{
    if (! draft) return;
    auto all = theme::ownThemes();
    if (shownAt >= 0 && shownAt < (int) all.size())
    {
        if (editing.isNotEmpty()) all[(size_t) shownAt] = opened;
        else all.erase (all.begin() + shownAt);
    }
    theme::setOwnThemes (std::move (all));
    draft.reset();
    shownAt = -1;
    use (before, false);
    refresh();
}

void ThemeManagerView::close (std::function<void()> then)
{
    if (! changed()) { cancel(); then(); return; }
    kf::ui::Question w ("Save theme?", "Unsaved changes will be lost.");
    w.addButton ("Save", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Don't Save", 2);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, alive = std::weak_ptr<int> (here), then] (int r, const kf::ui::Question&)
    {
        if (alive.expired() || r == 0) return;
        if (r == 1 && ! save()) return;
        cancel();
        then();
    });
}

void ThemeManagerView::askToDelete()
{
    if (draft || theme::currentPalette() < theme::builtIn()) return;
    kf::ui::Question w ("Delete theme \"" + kf::String (theme::palettes()[(size_t) theme::currentPalette()].name) + "\"?", "It can't be brought back.");
    w.addButton ("Delete", 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Cancel", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, alive = std::weak_ptr<int> (here)] (int r, const kf::ui::Question&) { if (r == 1 && ! alive.expired()) deleteTheme(); });
}

void ThemeManagerView::deleteTheme()
{
    const int at = theme::currentPalette() - theme::builtIn();
    auto all = theme::ownThemes();
    if (draft || at < 0 || at >= (int) all.size()) return;
    const auto name = all[(size_t) at].name;
    if (! themefiles::remove (name)) { say ("Theme not deleted: its file can't be removed."); return; }
    all.erase (all.begin() + at);
    use (0, false);
    theme::setOwnThemes (std::move (all));
    refresh();
    say ("Theme deleted: " + name + ".");
}

bool ThemeManagerView::keyPressed (const kf::ui::Key& k)
{
    if (draft && k.code() == kf::ui::Key::escape && ! k.modifiers().isAnyKeyDown()) { close ([] {}); return true; }
    return kf::ui::Declared::keyPressed (k);
}

kf::ui::Part ThemeManagerView::shows()
{
    using namespace parts;
    const int full = theme::controlHeight, high = theme::px (28), between = theme::px (8);
    const auto dots = [] (const char* w) { return kf::String (w) + kf::String::fromUTF8 ("\xe2\x80\xa6"); };
    if (! draft)
    {
        const bool own = theme::currentPalette() >= theme::builtIn();
        Words what;
        what.text = own ? "Double-click one of your themes to change it." : "New Theme begins with the colours of the theme in use.";
        what.cut = true;
        return column ({ held (scroll).rest().named ("themes"),
                         gap (theme::px (12)),
                         row ({ button ({ dots ("New Theme"), "Make a theme of your own, from the one in use.", [this] { newTheme(); },
                                          (int) theme::ownThemes().size() < theme::mostOwn, false, full }).ownWidth().named ("new"),
                                gap (between),
                                button ({ dots ("Edit"), "Change this theme's colours or its name. Kalibre's own can't be changed.", [this] { edit(); }, own, false, full }).ownWidth().named ("edit"),
                                gap (between),
                                button ({ dots ("Delete"), "Delete this theme. Kalibre's own can't be deleted.", [this] { askToDelete(); }, own, false, full }).ownWidth().named ("delete"),
                                gap (theme::px (12)),
                                words (std::move (what)).rest() }).high (high) });
    }
    Field name;
    name.text = draft->name;
    name.justify = kf::draw::centredLeft;
    name.title = "Theme Name";
    name.tip = "What the theme's called.";
    name.most = 40;
    name.onType = [this] (kf::String t) { if (draft && t.trim().isNotEmpty()) draft->name = t.trim(); };
    name.onDone = [this] (kf::String t) { setName (t); };
    Field code;
    code.text = themefiles::hex (draft->colours[(size_t) role]);
    code.justify = kf::draw::centredLeft;
    code.title = "Colour Code";
    code.tip = "The colour as a code, #RRGGBB.";
    code.most = 7;
    code.only = "#0123456789abcdefABCDEF";
    code.onDone = [this] (kf::String t) { if (const auto c = themefiles::colour (t)) setColour (*c, true); else update(); };
    const auto& said = Making::said (role);
    Words heading;
    heading.text = said.name;
    heading.ink = Words::Ink::main;
    heading.points = theme::bodyPoints;
    heading.bold = true;
    Words tip;
    tip.text = said.tip;
    Words note;
    note.text = "Shades move a little where words would be hard to read.";
    const int wide = theme::px (210);
    return column ({ row ({ parts::heading ("Name").wide (theme::px (52)), field (std::move (name)).rest (theme::px (300)).named ("name"), space() }).high (high),
                     gap (theme::px (12)),
                     row ({ held (*roles).wide (wide).named ("roles"),
                            gap (theme::px (16)),
                            column ({ words (std::move (heading)).high (theme::px (20)),
                                      words (std::move (tip)).high (theme::px (36)),
                                      held (*picker).rest().named ("picker"),
                                      gap (theme::px (6)),
                                      row ({ small ("Code").wide (theme::px (44)), field (std::move (code)).wide (theme::px (100)).named ("code"), space() }).high (high) }).rest(),
                            gap (theme::px (16)),
                            column ({ parts::heading ("Preview").high (theme::px (20)),
                                      held (*preview).high (theme::px (190)).named ("preview"),
                                      gap (theme::px (8)),
                                      words (std::move (note)).high (theme::px (36)),
                                      space() }).wide (theme::px (290)) }).rest(),
                     gap (theme::px (12)),
                     row ({ space(),
                            button ({ "Cancel", "Leave the theme as it was.", [this] { cancel(); }, true, false, full }).ownWidth().named ("cancel"),
                            gap (between),
                            button ({ "Save", "Keep this theme.", [this] { save(); }, true, true, full }).ownWidth().named ("save") }).high (high) });
}

ThemeManagerWindow::ThemeManagerWindow (ThemeManagerView::Use u, ThemeManagerView::Say s)
    : SettingsWindow ("Theme Manager", std::make_unique<ThemeManagerView> (std::move (u), std::move (s)), 920, 640, 760, 480)
{
    manager = &dynamic_cast<ThemeManagerView&> (content());
    setOnClose ([this] { manager->close ([this] { setVisible (false); }); });
}

} // namespace kal
