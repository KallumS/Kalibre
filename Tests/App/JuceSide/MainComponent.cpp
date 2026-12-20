#include "MainComponent.h"

namespace kal
{
MainComponent::MainComponent (Controller& c) : uikf::Carried<MainView> (c), activity (c)
{
    // Questions are asked in this window, under its top bar (ui::present).
    ui::setHost (this);
    ui::setQuestionsBelow (uikf::componentOf (get().topBar()));
    setSize (1440, 900);
    juce::Desktop::getInstance().addGlobalMouseListener (&activity);
}

MainComponent::~MainComponent()
{
    juce::Desktop::getInstance().removeGlobalMouseListener (&activity);
    ui::setHost (nullptr);
    ui::setQuestionsBelow (nullptr);
}
} // namespace kal
