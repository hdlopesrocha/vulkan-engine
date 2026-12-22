# Application Settings Document (`.vksettings` v1)

A `.vksettings` file is a standalone, versioned, deterministic, Vulkan-free
UTF-8 JSON document (`format: "vulkan-settings"`, `version: 1`) that owns the
complete application settings system: configured document directories, default
document references, the selected graphics mode and every field of the runtime
`Settings` aggregate. Consumers never hardcode `.vkweather`/`.vkscene`/
`.vkanim`/`.vkmodel` paths or default directories.

## Schema

```json
{
  "format": "vulkan-settings",
  "version": 1,
  "metadata": { "name": "Vulkan Engine Default Settings", "description": "...", "engineVersion": "0.1.0", "createdUtc": "..." },
  "directories": {
    "weather": "assets/weather",
    "scenes": "assets/scenes",
    "animations": "assets/animations",
    "models": "assets/models",
    "animationOutput": "output/animations"
  },
  "defaults": {
    "weatherProfile": "mediterranean",
    "scene": "main",
    "animation": "football_stadium_spring_flyby",
    "model": "cristo-rei"
  },
  "graphicsMode": "minimal",
  "settings": {
    "uiTheme": "futuristic",
    "enableShadows": false,
    "...": "every Settings field (see below)"
  }
}
```

- `directories` and `defaults` accept any filesystem path or document ID/stem;
  each directory can point outside the repository.
- `graphicsMode` is `minimal`, `maximum` or `custom`. The built-in files are
  `assets/settings/default.vksettings` (minimal), `minimal.vksettings`
  (Minimal graphics mode) and `maximum.vksettings` (Maximum graphics mode).
- `settings` is complete: serialization covers every public field of
  `Settings`, including enum names (`uiTheme`, `grassMode` = `sdf|bladed|none`,
  `proceduralSdf.quality`), nested `sdfVegetation` (`enabled`, `patchSize`
  0.5..12, `heightScale` 0.35..1, `density` 0..1, `windResponse` 0..1.5,
  `flowerProbability` 0..0.5, `smallPlantProbability` 0..0.5, `maxPatches`
  0..1,000,000, `sdfLeaves`, `leafDensity` 0..1, `leafWindResponse` 0..1.5),
  nested `foliage` (with `cardLod`), `windParticles`,
  `windRaymarch`, `volumetricSunlight` (volumetric enable/preset-independent
  fields, Rayleigh/Mie phase, height/local density, SDF/cloud shadow and shaft
  controls, temporal history/disocclusion and debug-view name), `proceduralSdf`,
  vector fields `tint`, and all render,
  droplet, surface-mapping, spline-mapping, LoD, tessellation/displacement,
  camera, infinite-terrain, impostor, render-scale, texture-array, ray-transport
  and SVSO controls. `vegetationEnabled` is the legacy bladed-only gate (false
  in Maximum now that `grassMode = "sdf"`). Missing fields keep defaults; wrong
  types, non-finite numbers and out-of-range values are rejected.
- Unknown top-level and unknown `settings` keys are preserved on round-trip.

## Minimal and Maximum graphics modes

`minimal.vksettings` sets the primary octree solid/water march on the flat base
surface with all secondary paths off: shadows, reflections, refractions,
diffuse GI, volumetric clouds, generic ray marching, wind ray-march, droplets,
true displacement, tessellation, grass (`grassMode = "none"`, `vegetationEnabled = false`,
`sdfVegetation.enabled = false`, `sdfLeaves = false`); march tiers are 32 steps,
6 smoke samples and 4×4 raycast.

`maximum.vksettings` enables shadows, reflections, refractions, diffuse GI,
clouds, ray marching, wind ray-march, true displacement and tessellation, with
reference tiers 64 steps, 12 smoke samples and 2×2 raycast; grass uses the
default `grassMode = "sdf"` with `sdfVegetation.enabled = true` and
`sdfLeaves = true` while the legacy bladed gate `vegetationEnabled` is false.
The shipped `default.vksettings` (minimal graphics mode) also selects
`grassMode = "sdf"` with SDF vegetation/leaves enabled.
Droplets remain disabled in the main scene (Animation Studio owns particle
tracks). `GraphicsSettingsCommand` loads the corresponding profile file and
falls back to the identical built-in preset values.

At boot `SettingsDocument::loadActive()` applies the complete `settings` block
and selects the mode from `graphicsMode`; `VULKAN_GRAPHICS_QUALITY=minimal|
maximum` overrides the mode for headless runs. The Settings panel saves the
runtime aggregate back to the active document and reloads it.

## Discovery and environment

`assets/settings`, `bin/assets/settings`, `../assets/settings` and
`../../assets/settings` are searched for `default.vksettings`; any other single
`*.vksettings` is used if the default is absent. Overrides:

| Variable | Effect |
|---|---|
| `VULKAN_SETTINGS`, `VULKAN_SETTINGS_FILE` | Explicit active `.vksettings` file |
| `VULKAN_SETTINGS_DIR`, `VULKAN_SETTINGS_LIBRARY` | Settings directory |
| `VULKAN_WEATHER_LIBRARY` | Weather directory override |
| `VULKAN_SCENE_LIBRARY` | Scene directory override |
| `VULKAN_ANIMATION_PROJECTS_DIR`, `VULKAN_ANIMATION_PROJECT_OUTPUT` | Animation project/output overrides |
| `VULKAN_MODEL_LIBRARY` | `.vkmodel` landmark directory override |

Serialization is canonical deterministic JSON; `contentHash()` is a FNV-1a over
the canonical text; `saveToFile()` writes a temporary file and atomically
replaces the target; future versions and malformed documents are rejected.
