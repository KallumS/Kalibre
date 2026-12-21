/*
    kf::ui's system clipboard on the Mac - see Ui.h. The general pasteboard's
    plain text: Kalibre's words put there (the pasteboard's other kinds cleared
    first, so a paste elsewhere takes these), and read back as UTF-8.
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
            NSPasteboard* board = [NSPasteboard generalPasteboard];
            [board declareTypes: @[ NSPasteboardTypeString ] owner: nil];
            NSString* words = [NSString stringWithUTF8String: t.toRawUTF8()];
            [board setString: (words != nil ? words : @"") forType: NSPasteboardTypeString];
        }
    }

    String text() override
    {
        @autoreleasepool
        {
            NSString* words = [[NSPasteboard generalPasteboard] stringForType: NSPasteboardTypeString];
            return words != nil ? String::fromUTF8 ([words UTF8String]) : String();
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
