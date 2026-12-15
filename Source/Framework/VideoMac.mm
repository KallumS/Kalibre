// kf::ui::Video on the Mac: AVFoundation's AVPlayer, its picture an AVPlayerLayer
// that is the layer of the NativeChild's view (a layer-hosting view, as JUCE's
// video component made it). Video.h, docs/framework/video.md (0199 layer 6).
#include "Video.h"

#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>
#import <CoreVideo/CoreVideo.h>

namespace kf::ui
{
struct Video::Player
{
    AVPlayerLayer* layer = nil;
    AVPlayerItemVideoOutput* output = nil;   // what's decoded, for colourShown
    id endObserver = nil;
    File file;
    std::optional<uint32_t> lastColour;

    AVPlayer* player() const { return [layer player]; }

    void forgetEnd()
    {
        if (endObserver != nil) [[NSNotificationCenter defaultCenter] removeObserver: endObserver];
        endObserver = nil;
    }
};

bool Video::available() { return true; }

Video::Video() : player (std::make_unique<Player>())
{
    player->layer = [[AVPlayerLayer alloc] init];
    NSView* v = (__bridge NSView*) handle();
    // The layer is the view's own (set before wantsLayer: a layer-hosting view), so it's
    // always the view's size; drawn to fit, its shape kept (the layer's own gravity).
    [v setLayer: player->layer];
    [v setWantsLayer: YES];
}

Video::~Video()
{
    close();
    NSView* v = (__bridge NSView*) handle();
    [v setLayer: nil];
    player->layer = nil;
}

Result Video::load (const File& f)
{
    const auto path = f.getFullPathName();
    if (path.isEmpty()) return Result::fail ("Couldn't open movie");   // JUCE's words
    NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: path.toRawUTF8()]];
    if (url == nil) return Result::fail ("Couldn't open movie");
    close();
    AVPlayer* p = [AVPlayer playerWithURL: url];
    if (p == nil) return Result::fail ("Couldn't open movie");
    player->output = [[AVPlayerItemVideoOutput alloc] initWithPixelBufferAttributes:
                         @{ (__bridge NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA) }];
    [[p currentItem] addOutput: player->output];
    [player->layer setPlayer: p];
    // At its end: stopped and back at the start, as JUCE's.
    Player* self = player.get();
    player->endObserver = [[NSNotificationCenter defaultCenter] addObserverForName: AVPlayerItemDidPlayToEndTimeNotification
                                                                            object: [p currentItem]
                                                                             queue: [NSOperationQueue mainQueue]
                                                                        usingBlock: ^(NSNotification*)
                                                                        {
                                                                            if (auto* q = self->player())
                                                                            {
                                                                                [q pause];
                                                                                [q seekToTime: kCMTimeZero toleranceBefore: kCMTimeZero toleranceAfter: kCMTimeZero];
                                                                            }
                                                                        }];
    player->file = f;
    return Result::ok();
}

void Video::close()
{
    stop();
    player->forgetEnd();
    if (auto* p = player->player())
        if (player->output != nil) [[p currentItem] removeOutput: player->output];
    player->output = nil;
    [player->layer setPlayer: nil];
    player->file = File();
    player->lastColour.reset();
}

bool Video::isOpen() const { return player->player() != nil; }
File Video::getFile() const { return player->file; }

void Video::play()
{
    if (auto* p = player->player()) { [p play]; [p setRate: 1.0f]; }
}

void Video::stop() { [player->player() pause]; }

bool Video::isPlaying() const
{
    auto* p = player->player();
    return p != nil && [p rate] != 0.0f;
}

void Video::setPosition (double seconds)
{
    if (auto* p = player->player())
    {
        // As JUCE's: in hundred-thousandths of a second, to the frame.
        const CMTime t = { (CMTimeValue) (100000.0 * seconds), (CMTimeScale) 100000, kCMTimeFlags_Valid, 0 };
        [p seekToTime: t toleranceBefore: kCMTimeZero toleranceAfter: kCMTimeZero];
    }
}

static double toSeconds (const CMTime& t) { return t.timescale != 0 ? (double) t.value / (double) t.timescale : 0.0; }

double Video::getPosition() const
{
    auto* p = player->player();
    return p != nil ? toSeconds ([p currentTime]) : 0.0;
}

double Video::getDuration() const
{
    auto* p = player->player();
    return p != nil ? toSeconds ([[p currentItem] duration]) : 0.0;
}

Video::Size Video::getNativeSize() const
{
    if (auto* p = player->player())
    {
        const auto s = [[p currentItem] presentationSize];
        return { (int) s.width, (int) s.height };
    }
    return {};
}

void Video::setVolume (float v) { [player->player() setVolume: v]; }

float Video::getVolume() const
{
    auto* p = player->player();
    return p != nil ? [p volume] : 0.0f;
}

std::optional<uint32_t> Video::colourShown()
{
    auto* p = player->player();
    if (p == nil || player->output == nil) return player->lastColour;
    const CMTime now = [[p currentItem] currentTime];
    if (! [player->output hasNewPixelBufferForItemTime: now]) return player->lastColour;
    CVPixelBufferRef buffer = [player->output copyPixelBufferForItemTime: now itemTimeForDisplay: nil];
    if (buffer == nullptr) return player->lastColour;
    CVPixelBufferLockBaseAddress (buffer, kCVPixelBufferLock_ReadOnly);
    const auto w = CVPixelBufferGetWidth (buffer), h = CVPixelBufferGetHeight (buffer);
    const auto* row = (const uint8_t*) CVPixelBufferGetBaseAddress (buffer) + CVPixelBufferGetBytesPerRow (buffer) * (h / 2);
    const auto* px = row + 4 * (w / 2);   // B, G, R, A
    player->lastColour = ((uint32_t) px[3] << 24) | ((uint32_t) px[2] << 16) | ((uint32_t) px[1] << 8) | (uint32_t) px[0];
    CVPixelBufferUnlockBaseAddress (buffer, kCVPixelBufferLock_ReadOnly);
    CVPixelBufferRelease (buffer);
    return player->lastColour;
}

} // namespace kf::ui
