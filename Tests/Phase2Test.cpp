// Phase 2 tests (docs/PLAN_V1.1.md): sound engine, controls and effects.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "TestHelpers.h"
#include "TestSuites.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <thread>

namespace
{
    //==========================================================================
    // Measurements

    /** Power spectrum of a Hann-windowed stretch of one channel. */
    struct Spectrum
    {
        static constexpr int kOrder = 16, kSize = 1 << kOrder;
        std::vector<float> power;

        explicit Spectrum(const float* data, int numSamples = kSize)
        {
            std::vector<float> fft(2 * kSize, 0.0f);
            const int n = juce::jmin(numSamples, kSize);
            for (int i = 0; i < n; ++i)
                fft[static_cast<size_t>(i)] = data[i] * (0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * static_cast<float>(i) / static_cast<float>(n)));
            juce::dsp::FFT(kOrder).performFrequencyOnlyForwardTransform(fft.data());
            for (int i = 0; i <= kSize / 2; ++i)
                power.push_back(fft[static_cast<size_t>(i)] * fft[static_cast<size_t>(i)]);
        }

        static double hz(double bin) { return bin * kSampleRate / kSize; }
        static int bin(double hz)    { return juce::jlimit(1, kSize / 2 - 1, juce::roundToInt(hz * kSize / kSampleRate)); }

        double peakHz(double from = 30.0, double to = 20000.0) const
        {
            const auto first = power.begin() + bin(from), last = power.begin() + bin(to);
            const auto i = static_cast<size_t>(std::max_element(first, last) - power.begin());
            const double a = std::log(power[i - 1] + 1.0e-30), b = std::log(power[i] + 1.0e-30), c = std::log(power[i + 1] + 1.0e-30);
            return hz(static_cast<double>(i) + 0.5 * (a - c) / (a - 2.0 * b + c));
        }

        double energy(double from, double to) const
        {
            double sum = 0.0;
            for (int i = bin(from); i <= bin(to); ++i)
                sum += power[static_cast<size_t>(i)];
            return sum;
        }

        double centroidHz(double from = 30.0, double to = 20000.0) const
        {
            double sum = 0.0, weighted = 0.0;
            for (int i = bin(from); i <= bin(to); ++i)
            {
                sum      += power[static_cast<size_t>(i)];
                weighted += power[static_cast<size_t>(i)] * hz(i);
            }
            return weighted / (sum + 1.0e-30);
        }
    };

    double toDb(double powerRatio) { return 10.0 * std::log10(powerRatio + 1.0e-30); }

    /** Level of the k-th harmonic relative to the fundamental, in dB. */
    double harmonicDb(const Spectrum& s, double f0, int k)
    {
        const double w = 0.03 * f0;
        return toDb(s.energy(k * f0 - w, k * f0 + w) / s.energy(f0 - w, f0 + w));
    }

    /** Host transport stub. */
    struct FakePlayHead : juce::AudioPlayHead
    {
        double bpm = 120.0;
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo info;
            info.setBpm(bpm);
            info.setIsPlaying(true);
            return info;
        }
    };

    /** Time between a very short note and its first echo, measured in the audio. */
    double measureEchoMs(KhaenAudioProcessor& p)
    {
        for (auto* id : { "harmonBypass", "crystalBypass", "reverbBypass" })
            setParam(p, id, 1.0f);
        for (auto* id : { "delayBypass", "delayFeedback", "delayWow", "delayFlutter", "delayPingPong" })
            setParam(p, id, 0.0f);
        setParam(p, "delayMix", 1.0f);
        setParam(p, "articulation", 3.0f); // slap tongue: about 45 ms of sound

        render(p, {}, 0.3); // lets the delay time settle
        const auto out = render(p, { { 0.0, on(69, 127) }, { 0.05, off(69) } }, 2.3);

        std::vector<double> envelope; // 1 ms steps
        for (int ms = 0; ms < 2290; ++ms)
            envelope.push_back(out.getRMSLevel(0, at(0.001 * ms), at(0.001)));

        double best = 0.0;
        int bestLag = 0;
        for (int lag = 80; lag < 2200; ++lag)
        {
            double sum = 0.0;
            for (int i = 0; i < 60; ++i)
                sum += envelope[static_cast<size_t>(i)] * envelope[static_cast<size_t>(i + lag)];
            if (sum > best)
            {
                best = sum;
                bestLag = lag;
            }
        }
        return bestLag;
    }

    //==========================================================================
    // 24. Velocity
    bool testVelocity()
    {
        std::cout << "\n--- Test 24: Velocity Curve ---" << std::endl;
        auto level = [](int velocity, float sensitivity)
        {
            auto p = makeProcessor(true);
            setParam(*p, "velocitySens", sensitivity);
            return rmsDb(render(*p, { { 0.0, on(60, velocity) } }, 1.2), 0.3, 1.2);
        };

        const float v1 = level(1, 0.8f), v64 = level(64, 0.8f), v127 = level(127, 0.8f);
        bool pass = report("24a velocity 1 is clearly softer than 64, and 64 than 127",
                           v1 < v64 - 4.0f && v64 < v127 - 3.0f && v1 > -60.0f,
                           num(v1) + " / " + num(v64) + " / " + num(v127) + " dBFS");

        bool rising = true;
        float previous = -200.0f;
        juce::String levels;
        for (int v : { 1, 2, 8, 24, 40, 64, 90, 110, 127 })
        {
            const float db = level(v, 1.0f);
            rising = rising && db > previous - 0.05f; // 1 and 2 are nearly the same note
            previous = db;
            levels << num(db) << " ";
        }
        pass &= report("24b the level never drops as velocity rises", rising, levels + "dBFS");
        return pass;
    }

    //==========================================================================
    // 27. Excitation
    bool testSaturation()
    {
        std::cout << "\n--- Test 27: Aerodynamic Saturation and Harmonic Limit ---" << std::endl;
        auto playAt = [](float blow)
        {
            auto p = makeProcessor(true);
            setParam(*p, "blowPressure", blow);
            setParam(*p, "macroAir", 0.5f);
            return render(*p, { { 0.0, on(57, 127) } }, 1.8);
        };
        const auto soft = playAt(0.0f), hard = playAt(1.0f);
        const Spectrum s(soft.getReadPointer(0, at(0.3))), h(hard.getReadPointer(0, at(0.3)));
        const double fs = s.peakHz(200.0, 240.0), fh = h.peakHz(200.0, 240.0);

        // Everything after the reed is linear, so a different balance of harmonics can only
        // come from the saturation following the breath
        double largest = 0.0;
        juce::String details;
        for (int k = 2; k <= 6; ++k)
        {
            const double change = harmonicDb(h, fh, k) - harmonicDb(s, fs, k);
            largest = juce::jmax(largest, std::abs(change));
            details << "h" << k << " " << num(change) << "  ";
        }
        bool pass = report("27a blowing harder changes the harmonic balance, lightly (1 to 9 dB)", largest > 1.0 && largest < 9.0, details + "dB");

        bool limited = true;
        for (float rate : { 44100.0f, 48000.0f, 96000.0f, 192000.0f })
            for (float f0 = 20.0f; f0 < 0.5f * rate; f0 *= 1.01f)
            {
                const int n = FreeReedModel::countHarmonics(f0, rate);
                const float limit = 0.45f * rate;
                limited = limited && static_cast<float>(n) * f0 < limit
                       && (n == FreeReedModel::kMaxHarmonics || static_cast<float>(n + 1) * f0 >= limit);
            }
        pass &= report("27b harmonics stop just below 0.45 fs", limited);
        return pass;
    }

    //==========================================================================
    // 26. Controls that used to do nothing
    bool testControls()
    {
        std::cout << "\n--- Test 26: Breath Speed, Lip Damping, Bore Reflection, HF Damping ---" << std::endl;
        bool pass = true;
        {
            auto p = makeProcessor(true);
            pass &= report("26a Auto-Riff is gone and the drone selector exists", p->getAPVTS().getParameter("autoInhaleRiff") == nullptr
                           && p->getAPVTS().getParameter("droneMode") != nullptr);
        }

        auto play = [](const char* id, bool maximum, int note, double seconds)
        {
            auto p = makeProcessor(true);
            auto* param = p->getAPVTS().getParameter(id);
            param->setValueNotifyingHost(maximum ? 1.0f : 0.0f);
            return render(*p, { { 0.0, on(note, 100) } }, seconds);
        };

        {
            // Strength of the level modulation at a given rate, as peak-to-peak dB
            auto swellDb = [](const juce::AudioBuffer<float>& b, double hz)
            {
                constexpr double step = 0.02, from = 0.3, length = 5.0;
                double re = 0.0, im = 0.0;
                const int n = static_cast<int>(length / step);
                for (int i = 0; i < n; ++i)
                {
                    const double t = from + i * step, db = rmsDb(b, t, t + step);
                    re += db * std::cos(juce::MathConstants<double>::twoPi * hz * t);
                    im += db * std::sin(juce::MathConstants<double>::twoPi * hz * t);
                }
                return 4.0 * std::sqrt(re * re + im * im) / n;
            };
            const auto slow = play("breathSpeed", false, 60, 5.5), fast = play("breathSpeed", true, 60, 5.5);
            const double slowOwn = swellDb(slow, 0.2), slowOther = swellDb(slow, 3.0);
            const double fastOwn = swellDb(fast, 3.0), fastOther = swellDb(fast, 0.2);
            pass &= report("26b Breath Speed: the note swells by more than 1 dB at the chosen rate",
                           slowOwn > 1.0 && fastOwn > 1.0 && slowOther < 0.3 && fastOther < 0.3,
                           "0.2 Hz: " + num(slowOwn) + " (at 3 Hz " + num(slowOther) + "), 3 Hz: " + num(fastOwn) + " (at 0.2 Hz " + num(fastOther) + ") dB");
        }
        {
            const auto lo = play("lipDamping", false, 60, 1.8), hi = play("lipDamping", true, 60, 1.8);
            const double a = Spectrum(lo.getReadPointer(0, at(0.3))).centroidHz(), b = Spectrum(hi.getReadPointer(0, at(0.3))).centroidHz();
            pass &= report("26c Lip Damping: tighter lips darken the reed (spectral centroid)", b < 0.8 * a, num(a) + " -> " + num(b) + " Hz");
        }
        {
            const auto lo = play("boreReflection", false, 60, 1.8), hi = play("boreReflection", true, 60, 1.8);
            const Spectrum a(lo.getReadPointer(0, at(0.3))), b(hi.getReadPointer(0, at(0.3)));
            auto pipe = [](const Spectrum& s) { return toDb(s.energy(1200.0, 1700.0) / s.energy(240.0, 280.0)); };
            pass &= report("26d Bore Reflection: harder walls make the pipe resonate more", pipe(b) > pipe(a) + 3.0,
                           "pipe band " + num(pipe(a)) + " -> " + num(pipe(b)) + " dB, level " + num(rmsDb(lo, 0.3, 1.8)) + " -> " + num(rmsDb(hi, 0.3, 1.8)) + " dBFS");
        }
        {
            auto echo = [](bool maximum)
            {
                auto p = makeProcessor(true);
                for (auto* id : { "delayBypass", "delaySync", "delayWow", "delayFlutter" })
                    setParam(*p, id, 0.0f);
                setParam(*p, "delayTime", 300.0f);
                setParam(*p, "delayMix", 1.0f);
                setParam(*p, "delayFeedback", 0.9f);
                setParam(*p, "articulation", 3.0f);
                setParam(*p, "delayHfDamp", maximum ? 1.0f : 0.0f);
                render(*p, {}, 0.3);
                const auto out = render(*p, { { 0.0, on(60, 127) } }, 1.6);
                const Spectrum fourth(out.getReadPointer(0, at(1.19)), at(0.15)); // three times round the loop
                return toDb(fourth.energy(4000.0, 10000.0) / fourth.energy(200.0, 1000.0));
            };
            const double open = echo(false), damped = echo(true);
            pass &= report("26e HF Damping: repeats lose their treble", damped < open - 6.0, "4-10 kHz in the 4th echo: " + num(open) + " -> " + num(damped) + " dB");
        }
        return pass;
    }

    //==========================================================================
    // 26f. No parameter may be dead

    /** Largest change between two renders over 100 ms x 1 octave cells, ignoring very quiet ones. */
    double largestChangeDb(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        double largest = 0.0;
        for (int ch = 0; ch < 2; ++ch)
            for (double hz = 125.0; hz < 9000.0; hz *= 2.0)
            {
                auto band = juce::dsp::IIR::Coefficients<float>::makeBandPass(kSampleRate, static_cast<float>(hz), 1.4f);
                juce::dsp::IIR::Filter<float> fa(band), fb(band);
                double ea = 0.0, eb = 0.0;
                for (int i = 0; i < a.getNumSamples(); ++i)
                {
                    const double x = fa.processSample(a.getSample(ch, i)), y = fb.processSample(b.getSample(ch, i));
                    ea += x * x;
                    eb += y * y;
                    if ((i + 1) % at(0.1) == 0)
                    {
                        const double da = toDb(ea / at(0.1)), db = toDb(eb / at(0.1));
                        if (juce::jmax(da, db) > -50.0)
                            largest = juce::jmax(largest, std::abs(da - juce::jmax(db, -100.0)), std::abs(db - juce::jmax(da, -100.0)));
                        ea = eb = 0.0;
                    }
                }
            }
        return largest;
    }

    bool testParameterSweep()
    {
        std::cout << "\n--- Test 26f: Every Parameter Changes the Sound ---" << std::endl;

        // What has to be set for some controls to be reachable
        const std::map<juce::String, std::vector<std::pair<const char*, float>>> context {
            { "delayDivision", { { "delaySync", 1.0f } } },
            { "crystalPitch",  { { "crystalMode", 1.0f } } },
            { "crystalFreeze", { { "crystalMode", 2.0f } } },
            { "crystalLoopMs", { { "crystalMode", 2.0f } } },
            { "tongueContact", { { "articulation", 2.0f } } },
            { "delayHfDamp",   { { "delayFeedback", 0.8f } } },
        };

        juce::StringArray ids;
        {
            KhaenAudioProcessor p;
            for (auto* param : p.getParameters())
                if (auto* withId = dynamic_cast<juce::AudioProcessorParameterWithID*>(param))
                    ids.add(withId->paramID);
        }

        auto play = [&context](const juce::String& id, float value)
        {
            auto p = makeProcessor(false);
            for (auto* bypass : { "delayBypass", "harmonBypass", "crystalBypass", "delaySync" })
                setParam(*p, bypass, 0.0f);
            for (auto* mix : { "delayMix", "harmonMix", "crystalMix" })
                setParam(*p, mix, 0.4f);
            setParam(*p, "harmonShift", 7.0f);
            setParam(*p, "delayTime", 230.0f);
            setParam(*p, "crystalDelayMs", 150.0f);
            if (const auto extra = context.find(id); extra != context.end())
                for (const auto& [other, v] : extra->second)
                    setParam(*p, other, v);

            // The freeze gate needs sound to capture, so it closes halfway through the notes
            const bool isGate = id == "crystalFreeze", needsGate = id == "crystalLoopMs";
            auto* param = p->getAPVTS().getParameter(id);
            if (! isGate)
                param->setValueNotifyingHost(value);

            const std::vector<Event> events { { 0.0, on(48, 80) }, { 0.0, on(60, 80) }, { 0.35, juce::MidiMessage::pitchWheel(1, 16383) },
                                              { 0.6, off(48) }, { 0.6, off(60) } };
            return render(*p, events, 1.5, [&](int block)
            {
                if (block == at(0.3) / kBlockSize)
                {
                    if (isGate)    param->setValueNotifyingHost(value);
                    if (needsGate) setParam(*p, "crystalFreeze", 1.0f);
                }
            });
        };

        std::vector<double> changes(static_cast<size_t>(ids.size()), 0.0);
        std::atomic<int> next { 0 };
        std::vector<std::thread> workers;
        for (int w = 0; w < 4; ++w)
            workers.emplace_back([&]
            {
                for (int i = next++; i < ids.size(); i = next++)
                    changes[static_cast<size_t>(i)] = largestChangeDb(play(ids[i], 0.0f), play(ids[i], 1.0f));
            });
        for (auto& t : workers)
            t.join();

        juce::StringArray dead;
        for (int i = 0; i < ids.size(); ++i)
            if (changes[static_cast<size_t>(i)] < 1.0)
                dead.add(ids[i] + " (" + num(changes[static_cast<size_t>(i)]) + " dB)");

        // The drone selector acts on held intervals; Test 30 covers it in detail
        return report("26f all " + juce::String(ids.size()) + " parameters change the sound by more than 1 dB", ids.size() > 40 && dead.isEmpty(),
                      dead.isEmpty() ? "smallest change " + num(*std::min_element(changes.begin(), changes.end())) + " dB" : "dead: " + dead.joinIntoString(", "));
    }

    //==========================================================================
    // Crystallizer

    /** Runs a mono signal through the crystallizer and returns only the wet part (left channel). */
    std::vector<float> crystallize(GranularCrystallizer::Parameters params, const std::vector<float>& input)
    {
        params.bypass = false;
        params.mix    = 1.0f;
        GranularCrystallizer fx;
        fx.prepare(kSampleRate, kBlockSize);
        fx.setParameters(params);

        std::vector<float> wet(input.size(), 0.0f);
        juce::AudioBuffer<float> block(2, kBlockSize);
        for (size_t pos = 0; pos + kBlockSize <= input.size(); pos += kBlockSize)
        {
            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom(ch, 0, input.data() + pos, kBlockSize);
            fx.process(block);
            for (int i = 0; i < kBlockSize; ++i)
                wet[pos + static_cast<size_t>(i)] = block.getSample(0, i) - input[pos + static_cast<size_t>(i)];
        }
        return wet;
    }

    std::vector<float> sine(double hz, double seconds, float level)
    {
        std::vector<float> s(static_cast<size_t>(at(seconds)));
        for (size_t i = 0; i < s.size(); ++i)
            s[i] = level * static_cast<float>(std::sin(juce::MathConstants<double>::twoPi * hz * static_cast<double>(i) / kSampleRate));
        return s;
    }

    float peakOf(const std::vector<float>& v, double from, double to)
    {
        float peak = 0.0f;
        for (int i = at(from); i < juce::jmin(at(to), static_cast<int>(v.size())); ++i)
            peak = juce::jmax(peak, std::abs(v[static_cast<size_t>(i)]));
        return peak;
    }

    // 28. Reverse Echo
    bool testReverseEcho()
    {
        std::cout << "\n--- Test 28: Crystallizer Reverse Echo ---" << std::endl;
        GranularCrystallizer::Parameters params;
        params.mode = GranularCrystallizer::Mode::ReverseEcho;
        params.feedback = 0.0f;
        bool pass = true;

        {
            const auto wet = crystallize(params, sine(500.0, 3.5, 0.3f));
            const Spectrum s(wet.data() + at(1.5));
            pass &= report("28a 500 Hz in, 500 +/- 2 Hz out (FFT)", std::abs(s.peakHz() - 500.0) < 2.0 && peakOf(wet, 1.5, 2.5) > 0.1f, "peak at " + num(s.peakHz()) + " Hz");
        }
        {
            // Grains joined at random phases only keep the pitch when it fits the grain rate, as
            // 500 Hz does with the default 120 ms
            double worst = 0.0;
            for (float grain : { 20.0f, 73.0f, 137.0f, 311.0f, 500.0f })
                for (double hz : { 130.8, 261.6, 500.0, 1234.0 })
                {
                    auto p = params;
                    p.grainSizeMs = grain;
                    const auto wet = crystallize(p, sine(hz, 3.5, 0.3f));
                    const Spectrum s(wet.data() + at(1.8));
                    worst = juce::jmax(worst, std::abs(s.peakHz() - hz), std::abs(s.centroidHz(0.7 * hz, 1.3 * hz) - hz));
                }
            pass &= report("28b every pitch is kept within 2 Hz with every grain length", worst < 2.0, "worst " + num(worst) + " Hz");
        }
        {
            const auto wet = crystallize(params, std::vector<float>(static_cast<size_t>(at(2.0)), 0.3f));
            const auto [lo, hi] = std::minmax_element(wet.begin() + at(1.0), wet.end() - kBlockSize);
            pass &= report("28c the two Hann windows add up to a constant level", *lo > 0.0f && *hi / *lo < 1.02f, num(*lo) + " .. " + num(*hi));
        }
        {
            // White noise tells the direction: a slice of the output must match the input read backwards
            juce::Random random(7);
            std::vector<float> noise(static_cast<size_t>(at(1.5)));
            for (auto& x : noise)
                x = 0.3f * (2.0f * random.nextFloat() - 1.0f);
            const auto wet = crystallize(params, noise);

            constexpr int n = 400;
            auto bestMatch = [&](int start, int direction)
            {
                double best = 0.0;
                for (int from = n; from < start; ++from)
                {
                    double xy = 0.0, xx = 0.0, yy = 0.0;
                    for (int i = 0; i < n; ++i)
                    {
                        const double x = wet[static_cast<size_t>(start + i)], y = noise[static_cast<size_t>(from + direction * i)];
                        xy += x * y; xx += x * x; yy += y * y;
                    }
                    best = juce::jmax(best, xy / std::sqrt(xx * yy + 1.0e-20));
                }
                return best;
            };
            double backwards = 0.0, forwards = 0.0;
            for (int i = 0; i < 6; ++i)
            {
                const int start = at(1.0) + i * at(0.01);
                backwards = juce::jmax(backwards, bestMatch(start, -1));
                forwards  = juce::jmax(forwards, bestMatch(start, 1));
            }
            pass &= report("28d the grains play backwards", backwards > 0.9 && forwards < 0.5, "match backwards " + num(backwards) + ", forwards " + num(forwards));
        }
        return pass;
    }

    // 29. Pitch Feedback
    bool testPitchFeedback()
    {
        std::cout << "\n--- Test 29: Crystallizer Pitch Feedback ---" << std::endl;
        GranularCrystallizer::Parameters params;
        params.mode = GranularCrystallizer::Mode::PitchFeedback;
        params.delayMs = 400.0f;
        params.grainSizeMs = 60.0f;
        params.feedback = 0.9f;
        bool pass = true;

        auto burst = [](double hz, double seconds)
        {
            auto s = sine(hz, 0.2, 0.4f);
            for (size_t i = 0; i < s.size(); ++i)
                s[i] *= static_cast<float>(0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * static_cast<double>(i) / static_cast<double>(s.size())));
            s.resize(static_cast<size_t>(at(seconds)), 0.0f);
            return s;
        };

        for (const auto& [interval, hz] : { std::pair { 12.0f, 440.0 }, std::pair { 7.0f, 440.0 }, std::pair { -12.0f, 880.0 } })
        {
            params.pitchInterval = interval;
            const auto wet = crystallize(params, burst(hz, 2.0));
            bool ok = true;
            juce::String details;
            for (int echo = 1; echo <= 3; ++echo)
            {
                const double expected = hz * std::pow(2.0, echo * interval / 12.0);
                const double measured = Spectrum(wet.data() + at(0.4 * echo - 0.05), at(0.3)).centroidHz(0.75 * expected, 1.33 * expected);
                const double overall  = Spectrum(wet.data() + at(0.4 * echo - 0.05), at(0.3)).peakHz();
                ok = ok && std::abs(12.0 * std::log2(measured / expected)) < 0.2 && std::abs(12.0 * std::log2(overall / expected)) < 0.2
                        && peakOf(wet, 0.4 * echo, 0.4 * echo + 0.2) > 0.03f;
                details << num(overall) << " ";
            }
            pass &= report("29a every repeat moves by " + num(interval) + " st", ok, "from " + num(hz) + ": " + details + "Hz");
        }
        {
            // Far beyond the range of the control: the loop gain itself has to be limited
            bool ok = true;
            juce::String details;
            for (float interval : { -12.0f, 0.0f, 7.0f })
            {
                params.pitchInterval = interval;
                params.feedback = 5.0f;
                params.delayMs  = 100.0f;
                auto input = sine(330.0, 2.0, 0.9f);
                input.resize(static_cast<size_t>(at(14.0)), 0.0f);
                const auto wet = crystallize(params, input);
                const float during = peakOf(wet, 1.0, 2.0), after = peakOf(wet, 13.0, 13.9);
                ok = ok && during > 0.1f && during < 1.5f && after < 0.02f * during;
                details << num(during) << " -> " << juce::String(after, 5) << "  ";
            }
            pass &= report("29b the loop always dies away, however high the feedback", ok, details);
        }
        return pass;
    }

    //==========================================================================
    // 31. Tap tempo and sync
    bool testTempo()
    {
        std::cout << "\n--- Test 31: Tap Tempo, Sync and Preset Delay Times ---" << std::endl;
        bool pass = true;
        FakePlayHead host;
        juce::AudioBuffer<float> block(2, kBlockSize);
        juce::MidiBuffer none;

        {
            host.bpm = 97.0;
            auto p = makeProcessor(true);
            p->setPlayHead(&host);
            setParam(*p, "delaySync", 1.0f);
            p->processBlock(block, none);
            const float before = p->getCurrentBpm();

            for (int i = 0; i < 3; ++i)
            {
                if (i > 0)
                    juce::Thread::sleep(250);
                p->tapTempo();
            }
            const float tapped = getParam(*p, "delayTime");
            for (int i = 0; i < 4; ++i)
                p->processBlock(block, none);

            pass &= report("31a a tapped tempo survives the next blocks", before == 97.0f && tapped > 230.0f && tapped < 330.0f
                           && std::abs(p->getCurrentBpm() - 60000.0f / tapped) < 1.0f,
                           "host " + num(before) + ", tapped " + num(60000.0f / tapped) + ", in use " + num(p->getCurrentBpm()) + " BPM");

            const double echo = measureEchoMs(*p);
            pass &= report("31b the echo follows the tapped time", std::abs(echo - tapped) < 6.0, "tapped " + num(tapped) + " ms, echo " + num(echo) + " ms");

            setParam(*p, "delaySync", 1.0f);
            setParam(*p, "delayDivision", 5.0f); // 1/4
            const double synced = measureEchoMs(*p);
            pass &= report("31c turning Sync on follows the host again", p->getCurrentBpm() == 97.0f && std::abs(synced - 60000.0 / 97.0) < 6.0,
                           num(p->getCurrentBpm()) + " BPM, echo " + num(synced) + " ms (expected " + num(60000.0 / 97.0) + ")");
            p->setPlayHead(nullptr);
        }
        {
            bool ok = true;
            juce::String details;
            for (int preset = 0; preset < 10; ++preset)
            {
                host.bpm = 93.0;
                auto p = makeProcessor(true);
                p->setPlayHead(&host);
                setParam(*p, "delaySync", 1.0f); // left on by the previous sound
                p->setCurrentProgram(preset);
                const double expected = p->getPresetManager().getPreset(preset).delayTimeMs, echo = measureEchoMs(*p);
                ok = ok && std::abs(echo - expected) < 6.0;
                details << juce::roundToInt(echo) << "/" << juce::roundToInt(expected) << " ";
                p->setPlayHead(nullptr);
            }
            pass &= report("31d presets keep their own delay time", ok, "echo/preset: " + details + "ms");
        }
        return pass;
    }

    //==========================================================================
    // 30. Drone
    bool testDrone()
    {
        std::cout << "\n--- Test 30: Drone Off / Auto ---" << std::endl;
        bool pass = true;
        enum Mode { Off, Auto };

        // Seconds from the start until the drone engages (-1 = never)
        auto droneStart = [](Mode mode, const std::vector<Event>& events, double seconds = 0.6)
        {
            auto p = makeProcessor(true);
            setParam(*p, "droneMode", static_cast<float>(mode));
            double start = -1.0;
            render(*p, events, seconds, [&](int b)
            {
                if (start < 0.0 && p->isSustainedBassHeld())
                    start = (b + 1) * kBlockSize / kSampleRate;
            });
            return start;
        };

        pass &= report("30a Auto: B3 + C4 never engage it", droneStart(Auto, { { 0.0, on(59) }, { 0.0, on(60) } }) < 0.0);
        {
            const double t = droneStart(Auto, { { 0.0, on(60) }, { 0.0, on(67) } });
            pass &= report("30b Auto: C4 + G4 engage it after 150 ms", t >= 0.150 && t < 0.165, num(1000.0 * t) + " ms");
        }
        {
            const double t = droneStart(Auto, { { 0.0, on(60) }, { 0.0, on(67) }, { 0.14, off(67) } });
            const double late = droneStart(Auto, { { 0.0, on(60) }, { 0.3, on(67) } });
            pass &= report("30c Auto: both notes have to be held for 150 ms", t < 0.0 && late >= 0.450 && late < 0.465, "second note at 300 ms: " + num(1000.0 * late) + " ms");
        }
        {
            juce::String wrong;
            for (int interval = 1; interval <= 36; ++interval)
                for (int base : { 48, 59, 60 })
                {
                    const bool expected = interval == 5 || interval == 7 || interval == 12;
                    if ((droneStart(Auto, { { 0.0, on(base + interval) }, { 0.0, on(base) } }, 0.2) >= 0.0) != expected)
                        wrong << base << "+" << interval << " ";
                }
            pass &= report("30d Auto: only real distances of 5, 7 and 12 semitones", wrong.isEmpty(), wrong);
        }
        {
            auto p = makeProcessor(true);
            setParam(*p, "droneMode", Auto);
            render(*p, { { 0.0, on(48) }, { 0.0, on(60) } }, 0.4);
            const bool engaged = p->isSustainedBassHeld(), inhaling = p->isBreathInhale();
            render(*p, { { 0.0, off(48) } }, 0.05);
            pass &= report("30e Auto: it locks the breath to suction and lets go with the interval",
                           engaged && inhaling && ! p->isSustainedBassHeld() && ! p->isBreathInhale());
        }
        pass &= report("30f Off: nothing engages it", droneStart(Off, { { 0.0, on(48) }, { 0.0, on(55) }, { 0.0, on(60) } }) < 0.0);

        return pass;
    }

    //==========================================================================
    // 32. Wax drone, tied to the breath
    std::unique_ptr<KhaenAudioProcessor> makeWaxed(bool setDrone = true)
    {
        auto p = makeProcessor(true);
        setParam(*p, "droneMode", 2.0f);
        if (setDrone) // C3 + G3, then silence
            render(*p, { { 0.0, on(48) }, { 0.02, on(55) }, { 0.3, off(48) }, { 0.3, off(55) } }, 1.6);
        return p;
    }

    juce::String waxedNotes(const KhaenAudioProcessor& p)
    {
        juce::StringArray notes;
        for (int n = 0; n < 128; ++n)
            if (p.isNoteWaxed(n))
                notes.add(juce::String(n));
        return notes.joinIntoString(" ");
    }

    bool testWax()
    {
        std::cout << "\n--- Test 32: Wax Drone Coupled to the Breath ---" << std::endl;
        bool pass = true;
        constexpr float kHeard = -40.0f, kSilent = -80.0f;
        auto drone = [](const juce::AudioBuffer<float>& out, double from, double to)
        {
            return juce::jmin(toneDb(out, from, to, noteHz(48)), toneDb(out, from, to, noteHz(55)));
        };

        {
            auto p = makeWaxed(false);
            const auto out = render(*p, { { 0.0, on(48) }, { 0.02, on(55) }, { 0.4, off(48) }, { 0.45, off(55) } }, 2.2);
            const float hang = drone(out, 0.55, 0.80), end = rmsDb(out, 1.4, 2.2);
            pass &= report("32a with every key up it hangs for 400 ms, then falls silent", hang > kHeard && end < kSilent,
                           "hang " + num(hang) + ", after " + num(end) + " dBFS");
            pass &= report("32b the reeds stay waxed in silence", waxedNotes(*p) == "48 55" && ! p->isSustainedBassHeld()
                           && ! p->isNoteSounding(48) && ! p->isNoteSounding(55), "waxed: " + waxedNotes(*p));
        }
        {
            auto p = makeWaxed();
            const auto out = render(*p, { { 0.1, on(74) }, { 0.7, off(74) } }, 2.2);
            const float before = rmsDb(out, 0.0, 0.09), during = drone(out, 0.35, 0.7), melody = toneDb(out, 0.35, 0.7, noteHz(74));
            const float gone = toneDb(out, 0.88, 1.08, noteHz(74)), end = rmsDb(out, 1.7, 2.2);
            pass &= report("32c a new key brings the drone back, and it leaves with the breath", before < kSilent && during > kHeard && melody > kHeard && end < kSilent,
                           num(before) + " -> " + num(during) + " -> " + num(end) + " dBFS");
            pass &= report("32d the melody note itself ends with its key", gone < melody - 25.0f, num(melody) + " -> " + num(gone) + " dBFS");
        }
        {
            // 250 ms without a key between the notes of a phrase
            auto p = makeWaxed();
            std::vector<Event> phrase;
            for (int i = 0; i < 5; ++i)
            {
                phrase.push_back({ 0.35 * i, on(72 + i) });
                phrase.push_back({ 0.35 * i + 0.1, off(72 + i) });
            }
            bool lockedAlways = true;
            const auto out = render(*p, phrase, 1.7, [&](int b) { lockedAlways = lockedAlways && (b * kBlockSize < at(0.05) || p->isSustainedBassHeld()); });
            float lowest = 0.0f;
            for (double t = 0.2; t < 1.6; t += 0.1)
                lowest = juce::jmin(lowest, drone(out, t, t + 0.1));
            pass &= report("32e it does not break up between the notes of a melody", lockedAlways && lowest > kHeard, "lowest " + num(lowest) + " dBFS");
        }
        for (const auto& [name, number] : { std::pair { "sustain pedal", 64 }, std::pair { "breath controller", 2 } })
        {
            auto p = makeWaxed();
            const float idle = rmsDb(render(*p, { { 0.0, cc(number, number == 64 ? 63 : 3) } }, 0.6), 0.2, 0.6);
            const auto out = render(*p, { { 0.0, cc(number, 100) }, { 1.5, cc(number, 0) } }, 3.0);
            const float held = drone(out, 1.0, 1.5), end = rmsDb(out, 2.5, 3.0);
            pass &= report("32f air from the " + juce::String(name) + " (CC " + juce::String(number) + ") sounds it with no key down",
                           idle < kSilent && held > kHeard && end < kSilent, num(idle) + " -> " + num(held) + " -> " + num(end) + " dBFS");
        }
        {
            auto p = makeWaxed(false);
            std::vector<Event> notes;
            for (int i = 0; i < 4; ++i)
            {
                const int note = std::array<int, 4> { 48, 55, 64, 69 }[static_cast<size_t>(i)];
                notes.push_back({ 0.4 * i, on(note) });
                notes.push_back({ 0.4 * i + 0.35, off(note) });
            }
            const auto out = render(*p, notes, 1.95);
            const float third = toneDb(out, 1.75, 1.95, noteHz(64)), fourth = toneDb(out, 1.75, 1.95, noteHz(69));
            pass &= report("32g four long notes wax only the first two", waxedNotes(*p) == "48 55" && drone(out, 1.75, 1.95) > kHeard
                           && third < kHeard - 20.0f && fourth < kHeard - 20.0f, "waxed: " + waxedNotes(*p) + ", others " + num(third) + " / " + num(fourth) + " dBFS");

            auto chord = makeWaxed(false);
            render(*chord, { { 0.0, on(60) }, { 0.0, on(53) }, { 0.0, on(48) }, { 0.0, on(65) } }, 0.4);
            pass &= report("32h of a chord held together, the first two keys", waxedNotes(*chord) == "53 60", "waxed: " + waxedNotes(*chord));

            auto quick = makeWaxed(false);
            render(*quick, { { 0.0, on(60) }, { 0.14, off(60) } }, 0.4);
            pass &= report("32i a note shorter than 150 ms is not waxed", waxedNotes(*quick).isEmpty());
        }
        {
            auto p = makeWaxed();
            render(*p, { { 0.0, on(74) } }, 0.4);
            const bool set = p->isNoteWaxed(48) && p->isNoteSounding(48);
            p->clearWax();
            const auto out = render(*p, {}, 1.0);
            const bool empty = waxedNotes(*p).isEmpty();
            pass &= report("32j Clear Wax releases the drone and leaves the melody", set && empty && drone(out, 0.6, 1.0) < -60.0f && toneDb(out, 0.6, 1.0, noteHz(74)) > kHeard,
                           "drone " + num(drone(out, 0.6, 1.0)) + " dBFS, waxed: " + waxedNotes(*p));
            const auto next = render(*p, { { 0.0, off(74) }, { 1.0, on(76) }, { 1.1, off(76) } }, 1.5);
            pass &= report("32k the next phrase has no drone", set && drone(next, 1.05, 1.4) < -60.0f && waxedNotes(*p).isEmpty());

            auto q = makeWaxed();
            setParam(*q, "droneMode", 0.0f);
            render(*q, {}, 0.05);
            setParam(*q, "droneMode", 2.0f);
            render(*q, {}, 0.05);
            const bool forgotten = waxedNotes(*q).isEmpty();
            // Turning the selector while a key is already down
            setParam(*q, "droneMode", 0.0f);
            render(*q, { { 0.0, on(50) } }, 0.3);
            setParam(*q, "droneMode", 2.0f);
            render(*q, {}, 0.05);
            pass &= report("32l changing the mode clears it, and entering it catches the keys held", forgotten && waxedNotes(*q) == "50", "waxed: " + waxedNotes(*q));
        }
        {
            // Voice stealing must leave the drone alone
            auto p = makeWaxed();
            std::vector<Event> many;
            for (int i = 0; i < 24; ++i)
            {
                many.push_back({ 0.02 * i, on(70 + i) });
                many.push_back({ 1.0, off(70 + i) });
            }
            const auto busy = render(*p, many, 1.4);
            pass &= report("32m 24 more notes do not steal the drone", drone(busy, 0.6, 1.0) > kHeard && drone(busy, 1.1, 1.35) > kHeard);
        }
        {
            bool silenced = true, kept = true, back = true;
            for (int panic : { 123, 120 })
            {
                // With the pedal down too: a panic message has to win over it
                auto p = makeWaxed();
                render(*p, { { 0.0, cc(64, 127) }, { 0.1, on(74) } }, 0.5);
                silenced = silenced && rmsDb(render(*p, { { 0.0, cc(panic, 0) } }, 1.5), 0.5, 1.5) < kSilent;
                kept     = kept && waxedNotes(*p) == "48 55";
                back     = back && drone(render(*p, { { 0.0, on(74) } }, 0.6), 0.3, 0.6) > kHeard;
            }
            pass &= report("32n CC 123 and CC 120 silence it at once; the next key brings it back", silenced && kept && back);
        }
        {
            // A staccato stroke chokes every reed: the drone answers each key once and must not re-attack by itself
            auto p = makeWaxed();
            setParam(*p, "articulation", 2.0f);
            const auto out = render(*p, { { 0.0, on(74) } }, 1.0);
            pass &= report("32o in staccato it does not repeat on its own", drone(out, 0.0, 0.08) > -60.0f && rmsDb(out, 0.5, 1.0) < -60.0f, num(rmsDb(out, 0.5, 1.0)) + " dBFS");
        }
        {
            // Many hosts leave CC 11 at 127 for the whole project, so it is not breath
            auto p = makeWaxed();
            const float alone = rmsDb(render(*p, { { 0.0, cc(11, 127) } }, 1.0), 0.2, 1.0);
            const auto out = render(*p, { { 0.0, on(74) }, { 0.5, off(74) } }, 2.2);
            const float during = drone(out, 0.2, 0.5), end = rmsDb(out, 1.6, 2.2);
            pass &= report("32q expression (CC 11) at 127 neither starts the drone nor keeps it", alone < kSilent && during > kHeard && end < kSilent,
                           num(alone) + " -> " + num(during) + " -> " + num(end) + " dBFS");
        }
        {
            // What counts is how long the key is down, not how long the note sounds
            bool captured = true, struckOnce = true, quickIgnored = true, clears = true, sounds = true;
            juce::String waxed;
            for (float articulation : { 2.0f, 3.0f }) // staccato, slap tongue
            {
                auto p = makeWaxed(false);
                setParam(*p, "articulation", articulation);
                render(*p, { { 0.0, on(60) }, { 0.12, off(60) } }, 0.6);
                quickIgnored = quickIgnored && waxedNotes(*p).isEmpty();

                const auto out = render(*p, { { 0.0, on(48) }, { 0.02, on(55) }, { 0.8, off(48) }, { 0.8, off(55) } }, 1.6);
                waxed << "[" << waxedNotes(*p) << "] ";
                captured   = captured && waxedNotes(*p) == "48 55";
                struckOnce = struckOnce && rmsDb(out, 0.5, 1.6) < -60.0f;

                setParam(*p, "articulation", 0.0f);
                sounds = sounds && drone(render(*p, { { 0.0, on(74) }, { 0.6, off(74) } }, 2.0), 0.3, 0.6) > kHeard;

                setParam(*p, "articulation", articulation);
                render(*p, { { 0.0, on(50) } }, 0.5);
                p->clearWax();
                render(*p, {}, 0.5);
                clears = clears && waxedNotes(*p).isEmpty();
            }
            pass &= report("32r in staccato and slap tongue, keys held for 150 ms are waxed too", captured, waxed);
            pass &= report("32s being waxed does not strike the note again", struckOnce);
            pass &= report("32t the drone then sounds under a legato melody", sounds);
            pass &= report("32u a staccato key let go before 150 ms is not waxed", quickIgnored);
            pass &= report("32v Clear Wax does not wax again a staccato key that is still down", clears);
        }
        {
            // Striking a waxed reed again must not double it
            auto p = makeWaxed();
            render(*p, { { 0.0, on(74) }, { 0.3, on(48) }, { 0.5, off(48) } }, 0.7);
            const auto out = render(*p, { { 0.0, off(74) } }, 2.0);
            pass &= report("32p playing a waxed note keeps the drone, with nothing left hanging", rmsDb(out, 1.4, 2.0) < kSilent && waxedNotes(*p) == "48 55");
        }
        return pass;
    }
}

bool runPhase2Tests(const juce::String& only)
{
    struct { const char* name; bool (*run)(); } tests[] = {
        { "velocity",      testVelocity },
        { "saturation",    testSaturation },
        { "controls",      testControls },
        { "sweep",         testParameterSweep },
        { "reverse",       testReverseEcho },
        { "pitchfeedback", testPitchFeedback },
        { "tempo",         testTempo },
        { "drone",         testDrone },
        { "wax",           testWax },
    };

    bool pass = true, found = false;
    for (const auto& t : tests)
        if (only.isEmpty() || only == t.name)
        {
            found = true;
            pass = t.run() && pass;
        }
    return pass && found;
}
