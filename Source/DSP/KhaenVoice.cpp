#include "KhaenVoice.h"

//==============================================================================
void KhaenVoice::prepare (double sampleRate, int blockSize)
{
    const double sr = sampleRate > 0.0 ? sampleRate : 44100.0;
    const int smoothSamples = static_cast<int>(sr * kSmoothingMs / 1000.0);

    m_pressureSmooth.reset(smoothSamples);
    m_bendSmooth.reset(smoothSamples);
    m_timbreSmooth.reset(smoothSamples);
    m_fadeSamples = juce::jmax(1, juce::roundToInt(sr * kFadeOutMs / 1000.0));

    m_model.prepare(sr, blockSize);
    kill();
}

//==============================================================================
void KhaenVoice::start (const Note& note)
{
    m_note     = note;
    m_released = false;
    beginNote();
}

void KhaenVoice::steal (const Note& note)
{
    m_note     = note;
    m_released = false;
    m_hasNext  = true;
    beginFade();
}

void KhaenVoice::fadeOut()
{
    if (isIdle())
        return;

    m_released = true;
    m_hasNext  = false;
    beginFade();
}

void KhaenVoice::release()
{
    if (isIdle() || m_released)
        return;

    m_released = true;
    if (m_state == State::Sounding)
        m_model.noteOff(0.12f); // 120 ms release (other articulations use shorter ones)
}

void KhaenVoice::kill()
{
    m_model.reset();
    m_state         = State::Idle;
    m_released      = false;
    m_hasNext       = false;
    m_fadeRemaining = 0;
    keyDown         = false;
    sostenutoHeld   = false;
}

//==============================================================================
void KhaenVoice::beginNote()
{
    m_state        = State::Sounding;
    m_hasNext      = false;
    m_velocity     = m_note.velocity > 0.01f ? m_note.velocity : 0.8f;
    m_soundingNote = static_cast<float>(m_note.number);

    m_bendSmooth.setCurrentAndTargetValue(m_note.bendSemitones);

    // Standard keyboards send no pressure, so velocity drives the breath instead
    const float breath = breathFor(m_note.pressure);
    m_pressureSmooth.setCurrentAndTargetValue(0.15f * breath);
    m_pressureSmooth.setTargetValue(breath);
    m_model.setBreathPressure(breath);

    m_timbreSmooth.setCurrentAndTargetValue(m_note.timbre);
    m_model.setLipControl(m_note.timbre);

    m_model.noteOn(m_soundingNote, m_velocity);
    m_model.setPitch(m_soundingNote + m_note.bendSemitones);
}

void KhaenVoice::beginFade()
{
    // A fade already in progress keeps going, so repeated steals never restart it
    if (m_state != State::FadingOut)
    {
        m_state         = State::FadingOut;
        m_fadeRemaining = m_fadeSamples;
    }
}

void KhaenVoice::finishFade()
{
    if (! m_hasNext)
    {
        kill();
        return;
    }

    m_model.reset();
    beginNote();
    if (m_released) // the key went up during the fade
        m_model.noteOff(0.12f);
}

//==============================================================================
void KhaenVoice::retriggerBreathPulse (float velocity, FreeReedModel::BreathDirection dir)
{
    if (m_state != State::Sounding || m_released || ! m_model.isSustaining())
        return;

    m_model.retriggerBreathPulse(velocity, dir);
    m_pressureSmooth.setCurrentAndTargetValue(std::min(1.4f, m_pressureSmooth.getCurrentValue() + 0.35f * velocity));
}

//==============================================================================
void KhaenVoice::setBend (float semitones)
{
    m_note.bendSemitones = semitones;
    if (m_state == State::Sounding)
        m_bendSmooth.setTargetValue(semitones);
}

void KhaenVoice::setPressure (float pressure)
{
    m_note.pressure = pressure;
    if (m_state == State::Sounding)
        m_pressureSmooth.setTargetValue(breathFor(pressure));
}

void KhaenVoice::setTimbre (float timbre)
{
    m_note.timbre = timbre;
    if (m_state == State::Sounding)
        m_timbreSmooth.setTargetValue(timbre);
}

//==============================================================================
float KhaenVoice::getWeight() const noexcept
{
    if (isIdle())
        return 0.f;
    return m_state == State::Sounding && m_released ? m_model.getAmplitude() : 1.f;
}

//==============================================================================
void KhaenVoice::render (float* output, int numSamples)
{
    for (int i = 0; i < numSamples && ! isIdle(); ++i)
    {
        m_model.setPitch(m_soundingNote + m_bendSmooth.getNextValue());
        m_model.setBreathPressure(m_pressureSmooth.getNextValue());
        m_model.setLipControl(m_timbreSmooth.getNextValue());

        float sample = m_model.processSample();

        if (m_state == State::FadingOut)
        {
            sample *= static_cast<float>(m_fadeRemaining) / static_cast<float>(m_fadeSamples);
            if (--m_fadeRemaining <= 0)
                finishFade();
        }
        else if (! m_model.isActive())
        {
            kill(); // release finished, or a staccato note choked itself
        }

        output[i] += sample;
    }
}
