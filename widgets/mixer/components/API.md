# `widgets/mixer/components/` API

Header-only, stateless namespaces. Every `draw` returns true when any field
changed; the caller owns the settings and the dirty flag.

```cpp
namespace PerlinMixControls {
bool draw(const char* id, GroupMixerSettings& settings);
}
namespace VoronoiMixControls {
bool draw(const char* id, GroupMixerSettings& settings);
}
namespace BumpMixControls {
bool draw(const char* id, GroupMixerSettings& settings);
}
namespace MixerNoiseControls {
int mixingFunction(const GroupMixerSettings& settings);  // 0 Perlin, 1 Voronoi, 2 Bump
bool draw(const char* id, GroupMixerSettings& settings);
}
namespace MixerTexturePreview {
using AlbedoProvider = std::function<ImTextureID(uint32_t)>;
void draw(const char* id, const TextureMaterialMixer& mixer,
          const AlbedoProvider& albedo, float size = 140.0f);
}
```

`MixerNoiseControls::draw` presents one 3-way **Mixing Function** selector
(Perlin / Voronoi / Bump height). It maps that choice onto the underlying
`GroupMixerSettings::noiseType` and `blendMode` fields and calls only the
matching panel: `PerlinMixControls`, `VoronoiMixControls` or
`BumpMixControls`. Selecting Bump keeps the previously chosen noise so
switching back restores it.

## Contracts

- `MixerTexturePreview::draw` is read-only: each entry's albedo is drawn over
  the previous ones with alpha `weight / accumulated weight`, so visible
  layers compose to their weighted average. `albedo` must return the ImGui
  descriptor for a material's albedo layer (0 when unavailable); the mixer and
  its textures stay owned by the caller. This is an approximate sRGB preview,
  not the shader's linear-space result.
- No state or ownership: `GroupMixerSettings` is borrowed.
- ImGui IDs are scoped by the caller-supplied `id`.
- `../../components/ImGuiHelpers.hpp` (the shared tooltip helper) is borrowed,
  not moved; these components only render controls.
