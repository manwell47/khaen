# 🎋 Khaen — Free-Reed Physical Modeling Synthesizer

> **Next-generation digital waveguide physical modeling synthesizer inspired by the traditional Lao & Isan bamboo mouth organ (*Khaen*).**  
> *Engineered in C++17 with JUCE 8 · Full MPE Polyphonic Expression · VST3 / AU / Standalone*

---

<p align="center">
  <a href="https://github.com/manwell47/khaen/releases/download/v1.0.1/Khaen_v1.0.1_Windows.zip">
    <img src="https://img.shields.io/badge/%F0%9F%93%A5%20Direct%20Download-Khaen.exe%20%2B%20VST3%20(.zip)-d4af37?style=for-the-badge" alt="Direct Download Zip" />
  </a>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/JUCE-8.0.4-orange.svg" alt="JUCE 8" />
  <img src="https://img.shields.io/badge/C%2B%2B-17-blue.svg" alt="C++17" />
  <img src="https://img.shields.io/badge/CMake-3.22%2B-blueviolet.svg" alt="CMake" />
  <img src="https://img.shields.io/badge/MIDI-MPE%20Polyphonic-success.svg" alt="MPE" />
  <img src="https://img.shields.io/badge/Formats-VST3%20%7C%20AU%20%7C%20Standalone-informational.svg" alt="Formats" />
  <img src="https://img.shields.io/badge/License-MIT-green.svg" alt="License" />
</p>

<p align="center">
  <img src="khaen_vst_gui.png" alt="Khaen VST3 Physical Model Synthesizer" width="90%" />
</p>

---

## ⚡ Direct 1-Click Download & Instant Try

> **No coding or build tools required for music producers and musicians!**

- 📦 **[Download Khaen v1.0.1 for Windows (.zip)](https://github.com/manwell47/khaen/releases/download/v1.0.1/Khaen_v1.0.1_Windows.zip)**: Click to download pre-compiled `Khaen.exe` (Standalone) and `Khaen.vst3` (DAW Plugin) ready to run instantly!
- **Release notes and downloads**: [GitHub Releases](https://github.com/manwell47/khaen/releases) | [CHANGELOG.md](CHANGELOG.md). This build is **v1.0.1**, which fixes the first-note crash on CPUs without AVX2 support.

---

## Table of Contents
- [Overview](#overview)
- [New Features & HELP User Manual Overlay](#new-features--help-user-manual-overlay)
- [Visualizer Vector Modes](#visualizer-vector-modes)
- [User Interface & Controls](#user-interface--controls)
- [Plugin Formats & DAW Integration](#plugin-formats--daw-integration)
- [DSP Physical Modeling Architecture](#dsp-physical-modeling-architecture)
- [Complete Parameter Reference Manual](#complete-parameter-reference-manual)
- [Building from Source](#building-from-source)
- [Built-in Presets](#built-in-presets)
- [Effects Processor Chain](#effects-processor-chain)
- [MPE Expression Mapping](#mpe-expression-mapping)
- [MIDI CC Mapping & MIDI Learn Matrix](#midi-cc-mapping--midi-learn-matrix)
- [Project Structure](#project-structure)
- [Scientific & Acoustic Foundations](#-scientific--acoustic-foundations)
- [License](#license)

---

## Overview

The **Khaen** (แคน / ଖେନ) is a traditional free-reed mouth organ of Lao origin, famed for its rich harmonic spectrum, continuous breath-driven drones, and microtonal vocal-like pitch glissandi. UNESCO has recognized the Khaen as Intangible Cultural Heritage of Humanity.

This plugin physical model simulates the hydrodynamics of free-reed brass tongues coupled to acoustic digital waveguides in real-time, delivering an organic, highly responsive virtual instrument for modern music production, film scoring, and sound design.

<p align="center">
  <img src="Breath of Laos.png" alt="Breath of Laos Resonator Model" width="60%" />
</p>

### Key Highlights
- **16-Voice MPE Polyphonic Engine**: Per-note continuous breath pressure modulation, polyphonic pitch glissando, and timbral slide response.
- **Advanced Physical Modeling DSP**: Additive reed synthesis with recursive quadrature oscillators, a light breath-dependent asymmetric saturation, and pipe resonance and vocal formant filters.
- **Integrated HELP Overlay & Manual**: In-plugin interactive user manual detailing Khaen acoustics, performance keyswitches, and full parameter reference guide.
- **Modern 2D Vector Visualizer Engine**: Four selectable 2D visualizer modes (**Aero-Vectorial**, **Reed Matrix**, **Aurora RTA**, and **3D Modal Waterfall**) with atmospheric *Breath of Laos* background image integration.
- **Dynamic Acoustic Resonators**: Morph between Bamboo, Aged Bamboo, Jade, Brass, Dark Wood, PVC, and Synthetic materials.
- **Studio-Grade FX Suite**: Tape delay with low/high motor flutter, Overlap-Add (OLA) pitch harmonizer, 3-mode granular crystallizer, and 5 Lao sacred location diffusion reverbs.

---

## New Features & HELP User Manual Overlay

Khaen includes an interactive **HELP User Manual & Instruction Guide Overlay** directly inside the GUI toolbar:

<p align="center">
  <img src="khaen_vst_help.png" alt="Khaen Integrated HELP User Manual Overlay" width="90%" />
</p>

Clicking the **"HELP"** button in the header toolbar opens an overlay with 4 navigable documentation sections:

1. **INTRODUCCION**: Cultural origin of the Khaen, free-reed acoustics, and physical modeling synthesis principles (IWK Vienna / MDW research).
2. **COMO USAR**: Performance guide, polyphony, continuous breath dynamics, performance keyswitches (`C1` Exhale / `D1` Inhale), the drone selector, and articulation modes.
3. **MANUAL PARAMETROS**: Complete detailed manual for every knob and control in the Macro, Physics, Vocal Tract, and Master sections.
4. **EFECTOS & VISUALIZADOR**: Technical manual for the Tape Delay, Harmonizer, Crystallizer, Laos Reverb, and 2D Vector Visualizer modes.

---

## Visualizer Vector Modes

The visualizer component features 4 high-performance 2D modes:

<p align="center">
  <img src="khaen_vst_aero_vectorial.png" alt="Aero-Vectorial Visualization Mode" width="85%" />
  <br><em>1. Aero-Vectorial Mode — 2D Bamboo Pipe Silhouettes with Breath Core Glow & Vertex Wobble Vibration</em>
</p>

<p align="center">
  <img src="khaen_vst_reed_matrix.png" alt="Reed Matrix Visualization Mode" width="85%" />
  <br><em>2. Reed Matrix Mode — 2D Isometric Windchest Rhombus Grid with Acoustic Pressure Halos & Tone Traces</em>
</p>

<p align="center">
  <img src="khaen_vst_aurora_rta.png" alt="Aurora RTA Mode" width="85%" />
  <br><em>3. Aurora RTA Mode — Continuous Real-Time Spectrogram with F1, F2, F3 Formant Tracking</em>
</p>

<p align="center">
  <img src="khaen_vst_2d_modal.png" alt="3D Modal Waterfall Mode" width="85%" />
  <br><em>4. 3D Modal Waterfall Mode — High-Resolution CQT Frequency Spectrum Depth Slices</em>
</p>

---

## Complete Parameter Reference Manual

### 1. Macro Controls (Left Side Panel)
- **AIR (`macroAir`)**: Master airflow pressure, breath velocity, and turbulence noise.
- **EMBOUCHURE (`macroEmbouchure`)**: Lip sealing and aperture ratio over the blowhole channel.
- **RESONANCE (`macroResonance`)**: Acoustic internal reflectivity factor of the bamboo resonator pipes.

### 2. Physical Model & Reed Physics (Right Side Panel)
- **STIFFNESS (`reedStiffness`, 0.00 - 1.00)**: Mechanical stiffness of the brass free-reed cantilever. Higher values produce brighter, sharper harmonics.
- **BORE DIAMETER (`boreDiameter`, 8.0 - 30.0 mm)**: Inner diameter of the bamboo resonator pipe. Modifies fundamental timbre, acoustic Q, and volume.
- **BREATH SPEED (`breathSpeed`, 0.20 - 3.00)**: Rate, in Hz, of the gentle breathing swell (about 2 dB) of held notes.
- **SUCTION BITE (`suctionBite`, 0.00 - 1.00)**: Transient pop intensity at the start of inhalation (suction cycle).
- **VOCAL TRACT (`vocalTract`, 0.00 - 1.00)**: Oral cavity formant filter modulation ([u] at 280 Hz to [i] at 2600 Hz).
- **TONGUE TIME (`tongueContact`, 10.0 - 100.0 ms)**: Contact damping duration during staccato and slap tongue articulations.
- **VELOCITY SENS (`velocitySens`, 0.00 - 1.00)**: Dynamic sensitivity to incoming MIDI note-on velocity.
- **MATERIAL (`material`)**: Selectable pipe material (Bamboo, Aged Bamboo, Jade, Brass, PVC, Dark Wood, Metal).
- **ARTICULATION (`articulation`)**: Playing style (Legato, Portato, Staccato, Slap Tongue).
- **LIP DAMPING (`lipDamping`)**: Tighter lips darken the reed. No knob in the plugin window yet; use the host's parameter list or the MIDI map.
- **BORE REFLECTION (`boreReflection`)**: Harder pipe walls make the pipe resonate more. No knob in the plugin window yet, as above.
- **DRONE (`droneMode`)**: `Off`, `Auto` or `Wax (Latch)`.
  - *Auto* starts the drone when two held notes are exactly 5, 7 or 12 semitones apart for at least 150 ms.
  - *Wax* memorises the first two notes held for at least 150 ms, like wax on the finger holes. They sound under the melody while there is air: any key down, the sustain pedal, or CC 2 / CC 11 at 10 or more. When the air stops they hang on for 400 ms and then release. They stay memorised for the next phrase until the mode changes.

### 3. Master Controls (Header)
- **MASTER VOLUME (`masterVolume`, -24.0 to +6.0 dB)**: Master output level. A peak limiter after it keeps the output at or below -0.3 dBFS.

### 4. MIDI Behaviour
- **PITCH BEND RANGE (`pitchBendRange`, 1 - 48 semitones, default 2)**: Range of the pitch wheel for standard MIDI controllers. It has no knob in the plugin window yet; change it from the host's parameter list.
- **MPE**: Turns on when the controller sends the MPE Configuration Message. Per-note bend is then ±48 semitones unless the controller sets another range.
- **Polyphony**: 16 voices. The next note takes over the oldest one after a 4 ms fade-out.
- **CC 123 (All Notes Off)**: Stops every note, drones included (waxed notes stay memorised). Delay, crystallizer and reverb tails decay naturally.
- **CC 120 (All Sound Off)**: Stops every note and also cuts the effect tails.
- **Delay tempo**: *Tap* sets the delay time from your taps and turns *Sync* off; *Sync* follows the host tempo.

---

## Plugin Formats & DAW Integration

Khaen is compiled natively across three major formats: **Standalone**, **VST3**, and **Audio Unit (AU)**.

```
                           ┌───────────────────────────────┐
                           │          KHAEN ENGINE         │
                           └───────────────┬───────────────┘
                                           │
         ┌─────────────────────────────────┼─────────────────────────────────┐
         ▼                                 ▼                                 ▼
┌──────────────────┐             ┌──────────────────┐             ┌──────────────────┐
│    STANDALONE    │             │      VST3        │             │ AUDIO UNIT (AU)  │
│  (.exe / .app)   │             │  (Cross-Platform)│             │  (macOS System)  │
│ ASIO / CoreAudio │             │DAWs / Pro Tools  │             │ Logic / GarageB. │
└──────────────────┘             └──────────────────┘             └──────────────────┘
```

---

## Building from Source

### Windows Build

`build.ps1` picks the newest installed Visual Studio (2026 or 2022) that your CMake supports:

```powershell
.\build.ps1          # Release build
.\build.ps1 -Test    # Release build, then run the test suite
```

Or use the presets in `CMakePresets.json` directly (`vs2026` needs CMake 4.2+; `vs2022` and
`ninja-msvc` are also available):

```powershell
cmake --preset vs2022
cmake --build --preset vs2022-release --parallel
ctest --preset vs2022-release
```

Build outputs, inside `build\<preset>\`:
- **VST3**: `Khaen_artefacts\Release\VST3\Khaen.vst3`
- **Standalone**: `Khaen_artefacts\Release\Standalone\Khaen.exe`
- **Tests**: `KhaenDspTest_artefacts\Release\KhaenDspTest.exe`

Release builds link the MSVC runtime statically, so they do not need the Visual C++
Redistributable. The tests write their PNG and WAV files to `khaen_tests` in the system
temporary folder.

### CPU Compatibility (read before publishing a build)

Release binaries target the plain x86-64 baseline (SSE2). Do **not** enable
`KHAEN_NATIVE_OPT` for anything you distribute:

```powershell
# LOCAL ONLY - emits AVX2 instructions. On a CPU without AVX2
# (Intel pre-Haswell, AMD pre-Excavator, many Atom / Celeron / Pentium parts)
# the host dies with STATUS_ILLEGAL_INSTRUCTION (0xC000001D) the first time a
# note is played, while the editor itself still opens normally.
cmake --preset vs2022 -DKHAEN_NATIVE_OPT=ON
```

---

## Project Structure

```
Khaen/
├── CMakeLists.txt              # JUCE 8 build configuration with embedded BinaryData
├── CMakePresets.json           # Visual Studio 2022 / 2026 and Ninja presets
├── Khaen_v1.0.1_Windows.zip    # Pre-compiled executable & VST3 package (Release v1.0.1)
├── README.md                   # Complete documentation & parameter manual
├── CHANGELOG.md                # Version history and release notes
│
├── Source/
│   ├── PluginProcessor.h/cpp   # Audio processor, APVTS parameter tree & MIDI dispatch
│   ├── PluginEditor.h/cpp      # Main GUI editor, vector look-and-feel & dialog manager
│   │
│   ├── DSP/
│   │   ├── FreeReedModel.h/cpp      # Additive reed, breath saturation, pipe resonance & formants
│   │   ├── KhaenVoice.h/cpp         # Polyphonic 16-voice MPE voice handler
│   │   ├── KhaenSynthesiser.h/cpp   # MIDI handling, MPE zones & 16-voice allocation
│   │   └── OutputLimiter.h          # Output peak limiter with gain reduction readout
│   │
│   ├── MIDI/
│   │   ├── MidiCCManager.h/cpp      # MIDI CC routing matrix, MIDI Learn & XML mapping state
│   │   └── RealtimeParameterBridge.h # Lock-free parameter changes from the audio thread
│   │
│   ├── FX/
│   │   ├── TapeDelay.h/cpp          # Tape delay with wow/flutter & saturation drive
│   │   ├── Harmonizer.h/cpp         # Real-time OLA pitch shifter & microtonal detune
│   │   ├── GranularCrystallizer.h/cpp # Multi-mode granular processor & glitch freeze
│   │   └── ReverbEngine.h/cpp       # Algorithmic stereo diffusion reverb (5 Sacred Spaces)
│   │
│   ├── Presets/
│   │   └── PresetManager.h/cpp      # 10 Factory presets & snapshot manager
│   │
│   └── UI/
│       ├── CustomKnob.h/cpp         # Vector copper rotary knobs with right-click MIDI Learn
│       ├── WaveVisualizer.h/cpp     # Real-time 2D vector visualizer (Aero-Vectorial, Reed Matrix, RTA, 3D Modal)
│       ├── HelpDialog.h/cpp         # Integrated HELP user manual overlay dialog
│       ├── MidiLed.h                # Responsive MIDI activity indicator & status LED
│       └── MidiMappingDialog.h/cpp  # Interactive MIDI CC matrix table & assignment dialog
│
└── Tests/
    ├── DspTest.cpp             # Tests 1-14: DSP, visualizer, MIDI CC & host configurations
    ├── Phase1Test.cpp          # Tests 15-23: voices, state, pitch bend, levels & real-time safety
    ├── Phase2Test.cpp          # Tests 24-31: velocity, controls, crystallizer, tempo & drone
    ├── CpuBenchmark.cpp        # CPU load with 16 voices at 48 and 96 kHz
    ├── TestHelpers.h           # Rendering and measuring helpers
    ├── RealtimeAudit.h/cpp     # Counts heap operations and locks during a test
    └── TestSuites.h            # Suite entry points
```

---

## 🔬 Scientific & Acoustic Foundations

The physical modeling implementation of Khaen is built directly upon peer-reviewed acoustic research on free-reed dynamics, woodwind articulation, and nonlinear collision mechanics:

1. **Pàmies-Vilà, M., Hofmann, A., & Chatziioannou, V. (2018)** — *Analysis of Articulation in Single-Reed Woodwind Instruments.* Frontiers in Psychology / MDW University of Music and Performing Arts Vienna.
2. **Chatziioannou, V. & van Walstijn, M. (2020)** — *Energy Conserving Formulation of Nonlinear Collisions with Application to Musical Instruments.* Journal of New Music Research.
3. **Cottingham, J. P., & Miller, R. D.** — *The Asian Free-Reed Mouth Organs: Acoustics of the Khaen, Sheng, and Sho.*

---

## License

This project is licensed under the **MIT License** — see the [LICENSE](LICENSE) file for details.

*Crafted with passion for physical modeling synthesis, acoustics research, and traditional Lao heritage.* 🎋
