# `scripts/`

Helper scripts for validation, benchmarking, visual comparison, asset conversion and remote control. Most test and capture scripts run the real application headlessly through `VULKAN_BENCH_EXIT_AFTER`, so they exit cleanly after a fixed number of ready frames and write evidence under `logs/<area>/`; the CPU-only exceptions are `test_atmosphere_math.sh`, `test_scene_lights.sh` and `test_material_mix.sh`.

## Contents

| File / folder | Purpose |
|---|---|
| `test_atmosphere.sh`, `test_atmosphere_math.sh`, `test_cloud_shadow_consistency.sh` | Atmosphere acceptance sweeps: fog, height fog, aerial perspective, scattering, cloud-shadow transmittance and drift consistency; the math test compiles `tests/atmosphere_math_test.cpp`. |
| `test_sky_stars.sh`, `test_sky_celestial.sh` | Night-sky regressions: direction-space star field stability and the Milky Way photograph plus moon reddening/visibility. |
| `test_raymarch_displacement.sh`, `bench_raymarch_displacement.sh` | Acceptance sweep and deterministic A/B timing for true raymarched displacement. |
| `compare_raymarch_eps.sh`, `compare_raymarch_param.sh` | A/B captures for the screen-space hit epsilon and the parametric child-exit path, compared with ImageMagick. |
| `test_droplets.sh` | Headless droplet-physics test on lavapipe/Xvfb, checking falling, collision, settling and reseeding. |
| `test_forests.sh`, `test_trees.sh` | Forest patch placement and nine-layer cork/eucalyptus/pine tree biome regressions. |
| `bench_forest_scaling.sh` | Forest density stress harness: runs the Madeira scene-local forest at each `VULKAN_TREES_PER_FAMILY` level (default 2400/5000/7500/10000/13100), with synchronous forest attachment and a fixed camera/frame count, and writes one log per level under `logs/forest_scaling/`. |
| `test_grass.sh` | Bladed-grass cull regression: ground-level Main scene with `VULKAN_GRASS=1` vs `VULKAN_NO_VEG=1`, placement and image A/B checks. |
| `test_scene_lights.sh` | Fast CPU-only scene lighting/weather test: light ownership, isolation, duplication, attenuation, per-scene WeatherSystem state, presets, GPU packing and `.scene` light serialization. Compiles `tests/lighting_collection_test.cpp` with the Vulkan-free lighting/scene/weather sources; no app, GPU, assets or window. |
| `test_lighting_scene.sh` | Lighting Test performance/correctness sweep: runs the dedicated scene with `VULKAN_LIGHT_PROFILE=directional/point/points/mixed` and optional point counts 1..32, checks validation-clean logs and records the steady-state `[Bench]` GPU/CPU times under `logs/lighting-scene/`. |
| `test_material_mix.sh` | Fast CPU-only validation of the hierarchical material mixing and vegetation distribution, plus the LandBrush wet/shore palette rules. Compiles `tests/material_mix_test.cpp` with the Vulkan-free `math/`, `materials/`, `vegetation/` and `scenes/SceneMaterialGroups` / `scenes/SceneVegetationRules` sources and `tests/land_brush_test.cpp` with `utils/LandBrush.cpp` / `utils/GrassPlacement.cpp`, then runs both (3715 + 56004 checks). No app, GPU, assets or window. |
| `atmosphere_reference.sh`, `atmosphere_ref_table.py` | Runs the report's reference scene/configuration matrix and renders `summary.csv` as LaTeX table rows. |
| `png_diff.py`, `png_region_stats.py`, `png_stars.py`, `png_celestial.py` | Dependency-free PNG statistics: A/B difference, fixed-region luminance, star counts/runs and moon colour. |
| `generate_moon_maps.py` | Regenerates `assets/textures/sky/moon/moon_normal.png` and `moon_surface.png` from the NASA LOLA elevation map (numpy + ImageMagick). |
| `build_leaf_atlas.sh` | Builds the CC0 AmbientCG leaf source sheets into ten-leaf spray cells and packs `assets/textures/foliage/atlas/leaf_atlas_{color,normal,params}.png` (ImageMagick). |
| `import_textures.py` | Imports the downloaded `assets/textures/*.zip` material packs: detects the vendor map names, renames them to the engine five-map layout (`COLOR/NORMAL/HEIGHT/ROUGH/OCC.jpg`), converts to JPEG, derives roughness from the inverted specular map when the source has no roughness map, generates a neutral AO when the source has none and removes the archives (`--keep-zips` keeps them). |
| `fetch_madeira_dem.sh` | Downloads the three Copernicus GLO-30 DSM tiles covering Madeira, the Desertas and Porto Santo, verifies their SHA-256 checksums and leaves them under `assets/osm/heightmaps/madeira/` for the runtime GDAL warp. |
| `fetch_osm_forest.py` | Downloads a scene's `landuse=forest` / `natural=wood` areas from Overpass (`--site lisbon\|madeira\|all`), assembles multipolygon rings, clips and projects them to the UTM crop, and writes `assets/osm/forest/<scene>_forest.geojson` (ODbL). Reproducible source for the OSM woodland masks that drive the scene forests. |
| `fetch_osm_water.py` | Downloads a scene's lakes/reservoirs (`natural=water`, `landuse=reservoir`, `waterway=riverbank`) and river/stream/canal centrelines from Overpass, clips and projects them to the UTM crop, and writes `assets/osm/water/<scene>_water.geojson` (ODbL). Reproducible source for the inland-water masks painted by Lisbon and Madeira. |
| `agent_client.py` | Dependency-free HTTP/WebSocket client for the agent API (state, render, JSON commands). |
| `check_bench_log.py` | T9 bench-log check: compares `[Bench] frames=N` with the requested `VULKAN_BENCH_EXIT_AFTER` (`--requested`, the run's capture echo, or the iteration-4 table) and reports min/median/p95 GPU from the throttled `[gpu]` lines. When the log carries them it also reports the `[Bench]` gpu/update/record median and p95 and the cpu_record sub-timer means (cull/ubo/desc/barrier); logs recorded before the engine fix simply omit those keys. Read-only; never runs the app. |
| `pipeline_cache_snapshot.sh` | T10 shader-iteration helper: `save` / `restore` / `list` snapshots of `bin/pipeline_cache.bin` under `logs/pipeline_cache/<UTC timestamp>-<name>/`, with cache and shader-tree hashes. `variant`, `save-variant` and `restore-variant` key a snapshot to the renderer's logged shader fingerprint and refuse a cross-variant restore. Refuses while `bin/app` holds the single-instance lock. |
| `verify_octree_partial_publish.py` | T8 headless verifier: drives one `brush.stroke` on a running agent server, records the next revision's publish path/bytes/hash and fixed-camera PNGs, then compares the default 64 KiB page-diff publish with `VULKAN_OCTREE_PARTIAL_UPLOAD=0`. The table hash is the strict gate; the frame check is a smoke gate. Never starts or stops the app. |
| `test_united_distance_function.sh` | Repo-root runner for `tests/united_distance_function_test.cpp`: compiles the wrapper with its sphere operands and the Vulkan-free geometry helpers, then runs it. |
| `test_tree_union.sh` | Repo-root runner for `tests/tree_union_test.cpp`: compiles the multi-input union, `TreeGeometry`/`TreeHandler` and the CPU octree stack, then checks field equivalence against per-branch capsules, the single tree AABB, every tree preset and the single tree apply. `TREE_UNION_BENCH=1` adds the per-segment versus single-union stamp timing. |
| `test_subtracted_distance_function.sh` | Repo-root runner for `tests/subtracted_distance_function_test.cpp`: compiles the wrapper with its sphere/box operands and the Vulkan-free geometry helpers, then runs it. |
| `convert_videos.sh` | The only video conversion/staging path: raw masters to square short-GOP H.264 and staged `bin/assets/videos/`. |
| `blender/` | Blender importer and material builder for octree exports (see `blender/README.md`). |
| `__pycache__/` | Generated Python bytecode from the helper imports; ignored by git. |

## Notes

Run scripts from the repository root. They expect `bin/app` and `bin/server` to be built, use `logs/<feature>/` for captures and logs, and fail on Vulkan validation errors. `convert_videos.sh` is normally invoked through `make videos` / `make videos-extra`, and `make` stages converted clips with `--stage`. See [`../logs/README.md`](../logs/README.md) for the logging and capture conventions and `docs/` for the features under test.
