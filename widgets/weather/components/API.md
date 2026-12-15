# `widgets/weather/components/` API

The eleven weather component panels. Every class derives `Widget`, keeps a
standalone `render()` window and exposes a window-less `renderContent()` entry
point used by the Weather tabs. Constructors borrow their edited state; nothing
here is owned.

## Classes

### `LightWidget` (`LightWidget.hpp`)

Active-scene light collection manager. It edits the scene's owned
`lighting::LightCollection` in place and owns no light.

- `explicit LightWidget(lighting::LightCollection* lights = nullptr)` — binds the active collection (nullable for headless).
- `void setCollection(lighting::LightCollection* lights)` — rebinds on scene switch; clears a selection that does not belong to the incoming scene.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the list/create controls and the selected light's type-specific properties. Directional: direction, azimuth/elevation above the horizon, colour, intensity and presets. Point: position, colour, intensity, `(kc, kl, kq)` attenuation, range, falloff readout. Both expose name, enabled and per-light "Cast Shadows".
- `void createLight()` / `void deleteSelected()` / `void duplicateSelected()` — mutate only the bound scene's collection; duplication clones all properties with a fresh id and a ` Copy` name.
- `void syncSelection()` — re-resolves the selected id each frame; a deleted/foreign id falls back to the first light (or none).

### `SkyWidget` (`SkyWidget.hpp`)

Day sky gradient editor bound to the `SkySettings` block.

- `explicit SkyWidget(SkySettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone day-sky panel.
- `void renderContent()` — mode, horizon/zenith colours, warmth, exponent and sun flare (Weather panel's Sky tab). Night, stars and the moon are edited by their own components.

### `NightWidget` (`NightWidget.hpp`)

Night-dome tint editor bound to the `NightSettings` block.

- `explicit NightWidget(NightSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — night horizon/zenith colours and night intensity (Weather panel's Night tab); notes that sun direction lives on the Lights tab and that season/time-of-day/weather drive the values.

### `StarWidget` (`StarWidget.hpp`)

Star field editor bound to the `StarSettings` block.

- `explicit StarWidget(StarSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — procedural star intensity, real star-map enable, map intensity, galactic tilt and map yaw (Weather panel's Stars tab). Notes that the real map requires `assets/textures/sky/milkyway.jpg`.

### `MoonWidget` (`MoonWidget.hpp`)

Moon editor bound to the `MoonSettings` block.

- `explicit MoonWidget(MoonSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — enable, base azimuth/elevation, distance, distance variation, auto orbit, orbit phase/speed/inclination, brightness, earthshine and tint (Weather panel's Moon tab). Draws a live apparent-diameter readout using `2*asin(kMoonRadiusKm/distance)` with the phase-eccentricity distance.
- `const MoonSettings& settings() const` — live settings accessor used by the Weather look summary for the apparent diameter.

### `AuroraWidget` (`AuroraWidget.hpp`)

IFS aurora editor bound to the `AuroraSettings` block.

- `explicit AuroraWidget(AuroraSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone aurora panel.
- `void renderContent()` — enable, intensity (0..3), speed (0..5), coverage (0..1), height (0.05..1), twist (0..4), IFS iterations (8..48), glow (0..1) and the low/high address colours (Weather panel's Aurora tab). Defensively clamps every edited value after the controls.
- Notes that the fractal is four affine transforms plus a twist folded by a chaos game into address-coloured ribbons, gated by night and the horizon. Season palettes blend their own `aurora` block in the Season tab.

### `CloudWidget` (`CloudWidget.hpp`)

Three-tier volumetric cloud editor bound to caller-owned settings.

- `explicit CloudWidget(CloudSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Clouds tab).

### `AtmosphereWidget` (`AtmosphereWidget.hpp`)

Atmosphere panel bound to caller-owned settings: height/distance fog, scattering and the volumetric quality tier.

- `explicit AtmosphereWidget(AtmosphereSettings& settings)` — binds the settings block.
- `void render() override` — draws the standalone panel.
- `void renderContent()` — draws the sections without opening a window (Weather panel's Atmosphere tab), including the `Atmospheric Rays` checkbox that toggles `AtmosphereSettings::raysEnabled` regardless of the active graphics preset.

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

- Components never own the state they edit: the scene's `LightCollection`,
  the settings blocks
  (`SkySettings` and its nested `night`/`stars`/`moon`/`aurora`,
  `CloudSettings`, `AtmosphereSettings`), renderers and the `WaterSettings`
  vector are borrowed.
- Only `WeatherWidget` is registered with `WidgetManager`; the components'
  standalone `render()` windows are kept for compatibility and testing.
- `renderContent()` is safe to call every frame inside an existing window and
  must not call `ImGui::Begin`/`End` for a top-level window.
- The Weather window constructs one instance of each component and binds them
  through `weather_ui::Context`; see [../API.md](../API.md).

See [README.md](README.md) for the component map and [../README.md](../README.md)
for the tab layout.
