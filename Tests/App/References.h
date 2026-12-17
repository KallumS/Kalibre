// JUCE's answers kept as files (0199 layer 7, piece 5c, step 4, part 4): what JUCE's graph
// played and said, recorded on the Mac before JUCE's graph goes, for the tests to compare
// Kalibre's own with after. They live in Tests/App/References/.
//
// KALIBRE_RECORD_REFERENCES=1 writes them (into the source folder, to commit). Otherwise,
// while JUCE's graph is still there, a test checks JUCE's live answer is the one kept: on
// the Mac the same to the last bit, as it was recorded there.

#pragma once

#include "Check.h"
#include "BuiltFor.h"

#include <juce_core/juce_core.h>

#include <cstdlib>

namespace kal::testing::references
{
inline juce::File folder() { return juce::File (KALIBRE_SOURCE_DIR).getChildFile ("Tests/App/References"); }
inline bool recording() { const char* v = std::getenv ("KALIBRE_RECORD_REFERENCES"); return v != nullptr && *v != 0 && *v != '0'; }
inline juce::File file (const juce::String& name) { return folder().getChildFile (name); }

// A file JUCE made (a render): copied in when recording.
inline void keepFile (const juce::String& name, const juce::File& made)
{
    if (! recording()) return;
    file (name).getParentDirectory().createDirectory();
    CHECK (made.copyFileTo (file (name)));
    std::printf ("  recorded %s\n", file (name).getFullPathName().toRawUTF8());
}

// Words JUCE gave (a log): written when recording; otherwise checked against what's kept.
inline void keepText (const juce::String& name, const juce::String& juceSaid)
{
    if (recording())
    {
        file (name).getParentDirectory().createDirectory();
        CHECK (file (name).replaceWithText (juceSaid, false, false, nullptr));   // its own line ends
        std::printf ("  recorded %s\n", file (name).getFullPathName().toRawUTF8());
        return;
    }
    if (file (name).existsAsFile()) CHECK (file (name).loadFileAsString() == juceSaid);
}
// What was kept, once JUCE's graph is gone: it must be there (recorded before it went).
inline juce::String kept (const juce::String& name)
{
    CHECK (file (name).existsAsFile());
    return file (name).loadFileAsString();
}

} // namespace kal::testing::references
