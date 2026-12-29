# `src/render/passes/insects/`

CPU-side insect/pollinator/colony renderer and batcher (Phase 16) integrated
with the existing shared dynamic-SDF body override
(`OctreeRaymarchRenderer::setDynamicSdfBodiesOverride`) and the existing
`DynamicSdfBodyGpu` primitive stream (`kCapsule`, `kEllipsoid`). It consumes an
immutable `InsectRenderSnapshot` and never owns or mutates simulation state.

**API reference:** [API.md](API.md)  
**Simulation module:** [`src/world/insects/README.md`](../../../world/insects/README.md)  
**Specification:** [`docs/specs/insect-ecology-pollination-soil-networks.md`](../../../../docs/specs/insect-ecology-pollination-soil-networks.md)

## Files

| File | Role |
|---|---|
| `InsectRenderer.hpp/.cpp` | `InsectRenderer`: frustum culling, distance/quality LOD (near full body with abdomen/thorax/head/legs/wings/antennae and flight trail; mid simplified body/head/wings; far single body/aggregate marker), stable sorting (individuals before colony entrances before swarm/aggregate markers), procedural primitive building with species-specific colors/shapes/wing motion, pose-cache reuse by stable id + signature, shared body cap enforcement and per-frame stats. |

## Rendering path and batching

- **No new GPU resource/pass:** the renderer writes only `DynamicSdfBodyGpu`
  records into a reusable CPU vector owned by `MyApp`; the existing
  `OctreeRaymarchRenderer::uploadDynamicSdf()` uploads the shared body buffer.
  `MyApp` combines wildlife and insect records under the single shared 2048
  body cap.
- **Species appearance:** body/head/abdomen proportions, wing span, colors,
  material styles, antennae and leg motion come from the data-driven
  `InvertebrateSpeciesProfile`; small insects are visually enlarged to a
  minimum procedural size so they remain visible at world scale (documented
  visualization exaggeration).
- **LOD/quality:** `renderQuality = 2` uses near/mid/far; `renderQuality = 1`
  disables near-only detail; `renderQuality = 0` forces far single-body LOD.
  Colony entrance markers render a nest mound with entrance; swarm and
  aggregated population markers render a count-scaled ellipsoid (plus orbiting
  satellites for swarming colonies) rather than one body per simulated insect.
- **Animation:** wing phase advances from snapshot state; legs swing only while
  moving; flying individuals use altitude and flight-trail capsules between
  previous and current positions.

## Limitations

Procedural primitive bodies are a compact visual approximation, not skeletal
or textured insect meshes. Visual scale is intentionally exaggerated for tiny
species. Aggregated swarm markers represent many simulated individuals with
one or three primitives; AMD Radeon 680M integration uses the existing shared
body budget rather than a dedicated instanced mesh pipeline.
