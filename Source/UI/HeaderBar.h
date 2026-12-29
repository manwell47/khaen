#pragma once
#include "KhaenKnob.h"
#include "Meters.h"

class KhaenAudioProcessor;

//==============================================================================
/** Brand, preset selector, MIDI status and learning, master level and output meters. */
class HeaderBar : public juce::Component
{
public:
    HeaderBar (KhaenAudioProcessor& processor, UiContext& context);

    /** One step of the editor's timer. */
    void tick();

    void setLearnMode (bool on);

    std::function<void()> onHelp, onMidiMap;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int kHeight = 56;

private:
    void stepPreset (int delta);
    void updateLearnButton();

    KhaenAudioProcessor& m_processor;
    UiContext& m_context;

    juce::ComboBox   m_presets;
    juce::TextButton m_previous { "<" }, m_next { ">" };

    Led              m_midiLed { KhaenTheme::gold };
    bool             m_isMpe = false;
    juce::TextButton m_learn { "MIDI Learn" }, m_map { "Map" }, m_help { "?" };
    juce::String     m_waitingID;       // parameter that was waiting for a controller in the last tick
    int              m_previousCC = -1;  // the one it had before
    int              m_learnedTicks = 0; // while the controller just learned is on show

    KhaenKnob        m_master { "Master" };
    StereoMeter      m_meter;
    Led              m_limiterLed { KhaenTheme::lacquer };
    juce::Rectangle<int> m_badgeArea, m_limiterLabelArea;
};
