# `widgets/weather/components/`

The seven environment panels composed by the Weather window
([`../WeatherWidget`](../README.md)). Each one is a full `Widget` subclass with
its own standalone `render()` window for compatibility, plus the
`renderContent()` entry point the Weather tabs call: the tab shell owns the
window and the components draw only their controls.

The panels never own the state they edit. They borrow the live `Light`, the
`SkySettings`/`CloudSettings`/`AtmosphereSettings` blocks (now in
[`weather/`](../../../weather/README.md)), the `WaterRenderer` plus its
`std::vector<WaterSettings>`, and the `VegetationRenderer` that owns the shared
wind field, with `Settings` supplying the wind-trail presentation and raymarch
options.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `LightWidget.hpp/.cpp` | Sun azimuth/elevation, direction, colour and intensity; refreshes its cached values from the live `Light` every frame. |
| `SkyWidget.hpp/.cpp` | Day/night gradient, warmth/exponent, sun flare and star intensity (`renderContent()`), plus the celestial star map and moon controls (`renderStarsContent()`). |
| `CloudWidget.hpp/.cpp` | Three altitude cloud tiers, global wind response, detail, density/shadow strength, cloud tint and lighting. |
| `AtmosphereWidget.hpp/.cpp` | Height/distance fog, Rayleigh/Mie scattering, cloud-shadow softness, quality tier and volumetric budget. |
| `WaterWidget.hpp/.cpp` | `WaterRenderer` global controls and the authored per-layer `WaterSettings` vector; re-uploads the edited layer. |
| `WindWidget.hpp/.cpp` | Shared wind field (fBm parameters, tornado slots) and the optional raymarched wind-surface mode from `Settings::windRaymarch`. |
| `WindParticlesWidget.hpp/.cpp` | Wind-trail presentation (`Settings::windParticles`: count, duration, width, opacity, spawn volume) plus a mirror of the shared wind field. |

## Tabs

`WeatherWidget` maps one tab to each panel: Light, Sky, Stars, Clouds,
Atmosphere, Water, Wind and Wind Trails. See
[`../README.md`](../README.md) for the full tab table.

## Related documentation

- [../README.md](../README.md) — the Weather window and its tabs.
- [../API.md](../API.md) — `weather_ui::Context` and the tab draw functions.
- [../../README.md](../../README.md) — the `widgets/` folder overview.
- [../../../weather/README.md](../../../weather/README.md) — the settings blocks and weather model the components edit.
- [../../components/README.md](../../components/README.md) — shared ImGui editor building blocks (`WindowGuard`, `ColumnLayout`, field helpers).
