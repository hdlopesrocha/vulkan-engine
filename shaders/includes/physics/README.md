# `shaders/includes/physics/`

Reusable GPU particle-physics library. It defines the canonical particle record, a spatial-hash broad phase, SDF/plane narrow-phase contacts and a Jacobi-style impulse solver, plus the world-space SDF query over the flattened octree that the narrow phase uses. Any emitter can include it and drive the passes from its own dispatch; rendering stays independent.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `ParticlePhysics.glsl` | Particle record (`position`, `radius`, `velocity`, `mass`, `prevPosition`, `flags`), spatial-hash helpers, contact generation against the world SDF and planes, and the iterative impulse solve used by the substep passes. Includes `WorldSdf.glsl`. |
| `WorldSdf.glsl` | Self-contained octree SDF query: declares the node-table storage buffers (set 0 bindings 4..9, the layout `OctreeTriangles.comp` consumes) and provides descent to the finest node containing a point, trilinear corner interpolation and the finite-difference gradient. |

## Notes

- Consumer: [`computation/physics/ParticlePhysics.comp`](../../computation/physics/ParticlePhysics.comp), dispatched by [`src/render/passes/wind/ParticlePhysicsSim.cpp`](../../../services/ParticlePhysicsSim.cpp); the water droplets are one configuration of it.
- The particle buffer lives at set 0 binding 0 and must keep the canonical layout; the solver never declares a specific emitter or renderer.
- `WorldSdf.glsl` is generic on purpose: it can be reused by any compute pass that binds a flattened octree region (rigid-body queries, brush/probe tools).
- The node table layout is defined by [`../octree/RaymarchNodeRecord.glsl`](../octree/RaymarchNodeRecord.glsl) and `OctreeGpuNode` in [`src/geometry/octree/topology/OctreeGpuNode.hpp`](../../../services/OctreeGpuNode.hpp).
