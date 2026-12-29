#pragma once
#include "KhaenKnob.h"
#include "SegmentedChoice.h"

class KhaenAudioProcessor;

//==============================================================================
/** Right column: a card with the crystallizer and the tape delay (or the harmonizer), and the reverb card below. */
class FxPanel : public juce::Component
{
public:
    FxPanel (KhaenAudioProcessor& processor, UiContext& context);

    /** One step of the editor's timer. */
    void tick();

    void showPage (int page);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    /** An effect that is bypassed is dimmed, but it can still be adjusted. */
    static void setDimmed (std::initializer_list<juce::Component*> controls, bool dimmed);

    KhaenAudioProcessor& m_processor;
    SegmentedChoice m_tabs { { "Crystallizer", "Harmonizer" }, SegmentedChoice::Style::Tabs };

    // Crystallizer
    SegmentedChoice    m_crystalMode { { "Reverse Echo", "Pitch Feedback", "Freeze" } };
    KhaenKnob          m_crystalMix { "Mix" }, m_crystalDelay { "Delay Time" }, m_crystalFeedback { "Feedback" }, m_crystalGrain { "Grain" },
                       m_crystalPitch { "Pitch" }, m_crystalLoop { "Loop" };
    juce::ToggleButton m_crystalHold { "Hold" }, m_crystalBypass { "Bypass" };

    // Tape delay
    KhaenKnob          m_delayMix { "Mix" }, m_delayTime { "Time" }, m_delayFeedback { "Feedback" }, m_delayHfDamp { "HF Damp" },
                       m_delayWow { "Wow" }, m_delayFlutter { "Flutter" };
    juce::ToggleButton m_pingPong { "Ping-Pong" }, m_sync { "Sync" }, m_delayBypass { "Bypass" };
    juce::ComboBox     m_division;
    juce::TextButton   m_tap { "Tap" };
    juce::Label        m_bpm;

    // Harmonizer
    KhaenKnob          m_harmonMix { "Mix" }, m_harmonShift { "Shift" }, m_harmonDetune { "Detune" }, m_harmonSpread { "Spread" };
    juce::ToggleButton m_harmonBypass { "Bypass" };
    juce::Label        m_interval;

    // Reverb
    juce::ComboBox     m_reverbPreset;
    KhaenKnob          m_reverbSize { "Size" }, m_reverbDecay { "Decay" }, m_reverbMix { "Mix" }, m_reverbDamp { "Damping" }, m_reverbWidth { "Width" };
    juce::ToggleButton m_reverbBypass { "Bypass" };

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> m_choices;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>>   m_switches;

    juce::Rectangle<int> m_topCard, m_reverbCard;
};
