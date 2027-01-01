# `src/render/gpu/ssbo/`

CPU mirrors of `std430` storage-buffer element structs. Each file mirrors one GLSL type that is uploaded as an array: the C++ object is copied verbatim, so `sizeof()` is the array stride. Palette/water/material-mixing records are multiples of 16 bytes; `CompositeInstruction.hpp` is the scalar-only exception (5 × `uint32_t` = 20 B stride, matching its std430 GLSL twin).

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Material.hpp` | 320-byte material palette entry bound at set 0 binding 5; flags, mapping, specular, normal conventions + per-material surface-mapping selector (`normalParams.w`: 0 Triplanar, 1 SDF, 2 Spline), tessellation, roughness/AO, layer kind, displacement, secondary-pattern and Albedo-derived video bump/carving blocks. For reserved automotive slots 287..547 the four `videoBumpParams` vec4s are reinterpreted as PBR channels by `MaterialManager::toGPU` (video bump is never used on those slots); legacy materials keep the byte-identical layout and fields. |
| `SurfaceWaterGpu.hpp` | Sparse world-space surface-water / GPU-rain SSBO records: 208 B `SurfaceWaterParams` (13 vec4: grid/dims/weather/physics/wetness/visual/simTime/offsets/wind/rates + Phase 6 precipA/B/C spatial precipitation snapshot), 16 B `SurfaceWaterTile`, 48 B `SurfaceWaterCell`, 32 B `RainParticle` and 8 B `SurfaceWaterImpact`; word layout pinned by static_asserts against `shaders/includes/weather/SurfaceWaterCommon.glsl`. |
| `WaterParams.hpp` | 69 x `vec4` (1104 B) water element per layer: legacy optical/blur/wave/caustic/absorption/refraction/foam/volumetric/region/audio blocks plus the appended water-overhaul blocks (profile/flow/quality, spectral wave profile + 4 band pairs, shoreline, surface detail, foam, optics/turbidity/roughness, weather response). Layout pinned by `static_assert` size/alignment/offset checks. |
| `GroupMixerGpu.hpp` | 96-byte mixer record shared by both levels: noise layer/scale/offset, blend intensity/contrast/width/octaves, height gate/persistence, enabled/noiseType/blendMode flags, Voronoi cell params and bump blend region. |
| `MaterialVariationGpu.hpp` | 16-byte `{materialIndex, weight, bias, flags}` variation record embedded in `MaterialGroupGpu`. |
| `MaterialGroupGpu.hpp` | 224-byte level-1 Material Group: one `GroupMixerGpu`, four `MaterialVariationGpu`, counts, `variationInfluence`/`textureScale`, aggregate vegetation density and tint/canopy. |
| `TerrainGroupEntryGpu.hpp` | 16-byte participating-group entry for a Terrain Group Mixer: `group`, pinned `primaryMaterial`, `weight`, `flags`. |
| `TerrainMixerGpu.hpp` | 176-byte level-2 Terrain Group Mixer: one `GroupMixerGpu`, four `TerrainGroupEntryGpu` and a group count. |
| `MaterialMixRefGpu.hpp` | 16-byte per-brush resolution record: `mode` (0 direct, 1 group, 2 terrain mix, 3 texture mix), `index`, `primary`, `flags`. |
| `TextureMixerGpu.hpp` | 208-byte shared explicit-weight mixer: four 48-byte entries (material, weight, group, vegetation, tint/canopy) + count. |
| `ProceduralTextureParamsGpu.hpp` | 288-byte procedural material profile: `uvec4 header` (base/family/subtype/seed) plus 17 `vec4` blocks packing colours/colour controls, shape/structure, imperfections, surface response, extras, 3D composition (`componentA` percentages, `componentB` organic mix/relief/technique/enabled), `qualityParams` (detail/shading multipliers, fBm octaves, pebble candidate radius), `lipParams` (conservative Lipschitz bound `L_q` and `1/L_q`), `cellParams` (precomputed geometry cell counts + bond/warp/valid flags) and `cellOffset` (gravel lattice offset); std430, bound at generator compute binding 0 (one record) and scene binding 45 (253-record array, `ProceduralMaterialTable.glsl`). |
| `ProceduralSdfGraphGpu.hpp` | std430 GPU graph program: 64-byte `ProceduralSdfGraphNodeGpu` (code uvec4, paramsA/B vec4, meta uvec4), 32-byte `ProceduralSdfGraphMaterialGpu` and 1760-byte `ProceduralSdfGraphGpu` (header, scale params, `materials[6]`, `nodes[24]`); embedded in `ProceduralLabGpuTable.definitionGraphs[113]` and `entryGraphs[8]` at set 0 binding 46. |
| `CompositeOpcode.hpp` | Opcodes of the flattened recursive-brush program (`Primitive` + union/intersection/subtraction, smooth variants and linear Blend). |
| `CompositeInstruction.hpp` | 20-byte std430 instruction: opcode, operand start/count, destination stack slot, parameter index. |
| `CompositePrimitiveGpu.hpp` | 160-byte std430 primitive record (10 × vec4) used by the composite GPU evaluator. |
| `VirtualSdfCacheGpu.hpp` | 40-byte experimental SVSO shared-cache entry mirror (`uint key0..key5, state; float lower, upper; uint flags`) plus local/shared/stats flags and stack/depth constants; `static_assert`ed against the GLSL layout in `shaders/includes/octree/VirtualSdfOctree.glsl`. |

## Notes

- GLSL twins are `../../shaders/ssbo/Material.glsl` and `../../shaders/ssbo/WaterParams.glsl`; field order and offsets are checked by `static_assert` in both C++ headers. The material-mixing records mirror the GLSL structs in `../../shaders/includes/solid/MaterialMixCore.glsl` (bound at set 0 binding 15 = groups, 16 = terrain mixers, 17 = refs), are packed by `src/render/gpu/resources/MaterialMixManager`, and have `static_assert`-pinned sizes (16 / 96 / 224 / 16 / 176 / 16 bytes).
- `MaterialManager` converts `MaterialProperties` to `Material` and uploads the palette; `WaterRenderer` updates one `WaterParams` element per layer and uploads the array.
- Shaders read named views of these structs (`MaterialMappingNamed`/`MaterialSurfaceNamed`/`MaterialDisplacementNamed`/`MaterialPatternNamed`/`MaterialVideoBumpNamed`, `WaterParamsNamed` under `shaders/types/`) so component meanings stay documented on the GPU side too.
- Adding a field means updating the C++ struct, the GLSL struct, the named accessor and any code that packs the struct.
- `ProceduralTextureParamsGpu` mirrors `shaders/types/ProceduralTextureParamsGpu.glsl`; size/offsets are pinned by `static_assert` and tested in `tests/procedural_material_test.cpp`. The generator packs one 288-byte record per generated base and syncs the scene table entry on every edit/regeneration.
- `ProceduralSdfGraphGpu` mirrors `shaders/types/ProceduralSdfGraphGpu.glsl`; `ProceduralLabGpuTable` embeds 113 definition graphs and 8 live entry graphs (215776 B total), pinned by `static_assert` and tested in `tests/procedural_texture_lab_test.cpp`.
