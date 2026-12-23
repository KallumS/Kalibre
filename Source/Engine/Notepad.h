/*
    Notepad - words kept with a track (decision 0216): the musician's ask, a device to
    type notes into that are there again when the song's opened.

    An effect that does nothing to the sound: it comes out as it went in, and the
    device rests (0202), so one costs nothing. Its words are its settings, so they're
    kept with the song, a preset, a track preset and a copy of the track, as any
    device's are. Typed into, it says its settings changed: the song's Edited.

    The words are the message thread's; the audio thread never looks at them.
*/

#pragma once

#include "Model.h"
#include "Processor.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace kal
{
class DeviceInstance;

PluginRef notepadRef();
std::unique_ptr<DeviceInstance> makeNotepad();

class NotepadDevice : public kf::audio::Processor
{
public:
    NotepadDevice();

    const kf::String& words() const noexcept { return text; }
    // Written by hand (its panel): the song's Edited.
    void write (const kf::String&);
    // Counts each time its words are others, for the panel to see.
    int changes() const noexcept { return changeCount; }

    kf::String getName() const override { return "Notepad"; }
    Description describe() const override { return { "Kalibre", "notepad", "Tools", false, "Notepad" }; }
    void processBlock (kf::audio::Buffer<float>&, kf::midi::Buffer&) override {}   // as it came
    bool mayRest() const override { return true; }
    std::vector<std::uint8_t> getState() const override;
    void setState (const std::uint8_t* data, std::size_t size) override;

private:
    kf::String text;
    int changeCount = 0;
};

} // namespace kal
