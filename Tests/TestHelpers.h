#pragma once
// Rendering and measuring helpers shared by the phase test suites.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>

namespace
{
    constexpr double kSampleRate = 48000.0;
    constexpr int    kBlockSize  = 256;

    //==========================================================================
    struct Event
    {
        double seconds;
        juce::MidiMessage message;
    };

    [[maybe_unused]] juce::MidiMessage on(int note, int velocity = 100, int channel = 1)
    {
        return juce::MidiMessage::noteOn(channel, note, static_cast<juce::uint8>(velocity));
    }
    [[maybe_unused]] juce::MidiMessage off(int note, int channel = 1)         { return juce::MidiMessage::noteOff(channel, note); }
    [[maybe_unused]] juce::MidiMessage cc(int number, int value, int channel = 1) { return juce::MidiMessage::controllerEvent(channel, number, value); }

    using BlockCallback = std::function<void(int blockIndex)>;

    /** Renders events through the processor; each event keeps its sample position. */
    [[maybe_unused]] juce::AudioBuffer<float> render(KhaenAudioProcessor& proc, const std::vector<Event>& events, double seconds,
                                    const BlockCallback& afterBlock = {})
    {
        const int numBlocks = static_cast<int>(std::ceil(seconds * kSampleRate / kBlockSize));
        juce::AudioBuffer<float> out(2, numBlocks * kBlockSize);
        juce::AudioBuffer<float> block(2, kBlockSize);

        for (int b = 0; b < numBlocks; ++b)
        {
            juce::MidiBuffer midi;
            for (const auto& e : events)
            {
                const int pos = juce::roundToInt(e.seconds * kSampleRate);
                if (pos >= b * kBlockSize && pos < (b + 1) * kBlockSize)
                    midi.addEvent(e.message, pos - b * kBlockSize);
            }

            block.clear();
            proc.processBlock(block, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom(ch, b * kBlockSize, block, ch, 0, kBlockSize);

            if (afterBlock)
                afterBlock(b);
        }
        return out;
    }

    [[maybe_unused]] int at(double seconds) { return juce::roundToInt(seconds * kSampleRate); }

    [[maybe_unused]] float rmsDb(const juce::AudioBuffer<float>& b, double from, double to)
    {
        const int start = at(from);
        const int len   = juce::jmin(at(to), b.getNumSamples()) - start;
        return juce::Decibels::gainToDecibels(b.getRMSLevel(0, start, len), -200.0f);
    }

    [[maybe_unused]] float peakDb(const juce::AudioBuffer<float>& b)
    {
        return juce::Decibels::gainToDecibels(b.getMagnitude(0, b.getNumSamples()), -200.0f);
    }

    [[maybe_unused]] float noteHz(double note) { return static_cast<float>(440.0 * std::pow(2.0, (note - 69.0) / 12.0)); }

    /** Hann-windowed level of one frequency, in dBFS. */
    [[maybe_unused]] float toneDb(const juce::AudioBuffer<float>& b, double from, double to, double hz)
    {
        const int start = at(from), n = at(to) - at(from);
        const float* d = b.getReadPointer(0);
        double re = 0.0, im = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * i / n);
            const double p = juce::MathConstants<double>::twoPi * hz * i / kSampleRate;
            re += w * d[start + i] * std::cos(p);
            im += w * d[start + i] * std::sin(p);
        }
        return static_cast<float>(juce::Decibels::gainToDecibels(4.0 * std::sqrt(re * re + im * im) / n, -200.0));
    }

    /** Fundamental frequency through normalised autocorrelation with parabolic interpolation. */
    [[maybe_unused]] double measureHz(const juce::AudioBuffer<float>& b, double from)
    {
        constexpr int window = 4096;
        const int maxLag = static_cast<int>(kSampleRate / 30.0), minLag = 8;
        const float* d = b.getReadPointer(0) + at(from);

        std::vector<double> r(static_cast<size_t>(maxLag + 2), 0.0);
        double best = 0.0;
        for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
        {
            double xy = 0.0, xx = 0.0, yy = 0.0;
            for (int i = 0; i < window; ++i)
            {
                xy += static_cast<double>(d[i]) * d[i + lag];
                xx += static_cast<double>(d[i]) * d[i];
                yy += static_cast<double>(d[i + lag]) * d[i + lag];
            }
            r[static_cast<size_t>(lag)] = xy / std::sqrt(xx * yy + 1.0e-20);
            if (lag >= minLag && lag <= maxLag)
                best = juce::jmax(best, r[static_cast<size_t>(lag)]);
        }

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            const double y0 = r[static_cast<size_t>(lag - 1)], y1 = r[static_cast<size_t>(lag)], y2 = r[static_cast<size_t>(lag + 1)];
            if (y1 >= 0.93 * best && y1 >= y0 && y1 >= y2)
                return kSampleRate / (lag + 0.5 * (y0 - y2) / (y0 - 2.0 * y1 + y2));
        }
        return 0.0;
    }

    //==========================================================================
    [[maybe_unused]] void setParam(KhaenAudioProcessor& p, const char* id, float value)
    {
        if (auto* param = p.getAPVTS().getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(value));
    }
    [[maybe_unused]] float getParam(KhaenAudioProcessor& p, const char* id)
    {
        auto* raw = p.getAPVTS().getRawParameterValue(id);
        return raw != nullptr ? raw->load() : std::numeric_limits<float>::quiet_NaN();
    }

    [[maybe_unused]] std::unique_ptr<KhaenAudioProcessor> makeProcessor(bool dry)
    {
        auto p = std::make_unique<KhaenAudioProcessor>();
        if (dry)
            setParam(*p, "reverbBypass", 1.0f); // the other effects are already dry in preset 0
        p->prepareToPlay(kSampleRate, kBlockSize);
        return p;
    }

    [[maybe_unused]] bool report(const juce::String& name, bool ok, const juce::String& details = {})
    {
        std::cout << "  " << (ok ? "[PASS] " : "[FAIL] ") << name.toStdString();
        if (details.isNotEmpty())
            std::cout << " | " << details.toStdString();
        std::cout << std::endl;
        return ok;
    }
    [[maybe_unused]] juce::String num(double v) { return juce::String(v, 2); }
}
