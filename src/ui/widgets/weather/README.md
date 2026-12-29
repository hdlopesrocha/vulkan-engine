# `src/ui/widgets/weather/`

The single Weather editor window and all weather-specific tab content. The
window shell only builds the tab bar; `WeatherTabs.*` owns the Weather, Season,
Snow, Dust and Precipitation layouts and wraps the shared panels in
[`components/`](components/README.md) for the remaining tabs.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WeatherWidget.hpp/.cpp` | Window shell: owns the shared sub-panels, builds the `weather_ui::Context` and draws the tab bar. Rebinds the whole editor to the active scene's own `WeatherSystem` and light collection on a scene switch. |
| `Context.hpp` | `weather_ui::Context`: borrowed references the window assembles for the tab draw functions. |
| `WeatherTabs.hpp/.cpp` | Tab content: look selection, editable season palette, dynamic-snow and procedural-dust editors and the thin wrappers that call each shared panel's `renderContent()`. |
| `VolumetricLightingWidget.hpp/.cpp` | Dedicated **Volumetric Lighting** panel (`WidgetCategory::World`, also available from `Environment > Atmosphere > Volumetric Lighting`) editing `Settings::volumetricSunlight`: preset selector (Disabled, Subtle Clear Atmosphere, Bright Sunlight, Forest Sunbeams, Indoor Window Rays, Misty Morning, Dense Fog, Cinematic God Rays), enable/crepuscular toggles, intensity/scattering/distance/density/resolution/samples/early-out, sun/shadow/shaft controls, Rayleigh/Mie/anisotropy/forward/backward/colour, height/fog/scale-height/local density, cloud shadows, temporal controls and the six volumetric debug views. |
| `components/` | The twelve weather component panels owned by the window: Lights, Sky, Night, Stars, Moon, Aurora, Clouds, Atmosphere, Atmospheric SDF, Water, Wind and Wind Trails. See [components/README.md](components/README.md). |

## Tabs

| Tab | Source |
|---|---|
| Weather | `weather_ui::drawWeatherTab` — enable, climate profile/phase/date/time/day-duration/speed summary when a `.vkweather` profile is attached, season/time/weather buttons, continuous Season Slide scrubber, transition, progress, summary. |
| Climate | `weather_ui::drawClimateTab` — installed `.vkweather` profile selector and metadata/phase/date/time/temperature/humidity/wind/precipitation/cloud/visibility/daylight/sunrise/sunset/time-remaining/event/aurora readouts; **Day Duration** (default 24 min/day, scene-owned, independent of simulation speed), Pause/Resume/Reset, date/time setters, Auto Advance/Automatic Weather/Automatic Day/Night, manual weather preset/aurora overrides, Return to Automatic Weather, `.vkweather` import/export under new IDs/paths (refuses built-in overwrite). |
| Season | `weather_ui::drawSeasonTab` — editable base palette for the active season. |
| Snow | `weather_ui::drawSnowTab` — dynamic snow temperature/lapse, melt/freeze, slope, SDF height, organic noise, colour/roughness and an altitude preview. |
| Precipitation | `weather_ui::drawPrecipitationTab` — condition selector (8 conditions), automatic/manual control, rain density/velocity/drop size, wind/turbulence, cloud coverage/darkness/visibility, lightning frequency/intensity/duration/bolt width, thunder volume/audio enable, surface-water enable + accumulation/evaporation/retention/runoff/flow resistance/drainage/puddle/ripple/wetness/grid controls. |
| Dust | `weather_ui::drawDustTab` — procedural post-process dust volume (no particles): enable, density/coverage/brightness/colour, base height and layer thickness, 3D noise scale, FBM octaves, turbulence, animated domain warp, speed/wind response, raymarch steps and max distance; edits the active season's `dust` palette block. |
| Lights | `LightWidget::renderContent()` — active scene's light collection: create/delete/duplicate/rename, enable/disable and type-specific directional/point properties. |
| Sky | `SkyWidget::renderContent()` — day gradient only (mode, horizon/zenith, warmth, exponent, sun flare). |
| Night | `NightWidget::renderContent()` — night horizon/zenith colours and night intensity. |
| Stars | `StarWidget::renderContent()` — procedural star intensity and the real Milky-Way photo (enable, intensity, galactic tilt, yaw). |
| Moon | `MoonWidget::renderContent()` — physical Moon controls (enable, base position, distance/eccentricity, orbit, brightness/earthshine/tint), Moon Illusion (enable, max magnification, horizon influence, curve), atmospheric refraction/vertical compression and halo, Moonlight (enable, intensity, colour, phase radiometric vs linear, atmospheric attenuation, shadows/softness), Realistic/Cinematic/Exaggerated preset buttons and live calculated readouts (physical/apparent diameter, magnification, elevation, refraction, compression, transmittance, illuminated fraction/phase name, Moonlight intensity). |
| Aurora | climate suitability/activity/visibility/intensity/event/probability/type summary plus **Manual Aurora Override** when a `.vkweather` profile is attached; `AuroraWidget::renderContent()` — Type combo before tuning (IFS Fractal, Ridged Noise, Plasma Curtain, Plasma Vortex, Vertical Volumetric), master enable, intensity, speed, coverage, height, nonlinear twist/warp, Gaussian glow, IFS iterations (8..48 chaos-game steps per compute sample chain; IFS-only/disabled for procedural types) and low/high colours. Live edits sync back into the active season palette; the tab shows a night-only note and **Switch to Night** button when weather is enabled and the target sun is above the horizon. |
| Clouds | `CloudWidget::renderContent()` |
| Atmosphere | `AtmosphereWidget::renderContent()` — physical model selector (Artistic Gradient / Physical Scattering), absorption/multi-scattering/sky exposure/sun attenuation/ambient sky light, terrain-aware local fog density/height/range/wind response, four-tier quality (Low/Medium/High/Ultra), volumetric-step override (0 = tier budget) and the atmospheric-rays toggle. |
| Atmospheric SDF | `AtmosphericSdfWidget::renderContent()` — repeated brush-style SDFs with configurable Positioning (Fibonacci / Blue Noise / Perlin FBM), seed/spacing/jitter, Wind-Driven Positions toggle (default off), Perlin FBM Frequency (0.01..8) and Octaves (1..8), infinite/fade repetition (max distance/steps/fade), shape type plus scale, rotation/rotation speed with Organic Rotation toggle (default off) and type-specific primitive parameters, surface mode (Solid/Water) and brush index (0..255), Mask controls (Disabled / Perlin FBM / Ridged Perlin, Frequency 0.001..4, Octaves 1..8, Threshold 0..1, Min Scale 0.05..1), and colour/opacity/emission/roughness. |
| Water | `WaterWidget::renderContent()` — Environment Profile + Sub-Profile selectors (loads coherent presets from `WaterProfiles`, editable afterwards, Reset to Profile) and organized sections: Environment (colour/depth/transparency/absorption/turbidity/scattering), Waves (spectrum model, component count, height/period/speed/steepness, direction/spread, cross-swell, grouping/phase variation, per-band editor, wind drive), Shoreline (shoaling/breaking/refraction/run-up/backwash/swash/wet sand/contact foam), Surface Detail (ripple/detail/roughness/noise), Foam (whitecap/breaking/turbulence/splash/crest/decay/noise), Optical (reflection/Fresnel/F0/roughness/refraction/IOR/glitter/caustics/volumetric/blur), Flow (mode/speed/direction/turbulence/obstacle/sediment/vertical drop/terrain-derived), Weather Response (rain/wind/splash), Quality/Performance (simulation/reflection/refraction quality, wave/detail LOD). Every control clamps and uploads `WaterSettings` to the layer GPU params. |
| Wind | `WindWidget::renderContent()` |
| Wind Trails | `WindParticlesWidget::renderContent()` — trail presentation from `Settings::windParticles` plus the shared wind field. |

The four celestial tabs edit the matching `NightSettings`, `StarSettings`,
`MoonSettings` and `AuroraSettings` blocks nested in `SkySettings`
(`sky.night`, `sky.stars`, `sky.moon`, `sky.aurora`), so the weather system can
blend each group independently. The Season tab also exposes the selected
palette's `aurora` block (including its **Aurora Type** combo) for blending;
the Aurora tab is the immediate live editor whose edits are mirrored into the
active season palette with `notifySeasonEdited()`, so type/enable/values
survive time-of-day/weather/season transitions. The Atmospheric SDF tab edits the independent
`AtmosphereSettings::atmosphericSdf` block live: it is not part of
`WeatherSystem` state or the season palettes, and `SkySphere` reads it every
frame.

Season, Snow and Dust edits call `WeatherSystem::notifySeasonEdited()` while
Live Preview is on; otherwise they wait for Apply Now. Aurora tab live edits
sync into `activeSeasonState().aurora` and call `notifySeasonEdited()` directly;
on a daytime target the tab offers a **Switch to Night** shortcut. Weather presets and
transitions blend the dust density multiplier but never enable dust on their
own (Storm/Fog leave it off; dry climates/events and explicit Dust edits own
the volume), and the volume is driven by the shared wind field and composited
before the atmosphere. Lights and the weather panels
always edit the active scene's own document; switching tabs preserves each
scene's light and weather configuration and clears any selected-light reference
into the outgoing scene.

## Related documentation

- [../../weather/README.md](../../weather/README.md) — weather/season/snow model and the live settings it drives.
- [../../shaders/includes/weather/README.md](../../shaders/includes/weather/README.md) — the shader snow layer.
- [../README.md](../README.md) — the `src/ui/widgets/` folder overview.
- [components/README.md](components/README.md) — the shared panels composed as tabs.
- [../../docs/specs/weather.md](../../docs/specs/weather.md) — design notes.

### Sections instead of tabs

`WeatherPage.hpp` defines the `WeatherPage` enum; `WeatherWidget::pageName(WeatherPage)` returns section names. `WeatherWidget::setPage(WeatherPage)` and the submenu-style `SelectionMenuField` replace the former ImGui tab bar; the main `Environment > Weather` menu exposes the same sections.


## Climate profile and simulation integration

`WeatherWidget` takes a borrowed `WeatherDocumentLibrary*` via
`setWeatherLibrary()` and shows the active scene's `WeatherClimateSnapshot`
readouts. The Climate page can select any installed profile without resetting
the scene's day duration/date/time/speed/seed, adjust `Day Duration`
(24 min/day default), `Simulation Speed`, pause/resume/reset, set simulated
date/time, toggle automatic weather/astronomy/advance, choose manual preset or
aurora override, import a `.vkweather` file, or export the current WeatherWidget
look as a new `.vkweather` ID/path. Built-in library files are never overwritten
implicitly. Existing Weather/Season/Snow/Dust/Lights/Sky/Night/Stars/Moon/
Aurora/Clouds/Atmosphere/Atmospheric SDF/Water/Wind/Wind Trails pages are
preserved; manual tab edits never write back to the `.vkweather` library.

## Precipitation & Thunderstorm section

`WeatherPage::Precipitation` (`Precipitation & Thunderstorm`) is drawn by `weather_ui::drawPrecipitationTab()` in `WeatherTabs.cpp`. It exposes the eight precipitation conditions, automatic/manual weather control, intensity override, rain density/velocity/drop size, wind direction/strength/turbulence, cloud coverage/darkness/visibility, lightning frequency/intensity/duration/bolt width, thunder volume/audio enable, surface-water enable, accumulation/evaporation/retention/runoff/flow resistance/drainage, puddle threshold/sensitivity, ripple intensity, wetness response/drying, max depth and grid/pool size. Controls write the live `PrecipitationSettings`/`SurfaceWaterSettings` blocks directly.

The Weather & Climate Lab is the `Lab` section of the same window (`drawWeatherLabTab`): interactive pannable/zoomable map (left select/drag, middle pan, wheel zoom) with 13 live field overlays/legends, wind vectors, width-banded/ticked fronts and editable pressure/front/storm/convective/precipitation/wind systems (list, name/type/property editor, front point drawing), atmospheric and timeline controls, checkpoints, A/B experiment comparison, named `.vkweatherlab` save/load and a rich 0–12 km vertical cross-section (temperature, humidity, cloud, cloud base/top, precipitation, vertical motion, convection, wind arrows). It edits the scene WeatherSystem’s shared evolution/lab model.
