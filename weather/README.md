# `weather/`

Application-owned weather, season and time-of-day model. One `State` captures
every atmosphere parameter a look drives, `WeatherSystem` blends between
states and writes them into the live settings blocks the renderers already
read. There is no parallel rendering path: the weather system only authors
values.

The authored settings blocks it drives are plain POD structs that live here
(`SkySettings`, `NightSettings`, `StarSettings`, `MoonSettings`,
`CloudSettings`, `AtmosphereSettings`, `WindSettings`, `SnowSettings`). The
renderers keep pointers to the single live instances that the app owns; the
editor tabs under `widgets/weather/` bind to the same objects.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WeatherTypes.hpp` | `Season`, `Preset`, `TimeOfDay`, their display names, the `State` POD (day sky, nested `night`/`stars`/`moon` blocks, clouds, fog, water, wind, foliage, `snow`) and `lerpState()`. |
| `SnowSettings.hpp` | Dynamic ground-snow block: temperature/lapse, melt/freeze, slope, organic noise, SDF height, colour and roughness; `lerpSnow()`. |
| `SkySettings.hpp` | Sky dome authoring block: day gradient plus the nested `NightSettings night`, `StarSettings stars` and `MoonSettings moon` blocks. Read by the sky renderer and the Sky/Night/Stars/Moon tabs. |
| `NightSettings.hpp` | Night gradient (horizon/zenith colour and intensity) the shader fades into as the sun sets. |
| `StarSettings.hpp` | Procedural star intensity and the real Milky Way photo (enable, radiance, galactic tilt/yaw). |
| `MoonSettings.hpp` | Moon enable, base position, physical distance/eccentricity, live orbit phase/rate/inclination, brightness, earthshine and tint; `kMoonRadiusKm`. |
| `CloudSettings.hpp` | Three altitude cloud tiers, global wind response, detail, tint and lighting. Read by the sky/cloud passes and the Clouds tab. |
| `AtmosphereSettings.hpp` | Height/distance fog, Rayleigh/Mie scattering, cloud-shadow softness, quality tier and volumetric step budget. Read by the sky UBO fill and the Atmosphere tab. |
| `WindSettings.hpp` | Shared ambient wind block: fBm velocity field terms plus the per-blade sway detail. Owned here, instanced by `VegetationRenderer` and driven by weather. |
| `WeatherSystem.hpp/.cpp` | Built-in season palettes, weather/time-of-day modifiers, transition blend, dynamic snow block and capture/write of the live settings. |


## Model

A look is the product of three independent selections:

| Layer | Values | Drives |
|---|---|---|
| **Season** | Spring, Summer, Autumn, Winter | Base sun colour/intensity, day/night sky gradients, star/Milky-Way radiance, moon, cloud tint/coverage, fog colour/density, water tint/caustics, wind peak/evolution, ground-snow temperature/amount, foliage tint/strength. |
| **Time of Day** | Dawn, Morning, Noon, Afternoon, Sunset, Night | Sun azimuth/elevation, sun tint and intensity multiplier, additive sky warmth, star visibility, air-temperature offset. |
| **Weather** | Clear, Partly Cloudy, Overcast, Rain, Storm, Fog, Snow | Cloud coverage/density/exposure/tint, sunlight dimming, sky desaturation/darkening, fog scale, wind scale, star visibility, water/caustic dimming, snow amount/temperature. |

The season owns the colour identity; time of day positions and tints the sun;
weather modulates the rest. The default selection is **Summer / Partly Cloudy /
Afternoon**, which reproduces the engine's pre-weather defaults, so enabling the
system on a fresh scene changes nothing until another selection is made.

`State` is deliberately GPU-independent and groups the celestial/snow values
into the same POD blocks the renderers read. `WeatherSystem::capture()` samples
the current `Light`, `SkySettings`, `CloudSettings`, `AtmosphereSettings`,
water layer 0 and the shared `WindSettings` into a `State`; `write()` pushes a
`State` back. A selection change captures the current look, computes the
target, and blends every field with smoothstep over `transitionSeconds`
(0 = instant). Once a transition finishes the system stops writing, so manual
edits in the editor tabs stick.

## What it writes

| Target | Fields |
|---|---|
| `Light` | Direction (from azimuth/elevation), colour, intensity. `MyApp` uploads `colour * intensity` as the scene UBO `lightColor`, so the sun disc and every lit surface share one authored colour. |
| `SkySettings` | `horizonColor`, `zenithColor`, `warmth`, `exponent`, `sunFlare`; `night.horizon`/`night.zenith`/`night.intensity`; `stars.intensity`, `stars.mapEnabled`/`mapIntensity`/`mapTiltDeg`/`mapYawDeg`; `moon.enabled`/`azimuthDeg`/`elevationDeg`/`distanceKm`/`distanceVariationKm`/`autoOrbit`/`orbitInclinationDeg`/`orbitSpeed`/`brightness`/`earthshine`/`tint`. `moon.orbitPhaseDeg` stays live and is never authored. |
| `CloudSettings` | `cloudTint` (final radiance multiplier), `exposure`, `densityScale`, per-tier coverage/density, shadow strength, silver lining, ambient boost, forward-scattering `g`. |
| `AtmosphereSettings` | Fog colour, height/distance density, Rayleigh/Mie scale, sun scattering and ambient tinting. Quality/step budget stay user-owned. |
| `WaterSettings` | A tint relative to each layer's authored look: `waterColor *= waterTint`, `causticColor *= causticTint`, `reflectionStrength *= waterReflectionScale`, then the app re-uploads every layer's GPU parameters through the configured callback. |
| Snow (`SnowSettings`) | Live block uploaded in the sky UBO: temperature/lapse/melt/freeze, amount, SDF height, slope thresholds, organic noise, colour/roughness. The raymarch folds it into the field and the solid shader blends the albedo. |
| Foliage | `foliageTint` and `foliageTintStrength` are uploaded in the scene UBO. `shaders/includes/weather/Foliage.glsl` applies them to grass blades/impostors, `MaterialKind::Foliage` solid materials (grass biome layers + tree leaves) and tree impostors, preserving the albedo luminance. |
| Wind (`WindSettings`) | `fbmAmplitude` (peak m/s) and `speed` (evolution) only; the rest of the block (fBm shape, per-blade sway) stays authored in the Wind tab. The single live instance is `VegetationRenderer::getWindSettings()` and feeds vegetation, clouds, water and fire. |

Per-tier cloud enable flags, atmosphere quality, water refraction/blur and the
wind field shape are intentionally *not* driven by weather; those are local
quality/look choices authored in their tabs.

## Editing

`widgets/weather/WeatherWidget` is a single window with tabs for Weather,
Season, Snow, Light, Sky, Night, Stars, Moon, Clouds, Atmosphere, Water, Wind
and Wind Trails. The former standalone Light/Sky/Clouds/Atmosphere/Water/Wind
windows are no longer registered; their content lives in
`widgets/weather/components/` and is reused inside the weather tabs. Season
palette edits preview live through `notifySeasonEdited()` and can be reset per
season.

## Moon

The moon's apparent radius is `asin(1737.4 km / distance)`, so the mean
384400 km distance gives the real ~0.52° diameter; eccentricity moves it
between ~0.49° and ~0.56°. Auto orbit advances the live phase at the real
27.32-day sidereal rate scaled by `moon.orbitSpeed`, adds it to the authored
base azimuth and wobbles the elevation by the 5.145° orbital inclination. The
lit fraction still comes from the live sun direction, so the phase follows the
moon's actual sky position. Weather writes every other moon field but saves and
restores `moon.orbitPhaseDeg` around the copy, so a season/preset/time change
never resets a running orbit.

## Headless selection

`WeatherSystem::applyEnvOverrides()` reads `VULKAN_SEASON`, `VULKAN_WEATHER`
and `VULKAN_TIME` to select a look at boot, plus `VULKAN_SNOW`,
`VULKAN_SNOW_AMOUNT`, `VULKAN_SNOW_TEMP` and `VULKAN_SNOW_HEIGHT` to force the
ground-snow block for captures.

## Related documentation

- [../widgets/weather/README.md](../widgets/weather/README.md) — the Weather widget tabs.
- [../shaders/includes/weather/README.md](../shaders/includes/weather/README.md) — the sky/cloud/snow/wind/water shader modules.
- [../widgets/README.md](../widgets/README.md) — widget index, including the shared Light/Sky/Night/Stars/Moon/Clouds/Atmosphere/Water/Wind components.
- [../vulkan/renderer/sky/README.md](../vulkan/renderer/sky/README.md) — sky renderer and the `SkyUniform` inputs.
- [../docs/weather.md](../docs/weather.md) — design notes and tuning guide.
- [../docs/celestial-sky.md](../docs/celestial-sky.md) — Milky Way photograph and moon model.
