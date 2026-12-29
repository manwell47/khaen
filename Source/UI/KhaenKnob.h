#pragma once
#include "KhaenTheme.h"
#include "UiContext.h"

//==============================================================================
/**
 * KhaenKnob: the only rotary control of the UI, label included.
 *
 *   drag / wheel   turn it (Shift = fine, ten times slower)
 *   double click   back to the default value
 *   hover          value bubble (ValueTip)
 *   right click    MIDI Learn, MIDI map and reset
 */
class KhaenKnob : public juce::Slider
{
public:
    enum class Unit { Percent, Milliseconds, Decibels, Hertz, Millimetres, Cents, Interval };

    explicit KhaenKnob (const juce::String& label);

    /** Connects the knob to a parameter, whose ID becomes the component ID. Never changes the parameter.
        The hint is an optional extra line in the value bubble. */
    void attach (UiContext& context, const juce::String& paramID, Unit unit, const juce::String& hint = {});

    /** Name with its value and unit, e.g. for the value bubble. */
    juce::String getValueText()          { return getTextFromValue(getValue()); }
    const juce::String& getHint() const  { return m_hint; }
    int getMappedCC() const              { return m_context != nullptr ? m_context->midi.getCCForParam(getComponentID()) : -1; }

    static juce::String format (double value, Unit unit);
    juce::Font getLabelFont() const      { return KhaenTheme::font(getWidth() < 64 ? 10.5f : 11.f); }

    /** Fraction of the range per pixel of mouse movement. */
    static constexpr double kDragStep = 1.0 / 200.0;
    static constexpr double kFine     = 0.1;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override {}
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void valueChanged() override;

private:
    void showMenu();
    void showTip (bool visible);

    UiContext* m_context = nullptr;
    juce::String m_hint;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> m_attachment;
    std::unique_ptr<ScopedDragNotification> m_drag;  // exists while the mouse turns the knob
    double m_dragPosition = 0.0;                     // 0..1, before snapping to the steps of the parameter
    juce::Point<float> m_lastMouse;
    bool m_tipVisible = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KhaenKnob)
};

//==============================================================================
/** Bubble with the name, value and MIDI controller of the knob under the mouse. */
class ValueTip : public juce::Component
{
public:
    ValueTip();

    /** Must be a child of a common parent of all knobs. */
    void showFor (KhaenKnob& knob);
    void hide() { setVisible(false); }

    void paint (juce::Graphics&) override;

private:
    juce::String m_name, m_value, m_detail;
};
