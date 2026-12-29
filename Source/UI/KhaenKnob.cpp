#include "KhaenKnob.h"

using namespace KhaenTheme;

juce::String getMusicalIntervalName (float semitones);

namespace
{
    constexpr float kStart = -0.75f * juce::MathConstants<float>::pi;
    constexpr float kEnd   =  0.75f * juce::MathConstants<float>::pi;
    constexpr int   kLabelHeight = 16;
}

KhaenKnob::KhaenKnob (const juce::String& label)
    : juce::Slider(juce::Slider::RotaryVerticalDrag, juce::Slider::NoTextBox)
{
    setName(label);
    setTitle(label);
}

void KhaenKnob::attach (UiContext& context, const juce::String& paramID, Unit unit, const juce::String& hint)
{
    m_context = &context;
    m_hint    = hint;
    setComponentID(paramID);
    m_attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(context.apvts, paramID, *this);
    textFromValueFunction = [unit](double v) { return format(v, unit); }; // the attachment has just set its own
    context.knobs.push_back(this);
}

juce::String KhaenKnob::format (double v, Unit unit)
{
    const juce::String sign = v > 0.0 ? "+" : "";
    switch (unit)
    {
        case Unit::Percent:      return juce::String(juce::roundToInt(100.0 * v)) + " %";
        case Unit::Milliseconds: return (v < 100.0 ? juce::String(v, 1) : juce::String(juce::roundToInt(v))) + " ms";
        case Unit::Decibels:     return sign + juce::String(v, 1) + " dB";
        case Unit::Hertz:        return juce::String(v, 2) + " Hz";
        case Unit::Millimetres:  return juce::String(v, 1) + " mm";
        case Unit::Cents:        return sign + juce::String(v, 1) + " ct";
        case Unit::Interval:     return getMusicalIntervalName(static_cast<float>(v));
    }
    return {};
}

//==============================================================================
void KhaenKnob::paint (juce::Graphics& g)
{
    const float alpha = isEnabled() ? 1.f : 0.35f;
    auto area = getLocalBounds();
    const auto labelArea = area.removeFromBottom(kLabelHeight);

    const float size = static_cast<float>(juce::jmin(area.getWidth(), area.getHeight())) - 4.f;
    const auto  dial = area.toFloat().withSizeKeepingCentre(size, size);
    const auto  centre = dial.getCentre();
    const float radius = 0.5f * size - 2.f;
    const float stroke = juce::jlimit(2.5f, 4.f, 0.07f * size);

    const auto position = static_cast<float>(valueToProportionOfLength(getValue()));
    const float angle = kStart + position * (kEnd - kStart);
    // Ranges that go below zero fill from their zero point
    const float origin = getMinimum() < 0.0 && getMaximum() > 0.0
                           ? kStart + static_cast<float>(valueToProportionOfLength(0.0)) * (kEnd - kStart) : kStart;

    auto arc = [&](float from, float to, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc(centre.x, centre.y, radius, radius, 0.f, juce::jmin(from, to), juce::jmax(from, to), true);
        g.setColour(colour.withMultipliedAlpha(alpha));
        g.strokePath(p, juce::PathStrokeType(stroke, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc(kStart, kEnd, border);
    if (std::abs(angle - origin) > 0.01f)
        arc(origin, angle, gold);

    const float bodyRadius = radius - stroke - 1.5f;
    const auto  body = juce::Rectangle<float>(2.f * bodyRadius, 2.f * bodyRadius).withCentre(centre);
    g.setGradientFill(juce::ColourGradient::vertical(raised.brighter(isMouseOverOrDragging() ? 0.14f : 0.06f).withMultipliedAlpha(alpha), body.getY(),
                                                     raised.darker(0.25f).withMultipliedAlpha(alpha), body.getBottom()));
    g.fillEllipse(body);
    g.setColour(edge.withMultipliedAlpha(alpha));
    g.drawEllipse(body.reduced(0.5f), 1.f);

    g.setColour(text.withMultipliedAlpha(alpha));
    g.drawLine({ centre.getPointOnCircumference(0.45f * bodyRadius, angle), centre.getPointOnCircumference(0.86f * bodyRadius, angle) },
               juce::jmax(2.f, 0.05f * size));

    // MIDI Learn: a ring on the knob that is waiting, and the controller number of the ones that have one
    juce::String label = getName();
    auto labelColour = isMouseOverOrDragging() ? text : textDim;
    if (m_context != nullptr)
    {
        const bool waiting = m_context->midi.isLearningParam(getComponentID());
        if (waiting || m_context->learnMode)
        {
            const float pulse = waiting ? 0.35f + 0.65f * m_context->learnPulse : 0.3f;
            g.setColour(gold.withAlpha(pulse));
            g.drawEllipse(dial.reduced(waiting ? 0.f : 0.75f), waiting ? 2.f : 1.f);

            const int cc = getMappedCC();
            if (waiting || cc >= 0)
            {
                label = waiting ? "Move a CC" : "CC " + juce::String(cc);
                labelColour = gold;
            }
        }
    }
    g.setColour(labelColour.withMultipliedAlpha(alpha));
    g.setFont(getLabelFont());
    g.drawText(label, labelArea.expanded(4, 0), juce::Justification::centred, false);
}

//==============================================================================
void KhaenKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        showMenu();
        return;
    }
    if (m_context != nullptr && m_context->learnMode)
    {
        if (m_context->midi.isLearningParam(getComponentID()))
            m_context->midi.stopLearning();
        else
            m_context->midi.startLearning(getComponentID());
        repaint();
        return;
    }
    if (! isEnabled())
        return;

    m_drag = std::make_unique<ScopedDragNotification>(*this);
    m_dragPosition = valueToProportionOfLength(getValue());
    m_lastMouse = e.position;
    showTip(true);
}

void KhaenKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (m_drag == nullptr)
        return;

    // Relative to the last position, so that pressing or releasing Shift halfway never makes it jump
    const auto moved = e.position - m_lastMouse;
    m_lastMouse = e.position;
    m_dragPosition = juce::jlimit(0.0, 1.0, m_dragPosition + (moved.x - moved.y) * kDragStep * (e.mods.isShiftDown() ? kFine : 1.0));
    setValue(proportionOfLengthToValue(m_dragPosition), juce::sendNotificationSync);
}

void KhaenKnob::mouseUp (const juce::MouseEvent& e)
{
    m_drag.reset();
    if (! contains(e.getPosition()))
        showTip(false);
    repaint();
}

void KhaenKnob::mouseDoubleClick (const juce::MouseEvent& e)
{
    m_drag.reset(); // the second click has started a drag
    if (m_context == nullptr || ! m_context->learnMode)
        juce::Slider::mouseDoubleClick(e);
}

void KhaenKnob::mouseEnter (const juce::MouseEvent&)
{
    showTip(true);
    repaint();
}

void KhaenKnob::mouseExit (const juce::MouseEvent&)
{
    if (m_drag == nullptr)
        showTip(false);
    repaint();
}

void KhaenKnob::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Some systems turn Shift + wheel into a horizontal movement
    const float delta = (std::abs(wheel.deltaY) > std::abs(wheel.deltaX) ? wheel.deltaY : wheel.deltaX) * (wheel.isReversed ? -1.f : 1.f);
    if (! isEnabled() || m_drag != nullptr || delta == 0.f || e.mods.isAnyMouseButtonDown())
        return;

    const double before = getValue();
    const double moved = proportionOfLengthToValue(juce::jlimit(0.0, 1.0, valueToProportionOfLength(before) + 0.15 * delta * (e.mods.isShiftDown() ? kFine : 1.0)));
    // At least one step of the parameter for every notch
    const double step = juce::jmax(std::abs(moved - before), getInterval());

    const ScopedDragNotification gesture(*this);
    setValue(before + (delta > 0.f ? step : -step), juce::sendNotificationSync);
    showTip(true);
}

void KhaenKnob::valueChanged()
{
    if (m_tipVisible)
        showTip(true);
}

//==============================================================================
void KhaenKnob::showTip (bool visible)
{
    m_tipVisible = visible;
    if (m_context != nullptr && m_context->showValueTip)
        m_context->showValueTip(*this, visible);
}

void KhaenKnob::showMenu()
{
    if (m_context == nullptr)
        return;

    showTip(false);
    const auto id = getComponentID();
    const int  cc = getMappedCC();
    const bool waiting = m_context->midi.isLearningParam(id);
    juce::Component::SafePointer<KhaenKnob> self(this);

    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    menu.addSectionHeader(getName() + (cc >= 0 ? " (CC " + juce::String(cc) + ")" : juce::String()));
    menu.addItem(waiting ? "Cancel MIDI Learn" : "MIDI Learn", [self, id, waiting]
    {
        if (self == nullptr) return;
        if (waiting) self->m_context->midi.stopLearning();
        else         self->m_context->midi.startLearning(id);
    });
    menu.addItem("Remove CC", cc >= 0, false, [self, id] { if (self != nullptr) self->m_context->midi.clearMapping(id); });
    menu.addItem("MIDI map...", [self] { if (self != nullptr && self->m_context->openMidiMap) self->m_context->openMidiMap(); });
    menu.addSeparator();
    menu.addItem("Reset to default", isEnabled(), false, [self]
    {
        if (self == nullptr) return;
        const ScopedDragNotification gesture(*self);
        self->setValue(self->getDoubleClickReturnValue(), juce::sendNotificationSync);
    });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this));
}

//==============================================================================
ValueTip::ValueTip()
{
    setInterceptsMouseClicks(false, false);
    setAlwaysOnTop(true);
    setVisible(false);
}

void ValueTip::showFor (KhaenKnob& knob)
{
    m_name   = knob.getName();
    m_value  = knob.getValueText();
    m_detail = knob.getHint();
    if (const int cc = knob.getMappedCC(); cc >= 0)
        m_detail << (m_detail.isEmpty() ? "" : "  |  ") << "CC " << cc;

    auto width = [](const juce::Font& f, const juce::String& s) { return juce::GlyphArrangement::getStringWidthInt(f, s); };
    const int w = 20 + juce::jmax(width(font(13.f, true), m_value), width(font(10.5f), m_name), width(font(10.f), m_detail));
    const int h = m_detail.isEmpty() ? 38 : 52;

    auto* parent = getParentComponent();
    const auto k = parent->getLocalArea(&knob, knob.getLocalBounds());
    const int  y = k.getY() - h >= 0 ? k.getY() - h : k.getBottom() + 2;
    setBounds(juce::Rectangle<int>(k.getCentreX() - w / 2, y, w, h).constrainedWithin(parent->getLocalBounds()));
    setVisible(true);
    repaint();
}

void ValueTip::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced(1.f);
    g.setColour(raised);
    g.fillRoundedRectangle(r, 5.f);
    g.setColour(edge);
    g.drawRoundedRectangle(r, 5.f, 1.f);

    auto b = getLocalBounds().reduced(4, 4);
    g.setColour(textDim);
    g.setFont(font(10.5f));
    g.drawText(m_name, b.removeFromTop(13), juce::Justification::centred, false);
    g.setColour(text);
    g.setFont(font(13.f, true));
    g.drawText(m_value, b.removeFromTop(17), juce::Justification::centred, false);
    g.setColour(textDim);
    g.setFont(font(10.f));
    g.drawText(m_detail, b, juce::Justification::centred, false);
}
