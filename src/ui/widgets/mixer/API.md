# `src/ui/widgets/mixer/` API

Signature reference for the single-panel Texture Mixer window.

## Structs

### `mixer_ui::Context` (`Context.hpp`)

```cpp
struct Context {
    Brush3dManager& manager;
    MaterialMixLibrary& library;
    TextureArrayManager* textures = nullptr;
    BrushEntry* entry = nullptr;
    std::unordered_map<uint32_t, GroupMixerSettings>& maskSettings;
    NoiseFieldCpu& noise;
    MaskHeightCache& heights;
    size_t materialIndex = 0;
    int selectedKind = 0;  // 0 group, 1 terrain, 2 texture
    int selectedMixer = -1;
};
```

## Classes

### `MixerWidget` (`MixerWidget.hpp`)

```cpp
MixerWidget(Brush3dManager& manager, MaterialMixLibrary& library,
            TextureArrayManager& textures);
void render() override;
```

## Free functions

```cpp
bool mixer_ui::drawMixerPanel(Context& ctx);
```

Returns true when an authored record changed; `MixerWidget::render()` calls
`MaterialMixLibrary::touch()`. The navigator uses
`ImGuiComponents::PaginatedTexturePicker` with custom mask tiles.
(same layout as the Textures Groups tab), both source/target columns, the
selected record's full editor and the mask preview.

## Contracts

- `selectedKind` chooses the family; `selectedMixer` indexes it. Texture
  mixers keep their mask in `Context::maskSettings`; group and terrain mixers
  use their own `mixer` field.
- `MaterialPicker` writes a material id or a group id; texture mixers encode a
  group side in `Entry::flags & 1` and keep `Entry::group` as the group id.
- Mask previews are sRGB-space CPU tiles, not pixel-exact shader output.
- See [`components/API.md`](components/API.md) for the reusable panels.
