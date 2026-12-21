# `src/ui/widgets/components/` API

Reusable ImGui building blocks (layout, pickers, previews, material and secondary-SDF editors) shared by the panels in `src/ui/widgets/`.

## Classes

### `FilePicker` (`FilePicker.hpp`)

Popup file picker with an extension filter, directory navigation, bookmarks, save mode and an optional header line.

- `FilePicker(std::string popupId, std::string extension)` — `popupId` is the unique ImGui popup title/ID; `extension` includes the dot (e.g. `".mp3"`).
- `void addBookmark(std::string iconLabel, std::string tooltip, std::filesystem::path bookmarkPath)` — adds a navigation button after Home; `iconLabel` is the full ImGui button label.
- `void addCompatibleExtension(std::string extension)` — accepts additional extensions in load listings/confirmation alongside the primary extension (the scene picker uses `.vkscene` plus compatible `.scene` bundles); bare names try the primary extension first, then compatible files that exist.
- `void open(std::filesystem::path initialPath = ".", bool saveMode = false, std::string header = "")` — opens the popup; `saveMode` skips the existence check and lists all regular files; `header` is a one-line text shown inside.
- `bool isSaveMode() const` — whether the last `open` requested save mode.
- `bool render(std::filesystem::path& outPath)` — call every frame in any ImGui scope; returns true and fills `outPath` on confirmation.

### `WindowGuard` (`WindowGuard.hpp`)

RAII guard for an ImGui window: calls `Begin` on construction and `End` on destruction.

- `WindowGuard(const char* title, bool* p_open = nullptr, ImGuiWindowFlags flags = 0)` — opens the window.
- `~WindowGuard()` — closes it.
- `bool visible() const` — the value returned by `ImGui::Begin`; keep the guard alive for the whole window body and return early when false.

## Structs and enums

| Type | Header | Fields/values | Notes |
|---|---|---|---|
| `ColumnSection` | `ColumnSection.hpp` | `std::function<void()> draw`, `float width = kColumnWidth` | One section fed to `LayoutSections`; `draw` renders the section body. |
| `FilePicker::Bookmark` | `FilePicker.hpp` | `std::string iconLabel`, `std::string tooltip`, `std::filesystem::path path` | Navigation button entry. |
| `ImGuiComponents::kColumnWidth` (static constexpr on `ImGuiComponents`) | `ColumnSection.hpp` | `constexpr float kColumnWidth = 256.0f` | Default column width and control width. |
| `QueueNames` constants | `QueueNames.hpp` | `Graphics`, `Present`, `Solid`, `Water`, `Vegetation`, `SDF`, `BoundingBox`, `Geometry`, `Transfer`, `Brush` | `inline constexpr const char*` canonical display names for the logical GPU queues. |

## Free functions

### `ImGuiComponents` (`ColumnLayout.hpp`)

- `void ColSeparator(float width = kColumnWidth)` — horizontal separator line plus spacing.
- `ImGuiComponents::BeginColumnWindow(const char* title, bool* isOpen, const ImVec2& size = ImVec2(1280.0f, 680.0f))` — shared resizable, horizontally scrolling panel setup with a 320×300 minimum.
- `void TooltipOnHover(const char* desc)` — tooltip for the previous item; no-op for null/empty text.
- `void FieldLabel(const char* label, const char* desc = nullptr)` — draws a label and its optional tooltip.
- `bool CheckboxField(const char* label, bool* value, const char* desc = nullptr)` — labelled checkbox; returns whether it changed.
- `bool SliderFloatField(const char* label, float* value, float min, float max, const char* format = "%.3f", const char* desc = nullptr, ImGuiSliderFlags flags = 0)` — labelled float slider at `kColumnWidth`; returns whether it changed.
- `bool SliderIntField(const char* label, int* value, int min, int max, const char* format = "%d", const char* desc = nullptr)` — labelled int slider; returns whether it changed.
- `bool SliderFloat3Field(const char* label, float* value, float min, float max, const char* format = "%.3f", const char* desc = nullptr)` — labelled 3-component float slider; returns whether it changed.
- `bool ColorEdit3Field(const char* label, float* color, const char* desc = nullptr)` — labelled colour editor; returns whether it changed.
- `float EstimateSectionHeight(int controlRows)` — height estimate for column packing.
- `void LayoutSections(const std::vector<ColumnSection>& sections, std::vector<float>& cachedH, const std::vector<float>& estimates)` — flows sections into balanced columns and updates `cachedH` from measured heights.

### `ImGuiComponents` (`PaginatedTexturePicker.hpp`)

- `bool PaginatedTexturePicker(const char* id, size_t count, size_t& selected, int& page, const std::function<ImTextureID(size_t)>& texture, const std::function<const char*(size_t)>& label = {}, const std::function<void(size_t, const ImVec2&, const ImVec2&)>& itemDraw = {}, float thumb = 56.0f, int rows = 3, float width = 0.0f)` — 3-row page-limited grid spanning the available width; `page` is caller-owned, labels list groups and `itemDraw` paints custom tiles (e.g. mixer mask thumbnails).

### `MaterialEditor` (`MaterialEditor.hpp`)

- `bool render(MaterialProperties& mat, const std::vector<std::string>& videoSlotNames, const char* idPrefix, bool showKind = true)` — edits material kind (unless `showKind` is false), Angular origin/radius, blend mode and bump-mix controls; `videoSlotNames` drives the slot combo for `MaterialKind::Video`; returns true when any field changed. The per-material surface-mapping selector lives in the Textures tab's Mapping / Displacement section.

### Mixer noise panels

Moved to [`../mixer/components/API.md`](../mixer/components/API.md):
`PerlinMixControls`, `VoronoiMixControls`, `BumpMixControls` and
`MixerNoiseControls`.

### `SecondarySdfControls` (`SecondarySdfControls.hpp`)

- `bool drawPrimitiveGeometry(int type, const char* id, float* radius, float* height, float* topRadius, float* variation, bool* caps, glm::vec3* axis, int* axisMode, bool allowBrushAxis)` — shared sphere/cone/cylinder geometry block; returns true when any field changed.
- `bool drawBlendControls(int sourceType, const char* id, int* targetType, float* blend, float* easing, float* ramp, float* rampOffset, float* rampLength, float* targetRadius, float* targetHeight, float* targetTopRadius, float sourceRadius, float sourceHeight, float sourceTopRadius)` — shared smooth-blend and target-geometry block; returns true when any field changed.

### `SurfaceEffectStackEditor` (`SurfaceEffectStackEditor.hpp`)

```cpp
struct SurfaceEffectStackEditor {
    static bool colorBadge(const SurfaceEffectLayer&, ImVec4& outColor, const char*& outTag);
    static bool channelRow(const char* name, SurfaceEffectChannelSettings&, int materialCount);
    static bool render(SurfaceEffectStack& stack, size_t materialCount, bool locked = false);
};
```

Header-only ImGui editor (compiled only with `-DUSE_IMGUI`). It edits a borrowed
`SurfaceEffectStack` in place, returns true when any layer/preset/preview field
changed, and never owns GPU state or uploads buffers. Static UI state only holds
the selected layer index, add-type, preset indices and cached user-preset file
paths; per-material selections share one editor instance (selection resets when
the stack is cleared/shrunk). `colorBadge` returns true for geometric layers and
labels Graph/MaterialLayer/Appearance badges. Preset apply appends with fresh
stable ids or replaces when requested; Save User Preset writes a JSON preset to
`surface_presets/<sanitised-name>.json`.

### `ImGuiHelpers` (`ImGuiHelpers.hpp`)

- `void SectionTitle(const char* text)` — section heading in the theme heading face (Rajdhani SemiBold under `Futuristic`, the stock body font under `Classic`).
- `void SetTooltipIfHovered(const char* fmt, ...)` — printf-style tooltip when the previous item is hovered.
- `void ImageOrUnavailable(ImTextureID tex, const ImVec2& size, const char* unavailableText = "Preview unavailable")` — draws the image or the placeholder text.
- `void CategoryBadge(PageCategory category)` — coloured dot plus `CAM`/`BRU`/`LIT` badge for the active radial page category.

## Contracts

- **Build gating:** the folder is compiled only with `-DUSE_IMGUI`; nothing here is linked into the headless server.
- **Linkage:** `ColumnLayout`, `MaterialEditor`, `SecondarySdfControls`, `ImGuiHelpers` and `QueueNames` are header-only; `FilePicker` and `PaginatedTexturePicker` have a `.cpp` and must be linked.
- **Ownership:** no component owns or stores renderers, scenes, managers or textures. Callers own the edited storage and their own dirty flag; inputs are references, pointers, callbacks or ImGui handles.
- **Columns:** `ColumnSection::forceNewColumn` starts a section in a fresh column via `LayoutSections`; used by the Textures panel to put all material fields after the preview.
- **IDs:** `FilePicker` takes a unique popup ID; `MaterialEditor::render` namespaces with `idPrefix`; `PaginatedTexturePicker` takes a unique `id` so it can be embedded in several panels.
- **Window lifetime:** keep the `WindowGuard` (including the one from `BeginColumnWindow`) alive for the whole panel body and return early when `visible()` is false.
- **Window guard:** `WindowGuard` is a top-level class in `WindowGuard.hpp`; `ImGuiHelpers.hpp` includes it for compatibility.
- **Single source of truth:** `MaterialEditor` and `SecondarySdfControls` own the labels, ranges and tooltips for their parameter sets, so brush, material and mixer panels stay identical.
- See [README.md](README.md) for the folder map and [../API.md](../API.md) for the panels that use these components.

### `InputHelpers.hpp` (`ImGuiComponents` class, static methods)

- `CheckboxField`, `SliderFloat{,2,3,4}Field`, `SliderInt{,2,3}Field`, `DragFloat{,3}Field`, `DragIntField`, `ColorEdit{3,4}Field`, `ComboField`, `InputTextField`, `InputTextMultilineField`, `InputIntField`, `InputFloatField`, `ButtonField`, `ToggleButtonField`, `RadioField`, `SelectionMenuField`, `FieldLabel`, `SeparatorField`, `TooltipOnHover`.
