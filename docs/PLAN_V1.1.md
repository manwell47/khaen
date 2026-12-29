# Plan de Remediación y Rediseño — Khaen v1.1

> Actualizar las casillas `[x]` al cerrar cada tarea con su test correspondiente en verde.

## Fase 0: Higiene, Build y Tests
- [x] Crear rama `refactor/v1.1-audit-remediation` y estructura `CLAUDE.md` + `.claude/rules/`
- [ ] Eliminar copias obsoletas (`CustomKnob`, `WaveVisualizer`, `MidiLed`) e imágenes duplicadas
- [ ] Migrar build a `CMakePresets.json` (VS 2022/2026) + runtime estático MSVC en Release
- [ ] Mover todas las salidas PNG/WAV de tests a `std::filesystem::temp_directory_path() / "khaen_tests"`
- [ ] Corregir `getNumPrograms()` para exponer los 10 presets y exigir `RMS > -60 dBFS` + `std::isfinite` en Test 14

## Fase 1: Estabilidad Crítica y Real-Time (P0)
- [ ] Fix notas colgadas tras keyswitch en release + All Notes Off / All Sound Off (`FreeReedModel.cpp:368`)
- [ ] Fix pérdida de voces tras reinicios de `prepareToPlay` (`KhaenVoice.cpp:113`)
- [ ] Activar robo de voces con fade-out suave de 3–5 ms (nota 17+)
- [ ] Eliminar variables `static` de respiración para aislar instancias (`FreeReedModel.h:192`)
- [ ] Eliminar asignaciones dinámicas en MIDI y bloqueos en MIDI Learn en el hilo de audio
- [ ] Evitar que `PluginEditor` sobrescriba reverb al abrirse (`PluginEditor.cpp:586`) y mover presets de reverb al `PluginProcessor`
- [ ] Persistir nombre/índice del preset activo en `getStateInformation` / `setStateInformation`
- [ ] Separar Pitch Bend: ±2 st (MIDI estándar, configurable) vs ±48 st (MPE) (`KhaenVoice.cpp:55`)
- [ ] Recalibrar gain staging por voz + implementar limitador real de salida (-0.3 dBFS) con GR atómico

## Fase 2: DSP, Controles Muertos y Rendimiento (P1)
- [ ] Optimizar `FreeReedModel.cpp:548`: bajar CPU de 16 voces @ 48 kHz de 74 % a < 15 % (y < 35 % @ 96 kHz)
- [ ] Eliminar código muerto de colisión Hunt-Crossley; sustituir carácter de sobre-soplo por saturación aerodinámica asimétrica ligera pre-formantes
- [ ] Retirar `Auto-Riff` del APVTS y de la UI; cablear y verificar por test `Breath Speed`, `Lip Damping`, `Bore Reflection` y `HF Damping`
- [ ] Fix Crystallizer `Reverse Echo` (500 Hz entrada -> 500 Hz salida, doble cabezal solapado con ventana Hann)
- [ ] Fix Crystallizer `Pitch Feedback` (realimentación real limitada `< 0.95`)
- [ ] Fix `Tap Tempo` y `Sync` (no sobrescribir BPM manual en el siguiente bloque; respetar tiempos de delay en presets)
- [ ] Reescribir lógica de `Dron` con modo `Off / Auto / Wax (Latch)`: en `Auto`, disparar solo con `abs(noteA - noteB)` en `{5, 7, 12}` semitonos mantenidos `>= 150 ms`; en `Wax`, fijar notas retenidas como bordón continuo

## Fase 3: Rediseño Estético y UI Vectorial (P2)
- [ ] Crear `KhaenTheme.h` y `KhaenLookAndFeel` 100 % vectorial + fuentes incrustadas en `BinaryData`
- [ ] Corregir grafía a **ແຄນ** en UI, iconos y recursos (eliminar las variantes oriya `ଖେନ` / `ଖେນ` y el tailandés `แคน` como nombre/marca)
- [ ] Reconstruir layout `960 × 560` redimensionable (`75 %`–`150 %`): Header, Engine, Tubos de Bambú/Onda, FX
- [ ] Implementar `KhaenKnob` unificado, medidor estéreo + LED de GR y bypass reales de FX
- [ ] Generar renders PNG temporales a `75 %`, `100 %` y `150 %` + test de 20 ciclos abrir/cerrar sin fugas ni mutación de estado

## Fase 4: Documentación, Licencia y Release Gate (P3)
- [ ] Reescribir `README.md` describiendo el motor real (aditivo + formantes), actualizar capturas y corregir **ແຄນ**
- [ ] Alinear `LICENSE` y avisos de distribución con JUCE 8 (AGPLv3)
- [ ] Validar con `pluginval` nivel 8+ sin errores ni warnings en hilo de audio
- [ ] Pruebas manuales en Cubase (3 instancias, 48/96 kHz, automatización, guardar/reabrir, render offline, escucha crítica)
