#include "HeaderBar.h"
#include "../PluginProcessor.h"

using namespace KhaenTheme;

HeaderBar::HeaderBar (KhaenAudioProcessor& processor, UiContext& context)
    : m_processor(processor), m_context(context)
{
    m_presets.addItemList(processor.getPresetManager().getPresetNames(), 1);
    m_presets.setSelectedItemIndex(processor.getCurrentProgram(), juce::dontSendNotification);
    m_presets.setComponentID("preset");
    m_presets.setTitle("Preset");
    m_presets.onChange = [this] { m_processor.loadPreset(m_presets.getSelectedItemIndex()); };
    m_previous.setTooltip("Previous preset");
    m_next.setTooltip("Next preset");
    m_previous.onClick = [this] { stepPreset(-1); };
    m_next.onClick     = [this] { stepPreset(1); };

    m_midiLed.setTooltip("Lights up with incoming MIDI");
    m_learn.setTooltip("Click a knob, then move a controller on your MIDI device to link them");
    m_learn.onClick = [this] { setLearnMode(! m_context.learnMode); };
    m_map.setTooltip("List of MIDI controllers");
    m_map.onClick   = [this] { if (onMidiMap) onMidiMap(); };
    m_help.setTooltip("Help");
    m_help.onClick  = [this] { if (onHelp) onHelp(); };

    m_master.attach(context, "masterVolume", KhaenKnob::Unit::Decibels);
    m_meter.setTooltip("Output peak level, in dB below full scale");
    m_limiterLed.setTooltip("Limiter gain reduction: lights up when the output reaches -0.3 dBFS");

    for (auto* c : std::initializer_list<juce::Component*> { &m_presets, &m_previous, &m_next, &m_midiLed, &m_learn, &m_map, &m_help,
                                                             &m_master, &m_meter, &m_limiterLed })
        addAndMakeVisible(c);
}

//==============================================================================
void HeaderBar::stepPreset (int delta)
{
    const int count = m_processor.getNumPrograms();
    m_processor.loadPreset((m_processor.getCurrentProgram() + delta + count) % count);
    m_presets.setSelectedItemIndex(m_processor.getCurrentProgram(), juce::dontSendNotification);
}

void HeaderBar::setLearnMode (bool on)
{
    m_context.learnMode = on;
    m_learnedTicks = 0;
    if (! on)
    {
        m_waitingID.clear();
        m_context.midi.stopLearning();
    }
    updateLearnButton();
}

void HeaderBar::updateLearnButton()
{
    const bool waiting = m_context.midi.isLearning();
    juce::String label = waiting ? "Move a CC..." : m_context.learnMode ? "Click a knob" : "MIDI Learn";
    if (m_learnedTicks > 0)
        label = m_learn.getButtonText(); // "CC n linked"

    m_learn.setButtonText(label);
    m_learn.setToggleState(waiting || m_context.learnMode || m_learnedTicks > 0, juce::dontSendNotification);
    m_learn.setColour(juce::TextButton::buttonOnColourId, waiting ? gold.darker(0.6f * (1.f - m_context.learnPulse)) : gold);
}

//==============================================================================
void HeaderBar::tick()
{
    // Presets chosen by the host (program change, project reload)
    if (! m_presets.isPopupActive() && m_presets.getSelectedItemIndex() != m_processor.getCurrentProgram())
        m_presets.setSelectedItemIndex(m_processor.getCurrentProgram(), juce::dontSendNotification);

    m_midiLed.tick(m_processor.consumeMidiActivity() ? 1.f : 0.f);
    if (m_isMpe != m_processor.isMpeActive())
    {
        m_isMpe = ! m_isMpe;
        repaint(m_badgeArea);
    }

    // MIDI Learn: say which controller has just been linked
    m_context.midi.applyPendingChanges();
    const auto waitingID = m_context.midi.getLearningParamID();
    if (m_waitingID.isNotEmpty() && waitingID.isEmpty())
        if (const int cc = m_context.midi.getCCForParam(m_waitingID); cc >= 0 && cc != m_previousCC)
        {
            m_learn.setButtonText("CC " + juce::String(cc) + " linked");
            m_learnedTicks = 45;
        }
    if (waitingID != m_waitingID)
        m_previousCC = m_context.midi.getCCForParam(waitingID);
    m_waitingID = waitingID;
    if (waitingID.isNotEmpty())
        m_learnedTicks = 0;
    else if (m_learnedTicks > 0)
        --m_learnedTicks;
    updateLearnButton();

    m_meter.tick(m_processor.getOutputPeak(0), m_processor.getOutputPeak(1));
    m_limiterLed.tick(juce::jlimit(0.f, 1.f, 0.4f + 0.2f * m_processor.getGainReductionDb()) * (m_processor.getGainReductionDb() > 0.05f ? 1.f : 0.f));
}

//==============================================================================
void HeaderBar::paint (juce::Graphics& g)
{
    g.setColour(panel);
    g.fillRect(getLocalBounds());
    g.setColour(border);
    g.fillRect(getLocalBounds().removeFromBottom(1));

    // Mark: five pipes through a windchest
    const float x = 16.f, middle = 0.5f * static_cast<float>(kHeight);
    g.setColour(gold);
    int i = 0;
    for (float height : { 30.f, 26.f, 22.f, 18.f, 14.f })
        g.fillRoundedRectangle(x + 5.f * static_cast<float>(i++), middle + 12.f - height + 3.f, 3.2f, height, 1.2f);
    g.setColour(text);
    g.fillRoundedRectangle(x - 2.f, middle + 3.f, 27.f, 5.f, 2.5f);

    auto area = getLocalBounds().withTrimmedLeft(50);
    g.setFont(font(19.f, true).withExtraKerningFactor(0.08f));
    g.drawText("KHAEN", area.removeFromLeft(86), juce::Justification::centredLeft, false);
    g.setColour(gold);
    g.setFont(laoFont(18.f));
    g.drawText(laoName(), area.removeFromLeft(44), juce::Justification::centredLeft, false);

    const auto badge = m_badgeArea.toFloat().reduced(0.5f);
    g.setColour(m_isMpe ? gold.withAlpha(0.18f) : well);
    g.fillRoundedRectangle(badge, 4.f);
    g.setColour(m_isMpe ? gold : edge);
    g.drawRoundedRectangle(badge, 4.f, 1.f);
    g.setColour(m_isMpe ? gold : textDim);
    g.setFont(font(10.5f, true));
    g.drawText(m_isMpe ? "MPE" : "MIDI", m_badgeArea, juce::Justification::centred, false);

    g.setColour(textDim);
    g.setFont(font(9.f));
    g.drawText("GR", m_limiterLabelArea, juce::Justification::centred, false);
}

void HeaderBar::resized()
{
    auto centred = [](juce::Rectangle<int> r, int height) { return r.withSizeKeepingCentre(r.getWidth(), height); };
    auto b = getLocalBounds().withTrimmedBottom(1);
    b.removeFromLeft(198);
    b.removeFromRight(12);

    m_previous.setBounds(centred(b.removeFromLeft(26), 26));
    b.removeFromLeft(4);
    m_presets.setBounds(centred(b.removeFromLeft(168), 26));
    b.removeFromLeft(4);
    m_next.setBounds(centred(b.removeFromLeft(26), 26));

    b.removeFromLeft(18);
    m_midiLed.setBounds(centred(b.removeFromLeft(22), 22));
    b.removeFromLeft(2);
    m_badgeArea = centred(b.removeFromLeft(42), 20);
    b.removeFromLeft(8);
    m_learn.setBounds(centred(b.removeFromLeft(96), 26));
    b.removeFromLeft(4);
    m_map.setBounds(centred(b.removeFromLeft(42), 26));
    b.removeFromLeft(4);
    m_help.setBounds(centred(b.removeFromLeft(26), 26));

    auto limiter = b.removeFromRight(24);
    m_limiterLabelArea = limiter.withTop(limiter.getBottom() - 20).withHeight(12);
    m_limiterLed.setBounds(limiter.withTrimmedTop(11).withHeight(22));
    b.removeFromRight(6);
    m_meter.setBounds(b.removeFromRight(160).reduced(0, 10).withTrimmedTop(3));
    b.removeFromRight(6);
    m_master.setBounds(b.removeFromRight(48).reduced(0, 4));
}
