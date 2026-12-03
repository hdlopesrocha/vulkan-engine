# `widgets/weather/components/` API

The seven weather component panels. Every class derives `Widget`, keeps a
standalone `render()` window and exposes a window-less `renderContent()` entry
point used by the Weather tabs. Constructors borrow their edited state; nothing
here is owned.

## Classes

### `LightWidget` (`LightWidget.hpp`)

Sun azimuth/elevation, direction, colour and intensity editor.

- `LightWidget(Light* light)` — binds the light (not owned) and reads its current direction/colour.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the controls without opening a window (Weather panel's Light tab) and refreshes the cached azimuth/elevation/colour/intensity from the live light each frame. Elevation is authored **above the horizon** (`+90` = zenith); `Light::setFromSpherical` stores the direction from the light toward the scene, so the boundary negates it.

### `SkyWidget` (`SkyWidget.hpp`)

Sky mode, colours, celestial star map, moon and sun-flare editor.

- `explicit SkyWidget(SkySettings& settings)` — binds the settings block.
- `void render() override` — draws the full panel (gradient + celestial sections).
- `void renderContent()` — day/night gradient, warmth, exponent, sun flare and star intensity (Weather panel's Sky tab).
- `void renderStarsContent()` — Milky Way photo and moon controls (Weather panel's Stars tab).
- `const SkySettings& getSettings() const` — live settings accessor used by the Weather look summary (apparent moon diameter).

### `CloudWidget` (`CloudWidget.hpp`)

Three-tier volumetric cloud editor bound to caller-owned settings.

- `explicit CloudWidget(CloudSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Clouds tab).

### `AtmosphereWidget` (`AtmosphereWidget.hpp`)

Atmosphere panel bound to caller-owned settings: height/distance fog, scattering and the volumetric quality tier.

- `explicit AtmosphereWidget(AtmosphereSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Atmosphere tab).

### `WaterWidget` (`WaterWidget.hpp`)

`WaterRenderer` controls and the authored per-layer `WaterSettings` vector.

- `WaterWidget(WaterRenderer* renderer_, std::vector<WaterSettings>* params_)` — binds the renderer and parameter vector (none owned).
- `void render() override` — draws the global controls and the selected layer.
- `void renderContent()` — draws the per-layer sections without opening a window (Weather panel's Water tab) and re-uploads the edited layer.

### `WindWidget` (`WindWidget.hpp`)

Shared wind field and tornado slot editor with an optional raymarched wind-surface mode.

- `explicit WindWidget(VegetationRenderer* vegetationRenderer_, Settings* settings_ = nullptr)` — binds the renderer and optional settings (none owned).
- `void render() override` — draws the wind/tornado sections.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Wind tab).

### `WindParticlesWidget` (`WindParticlesWidget.hpp`)

Wind-trail particle editor; presentation comes from `Settings::windParticles`, wind from the shared field.

- `WindParticlesWidget(Settings* settings_, VegetationRenderer* vegetationRenderer_)` — binds settings and the renderer owning the wind field (none owned).
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the trail/spawn/wind sections without opening a window (Weather panel's Wind Trails tab).

## Contracts

- Components never own the state they edit: `Light`, the settings blocks,
  renderers and the `WaterSettings` vector are borrowed.
- Only `WeatherWidget` is registered with `WidgetManager`; the components'
  standalone `render()` windows are kept for compatibility and testing.
- `renderContent()` is safe to call every frame inside an existing window and
  must not call `ImGui::Begin`/`End` for a top-level window.
- The Weather window constructs one instance of each component and binds them
  through `weather_ui::Context`; see [../API.md](../API.md).

See [README.md](README.md) for the component map and [../README.md](../README.md)
for the tab layout.
