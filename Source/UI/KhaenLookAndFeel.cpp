#include "KhaenLookAndFeel.h"

using namespace KhaenTheme;

KhaenLookAndFeel::KhaenLookAndFeel()
{
    setColourScheme({ background, well, panel, edge, text, raised, background, gold, text });

    setColour(juce::ResizableWindow::backgroundColourId, background);
    setColour(juce::DocumentWindow::textColourId,        text);

    setColour(juce::TextButton::buttonColourId,   raised);
    setColour(juce::TextButton::buttonOnColourId, gold);
    setColour(juce::TextButton::textColourOffId,  text);
    setColour(juce::TextButton::textColourOnId,   background);

    setColour(juce::ToggleButton::textColourId,         text);
    setColour(juce::ToggleButton::tickColourId,         gold);
    setColour(juce::ToggleButton::tickDisabledColourId, textDim);

    setColour(juce::ComboBox::backgroundColourId, well);
    setColour(juce::ComboBox::textColourId,       text);
    setColour(juce::ComboBox::outlineColourId,    edge);
    setColour(juce::ComboBox::arrowColourId,      textDim);

    setColour(juce::PopupMenu::backgroundColourId,            panel);
    setColour(juce::PopupMenu::textColourId,                  text);
    setColour(juce::PopupMenu::headerTextColourId,            textDim);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, gold);
    setColour(juce::PopupMenu::highlightedTextColourId,       background);

    setColour(juce::Label::textColourId, text);
    setColour(juce::ScrollBar::thumbColourId, edge);
    setColour(juce::TextEditor::backgroundColourId,     juce::Colours::transparentBlack);
    setColour(juce::TextEditor::textColourId,           text);
    setColour(juce::TextEditor::outlineColourId,        juce::Colours::transparentBlack);
    setColour(juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    setColour(juce::TextEditor::highlightColourId,      gold.withAlpha(0.35f));
}

juce::Typeface::Ptr KhaenLookAndFeel::getTypefaceForFont (const juce::Font& f)
{
    if (f.getTypefaceName() == juce::Font::getDefaultSansSerifFontName())
        return font(f.getHeight(), f.isBold()).getTypefacePtr();
    return LookAndFeel_V4::getTypefaceForFont(f);
}

//==============================================================================
void KhaenLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& colour, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const float alpha = b.isEnabled() ? 1.f : 0.4f;

    g.setColour((down ? colour.darker(0.15f) : highlighted ? colour.brighter(0.12f) : colour).withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(r, 4.f);
    g.setColour((b.getToggleState() ? colour : edge).withMultipliedAlpha(alpha));
    g.drawRoundedRectangle(r, 4.f, 1.f);
}

juce::Font KhaenLookAndFeel::getTextButtonFont (juce::TextButton&, int) { return font(11.f, true); }

void KhaenLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setFont(getTextButtonFont(b, b.getHeight()));
    g.setColour(b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId)
                    .withMultipliedAlpha(b.isEnabled() ? 1.f : 0.4f));
    g.drawText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

void KhaenLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool down)
{
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const float alpha = b.isEnabled() ? 1.f : 0.4f;
    const auto accent = b.findColour(juce::ToggleButton::tickColourId);
    const bool isOn = b.getToggleState();

    g.setColour((isOn ? accent.withAlpha(0.18f) : highlighted || down ? raised : well).withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(r, 4.f);
    g.setColour((isOn ? accent : edge).withMultipliedAlpha(alpha));
    g.drawRoundedRectangle(r, 4.f, 1.f);

    g.setColour((isOn ? accent : textDim).withMultipliedAlpha(alpha));
    g.setFont(font(11.f, true));
    g.drawText(b.getButtonText(), b.getLocalBounds(), juce::Justification::centred, false);
}

//==============================================================================
void KhaenLookAndFeel::drawComboBox (juce::Graphics& g, int width, int height, bool, int, int, int, int, juce::ComboBox& box)
{
    const auto r = juce::Rectangle<int>(width, height).toFloat().reduced(0.5f);
    const float alpha = box.isEnabled() ? 1.f : 0.4f;
    g.setColour(box.findColour(juce::ComboBox::backgroundColourId).withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(r, 4.f);
    g.setColour((box.isMouseOver(true) ? textDim : box.findColour(juce::ComboBox::outlineColourId)).withMultipliedAlpha(alpha));
    g.drawRoundedRectangle(r, 4.f, 1.f);

    const float cx = r.getRight() - 12.f, cy = r.getCentreY();
    juce::Path arrow;
    arrow.startNewSubPath(cx - 3.5f, cy - 1.75f);
    arrow.lineTo(cx, cy + 1.75f);
    arrow.lineTo(cx + 3.5f, cy - 1.75f);
    g.setColour(box.findColour(juce::ComboBox::arrowColourId).withMultipliedAlpha(alpha));
    g.strokePath(arrow, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Font KhaenLookAndFeel::getComboBoxFont (juce::ComboBox& box) { return font(box.getHeight() < 26 ? 11.f : 12.f); }

void KhaenLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds(6, 1, box.getWidth() - 25, box.getHeight() - 2);
    label.setBorderSize({ 0, 2, 0, 0 });
    label.setMinimumHorizontalScale(1.f);
    label.setFont(getComboBoxFont(box));
}

juce::PopupMenu::Options KhaenLookAndFeel::getOptionsForComboBoxPopupMenu (juce::ComboBox& box, juce::Label& label)
{
    auto options = LookAndFeel_V4::getOptionsForComboBoxPopupMenu(box, label);
    return box.getNumItems() > 24 ? options.withMinimumNumColumns(4) : options;
}

//==============================================================================
void KhaenLookAndFeel::drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int width, int height, const juce::PopupMenu::Options&)
{
    g.fillAll(panel);
    g.setColour(edge);
    g.drawRect(0, 0, width, height);
}

juce::Font KhaenLookAndFeel::getPopupMenuFont() { return font(12.5f); }

//==============================================================================
juce::TextLayout KhaenLookAndFeel::layoutTooltip (const juce::String& tip)
{
    juce::AttributedString s;
    s.append(tip, font(11.5f), text);
    juce::TextLayout layout;
    layout.createLayoutWithBalancedLineLengths(s, 260.f);
    return layout;
}

juce::Rectangle<int> KhaenLookAndFeel::getTooltipBounds (const juce::String& tip, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    const auto layout = layoutTooltip(tip);
    const int w = juce::roundToInt(layout.getWidth()) + 18, h = juce::roundToInt(layout.getHeight()) + 12;
    return juce::Rectangle<int>(pos.x > parent.getCentreX() ? pos.x - w - 10 : pos.x + 14,
                                pos.y > parent.getCentreY() ? pos.y - h - 6 : pos.y + 14, w, h).constrainedWithin(parent);
}

void KhaenLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& tip, int width, int height)
{
    const auto r = juce::Rectangle<int>(width, height).toFloat();
    g.fillAll(raised);
    g.setColour(edge);
    g.drawRect(r, 1.f);
    layoutTooltip(tip).draw(g, r.reduced(9.f, 6.f));
}

void KhaenLookAndFeel::drawCornerResizer (juce::Graphics& g, int width, int height, bool over, bool dragging)
{
    g.setColour(over || dragging ? gold : edge);
    const auto w = static_cast<float>(width), h = static_cast<float>(height);
    for (float offset : { 0.45f, 0.75f })
        g.drawLine(w * offset, h - 2.f, w - 2.f, h * offset, 1.25f);
}
