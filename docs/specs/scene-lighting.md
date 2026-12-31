# Scene-owned lighting and weather

Every scene tab in the engine owns its own lighting and weather document. There
is no application-global light collection and no shared mutable light instance:
creating, editing or deleting a light affects only the scene that owns it, and
switching tabs restores that scene's configuration.

## Documents

| Owner | Type | Contents |
|---|---|---|
| `Scene` | `lighting::LightCollection` (`src/world/lighting/`) | Stable ids, names, enabled/shadow flags and typed `DirectionalLight`/`PointLight` instances. |
| `Scene` | `SceneEnvironment` (`src/world/scenes/SceneEnvironment.hpp`) | The scene's own `weather::WeatherSystem`, plus authored `SkySettings`, `CloudSettings`, `AtmosphereSettings`, per-layer `WaterSettings` and `WindSettings`. |
| `SceneTab` | `World` + `Camera` | One tab maps to one `LocalScene` document (or the remote override), so each tab keeps its lights/weather independently. |

`Scene::lights()` and `Scene::environment()` are the only scene accessors the
renderer/editor use. The authored light entries live in the built-in
`assets/scenes/*.vkscene` documents (see `docs/specs/scene-document.md`);
`SceneLightPresets` replaces the collection from the document when a tab is
created or changes type (or from a loaded `.vkscene` file). An in-place
regeneration of the same type keeps edited lights; the Lighting Test
`VULKAN_LIGHT_PROFILE`/`VULKAN_LIGHT_COUNT` benchmark overrides run after the
authored preset.

## Rendering flow

1. `MyApp::preRenderPass` calls `fillLightingUniform(ubo, activeScene.lights())`
   once per frame. Only enabled lights are packed (max 4 directional, 32
   point); the first enabled directional is mirrored into the legacy
   `lightDirection`/`lightElevation`/`lightColor` fields used by the sky, water,
   raster surfaces and diffuse GI. `MyApp::updateMoonRuntime()` derives the
   active scene's `weather::MoonRuntime` once per frame and appends the
   scene-owned `DirectionalLightUniform moonLight` entry to the same UBO from
   the scene's `MoonSettings`, live Sun direction and `AtmosphereSettings`
   (never a global light).
2. The octree raymarch shading loops `ubo.lightCounts.x/y`:
   - directional: `L = -direction`, `N·L`, material diffuse/specular and
     `solidShadowTrace` (SDF sun shadow); direct specular is attenuated by the
     cavity AO and the environment reflection blends the mirror sky sample
     toward an average sky radiance with increasing roughness while retaining a
     small rough Fresnel floor;
   - point: surface-to-light vector, distance, normalized `L`, distance
     attenuation `1/(kc + kl*d + kq*d²)`, optional range cutoff, material
     diffuse/specular and a finite `solidShadowTraceRange` that stops at the
     light distance.
   - derived Moon: the appended `ubo.moonLight` uses the same solid lighting
     loop and SDF shadow call site, with physical Moon direction, radiometric
     phase/distance/transmittance radiance, optional cloud transmittance and a
     per-light shadow softness (`moonLight.params.y`); Moon shadows are skipped
     while the Sun is above the horizon to avoid a second shadow march.
     Climate-simulation evaluation fills `state.moon.azimuthDeg`,
     `elevationDeg` and `orbitPhaseDeg` (with `autoOrbit=false`) from the
     computed lunar state before the preset modulation is applied once.
3. Disabled lights are not uploaded and cost no shader work.
4. Tiled scene windows upload each pane's own scene lights into that pane's UBO,
   so two open scenes never share a sun.
5. Raster paths (vegetation, foliage, tree impostors, video, SDF effects,
   droplets, brush preview) read the scene-owned first directional from the same
   UBO; point lights are evaluated by the ray-marched solid shading, which is
   the engine's terrain/water renderer.
6. Impostor atlas capture keeps its fixed bake key; that pass generates
   appearance atlases rather than rendering a scene, and `TreeImpostor.frag`
   re-lights the billboards from the live scene UBO.

## Scene switching

- `prepareTabSwitch` finishes the outgoing scene's weather transition and
  mirrors the live sky/cloud/atmosphere/water/wind blocks into its
  `SceneEnvironment`.
- `finishTabSwitch` restores the incoming scene's blocks into the live renderer
  widgets and rebinds that scene's `WeatherSystem`, snow/dust pointers and Light
  widget to the active light collection.
- The Light widget resolves its selection by id every frame; an id from the
  outgoing scene is dropped and the list is refreshed from the incoming
  collection. The Weather window's weather panels always edit the active scene.
- Headless `VULKAN_SEASON`/`VULKAN_WEATHER`/`VULKAN_TIME`/`VULKAN_SUN` and the
  sky/cloud/atmosphere overrides are reasserted after a switch so capture runs
  remain deterministic.

## Per-scene light configurations

| Scene | Directional | Point lights |
|---|---|---|
| Empty | Sun, az 225°, elev 35°, `(1, 1, 0.9)`, 1.0 | — |
| Main | Sun, az 225°, elev 35°, `(1, 1, 0.9)`, 1.0 | — |
| Open World | Sun, az 210°, elev 40°, `(1, 0.98, 0.92)`, 1.05 | — |
| Lisbon | Sun, az 240°, elev 42°, `(1, 0.94, 0.82)`, 1.15 | — |
| Madeira | Sun, az 200°, elev 50°, `(1, 0.97, 0.88)`, 1.1 | — |
| Test | Studio Key, az 45°, elev 35°, white, 1.0 | Warm Fill `(130, 90, 80)` `(1, 0.72, 0.45)` 90, `(1, 0.09, 0.032)`, range 500 |
| Music | Stage Key, az 300°, elev 25°, `(1, 0.72, 0.95)`, 0.85 | Overhead Magenta `(0, 360, 0)` `(1, 0.25, 0.85)` 2200, `(1, 0.05, 0.008)`, range 1400 |
| Pattern Test | Pattern Key, az 135°, elev 55°, `(0.9, 0.95, 1)`, 1.0 | — |
| Blend Test | Blend Key, az 180°, elev 30°, `(1, 0.9, 0.8)`, 1.05 | — |
| Displacement Test | Displacement Key, az 60°, elev 35°, white, 1.1 | — |
| Lighting Test | Key Sun, az 215°, elev 38°, `(1, 0.95, 0.86)`, 1.0 | Red Key, Green Rim, Blue Top, Warm Low, Cyan Side (below) |

The directional values are authored as elevation **above** the horizon; the
stored direction points from the light toward the scene (negative Y for a sun
above the horizon), matching the weather model and the Light widget.

## Lighting Test scene

Registered as `lighting-test` (`src/world/scenes/SceneDocumentScene.hpp`; `File >
Generate Scene > Lighting Test`, a new tab, or `VULKAN_LIGHTING_TEST=1`). The
geometry is a 1200 x 40 x 1200 ground slab plus a sphere, an axis-aligned box, a
tilted box, a vertical capsule, a horizontal cylinder and an upright torus, at
different heights/orientations so shadows land on the ground and on neighbouring
objects.

Initial point lights (all shadows enabled unless noted):

| Name | Position | Colour | Intensity | Attenuation `(kc, kl, kq)` | Range |
|---|---|---|---|---|---|
| Red Key | `(-300, 160, 180)` | `(1, 0.08, 0.05)` | 1200 | `(1, 0.09, 0.032)` | 800 |
| Green Rim | `(300, 120, -160)` | `(0.08, 1, 0.12)` | 1100 | `(1, 0.09, 0.032)` | 800 |
| Blue Top | `(0, 420, 0)` | `(0.12, 0.25, 1)` | 2200 | `(1, 0.05, 0.008)` | 1400 |
| Warm Low | `(80, 30, 360)` | `(1, 0.45, 0.08)` | 700 | `(1, 0.14, 0.07)` | 600 |
| Cyan Side | `(-360, 70, -40)` | `(0.05, 0.85, 1)` | 900 | `(1, 0.09, 0.032)` | 700 |

### Reproducible configurations

All configurations use the normal Lights tab; there is no test-only lighting
path. The scene is regenerated with `VULKAN_LIGHTING_TEST=1` (or the menu) for
each comparison, then the listed lights are toggled/moved:

1. **Directional only** — disable all five point lights.
2. **Single point light** — disable the Key Sun and all points except Red Key.
3. **Multiple point lights** — disable the Key Sun; enable Red/Green/Blue.
4. **Directional + points** — the initial configuration.
5. **Point colours** — keep three points; set their colours to red/green/blue
   at equal intensity to compare the tint.
6. **Different distances** — move Red Key from 100 to 900 units from the centre
   box and observe the `1/d²` falloff.
7. **Attenuation configurations** — set Red Key `(1,0,0)` constant,
   `(1,0.09,0)` linear, `(1,0,0.032)` quadratic and compare at the same position.
8. **Overlapping shadows** — enable all points with Blue Top above the centre
   and Red/Green at opposite sides; shadows overlap on the slab and boxes.
9. **Above/below/beside** — move Warm Low below the slab (`y = -60`), Cyan Side
   beside it and Blue Top above it; verify finite shadows do not pick up
   geometry beyond the light.
10. **Moving light** — enable only Red Key and drag its position around the
    static geometry; illumination and shadow move continuously.
11. **Changing direction** — use the Key Sun azimuth/elevation sliders (or the
    preset buttons) while points are off.
12. **Enable/disable** — toggle each light's Enabled checkbox; disabled lights
    stop contributing immediately.
13. **Create/delete** — create a new Point Light, move it, duplicate it, rename
    it, then delete both; the scene's count changes without touching other tabs.

Switch to any other tab and back between steps to verify the configuration was
retained. Open the same scene in a second tab and edit one copy; the other must
keep its own light count and positions.

For headless performance runs the preset also accepts
`VULKAN_LIGHT_PROFILE=directional|point|points|mixed` (selects the initial
collection; `point` keeps one point and no directional, `points` keeps the five
points and no directional) and `VULKAN_LIGHT_COUNT=<0..32>` (replaces the point
set with a deterministic ring of that many lights). These select only the
initial data; runtime control remains the Light widget.

## Serialization

`.scene` bundles (current header V9) write the scene light collection and the
complete weather document after the layers and before the raw `Settings` blob. Each light stores type, id,
name, enabled/shadow flags and its type properties (direction/colour/intensity
or position/colour/intensity/attenuation/range). The weather document stores the
authored `SkySettings`, `CloudSettings`, `AtmosphereSettings`, per-layer
`WaterSettings`, `WindSettings`, the `initialized` flag and the scene's
`WeatherSystem` state: enabled, season/scroll/preset/time of day, transition
settings, the four editable season palettes (with their aurora and dust
blocks, including `AuroraSettings::type`), snow block, live dust block and
foliage tint/strength. The enclosing scene-environment document is format
version 9 (version 7 added the atmospheric SDF repetition mask settings;
version 8 added `AuroraSettings::type` to the aurora blocks; version 9 appends
the climate profile reference/document, day duration/speed/seed and
deterministic climate clock/event state through the nested weather-system
block); the nested weather-system state is format version 6 (version 4 added
`AuroraSettings::type`, version 3 added the dust block, version 5 extends the
moon block with Moon Illusion/refraction/compression/halo/Moonlight, version 6
adds the climate/simulation fields; legacy version 5 blocks load with
Mediterranean/24-minute defaults and environment versions 1–8 decode with
prefix-compatible blocks). Borrowed renderer targets are not serialized; the live blocks are
restored and the scene's weather system is rebound after activation.

V4 files remain readable and restore lights only; V1-V3 receive the preset for
the scene type or the neutral default for a loaded file. A malformed or
size-mismatched light/weather block is rejected without replacing the current
collection/document. The weather document is deserialized on the content thread
into a pending buffer and moved into the scene on the main thread after the
build join, so the active `WeatherSystem` is never mutated while a frame may be
reading it.

## Validation

- CPU: `scripts/test_scene_lights.sh` (ownership, isolation, duplication,
  attenuation edge cases, tree emitter anchor/glow and extra point light,
  aurora/dust blends and live sanitization, dust env overrides, per-scene
  weather state, preset coverage including the Desert sun, GPU packing,
  serialization round-trip and malformed-input safety, and the Moon
  model/phase/Lambert/preset/serialize checks).
- GPU/visual: run `VULKAN_LIGHTING_TEST=1 VULKAN_HIDE_UI=1 VULKAN_SHADOWS=1
  VULKAN_BENCH_EXIT_AFTER=<n>` from `bin/`, then use the Lights tab for the
  configurations above. `VULKAN_SHADOWS=1` enables the global shadow master
  (the default Minimal preset starts with shadows off;
  `VULKAN_GRAPHICS_QUALITY=maximum` selects the full Maximum preset and
  `VULKAN_NO_SHADOWS` still overrides it). Also run the existing scene-env
  tests (`VULKAN_MAIN_SCENE`, `VULKAN_OPEN_WORLD`, ...) and check that no
  validation errors appear.

The migration was validated headless on this host for Main, Open World, Test,
Pattern Test, Blend Test, Displacement Test, Music and Lighting Test, plus a
Lighting Test → Test tab → Lighting Test switch (`VULKAN_TAB_TEST`). Lisbon and
Madeira also load with `VULKAN_NO_TREES=1 VULKAN_NO_VEG=1`; the full Lisbon
forest run reached content-ready but hit the host's existing heavy-forest
device-lost/watchdog limit on the debug build, which is independent of the
lighting path.

V5 persistence was checked end-to-end through the agent API: save the Lighting
Test scene, load the bundle, save again, and compare — the decompressed bundles
were byte-identical (including lights, weather palettes/settings, water layers
and layer renderer types).

## Performance

The light loop is bounded by the uploaded counts. Each enabled directional and
point light adds one diffuse/specular evaluation; each light with `castShadows`
adds one SDF shadow march (directional: scene shadow distance, point: finite to
the light). Disabling a light removes both the shading and the shadow work.
The CPU per-frame cost is one `fillLightingUniform()` traversal (enabled lights
only) and the existing UBO `memcpy`; scene switching copies the small
environment blocks and re-uploads the per-layer water parameters, not the
octrees or textures.

Run `scripts/test_lighting_scene.sh` after a warm build. It runs the dedicated
scene with the directional/point/points/mixed profiles and, with
`LIGHT_SCALING=1` (default), point counts 1/4/8/16/32, then records the
steady-state `[Bench]` GPU and CPU times under `logs/lighting-scene/`. The
first run after a shader edit pays the RADV cold-pipeline compile; later runs
reuse `bin/pipeline_cache.bin`. The single-pass march pipeline is compiled
lazily (only for march-telemetry debug views or a split-path fallback), so it
does not affect normal startup/frame cost.

Measured on the development host (AMD Renoir iGPU, debug build, 1280x720,
`VULKAN_SHADOWS=1`, 32 ready frames; all times in milliseconds):

| Profile | GPU | CPU UBO | CPU update | Traversal | Solid |
|---|---:|---:|---:|---:|---:|
| Directional only | 237.8 | 0.049 | 0.496 | 182.5 | 53.0 |
| One point (no directional) | 226.4 | 0.042 | 0.506 | 180.5 | 43.2 |
| Five points (no directional) | 314.5 | 0.056 | 0.572 | 178.8 | 133.0 |
| Mixed (1 directional + 5 points) | 350.7 | 0.056 | 0.520 | 181.3 | 167.0 |

| Point count (no directional) | GPU | CPU UBO | CPU update | Traversal | Solid |
|---|---:|---:|---:|---:|---:|
| 1 | 232.6 | 0.050 | 0.536 | 182.0 | 47.1 |
| 4 | 299.8 | 0.049 | 0.461 | 180.3 | 116.8 |
| 8 | 404.7 | 0.046 | 0.483 | 179.1 | 222.9 |
| 16 | 746.3 | 0.051 | 0.484 | 211.1 | 531.5 |
| 32 | 1238.6 | 0.053 | 0.520 | 208.7 | 1026.1 |

The solid shade term scales roughly linearly with the number of shadow-casting
lights (one SDF shadow march per light), while the camera traversal is
essentially unaffected. The 32-point result is dominated by 32 shadow marches
and is well above the intended interactive scene light count; the default
Lighting Test uses five. CPU preparation stays around 0.05 ms for the UBO pack
and 0.5 ms for the per-frame update across every configuration. Cold
compilation of the 704 KB split shading module after a shader edit was 259.9 s
on this APU; the warm pipeline cache reduces it to a few milliseconds.

## Volumetric sunlight pass

Directional-light shadows are also consumed by the optional volumetric sunlight
pass (`src/render/passes/volumetric/VolumetricSunlightRenderer.*`): it calls
the shared octree SDF shadow march and dynamic-SDF occluder test at air samples
between the camera and opaque depth, using the scene's first directional light
and `SkyUniform` atmosphere/cloud fields, then composites linear HDR in-scatter
and transmittance in `PostProcessRenderer` step 8 instead of the analytic
atmosphere when active. It is disabled by default and documented in
`docs/volumetric_sunlight.tex`; `assets/scenes/volumetric-sunlight.vkscene`
provides the indoor-window/building validation geometry.


## Directional floodlight spot metadata (December 2026)

Stadium floodlight banks use `DirectionalLight::setSpot(position,
beamAngleDeg, softness)` and the fixed 48-byte `DirectionalLightUniform`
record: `directionEnabled.w = 1 + cos(beam/2)`, `params.yzw = fixture world
position`, inner cone softness fixed at 35% of the outer cone, and spot colour
stored at `kSpotFlatCompatibilityScale = 0.08` so the flat compatibility path
sees legacy-scale directional fill while live shading multiplies by the
inverse 12.5 gain inside the cone. Only the authored NW bank casts shadows.
