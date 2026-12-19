// Plug-ins apart, layer 5 (decision 0192, docs/framework/plugins-apart.md):
// a helper's playing thread joins Kalibre's audio workgroup on the Mac, so
// macOS schedules it as part of Kalibre's audio, as it does Kalibre's own
// audio threads (0078): the same deadline, the same fast cores.
//
// A workgroup belongs to one process, so the helper can't look it up itself:
// Kalibre offers it under a name of its own (a Mach service, found through
// the bootstrap server, as Chrome hands ports to its helpers), and the helper
// asks for it at Prepare. Off the Mac, nothing: every call says no.
#pragma once

#include "Text.h"

#include <juce_core/juce_core.h>

namespace kal::apartworkgroup
{
// Kalibre: the audio device whose workgroup helpers join, by name, when it
// isn't JUCE's own device for this process (which is looked for first).
// Empty: none. Any thread.
void setDevice (const kf::String& name);

// Kalibre: the name helpers ask at, offered from the first call on. Empty
// off the Mac, or if it couldn't be offered.
kf::String serviceName();
// Kalibre: moves on with every setDevice (a device started), so helpers ask again.
std::uint32_t version();

// The helper's control thread: asks Kalibre at that name and keeps what
// came. True when a workgroup came.
bool fetch (const kf::String& service);

// The helper's playing thread, before each block: joins the newest fetched
// workgroup when it changed (leaving the one before). True while in one.
bool joinNewest();

// Tests: the system's default output device's name (empty: none, or not the Mac).
kf::String defaultOutputDevice();
} // namespace kal::apartworkgroup
