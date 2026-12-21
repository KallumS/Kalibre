#include "Keys.h"

#include "Json.h"

namespace kal
{
using kf::String;
using kf::ui::Key;

void Keys::add (const String& id, const String& name, Key defaultKey, std::function<void()> run)
{
    commands.push_back ({ id, name, defaultKey, defaultKey, std::move (run) });
}

bool Keys::handle (const Key& k)
{
    for (auto& c : commands)
        if (c.key.isValid() && c.key == k && c.run) { c.run(); return true; }
    return false;
}

Key Keys::keyFor (const String& id) const
{
    for (auto& c : commands) if (c.id == id) return c.key;
    return {};
}

String Keys::textFor (const String& id) const
{
    const auto k = keyFor (id);
    if (! k.isValid()) return {};
    String s;
    const auto m = k.modifiers();
   #if defined (__APPLE__)
    if (m.isCtrlDown()) s << "\xe2\x8c\x83";
    if (m.isAltDown()) s << "\xe2\x8c\xa5";
    if (m.isShiftDown()) s << "\xe2\x87\xa7";
    if (m.isCommandDown()) s << "\xe2\x8c\x98";
   #else
    if (m.isCommandDown()) s << "Ctrl+";
    if (m.isAltDown()) s << "Alt+";
    if (m.isShiftDown()) s << "Shift+";
   #endif
    const int code = k.code();
    if (code == Key::space) return s + "Space";
   #if defined (__APPLE__)
    if (code == Key::enter) return s + "\xe2\x86\xa9";
    if (code == Key::backspace) return s + "\xe2\x8c\xab";
    // As the Mac's menus name them (decision 0133): forward delete, Home, End.
    if (code == Key::deleteForward) return s + "\xe2\x8c\xa6";
    if (code == Key::home) return s + "\xe2\x86\x96";
    if (code == Key::end) return s + "\xe2\x86\x98";
   #else
    // Windows names its keys in words (decision 0129).
    if (code == Key::enter) return s + "Enter";
    if (code == Key::backspace) return s + "Backspace";
    if (code == Key::deleteForward) return s + "Delete";
    if (code == Key::home) return s + "Home";
    if (code == Key::end) return s + "End";
   #endif
    if (code == Key::escape) return s + "Esc";
    const auto desc = Key (code).description();
    return s + (desc.length() == 1 ? desc.toUpperCase() : desc.substring (0, 1).toUpperCase() + desc.substring (1));
}

void Keys::set (const String& id, const Key& k)
{
    for (auto& c : commands)
        if (c.id != id && c.key == k) c.key = {};   // a key does one thing
    for (auto& c : commands)
        if (c.id == id) c.key = k;
    save();
    if (onChange) onChange();
}

void Keys::reset (const String& id)
{
    for (auto& c : commands) if (c.id == id) set (id, c.defaultKey);
}

void Keys::resetAll()
{
    for (auto& c : commands) c.key = c.defaultKey;
    save();
    if (onChange) onChange();
}

void Keys::load()
{
    if (! file.existsAsFile()) return;
    const auto v = kf::json::parse (file.loadFileAsString());
    if (! v.is_object()) return;
    for (auto& c : commands)
        if (auto it = v.find (c.id.toStdString()); it != v.end())
        {
            const auto text = it->is_string() ? String (it->get<std::string>()) : String();
            c.key = text.isEmpty() ? Key() : Key::fromDescription (text);
        }
}

void Keys::save() const
{
    if (file == kf::File()) return;
    // Only what differs from the defaults is kept.
    kf::json::Value o = kf::json::Value::object();
    for (auto& c : commands)
        if (! (c.key == c.defaultKey)) o[c.id.toStdString()] = c.key.isValid() ? c.key.description().toStdString() : std::string();
    file.getParentDirectory().createDirectory();
    file.replaceWithText (kf::json::toString (o));
}

} // namespace kal
