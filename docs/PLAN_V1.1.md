# Plan de Remediación y Rediseño — Khaen v1.1

> Actualizar las casillas `[x]` al cerrar cada tarea con su test correspondiente en verde.

## Fase 0: Higiene, Build y Tests
- [x] Crear rama `refactor/v1.1-audit-remediation` y estructura `CLAUDE.md` + `.claude/rules/`
- [x] Eliminar copias obsoletas (`CustomKnob`, `WaveVisualizer`, `MidiLed`) e imágenes duplicadas
- [x] Migrar build a `CMakePresets.json` (VS 2022/2026) + runtime estático MSVC en Release
- [x] Mover todas las salidas PNG/WAV de tests a `std::filesystem::temp_directory_path() / "khaen_tests"`
- [x] Corregir `getNumPrograms()` para exponer los 10 presets y exigir `RMS > -60 dBFS` + `std::isfinite` en Test 14

> **Estado al cerrar la Fase 0:** la suite termina en rojo (código de salida 1) por un único fallo conocido, el Test 14c (corregido después, en la Fase 1).
> - 14a (10 programas expuestos al host): en verde.
> - 14b (instancia nueva por render, 10 presets × 24 configuraciones): 240/240 con señal finita y audible.
> - 14c (la misma instancia, con `prepareToPlay()` repetido): 234/240 renders en silencio. Reproduce el bug de pérdida de voces de la Fase 1. Cada `prepareToPlay()` con 3 notas sonando pierde 3 de las 16 voces, así que la instancia queda muda a partir del 7.º render. No se ha corregido aquí a propósito.

## Fase 1: Estabilidad Crítica y Real-Time (P0)
- [x] Fix notas colgadas tras keyswitch en release + All Notes Off / All Sound Off (`FreeReedModel.cpp:368`)
- [x] Fix pérdida de voces tras reinicios de `prepareToPlay` (`KhaenVoice.cpp:113`) — test en rojo ya disponible: 14c
- [x] Activar robo de voces con fade-out suave de 3–5 ms (nota 17+)
- [x] Eliminar variables `static` de respiración para aislar instancias (`FreeReedModel.h:192`)
- [x] Eliminar asignaciones dinámicas en MIDI y bloqueos en MIDI Learn en el hilo de audio
- [x] Evitar que `PluginEditor` sobrescriba reverb al abrirse (`PluginEditor.cpp:586`) y mover presets de reverb al `PluginProcessor`
- [x] Persistir nombre/índice del preset activo en `getStateInformation` / `setStateInformation`
- [x] Separar Pitch Bend: ±2 st (MIDI estándar, configurable) vs ±48 st (MPE) (`KhaenVoice.cpp:55`)
- [x] Recalibrar gain staging por voz + implementar limitador real de salida (-0.3 dBFS) con GR atómico

> **Estado al cerrar la Fase 1:** toda la suite en verde, incluido el Test 14c. Los tests nuevos son los 15–23 (`Tests/Phase1Test.cpp`).
> - `KhaenSynthesiser` ya no deriva de `juce::MPESynthesiser`, que toma un lock en cada bloque y reserva memoria por nota. Ahora es un gestor propio de 16 voces fijas.
> - El Test 22 cuenta las reservas de memoria y los locks dentro de `processBlock`: 0 y 0.
> - Pendiente para la Fase 3: `pitchBendRange` (1–48 st) y la reducción de ganancia del limitador todavía no tienen control ni medidor en la interfaz.
> - Pendiente para la Fase 4: escucha crítica y prueba en un DAW real. En esta fase solo hay verificación automática.

## Fase 2: DSP, Controles Muertos y Rendimiento (P1)
- [x] Optimizar `FreeReedModel.cpp:548`: bajar CPU de 16 voces @ 48 kHz de 74 % a < 15 % (y < 35 % @ 96 kHz)
- [x] Eliminar el código muerto de colisión no lineal de la lengua; sustituir carácter de sobre-soplo por saturación aerodinámica asimétrica ligera pre-formantes
- [x] Retirar `Auto-Riff` del APVTS y de la UI; cablear y verificar por test `Breath Speed`, `Lip Damping`, `Bore Reflection` y `HF Damping`
- [x] Fix Crystallizer `Reverse Echo` (500 Hz entrada -> 500 Hz salida, doble cabezal solapado con ventana Hann)
- [x] Fix Crystallizer `Pitch Feedback` (realimentación real limitada `< 0.95`)
- [x] Fix `Tap Tempo` y `Sync` (no sobrescribir BPM manual en el siguiente bloque; respetar tiempos de delay en presets)
- [x] Reescribir lógica de `Dron` con modo `Off / Auto / Wax (Latch)`: en `Auto`, disparar solo con `abs(noteA - noteB)` en `{5, 7, 12}` semitonos mantenidos `>= 150 ms`; en `Wax`, fijar notas retenidas como bordón continuo
- [x] Ajuste posterior de `Wax`: máximo 2 cañas enceradas, acopladas al soplo (*hang* de 400 ms y *release*), con `Clear Wax` y notas visibles para la UI (Test 32)
- [x] Ajustes de cierre de la Fase 1: curva de velocity (0.12–1.0) y CC 123 (las colas de FX decaen solas) frente a CC 120 (corta voces y colas)

> **Estado al cerrar la Fase 2:** toda la suite en verde. Los tests nuevos son los 24 y 26–31 (`Tests/Phase2Test.cpp`); el Test 15 se ajustó a la nueva regla de CC 123.
>
> CPU con 16 voces, en % de un núcleo (`KhaenDspTest benchmark`, ejecutado solo):
>
> | Medida | Antes 48 kHz | Después 48 kHz | Antes 96 kHz | Después 96 kHz |
> |---|---|---|---|---|
> | Solo el motor | 77.85 | 3.36 | 154.93 | 6.71 |
> | Plugin, Classic Khaen | 79.54 | 4.00 | 156.82 | 7.98 |
> | Plugin, Breath of Laos | 79.97 | 4.73 | 155.66 | 9.35 |
>
> - El Test 26f recorre todos los parámetros. Encontró otros dos sin efecto audible, también corregidos: la macro `Resonance` y el `Ping-Pong` del delay.
> - Pendiente para la Fase 3: `Lip Damping`, `Bore Reflection` y `HF Damping` funcionan, pero no tienen mando en la ventana (solo lista de parámetros del DAW y mapa MIDI).
> - Pendiente para la Fase 4: escucha crítica. El timbre cambia: los agudos a velocity baja son más oscuros y hay un vaivén de respiración de unos 2 dB.

## Fase 3: Rediseño Estético y UI Vectorial (P2)
- [x] Crear `KhaenTheme.h` y `KhaenLookAndFeel` 100 % vectorial + fuentes incrustadas en `BinaryData`
- [x] Corregir grafía a **ແຄນ** en UI, iconos y recursos (eliminar las variantes en alfabeto oriya y tailandés como nombre/marca)
- [x] Reconstruir layout `960 × 560` redimensionable (`75 %`–`150 %`): Header, Engine, Tubos de Bambú/Onda, FX
- [x] Implementar `KhaenKnob` unificado, medidor estéreo + LED de GR y bypass reales de FX
- [x] Generar renders PNG temporales a `75 %`, `100 %` y `150 %` + test de 20 ciclos abrir/cerrar sin fugas ni mutación de estado

> **Estado de la Fase 3:** implementada y con toda la suite en verde (tests 33–41, `Tests/Phase3Test.cpp`). Diseño aprobado por el usuario.
>
> - Los 49 parámetros tienen control en la ventana. Los que no caben en la vista principal están en las pestañas `Timbre` y `Harmonizer`.
> - Ajustes tras la revisión: `HF Damp` está en la tarjeta `Tape Delay`, donde actúa; ayuda en inglés; en `Wax`, CC 11 ya no cuenta como aire y la captura mide la tecla física, también en `Staccato` (Test 32q–v).
> - El Test 33 encontró una fuga real durante el desarrollo: las fuentes se creaban de nuevo con cada ventana (unos 1,7 MB por apertura). Ahora se crean una sola vez.
> - Pendiente para la Fase 4: capturas nuevas del `README.md` y grafía **ແຄນ** en su texto.

## Fase 4: Documentación, Licencia y Release Gate (P3)
- [x] Reescribir `README.md` describiendo el motor real (aditivo + formantes), actualizar capturas y corregir **ແຄນ**
- [x] Alinear `LICENSE` y avisos de distribución con JUCE 8 (AGPLv3)
- [x] Compilar la Release 1.1.0 sin dependencia de Visual C++ Redistributable, con suite completa y benchmark aislado en verde
- [x] Validar con `pluginval` nivel 8+ sin errores ni warnings en hilo de audio
- [x] Pruebas manuales en Cubase (3 instancias, 48/96 kHz, automatización, guardar/reabrir, render offline, escucha crítica)

> **Estado de la Fase 4:** cerrada. Suite completa: 40/40 en verde.
>
> - Pruebas manuales en Cubase Pro: satisfactorias según el usuario. Con 3 instancias a 96 kHz no hubo pérdidas de audio.
> - Exportación en tiempo real y offline (96 kHz, 9.3 s): misma duración, sin huecos ni clics detectados, y menos de 0.35 dB de diferencia por segundo. El rango exportado termina con notas sonando, así que esos archivos no sirven para comprobar las colas.
> - **Sin comprobar a mano:** la sensibilidad a la velocity, por el teclado MPK del usuario. Solo la cubre el Test 24.
> - `pluginval` 1.0.4: niveles 8 y 10 superados, con dos semillas cada uno. Omite el validador VST3 de Steinberg, que va aparte y no está configurado.
> - La primera pasada encontró un fallo: los 7 interruptores (bypass, Sync, Ping-Pong, Freeze) conservaban valores intermedios del host, como 0.83, al restaurar un proyecto. Corregido con `SwitchParameter` y vigilado por el Test 19d.
> - Licencia: GNU AGPL-3.0, con los avisos de JUCE, sus librerías internas y las fuentes Noto en `THIRD_PARTY_LICENSES.md`.
> - Versión 1.1.0. JUCE no rehacía el recurso de versión de Windows en una carpeta de build ya existente, y los binarios seguían declarando 1.0.1. Corregido en `CMakeLists.txt` y vigilado por el test `Khaen.version`.
> - CPU final con 16 voces, en % de un núcleo (`KhaenDspTest benchmark`, ejecutado solo): motor 3.32 a 48 kHz y 6.66 a 96 kHz; plugin con todos los efectos (Breath of Laos) 4.64 y 9.28.
> - Publicación (2026-12-29): `CHANGELOG.md` con fecha y descarga del `README.md` apuntando a la release `v1.1.0`, que hay que crear en GitHub tras el merge. El ZIP incluye `LICENSE` y `THIRD_PARTY_LICENSES.md`.
