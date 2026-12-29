# Architecture connectivity, accessibility and site validation

## Purpose

`src/world/architecture/` provides a reusable, scene-agnostic data model and
geometry-backed validator for architectural navigability, accessibility and
site circulation. The football stadium complex consumes it through
`assets/scenes/football-stadium-architecture.json` and
`tests/football_stadium_architecture_test.cpp`; no stadium-specific loader or
validator constants live in C++.

## Document format

The JSON document has `format: "architecture-connectivity"` and `version: 1`.

- `designTargets`: project design targets (not a certified code-compliance
  claim): corridor/door clear widths, ramp slope and landing lengths, stair
  rise/run/width/handrail heights, guardrail height, accessible-WC turning
  diameter and probe clearance.
- `spaces`: navigable rooms, corridors, concourses, lobbies, stair landings,
  exterior plaza/parking/forest/assembly areas, with bounds, floor elevation,
  height, access class, accessibility flag, required/exterior-safe flags and
  interior probe points.
- `portals`: doors, openings, turnstiles and emergency exits joining two
  spaces, with centre, horizontal normal, declared clear width/height and
  floor elevation. Lateral and approach samples stay inside the clear opening
  with a body-width jamb inset for discretised-SDF sampling.
- `corridors`: multi-point centreline corridors between spaces with
  clear-width and lateral clearance samples.
- `stairs`: lower/upper spaces and endpoints, optional multi-node path,
  width, total rise/run, step count, handrail count/height/continuity and
  profile. `standard` enforces the design targets; `existing-terrace` is an
  explicit documented legacy exception for preserved broad stadium stairs and
  is counted in the report while still checked for width, handrails and clear
  body space.
- `ramps`: lower/upper spaces/endpoints, width/clear width, landing lengths
  and accessible flag; samples check gradient, landing lengths, and continuous
  clearance through both endpoints with the same jamb inset as portals.
- `lifts`: shaft/cabin bounds and per-level landings (`space`, level, door
  center/normal, landing/inside points, clear width, accessible flag). Checks
  verify bounds, served levels, landing-space adjacency, door path and
  continuous shaft void.
- `signs`: board id/text, mounted space, target space, position, outward
  normal, size and accessible/emergency flags. Checks verify target
  reachability in the validated graph, front clearance and mounting proximity.
- `routes`: required/accessibility journeys from/to spaces; a route validates
  only when a geometry-validated path exists in the full or accessible graph.
- `site`: forest/root bounds, road centrelines/widths/clear heights, parking
  sections with empty-bay and aisle samples, and pedestrian paths.
- `lighting`: required zones with fixture positions, type (`fixture`/`point`)
  and whether the fixture housing must be present in solid geometry.

## Validation semantics

`ArchitectureValidator::validate(model, probe)` takes a signed-distance probe of
the loaded scene SDF/octree (positive in free space, negative inside solid).
It checks every declared space, portal, corridor, stair, ramp, lift, sign,
route, road, parking bay/aisle, pedestrian path, lighting zone and root bound.
Only edges whose geometry passes enter the full and accessible journey graphs;
route and sign validation uses those geometry-validated graphs. Failures are
returned as issue records `{id, type, attempted, reason}` with cumulative
`checks` and summary counts (`validatedEdges`, `validatedRoutes`, `signCount`,
`lightingZones`, `legacyStairExceptions`).

## Football stadium instantiation

The stadium document declares the complete interior/exterior connectivity and
site plan: 81 spaces, 78 portals, 2 corridors, 8 stairs, 22 ramps, 3 lifts, 52
signs, 42 routes, 14 roads, 5 parking sections, 5 pedestrian paths and 20
lighting zones. Geometry stays entirely in the existing data-driven
`.vkmodel` scene programs. The test runner
`scripts/test_football_stadium_architecture.sh` loads the built-in scene into
CPU octrees and validates every declaration against the real SDF.
