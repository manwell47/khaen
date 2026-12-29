#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "BinaryData.h"

//==============================================================================
/** "Studio bamboo": the only place where the colours, fonts and base size of the UI are defined. */
namespace KhaenTheme
{
    // The whole UI is laid out at this size and scaled as one vector drawing
    constexpr int   baseWidth  = 960;
    constexpr int   baseHeight = 560;
    constexpr float minScale   = 0.75f;
    constexpr float maxScale   = 1.5f;

    //==========================================================================
    const juce::Colour background { 0xff171513 };  // warm matte ebony
    const juce::Colour panel      { 0xff221f1c };
    const juce::Colour border     { 0xff342f2a };
    const juce::Colour gold       { 0xffd9a441 };  // golden bamboo: values and active notes
    const juce::Colour lacquer    { 0xffc84b31 };  // vermilion: only for the limiter and the drone
    const juce::Colour text       { 0xfff2ece1 };
    const juce::Colour textDim    { 0xff9c9387 };

    const juce::Colour well       { 0xff1b1916 };  // recessed areas and controls
    const juce::Colour raised     { 0xff2c2824 };  // buttons and knob bodies
    const juce::Colour edge       { 0xff4a433b };  // outline of controls
    const juce::Colour bamboo     { 0xff57482f };  // a pipe at rest

    constexpr float corner = 6.f;

    //==========================================================================
    /** The name of the instrument in Lao: U+0EC1 U+0E84 U+0E99. */
    inline juce::String laoName() { return juce::String::fromUTF8("\xe0\xbb\x81\xe0\xba\x84\xe0\xba\x99"); }

    /**
     * Fonts embedded in the binary. They are created once and live until JUCE shuts down: its glyph
     * cache keeps every typeface that has been drawn, so new ones for each window would pile up.
     */
    struct Typefaces : private juce::DeletedAtShutdown
    {
        ~Typefaces() override { clearSingletonInstance(); }
        JUCE_DECLARE_SINGLETON_INLINE(Typefaces, false)

        juce::Typeface::Ptr regular = load(BinaryData::NotoSansRegular_ttf, BinaryData::NotoSansRegular_ttfSize);
        juce::Typeface::Ptr bold    = load(BinaryData::NotoSansBold_ttf, BinaryData::NotoSansBold_ttfSize);
        juce::Typeface::Ptr lao     = load(BinaryData::NotoSansLaoBold_ttf, BinaryData::NotoSansLaoBold_ttfSize);

    private:
        static juce::Typeface::Ptr load(const char* data, int size)
        {
            return juce::Typeface::createSystemTypefaceFor(data, static_cast<size_t>(size));
        }
    };

    /** The size is that of the em square, like a font size in CSS. */
    inline juce::Font font(float size, bool bold = false)
    {
        const auto* faces = Typefaces::getInstance();
        return juce::Font(juce::FontOptions(bold ? faces->bold : faces->regular).withPointHeight(size));
    }

    inline juce::Font laoFont(float size)
    {
        const auto* faces = Typefaces::getInstance();
        return juce::Font(juce::FontOptions(faces->lao).withPointHeight(size));
    }

    //==========================================================================
    inline void drawCard(juce::Graphics& g, juce::Rectangle<int> area)
    {
        const auto r = area.toFloat().reduced(0.5f);
        g.setColour(panel);
        g.fillRoundedRectangle(r, corner);
        g.setColour(border);
        g.drawRoundedRectangle(r, corner, 1.f);
    }

    inline void drawTitle(juce::Graphics& g, const juce::String& title, juce::Rectangle<int> area)
    {
        g.setColour(text);
        g.setFont(font(12.5f, true));
        g.drawText(title, area, juce::Justification::centredLeft, false);
    }

    inline juce::String noteName(int note) { return juce::MidiMessage::getMidiNoteName(note, true, true, 4); }
}
