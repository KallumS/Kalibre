/*
    Keys - every key the window answers, and which key does what (decision 0045).

    Each command has a name and a default key; any can be given another in
    Help > Keys... (click it, press the new key). A key given to one
    command is taken from whichever had it. The choices are kept with the
    app, in Application Support/Kalibre/Keys.json, and the menus show them.

    Kalibre's own keys (kf::ui::Key, stage 5b, 0197), written in Keys.json as
    JUCE wrote them, through kf::json; no JUCE here.
*/

#pragma once

#include "Files.h"
#include "Ui.h"

#include <functional>
#include <vector>

namespace kal
{

class Keys
{
public:
    struct Command
    {
        kf::String id, name;
        kf::ui::Key defaultKey, key;
        std::function<void()> run;
    };

    void add (const kf::String& id, const kf::String& name, kf::ui::Key defaultKey, std::function<void()> run);
    bool handle (const kf::ui::Key&);                    // runs the command with this key, if any
    kf::ui::Key keyFor (const kf::String& id) const;
    kf::String textFor (const kf::String& id) const;     // for the menus: "⌘T", "R"
    void set (const kf::String& id, const kf::ui::Key&);
    void reset (const kf::String& id);
    void resetAll();
    std::vector<Command>& all() { return commands; }

    kf::File file;   // where they're kept; empty: not kept
    void load();
    void save() const;
    std::function<void()> onChange;

private:
    std::vector<Command> commands;
};

} // namespace kal
