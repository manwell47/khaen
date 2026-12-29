#include "FreeReedModel.h"

namespace
{
    constexpr float kPi    = juce::MathConstants<float>::pi;
    constexpr float kTwoPi = juce::MathConstants<float>::twoPi;

    constexpr float kOutputGain = 0.2024f; // level of one voice

    // Frequencies of the two inharmonic reed modes, relative to the fundamental
    constexpr float kModeRatio1 = 6.27f, kModeRatio2 = 17.5f;

    /** Sine and cosine of a phase in turns [0..1), from the half angle. Error below 1e-5. */
    inline void sinCosTurns (float turns, float& sine, float& cosine) noexcept
    {
        const float x  = (turns - 0.5f) * kPi; // [-pi/2 .. pi/2]
        const float x2 = x * x;
        const float s = x * (1.f + x2 * (-1.f / 6.f + x2 * (1.f / 120.f + x2 * (-1.f / 5040.f + x2 * (1.f / 362880.f)))));
        const float c = 1.f + x2 * (-0.5f + x2 * (1.f / 24.f + x2 * (-1.f / 720.f + x2 * (1.f / 40320.f - x2 * (1.f / 3628800.f)))));
        sine   = -2.f * s * c;
        cosine = 2.f * s * s - 1.f;
    }

    inline float sinTurns (float turns) noexcept
    {
        float s, c;
        sinCosTurns(turns, s, c);
        return s;
    }

    /** Fractional part of a positive number. */
    inline float wrapTurns (float x) noexcept { return x - static_cast<float>(static_cast<int>(x)); }

    /** 1 well below the band limit, falling to 0 at the limit itself over `width` Hz. */
    inline float bandTaper (float hz, float limitHz, float width) noexcept
    {
        return juce::jlimit(0.f, 1.f, (limitHz - hz) / width);
    }

    /**
     * Air flow through the reed slit. The opening narrows with the swing of the reed, and the
     * breath pressure drives the flow into an asymmetric soft clipper: one half of the cycle
     * saturates before the other, more so when overblowing.
     */
    inline float aerodynamicSaturation (float reed, float pressure, float inhaleDrive) noexcept
    {
        const float flow      = reed / (1.f + 0.18f * reed * reed);
        const float p         = std::min(pressure, 1.4f);
        const float drive     = 0.85f + 0.80f * p + inhaleDrive;
        const float asymmetry = 0.06f + 0.16f * p;
        const float x  = std::max(-3.f, std::min(3.f, drive * flow + asymmetry * (flow * flow - 0.4f)));
        const float x2 = x * x;
        return x * (27.f + x2) / (27.f + 9.f * x2); // close to tanh(x)
    }
}

//==============================================================================
void FreeReedModel::Biquad::setupPeak (float freqHz, float q, float gainDb, float sampleRate) noexcept
{
    freqHz = juce::jlimit(20.f, sampleRate * 0.45f, freqHz);
    q = std::max(0.1f, q);

    const float A     = std::pow(10.f, gainDb / 40.f);
    const float w0    = kTwoPi * freqHz / sampleRate;
    const float alpha = std::sin(w0) / (2.f * q);
    const float cosw0 = std::cos(w0);
    const float norm  = 1.f / (1.f + alpha / A);

    b0 = (1.f + alpha * A) * norm;
    b1 = -2.f * cosw0 * norm;
    b2 = (1.f - alpha * A) * norm;
    a1 = b1;
    a2 = (1.f - alpha / A) * norm;
}

void FreeReedModel::Biquad::setupBandpass (float centerHz, float q, float sampleRate) noexcept
{
    centerHz = juce::jlimit(50.f, sampleRate * 0.45f, centerHz);
    q = std::max(0.1f, q);

    const float w0    = kTwoPi * centerHz / sampleRate;
    const float alpha = std::sin(w0) / (2.f * q);
    const float norm  = 1.f / (1.f + alpha);

    b0 = alpha * norm;
    b1 = 0.f;
    b2 = -b0;
    a1 = -2.f * std::cos(w0) * norm;
    a2 = (1.f - alpha) * norm;
}

//==============================================================================
FreeReedModel::FreeReedModel (BreathState& breath)
    : m_breath(breath)
{
    for (int i = 0; i < kMaxHarmonics; ++i)
    {
        const float offset = 0.035f * std::sin(0.5f * static_cast<float>(i + 1));
        m_offsetCos[static_cast<size_t>(i)] = std::cos(offset);
        m_offsetSin[static_cast<size_t>(i)] = std::sin(offset);
    }
    prepare(44100.0, 0);
}

void FreeReedModel::prepare (double sampleRate, int /*blockSize*/)
{
    m_sampleRate = static_cast<float>(sampleRate > 0.0 ? sampleRate : 44100.0);

    m_pressureCoeff     = onePole(0.015f);
    m_jitterCoeff       = onePole(0.018f);
    m_shimmerCoeff      = onePole(0.010f);
    m_breathJitterCoeff = onePole(0.030f);
    m_glideCoeff        = 1.f - std::pow(1.f - onePole(0.02f), static_cast<float>(kControlInterval));
    m_slapDecay         = 1.f - onePole(0.030f);
    m_dipDecay          = 1.f - onePole(0.015f);
    m_dcPole            = 1.f - onePole(0.005f);

    m_formantsDirty = true;
    reset();
}

//==============================================================================
void FreeReedModel::reset()
{
    for (auto* f : { &m_formantChest, &m_formantBody, &m_formantPipe, &m_formantReed, &m_formantVocalTract, &m_chiffFilter })
        f->reset();
    m_dcX1 = m_dcY1 = 0.f;

    m_active            = false;
    m_releasing         = false;
    m_amplitude         = 0.f;
    m_pressure          = 0.f;
    m_targetPressure    = 0.7f;
    m_baseMidiNote      = 60.f;

    m_respiratoryPhase  = 0.f;
    m_inhaleBlend       = 0.f;
    m_suctionTransient  = 0.f;
    m_vibratoPhase      = 0.f;

    m_chokeCountdown    = -1;
    m_slapPressure      = 0.f;
    m_portatoDip        = 0.f;
    m_popLevel          = 0.f;
    m_popPhase1         = m_popPhase2 = 0.f;

    m_phase = m_modePhase1 = m_modePhase2 = 0.f;
    m_harmonics.fill({});
    m_numHarmonics      = 0;
    m_controlPos        = 0;
    m_firstControl      = true;

    m_noiseB0 = m_noiseB1 = m_noiseB2 = 0.f;
    m_jitter            = 0.f;
    m_shimmer           = 1.f;
    m_breathJitter      = 0.f;
}

//==============================================================================
void FreeReedModel::setParameters (const Parameters& p)
{
    if (p == m_params)
        return;

    m_params = p;
    m_formantsDirty       = true;
    m_velocityTablesDirty = true;
}

int FreeReedModel::countHarmonics (float f0, float sampleRate) noexcept
{
    const float limit = kBandLimit * sampleRate;
    int n = std::min(kMaxHarmonics, static_cast<int>(limit / f0));
    while (n > 0 && static_cast<float>(n) * f0 >= limit)
        --n;
    return n;
}

//==============================================================================
void FreeReedModel::updateFormants()
{
    m_formantsDirty = false;
    m_formantFreq   = m_reedFreq;
    m_formantBlend  = m_inhaleBlend;
    m_formantLip    = m_lipControl;

    // Continuous dynamic blend: 0.0 = pure Exhale, 1.0 = pure Inhale
    float wInhale = m_inhaleBlend;
    float wExhale = 1.0f - wInhale;

    // Master Khaen Acoustic Profile:
    // Exhale emphasizes open singing bamboo chimney radiation (1.4 - 2.8 kHz);
    // Inhale emphasizes deep wood windchest (Tao) chamber resonance (580 - 650 Hz, +8.5 to +12.5 dB)
    // and sharp bronze reed tongue bite under negative suction pressure (3.8 - 4.2 kHz, +9.5 to +14 dB).
    float fChestExhale = 520.f,  fChestInhale = 620.f;
    float fPipeExhale  = 1450.f, fPipeInhale  = 1050.f;
    float fReedExhale  = 2850.f, fReedInhale  = 3850.f;

    float fChestHz = wExhale * fChestExhale + wInhale * fChestInhale;
    float fPipeHz  = wExhale * fPipeExhale  + wInhale * fPipeInhale;
    float fReedHz  = wExhale * fReedExhale  + wInhale * fReedInhale;

    float qChest   = wExhale * 2.4f + wInhale * (3.6f + m_params.suctionBite * 0.8f);
    float qPipe    = wExhale * 3.6f + wInhale * 2.4f;
    float qReed    = wExhale * 2.8f + wInhale * (4.2f + m_params.suctionBite * 0.8f);

    float gainChest = wExhale * 3.5f + wInhale * (8.5f + m_params.suctionBite * 4.0f);
    float gainPipe  = wExhale * 7.5f + wInhale * 2.5f;
    float gainReed  = wExhale * 5.0f + wInhale * (9.5f + m_params.suctionBite * 4.5f)
                      + m_params.reedStiffness * 3.0f;

    switch (m_params.material)
    {
        case Material::Bamboo:
            // Standard traditional bamboo calibration
            break;
        case Material::AgedBamboo:
            fChestHz -= 40.f; fPipeHz -= 80.f; fReedHz -= 150.f;
            qChest += 0.3f;
            break;
        case Material::Jade:
            fChestHz += 100.f; fPipeHz += 150.f; fReedHz += 300.f;
            gainReed += 1.5f;
            break;
        case Material::Brass:
            fChestHz += 60.f; fPipeHz += 100.f; fReedHz += 200.f;
            gainReed += 2.0f;
            break;
        case Material::PVC:
            fChestHz += 20.f; fPipeHz += 40.f; fReedHz -= 100.f;
            qPipe -= 0.5f;
            break;
        case Material::DarkWood:
            fChestHz -= 60.f; fPipeHz -= 100.f; fReedHz -= 200.f;
            break;
        case Material::Metal:
            fChestHz += 80.f; fPipeHz += 180.f; fReedHz += 350.f;
            gainReed += 2.5f;
            break;
    }

    // Bore diameter modulates the acoustic pipe cavity resonance
    float boreShift = (m_params.boreDiameterMm - 14.f) * 16.f;
    fPipeHz = std::max(200.f, fPipeHz - boreShift);

    // A tube loses 1 - r at each reflection, so its resonance builds up as 1 / (1 - r).
    // 1.0 at the reference value of 0.97
    const float reflection = juce::jlimit(0.80f, 0.999f, m_params.boreReflection);
    const float resonance  = std::log(1.f - reflection) / std::log(1.f - 0.97f);
    gainPipe *= resonance;
    qPipe    *= 0.6f + 0.4f * resonance;

    // For lower notes (e.g. C2 = 65 Hz), scale pipe formant organically so it strictly harmonizes
    if (m_reedFreq > 20.f && m_reedFreq < 260.f)
    {
        float targetHarmonic = std::round(fPipeHz / m_reedFreq) * m_reedFreq;
        float blend = juce::jlimit(0.0f, 1.0f, (260.f - m_reedFreq) / 200.f);
        fPipeHz = (1.0f - blend) * fPipeHz + blend * targetHarmonic;
    }

    m_formantChest.setupPeak(fChestHz, qChest, gainChest, m_sampleRate);
    m_formantPipe.setupPeak(fPipeHz,   qPipe,  gainPipe,  m_sampleRate);
    m_formantReed.setupPeak(fReedHz,   qReed,  gainReed,  m_sampleRate);

    // Vocal tract: from a deep "oo" (280 Hz) through an open "ah" (950 Hz) to a sharp "ee" (2600 Hz)
    const float vowel  = juce::jlimit(0.0f, 1.0f, m_params.vocalTract + 0.35f * (m_lipControl - 0.5f));
    float fVTHz        = 280.f * std::pow(2600.f / 280.f, vowel);
    const float qVT    = 2.2f + 1.8f * vowel;
    const float gainVT = 5.5f + 4.5f * vowel;

    // High notes pull the oral cavity towards one of their harmonics
    if (m_reedFreq > 350.f)
    {
        const float targetHarmonic = (m_reedFreq < 750.f) ? (2.0f * m_reedFreq) : m_reedFreq;
        const float pull = juce::jlimit(0.0f, 0.50f, (m_reedFreq - 350.f) / 450.f);
        fVTHz = (1.0f - pull) * fVTHz + pull * targetHarmonic;
    }
    m_formantVocalTract.setupPeak(fVTHz, qVT, gainVT, m_sampleRate);

    m_formantBody.setupPeak(320.f + 50.f * wInhale, 2.2f, 3.2f + 2.0f * wInhale, m_sampleRate);
    m_chiffFilter.setupBandpass(3200.f + 1200.f * wInhale, 2.0f, m_sampleRate);
}

//==============================================================================
void FreeReedModel::updateVelocityTables()
{
    m_velocityTablesDirty = false;

    const float sens = m_params.velocitySens;
    m_velocityCurve = (1.0f - sens) * 0.75f + sens * std::pow(m_noteVelocity, 1.35f);

    static constexpr float base[] = { 1.00f, 0.72f, 0.52f, 0.40f, 0.32f, 0.25f, 0.20f, 0.16f };

    for (int k = 1; k <= kMaxHarmonics; ++k)
    {
        const float order = static_cast<float>(k - 1);
        float level = k <= 8 ? base[k - 1] : 0.16f * std::pow(8.0f / static_cast<float>(k), 1.15f);

        // Upper harmonics fade when playing softly
        if (k >= 3)
            level *= (1.0f - sens) + sens * std::pow(m_noteVelocity, order * 0.07f);

        // Tight lips damp them too; 0.3 is the reference embouchure
        level *= std::exp(-0.15f * (m_params.lipDamping - 0.3f) * order);

        m_staticLevel[static_cast<size_t>(k - 1)] = level;
    }
}

void FreeReedModel::updateHarmonics (float f0, bool jump)
{
    const float limit = kBandLimit * m_sampleRate;
    const int   count = countHarmonics(f0, m_sampleRate);

    const float inhaleBite = 1.0f + 0.85f * m_inhaleBlend * m_params.suctionBite;
    const float brightness = (1.0f - m_params.velocitySens) + m_params.velocitySens * (0.40f + 0.60f * m_noteVelocity);
    const float evenLevel  = (0.75f + m_params.reedStiffness * 0.45f) * inhaleBite * brightness;
    const float wallLoss   = 0.08f / m_params.boreDiameterMm; // viscothermal losses grow with sqrt(f) in a narrow tube

    // Harmonics that have just crossed the limit still need this interval to fade out
    m_numHarmonics = jump ? count : std::max(count, m_numHarmonics);
    for (int i = 0; i < m_numHarmonics; ++i)
    {
        float level = 0.f;
        if (i < count)
        {
            const float hz = static_cast<float>(i + 1) * f0;
            level = m_staticLevel[static_cast<size_t>(i)] * bandTaper(hz, limit, 1.5f * f0) / (1.0f + wallLoss * std::sqrt(hz));
            if (i % 2 == 1)
                level *= evenLevel;
        }
        m_harmonics[static_cast<size_t>(i)].moveTo(level, jump);
    }
    for (int i = m_numHarmonics; i < kMaxHarmonics; ++i)
        m_harmonics[static_cast<size_t>(i)] = {};

    const float modeLevel = 0.6f + 0.4f * m_params.reedStiffness;
    m_modeLevel1.moveTo(0.040f * modeLevel * bandTaper(kModeRatio1 * f0, limit, 1.5f * f0), jump);
    m_modeLevel2.moveTo(0.015f * modeLevel * bandTaper(kModeRatio2 * f0, limit, 1.5f * f0), jump);
}

//==============================================================================
void FreeReedModel::updateControls()
{
    const bool jump = m_firstControl;
    m_firstControl  = false;

    if (m_velocityTablesDirty)
        updateVelocityTables();

    // Glide between exhale and inhale
    const float targetPhase = m_breath.sustainedBass.load(std::memory_order_relaxed) ? kPi
                                                                                     : m_breath.phase.load(std::memory_order_relaxed);
    m_respiratoryPhase += m_glideCoeff * (targetPhase - m_respiratoryPhase);
    m_inhaleBlend = 0.5f * (1.0f - std::cos(m_respiratoryPhase));

    if (! jump)
        m_suctionTransient = std::max(0.0f, m_suctionTransient - static_cast<float>(kControlInterval) * ratePerSample(0.022f));

    // Free reeds bend slightly with pressure, and start flat when inhaling
    const float pressureNow = (m_pressure + 0.45f * m_slapPressure) * (1.0f - 0.40f * m_portatoDip);
    const float note = m_baseMidiNote - 0.28f * m_params.suctionBite * m_suctionTransient + 0.08f * (pressureNow - 0.60f);
    m_reedFreq = juce::jlimit(20.f, kBandLimit * m_sampleRate, 440.f * std::pow(2.f, (note - 69.f) / 12.f));

    m_increment.moveTo(m_reedFreq / m_sampleRate, jump);
    updateHarmonics(m_reedFreq, jump);

    m_vibratoPhase = wrapTurns(m_vibratoPhase + 5.5f * static_cast<float>(kControlInterval) / m_sampleRate);
    m_vibrato.moveTo(1.0f + 0.008f * sinTurns(m_vibratoPhase), jump);

    if (m_formantsDirty || std::abs(m_inhaleBlend - m_formantBlend) > 0.001f || std::abs(m_lipControl - m_formantLip) > 0.001f
        || std::abs(m_reedFreq - m_formantFreq) > 0.0005f * m_formantFreq)
        updateFormants();
}

//==============================================================================
void FreeReedModel::setBreathPressure (float pressure) noexcept
{
    const float sens  = m_params.velocitySens;
    const float pNorm = juce::jlimit(0.0f, 1.0f, pressure);

    // With full sensitivity the dynamic range is over 20 dB
    const float base = (1.0f - sens) * (0.50f + 0.50f * pNorm)
                     + sens * (0.08f + 0.92f * pNorm * m_velocityCurve);

    m_targetPressure = base * (0.40f + 0.60f * juce::jlimit(0.0f, 1.0f, m_params.blowPressure));
}

//==============================================================================
void FreeReedModel::noteOn (float midiNote, float velocity)
{
    m_noteVelocity = juce::jlimit(0.01f, 1.0f, velocity);
    m_active       = true;
    m_releasing    = false;
    m_amplitude    = 0.001f;
    m_pressure     = 0.05f + 0.20f * m_noteVelocity;
    m_baseMidiNote = midiNote;
    m_dcX1 = m_dcY1 = 0.f;
    m_popPhase1 = m_popPhase2 = 0.f;
    m_controlPos   = 0;
    m_firstControl = true;
    updateVelocityTables();

    // Soft notes bloom gently, hard strikes attack at once
    const float softness = (1.0f - m_params.velocitySens) + m_params.velocitySens * (0.35f + 0.65f * (1.0f - m_noteVelocity));
    const float blow     = m_params.blowPressure;

    m_chokeCountdown = -1;
    m_slapPressure   = 0.f;
    m_portatoDip     = 0.f;

    switch (m_params.articulation)
    {
        case Articulation::SlapTongue:
            // Percussive burst that stops itself after 40 ms
            m_chokeCountdown = std::max(1, juce::roundToInt(0.040f * m_sampleRate));
            m_slapPressure   = 2.2f * m_noteVelocity;
            m_popLevel       = 1.35f * m_noteVelocity;
            m_attackRate     = ratePerSample(0.0008f);
            break;

        case Articulation::Staccato:
            // Detached stroke that stops itself after 25-180 ms, depending on the tongue time
            m_chokeCountdown = std::max(1, juce::roundToInt(std::max(0.025f, m_params.tongueContactMs * 0.0018f) * m_sampleRate));
            m_slapPressure   = 0.20f * m_noteVelocity;
            m_popLevel       = 0.85f * m_noteVelocity * juce::jlimit(0.4f, 1.0f, blow + 0.3f);
            m_attackRate     = ratePerSample(0.0012f * softness);
            break;

        case Articulation::Portato:
            // Tongued attack with a brief dip, then sustains while held
            m_portatoDip     = 0.65f;
            m_popLevel       = 0.70f * m_noteVelocity * juce::jlimit(0.4f, 1.0f, blow + 0.3f);
            m_attackRate     = ratePerSample(0.0025f * softness);
            break;

        case Articulation::Legato:
        default:
            // Smooth 18-30 ms fade-in
            m_popLevel       = 0.15f * m_noteVelocity * juce::jlimit(0.3f, 1.0f, blow);
            m_attackRate     = ratePerSample(0.018f + 0.012f * softness);
            break;
    }

    // Under a drone the breath stays on suction; otherwise a new note is blown
    const bool inhale = m_breath.sustainedBass.load(std::memory_order_relaxed);
    m_respiratoryPhase = inhale ? kPi : 0.f;
    m_inhaleBlend      = inhale ? 1.f : 0.f;
    m_suctionTransient = inhale ? 1.f : 0.f;
    m_breath.phase.store(m_respiratoryPhase, std::memory_order_relaxed);
}

void FreeReedModel::noteOff (float releaseTime)
{
    m_releasing = true;

    switch (m_params.articulation)
    {
        case Articulation::Staccato:   m_releaseRate = ratePerSample(0.006f);      break;
        case Articulation::SlapTongue: m_releaseRate = ratePerSample(0.004f);      break;
        case Articulation::Portato:    m_releaseRate = ratePerSample(0.040f);      break;
        case Articulation::Legato:
        default:                       m_releaseRate = ratePerSample(releaseTime); break;
    }
}

void FreeReedModel::retriggerBreathPulse (float velocity, BreathDirection dir)
{
    // A voice that is releasing or idle has no note any more: reviving it would leave it hanging
    if (! isSustaining())
        return;

    m_noteVelocity = juce::jlimit(0.01f, 1.0f, velocity);
    updateVelocityTables();
    m_chokeCountdown = -1;

    const bool inhale = dir == BreathDirection::Inhale;
    m_respiratoryPhase = inhale ? kPi : 0.f;
    m_inhaleBlend      = inhale ? 1.f : 0.f;
    m_suctionTransient = inhale ? 1.f : 0.f;
    m_breath.phase.store(m_respiratoryPhase, std::memory_order_relaxed);
}

//==============================================================================
void FreeReedModel::render (float* output, int numSamples)
{
    while (numSamples > 0 && m_active)
    {
        if (m_controlPos == 0)
            updateControls();

        int n = std::min(numSamples, kControlInterval - m_controlPos);
        if (m_chokeCountdown > 0)
            n = std::min(n, m_chokeCountdown);

        renderSegment(output, n);
        output     += n;
        numSamples -= n;
        m_controlPos = (m_controlPos + n) % kControlInterval;

        if (m_chokeCountdown > 0 && (m_chokeCountdown -= n) == 0)
        {
            // A short note stops itself, key down or not
            m_chokeCountdown = -1;
            if (! m_releasing)
            {
                m_releasing   = true;
                m_releaseRate = ratePerSample(m_params.articulation == Articulation::SlapTongue ? 0.005f : 0.007f);
            }
        }
    }

    std::fill(output, output + numSamples, 0.f);
}

void FreeReedModel::renderSegment (float* output, int n)
{
    // Separate loops over short arrays: the compiler turns the arithmetic ones into SIMD code
    using Block = std::array<float, static_cast<size_t>(kControlInterval)>;
    alignas(16) Block sine, cosine, stepSine, stepCosine, mode1, mode2, reed, pressure, shimmer, noise, position;
    const auto count = static_cast<size_t>(n);

    // 1. Slow random movement, breath pressure, phases and air noise
    const float targetPressure = m_releasing ? 0.f : m_targetPressure * m_breath.swell.load(std::memory_order_relaxed);
    const float chiffGain      = 0.010f + 0.085f * m_inhaleBlend * m_params.suctionBite;

    for (size_t i = 0; i < count; ++i)
    {
        position[i] = static_cast<float>(m_controlPos + static_cast<int>(i));

        const float random = nextRandomFloat();
        m_jitter  += m_jitterCoeff * (random - m_jitter);
        m_shimmer += m_shimmerCoeff * (1.0f + 0.035f * random - m_shimmer);
        shimmer[i] = m_shimmer;

        m_pressure     += m_pressureCoeff * (targetPressure - m_pressure);
        m_slapPressure *= m_slapDecay;
        m_portatoDip   *= m_dipDecay;
        const float p   = (m_pressure + 0.45f * m_slapPressure) * (1.0f - 0.40f * m_portatoDip);

        const float increment = (m_increment.start + m_increment.step * position[i]) * (1.0f + 0.0025f * m_jitter);
        m_phase      = wrapTurns(m_phase + increment);
        m_modePhase1 = wrapTurns(m_modePhase1 + increment * kModeRatio1);
        m_modePhase2 = wrapTurns(m_modePhase2 + increment * kModeRatio2);
        stepSine[i] = m_phase;
        mode1[i]    = m_modePhase1;
        mode2[i]    = m_modePhase2;

        // Pink noise through the air friction band
        const float white = nextRandomFloat();
        m_noiseB0 = 0.99765f * m_noiseB0 + white * 0.0990460f;
        m_noiseB1 = 0.96300f * m_noiseB1 + white * 0.2965164f;
        m_noiseB2 = 0.57000f * m_noiseB2 + white * 1.0526913f;
        noise[i]  = m_chiffFilter.process(m_noiseB0 + m_noiseB1 + m_noiseB2 + white * 0.1848f) * chiffGain * p;

        m_breathJitter += m_breathJitterCoeff * (nextRandomFloat() - m_breathJitter);
        pressure[i] = p;
    }

    // 2. Reed: inharmonic modes, then the harmonics, each one rotating the previous
    for (size_t i = 0; i < count; ++i)
    {
        float s, c;
        sinCosTurns(stepSine[i], s, c);
        sine[i]   = stepSine[i]   = s;
        cosine[i] = stepCosine[i] = c;
        reed[i] = (m_modeLevel1.start + m_modeLevel1.step * position[i]) * sinTurns(mode1[i])
                + (m_modeLevel2.start + m_modeLevel2.step * position[i]) * sinTurns(mode2[i]);
    }

    for (int k = 0; k < m_numHarmonics; ++k)
    {
        const auto  h = static_cast<size_t>(k);
        const float level = m_harmonics[h].start, step = m_harmonics[h].step;
        const float offsetCos = m_offsetCos[h], offsetSin = m_offsetSin[h];

        for (size_t i = 0; i < count; ++i)
        {
            const float s = sine[i], c = cosine[i];
            reed[i]  += (level + step * position[i]) * (s * offsetCos + c * offsetSin);
            sine[i]   = s * stepCosine[i] + c * stepSine[i];
            cosine[i] = c * stepCosine[i] - s * stepSine[i];
        }
    }

    // 3. Aerodynamic saturation, before the formants
    const float inhaleDrive = 0.50f * m_inhaleBlend * m_params.suctionBite;
    for (size_t i = 0; i < count; ++i)
        reed[i] = aerodynamicSaturation(reed[i], pressure[i], inhaleDrive) * shimmer[i] + noise[i];

    if (m_popLevel > 0.f)
    {
        const float popIncrement = (380.f + 140.f * m_inhaleBlend) / m_sampleRate, popDecay = ratePerSample(0.014f);
        for (size_t i = 0; i < count; ++i)
        {
            m_popPhase1 = wrapTurns(m_popPhase1 + popIncrement);
            m_popPhase2 = wrapTurns(m_popPhase2 + 4.2f * popIncrement);
            reed[i]    += 0.45f * m_popLevel * (sinTurns(m_popPhase1) + 0.35f * sinTurns(m_popPhase2));
            m_popLevel  = std::max(0.f, m_popLevel - popDecay);
        }
    }

    // 4. Resonances, DC blocker and envelope
    const float airJitter = 1.0f + 0.006f * m_breathJitter;
    for (size_t i = 0; i < count; ++i)
    {
        float x = reed[i] * pressure[i] * (m_vibrato.start + m_vibrato.step * position[i]) * airJitter;
        x = m_formantChest.process(x);
        x = m_formantBody.process(x);
        x = m_formantPipe.process(x);
        x = m_formantReed.process(x);
        x = m_formantVocalTract.process(x);

        m_dcY1 = x - m_dcX1 + m_dcPole * m_dcY1;
        m_dcX1 = x;

        m_amplitude = m_releasing ? std::max(0.f, m_amplitude - m_releaseRate)
                                  : std::min(1.f, m_amplitude + m_attackRate);

        // S-shaped fade; polyphony gain and peak limiting come later (KhaenSynthesiser, OutputLimiter)
        output[i] = m_dcY1 * kOutputGain * m_amplitude * m_amplitude * (3.0f - 2.0f * m_amplitude);
    }

    if (m_releasing && m_amplitude <= 0.0001f)
    {
        m_active    = false;
        m_amplitude = 0.f;
    }
}
