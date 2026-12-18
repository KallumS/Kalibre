// JUCE's hosting's editors in the test program (0199 layer 7, piece 5c, step 7): opened
// and closed as Kalibre opened them before its devices had windows of their own, and
// told to the windows that hold either kind (editors::otherWindows), so a test can show
// JUCE's beside Kalibre's. The tests' own until piece 8 takes them off JUCE.
#pragma once

#include "Editors.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace kal::editors
{
// The plug-in told first, as JUCE 9 leaves to the host.
inline void close (juce::AudioProcessorEditor* e)
{
    if (e == nullptr) return;
    e->processor.editorBeingDeleted (e);
    delete e;
}
struct JuceCloser { void operator() (juce::AudioProcessorEditor* e) const { close (e); } };
using JuceOwned = std::unique_ptr<juce::AudioProcessorEditor, JuceCloser>;
inline juce::AudioProcessorEditor* open (juce::AudioProcessor& p)
{
    if (auto* old = p.getActiveEditor()) close (old);
    juce::AudioProcessorEditor* e = p.hasEditor() ? p.createEditorAndMakeActive() : nullptr;
    return e != nullptr ? e : new juce::GenericAudioProcessorEditor (p);
}

// Told to Kalibre's windows once, as the test program starts.
inline const bool juceEditorsKnown = []
{
    auto& o = otherWindows();
    o.is = [] (const juce::Component& c) { return dynamic_cast<const juce::AudioProcessorEditor*> (&c) != nullptr; };
    o.isResizable = [] (const juce::Component& c) { return static_cast<const juce::AudioProcessorEditor&> (c).isResizable(); };
    o.constrainer = [] (juce::Component& c) { return static_cast<juce::AudioProcessorEditor&> (c).getConstrainer(); };
    o.setScaleFactor = [] (juce::Component& c, float s) { static_cast<juce::AudioProcessorEditor&> (c).setScaleFactor (s); };
    o.close = [] (juce::Component* c) { close (static_cast<juce::AudioProcessorEditor*> (c)); };
    return true;
}();
} // namespace kal::editors
