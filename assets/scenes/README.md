# Built-in `.vkscene` scene documents

This directory is the authoritative library of built-in scene definitions.
`SceneTypeRegistry::builtins()` loads every `*.vkscene` file in sorted order
through `SceneDocumentLibrary` (staged into `bin/assets/scenes/` by the build),
so the scene catalogue, presentation flags, camera poses, authored lights,
extra layer declarations and consumed builder configuration/objects are data.
Loaders still implement their procedural generation algorithms; fields that
mirror algorithm constants are explicitly listed as metadata in
[`docs/specs/scene-document.md`](../../docs/specs/scene-document.md).

A `.vkscene` file is a deterministic JSON scene recipe (`format:
"vulkan-scene"`, `version: 1`). It never stores octree nodes, topology,
generated SDF arrays, GPU buffers or mesh caches; those remain generated at
runtime by the loader named by `sceneType`. See
[`docs/specs/scene-document.md`](../../docs/specs/scene-document.md) for the
schema, validation rules and portable export contract.

Files:

| File | Scene type |
|---|---|
| `empty.vkscene` | Blank scene document with the neutral sun rig |
| `main.vkscene` | Main heightmap island, infinite terrain and global forest |
| `open-world.vkscene` | Open World 8.192 km SDF terrain, sea and scene forest |
| `dynamic-materials.vkscene` | Open World terrain with procedural LandBrush |
| `lisbon.vkscene` | Lisbon EU-DEM/OSM terrain, landmarks and scene forest |
| `madeira.vkscene` | Madeira GLO-30 terrain, Atlantic and scene forest |
| `desert.vkscene` | Desert dunes, canyon rocks and eight plant layers |
| `test.vkscene` | Single selected TestShape with per-role materials |
| `music.vkscene` | Seven music-reactive capsules with explicit object list |
| `pattern-test.vkscene` | Secondary-SDF pattern displacement test |
| `blend-test.vkscene` | Smooth secondary-SDF blend test |
| `displacement-test.vkscene` | Flat slab and sphere true-displacement test |
| `visibility-test.vkscene` | Alpha/opacity stack and optional water continuation |
| `lighting-test.vkscene` | Ground plus six solids with six authored lights |
| `surface-mapping.vkscene` | Five mapping test objects sharing one material |
| `sdf-materials.vkscene` | Nine procedural SDF material pads |
| `realism.vkscene` | Visual-realism shoreline, snow, masonry and pillars |
| `wall-destruction.vkscene` | Brick floor for the SDF wall destruction film |
| `brick-text-cinematic.vkscene` | Alpine lake diorama and dynamic brick-sign "v0.5.0" cinematic |
| `procedural-biome-text.vkscene` | Eight-biome natural procedural "procedural" word cinematic |
| `surface-effects-lab.vkscene` | 5x6 surface-effects comparison lab |
| `procedural-texture-lab.vkscene` | Isolated procedural material studio viewer |
