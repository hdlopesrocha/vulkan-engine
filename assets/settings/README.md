# `.vksettings` application settings

Standalone versioned JSON documents (`format: "vulkan-settings"`, version 1)
that carry the complete application settings system:

- `metadata`: name, optional description/engineVersion/createdUtc.
- `directories`: filesystem locations for `weather`, `scenes`, `animations`,
  `models` and `animationOutput`.
- `defaults`: default `weatherProfile`, `scene`, `animation` and `model`
  references (IDs/stems resolved inside the configured directory).
- `graphicsMode`: `"minimal"`, `"maximum"` or `"custom"`.
- `settings`: every field of the runtime `Settings` aggregate — rendering
  gates, quality tiers, `grassMode` (`sdf`/`bladed`/`none`), `sdfVegetation`
  (enabled, patchSize, heightScale, density, windResponse,
  flowerProbability, smallPlantProbability, maxPatches, sdfLeaves,
  leafDensity, leafWindResponse), SDF raymarch/procedural settings, droplets,
  wind particles/raymarch, shadow-aware volumetric sunlight
  (`volumetricSunlight`, disabled by default in all shipped profiles),
  foliage, procedural-SDF material quality, surface mapping, LoD,
  tessellation/displacement, camera, terrain/vegetation, transport, SVSO,
  editor theme and server toggles (`defer to docs/specs/settings-document.md`
  for the full schema).

Three built-in profiles are shipped:

| File | Mode | Purpose |
|---|---|---|
| `default.vksettings` | `minimal` | Active boot document: document directories/defaults + complete Minimal settings with `grassMode = sdf` and SDF vegetation/leaves enabled. |
| `minimal.vksettings` | `minimal` | **Minimal graphics mode**: primary flat octree march only, secondary rays/clouds/ray-marching/wind-ray/displacement/tessellation/grass off (`grassMode = none`, `sdfVegetation.enabled = false`, `sdfLeaves = false`), 32-step / 6-smoke / 4×4 tiers. |
| `maximum.vksettings` | `maximum` | **Maximum graphics mode**: shadows, reflections, refractions, diffuse GI, clouds, ray marching, wind ray-march, displacement/tessellation, SDF-repetition grass/leaves (`grassMode = sdf`, `sdfVegetation.enabled/sdfLeaves = true`, legacy bladed `vegetationEnabled = false`) and reference 64-step / 12-smoke / 2×2 tiers. |

Discovery checks `assets/settings`, `bin/assets/settings`, `../assets/settings`
and `../../assets/settings`. Set `VULKAN_SETTINGS`/`VULKAN_SETTINGS_FILE` to a
specific `.vksettings` file, or `VULKAN_SETTINGS_DIR`/`VULKAN_SETTINGS_LIBRARY`
to a directory. Per-kind overrides (`VULKAN_WEATHER_LIBRARY`,
`VULKAN_SCENE_LIBRARY`, `VULKAN_ANIMATION_PROJECTS_DIR`,
`VULKAN_MODEL_LIBRARY`, `VULKAN_ANIMATION_PROJECT_OUTPUT`) win over configured
directories. `VULKAN_GRAPHICS_QUALITY=minimal|maximum` overrides the active
document's graphics mode for headless runs.

The Settings panel can save the current complete `Settings` back to the active
`.vksettings` document and reload it. Unknown top-level and `settings` fields
are preserved on round-trip; serialization is canonical deterministic JSON with
an FNV-1a content hash and atomic temp-file save; future versions and invalid
types/ranges are rejected.
