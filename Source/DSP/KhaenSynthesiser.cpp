#include "KhaenSynthesiser.h"

namespace
{
    // Gain staging. With these values six notes at velocity 127 peak around -3 dBFS
    // before the output limiter (Test 21).
    constexpr float kVoiceGain         = 0.58f;
    constexpr float kPolyphonyExponent = 0.5f;   // 0.5 keeps the power of a chord close to that of one note
    constexpr float kPolyphonySmoothMs = 10.f;
    constexpr int   kControlInterval   = 32;     // samples between polyphony gain updates
}

//==============================================================================
KhaenSynthesiser::KhaenSynthesiser()
{
    for (auto& voice : m_voices)
        voice = std::make_unique<KhaenVoice>(m_breath);
}

void KhaenSynthesiser::prepare (double sampleRate, int blockSize)
{
    for (auto& voice : m_voices)
        voice->prepare(sampleRate, blockSize);

    m_polyGainCoeff = 1.f - std::exp(-1.f / (0.001f * kPolyphonySmoothMs * static_cast<float>(sampleRate)));
    reset();
}

void KhaenSynthesiser::reset()
{
    for (auto& voice : m_voices)
        voice->kill();

    m_channels.fill({});
    m_breath.phase.store(0.f, std::memory_order_relaxed);
    m_breath.sustainedBass.store(false, std::memory_order_relaxed);
    m_wasSilent = true;
}

void KhaenSynthesiser::setModelParameters (const FreeReedModel::Parameters& params)
{
    for (auto& voice : m_voices)
        voice->setModelParameters(params);
}

void KhaenSynthesiser::setPitchBendRange (int semitones)
{
    if (semitones == m_bendRange)
        return;

    m_bendRange = semitones;
    for (auto& voice : m_voices)
        if (voice->isHeld())
            voice->setBend(bendInSemitones(voice->getNote().channel));
}

//==============================================================================
void KhaenSynthesiser::renderNextBlock (juce::AudioBuffer<float>& buffer, const juce::MidiBuffer& midi)
{
    const int numSamples = buffer.getNumSamples();
    float* output = buffer.getNumChannels() > 0 ? buffer.getWritePointer(0) : nullptr;
    int rendered = 0;

    auto renderUpTo = [&](int end)
    {
        if (output != nullptr && end > rendered)
        {
            renderVoices(output + rendered, end - rendered);
            rendered = end;
        }
    };

    for (const auto metadata : midi)
    {
        // Longer messages (SysEx) mean nothing to this instrument, and copying them would allocate
        if (metadata.numBytes < 1 || metadata.numBytes > 3)
            continue;

        renderUpTo(juce::jlimit(rendered, numSamples, metadata.samplePosition));
        handleMidiMessage(metadata.getMessage());
    }
    renderUpTo(numSamples);

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom(ch, 0, buffer, 0, 0, numSamples);
}

void KhaenSynthesiser::renderVoices (float* output, int numSamples)
{
    juce::FloatVectorOperations::clear(output, numSamples);

    for (int pos = 0; pos < numSamples; pos += kControlInterval)
    {
        const int n = juce::jmin(kControlInterval, numSamples - pos);

        bool silent = true;
        for (auto& voice : m_voices)
            silent = silent && voice->isIdle();

        if (silent)
        {
            m_wasSilent = true;
            continue;
        }

        const float target = getPolyphonyGain();
        if (m_wasSilent)
            m_polyGain = target;
        m_wasSilent = false;

        for (auto& voice : m_voices)
            voice->render(output + pos, n);

        for (int i = 0; i < n; ++i)
        {
            m_polyGain += m_polyGainCoeff * (target - m_polyGain);
            output[pos + i] *= m_polyGain;
        }
    }
}

float KhaenSynthesiser::getPolyphonyGain() const noexcept
{
    float count = 0.f;
    for (auto& voice : m_voices)
        count += voice->getWeight();

    return kVoiceGain * std::pow(juce::jmax(1.f, count), -kPolyphonyExponent);
}

//==============================================================================
FreeReedModel::BreathDirection KhaenSynthesiser::getKeyswitchDirection (int note) noexcept
{
    // Exhale: C1, E1, F#1, G1, G#1, A#1. Inhale: C#1, D1, D#1, F1, A1, B1.
    const bool exhale = note == 31 || (note % 2 == 0 && note != 26);
    return exhale ? FreeReedModel::BreathDirection::Exhale : FreeReedModel::BreathDirection::Inhale;
}

//==============================================================================
void KhaenSynthesiser::handleMidiMessage (const juce::MidiMessage& m)
{
    const int channel = m.getChannel();
    if (channel < 1)
        return;

    if (m.isNoteOn())
    {
        const int note = m.getNoteNumber();
        if (isKeyswitch(note))
        {
            for (auto& voice : m_voices)
                voice->retriggerBreathPulse(m.getFloatVelocity(), getKeyswitchDirection(note));
        }
        else
        {
            noteOn(channel, note, juce::MPEValue::from7BitInt(m.getVelocity()).asUnsignedFloat());
        }
    }
    else if (m.isNoteOff())            noteOff(channel, m.getNoteNumber());
    else if (m.isPitchWheel())         setBend(channel, juce::MPEValue::from14BitInt(m.getPitchWheelValue()).asSignedFloat());
    else if (m.isChannelPressure())    setPressure(channel, juce::MPEValue::from7BitInt(m.getChannelPressureValue()).asUnsignedFloat());
    else if (m.isController())         handleController(channel, m.getControllerNumber(), m.getControllerValue());
}

void KhaenSynthesiser::handleController (int channel, int number, int value)
{
    // Zone layout and bend range RPNs. The data entry LSB (CC 38) is left out: these RPNs
    // carry whole numbers, and MPEZoneLayout would read "48 + LSB 0" as 6144 semitones.
    if (number == 6 || (number >= 98 && number <= 101))
    {
        const int lower = m_zones.getLowerZone().numMemberChannels;
        const int upper = m_zones.getUpperZone().numMemberChannels;
        m_zones.processNextMidiEvent(juce::MidiMessage::controllerEvent(channel, number, value));

        if (lower != m_zones.getLowerZone().numMemberChannels || upper != m_zones.getUpperZone().numMemberChannels)
        {
            // Notes that are already sounding have no place in the new layout
            allNotesOff();
            m_channels.fill({});
        }
        return;
    }

    switch (number)
    {
        case 64:  setSustain(channel, value >= 64);    break;
        case 66:  setSostenuto(channel, value >= 64);  break;
        case 70:  setPressure(channel, juce::MPEValue::from7BitInt(value).asUnsignedFloat()); break;
        case 74:  setTimbre(channel, juce::MPEValue::from7BitInt(value).asUnsignedFloat());   break;
        case 120: allSoundOff();                       break;
        case 121: resetControllers(channel);           break;
        case 123: allNotesOff();                       break;
        default:                                       break;
    }
}

//==============================================================================
void KhaenSynthesiser::noteOn (int channel, int note, float velocity)
{
    if (isMpeActive() && ! zoneFor(channel).isActive())
        return;

    bool channelInUse = false;
    for (auto& voice : m_voices)
    {
        if (! voice->isHeld() || voice->getNote().channel != channel)
            continue;

        if (voice->getNote().number == note)
            voice->release(); // same key again: the previous note ends
        else
            channelInUse = true;
    }

    KhaenVoice::Note n;
    n.channel  = channel;
    n.number   = note;
    n.velocity = velocity;
    n.order    = ++m_noteCounter;
    n.bendSemitones = bendInSemitones(channel);

    // On an MPE channel that already carries a note, pressure and slide belong to that note
    if (! isMpeActive() || ! channelInUse)
    {
        n.pressure = state(channel).pressure;
        n.timbre   = state(channel).timbre;
    }

    auto* voice = findIdleVoice();
    if (voice != nullptr)
    {
        voice->start(n);
    }
    else if (m_stealing)
    {
        voice = findVoiceToSteal();
        voice->steal(n);
    }
    else
    {
        return;
    }

    voice->keyDown       = true;
    voice->sostenutoHeld = false;
}

void KhaenSynthesiser::noteOff (int channel, int note)
{
    bool channelInUse = false;
    for (auto& voice : m_voices)
    {
        if (! voice->isHeld() || voice->getNote().channel != channel)
            continue;

        if (voice->keyDown && voice->getNote().number == note)
        {
            voice->keyDown = false;
            if (! isPedalHolding(*voice))
                voice->release();
        }
        channelInUse = channelInUse || voice->isHeld();
    }

    // An MPE member channel starts clean for its next note
    if (isMpeActive() && ! channelInUse && ! isMasterChannel(channel))
    {
        auto& c = state(channel);
        c.bend = c.pressure = 0.f;
        c.timbre = 0.5f;
    }
}

void KhaenSynthesiser::allNotesOff()
{
    // Every channel and every note, pedals included, so that nothing can be left hanging
    for (auto& voice : m_voices)
        voice->release();
}

void KhaenSynthesiser::allSoundOff()
{
    for (auto& voice : m_voices)
        voice->fadeOut();
}

void KhaenSynthesiser::resetControllers (int channel)
{
    setSustain(channel, false);
    setSostenuto(channel, false);
    setBend(channel, 0.f);
    setPressure(channel, 0.f);
}

//==============================================================================
KhaenVoice* KhaenSynthesiser::findIdleVoice() const noexcept
{
    for (auto& voice : m_voices)
        if (voice->isIdle())
            return voice.get();
    return nullptr;
}

KhaenVoice* KhaenSynthesiser::findVoiceToSteal() const noexcept
{
    // The oldest voice, but one that is already in its release goes before any held note
    KhaenVoice* best = m_voices.front().get();
    for (auto& voice : m_voices)
        if (voice->isReleased() != best->isReleased() ? voice->isReleased()
                                                      : voice->getNote().order < best->getNote().order)
            best = voice.get();
    return best;
}

//==============================================================================
juce::MPEZone KhaenSynthesiser::zoneFor (int channel) const noexcept
{
    const auto lower = m_zones.getLowerZone(), upper = m_zones.getUpperZone();
    if (lower.isActive() && lower.isUsing(channel)) return lower;
    if (upper.isActive() && upper.isUsing(channel)) return upper;
    return {}; // inactive
}

bool KhaenSynthesiser::isMasterChannel (int channel) const noexcept
{
    const auto zone = zoneFor(channel);
    return zone.isActive() && zone.getMasterChannel() == channel;
}

bool KhaenSynthesiser::affects (int channel, int noteChannel) const noexcept
{
    return channel == noteChannel || (isMasterChannel(channel) && zoneFor(channel).isUsing(noteChannel));
}

float KhaenSynthesiser::bendInSemitones (int channel) const noexcept
{
    const auto zone = zoneFor(channel);
    if (! zone.isActive())
        return state(channel).bend * static_cast<float>(m_bendRange);

    const int master = zone.getMasterChannel();
    const float zoneBend = state(master).bend * static_cast<float>(zone.masterPitchbendRange);
    return channel == master ? zoneBend
                             : zoneBend + state(channel).bend * static_cast<float>(zone.perNotePitchbendRange);
}

void KhaenSynthesiser::setBend (int channel, float bend)
{
    state(channel).bend = bend;
    for (auto& voice : m_voices)
        if (voice->isHeld() && affects(channel, voice->getNote().channel))
            voice->setBend(bendInSemitones(voice->getNote().channel));
}

void KhaenSynthesiser::setPressure (int channel, float pressure)
{
    state(channel).pressure = pressure;
    for (auto& voice : m_voices)
        if (voice->isHeld() && affects(channel, voice->getNote().channel))
            voice->setPressure(pressure);
}

void KhaenSynthesiser::setTimbre (int channel, float timbre)
{
    state(channel).timbre = timbre;
    for (auto& voice : m_voices)
        if (voice->isHeld() && affects(channel, voice->getNote().channel))
            voice->setTimbre(timbre);
}

//==============================================================================
bool KhaenSynthesiser::isPedalHolding (const KhaenVoice& voice) const noexcept
{
    const int channel = voice.getNote().channel;
    const auto zone = zoneFor(channel);
    return voice.sostenutoHeld || state(channel).sustain
        || (zone.isActive() && state(zone.getMasterChannel()).sustain);
}

void KhaenSynthesiser::setSustain (int channel, bool down)
{
    state(channel).sustain = down;
    if (! down)
        releaseUnheldVoices();
}

void KhaenSynthesiser::setSostenuto (int channel, bool down)
{
    if (state(channel).sostenuto == down)
        return;

    state(channel).sostenuto = down;
    for (auto& voice : m_voices)
        if (voice->isHeld() && affects(channel, voice->getNote().channel))
            voice->sostenutoHeld = down && voice->keyDown;

    if (! down)
        releaseUnheldVoices();
}

void KhaenSynthesiser::releaseUnheldVoices()
{
    for (auto& voice : m_voices)
        if (voice->isHeld() && ! voice->keyDown && ! isPedalHolding(*voice))
            voice->release();
}
