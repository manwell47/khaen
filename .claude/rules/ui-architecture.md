---
paths:
  - "Source/UI/**"
  - "Source/*Editor*"
  - "Assets/**"
---

# Reglas de Arquitectura UI y Diseño Visual

## Separación estricta MVC (Processor vs Editor)
- **La UI nunca muta el estado al construirse:** abrir o cerrar `PluginEditor` jamás puede alterar ningún parámetro del APVTS ni sobrescribir valores cargados del proyecto.
- Al sincronizar `ComboBox`, `Slider` o `Button` manualmente en el editor, usar siempre `juce::dontSendNotification`.
- Usar exclusivamente `APVTS` attachments (`SliderAttachment`, `ButtonAttachment`, `ComboBoxAttachment`) para parámetros y un `juce::Timer` a `30 Hz` leyendo `std::atomic` / buffers lock-free para visualizadores y vúmetros.

## Sistema visual ("Bambú de Estudio")
- **100 % vectorial:** implementar `LookAndFeel_V4` personalizado. Sin dependencias de PNGs rasterizados que se pixelen en QHD/4K ni archivos duplicados en `Source/`.
- **Paleta fija (`KhaenTheme.h`):**
  - Fondo principal: `#171513` (ébano mate cálido)
  - Tarjetas / paneles: `#221F1C` con borde 1 px `#342F2A`
  - Acento primario: `#D9A441` (bambú dorado / latón)
  - Acento secundario: `#C84B31` (laca bermellón, reservado a clip/GR y estado activo de Dron/Wax)
  - Texto primario: `#F2ECE1` | Texto secundario: `#9C9387`
- **Tipografía y marca:**
  - Mostrar **KHAEN** junto a **ແຄນ** (lao). Nunca las variantes oriya `ଖେନ` / `ଖେນ` ni el tailandés `แคน`.
  - Incrustar las fuentes en `BinaryData` para consistencia entre sistemas operativos.
- **Layout y escalado:**
  - Ventana base `960 × 560 px`, redimensionable proporcionalmente (`75 %` a `150 %`) sin solapamientos.
  - Flujo izquierda -> derecha: Excitación/Caña (sin `Auto-Riff`, con selector de Dron `Off/Auto/Wax`) -> Visualizador de tubos de bambú y onda -> FX (Crystallizer + Reverb con bypass real).
  - Un único `KhaenKnob` reutilizable con doble clic para reset, ajuste fino con `Shift` y tooltip numérico contextual.
