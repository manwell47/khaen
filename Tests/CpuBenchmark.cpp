// CPU benchmark of the 16-voice engine. Run it alone: `KhaenDspTest benchmark`.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "TestSuites.h"
#include <algorithm>
#include <iomanip>
#include <iostream>
#include <memory>
#include <vector>

namespace
{
    constexpr int    kBlockSize   = 256;
    constexpr int    kNumRuns     = 7;
    constexpr double kRunSeconds  = 2.0;

    struct Load { double median = 0.0, best = 0.0, worst = 0.0; }; // % of one core

    juce::MidiBuffer sixteenNotes()
    {
        juce::MidiBuffer midi;
        for (int i = 0; i < 16; ++i)
            midi.addEvent(juce::MidiMessage::noteOn(1, 45 + 2 * i, static_cast<juce::uint8>(100)), 0);
        return midi;
    }

    /** Times `renderBlock` for kNumRuns stretches of kRunSeconds of audio. */
    template <typename RenderBlock>
    Load measure(double sampleRate, RenderBlock&& renderBlock)
    {
        const int blocks = static_cast<int>(kRunSeconds * sampleRate / kBlockSize);
        for (int b = 0; b < blocks / 4; ++b) // attacks and caches
            renderBlock();

        std::vector<double> loads;
        for (int run = 0; run < kNumRuns; ++run)
        {
            const auto start = juce::Time::getHighResolutionTicks();
            for (int b = 0; b < blocks; ++b)
                renderBlock();
            const double elapsed = juce::Time::highResolutionTicksToSeconds(juce::Time::getHighResolutionTicks() - start);
            loads.push_back(100.0 * elapsed / (blocks * kBlockSize / sampleRate));
        }
        std::sort(loads.begin(), loads.end());
        return { loads[loads.size() / 2], loads.front(), loads.back() };
    }

    Load measureEngine(double sampleRate)
    {
        juce::ScopedNoDenormals noDenormals;
        KhaenSynthesiser synth;
        synth.prepare(sampleRate, kBlockSize);
        synth.setModelParameters({});

        juce::AudioBuffer<float> buffer(2, kBlockSize);
        juce::MidiBuffer none;
        synth.renderNextBlock(buffer, sixteenNotes());
        return measure(sampleRate, [&] { synth.renderNextBlock(buffer, none); });
    }

    /** crystalMode < 0 keeps the preset's effects; otherwise the crystallizer runs with its shortest grains, its worst case. */
    Load measurePlugin(double sampleRate, int preset, int crystalMode = -1)
    {
        KhaenAudioProcessor proc;
        proc.setCurrentProgram(preset);
        if (crystalMode >= 0)
        {
            auto set = [&proc](const char* id, float value)
            {
                auto* param = proc.getAPVTS().getParameter(id);
                param->setValueNotifyingHost(param->convertTo0to1(value));
            };
            set("crystalBypass", 0.0f);
            set("crystalMix", 0.5f);
            set("crystalGrainMs", 0.0f); // clamped to the shortest one
            set("crystalMode", static_cast<float>(crystalMode));
        }
        proc.prepareToPlay(sampleRate, kBlockSize);

        juce::AudioBuffer<float> buffer(2, kBlockSize);
        auto midi = sixteenNotes();
        juce::MidiBuffer none;
        proc.processBlock(buffer, midi);
        return measure(sampleRate, [&] { proc.processBlock(buffer, none); });
    }
}

bool runCpuBenchmark()
{
    std::cout << "\n--- CPU Benchmark: 16 voices, % of one core (median of " << kNumRuns << " runs of "
              << kRunSeconds << " s, block " << kBlockSize << ") ---" << std::endl;
   #if ! defined(NDEBUG)
    std::cout << "  [SKIP] only meaningful in Release builds" << std::endl;
    return true;
   #endif

    bool pass = true;
    auto line = [&pass](const char* name, double sampleRate, Load load, double limit)
    {
        const bool ok = load.median < limit;
        pass = pass && ok;
        std::cout << "  " << (ok ? "[PASS] " : "[FAIL] ") << name << " @ " << sampleRate / 1000.0 << " kHz: "
                  << std::fixed << std::setprecision(2) << load.median << " % (best " << load.best
                  << ", worst " << load.worst << ", limit " << limit << ")" << std::defaultfloat << std::endl;
    };

    for (const auto& [sampleRate, limit] : { std::pair { 48000.0, 15.0 }, std::pair { 96000.0, 35.0 } })
    {
        line("engine only            ", sampleRate, measureEngine(sampleRate), limit);
        line("plugin, Classic Khaen  ", sampleRate, measurePlugin(sampleRate, 0), limit);
        line("plugin, Breath of Laos ", sampleRate, measurePlugin(sampleRate, 1), limit);
        line("plugin, Reverse Echo   ", sampleRate, measurePlugin(sampleRate, 0, 0), limit);
        line("plugin, Pitch Feedback ", sampleRate, measurePlugin(sampleRate, 0, 1), limit);
    }
    return pass;
}
