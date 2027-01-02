# `src/world/vehicles/`

Vulkan-free Vehicle Lab domain: component hierarchy, procedural SDF geometry
compiler with a continuous profile-driven automotive body SDF, material roles,
versioned `.vkvehicle` definitions, mutable independent vehicle instances,
octree stamping, reusable `.vkpart` component library/creator support and
compatibility checks. The application-side
runtime lives in `src/app/controllers/VehicleLabController` and
`src/ui/widgets/VehicleLabWidget`.

**API reference:** [API.md](API.md)

| File | Role |
|------|------|
| `VehicleComponentCategory.hpp/.cpp` | Organisational system categories (`Chassis`, `Exterior`, `Wheels`, `Braking`, `Suspension`, `Steering`, `Drivetrain`, `Engine`, `Transmission`, `Cooling`, `FuelAir`, `Exhaust`, `Interior`, `Safety`, `Other`) and string conversions. |
| `VehicleComponent.hpp` | One independently identifiable component/group record: id, name, category, parent, local position/rotation/scale, visibility/enabled, material role, octree tile size, geometry recipe, pivot/axis, anchors, tags, slot/part provenance. |
| `VehicleGeometry.hpp/.cpp` | Recursive procedural SDF recipe parser/validator/compiler: rounded box, box, ellipsoid, sphere, cylinder, capsule, tapered capsule, torus, prism, analytic `automotiveBody`; hard/smooth union, intersection, subtraction; transform/matrix wrappers (owned and non-owning cache reference), stable content hash including body design+region, JSON source synchronisation after parametric edits, and BVH-backed `MultiUnionDistanceFunction` for flat hard unions with >= 6 operands. Compiles to existing engine `SignedDistanceFunction` classes. |
| `AutomotiveBodyCategory.hpp/.cpp` | Seven category architectures (`hatchback`, `sedan`, `sportscoupe`, `stationwagon`, `suv`, `pickup`, `supercar`) with canonical names, display labels and tolerant string decoding. |
| `AutomotiveBodyDesign.hpp/.cpp` | Design parameter record (mechanical envelope + hood length, cabin position, roof curvature, front/rear slopes, fender sculpting, rear architecture), category defaults, strict validation including derived profile-layout checks, JSON codec and content hash. |
| `AutomotiveBodyRegion.hpp/.cpp` | Material/geometry partitions of the single analytic body surface: shell, windows, lamps, grille, intake, bumpers, diffuser, skirts, plates, door skins, hood/tailgate panels and pickup bed liner. |
| `AutomotiveBodyModel.hpp/.cpp` | Core analytic body field: category style, shape-preserving cubic Hermite longitudinal profiles (upper contour, belt/shoulder, lower contour, plan half-width, top-width ratio, crown), superelliptic cross-sections with shoulder bulge and lower tuck, fender crests/flares, curved front/rear fascia envelope, circular end rounding, integrated wheel-arch openings, hollow cabin/cargo cavity, analytic window cut-outs, glazing/trim/panel/bed-liner regions, region bounds with tight culling spheres and profile/continuity diagnostics. |
| `AutomotiveBodyDistanceFunction.hpp/.cpp` | `SignedDistanceFunction` adapter over `AutomotiveBodyModel` and one region, with an origin offset so component transforms (including openable panels) stay valid while the design remains in vehicle coordinates. |
| `VehicleMaterial.hpp/.cpp` | Named automotive PBR appearance role: linear albedo, metallic, roughness, clearcoat weight/roughness, IOR/Fresnel, transmission, thickness, micro variation, emission; strict JSON codec/ranges, HSV-to-linear-albedo fallback for legacy documents, legacy base/hsv/procedural round-trip fields, and `toAutomotiveParams()`. |
| `VehicleDocument.hpp/.cpp` | Versioned `.vkvehicle` definition (format `vulkan-vehicle`, v1): metadata, category/variant, bounds, configuration record (dimensions/drivetrain/sockets), materials, component hierarchy and JSON codec/validation/hash. |
| `VehicleAssembly.hpp/.cpp` | Mutable runtime instance of one definition: hierarchy index, inherited world matrices, effective visibility, component bounds, edit API, material/power paint edits, visibility snapshots, part slot replacement, reset to definition. |
| `VehicleOctreeStamper.hpp/.cpp` | Rebuilds an existing octree layer from a vehicle assembly: resets the root (or appends), evaluates visible components through `Octree::apply`, paints compact automotive material slot indices (including optional deduplicated per-material slot tables; or legacy brush index/HSV when no slot base is supplied) with `SimpleBrush`/`TriplanarMappingPainter`; options for bounded compiled-SDF cache and adaptive tile detail; deterministic hash stats including material appearance values and adaptive count. |
| `VehicleLibrary.hpp/.cpp` | Scans `assets/models/vehicles/builtin` (protected) and user directory (`VULKAN_VEHICLE_USER_DIR` or `assets/models/vehicles/user`); save/delete user definitions; built-in protection. |
| `VehiclePartDefinition.hpp/.cpp` | Versioned `.vkpart` reusable part definition: materials, component templates with `$parameter` substitution, parameters, variants, slot wildcards, compatible vehicle categories and constraints; instantiate into prefixed components/materials. |
| `VehiclePartLibrary.hpp/.cpp` | Scans built-in and user part directories; search/category/compatibility browsing; save/delete user parts; built-in protection. |
| `VehicleCompatibility.hpp/.cpp` | Declarative compatibility evaluation against a vehicle instance configuration (`vehicleCategories`, `constraints.requires` exact/`Min`/`Max` bounds). |
| `VehicleStampCache.hpp/.cpp` | Bounded LRU cache of immutable compiled component SDFs keyed by geometry content hash + bias; entry/byte ceilings, observable hit/miss/eviction/bytes statistics, non-owning matrix wrapper support. |
| `VehicleAdaptiveDetail.hpp/.cpp` | Bounded per-component adaptive tile/detail policy: continuous camera-distance scaling for low-visibility fine detail, full-detail silhouette/mechanical systems, per-restamp slew hysteresis and 2,048-id tracking cap. |
| `VehicleParametricRecipe.hpp/.cpp` | Versioned parametric recipe v2 (mechanical envelope plus body category, hood length, cabin position, roof curvature, front/rear slopes, fender sculpting and rear architecture; derived length/axles/body design), range/cross validation, JSON/configuration codec (`configuration.parametric` + synchronized `configuration.dimensions`) with v1 legacy decode. |
| `VehicleParametricGenerator.hpp/.cpp` | Deterministic runtime geometry regenerator from a pristine template + recipe: analytic automotive body nodes are re-instantiated from the new `AutomotiveBodyDesign` (shell, glazing, panels, trims) and re-centred on their region bounds, while dependent components use dependency-zone longitudinal/lateral/vertical maps pinned at axles/overhangs/wheels, exact local-centre geometry scale wrappers, transformed hierarchy/anchors/pivots, recomputed sockets and tight bounds; assembly fingerprint. |

The built-in data lives in `assets/models/vehicles/builtin/*.vkvehicle`
(eleven definitions covering seven category architectures: hatchback,
executive sedan, sports coupé, station wagon, SUV, pickup and supercar),
`assets/models/vehicles/parts/*.vkpart` and
`assets/scenes/vehicle-lab.vkscene`, generated deterministically by
`scripts/generate_vehicle_lab.py`.

## Runtime validation and capture

`scripts/test_vehicle_lab.sh` is the CPU contract suite (geometry compiler,
analytic body model/categories/continuity/wheel clearance/parameter
constraints/regeneration, hierarchy/transforms, inspection modes,
interactions, octree stamping, libraries, parts, creator and scenario
control). The Phase 14 reproducible Maximum-mode gallery is
`scripts/capture_vehicle_lab_phase14.sh` (seven categories × five views,
lineup, Creator configurations, copied Phase 13 before captures and
manifests) written under `logs/vehicle-lab-phase14/captures/maximum/`; the
Phase 13 harness remains `scripts/capture_vehicle_lab_validation.sh`. The consolidated evidence, per-phase verdicts
and preserved limitations are in
`docs/vehicle_lab_runtime_validation_closure.tex`.
