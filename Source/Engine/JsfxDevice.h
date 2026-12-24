/*
    JsfxDevice - the family's JSFX, built into Kalibre as devices (decision 0066):
    Midi Evolver, Transient Shuffler, Reese Basser, Reverberator,
    Instrument Creator, Midular, MIDI Production Center and AutoCC (0147),
    each the very file REAPER runs (Engines/jsfx/, carried
    inside the app), run by ysfx (REAPER's EEL2 engine), with its own @gfx
    window as its window in the rack.

    Adapted from the wrapper the repos' plugin branches share
    (plugin/source/JsfxPlugin.cpp in Reverberator, Reese Basser and Instrument
    Creator): one host parameter per slider, so automation and last-touched
    work; the sliders and the JSFX's own @serialize data saved with the
    project. What differs per JSFX (its name, kind, window) is a JsfxSpec
    here, not a build of its own; and MIDI the JSFX sends goes on, so Midi
    Evolver plays the instrument after it.
*/

#pragma once

#include "AudioBuffer.h"
#include "Model.h"
#include "DeviceInstance.h"
#include "Text.h"


#include <memory>
#include <vector>

struct ysfx_s;   // ysfx.h's effect

namespace kal
{

struct JsfxSpec
{
    const char* id;          // "reese-basser": the identifier is "jsfx:" + this
    const char* name;        // "Reese Basser"
    const char* file;        // in Engines/jsfx/
    DeviceRole role;
    double tailSeconds;
    int minWidth, minHeight; // the window's least size
    std::uint32_t background; // behind the window while it draws
    const char* about;       // a line for the menu's tip
    // Its window draws its own controls for its sliders (the Drawers): REAPER's slider
    // panel would only repeat them, so Kalibre folds it away to start with (0154).
    bool ownControls = false;
    // Left out of blocks while it has nothing to play, as a plug-in is (0202, UAT 23 December): only
    // for those the resting tests have shown to sound the same to the bit afterwards. Not Filter
    // Drawer (0.0000000000000002 out for its first 344 samples) nor Reverberator (its silence is
    // never still, by a hundred-thousandth of nothing): the musician's to say. Not those that can
    // play by themselves, nor Legato Creator, told of its notes past Kalibre.
    bool rests = false;
};

const std::vector<JsfxSpec>& jsfxDevices();
PluginRef jsfxRef (const JsfxSpec&);

// A JSFX's shared memory (gmem), as REAPER's gmem_read and gmem_write see it
// (decision 0093): a slot of the memory named `name`, made if need be;
// nullptr while no JSFX using that name is open. Midular's and MIDI
// Production Center's own scripts hand phrases over through it.
double* jsfxGmem (const kf::String& name, unsigned int index);
// The JSFX a device is ("midular"), or empty if it isn't one.
kf::String jsfxIdOf (DeviceInstance&);
// A JSFX parameter in its slider's own units, as REAPER's TrackFX_GetParam and
// TrackFX_SetParam take them. False if it isn't a JSFX's slider.
bool jsfxSliderValue (kf::audio::Parameter&, double& value, double& min, double& max);
bool setJsfxSlider (kf::audio::Parameter&, double value);
// What a JSFX exports to the song (REAPER's export_buffer_to_project, as
// Transient Shuffler's Print does), handed to the message thread (0094).
using JsfxExport = std::function<void (DeviceInstance&, const kf::audio::Buffer<float>&, double sampleRate)>;
void setJsfxExportHandler (JsfxExport);
// A hand on a JSFX's own window, taking hold (true) and letting go (false): what it changed is
// one undo step (UAT 23 December). The script's sliders are told of after they've moved, and
// some move by themselves, so they don't say what a hand did.
using JsfxHand = std::function<void (DeviceInstance&, bool down)>;
void setJsfxHandHandler (JsfxHand);
bool jsfxTellingSliders();   // a gesture heard now is a script's sliders being told of (message thread)

// Which track a JSFX is on, and where in its chain, as REAPER's get_host_placement
// answers (decision 0153): Legato Creator's two halves find each other by it. Set by
// the engine on each sync; the track from 0, -1 the master. Not a JSFX: nothing.
void setJsfxPlacement (DeviceInstance&, int track, int chain);
int jsfxPlacement (DeviceInstance&);   // tests; -100 when it isn't a JSFX
// Why a JSFX didn't load or compile, or empty when it did (or it isn't one).
kf::String jsfxLoadError (DeviceInstance&);
// One of a JSFX's own variables, for the tests to look inside it.
double jsfxVariable (DeviceInstance&, const char* name);
double jsfxMemory (DeviceInstance&, unsigned int address);
// The effect ysfx runs (tests: to give a view of its drawing); null for no JSFX.
ysfx_s* jsfxEffect (DeviceInstance&);

// The JSFX a reference names, made; nullptr if it names none.
std::unique_ptr<DeviceInstance> makeJsfx (const PluginRef&);

// Instant Virtual Instrument, built in (decision 0067; InstantVirtualInstrument.cpp).
std::unique_ptr<DeviceInstance> makeInstantVirtualInstrument();
// Its own demo sound loaded, for the tests (and anyone wanting one to start from).
bool loadInstantVirtualInstrumentDemo (DeviceInstance&);
PluginRef instantVirtualInstrumentRef();

// ScaleView, built in (decision 0093; ScaleViewDevice.cpp): the scale, and the chord being played.
std::unique_ptr<DeviceInstance> makeScaleView();
PluginRef scaleViewRef();
// A ScaleView with nothing chosen yet set to the song's scale (Kalibre's root
// and scale are numbered as ScaleView's, 0133).
void startScaleViewOn (DeviceInstance&, int root, int scale);

} // namespace kal
