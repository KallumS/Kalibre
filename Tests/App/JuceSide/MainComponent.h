/*
    MainComponent - Kalibre's main view (MainView.h) carried in a JUCE window:
    the tests' and tools' (renders, the benchmark), never the app's, which
    shows it in a window of Kalibre's own (MainWindow.h). Questions asked
    under its top bar (ui::setHost), drags carried JUCE's way, and the top
    bar's timer told of the mouse in JUCE's windows, as JUCE's global
    listener heard it (0199 layer 7, piece 6, step 11: out of MainView).
*/

#pragma once

#include "MainView.h"
#include "OwnTypesJuce.h"
#include "UiJuce.h"

namespace kal
{
class MainComponent : public uikf::Carried<MainView>, public juce::DragAndDropContainer
{
public:
    explicit MainComponent (Controller&);
    ~MainComponent() override;

private:
    struct Activity : juce::MouseListener
    {
        explicit Activity (Controller& ctrl) : c (ctrl) {}
        Controller& c;
        void mouseMove (const juce::MouseEvent&) override { if (ActivityWatch::inFront()) c.noteActivity(); }
        void mouseDown (const juce::MouseEvent&) override { if (ActivityWatch::inFront()) c.noteActivity(); }
        void mouseDrag (const juce::MouseEvent&) override { if (ActivityWatch::inFront()) c.noteActivity(); }
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override { if (ActivityWatch::inFront()) c.noteActivity(); }
    } activity;
};
} // namespace kal
