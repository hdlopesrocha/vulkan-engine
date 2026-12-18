# `src/ui/widgets/textures/components/` API

Stateless draw functions. The caller owns the edited record and the dirty flag;
no component owns GPU resources.

```cpp
namespace MaterialGroupPreview {
using AlbedoProvider = std::function<ImTextureID(uint32_t)>;
void draw(const char* id, const MaterialGroup& group,
          const AlbedoProvider& albedo, float size = 128.0f);
}
namespace MaterialGroupEditor {
void draw(const char* id, MaterialGroup& group, uint32_t currentMaterial,
          const MaterialGroupPreview::AlbedoProvider& albedo, bool& changed);
}
```

`MaterialGroupPreview` stacks each variation's albedo with alpha derived from
its authored participation (clamped weight × `exp2(2 × bias)`), over a checkerboard.
`MaterialGroupEditor` edits one group in place and sets `changed`; it delegates
the group mixer's 3-way function selector to
`MixerNoiseControls::draw` from `widgets/mixer/components`.

## Contracts

- ImGui IDs are scoped by the caller-supplied `id` (the group grid passes a
  per-index id).
- `albedo` returns the ImGui descriptor for a material's albedo layer, or 0.
  Material ids without a baked image are skipped by the preview.
- `MaterialGroupEditor` must be followed by `MaterialMixLibrary::touch()` when
  `changed` is true, so the renderer re-uploads the mix tables.
