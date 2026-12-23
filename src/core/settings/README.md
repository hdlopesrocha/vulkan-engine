# `src/core/settings/`

Shared configuration aggregates, pure POD settings types and the complete
`.vksettings` application settings document system.

**API reference:** [API.md](API.md) · **Format specification:**
[docs/specs/settings-document.md](../../../docs/specs/settings-document.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Settings.hpp` | Complete runtime settings aggregate: graphics gates, `GrassMode { Bladed = 0, None = 1, Sdf = 2 }` (default `Sdf`) and theme enums, `SdfVegetationSettings sdfVegetation`, diffuse GI, shadows, clouds, tree families, wind particles/raymarch, `VolumetricSunlightSettings volumetricSunlight` (shadow-aware volumetric sunlight/crepuscular controls, disabled by default), `foliage::FoliageSettings`, SDF/cloud/raycast march tiers, droplets, server, debug, triplanar, SDF/spline surface mapping, LoD, tessellation/displacement, camera, infinite terrain, impostor distance, vegetation render scale, texture array size, `ProceduralSdfSettings`, ray transport and SVSO controls. `vegetationEnabled` is the legacy bladed-grass gate derived from `grassMode` (true only for `Bladed`); SDF grass is gated by `grassMode == Sdf && sdfVegetation.enabled`, leaves by `sdfVegetation.sdfLeaves`. |
| `SdfVegetationSettings.hpp` | SDF-repetition vegetation settings: master `enabled`, grass patch `patchSize` (0.5..12 m, default 8), `heightScale` (0.35..1, default 1), `density` (0..1), `windResponse` (0..1.5), `flowerProbability`/`smallPlantProbability` (0..0.5, defaults 0.12/0.10), `maxPatches` (0..1,000,000, default 60,000), tree leaf `sdfLeaves`, `leafDensity` (0..1) and `leafWindResponse` (0..1.5). Serialized as `settings.sdfVegetation`. |
| `document/` | Complete `.vksettings` v1 document model/library/serializer and Minimal/Maximum graphics profiles. See [document/README.md](document/README.md). |
| `FoliageSettings.hpp`, `FoliageCardLod.hpp`, `FoliageLeafType.hpp` | Shared foliage builder/renderer settings, optional card rank cap and leaf atlas types. |
| `MatrixSphereSettings.hpp/.cpp` | Per-sequence/per-scene logical Matrix Digital Rain Sphere configuration: sphere radius/transparency/emission/rim/internal illumination/colours, rain depth/density/stream count/chars/speed/length/change interval/glyph size/brightness/trail/seed, ten `glyphShadow*` controls, eleven `lensFlare*` controls and camera distance/orbit/push-in/FOV; clamp/validate/contentHash and deterministic JSON codec (logical params/seeds only, never GPU payloads). |
| `SdfWallDestructionSettings.hpp/.cpp` | Per-sequence serializable SDF brick-wall destruction controls (wall/brick/mortar, sphere, fracture, physics, visual), clamp/validate/hash, JSON codec and fixed-step helpers. Default disabled; 120 Hz fixed step (Voronoi Animation A). |
| `SdfMasonryWallDestructionSettings.hpp/.cpp` | Per-sequence serializable individual-brick masonry destruction controls (running-bond wall/brick/mortar, projectile sphere, simplified mortar/support structure, physics, visual), clamp/validate/hash, JSON codec and fixed-step helpers. Default disabled; 30 Hz output with 4 substeps = 120 Hz physics (Animation B, no Voronoi path). |

`Settings` is nested inside `SettingsDocument` (`settings` block) rather than
being persisted through standalone path literals. `assets/settings/` ships
`default.vksettings` (SDF-repetition grass + SDF leaves), `minimal.vksettings`
(`grassMode = none` and `sdfVegetation.enabled = false`) and
`maximum.vksettings` (`grassMode = sdf`, SDF leaves enabled,
`vegetationEnabled = false`); every application setting (including graphics
mode) is loaded/saved through `SettingsDocument`. The Settings widget's
**Renderer Settings** panel exposes the Grass selector (`Bladed` / `None` /
`SDF Repetition`) and an **SDF Vegetation** section (SDF Leaves checkbox plus
Patch Size, Grass Height, Coverage, Wind Response, Flowers, Small Plants, Leaf
Density and Leaf Wind sliders).
