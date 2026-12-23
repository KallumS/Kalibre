/*
    OwnFilePanelsMac.mm: the Mac's own Open and Save panels, made by Kalibre
    (stage 6, 0199 layer 5): its title (and, opening, its message), the
    kinds of file it shows, files or folders, several, aliases resolved, new
    folders when saving or choosing a folder, where it starts and the name
    suggested, at the modal panels' level; a file of another kind greyed, a
    folder (not a package) still opened into. Shown with
    beginWithCompletionHandler, after the call that asked for it.
    FilePanelsMac.mm still places it near the top of the screen.

    The message thread only. ARC.
*/

#include "FilePanel.h"
#include "Messages.h"

#import <AppKit/AppKit.h>

#include <functional>
#include <string>
#include <vector>

// Declared for Kalibre in Uikf.h; again here, so this file needs nothing else of Kalibre.
namespace kal::uikf
{
std::vector<kf::String> describeMacPanel (const kf::ui::FilePanel&);
bool macPanelEnables (const kf::ui::FilePanel&, const kf::File&);
void showMacPanel (const kf::ui::FilePanel&, std::function<void (const kf::ui::FilePanel::Chosen&)>);
void frontMacPanel();
}

namespace
{
// "*.wav;*.aif" (or with , and :): each pattern, trimmed.
std::vector<kf::String> patternsOf (const kf::ui::FilePanel& p)
{
    std::vector<kf::String> out;
    std::string s (p.patterns.toRawUTF8());
    for (auto& c : s) if (c == ',' || c == ':') c = ';';
    size_t from = 0;
    while (from <= s.size())
    {
        const auto to = s.find (';', from);
        const auto piece = kf::String (s.substr (from, to == std::string::npos ? std::string::npos : to - from).c_str()).trim();
        if (piece.isNotEmpty()) out.push_back (piece);
        if (to == std::string::npos) break;
        from = to + 1;
    }
    return out;
}

// The extensions the panel allows: nil (any) for none or "*".
NSArray<NSString*>* typesOf (const std::vector<kf::String>& patterns)
{
    if (patterns.empty()) return nil;
    NSMutableArray<NSString*>* types = [NSMutableArray array];
    for (auto& f : patterns)
    {
        std::string t (f.toRawUTF8());
        if (t.rfind ("*.", 0) == 0) t = t.substr (2);
        if (t == "*") return nil;
        [types addObject: [NSString stringWithUTF8String: t.c_str()]];
    }
    return types;
}

bool enables (const std::vector<kf::String>& patterns, const kf::File& f)
{
    for (auto& w : patterns)
        if (kf::matchesWildcard (f.getFileName(), w, true)) return true;
    return f.isDirectory() && ! [[NSWorkspace sharedWorkspace] isFilePackageAtPath: [NSString stringWithUTF8String: f.getFullPathName().toRawUTF8()]];
}
} // namespace

@interface KalibrePanelDelegate : NSObject <NSOpenSavePanelDelegate>
@property (nonatomic) std::vector<kf::String> patterns;
@end

@implementation KalibrePanelDelegate
- (BOOL) panel: (id) sender shouldEnableURL: (NSURL*) url
{
    (void) sender;
    return enables (self.patterns, kf::File (kf::String (url.path.UTF8String)));
}
@end

namespace kal::uikf
{
namespace
{
NSSavePanel* make (const kf::ui::FilePanel& p, KalibrePanelDelegate* delegate)
{
    using Kind = kf::ui::FilePanel::Kind;
    const bool save = p.kind == Kind::save, folders = p.kind == Kind::folder;
    NSSavePanel* panel = save ? [NSSavePanel savePanel] : [NSOpenPanel openPanel];
    delegate.patterns = patternsOf (p);
    panel.delegate = delegate;
    NSString* title = [NSString stringWithUTF8String: p.title.toRawUTF8()];
    panel.title = title;
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    panel.allowedFileTypes = typesOf (delegate.patterns);
    #pragma clang diagnostic pop
    if (! save)
    {
        auto* open = (NSOpenPanel*) panel;
        open.canChooseDirectories = folders;
        open.canChooseFiles = ! folders;
        open.allowsMultipleSelection = p.several;
        open.resolvesAliases = YES;
        open.message = title;
    }
    if (save || folders) panel.canCreateDirectories = YES;
    panel.level = NSModalPanelWindowLevel;
    // Where it starts: a folder, or (a file) its folder and its name.
    kf::String in, name;
    if (p.start.isDirectory()) in = p.start.getFullPathName();
    else
    {
        in = p.start.getParentDirectory().getFullPathName();
        name = p.start.getFileName();
    }
    panel.directoryURL = [NSURL fileURLWithPath: [NSString stringWithUTF8String: in.toRawUTF8()] isDirectory: YES];
    panel.nameFieldStringValue = [NSString stringWithUTF8String: name.toRawUTF8()];
    return panel;
}

// The one on the screen now, for a press in Kalibre's windows to bring forward.
NSSavePanel* __weak shown = nil;
} // namespace

std::vector<kf::String> describeMacPanel (const kf::ui::FilePanel& p)
{
    KalibrePanelDelegate* delegate = [[KalibrePanelDelegate alloc] init];
    NSSavePanel* panel = make (p, delegate);
    const bool open = [panel isKindOfClass: [NSOpenPanel class]];
    auto text = [] (NSString* s) { return kf::String (s != nil ? s.UTF8String : ""); };
    std::vector<kf::String> out;
    out.push_back (open ? "open" : "save");
    out.push_back ("title: " + text (panel.title));
    if (open) out.push_back ("message: " + text (panel.message));
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Wdeprecated-declarations"
    NSArray<NSString*>* types = panel.allowedFileTypes;
    #pragma clang diagnostic pop
    out.push_back ("types: " + (types == nil ? kf::String ("any") : text ([types componentsJoinedByString: @" "])));
    if (open)
    {
        auto* o = (NSOpenPanel*) panel;
        if (o.canChooseFiles) out.push_back ("files");
        if (o.canChooseDirectories) out.push_back ("folders");
        if (o.allowsMultipleSelection) out.push_back ("several");
    }
    if (panel.canCreateDirectories) out.push_back ("new folders");
    if (open && ((NSOpenPanel*) panel).resolvesAliases) out.push_back ("resolves aliases");
    out.push_back ("in: " + text (panel.directoryURL.path));
    if (! open) out.push_back ("name: " + text (panel.nameFieldStringValue));   // an Open panel has no name field
    out.push_back (panel.level == NSModalPanelWindowLevel ? "level: modal panel" : "level: other");
    return out;
}

bool macPanelEnables (const kf::ui::FilePanel& p, const kf::File& f)
{
    return enables (patternsOf (p), f);
}

void showMacPanel (const kf::ui::FilePanel& p, std::function<void (const kf::ui::FilePanel::Chosen&)> answer)
{
    // After the call that asked for it, not inside it.
    kf::messages::post ([p, answer = std::move (answer)]
    {
        KalibrePanelDelegate* delegate = [[KalibrePanelDelegate alloc] init];
        NSSavePanel* panel = make (p, delegate);
        // What may be opened is Kalibre's own rule alone, by the file's ending (its delegate). Told the
        // endings as well, the Mac looks each file's type up in lists of its own, and a song saved a
        // moment before was greyed out once (UAT 23 December).
        #pragma clang diagnostic push
        #pragma clang diagnostic ignored "-Wdeprecated-declarations"
        if (p.kind == kf::ui::FilePanel::Kind::open && ! delegate.patterns.empty()) panel.allowedFileTypes = nil;
        #pragma clang diagnostic pop
        shown = panel;
        [panel beginWithCompletionHandler: ^(NSInteger result)
        {
            (void) delegate;   // kept while the panel's open: its delegate is weak
            kf::ui::FilePanel::Chosen chosen;
            if (result == NSModalResponseOK)
            {
                if ([panel isKindOfClass: [NSOpenPanel class]])
                {
                    for (NSURL* url in ((NSOpenPanel*) panel).URLs)
                        if (url.path != nil) chosen.files.push_back (kf::File (kf::String (url.path.UTF8String)));
                }
                else if (panel.URL.path != nil)
                    chosen.files.push_back (kf::File (kf::String (panel.URL.path.UTF8String)));
            }
            panel.delegate = nil;
            if (answer) answer (chosen);
        }];
    });
}

void frontMacPanel()
{
    if (NSSavePanel* p = shown) [p makeKeyAndOrderFront: nil];
}
} // namespace kal::uikf
