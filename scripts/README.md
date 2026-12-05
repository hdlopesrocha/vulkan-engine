# `scripts/`

Helper scripts for validation, benchmarking, visual comparison, asset conversion and remote control. The test and capture scripts run the real application headlessly through `VULKAN_BENCH_EXIT_AFTER`, so they exit cleanly after a fixed number of ready frames and write evidence under `logs/<area>/`.

## Contents

| File / folder | Purpose |
|---|---|
| `test_atmosphere.sh`, `test_atmosphere_math.sh`, `test_cloud_shadow_consistency.sh` | Atmosphere acceptance sweeps: fog, height fog, aerial perspective, scattering, cloud-shadow transmittance and drift consistency; the math test compiles `tests/atmosphere_math_test.cpp`. |
| `test_sky_stars.sh`, `test_sky_celestial.sh` | Night-sky regressions: direction-space star field stability and the Milky Way photograph plus moon reddening/visibility. |
| `test_raymarch_displacement.sh`, `bench_raymarch_displacement.sh` | Acceptance sweep and deterministic A/B timing for true raymarched displacement. |
| `compare_raymarch_eps.sh`, `compare_raymarch_param.sh` | A/B captures for the screen-space hit epsilon and the parametric child-exit path, compared with ImageMagick. |
| `test_droplets.sh` | Headless droplet-physics test on lavapipe/Xvfb, checking falling, collision, settling and reseeding. |
| `test_forests.sh`, `test_trees.sh` | Forest patch placement and nine-layer cork/eucalyptus/pine tree biome regressions. |
| `test_grass.sh` | Bladed-grass cull regression: ground-level Main scene with grass on/off, placement and image A/B checks. |
| `atmosphere_reference.sh`, `atmosphere_ref_table.py` | Runs the report's reference scene/configuration matrix and renders `summary.csv` as LaTeX table rows. |
| `png_diff.py`, `png_region_stats.py`, `png_stars.py`, `png_celestial.py` | Dependency-free PNG statistics: A/B difference, fixed-region luminance, star counts/runs and moon colour. |
| `generate_moon_maps.py` | Regenerates `textures/sky/moon/moon_normal.png` and `moon_surface.png` from the NASA LOLA elevation map (numpy + ImageMagick). |
| `build_lisbon_dem.sh` | Mosaics the zipped EU-DEM tiles, warps them to a 40 x 50 km UTM 29N GeoTIFF at 125 m, rewrites sea/nodata to a −200 m seabed and writes the optional `heightmaps/lisbon/lisbon_wide.tif` cache/fallback (GDAL CLI + Python bindings; the app normally warps the zips at runtime). |
| `build_leaf_atlas.sh` | Builds the CC0 AmbientCG leaf source sheets into ten-leaf spray cells and packs `textures/foliage/atlas/leaf_atlas_{color,normal,params}.png` (ImageMagick). |
| `fetch_madeira_dem.sh` | Downloads the three Copernicus GLO-30 DSM tiles covering Madeira, the Desertas and Porto Santo, verifies their SHA-256 checksums and leaves them under `heightmaps/madeira/` for the runtime GDAL warp. |
| `fetch_lisbon_roads.py` | Downloads Lisbon motorway/trunk/primary ways (and `_link` ramps) from Overpass, projects and clips them to the scene crop, and writes `roads/lisbon_highways.geojson` (ODbL). Reproducible source for the runtime road network. |
| `agent_client.py` | Dependency-free HTTP/WebSocket client for the agent API (state, render, JSON commands). |
| `convert_videos.sh` | The only video conversion/staging path: raw masters to square short-GOP H.264 and staged `bin/videos/`. |
| `blender/` | Blender importer and material builder for octree exports (see `blender/README.md`). |
| `__pycache__/` | Generated Python bytecode from the helper imports; ignored by git. |

## Notes

Run scripts from the repository root. They expect `bin/app` and `bin/server` to be built, use `logs/<feature>/` for captures and logs, and fail on Vulkan validation errors. `convert_videos.sh` is normally invoked through `make videos` / `make videos-extra`, and `make` stages converted clips with `--stage`. See [`../logs/README.md`](../logs/README.md) for the logging and capture conventions and `docs/` for the features under test.
