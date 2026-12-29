#pragma once
#include <JuceHeader.h>

/** Every file produced by the tests lives here (%TEMP%/khaen_tests), never inside the repository. */
juce::File getTestOutputDir();

/** Phase 1 regression tests; pass a test name to run only that one. */
bool runPhase1Tests(const juce::String& only);

/** Phase 2 tests (DSP and controls); same convention. */
bool runPhase2Tests(const juce::String& only);

/** Phase 3 tests (user interface); same convention. */
bool runPhase3Tests(const juce::String& only);

/** Checks the CPU budget of 16 voices. Its figures only mean something with nothing else running. */
bool runCpuBenchmark();
