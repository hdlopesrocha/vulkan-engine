# `src/core/settings/document/`

Vulkan-free implementation of the complete `.vksettings` application settings
document and the Minimal/Maximum graphics-mode profiles.

**API reference:** [API.md](API.md) · **Format specification:**
[docs/specs/settings-document.md](../../../../docs/specs/settings-document.md)

| File | Purpose |
|---|---|
| `SettingsDocument.hpp/.cpp` | Top-level `vulkan-settings` v1 document: metadata, document directories/defaults, `graphicsMode` (`minimal`/`maximum`/`custom`), the complete runtime `Settings` aggregate, unknown-field preservation, validation, deterministic serialization, FNV-1a hash, atomic save/load, built-in/loaded graphics profiles and active discovery. |
| `SettingsSerializer.hpp/.cpp` | Complete deterministic JSON codec for every field of `Settings` (nested foliage, `sdfVegetation` with `enabled`/`patchSize` 0.5..12/`heightScale` 0.35..1/`density` 0..1/`windResponse` 0..1.5/`flowerProbability` 0..0.5/`smallPlantProbability` 0..0.5/`maxPatches` 0..1,000,000/`sdfLeaves`/`leafDensity` 0..1/`leafWindResponse` 0..1.5, wind-particle, wind-raymarch, volumetric-sunlight and procedural-SDF blocks; `grassMode` names `sdf`/`bladed`/`none`), range validation and the authoritative built-in Minimal/Maximum preset values. Built-in presets: Maximum selects `grassMode = Sdf` with `sdfVegetation.enabled/sdfLeaves = true` and `vegetationEnabled = false`; Minimal selects `grassMode = None`, `vegetationEnabled = false` and `sdfVegetation.enabled = false`. |
| `SettingsDocumentKind.hpp/.cpp` | Document families (`Weather`, `Scene`, `Animation`, `Model`) with extensions `.vkweather`, `.vkscene`, `.vkanim`, `.vkmodel` and default directories. |
| `SettingsDocumentMetadata.hpp/.cpp` | Descriptive metadata (`name`, `description`, `engineVersion`, `createdUtc`, preserved extras). |
| `SettingsDocumentPaths.hpp/.cpp` | Configurable filesystem directories (`weather`, `scenes`, `animations`, `models`, `animationOutput`) with validation and preserved extras. |
| `SettingsDocumentDefaults.hpp/.cpp` | Default document references (`weatherProfile`, `scene`, `animation`, `model`). |
| `SettingsDocumentLibrary.hpp/.cpp` | Sorted discovery of `*.vksettings` files, default-file resolution and lookup by name/filename. |

## Behaviour

`SettingsDocument::loadActive()` resolves `VULKAN_SETTINGS` /
`VULKAN_SETTINGS_FILE`, otherwise the discovered `default.vksettings`; missing
or invalid files fall back to `makeDefaults()`. `loadGraphicsProfile()` loads
`assets/settings/minimal.vksettings` or `maximum.vksettings` through the
settings directory search. Every configured directory can point at any
filesystem location; per-type overrides remain supported
(`VULKAN_WEATHER_LIBRARY`, `VULKAN_SCENE_LIBRARY`,
`VULKAN_ANIMATION_PROJECTS_DIR`, `VULKAN_MODEL_LIBRARY`).

The runtime applies the complete `settings` block at boot and derives the boot
graphics mode from `graphicsMode` unless `VULKAN_GRAPHICS_QUALITY` overrides
it. The shipped `default.vksettings` (Minimal graphics mode) uses `grassMode = "sdf"` and enabled SDF leaves, `maximum.vksettings` uses `grassMode = "sdf"` with SDF vegetation/leaves enabled and `vegetationEnabled = false`, and `minimal.vksettings` uses `grassMode = "none"` with `sdfVegetation.enabled/sdfLeaves = false`. `SettingsWidget` (whose **Renderer Settings** panel exposes the Grass selector and the **SDF Vegetation** controls) can save the current aggregate back to the active
`.vksettings` file and reload it.
