#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Presets/PresetManager.h"

using APVTS = juce::AudioProcessorValueTreeState;
using Params = APVTS::ParameterLayout;

//==============================================================================
juce::String getMusicalIntervalName (float semitones)
{
    int st = juce::roundToInt(semitones);
    switch (st)
    {
        case -24: return "-2 Octaves (-24st)";
        case -19: return "-Perfect 12th (-19st)";
        case -17: return "-Perfect 11th (-17st)";
        case -16: return "-Major 10th (-16st)";
        case -15: return "-Minor 10th (-15st)";
        case -14: return "-Major 9th (-14st)";
        case -13: return "-Minor 9th (-13st)";
        case -12: return "-1 Octave (-12st)";
        case -11: return "-Major 7th (-11st)";
        case -10: return "-Minor 7th (-10st)";
        case -9:  return "-Major 6th (-9st)";
        case -8:  return "-Minor 6th (-8st)";
        case -7:  return "-Perfect 5th (-7st)";
        case -6:  return "-Tritone (-6st)";
        case -5:  return "-Perfect 4th (-5st)";
        case -4:  return "-Major 3rd (-4st)";
        case -3:  return "-Minor 3rd (-3st)";
        case -2:  return "-Major 2nd (-2st)";
        case -1:  return "-Minor 2nd (-1st)";
        case 0:   return "Unison (0st)";
        case 1:   return "+Minor 2nd (+1st)";
        case 2:   return "+Major 2nd (+2st)";
        case 3:   return "+Minor 3rd (+3st)";
        case 4:   return "+Major 3rd (+4st)";
        case 5:   return "+Perfect 4th (+5st)";
        case 6:   return "+Tritone (+6st)";
        case 7:   return "+Perfect 5th (+7st)";
        case 8:   return "+Minor 6th (+8st)";
        case 9:   return "+Major 6th (+9st)";
        case 10:  return "+Minor 7th (+10st)";
        case 11:  return "+Major 7th (+11st)";
        case 12:  return "+1 Octave (+12st)";
        case 13:  return "+Minor 9th (+13st)";
        case 14:  return "+Major 9th (+14st)";
        case 15:  return "+Minor 10th (+15st)";
        case 16:  return "+Major 10th (+16st)";
        case 17:  return "+Perfect 11th (+17st)";
        case 19:  return "+Perfect 12th (+19st)";
        case 24:  return "+2 Octaves (+24st)";
        default:
            return (st > 0 ? "+" : "") + juce::String(st) + " st";
    }
}

//==============================================================================
namespace
{
    /**
     * A switch that always reports 0 or 1. The JUCE class reports whatever number the host sent, such
     * as 0.8, and keeps it when a project with the switch on is restored, because 0.8 already means "on".
     */
    class SwitchParameter final : public juce::AudioParameterBool
    {
    public:
        using juce::AudioParameterBool::AudioParameterBool;

    private:
        float getValue() const override { return get() ? 1.f : 0.f; }
    };
}

//==============================================================================
APVTS::ParameterLayout KhaenAudioProcessor::createParameterLayout()
{
    Params params;

    auto pct  = [](float v) { return juce::NormalisableRange<float>(0.f, 1.f, 0.001f); (void)v; };
    auto ms   = [](float lo, float hi) { return juce::NormalisableRange<float>(lo, hi, 0.1f); };
    auto semi = []() { return juce::NormalisableRange<float>(-24.f, 24.f, 1.0f); };

    // ── Reed, pipe & breath ───────────────────────────────────────────────────
    params.add(std::make_unique<juce::AudioParameterFloat>("reedStiffness",  "Reed Stiffness",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.65f));
    params.add(std::make_unique<juce::AudioParameterFloat>("boreDiameter",   "Bore Diameter (mm)",
        juce::NormalisableRange<float>(8.f, 30.f, 0.1f), 14.f));
    params.add(std::make_unique<juce::AudioParameterFloat>("blowPressure",   "Blow Pressure",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.55f));
    params.add(std::make_unique<juce::AudioParameterFloat>("lipDamping",     "Lip Damping",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.30f));
    params.add(std::make_unique<juce::AudioParameterFloat>("boreReflection", "Bore Reflection",
        juce::NormalisableRange<float>(0.80f, 0.999f, 0.001f), 0.97f));
    juce::StringArray materials { "Bamboo", "Aged Bamboo", "Jade", "Brass", "PVC", "Dark Wood", "Metal" };
    params.add(std::make_unique<juce::AudioParameterChoice>("material", "Material", materials, 0));
    params.add(std::make_unique<juce::AudioParameterFloat>("breathSpeed", "Breath Speed",
        juce::NormalisableRange<float>(0.20f, 3.0f, 0.05f), 1.20f));
    params.add(std::make_unique<juce::AudioParameterFloat>("suctionBite", "Suction Bite",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.65f));
    juce::StringArray droneModes { "Off", "Auto", "Wax (Latch)" };
    params.add(std::make_unique<juce::AudioParameterChoice>("droneMode", "Drone", droneModes, 1));

    // ── Articulation & Vocal Tract ────────────────────────────────────────────
    juce::StringArray articulations { "Legato", "Portato", "Staccato", "Slap Tongue" };
    params.add(std::make_unique<juce::AudioParameterChoice>("articulation", "Articulation", articulations, 0));
    params.add(std::make_unique<juce::AudioParameterFloat>("tongueContact", "Tongue Contact (ms)",
        juce::NormalisableRange<float>(10.0f, 100.0f, 0.5f), 35.0f));
    params.add(std::make_unique<juce::AudioParameterFloat>("vocalTract", "Vocal Tract Formant",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.50f));
    params.add(std::make_unique<juce::AudioParameterFloat>("velocitySens", "Velocity Sensitivity",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.80f));
    params.add(std::make_unique<juce::AudioParameterFloat>("masterVolume", "Master Volume (dB)",
        juce::NormalisableRange<float>(-24.0f, 6.0f, 0.1f), 0.0f));

    // ── Macros ────────────────────────────────────────────────────────────────
    params.add(std::make_unique<juce::AudioParameterFloat>("macroAir",        "Air",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.50f));
    params.add(std::make_unique<juce::AudioParameterFloat>("macroEmbouchure", "Embouchure",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.50f));
    params.add(std::make_unique<juce::AudioParameterFloat>("macroResonance",  "Resonance",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.50f));

    // ── Tape Delay ────────────────────────────────────────────────────────────
    params.add(std::make_unique<juce::AudioParameterFloat>("delayTime",     "Delay Time",
        ms(10.f, 2000.f), 400.f));
    params.add(std::make_unique<juce::AudioParameterFloat>("delayFeedback", "Delay Feedback",
        juce::NormalisableRange<float>(0.f, 0.95f, 0.01f), 0.30f));
    params.add(std::make_unique<juce::AudioParameterFloat>("delayMix",      "Delay Mix",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.0f));
    params.add(std::make_unique<SwitchParameter>("delayPingPong", "Ping-Pong", false));
    params.add(std::make_unique<juce::AudioParameterFloat>("delayWow",      "Delay Wow",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.15f));
    params.add(std::make_unique<juce::AudioParameterFloat>("delayFlutter",  "Delay Flutter",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.08f));
    params.add(std::make_unique<juce::AudioParameterFloat>("delayHfDamp",   "HF Damping",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.65f));
    params.add(std::make_unique<SwitchParameter>("delayBypass",    "Delay Bypass", false));
    params.add(std::make_unique<SwitchParameter>("delaySync",      "Delay Sync to Host", false));
    juce::StringArray divisions { "1/1", "1/2D", "1/2", "1/2T", "1/4D", "1/4", "1/4T", "1/8D", "1/8", "1/8T", "1/16D", "1/16", "1/16T", "1/32" };
    params.add(std::make_unique<juce::AudioParameterChoice>("delayDivision", "Delay Division", divisions, 7));

    // ── Harmonizer ────────────────────────────────────────────────────────────
    auto semiRange = juce::NormalisableRange<float>(-24.f, 24.f, 1.0f);
    params.add(std::make_unique<juce::AudioParameterFloat>(
        "harmonShift", "Harmonizer Shift", semiRange, 0.f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [](float val, int /*maxLen*/) { return getMusicalIntervalName(val); },
        [](const juce::String& text) { return text.getFloatValue(); }));
    params.add(std::make_unique<juce::AudioParameterFloat>("harmonMix",    "Harmonizer Mix",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.0f));
    params.add(std::make_unique<juce::AudioParameterFloat>("harmonVoices", "Harm Spread",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.3f));
    params.add(std::make_unique<juce::AudioParameterFloat>("harmonDetune", "Detune (cents)",
        juce::NormalisableRange<float>(-50.f, 50.f, 0.5f), 0.f));
    params.add(std::make_unique<SwitchParameter>("harmonBypass",  "Harmonizer Bypass", false));

    // ── Granular Crystallizer ─────────────────────────────────────────────────
    params.add(std::make_unique<juce::AudioParameterFloat>("crystalGrainMs",  "Grain Size (ms)",
        ms(20.f, 500.f), 120.f));
    params.add(std::make_unique<juce::AudioParameterFloat>("crystalDelayMs",  "Crystal Delay (ms)",
        ms(10.f, 1000.f), 350.f));
    params.add(std::make_unique<juce::AudioParameterFloat>("crystalFeedback", "Crystal Feedback",
        juce::NormalisableRange<float>(0.f, 0.90f, 0.01f), 0.35f));
    params.add(std::make_unique<juce::AudioParameterFloat>("crystalMix",      "Crystal Mix",
        juce::NormalisableRange<float>(0.f, 1.f, 0.01f), 0.0f));
    juce::StringArray crystalModes { "Reverse Echo", "Pitch Feedback", "Glitched Freeze" };
    params.add(std::make_unique<juce::AudioParameterChoice>("crystalMode", "Crystal Mode", crystalModes, 0));
    params.add(std::make_unique<SwitchParameter>("crystalFreeze", "Freeze Gate", false));
    params.add(std::make_unique<juce::AudioParameterFloat>("crystalLoopMs",   "Loop Size (ms)",
        ms(20.f, 500.f), 80.f));
    params.add(std::make_unique<juce::AudioParameterFloat>(
        "crystalPitch", "Crystal Pitch",
        juce::NormalisableRange<float>(-24.f, 24.f, 1.0f), 12.f,
        juce::String(),
        juce::AudioProcessorParameter::genericParameter,
        [](float val, int /*maxLen*/) { return getMusicalIntervalName(val); },
        [](const juce::String& text) { return text.getFloatValue(); }));
    params.add(std::make_unique<SwitchParameter>("crystalBypass",    "Crystallizer Bypass", false));

    // ── Reverb Engine (Laos Presets) ──────────────────────────────────────────
    params.add(std::make_unique<juce::AudioParameterFloat>("reverbSize",   "Reverb Size",
        juce::NormalisableRange<float>(0.10f, 1.0f, 0.01f), 0.70f));
    params.add(std::make_unique<juce::AudioParameterFloat>("reverbDecay",  "Reverb Decay",
        juce::NormalisableRange<float>(0.10f, 0.98f, 0.01f), 0.70f));
    params.add(std::make_unique<juce::AudioParameterFloat>("reverbDamp",   "Reverb Damping",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.40f));
    params.add(std::make_unique<juce::AudioParameterFloat>("reverbWidth",  "Reverb Width",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.85f));
    params.add(std::make_unique<juce::AudioParameterFloat>("reverbMix",    "Reverb Mix",
        juce::NormalisableRange<float>(0.0f, 1.0f, 0.01f), 0.25f));
    juce::StringArray laosPresets {
        "Wat Phu (Ancient Temple)",
        "Luang Prabang Sanctuary",
        "Tham Kong Lor (Giant Cave)",
        "That Luang Pavilion",
        "Mekong River Grotto"
    };
    params.add(std::make_unique<juce::AudioParameterChoice>("reverbPreset", "Reverb Preset", laosPresets, 0));
    params.add(std::make_unique<SwitchParameter>("reverbBypass",  "Reverb Bypass", false));

    // ── MIDI ──────────────────────────────────────────────────────────────────
    params.add(std::make_unique<juce::AudioParameterInt>("pitchBendRange", "Pitch Bend Range (st)",
        1, 48, KhaenSynthesiser::kDefaultPitchBendRange));

    return params;
}

//==============================================================================
KhaenAudioProcessor::KhaenAudioProcessor()
    : juce::AudioProcessor(juce::AudioProcessor::BusesProperties()
        .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      m_apvts(*this, nullptr, "KhaenState", createParameterLayout())
{
    // Cache parameter readers for lock-free audio-thread access
    m_parameterBridge.attach(m_apvts);
    m_pReedStiffness   = m_parameterBridge.makeReader("reedStiffness");
    m_pBoreDiameter    = m_parameterBridge.makeReader("boreDiameter");
    m_pBlowPressure    = m_parameterBridge.makeReader("blowPressure");
    m_pLipDamping      = m_parameterBridge.makeReader("lipDamping");
    m_pBoreReflection  = m_parameterBridge.makeReader("boreReflection");
    m_pMaterial        = m_parameterBridge.makeReader("material");
    m_pBreathSpeed     = m_parameterBridge.makeReader("breathSpeed");
    m_pSuctionBite     = m_parameterBridge.makeReader("suctionBite");
    m_pDroneMode       = m_parameterBridge.makeReader("droneMode");
    m_pArticulation    = m_parameterBridge.makeReader("articulation");
    m_pTongueContact   = m_parameterBridge.makeReader("tongueContact");
    m_pVocalTract      = m_parameterBridge.makeReader("vocalTract");
    m_pVelocitySens    = m_parameterBridge.makeReader("velocitySens");
    m_pMasterVolume    = m_parameterBridge.makeReader("masterVolume");

    m_pPitchBendRange  = m_parameterBridge.makeReader("pitchBendRange");

    m_pMacroAir        = m_parameterBridge.makeReader("macroAir");
    m_pMacroEmbouchure = m_parameterBridge.makeReader("macroEmbouchure");
    m_pMacroResonance  = m_parameterBridge.makeReader("macroResonance");

    m_pDelayTime       = m_parameterBridge.makeReader("delayTime");
    m_pDelayFeedback   = m_parameterBridge.makeReader("delayFeedback");
    m_pDelayMix        = m_parameterBridge.makeReader("delayMix");
    m_pDelayPingPong   = m_parameterBridge.makeReader("delayPingPong");
    m_pDelayWow        = m_parameterBridge.makeReader("delayWow");
    m_pDelayFlutter    = m_parameterBridge.makeReader("delayFlutter");
    m_pDelayHfDamp     = m_parameterBridge.makeReader("delayHfDamp");
    m_pDelayBypass     = m_parameterBridge.makeReader("delayBypass");
    m_pDelaySync       = m_parameterBridge.makeReader("delaySync");
    m_pDelayDivision   = m_parameterBridge.makeReader("delayDivision");

    m_pHarmonShift     = m_parameterBridge.makeReader("harmonShift");
    m_pHarmonMix       = m_parameterBridge.makeReader("harmonMix");
    m_pHarmonVoices    = m_parameterBridge.makeReader("harmonVoices");
    m_pHarmonDetune    = m_parameterBridge.makeReader("harmonDetune");
    m_pHarmonBypass    = m_parameterBridge.makeReader("harmonBypass");

    m_pCrystalGrain    = m_parameterBridge.makeReader("crystalGrainMs");
    m_pCrystalDelay    = m_parameterBridge.makeReader("crystalDelayMs");
    m_pCrystalFeedback = m_parameterBridge.makeReader("crystalFeedback");
    m_pCrystalMix      = m_parameterBridge.makeReader("crystalMix");
    m_pCrystalMode     = m_parameterBridge.makeReader("crystalMode");
    m_pCrystalFreeze   = m_parameterBridge.makeReader("crystalFreeze");
    m_pCrystalPitch    = m_parameterBridge.makeReader("crystalPitch");
    m_pCrystalLoopMs   = m_parameterBridge.makeReader("crystalLoopMs");
    m_pCrystalBypass   = m_parameterBridge.makeReader("crystalBypass");

    m_pReverbSize      = m_parameterBridge.makeReader("reverbSize");
    m_pReverbDecay     = m_parameterBridge.makeReader("reverbDecay");
    m_pReverbDamp      = m_parameterBridge.makeReader("reverbDamp");
    m_pReverbWidth     = m_parameterBridge.makeReader("reverbWidth");
    m_pReverbMix       = m_parameterBridge.makeReader("reverbMix");
    m_pReverbPreset    = m_parameterBridge.makeReader("reverbPreset");
    m_pReverbBypass    = m_parameterBridge.makeReader("reverbBypass");

    // Initialize MIDI CC Manager & load default / standard mappings
    m_midiCCManager.setAPVTS(&m_apvts);
    if (!m_midiCCManager.loadGlobalDefault())
        m_midiCCManager.applyStandardMidiCC();

    // Load Factory Preset 0 (Classic Khaen)
    m_presetManager.loadPreset(0, m_apvts);

    size_t target = 0;
    for (auto* id : { "reverbSize", "reverbDecay", "reverbDamp", "reverbWidth", "reverbMix" })
        m_reverbPresetTargets[target++] = m_apvts.getParameter(id);
    m_apvts.addParameterListener("reverbPreset", this);
    m_apvts.addParameterListener("delaySync", this);
}

KhaenAudioProcessor::~KhaenAudioProcessor()
{
    m_apvts.removeParameterListener("reverbPreset", this);
    m_apvts.removeParameterListener("delaySync", this);
}

//==============================================================================
void KhaenAudioProcessor::parameterChanged (const juce::String& parameterID, float newValue)
{
    if (parameterID == "delaySync")
    {
        if (newValue > 0.5f)
            m_tappedBpm.store(0.f, std::memory_order_relaxed);
        return;
    }

    // A project being reopened brings its own reverb values, possibly edited after choosing the preset
    if (m_restoringState.load())
        return;

    ReverbEngine::Parameters rp;
    ReverbEngine::applyLaosPreset(static_cast<int>(newValue), rp);
    const std::array<float, 5> values { rp.size, rp.decay, rp.damp, rp.width, rp.mix };

    // Host automation arrives on the audio thread, where the host must not be notified
    const bool onMessageThread = juce::MessageManager::existsAndIsCurrentThread();
    for (size_t i = 0; i < values.size(); ++i)
    {
        auto& param = *m_reverbPresetTargets[i];
        const float value = param.convertTo0to1(values[i]);
        if (onMessageThread)
            m_parameterBridge.setFromMessageThread(param, value);
        else
            m_parameterBridge.setFromAudioThread(param, value);
    }
}

//==============================================================================
void KhaenAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    m_sampleRate = sampleRate > 0.0 ? sampleRate : 44100.0;

    m_synth.prepare(m_sampleRate, samplesPerBlock);
    
    m_tapeDelay.prepare(m_sampleRate, samplesPerBlock);
    m_harmonizer.prepare(m_sampleRate, samplesPerBlock);
    m_crystallizer.prepare(m_sampleRate, samplesPerBlock);
    m_reverb.prepare(m_sampleRate, samplesPerBlock);
    m_limiter.prepare(m_sampleRate);

    m_dryBuffer.setSize(2, juce::jmax(1, samplesPerBlock));
    silenceVoices();
    resetEffects();

    // No added latency: neither the synthesis nor the limiter looks ahead
    setLatencySamples(0);
}

juce::AudioProcessorEditor* KhaenAudioProcessor::createEditor()
{
    return new KhaenEditor(*this);
}

void KhaenAudioProcessor::releaseResources()
{
    silenceVoices();
    resetEffects();
    m_limiter.reset();
}

void KhaenAudioProcessor::silenceVoices()
{
    m_synth.reset();
    for (auto& peak : m_outputPeaks)
        peak.store(0.f, std::memory_order_relaxed);
    for (auto& sample : m_recentOutput)
        sample.store(0.f, std::memory_order_relaxed);
}

void KhaenAudioProcessor::resetEffects()
{
    m_tapeDelay.reset();
    m_harmonizer.reset();
    m_crystallizer.reset();
    m_reverb.reset();
    m_tailGain     = 1.f;
    m_tailFadeStep = 0.f;
}

//==============================================================================
bool KhaenAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono())
        return false;
    return true;
}

//==============================================================================
FreeReedModel::Parameters KhaenAudioProcessor::buildPhysicsParams() const
{
    using M = FreeReedModel::Material;

    float air        = m_pMacroAir->load();
    float embouchure = m_pMacroEmbouchure->load();
    float resonance  = m_pMacroResonance->load();

    // Macros modulate the underlying physics params
    FreeReedModel::Parameters p;
    p.reedStiffness  = juce::jlimit(0.f, 1.f, m_pReedStiffness->load()
                                    + (embouchure - 0.5f) * 0.3f);
    p.boreDiameterMm = juce::jlimit(8.f, 30.f, m_pBoreDiameter->load()
                                    + (resonance - 0.5f) * 6.f);
    p.blowPressure   = juce::jlimit(0.f, 1.f, m_pBlowPressure->load()
                                    + (air - 0.5f) * 0.4f);
    p.lipDamping     = m_pLipDamping->load();
    // The resonance macro divides or multiplies the loss at the pipe walls by up to 5.6
    p.boreReflection = 1.f - (1.f - m_pBoreReflection->load()) * std::pow(10.f, 1.5f * (0.5f - resonance));

    int matIdx = static_cast<int>(m_pMaterial->load());
    p.material = static_cast<M>(juce::jlimit(0, 6, matIdx));

    p.breathSpeedHz  = m_pBreathSpeed ? m_pBreathSpeed->load() : 1.20f;
    p.suctionBite    = m_pSuctionBite ? m_pSuctionBite->load() : 0.65f;

    int artIdx = m_pArticulation ? static_cast<int>(m_pArticulation->load()) : 0;
    p.articulation   = static_cast<FreeReedModel::Articulation>(juce::jlimit(0, 3, artIdx));
    p.tongueContactMs= m_pTongueContact ? m_pTongueContact->load() : 35.0f;
    p.vocalTract     = m_pVocalTract ? m_pVocalTract->load() : 0.50f;
    p.velocitySens   = m_pVelocitySens ? m_pVelocitySens->load() : 0.80f;

    return p;
}

//==============================================================================
void KhaenAudioProcessor::syncParameters()
{
    // ── Synth physics ─────────────────────────────────────────────────────────
    m_synth.setModelParameters(buildPhysicsParams());
    m_synth.setPitchBendRange(juce::roundToInt(m_pPitchBendRange->load()));
    m_synth.setDroneMode(static_cast<KhaenSynthesiser::DroneMode>(juce::jlimit(0, 2, juce::roundToInt(m_pDroneMode->load()))));

    // ── Tape Delay ────────────────────────────────────────────────────────────
    TapeDelay::Parameters dp;
    bool syncToDaw = (m_pDelaySync && m_pDelaySync->load() > 0.5f);
    if (syncToDaw)
    {
        int divIdx = m_pDelayDivision ? static_cast<int>(m_pDelayDivision->load()) : 7;
        divIdx = juce::jlimit(0, 13, divIdx);
        static constexpr float beatMultipliers[] = {
            4.0f, 3.0f, 2.0f, 1.333333f, 1.5f, 1.0f, 0.666667f,
            0.75f, 0.5f, 0.333333f, 0.375f, 0.25f, 0.166667f, 0.125f
        };
        float beats = beatMultipliers[divIdx];
        float bpm = std::max(20.0f, m_currentBpm.load(std::memory_order_relaxed));
        float msPerBeat = (60.0f / bpm) * 1000.0f;
        dp.delayTimeMs = juce::jlimit(10.0f, 2000.0f, msPerBeat * beats);
    }
    else
    {
        dp.delayTimeMs = m_pDelayTime->load();
    }
    dp.feedback    = m_pDelayFeedback->load();
    dp.mix         = m_pDelayMix->load();
    dp.pingPong    = m_pDelayPingPong->load() > 0.5f;
    dp.wow         = m_pDelayWow->load();
    dp.flutter     = m_pDelayFlutter->load();
    dp.hfDamping   = m_pDelayHfDamp->load();
    dp.bypass      = (m_pDelayBypass && m_pDelayBypass->load() > 0.5f);
    m_tapeDelay.setParameters(dp);

    // ── Harmonizer ────────────────────────────────────────────────────────────
    Harmonizer::Parameters hp;
    hp.shiftSemitones = m_pHarmonShift->load();
    hp.mix            = m_pHarmonMix->load();
    hp.stereoSpread   = m_pHarmonVoices ? m_pHarmonVoices->load() : 0.3f;
    hp.detuneCents    = m_pHarmonDetune ? m_pHarmonDetune->load() : 0.f;
    hp.bypass         = (m_pHarmonBypass && m_pHarmonBypass->load() > 0.5f);
    m_harmonizer.setParameters(hp);

    // ── Granular Crystallizer ──────────────────────────────────────────────────
    GranularCrystallizer::Parameters cp;
    cp.grainSizeMs   = m_pCrystalGrain->load();
    cp.delayMs       = m_pCrystalDelay->load();
    cp.feedback      = m_pCrystalFeedback->load();
    cp.mix           = m_pCrystalMix->load();
    cp.mode          = static_cast<GranularCrystallizer::Mode>(
                           static_cast<int>(m_pCrystalMode->load()));
    cp.freezeGate    = m_pCrystalFreeze->load() > 0.5f;
    cp.pitchInterval = m_pCrystalPitch->load();
    cp.loopSizeMs    = m_pCrystalLoopMs->load();
    cp.bypass        = (m_pCrystalBypass && m_pCrystalBypass->load() > 0.5f);
    m_crystallizer.setParameters(cp);

    // ── Reverb Engine ─────────────────────────────────────────────────────────
    ReverbEngine::Parameters rp;
    rp.size    = m_pReverbSize ? m_pReverbSize->load() : 0.70f;
    rp.decay   = m_pReverbDecay ? m_pReverbDecay->load() : 0.70f;
    rp.damp    = m_pReverbDamp ? m_pReverbDamp->load() : 0.40f;
    rp.width   = m_pReverbWidth ? m_pReverbWidth->load() : 0.85f;
    rp.mix     = m_pReverbMix ? m_pReverbMix->load() : 0.25f;
    rp.preset  = m_pReverbPreset ? static_cast<int>(m_pReverbPreset->load()) : 0;
    rp.bypass  = (m_pReverbBypass && m_pReverbBypass->load() > 0.5f);
    m_reverb.setParameters(rp);
}

//==============================================================================
void KhaenAudioProcessor::tapTempo()
{
    double now = juce::Time::getMillisecondCounterHiRes();
    m_tapFlash.store(1.0f, std::memory_order_relaxed);

    const juce::ScopedLock sl(m_tapLock);
    if (!m_tapTimes.empty() && (now - m_tapTimes.back()) > 2000.0)
    {
        m_tapTimes.clear();
    }

    m_tapTimes.push_back(now);
    if (m_tapTimes.size() > 5)
        m_tapTimes.erase(m_tapTimes.begin());

    if (m_tapTimes.size() >= 2)
    {
        double totalDelta = 0.0;
        for (size_t i = 1; i < m_tapTimes.size(); ++i)
            totalDelta += (m_tapTimes[i] - m_tapTimes[i - 1]);

        double avgIntervalMs = totalDelta / static_cast<double>(m_tapTimes.size() - 1);
        avgIntervalMs = juce::jlimit(20.0, 2000.0, avgIntervalMs);

        // Sync would replace the tapped time with the host's
        if (auto* param = m_apvts.getParameter("delaySync"))
            param->setValueNotifyingHost(0.0f);
        if (auto* param = m_apvts.getParameter("delayTime"))
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(avgIntervalMs)));

        const float tappedBpm = static_cast<float>(60000.0 / avgIntervalMs);
        m_tappedBpm.store(tappedBpm, std::memory_order_relaxed);
        m_currentBpm.store(tappedBpm, std::memory_order_relaxed);
    }
}

//==============================================================================
void KhaenAudioProcessor::trackMidi (const juce::MidiBuffer& midi)
{
    for (const auto metadata : midi)
    {
        m_midiActivity.store(1, std::memory_order_relaxed);

        // SysEx is not used, and copying it into a MidiMessage would allocate
        if (metadata.numBytes < 1 || metadata.numBytes > 3)
            continue;

        const auto msg = metadata.getMessage();

        if (msg.isNoteOn())
        {
            const int note = msg.getNoteNumber();

            // Breath keyswitches (C1-B1) act on the sounding voices inside the synthesiser
            if (KhaenSynthesiser::isKeyswitch(note))
            {
                m_lastKeyswitchNote.store(note, std::memory_order_relaxed);
                m_lastKeyswitchVel.store(msg.getFloatVelocity(), std::memory_order_relaxed);
                m_keyswitchPulseFlash.store(1.0f, std::memory_order_relaxed);
            }
        }
        else if (msg.isAllSoundOff())
        {
            startTailFade(20.f);
        }
        else if (msg.isController() && ! msg.isAllNotesOff()) // CC 123: the effects keep running, so their tails decay naturally
        {
            m_midiCCManager.handleMidiCC(msg.getChannel(), msg.getControllerNumber(), static_cast<float>(msg.getControllerValue()));
        }
    }
}

//==============================================================================
void KhaenAudioProcessor::startTailFade (float milliseconds) noexcept
{
    const float step = 1.f / juce::jmax(1.f, 0.001f * milliseconds * static_cast<float>(m_sampleRate));
    m_tailFadeStep = juce::jmax(m_tailFadeStep, step);
}

void KhaenAudioProcessor::processEffects (juce::AudioBuffer<float>& buffer)
{
    auto runChain = [this](juce::AudioBuffer<float>& b)
    {
        m_tapeDelay.process(b);
        m_harmonizer.process(b);
        m_crystallizer.process(b);
        m_reverb.process(b);
    };

    const int numChannels = juce::jmin(buffer.getNumChannels(), m_dryBuffer.getNumChannels());
    const int numSamples  = buffer.getNumSamples();
    int pos = 0;

    // Fading: only the wet signal goes down, so notes that start meanwhile keep their level
    while (m_tailFadeStep > 0.f && pos < numSamples)
    {
        const int n = juce::jmin(numSamples - pos, m_dryBuffer.getNumSamples());
        juce::AudioBuffer<float> part(buffer.getArrayOfWritePointers(), numChannels, pos, n);
        for (int ch = 0; ch < numChannels; ++ch)
            m_dryBuffer.copyFrom(ch, 0, part, ch, 0, n);

        runChain(part);

        for (int i = 0; i < n; ++i)
        {
            m_tailGain = juce::jmax(0.f, m_tailGain - m_tailFadeStep);
            for (int ch = 0; ch < numChannels; ++ch)
            {
                const float dry = m_dryBuffer.getSample(ch, i);
                part.setSample(ch, i, dry + m_tailGain * (part.getSample(ch, i) - dry));
            }
        }

        pos += n;
        if (m_tailGain <= 0.f)
            resetEffects();
    }

    if (pos < numSamples)
    {
        juce::AudioBuffer<float> rest(buffer.getArrayOfWritePointers(), buffer.getNumChannels(), pos, numSamples - pos);
        runChain(rest);
    }
}

//==============================================================================
void KhaenAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;

    // ── Track Host DAW BPM ────────────────────────────────────────────────────
    double hostBpm = 120.0;
    if (auto* playHead = getPlayHead())
    {
        if (auto pos = playHead->getPosition())
        {
            if (pos->getBpm().hasValue())
                hostBpm = *pos->getBpm();
        }
    }
    const float tappedBpm = m_tappedBpm.load(std::memory_order_relaxed);
    m_currentBpm.store(tappedBpm > 0.f ? tappedBpm : static_cast<float>(hostBpm), std::memory_order_relaxed);

    trackMidi(midiMessages);

    // Decay visualizer keyswitch pulse flash & tap flash
    float currentFlash = m_keyswitchPulseFlash.load(std::memory_order_relaxed);
    if (currentFlash > 0.001f)
    {
        double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
        float decay = static_cast<float>(buffer.getNumSamples()) / static_cast<float>(sr * 0.15); // 150ms decay
        m_keyswitchPulseFlash.store(std::max(0.0f, currentFlash - decay), std::memory_order_relaxed);
    }

    float tapFlash = m_tapFlash.load(std::memory_order_relaxed);
    if (tapFlash > 0.001f)
    {
        double sr = getSampleRate() > 0.0 ? getSampleRate() : 44100.0;
        float decay = static_cast<float>(buffer.getNumSamples()) / static_cast<float>(sr * 0.25); // 250ms decay
        m_tapFlash.store(std::max(0.0f, tapFlash - decay), std::memory_order_relaxed);
    }

    // Sync all parameters (cheap atomic reads)
    syncParameters();

    // 1. Synthesiser. Empty blocks go through it too: they may carry note-offs.
    m_synth.renderNextBlock(buffer, midiMessages);

    if (buffer.getNumChannels() == 0 || buffer.getNumSamples() == 0)
        return;

    // 2. FX Chain: Delay → Harmonizer → Crystallizer → Reverb
    processEffects(buffer);

    // 3. Master volume, then the safety limiter
    float masterDb = m_pMasterVolume ? m_pMasterVolume->load() : 0.0f;
    float masterGain = juce::Decibels::decibelsToGain(masterDb);
    buffer.applyGain(masterGain);
    m_limiter.process(buffer);

    // 4. Levels and waveform for the display
    const int numSamples = buffer.getNumSamples();
    const float fall = juce::Decibels::decibelsToGain(-24.f * static_cast<float>(numSamples / m_sampleRate));
    for (int ch = 0; ch < 2; ++ch)
    {
        auto& peak = m_outputPeaks[static_cast<size_t>(ch)];
        const float level = buffer.getMagnitude(juce::jmin(ch, buffer.getNumChannels() - 1), 0, numSamples);
        peak.store(juce::jmax(level, peak.load(std::memory_order_relaxed) * fall), std::memory_order_relaxed);
    }

    const float* left = buffer.getReadPointer(0);
    auto end = m_recentEnd.load(std::memory_order_relaxed);
    for (int i = 0; i < numSamples; ++i)
        m_recentOutput[end++ % kRecentSize].store(left[i], std::memory_order_relaxed);
    m_recentEnd.store(end, std::memory_order_release);

    m_isMpeActive.store(m_synth.isMpeActive(), std::memory_order_relaxed);
}

//==============================================================================
void KhaenAudioProcessor::copyRecentOutput (float* destination, int numSamples) const noexcept
{
    jassert(numSamples <= kMaxRecentOutput);
    auto pos = m_recentEnd.load(std::memory_order_acquire) - static_cast<juce::uint32>(numSamples);
    for (int i = 0; i < numSamples; ++i)
        destination[i] = m_recentOutput[pos++ % kRecentSize].load(std::memory_order_relaxed);
}

bool KhaenAudioProcessor::consumeMidiActivity() noexcept
{
    return m_midiActivity.exchange(0) != 0;
}

bool KhaenAudioProcessor::hasMidiActivity() const noexcept
{
    return m_midiActivity.load() != 0;
}

//==============================================================================
void KhaenAudioProcessor::loadPreset (int index)
{
    m_presetManager.loadPreset(index, m_apvts);
    m_tappedBpm.store(0.f, std::memory_order_relaxed); // the preset brings its own delay time

    // Keep the host's program selector in step with presets chosen from the editor
    updateHostDisplay(ChangeDetails{}.withProgramChanged(true));
}

void KhaenAudioProcessor::setCurrentProgram (int index)
{
    if (juce::isPositiveAndBelow(index, getNumPrograms()))
        loadPreset(index);
}

const juce::String KhaenAudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow(index, getNumPrograms()) ? m_presetManager.getPreset(index).name
                                                             : juce::String();
}

//==============================================================================
void KhaenAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    // Some hosts save from another thread; the timer has then applied all but the last few milliseconds
    if (juce::MessageManager::existsAndIsCurrentThread())
        m_midiCCManager.applyPendingChanges();

    auto state = m_apvts.copyState();
    const int preset = m_presetManager.getCurrentPresetIndex();
    state.setProperty("currentPreset", preset, nullptr);
    state.setProperty("currentPresetName", m_presetManager.getPreset(preset).name, nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml != nullptr)
    {
        m_midiCCManager.saveToXml(*xml);
        copyXmlToBinary(*xml, destData);
    }
}

void KhaenAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState && xmlState->hasTagName(m_apvts.state.getType()))
    {
        m_midiCCManager.loadFromXml(*xmlState);
        auto newState = juce::ValueTree::fromXml(*xmlState);

        m_restoringState = true;
        m_parameterBridge.discardPending();
        m_apvts.replaceState(newState);
        m_restoringState = false;
        m_tappedBpm.store(0.f, std::memory_order_relaxed);

        m_presetManager.restoreActivePreset(newState.getProperty("currentPresetName").toString(),
                                            newState.getProperty("currentPreset", -1));
    }
}


//==============================================================================
// Plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KhaenAudioProcessor();
}
