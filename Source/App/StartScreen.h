/*
    StartScreen - what Kalibre opens with (0230): a new project, one of the ten
    last worked on, a template, and whether there's a newer Kalibre. A page over
    the song in the main window, not a window of its own (0002); the message line
    above it stays in sight. File > Start Screen shows it again.
*/

#pragma once

#include "Declared.h"
#include "Theme.h"

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace kal
{

// The projects last worked on, newest first.
namespace recent
{
inline constexpr size_t most = 10;
std::vector<kf::String> with (std::vector<kf::String> paths, const kf::String& worked);
// As the settings keep them: a JSON list.
kf::String written (const std::vector<kf::String>&);
std::vector<kf::String> read (const kf::String&);
}

// The newest release on Kalibre's Releases page (0234: a tag "v1.0.1").
namespace updates
{
struct Release
{
    kf::String version;   // 1.0.1
    kf::String page;
    bool operator== (const Release&) const = default;
};
// GitHub's answer read: nothing if it isn't one of Kalibre's releases.
std::optional<Release> read (const kf::String& answer);
// Three whole numbers with a dot between them, and nothing else.
bool isVersion (const kf::String&);
// Whether `a` comes after `b`, number by number; never when either isn't a version.
bool newer (const kf::String& a, const kf::String& b);
// Asked apart from the message thread, `told` called on it; not called when there's no release
// or no answer. Only the page's address is sent. Tests give their own in place of it.
using Ask = std::function<void (std::function<void (Release)> told)>;
void ask (std::function<void (Release)> told);
}

class StartScreen : public kf::ui::Declared
{
public:
    struct Does
    {
        std::function<void()> create, choose, close;
        std::function<void (kf::File)> open, fromTemplate;
        std::function<void (bool)> showAtStart;
        std::function<void (kf::String)> openPage;
    };
    StartScreen (Does, std::vector<kf::File> projects, std::vector<kf::File> templates, bool shownAtStart, kf::String thisVersion, const updates::Ask&);
    ~StartScreen() override;

    void paint (kf::draw::Canvas&) override;
    bool keyPressed (const kf::ui::Key&) override;
    void mouseDown (const kf::ui::Mouse&) override {}   // nothing under it is clicked
    void themeChanged() override;

    // Tests.
    theme::ListBox& projectList() { return projects.list; }
    theme::ListBox& templateList() { return templates.list; }
    kf::draw::IntRect card() const;

private:
    // A list of files, each opened by a click or Return.
    struct Files : theme::ListBoxModel
    {
        Files (StartScreen&, const char* title, std::vector<kf::File>, bool withFolder);
        ~Files() override;
        int getNumRows() override { return (int) files.size(); }
        void paintListBoxItem (int, Pen&, int, int, bool) override;
        void listBoxItemClicked (int row, const uikf::Event&) override { take (row); }
        void returnKeyPressed (int row) override { take (row); }
        kf::String getTooltipForRow (int) override;
        kf::String getNameForRow (int) override;
        std::uint64_t rowKey (int) override;
        void take (int row);

        std::vector<kf::File> files;
        bool withFolder;
        std::function<void (kf::File)> chosen;
        theme::ListBox list;
    };

    Does does;
    Files projects, templates;
    bool atStart;
    kf::String version;
    std::optional<updates::Release> newer;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);

    kf::ui::Part shows() override;
    kf::draw::IntRect room() const override;
};

} // namespace kal
