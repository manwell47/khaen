#pragma once
#include <functional>
#include <vector>
#include "../MIDI/MidiCCManager.h"

class KhaenKnob;

//==============================================================================
/** What the controls of one editor share. Owned by the editor, which outlives them. */
struct UiContext
{
    juce::AudioProcessorValueTreeState& apvts;
    MidiCCManager& midi;

    /** While on, a click on a knob waits for a MIDI controller instead of turning it. */
    bool  learnMode  = false;
    float learnPulse = 0.f;      // 0..1, animated by the editor's timer

    std::vector<KhaenKnob*> knobs {};                                         // every bound knob, for the learn display
    std::function<void(KhaenKnob& knob, bool visible)> showValueTip {};
    std::function<void()> openMidiMap {};
};
