# `src/world/vehicles/`

Vulkan-free Vehicle Lab domain: component hierarchy, procedural SDF geometry
compiler, material roles, versioned `.vkvehicle` definitions, mutable
independent vehicle instances, octree stamping, reusable `.vkpart` component
library/creator support and compatibility checks. The application-side
runtime lives in `src/app/controllers/VehicleLabController` and
`src/ui/widgets/VehicleLabWidget`.

**API reference:** [API.md](API.md)

| File | Role |
|------|------|
| `VehicleComponentCategory.hpp/.cpp` | Organisational system categories (`Chassis`, `Exterior`, `Wheels`, `Braking`, `Suspension`, `Steering`, `Drivetrain`, `Engine`, `Transmission`, `Cooling`, `FuelAir`, `Exhaust`, `Interior`, `Safety`, `Other`) and string conversions. |
| `VehicleComponent.hpp` | One independently identifiable component/group record: id, name, category, parent, local position/rotation/scale, visibility/enabled, material role, octree tile size, geometry recipe, pivot/axis, anchors, tags, slot/part provenance. |
| `VehicleGeometry.hpp/.cpp` | Recursive procedural SDF recipe parser/validator/compiler: rounded box, box, ellipsoid, sphere, cylinder, capsule, tapered capsule, torus, prism; hard/smooth union, intersection, subtraction; transform and matrix wrappers. Compiles to existing engine `SignedDistanceFunction` classes. |
| `VehicleMaterial.hpp/.cpp` | Named appearance role mapped to an existing procedural (0..112) or loaded engine brush index, HSV tint, painter scale and PBR/emissive metadata. |
| `VehicleDocument.hpp/.cpp` | Versioned `.vkvehicle` definition (format `vulkan-vehicle`, v1): metadata, category/variant, bounds, configuration record (dimensions/drivetrain/sockets), materials, component hierarchy and JSON codec/validation/hash. |
| `VehicleAssembly.hpp/.cpp` | Mutable runtime instance of one definition: hierarchy index, inherited world matrices, effective visibility, component bounds, edit API, material/power paint edits, visibility snapshots, part slot replacement, reset to definition. |
| `VehicleOctreeStamper.hpp/.cpp` | Rebuilds an existing octree layer from a vehicle assembly: resets the root (or appends), evaluates visible components through `Octree::apply`, paints materials with `SimpleBrush`/`TriplanarMappingPainter`; deterministic hash stats. |
| `VehicleLibrary.hpp/.cpp` | Scans `assets/models/vehicles/builtin` (protected) and user directory (`VULKAN_VEHICLE_USER_DIR` or `assets/models/vehicles/user`); save/delete user definitions; built-in protection. |
| `VehiclePartDefinition.hpp/.cpp` | Versioned `.vkpart` reusable part definition: materials, component templates with `$parameter` substitution, parameters, variants, slot wildcards, compatible vehicle categories and constraints; instantiate into prefixed components/materials. |
| `VehiclePartLibrary.hpp/.cpp` | Scans built-in and user part directories; search/category/compatibility browsing; save/delete user parts; built-in protection. |
| `VehicleCompatibility.hpp/.cpp` | Declarative compatibility evaluation against a vehicle instance configuration (`vehicleCategories`, `constraints.requires` exact/`Min`/`Max` bounds). |

The built-in data lives in `assets/models/vehicles/builtin/*.vkvehicle`,
`assets/models/vehicles/parts/*.vkpart` and `assets/scenes/vehicle-lab.vkscene`,
generated deterministically by `scripts/generate_vehicle_lab.py`.

## Runtime validation and capture

`scripts/test_vehicle_lab.sh` is the CPU contract suite (geometry compiler,
hierarchy/transforms, inspection modes, interactions, octree stamping,
libraries, parts, creator and scenario control). The reproducible Maximum-mode
runtime capture is `scripts/capture_vehicle_lab_validation.sh`, which drives a
single hidden-window agent-server session through the narrow `vehicle.scenario`
control and writes 1280x720 PNGs plus `manifest.tsv`/`manifest.json` under
`logs/vehicle-lab-validation/`. The consolidated evidence, per-phase verdicts
and preserved limitations are in
`docs/vehicle_lab_runtime_validation_closure.tex`.
