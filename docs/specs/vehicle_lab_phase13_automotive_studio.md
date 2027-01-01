# Vehicle Lab Phase 13 — Automotive Studio Implementation Specification

Status: 13A specification (companion to `docs/vehicle_lab_phase13_audit.tex`).
Scope: Vehicle Lab Phase 13 (stages 13B–13H); additive to Phases 1–12.

## 1. Goals and non-goals

Turn the procedural vehicle prototype into a convincing automotive design and
engineering studio with:

1. A real automotive PBR data path from `.vkvehicle`/`.vkpart` materials to the
   live Maximum SDF shading path: base albedo/metallic/roughness, separate
   dielectric clearcoat lobe, IOR/Fresnel, emissive lamps, and genuinely
   transmissive tinted glazing through the existing transparent SDF
   continuation path.
2. A neutral cyclorama showroom with studio key/fill/rim/softbox lights,
   bounds-aware camera framing and a component preview that rests above the
   floor.
3. Mechanically coherent SDF components (wheels/tyres/brakes, suspension,
   steering, body panels/lamps/mirrors/trim, engine bay, interior context) and
   reconciled reusable `.vkpart` definitions.
4. A deterministic parametric Creator: scoped dimensions regenerate actual
   component geometry/placements and sockets on a background worker with stale
   result rejection, undo/redo, reset, and versioned save/load round-trip.
5. Responsive, non-congested nine-section ImGui UI with clear status,
   compatibility explanations, confirmations and headless capture controls.
6. Measured performance work: bounded compiled-SDF cache, material-only edits
   that skip restamping, dependency-zone geometry transforms, debounced/stale-
   safe asynchronous regeneration, adaptive tile detail with hysteresis, and
   deterministic close-up preservation.

Non-goals: meshes/Marching Cubes/precomputed geometry; rasterised substitute
renderer; full CAD/FEA; arbitrary door-count/drivetrain synthesis; refractive
Snell bending or thickness absorption in glass; changing non-vehicle materials,
terrain, water or vegetation.

## 2. Material data flow (13B)

```
.vkvehicle/.vkpart JSON
  VehicleMaterial (albedo, metallic, roughness, clearcoat,
                   clearcoatRoughness, ior, transmission, thickness,
                   microVariation, emission/emissionIntensity; legacy
                   base/hsv/procedural retained for round-trip)
    -> VehicleDocument / VehiclePartDefinition codecs (strict finite/range checks)
    -> VehicleAssembly mutable instance (setPaintColor/Pbr/Appearance,
       HSV edits derive linear albedo)
    -> MyApp::uploadVehicleLabMaterials() assigns deterministic slots
       kVehicleMaterialBase(292) + per-instance material index (<=256 slots)
       and writes MaterialProperties.automotive into the shared Material SSBO
    -> VehicleOctreeStamper writes only the compact material slot index
       (plain int brush, HSV identity) per octree node
    -> Material SSBO (set 0 binding 5, unchanged 320-byte record): active
       automotive entries reuse the videoBumpParams0..3 vec4 blocks (video
       bump is never enabled on those slots) as albedo+metallic, roughness/
       clearcoat/clearcoatRoughness/F0, transmission/opacity/thickness/
       microVariation and emission/intensity
    -> shaders/types/AutomotiveMaterialNamed.glsl decodes slots
       [287..547]; MaterialMixSample::evaluateCornerMix early-outs to
       CornerMix automotive channels; SolidSurface + AutomotiveBrdf.glsl
       evaluate base/clearcoat/glass shading.
```

Studio blocker slots 287..291 carry smooth studio materials configured in
`sceneMaterialProperties` (floor, cyclorama wall/cove, satin pad, trim slots)
with zero texture sampling; scene objects select them through `materialSlot`.
Non-automotive materials keep the exact legacy path (zeroed `automotive`,
`active=false`). Old `.vkvehicle`/`.vkpart` files lacking the new optional
fields load with safe neutral defaults; missing `albedo` derives from `hsv`.
Generated built-in assets author explicit linear albedo/PBR fields and no
longer rely on procedural base 19 (Sci-fi Armour) for paint.

### 2.1 BRDF model

Energy-conscious base lobe: Cook–Torrance microfacet with GGX normal
distribution, height-correlated Smith visibility and Schlick Fresnel:
`f0 = mix(vec3(F0_dielectric), albedo, metallic)`, `F0_dielectric =
((ior-1)/(ior+1))^2` clamped to `[0, 0.16]`, diffuse `albedo*(1-metallic)/π`.
Clearcoat is a second dielectric GGX lobe (F0 = 0.04) with
`clearcoatWeight` and `clearcoatRoughness`; its view-angle Fresnel reflection
attenuates the base diffuse/specular (`base *= 1 - weight * FccView`) before the
coat specular is added, preventing unattenuated double highlights. Roughness
is clamped to `[0.02, 1.0]`, micro metallic variation fades with the pixel
footprint to avoid aliasing at the active SDF tile. The engine's legacy
radiance convention is preserved by the explicit π conversion documented in
`AutomotiveBrdf.glsl`. Emissive lamps use `emission * emissionIntensity`.

### 2.2 Glazing

Glass rolls/sets `transmission` (0..1), tint `albedo`, IOR/Fresnel,
`roughness` and authored `thickness` (metadata for model consistency). The
material slot's layer opacity is `clamp(1 - 0.78*transmission, 0.08, 1)`.
The existing layered solid SDF shading path (`rmShadeLayeredSolid`) continues
through hits whose alpha < 1 (up to 16 layers), so a tinted windshield/side
window layer composites in front of the real cabin geometry behind it; there is
no opaque dark-gloss paint substitute. Shadows remain intentionally opaque
shadow-caster geometry; no screen-space refraction or absorption-by-thickness
is claimed. Water-only/other scene materials are untouched.

### 2.3 Validation

Codec tests cover old files, round-trip, defaults, finite/range rejection,
clearcoat/glass fields; stamping tests verify slot-indexed materials and
material-only hash changes; shader compile + layout static assertions pin the
320-byte Material record and the conditional videoBump packing; the flat
Vehicle compact shading module (OCTREE_AUTOMOTIVE_PBR) and standard flat,
procedural and compressed modules compile; Maximum captures compare clearcoat
on/off, paint colour, glass vs opaque cabin visibility and non-vehicle scenes.

## 3. Showroom requirements (13C)

- `assets/scenes/vehicle-lab.vkscene` generated by
  `scripts/generate_vehicle_lab.py`: smooth neutral satin floor and pad (slot 289), rounded
  cyclorama wall/cove (slot 288), flush satin display pad (slot 289), side
  walls, no procedural checker/atlas floor.
- Four soft studio lights (key shadow-casting, fill, rim, top softbox) plus
  neutral sky initial environment; paint clearcoat/chrome/glass/dark trim
  readable from all hero views.
- Camera presets derive from live vehicle bounds (not hard-coded dimensions);
  component preview bounds sit above y=0 with 2 cm clearance and beside the
  active vehicle.
- Deterministic scene document with no unrelated props.

## 4. Parametric model (13E)

Versioned `configuration.parametric` recipe (version 1):
`wheelbase, frontOverhang, rearOverhang, width, height, frontTrack, rearTrack,
groundClearance, wheelRadius, tireWidth`; derived `length = wheelbase +
frontOverhang + rearOverhang`, axles `zFront = length/2 - frontOverhang`,
`zRear = -length/2 + rearOverhang`. Validation ranges are exposed by
`VehicleLabController::creatorParameterSpecs()` (units metres) with
cross-constraints: track+tyre width vs body width, wheel radius vs height,
clearance < wheel radius, positive axle separation.

`VehicleParametricGenerator::regenerate(template, recipe, out)` is
deterministic and dependency-driven, never a uniform whole-car scale:
- Piecewise longitudinal `z` map pinned at rear bumper, both axles and front
  bumper; lateral map uses body width for body/interior/engine/chassis and
  front/rear track ratios for wheels/brakes/suspension/steering; vertical
  piecewise map pinned at ground, clearance, wheel centre, beltline and roof.
- Wheel assemblies (corner groups, tyre/rim/hub/brake) move to the new axle
  and track and scale axially with tyre width and radially with wheel radius
  via exact `Transform` scale wrappers around locally centred geometry.
- Every non-wheel geometry recipe is wrapped as `T(newCenter) * S(local
  slopes) * T(-oldCenter)` inside the component, keeping primitives/CSG
  exact; component world placement and local transforms preserve hierarchy;
  anchors/pivots and configuration sockets recomputed.
- Bounds tighten to a door-open-safe root cube; materials preserved.
- Installed parts are captured before rebuild; compatible parts are
  reinstantiated at the new sockets through `VehiclePartDefinition`; parts
  that no longer satisfy constraints are preserved in place and listed in
  `activeIncompatibilities` with explicit reasons (never silently deleted).

Controller: regeneration runs on a single background worker (`std::async`),
with monotonically increasing request tokens. New edits while a rebuild is in
flight coalesce to the latest desired recipe; completed stale results are
discarded and counted; the result is validated and published atomically on the
main thread in `VehicleLabController::update()`/`pollCreatorJob()`. Undo/redo
(stacks of recipes, max 16) and reset-to-template are asynchronous too.
Built-ins stay immutable; `beginCustomization` clones a user document whose
saved `.vkvehicle` stores both the recipe and regenerated geometry, and reload
regenerates the equivalent assembly from the built-in template + recipe.

## 5. UI/UX (13F)

Preserve the nine non-tabbed sections (combo selector). Responsive window size
constraints 330..470 x 340..760 with vertical scrolling section body, wrapped
labels, adaptive same-line pairs, no clipped actions at 1280x720/narrow.
Component Library binds search/category/compatible-only state in the
controller, shows count/status/variants/sockets/installed parts/compatibility
explanations, preview frames automatically above the floor, user/built-in
badges, confirmation modals for vehicle/part deletion. Creator shows parameter
sliders with units/min/max/tooltips, derived dimensions, Reset/Undo/Redo,
Pending/Rebuilding/Ready/Error state and stale-discard count, compatibility
warnings, dirty/unsaved and built-in/user status. Headless scenario controls:
`creatorparam=key:value;params=...`, `creatorreset`, `undo`, `redo`,
`paintpbr=r,m,c,cr`, `paintcolor=r,g,b`, `adaptivedistance=m`,
`partsearch=`, `partcategory=`, `partcompatible=0|1`, `partselect=`,
`saveuser`, `saveas=name`, `deleteuser=id`.

## 6. Performance (13G)

Measured before/after with identical scene/camera/device/commands:
1. Compiled component SDF cache (`VehicleStampCache`, immutable shared fields
   keyed by geometry content hash + bias, bounded 256 entries / 32 MiB LRU,
   observable stats, non-owning matrix wrapper per stamp).
2. Material-only edits skip octree stamping and raymarch table rebuild
   entirely (geometry hash unchanged; shared material slots updated live).
3. `VehicleGeometry` hard unions use `MultiUnionDistanceFunction` BVH when the
   union is a single flat operand set, reducing per-sample distance work.
4. Tight door-safe vehicle root bounds reduce octree depth.
5. Adaptive tile detail (`VehicleAdaptiveDetail`): continuous camera-distance
   scaling for low-visibility interior/engine/steering fine components (no
   silhouette/wheel/exterior deterioration), bounded tracking (2048 ids) and
   per-restamp slew hysteresis; headless `adaptivedistance` override for
   near/far comparison.
6. Background parametric regeneration with stale discard/coalescing.

No global quality downgrade: Maximum shadows/reflections/GI/transmission/
clearcoat remain enabled; benchmark reports p50/p95 per workload, peak/steady
RSS and cache bytes.

## 7. Acceptance gates

- 13B: codec/default/range tests; shader compile; Material layout static
  asserts; Maximum captures paint/clearcoat/glass/cabin/metal/rubber/lamps;
  non-vehicle regression.
- 13C: 3 body styles Maximum studio captures, no checker/mottling/clipping;
  preview above floor.
- 13D: geometry refinements, part reconciliation, CPU bounds/socket tests,
  close-up captures.
- 13E: deterministic tests defaults/min/max/invalid, dependent motion,
  collision/clearance, part compatibility retention, save/load round-trip,
  two same-pose parametric captures.
- 13F: UI state captures (creator ready, library filter/compatibility,
  preview) and responsive layout at 1280x720/narrow.
- 13G: before/after p50/p95, ≥30% median edit workload improvement or exact
  blocker, bounded memory, near/far adaptive capture, no validation errors.
- 13H: `scripts/test_vehicle_lab.sh` all checks, `make -j8 debug` zero task
  warnings, shader target, `make docs`, Maximum capture gallery + SHA-256,
  validation scan, completion report PDF, Phase 1–12 reports immutable.
