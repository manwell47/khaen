# Khaen · ແຄນ

> A free-reed synthesizer inspired by the khaen (ແຄນ), the traditional bamboo mouth organ of Laos and Isan.
> Additive synthesis with formant filters, written in C++17 with JUCE 8. VST3 and Standalone.

<p>
  <img src="https://img.shields.io/badge/version-1.1.0-D9A441.svg" alt="Version 1.1.0" />
  <img src="https://img.shields.io/badge/JUCE-8.0.4-orange.svg" alt="JUCE 8.0.4" />
  <img src="https://img.shields.io/badge/C%2B%2B-17-blue.svg" alt="C++17" />
  <img src="https://img.shields.io/badge/license-AGPL--3.0-green.svg" alt="License: AGPL-3.0" />
</p>

<p align="center">
  <img src="docs/images/khaen_main.png" alt="Khaen plugin window: reed controls, bamboo pipes with sounding and waxed notes, and effects" width="960" />
</p>

---

## Contents

- [Download](#download)
- [Overview](#overview)
- [How the sound is made](#how-the-sound-is-made)
- [Plugin window](#plugin-window)
- [Parameters](#parameters)
- [Playing and MIDI](#playing-and-midi)
- [Factory presets](#factory-presets)
- [Building from source](#building-from-source)
- [Project structure](#project-structure)
- [License](#license)

---

## Download

The latest published package is **[v1.0.1 for Windows](https://github.com/manwell47/khaen/releases/tag/v1.0.1)**.
It has the previous sound engine and window. This document describes **v1.1.0**; until its package is
published, [build it from source](#building-from-source).

See [GitHub Releases](https://github.com/manwell47/khaen/releases) and the [CHANGELOG](CHANGELOG.md).

To install the plugin on Windows, copy the whole `Khaen.vst3` folder to `C:\Program Files\Common Files\VST3\`
and rescan the plugins in your DAW. The Standalone, `Khaen.exe`, runs from any folder.

---

## Overview

The **khaen** (ແຄນ) is a free-reed mouth organ. It usually has 14 or 16 bamboo pipes that go through a wooden
windchest, the *tao*. It sounds both when blowing and when drawing air, so it can hold a continuous drone under
the melody. UNESCO lists khaen music of the Lao people as Intangible Cultural Heritage of Humanity.

This plugin is a synthesizer: it does not play recordings, and it is not a physical simulation of the
instrument. It builds each note from harmonics and shapes them with resonance and formant filters.

- 16 voices, with pitch bend, pressure and slide per note for MPE controllers.
- Blown and drawn breath, four articulations and seven pipe materials.
- A drone that can start by itself or stay *waxed*, like the finger holes of a real khaen closed with wax.
- Tape delay, harmonizer, granular crystallizer and reverb, each with its own bypass.
- A limiter that keeps the output at or below -0.3 dBFS.
- A vector window that scales from 75 % to 150 %.

---

## How the sound is made

Each voice does the following ([`FreeReedModel`](Source/DSP/FreeReedModel.h)):

1. **Additive reed.** Up to 28 harmonics plus two quiet inharmonic modes. Each harmonic is obtained from the
   previous one with a rotation (a recursive quadrature oscillator), so none of them needs its own sine.
   Harmonics at or above 0.45 × the sample rate are not generated. Their levels depend on reed stiffness,
   velocity, lip damping and pipe diameter.
2. **Aerodynamic saturation.** A gentle, asymmetric waveshaper whose drive grows with the breath pressure, so
   blowing harder sounds richer and not just louder.
3. **Air.** Filtered noise, stronger when drawing, and a short pop at the start of the note.
4. **Resonances and formants.** Five peaking filters in series: windchest, body, bamboo pipe, reed and vocal
   tract. The pipe filter follows the material, diameter and wall reflection. The vocal tract moves the
   player's mouth from [u] to [i].

Slow movements (pitch, harmonic levels, filters and breathing) are updated every 32 samples and interpolated.

The voices then go through this chain:

```
16 voices → Tape Delay → Harmonizer → Crystallizer → Reverb → Master volume → Limiter
```

CPU load with 16 voices, as a percentage of one core on the development machine:

| | 48 kHz | 96 kHz |
|---|---|---|
| Sound engine only | 3.3 % | 6.7 % |
| Whole plugin, *Classic Khaen* | 4.0 % | 7.9 % |
| Whole plugin, *Breath of Laos* (every effect on) | 4.6 % | 9.3 % |

---

## Plugin window

- **Header**: preset selector, MIDI activity light, `MPE` / `MIDI` badge, MIDI Learn, MIDI map, help, master
  volume, stereo peak meter and limiter light (`GR`).
- **Left**: breath, pipe, drone and pitch bend. The *Timbre* tab holds the rest of the sound controls.
- **Centre**: one pipe for each semitone from C3 to C6, over the output waveform. Sounding notes light up in
  gold and waxed ones in vermilion.
- **Right**: crystallizer and tape delay, or the harmonizer in its own tab, with the reverb below.

Knobs: drag to turn, hold `Shift` for fine adjustment, double-click to reset, right-click for the MIDI menu.
Drag the lower right corner to resize the window (base size 960 × 560). The `?` button opens a short manual.

<p align="center">
  <img src="docs/images/khaen_timbre_harmonizer.png" alt="Khaen plugin window with the Timbre and Harmonizer tabs open" width="960" />
</p>

---

## Parameters

The name in brackets is the parameter identifier.

### Reed tab

| Control | Range | What it does |
|---|---|---|
| **Breath** (`blowPressure`) | 0 to 1 | Breath pressure: level and saturation |
| **Breath Speed** (`breathSpeed`) | 0.2 to 3 Hz | Rate of the slow swell of held notes, about 2 dB |
| **Resonance** (`macroResonance`) | 0 to 1 | Macro: pipe resonance and diameter |
| **Lip Damping** (`lipDamping`) | 0 to 1 | Tighter lips darken the reed |
| **Bore Reflection** (`boreReflection`) | 0.80 to 0.999 | Harder pipe walls make the pipe resonate more |
| **Drone** (`droneMode`) | Off, Auto, Wax | See [Drone](#drone) |
| **Pitch Bend** (`pitchBendRange`) | 1 to 48 semitones | Range of the pitch wheel; 2 by default |

### Timbre tab

| Control | Range | What it does |
|---|---|---|
| **Air** (`macroAir`) | 0 to 1 | Macro: adds to or takes from the breath pressure |
| **Embouchure** (`macroEmbouchure`) | 0 to 1 | Macro: adds to or takes from the reed stiffness |
| **Stiffness** (`reedStiffness`) | 0 to 1 | Brightness and buzz of the reed |
| **Bore Diameter** (`boreDiameter`) | 8 to 30 mm | Pipe resonance frequency and high-frequency losses |
| **Suction Bite** (`suctionBite`) | 0 to 1 | Character of the drawn breath: bite, noise and pitch scoop |
| **Vocal Tract** (`vocalTract`) | 0 to 1 | Mouth formant, from [u] (280 Hz) to [i] (2600 Hz) |
| **Tongue Time** (`tongueContact`) | 10 to 100 ms | Length of *Staccato* notes |
| **Velocity Sens** (`velocitySens`) | 0 to 1 | How much key velocity changes level and brightness |
| **Material** (`material`) | 7 options | Bamboo, Aged Bamboo, Jade, Brass, PVC, Dark Wood, Metal |
| **Articulation** (`articulation`) | 4 options | Legato, Portato, Staccato, Slap Tongue |

### Effects

- **Crystallizer** (`crystal…`): splits the sound into grains. *Reverse Echo* repeats them backwards, *Pitch
  Feedback* transposes them on every repeat, and *Freeze* loops one moment while *Hold* is on.
- **Tape Delay** (`delay…`): 10 to 2000 ms, with *Wow* and *Flutter*, saturation in the feedback, ping-pong and
  *HF Damp*, the highs lost in each repeat. *Sync* follows the host tempo; *Tap* sets the time by hand and turns
  *Sync* off.
- **Harmonizer** (`harmon…`): adds a copy transposed by up to ±24 semitones, with fine detune and stereo spread.
- **Reverb** (`reverb…`): an algorithmic reverb with modulated comb and all-pass filters. Its five presets are
  inspired by places in Laos (Wat Phu, Luang Prabang, Tham Kong Lor, That Luang and a Mekong grotto); they are
  settings of the five knobs, not recordings of those spaces. It needs a stereo output.
- **Master** (`masterVolume`): -24 to +6 dB, before the limiter.

---

## Playing and MIDI

### Drone

- **Auto**: hold two notes exactly 5, 7 or 12 semitones apart for at least 150 ms, and the breath stays on
  suction until you let go.
- **Wax**: the first two keys held for at least 150 ms are memorised. They sound under the melody while there is
  air: any key down, the sustain pedal, or a breath controller (CC 2 at 10 or more). When the air stops they hang
  on for 400 ms and then release. They stay memorised for the next phrase until you press *Clear* or change mode.

### Breath keys

The keys from C1 to B1 (MIDI notes 24 to 35) make no sound: they accent the notes being held. C1, E1, F#1, G1, G#1
and A#1 blow; the others draw.

### Controllers

| Message | Default action |
|---|---|
| CC 1 | Embouchure |
| CC 2 | Breath; also counts as air for the *Wax* drone |
| CC 11 | Air |
| CC 64, CC 66 | Sustain and sostenuto pedals |
| CC 71 | Stiffness |
| CC 73 | Bore Diameter |
| CC 74 | Resonance; also the slide of MPE controllers |
| CC 91, CC 93 | Reverb Mix, Tape Delay Mix |
| CC 120 | Stops every note and cuts the effect tails |
| CC 123 | Stops every note and lets the effect tails decay |

To change an assignment, press *MIDI Learn*, click a knob and move a controller. *Map* lists them all. They are
saved with the project.

### MPE and polyphony

- MPE turns on when the controller sends the MPE Configuration Message. Pressure drives the breath, slide the lips
  and mouth formant, and per-note bend reaches ±48 semitones unless the controller sets another range.
- After 16 voices, the next note takes over the oldest one with a 4 ms fade-out.

---

## Factory presets

Classic Khaen, Breath of Laos, Jade Reed, Copper Tongue, Ghost Pipe, Deep Resonance, Crystal Air, Storm Reed, Silk
Breath and Void Drone. They are also exposed to the host as programs.

---

## Building from source

You need CMake 3.22 or newer, Git, and Visual Studio 2022 or 2026 with the *Desktop development with C++* workload
(2026 needs CMake 4.2 or newer). CMake downloads JUCE 8.0.4 the first time.

```powershell
.\build.ps1          # Release build
.\build.ps1 -Test    # Release build, then the whole test suite
```

Or use the presets in `CMakePresets.json` (`vs2026`, `vs2022`, `ninja-msvc`):

```powershell
cmake --preset vs2022
cmake --build --preset vs2022-release --parallel
ctest --preset vs2022-release
```

Outputs, inside `build\<preset>\`:

- **VST3**: `Khaen_artefacts\Release\VST3\Khaen.vst3`
- **Standalone**: `Khaen_artefacts\Release\Standalone\Khaen.exe` (Windows audio drivers; ASIO is not included)
- **Tests**: `KhaenDspTest_artefacts\Release\KhaenDspTest.exe`; `KhaenDspTest benchmark` measures the CPU load

Release builds link the MSVC runtime statically, so they do not need the Visual C++ Redistributable. The tests write
their PNG and WAV files to `khaen_tests` in the system temporary folder.

The project also defines an Audio Unit target for macOS, but only the Windows builds are tested.

### CPU compatibility

Release binaries target plain x86-64 (SSE2). Never enable `KHAEN_NATIVE_OPT` in a build you distribute: it emits AVX2
instructions, and on a CPU without them the host crashes with `STATUS_ILLEGAL_INSTRUCTION` (0xC000001D) on the first
note.

### Validating with pluginval

[pluginval](https://github.com/Tracktion/pluginval) checks the VST3 as a host would. `Out-Host` makes PowerShell
wait for it and show its output:

```powershell
.\pluginval.exe --strictness-level 8 --validate "build\vs2026\Khaen_artefacts\Release\VST3\Khaen.vst3" | Out-Host
```

---

## Project structure

```
Khaen/
├── CMakeLists.txt, CMakePresets.json, build.ps1
├── Assets/Fonts/          # Noto Sans and Noto Sans Lao, embedded in the binaries
├── docs/                  # Work plan and images
├── Source/
│   ├── PluginProcessor    # Parameters, state, MIDI and audio chain
│   ├── PluginEditor       # Window layout, scaling and 30 Hz refresh
│   ├── DSP/
│   │   ├── FreeReedModel      # One voice: harmonics, saturation, noise and filters
│   │   ├── KhaenVoice         # Note expression and fade-outs
│   │   ├── KhaenSynthesiser   # 16 voices, MPE, pedals and drone
│   │   └── OutputLimiter.h    # Peak limiter with gain reduction readout
│   ├── FX/                # TapeDelay, Harmonizer, GranularCrystallizer, ReverbEngine
│   ├── MIDI/              # CC assignments, MIDI Learn and lock-free parameter changes
│   ├── Presets/           # Factory presets
│   └── UI/                # Theme, vector drawing, knobs, panels, pipes and dialogs
└── Tests/
    ├── DspTest.cpp            # Tests 1-14: DSP, MIDI CC and host configurations
    ├── Phase1Test.cpp         # Tests 15-23: voices, state, pitch bend, levels and real-time safety
    ├── Phase2Test.cpp         # Tests 24-32: velocity, controls, crystallizer, tempo and drone
    ├── Phase3Test.cpp         # Tests 33-41: plugin window, with PNG renders
    ├── CpuBenchmark.cpp       # CPU load with 16 voices at 48 and 96 kHz
    └── CheckVersion.ps1       # Version declared by the Windows binaries
```

`khaen_prototype.py` is an earlier, separate experiment in Python. The plugin does not use it.

---

## License

Copyright (C) 2026 manwell47

Khaen is free software under the **GNU Affero General Public License, version 3** (AGPL-3.0). See [LICENSE](LICENSE).
It comes with no warranty. The binaries link JUCE 8 under that same license, so anyone who distributes them, modified or
not, must also offer their complete source code under the AGPL-3.0.

Versions up to 1.0.1 were published with an MIT license notice for this project's own code.

Khaen includes JUCE 8 (AGPL-3.0) and the Noto Sans and Noto Sans Lao fonts (SIL OFL 1.1). Their notices, and those of the
libraries inside JUCE, are in [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md). Include that file and `LICENSE` with
every binary package.

VST is a registered trademark of Steinberg Media Technologies GmbH.
