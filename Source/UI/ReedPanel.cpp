#include "ReedPanel.h"
#include "ParameterControls.h"
#include "../PluginProcessor.h"
#include <algorithm>

using namespace KhaenTheme;
using Unit = KhaenKnob::Unit;

namespace
{
    constexpr int kTabsHeight = 34, kPad = 12;
    constexpr int kDroneTop = 308, kBendTop = 414;            // page Reed
    constexpr int kMaterialTop = 364, kArticulationTop = 420; // page Timbre
}

ReedPanel::ReedPanel (KhaenAudioProcessor& processor, UiContext& context)
    : m_processor(processor)
{
    m_breath.attach        (context, "blowPressure",   Unit::Percent);
    m_breathSpeed.attach   (context, "breathSpeed",    Unit::Hertz);
    m_resonance.attach     (context, "macroResonance", Unit::Percent);
    m_lipDamping.attach    (context, "lipDamping",     Unit::Percent);
    m_boreReflection.attach(context, "boreReflection", Unit::Percent);

    m_air.attach       (context, "macroAir",        Unit::Percent);
    m_embouchure.attach(context, "macroEmbouchure", Unit::Percent);
    m_stiffness.attach (context, "reedStiffness",   Unit::Percent);
    m_bore.attach      (context, "boreDiameter",    Unit::Millimetres);
    m_suction.attach   (context, "suctionBite",     Unit::Percent);
    m_vocalTract.attach(context, "vocalTract",      Unit::Percent);
    m_tongue.attach    (context, "tongueContact",   Unit::Milliseconds);
    m_velocity.attach  (context, "velocitySens",    Unit::Percent);

    m_choices.push_back(ParameterControls::attach(context.apvts, "droneMode", m_drone));
    m_choices.push_back(ParameterControls::attach(context.apvts, "pitchBendRange", m_bendRange, juce::String::fromUTF8("\xc2\xb1 "), " st"));
    m_choices.push_back(ParameterControls::attach(context.apvts, "material", m_material));
    m_choices.push_back(ParameterControls::attach(context.apvts, "articulation", m_articulation));

    m_drone.setTooltip("Auto: hold a 4th, 5th or octave. Wax: the first two notes held become the drone, and sound while you blow");
    m_clear.setTooltip("Take the wax off the drone reeds");
    m_clear.setComponentID("clearWax");
    m_clear.onClick = [this] { m_processor.clearWax(); };
    m_bendRange.setTooltip("Range of the pitch wheel. MPE controllers use their own");

    for (auto* c : std::initializer_list<juce::Component*> { &m_tabs, &m_breath, &m_breathSpeed, &m_resonance, &m_lipDamping, &m_boreReflection,
                                                             &m_drone, &m_clear, &m_bendRange, &m_air, &m_embouchure, &m_stiffness, &m_bore, &m_suction,
                                                             &m_vocalTract, &m_tongue, &m_velocity, &m_material, &m_articulation })
        addChildComponent(c);

    m_tabs.setVisible(true);
    m_tabs.onChange = [this] { showPage(m_tabs.getSelectedItemIndex()); };
    showPage(0);
}

void ReedPanel::showPage (int page)
{
    m_tabs.setSelectedItemIndex(page, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &m_breath, &m_breathSpeed, &m_resonance, &m_lipDamping, &m_boreReflection,
                                                             &m_drone, &m_clear, &m_bendRange })
        c->setVisible(page == 0);
    for (auto* c : std::initializer_list<juce::Component*> { &m_air, &m_embouchure, &m_stiffness, &m_bore, &m_suction, &m_vocalTract, &m_tongue,
                                                             &m_velocity, &m_material, &m_articulation })
        c->setVisible(page == 1);
    repaint();
}

//==============================================================================
void ReedPanel::tick()
{
    juce::Array<int> waxed;
    for (int note = 0; note < 128; ++note)
        if (m_processor.isNoteWaxed(note))
            waxed.add(note);

    const int mode = m_drone.getSelectedItemIndex();
    bool sounds = m_processor.isSustainedBassHeld();
    if (mode == 2) // there may be air while the reeds are silent, e.g. after a staccato stroke
        sounds = sounds && std::any_of(waxed.begin(), waxed.end(), [this](int note) { return m_processor.isNoteSounding(note); });
    m_drone.setAccent(mode == 2 || sounds ? lacquer : mode == 1 ? gold : edge);
    m_clear.setEnabled(! waxed.isEmpty());

    if (waxed != m_waxed || sounds != m_droneSounds)
    {
        m_waxed = waxed;
        m_droneSounds = sounds;
        repaint(m_waxArea);
    }
}

//==============================================================================
void ReedPanel::paint (juce::Graphics& g)
{
    drawCard(g, getLocalBounds());
    g.setColour(border);
    g.fillRect(1, kTabsHeight - 1, getWidth() - 2, 1);

    auto row = [this](int y, int height) { return juce::Rectangle<int>(kPad, y, getWidth() - 2 * kPad, height); };
    if (m_tabs.getSelectedItemIndex() == 1)
    {
        g.setFont(font(11.f));
        g.setColour(textDim);
        g.drawText("Material",     row(kMaterialTop, 16),     juce::Justification::centredLeft, false);
        g.drawText("Articulation", row(kArticulationTop, 16), juce::Justification::centredLeft, false);
        return;
    }

    g.fillRect(row(kDroneTop - 8, 1));
    g.fillRect(row(kBendTop - 10, 1));
    drawTitle(g, "Drone", row(kDroneTop, 20));
    drawTitle(g, "Pitch Bend", row(kBendTop, 28));

    // The two finger holes that can be waxed
    auto area = m_waxArea;
    const bool wax = m_drone.getSelectedItemIndex() == 2;
    g.setFont(font(11.5f, true));
    if (wax)
        for (int i = 0; i < KhaenSynthesiser::kMaxWaxedNotes; ++i)
        {
            const bool filled = i < m_waxed.size();
            const auto dot = area.removeFromLeft(18).withSizeKeepingCentre(12, 12).toFloat();
            g.setColour(filled ? lacquer : well);
            g.fillEllipse(dot);
            g.setColour(filled ? lacquer.brighter(0.3f) : edge);
            g.drawEllipse(dot, 1.f);
            g.setColour(filled ? text : textDim);
            g.drawText(filled ? noteName(m_waxed[i]) : "-", area.removeFromLeft(36), juce::Justification::centredLeft, false);
        }

    g.setFont(font(11.f));
    g.setColour(m_droneSounds ? lacquer.brighter(0.35f) : textDim);
    g.drawText(m_droneSounds                               ? "Sounding"
               : wax                                       ? (m_waxed.isEmpty() ? "Hold a note to wax it" : "Waiting for breath")
               : m_drone.getSelectedItemIndex() == 1       ? "Hold a 4th, 5th or octave" : "No drone",
               area, wax ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
}

void ReedPanel::resized()
{
    auto b = getLocalBounds();
    m_tabs.setBounds(b.removeFromTop(kTabsHeight).reduced(kPad, 0));
    b.reduce(kPad, 0);

    auto reed = b.withTrimmedTop(6);
    ParameterControls::layOutRow(reed.removeFromTop(126).reduced(0, 6), m_breath, m_breathSpeed, m_resonance);
    ParameterControls::layOutRow(reed.removeFromTop(126).reduced(b.getWidth() / 12, 14), m_lipDamping, m_boreReflection);

    auto droneRow = juce::Rectangle<int>(kPad, kDroneTop + 24, b.getWidth(), 28);
    m_clear.setBounds(droneRow.removeFromRight(56));
    m_drone.setBounds(droneRow.withTrimmedRight(8));
    m_waxArea = { kPad, kDroneTop + 60, b.getWidth(), 22 };
    m_bendRange.setBounds(juce::Rectangle<int>(kPad, kBendTop, b.getWidth(), 28).removeFromRight(96));

    auto timbre = b.withTrimmedTop(6);
    ParameterControls::layOutRow(timbre.removeFromTop(106).reduced(0, 4), m_air, m_embouchure, m_stiffness);
    ParameterControls::layOutRow(timbre.removeFromTop(106).reduced(0, 4), m_bore, m_suction, m_vocalTract);
    ParameterControls::layOutRow(timbre.removeFromTop(106).reduced(b.getWidth() / 6, 4), m_tongue, m_velocity);
    m_material.setBounds(kPad, kMaterialTop + 18, b.getWidth(), 28);
    m_articulation.setBounds(kPad, kArticulationTop + 18, b.getWidth(), 28);
}
