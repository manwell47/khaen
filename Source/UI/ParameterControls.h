#pragma once
#include "KhaenTheme.h"
#include <memory>

//==============================================================================
/** Lists and attachments shared by the panels. The component ID of every control is its parameter ID. */
namespace ParameterControls
{
    using APVTS = juce::AudioProcessorValueTreeState;

    /** A combo box with one item for each value of a choice or integer parameter. */
    inline std::unique_ptr<APVTS::ComboBoxAttachment> attach (APVTS& apvts, const juce::String& paramID, juce::ComboBox& box,
                                                              const juce::String& prefix = {}, const juce::String& suffix = {})
    {
        box.setComponentID(paramID);
        if (box.getNumItems() == 0)
        {
            auto* param = apvts.getParameter(paramID);
            if (auto* choice = dynamic_cast<juce::AudioParameterChoice*>(param))
                box.addItemList(choice->choices, 1);
            else if (auto* integer = dynamic_cast<juce::AudioParameterInt*>(param))
                for (int v = integer->getRange().getStart(); v <= integer->getRange().getEnd(); ++v)
                    box.addItem(prefix + juce::String(v) + suffix, box.getNumItems() + 1);
        }
        return std::make_unique<APVTS::ComboBoxAttachment>(apvts, paramID, box);
    }

    inline std::unique_ptr<APVTS::ButtonAttachment> attach (APVTS& apvts, const juce::String& paramID, juce::ToggleButton& button)
    {
        button.setComponentID(paramID);
        return std::make_unique<APVTS::ButtonAttachment>(apvts, paramID, button);
    }

    /** Splits a row into equal cells, one for each component. */
    template <typename... Components>
    void layOutRow (juce::Rectangle<int> row, Components&... components)
    {
        int left = static_cast<int>(sizeof...(components));
        (components.setBounds(row.removeFromLeft(row.getWidth() / left--)), ...);
    }
}
