#pragma once
#include <JuceHeader.h>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

//==============================================================================
/**
 * OutputLimiter: stereo-linked safety limiter at the end of the signal chain.
 *
 * Zero-latency peak limiter: the gain drops at once when a sample would exceed the
 * ceiling and recovers smoothly. Being the last line of defence, it also turns
 * non-finite samples into silence.
 */
class OutputLimiter
{
public:
    static constexpr float kCeilingDb = -0.3f;
    static constexpr float kReleaseMs = 80.f;

    void prepare (double sampleRate)
    {
        const double sr = sampleRate > 0.0 ? sampleRate : 44100.0;
        m_release = 1.f - std::exp(-1.f / (0.001f * kReleaseMs * static_cast<float>(sr)));
        reset();
    }

    void reset() noexcept
    {
        m_gain = 1.f;
        m_gainReductionDb.store(0.f, std::memory_order_relaxed);
        m_inputPeakDb.store(kSilenceDb, std::memory_order_relaxed);
    }

    void process (juce::AudioBuffer<float>& buffer) noexcept
    {
        const int numChannels = buffer.getNumChannels();
        const int numSamples  = buffer.getNumSamples();
        auto* const* data     = buffer.getArrayOfWritePointers();

        float inputPeak = 0.f, lowestGain = 1.f;

        for (int i = 0; i < numSamples; ++i)
        {
            float peak = 0.f;
            for (int ch = 0; ch < numChannels; ++ch)
            {
                if (! isFinite(data[ch][i]))
                    data[ch][i] = 0.f;
                peak = juce::jmax(peak, std::abs(data[ch][i]));
            }
            inputPeak = juce::jmax(inputPeak, peak);

            m_gain += m_release * (1.f - m_gain);
            if (m_gain > 0.9999f)
                m_gain = 1.f;
            if (peak * m_gain > m_ceiling)
                m_gain = m_ceiling / peak;
            lowestGain = juce::jmin(lowestGain, m_gain);

            for (int ch = 0; ch < numChannels; ++ch)
                data[ch][i] = juce::jlimit(-m_ceiling, m_ceiling, data[ch][i] * m_gain);
        }

        m_gainReductionDb.store(lowestGain < 1.f ? -juce::Decibels::gainToDecibels(lowestGain) : 0.f, std::memory_order_relaxed);
        m_inputPeakDb.store(juce::Decibels::gainToDecibels(inputPeak, kSilenceDb), std::memory_order_relaxed);
    }

    /** Largest gain reduction in the last block, in positive dB (0 = idle). Safe from any thread. */
    float getGainReductionDb() const noexcept { return m_gainReductionDb.load(std::memory_order_relaxed); }

    /** Peak level in the last block before limiting. Safe from any thread. */
    float getInputPeakDb() const noexcept     { return m_inputPeakDb.load(std::memory_order_relaxed); }

private:
    static constexpr float kSilenceDb = -100.f;

    /** Looks at the bits because fast floating-point modes may optimise std::isfinite away. */
    static bool isFinite (float x) noexcept
    {
        std::uint32_t bits;
        std::memcpy(&bits, &x, sizeof(bits));
        return (bits & 0x7f800000u) != 0x7f800000u;
    }

    const float m_ceiling = juce::Decibels::decibelsToGain(kCeilingDb);
    float m_release = 0.001f;
    float m_gain    = 1.f;
    std::atomic<float> m_gainReductionDb { 0.f };
    std::atomic<float> m_inputPeakDb     { kSilenceDb };
};
