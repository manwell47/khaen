# Changelog

All notable changes to **Khaen** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and this project
adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

---

## [1.1.0] — 2026-12-29

A new version of the sound engine and of the window. In short:

- **Reliable**: no more hanging notes, lost voices, or instances affecting each other.
- **Light**: about 20 times less CPU, with no memory allocation or locks on the audio thread.
- **Honest controls**: every knob now has an audible effect, checked by a test.
- **New window**: vector, resizable and with the correct Lao name, ແຄນ.
- **New license**: GNU AGPL-3.0, as JUCE 8 requires without a commercial license.

Projects saved with 1.0.1 keep their parameter values, but they will sound different: the timbre, the levels and the
pitch bend range have changed.

### Fixed

- Notes no longer hang when a keyswitch (C1-B1) arrives while they are being released.
  CC 123 always stops every note and lets the effect tails decay; CC 120 cuts the tails too.
- Voices are no longer lost each time the host restarts audio; before, the plugin ended up silent.
- The 17th note now sounds: it takes over the oldest voice after a 4 ms fade-out.
- Two instances no longer affect each other's breathing.
- Opening the editor no longer changes the reverb, and reverb presets work with the editor closed.
- The active preset is saved and restored with the project.
- Switches such as the effect bypasses always report on or off to the host, also after reopening a project.
- No memory allocation or locks in audio and MIDI processing, MIDI Learn included.
- Low velocities are now soft: velocity 1 used to play almost as loud as 100.
- Breath Speed, Lip Damping, Bore Reflection, the Resonance macro and the delay's HF Damping and
  Ping-Pong had no audible effect, or almost none. They work now.
- Crystallizer: Reverse Echo keeps the original pitch, and Pitch Feedback really feeds the shifted
  sound back into its delay.
- A tapped tempo is no longer overwritten by the host tempo, and presets keep their delay times.
- The automatic drone no longer starts with intervals such as B-C.

### Changed

- New plugin window, drawn entirely with vectors: resizable from 75 % to 150 %, with bamboo pipes that
  show the sounding and waxed notes, a stereo peak meter and a limiter light. Every parameter has a control.
- Knobs: `Shift` for fine adjustment, double-click to reset, and a bubble with the value and its unit.
- The pitch wheel now bends the whole chord by ±2 semitones (new `pitchBendRange` parameter,
  1 to 48). ±48 semitones applies only to MPE controllers that announce themselves as such.
- Levels recalibrated: the instrument is quieter than 1.0.1, chords most of all.
- The sound engine uses about 20 times less CPU: 16 voices went from 78 % to 3.4 % of one core at
  48 kHz, and from 155 % to 6.7 % at 96 kHz, on the development machine.
- Blowing harder adds a light asymmetric saturation, and held notes swell by about 2 dB.
- Delay Sync is off by default.
- The project's license is now the GNU AGPL-3.0 instead of MIT, to match JUCE 8 in the distributed binaries.
- Release builds link the MSVC runtime statically and no longer need the Visual C++ Redistributable.
- The README describes the engine as it is: additive synthesis with saturation, pipe resonances and formant filters.

### Added

- Output peak limiter with a -0.3 dBFS ceiling.
- The 10 factory presets are exposed to the host as programs.
- `THIRD_PARTY_LICENSES.md`, with the notices of JUCE, the libraries inside it and the Noto fonts.
- Drone selector: Off, Auto or Wax (Latch). Wax memorises up to two notes and sounds them only while there is air (keys, sustain pedal or CC 2); *Clear* removes them.

### Removed

- The four visualizer modes and the background picture, replaced by the new window.
- Auto-Riff. Projects that automated it lose only that automation.

---

## [1.0.1] — 2026-11-08

Stability release. Fixes a hard crash on the first played note for users whose CPU does not
implement AVX2, plus two latent audio-thread hazards found while investigating it.

### Fixed

- **Host crash on the first note on CPUs without AVX2** — `STATUS_ILLEGAL_INSTRUCTION`
  (`0xC000001D`). The distributed binaries were compiled with `/arch:AVX2`, so every build
  contained unconditional AVX2 instructions (`vpaddd ymm`, `vpmulld`, `vpbroadcastd ymm`,
  `vzeroupper`). On Intel CPUs older than Haswell, AMD CPUs older than Excavator, and most
  Atom / Celeron / Pentium parts, the plugin editor opened normally but the host died the first
  time DSP code ran — i.e. exactly on the first note. Release builds now target the x86-64
  baseline (SSE2). `/arch:AVX2` and `-march=native` are gated behind the opt-in
  `KHAEN_NATIVE_OPT` CMake option, which is `OFF` by default and must never be enabled for a
  distributed build.
- **Infinite loop in the respiratory phase wrap** (`FreeReedModel::processSample`). The lung
  phase was wrapped with `while (diff < -pi) diff += twoPi;`, which never terminates when `diff`
  is `±inf` (`inf + twoPi == inf`), hanging the audio thread forever the moment a note started.
  Replaced with a bounded `wrapPi()` helper that also absorbs `NaN` and `inf`.
- **Out-of-bounds read in the granular pitch shifter** (`GranularCrystallizer::pitchShift`). A
  non-finite read position became a negative index after the `int` cast. The position is now
  validated and must be wrapped into the circular buffer before indexing.

### Added

- **Test 14 — Host configuration robustness** (`Tests/DspTest.cpp`): renders every factory preset
  at 44.1 / 48 / 96 / 192 kHz, with block sizes of 64 / 512 / 2048 samples, in mono and stereo,
  failing on any non-finite output sample or on a block taking longer than 2000 ms (hang
  detector). This is the regression guard for the class of bugs fixed above.
- **"CPU Compatibility" section in the README**, documenting the illegal-instruction failure
  mode, the affected CPU families and the `KHAEN_NATIVE_OPT` policy.
- This changelog.

### Changed

- Project version bumped to **1.0.1** in `CMakeLists.txt`; the VST3 `moduleinfo.json` and the
  plugin version reported to hosts now read `1.0.1`.

### Checksums

- `Khaen_v1.0.1_Windows.zip` — SHA256 `f8e44a5dfa71271b933504e3fce5eb6cad5dcb0c7b54b1e10a9cb37b4ecf7766`

---

## [1.0.0] — initial release

First public release.

- 16-voice MPE polyphonic free-reed synthesizer: tongue articulations, continuous respiratory cycle
  (exhale / inhale), vocal-tract formants, chiff noise.
- Effects chain: Tape Delay → Harmonizer → Granular Crystallizer → Reverb engine with five Laos
  location presets.
- Spectral analyzer with **Aurora** RTA and 2D vector modes (Aero-Vectorial, Reed Matrix) plus a
  3D pipe/reed visualiser.
- HELP user-manual overlay, MIDI Learn / MIDI mapping dialog, factory preset manager.
- Formats: VST3, AU, Standalone (Windows builds published as a ready-to-run ZIP).
