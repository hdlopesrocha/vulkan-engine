# `widgets/weather/` API

One window with all weather/environment tabs. Tab content is stateless apart
from the live-preview flag; the edited state lives in `weather::WeatherSystem`
and the shared settings blocks.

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
    bool& livePreview;
};
```

Borrowed references assembled by `WeatherWidget::render()`. `livePreview`
controls whether Season/Snow edits call `notifySeasonEdited()` immediately.

## Classes

### `WeatherWidget` (`WeatherWidget.hpp`)

Single weather editor window.

- `WeatherWidget(weather::WeatherSystem& weather, Light& light, SkySettings& sky, CloudSettings& clouds, AtmosphereSettings& atmosphere, WaterRenderer* waterRenderer, std::vector<WaterSettings>* waterParams, VegetationRenderer* vegetationRenderer, Settings* settings)` — binds the system and live blocks; constructs the shared sub-panels.
- `~WeatherWidget() override` — destroys the composed sub-panels.
- `void render() override` — draws the Weather, Season, Snow, Light, Sky, Stars, Clouds, Atmosphere, Water and Wind tabs.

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
```

`drawLightTab`/`drawSkyTab`/`drawStarsTab`/`drawCloudsTab`/`drawAtmosphereTab`/
`drawWaterTab`/`drawWindTab` call the matching shared panel's `renderContent()`
entry point. `drawSnowTab` edits `WeatherSystem::activeSeasonState().snow`
(Dynamic snow, temperature/lapse, slope, SDF height, colour/roughness).

## Contracts

- The window owns the sub-panel objects; it never owns the settings they edit.
- Season/Snow edits are applied through the weather system (live or Apply Now)
  so transitions and the snow UBO stay consistent.
- The shared panels keep their standalone `render()` entry points, but only
  this window is registered with `WidgetManager`.
