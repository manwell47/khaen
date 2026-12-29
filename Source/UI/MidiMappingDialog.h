#pragma once
#include "KhaenTheme.h"
#include "../MIDI/MidiCCManager.h"
#include <vector>

//==============================================================================
/** Overlay that lists every parameter with its MIDI controller, and lets the user learn, remove and store them. */
class MidiMappingDialog : public juce::Component,
                          private MidiCCManager::Listener
{
public:
    MidiMappingDialog (MidiCCManager& midi, juce::AudioProcessorValueTreeState& apvts);
    ~MidiMappingDialog() override;

    std::function<void()> onClose;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override; // a click outside the card closes it

private:
    class Row;

    void midiMappingsChanged() override;
    void midiLearnStateChanged (const juce::String&, bool) override { midiMappingsChanged(); }

    juce::Rectangle<int> getCard() const { return getLocalBounds().withSizeKeepingCentre(520, 500); }

    MidiCCManager& m_midi;
    juce::TextButton m_standard { "Standard CCs" }, m_clearAll { "Remove all" }, m_save { "Save as default" }, m_load { "Load default" }, m_close { "X" };
    juce::Viewport m_viewport;
    juce::Component m_list;
    std::vector<std::unique_ptr<Row>> m_rows;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(MidiMappingDialog)
};
