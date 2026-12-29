#include "PipeVisualizer.h"
#include "../PluginProcessor.h"

using namespace KhaenTheme;

namespace
{
    constexpr int kWaveHeight    = 92;
    constexpr int kReadoutHeight = 30;
}

juce::Rectangle<int> PipeVisualizer::getWaveArea() const { return getLocalBounds().reduced(14, 0).removeFromBottom(kWaveHeight); }

//==============================================================================
void PipeVisualizer::tick()
{
    bool changed = false;
    bool below = false, above = false;
    juce::StringArray names;

    for (int note = 0; note < 128; ++note)
    {
        const bool sounding = m_processor.isNoteSounding(note);
        if (sounding)
            names.add(noteName(note));

        if (note < kLowestNote)  { below = below || sounding; continue; }
        if (note > kHighestNote) { above = above || sounding; continue; }

        auto& pipe = m_pipes[static_cast<size_t>(note - kLowestNote)];
        const bool waxed = m_processor.isNoteWaxed(note);
        const float level = sounding ? 1.f : pipe.level < 0.03f ? 0.f : 0.72f * pipe.level;
        changed = changed || level != pipe.level || sounding != pipe.sounding || waxed != pipe.waxed;
        pipe = { level, sounding, waxed };
    }

    const juce::String breath = names.isEmpty() ? "" : m_processor.isBreathInhale() ? "Inhale" : "Exhale";
    changed = changed || below != m_below || above != m_above || names != m_noteNames || breath != m_breath;
    m_below = below;
    m_above = above;
    m_noteNames = names;
    m_breath = breath;

    if (changed)
        repaint(getLocalBounds().withTrimmedBottom(kWaveHeight));

    m_processor.copyRecentOutput(m_wave.data(), static_cast<int>(m_wave.size()));
    const auto range = juce::FloatVectorOperations::findMinAndMax(m_wave.data(), static_cast<int>(m_wave.size()));
    const bool flat = juce::jmax(-range.getStart(), range.getEnd()) < 0.0005f;
    if (! flat || ! m_waveIsFlat)
        repaint(getLocalBounds().removeFromBottom(kWaveHeight));
    m_waveIsFlat = flat;
}

//==============================================================================
void PipeVisualizer::paint (juce::Graphics& g)
{
    drawCard(g, getLocalBounds());
    auto b = getLocalBounds().reduced(14, 0);
    drawReadout(g, b.removeFromTop(kReadoutHeight));

    const auto wave = getWaveArea();
    g.setColour(border);
    g.fillRect(wave.withHeight(1));
    drawWave(g, wave.withTrimmedTop(1).reduced(0, 12).toFloat());

    b.removeFromBottom(kWaveHeight);
    drawPipes(g, b.reduced(0, 6).toFloat());
}

void PipeVisualizer::drawReadout (juce::Graphics& g, juce::Rectangle<int> area)
{
    area.removeFromTop(4);
    g.setFont(font(12.5f, true));
    g.setColour(m_noteNames.isEmpty() ? textDim : text);

    juce::StringArray shown(m_noteNames);
    constexpr int kMaxShown = 7;
    if (shown.size() > kMaxShown)
    {
        shown.removeRange(kMaxShown, shown.size());
        shown.add("+" + juce::String(m_noteNames.size() - kMaxShown));
    }
    g.drawText(shown.isEmpty() ? "Pipes" : shown.joinIntoString("  "), area, juce::Justification::centredLeft, false);

    g.setFont(font(11.f));
    g.setColour(textDim);
    g.drawText(m_breath, area, juce::Justification::centredRight, false);
}

void PipeVisualizer::drawPipes (juce::Graphics& g, juce::Rectangle<float> area)
{
    const auto labels = area.removeFromBottom(16.f);
    const float pitch = area.getWidth() / static_cast<float>(kNumPipes);
    const float width = pitch - 1.6f;

    // The windchest (tao) crosses every pipe; the longer part of each pipe is above it
    const float chestY = area.getY() + 0.70f * area.getHeight(), chestH = 0.095f * area.getHeight();
    const float maxAbove = chestY - area.getY(), maxBelow = area.getBottom() - chestY - chestH;
    auto lengthOf = [](int index) { return std::pow(2.f, -0.45f * static_cast<float>(index) / 12.f); };

    for (int i = 0; i < kNumPipes; ++i)
    {
        const auto& pipe = m_pipes[static_cast<size_t>(i)];
        const float length = lengthOf(i);
        const float x = area.getX() + pitch * static_cast<float>(i) + 0.8f;
        const float top = chestY - maxAbove * length, bottom = chestY + chestH + maxBelow * length;
        const juce::Rectangle<float> body(x, top, width, bottom - top);

        const bool blackKey = juce::MidiMessage::isMidiNoteBlack(kLowestNote + i);
        const auto lit  = pipe.waxed ? lacquer : gold;
        const auto base = (blackKey ? bamboo.darker(0.28f) : bamboo).interpolatedWith(lit, pipe.level);

        if (pipe.level > 0.f)
        {
            g.setColour(lit.withAlpha(0.16f * pipe.level));
            g.fillRoundedRectangle(body.expanded(3.5f, 3.f), 4.f);
        }
        g.setGradientFill(juce::ColourGradient::horizontal(base.brighter(0.22f), body.getX(), base.darker(0.45f), body.getRight()));
        g.fillRoundedRectangle(body, 1.8f);

        // Bamboo nodes
        g.setColour(background.withAlpha(0.45f));
        for (float node : { 0.22f, 0.5f, 0.78f })
            g.fillRect(x, top + node * (chestY - top), width, 1.f);
    }

    const auto chest = juce::Rectangle<float>(area.getX(), chestY, area.getWidth(), chestH).expanded(5.f, 0.f);
    g.setGradientFill(juce::ColourGradient::vertical(juce::Colour(0xff4b3526), chest.getY(), juce::Colour(0xff2a1d15), chest.getBottom()));
    g.fillRoundedRectangle(chest, 0.45f * chestH);
    g.setColour(juce::Colour(0xff6b4d37));
    g.drawRoundedRectangle(chest, 0.45f * chestH, 1.f);

    // Finger holes, just above the windchest: covered with wax, or lit while the pipe sounds
    for (int i = 0; i < kNumPipes; ++i)
    {
        const auto& pipe = m_pipes[static_cast<size_t>(i)];
        const juce::Point<float> hole(area.getX() + pitch * (static_cast<float>(i) + 0.5f), chestY - 9.f);
        const float r = pipe.waxed ? 0.62f * pitch : 0.2f * pitch;
        const auto dot = juce::Rectangle<float>(2.f * r, 2.f * r).withCentre(hole);
        if (pipe.waxed)
        {
            g.setColour(background);
            g.fillEllipse(dot.expanded(1.2f));
        }
        g.setColour(pipe.waxed ? lacquer.brighter(0.25f * pipe.level) : background.withAlpha(0.8f).interpolatedWith(text, pipe.level));
        g.fillEllipse(dot);
    }

    g.setFont(font(10.f));
    for (int note = kLowestNote; note <= kHighestNote; note += 12)
    {
        const float x = area.getX() + pitch * (static_cast<float>(note - kLowestNote) + 0.5f);
        auto cell = juce::Rectangle<float>(24.f, labels.getHeight()).withCentre({ x, labels.getCentreY() + 1.f });
        cell.setX(juce::jlimit(labels.getX() - 3.f, labels.getRight() - 21.f, cell.getX()));
        g.setColour(textDim);
        g.drawText(noteName(note), cell, juce::Justification::centred, false);
    }

    // Notes that have no pipe here
    auto arrow = [&](bool active, float tip, float back)
    {
        if (! active)
            return;
        juce::Path p;
        p.addTriangle(tip, chest.getCentreY(), back, chest.getCentreY() - 5.f, back, chest.getCentreY() + 5.f);
        g.setColour(gold);
        g.fillPath(p);
    };
    arrow(m_below, chest.getX() + 4.f, chest.getX() + 11.f);
    arrow(m_above, chest.getRight() - 4.f, chest.getRight() - 11.f);
}

void PipeVisualizer::drawWave (juce::Graphics& g, juce::Rectangle<float> area)
{
    g.setColour(border);
    g.fillRect(area.withSizeKeepingCentre(area.getWidth(), 1.f));
    if (m_waveIsFlat)
        return;

    // Start at the steepest upward zero crossing of the first half, so that the picture stands still
    size_t start = 0;
    float steepest = 0.f;
    for (size_t i = 8; i + 8 < kWaveSamples; ++i)
        if (m_wave[i] <= 0.f && m_wave[i + 1] > 0.f && m_wave[i + 8] - m_wave[i - 8] > steepest)
        {
            steepest = m_wave[i + 8] - m_wave[i - 8];
            start = i;
        }

    const auto yFor = [&](float s) { return area.getCentreY() - 0.5f * area.getHeight() * juce::jlimit(-1.f, 1.f, 1.6f * s); };
    juce::Path line;
    for (int x = 0; x <= 256; ++x)
    {
        const size_t i = start + static_cast<size_t>(x) * (kWaveSamples - 1) / 256;
        const juce::Point<float> p(area.getX() + area.getWidth() * static_cast<float>(x) / 256.f, yFor(m_wave[i]));
        x == 0 ? line.startNewSubPath(p) : line.lineTo(p);
    }

    juce::Path fill(line);
    fill.lineTo(area.getRight(), area.getCentreY());
    fill.lineTo(area.getX(), area.getCentreY());
    fill.closeSubPath();
    g.setColour(gold.withAlpha(0.14f));
    g.fillPath(fill);
    g.setColour(gold);
    g.strokePath(line, juce::PathStrokeType(1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
