/*
    kf::ui's system clipboard on the Mac - see Ui.h. The general pasteboard's
    string, as JUCE's SystemClipboard (juce_Windowing_mac.mm): declared with
    no owner, then set; read back as UTF-8.
*/

#include "Ui.h"

#import <AppKit/AppKit.h>

namespace kf::ui
{
namespace
{
struct MacClipboard : Clipboard
{
    void copyText (const String& t) override
    {
        @autoreleasepool
        {
            NSPasteboard* pb = [NSPasteboard generalPasteboard];
            [pb declareTypes: @[ NSPasteboardTypeString ] owner: nil];
            NSString* s = [NSString stringWithUTF8String: t.toRawUTF8()];
            [pb setString: (s != nil ? s : @"") forType: NSPasteboardTypeString];
        }
    }

    String text() override
    {
        @autoreleasepool
        {
            NSString* s = [[NSPasteboard generalPasteboard] stringForType: NSPasteboardTypeString];
            return s != nil ? String::fromUTF8 ([s UTF8String]) : String();
        }
    }
};
} // namespace

Clipboard& systemClipboard()
{
    static MacClipboard c;
    return c;
}
} // namespace kf::ui
