# `weather/`

Application-owned weather, season and time-of-day model. One `State` captures
every atmosphere parameter a look drives, `WeatherSystem` blends between
states and writes them into the live settings blocks the renderers already
read. There is no parallel rendering path: the weather system only authors
values.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WeatherTypes.hpp` | `Season`, `Preset`, `TimeOfDay`, their display names, the flat `State` POD and `lerpState()`. |
| `WeatherSystem.hpp/.cpp` | Built-in season palettes, weather/time-of-day modifiers, transition blend and capture/write of the live settings. |

## Model

A look is the product of three independent selections:

| Layer | Values | Drives |
|---|---|---|
| **Season** | Spring, Summer, Autumn, Winter | Base sun colour/intensity, day/night sky gradients, star/Milky-Way radiance, moon, cloud tint/coverage, fog colour/density, water tint/caustics, wind peak/evolution. |
| **Time of Day** | Dawn, Morning, Noon, Afternoon, Sunset, Night | Sun azimuth/elevation, sun tint and intensity multiplier, additive sky warmth, star visibility. |
| **Weather** | Clear, Partly Cloudy, Overcast, Rain, Storm, Fog, Snow | Cloud coverage/density/exposure/tint, sunlight dimming, sky desaturation/darkening, fog scale, wind scale, star visibility, water/caustic dimming. |

The season owns the colour identity; time of day positions and tints the sun;
weather modulates the rest. The default selection is **Summer / Partly Cloudy /
Afternoon**, which reproduces the engine's pre-weather defaults, so enabling the
system on a fresh scene changes nothing until another selection is made.

`State` is deliberately flat and independent of the UI-facing settings
structs. `WeatherSystem::capture()` samples the current `Light`,
`SkySettings`, `CloudSettings`, `AtmosphereSettings`, water layer 0 and the
shared wind into a `State`; `write()` pushes a `State` back. A selection change
captures the current look, computes the target, and blends every field with
smoothstep over `transitionSeconds` (0 = instant). Once a transition finishes
the system stops writing, so manual edits in the editor tabs stick.

## What it writes

| Target | Fields |
|---|---|
| `Light` | Direction (from azimuth/elevation), colour, intensity. `MyApp` uploads `colour * intensity` as the scene UBO `lightColor`, so the sun disc and every lit surface share one authored colour. |
| `SkySettings` | `horizonColor`, `zenithColor`, `warmth`, `exponent`, `sunFlare`, night colours/intensity, star intensity, Milky-Way photo enable/intensity/tilt/yaw, moon enable/position/size/brightness/earthshine/tint. |
| `CloudSettings` | `cloudTint` (final radiance multiplier), `exposure`, `densityScale`, per-tier coverage/density, shadow strength, silver lining, ambient boost, forward-scattering `g`. |
| `AtmosphereSettings` | Fog colour, height/distance density, Rayleigh/Mie scale, sun scattering and ambient tinting. Quality/step budget stay user-owned. |
| `WaterSettings` | A tint relative to each layer's authored look: `waterColor *= waterTint`, `causticColor *= causticTint`, `reflectionStrength *= waterReflectionScale`, then the app re-uploads every layer's GPU parameters through the configured callback. |
| Wind | `VegetationRenderer::WindSettings::fbmAmplitude` (peak m/s) and `speed` (evolution), the shared fBm field sampled by vegetation, clouds, water and fire. |

Per-tier cloud enable flags, atmosphere quality, water refraction/blur and the
wind field shape are intentionally *not* driven by weather; those are local
quality/look choices authored in their tabs.

## Editing

`widgets/WeatherWidget` is a single window with tabs for Weather, Season,
Light, Sky, Stars (Milky Way + moon), Clouds, Atmosphere, Water and Wind. The
former standalone Light/Sky/Clouds/Atmosphere/Water/Wind windows are no longer
registered; their content is reused inside the weather tabs. Season palette
edits preview live through `notifySeasonEdited()` and can be reset per season.

## Related documentation

- [../widgets/README.md](../widgets/README.md) — the Weather widget and its tabs.
- [../vulkan/renderer/sky/README.md](../vulkan/renderer/sky/README.md) — sky renderer and the `SkyUniform` inputs.
- [../docs/weather.md](../docs/weather.md) — design notes and tuning guide.
- [../docs/celestial-sky.md](../docs/celestial-sky.md) — Milky Way photograph and moon model.
