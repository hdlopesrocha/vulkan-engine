# `src/core/settings/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `Settings.hpp` | `Settings`, `Settings::GrassMode { Bladed, None }`, `Settings::UiTheme { Classic, Futuristic }`; fields as enumerated by `SettingsSerializer`; `resetToDefaults()` copies a default-constructed `Settings` (Minimal tier). |
| `FoliageCardLod.hpp` | `foliage::FoliageCardLod` (`nearRanks`, `farRanks`, `distance`, `enabled()`, `rankLimit()`). |
| `FoliageLeafType.hpp` | `foliage::LeafType`. |
| `FoliageSettings.hpp` | `foliage::FoliageSettings` (`enabled`, builder density/size/jitter/cardsPerCluster/leafTypeOverride/seed/cardLod, wind/flutter/sway/cull/alphaCutoff/tint) and `foliage::hashSettings()`. |
| `MatrixSphereSettings.hpp` | `MatrixSphereSettings` (sphere/rain/`glyphShadow*`/`lensFlare*`/camera logical fields; `clamp()`, `validate()`, `contentHash()`, `writeJson()`, `readJson()`). |
| `SdfWallDestructionSettings.hpp` | `SdfWallDestructionSettings` (nested `Wall`, `Sphere`, `Fracture`, `Physics`, `Visual`; `clamp()`, `validate()`, `contentHash()`, `writeJson()`, `readJson()`, `substepSeconds()`, `fixedStepsForDuration()`). |
| `document/SettingsDocument.hpp` | `SettingsDocument` — complete `.vksettings` document; see `document/API.md`. |
| `document/SettingsSerializer.hpp` | `serializeSettings()`, `applySettingsJson()`, `validateSettings()`, `applyBuiltinGraphicsPreset()`. |
| `document/SettingsDocumentKind.hpp` | `SettingsDocumentKind { Weather, Scene, Animation, Model }` and key/extension/directory helpers. |
| `document/SettingsDocumentPaths.hpp` | Directories (`weather`, `scenes`, `animations`, `models`, `animationOutput`). |
| `document/SettingsDocumentDefaults.hpp` | Default references (`weatherProfile`, `scene`, `animation`, `model`). |
| `document/SettingsDocumentMetadata.hpp` | Document metadata. |
| `document/SettingsDocumentLibrary.hpp` | Sorted `.vksettings` discovery and lookup. |
