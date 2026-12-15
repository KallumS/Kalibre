/*
    kf::ui::Video - a film shown by the system, in a view of its own (decision
    0199, layer 6, piece 6), in place of JUCE's video component.
    docs/framework/video.md explains it.

    The Mac's own: AVFoundation's AVPlayer, its picture an AVPlayerLayer in
    the view the system draws (a kf::ui::NativeChild), as JUCE's
    video component made it on the Mac (its layer, not AVKit's controls): the
    same open, play, stop, position (sought to the frame, no tolerance),
    length, size and volume, and at its end stopped and put back at the start,
    as JUCE's. Windows keeps JUCE's video component for now (DirectShow with
    Media Foundation's renderer, docs/framework/video.md says what's left);
    Linux has none, as JUCE has none: available() is false there and every
    call does nothing.

    On the message thread. No JUCE.
*/
#pragma once

#include "Files.h"
#include "NativeChild.h"
#include "Text.h"

#include <cstdint>
#include <memory>
#include <optional>

namespace kf::ui
{
class Video : public NativeChild
{
public:
    Video();
    ~Video() override;

    // Whether this system shows films here (the Mac).
    static bool available();

    // As JUCE's: a file the system can't make anything of says so; one it
    // can open but not play shows nothing, length 0.
    Result load (const File&);
    void close();
    bool isOpen() const;
    File getFile() const;

    void play();
    void stop();
    bool isPlaying() const;   // as JUCE's: its rate isn't 0

    void setPosition (double seconds);   // to the frame
    double getPosition() const;
    double getDuration() const;           // 0 until the system has read it
    struct Size { int width = 0, height = 0; bool isEmpty() const { return width <= 0 || height <= 0; } };
    Size getNativeSize() const;           // empty until the system has read it

    void setVolume (float);               // 0 to 1
    float getVolume() const;

    // The colour (0xAARRGGBB) at the middle of the picture the player has now,
    // as the system decoded it; none before the first (tests).
    std::optional<uint32_t> colourShown();

    struct Player;

private:
    std::unique_ptr<Player> player;
};
} // namespace kf::ui
