// The Mac's pasteboard kept while the clipboard tests use it (TestOwnSystem.cpp):
// every item and every type of it copied, put back afterwards, so what the
// musician had copied is there again.
#import <AppKit/AppKit.h>

#include <functional>

namespace kal::tests
{
std::function<void()> keepMacPasteboard()
{
    NSPasteboard* pb = [NSPasteboard generalPasteboard];
    NSMutableArray<NSPasteboardItem*>* kept = [NSMutableArray array];
    for (NSPasteboardItem* item in [pb pasteboardItems])
    {
        NSPasteboardItem* copy = [[NSPasteboardItem alloc] init];
        for (NSPasteboardType type in [item types])
            if (NSData* d = [item dataForType: type]) [copy setData: d forType: type];
        [kept addObject: copy];
    }
    return [kept]
    {
        NSPasteboard* board = [NSPasteboard generalPasteboard];
        [board clearContents];
        if ([kept count] > 0) [board writeObjects: kept];
    };
}
} // namespace kal::tests
