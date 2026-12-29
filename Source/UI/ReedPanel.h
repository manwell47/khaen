#pragma once
#include "KhaenKnob.h"
#include "SegmentedChoice.h"

class KhaenAudioProcessor;

//==============================================================================
/** Left column. Page "Reed": breath, pipe, drone and pitch bend. Page "Timbre": the rest of the sound engine. */
class ReedPanel : public juce::Component
{
public:
    ReedPanel (KhaenAudioProcessor& processor, UiContext& context);

    /** One step of the editor's timer. */
    void tick();

    void showPage (int page);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    KhaenAudioProcessor& m_processor;
    SegmentedChoice m_tabs { { "Reed", "Timbre" }, SegmentedChoice::Style::Tabs };

    // Reed
    KhaenKnob m_breath { "Breath" }, m_breathSpeed { "Breath Speed" }, m_resonance { "Resonance" },
              m_lipDamping { "Lip Damping" }, m_boreReflection { "Bore Reflection" };
    SegmentedChoice  m_drone { { "Off", "Auto", "Wax" } };
    juce::TextButton m_clear { "Clear" };
    juce::ComboBox   m_bendRange;

    // Timbre
    KhaenKnob m_air { "Air" }, m_embouchure { "Embouchure" }, m_stiffness { "Stiffness" }, m_bore { "Bore Diameter" },
              m_suction { "Suction Bite" }, m_vocalTract { "Vocal Tract" }, m_tongue { "Tongue Time" }, m_velocity { "Velocity Sens" };
    juce::ComboBox m_material, m_articulation;

    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> m_choices;

    juce::Array<int> m_waxed;      // notes, as last painted
    bool m_droneSounds = false;
    juce::Rectangle<int> m_waxArea;
};
