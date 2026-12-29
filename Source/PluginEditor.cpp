#include "PluginEditor.h"

KhaenEditor::KhaenEditor (KhaenAudioProcessor& p)
    : AudioProcessorEditor(p),
      m_context { p.getAPVTS(), p.getMidiCCManager() },
      m_header(p, m_context),
      m_reed(p, m_context),
      m_pipes(p),
      m_fx(p, m_context)
{
    setLookAndFeel(&m_lookAndFeel);
    setOpaque(true);

    m_context.showValueTip = [this](KhaenKnob& knob, bool visible) { visible ? m_valueTip.showFor(knob) : m_valueTip.hide(); };
    m_context.openMidiMap  = [this] { if (m_midiMap == nullptr) toggleMidiMappingDialog(); };
    m_header.onMidiMap = [this] { toggleMidiMappingDialog(); };
    m_header.onHelp    = [this] { toggleHelpDialog(); };

    addAndMakeVisible(m_content);
    for (auto* c : std::initializer_list<juce::Component*> { &m_header, &m_reed, &m_pipes, &m_fx })
        m_content.addAndMakeVisible(c);
    m_content.addChildComponent(m_valueTip);

    using namespace KhaenTheme;
    m_content.setSize(baseWidth, baseHeight);
    auto body = m_content.getLocalBounds();
    m_header.setBounds(body.removeFromTop(HeaderBar::kHeight));
    body.reduce(12, 10);
    m_reed.setBounds(body.removeFromLeft(270));
    m_fx.setBounds(body.removeFromRight(334));
    m_pipes.setBounds(body.reduced(10, 0));

    setResizable(true, true);
    if (auto* limits = getConstrainer())
        limits->setFixedAspectRatio(static_cast<double>(baseWidth) / baseHeight);
    setResizeLimits(juce::roundToInt(minScale * baseWidth), juce::roundToInt(minScale * baseHeight),
                    juce::roundToInt(maxScale * baseWidth), juce::roundToInt(maxScale * baseHeight));
    setSize(baseWidth, baseHeight);

    refresh();
    startTimerHz(30);
}

KhaenEditor::~KhaenEditor()
{
    stopTimer();
    juce::PopupMenu::dismissAllActiveMenus();
    if (m_context.midi.isLearning())
        m_context.midi.stopLearning(); // nobody could see that a knob is waiting
    setLookAndFeel(nullptr);
}

//==============================================================================
void KhaenEditor::paint (juce::Graphics& g) { g.fillAll(KhaenTheme::background); }

void KhaenEditor::resized()
{
    m_content.setTransform(juce::AffineTransform::scale(static_cast<float>(getWidth()) / KhaenTheme::baseWidth,
                                                        static_cast<float>(getHeight()) / KhaenTheme::baseHeight));
}

void KhaenEditor::refresh()
{
    m_context.learnPulse = 0.5f + 0.5f * std::sin(0.3f * static_cast<float>(++m_tick)); // about 1.4 Hz

    m_header.tick();
    m_reed.tick();
    m_pipes.tick();
    m_fx.tick();

    const bool learning = m_context.learnMode || m_context.midi.isLearning();
    if (learning || m_learnShown)
        for (auto* knob : m_context.knobs)
            knob->repaint();
    m_learnShown = learning;
}

//==============================================================================
template <typename Dialog>
void KhaenEditor::openDialog (std::unique_ptr<Dialog>& slot, std::unique_ptr<Dialog> dialog)
{
    m_valueTip.hide();
    slot = std::move(dialog);
    // The dialog cannot be destroyed from inside its own click
    slot->onClose = [&slot, safe = juce::Component::SafePointer<juce::Component>(this)]
    {
        juce::MessageManager::callAsync([&slot, safe] { if (safe != nullptr) slot.reset(); });
    };
    m_content.addAndMakeVisible(*slot);
    slot->setBounds(m_content.getLocalBounds());
}

void KhaenEditor::toggleMidiMappingDialog()
{
    if (m_midiMap != nullptr)
        m_midiMap.reset();
    else
        openDialog(m_midiMap, std::make_unique<MidiMappingDialog>(m_context.midi, m_context.apvts));
}

void KhaenEditor::toggleHelpDialog()
{
    if (m_help != nullptr)
        m_help.reset();
    else
        openDialog(m_help, std::make_unique<HelpDialog>());
}
