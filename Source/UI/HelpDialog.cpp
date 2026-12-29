#include "HelpDialog.h"

using namespace KhaenTheme;

namespace
{
    // Lines that start with "# " are headings
    const char* const kIntro =
        "# The khaen\n"
        "The khaen is the traditional free-reed mouth organ of Laos and Isan. It usually has 14 or 16 bamboo pipes that go "
        "through a wooden windchest (tao). It sounds both when blowing and when drawing air, so it can hold a continuous "
        "drone under the melody. UNESCO lists it as Intangible Cultural Heritage of Humanity.\n\n"
        "# How the sound is made\n"
        "This is a synthesizer; it does not play recordings. Each note adds up to 28 harmonics, whose levels depend on the "
        "stiffness of the reed, the breath and the lips. The sound then goes through a gentle saturation that grows with the "
        "pressure, through the resonances of the pipe, set by its material, diameter and wall reflection, and through the "
        "formants of the player's mouth.\n\n"
        "# The window\n"
        "On the left, the breath and the reed. In the centre, the pipes: gold for sounding notes and vermilion for waxed ones, "
        "over the output waveform. On the right, the effects. Drag the lower right corner to resize the window.\n";

    const char* const kPlaying =
        "# Breath\n"
        "Key velocity sets the strength of the breath. With an MPE controller, the pressure and slide of each finger act on its "
        "own note. There are 16 voices; the next note takes over the oldest one.\n\n"
        "# Breath keys (C1 to B1)\n"
        "They make no sound: they accent the notes being held. C1, E1, F#1, G1, G#1 and A#1 blow; the others draw.\n\n"
        "# Drone\n"
        "Off: no drone.\n"
        "Auto: hold two notes exactly a fourth, fifth or octave apart for 150 ms, and the breath stays on suction until you let go.\n"
        "Wax: like the wax that closes a finger hole of the khaen. The first two keys held for 150 ms are waxed, and sound under "
        "the melody while there is air: a key down, the sustain pedal (CC 64) or a breath controller (CC 2). When the air stops "
        "they hang on for 400 ms and fade, ready for the next phrase. Clear takes the wax off; so does changing the mode.\n\n"
        "# Articulation\n"
        "Legato joins the notes, Portato separates them with the tongue, Staccato shortens them and Slap Tongue gives a sharp hit.\n\n"
        "# Emergency stop\n"
        "CC 123 releases every note and lets the effect tails fade. CC 120 cuts notes and tails.\n";

    const char* const kControls =
        "# Knobs\n"
        "Drag to turn, and hold Shift for fine adjustment. Double-click to go back to the default. Right-click for the MIDI menu.\n\n"
        "# MIDI Learn\n"
        "Press MIDI Learn, click a knob and move a controller on your keyboard. Map shows all the assignments.\n\n"
        "# Reed page\n"
        "Breath: breath pressure. Breath Speed: rate of the breathing swell. Resonance: pipe resonance. "
        "Lip Damping: tighter lips, darker sound. Bore Reflection: harder walls, more resonance. "
        "Pitch Bend: range of the pitch wheel; MPE controllers use their own.\n\n"
        "# Timbre page\n"
        "Air and Embouchure: macros for breath and stiffness. Stiffness: brightness of the reed. Bore Diameter: width of the pipe. "
        "Suction Bite: character of the drawn breath. Vocal Tract: mouth formant, from u to i. Tongue Time: length of the staccato. "
        "Velocity Sens: how much key velocity matters. Material and Articulation.\n\n"
        "# Output\n"
        "Master sets the level. After it, a limiter keeps the output at or below -0.3 dBFS; the GR light turns on while it works.\n";

    const char* const kEffects =
        "# Crystallizer\n"
        "Chops the sound into grains. Reverse Echo repeats them backwards, Pitch Feedback transposes them on each pass (Pitch knob), "
        "and Freeze repeats one moment while Hold is on (Loop knob).\n\n"
        "# Tape Delay\n"
        "Time, Feedback and Mix, with the tape fluctuations Wow and Flutter. HF Damp: highs lost in each repeat. Ping-Pong alternates "
        "the sides. Sync follows the tempo of the host with the chosen note value. Tap sets the time by hand and turns Sync off. "
        "The tempo in use is shown next to it.\n\n"
        "# Harmonizer\n"
        "Adds a transposed voice (Shift) with fine tuning (Detune) and stereo width (Spread).\n\n"
        "# Reverb\n"
        "The selector picks one of five spaces inspired by Laos and sets the five knobs, which you can then adjust.\n\n"
        "# Bypass\n"
        "Each effect has its own Bypass: while it is on, the sound passes through untouched.\n";
}

HelpDialog::HelpDialog()
    : m_sections({ "Introduction", "Playing", "Controls", "Effects" }, SegmentedChoice::Style::Tabs)
{
    m_text.setMultiLine(true);
    m_text.setReadOnly(true);
    m_text.setCaretVisible(false);
    m_text.setScrollbarsShown(true);
    m_text.setLineSpacing(1.15f);
    m_sections.onChange = [this] { showSection(m_sections.getSelectedItemIndex()); };
    m_close.onClick = [this] { if (onClose) onClose(); };

    addAndMakeVisible(m_sections);
    addAndMakeVisible(m_text);
    addAndMakeVisible(m_close);
    showSection(0);
}

void HelpDialog::showSection (int index)
{
    m_sections.setSelectedItemIndex(index, juce::dontSendNotification);
    const std::array<const char*, 4> sections { kIntro, kPlaying, kControls, kEffects };

    m_text.clear();
    for (const auto& line : juce::StringArray::fromLines(juce::String::fromUTF8(sections[static_cast<size_t>(index)])))
    {
        const bool heading = line.startsWith("# ");
        m_text.setFont(heading ? font(14.f, true) : font(13.f));
        m_text.setColour(juce::TextEditor::textColourId, heading ? gold : text);
        m_text.insertTextAtCaret((heading ? line.substring(2) : line) + "\n");
    }
    m_text.setCaretPosition(0);
}

void HelpDialog::paint (juce::Graphics& g)
{
    g.fillAll(background.withAlpha(0.8f));
    drawCard(g, getCard());
    g.setColour(border);
    g.fillRect(getCard().withHeight(1).translated(0, 43));
}

void HelpDialog::resized()
{
    auto card = getCard().reduced(16, 0);
    auto top = card.removeFromTop(44);
    m_close.setBounds(top.removeFromRight(26).withSizeKeepingCentre(26, 26));
    m_sections.setBounds(top.removeFromLeft(440));
    m_text.setBounds(card.reduced(0, 14));
}

void HelpDialog::mouseDown (const juce::MouseEvent& e)
{
    if (! getCard().contains(e.getPosition()) && onClose)
        onClose();
}
