// Phase 1 regression tests (docs/PLAN_V1.1.md): stability and real-time safety.
#include <JuceHeader.h>
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "RealtimeAudit.h"
#include "TestSuites.h"
#include <cmath>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <thread>
#include <vector>

namespace
{
    constexpr double kSampleRate = 48000.0;
    constexpr int    kBlockSize  = 256;

    //==========================================================================
    struct Event
    {
        double seconds;
        juce::MidiMessage message;
    };

    juce::MidiMessage on(int note, int velocity = 100, int channel = 1)
    {
        return juce::MidiMessage::noteOn(channel, note, static_cast<juce::uint8>(velocity));
    }
    juce::MidiMessage off(int note, int channel = 1)         { return juce::MidiMessage::noteOff(channel, note); }
    juce::MidiMessage cc(int number, int value, int channel = 1) { return juce::MidiMessage::controllerEvent(channel, number, value); }

    using BlockCallback = std::function<void(int blockIndex)>;

    /** Renders events through the processor; each event keeps its sample position. */
    juce::AudioBuffer<float> render(KhaenAudioProcessor& proc, const std::vector<Event>& events, double seconds,
                                    const BlockCallback& afterBlock = {})
    {
        const int numBlocks = static_cast<int>(std::ceil(seconds * kSampleRate / kBlockSize));
        juce::AudioBuffer<float> out(2, numBlocks * kBlockSize);
        juce::AudioBuffer<float> block(2, kBlockSize);

        for (int b = 0; b < numBlocks; ++b)
        {
            juce::MidiBuffer midi;
            for (const auto& e : events)
            {
                const int pos = juce::roundToInt(e.seconds * kSampleRate);
                if (pos >= b * kBlockSize && pos < (b + 1) * kBlockSize)
                    midi.addEvent(e.message, pos - b * kBlockSize);
            }

            block.clear();
            proc.processBlock(block, midi);
            for (int ch = 0; ch < 2; ++ch)
                out.copyFrom(ch, b * kBlockSize, block, ch, 0, kBlockSize);

            if (afterBlock)
                afterBlock(b);
        }
        return out;
    }

    int at(double seconds) { return juce::roundToInt(seconds * kSampleRate); }

    float rmsDb(const juce::AudioBuffer<float>& b, double from, double to)
    {
        const int start = at(from);
        const int len   = juce::jmin(at(to), b.getNumSamples()) - start;
        return juce::Decibels::gainToDecibels(b.getRMSLevel(0, start, len), -200.0f);
    }

    float peakDb(const juce::AudioBuffer<float>& b)
    {
        return juce::Decibels::gainToDecibels(b.getMagnitude(0, b.getNumSamples()), -200.0f);
    }

    float noteHz(double note) { return static_cast<float>(440.0 * std::pow(2.0, (note - 69.0) / 12.0)); }

    /** Hann-windowed level of one frequency, in dBFS. */
    float toneDb(const juce::AudioBuffer<float>& b, double from, double to, double hz)
    {
        const int start = at(from), n = at(to) - at(from);
        const float* d = b.getReadPointer(0);
        double re = 0.0, im = 0.0;
        for (int i = 0; i < n; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * i / n);
            const double p = juce::MathConstants<double>::twoPi * hz * i / kSampleRate;
            re += w * d[start + i] * std::cos(p);
            im += w * d[start + i] * std::sin(p);
        }
        return static_cast<float>(juce::Decibels::gainToDecibels(4.0 * std::sqrt(re * re + im * im) / n, -200.0));
    }

    /** Fundamental frequency through normalised autocorrelation with parabolic interpolation. */
    double measureHz(const juce::AudioBuffer<float>& b, double from)
    {
        constexpr int window = 4096;
        const int maxLag = static_cast<int>(kSampleRate / 30.0), minLag = 8;
        const float* d = b.getReadPointer(0) + at(from);

        std::vector<double> r(static_cast<size_t>(maxLag + 2), 0.0);
        double best = 0.0;
        for (int lag = minLag - 1; lag <= maxLag + 1; ++lag)
        {
            double xy = 0.0, xx = 0.0, yy = 0.0;
            for (int i = 0; i < window; ++i)
            {
                xy += static_cast<double>(d[i]) * d[i + lag];
                xx += static_cast<double>(d[i]) * d[i];
                yy += static_cast<double>(d[i + lag]) * d[i + lag];
            }
            r[static_cast<size_t>(lag)] = xy / std::sqrt(xx * yy + 1.0e-20);
            if (lag >= minLag && lag <= maxLag)
                best = juce::jmax(best, r[static_cast<size_t>(lag)]);
        }

        for (int lag = minLag; lag <= maxLag; ++lag)
        {
            const double y0 = r[static_cast<size_t>(lag - 1)], y1 = r[static_cast<size_t>(lag)], y2 = r[static_cast<size_t>(lag + 1)];
            if (y1 >= 0.93 * best && y1 >= y0 && y1 >= y2)
                return kSampleRate / (lag + 0.5 * (y0 - y2) / (y0 - 2.0 * y1 + y2));
        }
        return 0.0;
    }

    //==========================================================================
    void setParam(KhaenAudioProcessor& p, const char* id, float value)
    {
        if (auto* param = p.getAPVTS().getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(value));
    }
    float getParam(KhaenAudioProcessor& p, const char* id)
    {
        auto* raw = p.getAPVTS().getRawParameterValue(id);
        return raw != nullptr ? raw->load() : std::numeric_limits<float>::quiet_NaN();
    }

    std::unique_ptr<KhaenAudioProcessor> makeProcessor(bool dry)
    {
        auto p = std::make_unique<KhaenAudioProcessor>();
        if (dry)
            setParam(*p, "reverbBypass", 1.0f); // the other effects are already dry in preset 0
        p->prepareToPlay(kSampleRate, kBlockSize);
        return p;
    }

    bool report(const juce::String& name, bool ok, const juce::String& details = {})
    {
        std::cout << "  " << (ok ? "[PASS] " : "[FAIL] ") << name.toStdString();
        if (details.isNotEmpty())
            std::cout << " | " << details.toStdString();
        std::cout << std::endl;
        return ok;
    }
    juce::String num(double v) { return juce::String(v, 2); }

    //==========================================================================
    // 15. Hanging notes
    bool testHangingNotes()
    {
        std::cout << "\n--- Test 15: Keyswitch During Release, CC 123 and CC 120 ---" << std::endl;
        constexpr float kSilenceDb = -80.0f;
        bool pass = true;

        {
            float loudest = -200.0f;
            for (int ks = 24; ks <= 35; ++ks)
            {
                auto p = makeProcessor(true);
                const auto out = render(*p, { { 0.0, on(60) }, { 0.0, on(64) }, { 0.3, off(60) }, { 0.3, off(64) }, { 0.32, on(ks) }, { 0.4, off(ks) } }, 1.0);
                loudest = juce::jmax(loudest, rmsDb(out, 0.85, 1.0));
            }
            pass &= report("15a keyswitches C1-B1 never revive a releasing voice", loudest < kSilenceDb, "loudest tail " + num(loudest) + " dBFS");
        }

        {
            // Some hosts deliver events in a block without samples
            auto p = makeProcessor(true);
            render(*p, { { 0.0, on(60) } }, 0.3);
            juce::AudioBuffer<float> none(2, 0);
            juce::MidiBuffer midi;
            midi.addEvent(off(60), 0);
            p->processBlock(none, midi);
            const auto out = render(*p, {}, 0.6);
            pass &= report("15e a note-off in an empty block is not lost", rmsDb(out, 0.4, 0.6) < kSilenceDb);
        }

        for (int panic : { 123, 120 })
        {
            const auto name = "CC " + juce::String(panic);

            // Every sound source that could keep ringing: revived voices, pedal, long reverb and delay feedback
            auto p = makeProcessor(false);
            setParam(*p, "reverbDecay", 0.98f);
            setParam(*p, "reverbMix", 0.6f);
            setParam(*p, "delayBypass", 0.0f);
            setParam(*p, "delayMix", 0.6f);
            setParam(*p, "delayFeedback", 0.95f);
            setParam(*p, "crystalBypass", 0.0f);
            setParam(*p, "crystalMix", 0.5f);
            setParam(*p, "crystalFeedback", 0.9f);

            const auto out = render(*p, { { 0.0, cc(64, 127) }, { 0.0, on(48) }, { 0.0, on(60) }, { 0.0, on(67) }, { 0.3, off(60) }, { 0.32, on(26) },
                                          { 0.5, cc(64, 0) }, { 0.52, on(24) }, { 0.7, cc(panic, 0) } }, 3.0);
            const float before = rmsDb(out, 0.5, 0.7), after = rmsDb(out, 1.2, 3.0);
            pass &= report("15b " + name + ": voices and FX tails silent within 500 ms", before > -40.0f && after < kSilenceDb,
                           "before " + num(before) + " dBFS, after " + num(after) + " dBFS");

            const auto again = render(*p, { { 0.0, on(60) }, { 0.5, off(60) } }, 1.5);
            pass &= report("15c " + name + ": the instrument and its FX play again afterwards",
                           rmsDb(again, 0.1, 0.5) > -40.0f && rmsDb(again, 1.0, 1.5) > -60.0f,
                           "note " + num(rmsDb(again, 0.1, 0.5)) + " dBFS, FX tail " + num(rmsDb(again, 1.0, 1.5)) + " dBFS");

            // Notes that start right after the message (loop restart in a sequencer) must not be ducked
            auto ref = makeProcessor(true), restarted = makeProcessor(true);
            const auto a = render(*ref,       { { 0.0, on(60) } }, 0.5);
            const auto b = render(*restarted, { { 0.0, cc(panic, 0) }, { 0.0, on(60) } }, 0.5);
            const float diff = rmsDb(b, 0.0, 0.5) - rmsDb(a, 0.0, 0.5);
            pass &= report("15d " + name + ": a note started right after it plays at full level", std::abs(diff) < 0.1f, "difference " + num(diff) + " dB");
        }
        return pass;
    }

    //==========================================================================
    // 16. Voice stealing
    bool testVoiceStealing()
    {
        std::cout << "\n--- Test 16: Voice Stealing (17th Note) ---" << std::endl;
        bool pass = true;
        constexpr double steal = 0.8;

        {
            // Notes 48, 50 ... 78 one after another; the 17th (37) lies below them all, so its
            // fundamental cannot be confused with a harmonic of a held note.
            auto p = makeProcessor(true);
            std::vector<Event> ev;
            for (int i = 0; i < 16; ++i)
                ev.push_back({ 0.01 * i, on(48 + 2 * i) });
            ev.push_back({ steal, on(37) });

            const auto out = render(*p, ev, 1.5);
            const float newBefore = toneDb(out, 0.3, 0.78, noteHz(37)), newAfter = toneDb(out, 0.95, 1.45, noteHz(37));
            const float oldBefore = toneDb(out, 0.3, 0.78, noteHz(48)), oldAfter = toneDb(out, 0.95, 1.45, noteHz(48));
            const float keptBefore = toneDb(out, 0.3, 0.78, noteHz(50)), keptAfter = toneDb(out, 0.95, 1.45, noteHz(50));

            pass &= report("16a the 17th note sounds", newAfter > newBefore + 20.0f, num(newBefore) + " -> " + num(newAfter) + " dBFS");
            pass &= report("16b the oldest note is the one recycled", oldAfter < oldBefore - 15.0f, num(oldBefore) + " -> " + num(oldAfter) + " dBFS");
            pass &= report("16c the second oldest keeps sounding", std::abs(keptAfter - keptBefore) < 3.0f, num(keptBefore) + " -> " + num(keptAfter) + " dBFS");
        }
        {
            // The handover inside one voice, without the other fifteen covering it
            FreeReedModel::BreathState breath;
            KhaenVoice voice(breath);
            voice.prepare(kSampleRate, kBlockSize);

            KhaenVoice::Note loud, quiet;
            loud.number = 60;   loud.velocity = 1.0f;
            quiet.number = 67;  quiet.velocity = 0.1f;

            juce::AudioBuffer<float> out(1, at(0.6));
            out.clear();
            const int t = at(0.4);
            voice.start(loud);
            voice.render(out.getWritePointer(0), t);
            voice.steal(quiet);
            voice.render(out.getWritePointer(0, t), out.getNumSamples() - t);

            // The same voice without the steal. Dividing one by the other leaves only the fade
            // curve: a click would be a jump in it. (Looking for the click in the waveform
            // does not work, the reed itself has sharper corners than a hard cut.)
            FreeReedModel::BreathState twinBreath;
            KhaenVoice twin(twinBreath);
            twin.prepare(kSampleRate, kBlockSize);
            juce::AudioBuffer<float> whole(1, out.getNumSamples());
            whole.clear();
            twin.start(loud);
            twin.render(whole.getWritePointer(0), t);
            twin.render(whole.getWritePointer(0, t), whole.getNumSamples() - t);

            float steepest = 0.0f, previousGain = 1.0f;
            int previous = t - 1;
            for (int i = t; i < t + at(0.006); ++i)
            {
                const float reference = whole.getSample(0, i);
                if (std::abs(reference) < 0.01f)
                    continue; // too close to zero to divide by
                const float gain = out.getSample(0, i) / reference;
                steepest = juce::jmax(steepest, std::abs(gain - previousGain) / static_cast<float>(i - previous));
                previousGain = gain;
                previous = i;
            }
            const float sustained  = rmsDb(out, 0.3, 0.4);
            const float firstMs    = rmsDb(out, 0.4, 0.401), at3Ms = rmsDb(out, 0.4025, 0.403);
            const float afterFade  = rmsDb(out, 0.405, 0.406), newNote = rmsDb(out, 0.5, 0.6);
            pass &= report("16d the stolen voice fades out in 3-5 ms, then the new note starts",
                           firstMs > sustained - 9.0f && at3Ms > sustained - 30.0f && afterFade < sustained - 35.0f && newNote > afterFade + 10.0f,
                           "sustain " + num(sustained) + ", 0-1 ms " + num(firstMs) + ", 2.5-3 ms " + num(at3Ms) + ", 5-6 ms " + num(afterFade) + ", new note " + num(newNote) + " dBFS");
            // An even 4 ms fade moves by about 0.5 % per sample; a hard cut, by 100 %
            pass &= report("16e no click while stealing", steepest > 0.0f && steepest < 0.02f && previous > t + at(0.004),
                           "steepest gain step " + num(100.0 * steepest) + " % per sample");
        }
        {
            auto p = makeProcessor(true);
            std::vector<Event> ev;
            for (int i = 0; i < 48; ++i)
            {
                ev.push_back({ 0.1 * (i / 16), on(40 + i) });
                ev.push_back({ 0.8, off(40 + i) });
            }
            const auto out = render(*p, ev, 1.5);
            pass &= report("16f 48 overlapping notes leave nothing hanging", rmsDb(out, 0.4, 0.8) > -40.0f && rmsDb(out, 1.3, 1.5) < -80.0f,
                           "held " + num(rmsDb(out, 0.4, 0.8)) + ", released " + num(rmsDb(out, 1.3, 1.5)) + " dBFS");
        }
        return pass;
    }

    //==========================================================================
    // 17. Instance isolation
    bool testInstanceIsolation()
    {
        std::cout << "\n--- Test 17: Instance Isolation ---" << std::endl;

        // One instance locked on a suction drone, the other alternating solo notes and keyswitches
        const std::vector<Event> droneEvents { { 0.0, on(48) }, { 0.01, on(55) }, { 0.02, on(64) }, { 1.2, off(64) }, { 1.3, on(67) } };
        std::vector<Event> soloEvents;
        for (int i = 0; i < 6; ++i)
        {
            soloEvents.push_back({ 0.25 * i, on(72 + i) });
            soloEvents.push_back({ 0.25 * i + 0.10, on(i % 2 == 0 ? 26 : 24) });
            soloEvents.push_back({ 0.25 * i + 0.20, off(72 + i) });
        }
        constexpr double seconds = 1.6;

        auto identical = [](const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < a.getNumSamples(); ++i)
                    if (a.getSample(ch, i) != b.getSample(ch, i))
                        return false;
            return true;
        };

        const auto drone = render(*makeProcessor(false), droneEvents, seconds);
        const auto solo  = render(*makeProcessor(false), soloEvents, seconds);
        bool pass = report("17a isolated renders are audible and repeatable",
                           rmsDb(drone, 0.1, seconds) > -40.0f && rmsDb(solo, 0.1, seconds) > -40.0f
                           && identical(drone, render(*makeProcessor(false), droneEvents, seconds))
                           && identical(solo, render(*makeProcessor(false), soloEvents, seconds)));

        {
            // Same thread, alternating blocks: deterministic interleaving
            auto pd = makeProcessor(false), ps = makeProcessor(false);
            juce::AudioBuffer<float> soloOut(2, solo.getNumSamples()), block(2, kBlockSize);
            const auto droneOut = render(*pd, droneEvents, seconds, [&](int b)
            {
                juce::MidiBuffer midi;
                for (const auto& e : soloEvents)
                {
                    const int pos = juce::roundToInt(e.seconds * kSampleRate) - b * kBlockSize;
                    if (pos >= 0 && pos < kBlockSize)
                        midi.addEvent(e.message, pos);
                }
                block.clear();
                ps->processBlock(block, midi);
                for (int ch = 0; ch < 2; ++ch)
                    soloOut.copyFrom(ch, b * kBlockSize, block, ch, 0, kBlockSize);
            });
            pass &= report("17b two instances with interleaved blocks are bit-exact", identical(drone, droneOut) && identical(solo, soloOut));
        }
        {
            auto pd = makeProcessor(false), ps = makeProcessor(false);
            juce::AudioBuffer<float> droneOut, soloOut;
            std::thread t1([&] { droneOut = render(*pd, droneEvents, seconds); });
            std::thread t2([&] { soloOut  = render(*ps, soloEvents, seconds); });
            t1.join();
            t2.join();
            pass &= report("17c two instances on parallel threads are bit-exact", identical(drone, droneOut) && identical(solo, soloOut));
        }
        return pass;
    }

    //==========================================================================
    // 18. Editor and reverb presets
    std::vector<float> parameterSnapshot(KhaenAudioProcessor& p)
    {
        std::vector<float> values;
        for (auto* param : p.getParameters())
            values.push_back(param->getValue());
        return values;
    }

    bool reverbMatchesPreset(KhaenAudioProcessor& p, int index)
    {
        ReverbEngine::Parameters rp;
        ReverbEngine::applyLaosPreset(index, rp);
        auto close = [&p](const char* id, float v) { return std::abs(getParam(p, id) - v) < 0.006f; };
        return close("reverbSize", rp.size) && close("reverbDecay", rp.decay) && close("reverbDamp", rp.damp)
            && close("reverbWidth", rp.width) && close("reverbMix", rp.mix);
    }

    bool testEditorAndReverb()
    {
        std::cout << "\n--- Test 18: Editor Lifecycle and Reverb Presets ---" << std::endl;
        bool pass = true;

        {
            auto p = makeProcessor(false);
            p->setCurrentProgram(3);
            setParam(*p, "reverbPreset", 2.0f);
            setParam(*p, "reverbMix", 0.05f);
            setParam(*p, "harmonShift", 5.0f);
            setParam(*p, "crystalPitch", -7.0f);

            const auto before = parameterSnapshot(*p);
            bool same = true;
            for (int i = 0; i < 3; ++i)
            {
                std::unique_ptr<juce::AudioProcessorEditor> editor(p->createEditor());
                same = same && parameterSnapshot(*p) == before;
                editor.reset();
                same = same && parameterSnapshot(*p) == before;
            }
            pass &= report("18a opening and closing the editor keeps every parameter (reverbMix 0.05)",
                           same && std::abs(getParam(*p, "reverbMix") - 0.05f) < 0.001f, "reverbMix " + num(getParam(*p, "reverbMix")));
        }
        {
            auto p = makeProcessor(false);
            bool ok = true;
            for (int i : { 1, 2, 3, 4, 0 })
            {
                setParam(*p, "reverbPreset", static_cast<float>(i));
                ok = ok && reverbMatchesPreset(*p, i);
            }
            pass &= report("18b reverb presets work without an editor", ok);
        }
        {
            // Host automation reaches the plugin on the audio thread
            auto p = makeProcessor(false);
            std::thread audio([&] { setParam(*p, "reverbPreset", 2.0f); render(*p, { { 0.0, on(60) } }, 0.1); });
            audio.join();
            p->getMidiCCManager().applyPendingChanges();
            pass &= report("18c reverb presets can be automated from the audio thread", reverbMatchesPreset(*p, 2));
        }
        {
            auto a = makeProcessor(false), b = makeProcessor(false);
            setParam(*a, "reverbPreset", 2.0f);
            setParam(*a, "reverbMix", 0.05f);
            juce::MemoryBlock state;
            a->getStateInformation(state);
            b->setStateInformation(state.getData(), static_cast<int>(state.getSize()));
            b->getMidiCCManager().applyPendingChanges();
            pass &= report("18d restoring a project keeps the edited reverb", parameterSnapshot(*a) == parameterSnapshot(*b)
                           && std::abs(getParam(*b, "reverbMix") - 0.05f) < 0.001f, "reverbMix " + num(getParam(*b, "reverbMix")));
        }
        return pass;
    }

    //==========================================================================
    // 19. Active preset persistence
    bool testPresetPersistence()
    {
        std::cout << "\n--- Test 19: Active Preset Persistence ---" << std::endl;
        bool restored = true, edited = true, shown = true;

        for (int i = 0; i < 10; ++i)
        {
            KhaenAudioProcessor a, b;
            a.setCurrentProgram(i);
            setParam(a, "boreDiameter", 25.0f); // user edit on top of the preset
            juce::MemoryBlock state;
            a.getStateInformation(state);
            b.setStateInformation(state.getData(), static_cast<int>(state.getSize()));

            restored = restored && b.getCurrentProgram() == i && b.getProgramName(b.getCurrentProgram()) == a.getProgramName(i);
            edited   = edited && std::abs(getParam(b, "boreDiameter") - 25.0f) < 0.11f;

            std::unique_ptr<juce::AudioProcessorEditor> editor(b.createEditor());
            for (auto* child : editor->getChildren())
                if (auto* box = dynamic_cast<juce::ComboBox*>(child))
                    if (box->getNumItems() == 10)
                        shown = shown && box->getSelectedItemIndex() == i;
        }
        bool pass = report("19a the preset index and name survive save and reload", restored);
        pass &= report("19b edits made on top of the preset survive too", edited);
        pass &= report("19c the editor shows the restored preset", shown);
        return pass;
    }

    //==========================================================================
    // 20. Pitch bend
    bool testPitchBend()
    {
        std::cout << "\n--- Test 20: Pitch Bend Ranges ---" << std::endl;
        bool pass = true;

        auto bendSemitones = [](KhaenAudioProcessor& p, int channel, int note, int wheel)
        {
            const auto out = render(p, { { 0.0, juce::MidiMessage::pitchWheel(channel, 8192) }, { 0.0, on(note, 100, channel) },
                                         { 0.3, juce::MidiMessage::pitchWheel(channel, wheel) }, { 0.7, off(note, channel) } }, 1.0);
            const double before = measureHz(out, 0.15), after = measureHz(out, 0.5);
            return before > 0.0 && after > 0.0 ? 12.0 * std::log2(after / before) : 999.0;
        };
        auto check = [&pass](const juce::String& name, double measured, double expected)
        {
            pass &= report(name, std::abs(measured - expected) < 0.25, "measured " + num(measured) + " st");
        };

        {
            auto p = makeProcessor(true);
            check("20a standard MIDI, wheel up: +2 st", bendSemitones(*p, 1, 60, 16383), 2.0);
            check("20b standard MIDI, wheel down: -2 st", bendSemitones(*p, 1, 60, 0), -2.0);
            setParam(*p, "pitchBendRange", 12.0f);
            check("20c the standard range is configurable: +12 st", bendSemitones(*p, 1, 60, 16383), 12.0);
        }
        {
            auto p = makeProcessor(true);
            const auto out = render(*p, { { 0.0, on(48) }, { 0.0, on(55) }, { 0.1, juce::MidiMessage::pitchWheel(1, 16383) } }, 0.8);
            const float low = toneDb(out, 0.25, 0.75, noteHz(50)) - toneDb(out, 0.25, 0.75, noteHz(48));
            const float high = toneDb(out, 0.25, 0.75, noteHz(57)) - toneDb(out, 0.25, 0.75, noteHz(55));
            pass &= report("20d standard MIDI bends the whole chord", low > 15.0f && high > 15.0f, num(low) + " / " + num(high) + " dB");
        }
        {
            auto p = makeProcessor(true);
            juce::AudioBuffer<float> block(2, kBlockSize);
            auto mcm = juce::MPEMessages::setLowerZone(15);
            p->processBlock(block, mcm);
            check("20e MPE zone, member channel up: +48 st", bendSemitones(*p, 2, 36, 16383), 48.0);
            check("20f MPE zone, member channel down: -48 st", bendSemitones(*p, 3, 84, 0), -48.0);

            p->prepareToPlay(kSampleRate, kBlockSize);
            check("20g the MPE zone survives prepareToPlay", bendSemitones(*p, 2, 36, 16383), 48.0);

            auto offMessage = juce::MPEMessages::clearAllZones();
            p->processBlock(block, offMessage);
            check("20h back to standard MIDI: +2 st", bendSemitones(*p, 2, 60, 16383), 2.0);
        }
        return pass;
    }

    //==========================================================================
    // 23. Pedals and per-note expression
    bool testExpression()
    {
        std::cout << "\n--- Test 23: Pedals and MPE Expression ---" << std::endl;
        bool pass = true;
        constexpr float kSilenceDb = -80.0f;

        {
            auto p = makeProcessor(true);
            const auto out = render(*p, { { 0.0, on(60) }, { 0.1, cc(64, 127) }, { 0.2, off(60) }, { 0.8, cc(64, 0) } }, 1.5);
            pass &= report("23a the sustain pedal holds a note until it is lifted", rmsDb(out, 0.5, 0.8) > -40.0f && rmsDb(out, 1.1, 1.5) < kSilenceDb);
        }
        {
            auto p = makeProcessor(true);
            const auto out = render(*p, { { 0.0, on(48) }, { 0.1, cc(66, 127) }, { 0.2, on(55) }, { 0.3, off(48) }, { 0.3, off(55) }, { 1.2, cc(66, 0) } }, 1.8);
            const float latched = toneDb(out, 0.6, 1.1, noteHz(48)), notLatched = toneDb(out, 0.6, 1.1, noteHz(55));
            pass &= report("23b sostenuto holds only the notes already down", latched > -50.0f && notLatched < latched - 40.0f && rmsDb(out, 1.5, 1.8) < kSilenceDb,
                           num(latched) + " / " + num(notLatched) + " dBFS");
        }
        {
            auto p = makeProcessor(true);
            juce::AudioBuffer<float> block(2, kBlockSize);
            auto mcm = juce::MPEMessages::setLowerZone(15);
            p->processBlock(block, mcm);

            // Channel 2 bends by +2 of its 48 semitones, channel 3 stays still
            const int twoSemitones = 8192 + juce::roundToInt(8191.0 * 2.0 / 48.0);
            auto out = render(*p, { { 0.0, on(48, 100, 2) }, { 0.0, on(55, 100, 3) }, { 0.1, juce::MidiMessage::pitchWheel(2, twoSemitones) } }, 0.8);
            const float bent = toneDb(out, 0.25, 0.75, noteHz(50)) - toneDb(out, 0.25, 0.75, noteHz(48));
            const float still = toneDb(out, 0.25, 0.75, noteHz(55)) - toneDb(out, 0.25, 0.75, noteHz(57));
            pass &= report("23c MPE bends each note on its own", bent > 15.0f && still > 15.0f, num(bent) + " / " + num(still) + " dB");

            // The master channel moves the whole zone by its own +/-2 semitones
            out = render(*p, { { 0.0, juce::MidiMessage::pitchWheel(2, 8192) }, { 0.1, juce::MidiMessage::pitchWheel(1, 16383) } }, 0.8);
            const float low = toneDb(out, 0.25, 0.75, noteHz(50)) - toneDb(out, 0.25, 0.75, noteHz(48));
            const float high = toneDb(out, 0.25, 0.75, noteHz(57)) - toneDb(out, 0.25, 0.75, noteHz(55));
            pass &= report("23d the MPE master channel bends the whole zone by 2 st", low > 15.0f && high > 15.0f, num(low) + " / " + num(high) + " dB");
        }
        {
            auto p = makeProcessor(true);
            const auto out = render(*p, { { 0.0, on(60, 100) }, { 0.5, juce::MidiMessage::channelPressureChange(1, 10) } }, 1.0);
            const float drop = rmsDb(out, 0.3, 0.5) - rmsDb(out, 0.8, 1.0);
            pass &= report("23e channel pressure controls the breath", drop > 3.0f, "drop " + num(drop) + " dB");
        }
        return pass;
    }

    //==========================================================================
    // 21. Gain staging and limiter
    bool testGainAndLimiter()
    {
        std::cout << "\n--- Test 21: Gain Staging and Output Limiter ---" << std::endl;
        bool pass = true;
        const std::vector<std::vector<int>> chords { { 57, 60, 64, 69, 72, 76 }, { 48, 55, 60, 64, 67, 72 }, { 55, 59, 62, 67, 71, 74 }, { 60, 64, 67, 72, 76, 79 } };

        struct Levels { float pre = -200.0f, out = -200.0f, gr = 0.0f; };
        auto play = [](KhaenAudioProcessor& p, const std::vector<int>& notes, int velocity, double seconds)
        {
            std::vector<Event> ev;
            for (int n : notes)
                ev.push_back({ 0.0, on(n, velocity) });
            Levels l;
            const auto out = render(p, ev, seconds, [&](int)
            {
                l.pre = juce::jmax(l.pre, p.getPreLimiterPeakDb());
                l.gr  = juce::jmax(l.gr, p.getGainReductionDb());
            });
            l.out = peakDb(out);
            return l;
        };

        double sum = 0.0;
        bool each = true;
        for (const auto& chord : chords)
        {
            const auto l = play(*makeProcessor(false), chord, 127, 1.0);
            sum += l.pre;
            each = each && l.pre > -5.0f && l.pre < -1.0f;
            std::cout << "    chord from " << chord.front() << ": pre-limiter " << l.pre << " dBFS, output " << l.out << " dBFS, GR " << l.gr << " dB" << std::endl;
        }
        const double mean = sum / static_cast<double>(chords.size());
        pass &= report("21a six notes at velocity 127 peak around -3 dBFS before the limiter", each && std::abs(mean + 3.0) < 1.0, "mean " + num(mean) + " dBFS");

        {
            const auto quiet = play(*makeProcessor(false), { 60 }, 80, 0.5);
            pass &= report("21b a single note leaves the limiter idle", quiet.gr == 0.0f && quiet.out > -30.0f, "output " + num(quiet.out) + " dBFS, GR " + num(quiet.gr) + " dB");
        }
        {
            std::vector<int> cluster;
            for (int i = 0; i < 16; ++i)
                cluster.push_back(48 + 2 * i);

            float worst = -200.0f, maxGr = 0.0f;
            std::vector<Levels> results(10);
            std::vector<std::thread> workers;
            std::vector<std::unique_ptr<KhaenAudioProcessor>> procs;
            for (int preset = 0; preset < 10; ++preset)
            {
                procs.push_back(makeProcessor(false));
                procs.back()->setCurrentProgram(preset);
                setParam(*procs.back(), "masterVolume", 6.0f);
            }
            for (int w = 0; w < 4; ++w)
                workers.emplace_back([&, w] { for (int i = w; i < 10; i += 4) results[static_cast<size_t>(i)] = play(*procs[static_cast<size_t>(i)], cluster, 127, 0.6); });
            for (auto& t : workers)
                t.join();
            for (const auto& l : results)
            {
                worst = juce::jmax(worst, l.out);
                maxGr = juce::jmax(maxGr, l.gr);
            }
            pass &= report("21c output never exceeds -0.2 dBFS (16 notes, +6 dB, 10 presets)", worst <= -0.2f && worst > -6.0f, "highest peak " + num(worst) + " dBFS");
            pass &= report("21d gain reduction is reported while limiting", maxGr > 0.5f, "maximum GR " + num(maxGr) + " dB");
        }
        return pass;
    }

    //==========================================================================
    // 22. Heap and locks on the audio thread
    bool testRealtimeSafety()
    {
        std::cout << "\n--- Test 22: No Heap or Locks in processBlock ---" << std::endl;
        if (! RealtimeAudit::isWorking())
        {
           #if defined(_WIN32) && defined(NDEBUG)
            return report("22 real-time audit", false, "the hooks do not work in this build");
           #else
            std::cout << "  [SKIP] this build cannot be audited (needs Windows Release)" << std::endl;
            return true;
           #endif
        }

        auto p = makeProcessor(false);
        p->setCurrentProgram(1); // every effect active
        auto& mgr = p->getMidiCCManager();
        mgr.applyStandardMidiCC();
        juce::AudioBuffer<float> block(2, kBlockSize);

        auto audit = [&](const juce::String& name, const juce::MidiBuffer& source, int extraBlocks = 0)
        {
            juce::MidiBuffer midi(source), empty;
            RealtimeAudit::Counts total;
            for (int b = 0; b <= extraBlocks; ++b)
            {
                RealtimeAudit::begin();
                p->processBlock(block, b == 0 ? midi : empty);
                const auto c = RealtimeAudit::end();
                total.heapOps += c.heapOps;
                total.locks   += c.locks;
            }
            return report("22 " + name, total.heapOps == 0 && total.locks == 0,
                          juce::String(total.heapOps) + " heap operations, " + juce::String(total.locks) + " locks");
        };
        auto buffer = [](std::initializer_list<juce::MidiMessage> messages)
        {
            juce::MidiBuffer b;
            int pos = 0;
            for (const auto& m : messages)
                b.addEvent(m, juce::jmin(kBlockSize - 1, 5 * pos++));
            return b;
        };

        bool pass = audit("idle block", {});
        pass &= audit("notes and keyswitches", buffer({ on(48), on(60), on(26), on(64), off(60), on(24), off(48) }), 20);

        juce::MidiBuffer many;
        for (int i = 0; i < 40; ++i)
            many.addEvent(on(40 + i), i);
        pass &= audit("40 notes with voice stealing", many, 4);
        pass &= audit("pitch bend, pressure and pedal", buffer({ juce::MidiMessage::pitchWheel(1, 12000), juce::MidiMessage::channelPressureChange(1, 90), cc(64, 127), off(79), cc(64, 0) }), 4);
        pass &= audit("mapped controllers", buffer({ cc(11, 90), cc(91, 30), cc(74, 64), cc(93, 10) }), 2);

        mgr.startLearning("reverbDecay");
        pass &= audit("MIDI Learn capture", buffer({ cc(44, 80), cc(44, 90) }), 2);

        const juce::uint8 sysex[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
        pass &= audit("SysEx", buffer({ juce::MidiMessage::createSysExMessage(sysex, static_cast<int>(sizeof(sysex))) }));
        pass &= audit("MPE configuration", juce::MPEMessages::setLowerZone(15));
        pass &= audit("MPE notes", buffer({ on(60, 100, 2), juce::MidiMessage::pitchWheel(2, 9000), off(60, 2) }), 2);
        pass &= audit("All Notes Off and All Sound Off", buffer({ cc(123, 0), cc(120, 0) }), 100);

        mgr.applyPendingChanges();
        pass &= report("22 MIDI Learn result reaches the mapping table", mgr.getCCForParam("reverbDecay") == 44 && ! mgr.isLearning());
        return pass;
    }
}

bool runPhase1Tests(const juce::String& only)
{
    struct { const char* name; bool (*run)(); } tests[] = {
        { "hanging",   testHangingNotes },
        { "stealing",  testVoiceStealing },
        { "isolation", testInstanceIsolation },
        { "editor",    testEditorAndReverb },
        { "presets",   testPresetPersistence },
        { "pitchbend", testPitchBend },
        { "expression", testExpression },
        { "gain",      testGainAndLimiter },
        { "realtime",  testRealtimeSafety },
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
