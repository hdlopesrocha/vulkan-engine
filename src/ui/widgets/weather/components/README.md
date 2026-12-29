# `src/ui/widgets/weather/components/`

The twelve environment panels composed by the Weather window
([`../WeatherWidget`](../README.md)). Each one is a full `Widget` subclass with
its own standalone `render()` window for compatibility, plus the
`renderContent()` entry point the Weather tabs call: the tab shell owns the
window and the components draw only their controls.

The panels never own the state they edit. `LightWidget` borrows the active
scene's `lighting::LightCollection` (owned by the `Scene`), the other panels
borrow the live `SkySettings`/`CloudSettings`/`AtmosphereSettings` blocks (in
[`src/world/weather/`](../../../weather/README.md)), the `WaterRenderer` plus its
`std::vector<WaterSettings>`, and the `VegetationRenderer` that owns the shared
wind field, with `Settings` supplying the wind-trail presentation and raymarch
options. The celestial panels bind the `NightSettings`, `StarSettings`,
`MoonSettings` and `AuroraSettings` blocks nested in `SkySettings`
(`sky.night`, `sky.stars`, `sky.moon`, `sky.aurora`), and
`AtmosphericSdfWidget` binds the `AtmosphericSdfSettings` block nested in
`AtmosphereSettings` (`atmosphere.atmosphericSdf`).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `LightWidget.hpp/.cpp` | Full scene light manager for the active scene's `LightCollection`: list with type/enabled/colour, create (type selector), delete, duplicate, rename, enable/disable and type-specific directional/point properties (direction, position, colour, intensity, attenuation, range, shadow opt-in). Rebindable on scene switch; no light is owned or copied. |
| `SkyWidget.hpp/.cpp` | Day sky gradient: mode, horizon/zenith colours, warmth, exponent and sun flare (`renderContent()`). |
| `NightWidget.hpp/.cpp` | Night dome: horizon/zenith colours and intensity (`renderContent()`). Sun direction stays on the Lights tab. |
| `StarWidget.hpp/.cpp` | Procedural star intensity plus the real Milky-Way photo (enable, map intensity, galactic tilt, map yaw); notes the `assets/textures/sky/milkyway.jpg` requirement. Stars/Milky Way use the physical view direction and are unaffected by Moon Illusion. |
| `MoonWidget.hpp/.cpp` | Physical Moon controls (enable, base azimuth/elevation, real distance/eccentricity, orbit phase/speed/inclination, brightness, earthshine, tint), artistic Moon Illusion (enable, max magnification 1.0..1.6, horizon influence, curve), atmospheric refraction/vertical compression, halo (enable/intensity/radius), Moonlight (enable, intensity, colour, phase-intensity mode, atmospheric attenuation, shadows/softness), Realistic/Cinematic/Exaggerated presets and live calculated readouts (physical/apparent diameter, magnification, elevation, refraction, compression, transmittance, illuminated fraction/phase name, Moonlight intensity). No haze-driven magnification: Illusion is independent of haze and affects only the Moon disc/halo. |
| `AuroraWidget.hpp/.cpp` | Selectable aurora editor: **Type** combo (IFS Fractal, Ridged Noise, Plasma Curtain, Plasma Vortex, Vertical Volumetric), master enable, intensity, speed, coverage, height, twist, glow, IFS-only chaos-game iterations (8..48, disabled for procedural types) and low/high colours; notes the shared controls and night/horizon gating, and returns whether any field changed. |
| `CloudWidget.hpp/.cpp` | Three altitude cloud tiers, global wind response, detail, density/shadow strength, cloud tint and lighting, plus per-tier Phase 1 **Morphology** controls (profile combo, formation scale, vertical development, lobe scale, complexity, anvil development, edge erosion, internal density variation, reset profile defaults). Lighting section adds Phase 2 controls: Direct Light, Scattering g, Multiple Scatter, Internal Atten, Density Light, Silver Lining, Ambient Sky, Ambient Boost, Moonlight and Lightning. Weather Evolution section (Phase 3, backed by the scene `WeatherSystem`) adds mode/scenario, time scale/fixed step/pause/reset/seed, atmospheric conditions, formation/growth/dissipation/precipitation/storm controls, front/storm-cell options and live state readouts. Scale LOD section (Phase 5) adds Feature Pixels, Transition Width, Close Detail, Medium Detail, Distant Quality and Shadow Detail with projected-pixel LOD semantics; Lighting section adds Shadow Depth and Shadow Floor (optical-depth cloud-shadow scale and transmittance floor). |
| `AtmosphereWidget.hpp/.cpp` | Height/distance fog, Rayleigh/Mie scattering, Phase 9 sky model (`Artistic Gradient`/`Physical Scattering`), ozone absorption, multi-scattering, sky exposure, sun attenuation, ambient sky light, terrain-aware local fog density/height/range/wind response, cloud-shadow softness, four-tier quality (`Low`/`Medium`/`High`/`Ultra`), volumetric-step override (0 = tier budget, Low 1 / Medium 2 / High 4 / Ultra 6) and the atmospheric-rays toggle (the manual override of the graphics preset), and Phase 4 Planetary Atmosphere controls (scale mode Local World/Planet Scale, planet radius, atmosphere thickness, aerosol density, visibility, cloud atmosphere attenuation) with debug-mode notes. |
| `AtmosphericSdfWidget.hpp/.cpp` | Repeated brush-style SDFs raymarched before the atmosphere: enable, infinite/fading repetition, configurable positioning (Fibonacci / Blue Noise / Perlin FBM) with seed, spacing, jitter (0..0.25 for all modes), `Wind-Driven Positions` toggle (default off, shared wind-field cell drift), Blue Noise note (procedural IGN hash, no texture) and Perlin FBM Frequency (0.01..8) / Octaves (1..8), max distance/steps/fade start/end, 13 SDF primitive types with shape scale, rotation/rotation speed, `Organic Rotation` toggle (default off, per-cell noise-driven tumbling) and type-specific primitive parameters, surface mode (Solid/Water) and brush index (0..255 scene material / water-palette index), Mask section (Disabled / Perlin FBM / Ridged Perlin, Frequency 0.001..4, Octaves 1..8, Threshold 0..1, Min Scale 0.05..1; gated and edge-scaled repetition blobs), plus colour/opacity/emission/roughness. Live user-owned settings outside the season palette. |
| `WaterWidget.hpp/.cpp` | `WaterRenderer` global controls and the authored per-layer `WaterSettings` vector; re-uploads the edited layer. |
| `WindWidget.hpp/.cpp` | Shared wind field (fBm parameters, opt-in tornado slots — all inactive by default) and the optional raymarched wind-surface mode from `Settings::windRaymarch`. |
| `WindParticlesWidget.hpp/.cpp` | Wind-trail presentation (`Settings::windParticles`: count, duration, width, opacity, spawn volume) plus a mirror of the shared wind field. |

## Tabs

`WeatherWidget` maps one tab to each panel: Lights, Sky, Night, Stars, Moon,
Aurora, Clouds, Atmosphere, Atmospheric SDF, Water, Wind and Wind Trails. See
[`../README.md`](../README.md) for the full tab table.

## Related documentation

- [../README.md](../README.md) — the Weather window and its tabs.
- [../API.md](../API.md) — `weather_ui::Context` and the tab draw functions.
- [../../README.md](../../README.md) — the `src/ui/widgets/` folder overview.
- [../../../weather/README.md](../../../weather/README.md) — the settings blocks and weather model the components edit.
- [../../components/README.md](../../components/README.md) — shared ImGui editor building blocks (`WindowGuard`, `ColumnLayout`, field helpers).
