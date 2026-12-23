# `src/core/settings/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `Settings.hpp` | `Settings`, `Settings::GrassMode { Bladed = 0, None = 1, Sdf = 2 }` (default `Sdf`), `Settings::UiTheme { Classic, Futuristic }`; fields as enumerated by `SettingsSerializer`, including `SdfVegetationSettings sdfVegetation`; `grassMode` serializes as `"sdf"`, `"bladed"` or `"none"`; `vegetationEnabled` is the legacy bladed-only gate; `resetToDefaults()` copies a default-constructed `Settings` (default-constructed field defaults; Minimal profile overrides via `applyBuiltinGraphicsPreset`). |
| `SdfVegetationSettings.hpp` | `SdfVegetationSettings` POD: `bool enabled = true`; `float patchSize = 8.0f`, `heightScale = 1.0f`, `density = 1.0f`, `windResponse = 1.0f`, `flowerProbability = 0.12f`, `smallPlantProbability = 0.10f`; `int maxPatches = 60000`; `bool sdfLeaves = true`; `float leafDensity = 1.0f`, `leafWindResponse = 1.0f`. Serializer ranges: patchSize 0.5..12, heightScale 0.35..1, density 0..1, windResponse 0..1.5, flower/smallPlantProbability 0..0.5, maxPatches 0..1,000,000, leafDensity 0..1, leafWindResponse 0..1.5. |
| `FoliageCardLod.hpp` | `foliage::FoliageCardLod` (`nearRanks`, `farRanks`, `distance`, `enabled()`, `rankLimit()`). |
| `FoliageLeafType.hpp` | `foliage::LeafType`. |
| `FoliageSettings.hpp` | `foliage::FoliageSettings` (`enabled`, builder density/size/jitter/cardsPerCluster/leafTypeOverride/seed/cardLod, wind/flutter/sway/cull/alphaCutoff/tint) and `foliage::hashSettings()`. |
| `MatrixSphereSettings.hpp` | `MatrixSphereSettings` (sphere/rain/`glyphShadow*`/`lensFlare*`/camera logical fields; `clamp()`, `validate()`, `contentHash()`, `writeJson()`, `readJson()`). |
| `SdfWallDestructionSettings.hpp` | `SdfWallDestructionSettings` (nested `Wall`, `Sphere`, `Fracture`, `Physics`, `Visual`; `clamp()`, `validate()`, `contentHash()`, `writeJson()`, `readJson()`, `substepSeconds()`, `fixedStepsForDuration()`). |
| `SdfMasonryWallDestructionSettings.hpp` | `SdfMasonryWallDestructionSettings` (nested `Wall` running-bond brick/mortar modules, `Sphere` rolling projectile, `Structure` mortar strength/direct-impact/damage/crack-front/support delay/load transfer, `Physics` fixed 30 Hz x 4 substeps and `Visual` dust/debris; `clamp()`, `validate()`, `contentHash()`, `writeJson()`, `readJson()`, `substepSeconds()`, `fixedStepsForDuration()`). |
| `document/SettingsDocument.hpp` | `SettingsDocument` — complete `.vksettings` document; see `document/API.md`. |
| `document/SettingsSerializer.hpp` | `serializeSettings()`, `applySettingsJson()`, `validateSettings()`, `applyBuiltinGraphicsPreset()`. |
| `document/SettingsDocumentKind.hpp` | `SettingsDocumentKind { Weather, Scene, Animation, Model }` and key/extension/directory helpers. |
| `document/SettingsDocumentPaths.hpp` | Directories (`weather`, `scenes`, `animations`, `models`, `animationOutput`). |
| `document/SettingsDocumentDefaults.hpp` | Default references (`weatherProfile`, `scene`, `animation`, `model`). |
| `document/SettingsDocumentMetadata.hpp` | Document metadata. |
| `document/SettingsDocumentLibrary.hpp` | Sorted `.vksettings` discovery and lookup. |
