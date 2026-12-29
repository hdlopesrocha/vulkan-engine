# `src/world/architecture/`

Generic, scene-agnostic architectural connectivity, accessibility and site
validation. The module owns a JSON model format (`architecture-connectivity`
version 1) and a geometry-backed validator that queries the real SDF/octree of
a loaded scene through a caller-supplied point probe.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
| --- | --- |
| `ArchitectureModel.hpp` / `.cpp` | Parses and self-validates a connectivity document: design targets, spaces, portals, corridors, stairs (with explicit `existing-terrace` profile), ramps, lifts and landings, signs, routes, site roads/parking/pedestrian paths and lighting zones. |
| `ArchitectureValidator.hpp` / `.cpp` | Samples the supplied signed-distance probe at every declared edge and returns a report with check/issue counts, validated graph edges/routes, sign and lighting counts and legacy stair exceptions. Builds full and accessible graphs, checks portal/corridor clearance, stair/ramp dimensions and handrails, lift shaft/landing paths, parking emptiness, road carriageway clearance, sign front visibility and target reachability, lighting fixtures and root bounds. |

## Notes

- The module is independent of the football stadium scene and contains no
  stadium-specific constants or loaders; the stadium consumes it only through
  `assets/scenes/football-stadium-architecture.json` and
  `tests/football_stadium_architecture_test.cpp`.
- Stairs use `profile: "standard"` (design targets) or
  `profile: "existing-terrace"` for pre-existing broad/steep flights that must
  be preserved; the latter remain checked for clear width, continuous
  handrails, clear body space and counted as explicit legacy exceptions.
- Failures are data, never fatal diagnostics: every check increments `checks`
  and each failure records `{id, type, attempted, reason}` for the report.
