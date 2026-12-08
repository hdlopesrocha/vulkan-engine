# `widgets/mixer/components/`

Noise-specific building blocks for the Texture Mixer window
([`../MixerWidget`](../README.md)). They are header-only, stateless draw
functions: the caller owns the `GroupMixerSettings` record and the dirty flag.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `PerlinMixControls.hpp` | Precomputed Perlin slice, scale, offset, octaves, persistence and shaping. |
| `VoronoiMixControls.hpp` | Analytic Voronoi cell scale, jitter, border and distance metric, plus shared shaping. |
| `BumpMixControls.hpp` | Bump-height blend region: centre, width and influence. |
| `MixerNoiseControls.hpp` | Single 3-way Mixing Function selector (Perlin / Voronoi / Bump height), dispatches to the matching panel and draws the shared world-height gate. |
| `MixerTexturePreview.hpp` | Weighted albedo thumbnail for one `TextureMaterialMixer`, drawn from borrowed per-layer ImGui descriptors. |

## Related documentation

- [`../../API.md`](../../API.md) — signatures.
- [`../../../materials/README.md`](../../../materials/README.md) — CPU mixer settings.
- [`../../../docs/material_mixing.md`](../../../docs/material_mixing.md) — design notes.
