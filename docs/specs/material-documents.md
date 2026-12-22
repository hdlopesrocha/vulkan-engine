# Material Group Documents (`.vktextures`, `.vkmixers`, `.vkprocedural`)

The three single-source material documents live in `assets/materials/` and are
staged to `bin/assets/materials/`.

## `.vktextures` (`TextureSetDocument`)

`format: "vulkan-textures"`, `version: 1`. `textures` is an ordered array of
source texture groups:

```json
{"name": "Grass_001", "albedo": "assets/textures/Grass_001/COLOR.jpg",
 "normal": ".../NORMAL.jpg", "height": ".../HEIGHT.jpg",
 "roughness": ".../ROUGH.jpg", "ao": ".../OCC.jpg"}
```

Array order defines the scene texture-array layer and default material index
(0..112). New packs append; entries are never reordered. `SceneMaterialTable`'s
`sceneTextureTriples()` loads `assets/materials/scene.vktextures` through
`TextureSetDocument::resolvePath()/loadFromFile()`; the visibility-test alpha
pack is still appended transiently by the same function.

## `.vkmixers` (`MixerSetDocument`)

`format: "vulkan-mixers"`, `version: 1`. `mixers` is an ordered array of 33
legacy/export terrain-mixer slots (`target`, `primary`, `secondary` and
Perlin noise fields). Targets follow the source text count (`113..145`).
Runtime still resolves each slot as a GPU Terrain Group Mixer; these
descriptors remain the Blender exporter's CPU fallback. `sceneMixerDescs()`
loads `assets/materials/scene.vkmixers` through `MixerSetDocument`.

## `.vkprocedural` (`ProceduralTextureDocument`)

`format: "vulkan-procedural"`, `version: 1`. `textures` is the complete
procedural catalogue in `.vktextures` layer order. Each entry holds the
catalogue identity (`name`, `baseIndex`, `family`/`familyId`) plus **every**
`ProceduralTextureSettings` variable:

- `subtype`, `seed`, `technique` (`Union`/`Intersection`/`SurfaceShift`),
  `sdfEnabled`;
- colours: `primaryColor`, `secondaryColor`, `jointColor`, `accentColor`,
  `colorVariation`, `secondaryMix`, `jointTint`, `accentAmount`;
- pattern structure: `patternScale`, `patternAspect`, `jointWidth`,
  `jointDepth`, `detailScale`, `warp`, `erosion`, `bumpAmplitude`;
- micro-surface: `grainScale`, `porosity`, `crackAmount`, `mossAmount`,
  `strataScale`, `bevel`, `edgeWear`, `relief`;
- shading response: `roughness`, `shininess`, `metallic`, `wetness`,
  `aoStrength`, `microDetail`, `roughnessVariation`, `glaze`;
- large-scale/composition: `macroScale`, `fiberScale`, `cellJitter`,
  `hueJitter`, `primaryFraction`, `secondaryFraction`, `jointFraction`,
  `accentFraction`, `organicBlend`, `sdfRelief`.

`resetProceduralTextureSettings(baseIndex, settings)` reads the matching
`.vkprocedural` entry (the compiled family recipes remain an emergency fallback
if the asset is missing). `proceduralTextureInfo(baseIndex)` reads the
catalogue identity from the same document. The Procedural Materials editor
edits the packed runtime profiles; the `.vkprocedural` asset is regenerated
with the defaults.

## Validation and loaders

All three documents validate required fields, finite numbers and format/version
gates, reject future versions and write deterministic pretty JSON. Helpers
resolve paths from the CWD, `bin/assets/materials/`, `assets/materials/` or
parent asset roots so repo-root CPU tests and `bin/app` runs share the same
files.
