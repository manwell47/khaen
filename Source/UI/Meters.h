#pragma once
#include "KhaenTheme.h"

//==============================================================================
/** Vector LED that lights up at once and fades out. Driven by the editor's timer. */
class Led : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Led (juce::Colour colour) : m_colour(colour) {}

    /** One timer step. Level 0..1. */
    void tick (float level)
    {
        const float next = juce::jmax(level, m_level * 0.75f);
        setLevel(next < 0.02f ? 0.f : next);
    }

    void setLevel (float level)
    {
        if (level != m_level)
        {
            m_level = level;
            repaint();
        }
    }

    float getLevel() const { return m_level; }

    void paint (juce::Graphics& g) override
    {
        const auto c = getLocalBounds().toFloat().getCentre();
        const float r = 0.28f * static_cast<float>(juce::jmin(getWidth(), getHeight()));
        auto disc = [&](float radius) { g.fillEllipse(juce::Rectangle<float>(2.f * radius, 2.f * radius).withCentre(c)); };

        if (m_level > 0.f)
        {
            g.setColour(m_colour.withAlpha(0.28f * m_level));
            disc(1.7f * r);
        }
        g.setColour(KhaenTheme::edge);
        disc(r + 1.f);
        g.setColour(KhaenTheme::well.interpolatedWith(m_colour, juce::jmin(1.f, 0.12f + m_level)));
        disc(r);
    }

private:
    const juce::Colour m_colour;
    float m_level = 0.f;
};

//==============================================================================
/** Stereo peak meter of the final output, in dBFS, with peak hold. */
class StereoMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr float kFloorDb = -60.f;

    /** One timer step with the current peak levels (linear gain). */
    void tick (float left, float right)
    {
        bool changed = false;
        for (auto [channel, gain] : { std::pair { &m_channels[0], left }, std::pair { &m_channels[1], right } })
        {
            const float level = toProportion(gain);
            const auto before = *channel;
            channel->level = level;
            if (level >= channel->hold)
            {
                channel->hold = level;
                channel->holdTicks = 30;
            }
            else if (channel->holdTicks > 0)
                --channel->holdTicks;
            else
                channel->hold = juce::jmax(level, channel->hold - 0.02f);
            changed = changed || before.level != channel->level || before.hold != channel->hold;
        }
        if (changed)
            repaint();
    }

    float getLevel (int channel) const { return m_channels[static_cast<size_t>(channel)].level; }

    static float toProportion (float gain)
    {
        return juce::jlimit(0.f, 1.f, juce::jmap(juce::Decibels::gainToDecibels(gain, kFloorDb), kFloorDb, 0.f, 0.f, 1.f));
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        auto scale = b.removeFromBottom(12.f);
        b.removeFromLeft(10.f);
        scale.removeFromLeft(10.f);

        g.setFont(KhaenTheme::font(9.f));
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto row = b.removeFromTop(0.5f * (static_cast<float>(getHeight()) - 12.f)).reduced(0.f, 1.5f);
            g.setColour(KhaenTheme::textDim);
            g.drawText(ch == 0 ? "L" : "R", row.withX(0.f).withWidth(9.f), juce::Justification::centredLeft, false);

            g.setColour(KhaenTheme::well);
            g.fillRoundedRectangle(row, 2.f);
            const auto& c = m_channels[static_cast<size_t>(ch)];
            if (c.level > 0.f)
            {
                g.setGradientFill(juce::ColourGradient::horizontal(KhaenTheme::gold.darker(0.7f), row.getX(), KhaenTheme::gold.brighter(0.15f), row.getRight()));
                g.fillRoundedRectangle(row.withWidth(row.getWidth() * c.level), 2.f);
            }
            if (c.hold > 0.01f)
            {
                g.setColour(KhaenTheme::text);
                g.fillRect(row.withWidth(1.5f).withX(row.getX() + (row.getWidth() - 1.5f) * c.hold));
            }
        }

        g.setColour(KhaenTheme::textDim);
        for (int db : { -48, -24, -12, -6 })
        {
            const float x = scale.getX() + scale.getWidth() * (static_cast<float>(db) - kFloorDb) / -kFloorDb;
            g.drawText(juce::String(db), juce::Rectangle<float>(20.f, scale.getHeight()).withCentre({ x, scale.getCentreY() + 1.f }), juce::Justification::centred, false);
        }
    }

private:
    struct Channel { float level = 0.f, hold = 0.f; int holdTicks = 0; };
    std::array<Channel, 2> m_channels {};
};
