#include "Ui.h"
#include "Motion.h"
#include "GpuView.h"

#include <set>

#include <algorithm>
#include <cwctype>
#include <functional>

namespace kf::ui
{

bool Modifiers::isPopupMenu() const
{
   #if defined (__APPLE__)
    return (flags & (rightButton | ctrl)) != 0;
   #else
    return (flags & rightButton) != 0;
   #endif
}

namespace
{
char32_t lower (char32_t c) { return (char32_t) std::towlower ((wint_t) c); }
char32_t upper (char32_t c) { return (char32_t) std::towupper ((wint_t) c); }
bool letterOrDigit (char32_t c) { return std::iswalnum ((wint_t) c) != 0; }

// The word anywhere in the text, case ignored, with no letter or digit just before or after it.
bool hasWord (const std::u32string& text, const std::u32string& word)
{
    if (word.empty() || word.size() > text.size()) return false;
    for (size_t i = 0; i + word.size() <= text.size(); ++i)
    {
        bool same = true;
        for (size_t j = 0; j < word.size() && same; ++j)
            same = lower (text[i + j]) == lower (word[j]);
        if (same && (i == 0 || ! letterOrDigit (text[i - 1]))
                 && (i + word.size() == text.size() || ! letterOrDigit (text[i + word.size()])))
            return true;
    }
    return false;
}

std::u32string wide (const char* ascii) { return std::u32string (ascii, ascii + std::char_traits<char>::length (ascii)); }

struct Named { const char* name; int code; };
// The keys' names, in the order a description is searched (the first that's in it is the key):
// the names songs' and settings' shortcuts are kept by.
const Named names[] = {
    { "spacebar", Key::space }, { "return", Key::enter }, { "escape", Key::escape }, { "backspace", Key::backspace },
    { "cursor left", Key::left }, { "cursor right", Key::right }, { "cursor up", Key::up }, { "cursor down", Key::down },
    { "page up", Key::pageUp }, { "page down", Key::pageDown }, { "home", Key::home }, { "end", Key::end },
    { "delete", Key::deleteForward }, { "insert", Key::insert }, { "tab", Key::tab },
    { "play", Key::play }, { "stop", Key::stop }, { "fast forward", Key::fastForward }, { "rewind", Key::rewind },
};

struct ModifierName { const char* name; int flag; };
const ModifierName modifierNames[] = {
    { "ctrl", Modifiers::ctrl }, { "control", Modifiers::ctrl }, { "ctl", Modifiers::ctrl },
    { "shift", Modifiers::shift }, { "shft", Modifiers::shift },
    { "alt", Modifiers::alt }, { "option", Modifiers::alt },
    { "command", Modifiers::command }, { "cmd", Modifiers::command },
};

const char* const numberPadPrefix = "numpad ";
}

bool Key::operator== (const Key& o) const
{
    return mods.flags == o.mods.flags
        && (text == o.text || text == 0 || o.text == 0)
        && (keyCode == o.keyCode
            || (keyCode < 256 && o.keyCode < 256 && lower ((char32_t) keyCode) == lower ((char32_t) o.keyCode)));
}

String Key::description() const
{
    if (keyCode <= 0) return {};
    if (text == U'/' && keyCode != numberPadDivide) return "/";   // the modifiers left out
    std::string d;
    if (mods.isCtrlDown()) d += "ctrl + ";
    if (mods.isShiftDown()) d += "shift + ";
   #if defined (__APPLE__)
    if (mods.isAltDown()) d += "option + ";
    if (mods.isCommandDown()) d += "command + ";
   #else
    if (mods.isAltDown()) d += "alt + ";
   #endif
   #if defined (_WIN32)
    // Windows' number-pad Delete is Delete's own key (both VK_DELETE), so it's named
    // "delete" (Build 913).
    if (keyCode == numberPadDelete) return d + "delete";
   #endif
    for (auto& n : names)
        if (keyCode == n.code) return d + n.name;
    auto number = [] (int n) { return std::to_string (n); };
    if (keyCode >= F1 && keyCode < F1 + 35) return d + "F" + number (1 + keyCode - F1);
    if (keyCode >= numberPad0 && keyCode <= numberPad0 + 9) return d + numberPadPrefix + number (keyCode - numberPad0);
    if (keyCode >= 33 && keyCode < 176) return d + String::charToString (upper ((char32_t) keyCode)).toStdString();
    switch (keyCode)
    {
        case numberPadAdd: return d + numberPadPrefix + "+";
        case numberPadSubtract: return d + numberPadPrefix + "-";
        case numberPadMultiply: return d + numberPadPrefix + "*";
        case numberPadDivide: return d + numberPadPrefix + "/";
        case numberPadSeparator: return d + numberPadPrefix + "separator";
        case numberPadDecimalPoint: return d + numberPadPrefix + ".";
        case numberPadEquals: return d + numberPadPrefix + "=";
        case numberPadDelete: return d + numberPadPrefix + "delete";
        default: break;
    }
    return d + "#" + String::toHexString ((long long) keyCode).toStdString();
}

Key Key::fromDescription (const String& desc)
{
    const auto text = desc.characters();
    int m = 0;
    for (auto& n : modifierNames)
        if (hasWord (text, wide (n.name))) m |= n.flag;

    int code = 0;
    for (auto& n : names)
        if (hasWord (text, wide (n.name))) { code = n.code; break; }

    if (code == 0 && desc.containsIgnoreCase (numberPadPrefix))
    {
        switch (desc.trimEnd().getLastCharacter())
        {
            case U'0': case U'1': case U'2': case U'3': case U'4':
            case U'5': case U'6': case U'7': case U'8': case U'9':
                code = numberPad0 + (int) (desc.trimEnd().getLastCharacter() - U'0'); break;
            case U'+': code = numberPadAdd; break;
            case U'-': code = numberPadSubtract; break;
            case U'*': code = numberPadMultiply; break;
            case U'/': code = numberPadDivide; break;
            case U'.': code = numberPadDecimalPoint; break;
            case U'=': code = numberPadEquals; break;
            default:
                if (desc.endsWith ("separator")) code = numberPadSeparator;
                else if (desc.endsWith ("delete")) code = numberPadDelete;
        }
    }

    if (code == 0)
    {
        if (! desc.containsChar (U'#'))   // "#f1" isn't F1
            for (int i = 1; i <= 35; ++i)
                if (hasWord (text, wide (("f" + std::to_string (i)).c_str()))) code = F1 + i - 1;
        if (code == 0)
        {
            const int hex = desc.fromFirstOccurrenceOf ("#", false, false).retainCharacters ("0123456789abcdefABCDEF").getHexValue32();
            code = hex > 0 ? hex : (int) upper (desc.getLastCharacter());
        }
    }
    return Key (code, Modifiers (m), 0);
}

// ---- View ----

View::View() = default;

gpu::ViewDrawing& View::cardDrawing (bool over)
{
    auto& d = onCard[over ? 1 : 0];
    if (d == nullptr) d = std::make_shared<gpu::ViewDrawing>();
    return *d;
}

View::~View()
{
    if (! watchers.empty())
    {
        const auto told = watchers;   // a copy: one may stop watching
        for (auto* w : told)
            if (std::find (watchers.begin(), watchers.end(), w) != watchers.end()) w->viewBeingDeleted (*this);
    }
    if (up != nullptr) up->remove (*this);
    for (auto* k : kids) k->up = nullptr;
}

void View::setBounds (draw::Rect r)
{
    if (r == box) return;
    const bool sized = r.w != box.w || r.h != box.h;
    const bool moved = r.x != box.x || r.y != box.y;
    box = r;
    if (carrier != nullptr) carrier->placed();
    if (sized) resized();
    if (up != nullptr) up->childBoundsChanged (*this);
    if (! watchers.empty())
    {
        const auto told = watchers;   // a copy: one may stop watching
        for (auto* w : told)
            if (std::find (watchers.begin(), watchers.end(), w) != watchers.end()) w->viewMovedOrResized (*this, moved, sized);
    }
}

// The old place and the new drawn again, then told as a move that wasn't one.
void View::setTransform (draw::Transform t)
{
    if (t == turned) return;
    if (t.scale <= 0.0f) t.scale = 1.0f;   // a transform must be undoable
    repaint();
    turned = t;
    if (carrier != nullptr) carrier->placed();
    repaint();
    if (up != nullptr) up->childBoundsChanged (*this);
    if (! watchers.empty())
    {
        const auto told = watchers;
        for (auto* w : told)
            if (std::find (watchers.begin(), watchers.end(), w) != watchers.end()) w->viewMovedOrResized (*this, false, false);
    }
}

void View::addWatcher (Watcher* w)
{
    if (w != nullptr && std::find (watchers.begin(), watchers.end(), w) == watchers.end()) watchers.push_back (w);
}

void View::removeWatcher (Watcher* w)
{
    watchers.erase (std::remove (watchers.begin(), watchers.end(), w), watchers.end());
}

void View::setVisible (bool v)
{
    if (v == visible) return;
    visible = v;
    if (carrier != nullptr) carrier->shown();
    visibilityChanged();
}

void View::add (View& child, int index)
{
    if (child.up == this) return;
    if (child.up != nullptr) child.up->remove (child);
    child.up = this;
    if (index < 0 || index > (int) kids.size()) index = (int) kids.size();
    // One that isn't always on top goes behind those that are.
    if (! child.onTop)
        while (index > 0 && kids[(size_t) index - 1]->onTop) --index;
    kids.insert (kids.begin() + index, &child);
    if (carrier != nullptr) carrier->childAdded (child, index);
    if (! child.reordering) child.hierarchyChanged();
}

// It's told, then each it holds, the last first.
void View::hierarchyChanged()
{
    parentHierarchyChanged();
    for (size_t i = kids.size(); i-- > 0;)
        if (i < kids.size()) kids[i]->hierarchyChanged();
}

void View::setAlwaysOnTop (bool on)
{
    if (on == onTop) return;
    onTop = on;
    // Brought to the front among its parent's children.
    if (on && up != nullptr && up->kids.back() != this)
    {
        auto* parentView = up;
        reordering = true;
        parentView->remove (*this);
        parentView->add (*this);
        reordering = false;
    }
    hierarchyChanged();   // told once, either way
}

void View::remove (View& child)
{
    auto it = std::find (kids.begin(), kids.end(), &child);
    if (it == kids.end()) return;
    kids.erase (it);
    child.up = nullptr;
    if (carrier != nullptr) carrier->childRemoved (child);
    if (! child.reordering) child.hierarchyChanged();
}

void View::repaint() { repaint (localBounds()); }
void View::repaint (draw::Rect r) { if (carrier != nullptr) carrier->redraw (r); }
void View::setEnabled (bool e)
{
    if (e == enabled) return;
    enabled = e;
    if (carrier != nullptr) carrier->flagsChanged();
    // Its own and its children's, each told.
    std::function<void (View&)> tell = [&] (View& v)
    {
        v.enablementChanged();
        v.repaint();
        for (auto* k : v.kids) if (k->enabled) tell (*k);
    };
    tell (*this);
}

void View::setLook (Look* l)
{
    if (l == ownLook) return;
    ownLook = l;
    // Its own and its children's: each told, and drawn again.
    std::function<void (View&)> tell = [&] (View& v)
    {
        v.themeChanged();
        v.repaint();
        for (auto* k : v.kids) tell (*k);
    };
    tell (*this);
}

bool View::isEnabled() const
{
    for (auto* v = this; v != nullptr; v = v->up)
        if (! v->enabled) return false;
    return true;
}

void View::grabKeyboardFocus() { if (carrier != nullptr) carrier->giveKeys(); }
bool View::hasKeyboardFocus() const { return carrier != nullptr && carrier->holdsKeys(); }

float View::pixelScale() const { return carrier != nullptr ? carrier->pixelScale() : 1.0f; }

bool View::isShowing() const
{
    const Peer* on = nullptr;   // the nearest carrier: a child's own, or what carries its parent
    for (auto* v = this; v != nullptr; v = v->up)
    {
        if (! v->visible) return false;
        if (on == nullptr) on = v->carrier;
    }
    return on != nullptr && on->onScreen();
}

void View::describe (Role r, const String& title, const String& description)
{
    if (r == what && title == name && description == about) return;
    what = r;
    name = title;
    about = description;
    if (carrier != nullptr) carrier->described();
}

void View::setHelp (const String& help)
{
    if (help == more) return;
    more = help;
    if (carrier != nullptr) carrier->described();
}

void View::setMouseCursor (const Cursor& c)
{
    if (c == pointer) return;
    pointer = c;
    if (carrier != nullptr) carrier->cursorChanged();
}

void View::onEachFrame (std::function<void()> f)
{
    frame = std::move (f);
    if (carrier != nullptr) carrier->framesWanted();
}

void View::moves (Motion& m, bool on)
{
    const bool wanted = wantsFrames();
    std::erase (moving, &m);
    if (on) moving.push_back (&m);
    if (wantsFrames() != wanted && carrier != nullptr) carrier->framesWanted();
}

void View::frameNow()
{
    if (frame) frame();
    const auto now = moving;   // one may finish, or take another away
    for (auto* m : now)
        if (std::find (moving.begin(), moving.end(), m) != moving.end()) m->step();
}

namespace
{
struct OwnClipboard : Clipboard
{
    String words;
    void copyText (const String& t) override { words = t; }
    String text() override { return words; }
};
Clipboard* appClipboard = nullptr;
}

void setClipboard (Clipboard* c) { appClipboard = c; }

Clipboard& clipboard()
{
    static OwnClipboard own;
    return appClipboard != nullptr ? *appClipboard : own;
}

namespace
{
std::function<Modifiers()>& modifiersSource()
{
    static std::function<Modifiers()> source;
    return source;
}
Modifiers lastModifiers;
bool modifiersFromSource = false;
}

void setModifiersSource (std::function<Modifiers()> s) { modifiersSource() = std::move (s); }
void noteModifiers (Modifiers m) { lastModifiers = m; modifiersFromSource = false; }
void modifiersToldBy (bool source) { modifiersFromSource = source; }
Modifiers modifiersNow() { return modifiersFromSource && modifiersSource() ? modifiersSource()() : lastModifiers; }

namespace
{
struct Held
{
    std::set<int> codes;
    int mods = 0;
    bool fromSource = false;
    std::function<bool (const Key&)> source;
};
Held& held() { static Held h; return h; }
int heldCode (int c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; }
}

void setKeysHeldSource (std::function<bool (const Key&)> s) { held().source = std::move (s); }
void keysToldBy (bool source) { held().fromSource = source; }

void noteKeyHeld (int code, bool down, Modifiers m)
{
    auto& h = held();
    h.mods = m.flags & Modifiers::allKeys;
    if (code == 0) return;
    if (down) h.codes.insert (heldCode (code));
    else h.codes.erase (heldCode (code));
}

void forgetKeysHeld (Modifiers m)
{
    held().codes.clear();
    held().mods = m.flags & Modifiers::allKeys;
}

bool isHeldNow (const Key& k)
{
    auto& h = held();
    if (h.fromSource && h.source) return h.source (k);
    return h.codes.count (heldCode (k.code())) > 0 && h.mods == (k.modifiers().flags & Modifiers::allKeys);
}

} // namespace kf::ui
