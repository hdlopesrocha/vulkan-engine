# `shaders/computation/physics/` API

Generic particle-simulation interface: one compute pipeline selects spawn, integrate, spatial-hash, contact-solve or finalize through `pc.misc.w`, operating on the canonical 48 B particle record and a world-space octree SDF.

## Entry points

| File | Local size | Dispatch owner | Inputs/outputs |
|------|------------|----------------|----------------|
| `ParticlePhysics.comp` | `64 x 1 x 1` | [`ParticlePhysicsSim.cpp`](../../../services/ParticlePhysicsSim.cpp) | Reads/writes set 0 bindings 0-3 (particles, spatial hash, counters) and reads bindings 4-9 (world octree node table). Push constant `pc` (96 B). One dispatch per stage: spawn `0`, integrate `1`, grid clear `2`, grid scatter `3`, contacts `4`, finalize `5`; particle stages dispatch `ceil(particleCount / 64)`, grid clear dispatches `ceil(GRID_BUCKETS / 64)`. |

## Parameters

### Particle record — `Particle`, 48 B

Canonical layout declared in [`ParticlePhysics.glsl`](../../includes/physics/ParticlePhysics.glsl); scalar block layout.

| Offset | Type | Field |
|--------|------|-------|
| 0 | `vec3` | `position` |
| 12 | `float` | `radius` |
| 16 | `vec3` | `velocity` |
| 28 | `float` | `mass` |
| 32 | `vec3` | `prevPosition` |
| 44 | `uint` | `flags` (bit 0 = `FLAG_ACTIVE`) |

### Push constants — `layout(push_constant) PC`, 96 B

CPU twin: `ParticlePhysicsPC` in [`ParticlePhysicsSim.cpp`](../../../services/ParticlePhysicsSim.cpp).

| Offset | Type | Name | Meaning |
|--------|------|------|---------|
| 0 | `vec4` | `spawnCenterRadius` | `xyz` = spawn-sphere centre, `w` = radius. |
| 16 | `vec4` | `regionMin` | `xyz` = simulation-region min, `w` = water level. |
| 32 | `vec4` | `regionMax` | `xyz` = simulation-region max, `w` = spatial-hash cell size. |
| 48 | `vec4` | `physics` | `x` = gravity (positive down), `y` = restitution, `z` = friction, `w` = damping per second. |
| 64 | `vec4` | `misc` | `x` = dt, `y` = particle count, `z` = reset-seed `uint` bits, `w` = pass id. |
| 80 | `vec4` | `spawnParams` | `x` = spawn mode (`0` ball, `1` box), `y` = spawn speed (m/s), `zw` reserved. |

### Descriptor bindings — set 0

| Binding | Declaration | Access | Layout / role |
|---------|-------------|--------|---------------|
| 0 | `ParticleState` | read/write | `Particle particles[]` (48 B stride). |
| 1 | `GridCounts` | read/write | `uint gridCounts[GRID_BUCKETS]`; `GRID_BUCKETS = 8192`. |
| 2 | `GridEntries` | read/write | `uint gridEntries[GRID_BUCKETS * GRID_MAX_PER_BUCKET]`; `GRID_MAX_PER_BUCKET = 64`. |
| 3 | `GridExtra` | read/write | `uvec4[0]` = `(overflowCount, pairContacts, terrainContacts, maxContactsPerParticle)`. Pass 4 adds terrain contacts to `.z`; pass 5 adds escaped particles to `.z` as well. |
| 4 | `InSdf0` | read | `vec4 sdf0[]`; SDF corners 0-3. |
| 5 | `InSdf1` | read | `vec4 sdf1[]`; SDF corners 4-7. |
| 6 | `InCube` | read | `vec4 cubeMinSize[]`; `xyz` min, `w` size. |
| 7 | `InMeta` | read | `ivec4 meta[]`; `(lod, type, brushIndex, flags)`. |
| 8 | `InChild03` | read | `ivec4 child03[]`; child slots 0-3. |
| 9 | `InChild47` | read | `ivec4 child47[]`; child slots 4-7. |

Bindings 4-9 are declared by [`WorldSdf.glsl`](../../includes/physics/WorldSdf.glsl) and are the same node-table record used by the octree topology shaders, with different binding numbers.

## Contracts

- Pass ids are fixed: `0` spawn, `1` integrate, `2` grid clear, `3` grid scatter, `4` contacts/solve, `5` finalize. The host records them in that order with a compute barrier between every dispatch; contact/solve may repeat between scatter and finalize.
- `pc.misc.y` carries the particle count as a float and gates every particle stage; `pc.misc.z` is read with `floatBitsToUint` as the respawn seed; `pc.misc.w` is the pass id. `pc.misc.x` is the current-stage dt.
- The grid-clear dispatch covers the whole bucket table independent of the particle count: `ceil(GRID_BUCKETS / 64) = 128` groups. All other passes dispatch `ceil(particleCount / 64)`.
- Spawn mode `0` fills a uniform ball at `spawnCenterRadius`; mode `1` fills a uniform box inside `regionMin.xyz..regionMax.xyz`. Both use the upward-biased velocity rule with magnitude bounded by `spawnParams.y`. `radius` and `mass` are host-owned and are not modified by the spawn pass.
- Only particles with `FLAG_ACTIVE` are integrated, scattered, solved or finalized. `regionMax.w` must be positive for the spatial hash; finalize clears `FLAG_ACTIVE` for a particle outside the region or with a non-finite position/velocity.
- Grid buckets overflow by dropping excess entries and incrementing `gridExtra[0].x`; consumers must clamp bucket counts to `GRID_MAX_PER_BUCKET`.
- The world SDF query returns `SDF_NO_DATA = 1e6` for absent/empty nodes, so it is a collision miss rather than an infinity/NaN input.
- Related: [`README.md`](README.md), [`../API.md`](../API.md), [`../../includes/physics/README.md`](../../includes/physics/README.md), [`../../../docs/specs/water_droplets.md`](../../../docs/specs/water_droplets.md), [`../../../vulkan/renderer/water/DropletRenderer.cpp`](../../../vulkan/renderer/water/DropletRenderer.cpp).
