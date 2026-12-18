# `src/ui/widgets/` API

### `Widget` (`Widget.hpp`) and `WidgetCategory` (`WidgetCategory.hpp`)
- `Widget(const std::string& title, WidgetCategory category, const std::string& icon = {})`
- `Widget(const std::string& title, WidgetCategory category, const char8_t* icon)`
- `virtual void render() = 0`; `bool isVisible() const`; `void show()`; `void hide()`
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
