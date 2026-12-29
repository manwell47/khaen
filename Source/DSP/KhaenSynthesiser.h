#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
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
 *   Wax:  like the wax that khaen players press on a finger hole. The first two keys held for
 *         150 ms are waxed, however short their sound is (staccato); later notes play normally over
 *         them. A waxed reed still needs air: it sounds while any key is down, a sustain pedal is
 *         down or CC 2 is up. CC 11 does not count: hosts often leave it at 127. When the air
 *         stops it hangs on for 400 ms, to bridge the gaps of a melody, and then releases. The wax
 *         stays on for the next phrase until it is cleared or the mode changes. CC 120 / CC 123
 *         silence the drone but leave the wax.
 */
class KhaenSynthesiser
{
public:
    static constexpr int kNumVoices = 16;
    static constexpr int kDefaultPitchBendRange = 2;
    static constexpr float kDroneHoldMs = 150.f;
    static constexpr int   kMaxWaxedNotes = 2;
    static constexpr float kWaxHangMs = 400.f;
    static constexpr int   kAirThreshold = 10;   // CC 2 values from here on count as blowing

    enum class DroneMode { Off = 0, Auto, Wax };

    KhaenSynthesiser();

    /** Silences every voice and gets ready to play. The MPE zone layout is kept. */
    void prepare (double sampleRate, int blockSize);

    /** Silences every voice at once and forgets pedals, controllers and wax. */
    void reset();

    void setModelParameters (const FreeReedModel::Parameters& params);

    /** Pitch wheel range in semitones for standard MIDI. MPE zones have their own. */
    void setPitchBendRange (int semitones);

    /** When enabled (the default), a note beyond the 16th recycles the oldest voice. */
    void setNoteStealingEnabled (bool shouldSteal) noexcept { m_stealing = shouldSteal; }

    void setDroneMode (DroneMode mode);

    bool isMpeActive() const noexcept { return m_zones.isActive(); }

    /** Takes the wax off every reed at the start of the next block. Safe from any thread. */
    void requestClearWax() noexcept { m_clearWaxRequested.store(true, std::memory_order_release); }

    /** Notes for the display, updated once per block. Lock-free, safe from any thread. */
    bool isNoteWaxed    (int note) const noexcept { return m_waxedNotes.contains(note); }    // set as a drone, sounding or not
    bool isNoteSounding (int note) const noexcept { return m_soundingNotes.contains(note); } // key, pedal or drone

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
        bool  breath    = false; // CC 2 is up
    };

    /** A physical key. Its voice may end long before it goes up (staccato, voice stealing). */
    struct Key
    {
        KhaenVoice::Note note;          // as it was struck
        juce::uint16 channels = 0;      // one bit for each MIDI channel that holds it down
        int  heldSamples = 0;
        bool mayBeWaxed  = false;       // false for the keys that were down when the wax was cleared

        bool isDown() const noexcept { return channels != 0; }
    };

    void handleMidiMessage (const juce::MidiMessage& m);
    void handleController (int channel, int number, int value);
    void noteOn (int channel, int note, float velocity);
    void noteOff (int channel, int note);
    KhaenVoice* startVoice (const KhaenVoice::Note& note);
    void pressKey (const KhaenVoice::Note& note) noexcept;
    void releaseKey (int channel, int note) noexcept;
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

    void  updateWax (int numSamples) noexcept;
    void  waxHeldNotes() noexcept;
    void  soundWaxedReeds (bool startMissing) noexcept;
    void  releaseWaxedReeds() noexcept;
    void  clearWax() noexcept;
    void  silenceWax() noexcept;
    bool  isAirFlowing() const noexcept;
    bool  isWaxed (int note) const noexcept;
    void  publishNotes() noexcept;

    void  renderVoices (float* output, int numSamples);
    float getPolyphonyGain() const noexcept;

    /** A set of MIDI notes that one thread writes and any thread reads. */
    class NoteSet
    {
    public:
        using Bits = std::array<juce::uint64, 2>;

        void store (const Bits& bits) noexcept
        {
            for (size_t i = 0; i < bits.size(); ++i)
                m_words[i].store(bits[i], std::memory_order_relaxed);
        }

        bool contains (int note) const noexcept
        {
            return note >= 0 && note < 128
                && ((m_words[static_cast<size_t>(note / 64)].load(std::memory_order_relaxed) >> (note % 64)) & 1) != 0;
        }

    private:
        std::array<std::atomic<juce::uint64>, 2> m_words {};
    };

    Channel& state (int channel) noexcept             { return m_channels[static_cast<size_t>(channel - 1)]; }
    const Channel& state (int channel) const noexcept { return m_channels[static_cast<size_t>(channel - 1)]; }

    FreeReedModel::BreathState m_breath;
    std::array<std::unique_ptr<KhaenVoice>, kNumVoices> m_voices; // created once, in the constructor
    std::array<Channel, 16> m_channels;
    std::array<Key, 128> m_keys;      // by note number, without the keyswitches
    juce::MPEZoneLayout m_zones;

    juce::uint64 m_noteCounter   = 0;
    int          m_bendRange     = kDefaultPitchBendRange;
    bool         m_stealing      = true;

    DroneMode    m_droneMode      = DroneMode::Auto;

    // Wax drone
    std::array<KhaenVoice::Note, kMaxWaxedNotes> m_wax;  // the notes under the wax, the first m_numWaxed are valid
    int          m_numWaxed       = 0;
    int          m_waxHangLength  = 1;       // samples
    int          m_waxHang        = 0;       // samples left before the drone runs out of air, 0 = silent
    bool         m_waxAttack      = false;   // a new key or new air: reeds that are not sounding start
    bool         m_waxMuted       = false;   // after a panic message, until a new key or new air
    std::atomic<bool> m_clearWaxRequested { false };

    int          m_droneHold      = 1;       // samples
    float        m_breathSpeedHz  = 1.2f;
    float        m_breathCycle    = 0.f;     // position in the breathing swell, in turns
    double       m_sampleRate     = 44100.0;

    NoteSet m_waxedNotes, m_soundingNotes;

    float m_polyGain       = 1.f;
    float m_polyGainCoeff  = 0.01f;
    bool  m_wasSilent      = true;
};
