# `src/ui/widgets/weather/` API

One window with all weather/environment tabs. Tab content is stateless apart
from the live-preview flag; the edited state lives in `weather::WeatherSystem`
and the shared settings blocks. The panels each tab draws live in
[`components/`](components/API.md). `weather_ui::Context` lives in
[`Context.hpp`](Context.hpp); `WeatherTabs.hpp` only declares the draw functions.

## Structs

### `weather_ui::Context` (`Context.hpp`)

```cpp
struct Context {
    weather::WeatherSystem& weather;
    LightWidget& light;
    SkyWidget& sky;
    NightWidget& night;
    StarWidget& stars;
    MoonWidget& moon;
    AuroraWidget& aurora;
    CloudWidget& clouds;
    AtmosphereWidget& atmosphere;
    AtmosphericSdfWidget& atmosphericSdf;
    WaterWidget& water;
    WindWidget& wind;
    WindParticlesWidget& windParticles;
    bool& livePreview;
    const WeatherDocumentLibrary* weatherLibrary = nullptr;
    char* importPath = nullptr; size_t importPathSize = 0;
    char* exportId = nullptr; size_t exportIdSize = 0;
    char* exportName = nullptr; size_t exportNameSize = 0;
    char* exportPath = nullptr; size_t exportPathSize = 0;
    std::string* climateStatus = nullptr;
    bool* climateStatusError = nullptr;
};
```

Borrowed references assembled by `WeatherWidget::render()`. `sky` is the day
gradient editor; `night`, `stars`, `moon` and `aurora` bind `sky.night`,
`sky.stars`, `sky.moon` and `sky.aurora` respectively; `moon` also borrows the
active scene's lights/atmosphere pointers for live calculated Moon readouts. `atmosphere` binds
`AtmosphereSettings` and `atmosphericSdf` binds the nested
`AtmosphereSettings::atmosphericSdf` block. `livePreview` controls whether
Season/Snow/Dust edits call `notifySeasonEdited()` immediately.

## Classes

### `WeatherWidget` (`WeatherWidget.hpp`)

Single weather editor window.

- `WeatherWidget(weather::WeatherSystem* weather, lighting::LightCollection* lights, SkySettings& sky, CloudSettings& clouds, AtmosphereSettings& atmosphere, WaterRenderer* waterRenderer, std::vector<WaterSettings>* waterParams, VegetationRenderer* vegetationRenderer, Settings* settings)` — binds the initial scene's system and light collection plus the live blocks; constructs the shared sub-panels, including `NightWidget(sky.night)`, `StarWidget(sky.stars)`, `MoonWidget(sky.moon, lights, &atmosphere)` (rebound with `setLightCollection`/`setAtmosphereSettings` on scene switch), `AuroraWidget(sky.aurora)`, `AtmosphericSdfWidget(atmosphere.atmosphericSdf)` and `WindParticlesWidget(settings, vegetationRenderer)`.
- `~WeatherWidget() override` — destroys the composed sub-panels.
- `void setActiveScene(weather::WeatherSystem* weather, lighting::LightCollection* lights)` — rebinds the editor to the incoming scene's own weather system and lights on a tab switch.
- `void setWeatherLibrary(const WeatherDocumentLibrary*)` — installs the borrowed built-in/installed `.vkweather` library for profile selection and import/export UI.
- `void render() override` — draws the Overview, Climate & Simulation, Season, Snow, Lights, Sky, Night, Stars, Moon, Aurora, Clouds, Atmosphere, Atmospheric SDF, Dust, Water, Wind and Wind Trails sections.

### `VolumetricLightingWidget` (`VolumetricLightingWidget.hpp`)

Dedicated shadow-aware volumetric sunlight/crepuscular-ray editor panel.

- `explicit VolumetricLightingWidget(VolumetricSunlightSettings& settings)` — binds the live `Settings::volumetricSunlight` block (World category, sun icon).
- `void render() override` — draws the sectioned panel window.
- `void renderContent()` — presets/debug selector, master/crepuscular gates, illumination/integration/temporal, sun/shadow/shaft, Rayleigh/Mie phase/colour, height/fog/local density and cloud-shadow controls; applies presets deterministically and sanitises after edits.
- `const VolumetricSunlightSettings& currentSettings() const`.

## Free functions

```cpp
void weather_ui::drawWeatherTab(Context&);
void weather_ui::drawClimateTab(Context&);
void weather_ui::drawSeasonTab(Context&);
void weather_ui::drawSnowTab(Context&);
void weather_ui::drawDustTab(Context&);
void weather_ui::drawLightTab(Context&);
void weather_ui::drawSkyTab(Context&);
void weather_ui::drawNightTab(Context&);
void weather_ui::drawStarTab(Context&);
void weather_ui::drawMoonTab(Context&);
void weather_ui::drawAuroraTab(Context&);
void weather_ui::drawCloudsTab(Context&);
void weather_ui::drawAtmosphereTab(Context&);
void weather_ui::drawAtmosphericSdfTab(Context&);
void weather_ui::drawWaterTab(Context&);
void weather_ui::drawWindTab(Context&);
void weather_ui::drawWindParticlesTab(Context&);
```

`drawLightTab`/`drawSkyTab`/`drawNightTab`/`drawStarTab`/`drawMoonTab`/
`drawAuroraTab`/`drawCloudsTab`/`drawAtmosphereTab`/`drawAtmosphericSdfTab`/
`drawWaterTab`/`drawWindTab`/`drawWindParticlesTab` call the matching shared
panel's `renderContent()` entry point in [`components/`](components/API.md).

`drawWeatherLabTab` draws the Weather & Climate Lab page: live weather map with field overlays/wind vectors/editable regions/fronts, atmospheric/timeline controls, checkpoints, A/B experiment compare, scenario save/load and a vertical diagnostic cross-section; it edits `WeatherSystem::weatherEvolution()`/`weatherLab()` directly. `drawAtmosphereTab` edits the live `AtmosphereSettings` block through
`AtmosphereWidget::renderContent()`: atmospheric model (Artistic
Gradient/Physical Scattering), Rayleigh/Mie/absorption/multi-scattering/sky
exposure/sun attenuation/ambient sky light, terrain-aware local-fog
density/height/range/wind response, cloud-shadow softness, quality tier
(Low/Medium/High/Ultra) and volumetric-step override (0 = tier budget). These
Phase 9 fields are user-owned and never overwritten by weather transitions.
`drawWeatherTab` shows the computed target's `night`, `stars`, `moon` and
`aurora` groups (aurora enabled/type display name/intensity/iterations, the
last as chaos-game steps per compute sample chain), a live Atmospheric SDF summary from
`ctx.atmosphericSdf.currentSettings()` (enabled, type name, spacing, opacity)
and derives the apparent moon diameter from the live `ctx.moon.settings()`
(phase-eccentricity distance). The Atmospheric SDF tab edits the live block
with configurable Positioning (Fibonacci / Blue Noise / Perlin FBM), Seed and
Jitter for all modes, a default-off Wind-Driven Positions toggle, a Blue Noise
note (procedural interleaved-gradient noise hash, no texture lookup), Perlin
FBM Frequency (0.01..8) / Octaves (1..8) controls when Perlin FBM is selected,
and a default-off Organic Rotation toggle in the SDF Shape section whose
per-cell noise-driven tumbling replaces the uniform world-Y spin
(`Rotation Speed` then scales the tumble rate, 0 = intrinsic 0.5 rad/s). `drawSeasonTab` edits `WeatherSystem::activeSeasonState()`,
including the selected palette's `aurora` block (enable, **Aurora Type** combo
over `kAuroraTypeNames`, intensity, speed, coverage, height, twist, glow,
clamped IFS iterations 8..48 (chaos-game steps per compute sample chain),
low/high colours), and notes that the Aurora tab is the immediate live editor.
`drawAuroraTab` calls `ctx.aurora.renderContent()`; when it returns `true` it
copies `ctx.aurora.currentSettings()` into
`ctx.weather.activeSeasonState().aurora` and calls
`ctx.weather.notifySeasonEdited()`, so live edits persist across transitions.
When `ctx.weather.enabled()` and
`ctx.weather.computeTarget().sunElevationDeg > 0` it also draws a night-only
note and a **Switch to Night** button that calls
`ctx.weather.setTimeOfDay(weather::TimeOfDay::Night)`.
`drawSnowTab` edits `WeatherSystem::activeSeasonState().snow` (dynamic snow,
temperature/lapse, slope, SDF height, colour/roughness).
`drawDustTab` edits `WeatherSystem::activeSeasonState().dust` (`weather::DustSettings`):
master enable, density (0..2), coverage (0..1), brightness (0..3), colour,
base height (-500..5000 m), layer height (1..500 m), noise scale
(0.0005..0.2 1/m), octaves (1..6), turbulence (0..1), domain warp (0..4),
speed (0..5), wind response (0..4), raymarch steps (8..64) and max distance
(10..2000 m). Controls clamp to those ranges after editing. Dust is a
procedural post-process volume (3D noise/FBM/turbulence/domain warping, no
particles) driven by the shared wind field and composited before the
atmosphere; weather transitions blend its density (presets only multiply
density — Storm 1.10, Fog 1.00 — and never force `enabled` on; dry climate
palettes/events and explicit Dust-tab edits own the layer). `drawWeatherTab`
also shows a Dust summary line from `computeTarget().dust` (enabled, density,
height, coverage).

## Contracts

- The window owns the twelve `components/` sub-panel objects; it never owns the
  settings they edit.
- Season/Snow/Dust edits are applied through the weather system (live or Apply
  Now) so transitions and the snow/dust blocks stay consistent. Atmospheric SDF edits are
  live user-owned settings outside `WeatherSystem::State` and season palettes.
- The components keep their standalone `render()` entry points, but only this
  window is registered with `WidgetManager`.
- See [components/API.md](components/API.md) for the per-component constructors
  and `renderContent()` entry points.

### Sections instead of tabs

`WeatherPage.hpp` defines the `WeatherPage` enum; `WeatherWidget::pageName(WeatherPage)` returns section names. `WeatherWidget::setPage(WeatherPage)` and the submenu-style `SelectionMenuField` replace the former ImGui tab bar; the main `Environment > Weather` menu exposes the same sections.


`drawClimateTab(Context&)` renders the installed climate profile selector,
metadata/classification/description/region, live phase/date/time/weather/
temperature/humidity/wind/precipitation/cloud/visibility/daylight/sunrise/
sunset/time-remaining/event/aurora readouts, **Day Duration** (default
24 min/day, adjustable 1..1440), independent simulation speed, Pause/Resume/
Reset, date/time setters, automatic weather/astronomy/advance checkboxes,
manual preset/aurora override and return-to-automatic controls, `.vkweather`
import path and export id/name/path fields, and status/error text. `drawAuroraTab`
adds climate suitability/activity/event/visibility/intensity/probability/type
readouts and a **Manual Aurora Override** checkbox before the preserved
`AuroraWidget` tuning controls. `WeatherPage` adds `Climate` between Overview
and Season. Editing any panel never modifies the built-in profile files;
`exportCurrentAsWeatherDocument`/UI export creates a new profile under the
authored ID/path and refuses to overwrite built-in library filenames.

## `weather_ui::drawPrecipitationTab(Context& ctx)`

Draws the Precipitation & Thunderstorm Weather section (see `WeatherPage::Precipitation`): condition selector, automatic/manual controls (`setPrecipitationKind`, `setAutomaticPrecipitation`, `setPrecipitationIntensityOverride`), all rain/storm/lightning/thunder and surface-water/grid sliders bound to the live `PrecipitationSettings` and `SurfaceWaterSettings` blocks, plus lightning runtime counters.

## WaterWidget overhaul (water rendering)

`WaterWidget` (`components/WaterWidget.hpp/.cpp`) keeps constructor `(WaterRenderer*, std::vector<WaterSettings>*)`, `render()` and `renderContent()`. It adds a `selectedWaveBand` editor index and Environment Profile/Sub-Profile combos backed by `WaterProfiles::apply`, plus sections Environment, Waves, Shoreline, Surface Detail, Foam, Optical, Flow, Weather Response and Quality/Performance. All controls edit live `WaterSettings` fields and call `WaterRenderer::updateGPUParamsForLayer` after `WaterProfiles::clamp`.
