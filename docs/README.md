# `docs/`

Design notes, technical reports and supporting evidence for the engine. Topic documents are Markdown; the long-form investigations are LaTeX sources with locally built PDFs. Nothing here is used at runtime.

## Contents

| File / folder | Purpose |
|---|---|
| `agent-api.md` | HTTP endpoints and WebSocket JSON commands for the agent control API, including frame capture, scene edits, camera, layers and brush. |
| `lisbon.md` | Real-world Lisbon satellite scene: multi-tile EU-DEM/GDAL pipeline, wide UTM crop, OSM woodland forest placement, five landmark layers (Cristo Rei, Ponte 25 de Abril, Castelo de São Jorge, Aqueduto das Águas Livres, Padrão dos Descobrimentos), water and impostors. |
| `madeira.md` | Madeira archipelago scene: three Copernicus GLO-30 DSM tiles, runtime GDAL VRT/warp to UTM 28N, OSM woodland density-driven forest placement, terrain and Atlantic water. |
| `blender_export.md` | Octree export to `.glb`/`.blend` and the Blender material setup that mirrors the solid renderer. |
| `celestial-sky.md` | Real Milky Way photograph and physically lit moon in the sky renderer and reflection probe. |
| `coding-rules.md` | Project-wide C++ organisation rules: one public type per header, matching `.cpp` for behaviour, include discipline, explicit dependencies, documentation and the incremental migration note (`weather/` is the reference folder). |
| `weather.md` | Weather/season/time-of-day model: which settings a look drives, dynamic ground snow, moon distance/orbit, transition behaviour, sun/cloud colour and the Weather widget tabs. |
| `scene-lighting.md` | Scene-owned lighting/weather architecture: per-scene light collections and WeatherSystems, directional/point shading and finite shadows, the Lighting Test scene, reproducible configurations, serialization and validation. |
| `ui-theme.md` | Futuristic/classic editor themes, palette, default selection and the runtime switch. |
| `procedural_tree.md` | Space-colonization tree archetypes stamped into the scene octree as SDF geometry. |
| `plants.md` | Desert plant system: Fibonacci-patterned cactus/agave/yucca/sunflower models, the Desert biome loader, scene-local plant layers (ids 17..24), shared `PlantCache` models, instances, leaf cards and baked impostors. |
| `foliage_variations.md` | Foliage parameters, presets and distance functions layered on the procedural trees. |
| `foliage.md` | Instanced leaf-card foliage: the CC0 spray atlas, deterministic cluster scatter, `FoliageRenderer`, wind, layer attachment and editor. |
| `surface_texture_mapping.md` | Global surface texture mapping selector and algorithms: Triplanar reference/fallback, SDF Surface-Following (Implicit UVs log maps, parallel transport, seed graph alignment/Voronoi blending), Smoothed Geodesic Splines (curvature-sensitive radial tracing, holonomy smoothing, periodic/natural cubic splines, GPU inverse/overlap), coherent material channels, incremental caches/async revision safety, dedicated A–E test scene, debug views 80–94, CPU tests and benchmarks. |
| `material_mixing.md` | Hierarchical material mixing (Material Groups, Terrain Group Mixers, mix references, precomputed noise) and its vegetation coupling: data model, octree impact, shader flow, debug views 65–77, measured A/B, extension guide and known limits. |
| `procedural_materials.md` | GPU procedural 3D SDF materials for all 113 source materials: four-component composite evaluator (primary/secondary/joint/accent percentages + organic blending) composed as true 3D CSG volumes in ray marching/shading (silhouette/overhang geometry) and baked as preview/fallback slices, 224-byte profiles and scene table binding 45, brushIndex MSB encoding, 13 families/subtypes, cache layers, Material Group propagation, widget, Test scene pickers, Dynamic Materials scene, validation and limitations. |
| `procedural_material_generator.tex` | Full LaTeX implementation report for the all-texture GPU procedural generator, brushIndex MSB and Material Group integration, Test scene pickers, Dynamic Materials scene, validation and measurements. |
| `pipeline_audit.tex` | Phase 1 pipeline architecture audit: existing graphics/compute/shader-module/layout/cache/compile-lock/resource-lifetime architecture, complete 47-pipeline inventory with creation/state/reuse columns, duplicate and near-duplicate analysis, existing caching mechanisms, bottlenecks and proposed unified architecture. |
| `pipeline_management.tex` | Unified pipeline management technical report: canonical descriptions and hashing, central graphics/compute registry, content-addressed shader modules, descriptor/pipeline layout registries, optional graphics pipeline libraries, async priority compilation and scene prewarming, device-specific persistent cache, optional pipeline binaries, dynamic-state/variant reduction review, lifetime/synchronisation/error handling, measured CPU tests and RADV cold/warm benchmark results, limitations and future work. |
| `forest_density_limits.tex` | Forest density limits: the historical 7,200-instance per-segment baseline plus the December 2026 32 m/39,300-instance update. Covers generation/placement, the shared-card renderer, the 7.34M-node raymarch cap, Lisbon/Madeira measurements and the options that raise the ceiling. |
| `raymarch-displacement.md` | True raymarched displacement mapping folded into the octree SDF. |
| `scene-windows.md` | Tiled multi-scene workspace and the scene tab bar controls. |
| `secondary_sdf_primitives.md`, `secondary_sdf_blending.md` | GPU-only secondary SDF relief primitives and smooth source-to-target blending. |
| `composite_brush.md` | Recursive composite SDF brushes: CPU composition model, CPU→GPU compilation, flattened instruction execution, caching and serialization. |
| `videos.md` | Video texture array, on-demand decode, video materials and playback. |
| `text-sdf.md` | Font-to-SDF 3D text: FreeType outlines, HarfBuzz shaping, per-glyph R16 SDFs, extrusion, bounding volumes, caching and GPU atlas/binding integration. |
| `video_performance_analysis.tex` | Independent performance analysis of the current displaced-SDF video pipeline: decode/upload, SDF march/LOD, derived maps, mipmaps with prioritized recommendations. |
| `virtual_refinement.md` | Legacy no-op vertex-refinement dispatch; the mesher uses the Surface-Nets mass point. |
| `water_droplets.md` | GPU water-droplet particle simulation and ray-marched rendering. |
| `octree.tex`, `gpu_octree_meshing.tex`, `tessellation_pipeline.tex` | Octree/SDF data structure, GPU-resident Surface Nets meshing and the tessellation/LoD/stitching pipeline. |
| `qef_gpu.tex`, `raymarch-octree.tex` | Historical QEF payload caching analysis and reuse of octree traversal information in the SDF raymarcher. The current march no longer uses QEF: hit position/normal come from the direct ray and field gradient. |
| `sdf-analytic-normals.tex` | Feasibility of replacing delta-derived SDF normals with a true analytic derivative on `SignedDistanceFunction`: the four current normal paths, contract and return-type design, closed-form gradients for every primitive and operation, cost/quality evidence, and a phased migration plan. |
| `raymarch_pipeline.tex` | How the SDF ray marcher renders solid and water: CPU dispatch, per-pixel ray generation and ray counts, octree traversal, step budgets, LOD and the important shading/weather/debug algorithms. |
| `atmosphere.tex` | Fog, aerial perspective, Rayleigh/Mie scattering and cloud-shadow transmittance report. |
| `parallel_setup.tex` | Startup parallelism and the sequential bring-up path. |
| `dead_code_01.tex`, `dead_code_02.tex` | Linker-level dead-code audits at two commits. |
| `performance.tex` | Consolidated CPU/GPU performance audit: the eight-case steady matrix, load and first-interactive budgets, callgrind/RenderDoc evidence, T1–T13 repair prompts with expected gains and the final classification. |
| `performance.md` | Iteration-3 audit archive, reusable report template and evidence rules; the current consolidated report is `performance.tex`. |
| `performance_report.tex` | Rendering performance report: complete techniques/effects inventory, measured pre-split Minimal and Maximum preset budgets plus ground-dust and atmospheric-SDF costs, the current split trace/solid-shade/water-shade + telemetry architecture with the ray-visibility/opacity map and its measured overhead, ray counts, confirmed culling defects, and an exact same-detail optimization plan for the octree raymarcher (root interval reuse, dead fast paths, split-shade stack restore, shadow carry-forward, depth/stencil miss rejection, root/tile masks, coarse-LOD child skipping, hit-record traffic, shade-class masking) plus visibility follow-ups and broader effect culling. |
| `*.pdf` | Locally built report PDFs (`atmosphere`, `gpu_octree_meshing`, `qef_gpu`, `raymarch-octree`, `performance`, `performance_report`, `hydraulic-erosion`, `forest_density_limits`, `raymarch_pipeline`, `sdf-analytic-normals`, `procedural_material_generator`, `renderdoc/scene_forest_performance`, `renderdoc/performance_iteration4`); ignored build artifacts. |
| `*.aux`, `*.log`, `*.out`, `*.toc` | LaTeX intermediates from local report builds; ignored. |
| `pass_dependency_chart.svg` | Chart of per-frame render pass parallelism and dependencies. |
| `folder_dependency_graph.svg` | Directed graph of dependencies between source folders and their subfolders, derived from resolved `#include` paths across the codebase; arrow weights are include counts. |
| `parts/` | Chapter sources included by `gpu_octree_meshing.tex` (see `parts/README.md`). |
| `renderdoc/` | RenderDoc capture analysis, the Main scene loader/rendering audit, the scene-forest performance audit, the current RenderDoc + callgrind iteration (`performance_iteration4.tex` + `iteration4_plan.md`), and the procedural TestShape slowdown investigation (`procedural_testshape_slowdown.tex` + source `.md`), with measured data and figures (see `renderdoc/README.md`). |

## Notes

Build reports with `pdflatex` from the report's own directory (for example `docs/renderdoc` for the RenderDoc reports); PDFs and LaTeX intermediates are git-ignored, while the sources are committed. The `hydraulic-erosion.pdf` bundle has no matching `.tex` file in this folder. The RenderDoc dataset under `renderdoc/data/` is committed report input, not generated agent output. The root `README.md` is the short project landing page and documentation map; every source folder README indexes its own files, every code folder links a signature-level `API.md`, and `AGENTS.md` covers contribution and documentation-maintenance rules.
