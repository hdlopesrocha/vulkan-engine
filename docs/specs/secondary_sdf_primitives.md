# Secondary SDF geometric primitives

## Summary

The secondary SDF pattern system previously supported two scale masks
(triangles, hexagons), two noise fields (Perlin, Voronoi) and the five Platonic
solids. This change adds **sphere**, **cone** and **cylinder** primitives to
the same GPU-only secondary field. They share one cell lattice, one orientation
frame, one variation mechanism and one CSG path with the existing solids. A
later extension adds the existing **stellated icosahedron**, smooth
solid-to-solid blending (`docs/specs/secondary_sdf_blending.md`) and the
**ridged-noise** mask (pattern id 14).

The primary octree SDF is unchanged. The new shapes are never stored in the
octree and do not add per-primitive nodes: the raymarcher evaluates them from
material parameters every time it samples the displaced field.

## What was already there

The existing architecture was:

- `MaterialProperties::displacementPattern` selected a pattern id.
- `BrushEntry` carried the authoring values and `MyApp` copied them into the
  material on brush apply.
- `Material` (C++ and GLSL) packed the pattern id, displacement scale, repeat,
  segment time/velocity/intensity and operation into a 176-byte std430 block.
- `shaders/includes/octree/DisplacementField.glsl` evaluated the pattern for
  both the camera march and the inherited-LOD shadow ray.
- CSG operations were already defined as `min` (union), `max` (intersection)
  and `max(base, -secondary)` (subtraction).
- The Platonic solids used a velocity-oriented local cell frame and a
  local-cell signed field scaled by the user-facing displacement scale.

The limitations were:

- No generic shape parameters (radius, height, truncation, caps).
- No fixed or surface-aligned orientation; the Platonic frame followed the
  drag velocity only.
- Pattern ids were clamped to `0..9`.
- Platonic CSG distance scaling was tied to the displacement scale rather than
  a world-space primitive size.
- Each solid shape would have needed its own duplicated frame/evaluation code.

## Design

### Shared frame

Every solid pattern now builds the same `RmPatternFrame`:

- Pattern axis: stroke velocity by default, or a fixed world axis. The CPU
  resolves the "surface normal" brush mode from the Aim raycast and uploads it
  as a fixed axis.
- Stable orthonormal basis around the axis.
- World-space cell lattice:
  `q = p / repeat + velocity * age * (0.25 + 0.75 * intensity) / repeat`.
- Local cell coordinates in `[-0.5, 0.5]^3`.
- A stable per-cell spin phase around the axis (kept for Platonic variation;
  it has no visible effect on rotationally symmetric primitives).
- Optional per-cell variation jitter for primitives. The jitter is limited by
  the remaining cell margin so the solid never leaves its cell.

The Platonic path was refactored onto this frame without changing its
expressions, so existing tetrahedron/cube/octahedron/dodecahedron/icosahedron
behavior is preserved.

### Sphere

In local cell units:

```glsl
sd = length(local) - radius
```

The radius is converted from world units by dividing by the repeat. The GPU
clamps it to `0.49 * repeat` so the sphere fits inside one cell. The sphere is
rotationally symmetric; direction affects the lattice advection and the cell
frame, not the sphere's own orientation.

### Cone and cylinder

A cone and a capped cylinder are both finite frusta. The profile is evaluated
in the `(radial, y)` meridional plane:

- bottom radius `r0` at `y = -h/2`
- top radius `r1` at `y = +h/2` (`r1 = 0` is a pointed cone)
- cylinder: `r0 = r1 = radius`
- inside test: `-h/2 <= y <= h/2` and `radial <= mix(r0, r1, t)`

The distance is the minimum distance to the lateral segment and the cap
segments; the sign comes from the inside test. For a solid of revolution the
nearest surface point lies in the same meridional plane, so this gives the
correct signed distance for the frustum. The implementation is:

```glsl
float rmSdFrustumLocal(vec3 p, float r0, float r1, float h);
```

- Pointed cone: `r1 = 0`, no top cap.
- Truncated cone: `0 < r1 < r0`, top cap included.
- Cylinder: `r0 = r1`, both caps included.
- The cylinder's open-ended Displace variant uses the lateral-wall distance
  only. CSG always uses the closed solid because an open boundary has no
  well-defined signed interior.

The top radius is clamped to the base radius. Radius is clamped to
`0.49 * repeat`, height to `0.98 * repeat`. For an oblique axis the world-space
support of the rotated cylinder can exceed the axis-aligned cell, so the GPU
also applies a uniform orientation-aware fit (`0.49 / max_i support_i`) to
radius, height and top radius. This keeps the solid inside one cell without a
neighbour search; the requested size is therefore an upper bound for strongly
tilted axes.

### Variation

`variation` does two things per cell:

- shrinks the primitive by up to 35%;
- jitters its position inside the cell.

Both are hashed from the cell index. The jitter is bounded by
`0.5 - max(radius, height/2)` in local units, so it cannot push the solid into
a neighbouring cell. This keeps the single-cell CSG evaluation valid.

### CSG distance

For primitives, `rmSecondarySdf` returns the **world-space** distance:

```glsl
rmPrimitiveLocalSdf(...) * repeat
```

The radius and height already define the world size, so the displacement scale
is not used to resize the CSG solid. This makes union/intersection/subtraction
dimensionally consistent and gives the conservative march a real distance
field. The existing mask and Platonic paths keep their historical scaling.

### Conservative bounds

- `maxAbs` for primitive CSG includes `radius`, `height/2` and the repeat
  margin.
- The feature wavelength is the smaller of the primitive's radius, half its
  height and `0.1 * repeat`, reduced by the maximum variation shrink.
- The open-cylinder Displace mask is bounded by the same cell extent.

The camera march and the shadow march still evaluate the same combined field,
so silhouettes, depth, normals, AO and shadows agree.

## Parameters

| Parameter | Where | Meaning |
|---|---|---|
| `displacementPattern` | material | 10 = sphere, 11 = cone, 12 = cylinder |
| `displacementPatternRadius` | material / brush | Sphere radius or cone/cylinder base radius (world units) |
| `displacementPatternHeight` | material / brush | Cone/cylinder height along the axis |
| `displacementPatternTopRadius` | material / brush | 0 = pointed cone; positive = truncated cone; ignored by cylinder/sphere |
| `displacementPatternVariation` | material / brush | Per-cell position jitter and size variation `[0..1]` |
| `displacementPatternAxis` | material / brush | Fixed world axis |
| `displacementPatternAxisMode` | material / brush | 0 = stroke velocity, 1 = fixed axis; the brush also offers 2 = Aim surface normal (resolved to fixed before upload) |
| `displacementPatternCaps` | material / brush | Open lateral wall for the cylinder Displace mask; CSG remains closed |
| `displacementPatternRepeat` | material / brush | Cell size / spacing (existing) |
| `displacementPatternDisplacement` | material / brush | Displacement amplitude for Displace mode (existing) |
| `displacementSegmentVelocity/Intensity/Time` | material / brush | Advection direction/speed and animation intensity (existing) |
| `displacementPatternOperation` | material / brush | Displace / Union / Intersection / Subtraction (existing) |

The brush editor and the material editor use one shared control block
(`src/ui/widgets/components/SecondarySdfControls.hpp`), so the ranges, tooltips and
initial values stay identical. The brush supports the surface-normal mode; the
material panel shows the resolved fixed axis.

## Implementation files

- `src/core/types/SecondarySdfPattern.hpp` — pattern ids, names and category helpers.
- `src/core/types/MaterialProperties.hpp`, `src/geometry/sdf/brush/BrushEntry.hpp` — authoring fields.
- `src/render/gpu/ssbo/Material.hpp`, `shaders/ssbo/Material.glsl` — packed material
  layout, now 320 bytes (three primitive `vec4` blocks, two blend blocks and
  the later video bump/carving blocks).
- `shaders/types/MaterialPatternNamed.glsl` (plus the split `MaterialMappingNamed`/`MaterialSurfaceNamed`/`MaterialDisplacementNamed`/`MaterialVideoBumpNamed` views),
  `shaders/includes/SceneBindings.glsl` — named material views (CPU-precomputed bounds decode in `MaterialPatternNamed`).
- `src/render/gpu/resources/MaterialManager.cpp` — CPU-to-GPU packing.
- `shaders/includes/octree/DisplacementField.glsl` — shared frame, primitive
  SDFs, CSG and conservative bounds.
- `src/ui/widgets/components/SecondarySdfControls.hpp` — shared editor block.
- `src/ui/widgets/Brush3dWidget.cpp`, `src/ui/widgets/textures/MaterialsTab.cpp` — UI.
- `src/app/MyApp.cpp` — brush/material sync, pattern count, headless overrides.
- `src/app/scenes/SceneMaterialController.cpp`, `src/geometry/materials/SceneMaterialTable.cpp` — the
  pattern materials for the catalogue/test scenes (including the stellated
  icosahedron and ridged noise).
- `src/world/scenes/SceneDocumentScene.hpp` — 3x5 test grid with sphere/cone/cylinder,
  the stellated icosahedron and ridged noise.
- `src/world/scenes/SceneDocumentScene.hpp` — five-value smooth-blend scene.
- `src/ui/input/NunchukPublisher.cpp`, `space/Octree.*` — Aim surface-normal capture
  for surface-aligned orientation.

## Test scene and headless controls

`VULKAN_PATTERN_TEST=1` now stamps fourteen swept directional spheres over the
slab: the original nine patterns plus sphere, cone, cylinder, the stellated
icosahedron and ridged noise. The pattern
materials are configured at the runtime pattern base, so the test scene follows
texture-load changes instead of relying on hard-coded indices.

Additional headless overrides (applied after scene defaults so they are not
overwritten):

- `VULKAN_PATTERN_RADIUS`, `VULKAN_PATTERN_HEIGHT`,
  `VULKAN_PATTERN_TOP_RADIUS`, `VULKAN_PATTERN_VARIATION`
- `VULKAN_PATTERN_AXIS=x,y,z` (fixed orientation)
- `VULKAN_SECONDARY_SDF_OP=0..3` (Displace/Union/Intersection/Subtraction)
- `VULKAN_PATTERN_DISABLE_NEW=1` (A/B baseline)
- existing `VULKAN_PATTERN_SCALE`, `VULKAN_PATTERN_REPEAT`,
  `VULKAN_PATTERN_INTENSITY`

`scripts/test_raymarch_displacement.sh` was extended with primitive parameter,
fixed-axis and pattern-object checks.

## Validation performed

- `make shaders` — all shaders compile, including the raymarch fragment.
- `make -j8 debug` — debug build succeeds.
- Headless pattern scene runs with no validation errors:
  - default intersection,
  - union,
  - subtraction,
  - fixed axis `1,0,0`,
  - larger/truncated/varied primitives,
  - zero displacement amplitude (primitive CSG still active),
  - debug view 52.
- `logs/run.log` checked for `Validation Error`, `VUID-`, `ERROR:` and device
  loss after each run; none.
- Visual inspection of the exit screenshots:
  - full spheres/cones/cylinders are recognizable in union mode;
  - cones and cylinders rotate to the selected fixed axis;
  - subtraction produces spherical/conical/cylindrical cutouts in the primary
    capsules;
  - radius/height/top-radius/variation changes visibly alter the shapes.
- Existing nine patterns still render; the shared frame refactor preserves the
  Platonic expressions.
- A standalone numerical check of the same frustum expression compared the
  analytic field with a densely sampled surface and confirmed the signed field
  does not exceed the sampled distance.

## Performance

The pattern test scene is dominated by the full-screen raymarch and by the
number/complexity of the patterned objects, so a clean shader-only A/B is not
possible without changing the scene. Using the same camera and 20 exit frames:

| Scene | Median frame |
|---|---|
| 12-object A/B from the primitive extension (new primitives enabled) | ~637 ms |
| same A/B, new primitive objects disabled | ~309 ms |

This difference is mostly scene complexity: disabling the three foreground
objects removes their patterned silhouettes and the extra raymarch work. It is
not a measurement of the primitive SDF alone. The per-sample primitive path
adds the shared frame (a few hashes/trig operations) plus one sphere or frustum
distance; it adds no octree nodes, no draw calls, no descriptor updates and no
per-frame CPU allocations. The material block grew from 176 to 224 bytes for
the primitives and is now 320 bytes with the blend and video bump vectors; the
star/blend performance is covered in `docs/specs/secondary_sdf_blending.md`.

## Remaining limitations

- Radius/height are clamped to one repeat cell. Oblique axes additionally
  shrink the solid so its rotated support fits the axis-aligned cell; larger
  shapes require a larger repeat. There is no 3x3x3 neighbour-cell search.
- Open-ended cylinders are a Displace-only lateral-wall mask. CSG uses a
  closed solid to keep a well-defined signed field.
- Cones are upright frusta along the selected axis; inverted or oblique
  per-cell tilts are not exposed.
- Sphere direction affects lattice advection/distribution, not an anisotropic
  sphere spacing (spheres are rotationally symmetric).
- Surface-normal orientation depends on the Aim raycast; outside Aim the last
  captured normal is used.
- Brush/material settings are not serialized by the existing scene format;
  this is a pre-existing limitation shared with the other secondary-SDF fields.
- The automated test is a validation/log/screenshot sweep, not an image
  regression comparison.
