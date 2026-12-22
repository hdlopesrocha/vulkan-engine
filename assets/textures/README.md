# Texture assets

`assets/textures/` contains the raster material packs, the debug grid texture and the
all-sky photograph used by the engine. Material packs share a fixed five-map
layout and are uploaded into the scene texture arrays at startup; the sky
photograph is bound separately as an equirectangular environment.

## Layout

```text
assets/textures/
├── <Pack>/COLOR.jpg     albedo
├── <Pack>/HEIGHT.jpg    height / displacement
├── <Pack>/NORMAL.jpg    tangent-space normal
├── <Pack>/OCC.jpg       ambient occlusion
├── <Pack>/ROUGH.jpg     roughness
├── grid/COLOR.png       debug checker texture
├── foliage/atlas/       leaf-card colour/normal/params atlases (own README)
├── VisibilityTest/COLOR.png  test-only RGBA8 alpha-band albedo (VULKAN_VISIBILITY_TEST)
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

- Material maps are stored as JPEG; the standard pack resolution is
  1024×1024. `grid/COLOR.png` is 512×512 RGBA; `sky/milkyway.jpg` is 6000×3000
  equirectangular. A few imported packs keep their source resolution
  (`Plaster_002` 256², `Plaster_001` 1025², `Azulejos_001` 2048²,
  `Forest_Floor_004` 2048²) and are resized at upload. `Grass_003/OCC.jpg` is a
  generated neutral white 512² fallback while the other four maps are 1024²;
  nine data maps are single-channel `L` JPEGs (see the studio reference-map
  records in `services/ProceduralTextureSourceMetrics.cpp`).
- `VisibilityTest/COLOR.png` is a 1024×1024 RGBA8 test texture with vertical
  alpha bands (0, 0.35, 0.65, 1.0) used only when `VULKAN_VISIBILITY_TEST=1`
  appends it as the last source triple for the ray visibility/opacity
  validation scene. It is not loaded by normal runs; its normal/height/rough/
  AO maps alias the neutral Sand_007 maps.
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
- Eleven imported packs (`Tiles_002`, `Portuguese_Floor_001`, `Pavement_005`,
  `Pavement_006`, `Wood_floor_004`, `Wood_floor_002`, `Abstract_005`,
  `Abstract_006`, `Abstract_004`, `Alien_Flesh_002`, `Metal_Alien_001`) ship
  a specular map instead of roughness; their `ROUGH.jpg` is the inverted
  grayscale of the source `SPEC` map. Each pack README records the
  substitution.

## Layer model and material selection

- `geometry/materials/SceneMaterialTable.cpp` loads the ordered 113 source
  packs from the single `assets/materials/scene.vktextures` document (via
  `TextureSetDocument`), and the 33 terrain-mixer slots from
  `assets/materials/scene.vkmixers`; the vector position is both the
  texture-array layer (0–112) and the default material index. New packs are
  appended to both `scene.vktextures` and `scene.vkprocedural`, never inserted,
  so the terrain biome indices and the stable `kSceneLayerBark*` constants in
  `SceneMaterialTable.hpp` do not move. Importing a pack also means bumping
  `LAND_SOURCE_COUNT` in `shaders/includes/octree/LandBrush.glsl` and
  `kSourceCount` in `utils/LandBrush.cpp`: both must mirror the triple count
  because they offset every land biome seam mixer layer. Every procedural
  material variable (palette, pattern, micro-detail, shading response, SDF
  composition/technique and enable switch) lives in
  `assets/materials/scene.vkprocedural`.
- The arrays are allocated with 148 layers: 113 source packs, 33 generated
  TextureMixer blend layers (113–145), one editable paint layer (146) and one
  spare (147). `sceneMixerDescs()` names the source pairs blended into the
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
- The Makefile copies the whole `assets/textures/` tree to `bin/assets/textures/` on every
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
  `assets/textures/sky/README.md`.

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
| `Stylized_Roof_Tiles_001` | 35 | Hand-painted stylized clay roof tiles |
| `Roof_Tiles_Terracotta_003` | 36 | Weathered terracotta tiles with moss |
| `Roof_Tiles_Terracota_002` | 37 | Clean orange-red curved terracotta tiles |
| `Wood_007` | 38 | Pale weathered wood planks with knots |
| `Roof_Tiles_Terracotta_005` | 39 | Weathered dark terracotta roof tiles with moss |
| `Roof_Tiles_Terracotta_004` | 40 | Clean orange-red ribbed terracotta tiles |
| `Terracotta_Tiles_002` | 41 | Orange-red rectangular terracotta tiles |
| `Wood_012_Tiles` | 42 | Brown hexagon-pattern wood tiles |
| `Terracota_floor_tiles_001` | 43 | Red square terracotta floor tiles |
| `Tiles_002` | 44 | White glazed square wall tiles |
| `Stylized_Roof_Tiles_002` | 45 | Hand-painted stylized blue roof tiles |
| `Terracotta_Tiles_007` | 46 | Red-brown stone paving with moss joints |
| `Ground_Wet_Rocks_001` | 47 | Wet brown rock and gravel ground |
| `Mud_Rocks_001` | 48 | Grey mud-cracked rocky ground |
| `Pebbles_005` | 49 | Blue-grey rounded river pebbles |
| `Pebbles_006` | 50 | Grey angular gravel and pebbles |
| `Stone_Tiles_003` | 51 | Grey split-stone mosaic tiles |
| `Stone_Floor_003` | 52 | Grey irregular flagstones with moss joints |
| `Wood_Planks_009` | 53 | Red-brown vertical wood planks |
| `Wood_Planks_008` | 54 | Dark weathered wood planks with knots |
| `Wood_Planks_010` | 55 | Pale vertical wood planks |
| `Plastic_Mesh_001` | 56 | Black diamond-pattern plastic grip mesh |
| `Pavement_Brick_001` | 57 | Tan herringbone brick pavement |
| `Portuguese_Floor_001` | 58 | White Portuguese mosaic floor tiles |
| `Pavement_005` | 59 | Grey cobblestone pavement |
| `Pavement_006` | 60 | Grey flagstone pavement with grass joints |
| `Wood_floor_004` | 61 | Red-brown horizontal wood floor planks |
| `Wood_floor_002` | 62 | Light oak wood floor planks |
| `Grass_003` | 63 | Lush short grass clumps |
| `Grass_004` | 64 | Dry grass with soil patches |
| `Grass_005` | 65 | Green grass with fine blades |
| `Dirt_006` | 66 | Compacted brown dirt |
| `Forest_Floor_004` | 67 | Leaf-litter forest floor |
| `Ground_Forest_002` | 68 | Forest soil with moss and leaves |
| `Ground_Forest_003` | 69 | Dark forest ground with roots |
| `Mud_001` | 70 | Wet cracking mud |
| `Ground_Wet_002` | 71 | Wet ground with standing water |
| `Ground_Wet_Pebbles_001` | 72 | Wet pebble bed |
| `Ground_Wet_003` | 73 | Wet muddy ground |
| `Rock_Moss_001` | 74 | Moss-covered rock face |
| `Stone_Path_001` | 75 | Irregular stone path slabs |
| `Stone_Path_002` | 76 | Worn stone path slabs |
| `Stone_Path_003` | 77 | Weathered stone path slabs |
| `Roof_Tiles_Terracotta_007` | 78 | Dark brown glazed square roof tiles |
| `Roof_Tiles_Japanese_001` | 79 | Teal ribbed Japanese roof tiles |
| `Roof_Tiles_Japanese_002` | 80 | Green corrugated Japanese roof tiles |
| `Wood_Roof_Tiles_001` | 81 | Dark brown rounded wood shingles |
| `Abstract_Organic_004` | 82 | Bright green organic cell pattern |
| `Abstract_Organic_005` | 83 | Pale blue organic maze pattern |
| `Abstract_005` | 84 | Grey organic maze pattern |
| `Abstract_006` | 85 | Grey diamond grid pattern |
| `Abstract_004` | 86 | Blue glowing concentric circles |
| `Alien_Flesh_002` | 87 | Green organic maze surface |
| `Metal_Alien_001` | 88 | Black-and-white organic metal cells |
| `Wall_Stone_027` | 89 | Tan irregular stone wall |
| `Wall_Plaster_001` | 90 | Mottled blue-grey plaster |
| `Plaster_Rough_001` | 91 | Off-white rough plaster |
| `Plaster_002` | 92 | Beige fine plaster |
| `Plaster_001` | 93 | White plaster |
| `Sci-fi_Floor_002` | 94 | Dark grey sci-fi floor panels |
| `Sci-fi_Floor_001` | 95 | Grey sci-fi floor panels |
| `Metal_Plate_Sci-fi_002` | 96 | Bright blue sci-fi metal plates |
| `Metal_Plate_011` | 97 | Grey patterned metal plate |
| `Sci-Fi_Wall_014` | 98 | Grey riveted metal wall panels |
| `Metal_Panels_009` | 99 | Dark grey metal panels |
| `Tiles_Stone_006` | 100 | Plain beige stone tile |
| `Wall_Stone_031` | 101 | Grey stacked stone wall |
| `Portuguese_Tiles_006` | 102 | Blue floral Portuguese tiles |
| `Stone_Tiles_004` | 103 | Beige travertine floor tiles |
| `Tiles_028` | 104 | Light grey tiles with coloured insets |
| `Azulejos_005` | 105 | Blue ornate azulejo pattern |
| `Tiles_027` | 106 | White tiles with sparse grey squares |
| `Tiles_Azulejos_004` | 107 | Cream and grey floral tiles |
| `Tiles_Azulejos_004a` | 108 | Red floral tiles |
| `Tiles_015` | 109 | Yellow and blue ornate tiles |
| `Azulejos_003` | 110 | Blue and white azulejo pattern |
| `Azulejos_001` | 111 | Blue and white ornate azulejo |
| `Azulejos_002` | 112 | Colourful orange and blue tile pattern |
| `grid` | — | Debug checker texture, not a material |
| `sky` | — | Equirectangular Milky Way panorama, not a material |

## Provenance

The repository records no source, author or licence metadata for the material
packs, so their provenance is not documented here. That includes the packs
imported from the December 2026 zip drops: the roof, stone, pavement and wood
batch, the ground-cover packs (`Grass_003/004/005`, `Dirt_006`,
`Forest_Floor_004`, `Ground_Forest_002/003`, `Mud_001`, `Ground_Wet_002/003`,
`Ground_Wet_Pebbles_001`, `Rock_Moss_001`, `Stone_Path_001/002/003`) and the
roof, abstract, plaster, sci-fi and azulejo batch. The sky panorama is the
documented exception and keeps its credit in `assets/textures/sky/README.md`.
