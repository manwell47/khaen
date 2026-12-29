#include "FxPanel.h"
#include "ParameterControls.h"
#include "../PluginProcessor.h"

using namespace KhaenTheme;
using Unit = KhaenKnob::Unit;

namespace
{
    constexpr int kPad = 12, kTabsHeight = 34, kKnobRow = 82, kReverbHeight = 144;
    constexpr int kModeTop = 44, kDelayTop = 174; // inside the top card
}

FxPanel::FxPanel (KhaenAudioProcessor& processor, UiContext& context)
    : m_processor(processor)
{
    m_crystalMix.attach     (context, "crystalMix",      Unit::Percent);
    m_crystalDelay.attach   (context, "crystalDelayMs",  Unit::Milliseconds);
    m_crystalFeedback.attach(context, "crystalFeedback", Unit::Percent);
    m_crystalGrain.attach   (context, "crystalGrainMs",  Unit::Milliseconds);
    m_crystalPitch.attach   (context, "crystalPitch",    Unit::Interval, "Pitch Feedback only");
    m_crystalLoop.attach    (context, "crystalLoopMs",   Unit::Milliseconds);

    m_delayMix.attach     (context, "delayMix",      Unit::Percent);
    m_delayTime.attach    (context, "delayTime",     Unit::Milliseconds);
    m_delayFeedback.attach(context, "delayFeedback", Unit::Percent);
    m_delayHfDamp.attach  (context, "delayHfDamp",   Unit::Percent, "Highs lost in each repeat");
    m_delayWow.attach     (context, "delayWow",      Unit::Percent);
    m_delayFlutter.attach (context, "delayFlutter",  Unit::Percent);

    m_harmonMix.attach   (context, "harmonMix",    Unit::Percent);
    m_harmonShift.attach (context, "harmonShift",  Unit::Interval);
    m_harmonDetune.attach(context, "harmonDetune", Unit::Cents);
    m_harmonSpread.attach(context, "harmonVoices", Unit::Percent);

    m_reverbSize.attach (context, "reverbSize",  Unit::Percent);
    m_reverbDecay.attach(context, "reverbDecay", Unit::Percent);
    m_reverbMix.attach  (context, "reverbMix",   Unit::Percent);
    m_reverbDamp.attach (context, "reverbDamp",  Unit::Percent);
    m_reverbWidth.attach(context, "reverbWidth", Unit::Percent);

    auto& apvts = context.apvts;
    m_choices.push_back(ParameterControls::attach(apvts, "crystalMode",   m_crystalMode));
    m_choices.push_back(ParameterControls::attach(apvts, "delayDivision", m_division));
    m_choices.push_back(ParameterControls::attach(apvts, "reverbPreset",  m_reverbPreset));
    m_switches.push_back(ParameterControls::attach(apvts, "crystalFreeze", m_crystalHold));
    m_switches.push_back(ParameterControls::attach(apvts, "crystalBypass", m_crystalBypass));
    m_switches.push_back(ParameterControls::attach(apvts, "delayPingPong", m_pingPong));
    m_switches.push_back(ParameterControls::attach(apvts, "delaySync",     m_sync));
    m_switches.push_back(ParameterControls::attach(apvts, "delayBypass",   m_delayBypass));
    m_switches.push_back(ParameterControls::attach(apvts, "harmonBypass",  m_harmonBypass));
    m_switches.push_back(ParameterControls::attach(apvts, "reverbBypass",  m_reverbBypass));

    m_crystalHold.setTooltip("Freezes the sound of this moment into a loop");
    m_sync.setTooltip("The delay follows the tempo of the host");
    m_division.setTooltip("Length of the delay when Sync is on");
    m_tap.setTooltip("Click in time to set the delay. Turns Sync off");
    m_tap.setComponentID("tapTempo");
    m_tap.setTriggeredOnMouseDown(true);
    m_tap.onClick = [this] { m_processor.tapTempo(); };
    m_reverbPreset.setTooltip("Space. It sets the five knobs below");
    for (auto* b : { &m_crystalBypass, &m_delayBypass, &m_harmonBypass, &m_reverbBypass })
        b->setColour(juce::ToggleButton::tickColourId, text);

    m_bpm.setJustificationType(juce::Justification::centredRight);
    m_bpm.setBorderSize({ 0, 0, 0, 0 });
    m_bpm.setMinimumHorizontalScale(1.f);
    m_bpm.setFont(font(11.f));
    m_bpm.setColour(juce::Label::textColourId, textDim);
    m_interval.setJustificationType(juce::Justification::centred);
    m_interval.setFont(font(15.f, true));

    for (auto* c : std::initializer_list<juce::Component*> { &m_tabs, &m_crystalMode, &m_crystalMix, &m_crystalDelay, &m_crystalFeedback, &m_crystalGrain,
                                                             &m_crystalPitch, &m_crystalLoop, &m_crystalHold, &m_crystalBypass,
                                                             &m_delayMix, &m_delayTime, &m_delayFeedback, &m_delayHfDamp, &m_delayWow, &m_delayFlutter,
                                                             &m_pingPong, &m_sync, &m_delayBypass, &m_division, &m_tap, &m_bpm,
                                                             &m_harmonMix, &m_harmonShift, &m_harmonDetune, &m_harmonSpread, &m_harmonBypass, &m_interval,
                                                             &m_reverbPreset, &m_reverbSize, &m_reverbDecay, &m_reverbMix, &m_reverbDamp, &m_reverbWidth, &m_reverbBypass })
        addAndMakeVisible(c);

    m_tabs.onChange = [this] { showPage(m_tabs.getSelectedItemIndex()); };
    showPage(0);
}

void FxPanel::showPage (int page)
{
    m_tabs.setSelectedItemIndex(page, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &m_crystalMode, &m_crystalMix, &m_crystalDelay, &m_crystalFeedback, &m_crystalBypass,
                                                             &m_delayMix, &m_delayTime, &m_delayFeedback, &m_delayHfDamp, &m_delayWow, &m_delayFlutter,
                                                             &m_pingPong, &m_sync, &m_delayBypass, &m_division, &m_tap, &m_bpm })
        c->setVisible(page == 0);
    for (auto* c : std::initializer_list<juce::Component*> { &m_harmonMix, &m_harmonShift, &m_harmonDetune, &m_harmonSpread, &m_harmonBypass, &m_interval })
        c->setVisible(page == 1);
    tick();
    repaint();
}

void FxPanel::setDimmed (std::initializer_list<juce::Component*> controls, bool dimmed)
{
    for (auto* c : controls)
        c->setAlpha(dimmed ? 0.45f : 1.f);
}

//==============================================================================
void FxPanel::tick()
{
    // The last two places of the crystallizer depend on its mode
    const bool page0  = m_tabs.getSelectedItemIndex() == 0;
    const bool freeze = m_crystalMode.getSelectedItemIndex() == 2;
    m_crystalGrain.setVisible(page0 && ! freeze);
    m_crystalPitch.setVisible(page0 && ! freeze);
    m_crystalLoop.setVisible(page0 && freeze);
    m_crystalHold.setVisible(page0 && freeze);
    m_crystalPitch.setEnabled(m_crystalMode.getSelectedItemIndex() == 1);

    m_delayTime.setEnabled(! m_sync.getToggleState());
    m_division.setEnabled(m_sync.getToggleState());

    setDimmed({ &m_crystalMode, &m_crystalMix, &m_crystalDelay, &m_crystalFeedback, &m_crystalGrain, &m_crystalPitch, &m_crystalLoop, &m_crystalHold },
              m_crystalBypass.getToggleState());
    setDimmed({ &m_delayMix, &m_delayTime, &m_delayFeedback, &m_delayHfDamp, &m_delayWow, &m_delayFlutter, &m_pingPong, &m_sync, &m_division, &m_tap, &m_bpm },
              m_delayBypass.getToggleState());
    setDimmed({ &m_harmonMix, &m_harmonShift, &m_harmonDetune, &m_harmonSpread, &m_interval }, m_harmonBypass.getToggleState());
    setDimmed({ &m_reverbPreset, &m_reverbSize, &m_reverbDecay, &m_reverbMix, &m_reverbDamp, &m_reverbWidth }, m_reverbBypass.getToggleState());

    m_tap.setColour(juce::TextButton::buttonColourId, raised.interpolatedWith(gold, juce::jlimit(0.f, 1.f, m_processor.getTapFlash())));
    m_bpm.setText(juce::String(m_processor.getCurrentBpm(), 1) + " BPM", juce::dontSendNotification);
    m_interval.setText(m_harmonShift.getValueText(), juce::dontSendNotification);
}

//==============================================================================
void FxPanel::paint (juce::Graphics& g)
{
    drawCard(g, m_topCard);
    drawCard(g, m_reverbCard);

    g.setColour(border);
    g.fillRect(m_topCard.reduced(1, 0).withTop(kTabsHeight - 1).withHeight(1));
    drawTitle(g, "Reverb", m_reverbCard.reduced(kPad, 8).withHeight(24));

    if (m_tabs.getSelectedItemIndex() == 0)
    {
        g.setColour(border);
        g.fillRect(m_topCard.reduced(kPad, 0).withTop(kDelayTop - 10).withHeight(1));
        drawTitle(g, "Tape Delay", m_topCard.reduced(kPad, 0).withTop(kDelayTop).withHeight(24));
    }
}

void FxPanel::resized()
{
    auto b = getLocalBounds();
    m_reverbCard = b.removeFromBottom(kReverbHeight);
    b.removeFromBottom(10);
    m_topCard = b;

    auto row = [](juce::Rectangle<int> card, int y, int height) { return card.reduced(kPad, 0).withTop(card.getY() + y).withHeight(height); };
    auto bypass = [](juce::Rectangle<int> titleRow) { return titleRow.removeFromRight(56).withSizeKeepingCentre(56, 22); };

    auto tabs = row(m_topCard, 0, kTabsHeight);
    m_crystalBypass.setBounds(bypass(tabs));
    m_harmonBypass.setBounds(bypass(tabs));
    m_tabs.setBounds(tabs.withTrimmedRight(72));

    m_crystalMode.setBounds(row(m_topCard, kModeTop, 26));
    const auto crystalKnobs = row(m_topCard, kModeTop + 34, kKnobRow);
    ParameterControls::layOutRow(crystalKnobs, m_crystalMix, m_crystalDelay, m_crystalFeedback, m_crystalGrain, m_crystalPitch);
    m_crystalLoop.setBounds(m_crystalGrain.getBounds());
    m_crystalHold.setBounds(m_crystalPitch.getBounds().withSizeKeepingCentre(50, 28));

    m_delayBypass.setBounds(bypass(row(m_topCard, kDelayTop, 24)));
    ParameterControls::layOutRow(row(m_topCard, kDelayTop + 28, kKnobRow), m_delayMix, m_delayTime, m_delayFeedback, m_delayHfDamp, m_delayWow, m_delayFlutter);
    auto tempo = row(m_topCard, kDelayTop + 118, 26);
    m_pingPong.setBounds(tempo.removeFromLeft(68));
    tempo.removeFromLeft(4);
    m_sync.setBounds(tempo.removeFromLeft(42));
    tempo.removeFromLeft(4);
    m_division.setBounds(tempo.removeFromLeft(66));
    tempo.removeFromLeft(4);
    m_tap.setBounds(tempo.removeFromLeft(38));
    m_bpm.setBounds(tempo);

    m_interval.setBounds(row(m_topCard, 64, 30));
    ParameterControls::layOutRow(row(m_topCard, 108, 102), m_harmonShift, m_harmonDetune);
    ParameterControls::layOutRow(row(m_topCard, 220, 102), m_harmonSpread, m_harmonMix);

    auto reverbTitle = row(m_reverbCard, 8, 24);
    m_reverbBypass.setBounds(bypass(reverbTitle));
    m_reverbPreset.setBounds(reverbTitle.withTrimmedLeft(50).withTrimmedRight(62));
    ParameterControls::layOutRow(row(m_reverbCard, 46, 86), m_reverbSize, m_reverbDecay, m_reverbMix, m_reverbDamp, m_reverbWidth);
}
