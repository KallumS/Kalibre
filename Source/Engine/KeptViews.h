/*
    KeptViews - plug-ins whose windows can't be closed safely while Kalibre runs.

    MusicDevelopments' (Melodya, MIDIMutator, RapidComposer) take up to a second to
    close their window, holding the message thread, while a thread of their own goes on
    queuing jobs for it: they run once it's gone, and crash Kalibre. About one time in
    fifty, whatever's done first (measured 24 December, after every plug-in was opened
    in 1.0.0: hidden first, waited for, taken out of the window, its keys taken).

    So theirs aren't closed: hidden and left where they are, and shown again when the
    device's window is next opened. One whose device has been taken off its track is
    kept, silent, until Kalibre quits (Engine::readyToGo), when no more jobs are run.
    It costs the memory it has.

    On the Mac, where they were tried. Elsewhere theirs are closed as every plug-in's is.
*/
#pragma once

#include "DeviceInstance.h"
#include "Plugin.h"

#include <algorithm>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace kal
{

class KeptViews
{
public:
    // Whose are kept (the tests add the test plug-in's).
    static std::vector<std::string>& makers() { static std::vector<std::string> all { "MusicDevelopments" }; return all; }

    // The device's window as it's closed: true if it's kept instead.
    static bool keep (const DeviceInstance& device, std::unique_ptr<kf::plugins::PluginView>& view)
    {
        if (view == nullptr) return false;
        const auto maker = device.getPluginDescription().manufacturerName.toStdString();
        if (std::find (makers().begin(), makers().end(), maker) == makers().end() || ! view->area().stayBehind()) return false;
        list().push_back ({ &device, std::move (view) });
        return true;
    }
    static bool has (const DeviceInstance& device) { return find (&device) != list().end(); }
    // Its kept window, to be shown again; nullptr if it has none.
    static std::unique_ptr<kf::plugins::PluginView> back (const DeviceInstance& device)
    {
        const auto it = find (&device);
        if (it == list().end()) return nullptr;
        auto view = std::move (it->view);
        list().erase (it);
        return view;
    }
    // Closed after all: a device's as it's deleted, every one as the main window goes.
    static void close (const DeviceInstance& device) { back (device); }
    static void closeAll() { while (! list().empty()) { const auto v = std::move (list().back().view); list().pop_back(); } }

private:
    struct Entry { const DeviceInstance* device; std::unique_ptr<kf::plugins::PluginView> view; };
    static std::vector<Entry>& list() { static auto* all = new std::vector<Entry>(); return *all; }
    static std::vector<Entry>::iterator find (const DeviceInstance* d)
    {
        return std::find_if (list().begin(), list().end(), [d] (const Entry& e) { return e.device == d; });
    }
};

} // namespace kal
