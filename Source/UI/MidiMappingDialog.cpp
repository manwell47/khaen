#include "MidiMappingDialog.h"

using namespace KhaenTheme;

namespace { constexpr int kRowHeight = 28; }

//==============================================================================
class MidiMappingDialog::Row : public juce::Component
{
public:
    Row (MidiCCManager& midi, const juce::String& paramID, const juce::String& name)
        : m_midi(midi), m_paramID(paramID), m_name(name)
    {
        m_learn.onClick = [this]
        {
            if (m_midi.isLearningParam(m_paramID)) m_midi.stopLearning();
            else                                   m_midi.startLearning(m_paramID);
        };
        m_remove.onClick = [this] { m_midi.clearMapping(m_paramID); };
        addAndMakeVisible(m_learn);
        addAndMakeVisible(m_remove);
        update();
    }

    void update()
    {
        const bool waiting = m_midi.isLearningParam(m_paramID);
        m_cc = m_midi.getCCForParam(m_paramID);
        m_learn.setButtonText(waiting ? "Move a CC..." : "Learn");
        m_learn.setToggleState(waiting, juce::dontSendNotification);
        m_remove.setEnabled(m_cc >= 0);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        g.setColour(border);
        g.fillRect(getLocalBounds().removeFromBottom(1));
        g.setFont(font(12.f));
        g.setColour(text);
        g.drawText(m_name, getLocalBounds().withTrimmedLeft(4).withWidth(210), juce::Justification::centredLeft, true);
        g.setColour(m_cc >= 0 ? gold : textDim);
        g.setFont(font(12.f, m_cc >= 0));
        g.drawText(m_cc >= 0 ? "CC " + juce::String(m_cc) : "-", getLocalBounds().withTrimmedLeft(220).withWidth(60), juce::Justification::centredLeft, false);
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(4, 3).withTrimmedBottom(1);
        m_remove.setBounds(b.removeFromRight(64));
        b.removeFromRight(6);
        m_learn.setBounds(b.removeFromRight(92));
    }

private:
    MidiCCManager& m_midi;
    const juce::String m_paramID, m_name;
    int m_cc = -1;
    juce::TextButton m_learn, m_remove { "Remove" };
};

//==============================================================================
MidiMappingDialog::MidiMappingDialog (MidiCCManager& midi, juce::AudioProcessorValueTreeState& apvts)
    : m_midi(midi)
{
    // Every continuous parameter, in the order of the host's list
    for (auto* param : apvts.processor.getParameters())
        if (auto* p = dynamic_cast<juce::AudioParameterFloat*>(param))
        {
            m_rows.push_back(std::make_unique<Row>(midi, p->paramID, p->getName(64)));
            m_list.addAndMakeVisible(*m_rows.back());
        }

    m_standard.onClick = [this] { m_midi.applyStandardMidiCC(); };
    m_clearAll.onClick = [this] { m_midi.clearAll(); };
    m_save.onClick     = [this] { m_midi.saveAsGlobalDefault(); };
    m_load.onClick     = [this] { m_midi.loadGlobalDefault(); };
    m_close.onClick    = [this] { if (onClose) onClose(); };

    m_viewport.setViewedComponent(&m_list, false);
    m_viewport.setScrollBarsShown(true, false);
    m_viewport.setScrollBarThickness(8);
    for (auto* c : std::initializer_list<juce::Component*> { &m_standard, &m_clearAll, &m_save, &m_load, &m_close, &m_viewport })
        addAndMakeVisible(c);

    m_midi.addListener(this);
}

MidiMappingDialog::~MidiMappingDialog() { m_midi.removeListener(this); }

void MidiMappingDialog::midiMappingsChanged()
{
    for (auto& row : m_rows)
        row->update();
}

//==============================================================================
void MidiMappingDialog::paint (juce::Graphics& g)
{
    g.fillAll(background.withAlpha(0.8f));
    drawCard(g, getCard());
    drawTitle(g, "MIDI Map", getCard().reduced(16, 0).withHeight(44));
}

void MidiMappingDialog::resized()
{
    auto card = getCard().reduced(16, 0);
    m_close.setBounds(card.removeFromTop(44).removeFromRight(26).withSizeKeepingCentre(26, 26));

    auto tools = card.removeFromTop(28);
    const int w = (tools.getWidth() - 18) / 4;
    for (auto* b : { &m_standard, &m_clearAll, &m_save, &m_load })
    {
        b->setBounds(tools.removeFromLeft(w));
        tools.removeFromLeft(6);
    }

    m_viewport.setBounds(card.reduced(0, 10));
    m_list.setSize(m_viewport.getWidth() - 12, kRowHeight * static_cast<int>(m_rows.size()));
    int y = 0;
    for (auto& row : m_rows)
    {
        row->setBounds(0, y, m_list.getWidth(), kRowHeight);
        y += kRowHeight;
    }
}

void MidiMappingDialog::mouseDown (const juce::MouseEvent& e)
{
    if (! getCard().contains(e.getPosition()) && onClose)
        onClose();
}
