# `src/geometry/physics/` API

Vulkan-free SDF rigid-body physics and brick-wall destruction simulation. Include the owning header directly; no umbrella header.

## Classes and structs

### `SdfWallDestructionSettings::Wall` / `SdfBrickWallSdf` (`SdfBrickWallSdf.hpp`)
- `struct Sample { float distance; Material material; float brickVariation; uint32_t brickRow; uint32_t brickCol; }`; `enum class Material : uint32_t { None = 0, Brick = 1, Mortar = 2 }`.
- `explicit SdfBrickWallSdf(const SdfWallDestructionSettings::Wall& settings = {})`.
- `float distance(const glm::vec3& p) const`, `Sample sample(const glm::vec3& p) const`, `glm::vec3 gradient(const glm::vec3& p, float eps = 0.0015f) const`, `glm::vec3 halfExtents() const`.
- `static uint32_t hashCell(int col, int row, uint32_t seed)`, `static float unitHash(uint32_t h)`.

### `SdfLocalGeometry` (`SdfLocalGeometry.hpp`)
- `enum class SdfLocalShapeType : uint32_t { Sphere = 0, Box = 1, BrickWall = 2, BrickWallFragment = 3 }`.
- Fields: `id`, `type`, `localMin`/`localMax`, `radius`, `halfExtents`, `wall`, `homeCenter` (wall-local COM origin), `planes` (local half-spaces `dot(n,p) <= w`), `cutEnabled/cutMin/cutMax` (static wall aperture), `carveEnabled/carveCenterWall/carveRadius` (cylindrical wall-normal impact tunnel), `surfaceSamples`.
- `float evaluateLocal(const glm::vec3&) const`, `glm::vec3 gradientLocal(const glm::vec3&, float eps = 0.0025f) const`; `uint32_t materialAtLocal(const glm::vec3&) const` (0 none, 1 brick, 2 mortar, 3 sphere, 4 stone/box); `float brickVariationAtLocal(const glm::vec3&) const`; `void recomputeLocalBounds()`.

### `SdfGeometryLibrary` (`SdfGeometryLibrary.hpp`)
- `struct MassProperties { float volume; float mass; glm::vec3 centerOfMass; glm::mat3 inertia; glm::mat3 inverseInertia; }`.
- `const SdfLocalGeometry& get(uint32_t) const`, `bool contains(uint32_t) const`, `size_t size() const`, `SdfLocalGeometry* mutableGeometry(uint32_t)`, `const std::vector<SdfLocalGeometry>& geometries() const`.
- `uint32_t addGeometry(SdfLocalGeometry)`, `addSphere(float radius)`, `addBox(const glm::vec3& halfExtents)`, `addBrickWall(const SdfWallDestructionSettings::Wall&, bool cut = false, cutMin = {}, cutMax = {})`, `addBrickWallFragment(wall, homeCenter, localPlanes, localMin, localMax, bool carveEnabled = false, carveCenterWall = {}, float carveRadius = 0.0f)`.
- `void rebuildSurfaceSamples(uint32_t id, int requestedSamples = 36)`, `rebuildAllSurfaceSamples(int = 36)`.
- `float evaluateLocal(uint32_t, const glm::vec3&) const`, `evaluateWorld(uint32_t, position, orientation, worldPoint) const`, `glm::vec3 gradientWorld(uint32_t, position, orientation, worldPoint) const`.
- `MassProperties computeMassProperties(uint32_t geometryId, float density, int resolution = 20) const` — analytic sphere/box or deterministic grid integration (`d <= 0` voxels, `resolution` along the longest local bound axis) for walls/fragments.
- `void restoreRaw(std::vector<SdfLocalGeometry> geometries)` — checkpoint restore (rebuilds `nextId_`).

### `SdfRigidBody` (`SdfRigidBody.hpp`)
- Body fields: `id`, `geometryId`, `position`, `orientation`, `linearVelocity`, `angularVelocity`, `mass`/`inverseMass`, `centerOfMassLocal`, `inertiaLocal`/`inverseInertiaLocal`, `accumulatedForce`/`accumulatedTorque`, `density`, `friction`, `restitution`, local/world AABB bounds, `isStatic`/`isKinematic`, `sleeping`/`sleepTimer`, `collisionGroup`/`collisionMask`, `isBrickWall`.
- `bool isDynamic() const`; `glm::mat3 worldInertia() const`, `inverseWorldInertia() const`; `glm::vec3 centerOfMassWorld() const`, `pointVelocity(const glm::vec3& worldPoint) const`.
- `void setMassProperties(const MassProperties&, float density)`, `updateWorldBounds(const SdfGeometryLibrary&)`, `applyImpulse(impulse, worldPoint)`, `applyCentralImpulse(impulse)`, `applyForce`, `applyForceAtPoint`, `applyTorque`, `wake()`, `integrateVelocities(float gravity, float dt)`, `integrateTransform(float dt)`, `bool collidesWith(const SdfRigidBody&) const`.
- Impulses do not implicitly wake bodies (contact warm-start/solver impulses must not reset sleep timers); external callers call `wake()`. Orientation integrates with `angleAxis(|w| dt, w/|w|)`; light free-flight damping (0.015/s linear, 0.035/s angular) is applied.

### `SdfBroadPhase` (`SdfBroadPhase.hpp`)
- `void configure(float cellSize)` (clamped 0.05..10 m, rebuilds cells), `clear()`, `insert(bodyId, worldMin, worldMax, isStatic)`, `remove(bodyId)`, `update(bodyId, worldMin, worldMax, isStatic)`.
- `void query(worldMin, worldMax, std::vector<uint32_t>& outIds) const` (sorted unique), `void computePairs(std::vector<std::pair<uint32_t,uint32_t>>& outPairs) const` (sorted unique, skips static-static), `trackedBodies()`, `occupiedCells()`, `candidatePairsLastBuild()`, `resetStats()`.

### `SdfContactPoint` / `SdfContactManifold` (`SdfContactPoint.hpp`, `SdfContactManifold.hpp`)
- `struct SdfContactPoint { glm::vec3 positionWorld; glm::vec3 normal; float penetration; float normalImpulse; float tangentImpulseU; float tangentImpulseV; bool warmStarted; }`.
- `struct SdfContactManifold { uint32_t bodyA, bodyB; std::vector<SdfContactPoint> points; float friction; float restitution; bool active; }`.

### `SdfCollisionDetector` (`SdfCollisionDetector.hpp`)
- `struct Stats { uint64_t pairTests; uint64_t sdfEvaluations; uint64_t contactPoints; }`; `struct RayHit { bool hit; float t; uint32_t bodyId; glm::vec3 positionWorld, normalWorld, localPosition; }`; `struct SphereCastResult { bool hit; float toi; glm::vec3 position, normal; uint32_t bodyId; }`.
- `static bool rayAabb(origin, direction, boxMin, boxMax, float& tEnter, float& tExit)`.
- `static bool detectPair(const SdfRigidBody& a, const SdfRigidBody& b, const SdfGeometryLibrary&, float contactTolerance, SdfContactManifold& out, const SdfContactManifold* previous, Stats&)`.
- `static bool sphereFullyInside(const SdfRigidBody& sphere, const SdfRigidBody& container, const SdfGeometryLibrary&, float tolerance, float* outMaxSampleSdf = nullptr)`.
- `static SphereCastResult sphereCast(center, velocity, radius, dt, const SdfRigidBody& target, const SdfGeometryLibrary&, float tolerance = 0.001f)`.
- `static bool rayCastBody(body, library, origin, direction, tMax, RayHit& out, int maxSteps = 96)`; `static bool rayCastScene(bodies, library, origin, direction, tMax, RayHit& out, int maxSteps = 96)`; `static glm::vec3 closestPointOnBody(body, library, worldPoint, glm::vec3* outNormal)`.
- Narrow phase: sphere-sphere analytic; sphere-vs-SDF uses SDF/gradient at the sphere centre, except cut brick walls (`BrickWall` + `cutEnabled`) which test a 64-direction Fibonacci surface cloud against the actual cut solid so the sphere can pass through the aperture; non-sphere pairs use both bodies' surface sample clouds with gradients, deduplicated to up to 6 contacts within 0.025–0.03 m and matched to previous manifold impulses by position/normal.

### `SdfContactSolver` (`SdfContactSolver.hpp`)
- `struct Stats { uint64_t manifoldCount; contactCount; iterationsRun; wakingEvents; }`.
- `static void solve(std::vector<SdfRigidBody>& bodies, std::vector<SdfContactManifold>& manifolds, const SdfWallDestructionSettings::Physics&, float dt, Stats&)`.
- Warm starts accumulated normal/tangent impulses; per-pair friction is `manifold.friction` with kinetic ratio `dynamicFriction/staticFriction`; restitution applies only above 0.65 m/s approach; Baumgarte bias `beta=0.12`, penetration slop `contactTolerance*0.5`, positional correction 22% with 5 cm cap; normal/tangent impulses accumulate and clamp Coulomb cone.

### `SdfRigidBodyWorld` (`SdfRigidBodyWorld.hpp`)
- `struct StepStats { uint64_t broadPhaseCells, broadPhasePairs, pairTests, sdfEvaluations, manifoldCount, contactPoints, solverIterations, continuousHits, sleepingBodies, wakingEvents; }`.
- `SdfGeometryLibrary& geometryLibrary()` / const; `uint32_t addStaticBody(geometryId, position = {}, orientation = {}, friction = 0.7f, restitution = 0.0f, group = 1u, mask = 0xFFFFFFFFu, isBrickWall = false)`, `addKinematicBody(...)`, `addDynamicBody(geometryId, density, position, orientation, linearVelocity = {}, angularVelocity = {}, friction = 0.55f, restitution = 0.15f, group = 8u, mask = 0xFFFFFFFFu, massResolution = 18)`, `addDynamicBodyWithMassProperties(geometryId, density, const MassProperties&, position, orientation, linearVelocity, angularVelocity, friction, restitution, group, mask)`.
- `bool removeBody(uint32_t id)`, `bool makeDynamic(uint32_t id, float density, const MassProperties&, const glm::vec3& linearVelocity = {}, const glm::vec3& angularVelocity = {}, uint32_t group = 8u, uint32_t mask = 0xFFFFFFFFu)` (converts a supported static body in place preserving id/transform), `void setBroadPhaseCellSize(float cellSize)`, `SdfRigidBody* findBody(uint32_t)` / const, `std::vector<SdfRigidBody>& bodies()` / const, `const std::map<uint64_t, SdfContactManifold>& manifolds() const`.
- `bool replaceGeometry(bodyId, geometryId, float density = 0.0f)`, `setBodyTransform`, `setBodyVelocities`, `setBodyCollisionFilter`, `updateBroadPhase()`.
- `void step(float dt, const SdfWallDestructionSettings::Physics&)` — gravity/torque integration, sphere-vs-static CCD (skips brick-wall bodies because the cut aperture uses surface-sample discrete contacts; zero-time resting hits only cancel normal velocity without applying impact-only tangential damping so a rolling sphere keeps its speed), transform integration, broad-phase candidate pairs, persistent SDF manifolds, solver, sleep update (`sleepTimer >= sleepTime`, thresholds from settings).
- `const StepStats& lastStepStats() const`, `uint32_t nextBodyId() const`, `restoreRaw(geometries, bodies, manifolds, nextBodyId)`.

### `SdfDebrisParticle` (`SdfDebrisParticle.hpp`)
- `struct SdfDebrisParticle { uint32_t id; uint32_t kind; glm::vec3 position; glm::vec3 velocity; float radius; float age; float lifetime; float seed; float density; bool active; }`; `kind 0` fine dust mote (drags, small radius growth), `kind 1` secondary chip (ballistic, bounces on floor).

### `SdfWallDestructionSimulation` (`SdfWallDestructionSimulation.hpp`)
- `struct Stats { uint32_t fragmentCount, dustParticles, chipParticles; uint64_t totalFixedSteps, broadPhasePairs, sdfEvaluations, contactPoints, solverIterations, continuousHits, sleepingBodies; double physicsTimeMs, lastStepMs, fractureTimeMs; float affectedWallVolume, fragmentVolumeSum; uint32_t voronoiSeeds, voronoiPlanesRetained; uint64_t triggerStep; bool fractured, triggeredByContainment; }`.
- `void reset(const SdfWallDestructionSettings&)`, `bool configure(const SdfWallDestructionSettings&)` (reset only when settings content hash changes), `const SdfWallDestructionSettings& settings() const`.
- `void stepFixed()`, `void advanceToTime(double localSeconds)`, `int currentStep() const`, `double currentTime() const`, `int targetStepForTime(double localSeconds) const`.
- Accessors: `fractured()`, `fractureStep()`, `sphereContained()`, `sphereBodyId()`, `wallBodyId()`, `groundBodyId()`, `fragmentBodyIds()`, `debrisParticles()`, `world()` / const, `stats()`.
- `uint64_t stateHash() const`, `void setCheckpointEvery(int fixedSteps)` (default 4), `size_t checkpointCount() const`, `bool hasCheckpointAtStep(int) const`, `fractureBoxMin()/fractureBoxMax()`, `sphereMaxContainmentSdf()`.
- Construction: static intact brick wall at `(0, height/2, 0)`, static floor box (top `y=0`), dynamic dense sphere from settings. The sphere ignores the wall via collision groups until full containment triggers fracture; at fracture it creates the fracture box (affected width/height clamped to the wall), deterministic material-aware Voronoi seeds, box+Voronoi half-space cells, integrates voxel volume/mass/COM/inertia excluding a cylindrical wall-normal impact tunnel of radius `sphere.radius*1.45`, creates SDF fragments with local origin at COM, replaces the static wall with a cut brick-wall SDF, applies impact-derived impulses (broad Gaussian + base weight; default fraction 1.0) and spawns 64*dustIntensity dust motes and 28*secondaryDebris chips. Checkpoints capture geometry library, bodies, manifolds, RNG, fracture/debris state and IDs.


### `SdfMasonryWallSimulation` (`SdfMasonryWallSimulation.hpp`)

- `struct Brick { uint32_t id; int row, col; uint32_t seed; glm::vec3 localCenter, halfExtents; bool halfBat; int expectedBelow; uint32_t bodyId; bool dynamic, pendingDetach; float detachTimer, damage, load, unsupportedTime; bool crackApplied; float crackArrival, crackSeverity; bool hadGroundContact; }`.
- `struct Bond { uint32_t a, b; float integrity; bool broken; }`.
- `struct Stats { uint32_t brickCount, fullBrickCount, halfBrickCount, detachedBrickCount, sleepingBrickCount, bondCount, brokenBondCount, dustParticles, chipParticles, rows, columns; uint64_t totalFixedSteps, broadPhasePairs, contactPoints, sdfEvaluations, solverIterations, continuousHits, impactStep; double physicsTimeMs, lastStepMs, impactTimeMs; float mortarIntegrityAverage; bool impacted; }`.
- `void reset(const SdfMasonryWallDestructionSettings&)`, `bool configure(...)` (reset on content-hash change), `settings()`, `stepFixed()`, `advanceToTime(double)`, `currentStep()`, `currentTime()`, `targetStepForTime(double)`.
- Accessors: `impacted()`, `impactStep()`, `impactLocal()`, `impactWorld()`, `sphereBodyId()`, `groundBodyId()`, `fullBrickGeometryId()`, `halfBrickGeometryId()`, `wallPosition()`, `wallHalfExtents()`, `mortarHalfExtents()`, `brickCount()`, `bricks()`, `bonds()`, `debrisParticles()`, `world()`, `stats()`, `bool detachBrick(uint32_t brickIndex, const glm::vec3& impulseVelocity = {})`.
- `uint64_t stateHash() const`, `void setCheckpointEvery(int fixedSteps)` (default 30), `checkpointCount()`, `hasCheckpointAtStep(int)`.
- Layout/mechanics: running-bond stretcher layout derived from wall width/height/brick length/height/depth/mortar; full bricks on even courses, half-bat ends + full bricks on odd courses; all bricks share two analytic box SDF geometries. Intact bricks are static bodies; impact is detected when the rolling projectile sphere's leading surface reaches the wall front plane; bricks whose centres lie inside `directImpactRadius` detach immediately with an impact-derived velocity/angular velocity, while outer bricks accumulate distance-weighted `damage` and a seeded crack-front arrival (`dist / crackSpeed`). Unsupported bricks (no intact below load path) detach after `supportDelay`; damaged/loaded eccentrically supported bricks fail after a longer delay, and each detachment breaks incident bonds and transfers `neighborLoad` to neighbours, producing progressive collapse. Detached bricks become dynamic bodies in place with clay density/mass/inertia and collide with the ground and each other; dust/chip particles are separate visual bodies. Checkpoints copy geometry library, bodies, manifolds, RNG, impact, brick/bond state and debris. State hash covers all of it.
