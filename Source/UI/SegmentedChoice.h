#pragma once
#include "KhaenTheme.h"

//==============================================================================
/**
 * SegmentedChoice: a combo box that shows all its options side by side, one click each.
 * Being a ComboBox, it works with a ComboBoxAttachment and with the arrow keys.
 */
class SegmentedChoice : public juce::ComboBox
{
public:
    enum class Style { Segments, Tabs };

    explicit SegmentedChoice (const juce::StringArray& options, Style style = Style::Segments)
        : m_style(style)
    {
        addItemList(options, 1);
    }

    /** Colour of the selected option (Segments only). */
    void setAccent (juce::Colour colour)
    {
        if (colour != m_accent)
        {
            m_accent = colour;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        const bool tabs = m_style == Style::Tabs;
        const float alpha = isEnabled() ? 1.f : 0.4f;
        if (! tabs)
        {
            g.setColour(KhaenTheme::well.withMultipliedAlpha(alpha));
            g.fillRoundedRectangle(r, 4.f);
        }

        for (int i = 0; i < getNumItems(); ++i)
        {
            const auto cell = getCell(i);
            const bool selected = i == getSelectedItemIndex();
            if (tabs)
            {
                if (selected)
                {
                    g.setColour(KhaenTheme::gold);
                    g.fillRect(cell.withTop(cell.getBottom() - 2.f));
                }
            }
            else if (selected)
            {
                g.setColour(m_accent.withMultipliedAlpha(alpha));
                g.fillRoundedRectangle(cell.reduced(2.f), 3.f);
            }

            const auto onAccent = m_accent.getPerceivedBrightness() > 0.55f ? KhaenTheme::background : KhaenTheme::text;
            g.setColour((selected ? (tabs ? KhaenTheme::text : onAccent) : i == m_hovered ? KhaenTheme::text : KhaenTheme::textDim).withMultipliedAlpha(alpha));
            g.setFont(getOptionFont());
            g.drawText(getItemText(i), cell, juce::Justification::centred, false);
        }

        if (! tabs)
        {
            g.setColour(KhaenTheme::edge.withMultipliedAlpha(alpha));
            g.drawRoundedRectangle(r, 4.f, 1.f);
        }
    }

    juce::Font getOptionFont() const { return KhaenTheme::font(m_style == Style::Tabs ? 12.5f : 11.f, true); }

    juce::Rectangle<float> getCell (int index) const
    {
        const float w = static_cast<float>(getWidth()) / static_cast<float>(juce::jmax(1, getNumItems()));
        return { w * static_cast<float>(index), 0.f, w, static_cast<float>(getHeight()) };
    }

    // The label and the popup of the combo box are not used
    void resized() override {}
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (isEnabled() && e.mods.isLeftButtonDown())
            setSelectedItemIndex(indexAt(e), juce::sendNotificationSync);
    }
    void mouseDrag (const juce::MouseEvent&) override {}
    void mouseUp (const juce::MouseEvent&) override {}
    void mouseMove (const juce::MouseEvent& e) override { setHovered(indexAt(e)); }
    void mouseExit (const juce::MouseEvent&) override   { setHovered(-1); }

private:
    int indexAt (const juce::MouseEvent& e)
    {
        return juce::jlimit(0, getNumItems() - 1, e.getEventRelativeTo(this).x * getNumItems() / juce::jmax(1, getWidth()));
    }

    void setHovered (int index)
    {
        if (index != m_hovered)
        {
            m_hovered = index;
            repaint();
        }
    }

    const Style m_style;
    juce::Colour m_accent = KhaenTheme::gold;
    int m_hovered = -1;
};
