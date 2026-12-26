# `docs/`

Documentation for the Vulkan Engine. It has three complementary documentation
areas plus committed README media:

1. **The definitive handbook** in [`handbook/`](handbook/README.md) — a
   structured, figure-rich, multi-file LaTeX book covering every subsystem,
   technique, module, component, algorithm and design decision. Build it with
   `make docs`; the PDF and LaTeX intermediates are written to
   `logs/handbook/`.
2. **Project specifications** in [`specs/`](specs/) — Markdown design and
   feature specifications plus the per-folder `README.md`/`API.md` files
   throughout the source tree.
3. **Historical report archive** in [`reports/`](reports/README.md) — preserved
   performance, RenderDoc and dead-code reports with their data, figures and
   reusable report specifications/template. They are dated engineering
   evidence, not current truth; the handbook and source/tests are authoritative
   for live behaviour. Retired or rejected mechanisms are recorded as decision
   records in the handbook.
4. **README demo media** in [`media/`](media/README.md) — committed landing-page
   animations (GIF) with their source and regeneration commands; tracked
   `.vkanim` projects live under `assets/animations/` (referencing
   `assets/scenes/*.vkscene`) while full-quality MP4 exports remain under
   `output/animations/`.

## Handbook

| Entry | Purpose |
|---|---|
| [`handbook/README.md`](handbook/README.md) | Handbook file map, build instructions, figure/data provenance and maintenance rules. |
| [`handbook/main.tex`](handbook/main.tex) | Book entry point: parts, chapters, front matter and appendices. |
| [`handbook/styles/preamble.tex`](handbook/styles/preamble.tex) | Shared macros, callout boxes, listings and TikZ styles. |
| [`handbook/figures/README.md`](handbook/figures/README.md) | TikZ, generated chart and AI concept-art inventory. |
| [`handbook/tools/generate_charts.py`](handbook/tools/generate_charts.py) | Deterministic chart and Graphviz diagram generator. |
| `handbook/chapters/foundations/` | Overview, architecture, build conventions, mathematical foundations. |
| `handbook/chapters/runtime/` | Vulkan runtime, pipeline management, renderer/frame passes. |
| `handbook/chapters/geometry/` | SDF library/text, octree/meshing, raymarcher, displacement, ray visibility/transport. |
| `handbook/chapters/materials/` | Procedural 3D materials, SDF graph/Lab, surface mapping, mixing/shading, SVSO. |
| `handbook/chapters/world/` | Scenes/worlds, weather/sky/atmosphere/Moon/lighting, water/droplets, vegetation/trees/foliage, services/media. |
| `handbook/chapters/quality/` | Agent server/input/UI, validation/testing, performance method/measurements, decision register. |
| `handbook/appendices/` | Module map, runtime controls, debug catalogue, glossary, figure provenance, references. |

## Reports archive

| Entry | Purpose |
|---|---|
| [`animation_graph_editor_architecture.tex`](animation_graph_editor_architecture.tex) | Animation Graph Editor technical architecture report: repository audit, graph mapping over authoritative `.vkanim`/command registry, edge semantics, brush lifecycle, sequence/track/keyframe representation, timeline interaction, persistence/unknown-field preservation, undo/redo, validation, render/GET-video integration, frontend architecture and testing strategy. |
| [`animation_graph_editor_implementation.tex`](animation_graph_editor_implementation.tex) | Animation Graph Editor implementation report: files created/modified, implemented architecture and features, CPU/JS/GPU verification results, Maximum-quality browser render + video retrieval evidence, known limitations and remaining work. |
| [`animation_matrix_sphere.tex`](animation_matrix_sphere.tex) | Matrix Digital Rain Sphere cinematic architecture report: pure analytic SDF sphere, translucent emissive shell, deterministic 3D world-vertical glyph rain with shared bitmap masks, green local illumination and alpha-tested glyph shadow maps, sphere-sourced lens flare integrated in `PostProcessRenderer`, Animation Studio property/tracks/project serialization, deterministic offline rendering, tests and acceptance criteria. |
| [`animation_studio.tex`](animation_studio.tex) | Animation Studio architecture and implementation report: deterministic clock, animation data model/timeline, spline camera, Vulkan offline capture, FFmpeg/image-sequence export, temporal sampling, color management, wireless audio sync/multi-sequence design, tests, limitations and measurements. |
| [`sdf_surface_effects_and_raymarch.tex`](sdf_surface_effects_and_raymarch.tex) | GPU SDF Surface Effects System architecture and implementation report: material evaluation audit, primary/secondary raymarch field consistency, SurfaceEffectStack/GPU sidecar layout, masks, effect library, PBR composition, geometric field integration, GI/transparent continuation fix, editor/presets, lab scene, debug views, serialization, tests and measurements. |
| [`sdf_wall_destruction.tex`](sdf_wall_destruction.tex) | SDF rigid-body physics, Voronoi SDF brick-wall destruction and deterministic four-second animation report: physics service and contact solver, SDF mass/inertia and fracture, dynamic SDF renderer layer, Animation Studio integration, measured performance, tests, delivered MP4 and limitations. |
| [`brick_destruction_lighting_and_masonry.tex`](brick_destruction_lighting_and_masonry.tex) | Cinematic brick destruction lighting and individual-brick masonry collapse report: upgraded Voronoi film lights/AO/dust/ACES presentation, independent running-bond individual-brick Simulation B (bricks, mortar/support graph, progressive collapse, rigid-body physics, deterministic checkpointing), Animation Studio presets/tracks, tests and limitations. |
| [`human_anatomy_multilayer.tex`](human_anatomy_multilayer.tex) | Advanced multilayer human anatomy system report: 133-bone skeleton, 36 regions, 15 tissue layers, individual muscles/tendons/fascia/fat/skin/face/hands/feet systems, layered grouped SDF deformation, material shading styles, editor visualization modes and validation cameras, animation channels, tests and honest biomechanical limits. |
| [`tree_lab_botanical_evolution.tex`](tree_lab_botanical_evolution.tex) | Tree Lab botanical evolution report: 30 species entries (27 botanical + 3 generic, including Madeira/tropical banana and laurisilva species), five non-uniform age stages, root/trunk/bark/branch/crown/foliage/flowers/fruits/seasons, deterministic variation, complete `.vkmodel` export with LOD and metadata, 150-entry validation library assets, `tree-lab-validation` scene and tests. |
| [`dynamic_materials_true_displacement.tex`](dynamic_materials_true_displacement.tex) | Procedural materials true-SDF displacement report: continuous 3D coordinates, positive/negative multi-scale displacement, conservative Lipschitz bounds/stepping, final-field central-difference normals, categorized per-material GLSL library (14 categories, 161 material files), recipes/appearance/emission, UI, tests, benchmarks and limitations. |
| [`water_rendering_overhaul.tex`](water_rendering_overhaul.tex) | Water rendering overhaul report: 14 environment profiles and sub-profiles, four-band spectral Gerstner waves, shoreline shoaling/refraction/breaking/run-up/backwash, displaced water-surface ray re-intersection and matching normals, depth/turbidity optics and caustics, coherent foam/whitewater, flow/waterfall behavior, weather/rain/wind integration, expanded Water widget, water-environments validation scene, tests and limits. |
| [`animation_lab_command_architecture.tex`](animation_lab_command_architecture.tex) | Command-driven Animation Lab architecture and implementation report: five separated layers (Scene Recipe, Command Log, Animation Tracks, Simulation Timeline, Render Configuration), first-class serializable commands/registry/runtime, stable-id complete-snapshot brush commands, deterministic replay/seek/checkpoints, `.vkanim` v2/v1 migration and asset export, UI/offline integration, tests and verification. |
| [`reports/README.md`](reports/README.md) | Archive index, evidence-class specification and report-template/build rules. |
| [`surface_water_thunderstorm.tex`](surface_water_thunderstorm.tex) | Technical report and architecture contract for dynamic thunderstorms, GPU-driven rain and SDF collision, sparse slope-aware surface-water accumulation/runoff, puddles, wet materials, ripples, lightning/thunder and chunk/LOD-independent validation (with implemented status, validation and measured performance). |
| [`reports/vkweather_climate_profiles.tex`](reports/vkweather_climate_profiles.tex) | `.vkweather` climate system report: document schema/library, 19 profiles, deterministic climate/clock/solar/aurora model, WeatherWidget integration, GPU precipitation/lightning and compatibility/testing evidence. |
| [`reports/open_world_fibonacci_terrain.tex`](reports/open_world_fibonacci_terrain.tex) | Open World Fibonacci Curves terrain design/implementation report (existing architecture, Golden Angle/Fibonacci curve mathematics, shared SDF, UI/regeneration, tests and measured CPU benchmark). |
| [`reports/performance.md`](reports/performance.md) | Iteration-3 performance audit archive, reusable performance report template, evidence rules and severity rubric. |
| [`reports/performance.tex`](reports/performance.tex) | Consolidated CPU/GPU performance audit and T1–T13 remediation register. |
| [`reports/performance_report.tex`](reports/performance_report.tex) | Rendering performance report: techniques inventory, measured budgets and ray-marcher culling/occlusion plan. |
| [`reports/dead_code_01.tex`](reports/dead_code_01.tex), [`dead_code_02.tex`](reports/dead_code_02.tex), [`dead_code_03.tex`](reports/dead_code_03.tex) | Dead-code audits at three snapshots. |
| [`reports/renderdoc/README.md`](reports/renderdoc/README.md) | RenderDoc investigations, capture/table inputs, figures and reproducible tools. |

## Specifications

All project specification notes live under [`specs/`](specs/).

| File | Purpose |
|---|---|
| [`specs/agent-api.md`](specs/agent-api.md) | HTTP endpoints and WebSocket JSON commands for the agent control API, including frame capture, scene edits, camera, layers and brush. |
| [`specs/blender_export.md`](specs/blender_export.md) | Octree export to `.glb`/`.blend` and the Blender material setup that mirrors the solid renderer (static, undisplaced export limitations). |
| [`specs/celestial-sky.md`](specs/celestial-sky.md) | Real Milky Way photograph, physically lit Moon, Moon Illusion/refraction/halo, Moonlight, equirect probe and headless Moon overrides. |
| [`specs/coding-rules.md`](specs/coding-rules.md) | Project-wide C++ organisation rules: one public type per header, matching `.cpp`, include discipline, explicit dependencies, documentation and incremental migration (`src/world/weather/` is the reference folder). |
| [`specs/widgets-and-menus.md`](specs/widgets-and-menus.md) | Standardized widget base/categories, categorized Panels/menu submenus, tab-free section selectors and complete input helpers. |
| [`specs/scene-document.md`](specs/scene-document.md) | `.vkscene` v1 scene document format and built-in `assets/scenes/` library (32 scenes): recipe identity/bounds/configuration, presentation, camera, lights, dynamic layer declarations, objects, assets, validation/forbidden state, deterministic serialization/content hash, portable export, `sceneConfiguration.program` schema/execution/`graphicsPolicy`, `pitchGrass`/`riverPaint`/texture-scale configuration, builder/object usage, validation and legacy binary `.scene` relationship. |
| [`specs/settings-document.md`](specs/settings-document.md) | `.vksettings` v1 complete application settings document: directories/defaults, complete runtime `Settings` schema, Minimal/Maximum graphics profiles, discovery/env overrides, validation/determinism/atomic persistence and Settings-panel save/reload. |
| [`specs/model-document.md`](specs/model-document.md) | `.vkmodel` v1 landmark model documents: dimensions/bounds/materials/operations/impostor solids, primitives, local-frame stamping, discovery/validation and Lisbon placement references. |
| [`specs/animation-graph-editor.md`](specs/animation-graph-editor.md) | Animation Graph Editor workspace contract: server `animation.*` WebSocket commands and `GET /animation/video`, node/edge kinds and semantics, brush lifecycle, organization/timeline editing, presentation-only layout metadata, transactional history, engine validation and render-client video gating. |
| [`specs/animation-export-resume.md`](specs/animation-export-resume.md) | Crash-safe resumable Animation Studio exports: manifest v2 identity/checksums/per-frame validation, automatic resume detection, Animation Studio Resume/Restart UI, cancellation preservation, two-stage MP4 interruption and MP4-only re-encoding, deterministic pre-roll reconstruction, batch recovery and automated tests. |
| [`specs/animation-project.md`](specs/animation-project.md) | Command-driven Animation Lab `.vkanim` v2 project contract: Scene Recipe, Command Log, property tracks/extrapolation/constraints, deterministic fixed-step Simulation Timeline, Render Configuration, asset manifest referenced/portable modes, v1 migration, brush command snapshots, checkpoints and test/acceptance coverage. |
| [`specs/commands-and-events.md`](specs/commands-and-events.md) | Command-driven application architecture: CommandManager, CommandRouter, command/event catalogs and subscribed event flow. |
| [`specs/composite_brush.md`](specs/composite_brush.md) | Recursive composite SDF brushes: CPU composition model, CPU→GPU compilation, flattened instruction execution, caching, serialization, generic `BrushEntryJson` snapshots and document-supplied program brushes (Football Stadium embeds its eight graphs; no C++ catalog). |
| [`specs/foliage.md`](specs/foliage.md) | Instanced leaf-card foliage: shared templates/cards, runtime tiers, wind, impostor hand-off, atlas and editor. |
| [`specs/foliage_variations.md`](specs/foliage_variations.md) | Foliage parameters, presets and distance functions layered on procedural trees. |
| [`specs/lisbon.md`](specs/lisbon.md) | Real-world Lisbon satellite scene: EU-DEM/GDAL pipeline, OSM woodland/lakes/rivers, five landmark SDF layers, scene-local forest. |
| [`specs/madeira.md`](specs/madeira.md) | Madeira archipelago scene: three Copernicus GLO-30 DSM tiles, runtime GDAL VRT/warp, OSM woodland scatter, painted downhill river corridors and Atlantic water. |
| [`specs/madeira-river-cinematic.md`](specs/madeira-river-cinematic.md) | Madeira river cinematic scene, tropical foreground vegetation layers and 8 s Animation Studio project/autotest contract over the real Ribeira da Janela projection. |
| [`specs/material_mixing.md`](specs/material_mixing.md) | Hierarchical two-level Material Groups/Terrain Group Mixers and their vegetation coupling; data model, shader flow, debug views, measurements and limits. |
| [`specs/plants.md`](specs/plants.md) | Desert plant system: Fibonacci cactus/agave/yucca/sunflower models, Desert biome loader, plant layers, shared models, cards and impostors. |
| [`specs/open_world_terrain.md`](specs/open_world_terrain.md) | Open World terrain contract: Classic fBM / Fibonacci Curves selection, independent parameters, shared height/SDF pipeline, per-tab settings, Open World-only UI and deferred regeneration. |
| [`specs/procedural_materials.md`](specs/procedural_materials.md) | GPU procedural 3D SDF materials: four-component field, Union/Intersection/SurfaceShift, continuous coordinates, true positive/negative displacement and Lipschitz bounds, 113 source profiles expanded to 14 category folders/161 material files with 112 recipes, wetness, profile packing, brush MSB, generator, cache, UI and limitations. |
| [`specs/human-anatomy-validation.md`](specs/human-anatomy-validation.md) | Multilayer human anatomy walking animation and validation workflow: 150-track `HumanWalkAnimation`, shared `CharacterPropertyChannels`, `human-anatomy-validation` scene metadata, clean one-frame-per-view PNG validation project/autotest, env hooks and CPU tests. |
| [`specs/procedural_sdf_studio.md`](specs/procedural_sdf_studio.md) | Procedural SDF Texture Studio: audit data, 113 graph definitions, 57 node ops, per-node materials, graph tables, authoring/reuse UI, presets, validation. |
| [`specs/procedural_texture_analysis.md`](specs/procedural_texture_analysis.md) | Measured analysis of the 113 loaded five-map texture packs (palettes, height/normal/occlusion/roughness metrics, technique suggestions, wetness targets). |
| [`specs/procedural_texture_lab.md`](specs/procedural_texture_lab.md) | Procedural Texture Lab scene: independent document, GPU composition table, weighted multi-entry relief/shading evaluator, distribution/noise styles, studio UI, presets, profiling and validation. |
| [`specs/surface_water_thunderstorm.md`](specs/surface_water_thunderstorm.md) | Thunderstorm/GPU-rain/lightning/thunder and sparse world-space surface-water runtime contract: live weather blocks + transitions, headless overrides, GPU SSBO/descriptor layout, compute passes, shading/wetness hooks, test scene, validation and profiling. |
| [`specs/surface_effects.md`](specs/surface_effects.md) | GPU SDF Surface Effects System contract: layer/stack model, set-0 sidecar bindings 47/48, visual vs geometric execution invariants, unified field integration and ray consistency, editor/presets, lab scene, debug views, `.scene` V8 persistence and verification hooks. |
| [`specs/sdf_compression.md`](specs/sdf_compression.md) | Adaptive SDF octree compression integration contract: per-scene config, scene bundle V7, Blender sidecar v2/import, UI, tests and GPU integration limits. |
| [`advanced_sdf_compression.tex`](advanced_sdf_compression.tex) | Full technical report for the adaptive multi-representation SDF compression architecture, algorithms, mathematical error control, GPU layout, serialization, tests and measured CPU benchmark. |
| [`human_character_studio.tex`](human_character_studio.tex) | Complete Human Character Studio architecture report: existing engine assessment, complete anatomical hierarchy, shared geometry templates and global deduplication, spatial instance ray marching, SDF conservative bounds, skeleton/joints/spine, muscles/soft tissue/skin, facial/eye/mouth/hand/foot/hair anatomy, editor UI, Animation Studio integration, serialization, GPU lifecycle, LOD, tests, roadmap and risks. Includes an initial-vertical-slice implementation status section. |
| [`volumetric_sunlight.tex`](volumetric_sunlight.tex) | Shadow-aware volumetric sunlight and crepuscular-ray technical specification: existing rendering/shadow architecture, implemented pass and GPU resources, Rayleigh/Mie/HG phase and Beer-Lambert integration, SDF/cloud shadow sampling, temporal reprojection/disocclusion, post-composite integration, performance, presets/UI/debug views, implementation phases and scene validation matrix. |
| [`specs/procedural_tree.md`](specs/procedural_tree.md) | Space-colonization tree archetypes stamped into the scene octree as branch SDF geometry. |
| [`specs/procedural_tree_framework.tex`](specs/procedural_tree_framework.tex) | Preliminary architectural study for the composable, species-driven procedural tree framework: baseline pipeline, species/distribution/growth/foliage design and implementation phases. |
| [`specs/procedural_tree_framework_implementation.tex`](specs/procedural_tree_framework_implementation.tex) | Implementation report for the species-driven procedural tree framework: built interfaces, environment/growth/foliage features, tests and request-change notes. |
| [`specs/raymarch-displacement.md`](specs/raymarch-displacement.md) | True raymarched displacement folded into the octree field, secondary patterns, CSG/shell composition, normals and conservative bounds. |
| [`specs/scene-lighting.md`](specs/scene-lighting.md) | Scene-owned light collections and weather architecture: directional/point shading, finite SDF shadows, Lighting Test scene, serialization and validation. |
| [`specs/scene-windows.md`](specs/scene-windows.md) | Tiled multi-scene workspace and the scene tab bar controls. |
| [`specs/secondary_sdf_blending.md`](specs/secondary_sdf_blending.md), [`specs/secondary_sdf_primitives.md`](specs/secondary_sdf_primitives.md) | GPU-only secondary SDF relief primitives and smooth source-to-target blending. |
| [`specs/surface_texture_mapping.md`](specs/surface_texture_mapping.md) | Per-material mapping selector and algorithms: Triplanar, SDF Surface-Following (implicit log maps, parallel transport, geodesic seed graph), Smoothed Geodesic Splines (radial charts, holonomy, cubic splines), caches, debug views and tests. |
| [`specs/text-sdf.md`](specs/text-sdf.md) | Font-to-SDF 3D text: FreeType outlines, HarfBuzz shaping, per-glyph R16 SDFs, extrusion, bounds, cache/atlas and GPU/CPU integration. |
| [`specs/ui-theme.md`](specs/ui-theme.md) | Futuristic/classic editor themes, palette, default selection and runtime switch. |
| [`specs/videos.md`](specs/videos.md) | Video texture array, three-layer upload ring, on-demand decode, derived roughness/bump path, video materials, pass gating and playback. |
| [`specs/virtual_sdf_octree.md`](specs/virtual_sdf_octree.md) | Experimental Shared Virtual SDF Octree (SVSO): conservative intervals, local traversal, shared GPU cache, private pipeline layout, controls, debug views, instrumentation, measurements and no-net-win limitations. |
| [`specs/water_droplets.md`](specs/water_droplets.md) | GPU water-droplet particle simulation and ray-marched rendering. |
| [`specs/weather.md`](specs/weather.md) | Weather/season/time-of-day model: season palettes, weather presets, dynamic ground snow, dust, aurora, sky/cloud/atmosphere/water/wind coupling and Weather widget tabs. |
| [`specs/weather-document.md`](specs/weather-document.md) | `.vkweather` v1 climate document format and built-in 19-profile library: metadata/Köppen–Geiger classification, 12-month climatology, custom seasonal phases and full `weather::State` palettes, weather distributions/events, ordered daily cycle, astronomy/daylight, climate-aware aurora, library resolution and `.vkscene` `weatherProfile`/`weatherSimulation` references, portable export and binary migration. |

## Notes

- The handbook is the definitive active LaTeX documentation. Its sources are
  committed; PDFs and LaTeX intermediates are build outputs under
  `logs/handbook/` (ignored). Curated handbook figures under
  `docs/handbook/figures/{charts,generated}/` are committed report inputs, like
  the theme data assets; runtime captures/logs belong under `logs/<task>/`.
- Historical report sources and their committed data/figures live under
  `docs/reports/`; build their PDFs under `logs/reports/`. Follow the report
  specification/template in `docs/reports/README.md` and
  `docs/reports/performance.md`; do not treat historical snapshots as current
  behaviour or copy their stale claims into the handbook.
- Every code folder's `README.md` is the file map and folder overview; every
  code folder's `API.md` carries signature-level contracts. Update them with
  changes, together with the matching handbook chapter and figure references.
- `make docs` regenerates deterministic charts and builds
  `logs/handbook/main.pdf`. `make docs-figures` regenerates only the charts and
  Graphviz diagrams. `make docs-clean` removes the build output directory.
