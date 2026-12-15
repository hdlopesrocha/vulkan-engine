# `widgets/weather/` API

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
};
```

Borrowed references assembled by `WeatherWidget::render()`. `sky` is the day
gradient editor; `night`, `stars`, `moon` and `aurora` bind `sky.night`,
`sky.stars`, `sky.moon` and `sky.aurora` respectively. `atmosphere` binds
`AtmosphereSettings` and `atmosphericSdf` binds the nested
`AtmosphereSettings::atmosphericSdf` block. `livePreview` controls whether
Season/Snow edits call `notifySeasonEdited()` immediately.

## Classes

### `WeatherWidget` (`WeatherWidget.hpp`)

Single weather editor window.

- `WeatherWidget(weather::WeatherSystem* weather, lighting::LightCollection* lights, SkySettings& sky, CloudSettings& clouds, AtmosphereSettings& atmosphere, WaterRenderer* waterRenderer, std::vector<WaterSettings>* waterParams, VegetationRenderer* vegetationRenderer, Settings* settings)` — binds the initial scene's system and light collection plus the live blocks; constructs the shared sub-panels, including `NightWidget(sky.night)`, `StarWidget(sky.stars)`, `MoonWidget(sky.moon)`, `AuroraWidget(sky.aurora)`, `AtmosphericSdfWidget(atmosphere.atmosphericSdf)` and `WindParticlesWidget(settings, vegetationRenderer)`.
- `~WeatherWidget() override` — destroys the composed sub-panels.
- `void setActiveScene(weather::WeatherSystem* weather, lighting::LightCollection* lights)` — rebinds the editor to the incoming scene's own weather system and lights on a tab switch.
- `void setLightCollection(lighting::LightCollection* lights)` — rebinds only the Lights tab (used by the per-frame light target refresh).
- `void render() override` — draws the Weather, Season, Snow, Lights, Sky, Night, Stars, Moon, Aurora, Clouds, Atmosphere, Atmospheric SDF, Water, Wind and Wind Trails tabs.

## Free functions

```cpp
void weather_ui::drawWeatherTab(Context&);
void weather_ui::drawSeasonTab(Context&);
void weather_ui::drawSnowTab(Context&);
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

`drawWeatherTab` shows the computed target's `night`, `stars`, `moon` and
`aurora` groups (aurora enabled/intensity/iterations, the last as chaos-game
steps per compute sample chain), a live Atmospheric SDF summary from
`ctx.atmosphericSdf.currentSettings()` (enabled, type name, spacing, opacity)
and derives the apparent moon diameter from the live `ctx.moon.settings()`
(phase-eccentricity distance). The Atmospheric SDF tab edits the live block
with configurable Positioning (Fibonacci / Blue Noise / Perlin FBM), Seed and
Jitter for all modes, a Blue Noise note (procedural interleaved-gradient noise
hash, no texture lookup), and Perlin FBM Frequency (0.01..8) / Octaves (1..8)
controls when Perlin FBM is selected. `drawSeasonTab` edits `WeatherSystem::activeSeasonState()`,
including the selected palette's `aurora` block (enable, intensity, speed,
coverage, height, twist, glow, clamped IFS iterations 8..48 (chaos-game steps
per compute sample chain), low/high colours), and notes that the Aurora tab is
the immediate live editor.
`drawSnowTab` edits `WeatherSystem::activeSeasonState().snow` (dynamic snow,
temperature/lapse, slope, SDF height, colour/roughness).

## Contracts

- The window owns the twelve `components/` sub-panel objects; it never owns the
  settings they edit.
- Season/Snow edits are applied through the weather system (live or Apply Now)
  so transitions and the snow UBO stay consistent. Atmospheric SDF edits are
  live user-owned settings outside `WeatherSystem::State` and season palettes.
- The components keep their standalone `render()` entry points, but only this
  window is registered with `WidgetManager`.
- See [components/API.md](components/API.md) for the per-component constructors
  and `renderContent()` entry points.
