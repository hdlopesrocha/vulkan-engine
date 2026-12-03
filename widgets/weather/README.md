# `widgets/weather/`

The single Weather editor window and all weather-specific tab content. The
window shell only builds the tab bar; `WeatherTabs.*` owns the Weather, Season
and Snow layouts and wraps the shared Light/Sky/Clouds/Atmosphere/Water/Wind
panels for the remaining tabs.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `WeatherWidget.hpp/.cpp` | Window shell: owns the shared sub-panels, builds the `weather_ui::Context` and draws the tab bar. |
| `WeatherTabs.hpp/.cpp` | Tab content: look selection, editable season palette, dynamic-snow editor and the thin wrappers that call each shared panel's `renderContent()`. |

## Tabs

| Tab | Source |
|---|---|
| Weather | `weather_ui::drawWeatherTab` — enable, season/time/weather buttons, transition, progress, summary. |
| Season | `weather_ui::drawSeasonTab` — editable base palette for the active season. |
| Snow | `weather_ui::drawSnowTab` — dynamic snow temperature/lapse, melt/freeze, slope, SDF height, organic noise, colour/roughness and an altitude preview. |
| Light | `LightWidget::renderContent()` |
| Sky | `SkyWidget::renderContent()` |
| Stars | `SkyWidget::renderStarsContent()` — Milky Way, moon distance/orbit/brightness. |
| Clouds | `CloudWidget::renderContent()` |
| Atmosphere | `AtmosphereWidget::renderContent()` |
| Water | `WaterWidget::renderContent()` |
| Wind | `WindWidget::renderContent()` |

Season and Snow edits call `WeatherSystem::notifySeasonEdited()` while Live
Preview is on; otherwise they wait for Apply Now.

## Related documentation

- [../../weather/README.md](../../weather/README.md) — weather/season/snow model and the live settings it drives.
- [../../shaders/includes/weather/README.md](../../shaders/includes/weather/README.md) — the shader snow layer.
- [../README.md](../README.md) — the shared panels composed here.
- [../../docs/weather.md](../../docs/weather.md) — design notes.
