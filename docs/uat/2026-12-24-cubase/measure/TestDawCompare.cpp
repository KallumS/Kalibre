// Kalibre against another DAW (24 December 2026): opens songs in Kalibre's own engine at any sample rate, turns their
// plug-ins' knobs, saves, exports, and writes the DAWproject. To run: copy it to Tests/App, add it to cmake/App.cmake beside
// TestTrackHelpers.cpp, build KalibreAppTests, and run
//   KALIBRE_FOLDERS=<a folder with a copy of the settings> KALIBRE_COMPARE=<jobs.json> …/KalibreAppTests "daw compare"
// It checks nothing; take it out again after.
#include "Check.h"
#include "AudioFiles.h"
#include "AudioFormats.h"
#include "Base64.h"
#include "Controller.h"
#include "DeviceInstance.h"
#include "Engine.h"
#include "Files.h"
#include "Messages.h"
#include "Model.h"
#include "PluginManager.h"

#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

using namespace kal;
using kf::File;
using kf::String;
using nlohmann::json;

namespace
{
struct Card final : public kf::audio::Device
{
    Card (double r, int n) : kf::audio::Device ("Card", "Test"), rate (r), size (n) {}
    std::vector<String> getOutputChannelNames() override { return { "L", "R" }; }
    std::vector<String> getInputChannelNames() override { return { "L", "R" }; }
    std::vector<double> getAvailableSampleRates() override { return { rate }; }
    std::vector<int> getAvailableBufferSizes() override { return { size }; }
    int getDefaultBufferSize() override { return size; }
    String open (const kf::audio::Channels&, const kf::audio::Channels&, double, int) override { return {}; }
    void close() override {}
    bool isOpen() override { return true; }
    void start (kf::audio::DeviceCallback*) override {}
    void stop() override {}
    bool isPlaying() override { return true; }
    String getLastError() override { return {}; }
    int getCurrentBufferSizeSamples() override { return size; }
    double getCurrentSampleRate() override { return rate; }
    int getCurrentBitDepth() override { return 32; }
    kf::audio::Channels getActiveOutputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    kf::audio::Channels getActiveInputChannels() const override { kf::audio::Channels c; c.setRange (0, 2, true); return c; }
    int getOutputLatencyInSamples() override { return 0; }
    int getInputLatencyInSamples() override { return 0; }
    double rate; int size;
};
void settle (int ms) { kf::messages::runDispatchLoopUntil (ms); }
} // namespace

TEST ("daw compare")
{
    const char* path = std::getenv ("KALIBRE_COMPARE");
    if (path == nullptr) { std::printf ("    no KALIBRE_COMPARE\n"); return; }
    json jobs; std::ifstream (path) >> jobs;
    for (auto& j : jobs)
    {
        const double rate = j.value ("rate", 48000.0);
        PluginManager plugins;
        Engine engine { plugins };
        Card card (rate, j.value ("buffer", 512));
        Controller c { engine };
        engine.audioDeviceAboutToStart (&card);
        settle (30);
        const File song (String (j["song"].get<std::string>()));
        if (! (song.hasFileExtension ("dawproject") ? c.importDawProject (song) : c.open (song))) { std::printf ("    couldn't open: %s\n", c.message.toRawUTF8()); continue; }
        c.refresh(); settle (j.value ("settle", 1500)); c.refresh(); settle (200);
        std::printf ("== %s at %g: %s\n", j["song"].get<std::string>().c_str(), rate, c.message.toRawUTF8());
        for (auto& t : c.project.tracks)
            for (auto& d : t.devices)
            {
                auto* inst = engine.deviceInstance (d.id);
                if (! inst) { std::printf ("    %s / %s: NOT LOADED\n", t.name.c_str(), d.plugin.name.c_str()); continue; }
                const auto& params = inst->getParameters();
                if (j.value ("list", false))
                    for (int i = 0; i < (int) params.size() && i < j.value ("most", 60); ++i)
                        std::printf ("      %d %s = %.4f\n", i, params[(size_t) i]->getName (40).toRawUTF8(), params[(size_t) i]->getValue());
            }
        if (j.contains ("params"))
            for (auto& s : j["params"])
            {
                auto* inst = engine.deviceInstance (s["device"].get<int>());
                if (! inst) continue;
                kf::audio::Parameter* p = nullptr;
                const String want (s["name"].get<std::string>());
                for (auto* x : inst->getParameters()) if (x->getName (64) == want) { p = x; break; }
                if (! p) { std::printf ("    no parameter %s\n", want.toRawUTF8()); continue; }
                p->setValueNotifyingHost (s["value"].get<float>());
                settle (20);
                std::printf ("    set %s: now %.6f\n", want.toRawUTF8(), p->getValue());
            }
        settle (300);
        // Played for a moment first: a plug-in hears a turned knob only with the sound, and its settings are saved from there.
        if (j.contains ("params") && ! j["params"].empty())
        {
            Engine::RenderOptions r;
            r.end = 1.0; r.tail = 0; r.sampleRate = rate; r.bitDepth = 32; r.dither = false;
            const auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("daw compare warm.wav");
            c.exportAudio (f, r, false);
            f.deleteFile();
            settle (100);
        }
        if (j.contains ("save")) std::printf ("    saved: %d\n", (int) c.saveAs (File (String (j["save"].get<std::string>()))));
        if (j.contains ("midi")) std::printf ("    midi: %d\n", (int) c.exportMidi (File (String (j["midi"].get<std::string>()))));
        if (j.contains ("dawproject")) { std::printf ("    dawproject: %d\n", (int) c.exportDawProject (File (String (j["dawproject"].get<std::string>())), dawproject::Program::others)); std::printf ("    %s\n", c.message.toRawUTF8()); }
        if (j.contains ("dawprojectCubase")) { std::printf ("    for Cubase: %d\n", (int) c.exportDawProject (File (String (j["dawprojectCubase"].get<std::string>())))); std::printf ("    %s\n", c.message.toRawUTF8()); }
        if (j.contains ("out"))
            for (auto& o : j["out"])
            {
                Engine::RenderOptions r;
                r.start = o.value ("start", 0.0);
                r.end = o.value ("end", 0.0);
                r.tail = 0;
                r.sampleRate = rate;
                r.bitDepth = o.value ("bits", 32);
                r.dither = o.value ("dither", r.bitDepth < 32);
                r.mp3Kbps = o.value ("kbps", 320);
                r.format = String (o.value ("format", std::string ("wav")));
                const File f (String (o["file"].get<std::string>()));
                f.getParentDirectory().createDirectory();
                const bool ok = c.exportAudio (f, r, o.value ("stems", false));
                std::printf ("    %s: %d %s\n", f.getFileName().toRawUTF8(), (int) ok, c.message.toRawUTF8());
            }
        std::fflush (stdout);
    }
}
