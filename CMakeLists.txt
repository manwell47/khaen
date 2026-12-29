cmake_minimum_required(VERSION 3.22)

# Link the MSVC runtime statically in every distributable configuration, so the
# plugin does not need the Visual C++ Redistributable on the target machine.
# Must be set before any target (JUCE included) is created. Ignored by other compilers.
if(NOT DEFINED CMAKE_MSVC_RUNTIME_LIBRARY)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "$<IF:$<CONFIG:Debug>,MultiThreadedDebugDLL,MultiThreaded>")
endif()

project(Khaen VERSION 1.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/FS /utf-8)
endif()

# ─── Fetch JUCE 8 ──────────────────────────────────────────────────────────────
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        8.0.4
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# ─── Plugin Definition ─────────────────────────────────────────────────────────
juce_add_plugin(Khaen
    COMPANY_NAME                "KhaenAudio"
    COMPANY_WEBSITE             "https://khaenaudio.com"
    COMPANY_EMAIL               "dev@khaenaudio.com"
    BUNDLE_ID                   "com.khaenaudio.khaen"
    PLUGIN_MANUFACTURER_CODE    "KhAu"
    PLUGIN_CODE                 "Khen"
    FORMATS                     VST3 AU Standalone
    PRODUCT_NAME                "Khaen"
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    VST3_CATEGORIES             "Instrument" "Synth"
    AU_MAIN_TYPE                "kAudioUnitType_MusicDevice"
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CAN_REPLACE_VST2       FALSE
    DESCRIPTION                 "Khaen — Free Reed Additive Synthesizer"
    HARDENED_RUNTIME_ENABLED    TRUE
)

# JUCE writes the Windows version resource only if the file is missing, so in an existing build
# folder the binaries would keep the old number after a version change. Delete it to have it rewritten.
if(WIN32 AND NOT "${KHAEN_RESOURCE_VERSION}" STREQUAL "${PROJECT_VERSION}")
    get_target_property(khaen_generated_dir Khaen JUCE_GENERATED_SOURCES_DIRECTORY)
    file(REMOVE "${khaen_generated_dir}/Khaen_resources.rc")
    set(KHAEN_RESOURCE_VERSION "${PROJECT_VERSION}" CACHE INTERNAL "Version in Khaen_resources.rc")
endif()

# Generate JuceHeader.h for legacy includes
juce_generate_juce_header(Khaen)

# ─── Source Files ──────────────────────────────────────────────────────────────
target_sources(Khaen PRIVATE
    Source/PluginProcessor.cpp
    Source/PluginProcessor.h
    Source/PluginEditor.cpp
    Source/PluginEditor.h
    
    # UI
    Source/UI/KhaenTheme.h
    Source/UI/KhaenLookAndFeel.cpp
    Source/UI/KhaenLookAndFeel.h
    Source/UI/UiContext.h
    Source/UI/KhaenKnob.cpp
    Source/UI/KhaenKnob.h
    Source/UI/SegmentedChoice.h
    Source/UI/ParameterControls.h
    Source/UI/Meters.h
    Source/UI/HeaderBar.cpp
    Source/UI/HeaderBar.h
    Source/UI/ReedPanel.cpp
    Source/UI/ReedPanel.h
    Source/UI/PipeVisualizer.cpp
    Source/UI/PipeVisualizer.h
    Source/UI/FxPanel.cpp
    Source/UI/FxPanel.h
    Source/UI/MidiMappingDialog.cpp
    Source/UI/MidiMappingDialog.h
    Source/UI/HelpDialog.cpp
    Source/UI/HelpDialog.h

    # MIDI & Hardware Mapping
    Source/MIDI/MidiCCManager.cpp
    Source/MIDI/MidiCCManager.h
    Source/MIDI/RealtimeParameterBridge.h

    # DSP Engine
    Source/DSP/FreeReedModel.cpp
    Source/DSP/FreeReedModel.h
    Source/DSP/KhaenVoice.cpp
    Source/DSP/KhaenVoice.h
    Source/DSP/KhaenSynthesiser.cpp
    Source/DSP/KhaenSynthesiser.h
    Source/DSP/OutputLimiter.h

    # FX Chain
    Source/FX/TapeDelay.cpp
    Source/FX/TapeDelay.h
    Source/FX/Harmonizer.cpp
    Source/FX/Harmonizer.h
    Source/FX/GranularCrystallizer.cpp
    Source/FX/GranularCrystallizer.h
    Source/FX/ReverbEngine.cpp
    Source/FX/ReverbEngine.h

    # Presets
    Source/Presets/PresetManager.cpp
    Source/Presets/PresetManager.h
)

# ─── Compile Definitions ───────────────────────────────────────────────────────
target_compile_definitions(Khaen
    PUBLIC
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0
        JUCE_DISPLAY_SPLASH_SCREEN=0
        JUCE_REPORT_APP_USAGE=0
        JUCE_STRICT_REFCOUNTEDPOINTER=1
)

# ─── Compiler Optimizations ────────────────────────────────────────────────────
#
# IMPORTANT: distributed binaries must target the x86-64 baseline (SSE2).
# Emitting AVX / AVX2 (or -march=native) makes the plugin trap with
# STATUS_ILLEGAL_INSTRUCTION (0xC000001D) on CPUs that lack those extensions
# (Intel pre-Haswell, AMD pre-Excavator, many Atom / Celeron / Pentium parts).
# The host then dies the first time the DSP code runs, i.e. on the first note,
# while the editor still opens fine.
option(KHAEN_NATIVE_OPT
    "Generate host-CPU-specific code (AVX2 / -march=native). Local builds only, NEVER for release." OFF)

if(MSVC)
    # Not in Debug: with Ninja, /O2 clashes with the default /RTC1 (error D8016)
    target_compile_options(Khaen PRIVATE "$<$<NOT:$<CONFIG:Debug>>:/O2;/Oi;/Ot>" /fp:fast)
    if(KHAEN_NATIVE_OPT)
        target_compile_options(Khaen PRIVATE /arch:AVX2)
        message(STATUS "   WARNING: KHAEN_NATIVE_OPT=ON -> /arch:AVX2 (runs only on AVX2 CPUs)")
    endif()
else()
    target_compile_options(Khaen PRIVATE -O3 -ffast-math -funroll-loops)
    if(KHAEN_NATIVE_OPT)
        target_compile_options(Khaen PRIVATE -march=native)
        message(STATUS "   WARNING: KHAEN_NATIVE_OPT=ON -> -march=native (runs only on this CPU)")
    endif()
endif()

# ─── Include Directories ───────────────────────────────────────────────────────
target_include_directories(Khaen PRIVATE
    Source
    Source/DSP
    Source/FX
    Source/MIDI
    Source/Presets
    Source/UI
)

# ─── Binary Assets ─────────────────────────────────────────────────────────────
juce_add_binary_data(KhaenBinaryData
    SOURCES
        Assets/Fonts/NotoSans-Regular.ttf
        Assets/Fonts/NotoSans-Bold.ttf
        Assets/Fonts/NotoSansLao-Bold.ttf
        Assets/Fonts/OFL.txt
)

# ─── Link JUCE Modules ─────────────────────────────────────────────────────────
target_link_libraries(Khaen
    PRIVATE
        KhaenBinaryData
        juce::juce_audio_basics
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_plugin_client
        juce::juce_audio_processors
        juce::juce_audio_utils
        juce::juce_core
        juce::juce_data_structures
        juce::juce_dsp
        juce::juce_events
        juce::juce_graphics
        juce::juce_gui_basics
        juce::juce_gui_extra
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ─── macOS specific ────────────────────────────────────────────────────────────
if(APPLE)
    set_target_properties(Khaen PROPERTIES
        XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME YES
        XCODE_ATTRIBUTE_MACOSX_DEPLOYMENT_TARGET "12.0"
    )
endif()

# ─── DSP Test Executable ───────────────────────────────────────────────────────
juce_add_console_app(KhaenDspTest
    PRODUCT_NAME "KhaenDspTest"
)
juce_generate_juce_header(KhaenDspTest)
target_sources(KhaenDspTest PRIVATE
    Tests/DspTest.cpp
    Tests/Phase1Test.cpp
    Tests/Phase2Test.cpp
    Tests/Phase3Test.cpp
    Tests/CpuBenchmark.cpp
    Tests/RealtimeAudit.cpp
)
if(MSVC)
    target_compile_options(KhaenDspTest PRIVATE /FS)
endif()
target_include_directories(KhaenDspTest PRIVATE
    Source
    Source/DSP
    Source/FX
    Source/MIDI
    Source/Presets
    Source/UI
)
target_link_libraries(KhaenDspTest PRIVATE
    Khaen
    KhaenBinaryData
    juce::juce_audio_basics
    juce::juce_audio_devices
    juce::juce_audio_formats
    juce::juce_audio_processors
    juce::juce_audio_utils
    juce::juce_core
    juce::juce_data_structures
    juce::juce_dsp
    juce::juce_events
    juce::juce_graphics
    juce::juce_gui_basics
    juce::juce_gui_extra
)

enable_testing()
# Independent suites, one process each, so that CTest can run them in parallel.
# Only Khaen.benchmark measures CPU time: RUN_SERIAL keeps every other test out of its way.
add_test(NAME Khaen.core         COMMAND KhaenDspTest core)
set(KHAEN_TESTS Khaen.core)
foreach(suite hosts-fresh hosts-reused)
    foreach(shard RANGE 4)
        add_test(NAME Khaen.${suite}.${shard} COMMAND KhaenDspTest ${suite} ${shard}/5)
        list(APPEND KHAEN_TESTS Khaen.${suite}.${shard})
    endforeach()
endforeach()
foreach(name hanging stealing isolation editor presets pitchbend expression gain realtime)
    add_test(NAME Khaen.phase1.${name} COMMAND KhaenDspTest phase1 ${name})
    list(APPEND KHAEN_TESTS Khaen.phase1.${name})
endforeach()
foreach(name velocity saturation controls sweep reverse pitchfeedback tempo drone wax)
    add_test(NAME Khaen.phase2.${name} COMMAND KhaenDspTest phase2 ${name})
    list(APPEND KHAEN_TESTS Khaen.phase2.${name})
endforeach()
foreach(name lifecycle controls knobs layout sync midilearn meters fonts renders)
    add_test(NAME Khaen.phase3.${name} COMMAND KhaenDspTest phase3 ${name})
    list(APPEND KHAEN_TESTS Khaen.phase3.${name})
endforeach()
if(WIN32)
    add_test(NAME Khaen.version COMMAND powershell -NoProfile -ExecutionPolicy Bypass
        -File "${CMAKE_CURRENT_SOURCE_DIR}/Tests/CheckVersion.ps1"
        ${PROJECT_VERSION} "$<TARGET_FILE:Khaen_VST3>" "$<TARGET_FILE:Khaen_Standalone>")
    list(APPEND KHAEN_TESTS Khaen.version)
endif()
add_test(NAME Khaen.benchmark COMMAND KhaenDspTest benchmark)
list(APPEND KHAEN_TESTS Khaen.benchmark)
set_tests_properties(${KHAEN_TESTS} PROPERTIES TIMEOUT 300)
set_tests_properties(Khaen.benchmark PROPERTIES RUN_SERIAL TRUE)

# ─── Build summary ────────────────────────────────────────────────────────────
message(STATUS "")
message(STATUS "🎋 Khaen VST3 ${PROJECT_VERSION} — Build Configuration")
message(STATUS "   Generator  : ${CMAKE_GENERATOR}")
message(STATUS "   C++ Std    : ${CMAKE_CXX_STANDARD}")
message(STATUS "   Formats    : VST3, AU (macOS), Standalone")
message(STATUS "")
