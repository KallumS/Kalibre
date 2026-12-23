#include "GalaxyMap.h"

#include "Clock.h"
#include "Maths.h"
#include "Parts.h"
#include "Pen.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace kal
{

namespace
{
constexpr float wide = 176.0f;       // a cell's inside, at a zoom of 1
constexpr float apart = 16.0f;       // between cells
constexpr float mostZoom = 2.5f;
constexpr int mostStars = 4000;      // drawn at once: from far off, that's a sky already
constexpr std::uint32_t readingMs = 6;   // pictures read from the disk, at each frame

float scaled (float points) { return points * theme::scale(); }
galaxy::Cells cellsFor (const GalaxyMap::Subject& s)
{
    return { scaled (wide + apart), scaled (40.0f + apart + (s.tall ? s.pictureHigh + 4.0f : 0.0f)) };
}
// The same for a star each time, so which are drawn, and how big, doesn't change as the map moves.
std::uint32_t mixed (std::uint32_t n) { n *= 2654435761u; return n ^ (n >> 15); }
float between (float a, float b, float t) { return a + (b - a) * t; }
// How much of a pan each kind of thing trails by. The galaxies' names go with the hand, to be read.
constexpr float homeDepth = 0.5f, clusterDepth = 0.32f, leastStar = 0.04f, mostStar = 0.42f;
constexpr float mostTrail = 64.0f;   // points
constexpr double swingRate = 13.0, swingLoss = 0.55, swingMs = 60000.0;   // a turn and a bit in half a second, once past its place and back
float ramp (float v, float from, float to) { return kf::limit (0.0f, 1.0f, (v - from) / (to - from)); }
} // namespace

GalaxyMap::GalaxyMap (Subject s) : about (std::move (s)), cells (cellsFor (about)), flight (*this, 1.0f, [this]
{
    // Kept to one line: what's in the middle of the zoom stays still on the way.
    const float t = flight.now();
    Eye e;
    e.zoom = from.zoom * std::pow (to.zoom / from.zoom, t);
    const double zooming = 1.0 / from.zoom - 1.0 / to.zoom;
    const double along = std::abs (zooming) > 1.0e-6 ? (1.0 / from.zoom - 1.0 / e.zoom) / zooming : (double) t;
    e.x = from.x + (to.x - from.x) * along;
    e.y = from.y + (to.y - from.y) * along;
    seen = t >= 1.0f ? to : e;
    repaint();
}), swing (*this, 0.0f, [this] { swings(); })
{
    describe (kf::ui::Role::group, about.title);
    setWantsKeyboardFocus (true);
    setOpaque (true);
    setDrawnOnCard (true);
    refresh();
}

GalaxyMap::~GalaxyMap() { stopTimer(); }

//==============================================================================
void GalaxyMap::refresh()
{
    ++asked;
    auto now = about.things ? about.things() : std::vector<Thing>();
    if (now == things && ! stars.empty()) { repaint(); return; }
    const bool first = things.empty();
    things = std::move (now);
    arrange();
    match();
    if (first || ! moved) { flight.jump (1.0f); seen = fitted(); }
    else seen = limited (seen);
    repaint();
    if (onChange) onChange();
}

void GalaxyMap::arrange()
{
    cells = cellsFor (about);
    clusters.clear();
    homes.clear();
    byKey.clear();
    stars.assign (things.size(), {});
    std::map<kf::String, int> homeOf;
    std::map<std::pair<int, kf::String>, int> clusterOf;
    for (int i = 0; i < (int) things.size(); ++i)
    {
        const auto& t = things[(size_t) i];
        byKey.emplace (t.key, i);
        const auto [home, newHome] = homeOf.emplace (t.galaxy, (int) homes.size());
        if (newHome) homes.push_back ({ t.galaxy, 0, {} });
        ++homes[(size_t) home->second].count;
        const auto [in, newCluster] = clusterOf.emplace (std::pair (home->second, t.cluster), (int) clusters.size());
        if (newCluster) clusters.push_back ({ t.cluster, home->second, {}, {} });
        clusters[(size_t) in->second].stars.push_back (i);
        stars[(size_t) i].thing = i;
    }
    std::vector<galaxy::Cluster> given;
    for (auto& k : clusters) given.push_back ({ k.galaxy, (int) k.stars.size() });
    const auto out = galaxy::lay (given, (int) homes.size(), cells, cells.width() * 0.4f);
    for (size_t i = 0; i < clusters.size(); ++i)
    {
        clusters[i].disc = out.clusters[i];
        for (size_t n = 0; n < clusters[i].stars.size(); ++n)
        {
            const auto p = cells.at ((int) n);
            stars[(size_t) clusters[i].stars[n]].at = { p.x + clusters[i].disc.at.x, p.y + clusters[i].disc.at.y };
        }
    }
    for (size_t i = 0; i < homes.size(); ++i) homes[i].disc = out.galaxies[i];
    float l = 0, t = 0, r = 0, b = 0;
    for (auto& k : clusters)
    {
        const auto& d = k.disc;
        const bool first = &k == &clusters.front();
        l = first ? d.at.x - d.r : kf::smallest (l, d.at.x - d.r);
        t = first ? d.at.y - d.r : kf::smallest (t, d.at.y - d.r);
        r = first ? d.at.x + d.r : kf::largest (r, d.at.x + d.r);
        b = first ? d.at.y + d.r : kf::largest (b, d.at.y + d.r);
    }
    extent = { l, t, r - l, b - t };
    favourites = (int) std::count_if (things.begin(), things.end(), [] (const Thing& f) { return f.favourite; });
}

bool GalaxyMap::matching (const Thing& t) const
{
    if (sought.trim().isEmpty()) return true;
    const auto all = t.name + " " + t.under + " " + t.cluster + " " + t.galaxy;
    auto left = sought.trim();
    while (left.isNotEmpty())
    {
        const auto word = left.upToFirstOccurrenceOf (" ", false, false);
        if (word.isNotEmpty() && ! all.containsIgnoreCase (word)) return false;
        left = left.fromFirstOccurrenceOf (" ", false, false).trim();
    }
    return true;
}

void GalaxyMap::match()
{
    matches = 0;
    for (size_t i = 0; i < things.size(); ++i)
    {
        stars[i].lit = matching (things[i]);
        if (stars[i].lit) ++matches;
    }
}

void GalaxyMap::look (const kf::String& words)
{
    if (words == sought) return;
    sought = words;
    match();
    repaint();
    if (onChange) onChange();
}

void GalaxyMap::nextFound()
{
    if (matches == 0) return;
    const auto it = byKey.find (chosen);
    const int start = it != byKey.end() ? it->second : -1;
    for (int n = 1; n <= (int) things.size(); ++n)
    {
        const int i = (start + n) % (int) things.size();
        if (! stars[(size_t) i].lit) continue;
        flyTo (i);
        chooseThing (i);
        return;
    }
}

//==============================================================================
GalaxyMap::Eye GalaxyMap::fitted() const
{
    const float w = kf::largest (1.0f, bounds().w - scaled (32)), h = kf::largest (1.0f, bounds().h - scaled (56));
    // A little lower than the middle: the names go over what they name.
    const float zoom = kf::smallest (1.0f, w / kf::largest (extent.w, cells.width()), h / kf::largest (extent.h, cells.height()));
    return { extent.getCentreX(), extent.getCentreY() - scaled (12) / zoom, zoom };
}

GalaxyMap::Eye GalaxyMap::limited (Eye e) const
{
    e.zoom = kf::limit (kf::smallest (fitted().zoom * 0.8f, 1.0f), mostZoom, e.zoom);
    // Never lost among nothing: the nearest cluster's always at least at the edge of the view.
    const Cluster* nearest = nullptr;
    double least = 0;
    for (auto& k : clusters)
        if (const double d = std::hypot (e.x - k.disc.at.x, e.y - k.disc.at.y) - k.disc.r; nearest == nullptr || d < least) { nearest = &k; least = d; }
    const double most = 0.4 * kf::smallest (bounds().w, bounds().h) / e.zoom;
    if (nearest != nullptr && least > most)
    {
        const double far = least + nearest->disc.r, keep = (most + nearest->disc.r) / far;
        e.x = nearest->disc.at.x + (e.x - nearest->disc.at.x) * keep;
        e.y = nearest->disc.at.y + (e.y - nearest->disc.at.y) * keep;
    }
    return e;
}

void GalaxyMap::show (Eye e)
{
    from = to = seen = limited (e);
    flight.jump (1.0f);
    seen = to;
    moved = true;
    repaint();
}

void GalaxyMap::pan (Eye e)
{
    const auto was = seen;
    show (e);
    trail.x += (float) ((was.x - seen.x) * seen.zoom);
    trail.y += (float) ((was.y - seen.y) * seen.zoom);
    if (const float far = std::hypot (trail.x, trail.y), most = scaled (mostTrail); far > most) { trail.x *= most / far; trail.y *= most / far; }
    if (! trailing() || swing.isMoving()) return;
    swungAt = 0;
    swing.to (1.0f, { swingMs, kf::ui::Timing::Curve::even });   // at once at its end where nothing moves: at rest
}

// A weight on a spring, worked out for as long as it's been since the last frame, whatever that is.
void GalaxyMap::swings()
{
    if (! trailing()) return;
    const double t = (swing.now() - swungAt) * swingMs / 1000.0;
    swungAt = swing.now();
    const double loss = swingLoss * swingRate, turn = swingRate * std::sqrt (1.0 - swingLoss * swingLoss);
    const double left = std::exp (-loss * t), c = std::cos (turn * t), s = std::sin (turn * t);
    const auto along = [&] (float& at, float& going)
    {
        const double x = at, v = going, b = (v + loss * x) / turn;
        at = (float) (left * (x * c + b * s));
        going = (float) (left * (v * c - (loss * b + turn * x) * s));
    };
    along (trail.x, speed.x);
    along (trail.y, speed.y);
    if (std::hypot (trail.x, trail.y) < 0.3f && std::hypot (speed.x, speed.y) < 4.0f) trail = speed = {};
    repaint();
    if (! trailing() || swing.now() >= 1.0f)
    {
        const bool more = trailing();
        const auto t0 = std::exchange (trail, {}), s0 = std::exchange (speed, {});   // nothing to do as it goes back to its start
        swing.jump (0.0f);
        if (! more) return;
        trail = t0; speed = s0; swungAt = 0;
        swing.to (1.0f, { swingMs, kf::ui::Timing::Curve::even });
    }
}

kf::draw::Point GalaxyMap::behind (kf::draw::Point p, float depth) const { return { p.x - trail.x * depth, p.y - trail.y * depth }; }

// A star's own, the same each time; near enough to read, a little of it, so names stay clear of one another.
float GalaxyMap::depthOf (int i) const
{
    const float own = (float) ((mixed ((std::uint32_t) i + 7u) >> 9) & 0xff) / 255.0f;
    return between (leastStar, mostStar, own) * between (1.0f, 0.2f, nearness());
}

void GalaxyMap::flyTo (Eye e)
{
    const auto target = limited (e);
    from = to = seen;
    flight.jump (0.0f);
    to = target;
    moved = true;
    over.clear();
    flight.to (1.0f, { theme::style::arrive.ms, kf::ui::Timing::Curve::both });
}

void GalaxyMap::flyTo (int i)
{
    const auto& p = stars[(size_t) i].at;
    flyTo (Eye { p.x, p.y, kf::largest (1.0f, seen.zoom) });
}

// All of it in view, and near enough to read if that's possible.
void GalaxyMap::flyTo (const galaxy::Disc& d)
{
    const float room = kf::smallest (bounds().w, bounds().h - scaled (40));
    flyTo (Eye { d.at.x, d.at.y, kf::limit (seen.zoom * 1.5f, kf::largest (1.0f, seen.zoom * 1.5f), room / kf::largest (1.0f, d.r * 2.0f)) });
}

void GalaxyMap::settle()
{
    if (flight.target() >= 1.0f && flight.isMoving()) { flight.jump (1.0f); seen = to; }
}

void GalaxyMap::fit() { flyTo (fitted()); moved = false; }
void GalaxyMap::zoomBy (float factor) { flyTo (Eye { seen.x, seen.y, (flight.isMoving() ? to.zoom : seen.zoom) * factor }); }

void GalaxyMap::zoomAt (kf::draw::Point p, float factor)
{
    settle();
    auto e = seen;
    const double x = e.x + (p.x - bounds().w * 0.5f) / e.zoom, y = e.y + (p.y - bounds().h * 0.5f) / e.zoom;
    e.zoom = limited ({ e.x, e.y, e.zoom * factor }).zoom;
    e.x = x - (p.x - bounds().w * 0.5f) / e.zoom;
    e.y = y - (p.y - bounds().h * 0.5f) / e.zoom;
    show (e);
}

float GalaxyMap::nearness() const { return ramp (cells.width() * seen.zoom, scaled (76), scaled (116)); }

kf::draw::Point GalaxyMap::onView (galaxy::Point p) const
{
    return { (float) ((p.x - seen.x) * seen.zoom + bounds().w * 0.5f), (float) ((p.y - seen.y) * seen.zoom + bounds().h * 0.5f) };
}

kf::draw::Rect GalaxyMap::cell (int i) const
{
    const auto p = onView (stars[(size_t) i].at);
    const float w = (cells.width() - scaled (apart)) * seen.zoom, h = (cells.height() - scaled (apart)) * seen.zoom;
    return { p.x - w * 0.5f, p.y - h * 0.5f, w, h };
}

kf::draw::Rect GalaxyMap::cellNow (int i) const
{
    const auto r = cell (i);
    const auto p = behind ({ r.x, r.y }, depthOf (i));
    return { p.x, p.y, r.w, r.h };
}

kf::draw::Point GalaxyMap::starPoint (int i) const
{
    const auto dice = mixed ((std::uint32_t) i + 1u);
    const float out = 0.8f * (1.0f - nearness());
    const auto& at = stars[(size_t) i].at;
    return behind (onView ({ at.x + ((float) (dice & 0xff) / 255.0f - 0.5f) * cells.width() * out, at.y + ((float) ((dice >> 8) & 0xff) / 255.0f - 0.5f) * cells.height() * out }), depthOf (i));
}

std::optional<kf::draw::Rect> GalaxyMap::cellOf (const std::string& key) const
{
    const auto it = byKey.find (key);
    if (it == byKey.end()) return std::nullopt;
    return cell (it->second);
}

std::optional<kf::draw::Point> GalaxyMap::starOf (const std::string& key) const
{
    const auto it = byKey.find (key);
    if (it == byKey.end()) return std::nullopt;
    return starPoint (it->second);
}

int GalaxyMap::clusterAt (kf::draw::Point p) const
{
    for (int i = 0; i < (int) clusters.size(); ++i)
    {
        const auto at = onView (clusters[(size_t) i].disc.at);
        if (std::hypot (p.x - at.x, p.y - at.y) <= clusters[(size_t) i].disc.r * seen.zoom) return i;
    }
    return -1;
}

int GalaxyMap::at (kf::draw::Point p) const
{
    const bool cellsShown = nearness() > 0.5f;
    // A star: the nearest, a few points away at most.
    int best = -1;
    float least = scaled (9);
    // Trailing, it may be drawn a little outside its cluster.
    const float spare = std::hypot (trail.x, trail.y) * mostStar;
    for (auto& k : clusters)
    {
        const auto middle = onView (k.disc.at);
        if (std::hypot (p.x - middle.x, p.y - middle.y) > k.disc.r * seen.zoom + spare) continue;
        for (int i : k.stars)
        {
            if (cellsShown)
            {
                if (cellNow (i).expanded (scaled (4)).contains (p)) return i;
                continue;
            }
            const auto s = starPoint (i);
            if (const float d = std::hypot (p.x - s.x, p.y - s.y); d < least) { least = d; best = i; }
        }
    }
    return best;
}

//==============================================================================
void GalaxyMap::chooseThing (int i)
{
    chosen = things[(size_t) i].key;
    if (auto* p = peer()) p->valueSaid();
    repaint();
    const auto key = chosen;   // what's called may ask for everything again
    if (about.choose) about.choose (key);
    if (about.playing) startTimerHz (30);
}

bool GalaxyMap::openChosen()
{
    if (byKey.count (chosen) == 0 || ! about.open) return false;
    const auto key = chosen;
    about.open (key);
    return true;
}

std::optional<kf::String> GalaxyMap::spokenValue() const
{
    const auto it = byKey.find (chosen);
    if (it == byKey.end()) return kf::String ((int) things.size()) + " " + (things.size() == 1 ? about.one : about.many);
    const auto& t = things[(size_t) it->second];
    return t.name + (t.under.isEmpty() ? kf::String() : ", " + t.under) + ", in " + t.cluster + (t.favourite ? ", favourite" : "");
}

void GalaxyMap::mouseDown (const kf::ui::Mouse& m)
{
    settle();
    if (m.clicks <= 1) pressed.clear();
    const int under = at (m.position);
    downOn = under >= 0 ? things[(size_t) under].key : std::string();
    if (m.isPopupMenu())
    {
        const int i = at (m.position);
        if (i < 0) return;
        chosen = things[(size_t) i].key;
        repaint();
        const auto key = chosen;
        if (about.menu) about.menu (key);
        return;
    }
    grabbed = seen;
}

void GalaxyMap::mouseDrag (const kf::ui::Mouse& m)
{
    if (! grabbed || ! m.movedSinceDown) return;
    setMouseCursor (kf::ui::Cursor::Kind::draggingHand);
    const auto by = m.offsetFromDown();
    pan ({ grabbed->x - by.x / grabbed->zoom, grabbed->y - by.y / grabbed->zoom, grabbed->zoom });
}

void GalaxyMap::mouseUp (const kf::ui::Mouse& m)
{
    setMouseCursor (kf::ui::Cursor::Kind::normal);
    if (! std::exchange (grabbed, std::nullopt) || m.movedSinceDown || m.clicks > 1) return;
    // What was under the press: a star still swinging to rest may have gone on since.
    const auto it = byKey.find (downOn);
    const int i = it != byKey.end() ? it->second : -1;
    int k = clusterAt (m.position);
    for (int n = 0; k < 0 && i >= 0 && n < (int) clusters.size(); ++n)   // drawn just outside its own
        if (const auto& in = clusters[(size_t) n].stars; std::find (in.begin(), in.end(), i) != in.end()) k = n;
    if (nearness() > 0.5f)
    {
        if (i < 0) return;
        pressed = things[(size_t) i].key;
        chooseThing (i);
        return;
    }
    // From far off, a click goes there: to the star, or to a cluster too small to point into.
    if (k < 0) return;
    if (i >= 0 && clusters[(size_t) k].disc.r * seen.zoom > scaled (48)) { flyTo (i); chooseThing (i); }
    else flyTo (clusters[(size_t) k].disc);
}

void GalaxyMap::mouseDoubleClick (const kf::ui::Mouse& m)
{
    // Only what the first click chose: one that flew somewhere opens nothing.
    if (m.isPopupMenu() || pressed.empty() || downOn != pressed) return;
    openChosen();
}

void GalaxyMap::mouseMove (const kf::ui::Mouse& m)
{
    const int i = at (m.position);
    const auto now = i >= 0 ? things[(size_t) i].key : std::string();
    if (now == over) return;
    over = now;
    repaint();
}

void GalaxyMap::mouseExit (const kf::ui::Mouse&)
{
    if (over.empty()) return;
    over.clear();
    repaint();
}

void GalaxyMap::mouseWheel (const kf::ui::Mouse& m, const kf::ui::Wheel& w)
{
    if (m.mods.isCommandDown() || m.mods.isCtrlDown() || ! w.smooth)
    {
        const float d = w.deltaY;
        if (d != 0.0f) zoomAt (m.position, w.smooth ? std::pow (2.0f, d * 3.0f) : d > 0 ? 1.25f : 0.8f);
        return;
    }
    settle();
    // As far as the fingers went (a delta is that over 512 points or so).
    pan ({ seen.x - w.deltaX * 512.0f / seen.zoom, seen.y - w.deltaY * 512.0f / seen.zoom, seen.zoom });
}

void GalaxyMap::mouseMagnify (const kf::ui::Mouse& m, float scale) { zoomAt (m.position, scale); }

// The arrows: the nearest that way, straight ahead counting for more than to the side.
void GalaxyMap::step (int dx, int dy)
{
    if (things.empty()) return;
    settle();
    const auto it = byKey.find (chosen);
    galaxy::Point start { (float) seen.x, (float) seen.y };
    if (it != byKey.end()) start = stars[(size_t) it->second].at;
    int best = -1;
    float least = 0;
    for (int i = 0; i < (int) stars.size(); ++i)
    {
        if (! stars[(size_t) i].lit || (it != byKey.end() && i == it->second)) continue;
        const float x = stars[(size_t) i].at.x - start.x, y = stars[(size_t) i].at.y - start.y;
        const float ahead = x * (float) dx + y * (float) dy, aside = std::abs (dx != 0 ? y : x);
        if (it != byKey.end() && ahead <= 1.0f) continue;
        const float d = it != byKey.end() ? ahead + aside * 2.5f : std::hypot (x, y);
        if (best < 0 || d < least) { best = i; least = d; }
    }
    if (best < 0) return;
    // Brought into view, no nearer than it has to be to be read.
    const auto r = cell (best);
    if (nearness() < 1.0f || ! localBounds().reduced (scaled (24)).contains (r)) flyTo (best);
    chooseThing (best);
}

bool GalaxyMap::keyPressed (const kf::ui::Key& k)
{
    using K = kf::ui::Key;
    if (k.modifiers().isCommandDown() || k.modifiers().isCtrlDown() || k.modifiers().isAltDown()) return false;
    if (k.code() == K::left) step (-1, 0);
    else if (k.code() == K::right) step (1, 0);
    else if (k.code() == K::up) step (0, -1);
    else if (k.code() == K::down) step (0, 1);
    else if (k.code() == K::enter) return openChosen();
    else if (k.character() == '+' || k.character() == '=' || k.code() == K::numberPadAdd) zoomBy (1.5f);
    else if (k.character() == '-' || k.code() == K::numberPadSubtract) zoomBy (1.0f / 1.5f);
    else if (k.character() == '0' || k.code() == K::numberPad0) fit();
    else return false;
    return true;
}

//==============================================================================
void GalaxyMap::resized()
{
    if (! placed || ! moved) { flight.jump (1.0f); seen = fitted(); placed = bounds().w > 0; }
    else seen = limited (seen);
    repaint();
}

void GalaxyMap::visibilityChanged()
{
    if (isShowing()) return;
    stopTimer();
    if (about.shut) about.shut();
}

void GalaxyMap::timerCallback()
{
    if (! isShowing()) { stopTimer(); return; }
    const bool playing = about.playing && ! chosen.empty() && about.playing (chosen) >= 0.0f;
    if (! playing && ! waiting) stopTimer();
    repaint();
}

kf::draw::Colour GalaxyMap::colourOf (int home) const
{
    return theme::galaxyColour (home);   // the theme's own, so a map changes with it
}

// A soft round light, brightest in its middle.
const kf::draw::PictureRef& GalaxyMap::glow (kf::draw::Colour c)
{
    auto& made = glows[c.getARGB()];
    if (made != nullptr) return made;
    constexpr int size = 96;
    auto p = kf::draw::Picture::make (size, size);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
        {
            const float dx = ((float) x + 0.5f) / (size * 0.5f) - 1.0f, dy = ((float) y + 0.5f) / (size * 0.5f) - 1.0f;
            const float in = kf::largest (0.0f, 1.0f - dx * dx - dy * dy);
            p->pixels[(size_t) (y * size + x)] = kf::draw::premultiplied ((std::uint8_t) kf::roundToInt (255.0f * in * in), c.getRed(), c.getGreen(), c.getBlue());
        }
    made = p;
    return made;
}

void GalaxyMap::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.fillAll (theme::roll);
    const auto view = localBounds();
    if (things.empty())
    {
        g.setColour (theme::textSecondary);
        g.setFont (theme::font());
        g.drawFittedText (about.none, view.reduced (scaled (24)).toNearestInt(), kf::draw::centred, 4);
        return;
    }
    const auto shown = [&] (const galaxy::Disc& d, float more, float depth)
    {
        const auto p = behind (onView (d.at), depth);
        const float r = d.r * seen.zoom * more;
        return kf::draw::Rect (p.x - r, p.y - r, r * 2, r * 2);
    };
    // Each galaxy's own light, and a little more for each cluster in it; fainter close to.
    const float near = nearness();
    for (int i = 0; i < (int) homes.size(); ++i)
        if (const auto r = shown (homes[(size_t) i].disc, 1.35f, homeDepth); r.overlaps (view))
            g.drawPicture (glow (colourOf (i)), r, between (0.34f, 0.16f, near));
    std::vector<int> visible;
    int inView = 0;
    for (int i = 0; i < (int) clusters.size(); ++i)
    {
        const auto& k = clusters[(size_t) i];
        const auto r = shown (k.disc, 1.15f, clusterDepth);
        if (! r.overlaps (view.expanded (std::hypot (trail.x, trail.y) * mostStar))) continue;
        visible.push_back (i);
        inView += (int) k.stars.size();
        if (r.w > scaled (12)) g.drawPicture (glow (colourOf (k.galaxy)), r, between (0.3f, 0.14f, near));
    }
    int every = 1;
    while (inView / every > mostStars) every *= 2;
    // The favourites and what's found, all of them while there aren't too many.
    int everyMarked = 1;
    while ((favourites + (sought.isNotEmpty() ? matches : 0)) / everyMarked > mostStars / 2) everyMarked *= 2;
    everyMarked = kf::smallest (every, everyMarked);
    waiting = false;
    const auto until = kf::time::msCounter() + readingMs;
    for (int i : visible)
    {
        if (near < 1.0f) paintStars (g, clusters[(size_t) i], 1.0f - near, every, everyMarked);
        if (near > 0.0f) paintNames (g, clusters[(size_t) i], near, until);
    }
    paintLabels (g);
    if (waiting && ! isTimerRunning()) startTimerHz (30);
}

void GalaxyMap::paintStars (Pen& g, const Cluster& k, float opacity, int every, int everyMarked)
{
    const auto view = localBounds().expanded (8.0f);
    const auto colour = theme::clearOf (colourOf (k.galaxy), theme::roll);
    const float size = kf::limit (1.0f, scaled (4.5f), cells.width() * seen.zoom * 0.06f);
    for (int i : k.stars)
    {
        const auto& s = stars[(size_t) i];
        const auto& t = things[(size_t) i];
        const auto p = starPoint (i);
        if (! view.contains (p)) continue;
        const auto dice = mixed ((std::uint32_t) i);
        const bool marked = t.key == chosen || t.key == over;
        const bool found = s.lit && sought.isNotEmpty();
        if (! marked && dice % (std::uint32_t) (t.favourite || found ? everyMarked : every) != 0) continue;
        const float r = size * (0.7f + 0.6f * (float) (dice >> 24) / 255.0f) * (t.favourite || found ? 1.5f : 1.0f);
        g.setColour (marked ? theme::accent : colour.withAlpha (opacity * (s.lit ? 1.0f : 0.22f)));
        if (r < 1.2f) g.fillRect (p.x - r, p.y - r, r * 2, r * 2);
        else g.fillEllipse (p.x - r, p.y - r, r * 2, r * 2);
        if (marked) { g.setColour (theme::accent); g.drawEllipse (p.x - r - 4, p.y - r - 4, r * 2 + 8, r * 2 + 8, 1.5f); }
    }
}

void GalaxyMap::paintNames (Pen& g, const Cluster& k, float opacity, std::uint32_t until)
{
    const auto view = localBounds();
    const float points = kf::limit (10.0f, 17.0f, theme::bodyPoints * seen.zoom);
    const auto nameFont = theme::font (points), underFont = theme::font (kf::largest (9.0f, points - 2.0f));
    const auto colour = colourOf (k.galaxy);
    for (int i : k.stars)
    {
        const auto r = cellNow (i);
        if (! r.overlaps (view)) continue;
        const auto& s = stars[(size_t) i];
        const auto& t = things[(size_t) i];
        const float ink = opacity * (s.lit ? 1.0f : 0.25f);
        const float corner = theme::style::cornerPanel;
        if (t.key == over || t.key == chosen)
        {
            const auto wash = r.expanded (scaled (5));
            g.setColour (theme::raised.withAlpha (opacity));
            g.fillRoundedRectangle (wash, corner);
            if (t.key == chosen) { g.setColour (theme::accent.withAlpha (opacity)); g.drawRoundedRectangle (wash.reduced (1.0f), corner, 2.0f); }
        }
        auto left = r;
        const float line = scaled (points) * 1.35f;
        // The words at the foot; what's over them has the rest.
        if (about.tall)
        {
            const float high = kf::largest (0.0f, left.h - line * (seen.zoom >= 0.85f && t.under.isNotEmpty() ? 1.9f : 1.0f) - 2.0f);
            const auto place = left.removeFromTop (high);
            left.removeFromTop (2.0f);
            const bool now = kf::time::msCounter() < until;
            const auto drawn = about.picture ? about.picture (g, t.key, place, ink, now) : Drawn::nothing;
            waiting = waiting || drawn == Drawn::later || drawn == Drawn::rough;
            if (drawn == Drawn::nothing || drawn == Drawn::later)
            {
                // None (or not yet): its first letter, in its galaxy's colour.
                g.setColour (theme::underWords (colour, 0.4f).withAlpha (ink * 0.7f));
                g.fillRoundedRectangle (place, theme::style::cornerSmall);
                if (drawn == Drawn::nothing)
                {
                    g.setColour (theme::text.withAlpha (ink));
                    g.setFont (theme::font (kf::limit (10.0f, 40.0f, place.h * 0.45f / theme::scale())));
                    g.drawText (t.name.substring (0, 1).toUpperCase(), place, kf::draw::centred, false);
                }
            }
            if (about.playing && t.key == chosen)
                if (const float p = about.playing (t.key); p >= 0.0f)
                {
                    g.setColour (theme::playhead);
                    g.fillRect (place.x + p * place.w, place.y, 1.5f, place.h);
                }
        }
        const float star = t.favourite ? line : 0.0f;
        const bool two = t.under.isNotEmpty() && left.h >= line * 1.75f;
        auto first = left.removeFromTop (two ? line : left.h);
        g.setFont (nameFont);
        // In the middle, with its star before it.
        const float words = kf::smallest (first.w - star, g.canvas.textWidth (t.name, nameFont) + 2.0f);
        first = { first.x + (first.w - star - words) * 0.5f, first.y, star + words, first.h };
        if (t.favourite) theme::drawFavouriteStar (g, first.removeFromLeft (star), 1.0f);
        g.setColour (theme::text.withAlpha (ink));
        g.drawText (t.name, first, kf::draw::centred, true);
        if (! two) continue;
        g.setFont (underFont);
        g.setColour (theme::textSecondary.withAlpha (ink));
        g.drawText (t.under, left, kf::draw::centredTop, true);
    }
}

// The galaxies' names, then the biggest clusters', each where there's room for it; and from
// far off, the name of the star that's pointed at.
void GalaxyMap::paintLabels (Pen& g)
{
    const auto view = localBounds().reduced (4.0f);
    std::vector<kf::draw::Rect> taken;
    const auto label = [&] (const kf::String& words, const galaxy::Disc& d, kf::draw::Font f, kf::draw::Colour colour, float least)
    {
        const auto p = onView (d.at);
        const float r = d.r * seen.zoom;
        if (words.isEmpty() || r < least || ! kf::draw::Rect (p.x - r, p.y - r, r * 2, r * 2).overlaps (view)) return;
        const float w = g.canvas.textWidth (words, f) + 14.0f, h = f.height * 1.4f;
        if (w > view.w) return;
        // Over its circle; when that's off the top, along the top while any of it's in view.
        kf::draw::Rect box (kf::limit (view.x, view.right() - w, p.x - w * 0.5f), kf::largest (view.y, p.y - r - h - 2.0f), w, h);
        while (box.y < p.y + r && std::any_of (taken.begin(), taken.end(), [&] (auto& t) { return t.overlaps (box); }))
        {
            if (box.y > view.y + h * 3) return;   // no room for it here
            box.y += h + 2.0f;
        }
        if (box.bottom() > p.y + r + h || box.bottom() > view.bottom()) return;
        taken.push_back (box);
        g.setColour (theme::roll.withAlpha (0.82f));
        g.fillRoundedRectangle (box, h * 0.3f);
        g.setFont (f);
        g.setColour (colour);
        g.drawText (words, box, kf::draw::centred, false);
    };
    const auto big = theme::font (15.0f, true), small = theme::font (theme::smallPoints + 1.0f);
    std::vector<int> order ((size_t) homes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i;
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return homes[(size_t) a].count > homes[(size_t) b].count; });
    for (int i : order)
        label (homes[(size_t) i].name + "  " + kf::String (homes[(size_t) i].count), homes[(size_t) i].disc, big, theme::text, 0.0f);
    order.resize (clusters.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = (int) i;
    std::stable_sort (order.begin(), order.end(), [&] (int a, int b) { return clusters[(size_t) a].stars.size() > clusters[(size_t) b].stars.size(); });
    for (int i : order)
        if (const auto& k = clusters[(size_t) i]; k.name != homes[(size_t) k.galaxy].name)
            label (k.name, k.disc, small, theme::textSecondary, scaled (20));
    if (nearness() > 0.5f) return;
    const auto it = byKey.find (over);
    if (it == byKey.end()) return;
    const auto& t = things[(size_t) it->second];
    const auto words = t.name + (t.cluster.isEmpty() ? kf::String() : kf::String::fromUTF8 ("  \xc2\xb7  ") + t.cluster);
    const auto p = starPoint (it->second);
    const float w = kf::smallest (view.w, g.canvas.textWidth (words, small) + 16.0f), h = small.height * 1.7f;
    const kf::draw::Rect box (kf::limit (view.x, view.right() - w, p.x - w * 0.5f), p.y - h - 10.0f < view.y ? p.y + 12.0f : p.y - h - 10.0f, w, h);
    g.setColour (theme::raised);
    g.fillRoundedRectangle (box, theme::style::cornerSmall);
    g.setColour (theme::text);
    g.setFont (small);
    g.drawText (words, box, kf::draw::centred, true);
}

//==============================================================================
GalaxyMapPanel::GalaxyMapPanel (GalaxyMap::Subject s, const kf::String& words) : shown (std::move (s)), sought (words)
{
    describe (kf::ui::Role::group, shown.subject().title);
    shown.look (words);
    shown.onChange = [this] { update(); };
    update();
}

void GalaxyMapPanel::look (const kf::String& words)
{
    sought = words;
    shown.look (words);
    update();
}

void GalaxyMapPanel::paint (kf::draw::Canvas& canvas) { Pen (canvas).fillAll (theme::ground); }
kf::draw::IntRect GalaxyMapPanel::room() const { return kf::draw::IntRect (0, 0, getWidth(), getHeight()).reduced (theme::px (8)); }

kf::ui::Part GalaxyMapPanel::shows()
{
    using namespace parts;
    Field search;
    search.text = sought;
    search.title = search.hint = "Search";
    search.tip = "What's found stands out on the map. Return goes to each in turn.";
    search.onType = [this] (const kf::String& t) { look (t); };
    search.onReturn = [this] (const kf::String&) { shown.nextFound(); };
    const auto& s = shown.subject();
    const int all = shown.size();
    const auto count = sought.trim().isEmpty() ? kf::String (all) + " " + (all == 1 ? s.one : s.many)
                                               : kf::String (shown.found()) + " of " + kf::String (all) + " " + s.many;
    Words help;
    help.text = "Drag or scroll to move, pinch to zoom. Double-click a " + s.one + " " + s.doubleClick + ".";
    help.cut = true;
    return column ({ row ({ field (std::move (search)).named ("search").wide (kf::smallest (theme::px (320), room().getWidth() / 2)), gap (theme::style::gap),
                            small (count).named ("count").rest(), gap (theme::style::gap),
                            button ({ kf::String::fromUTF8 ("\xe2\x88\x92"), "Zoom out.", [this] { shown.zoomBy (1.0f / 1.5f); } }).named ("out").wide (theme::px (30)), gap (4),
                            button ({ "+", "Zoom in.", [this] { shown.zoomBy (1.5f); } }).named ("in").wide (theme::px (30)), gap (4),
                            button ({ "Fit", "All of the map in view.", [this] { shown.fit(); } }).named ("fit").ownWidth() }).high (theme::px (26)),
                     gap (theme::style::gap), held (shown).rest(), gap (theme::style::tight),
                     words (std::move (help)).high (theme::px (18)) });
}

GalaxyMapWindow::GalaxyMapWindow (GalaxyMap::Subject s, const kf::String& words)
    : SettingsWindow (s.title, std::make_unique<GalaxyMapPanel> (s, words), 1100, 740, 480, 360)
{
    held = static_cast<GalaxyMapPanel*> (&content());
}

} // namespace kal
