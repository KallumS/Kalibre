#include "Parts.h"
#include "Base64.h"
#include "Maths.h"
#include "LibraryView.h"
#include "Uikf.h"
#include "OwnTypes.h"
#include "Folders.h"
#include "TransientQuestion.h"

#include "BuiltinInstruments.h"
#include "Edit.h"
#include "Engine.h"
#include "Pen.h"

#include <algorithm>

namespace kal
{

namespace
{
kf::String u8 (const char* s) { return kf::String::fromUTF8 (s); }   // for JUCE's buttons and menus

// "0:02.3", "1:04"
kf::String duration (double seconds)
{
    if (seconds < 60) return "0:" + kf::String (seconds, 1).paddedLeft ('0', 4);
    const int s = (int) std::lround (seconds);
    return kf::String (s / 60) + ":" + kf::String (s % 60).paddedLeft ('0', 2);
}

// The waveform, or the notes, of an item, in `r`: onto JUCE's Graphics (the list's
// rows) or a Pen (the strip, Kalibre's own view).
template <typename G>
void drawSound (G& g, const library::Item& it, kf::draw::Rect r, kf::draw::Colour colour)
{
    g.setColour (colour);
    if (it.kind == library::Kind::Audio)
    {
        if (it.peaks.empty()) return;
        const float mid = r.getCentreY();
        const float w = r.getWidth() / (float) it.peaks.size();
        for (size_t i = 0; i < it.peaks.size(); ++i)
        {
            const float h = kf::largest (1.0f, (float) it.peaks[i] / 255.0f * r.getHeight() * 0.5f);
            g.fillRect (r.getX() + (float) i * w, mid - h, kf::largest (1.0f, w), h * 2);
        }
        return;
    }
    if (it.notes.empty() || it.beats <= 0) return;
    int lo = 127, hi = 0;
    for (auto& n : it.notes) { lo = kf::smallest (lo, n.pitch); hi = kf::largest (hi, n.pitch); }
    const float rowsSpan = (float) kf::largest (12, hi - lo + 1);
    const float h = kf::largest (1.5f, r.getHeight() / rowsSpan);
    const double beats = std::ceil (it.beats / 4.0) * 4.0;   // whole bars
    for (auto& n : it.notes)
    {
        const float x = r.getX() + (float) (n.start / beats) * r.getWidth();
        const float wd = kf::largest (1.5f, (float) (n.length / beats) * r.getWidth() - 0.5f);
        const float y = r.getBottom() - ((float) (n.pitch - lo) + 1.0f) / rowsSpan * r.getHeight();
        g.fillRect (x, y, wd, h);
    }
}

kf::String details (const library::Item& it, const drumsound::Verdict* drum = nullptr)
{
    kf::String s;
    if (it.kind == library::Kind::Midi)
    {
        const int bars = kf::largest (1, (int) std::ceil (it.beats / 4.0 - 1e-6));
        s << "MIDI " << u8 ("\xc2\xb7") << " " << bars << (bars == 1 ? " bar" : " bars");
    }
    else
    {
        s << duration (it.seconds) << " " << u8 ("\xc2\xb7") << " " << kf::File (it.path).getFileExtension().substring (1).toUpperCase();
    }
    if (it.bpm > 0)
        s << " " << u8 ("\xc2\xb7") << " " << (it.tempoTrusted() ? "" : "about ")
          << kf::String (it.bpm, it.bpm == std::floor (it.bpm) ? 0 : 1) << " BPM";
    // A drum, and which (0106): heard when its name and folders don't say.
    if (drum && drum->drum) s << " " << u8 ("\xc2\xb7") << " " << kf::String (drumsound::nameOf (drum->kind)) << (drum->heard ? " (Heard)" : "");
    return s;
}

// What the scan heard in a sample (0095): how loud, and the note it plays.
kf::String heard (const library::Item& it)
{
    if (it.kind != library::Kind::Audio) return {};
    std::vector<kf::String> parts;
    if (auto loud = library::loudnessText (it); ! loud.empty()) parts.push_back (loud);
    if (auto note = library::noteName (it.note, it.cents); ! note.empty()) parts.push_back (note);
    else if (it.analysis > 0) parts.push_back ("No One Note");
    if (it.bpmFrom == library::Item::TempoFrom::Heard) parts.push_back (it.loop ? "Tempo Heard (a Loop)" : "Tempo Heard");
    return kf::join (parts, " " + u8 ("\xc2\xb7") + " ");
}
} // namespace

//==============================================================================
// The chosen (or playing) sound, large, with the playhead.
struct LibraryView::Strip : public kf::ui::View   // Kalibre's own view (0197)
{
    explicit Strip (LibraryView& v) : view (v) { describe (kf::ui::Role::none, "The chosen sound"); }

    void paint (kf::draw::Canvas& canvas) override
    {
        Pen g (canvas);
        auto r = uikf::area (*this).toFloat();
        g.setColour (theme::sunken);
        g.fillRoundedRectangle (r, theme::style::cornerPanel);
        const auto path = view.chosenPath();
        const auto* it = view.item (path);
        auto inner = r.reduced (8, 6);
        if (! it)
        {
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawFittedText (view.s.autoPlay ? "Click a sound to hear it. Up and Down hear the next."
                                              : "Auto-Play is off: click a sound to choose it, then click here to hear it.",
                              inner.toNearestInt(), kf::draw::centredLeft, 2);
            return;
        }
        g.setColour (theme::text);
        g.setFont (theme::font (theme::bodyPoints, true));
        g.drawText (kf::File (path).getFileNameWithoutExtension(), inner.removeFromTop ((float) theme::px (16)), kf::draw::centredLeft, true);
        g.setColour (theme::textSecondary);
        g.setFont (theme::font (theme::smallPoints));
        const auto drum = view.drumOf (*it);
        g.drawText (details (*it, &drum), inner.removeFromTop ((float) theme::px (14)), kf::draw::centredLeft, true);
        if (const auto h = heard (*it); h.isNotEmpty())
            g.drawText (h, inner.removeFromTop ((float) theme::px (14)), kf::draw::centredLeft, true);
        inner.removeFromTop (4);
        drawSound (g, *it, inner, theme::control);
        if (view.preview->playingPath() == kf::String (path))
        {
            const double p = view.preview->progress();
            if (p >= 0)
            {
                g.setColour (theme::playhead);
                const float x = inner.getX() + (float) p * inner.getWidth();
                g.fillRect (x, inner.getY(), 1.5f, inner.getHeight());
            }
        }
    }

    // A click on the chosen sound plays it, or stops it (the way to hear one with Auto-Play off).
    void mouseDown (const kf::ui::Mouse&) override { view.playChosen(); }

    LibraryView& view;
};

//==============================================================================
struct LibraryView::Model : public theme::ListBoxModel
{
    explicit Model (LibraryView& v) : folding (v.listBox), starring (v.listBox), view (v) {}
    theme::Folding folding;
    theme::Starring starring;

    int getNumRows() override { return (int) view.rows.size(); }
    std::uint64_t rowKey (int row) override { const auto& r = view.rows[(size_t) row]; return theme::keyFor (r.path + (r.type == library::Row::Type::Folder ? "/" : "")); }

    int indent (const library::Row& r) const { return theme::px (6) + r.depth * theme::px (12); }
    int starWidth() const { return theme::px (20); }

    void paintListBoxItem (int row, Pen& g, int w, int h, bool selected) override
    {
        if (row < 0 || row >= (int) view.rows.size()) return;
        const auto& r = view.rows[(size_t) row];
        theme::drawRowWash (g, w, h, view.listBox.overness (row), view.listBox.chosenness (row));
        (void) selected;
        const int x = indent (r);
        const bool fav = view.s.favourites.count (r.path) > 0;
        if (r.type == library::Row::Type::Folder)
        {
            theme::drawFold (g, kf::draw::IntRect (x, 0, starWidth(), h).toFloat().getCentre(), (float) theme::px (8), folding.openness (kf::String (r.path), r.open), theme::textSecondary);
            g.setColour (theme::text);
            g.setFont (theme::font());
            const int countW = theme::px (40);
            g.drawText (library::nameOf (r.path), x + starWidth(), 0, w - x - starWidth() - countW - starWidth(), h, kf::draw::centredLeft, true);
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            g.drawText (kf::String (r.count), w - countW - starWidth(), 0, countW - 4, h, kf::draw::centredRight, false);
            if (const float on = starring.filled (kf::String (r.path), fav); on > 0.0f) theme::drawFavouriteStar (g, kf::draw::IntRect (w - starWidth(), 0, starWidth(), h).toFloat(), on);
            return;
        }
        const auto* it = view.item (r.path);
        theme::drawFavouriteStar (g, kf::draw::IntRect (x, 0, starWidth(), h).toFloat(), starring.filled (kf::String (r.path), library::isFavourite (view.s, r.path)));
        const int thumbW = kf::smallest (theme::px (64), w / 4);
        const int textX = x + starWidth() + 2;
        const int textW = w - textX - thumbW - 8;
        g.setColour (theme::text);
        g.setFont (theme::font());
        g.drawText (kf::File (r.path).getFileNameWithoutExtension(), textX, 0, textW, h * 3 / 5, kf::draw::bottomLeft, true);
        if (it)
        {
            g.setColour (theme::textSecondary);
            g.setFont (theme::font (theme::smallPoints));
            const auto drum = view.drumOf (*it);
            g.drawText (details (*it, &drum), textX, h * 3 / 5, textW, h * 2 / 5, kf::draw::topLeft, true);
            drawSound (g, *it, kf::draw::IntRect (w - thumbW - 6, 4, thumbW, h - 8).toFloat(), theme::edge);
        }
    }

    void listBoxItemClicked (int row, const uikf::Event& e) override
    {
        if (row < 0 || row >= (int) view.rows.size()) return;
        const auto r = view.rows[(size_t) row];
        if (e.mods.isPopupMenu())
        {
            view.listBox.selectRow (row);
            if (r.type == library::Row::Type::Folder) view.folderMenu (row);
            else view.itemMenu (r.path);
            return;
        }
        const int x = indent (r);
        if (r.type == library::Row::Type::Folder)
        {
            if (e.x >= view.listBox.getVisibleContentWidth() - starWidth() && view.s.favourites.count (r.path) > 0) { view.toggleFavourite (r.path); return; }
            view.toggleOpen (row);
            return;
        }
        if (e.x >= x && e.x < x + starWidth()) { view.toggleFavourite (r.path); return; }
        view.hear (row);
    }

    void listBoxItemDoubleClicked (int row, const uikf::Event& e) override
    {
        if (row < 0 || row >= (int) view.rows.size() || e.mods.isPopupMenu()) return;
        const auto& r = view.rows[(size_t) row];
        if (r.type == library::Row::Type::Item && e.x >= indent (r) + starWidth()) view.putAtCursor (r.path);
    }

    void returnKeyPressed (int row) override
    {
        if (row < 0 || row >= (int) view.rows.size()) return;
        if (view.rows[(size_t) row].type == library::Row::Type::Item) view.putAtCursor (view.rows[(size_t) row].path);
        else view.toggleOpen (row);
    }

    kf::String getDragSourceDescription (const kf::ui::RowSet& rows) override
    {
        if (rows.isEmpty() || rows[0] >= (int) view.rows.size()) return {};
        const auto& r = view.rows[(size_t) rows[0]];
        return r.type == library::Row::Type::Item ? "file:" + kf::String (r.path) : kf::String();
    }

    kf::String getTooltipForRow (int row) override
    {
        return row >= 0 && row < (int) view.rows.size() ? kf::String (view.rows[(size_t) row].path) : kf::String();
    }

    kf::String getNameForRow (int row) override
    {
        return row >= 0 && row < (int) view.rows.size() ? kf::String (library::nameOf (view.rows[(size_t) row].path)) : kf::String();
    }

    LibraryView& view;
};

//==============================================================================
// Up and Down hear the next sound; Left and Right shut and open folders.
struct LibraryView::List : public theme::ListBox
{
    explicit List (LibraryView& v) : theme::ListBox ("Sounds", nullptr), view (v) {}

    using theme::ListBox::keyPressed;
    bool keyPressed (const kf::ui::Key& key) override
    {
        using K = kf::ui::Key;
        const int code = key.code();
        const int row = getSelectedRow();
        if ((code == K::left || code == K::right) && row >= 0 && row < (int) view.rows.size())
        {
            const auto& r = view.rows[(size_t) row];
            if (r.type == library::Row::Type::Folder && r.open == (code == K::left)) { view.toggleOpen (row); return true; }
            if (r.type == library::Row::Type::Item && code == K::left)
            {
                // To its folder.
                for (int i = row - 1; i >= 0; --i)
                    if (view.rows[(size_t) i].type == library::Row::Type::Folder && view.rows[(size_t) i].depth < r.depth) { selectRow (i); return true; }
            }
            return true;
        }
        const bool moves = code == K::up || code == K::down || code == K::pageUp
                        || code == K::pageDown || code == K::home || code == K::end;
        const bool used = kf::ui::ListBox::keyPressed (key);
        if (moves && used)
        {
            const int now = getSelectedRow();
            if (now >= 0 && now < (int) view.rows.size() && view.rows[(size_t) now].type == library::Row::Type::Item) view.hear (now);
        }
        return used;
    }

    LibraryView& view;
};

std::unique_ptr<theme::ListBox> LibraryView::makeList() { return std::make_unique<List> (*this); }

//==============================================================================
kf::File LibraryView::defaultStore()
{
    return kf::folders::support();
}

LibraryView::LibraryView (Controller& ctrl)
    : c (ctrl), listPtr (makeList()), listBox (*listPtr)
{
    describe (kf::ui::Role::group, "Sounds");
    preview = std::make_unique<PreviewPlayer> (c.engine);
    preview->nextBeat = [this] { return PreviewPlayer::secondsToNextBeat (c.engine, c.project.tempo); };
    strip = std::make_unique<Strip> (*this);
    model = std::make_unique<Model> (*this);
    listBox.setModel (model.get());
    listBox.setTitle ("Sounds");
    listBox.setCorner (theme::style::cornerPanel);
    useStore (defaultStore());
}

LibraryView::~LibraryView()
{
    stopTimer();
    listBox.setModel (nullptr);
}

void LibraryView::useStore (const kf::File& folder)
{
    store = folder;
    s = {};
    const auto settingsFile = store.getChildFile ("Library Settings.json");
    if (settingsFile.existsAsFile()) library::fromJson (settingsFile.loadFileAsString().toStdString(), s);
    scan = std::make_unique<LibraryScanner> (store.getChildFile ("Library Index.json"));
    scan->onChange = [this] { refreshRows(); };
    refreshRows();
    // Looked through once, as Kalibre opens; again only with Look Again or new folders.
    // Not each time Kalibre comes back to the front (the musician's choice, 0109 amended).
    if (! s.folders.empty()) scan->scan (s.folders);
    startTimerHz (10);
}

void LibraryView::saveSettings()
{
    store.createDirectory();
    store.getChildFile ("Library Settings.json").replaceWithText (library::toJson (s));
}

void LibraryView::settingsChanged()
{
    saveSettings();
    refreshRows();
    rescan();
}

void LibraryView::rescan()
{
    scan->scan (s.folders);
    update();
}

void LibraryView::setFilter (const kf::String& text)
{
    filter = text;
    refreshRows();
}

const library::Item* LibraryView::item (const std::string& path) const
{
    const auto& items = scan->index().items;
    const auto it = items.find (path);
    return it != items.end() ? &it->second : nullptr;
}

std::string LibraryView::chosenPath() const
{
    const int row = listBox.getSelectedRow();
    if (row >= 0 && row < (int) rows.size() && rows[(size_t) row].type == library::Row::Type::Item) return rows[(size_t) row].path;
    return preview->playingPath().toStdString();
}

// Drums (0106): every sound, every drum, or one kind of drum.
void LibraryView::drumsMenu()
{
    kf::ui::Menu m;
    m.addItem ("All Sounds", true, ! s.drumsOnly, [this] { s.drumsOnly = false; saveSettings(); refreshRows(); });
    m.addItem ("All Drums", true, s.drumsOnly && s.drumKind < 0, [this] { s.drumsOnly = true; s.drumKind = -1; saveSettings(); refreshRows(); });
    m.addSeparator();
    for (auto k : drumsound::kinds())
        m.addItem (kf::String (drumsound::nameOf (k)) + (k == drumsound::Kind::Percussion ? kf::String() : kf::String ("s")), true, s.drumsOnly && s.drumKind == (int) k,
                   [this, k] { s.drumsOnly = true; s.drumKind = (int) k; saveSettings(); refreshRows(); });
    uikf::show (m, find ("drums"));
}

void LibraryView::refreshRows()
{
    const auto chosen = listBox.getSelectedRow() >= 0 && listBox.getSelectedRow() < (int) rows.size() ? rows[(size_t) listBox.getSelectedRow()].path : std::string();
    rows = library::rows (scan->index(), s, filter.toStdString(), &drumCache);
    // A file or folder that's come or gone, a favourite or a folder opened: they come and go (0207).
    // Something else looked for: there at once.
    const auto asked = filter + "|" + kf::String (s.drumsOnly ? s.drumKind : -2);
    if (std::exchange (shownFor, asked) == asked) listBox.rowsChanged(); else listBox.updateContent();
    // The same one stays chosen, wherever it is now.
    int again = -1;
    for (size_t i = 0; i < rows.size(); ++i) if (rows[i].path == chosen) { again = (int) i; break; }
    if (again >= 0) listBox.selectRow (again, true, true);
    else listBox.deselectAllRows();
    listBox.repaint();
    strip->repaint();
    update();
    if (onRows) onRows();
}

double LibraryView::songBpm() const
{
    const Tick at = c.engine.isPlaying() ? c.project.tempo.tickAt (c.engine.position()) : c.cursor;
    return c.project.tempo.bpmAt (at);
}

void LibraryView::hear (int row, bool play)
{
    if (row < 0 || row >= (int) rows.size() || rows[(size_t) row].type != library::Row::Type::Item) return;
    if (listBox.getSelectedRow() != row) listBox.selectRow (row);
    if (s.autoPlay || play)
    {
        if (const auto* it = item (rows[(size_t) row].path)) preview->play (*it, s.sync, songBpm());
    }
    else if (preview->isPlaying() && preview->playingPath() != kf::String (rows[(size_t) row].path)) preview->stop();
    strip->repaint();
}

void LibraryView::hear (const std::string& path, bool play)
{
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].type == library::Row::Type::Item && rows[i].path == path) { hear ((int) i, play); return; }
    // Not in the list as it is now (its folder's shut, or something else is looked for).
    listBox.deselectAllRows();
    if (const auto* it = item (path); it != nullptr && (s.autoPlay || play)) preview->play (*it, s.sync, songBpm());
    else preview->stop();
    strip->repaint();
}

kf::String LibraryView::detailsOf (const library::Item& it)
{
    const auto drum = drumOf (it);
    return details (it, &drum);
}

void LibraryView::drawItem (Pen& g, const library::Item& it, kf::draw::Rect r, kf::draw::Colour colour)
{
    const auto columns = (size_t) kf::largest (1.0f, r.getWidth() / 1.5f);
    if (it.kind != library::Kind::Audio || it.peaks.size() <= columns) return drawSound (g, it, r, colour);
    // The loudest of the columns each one stands for.
    g.setColour (colour);
    const float w = r.getWidth() / (float) columns, mid = r.getCentreY();
    for (size_t i = 0; i < columns; ++i)
    {
        const size_t from = i * it.peaks.size() / columns, to = kf::largest (from + 1, (i + 1) * it.peaks.size() / columns);
        const auto loud = *std::max_element (it.peaks.begin() + (std::ptrdiff_t) from, it.peaks.begin() + (std::ptrdiff_t) to);
        const float h = kf::largest (0.5f, (float) loud / 255.0f * r.getHeight() * 0.5f);
        g.fillRect (r.getX() + (float) i * w, mid - h, w, h * 2);
    }
}

std::vector<library::Row> LibraryView::everyRow()
{
    auto all = s;
    all.flat = true;
    return library::rows (scan->index(), all, {}, &drumCache);
}

void LibraryView::playChosen()
{
    const auto path = chosenPath();
    if (path.empty()) return;
    if (preview->isPlaying() && preview->playingPath() == kf::String (path)) { preview->stop(); strip->repaint(); return; }
    for (size_t i = 0; i < rows.size(); ++i)
        if (rows[i].type == library::Row::Type::Item && rows[i].path == path) { hear ((int) i, true); return; }
}

void LibraryView::toggleOpen (int row)
{
    if (row < 0 || row >= (int) rows.size() || rows[(size_t) row].type != library::Row::Type::Folder) return;
    const auto path = rows[(size_t) row].path;
    if (rows[(size_t) row].open) s.open.erase (path);
    else s.open.insert (path);
    saveSettings();
    refreshRows();
    for (size_t i = 0; i < rows.size(); ++i)
    {
        if (rows[i].path != path) continue;
        listBox.selectRow ((int) i);
        // Its chevron turning, and what's in it coming in under it (0207).
        model->folding.toggled (kf::String (path), rows[i].open);
        size_t end = i + 1;
        while (end < rows.size() && rows[end].depth > rows[i].depth) ++end;
        if (rows[i].open) listBox.rowsArrive ((int) i + 1, (int) (end - i - 1));
        break;
    }
}

void LibraryView::toggleFavourite (const std::string& path)
{
    if (s.favourites.count (path) > 0) s.favourites.erase (path);
    else s.favourites.insert (path);
    saveSettings();
    refreshRows();
    model->starring.toggled (kf::String (path), s.favourites.count (path) > 0);
}

void LibraryView::orderMenu()
{
    kf::ui::Menu m;
    using Sort = library::Settings::Sort;
    const std::pair<Sort, const char*> orders[] { { Sort::AToZ, "A to Z" }, { Sort::ZToA, "Z to A" },
                                                  { Sort::LongestFirst, "Longest to Shortest" }, { Sort::ShortestFirst, "Shortest to Longest" },
                                                  { Sort::SlowestFirst, "Slowest to Fastest" }, { Sort::FastestFirst, "Fastest to Slowest" } };
    for (auto [o, name] : orders)
        m.addItem (name, true, ! s.shuffled && s.sort == o, [this, o = o] { s.shuffled = false; s.sort = o; saveSettings(); refreshRows(); });
    m.addSeparator();
    m.addItem (s.shuffled ? "Shuffle Again" : "Shuffle", true, s.shuffled, [this]
    {
        s.shuffled = true;
        s.seed = (std::uint32_t) kf::Random::system().nextInt() | 1u;
        saveSettings();
        refreshRows();
        c.say (s.flat ? "Shuffled: every sound in a new order." : "Shuffled: the sounds in each folder in a new order.");
    });
    uikf::show (m, find ("order"));
}

void LibraryView::itemMenu (const std::string& path)
{
    const auto* it = item (path);
    if (! it) return;
    const bool midi = it->kind == library::Kind::Midi;
    const auto* focus = c.focus();
    kf::ui::Menu m;
    if (midi)
    {
        m.addItem ("New Track with Kalibre Synth", [this, path] { newTrackFrom (path, NewTrack::Synth); });
        m.addItem ("New Track with Kalibre Sampler", [this, path] { newTrackFrom (path, NewTrack::Sampler); });
    }
    else
    {
        m.addItem ("New Track with Kalibre Sampler", [this, path] { newTrackFrom (path, NewTrack::Sampler); });
        m.addItem ("New Track with the Sample", [this, path] { newTrackFrom (path, NewTrack::Clip); });
    }
    m.addItem ("Put on the Chosen Track at the Cursor", focus != nullptr && focus->holdsClips(), false, [this, path] { putAtCursor (path); });
    if (! library::isMidiExtension (library::extensionOf (path)))
        m.addItem (u8 ("Put on the Chosen Track, Split at Transients\xe2\x80\xa6"), focus != nullptr && focus->holdsClips(), false, [this, path]
        {
            preview->stop();
            const Id track = c.focusTrack;
            const Tick at = c.cursor;
            askTransients (c, "Split at Transients", { { 0, kf::File (path) } }, [this, path, track, at] (double s) { c.importSplit (kf::File (path), track, at, s); });
        });
    m.addItem ("Play", [this, path] { hear (path, true); });
    m.addSeparator();
    const bool fav = s.favourites.count (path) > 0;
    m.addItem (fav ? "Remove from Favourites" : "Add to Favourites", [this, path] { toggleFavourite (path); });
    m.addItem (ui::words().showInFiles, [path] { kf::File (path).revealToUser(); });
    uikf::show (m);
}

void LibraryView::folderMenu (int row)
{
    const auto path = rows[(size_t) row].path;
    kf::ui::Menu m;
    const bool fav = s.favourites.count (path) > 0;
    m.addItem (fav ? "Remove from Favourites" : "Add to Favourites", [this, path] { toggleFavourite (path); });
    m.addItem (rows[(size_t) row].open ? "Close" : "Open", [this, row] { toggleOpen (row); });
    m.addItem (ui::words().showInFiles, [path] { kf::File (path).revealToUser(); });
    uikf::show (m);
}

bool LibraryView::putAtCursor (const std::string& path)
{
    preview->stop();
    return c.importFile (kf::File (path), c.focusTrack, c.cursor);
}

bool LibraryView::newTrackFrom (const std::string& path, NewTrack how)
{
    const kf::File f (path);
    const auto* it = item (path);
    if (! it) return false;
    preview->stop();
    const kf::String name = f.getFileNameWithoutExtension();
    Id made = 0;
    if (how == NewTrack::Sampler && it->kind == library::Kind::Audio)
    {
        // The sampler, the sample loaded in it, on a new track: one undo step.
        KalibreSampler sampler;
        kf::String error;   // the sampler's
        if (! sampler.load (f, error)) { c.say ("Kalibre Sampler couldn't load " + f.getFileName() + ": " + error, true); return false; }
        const auto bytes = sampler.getState();
        const auto encoded = kf::base64::blockToText (bytes.data(), bytes.size()).toStdString();
        c.apply ("New Track with Kalibre Sampler", [&] (Project& p)
        {
            made = edit::addTrack (p, TrackKind::Track, name.toStdString());
            const Id d = edit::addDevice (p, made, samplerRef(), DeviceRole::Instrument);
            if (auto* dev = p.device (d)) dev->state = encoded;
        });
    }
    else
    {
        // A clip on a new track, its instrument added in the same undo step.
        const auto ref = how == NewTrack::Synth ? synthRef() : samplerRef();
        const bool instrument = how != NewTrack::Clip;
        const kf::String label = how == NewTrack::Synth ? "New Track with Kalibre Synth" : how == NewTrack::Sampler ? "New Track with Kalibre Sampler" : "New Track with the Sample";
        if (! c.importFile (f, 0, c.cursor, [&] (Project& p)
            {
                made = edit::addTrack (p, TrackKind::Track, name.toStdString());
                if (instrument) edit::addDevice (p, made, ref, DeviceRole::Instrument);
                return made;
            }, label))
            return false;
    }
    if (made == 0 || ! c.project.track (made)) return false;
    c.focusOn (made);
    c.selectedTracks = { made };
    if (how != NewTrack::Clip) c.zoneTab = ZoneTab::Devices;
    c.viewChanged();
    return true;
}

//==============================================================================
void LibraryView::chooseFolders (std::function<void()> then)
{
    chooser.open ({ kf::ui::FilePanel::Kind::folder, "Choose the folders with your samples and MIDI files", own (kf::File::getSpecialLocation (kf::File::userMusicDirectory)), {}, true },
                          [this, then] (const kf::ui::FilePanel::Chosen& fc)
    {
        int added = 0;
        for (auto& f : fc.getResults())
        {
            if (! f.isDirectory()) continue;
            const auto path = f.getFullPathName().toStdString();
            if (std::find (s.folders.begin(), s.folders.end(), path) != s.folders.end()) continue;
            s.folders.push_back (path);
            s.open.insert (path);
            ++added;
        }
        s.asked = true;
        if (added > 0)
        {
            settingsChanged();
            c.say (added == 1 ? "Looking through the folder for sounds: they appear in the browser's Sounds tab as they're found."
                              : "Looking through " + kf::String (added) + " folders for sounds: they appear in the browser's Sounds tab as they're found.");
        }
        else saveSettings();
        if (then) then();
    });
}

void LibraryView::askOnFirstRun (std::function<void()> chose)
{
    if (s.asked || ! s.folders.empty()) return;
    kf::ui::Question w ("Where are your samples and MIDI files?", own ("Kalibre lists the sounds in the folders you choose, in the browser's Sounds tab, to hear and drag into songs. "
                               "Only those folders are looked through. You can change them any time from " + kf::String (ui::words().settingsMenu) + ", under Library Folders."));
    w.addButton (own (u8 ("Choose Folders\xe2\x80\xa6")), 1, kf::ui::Question::Key::returnKey);
    w.addButton ("Not Now", 0, kf::ui::Question::Key::escapeKey);
    uikf::ask (w, [this, chose] (int r, const kf::ui::Question& asked)
    {
        s.asked = true;
        saveSettings();
        if (r == 1) chooseFolders (chose);
    });
}

kf::String LibraryView::nothingSaid() const
{
    if (! rows.empty() || scan->openingIndex()) return {};
    if (filter.isNotEmpty()) return "No sound here has " + u8 ("\xe2\x80\x9c") + filter + u8 ("\xe2\x80\x9d") + " in its name.";
    if (s.favouritesOnly) return "No favourite sounds yet. Click a sound's star to keep it here.";
    if (s.drumsOnly) return "No drums like that in your folders.";
    return {};
}

kf::String LibraryView::status() const
{
    if (s.folders.empty()) return "No folders chosen yet.";
    if (scan->openingIndex()) return "Opening the list of your sounds" + u8 ("\xe2\x80\xa6");
    if (scan->scanning())
        return scan->filesToRead() > 0 ? "Reading new sounds: " + kf::String (scan->filesRead()) + " of " + kf::String (scan->filesToRead()) + u8 ("\xe2\x80\xa6")
                                       : "Checking " + kf::String (scan->filesFound()) + " sounds for changes" + u8 ("\xe2\x80\xa6");
    int items = 0;
    for (auto& r : rows) if (r.type == library::Row::Type::Item) ++items;
    int total = 0;
    for (auto& [p, it] : scan->index().items) if (it.readable) ++total;
    const kf::String folders = kf::String ((int) s.folders.size()) + ((int) s.folders.size() == 1 ? " folder" : " folders");
    if (filter.isNotEmpty() || s.favouritesOnly || s.drumsOnly) return kf::String (items) + " of " + kf::String (total) + " sounds";
    return kf::String (total) + " sounds in " + folders;
}

void LibraryView::sayWhatWasFound()
{
    // The first look through the folders said so in the message line: once
    // it's done, what was found (the UAT: it still said "Looking through", 0133).
    if (scan->scanning() || scan->openingIndex() || ! c.message.startsWith ("Looking through")) return;
    int total = 0;
    for (auto& [p, it] : scan->index().items) if (it.readable) ++total;
    c.say ("Found " + kf::String (total) + (total == 1 ? " sound" : " sounds") + ": they're in the browser's Sounds tab.");
}

void LibraryView::timerCallback()
{
    const auto now = status();
    sayWhatWasFound();
    if (now != lastStatus) { lastStatus = now; update(); }
    if (preview->progress() >= 0 || preview->isPlaying()) strip->repaint();
}

kf::ui::Part LibraryView::shows()
{
    using namespace parts;
    listBox.setRowHeight (theme::px (34));   // as the text size is now
    // Four to a row, each as wide as its words want.
    const auto four = [&] (std::vector<std::pair<kf::String, Part>> of) { return byWords (std::move (of), getWidth(), 4, theme::px (24)); };
    const auto switched = [&] (const kf::String& text, const kf::String& tip, bool library::Settings::* which, std::function<void()> then)
    {
        Press p { text, tip, [this, which, then] { s.*which = ! (s.*which); saveSettings(); then(); }, true, s.*which };
        p.switches = true;
        return std::pair { text, button (std::move (p)) };
    };
    const auto one = [&] (const kf::String& text, const kf::String& tip, bool flat)
    {
        Press p { text, tip, [this, flat] { if (s.flat != flat) { s.flat = flat; saveSettings(); refreshRows(); } }, true, s.flat == flat };
        p.group = 41;
        return std::pair { text, button (std::move (p)) };
    };
    // Short, to fit its quarter of the row; the menu says them in full.
    static const char* names[] { "A to Z", "Z to A", "Longest", "Shortest", "Slowest", "Fastest" };
    const auto arrow = u8 (" \xe2\x96\xbe");

    Words state;
    state.text = lastStatus.isEmpty() ? status() : lastStatus;
    state.cut = true;
    Words how;
    how.text = "Choose the folders with your samples and MIDI files: Kalibre lists every sound in them, to hear and drag into songs.";
    how.ink = Words::Ink::main;
    how.points = theme::bodyPoints;
    how.justify = kf::draw::topLeft;
    how.lines = 4;
    const int statusTop = theme::px (4), statusHigh = theme::px (16);

    std::vector<std::pair<kf::String, Part>> shown, played;
    shown.push_back (one ("Folders", "Show the sounds in their folders.", false));
    shown.push_back (one ("All Items", "Every sound in one list, without folders.", true));
    shown.push_back (switched (kf::String::fromUTF8 ("\xe2\x98\x85 Only"), "Show only favourites: sounds and folders marked with a star.", &library::Settings::favouritesOnly, [this] { refreshRows(); }));
    const kf::String drums = (s.drumsOnly && s.drumKind >= 0 ? kf::String (drumsound::nameOf ((drumsound::Kind) s.drumKind)) : kf::String ("Drums")) + arrow;
    shown.push_back ({ drums, button ({ drums, "Show only drum sounds, or one kind of them: kicks, snares, hats... "
                                               "A drum is short, starts with a hit and dies away; its kind is read from its name or folder, "
                                               "or heard when they don't say.", [this] { drumsMenu(); }, true, s.drumsOnly }).named ("drums") });
    const kf::String order = (s.shuffled ? kf::String ("Shuffled") : kf::String (names[(int) s.sort])) + arrow, choose = kf::String::fromUTF8 ("Folders\xe2\x80\xa6");
    played.push_back ({ order, button ({ order, "The order: A to Z, or shuffled (within each folder, or the whole list).", [this] { orderMenu(); } }).named ("order") });
    played.push_back (switched ("Sync", "Previews play at the song's tempo: MIDI always, a sample when its tempo is known "
                                        "(in its name, like \"Drums 96bpm\", or in the file). Off: as they were made.", &library::Settings::sync, [this]
    {
        // The sound playing now follows at once, from where it is (0122).
        if (preview->isPlaying())
            if (const auto* it = item (preview->playingPath().toStdString())) preview->remake (*it, s.sync, songBpm());
    }));
    auto autoPlay = switched ("Auto-Play", "Choosing a sound plays it. Off: choosing is silent; click the sound's picture above the list to hear it.", &library::Settings::autoPlay, [this]
    {
        if (! s.autoPlay) preview->stop();
        strip->repaint();
    });
    played.push_back ({ autoPlay.first, std::move (autoPlay.second).named ("auto-play") });
    played.push_back ({ choose, button ({ choose, "Choose the folders Kalibre looks in for sounds, or take one out.",
                                          [this] { if (onEditFolders) onEditFolders(); else chooseFolders(); } }) });
    auto first = four (std::move (shown)), second = four (std::move (played));
    Words none;
    none.text = nothingSaid();
    none.justify = kf::draw::topLeft;
    none.lines = 4;
    const bool nothing = none.text.isNotEmpty() && ! s.folders.empty();

    return column ({
        std::move (first),
        gap (4),
        std::move (second),
        gap (statusTop),
        words (std::move (state)).high (statusHigh),
        gap (4 + theme::px (20) - statusTop - statusHigh),
        held (*strip).high (theme::px (106)),
        gap (theme::px (6)),
        over ({ held (listBox),
                when (nothing, words (std::move (none)).high (theme::px (60)).inset (theme::px (8), theme::px (6))),
                when (s.folders.empty(),
                      column ({ words (std::move (how)).high (theme::px (60)),
                                gap (theme::px (66) - theme::px (60)),
                                button ({ kf::String::fromUTF8 ("Choose Folders\xe2\x80\xa6"), "Choose the folders with your samples and MIDI files.",
                                          [this] { chooseFolders(); } }).high (theme::px (26)).ownWidth() }).inset (theme::px (10), theme::px (10))) }).rest() });
}

} // namespace kal
