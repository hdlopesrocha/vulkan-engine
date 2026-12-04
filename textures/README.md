# Texture assets

`textures/` contains the raster material packs, the debug grid texture and the
all-sky photograph used by the engine. Material packs share a fixed five-map
layout and are uploaded into the scene texture arrays at startup; the sky
photograph is bound separately as an equirectangular environment.

## Layout

```text
textures/
├── <Pack>/COLOR.jpg     albedo
├── <Pack>/HEIGHT.jpg    height / displacement
├── <Pack>/NORMAL.jpg    tangent-space normal
├── <Pack>/OCC.jpg       ambient occlusion
├── <Pack>/ROUGH.jpg     roughness
├── grid/COLOR.png       debug checker texture
├── foliage/atlas/       leaf-card colour/normal/params atlases (own README)
└── sky/milkyway.jpg     all-sky panorama (own README)
    sky/moon/            real lunar albedo/normal/surface maps
```

## Map roles

| File | Role | Sampling |
|------|------|----------|
| `COLOR.jpg` | Albedo / base colour | sRGB, converted to linear during upload |
| `HEIGHT.jpg` | Height field | Red channel; bump, tessellation displacement and, where enabled, raymarched displacement |
| `NORMAL.jpg` | Tangent-space normal map | RGB decoded as `rgb * 2 - 1` |
| `OCC.jpg` | Ambient occlusion | Red channel; scales ambient light, gated by `useAO` |
| `ROUGH.jpg` | Roughness | Red channel; scaled by `roughnessFactor`, drives specular and the reflection mix |

## Conventions

- Every material map in the packs is a 1024×1024 JPEG. `grid/COLOR.png` is
  512×512 RGBA; `sky/milkyway.jpg` is 6000×3000 equirectangular.
- The engine allocates square texture arrays at
  `Settings::textureArraySize` (default 1024, clamped to 256–4096). A map whose
  resolution differs is resized with an area-average filter and a mip chain is
  generated per layer, so 1024 is the content convention rather than a hard
  requirement.
- All five arrays are `VK_FORMAT_R8G8B8A8_UNORM`. Only the albedo is converted
  from sRGB to linear during upload; normal, height, roughness and AO are
  treated as data.
- Height, roughness and AO are single-channel signals read from the red
  component of their map. The maps are decoded with `stb_image` into RGBA8.

## Layer model and material selection

- `scenes/SceneMaterialTable.cpp` lists the 35 source packs in
  `sceneTextureTriples()`; the vector position is both the texture-array layer
  (0–34) and the default material index. New packs are appended, never
  inserted, so the terrain biome indices and the stable `kSceneLayerBark*`
  constants in `scenes/SceneMaterialTable.hpp` do not move.
- The arrays are allocated with 49 layers: 35 source packs, 12 generated
  TextureMixer blend layers (35–46), one editable paint layer (47) and one
  spare (48). `sceneMixerDescs()` names the source pairs blended into the
  generated layers. The app material list adds the video/demo slots and the
  secondary-SDF pattern materials after the loaded source/mixer layers; both
  ranges derive from `loadedTextureLayers`, so a future import cannot make
  them overlap the mixers.
- The main scene's tree families sample the imported bark packs: cork oak uses
  `Bark_006_Grey` (layer 30), eucalyptus `Bark_005` (layer 28) and pine
  `Bark_Pine_003` (layer 31) through `treebiome::trunkMaterial()`.
- The five arrays are bound to the scene descriptor set at bindings 1
  (albedo), 2 (normal), 3 (height/bump), 12 (roughness) and 13 (AO).
- A vertex stores a brush/material index. The per-brush image source table
  (binding 28, `shaders/includes/BrushMap.glsl`) resolves that index to a
  texture-array layer, a TextureMixer layer or a video slot.
  `MaterialProperties::textureIndex = -1` samples the material's own layer; a
  non-negative value overrides it.
- The table is shared with the offline Blender exporter through
  `scenes/SceneMaterialTable.hpp`, so layer indices and material parameters stay
  identical between rendering and export.
- The Makefile copies the whole `textures/` tree to `bin/textures/` on every
  build; runtime paths are relative to `bin/`.

## Exceptions

- `foliage/` holds the AmbientCG leaf source maps and the packed 2048×1024
  `leaf_atlas_color/normal/params` leaf-card atlas used by the tree foliage
  system. It is not part of the material texture arrays; see
  [`foliage/README.md`](foliage/README.md).
- `grid/` holds a single 512×512 checkerboard PNG loaded directly by
  `vulkan/renderer/debug/DebugCubeRenderer.cpp` for debug cubes. It is not part
  of the material arrays.
- `sky/` holds `milkyway.jpg`, the ESO/S. Brunier all-sky panorama sampled at
  descriptor binding 29, and `sky/moon/` with the NASA LROC albedo, generated
  normal and packed roughness/AO/height maps sampled at bindings 30/31/32. Their
  source, credit, licences and generation steps are documented in
  `textures/sky/README.md`.

## Pack index

Layers follow the order in `sceneTextureTriples()`.

| Pack | Layer | Material |
|------|:-----:|----------|
| `Wall_Stone_010` | 0 | Stacked stone-block wall |
| `Ground_Dirt_007` | 1 | Bare compacted dirt |
| `Dead_leaves_001` | 2 | Dry leaf litter |
| `Grass_001` | 3 | Dense green grass ground |
| `Lava_005` | 4 | Molten lava with a dark crust |
| `Metal_Pattern_008` | 5 | Hexagon-patterned grey metal plate |
| `Linoleum_Floor_001` | 6 | Black-and-white checkerboard linoleum floor |
| `Rough_rock_021` | 7 | Green-grey rough rock |
| `Sand_007` | 8 | Pale rippled sand |
| `Snow_001` | 9 | White snow |
| `Sand_002` | 10 | Brown coarse sand |
| `Bark_001` | 11 | Brown tree bark |
| `Concrete_Blocks_013` | 12 | Interlocking concrete paving blocks |
| `Asphalt_001` | 13 | Grey asphalt pavement |
| `Stone_Floor_002` | 14 | Irregular stone floor tiles |
| `Canyon_Rock_001` | 15 | Layered canyon rock face |
| `Sapphire_001` | 16 | Blue crystalline sapphire |
| `Rough_rock_006` | 17 | Dark brown rough rock |
| `Crystal_Metal_001` | 18 | Red-and-grey crystalline rock/metal |
| `Sci-fi_Armor_001` | 19 | Dark hexagon-pattern armour plating |
| `Greeble_Techno_002` | 20 | Orange-and-black techno greeble panel |
| `Ground_Dirt_008` | 21 | Rocky dirt with scattered stones |
| `Ground_Grass_001` | 22 | Grass with exposed dirt patches |
| `Terracotta_Floor_Tiles_005` | 23 | Red terracotta floor tiles |
| `Rough_rock_018` | 24 | Pale tan rough rock |
| `Rough_rock_001` | 25 | Grey rough rock |
| `Bark_003` | 26 | Weathered grey-green bark with moss |
| `Bark_004` | 27 | Pale brown fibrous bark |
| `Bark_005` | 28 | Red peeling eucalyptus bark |
| `Bark_006` | 29 | Brown fissured oak bark with moss |
| `Bark_006_Grey` | 30 | Grey cork-oak bark |
| `Bark_Pine_003` | 31 | Pine bark with layered plates |
| `Wood_015` | 32 | Weathered grey-brown wood |
| `Bark_Pine_002` | 33 | Red-brown scaly pine bark |
| `Bark_Pine_001` | 34 | Grey flaky pine bark |
| `grid` | — | Debug checker texture, not a material |
| `sky` | — | Equirectangular Milky Way panorama, not a material |

## Provenance

The repository records no source, author or licence metadata for the material
packs, so their provenance is not documented here. The sky panorama is the
documented exception and keeps its credit in `textures/sky/README.md`.
