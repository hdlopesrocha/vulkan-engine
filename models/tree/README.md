# `tree/`

Procedural tree generation and octree integration. Trees grow by space
colonization in a normalized space (root at origin, +Y up), then the handler
packs every branch into one tapered-capsule SDF union and stamps that complete
tree once. Leaves are instanced cards built from the generated foliage clusters;
the tree SDF carries no leaf volumes.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
| --- | --- |
| `CrownShape.hpp` | Crown envelope shape enum and its `crownShapeName()` display names. |
| `AttractorDistribution.hpp` | Volume/shell attractor distribution enum and its `attractorDistributionName()` display names. |
| `TaperFunction.hpp` | Branch radius falloff enum and its `taperFunctionName()` display names. |
| `FoliageShape.hpp` | Foliage silhouette enum and its `foliageShapeName()` display names. |
| `FoliageBump.hpp` | Foliage surface displacement enum and its `foliageBumpName()` display names. |
| `FoliageParameters.hpp` | Foliage placement, silhouette, bump and palette value type. |
| `TreeParameters.hpp` | Complete generator input value type: crown shape/distribution, attractor count and kill radius, taper function, trunk dimensions, foliage parameters, mesh leaf size and the optional crown-center light-emission block (`emitLight`, `lightColor`, `lightIntensity`, `lightRange`, `lightGlow`, disabled by default) plus `sameGeometry()`. |
| `TreeLightEmitter.hpp/.cpp` | World-space tree light helper: `treeLightEmitter(params, model)` maps the crown center `(0, crownCenterY, 0)` through the SDF model transform and derives the halo radius from the crown envelope; returns a disabled emitter when `emitLight` is off. |
| `Attractor.hpp` | One crown attractor plus its cached nearest skeleton node. |
| `AttractorField.hpp` | Crown point cloud built by rejection sampling: ellipsoid, sphere, cylinder, cone, teardrop, umbrella, fan or box envelopes, with volume or shell distribution. |
| `TreeNode.hpp` | One skeleton node: position, radius, parent index, depth and branch order. |
| `FoliageCluster.hpp` | One placed foliage volume: centre, oriented frame, half extents and color tint. |
| `TreeGenerator.hpp` | Space-colonization solver: pre-grown trunk, per-iteration growth toward average attractor directions, cached nearest-node association, branch radii and foliage cluster placement; reports `Stats` (nodes, depth, cap hit). |
| `TreeSegment.hpp` | One flat parent→child branch segment (start/end, radii, depth) in generator space. |
| `TreeGeometry.*` | The complete tree as one SDF: owns every branch capsule in one collection, references them from one `MultiUnionDistanceFunction`, and exposes the single AABB enclosing the complete union. Species-independent packaging. |
| `FoliageDistanceFunction.hpp` | One oriented leaf volume as a conservative SDF, with shape-specific cross-sections, angular lobes, longitudinal scallops and Perlin bump displacement. It is a reusable primitive; `TreeHandler` now stamps branches only. |
| `TreeHandler.*` | Turns a generated skeleton into geometry: emits the flat `TreeSegment` list (parent to child, for renderers), packs every segment into one `TreeGeometry` and applies that complete tree to the octree once. The foliage clusters are not SDF volumes, they feed the instanced leaf cards and the impostor bake. |
| `TreePresets.hpp` | Runions/Lane/Prusinkiewicz paper archetypes plus a cork-oak age series, with names and source N/dk/di values shown by the editor. |

## Notes

- Generation is pure CPU work with a fixed seed; the scene loader runs it on the content build thread, never while the renderer reads the tree.
- Growth is deterministic for a given `TreeParameters::seed`; changing the seed or crown sliders repopulates the attractor field.
- Foliage distances are deliberate lower bounds: under-estimation costs extra octree subdivision, over-estimation would punch holes in the surface.
- `TreeHandler::applyToOctree` builds the complete tree first: one `TreeGeometry` collects every branch capsule, one multi-input union combines them, and one AABB encloses the result. The octree then receives a single `Octree::apply` per tree; the union's BVH bounds each query to the branches near it. See `docs/procedural_tree.md`.
- Tree light emission is off by default and every preset keeps it off. Light-only parameter changes compare equal under `TreeParameters::sameGeometry`, so the editor updates them without regenerating the skeleton preview or restamping the octree; `treeLightEmitter()` turns the parameters and tree model transform into a world-space point light + halo description.
