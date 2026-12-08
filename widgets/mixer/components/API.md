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
bool draw(const char* id, GroupMixerSettings& settings);
}
```

`MixerNoiseControls::draw` selects noise type and blend mode, then calls only
the matching noise panel and (for Bump mode) `BumpMixControls::draw`.

## Contracts

- No state or ownership: `GroupMixerSettings` is borrowed.
- ImGui IDs are scoped by the caller-supplied `id`.
- `../../components/ImGuiHelpers.hpp` (the shared tooltip helper) is borrowed,
  not moved; these components only render controls.
