/*
    PluginPictures - a picture of each plug-in's window, shown in the browser
    under its name (decision 0138).

    Kept in Kalibre's library, Application Support/Kalibre/Plug-in Pictures,
    one PNG for each plug-in by its maker and name ("Xfer Records - Serum.png"),
    so its VST3, AU and CLAP share one picture, only as big as the browser
    shows it (0143). Taken three ways:

    - The Plug-in Manager's Take Pictures: every plug-in without one, in turn,
      opened in a window of its own, photographed once it has drawn, and
      closed (`Taker`).
    - The camera button on a plug-in's panel in the rack: the plug-in shown
      at its own size for a moment, photographed, and put back.
    - Tests, straight through `keep`.

    The picture is what's on the screen (`grab`): a plug-in's window is a
    native view Kalibre doesn't draw, so it's read back from the screen
    through each system's own call (PluginPicturesMac.mm, PluginPicturesWin.cpp,
    PluginPicturesLinux.cpp); where that gives nothing, Kalibre draws the
    window itself (its own devices, the tests).
*/

#pragma once

#include "Messages.h"
#include "DeviceInstance.h"
#include "PluginManager.h"
#include "Files.h"
#include "Image.h"   // kf::draw::Image: the pictures are Kalibre's own (0199 layer 7, piece 6, step 7)

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace kal { class PluginWindow; }

namespace kal::pictures
{

// Where they're kept. Tests give another folder.
kf::File folder();
void setFolder (const kf::File&);

// A plug-in's picture's file, whether there is one or not.
kf::File fileFor (const kf::String& name, const kf::String& maker);
kf::File fileFor (const kf::plugins::Description&);

bool has (const kf::plugins::Description&);
// The picture, read once and kept; a null Image when there's none.
kf::draw::Image of (const kf::plugins::Description&);
// The size a picture is kept at: what the browser shows it at, at twice the
// screen's resolution (a picture is four rows tall there), no bigger (0143).
inline constexpr int widest = 600, tallest = 280;
// Writes it (made smaller to fit widest by tallest, its shape kept), and the browser shows it at once.
bool keep (const kf::draw::Image&, const kf::plugins::Description&);
// Told when a picture is kept or forgotten.
kf::ChangeBroadcaster& changes();
// Lets go of every picture held in memory (0144): the browser does when the
// pictures it showed aren't on screen any more (a heading folded, a search, the
// tab or the browser shut). Those shown again are read again, quickly.
void letGo();
size_t held();   // how many are in memory (tests)

// What's on the screen where `c` is: a plug-in's window and every native view
// in it. Falls back to Kalibre drawing `c` itself when the screen can't be read.
kf::draw::Image grab (juce::Component& c);
// The system's own reading of the screen: a null Image when it can't.
kf::draw::Image grabNative (juce::Component& c);
// What's on the screen where a view of Kalibre's own is (a device's panel in a
// window of Kalibre's own), the same way; drawn by Kalibre when it can't be read.
kf::draw::Image grab (kf::ui::View&);
// The system's reading of an area (in points) of a window's native view, the window that wide in points.
kf::draw::Image grabNativeIn (void* window, kf::draw::IntRect area, int windowWidth);
// The same of a view the system draws (kf::ui::NativeChild's handle): all of it.
kf::draw::Image grabNativeView (void* handle);
// One colour all over: the screen gave nothing worth keeping.
bool looksBlank (const kf::draw::Image&);

// A plug-in's window in a window of its own, for its picture.
class PictureWindow;

// Every plug-in in a list photographed in turn: made, its window opened, the
// picture taken once it has drawn, the window closed and the plug-in let go
// of, then the next. One that closes Kalibre is noted (`Skipped.txt`) and
// passed over the next time.
class Taker : private kf::Timer
{
public:
    Taker (PluginManager&, double sampleRate);
    ~Taker() override;

    struct Summary { int taken = 0, noWindow = 0, failed = 0, skipped = 0; std::vector<kf::String> problems; bool stopped = false; };
    using Progress = std::function<void (int done, int total, const kf::String& name)>;
    void start (std::vector<kf::plugins::Description>, Progress, std::function<void (const Summary&)> finished);
    void stop();
    bool busy() const { return stage != Stage::Idle; }

    // How long a plug-in is given to draw before its picture is taken.
    static inline int settleMs = 1500;
    // The plug-ins that closed Kalibre while being photographed: left out next time.
    static std::vector<kf::String> skipped();
    // The one being photographed when Kalibre last closed, by name; empty when none.
    // Read once, as Kalibre starts (the message line says so).
    static kf::String closedKalibre();
    // How long a plug-in is kept after its window has closed, before it's let go of.
    static inline int letGoAfterMs = 2000;
    // The window a plug-in is being photographed in, if one is open (tests).
    const PluginWindow* window() const;

private:
    PluginManager& plugins;
    double rate;
    std::vector<kf::plugins::Description> queue;
    int total = 0, done = 0;
    Summary summary;
    Progress onProgress;
    std::function<void (const Summary&)> onFinished;
    struct Current;
    std::unique_ptr<Current> current;
    // Plug-ins whose window has closed, let go of a while later (0138): on the Mac the
    // window's last pieces are released after the message that closed it, and a
    // plug-in deleted with its window crashed Kalibre there.
    struct Leaving { std::unique_ptr<DeviceInstance> instance; std::uint32_t at; };
    std::vector<Leaving> leaving;
    void letGo (std::unique_ptr<DeviceInstance>);
    void letGoOfOld (bool all);
    enum class Stage { Next, Shoot, Close, Idle } stage = Stage::Idle;

    void timerCallback() override;
    void next();
    void shoot();
    void close();
    void finish (bool stopped);
};

} // namespace kal::pictures
