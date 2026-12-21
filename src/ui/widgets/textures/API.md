# `src/ui/widgets/textures/` API

Signature reference for the Textures editor window. All edited state is
borrowed; the shell owns only selection indices.

## Structs

### `textures_ui::Context` (`Context.hpp`)

```cpp
struct Context {
    TextureArrayManager& textures;
    std::vector<MaterialProperties>& materials;
    MaterialMixLibrary* library = nullptr;
    VideoTextureService* video = nullptr;
    SurfaceEffectStore* surfaceEffects = nullptr;

    size_t materialIndex = 0;
    uint32_t imageCount = 0;
    int groupIndex = -1;
    int videoMaterialIndex = -1;

    std::function<void(size_t)> onMaterialChanged;
    std::function<void(size_t)> onSurfaceEffectsChanged;
    std::function<std::vector<std::string>()> videoSlotNamesProvider;
    std::function<ImTextureID(uint32_t, int)> videoPreviewProvider;
    std::function<void()> onFocusVideoCube;
};
```

## Classes

### `TextureViewerWidget` (`TextureViewerWidget.hpp`)

```cpp
TextureViewerWidget();
void init(TextureArrayManager* arrayManager, std::vector<MaterialProperties>* materials);
void setImageCount(uint32_t count);
void render() override;
void setOnMaterialChanged(std::function<void(size_t)> cb);
void setVideoSlotNamesProvider(std::function<std::vector<std::string>()> fn);
void setVideoPreviewProvider(std::function<ImTextureID(uint32_t, int)> fn);
void setVideoService(VideoTextureService* service);
void setVideoMaterialIndex(int index);
void setOnFocusVideoCube(std::function<void()> cb);
void setMaterialMixLibrary(MaterialMixLibrary* library);
void setSurfaceEffects(SurfaceEffectStore* store);
void setOnSurfaceEffectsChanged(std::function<void(size_t)> cb);
```

## Free functions

```cpp
bool textures_ui::drawMaterialsTab(Context& ctx);  // returns false; edits dispatch through ctx.onMaterialChanged
// Material type is a tab bar in this panel; MaterialEditor::render is called
// with showKind = false so its kind combo is not duplicated.
bool textures_ui::drawGroupsTab(Context& ctx);     // read-only return; group edits call MaterialMixLibrary::touch()
```

## Contracts

- `MaterialsTab` is shared by the Textures/Video/Water/Foliage tabs; the shell
  sets the selected material's `MaterialKind` from the active tab and
  dispatches edits through `Context::onMaterialChanged`. Its Mapping /
  Displacement section edits the per-material surface-mapping selection
  (`surfaceMappingMode`): Triplanar, SDF Surface-Following or Smoothed
  Geodesic Splines. The Surface Effects header renders
  `SurfaceEffectStackEditor::render(surfaceEffects->stack(currentIndex), materials.size(), false)`;
  when it returns true the store is marked changed and
  `onSurfaceEffectsChanged(currentIndex)` is dispatched. Missing
  `surfaceEffects`/out-of-range slots skip the section.
- `GroupsTab` iterates `MaterialMixLibrary` by id (do not hardcode group order),
  creates a group seeded with the currently selected material, and edits the
  selected group in place before calling `touch()`.
- Group albedo previews borrow per-layer ImGui descriptors and skip material
  ids without a baked image. They are sRGB-space authoring aids, not the
  shader's linear-space result.
- See [`components/API.md`](components/API.md) for the group panels.
