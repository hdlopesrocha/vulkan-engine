# `src/ui/widgets/weather/components/` API

The twelve weather component panels. Every class derives `Widget`, keeps a
standalone `render()` window and exposes a window-less `renderContent()` entry
point used by the Weather tabs. Constructors borrow their edited state; nothing
here is owned.

## Classes

### `LightWidget` (`LightWidget.hpp`)

Active-scene light collection manager. It edits the scene's owned
`lighting::LightCollection` in place and owns no light.

- `explicit LightWidget(lighting::LightCollection* lights = nullptr)` — binds the active collection (nullable for headless).
- `void setCollection(lighting::LightCollection* lights)` — rebinds on scene switch; clears a selection that does not belong to the incoming scene.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the list/create controls and the selected light's type-specific properties. Directional: direction, azimuth/elevation above the horizon, colour, intensity and presets. Point: position, colour, intensity, `(kc, kl, kq)` attenuation, range, falloff readout. Both expose name, enabled and per-light "Cast Shadows".
- `void createLight()` / `void deleteSelected()` / `void duplicateSelected()` — mutate only the bound scene's collection; duplication clones all properties with a fresh id and a ` Copy` name.
- `void syncSelection()` — re-resolves the selected id each frame; a deleted/foreign id falls back to the first light (or none).

### `SkyWidget` (`SkyWidget.hpp`)

Day sky gradient editor bound to the `SkySettings` block.

- `explicit SkyWidget(SkySettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone day-sky panel.
- `void renderContent()` — mode, horizon/zenith colours, warmth, exponent and sun flare (Weather panel's Sky tab). Night, stars and the moon are edited by their own components.

### `NightWidget` (`NightWidget.hpp`)

Night-dome tint editor bound to the `NightSettings` block.

- `explicit NightWidget(NightSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — night horizon/zenith colours and night intensity (Weather panel's Night tab); notes that sun direction lives on the Lights tab and that season/time-of-day/weather drive the values.

### `StarWidget` (`StarWidget.hpp`)

Star field editor bound to the `StarSettings` block.

- `explicit StarWidget(StarSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — procedural star intensity, real star-map enable, map intensity, galactic tilt and map yaw (Weather panel's Stars tab). Notes that the real map requires `assets/textures/sky/milkyway.jpg`.

### `MoonWidget` (`MoonWidget.hpp`)

Moon editor bound to the `MoonSettings` block.

- `explicit MoonWidget(MoonSettings& settings, lighting::LightCollection* lights = nullptr, const AtmosphereSettings* atmosphere = nullptr)` — binds the settings block plus optional live scene lights (Sun geometry) and atmosphere block for readout/fallback calculations.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the Moon tab: physical controls (enable, base azimuth/elevation, distance, distance variation, auto orbit, orbit phase/speed/inclination, brightness, earthshine, tint), Moon Illusion (`illusionEnabled`, `illusionMaxMagnification`, `illusionHorizonInfluence`, `illusionCurve`), atmospheric refraction/compression and halo (`atmosphericRefraction`, `atmosphericCompression`, `haloEnabled`/`Intensity`/`RadiusDeg`), Moonlight (`moonlightEnabled`, `moonlightIntensity`, `moonlightColor`, `moonlightPhaseIntensity`, `moonlightAtmosphericAttenuation`, `moonlightShadows`, `moonlightShadowSoftness`), preset buttons for `weather::MoonPreset::Realistic`/`Cinematic`/`Exaggerated` (`applyMoonPreset`) and live calculated readouts from the same `weather::computeMoonRuntime()` path used by the renderer (physical/apparent diameter, magnification, elevation, refraction, compression, transmittance, illuminated fraction/phase name, Moonlight intensity).
- `const MoonSettings& settings() const` — live settings accessor used by the Weather look summary for the apparent diameter.
- `void setLightCollection(lighting::LightCollection* lights)` — rebinds the live Sun direction source on scene switch.
- `void setAtmosphereSettings(const AtmosphereSettings* atmosphere)` — rebinds the live atmosphere block on scene switch.

### `AuroraWidget` (`AuroraWidget.hpp`)

Selectable aurora editor bound to the `AuroraSettings` block.

- `explicit AuroraWidget(AuroraSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone aurora panel.
- `bool renderContent()` — draws the **Type** combo before tuning (`kAuroraTypeNames`: IFS Fractal, Ridged Noise, Plasma Curtain, Plasma Vortex, Vertical Volumetric), enable, intensity (0..3), speed (0..5), coverage (0..1), height (0.05..1), twist (0..4), IFS iterations (8..48, disabled when the type is not `Ifs`), glow (0..1) and the low/high colours (Weather panel's Aurora tab). Defensively clamps the type to 0..`kAuroraTypeCount - 1` (invalid -> `Ifs`) and every edited value after the controls. Returns `true` when any field changed.
- `const AuroraSettings& currentSettings() const` — live settings accessor used by `drawAuroraTab` to mirror edits into the active season palette (and by summaries).
- Notes that IFS Fractal accumulates a GPU chaos-game texture while the other four patterns are evaluated procedurally in the sky shader; all types share intensity, speed, coverage, height, twist, glow and low/high colours, and are gated by night and the horizon. `iterations` is IFS-only. Season palettes blend their own `aurora` block in the Season tab, which also has an Aurora Type combo.

### `CloudWidget` (`CloudWidget.hpp`)

Three-tier volumetric cloud editor bound to caller-owned settings.

- `explicit CloudWidget(CloudSettings& settings, weather::WeatherSystem* weather = nullptr)` — binds the settings block and optional active-scene weather system for the Weather Evolution section.
- `void render() override` — draws the standalone panel.
- `void setWeatherSystem(weather::WeatherSystem* weatherSystem)` — rebinds the evolution editor on scene switch.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Clouds tab): master/density/shadow/exposure/steps, low/mid/high tier parameters, global wind/animation, cloud tint and lighting. Each tier section embeds a Morphology group (profile combo from `kCloudMorphologyProfileNames`, formation scale, vertical development, lobe scale, structural complexity, anvil development, edge erosion, internal density variation, and a Reset Profile Defaults button calling `CloudMorphologySettings::forProfile`). Tooltips explain the conservative SDF/density contract and that anvil development applies to the cumulonimbus profile. The Lighting section exposes `cloudTint`, `directLightIntensity`, `sunForwardG` (Scattering g), `multipleScattering`, `internalLightAttenuation`, `densityLightingResponse`, `silverLining`, `ambientSkyContribution`, `ambientBoost`, `moonlightContribution` and `lightningIllumination`. When a WeatherSystem is bound, a Weather Evolution section edits `WeatherEvolutionSettings` (mode, scenario, time scale, fixed step, pause/reset, seed, humidity, temperature/pressure offsets, stability, vertical motion, convection, wind shear, formation/growth/dissipation rates, precipitation potential, storm development, auto precipitation, front/storm-cell parameters) and shows `WeatherEvolutionState` stage/readouts; scenario apply/reset use `WeatherSystem::applyWeatherEvolutionSettings` and `resetWeatherEvolution`. A Scale LOD section edits `lodFeaturePixels` (0.25..12 px), `lodTransitionWidth` (0.1..1.8), `lodCloseDetail`, `lodMediumDetail`, `lodDistantQuality` and `shadowDetail` (0..1) with tooltips describing the continuous hierarchy collapse and debug modes 189–192. Lighting also exposes `cloudShadowOpticalDepth` (Shadow Depth, 0..2) and `cloudShadowOverlapFloor` (Shadow Floor, 0..0.5).

### `AtmosphereWidget` (`AtmosphereWidget.hpp`)

Atmosphere panel bound to caller-owned settings: height/distance fog, scattering and the volumetric quality tier.

- `explicit AtmosphereWidget(AtmosphereSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Atmosphere tab): master enable, **Atmospheric Model** combo (`Artistic Gradient` / `Physical Scattering`, tooltip explains LUT physical vs legacy gradient), the `Atmospheric Rays` checkbox that toggles `AtmosphereSettings::raysEnabled` regardless of the active graphics preset, height/distance fog, Rayleigh/Mie scattering, Phase 9 physical controls (**Absorption** 0..4 ozone multiplier, **Multi Scattering** 0..2, **Sky Exposure** 0.1..3, **Sun Attenuation** 0..1, **Ambient Sky Light** 0..1), **Terrain-Aware Fog** controls (**Local Density** 0..0.0015 1/m, **Local Height** 5..500 m, **Local Range** 100..12000 m, **Local Wind** 0..4), cloud-shadow softness and the four-tier **Quality** combo (`Low`/`Medium`/`High`/`Ultra`) with a **Volumetric Steps Override** slider (0..8; 0 = use the quality tier budget Low 1 / Medium 2 / High 4 / Ultra 6; positive values combine with the tier minimum up to 8), plus the Phase 4 **Planetary Atmosphere** section: Scale Mode combo (`Local World`/`Planet Scale`), Planet Radius (1000..20000 km), Atmosphere Thickness (10..300 km), Aerosol Density (0..3x), Visibility (1..100 km) and Cloud Attenuation (0..1) with debug-mode notes (185 boundary, 186 transmittance, 187 horizon, 188 space blend). Every control writes the borrowed `AtmosphereSettings` directly.

### `AtmosphericSdfWidget` (`AtmosphericSdfWidget.hpp`)

Live editor for `AtmosphereSettings::atmosphericSdf`: repeated brush-style SDFs raymarched in the post-process pass before the atmosphere. The block is user-owned and not part of `WeatherSystem::State` or the season palettes.

- `explicit AtmosphericSdfWidget(AtmosphericSdfSettings& settings)` — binds the nested settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the mode/shape/appearance sections without opening a window (Weather panel's Atmospheric SDF tab):
  - Mode: `Enabled`, `Infinite Repetition` (infinite field up to Max Distance, or deterministic per-cell density fade from Fade Start to Fade End), Positioning combo (`Fibonacci`, `Blue Noise`, `Perlin FBM`) after Infinite Repetition and before Seed, Seed drag (per-mode sequence/noise offset), Spacing slider (1..500 m), Jitter slider (0..0.25 offset amplitude in cell units for all positioning modes), `Wind-Driven Positions` checkbox (`windDrivenPositions`, default off; blends each cell offset toward the local shared wind direction inside the jitter envelope), Max Distance slider (10..5000 m), Steps slider (16..128), Fade Start/Fade End sliders (0..5000 m, kept fadeEnd > fadeStart) and a bound-radius readout (`boundRadius()`). Selecting Blue Noise shows a note that it is a procedural interleaved-gradient noise hash with no texture lookup; selecting Perlin FBM shows `FBM Frequency` (0.01..8) drag and `FBM Octaves` (1..8) slider. The nested Mask controls offer a `Mask Mode` combo (`Disabled`, `Perlin FBM`, `Ridged Perlin`), a seed note, `Mask Frequency` drag (0.001..4 cells^-1), `Mask Octaves` slider (1..8), `Mask Threshold` slider (0..1) and `Mask Min Scale` slider (0.05..1); Disabled hides the remaining mask fields.
  - SDF Shape: 13-label type combo (`Sphere`, `Box`, `Capsule`, `Octahedron`, `Pyramid`, `Torus`, `Cone`, `Cylinder`, `Tapered Cylinder`, `Tapered Capsule`, `SVG Extrusion`, `Tetrahedron`, `Prism`), Shape Scale drag (0.05..1000 per axis), Rotation drag (yaw/pitch/roll deg, -360..360), Rotation Speed slider (-5..5 rad/s; scales the per-cell tumble rate when Organic Rotation is on, with 0 using an intrinsic 0.5 rad/s rate) and `Organic Rotation` checkbox (`organicRotation`, default off; replaces the uniform world-Y spin with per-cell noise-driven tumbling); type-specific controls mirror `Brush3dWidget` — Capsule Point A/B + Radius; Tapered Capsule and SVG fallback Point A/B + Radius A/B (SVG notes the CPU-only contour streams use the tapered-capsule fallback); Torus Major/Minor Radius (0.01..1); Tapered Cylinder Bottom/Top Radius (0.01..10); Prism Sides (3..256), Radius and Half Depth (0.01..10).
  - Appearance: Surface combo (`Solid`, `Water`), Brush Index drag (0..255; Solid samples `materials[brushIndex]` + `brushMap[brushIndex]`, Water selects `waterParams[brushIndex]` when present and falls back to layer 0), colour edit, Opacity (0..1), Emission (0..3) and Roughness (0..1).
  - Defensively clamps every numeric field after the controls (positionMode 0..2, fbmFrequency 0.01..8, fbmOctaves 1..8, maskMode 0..2, maskFrequency 0.001..4, maskOctaves 1..8, maskThreshold 0..1, maskMinScale 0.05..1, jitter 0..0.25, steps 16..128, spacing >= 1, maxDistance >= 1, fadeStart >= 0, fadeEnd > fadeStart, surfaceMode 0..1, brushIndex 0..255, opacity/roughness 0..1, emission >= 0, shape scale >= 0.05, prism sides 3..256, radii >= 0.01). No dirty flag is needed because the renderer reads the live settings every frame.
- `const AtmosphericSdfSettings& currentSettings() const` — live settings accessor used by the Weather look summary.

### `WaterWidget` (`WaterWidget.hpp`)

`WaterRenderer` controls and the authored per-layer `WaterSettings` vector.

- `WaterWidget(WaterRenderer* renderer_, std::vector<WaterSettings>* params_)` — binds the renderer and parameter vector (none owned).
- `void render() override` — draws the global controls and the selected layer.
- `void renderContent()` — draws the per-layer sections without opening a window (Weather panel's Water tab) and re-uploads the edited layer.

### `WindWidget` (`WindWidget.hpp`)

Shared wind field and opt-in tornado slot editor (all slots start inactive; ambient fBm wind only by default) with an optional raymarched wind-surface mode.

- `explicit WindWidget(VegetationRenderer* vegetationRenderer_, Settings* settings_ = nullptr)` — binds the renderer and optional settings (none owned).
- `void render() override` — draws the wind/tornado sections.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Wind tab).

### `WindParticlesWidget` (`WindParticlesWidget.hpp`)

Wind-trail particle editor; presentation comes from `Settings::windParticles`, wind from the shared field.

- `WindParticlesWidget(Settings* settings_, VegetationRenderer* vegetationRenderer_)` — binds settings and the renderer owning the wind field (none owned).
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the trail/spawn/wind sections without opening a window (Weather panel's Wind Trails tab).

## Contracts

- Components never own the state they edit: the scene's `LightCollection`,
  the settings blocks
  (`SkySettings` and its nested `night`/`stars`/`moon`/`aurora`,
  `CloudSettings`, `AtmosphereSettings` and its nested `atmosphericSdf`),
  renderers and the `WaterSettings` vector are borrowed.
- Only `WeatherWidget` is registered with `WidgetManager`; the components'
  standalone `render()` windows are kept for compatibility and testing.
- `renderContent()` is safe to call every frame inside an existing window and
  must not call `ImGui::Begin`/`End` for a top-level window.
- The Weather window constructs one instance of each component and binds them
  through `weather_ui::Context`; see [../API.md](../API.md).

See [README.md](README.md) for the component map and [../README.md](../README.md)
for the tab layout.
