# `shaders/includes/procedural/`

Per-texture procedural material evaluator used by the GPU texture generator's
surface pass. Materials are built as seamless volumetric **3D signed-distance
fields** on integer-periodic lattices, and one include evaluates the visible top
surface and its cavity/AO response into coherent height, linear albedo,
roughness and SDF occlusion for all 13 material families and their subtypes.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `ProceduralSdf.glsl` | Shared seamless 3D material library: periodic 3D gradient noise/fBm (`procTilePerlin3`, `procTileFbm3`, `procSliceFbm`), periodic 3D Voronoi (`procTileVoronoi3`), SDF primitives (`procSdRoundBox`, `procSdSphere`, `procSdEllipsoid`, `procSdCapsule`, `procSdVerticalCapsule`, `procSdCylinder`, `procSdTorus`, `procSdHexPrism`, `procSdHexagon2`), operators (`procOpSmoothUnion`, `procOpSmoothSubtraction`, `procOpSmoothIntersection`), analytic top-surface helpers (`procRoundBoxTop`, `procSphereTop`, `procEllipsoidTop`, `procDomeTop`, `procBarrelTop`, `procHexTop`) and cavity/AO helpers (`procJointAO`, `procGapAO`, `procSdfOcclusion`). |
| `ProceduralTextureFields.glsl` | Includes the generator parameter record (`../../ssbo/ProceduralTextureParams.glsl`), tileable noise (`../noise/ProceduralNoise.glsl`) and `ProceduralSdf.glsl`; defines `ProcTexSample`, `ProcGrid`/`ProcFace` layout helpers, periodic anisotropic Voronoi and cell/grid layout helpers, the 13 family evaluators (`procGround`, `procGrass`, `procRock`, `procSand`, `procMud`, `procGravel`, `procMasonry`, `procTile`, `procWood`, `procBark`, `procMetal`, `procCoating`, `procOrganic`) with sibling subtypes, shared global micro-junction/erosion/moss/colour controls and `procEvaluateTexture()`. |

## Notes

- Materials are volumetric 3D fields rather than painted 2D patterns: masonry
  faces are rounded boxes, pebbles/rocks/clods are ellipsoids or domes, roof
  tiles are barrels, hex tiles are extruded hex prisms, rivets are hemispheres,
  and animal/organic cells are domed plates with real gaps between them. The
  generator bakes each primitive's analytic top surface into the existing height
  channel and its joint/gap/cavity response into the AO channel, so height,
  normal and AO describe the same solid geometry. The 3D noise/fBm sampled in
  depth slices gives continuous soil, rock, sand, bark and wood-fibre bodies
  that vary with depth instead of looking like flat surface decals.
- All frequencies are rounded to integer cycles per texture tile, every noise
  lattice wraps by its integer period, and every 3D primitive/placement lattice
  uses integer cells, so generated maps tile seamlessly under the material array
  samplers' REPEAT addressing.
- Consumed by `shaders/computation/procedural/ProceduralTextureSurface.comp`;
  no scene/material-set binding is declared beyond the generator's binding 0.
- Subtype ids decode `header.z` inside each family and mirror
  `services/ProceduralTextureFamily.hpp`.
