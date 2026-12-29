# Khaen — Instrumento Virtual VST3/Standalone (C++ / JUCE 8)

Instrumento virtual basado en el khaen tradicional de Laos (**ແຄນ**). Motor de síntesis aditiva con filtrado de formantes y modelado de resonancias de tubo/embocadura.

## Protocolo obligatorio de sesión
1. **Al iniciar cualquier sesión:** lee `docs/PLAN_V1.1.md` para comprobar la fase activa y los ítems pendientes `[ ]`.
2. **Alcance acotado:** trabaja únicamente en la fase solicitada por el usuario. No mezcles refactors ni cambios de fases futuras.
3. **TDD estricto:** antes de corregir cualquier bug o comportamiento, escribe primero el test que lo reproduce y verifica que falla en rojo.
4. **Cierre de fase:** ejecuta toda la suite de tests, verifica que `git status` no contiene artefactos generados (PNG/WAV/build), actualiza las casillas `[x]` en `docs/PLAN_V1.1.md` y crea un commit limpio.

## Invariantes del proyecto (nunca violar)
- **Grafía correcta:** el nombre en alfabeto lao es **ແຄນ**, siempre y únicamente. Jamás usar las variantes con caracteres oriya `ଖେନ` (oriya completo) ni `ଖେນ` (oriya con `ນ` lao final), ni el tailandés `แคน` como nombre o marca del instrumento.
- **Documentación honesta:** el `README.md` y los comentarios solo describen lo que existe y se ejecuta en el código. Prohibido documentar algoritmos no implementados (p. ej., guías de onda digitales, filtros Thiran o colisión Hunt-Crossley).
- **Licencia:** el proyecto enlaza JUCE 8 (AGPLv3 sin licencia comercial). Mantener coherencia legal entre código fuente, binarios distribuidos y `LICENSE`.
- **Repositorio limpio:** ningún test ni script puede sobrescribir imágenes, WAVs o archivos versionados dentro del repo.

## Reglas especializadas
Consulta `.claude/rules/` (se aplican según la ruta modificada):
- `.claude/rules/dsp-realtime.md` — Seguridad en hilo de audio, voces, DSP y presupuesto de CPU.
- `.claude/rules/ui-architecture.md` — Separación MVC, paleta, tipografía y componentes JUCE.
- `.claude/rules/testing-build.md` — Estándares de tests, benchmarks y sistema de build.
