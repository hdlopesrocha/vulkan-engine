# `shaders/computation/physics/`

Generic GPU particle-physics pass. One pipeline serves six dispatches per substep (spawn, integrate, spatial-hash clear/scatter, contacts and solve, finalize); the host selects the stage through `pc.misc.w`. The simulation body, including the spatial hash, SDF/plane contacts and the Jacobi-style impulse solver, lives in [`../../includes/physics/ParticlePhysics.glsl`](../../includes/physics/ParticlePhysics.glsl).

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `ParticlePhysics.comp` | `local_size_x = 64`; includes the shared physics library and drives one stage per dispatch. Spawn modes cover a uniform ball at `pc.spawnCenterRadius` (mode 0) and a uniform box inside `pc.regionMin..regionMax` (mode 1), both with the upward-biased random velocity rule. Dispatched by [`src/render/passes/wind/ParticlePhysicsSim.cpp`](../../../services/ParticlePhysicsSim.cpp). |

## Notes

- The particle record (`position`, `radius`, `velocity`, `mass`, `prevPosition`, `flags`) is canonical at set 0 binding 0; consumers keep that layout and add their own rendering, which is independent of the solver.
- Collision geometry is the world-space octree SDF queried through [`WorldSdf.glsl`](../../includes/physics/WorldSdf.glsl), so the same pass works for any emitter that binds the node table.
- The water-droplet renderer is one configuration of this pass (spawn mode 0); see [`docs/specs/water_droplets.md`](../../../docs/specs/water_droplets.md) and [`src/render/passes/water/DropletRenderer.cpp`](../../../vulkan/renderer/water/DropletRenderer.cpp).
