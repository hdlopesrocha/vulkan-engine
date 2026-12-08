# `widgets/mixer/` API

Signature reference for the Texture Mixer editor window. All state is borrowed;
only the window owns its tab selection state.

## Structs

### `mixer_ui::Context` (`Context.hpp`)

```cpp
struct Context {
    Brush3dManager& manager;
    MaterialMixLibrary& library;
    TextureArrayManager* textures = nullptr;  // borrowed albedo layers
    BrushEntry* entry = nullptr;
    int targetKind = 0;  // 0 = Material Group, 1 = Terrain Mixer
    int targetIndex = 0;

    GroupMixerSettings* selectedSettings() const;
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
bool mixer_ui::drawMixersTab(mixer_ui::Context& context);
bool mixer_ui::drawPreviewTab(mixer_ui::Context& context);  // read-only grid of all mixers
bool mixer_ui::drawNoiseTab(mixer_ui::Context& context);
```

Both return true when an edited value changed. `drawNoiseTab` edits a shared
`GroupMixerSettings`; `MixerWidget::render()` calls `library.touch()` when it
changes. `drawMixersTab` only reads mixers for the preview and never dirties the
library by itself.
