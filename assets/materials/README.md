# Material group assets

Single-source material documents loaded at startup and staged to
`bin/assets/materials/`.

| File | Format | Purpose |
|---|---|---|
| `scene.vktextures` | `vulkan-textures` v1 | Ordered source texture groups (113 five-map packs) loaded into the scene texture arrays by `TextureSetDocument`; array order defines stable layer/material indices. |
| `scene.vkmixers` | `vulkan-mixers` v1 | Ordered 33 terrain-mixer brush slots placed after the source texture groups; loaded by `MixerSetDocument` for the Blender exporter's CPU fallback and runtime slot mapping. |
| `stadium.vkprocedural` | `vulkan-procedural` v1 | Appended Football Stadium profile library (54 profiles, canonical authoring slots 113--166, mapped one-to-one to dedicated material/brush bases 199--252): architectural concrete/roof/kerb/paving, asphalt, painted/galvanised/weathered/polished/chrome metal, architectural/clear glass, roof acrylic, moulded polymer seat, paints, LED display/lamp and colour variants, wood, bark, foliage, grass, flowers, soil, rock, fabric, ceramics, interior floor/wall/ceiling, goal frame/net, mirror and lamp housing. Loaded through `StadiumMaterialProfiles` into `resetProceduralTextureSettings()` and `packProceduralTextureParameters()` for material bases 199--252; the source `scene.vkprocedural` entry count stays 113 and material slots 113--198 remain reserved for terrain mixers/paint/video/extra/texture-mixer/pattern records. |
| `scene.vkprocedural` | `vulkan-procedural` v1 | Complete procedural texture catalogue and every `ProceduralTextureSettings` variable (family/subtype, seed, colours, pattern, micro-detail, shading response, SDF composition, technique, enabled switch) for all 113 source bases. Loaded by `ProceduralTextureDocument`; `resetProceduralTextureSettings()` and `proceduralTextureInfo()` read it as the source of truth. |

`SceneMaterialTable.cpp` resolves all three from `assets/materials/` (trying
the CWD, `bin/assets/materials/`, `assets/materials/` and parent asset roots so
repo-root CPU tests and `bin/` runtime runs share the same files). Existing
source indices and mixer slot positions are part of the scene contract: append
new entries, never reorder.
