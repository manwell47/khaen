---
paths:
  - "tests/**"
  - "Tests/**"
  - "CMakeLists.txt"
  - "CMakePresets.json"
  - "build.ps1"
  - "README.md"
---

# Reglas de Build, Tests y Verificación

## Sistema de build
- Compatibilidad automática con generadores de Visual Studio (2022 y 2026) o Ninja mediante `CMakePresets.json`; no fijar versiones obsoletas en `build.ps1`.
- En Windows Release, enlazar el runtime de C++ estáticamente (`MultiThreaded`) para no depender de Visual C++ Redistributable en el equipo destino.

## Estándares de tests
- **Aislamiento en disco:** cualquier WAV, PNG o log generado por tests debe ir a `std::filesystem::temp_directory_path() / "khaen_tests"`. Nunca escribir dentro del árbol del repositorio.
- **Sin falsos positivos por silencio:** cualquier test de audio/presets debe verificar `std::isfinite` y un nivel mínimo de señal (`RMS > -60 dBFS`), además de recorrer todos los presets reales (`getNumPrograms()`).
- **Benchmarks de CPU:** ejecutar siempre en una pasada aislada (sin paralelismo con otros tests) para mantener medidas fiables.
- **Inspección visual automatizada:** en la Fase 3, mantener un test auxiliar que renderice `PluginEditor` a PNG en la carpeta temporal a `75 %`, `100 %` y `150 %` para revisión visual rápida.
