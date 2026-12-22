# GPU water droplets (SDF particle simulation + ray-marched rendering)

A 2048-particle water-droplet system that reuses the engine's octree SDF as
both its collision geometry and its rendering field. The particles are spawned
inside a 128 m sphere at cloud level, fall under gravity, collide with the
terrain SDF, with the water plane and with each other, and are re-seeded every
30 s.

## Reuse: one SDF for rendering and physics

| Piece | Reused component | Notes |
|---|---|---|
| Collision geometry | Octree SDF corner samples | `LocalScene::buildSdfRegionTable` flattens the subtree(s) intersecting the simulation region into `OctreeGpuNode` — the exact node layout the GPU topology pass consumes (`src/geometry/octree/topology/OctreeTopologyTypes.hpp`) |
| Node semantics | entry 0 = world root, `type` 1 = surface / 2 = solid / 0 = empty, `flags` bit0 = leaf, corner bit order `bit2=x, bit1=y, bit0=z`, `INFINITY` = no data | identical to `shaders/computation/octree/OctreeTriangles.comp` |
| SDF evaluation | root descent + trilinear corner interpolation | `sdfNodeAt` / `sdfAt` / `sdfGradient` in `shaders/includes/physics/WorldSdf.glsl` mirror the walker's arithmetic (documented duplicate: the topology tables are per-chunk and transient, so a world-space query needs its own persistent table) |
| Particle radius | `Settings::dropletRadius` | the *same* value drives the SDF contact query and the rendered sphere: switching render settings can never change the collision shape |

The region table is built once per scene (never per frame): a rigid-body
transform is just a particle position, so nothing has to be rebuilt when a
droplet moves.

## Deterministic offline rendering

`DropletController::resetForDeterministicRender()` calls
`ParticlePhysicsSim::resetDeterministic(1)` (fixed spawn seed, resetPending),
clears the reset timer and current radius at the start of an offline session.
`DropletController::advanceOfflineSimulation()` performs exactly one fixed-step
simulation update per output frame (including pre-roll frames and manifest-
skipped frames) and is called by
`MyApp::advanceOfflineParticleSimulation()` together with the wind-particle
deterministic step. During frame recording `DropletController::dispatch(...,
simulate=false)` only prepares the draw count so temporal sub-samples hold the
output frame's particle state instead of advancing it again.

## Simulation (`services/ParticlePhysicsSim.{hpp,cpp}` + generic `shaders/computation/physics/ParticlePhysics.comp`)

The physics is generic and shared, not droplet-specific:

| Layer | File | Contents |
|---|---|---|
| SDF query | `shaders/includes/physics/WorldSdf.glsl` | node-table bindings (set 0, 4..9), descent, trilinear sample, gradient — reusable by any compute shader that binds a flattened octree region |
| Particle physics | `shaders/includes/physics/ParticlePhysics.glsl` | canonical particle record (set 0 binding 0), push-constant block, spatial hash (bindings 1..3), integration, SDF/plane contacts, Jacobi impulse solver, finalize |
| Generic pass | `shaders/computation/physics/ParticlePhysics.comp` | pass dispatch (spawn/integrate/grid/contacts/finalize) + pluggable spawn modes (`pc.spawnParams.x`: 0 = ball above the terrain, 1 = box in the region) |
| Droplet driver | `services/ParticlePhysicsSim.{hpp,cpp}` | configures the pass for the water droplets (spawn centre above the height map, water level, tuning), uploads the octree region table, records the dispatches |

Rendering stays completely separate (`DropletRenderer` ray-marches the spheres);
the collision geometry is the SDF and never depends on how particles are drawn.

One compute pipeline, six passes selected by a push-constant id:

| Pass | Work |
|---|---|
| SPAWN | deterministic hash(i, seed) → uniform point in the spawn sphere, small random velocity, `flags = active` |
| INTEGRATE | semi-implicit Euler: `v.y -= g·dt`, linear damping, `prev = p`, `p += v·dt` |
| GRID CLEAR | zero the 8192-bucket spatial hash counts |
| GRID SCATTER | `atomicAdd` bucket slot per active particle (64 slots/bucket, overflow counted) |
| CONTACTS | one solver iteration: 27-cell pair sweep (half impulses + split positional correction), terrain SDF contact (gradient normal, restitution + Coulomb-clamped friction), water-plane contact |
| FINALIZE | retire particles outside the region, damp resting particles |

* Fixed timestep: the frame delta is split into `Settings::dropletSubsteps`
  equal substeps (clamped to 0.1 s per frame so a hitch cannot tunnel a droplet
  through the SDF in one step).
* `Settings::dropletSolverIterations` iterations of CONTACTS run per substep.
* The solver is Jacobi-style: an invocation reads neighbours but writes only its
  own record, so the result never depends on workgroup order; each side of a
  pair applies half of the shared impulse (momentum conserving).
* All state is device-local; the host never uploads particle data per frame.
  Only the node table (once per scene), the radius/mass pattern (once per
  radius change) and the optional diagnostics counters are host traffic.
* Vulkan: explicit `vkCmdPipelineBarrier2` between passes, plus a final
  compute → vertex/fragment barrier so the droplet draw in the same command
  buffer reads the freshly written state.

## Rendering (`vulkan/renderer/water/DropletRenderer.{hpp,cpp}` + `DropletRenderer.vert/.frag`)

* One camera-facing billboard per droplet (6 non-indexed vertices, instanced
  over the state buffer, camera basis from the inverse view-projection): no
  vertex buffer, no cull-mode guesswork, every covered pixel shaded once.
* The fragment stage sphere-traces the droplet SDF (32 steps, analytic entry as
  the fallback) and shades:
  * refraction through the sphere (`Settings::dropletIor`, entry + exit taps,
    total internal reflection falls back to the reflection sample),
  * reflection along `reflect(v, n)` from the sky view,
  * Schlick Fresnel mixing, feathered silhouette coverage,
  * `gl_FragDepth` from the hit position so later draws depth-test correctly.
* Drawn inside the solid color pass after the opaque geometry: depth test on,
  depth write off, premultiplied coverage blending. Droplets are therefore
  composited with the solid scene and occluded by terrain, water and vegetation
  exactly like other transparent geometry.

## Configuration

`Settings` (see `src/core/settings/Settings.hpp`) + the *Droplets* widget
(`widgets/PhysicsWidget.{hpp,cpp}`): master toggle, count, spawn radius/height,
particle radius, reset interval, gravity, restitution, friction, damping, IOR,
solver iterations, substeps, stats readback, "Reset now".

The Main scene leaves droplets disabled under both graphics presets. Animation
Studio owns particle physics per sequence through the registered
`effects.particles.*` tracks and the **Add Particle Physics** preset; the preset
adds editable camera and effect tracks plus MP4 output settings. Per-sequence
renders reset the deterministic particle state before pre-roll and step it once
per output frame. The Physics widget and `VULKAN_DROPLETS=1` remain explicit
manual/diagnostic overrides.

Headless / diagnostics environment variables:

| Variable | Effect |
|---|---|
| `VULKAN_DROPLETS=0\|1` | enable (1) or disable (0) droplets; enabling also turns on stats (same state as the widget) |
| `VULKAN_GRAPHICS_QUALITY=maximum\|minimal` | select the boot graphics preset (both leave auto-enabled droplets off; use Animation Studio presets/tracks or `VULKAN_DROPLETS=1`); `VULKAN_NO_DROPLETS` overrides it |
| `VULKAN_DROPLET_COUNT=N` | particle count (1..8192) |
| `VULKAN_DROPLET_RADIUS=R` | particle radius in metres |
| `VULKAN_DROPLET_DT=dt` | force a fixed per-frame simulation delta (slow software rasterizers) |
| `VULKAN_STREAM_DIAG=1` | chunk streaming counters (see AGENTS) |

`Settings::dropletStats` (or `VULKAN_DROPLETS=1`) prints one line per second:

```
[droplets] pairContacts=.. terrain+escaped=.. gridOverflow=.. maxContactsPerParticle=..
           | active=.. y[min=.. mean=.. max=..] | p0=(x,y,z) r=.. |v0|=..
```

`terrain+escaped` counts SDF contacts **and** particles retired by the finalize
pass (the shader has one shared counter slot for both); `gridOverflow` counts
particles dropped from a full hash bucket.

## Known limitations / next steps

* **Contact generation is sphere-based.** A droplet is a sphere SDF, so the
  narrow phase is an exact sphere-vs-SDF query (distance + gradient). Arbitrary
  rigid-body SDF contacts (multi-contact manifolds between extended bodies,
  nonuniform scaling, concave shapes) are *not* implemented: that needs
  surface sampling or iterative closest-point manifolds per pair.
* **No continuous collision detection.** The terrain is a volume SDF, not a thin
  shell, so a fast droplet that overshoots the surface is pushed back out over
  the next iterations instead of tunnelling permanently; thin geometry would
  need conservative advancement or swept bounds.
* **No warm starting / persistent contacts** (contacts are rebuilt every
  substep), so resting stacks are stable but not perfectly rigid.
* **Rendering has a single mode** for droplets (direct SDF ray marching). The
  generic per-object `renderMode` / `maxLod` / `pixelErrorThreshold` /
  `materialLodBias` configuration of the wider design is not implemented: the
  adaptive-mesh path for these particles would mean generating 2048 sphere
  meshes per frame, which the ray-marched path exists to avoid.
* **Water-plane contact** uses the flat level (y = 0, the sea-level clip top
  from `HeightmapIslandTerrain`); the water layer's own SDF is not queried.
