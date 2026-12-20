// JUCE's hosting's editor in a window of Kalibre's own, for the tests that ask JUCE's
// hosting while JUCE is here (0199 layer 7, piece 8, step d): both hostings' windows in
// Kalibre's, so their pictures are the same screen's.
#pragma once

#include "EditorsJuce.h"
#include "SettingsWindow.h"
#include "UiJuce.h"

#include <memory>

namespace kal::testing
{
// JUCE's hosting's editor in a window of Kalibre's own, as Kalibre's PluginWindow held it
// until 0199 layer 7, piece 6, step 5d (the tests' own, while JUCE is here): JUCE's part
// (uikf::Foreign) in the window's view, at the editor's size, given the window's when it's
// resizable. (In a window of JUCE's own its screen picture differs by a shade: JUCE's
// windows are sRGB.)
struct JuceEditorHeld final : kf::ui::View
{
    std::unique_ptr<juce::Component> editor;
    std::unique_ptr<uikf::Foreign> part;
    void resized() override
    {
        if (editor == nullptr || part == nullptr) return;
        const auto r = editors::isResizable (*editor) ? kf::draw::Rect { 0, 0, bounds().w, bounds().h }
                                                      : kf::draw::Rect { 0, 0, (float) editor->getWidth(), (float) editor->getHeight() };
        part->setBounds (r);
        if (! editor->isOnDesktop()) editor->setBounds (uikf::toJuce (r));
    }
};
struct JuceEditorWindow final : SettingsWindow
{
    static SettingsWindow::Kind kindOf (juce::Component& e) { SettingsWindow::Kind k; k.resizable = editors::isResizable (e); return k; }
    JuceEditorWindow (const kf::String& title, juce::Component* e)
        : SettingsWindow (title, std::make_unique<JuceEditorHeld>(), e->getWidth(), e->getHeight(), 1, 1, kindOf (*e))
    {
        auto& h = held();
        h.editor.reset (e);
        h.part = std::make_unique<uikf::Foreign> (*e);
        e->setVisible (true);
        h.part->setBounds (kf::draw::Rect { 0, 0, (float) e->getWidth(), (float) e->getHeight() });
        h.add (*h.part);
    }
    ~JuceEditorWindow() override { empty(); }
    JuceEditorHeld& held() { return static_cast<JuceEditorHeld&> (content()); }
    juce::Component* otherContent() { return held().editor.get(); }
    void empty()
    {
        auto& h = held();
        if (h.part == nullptr) return;
        h.remove (*h.part);
        h.part.reset();
        h.editor.reset();
    }
};

} // namespace kal::testing
