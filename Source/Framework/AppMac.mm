// kf::app on the Mac (decision 0199, layer 7, piece 7): NSApplication and its
// delegate, and kf's messages on a run-loop source of the main thread's, as
// JUCE's juce_MessageManager_mac.mm and juce_MessageQueue_mac.h, step for step.
// Built with ARC. docs/framework/app.md.
#include "App.h"

#import <AppKit/AppKit.h>

#include <utility>
#include <atomic>
#include <chrono>

namespace
{
CFRunLoopRef runLoop = nullptr;
CFRunLoopSourceRef source = nullptr;
std::atomic<bool> stopped { false };   // JUCE's quitMessagePosted, the Mac's

NSString* ns (const kf::String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()]; }
kf::String own (NSString* s) { return s != nil ? kf::String::fromUTF8 (s.UTF8String) : kf::String(); }

// A file's path as JUCE handed it on: unquoted, its quotes escaped, in quotes if it has a space.
kf::String quotedIfContainsSpaces (NSString* file)
{
    auto s = own (file).unquoted().replace ("\"", "\\\"");
    return s.containsChar (' ') ? s.quoted() : s;
}

// JUCE's MessageQueue::runLoopCallback: four messages, then the source told
// again if more wait, so the system's own events have their turn between.
bool deliverNext()
{
    auto next = kf::app::detail::pop();
    if (next == nullptr) return false;
    @autoreleasepool { kf::app::detail::runItem (*next); }
    return true;
}

void perform (void*)
{
    for (int i = 4; --i >= 0;)
        if (! deliverNext()) return;
    kf::app::system::wake();
}

void shutdownNSApp()
{
    [NSApp stop: nil];
    [NSEvent startPeriodicEventsAfterDelay: 0 withPeriod: 0.1];   // an event, so run sees the stop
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
- (NSApplicationTerminateReply) applicationShouldTerminate: (NSApplication*) app
{
    (void) app;
    if (auto* a = kf::app::current())
    {
        a->systemRequestedQuit();
        if (! kf::app::isQuitting()) return NSTerminateCancel;
    }
    return NSTerminateNow;
}
- (void) applicationWillTerminate: (NSNotification*) n
{
    (void) n;
    kf::app::detail::finish();   // JUCE's appWillTerminateByForce: the app shut down; AppKit ends the program
}
- (BOOL) application: (NSApplication*) app openFile: (NSString*) filename
{
    (void) app;
    if (auto* a = kf::app::current()) { a->anotherInstanceStarted (quotedIfContainsSpaces (filename)); return YES; }
    return NO;
}
- (void) application: (NSApplication*) app openFiles: (NSArray<NSString*>*) filenames
{
    (void) app;
    if (auto* a = kf::app::current())
    {
        kf::String files;
        for (NSString* f in filenames) files += (files.isEmpty() ? "" : " ") + quotedIfContainsSpaces (f);
        if (files.isNotEmpty()) a->anotherInstanceStarted (files);
    }
}
- (void) getUrl: (NSAppleEventDescriptor*) event withReplyEvent: (NSAppleEventDescriptor*) reply
{
    (void) reply;
    if (auto* a = kf::app::current())
        a->anotherInstanceStarted (quotedIfContainsSpaces ([[event paramDescriptorForKeyword: keyDirectObject] stringValue]));
}
- (void) broadcastMessageCallback: (NSNotification*) n
{
    NSString* message = (NSString*) [n.userInfo valueForKey: @"message"];
    kf::app::detail::handOn (own (message));
}
@end

namespace
{
KfAppDelegate* delegate = nil;

// Quit asked from another thread: the message thread stops the loop, as JUCE's QuitCallback.
struct StopItem final : kf::app::detail::Item
{
    void run() override { kf::app::system::stop(); }
};
}

namespace kf::app
{
void system::start (int, const char*[])
{
    // Started once: a second start changes nothing, as JUCE's ScopedJuceInitialiser_GUI
    // (numScopedInitInstances), so a test on Kalibre's own loop needn't know who began it.
    static bool started = false;
    if (std::exchange (started, true)) return;
    @autoreleasepool { [NSApplication sharedApplication]; }
    runLoop = CFRunLoopGetMain();
    CFRunLoopSourceContext context {};
    context.perform = perform;
    source = CFRunLoopSourceCreate (kCFAllocatorDefault, 1, &context);
    CFRunLoopAddSource (runLoop, source, kCFRunLoopCommonModes);
    delegate = [[KfAppDelegate alloc] init];
    [NSApp setDelegate: delegate];
}

String system::commandLine (int argc, const char* argv[]) { return joinedArguments (argc, argv); }

void system::wake()
{
    if (source == nullptr) return;
    CFRunLoopSourceSignal (source);
    CFRunLoopWakeUp (runLoop);
}

void system::runUntilQuit()
{
    if (stopped) return;
    @autoreleasepool { [NSApp run]; }
}

void system::runFor (int milliseconds)
{
    const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds (milliseconds);
    while (! stopped)
    {
        @autoreleasepool
        {
            const auto remaining = std::chrono::duration<double> (end - std::chrono::steady_clock::now()).count();
            if (remaining <= 0) break;
            CFRunLoopRunInMode (kCFRunLoopDefaultMode, remaining < 1.0 ? remaining : 1.0, true);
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
    if (system::loop().isMessageThread())
    {
        if (! stopped.exchange (true)) shutdownNSApp();
        return;
    }
    if (detail::push (std::make_shared<StopItem>())) wake();
}

void system::unstop()
{
    stopped = false;
    [NSEvent stopPeriodicEvents];
}

bool system::watch (int, std::function<void (int)>) { return false; }

void setDockIconVisible (bool isVisible)
{
    ProcessSerialNumber psn { 0, kCurrentProcess };
   #pragma clang diagnostic push
   #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    TransformProcessType (&psn, isVisible ? kProcessTransformToForegroundApplication : kProcessTransformToUIElementApplication);
   #pragma clang diagnostic pop
}
void system::unwatch (int) {}

void detail::broadcast (const String& message)
{
    [[NSDistributedNotificationCenter defaultCenter] postNotificationName: ns (broadcastName())
                                                                   object: nil
                                                                 userInfo: @{ @"message": ns (message) }
                                                       deliverImmediately: YES];
}

void detail::listenForBroadcasts()
{
    [[NSDistributedNotificationCenter defaultCenter] addObserver: delegate
                                                        selector: @selector (broadcastMessageCallback:)
                                                            name: ns (broadcastName())
                                                          object: nil
                                              suspensionBehavior: NSNotificationSuspensionBehaviorDeliverImmediately];
}
} // namespace kf::app
