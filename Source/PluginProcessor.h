#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "DSP/KhaenSynthesiser.h"
#include "DSP/OutputLimiter.h"
#include "FX/TapeDelay.h"
#include "FX/Harmonizer.h"
#include "FX/GranularCrystallizer.h"
#include "FX/ReverbEngine.h"
#include "Presets/PresetManager.h"
#include "MIDI/MidiCCManager.h"
#include "MIDI/RealtimeParameterBridge.h"
#include "DSP/SpectralAnalyzer.h"

//==============================================================================
/** Returns the musical interval description for a given semitone shift */
juce::String getMusicalIntervalName (float semitones);

//==============================================================================
/**
 * KhaenAudioProcessor — Main Audio Processor
 *
 * Architecture:
 *   MIDI In → KhaenSynthesiser (16 KhaenVoice, standard MIDI or MPE)
 *          → Post-FX Bus: TapeDelay → Harmonizer → GranularCrystallizer → ReverbEngine
 *          → Master volume → OutputLimiter → Audio Out
 *
 * All parameters managed by APVTS.
 * Latency reported to host (Cubase Pro compatible).
 * supportsMPE() returns true.
 */
class KhaenAudioProcessor : public juce::AudioProcessor,
                            private juce::AudioProcessorValueTreeState::Listener
{
public:
    //==========================================================================
    KhaenAudioProcessor();
    ~KhaenAudioProcessor() override;

    //==========================================================================
    // AudioProcessor overrides
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;


    #ifdef JucePlugin_Name
    const juce::String getName() const override { return JucePlugin_Name; }
    #else
    const juce::String getName() const override { return "Khaen"; }
    #endif

    bool   acceptsMidi()   const override { return true; }
    bool   producesMidi()  const override { return false; }
    bool   isMidiEffect()  const override { return false; }
    double getTailLengthSeconds() const override { return 3.5; } // reverb / delay tail
    bool   supportsMPE()   const override { return true; }

    //==========================================================================
    // Host programs map one-to-one to the factory presets in PresetManager
    int  getNumPrograms()   override { return m_presetManager.getNumPresets(); }
    int  getCurrentProgram() override { return m_presetManager.getCurrentPresetIndex(); }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    //==========================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;

    //==========================================================================
    // Public accessors for the editor
    juce::AudioProcessorValueTreeState& getAPVTS() { return m_apvts; }
    PresetManager& getPresetManager()              { return m_presetManager; }
    MidiCCManager& getMidiCCManager()              { return m_midiCCManager; }
    KhaenSynthesiser& getSynthesiser()             { return m_synth; }
    ReverbEngine& getReverb()                      { return m_reverb; }

    /** Load a preset by index (thread-safe via message thread) */
    void loadPreset (int index);

    /** Get the current output RMS level (for VU meter) */
    float getOutputRms() const noexcept { return m_outputRms.load(); }

    /** Limiter gain reduction in the last block, in positive dB (0 = idle). Lock-free. */
    float getGainReductionDb() const noexcept { return m_limiter.getGainReductionDb(); }

    /** Peak level in the last block just before the limiter, in dBFS. Lock-free. */
    float getPreLimiterPeakDb() const noexcept { return m_limiter.getInputPeakDb(); }

    /** Get raw audio sample for waveform visualizer (ring buffer) */
    float getVisualizerSample() noexcept;

    /** Get instantaneous detected/active MIDI note number (-1.f if none) */
    float getActiveNoteNumber() const noexcept { return m_activeNoteNumber.load(); }

    /** Get instantaneous global breath cycle phase and inhale/exhale direction */
    float getBreathPhase() const noexcept { return m_synth.getBreathState().phase.load(std::memory_order_relaxed); }
    bool  isBreathInhale() const noexcept { return m_synth.getBreathState().isInhale(); }
    bool  isSustainedBassHeld() const noexcept { return m_synth.getBreathState().sustainedBass.load(std::memory_order_relaxed); }

    /** Notes for the pipe display. Lock-free. */
    bool isNoteWaxed (int note) const noexcept    { return m_synth.isNoteWaxed(note); }
    bool isNoteSounding (int note) const noexcept { return m_synth.isNoteSounding(note); }

    /** Takes the wax off the drone reeds, from any thread. */
    void clearWax() noexcept { m_synth.requestClearWax(); }

    float getKeyswitchPulseFlash() const noexcept { return m_keyswitchPulseFlash.load(); }
    int   getLastKeyswitchNote() const noexcept { return m_lastKeyswitchNote.load(); }

    /** Tap Tempo, from the message thread. From the second tap on, the delay leaves the host
        tempo (Sync goes off) and takes the time between taps. Turning Sync on, or loading a
        preset, goes back to the host tempo. */
    void tapTempo();
    /** Tapped tempo if there is one, host tempo otherwise. */
    float getCurrentBpm() const noexcept { return m_currentBpm.load(std::memory_order_relaxed); }
    float getTapFlash() const noexcept { return m_tapFlash.load(std::memory_order_relaxed); }

    /** Returns true if the instrument is actively being played or producing sound */
    bool isInstrumentActive() const noexcept
    {
        return m_activeNoteNumber.load(std::memory_order_relaxed) >= 0.f
            || m_outputRms.load(std::memory_order_relaxed) > 0.001f
            || m_keyswitchPulseFlash.load(std::memory_order_relaxed) > 0.02f;
    }

    /** Access real-time spectral analyzer engine */
    SpectralAnalyzer& getSpectralAnalyzer() noexcept { return m_spectralAnalyzer; }
    const SpectralAnalyzer& getSpectralAnalyzer() const noexcept { return m_spectralAnalyzer; }

    /** Check if a specific MIDI note is currently held down */
    bool isMidiNoteHeld (int note) const noexcept
    {
        if (note >= 0 && note < 128)
            return m_heldNotes[static_cast<size_t>(note)];
        return false;
    }

    /** Consume MIDI activity flag for LED indicator (lock-free) */
    bool consumeMidiActivity() noexcept;
    bool hasMidiActivity() const noexcept;

private:
    //==========================================================================
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    /** Applies a reverb preset as soon as its parameter changes, with or without an editor,
        and hands the tempo back to the host when Sync is turned on. */
    void parameterChanged (const juce::String& parameterID, float newValue) override;

    /** Updates the UI state and controller mappings from the incoming MIDI. */
    void trackMidi (const juce::MidiBuffer& midi);

    /** Runs the effect chain, including the fade-out of its tails after All Sound Off. */
    void processEffects (juce::AudioBuffer<float>& buffer);
    void startTailFade (float milliseconds) noexcept;
    void resetEffects();
    void silenceVoices();

    /** Map APVTS parameters to DSP modules */
    void syncParameters();

    /** Build FreeReedModel::Parameters from APVTS (honouring macros) */
    FreeReedModel::Parameters buildPhysicsParams() const;

    //==========================================================================
    juce::AudioProcessorValueTreeState m_apvts;
    RealtimeParameterBridge m_parameterBridge;

    KhaenSynthesiser     m_synth;
    TapeDelay            m_tapeDelay;
    Harmonizer           m_harmonizer;
    GranularCrystallizer m_crystallizer;
    ReverbEngine         m_reverb;
    PresetManager        m_presetManager;
    OutputLimiter        m_limiter;
    MidiCCManager        m_midiCCManager { m_parameterBridge };
    SpectralAnalyzer     m_spectralAnalyzer;

    // Visualizer ring buffer (lock-free)
    static constexpr int kVisBufSize = 4096;
    std::array<float, kVisBufSize> m_visBuf {};
    std::atomic<int>   m_visWritePos { 0 };
    std::atomic<int>   m_visReadPos  { 0 };
    std::atomic<float> m_outputRms   { 0.f };
    std::atomic<float> m_activeNoteNumber { -1.f };
    std::atomic<float> m_keyswitchPulseFlash { 0.f };
    std::atomic<int>   m_lastKeyswitchNote   { -1 };
    std::atomic<float> m_lastKeyswitchVel    { 0.f };

    // Tap tempo & BPM tracking
    std::atomic<float> m_currentBpm { 120.0f };
    std::atomic<float> m_tappedBpm  { 0.f };    // 0 = follow the host
    std::atomic<float> m_tapFlash { 0.f };
    std::vector<double> m_tapTimes;
    juce::CriticalSection m_tapLock;

    // Keys held down, for the display
    std::array<bool, 128> m_heldNotes {};

    // Effect tails after All Sound Off: the wet signal fades out, then the effects are emptied
    juce::AudioBuffer<float> m_dryBuffer;
    float m_tailGain     = 1.f;
    float m_tailFadeStep = 0.f; // 0 = not fading

    // Reverb parameters driven by the reverb presets: size, decay, damp, width, mix
    std::array<juce::RangedAudioParameter*, 5> m_reverbPresetTargets {};
    std::atomic<bool> m_restoringState { false };

    // Parameter readers (lock-free access in processBlock)
    RealtimeParameterBridge::Reader m_pReedStiffness;
    RealtimeParameterBridge::Reader m_pBoreDiameter;
    RealtimeParameterBridge::Reader m_pBlowPressure;
    RealtimeParameterBridge::Reader m_pLipDamping;
    RealtimeParameterBridge::Reader m_pBoreReflection;
    RealtimeParameterBridge::Reader m_pMaterial;

    RealtimeParameterBridge::Reader m_pMacroAir;
    RealtimeParameterBridge::Reader m_pMacroEmbouchure;
    RealtimeParameterBridge::Reader m_pMacroResonance;

    RealtimeParameterBridge::Reader m_pBreathSpeed;
    RealtimeParameterBridge::Reader m_pSuctionBite;
    RealtimeParameterBridge::Reader m_pDroneMode;
    RealtimeParameterBridge::Reader m_pArticulation;
    RealtimeParameterBridge::Reader m_pTongueContact;
    RealtimeParameterBridge::Reader m_pVocalTract;
    RealtimeParameterBridge::Reader m_pVelocitySens;
    RealtimeParameterBridge::Reader m_pMasterVolume;
    RealtimeParameterBridge::Reader m_pPitchBendRange;

    RealtimeParameterBridge::Reader m_pDelayTime;
    RealtimeParameterBridge::Reader m_pDelayFeedback;
    RealtimeParameterBridge::Reader m_pDelayMix;
    RealtimeParameterBridge::Reader m_pDelayPingPong;
    RealtimeParameterBridge::Reader m_pDelayWow;
    RealtimeParameterBridge::Reader m_pDelayFlutter;
    RealtimeParameterBridge::Reader m_pDelayHfDamp;
    RealtimeParameterBridge::Reader m_pDelayBypass;
    RealtimeParameterBridge::Reader m_pDelaySync;
    RealtimeParameterBridge::Reader m_pDelayDivision;

    RealtimeParameterBridge::Reader m_pHarmonShift;
    RealtimeParameterBridge::Reader m_pHarmonMix;
    RealtimeParameterBridge::Reader m_pHarmonVoices;
    RealtimeParameterBridge::Reader m_pHarmonDetune;
    RealtimeParameterBridge::Reader m_pHarmonBypass;

    RealtimeParameterBridge::Reader m_pCrystalGrain;
    RealtimeParameterBridge::Reader m_pCrystalDelay;
    RealtimeParameterBridge::Reader m_pCrystalFeedback;
    RealtimeParameterBridge::Reader m_pCrystalMix;
    RealtimeParameterBridge::Reader m_pCrystalMode;
    RealtimeParameterBridge::Reader m_pCrystalFreeze;
    RealtimeParameterBridge::Reader m_pCrystalPitch;
    RealtimeParameterBridge::Reader m_pCrystalLoopMs;
    RealtimeParameterBridge::Reader m_pCrystalBypass;

    RealtimeParameterBridge::Reader m_pReverbSize;
    RealtimeParameterBridge::Reader m_pReverbDecay;
    RealtimeParameterBridge::Reader m_pReverbDamp;
    RealtimeParameterBridge::Reader m_pReverbWidth;
    RealtimeParameterBridge::Reader m_pReverbMix;
    RealtimeParameterBridge::Reader m_pReverbPreset;
    RealtimeParameterBridge::Reader m_pReverbBypass;
    
    std::atomic<int>    m_midiActivity {0};
    double              m_sampleRate { 44100.0 };
    
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(KhaenAudioProcessor)
};
