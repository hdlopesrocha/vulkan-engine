# `src/geometry/physics/`

Vulkan-free, deterministic C++23 SDF rigid-body physics service and two wall destruction simulations: the original Voronoi brick-wall fracture (Animation A) and the individual-brick masonry collapse (Animation B). All geometry is analytic SDF (sphere, box, running-bond brick wall, Voronoi brick-wall fragments); no triangle meshes, convex hulls or vertex/index buffers are created for rigid bodies or fragments. The module lives in tier 1 so the app, Animation Studio, tests and render snapshot bridge can share it without including Vulkan.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `SdfBrickWallSdf.hpp/.cpp` | Analytic procedural running-bond brick wall SDF shared by CPU physics and the GLSL twin `shaders/includes/octree/RaymarchDynamicSdf.glsl`. Evaluates jittered rounded bricks, mortar recess/slab, deterministic corner chips, per-brick variation and brick/mortar classification. |
| `SdfLocalGeometry.hpp/.cpp` | Immutable local SDF definition (`Sphere`, `Box`, `BrickWall`, `BrickWallFragment`) with wall-local home offset, retained Voronoi/box half-space plane list, static-wall cut box, cylindrical impact-tunnel carve, surface sample cloud and material helpers. |
| `SdfGeometryLibrary.hpp/.cpp` | Owns immutable geometries by ID; world/local SDF evaluation and gradients, conservative bounds, surface-sample rebuilds, analytical sphere/box mass/inertia and numerical SDF volume/mass/COM/inertia integration for walls and fragments. |
| `SdfRigidBody.hpp/.cpp` | Rigid-body record: transform, quaternion orientation, linear/angular velocity, mass/inverse mass, local/world inertia, density, friction/restitution, world AABB, static/kinematic/dynamic flags, sleeping state, collision filter group/mask and impulse/force/integration helpers. |
| `SdfBroadPhase.hpp/.cpp` | Deterministic uniform spatial grid over body world AABBs; static and dynamic entries share the grid, queries return sorted unique IDs and `computePairs()` returns sorted unique non-static-static candidate pairs. |
| `SdfContactPoint.hpp`, `SdfContactManifold.hpp` | Warm-start contact point (world point/normal/penetration/accumulated normal and tangent impulses) and per-pair manifold with combined friction/restitution and active flag. |
| `SdfCollisionDetector.hpp/.cpp` | SDF narrow phase: AABB reject, sphere-sphere, sphere-vs-SDF (with surface-sample path for cut brick walls), multi-point surface-sample manifolds for fragments/walls/floor, conservative-advancement sphere-vs-static cast, geometric sphere-fully-inside test, CPU SDF ray casts and closest point. |
| `SdfContactSolver.hpp/.cpp` | Deterministic sequential-impulse solver: warm-start impulses, 1..32 iterations, split positional correction, restitution threshold, combined per-pair Coulomb friction (static/kinetic ratio) and sleep/wake support. |
| `SdfRigidBodyWorld.hpp/.cpp` | Reusable SDF rigid-body world: body lifecycle, geometry replacement, broad phase (`setBroadPhaseCellSize`), in-place `makeDynamic()` conversion for structurally failed masonry bricks, fixed-step integration, sphere-vs-static CCD (zero-time resting contacts leave the discrete solver's friction to avoid bleeding rolling speed), persistent manifold cache, solver and sleeping statistics. |
| `SdfDebrisParticle.hpp` | Secondary deterministic dust mote / chip particle record. |
| `SdfWallDestructionSimulation.hpp/.cpp` | High-level Voronoi wall destruction simulation (Animation A): procedural static wall, floor, dense projectile sphere, containment-only fracture trigger, deterministic material-aware Voronoi half-space fracture, SDF-derived fragment mass/inertia, impact-momentum transfer, cylindrical crushed-impact cavity, static wall cut replacement, finer dust/chip particles, checkpoints, exact time seeking and state hash. |
| `SdfMasonryWallSimulation.hpp/.cpp` | Individual-brick masonry destruction simulation (Animation B, no Voronoi fragmentation): running-bond layout of separate rectangular clay bricks (~310), two shared box SDF geometries, static-to-dynamic in-place brick conversion, mortar/support bond graph with impact damage, crack front, eccentric/load-propagated progressive collapse, rolling projectile sphere, rigid-body tumbling, brick-brick/ground collisions, deterministic checkpoints, exact seeking and state hash. |

## Notes

- Fixed timing defaults to 120 Hz with one substep (`substepSeconds() = 1/120`); 30 FPS output advances exactly four fixed steps per frame and 4 s is 480 steps. The masonry simulation exposes 30 Hz with four substeps (`substepSeconds() = 1/120`) so 12 s is 1440 fixed steps and each 30 FPS frame is four steps.
- The destruction trigger is geometric: `sphereFullyInside()` samples the sphere centre/axes and a 64-direction Fibonacci surface cloud against the intact wall SDF; no timestamp trigger exists.
- The static world octree is never touched by physics. The wall static body moves to a cut brick-wall SDF at fracture while fragments are independent dynamic SDF bodies; the renderer queries the static octree and the separate dynamic SDF body list and takes the nearest hit.
- Fracture creates Voronoi fragments from box + bisector half-spaces with a 0.6 mm seam gap, a static cut wall and a cylindrical wall-normal impact tunnel of radius `1.45 * sphere.radius`; the same tunnel is excluded from volume/mass/inertia integration and fragment SDFs, and fragment masses/inertia are derived numerically from the SDF grid.
- Checks default to every 4 fixed steps and store the geometry library, bodies, manifold warm-start cache, RNG state, fracture state, debris and IDs. `advanceToTime()` restores the nearest preceding checkpoint on backward seek and advances whole fixed steps, producing identical state hashes on replay.
- `src/geometry/README.md` and `src/geometry/API.md` index this folder in the geometry tier. Related rendering/shader interface: [`../render/passes/octree/DynamicSdfRecord.hpp`](../../render/passes/octree/DynamicSdfRecord.hpp) and [`../../shaders/includes/octree/RaymarchDynamicSdf.glsl`](../../shaders/includes/octree/RaymarchDynamicSdf.glsl).
