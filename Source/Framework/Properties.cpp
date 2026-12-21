// kf::PropertiesFile (0199, layer 6, piece 6; written again for Kalibre, 0201): names and
// values kept in order, saved as <PROPERTIES> XML. Properties.h, docs/framework/properties.md.
#include "Properties.h"

#include "XmlElement.h"

#include <algorithm>

namespace kf
{
namespace
{
// <PROPERTIES><VALUE name="…" val="…"/>…</PROPERTIES>
const char* const fileTag = "PROPERTIES";
const char* const entryTag = "VALUE";
const char* const nameKey = "name";
const char* const valueKey = "val";
} // namespace

PropertiesFile::PropertiesFile (const File& f, Options o) : file (f), options (o) { reload(); }

PropertiesFile::~PropertiesFile() { saveIfNeeded(); }

//==============================================================================
// The names and values (under the lock)

int PropertiesFile::indexOf (const String& keyName) const
{
    const auto same = [&] (const String& k) { return options.ignoreCaseOfKeyNames ? k.equalsIgnoreCase (keyName) : k == keyName; };
    const auto found = std::find_if (keys.begin(), keys.end(), same);
    return found == keys.end() ? -1 : (int) (found - keys.begin());
}

// A name already there keeps its place; a new one goes at the end.
void PropertiesFile::set (const String& keyName, const String& value)
{
    if (const int i = indexOf (keyName); i >= 0) values[(size_t) i] = value;
    else
    {
        keys.push_back (keyName);
        values.push_back (value);
    }
}

String PropertiesFile::getValue (const String& keyName, const String& otherwise) const
{
    const ScopedLock<CriticalSection> held (lock);
    const int i = indexOf (keyName);
    return i < 0 ? otherwise : values[(size_t) i];
}

int PropertiesFile::getIntValue (const String& keyName, int otherwise) const
{
    const ScopedLock<CriticalSection> held (lock);
    const int i = indexOf (keyName);
    return i < 0 ? otherwise : values[(size_t) i].getIntValue();
}

double PropertiesFile::getDoubleValue (const String& keyName, double otherwise) const
{
    const ScopedLock<CriticalSection> held (lock);
    const int i = indexOf (keyName);
    return i < 0 ? otherwise : values[(size_t) i].getDoubleValue();
}

// A whole number but 0 is true.
bool PropertiesFile::getBoolValue (const String& keyName, bool otherwise) const
{
    const ScopedLock<CriticalSection> held (lock);
    const int i = indexOf (keyName);
    return i < 0 ? otherwise : values[(size_t) i].getIntValue() != 0;
}

bool PropertiesFile::containsKey (const String& keyName) const
{
    const ScopedLock<CriticalSection> held (lock);
    return indexOf (keyName) >= 0;
}

// Setting a value to what it was isn't a change; no name, nothing happens.
void PropertiesFile::setValue (const String& keyName, const String& value)
{
    if (keyName.isEmpty()) return;
    bool changed;
    {
        const ScopedLock<CriticalSection> held (lock);
        const int i = indexOf (keyName);
        changed = i < 0 || values[(size_t) i] != value;
        if (changed) set (keyName, value);
    }
    if (changed) propertyChanged();
}

void PropertiesFile::setValue (const String& keyName, double value) { setValue (keyName, text::serialiseDouble (value)); }

void PropertiesFile::removeValue (const String& keyName)
{
    if (keyName.isEmpty()) return;
    bool changed;
    {
        const ScopedLock<CriticalSection> held (lock);
        const int i = indexOf (keyName);
        changed = i >= 0;
        if (changed)
        {
            keys.erase (keys.begin() + i);
            values.erase (values.begin() + i);
        }
    }
    if (changed) propertyChanged();
}

void PropertiesFile::clear()
{
    bool changed;
    {
        const ScopedLock<CriticalSection> held (lock);
        changed = ! keys.empty();
        keys.clear();
        values.clear();
    }
    if (changed) propertyChanged();
}

//==============================================================================
// Saving

// Everyone listening told, and saved after the wait (at once for 0, only when asked below 0).
void PropertiesFile::propertyChanged()
{
    sendChangeMessage();
    needsWriting = true;
    const int wait = options.millisecondsBeforeSaving;
    if (wait > 0) startTimer (wait);
    else if (wait == 0) saveIfNeeded();
}

void PropertiesFile::timerCallback() { saveIfNeeded(); }

bool PropertiesFile::needsToBeSaved() const
{
    const ScopedLock<CriticalSection> held (lock);
    return needsWriting;
}

void PropertiesFile::setNeedsToBeSaved (bool needed)
{
    const ScopedLock<CriticalSection> held (lock);
    needsWriting = needed;
}

bool PropertiesFile::saveIfNeeded()
{
    const ScopedLock<CriticalSection> held (lock);
    return needsWriting ? save() : true;
}

// Each value in its <VALUE>: as val="…", or, if the value is itself XML, as that element.
std::string PropertiesFile::asXml() const
{
    const ScopedLock<CriticalSection> held (lock);
    XmlElement properties (fileTag);
    for (size_t i = 0; i < keys.size(); ++i)
    {
        auto* entry = properties.createNewChildElement (entryTag);
        entry->setAttribute (nameKey, keys[i]);
        if (auto asElement = parseXML (values[i])) entry->addChildElement (asElement.release());
        else entry->setAttribute (valueKey, values[i]);
    }
    std::string bytes;
    properties.writeTo (bytes);
    return bytes;
}

// Its folder made first; nothing if it mustn't save or has nowhere to.
bool PropertiesFile::save()
{
    const ScopedLock<CriticalSection> held (lock);
    stopTimer();
    if (options.doNotSave || file == File() || file.isDirectory()) return false;
    if (! file.getParentDirectory().createDirectory().wasOk()) return false;
    const auto bytes = asXml();
    if (! file.replaceWithData (bytes.data(), bytes.size())) return false;
    needsWriting = false;
    return true;
}

//==============================================================================
// Reading

// No file is fine (nothing set); one that isn't a settings file isn't.
bool PropertiesFile::reload()
{
    const ScopedLock<CriticalSection> held (lock);
    loadedOk = ! file.exists() || loadAsXml();
    return loadedOk;
}

// Each <VALUE> with a name, in order; one holding an element is that element on one line.
bool PropertiesFile::loadAsXml()
{
    const auto properties = parseXML (file);
    if (properties == nullptr || ! properties->hasTagName (fileTag)) return false;
    for (const auto* entry : properties->getChildWithTagNameIterator (entryTag))
    {
        const auto name = entry->getStringAttribute (nameKey, {});
        if (name.isEmpty()) continue;
        const auto* element = entry->getChildElement (0);
        set (name, element == nullptr ? entry->getStringAttribute (valueKey, {})
                                      : element->toString (XmlTextFormat().singleLine().withoutHeader()));
    }
    return true;
}

} // namespace kf
