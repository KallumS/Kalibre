// A short test film, made by the test itself (decision 0199, layer 6, piece 6): H.264 in a
// QuickTime file, each second its own colour (red, green, blue, ...), written with
// AVFoundation's AVAssetWriter. For "stage 6 (0199, layer 6): ...film..." in TestOwnLeftovers.cpp.
#import <AVFoundation/AVFoundation.h>
#import <CoreVideo/CoreVideo.h>

#include <cstdint>
#include <string>
#include <vector>

namespace kaltest
{
bool makeTestFilm (const std::string& path, int seconds, int framesPerSecond, int width, int height, const std::vector<uint32_t>& colours)
{
    @autoreleasepool
    {
        NSURL* url = [NSURL fileURLWithPath: [NSString stringWithUTF8String: path.c_str()]];
        [[NSFileManager defaultManager] removeItemAtURL: url error: nil];
        NSError* error = nil;
        AVAssetWriter* writer = [AVAssetWriter assetWriterWithURL: url fileType: AVFileTypeQuickTimeMovie error: &error];
        if (writer == nil) return false;
        NSDictionary* settings = @{ AVVideoCodecKey: AVVideoCodecTypeH264, AVVideoWidthKey: @(width), AVVideoHeightKey: @(height) };
        AVAssetWriterInput* input = [AVAssetWriterInput assetWriterInputWithMediaType: AVMediaTypeVideo outputSettings: settings];
        input.expectsMediaDataInRealTime = NO;
        NSDictionary* attributes = @{ (__bridge NSString*) kCVPixelBufferPixelFormatTypeKey: @(kCVPixelFormatType_32BGRA),
                                      (__bridge NSString*) kCVPixelBufferWidthKey: @(width), (__bridge NSString*) kCVPixelBufferHeightKey: @(height) };
        AVAssetWriterInputPixelBufferAdaptor* adaptor = [AVAssetWriterInputPixelBufferAdaptor assetWriterInputPixelBufferAdaptorWithAssetWriterInput: input
                                                                                                                       sourcePixelBufferAttributes: attributes];
        if (! [writer canAddInput: input]) return false;
        [writer addInput: input];
        if (! [writer startWriting]) return false;
        [writer startSessionAtSourceTime: kCMTimeZero];
        const int frames = seconds * framesPerSecond;
        for (int i = 0; i < frames; ++i)
        {
            while (! input.readyForMoreMediaData) [NSThread sleepForTimeInterval: 0.002];
            CVPixelBufferRef buffer = nullptr;
            if (CVPixelBufferPoolCreatePixelBuffer (nullptr, adaptor.pixelBufferPool, &buffer) != kCVReturnSuccess || buffer == nullptr) return false;
            CVPixelBufferLockBaseAddress (buffer, 0);
            const uint32_t argb = colours[(size_t) (i / framesPerSecond) % colours.size()];
            auto* base = (uint8_t*) CVPixelBufferGetBaseAddress (buffer);
            const auto stride = CVPixelBufferGetBytesPerRow (buffer);
            for (int y = 0; y < height; ++y)
                for (int x = 0; x < width; ++x)
                {
                    auto* p = base + (size_t) y * stride + (size_t) x * 4;
                    p[0] = (uint8_t) argb; p[1] = (uint8_t) (argb >> 8); p[2] = (uint8_t) (argb >> 16); p[3] = 255;
                }
            CVPixelBufferUnlockBaseAddress (buffer, 0);
            const bool ok = [adaptor appendPixelBuffer: buffer withPresentationTime: CMTimeMake (i, framesPerSecond)];
            CVPixelBufferRelease (buffer);
            if (! ok) return false;
        }
        [input markAsFinished];
        [writer endSessionAtSourceTime: CMTimeMake (frames, framesPerSecond)];
        dispatch_semaphore_t done = dispatch_semaphore_create (0);
        [writer finishWritingWithCompletionHandler: ^{ dispatch_semaphore_signal (done); }];
        dispatch_semaphore_wait (done, dispatch_time (DISPATCH_TIME_NOW, 20 * NSEC_PER_SEC));
        return writer.status == AVAssetWriterStatusCompleted;
    }
}
} // namespace kaltest
