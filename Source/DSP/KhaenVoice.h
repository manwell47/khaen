#pragma once
#include <JuceHeader.h>
#include "FreeReedModel.h"

//==============================================================================
/**
 * KhaenVoice: one of the synthesiser's fixed set of voices.
 *
 * Wraps a FreeReedModel and handles its expression:
 *   - Pressure (Z-axis)   -> breath intensity
 *   - Slide (Y-axis)      -> lip control / timbre
 *   - Pitch bend (X-axis) -> already converted to semitones by the synthesiser
 *
 * Nothing here allocates or locks, so every method can run on the audio thread.
 */
class KhaenVoice
{
public:
    struct Note
    {
        int   channel       = 1;
        int   number        = 60;
        float velocity      = 0.8f;  // as played, 0..1
        float bendSemitones = 0.f;
        float pressure      = 0.f;
        float timbre        = 0.5f;
        juce::uint64 order  = 0;     // increases with every note, so the smallest is the oldest
    };

    /** Length of the fade-out applied to a voice that is stolen or silenced by All Sound Off. */
    static constexpr float kFadeOutMs = 4.f;

    explicit KhaenVoice (FreeReedModel::BreathState& breath) : m_model(breath) {}

    void prepare (double sampleRate, int blockSize);
    void setModelParameters (const FreeReedModel::Parameters& params) { m_model.setParameters(params); }

    //==========================================================================
    /** Starts a note on an idle voice. */
    void start (const Note& note);

    /** Fades out whatever is sounding, then starts the new note on this same voice. */
    void steal (const Note& note);

    /** Key up (or pedal up): enters the release phase. */
    void release();

    /** Fades out in kFadeOutMs and becomes idle. */
    void fadeOut();

    /** Becomes idle at once. Only for when no audio is being rendered. */
    void kill();

    /** Breath accent. Ignored unless the note is still held: a keyswitch never revives a released voice. */
    void retriggerBreathPulse (float velocity, FreeReedModel::BreathDirection dir);

    //==========================================================================
    void setBend (float semitones);
    void setPressure (float pressure);
    void setTimbre (float timbre);

    /** MIDI velocity (0..1] to playing strength. The softest note keeps about an eighth of the range. */
    static float expressiveVelocity (float velocity) noexcept;

    /** Adds this voice to the buffer. */
    void render (float* output, int numSamples);

    //==========================================================================
    bool isIdle()     const noexcept { return m_state == State::Idle; }
    bool isReleased() const noexcept { return m_released; }
    bool isHeld()     const noexcept { return ! isIdle() && ! m_released; }
    const Note& getNote() const noexcept { return m_note; }

    /** Contribution of this voice to the polyphony count: 1 while held, fading to 0 on release. */
    float getWeight() const noexcept;

    bool keyDown        = false;  // physical key state, managed by the synthesiser
    bool sostenutoHeld  = false;  // latched by the sostenuto pedal
    bool waxed          = false;  // sounding as part of the wax drone, also managed by the synthesiser
    bool mayBeWaxed     = false;  // false for the keys that were down when the wax was cleared
    int  heldSamples    = 0;      // how long the key has been down

private:
    enum class State { Idle, Sounding, FadingOut };

    void beginNote();
    void beginFade();
    void finishFade();
    float breathFor (float pressure) const noexcept { return pressure > 0.01f ? pressure : m_velocity; }
    void updateModel (int numSamples) noexcept;

    FreeReedModel m_model;
    State  m_state     = State::Idle;
    bool   m_released  = false;
    bool   m_hasNext   = false;   // m_note starts when the current fade-out ends
    Note   m_note;
    float  m_soundingNote = 60.f; // still the previous note during a fade-out
    float  m_velocity     = 0.8f;

    int    m_fadeSamples   = 1;
    int    m_fadeRemaining = 0;

    // Short ramps to avoid zipper noise
    juce::SmoothedValue<float> m_pressureSmooth { 0.f };
    juce::SmoothedValue<float> m_bendSmooth     { 0.f };
    juce::SmoothedValue<float> m_timbreSmooth   { 0.f };

    static constexpr float kSmoothingMs = 10.f;
};
