#include "KhaenSynthesiser.h"

namespace
{
    // Gain staging. With these values six notes at velocity 127 peak around -3 dBFS
    // before the output limiter (Test 21).
    constexpr float kVoiceGain         = 0.58f;
    constexpr float kPolyphonyExponent = 0.5f;   // 0.5 keeps the power of a chord close to that of one note
    constexpr float kPolyphonySmoothMs = 10.f;
    constexpr int   kControlInterval   = FreeReedModel::kControlInterval; // samples between gain, breath and drone updates
    constexpr float kSwellDepth        = 0.20f;  // the breathing swell takes the pressure down by up to 20 % (2 dB)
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

    m_sampleRate = sampleRate;
    m_droneHold  = juce::roundToInt(0.001 * kDroneHoldMs * sampleRate);
    m_waxHangLength = juce::roundToInt(0.001 * kWaxHangMs * sampleRate);
    m_polyGainCoeff = 1.f - std::exp(-1.f / (0.001f * kPolyphonySmoothMs * static_cast<float>(sampleRate)));
    reset();
}

void KhaenSynthesiser::reset()
{
    for (auto& voice : m_voices)
        voice->kill();

    m_channels.fill({});
    m_keys.fill({});
    m_breath.phase.store(0.f, std::memory_order_relaxed);
    m_breath.sustainedBass.store(false, std::memory_order_relaxed);
    m_breath.swell.store(1.f, std::memory_order_relaxed);
    m_breathCycle = 0.f;
    m_numWaxed    = 0;
    m_waxHang     = 0;
    m_waxAttack   = m_waxMuted = false;
    m_wasSilent   = true;
    m_clearWaxRequested.store(false, std::memory_order_relaxed);
    publishNotes();
}

void KhaenSynthesiser::setModelParameters (const FreeReedModel::Parameters& params)
{
    for (auto& voice : m_voices)
        voice->setModelParameters(params);
    m_breathSpeedHz = params.breathSpeedHz;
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

    if (m_clearWaxRequested.exchange(false, std::memory_order_acq_rel))
        clearWax();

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
    publishNotes();

    for (int ch = 1; ch < buffer.getNumChannels(); ++ch)
        buffer.copyFrom(ch, 0, buffer, 0, 0, numSamples);
}

void KhaenSynthesiser::renderVoices (float* output, int numSamples)
{
    juce::FloatVectorOperations::clear(output, numSamples);

    for (int pos = 0; pos < numSamples; pos += kControlInterval)
    {
        const int n = juce::jmin(kControlInterval, numSamples - pos);

        updateDrone(n); // first, because it may start the waxed reeds

        bool silent = true;
        for (auto& voice : m_voices)
            silent = silent && voice->isIdle();

        if (silent)
        {
            m_wasSilent   = true;
            m_breathCycle = 0.f; // the next phrase starts at the top of a breath
            continue;
        }

        const float target = getPolyphonyGain();
        if (m_wasSilent)
            m_polyGain = target;
        m_wasSilent = false;
        updateBreath(n);

        for (auto& voice : m_voices)
            voice->render(output + pos, n);

        for (int i = 0; i < n; ++i)
        {
            m_polyGain += m_polyGainCoeff * (target - m_polyGain);
            output[pos + i] *= m_polyGain;
        }
    }
}

void KhaenSynthesiser::updateBreath (int numSamples) noexcept
{
    const float dip = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * m_breathCycle);
    m_breath.swell.store(1.f - kSwellDepth * dip, std::memory_order_relaxed);

    m_breathCycle += m_breathSpeedHz * static_cast<float>(numSamples) / static_cast<float>(m_sampleRate);
    m_breathCycle -= std::floor(m_breathCycle);
}

//==============================================================================
void KhaenSynthesiser::setDroneMode (DroneMode mode)
{
    if (mode == m_droneMode)
        return;

    m_droneMode = mode;
    clearWax();
    for (auto& key : m_keys)
        key.mayBeWaxed = true; // entering Wax catches the keys that are already down
}

bool KhaenSynthesiser::isDroneIntervalHeld() const noexcept
{
    auto counts = [this](const KhaenVoice& v) { return v.isHeld() && v.keyDown && v.heldSamples >= m_droneHold; };

    for (size_t i = 0; i < m_voices.size(); ++i)
        if (counts(*m_voices[i]))
            for (size_t j = i + 1; j < m_voices.size(); ++j)
                if (counts(*m_voices[j]))
                {
                    const int distance = std::abs(m_voices[i]->getNote().number - m_voices[j]->getNote().number);
                    if (distance == 5 || distance == 7 || distance == 12)
                        return true;
                }
    return false;
}

void KhaenSynthesiser::updateDrone (int numSamples) noexcept
{
    for (auto& voice : m_voices)
        if (voice->isHeld() && voice->keyDown)
            voice->heldSamples = juce::jmin(m_droneHold, voice->heldSamples + numSamples);
    for (auto& key : m_keys)
        if (key.isDown())
            key.heldSamples = juce::jmin(m_droneHold, key.heldSamples + numSamples);

    if (m_droneMode == DroneMode::Wax)
        updateWax(numSamples);
    else
        setDroneActive(m_droneMode == DroneMode::Auto && isDroneIntervalHeld());
}

//==============================================================================
void KhaenSynthesiser::updateWax (int numSamples) noexcept
{
    waxHeldNotes();

    const bool air = isAirFlowing();
    m_waxMuted = m_waxMuted && air;

    if (air && ! m_waxMuted)
    {
        m_waxAttack = m_waxAttack || m_waxHang == 0;
        m_waxHang   = m_waxHangLength;
    }
    else
    {
        m_waxHang = juce::jmax(0, m_waxHang - numSamples);
    }

    const bool sounding = m_waxHang > 0 && m_numWaxed > 0;
    setDroneActive(sounding); // before starting the reeds, so that they start on suction

    if (sounding)
        soundWaxedReeds(m_waxAttack);
    else
        releaseWaxedReeds();
    m_waxAttack = false;
}

void KhaenSynthesiser::waxHeldNotes() noexcept
{
    while (m_numWaxed < kMaxWaxedNotes)
    {
        const Key* oldest = nullptr;
        for (const auto& key : m_keys)
            if (key.isDown() && key.mayBeWaxed && key.heldSamples >= m_droneHold && ! isWaxed(key.note.number)
                && (oldest == nullptr || key.note.order < oldest->note.order))
                oldest = &key;

        if (oldest == nullptr)
            return;
        m_wax[static_cast<size_t>(m_numWaxed++)] = oldest->note;
    }
}

void KhaenSynthesiser::soundWaxedReeds (bool startMissing) noexcept
{
    for (int i = 0; i < m_numWaxed; ++i)
    {
        auto& note = m_wax[static_cast<size_t>(i)];
        bool found = false;
        for (auto& voice : m_voices)
            if (voice->isHeld() && voice->getNote().number == note.number)
                found = voice->waxed = true;

        // Only on a new attack: a staccato note chokes itself, and would otherwise repeat for ever
        if (found || ! startMissing)
            continue;

        note.order         = ++m_noteCounter;
        note.bendSemitones = bendInSemitones(note.channel);
        if (auto* voice = startVoice(note))
            voice->waxed = true;
    }
}

void KhaenSynthesiser::releaseWaxedReeds() noexcept
{
    bool any = false;
    for (auto& voice : m_voices)
    {
        any = any || voice->waxed;
        voice->waxed = false;
    }
    if (any)
        releaseUnheldVoices();
}

void KhaenSynthesiser::clearWax() noexcept
{
    m_numWaxed = 0;
    m_waxHang  = 0;
    for (auto& key : m_keys)
        key.mayBeWaxed = false; // or the keys still down would be waxed again at once
    releaseWaxedReeds();
}

void KhaenSynthesiser::silenceWax() noexcept
{
    for (auto& voice : m_voices)
        voice->waxed = false;
    m_keys.fill({}); // after a panic message the host may never send the note offs
    m_waxHang   = 0;
    m_waxAttack = false;
    m_waxMuted  = true; // a pedal or controller that is still up must not start the drone again
}

bool KhaenSynthesiser::isAirFlowing() const noexcept
{
    for (const auto& key : m_keys)
        if (key.isDown())
            return true;
    for (const auto& c : m_channels)
        if (c.sustain || c.breath)
            return true;
    return false;
}

bool KhaenSynthesiser::isWaxed (int note) const noexcept
{
    for (int i = 0; i < m_numWaxed; ++i)
        if (m_wax[static_cast<size_t>(i)].number == note)
            return true;
    return false;
}

void KhaenSynthesiser::publishNotes() noexcept
{
    auto add = [](NoteSet::Bits& bits, int note) { bits[static_cast<size_t>(note / 64)] |= juce::uint64 { 1 } << (note % 64); };

    NoteSet::Bits waxed {}, sounding {};
    for (int i = 0; i < m_numWaxed; ++i)
        add(waxed, m_wax[static_cast<size_t>(i)].number);
    for (auto& voice : m_voices)
        if (voice->isHeld())
            add(sounding, voice->getNote().number);

    m_waxedNotes.store(waxed);
    m_soundingNotes.store(sounding);
}

//==============================================================================
void KhaenSynthesiser::setDroneActive (bool active) noexcept
{
    if (m_breath.sustainedBass.load(std::memory_order_relaxed) == active)
        return;

    m_breath.sustainedBass.store(active, std::memory_order_relaxed);
    m_breath.phase.store(active ? juce::MathConstants<float>::pi : 0.f, std::memory_order_relaxed);
}

//==============================================================================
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
        case 2:   state(channel).breath = value >= kAirThreshold; break;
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
        if (! voice->isHeld())
            continue;

        const bool sameChannel = voice->getNote().channel == channel;
        if (voice->getNote().number == note && (sameChannel || voice->waxed))
        {
            voice->waxed = false;
            voice->release(); // same key or same waxed reed again: the previous note ends
        }
        else
            channelInUse = channelInUse || sameChannel;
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

    pressKey(n);
    auto* voice = startVoice(n);
    if (voice == nullptr)
        return;

    voice->keyDown = true;

    if (m_droneMode == DroneMode::Wax)
    {
        voice->waxed = isWaxed(note); // striking a drone note does not end the drone
        m_waxHang    = m_waxHangLength; // counts even if the key goes up before the next update
        m_waxAttack  = true;
        m_waxMuted   = false;
    }
}

KhaenVoice* KhaenSynthesiser::startVoice (const KhaenVoice::Note& note)
{
    auto* voice = findIdleVoice();
    if (voice != nullptr)
    {
        voice->start(note);
    }
    else if (m_stealing)
    {
        voice = findVoiceToSteal();
        voice->steal(note);
    }
    else
    {
        return nullptr;
    }

    voice->keyDown = voice->sostenutoHeld = voice->waxed = false;
    voice->heldSamples = 0;
    return voice;
}

void KhaenSynthesiser::pressKey (const KhaenVoice::Note& note) noexcept
{
    auto& key = m_keys[static_cast<size_t>(note.number)];
    const auto channel = static_cast<juce::uint16>(1 << (note.channel - 1));
    if ((key.channels & ~channel) == 0) // if another channel holds it too (MPE), its time keeps counting
        key = { note, 0, 0, true };
    key.channels |= channel;
}

void KhaenSynthesiser::releaseKey (int channel, int note) noexcept
{
    auto& key = m_keys[static_cast<size_t>(note)];
    key.channels &= static_cast<juce::uint16>(~(1 << (channel - 1)));
}

void KhaenSynthesiser::noteOff (int channel, int note)
{
    releaseKey(channel, note);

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
    // Every channel and every note, pedals and drone included, so that nothing can be left hanging
    silenceWax();
    for (auto& voice : m_voices)
        voice->release();
}

void KhaenSynthesiser::allSoundOff()
{
    silenceWax();
    for (auto& voice : m_voices)
        voice->fadeOut();
}

void KhaenSynthesiser::resetControllers (int channel)
{
    setSustain(channel, false);
    setSostenuto(channel, false);
    setBend(channel, 0.f);
    setPressure(channel, 0.f);
    state(channel).breath = false;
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
    // First a voice that is already in its release, last a drone; within each group, the oldest
    auto rank = [](const KhaenVoice& v) { return v.isReleased() ? 0 : v.waxed ? 2 : 1; };

    KhaenVoice* best = m_voices.front().get();
    for (auto& voice : m_voices)
        if (rank(*voice) != rank(*best) ? rank(*voice) < rank(*best)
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
    return voice.waxed || voice.sostenutoHeld || state(channel).sustain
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
