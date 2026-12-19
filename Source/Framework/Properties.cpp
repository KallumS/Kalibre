// kf::PropertiesFile: JUCE's PropertiesFile and PropertySet, kept step for step
// where what's written or read depends on it. Properties.h, docs/framework/properties.md.
#include "Properties.h"

#include "XmlElement.h"

namespace kf
{
namespace
{
const char* const fileTag = "PROPERTIES";
const char* const valueTag = "VALUE";
const char* const nameAttribute = "name";
const char* const valueAttribute = "val";
} // namespace

PropertiesFile::PropertiesFile (const File& f, Options o) : file (f), options (o) { reload(); }

PropertiesFile::~PropertiesFile() { saveIfNeeded(); }

int PropertiesFile::indexOf (const String& keyName) const
{
    for (size_t i = 0; i < keys.size(); ++i)
        if (options.ignoreCaseOfKeyNames ? keys[i].equalsIgnoreCase (keyName) : keys[i] == keyName) return (int) i;
    return -1;
}

// As JUCE's StringPairArray::set: a name already there keeps its place.
void PropertiesFile::set (const String& keyName, const String& value)
{
    const auto i = indexOf (keyName);
    if (i >= 0) values[(size_t) i] = value;
    else { keys.push_back (keyName); values.push_back (value); }
}

String PropertiesFile::getValue (const String& keyName, const String& defaultValue) const
{
    const ScopedLock<CriticalSection> sl (lock);
    const auto i = indexOf (keyName);
    return i >= 0 ? values[(size_t) i] : defaultValue;
}

int PropertiesFile::getIntValue (const String& keyName, int defaultValue) const
{
    const ScopedLock<CriticalSection> sl (lock);
    const auto i = indexOf (keyName);
    return i >= 0 ? values[(size_t) i].getIntValue() : defaultValue;
}

double PropertiesFile::getDoubleValue (const String& keyName, double defaultValue) const
{
    const ScopedLock<CriticalSection> sl (lock);
    const auto i = indexOf (keyName);
    return i >= 0 ? values[(size_t) i].getDoubleValue() : defaultValue;
}

bool PropertiesFile::getBoolValue (const String& keyName, bool defaultValue) const
{
    const ScopedLock<CriticalSection> sl (lock);
    const auto i = indexOf (keyName);
    return i >= 0 ? values[(size_t) i].getIntValue() != 0 : defaultValue;
}

bool PropertiesFile::containsKey (const String& keyName) const
{
    const ScopedLock<CriticalSection> sl (lock);
    return indexOf (keyName) >= 0;
}

void PropertiesFile::setValue (const String& keyName, const String& value)
{
    if (keyName.isEmpty()) return;   // as JUCE's (which asserts)
    bool changed = false;
    {
        const ScopedLock<CriticalSection> sl (lock);
        const auto i = indexOf (keyName);
        if (i < 0 || values[(size_t) i] != value)
        {
            set (keyName, value);
            changed = true;
        }
    }
    if (changed) propertyChanged();
}

void PropertiesFile::setValue (const String& keyName, double value) { setValue (keyName, text::serialiseDouble (value)); }

void PropertiesFile::removeValue (const String& keyName)
{
    if (keyName.isEmpty()) return;
    bool changed = false;
    {
        const ScopedLock<CriticalSection> sl (lock);
        const auto i = indexOf (keyName);
        if (i >= 0)
        {
            keys.erase (keys.begin() + i);
            values.erase (values.begin() + i);
            changed = true;
        }
    }
    if (changed) propertyChanged();
}

void PropertiesFile::clear()
{
    bool changed = false;
    {
        const ScopedLock<CriticalSection> sl (lock);
        changed = ! keys.empty();
        keys.clear();
        values.clear();
    }
    if (changed) propertyChanged();
}

// As JUCE's: told, marked, and saved in a while (or now, or when asked).
void PropertiesFile::propertyChanged()
{
    sendChangeMessage();
    needsWriting = true;
    if (options.millisecondsBeforeSaving > 0) startTimer (options.millisecondsBeforeSaving);
    else if (options.millisecondsBeforeSaving == 0) saveIfNeeded();
}

void PropertiesFile::timerCallback() { saveIfNeeded(); }

bool PropertiesFile::needsToBeSaved() const
{
    const ScopedLock<CriticalSection> sl (lock);
    return needsWriting;
}

void PropertiesFile::setNeedsToBeSaved (bool b)
{
    const ScopedLock<CriticalSection> sl (lock);
    needsWriting = b;
}

bool PropertiesFile::saveIfNeeded()
{
    const ScopedLock<CriticalSection> sl (lock);
    return ! needsWriting || save();
}

bool PropertiesFile::reload()
{
    const ScopedLock<CriticalSection> sl (lock);
    loadedOk = ! file.exists() || loadAsXml();
    return loadedOk;
}

bool PropertiesFile::loadAsXml()
{
    auto doc = parseXML (file);
    if (doc == nullptr || ! doc->hasTagName (fileTag)) return false;
    for (auto* e : doc->getChildWithTagNameIterator (valueTag))
    {
        const auto name = e->getStringAttribute (nameAttribute, {});
        if (name.isEmpty()) continue;
        // A value that was XML is kept as its element, read back on one line.
        auto* first = e->getChildElement (0);
        set (name, first != nullptr ? first->toString (XmlTextFormat().singleLine().withoutHeader())
                                    : e->getStringAttribute (valueAttribute, {}));
    }
    return true;
}

std::string PropertiesFile::asXml() const
{
    const ScopedLock<CriticalSection> sl (lock);
    XmlElement doc (fileTag);
    for (size_t i = 0; i < keys.size(); ++i)
    {
        auto* e = doc.createNewChildElement (valueTag);
        e->setAttribute (nameAttribute, keys[i]);
        // As JUCE's: a value that reads as XML is kept as it.
        if (auto child = parseXML (values[i])) e->addChildElement (child.release());
        else e->setAttribute (valueAttribute, values[i]);
    }
    std::string bytes;
    doc.writeTo (bytes);
    return bytes;
}

bool PropertiesFile::save()
{
    const ScopedLock<CriticalSection> sl (lock);
    stopTimer();
    if (options.doNotSave || file == File() || file.isDirectory() || ! file.getParentDirectory().createDirectory().wasOk())
        return false;
    const auto bytes = asXml();
    if (! file.replaceWithData (bytes.data(), bytes.size())) return false;
    needsWriting = false;
    return true;
}

} // namespace kf
