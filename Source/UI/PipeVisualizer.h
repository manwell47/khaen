#pragma once
#include "KhaenTheme.h"
#include <array>

class KhaenAudioProcessor;

//==============================================================================
/**
 * PipeVisualizer: the pipes of the khaen, one for each semitone from C3 to C6, over the output waveform.
 *
 * Sounding notes light up in gold. Waxed notes carry a dab of vermilion wax on the finger hole,
 * and their pipe turns vermilion while the drone sounds. Notes outside the range light an arrow
 * on that side. It only reads lock-free data from the processor.
 */
class PipeVisualizer : public juce::Component
{
public:
    static constexpr int kLowestNote = 48, kHighestNote = 84;
    static constexpr int kNumPipes = kHighestNote - kLowestNote + 1;

    explicit PipeVisualizer (KhaenAudioProcessor& processor) : m_processor(processor) {}

    /** One step of the editor's timer. */
    void tick();

    void paint (juce::Graphics&) override;

private:
    struct Pipe
    {
        float level = 0.f;     // brightness: 1 while sounding, then fades out
        bool  sounding = false;
        bool  waxed = false;
    };

    void drawPipes (juce::Graphics&, juce::Rectangle<float>);
    void drawReadout (juce::Graphics&, juce::Rectangle<int>);
    void drawWave (juce::Graphics&, juce::Rectangle<float>);
    juce::Rectangle<int> getWaveArea() const;

    KhaenAudioProcessor& m_processor;
    std::array<Pipe, kNumPipes> m_pipes {};
    bool m_below = false, m_above = false;     // something sounds outside the range
    juce::StringArray m_noteNames;
    juce::String m_breath;

    static constexpr int kWaveSamples = 1024;
    std::array<float, 2 * kWaveSamples> m_wave {};
    bool m_waveIsFlat = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PipeVisualizer)
};
