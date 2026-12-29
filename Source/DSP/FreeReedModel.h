#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>
#include <cstdint>

//==============================================================================
/**
 * FreeReedModel: one khaen pipe, by additive synthesis and formant filtering.
 *
 *  1. Up to 28 harmonics plus two inharmonic reed modes. The sine and cosine of the reed
 *     phase are computed once per sample and every further harmonic comes from the previous
 *     one by a rotation (a recursive quadrature oscillator), so the cost of a harmonic is a
 *     few multiplications. Harmonics at or above 0.45 fs are never synthesised.
 *  2. Aerodynamic saturation: a light, asymmetric waveshaper that gets stronger with the
 *     breath pressure, so that overblowing sounds richer and not just louder.
 *  3. Air noise, and a short pop when the finger covers the hole.
 *  4. Five peaking filters: windchest, sympathetic body, bamboo pipe, reed and vocal tract.
 *
 * Exhaling is bright and projects from the pipe; inhaling brings out the windchest, the reed
 * bite, more air noise and a short pitch scoop.
 *
 * Everything that moves slowly (pitch, harmonic levels, filters, breathing) is computed once
 * every kControlInterval samples and interpolated in between.
 */
class FreeReedModel
{
public:
    //==========================================================================
    enum class Material { Bamboo, AgedBamboo, Jade, Brass, PVC, DarkWood, Metal };
    enum class BreathDirection { Exhale, Inhale };
    enum class Articulation { Legato = 0, Portato = 1, Staccato = 2, SlapTongue = 3 };

    static constexpr int   kControlInterval = 32;    // samples between control updates
    static constexpr int   kMaxHarmonics    = 28;
    static constexpr float kBandLimit       = 0.45f; // of the sample rate

    //==========================================================================
    struct Parameters
    {
        float reedStiffness   = 0.65f;   // [0..1] — higher = brighter bronze reed buzz
        float boreDiameterMm  = 14.0f;   // mm — pipe resonance and wall losses
        float blowPressure    = 0.60f;   // [0..1] — breath intensity
        float lipDamping      = 0.30f;   // [0..1] — tighter lips damp the upper harmonics
        float boreReflection  = 0.97f;   // [0.80..0.999] — harder walls make the pipe resonate more
        float breathSpeedHz   = 1.20f;   // [0.2..3.0 Hz] — rate of the breathing swell
        float suctionBite     = 0.65f;   // [0..1] — inhale noise, pitch scoop and windchest boom
        Material material     = Material::Bamboo;

        Articulation articulation = Articulation::Legato;
        float tongueContactMs = 35.0f;   // [10..100 ms] — length of staccato notes
        float vocalTract      = 0.50f;   // [0..1] — oral cavity formant, from [u] to [i]
        float velocitySens    = 0.80f;   // [0..1] — how much velocity affects level and brightness

        bool operator== (const Parameters& o) const noexcept
        {
            return reedStiffness == o.reedStiffness && boreDiameterMm == o.boreDiameterMm && blowPressure == o.blowPressure
                && lipDamping == o.lipDamping && boreReflection == o.boreReflection && breathSpeedHz == o.breathSpeedHz
                && suctionBite == o.suctionBite && material == o.material && articulation == o.articulation
                && tongueContactMs == o.tongueContactMs && vocalTract == o.vocalTract && velocitySens == o.velocitySens;
        }
    };

    /**
     * Breathing state shared by the voices of one instrument instance, so that a chord breathes
     * as one. The synthesiser owns it: it must never be static, or instances would affect each
     * other. Atomic because the editor reads it for its breath display.
     */
    struct BreathState
    {
        std::atomic<float> phase         { 0.f };    // 0 = exhale, pi = inhale; the voices glide towards it
        std::atomic<bool>  sustainedBass { false };  // a drone locks the breath to inhale
        std::atomic<float> swell         { 1.f };    // slow breathing, multiplies the pressure

        bool isInhale() const noexcept
        {
            constexpr float pi = juce::MathConstants<float>::pi;
            const float p = phase.load(std::memory_order_relaxed);
            return p >= pi * 0.5f && p <= pi * 1.5f;
        }
    };

    //==========================================================================
    /** The breath state must outlive the model. */
    explicit FreeReedModel (BreathState& breath);
    ~FreeReedModel() = default;

    void prepare (double sampleRate, int blockSize);
    void reset();

    /** Sets the reed, pipe and breath parameters */
    void setParameters (const Parameters& p);

    /** Set pitch (MIDI note number, supports fractional for MPE pitch bend) */
    void setPitch (float midiNote) noexcept { m_baseMidiNote = midiNote; }

    /** Set breath pressure from MPE channel pressure / velocity [0..1] */
    void setBreathPressure (float pressure) noexcept;

    /** Set lip control from MPE slide (Y-axis) [0..1] */
    void setLipControl (float slide) noexcept { m_lipControl = juce::jlimit(0.f, 1.f, slide); }

    /** Replaces the contents of `output`. Pitch, pressure and lip changes apply from the next control update. */
    void render (float* output, int numSamples);

    /** True once the model is actively producing sound */
    bool isActive() const noexcept { return m_active; }

    /** True until the note enters its release (or a staccato note chokes itself) */
    bool isSustaining() const noexcept { return m_active && !m_releasing; }

    /** Envelope position [0..1] */
    float getAmplitude() const noexcept { return m_amplitude; }

    void noteOn (float midiNote = 60.f, float velocity = 0.8f);
    void noteOff (float releaseTime = 0.10f);

    /** Breath accent on a sustaining note. Does nothing on an idle or releasing one. */
    void retriggerBreathPulse (float velocity, BreathDirection dir);

    /** Number of harmonics of `f0` below the band limit. */
    static int countHarmonics (float f0, float sampleRate) noexcept;

private:
    //==========================================================================
    // Second-order filter; the setup functions cover the two shapes in use
    struct Biquad
    {
        float b0 = 1.f, b1 = 0.f, b2 = 0.f, a1 = 0.f, a2 = 0.f;
        float x1 = 0.f, x2 = 0.f, y1 = 0.f, y2 = 0.f;

        void setupPeak (float freqHz, float q, float gainDb, float sampleRate) noexcept;
        void setupBandpass (float centerHz, float q, float sampleRate) noexcept;

        float process (float x) noexcept
        {
            const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
            x2 = x1; x1 = x;
            y2 = y1; y1 = y;
            return y;
        }

        void reset() noexcept { x1 = x2 = y1 = y2 = 0.f; }
    };

    /** A value computed at control rate and read as a straight line in between. */
    struct Ramp
    {
        float start = 0.f, step = 0.f;

        void moveTo (float target, bool jump) noexcept
        {
            start = jump ? target : start + step * static_cast<float>(kControlInterval);
            step  = (target - start) / static_cast<float>(kControlInterval);
        }
        float at (int position) const noexcept { return start + step * static_cast<float>(position); }
    };

    //==========================================================================
    void updateControls();
    void updateFormants();
    void updateHarmonics (float f0, bool jump);
    void updateVelocityTables();
    void renderSegment (float* output, int numSamples);

    /** Smoothing coefficient for this sample rate of a one-pole designed at 44.1 kHz. */
    float onePole (float coefficientAt44k) const noexcept
    {
        return 1.f - std::pow(1.f - coefficientAt44k, 44100.f / m_sampleRate);
    }
    float ratePerSample (float seconds) const noexcept { return 1.f / std::max(1.f, seconds * m_sampleRate); }

    // Fast XorShift PRNG, one per voice
    float nextRandomFloat() noexcept
    {
        m_rngState ^= (m_rngState << 13);
        m_rngState ^= (m_rngState >> 17);
        m_rngState ^= (m_rngState << 5);
        return (static_cast<float>(m_rngState & 0x00ffffff) / 8388608.0f) - 1.0f; // [-1.0 .. +1.0]
    }

    //==========================================================================
    Biquad m_formantChest;      // windchest (tao) cavity
    Biquad m_formantBody;       // sympathetic resonance of the wooden windchest
    Biquad m_formantPipe;       // bamboo pipe
    Biquad m_formantReed;       // bronze reed buzz
    Biquad m_formantVocalTract; // oral cavity of the player
    Biquad m_chiffFilter;       // air friction noise
    float  m_dcX1 = 0.f, m_dcY1 = 0.f;

    BreathState& m_breath;

    // Breathing
    float m_respiratoryPhase = 0.f;
    float m_inhaleBlend      = 0.f;   // 0 = exhale .. 1 = inhale
    float m_suctionTransient = 0.f;   // pitch scoop at the start of an inhale, 1 -> 0
    float m_vibratoPhase     = 0.f;   // [0..1)

    // Articulation
    int   m_chokeCountdown = -1;      // samples until a staccato or slap note stops itself; -1 = never
    float m_slapPressure   = 0.f;     // burst of pressure behind a slapped tongue
    float m_portatoDip     = 0.f;     // brief drop of pressure at a portato attack
    float m_popLevel       = 0.f;     // finger pop
    float m_popPhase1      = 0.f, m_popPhase2 = 0.f;

    // Oscillators; phases in turns [0..1)
    float m_phase = 0.f, m_modePhase1 = 0.f, m_modePhase2 = 0.f;
    Ramp  m_increment, m_vibrato, m_modeLevel1, m_modeLevel2;
    std::array<Ramp, kMaxHarmonics> m_harmonics;
    int   m_numHarmonics = 0;

    // Fixed phase offset of each harmonic, for a less regular waveform
    std::array<float, kMaxHarmonics> m_offsetCos {}, m_offsetSin {};
    // Harmonic levels that depend only on the note velocity and the parameters
    std::array<float, kMaxHarmonics> m_staticLevel {};
    bool  m_velocityTablesDirty = true;

    // Noise and slow random movement
    std::uint32_t m_rngState = 0x853c49e6;
    float m_noiseB0 = 0.f, m_noiseB1 = 0.f, m_noiseB2 = 0.f;
    float m_jitter = 0.f, m_shimmer = 1.f, m_breathJitter = 0.f;

    // Pitch and pressure
    float m_reedFreq       = 440.f;
    float m_baseMidiNote   = 60.f;
    float m_targetPressure = 0.7f;
    float m_pressure       = 0.f;
    float m_lipControl     = 0.f;

    // State the current filter coefficients were computed for
    float m_formantFreq = 0.f, m_formantBlend = 0.f, m_formantLip = 0.f;
    bool  m_formantsDirty = true;

    Parameters m_params;
    float m_velocityCurve  = 0.8f;   // depends on velocity and velocitySens
    float m_sampleRate     = 44100.f;
    int   m_controlPos     = 0;      // position inside the control interval
    bool  m_firstControl   = true;   // the first update of a note jumps instead of ramping

    // Coefficients that depend on the sample rate
    float m_pressureCoeff = 0.f, m_glideCoeff = 0.f, m_slapDecay = 0.f, m_dipDecay = 0.f, m_dcPole = 0.995f;
    float m_jitterCoeff = 0.f, m_shimmerCoeff = 0.f, m_breathJitterCoeff = 0.f;

    // Envelope
    bool  m_active       = false;
    bool  m_releasing    = false;
    float m_amplitude    = 0.f;
    float m_noteVelocity = 0.8f;
    float m_attackRate   = 0.005f;
    float m_releaseRate  = 0.001f;
};
