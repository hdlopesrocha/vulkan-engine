# Smooth secondary-SDF primitive blending

## Summary

The secondary-SDF pattern system can now transform one solid shape into another
as a continuous geometric operation. The source is the material's existing
`displacementPattern`; the destination is a new `displacementPatternTarget`.
Both are evaluated on the GPU in the same shared cell frame and their signed
fields are mixed:

```
d(p) = mix(d_source(p), d_target(p), t(p))
```

`t = 0` reproduces the source exactly, `t = 1` reproduces the destination
exactly, and intermediate values move the zero level set continuously. The
implementation is not a fade, a transparency blend or a mesh morph: the
raymarcher, its inherited-LOD SDF shadow ray, the finite-difference normals and
the depth output all intersect the same transformed signed field.

Mandatory examples were implemented and visually checked:

- sphere -> finite cylinder,
- finite cylinder -> pointed cone,
- sphere -> existing stellated icosahedron,
- sphere -> existing icosahedron (and cube as an additional automated case).

## 1. Existing architecture

The relevant path before this change was:

- `MaterialProperties::displacementPattern` / `BrushEntry::secondarySdfType`
  selected a pattern id.
- `app::BrushMaterialSync::sync()` copied brush fields into the
  material and uploaded the packed `Material` palette.
- `shaders/includes/octree/DisplacementField.glsl` evaluated the scale masks,
  noise fields, five Platonic solids and the shared sphere/cone/cylinder
  primitives in world space.
- The octree raymarch combined the secondary field with the primary octree
  field through `Displace`, `Union`, `Intersection` or `Subtraction`.
- `RmPatternFrame` already supplied a stable cell lattice, orientation axis,
  per-cell spin and bounded variation jitter.
- The CPU already had the exact star geometry:
  `StarPolyhedronDistanceFunction` + `RegularPolyhedronMeshes::icosahedron()`
  (one triangular pyramid per icosahedron face, spike height `0.8`, normalized
  so the furthest apex is on the unit sphere).

The missing pieces were:

- a destination shape id and a blend parameter;
- compatible world-space shape and target dimensions;
- a GPU representation of the existing stellated icosahedron;
- endpoint-exact, conservative field mixing;
- editor, test-scene and headless-test integration.

No per-primitive octree nodes or CPU geometry are created. The packed material
grows from 224 to 256 bytes (two additional `vec4` blocks).

## 2. Blending mathematics

### 2.1 Why linear field interpolation

Two common alternatives were considered:

1. **Smooth minimum / maximum.** `smin(dA, dB, k)` joins surfaces near an
   intersection, but it does not produce a complete morph: the source remains
   present away from the join and the result does not reduce to the destination
   at a finite parameter.
2. **Parameter interpolation.** Interpolating radius/height works for
   same-topology primitives, but sphere -> cylinder and sphere -> star require
   a topology/field change that one parameter set cannot express.

The chosen field blend is:

```
d = mix(dA, dB, t)
```

For conservative secondary fields with Lipschitz constants `LA <= 1`,
`LB <= 1`, the convex combination is also 1-Lipschitz:

```
|d(p) - d(q)| <= (1-t)|dA(p)-dA(q)| + t|dB(p)-dB(q)| <= |p-q|
```

This is the important raymarching property. The blended field is generally not
an exact signed distance, but it is a conservative lower bound for the distance
to the blended zero set, so the existing half-distance CSG step remains safe.
The zero set moves continuously with `t`; it is not a distance-field
crossfade.

The transition curve can be eased:

```
tRaw = clamp(blend + ramp * u, 0, 1)
t = mix(tRaw, smoothstep(0, 1, tRaw), easing)
```

`easing = 0` is linear, `easing = 1` is smoothstep, and intermediate values
interpolate the two curves. The endpoints `0` and `1` remain exact. The shader
uses explicit endpoint branches so it does not evaluate or mix the other
shape's field at `t = 0` or `t = 1`.

### 2.2 Conservative world fields

Each shape is converted to a conservative world-space field with a Lipschitz
constant at most one:

- **Sphere / cone / cylinder:** the exact local SDF is multiplied by the
  repeat. Radius/height are world units and are clamped to the cell.
- **Platonic solid:** the existing local plane field is scaled to a requested
  world-space circumradius. If `f` is the local field, the GPU evaluates
  `f(local / k) * k * repeat`, where `k` is the target circumradius divided by
  the reference circumradius and the repeat. Scaling the coordinate, not only
  the output, keeps the world field 1-Lipschitz and preserves the solid's
  proportions.
- **Stellated icosahedron:** the unit-circumradius star field is evaluated at
  `local / k` and scaled the same way. The target radius is a circumradius.

Reference circumradii for the existing local Platonic fields are:

| Shape | Reference circumradius |
|---|---:|
| Tetrahedron | 0.420000000 |
| Cube | 0.467653718 |
| Octahedron | 0.346410162 |
| Dodecahedron | 0.251681714 |
| Icosahedron | 0.226513543 |
| Stellated icosahedron | 1.000000000 |

This keeps the existing Platonic zero sets at their old cell-relative size for
the source, while a destination radius is a consistent world-space
circumradius. Primitive destinations keep their world radius/height/top-radius
parameters.

### 2.3 Source and destination dimensions

`MaterialProperties` / `BrushEntry` carry:

- source dimensions: the existing `displacementPatternRadius`,
  `displacementPatternHeight`, `displacementPatternTopRadius`;
- destination dimensions: `displacementPatternTargetRadius` /
  `displacementPatternTargetHeight` / `displacementPatternTargetTopRadius`.

For a primitive destination, radius/height/top-radius are world units and the
existing primitive clamps apply. For a Platonic or stellated destination,
radius is the world circumradius; height/top are ignored. Variation and cylinder
cap mode remain source-shape controls; the destination uses the source's frame
variation/caps. The GPU clamps every target to one repeat cell and applies the
same oblique-axis support fit as the existing primitives.

The brush/material UI initializes the target dimensions from the source when a
destination is first selected, so enabling a blend never opens with a
zero-size target.

### 2.4 Stroke ramp

A spatial ramp is evaluated along the selected pattern axis:

```
u = clamp((dot(p, axis) - rampOffset) / rampLength, 0, 1)
tRaw = clamp(blend + ramp * u, 0, 1)
```

`rampLength = 0` uses one repeat cell; values below one repeat are clamped to
one repeat in the shader. The ramp is world-space and continuous across octree
cells. A ray that follows a curved surface still evaluates the same world
position and therefore the same blend value in the camera march and the shadow
march. A spatial blend adds `|dB - dA| * dt/ds` to the field gradient.
`MaterialManager::toGPU()` precomputes the conservative bounds on the CPU
(`1 + 4*repeat*(1.5*ramp/rampLength)` for the secondary field and the
smoothstep/chain bound for the displacement mask) and packs them into the
reserved `Material::patternTargetShapeParams.w` /
`patternOptionsParams.w` slots, decoded as `MaterialPatternNamed::secondaryCsgLip` /
`patternDisplacementLip` and copied into `RmDisplacement` by
`rmDisplacementParams()`. `rmSecondaryStepScale()` remains available as the
legacy helper. The march now uses the same conservative
`RM_STEP_ETA * clearance / max(lip,eps)` rule for every secondary field and
clamps steps to the secondary pattern cell faces (`rmSecondaryCellBoundaryDistance`).

A single ramp blends between two shapes. A longer chain (for example
sphere -> cylinder -> cone) can be authored with separate materials/strokes;
the two-target ramp is the deliberately small, stable primitive-to-primitive
mechanism.

## 3. Stellated icosahedron reuse

The requirement to preserve the existing stellated geometry is met by deriving
the GPU field from the same CPU definition:

- `RegularPolyhedronMeshes::icosahedron()` supplies the 20 triangular faces.
- `StarPolyhedronDistanceFunction` raises one pyramid per face with
  `spikeHeight = 0.8`.
- The star is normalized so the furthest apex is on the unit circumsphere.

The shader contains the resulting 20 base face planes and 60 lateral pyramid
planes, generated from those vertices/faces. Each convex piece is represented
by the maximum of its plane distances. The star is the union (minimum) of the
base icosahedron and the 20 pyramids. Max-plane per piece is a conservative
lower bound, and the union has exactly the same zero set as the exact star.

Two additions make the sharp field suitable for raymarching:

- **Bounding-sphere lower bounds.** Each pyramid is contained in a bounding
  sphere; the base is contained in its circumsphere. `max(planeField,
  sphereLowerBound)` preserves the zero set (the sphere touches the piece at
  its vertices) while raising the field magnitude near edges/vertices. This
  avoids tiny steps and near-zero shells around the spikes.
- **A sharp-shape hit tolerance cap and far-field early-out.** The star is
  inside the unit circumsphere. Samples outside a 1.10 shell return the
  conservative lower bound `r - 1`; the thin 1.0..1.10 shell is still evaluated.
  For a CSG field that includes the star, the march's screen-space hit epsilon
  is capped to a sub-cell value so the near-zero circumsphere between spikes is
  not mistaken for a surface. The real spike surface is still resolved by the
  bracket refinement.

The star keeps its original sharp points; no regular icosahedron or generic
star approximation is substituted.

## 4. GPU implementation

`shaders/includes/octree/DisplacementField.glsl` now has:

- `RmShape` plus `rmSourceShape`, `rmTargetShape`, `rmBlendActive`;
- `rmShapeLocalSdf` / `rmShapeWorldSdf` for primitive and Platonic/star
  shapes;
- `rmBlendAmount` for easing and the spatial ramp;
- `rmBlendPatternShape` and `rmBlendPatternDisplacement` for the Displace path;
- a blend branch in `rmSecondarySdf` for Union/Intersection/Subtraction;
- `rmShapeWavelength`, `rmSecondaryStepScale`, `rmSecondaryCellBoundaryDistance` and the CPU-precomputed `MaterialPatternNamed::secondaryCsgLip` / `patternDisplacementLip` bounds (through `RmDisplacement`) for conservative bounds;
- the star constants and `rmStarIcosahedronSdf`.

`shaders/types/MaterialPatternNamed.glsl` (with the other split `Material*Named` views), `shaders/ssbo/Material.glsl`,
`src/render/gpu/ssbo/Material.hpp`, `src/render/gpu/resources/MaterialManager.cpp` and
`shaders/includes/SceneBindings.glsl` carry the new fields. The destination id
is `0` when blending is disabled.

The camera march, shadow march, normals, AO probes and depth all use the same
`rmFieldEx` / `rmSecondarySdf` expression. No extra octree nodes, draw calls,
descriptor updates or CPU-side geometry are created.

### 4.1 Cross-node CSG front crossings

A flat destination face can coincide with an octree cell boundary. The previous
sample can be outside in one cell and the first sample in the next cell can be
inside; the within-cell `d > 0 -> dNext <= 0` test never sees that pair, so the
front face can be skipped and the back face rendered. The march now detects a
same-material CSG crossing across a node change (`prevD > 0`, current `d <= 0`)
and accepts the node-entry sample as a front crossing. This is safe because the
secondary field is world-global and the primary trilinear field is continuous
across the shared cell face. It removed the missing cube faces and hollow
cylinder caps in the validation scenes. The same entry-face acceptance is
applied to the base field across node/LOD changes and after skipping an
all-outside child (without the CSG same-material gate), preventing steep
heightfield surfaces from tunnelling through coarse trilinear mismatches.

## 5. UI and configuration

The existing editor block was extended rather than duplicated:

- `src/ui/widgets/components/SecondarySdfControls.hpp` has `drawBlendControls(...)`.
- The brush (`Brush3dWidget`) and material (`TextureViewerWidget`) panels both
  use it, so ranges/tooltips/defaults stay identical.
- Controls: blend target, blend amount `0..1`, transition easing, stroke ramp,
  ramp offset/length, and destination radius/height/top-radius. Target geometry
  controls switch with the destination type.
- The source pattern combo now includes the stellated icosahedron.
- The brush supports fixed, stroke-velocity and Aim-surface-normal axes; the
  surface-normal mode is still resolved on the CPU before upload.
- `app::BrushMaterialSync::sync` copies the blend fields with the
  existing brush-to-material synchronization.

The material palette is uploaded through `MaterialManager`; settings are
available to the GPU immediately. Brush/material fields are not serialized by
the existing scene format (the same pre-existing limitation as the other
secondary-SDF fields).

## 6. Test scenes and headless controls

### Blend test scene

`src/world/scenes/SceneDocumentScene.hpp` registers the `blend-test` scene. It stamps five
primary spheres at five adjacent pattern cell centres and paints them with
pattern material slots 8..12 (five of the fourteen reserved pattern materials). `app::SceneMaterialOverrides::applyBlendTest()` then
sets:

- blend `0.00`, `0.25`, `0.50`, `0.75`, `1.00`;
- source/target shape (default sphere -> cylinder);
- destination dimensions;
- `Intersection` against a primary envelope sphere, so the pure source/target
  shape is displayed without the periodic union field filling the view.

Headless overrides (applied after the catalogue defaults):

- `VULKAN_BLEND_TEST=1`
- `VULKAN_BLEND_TEST_SOURCE=5..12` (default sphere)
- `VULKAN_BLEND_TEST_TARGET=0..13` (0 disables; default cylinder)
- `VULKAN_BLEND_TEST_BLEND=0..1` (forces all five objects to one value)
- `VULKAN_BLEND_TEST_OP=0..3`
- `VULKAN_BLEND_TEST_REPEAT`, `..._SOURCE_RADIUS`, `..._SOURCE_HEIGHT`,
  `..._TARGET_RADIUS`, `..._TARGET_HEIGHT`, `..._SOLID_RADIUS`
- `VULKAN_BLEND_TEST_AXIS=x,y,z`, `VULKAN_BLEND_TEST_RAMP`,
  `..._RAMP_LENGTH`

The normal `VULKAN_CAMERA`, `VULKAN_HIDE_UI`, `VULKAN_DEBUG_MODE`,
`VULKAN_SHADOW_SOFTNESS` and `VULKAN_BENCH_EXIT_AFTER` controls apply.

The pattern test scene (`VULKAN_PATTERN_TEST=1`) now stamps 14 swept spheres,
including the stellated icosahedron and ridged noise. `VULKAN_PATTERN_DISABLE_STAR=1`
is an A/B switch for performance and regression checks.

## 7. Validation

Commands:

```
make shaders
make -j8 debug
VULKAN_TEST_FRAMES=4 ./scripts/test_raymarch_displacement.sh
```

The extended script covers:

- all existing displacement cases and the 14 pattern objects;
- primitive A/B, fixed axis, zero displacement amplitude;
- Union / Intersection / Subtraction;
- the five blend values for sphere -> cylinder;
- cylinder -> cone;
- sphere -> stellated icosahedron;
- sphere -> icosahedron and sphere -> cube;
- fixed-axis blending;
- a spatial ramp with all five objects starting as the source;
- Subtraction blending;
- hard-shadow and displaced-normal debug passes;
- a far-camera LOD pass;
- a directional swept-capsule pattern pass with a blended destination;
- debug view 52 and the inflated pattern count.

The full sweep passed with no `Validation Error`, `VUID-`, `ERROR:` or device
loss in `logs/run-displacement-*.log`. Visual exit screenshots confirmed:

- sphere -> cylinder: sphere, early elongation, rounded intermediate cylinder,
  capped cylinder;
- cylinder -> cone: constant-radius cylinder, narrowing upper portion, tapered
  intermediate, pointed cone;
- sphere -> star: smooth sphere, emerging facets, visible triangular faces,
  pronounced spikes, complete sharp stellated icosahedron;
- sphere -> icosahedron: smooth rounded transition to a full icosahedron;
- fixed-axis: shapes rotate onto the selected world axis;
- ramp: a single material field progresses from sphere to star along the axis;
- Subtraction: the blended shape carves the primary envelope;
- debug view 54: finite-difference normals are continuous across the blends.

The CSG cross-node fix was validated by the cube and capped-cylinder cases,
which previously showed missing front faces / hollow caps.

## 8. Performance

Measured on the reference integrated AMD Radeon 680M, 1280x720, debug build,
deterministic camera, 12 exit frames (medians after startup):

| Scene / configuration | Median frame |
|---|---:|
| Blend scene, 5 spheres, target disabled | ~271 ms |
| Blend scene, sphere -> cylinder | ~294 ms |
| Blend scene, sphere -> star | ~354 ms |
| Pattern test from the blend extension, 13 objects, star disabled | ~333 ms |
| Pattern test from the blend extension, 13 objects, star enabled | ~525 ms |

The blend scene's baseline already includes the full-screen raymarch and the
slab; the cylinder blend adds roughly 8%, the star blend roughly 31%. In the
13-object pattern test from the blend extension, one star object adds roughly
190 ms because the star
field evaluates 80 planes plus 20 sphere bounds and is visible over a large
screen area. The star is still GPU-only and adds no octree nodes; future
optimization could replace the plane loop with a symmetry-reduced or
precomputed triangle/edge representation.

The existing full-pattern Union case uses a 96-unit repeat in the automated
sweep. Union of the full periodic field at the default 48-unit repeat fills the
view and can cross the integrated GPU watchdog; this is a scene-configuration
cost, not a validation failure. The blend test scene uses Intersection against a
primary envelope and does not exhibit that fill.

## 9. Known limitations

- The blended field is not an exact signed distance. Linear mixing preserves a
  conservative 1-Lipschitz bound and the half-distance step; detail below the
  declared feature wavelength is still filtered by the march.
- A spatial ramp adds a gradient. The step is conservatively reduced, and the
  ramp length is clamped to at least one repeat, but extremely short ramps are
  intentionally treated as filtered detail.
- The stellated field is a conservative max-plane/union representation with
  bounding-sphere lower bounds. It is heavier than a 20-plane Platonic field.
  The star tips remain sharp; a CSG field containing the star uses a smaller hit
  tolerance to avoid its near-zero circumsphere.
- Platonic and stellated destinations use radius as a world circumradius;
  primitive destinations use radius/height/top-radius. The UI labels this
  explicitly.
- Variation and cap mode are source-shape controls; the destination uses the
  same frame variation/cap setting.
- The source Platonic/star size remains the existing cell-relative size; only
  the destination radius is a free world size. A future extension could expose a
  source radius too.
- CSG surfaces hidden inside a much larger, coarse primary solid depend on the
  octree traversal reaching them. The cross-node fix handles shared cell faces,
  but a target surface far inside a low-LOD solid can still be under-sampled.
  The test scene places the primary at the blended envelope for this reason.
- The stroke ramp blends two shapes along an axis. A three-stage chain
  (sphere -> cylinder -> cone) is not a single two-target control; use
  additional materials/strokes or future multi-target support.
- Brush/material parameters are not serialized by the existing scene format.
- The automated sweep is validation/log based; the screenshots are inspected
  manually and are not image-regression tests.

## 10. Files

| File | Role |
|---|---|
| `src/core/types/SecondarySdfPattern.hpp` | pattern ids, names and blend target list |
| `src/core/types/MaterialProperties.hpp`, `src/geometry/sdf/brush/BrushEntry.hpp` | authoring fields |
| `src/render/gpu/ssbo/Material.hpp`, `shaders/ssbo/Material.glsl` | packed material, now 320 bytes (the later video bump/carving blocks are appended) |
| `src/render/gpu/resources/MaterialManager.cpp` | CPU -> GPU packing |
| `shaders/types/MaterialPatternNamed.glsl`, `shaders/includes/SceneBindings.glsl` | named material views (patterns/bounds) |
| `shaders/includes/octree/DisplacementField.glsl` | shape fields, blend math, star SDF, bounds |
| `shaders/includes/octree/RaymarchPrelude.glsl` + per-operation `RaymarchField/RootSchedule/Refine/HitAccept/Primary/Shadow/...` headers | camera/shadow/secondary marches, field evaluation and cross-node hit operations |
| `shaders/includes/octree/RaymarchShadeBody.glsl` | hit shading |
| `src/ui/widgets/components/SecondarySdfControls.hpp` | shared blend editor |
| `src/ui/widgets/Brush3dWidget.cpp`, `src/ui/widgets/textures/MaterialsTab.cpp` | editor integration |
| `src/app/MyApp.cpp` | brush sync, bounds, blend-test overrides |
| `src/app/scenes/SceneMaterialController.cpp`, `src/geometry/materials/SceneMaterialTable.cpp` | catalogue pattern materials |
| `src/world/scenes/SceneDocumentScene.hpp` | 14-object pattern test scene |
| `src/world/scenes/SceneDocumentScene.hpp`, `src/app/scenes/SceneTypeRegistry.cpp` | five-value blend-test scene |
| `scripts/test_raymarch_displacement.sh` | headless acceptance sweep |
