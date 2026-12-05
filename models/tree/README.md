# `tree/`

Procedural tree generation and octree integration. Trees grow by space
colonization in a normalized space (root at origin, +Y up), then the handler
stamps branches into the octree as tapered-capsule SDFs. Leaves are instanced
cards built from the generated foliage clusters; the tree SDF carries no leaf
volumes.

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
| `TreeParameters.hpp` | Complete generator input value type: crown shape/distribution, attractor count and kill radius, taper function, trunk dimensions, foliage parameters and mesh leaf size. |
| `Attractor.hpp` | One crown attractor plus its cached nearest skeleton node. |
| `AttractorField.hpp` | Crown point cloud built by rejection sampling: ellipsoid, sphere, cylinder, cone, teardrop, umbrella, fan or box envelopes, with volume or shell distribution. |
| `TreeNode.hpp` | One skeleton node: position, radius, parent index, depth and branch order. |
| `FoliageCluster.hpp` | One placed foliage volume: centre, oriented frame, half extents and color tint. |
| `TreeGenerator.hpp` | Space-colonization solver: pre-grown trunk, per-iteration growth toward average attractor directions, cached nearest-node association, branch radii and foliage cluster placement; reports `Stats` (nodes, depth, cap hit). |
| `FoliageDistanceFunction.hpp` | One oriented leaf volume as a conservative SDF, with shape-specific cross-sections, angular lobes, longitudinal scallops and Perlin bump displacement. It is a reusable primitive; `TreeHandler` now stamps branches only. |
| `TreeHandler.hpp` | Turns a generated skeleton into geometry: emits every branch segment (parent to child) as a `TaperedCapsuleDistanceFunction`; the foliage clusters are not SDF volumes, they feed the instanced leaf cards and the impostor bake. Also exposes flat `Segment` lists for renderers. |
| `TreePresets.hpp` | Runions/Lane/Prusinkiewicz paper archetypes plus a cork-oak age series, with names and source N/dk/di values shown by the editor. |

## Notes

- Generation is pure CPU work with a fixed seed; the scene loader runs it on the content build thread, never while the renderer reads the tree.
- Growth is deterministic for a given `TreeParameters::seed`; changing the seed or crown sliders repopulates the attractor field.
- Foliage distances are deliberate lower bounds: under-estimation costs extra octree subdivision, over-estimation would punch holes in the surface.
- Each branch is applied separately so its queries stay inside that branch's bounding sphere; see `docs/procedural_tree.md`.
