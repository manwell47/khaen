#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstring>

//==============================================================================
/**
 * RealtimeParameterBridge: lets the audio thread change parameters without locking.
 *
 * AudioProcessorParameter::setValueNotifyingHost() takes critical sections and calls into
 * the host, so the audio thread must not use it. Instead it leaves the new value in an
 * atomic slot: the DSP reads it immediately through a Reader, and the message thread later
 * moves it into the real parameter, which notifies the host and the editor.
 */
class RealtimeParameterBridge
{
public:
    /** Reads a parameter in its natural range, including a change that is still in its slot. */
    class Reader
    {
    public:
        Reader() = default;

        float load() const noexcept
        {
            const auto pending = m_slot->load(std::memory_order_acquire);
            return pending == 0 ? m_raw->load(std::memory_order_relaxed)
                                : m_param->convertFrom0to1(unpack(pending));
        }

        // Drop-in replacement for the std::atomic<float>* of the APVTS
        const Reader* operator->() const noexcept { return this; }
        explicit operator bool() const noexcept   { return m_raw != nullptr; }

    private:
        friend class RealtimeParameterBridge;
        const std::atomic<float>*         m_raw   = nullptr;
        const juce::RangedAudioParameter* m_param = nullptr;
        const std::atomic<std::uint64_t>* m_slot  = nullptr;
    };

    /** Call once, after the parameters have been created. */
    void attach (juce::AudioProcessorValueTreeState& apvts)
    {
        m_apvts = &apvts;
        const auto& params = apvts.processor.getParameters();
        jassert (params.size() <= kMaxParameters);
        for (int i = 0; i < juce::jmin(kMaxParameters, params.size()); ++i)
            m_params[static_cast<size_t>(i)] = dynamic_cast<juce::RangedAudioParameter*>(params[i]);
    }

    Reader makeReader (juce::StringRef paramID) const
    {
        Reader r;
        if (auto* param = m_apvts->getParameter(paramID))
        {
            r.m_raw   = m_apvts->getRawParameterValue(paramID);
            r.m_param = param;
            r.m_slot  = &m_slots[static_cast<size_t>(param->getParameterIndex())];
        }
        return r;
    }

    /** Audio thread: wait-free. The value is normalised (0..1). */
    void setFromAudioThread (const juce::RangedAudioParameter& param, float normalisedValue) noexcept
    {
        m_slots[static_cast<size_t>(param.getParameterIndex())].store(pack(normalisedValue), std::memory_order_release);
    }

    /** Any other thread: sets the parameter now and drops an older pending change. */
    void setFromMessageThread (juce::RangedAudioParameter& param, float normalisedValue)
    {
        m_slots[static_cast<size_t>(param.getParameterIndex())].store(0, std::memory_order_release);
        param.setValueNotifyingHost(normalisedValue);
    }

    /** Message thread: moves every pending change into its parameter. */
    void applyPending()
    {
        for (size_t i = 0; i < m_slots.size(); ++i)
        {
            auto pending = m_slots[i].load(std::memory_order_acquire);
            if (pending == 0 || m_params[i] == nullptr)
                continue;

            m_params[i]->setValueNotifyingHost(unpack(pending));
            // Fails if the audio thread has written a newer value meanwhile: that one stays pending
            m_slots[i].compare_exchange_strong(pending, 0, std::memory_order_acq_rel);
        }
    }

    /** Forgets pending changes, e.g. because a whole new state is about to be loaded. */
    void discardPending() noexcept
    {
        for (auto& slot : m_slots)
            slot.store(0, std::memory_order_release);
    }

private:
    static constexpr int kMaxParameters = 128;

    // Slot layout: change counter (never 0) in the high half, float bits in the low half. 0 = empty.
    std::uint64_t pack (float value) noexcept
    {
        std::uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        const auto counter = m_counter.fetch_add(2, std::memory_order_relaxed); // always odd, so never 0
        return (static_cast<std::uint64_t>(counter) << 32) | bits;
    }

    static float unpack (std::uint64_t slot) noexcept
    {
        const auto bits = static_cast<std::uint32_t>(slot);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    juce::AudioProcessorValueTreeState* m_apvts = nullptr;
    std::array<juce::RangedAudioParameter*, kMaxParameters> m_params {};
    std::array<std::atomic<std::uint64_t>, kMaxParameters>  m_slots {};
    std::atomic<std::uint32_t> m_counter { 1 };
};
