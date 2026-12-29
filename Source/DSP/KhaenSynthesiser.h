#pragma once
#include <JuceHeader.h>
#include <array>
#include <memory>
#include "KhaenVoice.h"

//==============================================================================
/**
 * KhaenSynthesiser: 16-voice allocator for standard MIDI and MPE.
 *
 * juce::MPESynthesiser is not used because it takes critical sections in every block
 * and grows and shrinks its note list on the heap with every note. Here all storage is
 * fixed: rendering and MIDI handling never allocate or lock.
 *
 * Standard MIDI is the default, with a configurable pitch bend range. An MPE
 * Configuration Message (RPN 6) enables MPE zones, whose member channels bend by
 * +/-48 semitones unless the controller asks for another range.
 *
 * Notes C1-B1 (24-35) are breath keyswitches and never sound.
 *
 * Drone modes. While a drone is active the breath stays on suction.
 *   Off:  nothing.
 *   Auto: active while two keys exactly 5, 7 or 12 semitones apart are held, once both have
 *         been down for 150 ms.
 *   Wax:  like the wax that khaen players press on a finger hole. The keys held for 150 ms go
 *         on sounding after they are let go. Once every key is up the drone is set, and later
 *         notes play normally over it. It ends when the mode changes or with CC 120 / CC 123.
 */
class KhaenSynthesiser
{
public:
    static constexpr int kNumVoices = 16;
    static constexpr int kDefaultPitchBendRange = 2;
    static constexpr float kDroneHoldMs = 150.f;

    enum class DroneMode { Off = 0, Auto, Wax };

    KhaenSynthesiser();

    /** Silences every voice and gets ready to play. The MPE zone layout is kept. */
    void prepare (double sampleRate, int blockSize);

    /** Silences every voice at once and forgets pedals and controllers. */
    void reset();

    void setModelParameters (const FreeReedModel::Parameters& params);

    /** Pitch wheel range in semitones for standard MIDI. MPE zones have their own. */
    void setPitchBendRange (int semitones);

    /** When enabled (the default), a note beyond the 16th recycles the oldest voice. */
    void setNoteStealingEnabled (bool shouldSteal) noexcept { m_stealing = shouldSteal; }

    void setDroneMode (DroneMode mode);

    bool isMpeActive() const noexcept { return m_zones.isActive(); }

    /** Replaces the contents of the buffer. Events are applied at their exact sample position. */
    void renderNextBlock (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi);

    /** Breathing state shared by the voices of this instance only. */
    FreeReedModel::BreathState&       getBreathState()       noexcept { return m_breath; }
    const FreeReedModel::BreathState& getBreathState() const noexcept { return m_breath; }

    //==========================================================================
    static constexpr bool isKeyswitch (int note) noexcept { return note >= 24 && note <= 35; }
    static FreeReedModel::BreathDirection getKeyswitchDirection (int note) noexcept;

private:
    struct Channel
    {
        float bend      = 0.f;   // -1 .. 1
        float pressure  = 0.f;
        float timbre    = 0.5f;
        bool  sustain   = false;
        bool  sostenuto = false;
    };

    void handleMidiMessage (const juce::MidiMessage& m);
    void handleController (int channel, int number, int value);
    void noteOn (int channel, int note, float velocity);
    void noteOff (int channel, int note);
    void allNotesOff();
    void allSoundOff();
    void resetControllers (int channel);

    void setBend (int channel, float bend);
    void setPressure (int channel, float pressure);
    void setTimbre (int channel, float timbre);
    void setSustain (int channel, bool down);
    void setSostenuto (int channel, bool down);

    KhaenVoice* findIdleVoice() const noexcept;
    KhaenVoice* findVoiceToSteal() const noexcept;

    /** True if a message on `channel` affects a note on `noteChannel` (an MPE master channel affects its whole zone). */
    bool  affects (int channel, int noteChannel) const noexcept;
    bool  isMasterChannel (int channel) const noexcept;
    juce::MPEZone zoneFor (int channel) const noexcept;
    float bendInSemitones (int channel) const noexcept;
    bool  isPedalHolding (const KhaenVoice& voice) const noexcept;
    void  releaseUnheldVoices();

    void  updateBreath (int numSamples) noexcept;
    void  updateDrone (int numSamples) noexcept;
    bool  isDroneIntervalHeld() const noexcept;
    void  setDroneActive (bool active) noexcept;

    void  renderVoices (float* output, int numSamples);
    float getPolyphonyGain() const noexcept;

    Channel& state (int channel) noexcept             { return m_channels[static_cast<size_t>(channel - 1)]; }
    const Channel& state (int channel) const noexcept { return m_channels[static_cast<size_t>(channel - 1)]; }

    FreeReedModel::BreathState m_breath;
    std::array<std::unique_ptr<KhaenVoice>, kNumVoices> m_voices; // created once, in the constructor
    std::array<Channel, 16> m_channels;
    juce::MPEZoneLayout m_zones;

    juce::uint64 m_noteCounter   = 0;
    int          m_bendRange     = kDefaultPitchBendRange;
    bool         m_stealing      = true;

    DroneMode    m_droneMode      = DroneMode::Auto;
    bool         m_waxOpen        = true;    // held notes may still join the wax drone
    int          m_droneHold      = 1;       // samples
    float        m_breathSpeedHz  = 1.2f;
    float        m_breathCycle    = 0.f;     // position in the breathing swell, in turns
    double       m_sampleRate     = 44100.0;

    float m_polyGain       = 1.f;
    float m_polyGainCoeff  = 0.01f;
    bool  m_wasSilent      = true;
};
