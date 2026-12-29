---
paths:
  - "Source/DSP/**"
  - "Source/FX/**"
  - "Source/MIDI/**"
  - "Source/Presets/**"
  - "Source/*Processor*"
  - "Source/*Voice*"
---

# Reglas de DSP y Seguridad Real-Time

## Hilo de audio (`processBlock` y helpers)
- **Cero asignaciones dinámicas:** prohibido `new`, `std::vector::push_back`, `std::string` o contenedores dinámicos al procesar audio o MIDI. Usar estructuras preasignadas de tamaño fijo (`std::array`, `juce::AbstractFifo`).
- **Cero bloqueos:** prohibido `std::mutex` o `juce::CriticalSection` en el hilo de audio (incluido MIDI Learn). Usar `std::atomic` y colas lock-free.
- **Aislamiento total entre instancias:** prohibido guardar estado DSP, de respiración o buffers en variables `static` o globales. Todo estado pertenece a la instancia del `AudioProcessor` o de cada `Voice`.

## Gestión de voces, MIDI y estado
- **Transiciones deterministas:** un keyswitch (C1–B1) jamás puede reavivar una voz en estado `Release` o `Idle`.
- **All Notes Off / All Sound Off (estándar MIDI):** ninguno puede dejar notas colgadas, ni siquiera con pedales pulsados o dron activo.
  - **CC 123:** apaga todas las voces con su *release*; las colas de delay, crystallizer y reverb decaen solas.
  - **CC 120:** corta voces y colas de FX (fundido de pocos ms, sin clic).
  - Ambos silencian el dron `Wax` pero conservan las cañas enceradas; no vuelve a sonar hasta una nueva tecla o un nuevo soplo.
- **Reinicios de audio:** `prepareToPlay()` y `releaseResources()` deben limpiar todas las voces activas y colas internas sin perder voces en el `Synthesiser`.
- **Robo de voces:** `setNoteStealingEnabled(true)` activo, con fade-out corto (3–5 ms) para evitar clics a partir de la nota 17.
- **Pitch Bend:** ±2 semitonos por defecto en MIDI estándar (configurable); ±48 semitonos solo cuando el modo MPE esté activo.
- **Dron:** modo de 3 estados `Off | Auto | Wax (Latch)`.
  - **`Auto`:** disparar solo con distancia real `std::abs(noteA - noteB)` en `{5, 7, 12}` semitonos mantenidos `>= 150 ms` (nunca módulo 12 sin control de octava).
  - **`Wax`, captura:** máximo **2 notas enceradas**. Se memorizan las teclas pulsadas físicamente `>= 150 ms` (aunque la voz ya haya terminado, p. ej. en `Staccato` o `Slap Tongue`) mientras haya hueco libre; con 2 memorizadas, ninguna nota larga posterior se encera.
  - **`Wax`, acoplado al aire:** las cañas enceradas solo suenan con aire activo (alguna tecla pulsada, pedal CC 64 `>= 64`, o CC 2 `>= 10`). CC 11 **no** cuenta como aire: muchos DAW lo dejan fijo en 127. Al cesar el aire, puente (*hang*) de 400 ms y después *release* natural hasta el silencio. La memoria se conserva para la siguiente frase.
  - **`Wax`, limpieza:** la memoria se borra con `Clear Wax`, al cambiar de modo de dron y al reiniciar el audio (`prepareToPlay()` / `releaseResources()`). `Clear Wax` no vuelve a encerar las teclas que ya estaban pulsadas.
  - **UI:** notas enceradas y notas sonando se publican una vez por bloque como máscaras de bits atómicas (`isNoteWaxed()` / `isNoteSounding()`), sin locks.
- **Estado y presets:** toda lógica de presets (incluidos presets de reverb y nombre del preset activo) vive y se serializa en `PluginProcessor`, nunca en `PluginEditor`.

## Gain Staging y salida
- Calibrar ganancia por voz con compensación polifónica suave para que 6 notas a velocidad 127 ronden `-3 dBFS` antes del limitador.
- Implementar un limitador/soft-clipper real de seguridad a la salida con techo en `-0.3 dBFS` y exponer su reducción de ganancia (`GR`) vía `std::atomic<float>`.

## Presupuesto de CPU y DSP
- Objetivo: `< 15 %` de un núcleo @ 48 kHz (16 voces) y `< 35 %` @ 96 kHz.
- Prohibido calcular `std::sin`, `std::cos`, `std::pow` o `std::exp` por armónico en cada muestra dentro del bucle interno. Usar osciladores recursivos en cuadratura o tablas interpoladas, y actualizar modulaciones lentas a control rate (cada 32–64 muestras).
- Recortar armónicos cuando `k * f0 >= 0.45 * sampleRate`.
- **Decisiones de alcance DSP:** eliminar el código muerto de colisión Hunt-Crossley (usar saturación aerodinámica asimétrica ligera pre-formantes para sobre-soplo) y retirar `Auto-Riff` del APVTS y de la UI. Todo parámetro restante expuesto en el APVTS debe producir un cambio acústico verificable por test.
