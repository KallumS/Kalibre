// kf::app on the Mac (decision 0199, layer 7, piece 7; written again for Kalibre, 0201):
// NSApplication with Kalibre's delegate, and kf's messages on a source of the main run
// loop. Built with ARC. docs/framework/app.md.
#include "App.h"

#import <AppKit/AppKit.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <utility>

namespace
{
CFRunLoopRef mainLoop = nullptr;
CFRunLoopSourceRef messagesSource = nullptr;
std::atomic<bool> stopped { false };

NSString* ns (const kf::String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()]; }
kf::String own (NSString* s) { return s != nil ? kf::String::fromUTF8 (s.UTF8String) : kf::String(); }

// A file's path as it's handed to the app: its own quotes taken off and those inside
// escaped, then in quotes if it has a space.
kf::String asArgument (NSString* path)
{
    const auto p = own (path).unquoted().replace ("\"", "\\\"");
    return p.containsChar (' ') ? p.quoted() : p;
}

// The source's turn: up to four messages, each in its own autorelease pool; if all four
// ran, the source is told again, so the system's own events come between.
void runSomeMessages (void*)
{
    for (int i = 0; i < 4; ++i)
    {
        const auto next = kf::app::detail::pop();
        if (next == nullptr) return;
        @autoreleasepool { kf::app::detail::runItem (*next); }
    }
    kf::app::system::wake();
}

// NSApp's run returns once it sees the stop, at its next event: a timer's, made here.
void endRun()
{
    [NSApp stop: nil];
    [NSEvent startPeriodicEventsAfterDelay: 0 withPeriod: 0.1];
}
} // namespace

@interface KfAppDelegate : NSObject <NSApplicationDelegate>
@end

@implementation KfAppDelegate
- (void) applicationWillFinishLaunching: (NSNotification*) n
{
    (void) n;
    [[NSAppleEventManager sharedAppleEventManager] setEventHandler: self
                                                       andSelector: @selector (getUrl:withReplyEvent:)
                                                     forEventClass: kInternetEventClass
                                                        andEventID: kAEGetURL];
}
// Quit from the menu or the Dock: the app decides (Kalibre may ask to save first).
- (NSApplicationTerminateReply) applicationShouldTerminate: (NSApplication*) sender
{
    (void) sender;
    auto* app = kf::app::current();
    if (app == nullptr) return NSTerminateNow;
    app->systemRequestedQuit();
    return kf::app::isQuitting() ? NSTerminateNow : NSTerminateCancel;
}
// AppKit is ending the program itself: the app shut down first.
- (void) applicationWillTerminate: (NSNotification*) n
{
    (void) n;
    kf::app::detail::finish();
}
- (BOOL) application: (NSApplication*) sender openFile: (NSString*) path
{
    (void) sender;
    auto* app = kf::app::current();
    if (app == nullptr) return NO;
    app->anotherInstanceStarted (asArgument (path));
    return YES;
}
- (void) application: (NSApplication*) sender openFiles: (NSArray<NSString*>*) paths
{
    (void) sender;
    auto* app = kf::app::current();
    if (app == nullptr) return;
    kf::String line;
    for (NSString* p in paths) line += (line.isEmpty() ? "" : " ") + asArgument (p);
    if (line.isNotEmpty()) app->anotherInstanceStarted (line);
}
- (void) getUrl: (NSAppleEventDescriptor*) event withReplyEvent: (NSAppleEventDescriptor*) reply
{
    (void) reply;
    if (auto* app = kf::app::current())
        app->anotherInstanceStarted (asArgument ([[event paramDescriptorForKeyword: keyDirectObject] stringValue]));
}
// A second copy's command line.
- (void) broadcastMessageCallback: (NSNotification*) n
{
    kf::app::detail::handOn (own ((NSString*) [n.userInfo valueForKey: @"message"]));
}
@end

namespace
{
KfAppDelegate* appDelegate = nil;

// Quit asked from another thread: the stop made on the message thread, after what waits.
struct StopHere final : kf::app::detail::Item
{
    void run() override { kf::app::system::stop(); }
};
} // namespace

namespace kf::app
{
void system::start (int, const char*[])
{
    // Once: a second start changes nothing, so a test needn't know who began the loop.
    static bool started = false;
    if (std::exchange (started, true)) return;
    @autoreleasepool { [NSApplication sharedApplication]; }
    mainLoop = CFRunLoopGetMain();
    CFRunLoopSourceContext context {};
    context.perform = runSomeMessages;
    messagesSource = CFRunLoopSourceCreate (kCFAllocatorDefault, 1, &context);
    CFRunLoopAddSource (mainLoop, messagesSource, kCFRunLoopCommonModes);
    appDelegate = [[KfAppDelegate alloc] init];
    [NSApp setDelegate: appDelegate];
}

String system::commandLine (int argc, const char* argv[]) { return joinedArguments (argc, argv); }

bool system::messageOpen() { return NSApp != nil && [NSApp modalWindow] != nil; }

void system::wake()
{
    if (messagesSource == nullptr) return;
    CFRunLoopSourceSignal (messagesSource);
    CFRunLoopWakeUp (mainLoop);
}

void system::runUntilQuit()
{
    if (stopped) return;
    @autoreleasepool { [NSApp run]; }
}

void system::runFor (int milliseconds)
{
    using clock = std::chrono::steady_clock;
    const auto until = clock::now() + std::chrono::milliseconds (milliseconds);
    while (! stopped)
    {
        @autoreleasepool
        {
            const double left = std::chrono::duration<double> (until - clock::now()).count();
            if (left <= 0) break;
            CFRunLoopRunInMode (kCFRunLoopDefaultMode, std::min (left, 1.0), true);
            // And one of the window's events, if one is waiting.
            if (NSEvent* e = [NSApp nextEventMatchingMask: NSEventMaskAny
                                                untilDate: [NSDate dateWithTimeIntervalSinceNow: 0.001]
                                                   inMode: NSDefaultRunLoopMode
                                                  dequeue: YES])
                [NSApp sendEvent: e];
        }
    }
}

void system::stop()
{
    if (! system::loop().isMessageThread())
    {
        if (detail::push (std::make_shared<StopHere>())) wake();
        return;
    }
    if (! stopped.exchange (true)) endRun();
}

void system::unstop()
{
    stopped = false;
    [NSEvent stopPeriodicEvents];
}

bool system::watch (int, std::function<void (int)>) { return false; }
void system::unwatch (int) {}

void setDockIconVisible (bool visible)
{
    ProcessSerialNumber me { 0, kCurrentProcess };
   #pragma clang diagnostic push
   #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    TransformProcessType (&me, visible ? kProcessTransformToForegroundApplication : kProcessTransformToUIElementApplication);
   #pragma clang diagnostic pop
}

// A second copy to the first: a notification every copy can hear, named after the lock.
void detail::broadcast (const String& message)
{
    [[NSDistributedNotificationCenter defaultCenter] postNotificationName: ns (broadcastName())
                                                                   object: nil
                                                                 userInfo: @{ @"message": ns (message) }
                                                       deliverImmediately: YES];
}

void detail::listenForBroadcasts()
{
    [[NSDistributedNotificationCenter defaultCenter] addObserver: appDelegate
                                                        selector: @selector (broadcastMessageCallback:)
                                                            name: ns (broadcastName())
                                                          object: nil
                                              suspensionBehavior: NSNotificationSuspensionBehaviorDeliverImmediately];
}
} // namespace kf::app
