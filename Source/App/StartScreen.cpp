#include "StartScreen.h"
#include "Files.h"
#include "Json.h"
#include "Messages.h"
#include "OwnTypes.h"
#include "Parts.h"
#include "Pen.h"
#include "Programs.h"
#include "Uikf.h"

#include <algorithm>
#include <array>
#include <thread>

namespace kal
{

namespace recent
{
std::vector<kf::String> with (std::vector<kf::String> paths, const kf::String& worked)
{
    std::erase (paths, worked);
    paths.insert (paths.begin(), worked);
    if (paths.size() > most) paths.resize (most);
    return paths;
}

kf::String written (const std::vector<kf::String>& paths)
{
    auto list = kf::json::Value::array();
    for (auto& p : paths) list.push_back (p.toStdString());
    return kf::json::toString (list, true);
}

std::vector<kf::String> read (const kf::String& text)
{
    std::vector<kf::String> out;
    if (const auto list = kf::json::parse (text); list.is_array())
        for (auto& p : list)
            if (p.is_string() && out.size() < most) out.push_back (kf::json::toText (p));
    return out;
}
} // namespace recent

namespace updates
{
namespace
{
std::optional<std::array<int, 3>> numbersOf (const kf::String& version)
{
    std::array<int, 3> n {};
    size_t part = 0;
    int digits = 0;
    for (const char ch : version.toStdString())
    {
        if (ch == '.') { if (digits == 0 || ++part == n.size()) return {}; digits = 0; continue; }
        if (ch < '0' || ch > '9' || ++digits > 6) return {};
        n[part] = n[part] * 10 + (ch - '0');
    }
    if (part != n.size() - 1 || digits == 0) return {};
    return n;
}
} // namespace

bool isVersion (const kf::String& v) { return numbersOf (v).has_value(); }

bool newer (const kf::String& a, const kf::String& b)
{
    const auto x = numbersOf (a), y = numbersOf (b);
    return x && y && *x > *y;
}

std::optional<Release> read (const kf::String& answer)
{
    const auto v = kf::json::parse (answer);
    if (! v.is_object() || kf::json::toBool (kf::json::property (v, "draft")) || kf::json::toBool (kf::json::property (v, "prerelease"))) return {};
    const auto tag = kf::json::toText (kf::json::property (v, "tag_name")), page = kf::json::toText (kf::json::property (v, "html_url"));
    if (! tag.startsWith ("v") || ! isVersion (tag.substring (1)) || ! page.startsWith ("https://github.com/KallumS/Kalibre/")) return {};
    return Release { tag.substring (1), page };
}

void ask (std::function<void (Release)> told)
{
    // The system's own curl: on every Mac and Windows 10 or later, and most Linuxes. Without it, nothing's said.
    std::thread ([told = std::move (told)]
    {
        kf::ChildProcess curl;
        if (! curl.start (std::vector<kf::String> { "curl", "-sfL", "--max-time", "8", "-A", "Kalibre", "https://api.github.com/repos/KallumS/Kalibre/releases/latest" },
                          kf::ChildProcess::wantStdOut)) return;
        const auto answer = curl.readAllProcessOutput();
        if (const auto r = read (answer)) kf::messages::post ([told, r = *r] { told (r); });
    }).detach();
}
} // namespace updates

//==============================================================================
StartScreen::Files::Files (StartScreen&, const char* title, std::vector<kf::File> f, bool folder) : files (std::move (f)), withFolder (folder)
{
    list.setModel (this);
    list.setCorner (theme::style::cornerPanel);
    list.setTitle (title);
}

StartScreen::Files::~Files() { list.setModel (nullptr); }

void StartScreen::Files::take (int row)
{
    if (row < 0 || row >= (int) files.size() || ! chosen) return;
    // After the click: what's chosen may take this screen away.
    kf::messages::post ([call = chosen, f = files[(size_t) row]] { call (f); });
}

kf::String StartScreen::Files::getTooltipForRow (int row) { return row < 0 || row >= (int) files.size() ? kf::String() : files[(size_t) row].getFullPathName(); }
kf::String StartScreen::Files::getNameForRow (int row) { return row < 0 || row >= (int) files.size() ? kf::String() : files[(size_t) row].getFileNameWithoutExtension(); }
std::uint64_t StartScreen::Files::rowKey (int row) { return theme::keyFor (files[(size_t) row].getFullPathName().toStdString()); }

void StartScreen::Files::paintListBoxItem (int row, Pen& g, int w, int h, bool)
{
    if (row < 0 || row >= (int) files.size()) return;
    theme::drawRowWash (g, w, h, list.overness (row), list.chosenness (row));
    const auto& f = files[(size_t) row];
    const int in = theme::px (10), side = withFolder ? w * 2 / 5 : 0;
    g.setColour (theme::text);
    g.setFont (theme::font());
    g.drawText (f.getFileNameWithoutExtension(), in, 0, w - 2 * in - side, h, kf::draw::centredLeft);
    if (! withFolder) return;
    // The folder it's in; a project in a folder of its own name says the one above.
    auto folder = f.getParentDirectory();
    if (folder.getFileName() == f.getFileNameWithoutExtension()) folder = folder.getParentDirectory();
    g.setColour (theme::textSecondary);
    g.setFont (theme::font (theme::smallPoints));
    g.drawText (folder.getFileName(), w - in - side + in, 0, side - in, h, kf::draw::centredRight);
}

//==============================================================================
StartScreen::StartScreen (Does d, std::vector<kf::File> p, std::vector<kf::File> t, bool shownAtStart, kf::String thisVersion, const updates::Ask& askFor)
    : does (std::move (d)), projects (*this, "Recent Projects", std::move (p), true), templates (*this, "Templates", std::move (t), false),
      atStart (shownAtStart), version (std::move (thisVersion))
{
    describe (kf::ui::Role::none, "Start Screen");
    setWantsKeyboardFocus (true);
    projects.chosen = does.open;
    templates.chosen = does.fromTemplate;
    update();
    if (askFor)
        askFor ([this, still = std::weak_ptr<bool> (alive)] (updates::Release r)
        {
            // Made on this computer (Build 0): there's nothing to compare with.
            if (still.expired() || ! updates::newer (r.version, version)) return;
            newer = std::move (r);
            update();
        });
}

StartScreen::~StartScreen() = default;

kf::draw::IntRect StartScreen::card() const
{
    const int w = kf::smallest (theme::px (720), getWidth() - theme::px (32)), h = kf::smallest (theme::px (500), getHeight() - theme::px (32));
    return { (getWidth() - w) / 2, (getHeight() - h) / 2, w, h };
}

kf::draw::IntRect StartScreen::room() const { return card().reduced (theme::px (24)); }

void StartScreen::paint (kf::draw::Canvas& canvas)
{
    Pen g (canvas);
    g.setColour (theme::ground.withAlpha (0.72f));
    g.fillRect (0, 0, getWidth(), getHeight());
    const auto r = card().toFloat();
    g.setColour (theme::raised);
    g.fillRoundedRectangle (r, theme::style::cornerPanel);
    g.setColour (theme::rule);
    g.drawRoundedRectangle (r, theme::style::cornerPanel, 1.0f);
}

void StartScreen::themeChanged()
{
    Declared::themeChanged();
    repaint();
}

bool StartScreen::keyPressed (const kf::ui::Key& k)
{
    if (k.code() == kf::ui::Key::escape && does.close) { kf::messages::post (does.close); return true; }
    return false;
}

kf::ui::Part StartScreen::shows()
{
    using namespace parts;
    const int full = theme::controlHeight, gapNow = theme::px (theme::style::gap), rowHigh = theme::px (30);
    projects.list.setRowHeight (rowHigh);
    templates.list.setRowHeight (rowHigh);

    Words name;
    name.text = "Kalibre";
    name.ink = Words::Ink::main;
    name.points = theme::bodyPoints * 1.6f;
    name.bold = true;
    Words which;
    which.text = newer ? "Kalibre " + newer->version + " is available."
                       : "Version " + version;
    which.justify = kf::draw::centredRight;
    which.cut = true;

    // A list with its heading, or what stands in its place while it's empty.
    const auto listed = [&] (Files& f, const char* title, const char* none)
    {
        return column ({ heading (title).high (theme::px (24)),
                         gap (theme::px (4)),
                         when (! f.files.empty(), held (f.list).rest()),
                         when (f.files.empty(), small (none).high (rowHigh)),
                         when (f.files.empty(), space()) });
    };
    const auto after = [] (std::function<void()> then) { return [then = std::move (then)] { if (then) kf::messages::post (then); }; };

    return column ({ row ({ words (std::move (name)).rest(),
                            words (std::move (which)).rest(),
                            when (newer.has_value(), gap (gapNow)),
                            when (newer.has_value(), button ({ kf::String::fromUTF8 ("View Release\xe2\x80\xa6"), "Opens the release's page in the browser.",
                                                               [this] { if (does.openPage && newer) does.openPage (newer->page); }, true, false, full }).ownWidth().named ("release")) })
                         .high (theme::px (36)),
                     gap (theme::px (12)),
                     row ({ button ({ kf::String::fromUTF8 ("New Project\xe2\x80\xa6"), "Start an empty project in a chosen folder.",
                                      after (does.create), true, false, full }).ownWidth().named ("new"),
                            gap (gapNow),
                            button ({ kf::String::fromUTF8 ("Open\xe2\x80\xa6"), "Opens a project from any folder.",
                                      after (does.choose), true, false, full }).ownWidth().named ("open"),
                            space() }).high (theme::px (28)),
                     gap (theme::px (18)),
                     row ({ listed (projects, "Recent Projects", "No recent projects").rest(),
                            gap (theme::px (20)),
                            listed (templates, "Templates", "No templates. Save one with File > Save as Template.").wide (theme::px (240)) }).rest(),
                     gap (theme::px (14)),
                     row ({ tick ({ "Show at Start", "Shows this screen each time Kalibre opens. File > Start Screen shows it at any time.", atStart, true,
                                    [this] (bool on) { atStart = on; if (does.showAtStart) does.showAtStart (on); } }).ownWidth(),
                            space(),
                            button ({ "Close", "Open an empty, unsaved project.", after (does.close), true, false, full }).ownWidth().named ("close") }).high (theme::px (28)) });
}

} // namespace kal
