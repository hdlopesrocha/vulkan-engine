# `widgets/mixer/components/` API

```cpp
namespace MaskPreview {
void draw(const char* id, const GroupMixerSettings& mask,
          const NoiseFieldCpu& noise, MaskHeightCache& heights,
          uint32_t sourceMaterial, uint32_t targetMaterial, float size);
}
class MaskHeightCache {
public:
    float sample(uint32_t material, float u, float v);
};
namespace MaterialPicker {
bool draw(const char* id, TextureArrayManager& textures, MaterialMixLibrary& library,
          uint32_t& material, uint32_t& group, bool& isGroup, float thumb = 40.0f);
}
namespace MixerNoiseControls {
int maskType(const GroupMixerSettings& settings);  // 0 Perlin, 1 Voronoi, 2 Bump
bool draw(const char* id, GroupMixerSettings& settings);
}
namespace PerlinMixControls, VoronoiMixControls, BumpMixControls {
bool draw(const char* id, GroupMixerSettings& settings);
}
```

## Contracts

- `MaskHeightCache` is owned by the window and decodes height JPGs on first use.
- `MaterialPicker` writes the selected material/group; the caller stores it on
  the mixer record and marks the library dirty.
- `MixerNoiseControls` maps its 3-way selector onto `noiseType`/`blendMode`;
  only the matching mask type's knobs are shown.
