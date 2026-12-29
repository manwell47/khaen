#pragma once
#include "SegmentedChoice.h"
#include <functional>

//==============================================================================
/** Overlay with a short manual: the instrument, how to play it, and what each control does. */
class HelpDialog : public juce::Component
{
public:
    HelpDialog();

    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override; // a click outside the card closes it

private:
    void showSection (int index);
    juce::Rectangle<int> getCard() const { return getLocalBounds().withSizeKeepingCentre(720, 480); }

    SegmentedChoice  m_sections;
    juce::TextEditor m_text;
    juce::TextButton m_close { "X" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HelpDialog)
};
