# `docs/handbook/figures/`

Curated visual inputs for the definitive handbook. PDFs, PNGs and JPEGs under
`figures/charts/` and `figures/generated/` are committed report inputs and are
not transient debug captures. Runtime logs and screenshots generated while
testing the engine still belong under `logs/<task>/`.

## `figures/tikz/`

Each file is a complete `figure` environment (own caption and `fig:` label)
included by exactly one chapter with `\input{figures/tikz/<name>}`.

| File | Illustrates | Chapter |
|---|---|---|
| `build-flow.tex` | Build targets, shader compilation and runtime artifact layout. | 3 |
| `sdf-geometry.tex` | Signed-distance sign convention, safe clearance ball, trilinear cell field. | 4 |
| `frame-timeline.tex` | Three-frame-in-flight CPU/GPU/present timeline and slot fences. | 5 |
| `staging-ring.tex` | Staging ring, upload recording, barriers and device-local publication. | 5 |
| `pipeline-lifecycle.tex` | Canonical pipeline description -> registry -> async compiler -> mailbox -> adoption. | 6 |
| `octree-cell.tex` | Corner samples, adaptive child classes and 96-byte node record. | 9 |
| `octree-chunk-residency.tex` | Native chunk key/manifest/store, bounded save/load worker pipelines, codecs and atomic publication. | 9 |
| `octree-chunk-residency-lifecycle.tex` | Phase 4 persistence-aware residency states, mutation/dirty hooks, access/gate checks, transactional page-out/page-in and Task 27 accounting boundary. | 9 |
| `raymarch-step.tex` | Root interval descent, Lipschitz sphere step, hit acceptance/refinement. | 10 |
| `displacement-csg.tex` | Height/SurfaceShift offset and procedural CSG shell composition. | 11 |
| `visibility-accumulation.tex` | Layered opacity accumulation and 8-byte visibility map. | 12 |
| `ray-transport.tex` | Unified transport B/C/D/E policies, sorted intervals and interval merging. | 12 |
| `procedural-composition.tex` | Four-component material field, technique selection, profile-to-pixel flow. | 13 |
| `procedural-graph-lab.tex` | SDF graph interpreter, generator/tables and Lab composition. | 14 |
| `surface-mapping.tex` | Triplanar, SDF Surface-Following and Smoothed Geodesic Splines. | 15 |
| `svso-interval.tex` | Conservative cell intervals and adaptive virtual traversal/fallback. | 17 |
| `svso-cache-protocol.tex` | 192-bit cache key, state machine, per-frame fill/barrier protocol. | 17 |
| `text-sdf.tex` | FreeType/HarfBuzz glyph SDF pipeline and exact outline distance. | 8 |
| `scene-system.tex` | Scene documents, local/remote scenes, generic builders/components and world data sources. | 18 |
| `environmental-field.tex` | Phase 1 CPU environmental field: selected HeightFunction, selective masks/classification, diagnostics and future consumers. | 18 |
| `geological-formation.tex` | Phase 2 four-band geological formation, final conservative heightfield wrapper, shared field metadata and diagnostics. | 18 |
| `linear-features.tex` | Phase 4 variable-width curves/profiles, route planning, conservative road wrapper and existing-material/vegetation integration. | 18 |
| `hydrology.tex` | Phase 5 deterministic terrain-derived hydrology: priority-flood/D8/MFD routing, watersheds, river/lake network, influence fields and existing-water/road/vegetation seams. | 18 |
| `integrated-world-generation.tex` | Phase 11 world-generation architecture: config -> dependency graph -> independent stage identity/streams -> A--I terrain/geology/climate/hydrology/erosion/surface/ecosystem/linear/env-prep stages -> data/cache/manifest/chunk/debug/runtime integration. | 18 |
| `ecosystem-emergent-biomes.tex` | Phase 10 ecosystem/emergent-biome flow: optional `EcosystemConfig`/12-profile catalogue over shared Phase 1--8 fields, deterministic `EcosystemField` niches/competition/succession/disturbance/forest floor/root-soil/biomes, O(1) placement/seasonal/debug queries and existing tree/grass/SDF pipeline integration. | 18 |
| `climate-weather-seasonal.tex` | Phase 8 spatial climate/weather/seasonal model: ClimateField bake + O(1) queries, existing weather mapping, hydrology/vegetation/field integration and SkyUniform snow/wetness reuse. | 18 |
| `geological-time-machine.tex` | Phase 12 geological time machine: timeline/events/schedule, state/strata/folds/faults/glacial/coastal/volcanic + existing ErosionField delegation, conservative SDF surface/serialization/providers, World Genesis Stage E/legacy Open World/widget/debug/cross-section. | 18 |
| `dynamic-hydrological-landscapes.tex` | Phase 13 dynamic hydrological landscapes: config/presets/existing inputs, river migration/cutoffs/oxbows, floods/levees/soil, conserved grain-sorted sediment/provenance, incision/waterfalls, lakes/groundwater/wetlands, deltas/coastal redistribution, conservative SDF wrapper, providers, World Genesis/legacy/UI/debug. | 18 |
| `wildlife-ecosystem.tex` | Phase 15 persistent wildlife and animal ecosystem: data-driven species profiles + environmental/ecological inputs, persistent individual/cohort/group/carcass/route state, deterministic needs/behavior/navigation/social/predation/feeding/reproduction/migration, metrics/debug maps and immutable snapshot through CPU batcher to existing shared dynamic-SDF bodies. | 18 |
| `wildlife-articulation.tex` | Task 04 hierarchical procedural articulation/gait layer: immutable snapshot motion extraction, explicit species gait selection, bounded joint hierarchy/contact/secondary pose solver, existing 192 B analytic SDF builder and renderer effective-pose cache. | 18 |
| `persistent-living-worlds.tex` | Phase 14 persistent living worlds: config/inputs, persistent individual/cohort state, deterministic growth/competition/dispersal/regeneration/mortality/decomposition/disturbance/succession, metrics/IDs/checkpoints, immutable render snapshot and existing tree/grass/SDF placement. | 18 |
| `landscape-evolution-erosion.tex` | Phase 6 landscape evolution: deterministic hydraulic/thermal/weathering/sediment/deposition flow, preserved original/evolved heights and ErodedTerrainSurface conservative SDF wrapper. | 18 |
| `weather-pipeline.tex` | Scene-environment weather inputs and output blocks. | 19 |
| `sky-moon.tex` | Sky/atmosphere/Moon/cloud pipeline and physical-vs-artistic Moon model. | 19 |
| `physical-atmosphere.tex` | Phase 9 CPU/GPU atmosphere flow: Phase 8 climate terrain-fog map, precomputed 2D/3D LUTs, physical sky, post fog/precipitation and shared lighting. | 19 |
| `water-lobes.tex` | Water surface, reflection/refraction lobes, bed and composition. | 20 |
| `vegetation-pipeline.tex` | Material rules -> grass, trees and desert plants -> cards/impostors/octree SDF. | 21 |
| `agent-ui.tex` | Agent HTTP/WS command/render flow, chunk streaming, widgets and input. | 23 |
| `validation-matrix.tex` | CPU/GPU/validation/evidence verification layers. | 24 |

## `figures/charts/`

Generated by `../tools/generate_charts.py`; each `.dot` used for Graphviz
outputs is kept next to its PDF/PNG.

| File | Data / source | Chapter |
|---|---|---|
| `architecture-map.pdf/.png/.dot` | Hand-authored component/dependency map of the current engine modules. | 2, 1 |
| `folder-dependencies.pdf/.png/.dot` | Parsed top-level `#include` counts from the working tree (threshold >= 2). | 2 |
| `frame-passes.pdf/.png` | Compact producer-group overview of the current frame pipeline (detailed swimlane in chapter 7). | 2 |
| `source-inventory.png` | Non-empty source lines per top-level module, measured from the working tree. | 2 |
| `pipeline-startup.png` | the archived pipeline-management measurement table recorded in `generate_charts.py`: cold/warm startup and compile totals. | 6 |
| `svso-work.png` | `docs/specs/virtual_sdf_octree.md` measured Sand_007 baseline vs SVSO smoke run. | 17 |
| `forest-scaling.png` | the archived forest-scaling measurement tables recorded in `generate_charts.py`. | 21 |
| `hydrological-evolution.png` | the archived Phase 13 CPU benchmark tables recorded in `generate_charts.py` (six presets on 8,192 m at 128 m/8 steps and 128/64/32 m resolution sweep). | 25 |
| `persistent-living-worlds.png` | the archived Phase 14 CPU benchmark tables recorded in `generate_charts.py` (512/1024/2048 m scaling at 64 m/120 yr/8 steps and detailed vs hierarchical representation). | 25 |
| `wildlife-ecosystem.png` | the Phase 15 CPU benchmark values recorded in `generate_charts.py` (hierarchical/flat 2048 m, dense hierarchical 4096 m and ecology-coupled 512 m step/memory and renderer build/cached pose reuse). | 25 |

## `figures/generated/`

AI-generated conceptual illustrations, created with the `muse-image-2.0` image
model for this handbook and converted to JPEG. **They are orientation art, not
rendered engine output or algorithmic evidence.**

| File | Subject / prompt summary | Chapter |
|---|---|---|
| `cover-hero.jpg` | Book cover: procedural SDF terrain/water/sky with overlaid wireframe octree cells and ray-marching rays. | Cover |
| `sdf-materials.jpg` | Cutaway volumetric material cube showing primary body, embedded pebbles, carved joints and moss/rust accent pockets. | 13 |
| `octree-raymarch.jpg` | Adaptive wireframe octree terrain block with a ray traversing cells and inset conservative-sphere/cell callouts. | 10 |
| `world-weather.jpg` | Real-time world concept: lake, mountains, clouds, twilight Moon and procedural terrain contours. | 1 |
| `pipeline-system.jpg` | Conceptual isometric Vulkan pipeline/shader/cache assembly. | 6 |

To regenerate charts:

```sh
python3 docs/handbook/tools/generate_charts.py
```
