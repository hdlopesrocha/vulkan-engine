# `docs/reports/`

Historical report archive and reusable report specifications for the Vulkan
Engine. The definitive, current documentation remains the handbook in
[`../handbook/`](../handbook/README.md) plus the folder `README.md`/`API.md`
files; reports in this folder are preserved as dated engineering evidence and
must not be read as current defaults or live-feature documentation.

## Contents

| Path | Report / contents |
|---|---|
| [`disk_backed_chunk_residency.tex`](disk_backed_chunk_residency.tex) | **Architecture/audit report (30 December 2026):** read-only repository audit of octree serializers (`OctreeFile`/`OctreeNodeFile`, gzip vs native `SdfCompressedOctree`/`SDFCMP01`), actual save/load call graph, allocator slabs and Task 27 memory limits, World/ChunkManager/renderer/GPU boundaries; proposed bounded parallel disk-backed chunk residency pipeline, stable chunk identity/manifest/container format, atomic durable writes, save/load state machine, persistence-aware page-out with safe slab reclamation without invalidating indices, GPU deferred-lifecycle coordination, budgets, CPU test/benchmark plan, phased roadmap, risks and a complete follow-up implementation prompt; no implementation or measurements claimed. |
| [`disk_backed_chunk_residency_implementation.tex`](disk_backed_chunk_residency_implementation.tex) | **Implementation report (30 December 2026):** Phases 1--2 native chunk storage and bounded parallel pager: stable integer `ChunkKey`/manifest/lattice, independent sharded chunk files, 136-byte explicit little-endian header/CRC and bounded validation, canonical `OCTREE_GZIP` (bit-exact fields, local pre-order topology, explicit node-version table, streaming gzip level 6/64 KiB chosen from measurements) and verbatim `SDFCMP01_NATIVE`, shared-lock detached real octree capture, independent bounded save/load worker pools with priority/coalescing/revision ledger/stale-load rejection/cancel/atomic temp+fsync+rename+dir-sync publication/fixed byte budgets/open-file permits/completion handoff and diagnostics; 537-check CPU acceptance suite, green existing CPU regressions (with script source-list repair), measured host/CPU/OS/filesystem benchmark JSON/log, whole-tree `OctreeFile` baseline, limitations and deferred Phase 3--5 work; no live eviction, allocator slab release or GPU integration implemented. |
| [`allocator_slab_reclamation_implementation.tex`](allocator_slab_reclamation_implementation.tex) | **Implementation report (30 December 2026):** Phase 3 Option A stable-slab reclamation for `Allocator<T>`, `OctreeAllocator` node/child allocators and `OctreeNodePayloadPool`: non-compacting stable slab table/slot metadata/live bitmaps, object lifetime and payload refcount safety, free-list/debug cleanup, empty-slab release (`mmap`/`munmap` with `malloc` fallback), stable index reuse/stale-index rejection, Task 27 exact capacity/used/object accounting, diagnostics, CPU acceptance results, concurrency/reset/regression coverage and reproducible benchmark with separate process RSS; no live page-out/eviction/pager lifecycle/GPU integration. |
| [`persistence_aware_chunk_residency_implementation.tex`](persistence_aware_chunk_residency_implementation.tex) | **Implementation report (30 December 2026):** Phase 4 persistence-aware chunk residency and Task 27 integration: payload-release targeted reclamation; orthogonal residency/durability/revision/access/representation ledger; octree mutation/reset tracking; RAII access guards and `Unloading` gate; external-consumer quiescence interface (production page-out refused until Phase 5); transactional exact page-out/page-in with rollback/shared-slab accounting; authoritative region/scratch/pressure integration; default-off `LocalScene` ownership; 281-check CPU suite, sanitizer/regression/build evidence, reproducible benchmark (fragmentation, RSS, scaling, rollback, payload) and limitations. |
| [`renderer_world_chunk_residency_coordination.tex`](renderer_world_chunk_residency_coordination.tex) | **Design/audit report (31 December 2026):** Phase 5 renderer/world/Vulkan coordination specification: verified ownership, current synchronous page-out/gate sequence and gaps, CPU/GPU lifetime analysis, raymarch-table build/revision/frame-slot retirement, pointer/allocator-index reuse hazards, consumer/reader-protection matrix, SceneServer served-scene refusal decision, proposed non-blocking prepare/poll/cancel gate state machine and application-owned gate provider, stale-build epoch rejection, page-in rebuild, failure/reset/shutdown rules, diagnostics, CPU test matrix, Maximum-quality runtime validation plan, risks and complete TASK 05B implementation prompt; strictly design-only, with no implementation, build, GPU or runtime verification performed. |
| [`renderer_world_chunk_residency_implementation.tex`](renderer_world_chunk_residency_implementation.tex) | **Implementation/validation report (31 December 2026):** Phase 5 renderer/world/Vulkan chunk residency coordination: non-blocking gate protocol and bounded manager pending-request state machine with typed events/diagnostics, CPU-only MyApp-owned `RendererChunkQuiescenceGate` bind/unbind lifecycle, SceneServer served-scene refusal/startup guard, monotonic content epoch/stale raymarch-build rejection, pointer-cache invalidation and consumer-protection fixes, preserved immutable GPU revision/frame-slot lifetime, CPU acceptance results, Maximum-quality runtime validation captures/logs and remaining limitations. |
| [`geological_environmental_fields.tex`](geological_environmental_fields.tex) | **Design report (28 December 2026):** existing terrain/material/vegetation/water/weather audit, scene-local Unified Environmental Field proposal (static field vs dynamic environment, CPU/GPU packed grid, strata/drainage/material/vegetation/water integration), phased roadmap 0--6, validation/performance budgets, evidence conventions and strict non-goals; no implementation claimed. |
| [`geological_environmental_fields_implementation.tex`](geological_environmental_fields_implementation.tex) | **Implementation report (28 December 2026):** Phase 1 geological/environmental field core: scene-local CPU `EnvironmentalField` over the existing selected height function, selective property masks, central-difference geometry, analytic strata/lithology/hardness, deterministic geological/soil/exposure/static-moisture heuristics, semantic material keys, optional exact-point cache with region invalidation, Open World settings/codec/builder/widget integration, CPU diagnostic maps, 121-check tests, regression results and measured benchmark; CPU/GPU boundary, limitations and next phases. |
| [`geological_terrain_formation.tex`](geological_terrain_formation.tex) | **Implementation report (28 December 2026):** Phase 2 geological terrain formation and multi-scale refinement: deterministic four-band formation model (regional uplift/basins/mountain systems, major ridges/valleys/escarpments, medium detail/strata terraces, bounded fine fractures/channels), bounded bi-Lipschitz bake-time 2D horizontal warp, `GeologicalTerrainSurface` final `TerrainColumnGrid`/conservative SDF integration for both Classic fBM and Fibonacci Curves, shared Phase 1 field metadata properties, default-off exact parity, Open World controls/widget debug map/offline maps, 66-check suite, regression/Maximum-runtime results, measured CPU construction/sampling/refinement/memory and next-phase recommendations. |
| [`vegetation_density_fields.tex`](vegetation_density_fields.tex) | **Implementation report (28 December 2026):** Phase 3 environmental vegetation density fields: existing `VegetationRenderer`/`VegetationSampler`/`VegetationPlacement.comp`/SDF grass/tree biome placement audit, data-driven `VegetationProfile` catalog (8 profiles across tree/shrub/grass/ground-cover/rock layers), continuous environmental/geological suitability, coherent multi-scale patch/clearing density, deterministic world-cell `VegetationSpatialSampler` ownership/spacing, Open World default-off settings/codec/controls and seven debug-map modes, tree and grass/SDF integration, CPU-only/zero new GPU resources, 76-check tests, regression/Maximum-runtime evidence, benchmark/memory and limitations. |
| [`terrain_aware_linear_features.tex`](terrain_aware_linear_features.tex) | **Implementation report (28 December 2026):** Phase 4 terrain-aware roads, paths and reusable linear landscape features: existing RoadSpline/paint/terrain/vegetation audit, variable-width Catmull-Rom/Hermite curves and frames, grade/cut-fill vertical profiles, deterministic bounded A* route suitability/generation over the existing environmental field, one conservative `RoadModifiedTerrainSurface` final grid/SDF, existing-material paint through `PaintSignedDistanceOperation`/`RoadPaintBrush` with geological adaptation, curved natural-edge vegetation clearance, Open World default-off settings/codec/load order/controls and seven debug modes, offline maps for both generators, 136-check tests, regression/Maximum-runtime evidence, CPU benchmark/memory and honest limitations. |
| [`terrain_aware_hydrology.tex`](terrain_aware_hydrology.tex) | **Implementation report (28 December 2026):** Phase 5 terrain-aware hydrology: existing water/terrain/field/road/vegetation audit, deterministic priority-flood/D8-MFD routing and accumulation, stable watershed/drainage ids and tracing, channel initiation/Strahler/width/confluence river network, explicit lakes/shorelines/static surfaces, water distance/moisture/wetland/flood/erosion fields, EnvironmentalField bit/sample/cache integration, road penalties/diagnostics and vegetation riparian/channel response, existing-water PaintSignedDistanceOperation/RiverPaintBrush and transparent prism reuse, Open World load order/controls/13 debug modes and both-generator maps, 135+15 checks, regressions, Maximum runtime/benchmark evidence, the active-material displacement fix for land screenshots (not octree compression) and limitations. |
| [`climate_weather_seasonal_systems.tex`](climate_weather_seasonal_systems.tex) | **Implementation report (28 December 2026):** Phase 8 climate, weather and seasonal landscape systems: existing weather/sky/water/material/terrain/hydrology/vegetation audit and documented missing Phase 6/7 prerequisites, deterministic scene-local `ClimateField` (temperature/latitude/season/lapse/solar, upwind-transect orographic precipitation/rain shadows/wind shelter/moisture/humidity, snow accumulation/melting/snowline, 9 weather states and 4 continuous seasons), Open World ClimateConfig/codec/load order/controls and 10-channel cached debug preview, EnvironmentalField bits 25..31/ClimateSample/attach/cache, hydrology runoff/snowmelt input grid, vegetation suitability/seasonal density profiles, existing dynamic snow/wetness material reuse through 1168 B SkyUniform climate tail + conservative Snow/Wetness shader modulation, 157-check CPU suite, benchmark/memory numbers, both-generator debug maps and Maximum runtime evidence, limitations and future phase recommendations. |
| [`landscape_evolution_erosion.tex`](landscape_evolution_erosion.tex) | **Implementation report (28 December 2026):** Phase 6 geological erosion/sediment transport/landscape evolution: audit confirming no prior CPU erosion solver and reusable terrain/env/hydrology/SDF wrapper patterns; deterministic world-space `ErosionField` with hydraulic incision, thermal talus/fine+coarse multi-scale relaxation, geological weathering/resistance, deterministic D8 sediment transport/deposition/alluvial/basin accounting, river-profile constraint; separated original/evolved heights and cumulative fields; `ErodedTerrainSurface` conservative `TerrainColumnGrid` SDF wrapper; explicit Open World load order/hydrology recalculation/road preservation/vegetation consumption, widget controls and 14 debug modes; 84-check synthetic fixture suite, both-generator 14-map fixtures, CPU benchmark/memory and documented limitations. |
| [`integrated_world_generation.tex`](integrated_world_generation.tex) | **Implementation report (29 December 2026):** Phase 11 integrated procedural world formation: repository audit and missing Phase 7 note; Vulkan-free `src/world/worldgen/` architecture (WorldGenerationConfig/Genesis codec, dependency graph, stage seeds/identity, compact manifest, data bundle, cache/progress/cancel, chunk grid/sampler, coordinator) orchestrating existing terrain/geology/climate/hydrology/erosion/ecosystem/linear/vegetation systems through A--I stages; new Stage F `SurfaceFormationField` (substrates/soil/material/exposure/alluvium/organic) feeding optional ecosystem soil/moisture suitability; Open World loader/widget/MyApp runtime/cancellation/generation controls and 13-channel CPU debug maps; partial/regional/selective regeneration, deterministic parallel generation and failed-stage recovery; 229-check suite and regressions, quality/selective/both-generator benchmark JSON, Maximum-quality Classic/Fibonacci runtime evidence, limitations and future opportunities. |
| [`geological_time_machine.tex`](geological_time_machine.tex) | **Implementation report (29 December 2026):** Phase 12 geological time machine: repository audit including missing Phase 7 note, explicit double-years timeline/events/dependencies/spatial influence, `GeologicalState`/`GeologicalTimeMachine`, tectonic uplift/subsidence/mountain building, folding/faulting structures, chronological strata/sedimentation/compaction/unconformities/exposure, existing `ErosionField` resistance/erosion integration, glacial eligibility/flow/erosion/till/moraine/lake-basin approximation, separate sea-level/coastal evolution, volcanic landforms/deposits, conservative `GeologicalEvolvedTerrainSurface` SDF wrapper/regional rebuild, multi-scale/memory/performance measurements, 227-check suite and regressions, 18-channel maps/cross-sections and Maximum-quality Classic/Fibonacci/Coastal/legacy runtime evidence, limitations and future opportunities. |
| [`dynamic_hydrological_landscapes.tex`](dynamic_hydrological_landscapes.tex) | **Implementation report (29 December 2026):** Phase 13 dynamic hydrological landscapes and river evolution: repository audit and missing Phase 7 note, deterministic dynamic river network/hydraulic geometry, seeded curvature/resistance-driven meander migration/cutoffs/oxbows/point bars/bank erosion, floodplain BFS/levees/soil/history, conserved grain-sorted sediment/provenance and delegated `ErosionField` accounting, base-level incision/waterfall retreat, lake water balance/filling/shoreline/status, chamfer groundwater/wetlands, delta lobes/distributaries/coastal redistribution/sea-level sensitivity, geological/ecological/SDF integration, numerical stability, CPU/GPU responsibilities, benchmark/maps/Maximum-quality Classic/Fibonacci/Coastal/legacy runtime evidence, 178-check suite/regressions, limitations and future work. |
| [`persistent_living_worlds.tex`](persistent_living_worlds.tex) | **Implementation report (29 December 2026):** Phase 14 persistent living worlds and long-term ecological evolution: repository audit and missing Phase 7 note, persistent state model with immutable species life-history traits, individual trees/shrubs + aggregate cohorts, nonlinear growth/stress and 3×3 competition, deterministic wind/animal/gravity/water seed dispersal and recruitment, mortality/deadwood/litter/decomposition/nutrient recycling, emergent structural succession, climate forcing and common disturbance interface, hierarchical detailed/cohort/statistical transitions and macro cadence, immutable render snapshot consumed by existing tree/grass/SDF placement with no new renderer/GPU resources, Open World/World Genesis Stage G/widget/MyApp integration, versioned identity-validated serialization/checkpoints/replay/regional refresh/thread-independence, CPU benchmark/scaling/queries, 12-channel maps, Maximum-quality Classic/Fibonacci/legacy runtime and disabled-parity evidence, 149-check suite/regressions, limitations and future work. |
| [`wildlife_ecosystem_simulation.tex`](wildlife_ecosystem_simulation.tex) | **Implementation report (29 December 2026):** Phase 15 persistent wildlife and animal ecosystem simulation: audit and missing Phase 7 note, Vulkan-free `WildlifeWorld`/data-driven 13-profile catalogue/config/state/needs/22 deterministic behaviors/terrain-aware movement/social groups/predator-prey/defence/scavenging/bounded ecological feeding/seed/pollination/nutrient/rooting impacts/reproduction/carrying regulation/migration/region transfers/hierarchy/climate/disturbance/serialization/checkpoints/replay, immutable render snapshot + CPU `WildlifeRenderer` batching/LOD/frustum/pose cache into shared dynamic-SDF bodies, Open World/World Genesis Stage G/legacy/widget/MyApp integration, 197-check suite/regressions, CPU benchmark/scaling, 12-channel maps, Maximum-quality Classic/Fibonacci/legacy runtime and disabled-parity evidence, limitations and future work. |
| [`insect_ecology_pollination_soil_networks.tex`](insect_ecology_pollination_soil_networks.tex) | **Implementation report (29 December 2026):** Phase 16 insect, pollination, soil-organism and mycorrhizal-network ecology: audit and missing Phase 7 note, data-driven 18-profile/12-category invertebrate catalogue, individual/colony/spatial-population/soil-field/fungal-network representations, flowering/pollination traits and strategy gating in `EcosystemSpeciesProfile`/`EcologicalWorld`, flower resources/visitation/pollen carry/pollination service, deterministic insect/colony/population behaviours, bounded herbivory/decomposition/mineralization/organic carbon, local mycorrhizal graph connectivity/exchange proxies (no signalling claims), wildlife food-web provider, climate/disturbance response, hierarchy/persistence/serialization/checkpoints/replay, immutable snapshot + CPU `InsectRenderer` into shared dynamic-SDF bodies, Open World/World Genesis Stage G/legacy/widget/MyApp integration, 126-check suite and pollinator-removal scenario, CPU benchmark/scaling, 14-channel maps, Maximum-quality Classic/Fibonacci/legacy runtime and disabled-parity evidence, limitations and future work. |
| [`advanced_ecosystems_emergent_biomes.tex`](advanced_ecosystems_emergent_biomes.tex) | **Implementation report (29 December 2026):** Phase 10 advanced ecosystems, ecological niches and emergent biomes over existing environmental/climate/hydrology/erosion/vegetation systems: audit and missing Phase 7 note; Vulkan-free deterministic CPU `EcosystemField` with 12-profile species catalogue, nine presets, continuous niches, damped local competition/succession, lightweight deterministic disturbance/recovery (optional fire mortality mode only), vertical forest structure/canopy/understory/forest floor, bounded staged one-way root/soil feedback, continuous nine-biome weights, analytic seasonal/climate query without rebake or forest regeneration, incremental region rebuild; existing tree density/spacing/generation/species-profile and grass/SDF placement integration with default-off parity; Open World settings/codec/load order/widget controls and 12-channel CPU debug preview/offline maps for both generators; 312-check CPU suite and regressions; resolution/preset/query/Open World benchmark JSON; Maximum-quality runtime evidence (disabled/Temperate/Grassland/Alpine/Fibonacci, validation-clean, host-dependent 1280x720 timings); honest limitations and future opportunities. |
| [`physical_atmosphere_sky_volumetrics.tex`](physical_atmosphere_sky_volumetrics.tex) | **Implementation report (28 December 2026):** Phase 9 physically based atmosphere, sky and volumetric weather: existing renderer audit; spherical Rayleigh/Mie/ozone scattering and bounded multiple-scattering approximation; CPU-baked 64x32 transmittance and 32x24x24 sky-view RGBA32F LUTs (bindings 49/50) plus 64x64 climate fog map (post binding 44); 1280 B `SkyUniform` extension; four-tier `Low/Medium/High/Ultra` profile; physical sky/sun disc in on-screen and equirect passes; clouds/quality/shadow updates and surface water/foliage/tree/dynamic/SDF/grass cloud-shadow/lighting integration; bounded terrain-aware local/valley fog; perspective-correct depth-layered rain/snow; Open World live controls and debug modes 168–171; 92-check CPU suite, CPU benchmark, Maximum-quality visual/validation captures, GPU timing matrix, known limitations and future opportunities. |
| [`open_world_fibonacci_terrain.tex`](open_world_fibonacci_terrain.tex) | **Design/implementation report (19 December 2026):** existing Open World fBM/capped-cylinder/water/forest architecture, Fibonacci Curves mathematical design (Golden Angle map distribution, Fibonacci hierarchy, recursive branches, spatial bins, ridge/valley profiles), shared conservative column-grid SDF, per-tab UI/regeneration ownership, measured CPU benchmark/test results and acceptance checklist. |
| [`vkweather_climate_profiles.tex`](vkweather_climate_profiles.tex) | **Weather climate system report (21 December 2026 snapshot):** `.vkweather` v1 document schema/validation/hash/atomic persistence, the 19-profile built-in global climate library (`assets/weather/`), deterministic monthly/seasonal/daily/event simulation with scene-owned 24-minute day duration and independent speed, NOAA-style astronomical sun/moon daylight model, climate-aware aurora suitability/activity using the five existing GPU types, WeatherWidget climate/simulation/aurora controls, GPU post-process precipitation/lightning overlay, `.vkscene` weather references/portable export and binary `.scene` V1–V8 migration, plus test counts and Maximum-mode verification results. |
| [`football_stadium_complex.tex`](football_stadium_complex.tex) | **Implementation report (29 December 2026):** complete football stadium complex expansion: interior concourse/public facilities/ticket office/cafeteria/back-of-house/VIP hospitality, accessible vertical circulation and three lifts, continuous rainbow seat shading (6,000 real + 6,000 impostors, unchanged placement hash), 640 m forest/roads/700+ empty parking/lighting site plan, reusable geometry-backed architecture connectivity/accessibility/site validation (512 checks, 0 issues, 122 edges, 59 routes, 52 signs, 20 lighting zones), CPU tests including 98-check scene and 91-check human-walk compatibility, 50 fixed cameras × day/night (100) Maximum renders (ACES tone mapping; flat/baked-procedural compatibility path due RADV procedural-shade compiler crash), fresh capture-session telemetry/per-view timing comparison, acceptance checklist and limitations. |
| [`football_stadium_scene.tex`](football_stadium_scene.tex) | **Stadium scene report (21 December 2026 snapshot):** data-driven procedural SDF/octree football stadium whose complete scene program (`src/world/scenes/program/` + `src/core/expr/`) lives in `assets/scenes/football-stadium.vkscene` (8 embedded composite brush graphs, 27 functions, 31 materials, 36 constants, 1,596 stamps, `graphicsPolicy`), reusable stadium SDF fields, generic SDF-model impostor atlas baker, named id-25 Seats layer with 6,620 real SDF seats + 6,620 impostor instances sharing one 19,922,944-byte atlas at 15 m near hand-off, independent spring environment, four-second spring flyby (`assets/animations/football_stadium_spring_flyby.vkanim`/`output/animations/football_stadium_spring_flyby.mp4`; overlay layers cleared for the clean export), CPU test counts (168/50/176/299, 0 failures), Maximum-quality render measurements and validation results. The report is dated evidence; the handbook and current specs are authoritative for the final program architecture. |
| [`rendering_optimization_2026-12-19.tex`](rendering_optimization_2026-12-19.tex) | **Rendering optimization report (19 December 2026):** source-verified octree raymarch/frame-pass audit, runtime-switchable exact traversal and shading optimizations, pinned-depth miss rejection, cloud/sky-probe and telemetry changes, rejected/deferred alternatives, validation results and before/after Release measurements (with host-contention caveats). |
| [`performance.md`](performance.md) | Iteration-3 performance audit archive, **reusable performance report template**, section contract, evidence rules and severity rubric. |
| [`performance.tex`](performance.tex) | Consolidated CPU/GPU performance audit: steady matrix, load/first-interactive budgets, callgrind/RenderDoc evidence, T1–T13 repair register and final classification. |
| [`performance_report.tex`](performance_report.tex) | Rendering performance report: techniques/effects inventory, measured Minimal/Maximum budgets, split trace/shade/water architecture, visibility overhead and exact culling/occlusion plan. |
| [`dead_code_01.tex`](dead_code_01.tex) | Baseline dead-code audit (commit `6ba38f1`): uncalled methods, vestigial state, orphan files and duplicated blocks. |
| [`dead_code_02.tex`](dead_code_02.tex) | Residual dead-code sweep after report 01: remaining methods, whole units, inline accessors and dead feature paths. |
| [`dead_code_03.tex`](dead_code_03.tex) | Whole-unit deletions, dormant raster/culling paths, unused shader families and include-graph cleanup. |
| [`renderdoc/README.md`](renderdoc/README.md) | RenderDoc-assisted performance investigations index; reports, committed capture/table inputs, figures and reproducible parsers. |

### RenderDoc reports

| Path | Report |
|---|---|
| [`renderdoc/renderdoc_analysis.tex`](renderdoc/renderdoc_analysis.tex) | Octree SDF raymarcher RenderDoc capture investigation and recommendations R1–R5. |
| [`renderdoc/mainscene_loader_rendering.tex`](renderdoc/mainscene_loader_rendering.tex) | Main scene loader and rendering audit: loader phases, tree workers, table publish, shadow budget and frame budget. |
| [`renderdoc/scene_forest_performance.tex`](renderdoc/scene_forest_performance.tex) | Scene forest performance and RenderDoc audit for Main, Lisbon, Madeira and Test. |
| [`renderdoc/performance_iteration4.tex`](renderdoc/performance_iteration4.tex) | RenderDoc + callgrind iteration 4 with `iteration4_callgrind.tex`, actionable companion `iteration4_plan.md`, tables and figures. |
| [`renderdoc/procedural_testshape_slowdown.md`](renderdoc/procedural_testshape_slowdown.md) / [`.tex`](renderdoc/procedural_testshape_slowdown.tex) | Procedural-material TestShape slowdown investigation: loaded vs procedural capture pair, SPIR-V growth, A/B evidence and resolution. |

The RenderDoc folder also keeps its committed report inputs:
`renderdoc/data/` (capture/table extracts), `renderdoc/figures/` (report
figures and screenshots) and `renderdoc/tools/` (reproducible parsers, chart
generators and capture helpers). Raw `.rdc` captures, XML exports and transient
logs stay outside the repository under `logs/` or the tuning host.

## Report specifications

Reports use the same evidence and writing specifications defined for the
performance investigations (the full template is in
[`performance.md`](performance.md#template-for-a-performance-report)):

### Evidence classes

| Tag | Meaning |
|---|---|
| `[M]` | Measured: engine timestamp, phase timer, GPU query or benchmark log line. |
| `[C]` | RenderDoc capture / XML export or decoded capture statistic. |
| `[D]` | Decoded shipped debug view or diagnostic image. |
| `[S]` | Static source, Git, shader bytecode/SPIR-V or build observation. |
| `[E]` | Estimate with the arithmetic/assumptions stated; never presented as measured. |

### Required report contract

1. **Claim, then evidence.** State build flags, command, host/device, clean vs
   loaded host state and exact capture/hash gate. Every headline number must
   appear in a measured-budget table with its source (`file:line` or log line).
2. **Measured vs inferred.** Mark estimates as estimates; report counts and
   shares as portable and wall times as host-dependent. Keep clean and
   variance runs distinct.
3. **Counts before adjectives.** Put the count, denominator and source in a
   table before using it in prose.
4. **Issues have a full record.** Evidence, measured cost, mechanism, minimal
   fix, expected effect and validation clause; use the issue IDs and severity
   rubric in `performance.md` (Critical/High/Medium/Low).
5. **Historical snapshots stay dated.** Do not rewrite a historical report to
   pretend a retired mechanism is current; add a dated follow-up or note.
   Reports reference retired files only as history — the handbook and current
   source/tests are authoritative for live behaviour.
6. **Reproducible build.** Keep LaTeX sources, Markdown companions, data and
   figures committed; build PDFs and intermediates under `logs/reports/` (never
   beside the sources). Verify compilation and references before committing.

The performance template file skeleton, section contract, evidence rules and
severity rubric live in
[`performance.md`](performance.md#template-for-a-performance-report). The
RenderDoc reports additionally follow `[M]/[C]/[D]/[S]/[E]` evidence labels and
keep capture-derived tables/figure inputs under `renderdoc/`.

### Building report PDFs

Build from the report's directory so relative `\input`/`\includegraphics`
paths resolve; send all outputs to `logs/reports/` (the Fibonacci report uses
`logs/reports/fibonacci/`):

```sh
# Top-level reports (performance, performance_report, dead_code_*), from repo root
cd docs/reports
mkdir -p ../../logs/reports/performance
pdflatex -interaction=nonstopmode -halt-on-error \
    -output-directory=../../logs/reports/performance performance.tex
pdflatex -interaction=nonstopmode -halt-on-error \
    -output-directory=../../logs/reports/performance performance.tex

# RenderDoc reports, from repo root
cd docs/reports/renderdoc
mkdir -p ../../../logs/reports/renderdoc
pdflatex -interaction=nonstopmode -halt-on-error \
    -output-directory=../../../logs/reports/renderdoc performance_iteration4.tex
```

Run `pdflatex` twice for references/tables and check the log for undefined
references or layout errors. `logs/` is git-ignored.

## Maintenance rules

- The handbook in [`../handbook/`](../handbook/README.md) is the definitive
  current synthesis; update it and the owning folder `README.md`/`API.md` for
  code changes. Reports in this folder are archival evidence, linked from the
  handbook only with their date/scope caveat.
- New performance/RenderDoc/dead-code reports follow the template and evidence
  rules above and are indexed here. Keep report IDs/titles stable and date the
  snapshot; do not leave contradictory current claims in the handbook.
- Keep report inputs (data tables, figures, helper scripts) with the report
  that owns them; large captures, raw logs and generated PDFs stay out of git.
- Documentation build rules are in [`../../AGENTS.md`](../../AGENTS.md); build
  the handbook with `make docs` (see [`../handbook/README.md`](../handbook/README.md)).


## Football Stadium procedural material task reports (30 December 2026)

The eight task reports below are archived in this folder with their PDFs built
under `logs/reports/stadium-procedural-materials/` (never beside sources).
Each report carries the required author block
`Henrique Lopes Rocha` / `https://hdlopesrocha.github.io/` and PDF author
metadata:

| Source | Scope |
|---|---|
| `../stadium_procedural_materials_reconstruction.tex` | Task 01 complete stadium procedural material reconstruction audit/profiles/rendering/validation. |
| `football_stadium_material_assignments.tex` | Task 02 assignment audit + 54-profile mapping and active-base set. |
| `football_stadium_texture_coordinate_continuity.tex` | Task 03 area-preserving world coordinate scale, table clamps and continuity validation. |
| `football_stadium_material_visual_refinement.tex` | Task 04 photorealistic material reconstruction and physical scale. |
| `football_stadium_procedural_weathering.tex` | Task 05 geometry-aware procedural weathering and packed scene controls. |
| `football_stadium_microgeometry.tex` | Task 06 material-specific band-limited microgeometry. |
| `football_stadium_realistic_lighting.tex` | Task 07 floodlight spot metadata, night/day balance and PBR response. |
| `football_stadium_advanced_reflections.tex` | Task 08 energy-bounded roughness-aware reflections and documented reflection/refraction source limits. |
