# `shaders/includes/physics/` API

Reusable GPU particle physics: canonical particle record, spatial-hash broad phase, SDF/plane narrow phase, a Jacobi impulse solver and the world-space octree SDF query.

## Entry points / bindings

No stage entry point; the consumer drives its own passes. `ParticlePhysics.glsl` declares:

| Binding | Declaration |
|---------|-------------|
| push constant `PC` | `vec4 spawnCenterRadius` (xyz center, w radius), `vec4 regionMin` (xyz min, w water level), `vec4 regionMax` (xyz max, w grid cell size), `vec4 physics` (x gravity, y restitution, z friction, w damping/s), `vec4 misc` (x dt, y particleCount, z resetSeed bits, w pass), `vec4 spawnParams` (x spawn mode, y spawn speed) |
| set 0 binding 0 | `layout(std430, scalar) buffer ParticleState { Particle particles[]; }` |
| set 0 binding 1 | `layout(std430, scalar) buffer GridCounts { uint gridCounts[]; }` |
| set 0 binding 2 | `layout(std430, scalar) buffer GridEntries { uint gridEntries[]; }` |
| set 0 binding 3 | `layout(std430, scalar) buffer GridExtra { uvec4 gridExtra[]; }` |

`ParticlePhysics.glsl` includes `WorldSdf.glsl`, which declares the octree node table at set 0 bindings 4..9 (`scalar` layout):

| Binding | Declaration |
|---------|-------------|
| 4 | `readonly buffer InSdf0 { vec4 sdf0[]; }` |
| 5 | `readonly buffer InSdf1 { vec4 sdf1[]; }` |
| 6 | `readonly buffer InCube { vec4 cubeMinSize[]; }` |
| 7 | `readonly buffer InMeta { ivec4 meta[]; }` |
| 8 | `readonly buffer InChild03 { ivec4 child03[]; }` |
| 9 | `readonly buffer InChild47 { ivec4 child47[]; }` |

`WorldSdf.glsl` enables `GL_EXT_scalar_block_layout`, which covers the particle buffers because `ParticlePhysics.glsl` includes it first.

## Functions

### Simulation passes

- `uint xorshift32(inout uint state)` — deterministic random stream.
- `float randFloat(inout uint state)` — xorshift value in [0,1).
- `uint cellHash(ivec3 c)` — spatial-hash bucket for an integer cell.
- `uint simParticleCount()` — particle count from `pc.misc.y` (clamped to ≥ 0).
- `bool isActive(uint i)` — `FLAG_ACTIVE` test.
- `bool insideRegion(vec3 pos)` — point inside `[regionMin, regionMax]`.
- `void integrateParticle(uint i)` — semi-implicit Euler with gravity and per-second damping (pass 1).
- `void gridClear(uint b)` — clear one bucket.
- `void scatterParticle(uint i)` — atomic insertion into the hash grid; overflow increments `gridExtra[0].x` (pass 2).
- `void contactSolve(uint i)` — 27-cell pair contacts, terrain SDF and water-plane contacts, plus the Coulomb impulse solve (pass 3/4).
- `void finalizeParticle(uint i)` — retire escaped/non-finite particles and damp resting ones.

### World SDF (`WorldSdf.glsl`)

- `float nodeSdf(uint id, int idx)` — corner `idx` (0..7) of a node.
- `int nodeType(uint id)` — `TYPE_EMPTY` / `TYPE_SURFACE` / `TYPE_SOLID`.
- `bool nodeIsLeaf(uint id)` — leaf flag.
- `vec3 nodeMin(uint id)` / `float nodeSize(uint id)` — node cube.
- `int nodeChild(uint id, int i)` — child slot index, or negative when absent.
- `bool isFiniteF(float v)` / `bool allFinite(vec3 v)` — non-finite guards.
- `bool sdfNodeAt(vec3 pos, out uint nodeId)` — descend to the finest node containing `pos`; false outside the table.
- `float sdfAt(vec3 pos, out float outCellSize)` — trilinear world SDF; returns `SDF_NO_DATA` for empty/absent data.
- `vec3 sdfGradient(vec3 pos, float cellSize)` — finite-difference gradient (outward normal).

## Types

| Type | Fields | Contract |
|------|--------|----------|
| `Particle` | `vec3 position`, `float radius`, `vec3 velocity`, `float mass`, `vec3 prevPosition`, `uint flags` | std430 scalar layout, 48 B stride, set 0 binding 0. This is the canonical record the solver expects. |
| `PC` (push constant) | see the binding table above | Shared by every simulation pass; `misc.w` selects the pass. |

Constants: `GRID_BUCKETS = 8192u`, `GRID_MAX_PER_BUCKET = 64u`, `FLAG_ACTIVE = 1u`, `FRICTION_FACTOR = 1.0`, `SETTLE_SPEED = 0.02`, `SETTLE_DAMPING = 10.0`; `TYPE_EMPTY = 0`, `TYPE_SURFACE = 1`, `TYPE_SOLID = 2`, `SDF_NO_DATA = 1e6`, `MAX_DESCENT_DEPTH = 32`.

## Contracts

- The particle buffer must keep the 48 B canonical layout; the solver never declares an emitter or renderer.
- `WorldSdf.glsl` expects the flattened octree layout consumed by `OctreeTriangles.comp` (entry 0 = world root); the node record layout is defined by [`../octree/RaymarchNodeRecord.glsl`](../octree/RaymarchNodeRecord.glsl) and `OctreeGpuNode` in `src/geometry/octree/topology/OctreeGpuNode.hpp`.
- `gridExtra[0]` is `(overflowCount, pairContacts, terrainContacts, maxContactsPerParticle)`; pass 5 also adds escaped particles to `.z`.
- The water plane is `y = pc.regionMin.w`; particles outside the region are retired by `finalizeParticle()`.
- Consumer: [`../../computation/physics/ParticlePhysics.comp`](../../computation/physics/ParticlePhysics.comp), dispatched by `src/render/passes/wind/ParticlePhysicsSim.cpp`. Related API: [`../octree/API.md`](../octree/API.md), [`../../types/API.md`](../../types/API.md).
