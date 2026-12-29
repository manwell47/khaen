#pragma once
#include <JuceHeader.h>
#include <vector>
#include <array>
#include <cmath>

//==============================================================================
/**
 * GranularCrystallizer — Creative Granular FX Module
 *
 * Three selectable modes inspired by the Eventide Crystallizer:
 *
 *  Mode 0 — Reverse Echo
 *    Plays the last grain backwards at its original pitch, through a feedback delay. Two
 *    read heads half a grain apart, with Hann windows that add up to 1, hide the joins. Each
 *    grain starts where the waveform matches the one already sounding: joined at random
 *    phases, the grains would beat against each other and pull the pitch by up to a semitone.
 *
 *  Mode 1 — Pitch Feedback
 *    A delay loop with a pitch shifter inside, so every repeat moves by another interval.
 *    The shifter also uses two overlapped heads; the grain size is the length of their sweep.
 *    A gentle band-pass and a loop gain below 0.95 keep the cascade under control.
 *
 *  Mode 2 — Glitched Freeze
 *    Captures a micro-loop (20–500ms) and sustains it frozen in time.
 *    A gate trigger controls freeze on/off.
 */
class GranularCrystallizer
{
public:
    enum class Mode { ReverseEcho = 0, PitchFeedback, GlitchedFreeze };

    struct Parameters
    {
        Mode  mode          = Mode::ReverseEcho;
        float grainSizeMs   = 120.f;   // [20..500] ms — grain capture length
        float delayMs       = 350.f;   // [10..1000] ms — echo delay time
        float feedback      = 0.50f;   // [0..0.90], limited to kMaxLoopGain
        float pitchInterval = 12.f;    // semitones [−24..+24] (for PitchFeedback)
        float mix           = 0.45f;   // [0..1]
        bool  freezeGate    = false;   // Freeze trigger (Mode 2)
        float loopSizeMs    = 80.f;    // [20..500] ms loop size (Mode 2)
        bool  bypass        = true;    // true = bypassed by default
    };

    static constexpr float kMaxLoopGain = 0.94f;

    GranularCrystallizer();
    ~GranularCrystallizer() = default;

    void prepare (double sampleRate, int blockSize);
    /** Empties every buffer in constant time, so it is safe on the audio thread */
    void reset();
    void setParameters (const Parameters& p);
    void triggerFreeze (bool on);   // external freeze trigger

    void process (juce::AudioBuffer<float>& buffer);

private:
    //==========================================================================
    static constexpr int kMaxBufSec = 4;

    // Circular capture buffer (stereo)
    std::vector<float> m_capBufL, m_capBufR;
    int   m_capWritePos  = 0;
    int   m_capBufSize   = 0;
    int   m_capFilled    = 0;   // samples captured since reset(); anything older reads as silence

    // Frozen loop buffer
    std::vector<float> m_frozenL, m_frozenR;
    int   m_frozenSize   = 0;
    float m_frozenReadPos = 0.f;
    bool  m_isFrozen     = false;

    // Delay feedback buffer
    std::vector<float> m_delBufL, m_delBufR;
    int   m_delWritePos  = 0;
    int   m_delBufSize   = 0;
    int   m_delFilled    = 0;   // same for the delay buffer

    float m_grainSamples  = 0.f;   // smoothed grain length; 0 = take the parameter at once

    /** Two overlapped read heads that sweep one grain, over and over. */
    struct ReadHeads
    {
        float phase = 0.f;                 // position of the first head, 0..1; the second is half a turn away
        std::array<float, 2> offset {};    // extra delay that lines each head up with the other

        float phaseOf (int head) const noexcept
        {
            return head == 0 ? phase : (phase < 0.5f ? phase + 0.5f : phase - 0.5f);
        }
        /** Moves both heads. Returns the head that has just started a new grain, or -1. */
        int advance (float step) noexcept
        {
            const float before = phase;
            phase += step;
            phase -= std::floor(phase);
            if (std::abs(phase - before) > 0.5f)
                return 0;
            return (before < 0.5f) != (phase < 0.5f) ? 1 : -1;
        }
    };
    ReadHeads m_reverseHeads, m_shiftHeads;

    // Band-pass of the pitch feedback loop: one-pole high-pass and low-pass per channel
    std::array<float, 2> m_loopLow {}, m_loopHigh {};

    double m_sampleRate = 44100.0;
    Parameters m_params;

    //==========================================================================
    void processModeReverseEcho     (float* L, float* R, int n);
    void processModePitchFeedback   (float* L, float* R, int n);
    void processModeGlitchedFreeze  (float* L, float* R, int n);

    void advanceCapture() noexcept;
    void advanceDelay() noexcept;

    float nextGrainLength() noexcept;

    /** Extra delay (up to 1/60 s) at which the signal behind `newDelay` best matches the one behind `currentDelay`. */
    float findAlignment (const std::vector<float>& left, const std::vector<float>& right, int bufSize, int filled,
                         int writePos, float currentDelay, float newDelay) const noexcept;

    /** Cubic interpolation `delaySamples` behind the write position; silence beyond `filled` samples. */
    static float readDelayed (const std::vector<float>& buf, int bufSize, int filled,
                              int writePos, float delaySamples) noexcept;
};
