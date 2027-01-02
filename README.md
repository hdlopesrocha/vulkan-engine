# Vulkan Engine

[![v0.5.0 brick-text cinematic scene — click to play the MP4](docs/media/brick-text-cinematic.gif)](output/animations/brick_text_v050.mp4)

A real-time 3D terrain and scene engine built with **C++23** and modern
**Vulkan** (1.4 when available, 1.3 through runtime feature detection).
Procedural geometry comes from signed distance functions. The shipped terrain
and water path is a fullscreen **octree SDF raymarcher**; rasterization handles
vegetation, SDF effects, debug overlays and the final composite. The CPU
Surface Nets tessellator remains available for offline meshing and export.

Terrain supports **true raymarched displacement**: a per-material height offset
is folded into the SDF (`F(p) = d(p) - h(p)`), so camera and shadow rays hit the
actual displaced zero set without tessellating or subdividing the octree. The
default **Minimal** graphics preset leaves displacement off and ray-marches the
flat base octree surface; **Maximum** restores true displacement and live 3D
procedural SDF CSG geometry. See
[docs/specs/raymarch-displacement.md](docs/specs/raymarch-displacement.md). Displacement can
come from a height texture or from a GPU-only secondary SDF (scales, Perlin,
ridged noise, Voronoi, polyhedra) combined by union, intersection or
subtraction; see
[docs/specs/secondary_sdf_primitives.md](docs/specs/secondary_sdf_primitives.md) and
[docs/specs/secondary_sdf_blending.md](docs/specs/secondary_sdf_blending.md).

## Highlights

- **Octree SDF terrain and water** — one raymarch over all terrain layers,
  LOD-locked SDF sun shadows, no shadow maps, and a split trace/shade path.
- **Adaptive SDF octree compression** — modular per-scene compression subsystem under `src/geometry/octree/compression/`: exact recursive structural DAG deduplication, descriptor-bucketed Symbol Dictionary with geometry reuse, local Fourier/DCT, progressive 3D Haar wavelet, adaptive-rank low-rank SVD, progressive base+residual layers, rate-distortion Hybrid selection with error limits and minimum savings, screen-space LOD/hysteresis, Copy-on-Write/incremental editing, validated `SDFCMP01` serialization, scene bundle V7 and Blender sidecar v2 export/import; the original octree/raymarch path remains the exact fallback (GPU compressed table/shader library experimental/partial; see [docs/advanced_sdf_compression.tex](docs/advanced_sdf_compression.tex) and [docs/specs/sdf_compression.md](docs/specs/sdf_compression.md)).
- **Procedural SDF Texture Studio (Procedural Texture Lab scene)** — a GPU-only graph studio for all 113 texture packs: individual SDF graphs built from 57 reusable nodes (domain/instancing, primitives, periodic noise, material-aware CSG, multi-scale displacement, weathering/cracks/moss/puddles/rust/corrosion/inclusions/manufacturing defects/lava/mineral realism), per-node material slots, reference-map/metric/quality/validation metadata, node/material editing with live validation, graph reuse, composition of up to 8 independent instances, GPU previews, studio lighting, versioned v3 presets with biome-region/graph persistence, a default front-on Plane test shape with left→right rock/sand/water biome bands and live table uploads without octree rebuilds; see [docs/specs/procedural_sdf_studio.md](docs/specs/procedural_sdf_studio.md) and [docs/specs/procedural_texture_lab.md](docs/specs/procedural_texture_lab.md).
- **Procedural and real-world worlds** — all built-in scene definitions are
  deterministic `.vkscene` scene documents in `assets/scenes/` (validated,
  portable recipes with builder configuration, presentation, camera, lights and
  layer declarations; see [docs/specs/scene-document.md](docs/specs/scene-document.md)).
  Main, Open World (per-tab selectable
  Classic fBM or Fibonacci Curves terrain via the Open World-only Terrain
  panel), Dynamic Materials (Classic fBM), Lisbon, Madeira, Desert, Test Shape,
  Music, Lighting, Realism, Surface Mapping, SDF Materials, Surface Effects
  Lab and Procedural Texture Lab scenes with heightfield terrain, monument/bridge SDFs, GPU droplets, trees, desert plants and grass; Lisbon
  samples a wide
  multi-tile EU-DEM satellite DEM at 125 m, places a scene-local biome forest
  inside the mapped OSM woodland and includes Cristo Rei, the Ponte 25 de
  Abril, the Castelo de São Jorge, the Aqueduto das Águas Livres and the Padrão
  dos Descobrimentos; Madeira builds the archipelago from three Copernicus
  GLO-30 DSM tiles and places the scene-local forest inside the mapped OSM
  woodland — dense where the mapped cover is dense — over Atlantic water. Both
  scenes paint their mapped OSM lakes and river/stream networks into the
  transparent water layer. The Desert biome adds dunes, canyon-rock outcrops
  and Fibonacci-patterned cacti, agave, yucca and sunflowers with the same
  instanced-card and baked-impostor technique as the trees.
- **Full SDF library** — primitives (including parameterized N-sided prisms,
  capped tori, chain links and a revolved vesica), arbitrary-axis revolution,
  twisted-cube twist deformation, CSG/blends, sweeps, extrusions, noise
  effects, SVG extrusion, glyph outlines revolved into solids, IQ fBM SDF
  open-world terrain and height-map terrain.
- **Font-to-SDF 3D text** — TTF/OTF outlines through FreeType, HarfBuzz
  shaping (ligatures, kerning, accents, non-Latin scripts), one extruded,
  tightly bounded SDF volume per required glyph, a shared per-glyph SDF cache
  and R16 atlas, and free text/font/size/depth editing in the Text SDF widget,
  the Test Shape `Text` entry and the agent API. See
  [docs/specs/text-sdf.md](docs/specs/text-sdf.md).
- **Sky and atmosphere** — precomputed physically based Rayleigh/Mie/ozone
  scattering LUTs with a physical sky/sun disc, height and terrain-aware
  local/valley fog, shared cloud-shadow/lighting across terrain, water,
  vegetation and SDF paths, volumetric clouds, four-tier atmosphere quality
  (Low/Medium/High/Ultra), perspective-correct depth-layered rain/snow, a real
  Milky Way panorama, and a physically lit Moon with real lunar maps, artistic
  Moon Illusion (disc/halo only), atmospheric refraction/compression/
  extinction/halo and radiometric scene-owned Moonlight with optional SDF
  shadows; see
  [docs/specs/physical-atmosphere-sky-volumetrics.md](docs/specs/physical-atmosphere-sky-volumetrics.md),
  [docs/specs/celestial-sky.md](docs/specs/celestial-sky.md) and the handbook chapter on
  weather, sky, atmosphere and lighting
  ([docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex](docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex)).
- **Weather and seasons** — spring/summer/autumn/winter palettes, time-of-day
  lighting, clear/overcast/rain/storm/fog/snow presets, dynamic altitude-
  temperature ground snow, selectable aurora patterns (GPU chaos-game IFS fractal plus procedural ridged-noise, plasma-curtain, plasma-vortex and vertical-volumetric curtains), an atmospheric SDF
  mode that ray-marches configurable Fibonacci/blue-noise/Perlin-FBM-scattered
  repetitions of any brush SDF,
  seasonal grass/foliage/tree colour, a physically-sized orbiting Moon with
  real lunar maps, Moonlight/Moon Illusion controls and one Weather panel with Lights, Sky, Night, Stars, Aurora,
  Moon, Clouds, Atmosphere, Atmospheric SDF, Water, Wind, Wind Trails and Snow
  tabs. Every scene tab
  owns its own light collection and WeatherSystem;
  a dedicated Lighting Test scene exercises directional/point lights,
  attenuation and ray-marched point-light shadows.
- **Animation Graph Editor** — the bundled Vue 3 web viewer gains a second
  workspace over the authoritative `.vkanim` project model: a Vue Flow node
  graph (scene recipe/resources, sequences, tracks, keyframes, properties,
  registered command nodes with category/validation styles, explicit dependency
  vs temporal/sequence/brush-lifecycle/target relationships, collapsible groups,
  organization modes, search/minimap/auto layout), a generator-driven node
  library from the real command registry, schema-driven context inspector with
  structured BrushEntry editing, a synchronized drag-editable timeline
  (commands/keyframes/sequences/tracks/playback), transactional undo/redo,
  engine validation panel/issue navigation, open/save `.vkanim` with unknown
  field preservation, and Render → existing offline Vulkan pipeline → confirmed
  MP4 preview/download via `GET /animation/video`; see
  [docs/specs/animation-graph-editor.md](docs/specs/animation-graph-editor.md),
  [docs/animation_graph_editor_architecture.tex](docs/animation_graph_editor_architecture.tex)
  and [docs/animation_graph_editor_implementation.tex](docs/animation_graph_editor_implementation.tex).
- **Editor theme** — default futuristic navy/cyan ImGui style set in Rajdhani,
  with a lossless switch back to the classic ImGui dark theme and stock font.
- **Surface texture mapping** — a per-material algorithm selector for
  Triplanar-mode terrain corners: original Triplanar (reference/fallback),
  **SDF Surface-Following** (Implicit UVs logarithmic maps over CPU-placed
  seeds with parallel transport and geodesic Voronoi blending), and **Smoothed
  Geodesic Splines** (Madan & Levin 2025 radial charts with holonomy smoothing
  and periodic/natural cubic splines), selected per material (organic/natural
  materials default to SDF Surface-Following; man-made materials default to
  Triplanar; both non-triplanar tables can be published together), one
  coherent coordinate across material channels, dynamic snow, diagnostics and
  a dedicated A–E test scene. See
  [docs/specs/surface_texture_mapping.md](docs/specs/surface_texture_mapping.md).
- **Hierarchical terrain materials** — Material Groups blend up to four
  authored variations per family (Grass, Rock, Soil, Sand, Mud, Forest Floor,
  Moss, Gravel, Leaves, Snow, Paving, ...) in two GPU-evaluated noise levels,
  and the same mix drives the grass and tree density of the terrain under them.
- **GPU SDF Surface Effects System** — per-material ordered stacks of post-hit
  appearance layers (scratches, erosion, cracks, rust, dirt, moss, wet film,
  paint wear, Graph and additional-material sources, with SDF masks and
  per-channel PBR blends) and geometric SDF layers (signed displacement and
  smooth CSG) evaluated GPU-only through set-0 sidecar bindings 47/48. Appearance
  layers never affect geometry or ray depth; geometric layers join the shared
  combined field used by primary rays, shadows, AO, water lobes, GI and
  transparent continuation. Includes 20 presets, a reusable stack editor, the
  `surface-effects-lab` scene, debug views 148--167, JSON persistence and
  `.scene` V8 bundles; see [docs/specs/surface_effects.md](docs/specs/surface_effects.md)
  and [docs/sdf_surface_effects_and_raymarch.tex](docs/sdf_surface_effects_and_raymarch.tex).
- **GPU procedural 3D SDF materials for every texture** — every procedural
  material is a true four-component volumetric SDF composition (primary,
  secondary, joint/crevice, accent/moss/rust) unioned/carved with the terrain
  as real 3D CSG geometry during ray marching (protrusions, overhangs and
  carved joints change silhouettes, normals and shadows) and evaluated during
  shading for world-space albedo/roughness/AO, with component percentages and
  organic biome/ground mixing; a compute-only generator
  implements all 113 source textures across 13 material families and subtypes
  (brick bonds, rocks, sand/mud kinds, wood, roofs/tiles/azulejo, bark, metal,
  organic/crystal, ...) with deep per-texture controls and coherent albedo,
  normal, height, roughness and AO maps written into the existing five texture
  arrays. The brushIndex most-significant bit selects procedural counterparts
  while preserving loaded textures and Material Group semantics; loaded-only
  frames bind flat octree shader variants, while active procedural brushes use
  procedural variants compiled asynchronously on first use (flat stays bound
  until ready; live 3D shading even in Minimal flat, full procedural geometry
  CSG when displacement is enabled). A Procedural
  Materials widget edits every profile live, Test scene pickers compare loaded
  and procedural entries adjacent by base id, and the Dynamic Materials scene
  reuses the Open World terrain with procedural Land Brush materials.
- **Vegetation** — bladed grass, Fibonacci-captured impostors, procedural
  trees and a desert plant system (Fibonacci-ribbed saguaro cactus, spiral
  agave rosettes, flowering yucca spikes and Fibonacci-disc sunflowers) with
  instanced leaf-card foliage and baked impostor atlases; grass count, tree
  density, spacing, clustering and scale range follow the Material Group rules
  of the terrain under them.
- **Unified pipeline management** — canonical address-independent pipeline
  descriptions, content-addressed shader-module reuse, shared descriptor/pipeline
  layout registries, graphics/compute pipeline deduplication with per-key waits,
  priority asynchronous compilation and scene prewarming, device-specific
  validated persistent pipeline cache, optional graphics-pipeline-library and
  pipeline-binary paths with automatic fallback, and pipeline diagnostics; see
  [src/render/gpu/pipeline/README.md](src/render/gpu/pipeline/README.md) and the handbook
  chapter on pipeline management
  ([docs/handbook/chapters/runtime/06-pipeline-management.tex](docs/handbook/chapters/runtime/06-pipeline-management.tex)).
- **Persistent global Earth representation** — Vulkan-free persistent Earth
  body (`src/world/planetary/EarthPlanetaryBody`, `EarthGlobalRepresentation`,
  `EarthTerrainSdf`, `EarthTerrainOctree`, `EarthRefinementPlanner`,
  `EarthChunkResidency`): stable `earth` identity, 6,371 km radius, planet-fixed
  orientation/rotation state, double astronomical transforms/geodetic
  conversions; deterministic 1-Lipschitz procedural Earth SDF (continents,
  islands, ocean shelves/floors, plains, plateaus, valleys, mountain ranges,
  polar ice, rivers, lakes, deserts, forests, coastlines; 11 material classes;
  procedural geography, not measured data); always-available compact global
  spherical map requiring zero terrain chunks; four-level Global/Regional/Local/
  Maximum hierarchy with bounded priority-ordered camera/trajectory/visible/seam
  refinement; existence of the Earth octree root only (zero surface chunks);
  existing `ChunkResidencyManager`/`OCTREE_GZIP` Earth chunk paging with
  predictive trajectory prefetch; `earth-global` scene + `EarthGlobeRenderer`
  globe pass (complete planet without chunks) through the existing solid
  depth/lighting scope; optional no-geometry `.vkanim` `EarthBodyReference`.
  See [docs/specs/earth-global-planetary-representation.md](docs/specs/earth-global-planetary-representation.md).
- **Persistent lunar octree surface** — Vulkan-free Moon-local domain
  (`src/world/planetary/`) with a deterministic 1-Lipschitz crater/maria/
  highland/mountain/fine-displacement SDF stored in the existing
  `OctreeNode` payload format, one Moon-stable root cube, four-tier camera LOD
  with bounded regional refinement, orbital-movement invariance (body
  transforms separate from persistent nodes) and existing
  `ChunkResidencyManager`/`OCTREE_GZIP` disk paging. The `moon-terrain` scene
  uses the existing octree raymarcher/shadows and `.vkanim` references the
  body without serializing geometry. See
  [docs/specs/moon-persistent-octree.md](docs/specs/moon-persistent-octree.md).
- **Multi-scale planetary navigation foundation** — Vulkan-free tier-0
  planetary coordinate/reference-frame layer (`src/core/planetary/`): stable
  Earth/Moon body identities and double-precision physical state, seven
  reference frames (astronomical inertial, Earth/Moon centred/fixed, local
  tangent, camera-relative), explicit rigid composition/inversion, spherical
  geodetic/tangent model shared with `BotanicalPlanetaryCoordinate`, Moon
  physical state derived from the existing `MoonRuntime` orbital equations,
  local-origin float rebasing and a deterministic double/quaternion camera
  trajectory stored in `.vkanim`; `src/world/planetary/MoonToEarthJourney`
  provides a six-stage Moon-surface to Earth-surface validation fixture. See
  [docs/specs/planetary-coordinate-navigation.md](docs/specs/planetary-coordinate-navigation.md).
- **Editor and tools** — ImGui panels (release builds), Blender export,
  video textures with a configurable Albedo-derived bump/carving pipeline and a
  multi-scene workspace.
- **Agent control** — headless HTTP/WebSocket server with live render capture
  and scene editing.

## Build and Run

Prerequisites: Linux, a Vulkan 1.3+ GPU/driver, `g++` with C++23 support,
GLFW 3, libjpeg, GDAL, zlib, `pkg-config`, the Khronos validation layers,
`glslc` (or `glslangValidator`), and FreeType + HarfBuzz development/runtime
libraries for the font-to-SDF text path (`make install` installs the `-dev`
packages; vendored headers under `third_party/` cover hosts without them).

| Command | Action |
|---------|--------|
| `make -j8 debug` | Debug build (validation enabled, no ImGui); agent verification command |
| `make` / `make -j8 all` | Release build (`-O3 -march=native`, ImGui enabled) |
| `make run` / `make run-debug` | Build and run `bin/app` (CWD is `bin/`) |
| `make docs` | Regenerate handbook charts and build the definitive LaTeX handbook (`logs/handbook/main.pdf`) |
| `make docs-figures` | Regenerate deterministic handbook charts/Graphviz diagrams only |
| `make server` | Headless CPU-only server (chunk streaming, Blender export) |
| `make serve` / `make serve-debug` | Build and run the Vulkan agent server on `:8090` |
| `make shaders` | Compile GLSL to `bin/shaders/**/*.spv` |
| `make videos` | Convert and stage video-texture assets |
| `make install` | Install system dependencies and fetch ImGui/miniaudio |

Resources are resolved relative to the working directory, so run the app from
`bin/`: `bin/app`, `bin/server`, and `bin/shaders/` are the build outputs.
Only one application instance runs at a time: launching `bin/app` while
another instance is running prints the owner PID and waits for it to exit
before starting, instead of opening a second window.
Full target documentation is in [AGENTS.md](AGENTS.md).

### Validation

Debug builds enable Khronos validation and synchronization validation.
GPU-assisted validation is opt-in:

```sh
VULKAN_GPU_ASSISTED=1 make run-debug
```

Build and run output is already teed to `logs/build.log` and `logs/run.log` by
the make targets; never redirect it yourself. See [logs/README.md](logs/README.md).

Build, debug, clean, run, shader, cloc, commit and app setup alerts default to
the spoken TTS voice. Set `ALERT_MODE=notify` for OS desktop notifications
instead, `ALERT_MODE=both` to send both in parallel, or `ALERT_MODE=off` to
silence them, e.g. `ALERT_MODE=notify make debug`; see
[sounds/README.md](sounds/README.md).

### Agent server

```sh
make serve-debug                        # Vulkan host, headless, port 8090
python3 scripts/agent_client.py state
python3 scripts/agent_client.py cmd '{"cmd":"camera.lookAt","target":[0,0,0]}'
curl -s 'http://localhost:8090/render?format=jpg' -o frame.jpg
```

`/state` returns scene/camera/layer/brush state, `/render` captures the real
Vulkan frame, `/ws` accepts JSON commands alongside the binary chunk stream
(including the Animation Graph Editor's `animation.*` project/validation/render
commands) and `GET /animation/video?job=<id>` streams the confirmed rendered
MP4. The protocols are documented in [docs/specs/agent-api.md](docs/specs/agent-api.md)
and [docs/specs/animation-graph-editor.md](docs/specs/animation-graph-editor.md);
the transport and web viewer live in [src/server/README.md](src/server/README.md) and
[src/server/web/README.md](src/server/web/README.md).

## Documentation

The definitive LaTeX documentation system is the **Vulkan Engine Handbook** in
[`docs/handbook/`](docs/handbook/README.md): a structured, figure-rich,
multi-file book covering every technique, module, component, algorithm and
design decision, built with `make docs` into `logs/handbook/main.pdf`. It
includes TikZ architecture/algorithm diagrams, generated charts, AI concept
art and code/data-layout references; only current implementations are
documented as live in the handbook. Historical performance, RenderDoc and
dead-code reports are preserved separately in
[`docs/reports/`](docs/reports/README.md) with their evidence rules and reusable
report template; they are dated archive evidence, not current defaults.

Every source folder also has a `README.md` that indexes its files and explains
how the folder participates in the engine. Code folders have an `API.md` with
the exact public class, struct, function and shader-interface signatures; the
folder README links it at the top. Start with the README for the overview, then
open `API.md` for the interface contract. The executable entry points and a
top-level API index are in [API.md](API.md); project specifications live under
[`docs/specs/`](docs/specs/) and are indexed in [`docs/README.md`](docs/README.md).

| Area | Start here |
|------|-----------|
| **Definitive handbook (LaTeX, visual, all modules)** | [docs/handbook/README.md](docs/handbook/README.md) · [docs/handbook/main.tex](docs/handbook/main.tex) |
| Documentation index and project specifications | [docs/README.md](docs/README.md) |
| Historical performance, RenderDoc and dead-code reports | [docs/reports/README.md](docs/reports/README.md) · [report template](docs/reports/performance.md#template-for-a-performance-report) |
| Scene-owned lighting and weather | [docs/specs/scene-lighting.md](docs/specs/scene-lighting.md) |
| Physically based atmosphere, sky and volumetric weather | [docs/specs/physical-atmosphere-sky-volumetrics.md](docs/specs/physical-atmosphere-sky-volumetrics.md), [report](docs/reports/physical_atmosphere_sky_volumetrics.tex) |
| Moon rendering, Moon Illusion and Moonlight | [docs/specs/celestial-sky.md](docs/specs/celestial-sky.md), [handbook ch. 19](docs/handbook/chapters/world/19-weather-sky-atmosphere-lighting.tex) |
| Persistent global Earth representation and terrain refinement | [docs/specs/earth-global-planetary-representation.md](docs/specs/earth-global-planetary-representation.md), [report](docs/reports/earth_global_planetary_representation_implementation.tex), [handbook ch. 9/19](docs/handbook/chapters/geometry/09-octree-and-meshing.tex) |
| Persistent lunar octree surface and navigable Moon | [docs/specs/moon-persistent-octree.md](docs/specs/moon-persistent-octree.md), [report](docs/reports/moon_persistent_octree_implementation.tex), [handbook ch. 9/19](docs/handbook/chapters/geometry/09-octree-and-meshing.tex) |
| Multi-scale planetary coordinate frames and Moon→Earth navigation | [docs/specs/planetary-coordinate-navigation.md](docs/specs/planetary-coordinate-navigation.md), [report](docs/reports/moon_to_earth_coordinate_navigation_task01.tex), [handbook ch. 4](docs/handbook/chapters/foundations/04-mathematical-foundations.tex) |
| GPU SDF Surface Effects System | [docs/specs/surface_effects.md](docs/specs/surface_effects.md), [report](docs/sdf_surface_effects_and_raymarch.tex), [handbook ch. 16](docs/handbook/chapters/materials/16-material-mixing-and-shading.tex) |
| Surface texture mapping algorithms and diagnostics | [docs/specs/surface_texture_mapping.md](docs/specs/surface_texture_mapping.md), [handbook ch. 15](docs/handbook/chapters/materials/15-surface-mapping.tex) |
| Vulkan setup, frame loop, synchronization | [src/render/README.md](src/render/README.md), [handbook ch. 5](docs/handbook/chapters/runtime/05-vulkan-runtime.tex) |
| Unified pipeline management, cache and diagnostics | [src/render/gpu/pipeline/README.md](src/render/gpu/pipeline/README.md), [handbook ch. 6](docs/handbook/chapters/runtime/06-pipeline-management.tex) |
| Unified incremental ray traversal and adaptive light transport | [docs/handbook/chapters/geometry/12-ray-visibility-and-transport.tex](docs/handbook/chapters/geometry/12-ray-visibility-and-transport.tex), [shaders/includes/octree/README.md](shaders/includes/octree/README.md) |
| Octree raymarch, displacement and SVSO | [docs/handbook/chapters/geometry/10-octree-raymarcher.tex](docs/handbook/chapters/geometry/10-octree-raymarcher.tex), [docs/handbook/chapters/materials/17-svso.tex](docs/handbook/chapters/materials/17-svso.tex) |
| Procedural 3D materials, SDF graph studio and Lab | [docs/specs/procedural_materials.md](docs/specs/procedural_materials.md), [docs/specs/procedural_sdf_studio.md](docs/specs/procedural_sdf_studio.md), [handbook ch. 13–14](docs/handbook/chapters/materials/13-procedural-materials.tex) |
| Renderer inventory, pass order, culling | [src/render/scene/README.md](src/render/scene/README.md) |
| Terrain/water raymarch and SDF shadows | [src/render/passes/octree/README.md](src/render/passes/octree/README.md) |
| Sky, atmosphere, clouds, celestial sphere | [src/render/passes/sky/README.md](src/render/passes/sky/README.md) |
| Light, weather, seasons and time of day | [src/world/weather/README.md](src/world/weather/README.md), [src/world/lighting/README.md](src/world/lighting/README.md) |
| Post-processing composite | [src/render/passes/post/README.md](src/render/passes/post/README.md) |
| Vegetation and impostors | [src/render/passes/vegetation/README.md](src/render/passes/vegetation/README.md) |
| GLSL sources and shared includes | [shaders/README.md](shaders/README.md) |
| Octree, tessellation, LOD, threading | [src/geometry/octree/README.md](src/geometry/octree/README.md) |
| SDF primitives, operations, effects and painters | [src/geometry/sdf/README.md](src/geometry/sdf/README.md), [src/geometry/brushes/README.md](src/geometry/brushes/README.md) |
| Procedural catalogs, studio data and audio analysis | [src/geometry/procedural/README.md](src/geometry/procedural/README.md), [src/core/audio/README.md](src/core/audio/README.md) |
| GPU services (video decode, impostors, topology compute, particles, noise) | [src/render/README.md](src/render/README.md), [src/render/gpu/resources/README.md](src/render/gpu/resources/README.md), [src/render/passes/README.md](src/render/passes/README.md) |
| Application controllers and profiling | [src/app/README.md](src/app/README.md) |
| Scene tabs, loaders and document model | [src/world/scenes/README.md](src/world/scenes/README.md), [src/app/scenes/README.md](src/app/scenes/README.md) |
| `.vkscene` scene document format and built-in library | [docs/specs/scene-document.md](docs/specs/scene-document.md), [assets/scenes/README.md](assets/scenes/README.md), [src/world/scenes/document/README.md](src/world/scenes/document/README.md) |
| Open World terrain generators (Classic fBM / Fibonacci Curves) | [docs/specs/open_world_terrain.md](docs/specs/open_world_terrain.md), [docs/reports/open_world_fibonacci_terrain.tex](docs/reports/open_world_fibonacci_terrain.tex), [src/world/terrain/README.md](src/world/terrain/README.md) |
| Desert plant system and biome | [docs/specs/plants.md](docs/specs/plants.md), [src/world/plants/README.md](src/world/plants/README.md) |
| Hierarchical material mixing and vegetation rules | [src/geometry/materials/README.md](src/geometry/materials/README.md), [src/world/vegetation/README.md](src/world/vegetation/README.md), [docs/specs/material_mixing.md](docs/specs/material_mixing.md) |
| Procedural Texture Lab, composition and presets | [docs/specs/procedural_texture_lab.md](docs/specs/procedural_texture_lab.md), [src/geometry/procedural/lab/README.md](src/geometry/procedural/lab/README.md), [src/ui/widgets/README.md](src/ui/widgets/README.md) |
| GPU procedural materials and Dynamic Materials scene | [docs/specs/procedural_materials.md](docs/specs/procedural_materials.md), [src/geometry/procedural/README.md](src/geometry/procedural/README.md), [src/ui/widgets/README.md](src/ui/widgets/README.md), [handbook ch. 13](docs/handbook/chapters/materials/13-procedural-materials.tex) |
| Input, events, controllers | [src/core/events/README.md](src/core/events/README.md), [src/ui/input/README.md](src/ui/input/README.md) |
| Camera, height fields, geometry | [src/core/math/README.md](src/core/math/README.md) |
| Shared plain-data types and settings | [src/core/types/README.md](src/core/types/README.md) |
| 3D models, trees and foliage | [src/world/README.md](src/world/README.md), [src/world/trees/README.md](src/world/trees/README.md) |
| Font-to-SDF 3D text | [src/geometry/text/README.md](src/geometry/text/README.md), [docs/specs/text-sdf.md](docs/specs/text-sdf.md) |
| ImGui widgets | [src/ui/widgets/README.md](src/ui/widgets/README.md) |
| Headless/streaming server and agent API | [src/server/README.md](src/server/README.md) |
| Test scripts and acceptance sweeps | [scripts/README.md](scripts/README.md), [tests/README.md](tests/README.md) |
| Textures, video, sounds and other assets | [assets/textures/README.md](assets/textures/README.md), [assets/osm/heightmaps/README.md](assets/osm/heightmaps/README.md), [assets/osm/forest/README.md](assets/osm/forest/README.md), [assets/videos/README.md](assets/videos/README.md), [sounds/README.md](sounds/README.md), [assets/fonts/README.md](assets/fonts/README.md), [assets/svg/README.md](assets/svg/README.md) |
| Release notes | [changelogs/README.md](changelogs/README.md) |
| Build/run logs and capture convention | [logs/README.md](logs/README.md) |
| Agent/contributor instructions | [AGENTS.md](AGENTS.md) |

### Keeping documentation current

Documentation is part of the change, not an afterthought:

- **Every code change updates the affected `README.md` in the same commit.**
  That includes this file when the feature list, build flow or documentation
  map changes, and the `README.md` of a subfolder whose contents or behaviour
  changed.
- Add, rename or delete a file: update the folder's contents table. Change a
  pass, binding, format, environment variable or class responsibility: update
  the prose and every parent or sibling index that points to it.
- Change a public class, method, struct, enum, shader function, binding or entry
  point: update the folder's `API.md` in the same change, then the README if the
  overview changed. Keep `API.md` signature-level and the README descriptive;
  do not let one duplicate the other.
- Update the relevant handbook chapter in `docs/handbook/chapters/` when a
  mechanism, algorithm, layout, runtime control, debug view, measurement or
  design decision changes; keep figures reproducible and remove stale sections.
  Build and verify the book with `make docs` (output `logs/handbook/main.pdf`).
- Keep archival performance/RenderDoc/dead-code reports under `docs/reports/`
  (following their README evidence specification and `performance.md`
  template); build report PDFs under `logs/reports/`, never beside sources.
  Reports are historical snapshots and must not contradict current handbook
  claims or be presented as live behaviour.
- Prefer the folder README for local detail and keep this page short. If a
  section here grows beyond a summary, move it to the owning folder and leave a
  link.
- AI agents must treat this as part of the definition of done, together with a
  clean `make -j8 debug` and a successful `make docs`; the rule is repeated in
  [AGENTS.md](AGENTS.md) ("Documentation" and "Before Finishing Any Task").

## License

See [LICENSE](LICENSE) for details.

## Thanks

It's a great pleasure to develop this project which started before I adopted AI. 

The current moments we are living it's a new era for the Humans, a new industrial revolution.

There are engineers and artists I admire and gave me a lot of inspiration but I can't be grateful to them the same way I am grateful with God, above all, whithout Him I wouldn't be living this current era where our imagination materializes at the distance of a prompt. 

Thank you God!

To the three donors who contributed anonymously: from the deepest part of my heart, a great thank you. I will accumulate the donations to buy a new computer so I can push AI to the limits of reality and imagination. Feel free to leave a message when donating.

### Donators

- Anonymous — 65,536 sats (~31 €), Dec 13
- Anonymous — 8,192 sats (~4 €), Dec 15
- Anonymous — 16,384 sats (~8 €), Dec 24

Thank you Inigo Quilez ;-)
Thank you Android Jones ;-)
Thanks to you, that read this, if you have suggestions and new ideas, feel free to enter in contact with me.

If you love what you do, you don't get tired.

Phase 15 adds an optional persistent wildlife and animal ecosystem simulation
(`src/world/wildlife/` + `src/render/passes/wildlife/`) integrated with Open
World/World Genesis and existing ecological/environmental fields; see
`docs/specs/wildlife-ecosystem-simulation.md` and
`docs/reports/wildlife_ecosystem_simulation.tex`; Task 02's material/numerical
correctness foundation is documented in
`docs/reports/wildlife_anatomy_biomechanics_task02_material_correctness.tex`;
Task 03's species-specific anatomy schema/builders and Task 04's hierarchical
procedural articulation, explicit species gaits and ground contact are
documented in `docs/reports/wildlife_anatomy_biomechanics_task03_species_anatomy.tex`
and `docs/reports/wildlife_anatomy_biomechanics_task04_articulation_gaits.tex`.

Phase 16 adds an optional persistent insect, pollination, soil-organism and
mycorrhizal-network ecology (`src/world/insects/` +
`src/render/passes/insects/`) integrated with Open World/World Genesis, the
existing ecological world's flowering/pollination/soil state and wildlife
food-web provider; see `docs/specs/insect-ecology-pollination-soil-networks.md`
and `docs/reports/insect_ecology_pollination_soil_networks.tex`.
