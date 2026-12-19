# `src/ui/widgets/` API

### `Widget` (`Widget.hpp`) and `WidgetCategory` (`WidgetCategory.hpp`)
- `Widget(const std::string& title, WidgetCategory category, const std::string& icon = {})`
- `Widget(const std::string& title, WidgetCategory category, const char8_t* icon)`
- `virtual void render() = 0`; `bool isVisible() const`; `void show()`; `void hide()`
- `bool isAvailable() const`; `void setAvailable(bool available)` — scene/type availability independent of the user's open/closed visibility; unavailable widgets are skipped by `WidgetManager::renderAll()`, `renderAllExcept()` and `renderMenuItems()`.
- `const std::string& title() const`; `WidgetCategory category() const`; `std::string displayTitle() const`
- Protected `bool& openFlag()`.
- `enum class WidgetCategory { Scene, World, Rendering, Materials, Geometry, Input, Media, Diagnostics, Count }`; `Widget::categoryLabel(WidgetCategory)`.

### `WidgetManager` (`WidgetManager.hpp`)
- `addWidget(std::shared_ptr<Widget>)` — sorts by category then title.
- `renderAll()`, `renderAllExcept(const std::vector<Widget*>&)`.
- `renderMenu()` — top-level `Panels` menu with one category submenu per non-empty `WidgetCategory`.
- `renderMenuItems()` — categorized entries for embedding in an existing menu.

### Input helpers (`components/InputHelpers.hpp`, `ImGuiComponents` namespace)
`CheckboxField`, `SliderFloatField`, `SliderFloat2Field`, `SliderFloat3Field`,
`SliderFloat4Field`, `SliderIntField`, `SliderInt2Field`, `SliderInt3Field`,
`DragFloatField`, `DragFloat3Field`, `DragIntField`, `ColorEdit3Field`,
`ColorEdit4Field`, `ComboField`, `InputTextField`, `InputTextMultilineField`,
`InputIntField`, `InputFloatField`, `ButtonField`, `ToggleButtonField`,
`RadioField`, `SelectionMenuField`, `FieldLabel`, `SeparatorField`,
`TooltipOnHover`.

### Weather pages (`weather/WeatherPage.hpp`)
- `enum class WeatherPage` from `Overview` through `WindTrails`; names via `WeatherWidget::pageName(WeatherPage)`.
- `WeatherWidget::page()`, `WeatherWidget::setPage(WeatherPage)` — sections are chosen via `SelectionMenuField` or the main `Environment` menu, not tabs.

### Texture editor sections (`textures/Context.hpp`)
- `Context::previewMap` — selected preview map; no tab bar.
- `TextureViewerWidget` section list: Standard Materials, Video Materials, Water Materials, Foliage Materials, Material Groups.

### `OpenWorldTerrainWidget` (`OpenWorldTerrainWidget.hpp`)

- `using ApplyCallback = std::function<bool(const OpenWorldTerrainSettings&)>` — main-thread apply snapshots; returns true when the deferred rebuild was queued.
- `explicit OpenWorldTerrainWidget(ApplyCallback onApply = {})` — creates the World-category **Open World Terrain** panel with Classic fBM defaults.
- `void render() override` — returns immediately when not scene-active; otherwise renders the algorithm selector, algorithm-specific Classic fBM or Fibonacci controls, dirty/busy/status feedback, **Apply / Regenerate Terrain** and **Reset to Defaults**.
- `void setSceneActive(bool active)` / `bool sceneActive() const`; `void setBusy(bool busy)`; `void setStatus(const std::string& status)`.
- `void loadApplied(const OpenWorldTerrainSettings& applied)` — resets local draft and dirty flag to a tab's applied settings.
- `const OpenWorldTerrainSettings& draft() const` / `applied() const`; `bool dirty() const`.

### `SdfCompressionWidget` (`SdfCompressionWidget.hpp`)

- `explicit SdfCompressionWidget(std::function<Scene*()> sceneProvider)` — Scene-category panel bound to the currently active scene via provider callback; registered in `MyApp`.
- `void render() override` — edits the active scene's `SdfCompressionConfig` (enabled, algorithm/preset, quality/error limits, per-algorithm parameters, optimizer weights, LOD/hysteresis/debug view), displays `SdfCompressionStats`, and offers **Analyze Active Scene Layers** which runs `SdfCompressionEngine` over non-global layer octrees and updates the scene stats.
