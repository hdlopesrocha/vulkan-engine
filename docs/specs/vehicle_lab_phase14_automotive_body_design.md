# Vehicle Lab Phase 14 — Automotive Body Design Reconstruction Specification

Status: implementation specification (companion to
`docs/reports/vehicle_lab_phase14_automotive_body_design_reconstruction.tex`).
Baseline: master `d92a097f` (Phase 13 final).

## 1. Objective

Replace the Phase 13 box-dominated body generator (a union/smoothing of
rounded boxes for lower tub, fenders, roof, pillars, hood, boot, bumpers and
door skins) with a continuous profile-driven automotive body SDF that produces
recognisable automobiles for seven categories: hatchback, executive sedan,
sports coupé, station wagon, SUV, pickup and supercar. Body geometry is the
primary deliverable; materials, lighting, studio and accessories are
preserved.

## 2. Continuous body representation

One analytic `AutomotiveBodyModel` evaluates a signed distance field over the
whole vehicle:

- **Longitudinal design profiles** (shape-preserving cubic Hermite PCHIP, 193
  precomputed rows with values and z-derivatives): upper contour `top(z)`
  (hood/screen/roof/rear glass/deck/bed rail), belt/shoulder line `belt(z)`,
  lower contour `bottom(z)`, plan half-width `halfWidth(z)`, top-width ratio
  `topRatio(z)` and transverse crown `crown(z)`. Stations are derived per
  category from hood length, cabin position, front/rear glass slopes, roof
  height, roof curvature, wheelbase/overhangs and rear architecture.
- **Cross-section**: independent upper and lower superelliptic branches
  `xMax(y) = hw * (c + (1-c)(1-u^p)^(1/p))` joined smoothly at the beltline
  (`p` top, `q` bottom). Lower tuck is controlled by `bottomRatio`/`q`;
  cockpit tumblehome by `topRatio`/`p`.
- **Sculpting terms**: transverse crown lowers surface toward the shoulders
  (roof/hood curvature); a fender crest raises the shoulder surface near the
  wheel arches; localized wheel-arch flares and haunches boost width around
  the axles; a curved shoulder bulge and a lower side crease catch light along
  the body side.
- **Ends**: a curved front/rear fascia envelope recedes in X and Y toward the
  corners and exposes the bumper centre, then circular arcs round the nose
  and tail edges, producing sculpted rounded fascias instead of a z-slab.
- **Wheel arches**: integrated cylinder cutters in the YZ plane intersected
  with the outer body side (`|x| > archXInner`) and smooth-subtracted from the
  body with rolled lips; arch radius = wheel radius + category gap.
- **Cavity and panels**: the outer body is hollowed by eroding with shell
  thickness inside the cabin/cargo span above the floor; pickup uses a
  separate open-top cargo bed cavity (walls, floor, bulkhead, tailgate).
- **Regions**: analytic masks partition the same surface into painted shell
  (minus window openings), glazing (thin transmissive layer following the
  surface), feature inserts, door skins, hood/tailgate moving panels and
  pickup bed liner. Window cut-outs use thick painted A/B/C/D pillars and roof
  rails, slanted front/rear glass bands and separate quarter glass for wagon
  and SUV.
- **SDF adapter**: `AutomotiveBodyDistanceFunction` wraps the model for one
  region with a tight per-region bounding sphere and an origin offset so
  component transforms (door/panel open animations, parametric regeneration)
  remain valid while the design stays in vehicle coordinates.

No polygonized meshes, Marching Cubes, Surface Nets, Dual Contouring, QEF or
generated triangles are used. Everything evaluates through the existing
`SignedDistanceFunction`/octree stamping/raymarch path.

## 3. Seven category architectures

Each category has its own style table (cowl ratio, nose drop, belt rise,
width ratios, top-width ratios, bottom tuck, exponents, arch gap, fender
flares, crest, fascia curvature, end radii, rear mode, cavity extents, doors,
quarter glass) and independent default dimensions:

| Category | Rear architecture | Defining geometry |
|---|---|---|
| Hatchback | tail-drop hatch + shelf | short rear overhang (0.66 m), compact tall cabin, steep hatch, long roof |
| Sedan | three-box trunk deck | distinct hood, cabin, trunk deck, moderate slopes, balanced wheelbase |
| Sports Coupé | short fastback deck | low roof, long hood, compact two-door cabin, wide stance and strong rear haunches/fenders |
| Station Wagon | extended roof + vertical tailgate | roof/cargo glass extended toward tail, quarter windows, integrated tailgate |
| SUV | tail-drop upright tailgate | high ride height, elevated roof/cabin, larger arches/tyres, roof rails |
| Pickup | separate cab + open cargo bed | cab, rear glass, bed bulkhead, side walls, floor, tailgate, dark bed liner |
| Supercar | long low tail-drop engine deck | very low wedge silhouette, short teardrop canopy, high fender crests, long rear deck |

## 4. Creator integration

`VehicleParametricRecipe` v2 adds category and design fields; v1 legacy
documents still load. `VehicleParametricGenerator` rewrites every analytic
body node's design during regeneration, re-centres component origin offsets
on the new region bounds and updates hood/tailgate pivots; all other
components retain the dependency-zone maps. Creator exposes: wheelbase,
front/rear overhang, overall length, width, roof height, hood length, cabin
position, roof/hood curvature, front/rear slopes, fender sculpting, rear
body architecture, front/rear track, ground clearance, wheel diameter and
tyre width. Validation enforces range checks, track+tyre vs width, wheel
diameter vs height, clearance, axle ordering and derived profile feasibility
(hood/cowl, windshield span, roof length, rear glass/deck/bed coherence,
arch inside body, cavity span).

## 5. Testing and visual acceptance

CPU suite adds all-seven-category validation, profile/SDF continuity,
proportion/architecture distinctions across all 21 category pairs, tyre/arch
clearance, parameter change coherence, invalid combinations, geometry JSON
codec/SDF agreement, regeneration and Creator async integration. Genuine
Maximum captures (`VULKAN_GRAPHICS_QUALITY=maximum`) cover front, rear, side,
front three-quarter and rear three-quarter for all seven categories, a lineup
of all categories, Creator parameter configurations, and genuine Phase 13
before captures. Full live procedural RADV compilation remains blocked as
documented in Phase 13; the genuine Maximum flat-procedural solid-shade
compatibility path is used.
