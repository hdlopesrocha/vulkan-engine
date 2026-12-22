# `src/core/settings/`

Shared configuration aggregates, pure POD settings types and the complete
`.vksettings` application settings document system.

**API reference:** [API.md](API.md) · **Format specification:**
[docs/specs/settings-document.md](../../../docs/specs/settings-document.md)

## Contents

| File / folder | Purpose |
|---|---|
| `Settings.hpp` | Complete runtime settings aggregate: graphics gates, grass mode/theme enums, diffuse GI, shadows, clouds, tree families, wind particles/raymarch, `VolumetricSunlightSettings volumetricSunlight` (shadow-aware volumetric sunlight/crepuscular controls, disabled by default), `foliage::FoliageSettings`, SDF/cloud/raycast march tiers, droplets, server, debug, triplanar, SDF/spline surface mapping, LoD, tessellation/displacement, camera, infinite terrain, impostor distance, vegetation render scale, texture array size, `ProceduralSdfSettings`, ray transport and SVSO controls. |
| `document/` | Complete `.vksettings` v1 document model/library/serializer and Minimal/Maximum graphics profiles. See [document/README.md](document/README.md). |
| `FoliageSettings.hpp`, `FoliageCardLod.hpp`, `FoliageLeafType.hpp` | Shared foliage builder/renderer settings, optional card rank cap and leaf atlas types. |
| `MatrixSphereSettings.hpp/.cpp` | Per-sequence/per-scene logical Matrix Digital Rain Sphere configuration: sphere radius/transparency/emission/rim/internal illumination/colours, rain depth/density/stream count/chars/speed/length/change interval/glyph size/brightness/trail/seed, ten `glyphShadow*` controls, eleven `lensFlare*` controls and camera distance/orbit/push-in/FOV; clamp/validate/contentHash and deterministic JSON codec (logical params/seeds only, never GPU payloads). |
| `SdfWallDestructionSettings.hpp/.cpp` | Per-sequence serializable SDF brick-wall destruction controls (wall/brick/mortar, sphere, fracture, physics, visual), clamp/validate/hash, JSON codec and fixed-step helpers. Default disabled; 120 Hz fixed step. |

`Settings` is nested inside `SettingsDocument` (`settings` block) rather than
being persisted through standalone path literals. `assets/settings/` ships
`default.vksettings`, `minimal.vksettings` and `maximum.vksettings`; every
application setting (including graphics mode) is loaded/saved through
`SettingsDocument`.
