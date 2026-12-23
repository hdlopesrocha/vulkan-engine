# Madeira river cinematic

The Madeira river cinematic is a deterministic 8 s / 30 FPS / 240-frame shot
of the real Madeira archipelago that establishes the island from high over the
Atlantic, glides/zooms north-west into the **Ribeira da Janela** valley and
descends along the river through dense OSM-mapped laurisilva into a low,
intimate forest-and-river view. It uses the same real 112 x 88 km Copernicus
GLO-30 DEM / UTM 28N georeference and OSM woodland/water data as the existing
Madeira scene, without modifying `assets/scenes/madeira.vkscene`.

## Files

| Path | Role |
|---|---|
| `assets/scenes/madeira-river-cinematic.vkscene` | New built-in scene document (`sceneType` `madeira-river-cinematic`, category `Cinematics`, `editable: true`, `globalForest: false`, `sceneForest: true`). References `assets/geo/madeira.vkgeo`, enables the dense OSM scene forest, authors the tropical afternoon `initialEnvironment`, and declares three additive foreground vegetation layers plus the nine canonical scene-forest layers. |
| `src/world/scenes/MadeiraCinematicRiver.hpp/.cpp` | CPU-only OSM river projection helper: reads the named waterway from `madeira_water.geojson`, projects WGS 84 lon/lat -> UTM 28N -> scene metres (`x = easting - 333000`, `z = 3626500 - northing`; **+X east, +Z south, Y elevation**) and provides deterministic arc-length sampling. |
| `src/world/scenes/components/MadeiraCinematicScene.hpp/.cpp` | Scene component wrapping `MadeiraTerrain` and building the additive tropical foreground vegetation around the river corridor. |
| `src/app/controllers/MadeiraCinematicProject.hpp/.cpp` | CPU-only Animation Studio project builder: camera/environment tracks, scene-recipe copy, branding banner, render settings and autotest selection/readiness helpers. |
| `src/app/MyApp.cpp/.hpp` | `VULKAN_ANIMATION_AUTOTEST=madeira_river|madeira-river|madeira_cinematic|madeira-cinematic` branch; waits for content/raymarch/scene-forest readiness, saves `assets/animations/madeira_river_cinematic.vkanim`, renders `madeira_river_cinematic_banner.mp4` and supports `VULKAN_ANIMATION_PREVIEW_FRAME`. |
| `tests/madeira_cinematic_test.cpp` | Standalone CPU contract test (document, environment, project/roundtrip, camera path, real river projection, cached DEM clearance, OSM forest density, selection/readiness). |
| `scripts/test_madeira_cinematic.sh` | Builds and runs the CPU test into `logs/madeira-cinematic/cpu_test.log`. |

## Georeference and river data

- Scene origin: UTM 28N `(333000 E, 3626500 N)`; crop 112 x 88 km; 560 x 440
  grid at 200 m (`assets/geo/madeira.vkgeo`). Map root 262,144 m.
- Featured waterway: OSM feature `Ribeira da Janela`
  (`waterway=stream`, 263 vertices, ~14.77 km, source
  `(-32885.8, -851.6)` to mouth `(-34565.7, -10844.7)` in scene metres).
- The OSM woodland extract (`assets/osm/forest/madeira_forest.geojson`, 749
  polygons) covers the river corridor densely: grid sampling around river
  vertices gives ~80-100 % woodland coverage between km 2 and km 12, and the
  final valley view (`x ≈ -36280`, `z ≈ -8620`) samples inside mapped woodland
  on most of a 5 x 5 grid at 150 m spacing (test requires >= 40 %).
- The scene keeps `sceneConfiguration.forest.enabled = true` and
  `treesPerFamily = 13100`, so the standard nine-layer scene-local Madeira
  forest (cork oak / eucalyptus / pine x young/mature/old, authored `.vktree`
  assets) fills the whole OSM woodland mask; `MadeiraTerrain` applies its
  memory-safe host guard to the authored budget.

## Tropical foreground vegetation

`MadeiraCinematicScene` wraps `MadeiraTerrain` and stamps three additive
foreground layers near the river between km 6.0 and km 13.2 (74 % of each
layer's placements biased to the focus reach km 10.0-13.0 seen by the final
descent). Placements are sampled from the real OSM river polyline, offset
34-150 m (banana 34-83 m, riparian 34-102 m) from the channel, height-fitted
with the same GDAL DEM mosaic as the terrain, and rejected on sea/steep
slopes. Default budgets are 72 tropical canopy trees, 48 banana plants and 36
riverbank trees; `VULKAN_MADEIRA_FOREGROUND=0` disables the overlay,
`VULKAN_MADEIRA_FOREGROUND_SCALE=<factor>` scales the counts, and
`VULKAN_NO_TREES` / `VULKAN_TREES_PER_FAMILY=0` disable all trees.

Layer model selection is dynamic so new Madeira species exported by the tree
library are picked up without touching this code:

| Layer (id, role) | Preferred authored `.vktree` keywords | Fallback when no authored species asset exists |
|---|---|---|
| `Madeira Tropical Canopy` (12, `vegetation`) | `canary-laurel`, `laurel`, `canela`, `mahogany`, `mogno`, `madeira-til`, `madeira til`, `til-tree` | authored `cork-oak-old` / `eucalyptus-mature`, otherwise generated Cork Oak old profile |
| `Madeira Banana Plants` (13, `vegetation`) | `banana`, `bananeira`, `musa` | generated broadleaf banana-like plant (short trunk, large elliptic paddle foliage, bright evergreen palette; 3.8 m nominal height) |
| `Madeira Riverbank Trees` (14, `vegetation`) | `madeira-til`, `heather`, `urze`, `juniper`, `zimbro`, `white-willow`, `willow`, `figueira`, `fig` | authored `eucalyptus-mature` / `cork-oak-middle-aged`, otherwise generated White Willow profile |

Each foreground layer uses the existing baked tree model + `LayerImpostor` +
`LayerFoliage` pipeline: the SDF skeleton is stamped into the layer octree
(map root cube) and the shared atlas/leaf-card template is attached via the
scene builder bindings. No tree-agent-owned files are modified. Once the tree
agent's Madeira species assets (banana, Canary laurel, Madeira mahogany,
Madeira til, Madeira heather, Madeira juniper) are exported under
`assets/trees/`, the first two layers pick the new authored assets
automatically; the fallback broadleaf banana plant keeps the shot populated
before then.

## Tropical afternoon environment

Authored in the scene document `initialEnvironment` (the library default
Mediterranean climate profile reference is left intact so existing scene
weather tests stay valid; the explicit weather selection and look blocks
override the live/replay result):

- `weather`: `PartlyCloudy`, `Summer`, `Afternoon`, enabled.
- `snow`: disabled.
- `sky`: horizon `(0.58, 0.80, 0.94)` turquoise-blue, zenith
  `(0.05, 0.20, 0.50)` rich blue, warmth 0.12, sun flare 0.85.
- `clouds`: enabled, low/mid/high coverages 0.48 / 0.38 / 0.26, low layer base
  900 m / thickness 420 m so cumulus and mist sit around the Madeira peaks,
  mid 2600 m / 650 m, high 7200 m / 900 m, density 1.0, timeScale 0.42,
  windResponse 2.8, exposure 1.02, 24 raymarch steps / 5 light steps.
- `atmosphere`: enabled with rays, density 6.5e-5, distance density 8e-6,
  scattering 1.08, sun scattering 0.35, ambient tinting 0.62, colour
  `(0.60, 0.78, 0.92)` for humid Atlantic haze.
- `wind`: enabled, speed 0.85, fBm amplitude 11.5 m/s, strength 3.4, seed 28,
  gust 0.48, turbulence 0.58 (moderate trade wind).
- `water`: water colour `(0.035, 0.30, 0.44)` turquoise-blue, swell amplitude
  7.8, speed 31, period 480, reflection 0.38, transparency 0.72.
- `sun`: azimuth 225 deg, elevation 48 deg, intensity 1.35, warm colour
  `(1.0, 0.95, 0.85)`; scene light direction
  `(-0.47314679, -0.74314483, -0.47314679)`.

The project pins and gently animates these fields through editable
`environment.*` tracks (see `MadeiraCinematicProject.cpp`) so `hostReset()` /
simulation replay never rewrite the shot: constant season/time/weather preset
and sky/water colours, linear sun drift 225->231 deg / 48->45 deg, cloud
coverage 0.48/0.38/0.26 -> 0.54/0.44/0.32 at 4 s -> 0.50/0.40/0.28 at 8 s,
cloud timeScale 0.42->0.52, wind speed 0.85->1.00->0.92, wind amplitude
11.5->13.5->12.0, atmosphere density 6.5e-5->7.5e-5->6.8e-5, swell amplitude
7.8->9.2->8.6 and speed 31->34. The simulation weather block is enabled with
preset 1 / season 1 / timeOfDay 3 / snow 0 / temperature 23 C.

## Camera path

World metres, +X east, +Z south, Y elevation. The `camera.position` and
`camera.target` tracks use 8 Catmull-Rom keys each; `camera.fov` and
`camera.roll` are linear.

| Time (s) | Camera position (x, y, z) | Look target (x, y, z) | FOV (deg) | Beat |
|---|---|---|---|---|
| 0.0 | (-25000, 7600, 31500) | (-31000, 500, -2500) | 52 | High aerial over Atlantic south of Madeira framing the island/coast |
| 1.2 | (-30500, 5000, 17500) | (-33500, 450, -4500) | 50 | Glide north-west over south coast / interior |
| 2.4 | (-33800, 2600, 4500) | (-35500, 380, -6500) | 46 | Zoom toward the northwest river valley |
| 3.6 | (-35800, 1250, -4200) | (-36500, 320, -7700) | 44 | Descend over upper valley ridge |
| 4.8 | (-36450, 720, -6900) | (-36450, 280, -8450) | 48 | Join the Ribeira da Janela valley |
| 6.0 | (-36520, 470, -7900) | (-36250, 250, -8800) | 54 | Descend along the forested river corridor |
| 7.0 | (-36400, 350, -8300) | (-36050, 220, -9200) | 58 | Low valley flight through tropical foreground |
| 8.0 | (-36280, 290, -8620) | (-35800, 210, -9500) | 60 | Intimate river/forest view looking north along the valley |

Roll keys: 0 s 0 deg, 2.4 s -1.2 deg, 4.8 s +0.5 deg, 6.4 s -0.35 deg, 8 s
0 deg. The final camera is about 49 m from the OSM centreline, and the final
target is about 1.0 km ahead (about 73 m from the river corridor).

### Terrain clearance

The CPU test embeds the real Copernicus GLO-30 DSM heights (200 m UTM 28N
grid, bilinear) under all 241 frame samples (0..8 s at 1/30 s) and evaluates
the project's actual Catmull-Rom `camera.position` track against them. The
minimum clearance of the authored path is ~54.5 m at t = 8.0 s; all frames
clear the terrain by at least 30 m (test threshold), with the low-valley final
end kept between 30 and 120 m above ground. The path stays inside the
112 x 88 km map bounds throughout and the final view lies inside dense OSM
woodland.

## Animation project and exports

`MadeiraCinematicProject::buildProject` (also the saved
`assets/animations/madeira_river_cinematic.vkanim`) produces one 8.0 s
sequence at 30 FPS (240 frames):

- Scene reference: `assets/scenes/madeira-river-cinematic.vkscene`, mirrored in
  `sceneRecipe.sceneConfiguration.sourceScene`; recipe copies the document's
  world size/chunk size/seed, configuration/environment blocks, 12 dynamic
  layers, 2 assets, objects and required features, with no octree/GPU payload.
- Default render settings: 1920x1080 H.264 MP4 (`crf 18`), streaming
  encode off, audio disabled, `Custom` quality preset with every override
  set to `-1` so the caller's Maximum graphics preset is preserved,
  `videoPath = madeira_river_cinematic_banner.mp4`.
- Every sequence carries `OverlayLayer::brandingDefaults()`: one enabled,
  looping, green-keyed (`(0,1,0)`, similarity 0.60 / smoothness 0.20) video
  overlay `branding-banner` at bottom-left `x=0, y=0`, `width=0` (proportional
  from height), `height=480`, `assets/branding/developed-by-banner.mp4`.
- New exports use the new `_banner.mp4` name; existing animation outputs are
  not replaced.

Headless autotest:

```sh
VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 VULKAN_GRAPHICS_QUALITY=maximum \
VULKAN_ANIMATION_AUTOTEST=madeira_river \
VULKAN_ANIMATION_OUTPUT=<logs dir> bin/app
```

Aliases: `madeira_river`, `madeira-river`, `madeira_cinematic`,
`madeira-cinematic`. Default project directory: `assets/animations`
(`VULKAN_ANIMATION_PROJECT_OUTPUT` overrides); default render output:
`output/animations` (`VULKAN_ANIMATION_OUTPUT` overrides);
`VULKAN_ANIMATION_WIDTH/HEIGHT` override resolution;
`VULKAN_ANIMATION_PREVIEW_FRAME=<n>` renders a single PNG preview. Before
starting the offline renderer, the app waits for scene content/raymarch
readiness and for `MyApp::sceneForestAssetsReady()`: all nine canonical
scene-forest layers have their late-bound foliage/impostor assets attached, or
the LocalScene late-binding revision bumped (also covers the synchronous
`VULKAN_TREE_SYNC_FOREST` path), so Madeira's asynchronous forest drain is
settled before frame 0.

## Tests and verification

`scripts/test_madeira_cinematic.sh` compiles the standalone CPU test (no
Vulkan/app build) and covers:

1. New scene document load/validate/canonical serialization/content hash,
   registry type/flags, 12-layer ordering, preserved nine forest layers, asset
   manifest, required features, weather reference and georeference constants.
2. Tropical environment fields (weather preset/season/time, snow off, blue
   sky, low peak mist clouds, humid haze, trade wind, turquoise swell, sun).
3. Project build/validate/determinism/content hash, `.vkanim` save/load
   round-trip, 8 s/30 FPS/240 frames, banner overlay properties, video path
   suffix, audio off/Custom/-1 render settings, camera track keys/FOV/roll and
   every environment track value.
4. Real OSM river projection/bounds/length/endpoints, final camera/target
   proximity to the river, per-frame finite/in-map terrain clearance against
   cached real DEM heights, and real OSM woodland coverage around the final
   view.
5. Autotest mode alias selection and scene-forest readiness predicate.

Visual validation, Maximum-quality frame capture, final MP4 encoding and
camera tuning are performed by the main session (this subagent does not run
the app/GPU or modify existing `assets/scenes/madeira.vkscene`,
`output/**` or global docs).
