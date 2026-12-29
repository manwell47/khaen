#include "GranularCrystallizer.h"
#include <cmath>
#include <algorithm>

//==============================================================================
GranularCrystallizer::GranularCrystallizer() { reset(); }

void GranularCrystallizer::prepare (double sampleRate, int /*blockSize*/)
{
    m_sampleRate  = sampleRate;
    m_capBufSize  = static_cast<int>(sampleRate * kMaxBufSec);
    m_delBufSize  = static_cast<int>(sampleRate * kMaxBufSec);

    m_capBufL.assign(m_capBufSize, 0.f);
    m_capBufR.assign(m_capBufSize, 0.f);
    m_delBufL.assign(m_delBufSize, 0.f);
    m_delBufR.assign(m_delBufSize, 0.f);
    m_frozenL.assign(m_capBufSize, 0.f);
    m_frozenR.assign(m_capBufSize, 0.f);

    reset();
}

void GranularCrystallizer::reset()
{
    m_capWritePos   = 0;
    m_delWritePos   = 0;
    m_capFilled     = 0;
    m_delFilled     = 0;
    m_frozenReadPos = 0.f;
    m_frozenSize    = 0;
    m_isFrozen      = false;
    m_grainSamples  = 0.f;
    m_reverseHeads  = {};
    m_shiftHeads    = {};
    m_loopLow.fill(0.f);
    m_loopHigh.fill(0.f);
}

void GranularCrystallizer::advanceCapture() noexcept
{
    m_capWritePos = (m_capWritePos + 1) % m_capBufSize;
    m_capFilled   = juce::jmin(m_capBufSize, m_capFilled + 1);
}

void GranularCrystallizer::advanceDelay() noexcept
{
    m_delWritePos = (m_delWritePos + 1) % m_delBufSize;
    m_delFilled   = juce::jmin(m_delBufSize, m_delFilled + 1);
}

void GranularCrystallizer::setParameters (const Parameters& p)
{
    m_params = p;
}

void GranularCrystallizer::triggerFreeze (bool on)
{
    if (on && !m_isFrozen)
    {
        // Capture current loop from the capture buffer
        int loopSamples = static_cast<int>(m_params.loopSizeMs * 0.001 * m_sampleRate);
        loopSamples = juce::jlimit(32, m_capBufSize, loopSamples);
        m_frozenSize = loopSamples;

        for (int i = 0; i < loopSamples; ++i)
        {
            int idx = (m_capWritePos - loopSamples + i + m_capBufSize) % m_capBufSize;
            const bool captured = loopSamples - i <= m_capFilled;
            m_frozenL[i] = captured ? m_capBufL[idx] : 0.f;
            m_frozenR[i] = captured ? m_capBufR[idx] : 0.f;
        }
        m_frozenReadPos = 0.f;
    }
    m_isFrozen = on;
}

//==============================================================================
float GranularCrystallizer::readDelayed (const std::vector<float>& buf, int bufSize, int filled,
                                         int writePos, float delaySamples) noexcept
{
    const int   whole = static_cast<int>(delaySamples);
    const float frac  = delaySamples - static_cast<float>(whole);

    // The newest sample is one step behind the write position
    if (whole < 1 || whole + 2 > filled)
        return 0.f;

    auto sample = [&](int delay)
    {
        const int i = writePos - delay;
        return buf[static_cast<size_t>(i < 0 ? i + bufSize : i)];
    };

    const float y0 = sample(juce::jmax(1, whole - 1)), y1 = sample(whole), y2 = sample(whole + 1), y3 = sample(whole + 2);
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * frac + c2) * frac + c1) * frac + y1;
}

float GranularCrystallizer::findAlignment (const std::vector<float>& left, const std::vector<float>& right, int bufSize, int filled,
                                           int writePos, float currentDelay, float newDelay) const noexcept
{
    const int range   = static_cast<int>(m_sampleRate / 60.0);              // one period of the lowest pitch to align
    const int coarse  = juce::jmax(1, juce::roundToInt(m_sampleRate / 12000.0));
    const int current = static_cast<int>(currentDelay), start = static_cast<int>(newDelay);

    if (juce::jmax(current, start + range + coarse) + range >= filled || current < 1 || start < 1)
        return 0.f;

    auto sample = [&](int delay)
    {
        const int i = writePos - delay;
        const auto index = static_cast<size_t>(i < 0 ? i + bufSize : i);
        return left[index] + right[index];
    };
    // Normalised correlation over one range length, reading every `step` samples
    auto match = [&](int offset, int step)
    {
        float xy = 0.f, yy = 1.0e-9f;
        for (int j = 0; j < range; j += step)
        {
            const float y = sample(start + offset + j);
            xy += sample(current + j) * y;
            yy += y * y;
        }
        return xy / std::sqrt(yy);
    };

    int   best = 0;
    float bestMatch = match(0, coarse);
    for (int offset = coarse; offset <= range; offset += coarse)
        if (const float m = match(offset, coarse); m > bestMatch)
        {
            bestMatch = m;
            best = offset;
        }

    const int centre = best;
    bestMatch = match(centre, 2);
    for (int offset = juce::jmax(0, centre - coarse); offset <= centre + coarse; ++offset)
        if (const float m = match(offset, 2); m > bestMatch)
        {
            bestMatch = m;
            best = offset;
        }

    // Both heads also have to agree on the fraction of a sample
    return static_cast<float>(best) + (currentDelay - static_cast<float>(current)) - (newDelay - static_cast<float>(start));
}

float GranularCrystallizer::nextGrainLength() noexcept
{
    const float target = juce::jlimit(32.f, 0.25f * static_cast<float>(juce::jmin(m_capBufSize, m_delBufSize)),
                                      0.001f * m_params.grainSizeMs * static_cast<float>(m_sampleRate));
    if (m_grainSamples <= 0.f)
        m_grainSamples = target;
    else
        m_grainSamples += 0.0005f * (target - m_grainSamples); // glides, because a jump would click
    return m_grainSamples;
}

//==============================================================================
void GranularCrystallizer::processModeReverseEcho (float* L, float* R, int n)
{
    const float feedback = juce::jlimit(0.f, kMaxLoopGain, m_params.feedback);
    const float delay    = juce::jlimit(1.f, static_cast<float>(m_delBufSize - 3), 0.001f * m_params.delayMs * static_cast<float>(m_sampleRate));

    for (int i = 0; i < n; ++i)
    {
        const float dryL = L[i], dryR = R[i];
        m_capBufL[static_cast<size_t>(m_capWritePos)] = dryL;
        m_capBufR[static_cast<size_t>(m_capWritePos)] = dryR;
        advanceCapture();

        // Reading backwards at normal speed means falling behind the input by two samples per sample
        const float grain   = nextGrainLength();
        auto delayOf = [&](int head) { return 2.f + 2.f * grain * m_reverseHeads.phaseOf(head) + m_reverseHeads.offset[static_cast<size_t>(head)]; };
        const float windowA = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * m_reverseHeads.phase);
        const float delayA  = delayOf(0), delayB = delayOf(1);

        auto grainOf = [&](const std::vector<float>& buf)
        {
            return windowA * readDelayed(buf, m_capBufSize, m_capFilled, m_capWritePos, delayA)
                 + (1.f - windowA) * readDelayed(buf, m_capBufSize, m_capFilled, m_capWritePos, delayB);
        };
        const float grainL = grainOf(m_capBufL), grainR = grainOf(m_capBufR);

        if (const int started = m_reverseHeads.advance(1.f / grain); started >= 0)
        {
            auto& offset = m_reverseHeads.offset[static_cast<size_t>(started)];
            offset = 0.f;
            offset = findAlignment(m_capBufL, m_capBufR, m_capBufSize, m_capFilled, m_capWritePos, delayOf(1 - started), delayOf(started));
        }

        const float echoL = readDelayed(m_delBufL, m_delBufSize, m_delFilled, m_delWritePos, delay);
        const float echoR = readDelayed(m_delBufR, m_delBufSize, m_delFilled, m_delWritePos, delay);
        m_delBufL[static_cast<size_t>(m_delWritePos)] = std::tanh(grainL + echoL * feedback);
        m_delBufR[static_cast<size_t>(m_delWritePos)] = std::tanh(grainR + echoR * feedback);
        advanceDelay();

        L[i] = dryL + echoL * m_params.mix;
        R[i] = dryR + echoR * m_params.mix;
    }
}

//==============================================================================
void GranularCrystallizer::processModePitchFeedback (float* L, float* R, int n)
{
    const float sampleRate = static_cast<float>(m_sampleRate);
    const float feedback   = juce::jlimit(0.f, kMaxLoopGain, m_params.feedback);
    const float ratio      = std::pow(2.f, m_params.pitchInterval / 12.f);
    const float delay      = 0.001f * m_params.delayMs * sampleRate;

    // Loop band: about 80 Hz to 7 kHz, 6 dB per octave
    const float lowCoeff  = 1.f - std::exp(-juce::MathConstants<float>::twoPi * 80.f / sampleRate);
    const float highCoeff = 1.f - std::exp(-juce::MathConstants<float>::twoPi * juce::jmin(7000.f, 0.4f * sampleRate) / sampleRate);

    for (int i = 0; i < n; ++i)
    {
        const float dryL = L[i], dryR = R[i];

        // A read head whose delay changes by (1 - ratio) per sample plays at `ratio` times the speed.
        // Both heads sweep one grain around the delay time.
        const float grain   = nextGrainLength();
        const float nearest = juce::jmax(2.f, delay - 0.5f * grain);
        auto delayOf = [&](int head) { return nearest + grain * m_shiftHeads.phaseOf(head) + m_shiftHeads.offset[static_cast<size_t>(head)]; };
        const float windowA = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * m_shiftHeads.phase);
        const float delayA  = delayOf(0), delayB = delayOf(1);

        auto shifted = [&](const std::vector<float>& buf)
        {
            return windowA * readDelayed(buf, m_delBufSize, m_delFilled, m_delWritePos, delayA)
                 + (1.f - windowA) * readDelayed(buf, m_delBufSize, m_delFilled, m_delWritePos, delayB);
        };
        const std::array<float, 2> wet { shifted(m_delBufL), shifted(m_delBufR) };

        // The output of the shifter goes back into the delay
        std::array<float, 2> loop;
        for (size_t ch = 0; ch < 2; ++ch)
        {
            m_loopLow[ch]  += lowCoeff * (wet[ch] - m_loopLow[ch]);
            m_loopHigh[ch] += highCoeff * (wet[ch] - m_loopLow[ch] - m_loopHigh[ch]);
            loop[ch] = feedback * m_loopHigh[ch];
        }
        m_delBufL[static_cast<size_t>(m_delWritePos)] = std::tanh(dryL + loop[0]);
        m_delBufR[static_cast<size_t>(m_delWritePos)] = std::tanh(dryR + loop[1]);
        advanceDelay();

        if (const int started = m_shiftHeads.advance((1.f - ratio) / grain); started >= 0)
        {
            auto& offset = m_shiftHeads.offset[static_cast<size_t>(started)];
            offset = 0.f;
            offset = findAlignment(m_delBufL, m_delBufR, m_delBufSize, m_delFilled, m_delWritePos, delayOf(1 - started), delayOf(started));
        }

        L[i] = dryL + wet[0] * m_params.mix;
        R[i] = dryR + wet[1] * m_params.mix;
    }
}

//==============================================================================
void GranularCrystallizer::processModeGlitchedFreeze (float* L, float* R, int n)
{
    // Always capture to buffer (so we have fresh material to freeze)
    for (int i = 0; i < n; ++i)
    {
        m_capBufL[m_capWritePos] = L[i];
        m_capBufR[m_capWritePos] = R[i];
        advanceCapture();
    }

    // Apply freeze trigger if set in params
    if (m_params.freezeGate != m_isFrozen)
        triggerFreeze(m_params.freezeGate);

    if (m_isFrozen && m_frozenSize > 0)
    {
        for (int i = 0; i < n; ++i)
        {
            int   ri  = static_cast<int>(m_frozenReadPos) % m_frozenSize;
            float wetL = m_frozenL[ri];
            float wetR = m_frozenR[ri];

            m_frozenReadPos += 1.f;
            if (m_frozenReadPos >= m_frozenSize) m_frozenReadPos = 0.f;

            // Subtle Hann window for smooth looping
            float win = 0.5f * (1.f - std::cos(juce::MathConstants<float>::twoPi
                                                * (m_frozenReadPos / m_frozenSize)));

            L[i] = L[i] + wetL * win * m_params.mix;
            R[i] = R[i] + wetR * win * m_params.mix;
        }
    }
}

//==============================================================================
void GranularCrystallizer::process (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    if (m_capBufSize <= 0 || m_delBufSize <= 0 || m_params.bypass || (m_params.mix < 0.001f && !m_params.freezeGate))
        return;

    float* L = buffer.getWritePointer(0);
    float* R = numChannels > 1 ? buffer.getWritePointer(1) : L;

    switch (m_params.mode)
    {
        case Mode::ReverseEcho:    processModeReverseEcho(L, R, numSamples);    break;
        case Mode::PitchFeedback:  processModePitchFeedback(L, R, numSamples);  break;
        case Mode::GlitchedFreeze: processModeGlitchedFreeze(L, R, numSamples); break;
    }
}
