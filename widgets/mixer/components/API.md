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
```

`MixerNoiseControls::draw` presents one 3-way **Mixing Function** selector
(Perlin / Voronoi / Bump height). It maps that choice onto the underlying
`GroupMixerSettings::noiseType` and `blendMode` fields and calls only the
matching panel: `PerlinMixControls`, `VoronoiMixControls` or
`BumpMixControls`. Selecting Bump keeps the previously chosen noise so
switching back restores it.

## Contracts

- No state or ownership: `GroupMixerSettings` is borrowed.
- ImGui IDs are scoped by the caller-supplied `id`.
- `../../components/ImGuiHelpers.hpp` (the shared tooltip helper) is borrowed,
  not moved; these components only render controls.
