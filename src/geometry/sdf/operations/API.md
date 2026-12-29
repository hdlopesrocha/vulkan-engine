# `src/geometry/sdf/operations/` API

Per-corner CSG operations used by the octree brush apply, and composable `SignedDistanceFunction` wrappers/transforms built from existing fields.

## Classes

### `SignedDistanceOperation` (`SignedDistanceOperation.hpp`)
Per-corner combine contract.
- `virtual ~SignedDistanceOperation() = default`
- `virtual float combine(float existing, float shape) const = 0` — combines the two corner distances.
- `virtual bool propagatesFromInfinity() const = 0` — whether an unknown/`INFINITY` existing corner is replaced by the shape value.
- `virtual bool preservesSolid() const = 0` — whether solid subtrees can be skipped.
- `virtual bool preservesEmpty() const = 0` — whether empty subtrees can be skipped.
- `virtual bool paintsVertices() const` — default `false`; `true` for material-only operations that must reach pruned subtrees.

### `AddSignedDistanceOperation` (`AddSignedDistanceOperation.hpp`)
Union (`min(existing, shape)`); `final`, inherits `SignedDistanceOperation`.
- `float combine(float existing, float shape) const override`
- `bool propagatesFromInfinity() const override` → `true`
- `bool preservesSolid() const override` → `true`
- `bool preservesEmpty() const override` → `false`

### `DeleteSignedDistanceOperation` (`DeleteSignedDistanceOperation.hpp`)
Subtraction (`max(existing, -shape)`); `final`, inherits `SignedDistanceOperation`.
- `float combine(float existing, float shape) const override`
- `bool propagatesFromInfinity() const override` → `false`
- `bool preservesSolid() const override` → `false`
- `bool preservesEmpty() const override` → `true`

### `PaintSignedDistanceOperation` (`PaintSignedDistanceOperation.hpp`)
Material-only paint that keeps the existing surface (`min(existing, max(existing, shape))`); `final`, inherits `SignedDistanceOperation`.
- `float combine(float existing, float shape) const override`
- `bool propagatesFromInfinity() const override` → `false`
- `bool preservesSolid() const override` → `true`
- `bool preservesEmpty() const override` → `true`
- `bool paintsVertices() const override` → `true`

### `InterpolatedDistanceFunction` (`InterpolatedDistanceFunction.hpp`)
Linear blend of two referenced fields; inherits `SignedDistanceFunction`.
- `InterpolatedDistanceFunction(const SignedDistanceFunction &source, const SignedDistanceFunction &target, float factor, const Transformation &model, float bias)`
- `float distance(const glm::vec3 &p) const override` — `mix(source, target, factor)`.
- `ContainmentType check(const BoundingCube &cube) const override`
- `bool isContained(const BoundingCube &cube) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override` — union of both operand bounds.

### `IntersectedDistanceFunction` (`IntersectedDistanceFunction.hpp`)
Hard intersection (`max(a, b)`) that forwards a single operand's heightfield cache and finite clip bounds; inherits `SignedDistanceFunction` and `HeightFieldSurface`.
- `IntersectedDistanceFunction(const SignedDistanceFunction &a, const SignedDistanceFunction &b)`
- `float distance(const glm::vec3 &p) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`
- `bool isInfinite() const override`
- `glm::vec3 getCenter() const override`, `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `const HeightFieldSurface * heightFieldSurface() const override` — non-null only when exactly one operand is a heightfield.
- `HeightFieldColumn sampleColumn(float x, float z) const override`, `float distanceFromColumn(const glm::vec3 &p, const HeightFieldColumn &column) const override`

### `SubtractedDistanceFunction` (`SubtractedDistanceFunction.hpp`)

Hard subtraction of two referenced fields: `max(base.distance(p), -cut.distance(p))`.
The result is a subset of `base`, so its centre and conservative bound come from
`base`; subtracting a finite cut from an infinite base stays infinite.
- `SubtractedDistanceFunction(const SignedDistanceFunction &base, const SignedDistanceFunction &cut)`
- `float distance(const glm::vec3 &p) const override`
- `ContainmentType check(const BoundingCube &cube) const override` — disjoint when the base is disjoint or the cut fills the cube; contains only when the base fills the cube and the cut misses it.
- `bool isContained(const BoundingCube &cube) const override` — the base's containment is sufficient.
- `bool isInfinite() const override` — follows the base.
- `glm::vec3 getCenter() const override`, `BoundingSphere getSphere(const Transformation &model, float bias) const override` — base centre and base sphere plus `bias`.

### `UnitedDistanceFunction` (`UnitedDistanceFunction.hpp`)

Hard union (`min(a, b)`) of two referenced fields. The result contains both
operands, so its centre and conservative bound enclose both bounds, and it is
infinite when either operand is infinite.
- `UnitedDistanceFunction(const SignedDistanceFunction &a, const SignedDistanceFunction &b)`
- `float distance(const glm::vec3 &p) const override`
- `ContainmentType check(const BoundingCube &cube) const override` — contains when either operand contains the cube; disjoint only when both are disjoint.
- `bool isContained(const BoundingCube &cube) const override` — both operands must fit.
- `bool isInfinite() const override` — true when either operand is infinite.
- `glm::vec3 getCenter() const override`, `BoundingSphere getSphere(const Transformation &model, float bias) const override` — the smallest sphere enclosing both operand spheres, plus `bias`.

### `MultiUnionDistanceFunction` (`MultiUnionDistanceFunction.hpp`)

Hard union of any number of referenced fields:
`distance(p) = min(shape_0.distance(p), ..., shape_n.distance(p))`. One genuine
N-input combine (no binary-wrapper chain), so a whole procedural tree is
stamped with a single `Octree::apply` and no intermediate SDF geometry.
A flat BVH over the operand bounds accelerates `distance()` and `check()`; it
is immutable after construction and safe for concurrent octree workers.
- `explicit MultiUnionDistanceFunction(std::vector<const SignedDistanceFunction*> shapes)` — copies the operand pointers (not the shapes), builds the BVH and the single AABB.
- `float distance(const glm::vec3 &p) const override` — exact `min` over the operands for fields whose reported value is no smaller than the signed distance to their AABB (exact primitives and the tree's uniform-scale capsules); pruned by the BVH box lower bounds. A strongly under-reporting field can return a less negative value than the full min, but sign/occupancy stays exact.
- `ContainmentType check(const BoundingCube &cube) const override` — contains when any operand contains the cube; disjoint only when every operand is disjoint.
- `bool isContained(const BoundingCube &cube) const override` — every finite operand must fit; an infinite operand never fits.
- `bool isInfinite() const override` — true when any operand is infinite.
- `glm::vec3 getCenter() const override`, `BoundingSphere getSphere(const Transformation &model, float bias) const override` — centre of the AABB and a sphere enclosing it, plus `bias`.
- `const BoundingBox & bounds() const` — the one AABB enclosing every finite operand. A hard union adds no blend extent; a smooth-union variant must widen this box by its blend radius.
- `std::size_t shapeCount() const` — number of referenced operands (including infinite ones).

### `SweepSignedDistanceFunction<T>` (`SweepSignedDistanceFunction.hpp`)
Template that sweeps a primitive between two placements; inherits `SignedDistanceFunction`.
- `SweepSignedDistanceFunction(const T &f1, const T &f2, const Transformation &model, float bias)` — stores both placements by value.
- `virtual ~SweepSignedDistanceFunction() = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`
- `glm::vec3 getCenter() const override`

### `ExtrudeDistanceFunction` (`ExtrudeDistanceFunction.hpp`)
Extrudes a normalized `SignedDistance2D` profile along local Z; inherits `SignedDistanceFunction`.
- `ExtrudeDistanceFunction(std::shared_ptr<const SignedDistance2D> profile, const Transformation &model, float bias)` — `scale.xy` scale the profile, `scale.z` is the extrusion half-thickness.
- `~ExtrudeDistanceFunction() override = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`
- `glm::vec3 getCenter() const override`

### `RevolveDistanceFunction` (`RevolveDistanceFunction.hpp`)
Revolves a normalized `SignedDistance2D` profile 360° around an arbitrary local axis (default local Y); inherits `SignedDistanceFunction`.
- `RevolveDistanceFunction(std::shared_ptr<const SignedDistance2D> profile, const Transformation &model, float bias, const glm::vec3 &axis = glm::vec3(0.0f, 1.0f, 0.0f))` — `axis` is a direction in the primitive's local model space (it rotates with `model.quaternion`) and is normalized at construction; a near-zero axis falls back to local Y. Profile `x` is radial distance from the axis, `y` is axial coordinate; `scale.x` scales the radial profile coordinate, `scale.y` scales the axial profile coordinate, and `scale.z` is unused for the revolved solid. `bias` only pads the bound.
- `~RevolveDistanceFunction() override = default`
- `float distance(const glm::vec3 &p) const override`
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`
- `glm::vec3 getCenter() const override`
- `glm::vec3 getAxis() const` — normalized stored local axis.

### `BendDistanceFunction` (`BendDistanceFunction.hpp`)
Rotates every YZ slice around local X by `bendRate * localX`; inherits `SignedDistanceFunction`.
- `BendDistanceFunction(const SignedDistanceFunction &function, float bendRate, const Transformation &model, float bias)`
- `~BendDistanceFunction() override = default`
- `float distance(const glm::vec3 &p) const override` — divided by a conservative Lipschitz factor.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`
- `glm::vec3 getCenter() const override`

### `TwistDistanceFunction` (`TwistDistanceFunction.hpp`)
Twists around an arbitrary local axis through the wrapped primitive's center by `twistRate * axial`; inherits `SignedDistanceFunction`.
- `TwistDistanceFunction(const SignedDistanceFunction &function, float twistRate, const Transformation &model, float bias, const glm::vec3 &axis = glm::vec3(0.0f, 1.0f, 0.0f))` — `axis` is a local direction (default local Y), normalized at construction; a near-zero axis falls back to local Y. `bias` only pads the bound.
- `~TwistDistanceFunction() override = default`
- `float distance(const glm::vec3 &p) const override` — divided by a conservative Lipschitz factor.
- `BoundingSphere getSphere(const Transformation &model, float bias) const override`
- `ContainmentType check(const BoundingCube &cube) const override`, `bool isContained(const BoundingCube &cube) const override`
- `glm::vec3 getCenter() const override`
- `glm::vec3 getAxis() const` — normalized stored local axis.

## Structs and enums

None declared in this folder.

## Free functions

None.

## Contracts

- `Add`/`Delete` operate on geometry only; `Paint` also carries material, HSV, texture technique and UV data through the traversal. The operation flags drive `Octree::shape` pruning, so changing them changes which subtrees are skipped.
- `InterpolatedDistanceFunction`, `IntersectedDistanceFunction`, `SubtractedDistanceFunction`, `UnitedDistanceFunction` and `MultiUnionDistanceFunction` reference their operands; the caller must keep them alive for the wrapper's lifetime (the brush path builds and applies them synchronously, the tree path keeps the capsules in `tree::TreeGeometry`). Their result is a conservative 1-Lipschitz field, not an exact Euclidean distance.
- `MultiUnionDistanceFunction` evaluates `min` over its operands; the BVH only skips operands whose box lower bound cannot beat the current minimum under the value-exactness precondition above, so pruning never changes a value for exact or uniform-scale operands and never changes occupancy.
- `IntersectedDistanceFunction` with one infinite heightfield keeps the heightfield's column cache while the finite clip supplies `check()`/`isContained()` and bounds.
- `ExtrudeDistanceFunction`, `RevolveDistanceFunction` and `SvgPolygonDistanceFunction` share ownership of their 2D profile through `std::shared_ptr<const SignedDistance2D>`.
- `SweepSignedDistanceFunction<T>` stores both `T` placements by value; `T` must be copyable and usable as a signed distance function with a `distance()` method.
- Base contract: [../core/API.md](../core/API.md). Related effects: [../effects/API.md](../effects/API.md). Folder overview: [README.md](README.md).

### `FiniteRepetitionDistanceFunction` (`FiniteRepetitionDistanceFunction.hpp`)
Finite lattice repetition of a referenced child SDF; inherits `SignedDistanceFunction`.
- `FiniteRepetitionDistanceFunction(const SignedDistanceFunction& child, const glm::ivec3& counts, const glm::vec3& spacing, const glm::vec3& origin, const Transformation& model = Transformation(), float bias = 0.0f)`.
- `glm::ivec3 counts() const`, `glm::vec3 spacing() const`, `const SignedDistanceFunction& child() const`.
- `float distance(const glm::vec3& p) const override` — clamps lattice indices to finite cells (zero-count axes are empty) and conservatively unions neighbouring cells near boundaries; never periodic/wrapping.
- `BoundingSphere getSphere(const Transformation& model, float bias) const override` — finite conservative bound enclosing every copy.

### `ContourRainbow` (`ContourRainbow.hpp`)
- `static float contourLength(const ContourRainbowConfig& config)`
- `static float normalizedPosition(const ContourRainbowConfig& config, const glm::vec2& worldXZ)` — continuous periodic arc-length parameter `[0,1)` projected onto the reference rounded rectangle, independent of radial tier offset.
- `static float hueDegrees(const ContourRainbowConfig& config, const glm::vec2& worldXZ)`
- `static glm::vec2 snappedContourPoint(const ContourRainbowConfig& config, const glm::vec3& worldPosition)` — snaps to nearest finite-repetition cell centre when `quantizeToLattice` is set.
- `static glm::vec3 brushHsvTint(const ContourRainbowConfig&, const glm::vec3&)`
- `static glm::vec3 impostorTint(const ContourRainbowConfig&, const glm::vec3&)`
- `static glm::vec3 hsvToRgb(float hueDegrees, float saturation, float value)`
- `static float rgbHueDegrees(const glm::vec3& rgb)`

Defined in `src/geometry/sdf/types/ContourRainbowConfig.hpp` (shared POD config with `center`, `halfExtents`, `cornerRadius`, `hueOffsetDegrees`, `sourceBaseHueDegrees`, brush/impostor saturation/value, and optional finite-repetition lattice counts/spacing/origin/transform).
