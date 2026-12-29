#pragma once
#include "PluginProcessor.h"
#include "UI/FxPanel.h"
#include "UI/HeaderBar.h"
#include "UI/HelpDialog.h"
#include "UI/KhaenLookAndFeel.h"
#include "UI/MidiMappingDialog.h"
#include "UI/PipeVisualizer.h"
#include "UI/ReedPanel.h"

//==============================================================================
/**
 * KhaenEditor: the plugin window.
 *
 *   +--------------------------------------------------------------+
 *   | HeaderBar: brand, presets, MIDI, master, output meter        |
 *   +----------------+----------------------+----------------------+
 *   | ReedPanel      | PipeVisualizer       | FxPanel              |
 *   +----------------+----------------------+----------------------+
 *
 * Everything lives in m_content, which always measures 960 x 560 and is scaled as a whole
 * (75 % to 150 %), so the layout is the same at every size.
 *
 * It holds no state of the instrument. Parameters go through APVTS attachments; a 30 Hz timer
 * reads the lock-free display data of the processor. Opening it never changes a parameter.
 */
class KhaenEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit KhaenEditor (KhaenAudioProcessor&);
    ~KhaenEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    /** One step of the 30 Hz timer: brings the display up to date. */
    void refresh();

    void showReedPage (int page) { m_reed.showPage(page); }
    void showFxPage (int page)   { m_fx.showPage(page); }
    void setLearnMode (bool on)  { m_header.setLearnMode(on); }
    void toggleMidiMappingDialog();
    void toggleHelpDialog();

private:
    void timerCallback() override { refresh(); }

    template <typename Dialog>
    void openDialog (std::unique_ptr<Dialog>& slot, std::unique_ptr<Dialog> dialog);

    KhaenLookAndFeel m_lookAndFeel; // first, because every component uses it until it is destroyed
    UiContext        m_context;

    juce::Component  m_content;
    HeaderBar        m_header;
    ReedPanel        m_reed;
    PipeVisualizer   m_pipes;
    FxPanel          m_fx;
    ValueTip         m_valueTip;
    juce::TooltipWindow m_tooltips { &m_content, 600 };

    std::unique_ptr<MidiMappingDialog> m_midiMap;
    std::unique_ptr<HelpDialog>        m_help;

    int  m_tick = 0;
    bool m_learnShown = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KhaenEditor)
};
