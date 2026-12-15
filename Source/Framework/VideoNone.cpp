// kf::ui::Video where Kalibre has no film of its own: Linux (as JUCE has none) and,
// for now, Windows (the Video tab keeps JUCE's video component there). Every call does
// nothing. Video.h, docs/framework/video.md (0199 layer 6).
#include "Video.h"

namespace kf::ui
{
struct Video::Player {};

bool Video::available() { return false; }
Video::Video() : player (std::make_unique<Player>()) {}
Video::~Video() = default;
Result Video::load (const File&) { return Result::fail ("Films aren't shown on this system"); }
void Video::close() {}
bool Video::isOpen() const { return false; }
File Video::getFile() const { return {}; }
void Video::play() {}
void Video::stop() {}
bool Video::isPlaying() const { return false; }
void Video::setPosition (double) {}
double Video::getPosition() const { return 0.0; }
double Video::getDuration() const { return 0.0; }
Video::Size Video::getNativeSize() const { return {}; }
void Video::setVolume (float) {}
float Video::getVolume() const { return 0.0f; }
std::optional<uint32_t> Video::colourShown() { return std::nullopt; }
} // namespace kf::ui
