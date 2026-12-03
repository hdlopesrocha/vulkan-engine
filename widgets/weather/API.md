# `widgets/weather/` API

One window with all weather/environment tabs. Tab content is stateless apart
from the live-preview flag; the edited state lives in `weather::WeatherSystem`
and the shared settings blocks. The panels each tab draws live in
[`components/`](components/API.md).

## Structs

### `weather_ui::Context`

```cpp
struct Context {
    weather::WeatherSystem& weather;
    LightWidget& light;
    SkyWidget& sky;
    CloudWidget& clouds;
    AtmosphereWidget& atmosphere;
    WaterWidget& water;
    WindWidget& wind;
    WindParticlesWidget& windParticles;
    bool& livePreview;
};
```

Borrowed references assembled by `WeatherWidget::render()`. `livePreview`
controls whether Season/Snow edits call `notifySeasonEdited()` immediately.

## Classes

### `WeatherWidget` (`WeatherWidget.hpp`)

Single weather editor window.

- `WeatherWidget(weather::WeatherSystem& weather, Light& light, SkySettings& sky, CloudSettings& clouds, AtmosphereSettings& atmosphere, WaterRenderer* waterRenderer, std::vector<WaterSettings>* waterParams, VegetationRenderer* vegetationRenderer, Settings* settings)` — binds the system and live blocks; constructs the shared sub-panels, including `WindParticlesWidget(settings, vegetationRenderer)`.
- `~WeatherWidget() override` — destroys the composed sub-panels.
- `void render() override` — draws the Weather, Season, Snow, Light, Sky, Stars, Clouds, Atmosphere, Water, Wind and Wind Trails tabs.

## Free functions

```cpp
void weather_ui::drawWeatherTab(Context&);
void weather_ui::drawSeasonTab(Context&);
void weather_ui::drawSnowTab(Context&);
void weather_ui::drawLightTab(Context&);
void weather_ui::drawSkyTab(Context&);
void weather_ui::drawStarsTab(Context&);
void weather_ui::drawCloudsTab(Context&);
void weather_ui::drawAtmosphereTab(Context&);
void weather_ui::drawWaterTab(Context&);
void weather_ui::drawWindTab(Context&);
void weather_ui::drawWindParticlesTab(Context&);
```

`drawLightTab`/`drawSkyTab`/`drawStarsTab`/`drawCloudsTab`/`drawAtmosphereTab`/
`drawWaterTab`/`drawWindTab`/`drawWindParticlesTab` call the matching shared
panel's `renderContent()` entry point in [`components/`](components/API.md).
`drawSnowTab` edits `WeatherSystem::activeSeasonState().snow`
(Dynamic snow, temperature/lapse, slope, SDF height, colour/roughness).

## Contracts

- The window owns the seven `components/` sub-panel objects; it never owns the
  settings they edit.
- Season/Snow edits are applied through the weather system (live or Apply Now)
  so transitions and the snow UBO stay consistent.
- The components keep their standalone `render()` entry points, but only this
  window is registered with `WidgetManager`.
- See [components/API.md](components/API.md) for the per-component constructors
  and `renderContent()` entry points.
