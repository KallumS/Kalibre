/*
    ThemeManager - View > Theme Manager... (decision 0244): every theme as a small
    picture of itself, Kalibre's own and the user's; a click uses it. New Theme and
    Edit show the Theme Creator in the same window: a colour for each part of
    Kalibre, a name, and what it'll look like as it's made.

    The user's themes are files, one each, in Kalibre's own folder (Themes), as
    plain words: "window #23272E" a line.
*/

#pragma once

#include "Declared.h"
#include "SettingsWindow.h"
#include "Theme.h"
#include "Uikf.h"

#include <memory>
#include <optional>

namespace kal
{

namespace themefiles
{
kf::File folder();
std::vector<theme::Making> load();              // by name; one that can't be read is left out
bool save (const theme::Making&);               // false: it couldn't be written
bool remove (const kf::String& name);
kf::String text (const theme::Making&);
std::optional<theme::Making> read (const kf::String& text);
// A name no other theme has, nor its file: "Mine", "Mine 2"... `but`: one of the user's own that doesn't count.
kf::String freeName (const kf::String& wanted, const kf::String& but = {});
} // namespace themefiles

class ThemeManagerView : public kf::ui::Declared
{
public:
    // Asked to show a theme, by its place; `said`: with a message (chosen, not tried).
    using Use = std::function<void (int place, bool said)>;
    using Say = std::function<void (kf::String)>;
    ThemeManagerView (Use, Say);
    ~ThemeManagerView() override;

    void paint (kf::draw::Canvas&) override;
    void themeChanged() override;
    bool keyPressed (const kf::ui::Key&) override;

    void newTheme();                        // from the one in use
    void edit();                            // the one in use, when it's the user's
    void askToDelete();
    void deleteTheme();                     // the one in use
    bool making() const { return draft.has_value(); }
    bool changed() const { return draft && *draft != opened; }
    bool save();                            // false: it couldn't be
    void cancel();
    void close (std::function<void()> then);   // asks first when there's something to save

    // What's being made (tests too).
    const theme::Making* beingMade() const { return draft ? &*draft : nullptr; }
    void choose (int role);
    int chosen() const { return role; }
    void setColour (kf::draw::Colour, bool settled);
    void setName (const kf::String&);

private:
    class Card;
    class Grid;
    class Roles;
    class Picker;
    class Preview;
    Use use;
    Say say;
    std::optional<theme::Making> draft;
    theme::Making opened;
    kf::String editing;                     // the name it was saved under; empty: a new one
    int before = 0, role = 0, shownAt = -1;   // the theme in use before; the colour being changed; the draft's place among the user's
    std::shared_ptr<int> here = std::make_shared<int> (0);
    std::unique_ptr<Grid> grid;
    std::unique_ptr<Roles> roles;
    std::unique_ptr<Picker> picker;
    std::unique_ptr<Preview> preview;
    theme::Viewport scroll;

    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
    void resized() override;
    void show();                            // the draft in place among the user's, and used
    void begin (theme::Making, const kf::String& savedAs);
    void refresh();
    int place (const kf::String& name) const;
};

class ThemeManagerWindow : public SettingsWindow
{
public:
    ThemeManagerWindow (ThemeManagerView::Use, ThemeManagerView::Say);
    ThemeManagerView& view() { return *manager; }

private:
    ThemeManagerView* manager = nullptr;
};

} // namespace kal
