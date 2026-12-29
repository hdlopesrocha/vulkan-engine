# Brush Showcase cinematic

The Brush Showcase is a deterministic, narrated product film that

demonstrates the real engine brush, material, Animation Studio and anatomical
voice pipeline on a dedicated authored valley. Every visible terrain change is
an actual octree brush application executed from the Animation Studio command
log; there is no pre-rendered terrain, video texture, fake displacement, editor
ImGui overlay or external/cloud TTS.

## Files

| Path | Role |
|---|---|
| `assets/scenes/brush-showcase.vkscene` | 38th built-in scene document (`sceneType` `brush-showcase`, display name **Brush Showcase**, category `Cinematics`). Authors 18 SDF objects (valley floor, cliffs, ridge, terraces, outcrops, boulders), four-light warm rig, afternoon `initialEnvironment`, `painterScale` 0.1 (10 m triplanar cycle) and disabled surface water/snow/weather-profile driver for deterministic explicit tracks. |
| `assets/animations/brush_showcase.vkanim` | Tracked reproducible Animation Studio v2 project: 700 frames / 23.3333 s at 30 FPS, 1920x1080 streaming H.264/AAC (`crf 18`, Custom quality with every override `-1` so the caller's Maximum preset is preserved), scene recipe copy, 7 brushes / 23 `ApplyBrush` records, camera/environment/preview tracks, 16 timed text overlays, 7 audio clips and 7 speech clips. |
| `assets/animations/brush_showcase.srt` | External English SRT with the complete spoken narration and exact speech-track timestamps (`brush_showcase.mp4` output directory receives a copy). |
| `assets/animations/brush_showcase/voice/` | Generated narration assets: 7 WAV files, 7 timing JSON files with word/phoneme/viseme alignment, `narrator.vkvoice` (`voice.brush_showcase_narrator`, English, builtin provider, 136 Hz, rate 0.98) and `narration_manifest.json` (measured total 15.604083 s). |
| `src/app/controllers/BrushShowcaseProject.hpp/.cpp` | CPU-only builder: manifest validation, measured schedule, scene-recipe copy, camera/environment keys, brush commands and synchronized preview tracks, composite arch, timed overlays, audio/speech tracks, SRT builder/writer and default render settings. |
| `src/app/MyApp.cpp/.hpp` | `VULKAN_ANIMATION_AUTOTEST=brush_showcase|brush-showcase|brush_showcase_cinematic|brush-showcase-cinematic` branch: requests the scene, builds/saves the project and SRT, starts the offline render; `applyValues` brush-preview host hooks and active-scene painter scale plumbing. |
| `src/app/controllers/AnimationStudioController.cpp` | Applies `brush.preview.*` tracks to `MyApp::brushManager`'s selected `BrushEntry` so the real SDF preview/composite volume renders offline without ImGui. |
| `src/app/controllers/AnimationAppSceneHost.cpp` | Animation brush records feed the real selected-brush preview entry; recipe reset applies `initialEnvironment.surfaceWater`. |
| `src/app/controllers/BrushSdfFactory.cpp/.hpp` | `applyBrushWithEffect` accepts the active scene's triplanar UV scale; `MyApp::applyBrushEventToLayer` reads `sceneConfiguration.painterScale`. |
| `src/core/animation/OverlayLayer.hpp/.cpp`, `OverlayCompositor.cpp` | Optional timed visibility windows (`startTimeSeconds`, `endTimeSeconds`) and opacity fade envelopes; legacy defaults remain visible for the whole sequence. |
| `src/core/animation/AnimationPropertyRegistry.cpp` | Registers 19 `brush.preview.*` properties (enabled, transform, SDF type, operation, material, opacity, HSV, minSize, effect fields, sweep). |
| `src/world/scenes/SceneInitialEnvironmentApplicator.cpp`, `src/app/controllers/SurfaceWaterController.cpp` | Generic `initialEnvironment.surfaceWater` block support and disabled early-out (no sparse-water allocation/rebuild for dry scenes). |
| `tests/brush_showcase_test.cpp` | 101-check CPU contract: scene document, narration profile/manifest/WAV/timing/silence, measured schedule, project/recipe/validation/asset availability, 7 brushes/23 applies/parameter edits, CPU replay determinism and round-trip, preview/camera/environment tracks, timed captions, audio/speech metadata, SRT, tracked-project reproducibility and streaming render settings. |
| `tests/brush_showcase_voice_generator.cpp`, `scripts/generate_brush_showcase_voice.sh` | CPU-only anatomical narration generator using `SpeechSynthesisService`/`BuiltinFormantSpeechProvider`; rerun only when the script changes (renders never re-synthesize). |
| `scripts/test_brush_showcase.sh` | Builds/runs the CPU contract test into `logs/brush-showcase/cpu_test.log`. |
| `scripts/render_brush_showcase.sh` | Reproducible build -> CPU test -> headless Maximum 1920x1080 render -> validation pipeline. |
| `scripts/validate_brush_showcase.py` | Validates project/commands/overlays/voice provenance, SRT, ffprobe streams, full decode, audio/voice cross-correlation sync and silence windows, and representative frames/metrics. |

## Narration (written first, synthesized once)

| # | Id | Section / caption | Spoken sentence | Expression | Measured WAV |
|---|---|---|---|---|---|
| 1 | `01_valley` | Arrival / **A QUIET VALLEY** | A quiet valley waits. | calm | 2.009771 s |
| 2 | `02_sculpt` | Sculpting / **SCULPTING NEW LAND** | A soft brush raises land. | curious | 2.173667 s |
| 3 | `03_weather` | Weathering / **WEATHERING ROCK** | Shape and noise weather stone. | curious | 2.096125 s |
| 4 | `04_carve` | Carving / **CARVING A CHANNEL** | A capsule carves a channel. | curious | 2.395104 s |
| 5 | `05_paint` | Painting / **PAINTING THE BANKS** | Paint adds sand and moss. | happy | 2.101042 s |
| 6 | `06_arch` | Composite / **COMPOSITE ARCH** | Linked forms build a stone arch. | excited | 2.322896 s |
| 7 | `07_reveal` | Reveal / **THE FINISHED WORLD** | Every change is a real stroke. | calm | 2.505479 s |

The voice profile is explicit data (`CharacterVoiceProfile`):
`voice.brush_showcase_narrator`, English, neutral accent, 136 Hz base pitch,
8.5 semitone range, 0.55 variation, 0.98 speaking rate, 0.55 resonance, 0.12
breathiness, 0.05 roughness, 0.86 intensity, 0.70 expressiveness, 0.32 s pause;
provider `"builtin"` (there is no gender field). The generator writes 16-bit
48 kHz mono WAVs via `WavCodec` and full `SpeechTiming` JSON; the manifest
stores measured PCM sample counts, duration, energy, peak, phoneme/word counts
and audio hash. `BrushShowcaseProject::loadNarrationManifest()` rejects any
non-builtin provider, missing WAV/timing asset, duration mismatch or missing
phoneme alignment.

## Measured timeline

Schedule: 1.8 s lead-in, measured segment durations, 0.55 s gap between
sentences, 2.6 s closing hold; frames are aligned at 30 FPS.

| # | Section | Speech start | Speech end | Brush actions |
|---|---|---|---|---|
| 1 | Arrival | 1.800000 s | 3.809771 s | establishing camera only |
| 2 | Sculpting | 4.359771 s | 6.533438 s | `sculpt_round`: 4 ADD stamps, falloff 2.0 -> 1.4 |
| 3 | Weathering | 7.083438 s | 9.179563 s | `weather_spur`: smooth octahedron ADD + ridged-noise pyramid ADD (material 25 -> 15) |
| 4 | Carving | 9.729563 s | 12.124667 s | `carve_capsule`: tapered-capsule REMOVE along 3 yaw/radius stamps |
| 5 | Painting | 12.674667 s | 14.775708 s | `paint_soft`: PAINT sand (8) then moss (74); `materials_box`: PAINT 15/25/0/49 fresh stone cycles |
| 6 | Composite | 15.325708 s | 17.648604 s | `arch_composite`: smooth union torus + 2 pillars minus base box; `detail_rock`: 4 ridged octahedron ADD rocks |
| 7 | Reveal | 18.198604 s | 20.704083 s | camera pull-back + warm sky/sun/cloud/fog tracks |

Total measured speech: 15.604083 s. Frame-aligned duration:
`ceil((20.704083 + 2.6) * 30) / 30 = 700 / 30 = 23.333333 s`.

## Brush command log

Seven stable brush ids, 23 complete-snapshot `ApplyBrush` applications, plus
`MoveBrush` (20), `SetBrushMaterial` (9), `SetBrushFalloff` (3),
`SetBrushOperation` (3), `ScaleBrush` (4), `RotateBrush` (2), `CreateBrush`
(7) and `RemoveBrush` (7). Applied modes cover ADD (0), REMOVE (1) and PAINT
(2); primitives cover sphere, box, octahedron, pyramid, torus and tapered
capsule; materials cover 0 (`Wall_Stone_010`), 3 (`Grass_001`), 8
(`Sand_007`), 15 (`Canyon_Rock_001`), 25 (`Rough_rock_001`), 49
(`Pebbles_005`) and 74 (`Rock_Moss_001`). Distance effects use the real
`RidgedNoiseDistort` effect (type 4) on the weathered spur and detail rocks.

The composite arch (torus radius scale 1, normalized radii (4.2, 1.05)
standing in X-Y at `(19, 4.6, -10)`, two `1.1 x 1.8 x 1.3` pillar boxes at
x = 14.8/23.2, smooth-union `k=0.45`, minus an `8 x 3.5 x 3` base box at
`(19, 0.5, -10)`) is evaluated by `CompositeBrushSdf` and its real GPU preview
program. `brush.preview.*` constant/linear tracks drive the selected
`BrushEntry` (`renderEnabled`, transform, SDF type, mode, material, opacity,
HSV, minSize, effect fields, sweep) so the engine's SDF brush volume appears
before each stamp and is hidden outside action windows and in the final reveal.

## Rendering and validation

`scripts/render_brush_showcase.sh` builds, runs the CPU contract, invokes:

```sh
cd bin
VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 VULKAN_GRAPHICS_QUALITY=maximum \
VULKAN_ANIMATION_AUTOTEST=brush_showcase \
VULKAN_ANIMATION_OUTPUT=<repo>/output/animations ../bin/app
```

and then runs `scripts/validate_brush_showcase.py`. The project uses
`streamingEncode=true` so 1080p frames feed the FFmpeg H.264/AAC encoder
directly (no multi-gigabyte PNG sequence) while the Custom render settings keep
the caller's Maximum preset (SDF shadows, reflections, refractions, diffuse
GI, clouds, displacement/tessellation and procedural material shading). The
risk/benefit and measured wall time are recorded in
`docs/brush_showcase_animation.tex` and `logs/brush-showcase/validation/`.

## Known limitations

- The narrated short film is intentionally ~23 s / 7 short sentences so a
  Maximum-quality 1920x1080 offline render is practical on the Radeon 680M
  host; all seven brushes and every demonstration family are still included
  (Painting carries two PAINT brushes; Composite carries the arch and detail
  rocks).
- The base scene is a compact authored stylized landscape of 18 SDF objects,
  not an Open World terrain bake; SDF raymarching at the Maximum reference
  tier uses 2x2 raycast pixels, and the composite arch/detail rocks carry
  voxel-scale stone facets.
- The builtin anatomical formant voice is necessarily synthetic; no neural TTS
  or cloud voice is used (the task forbids substituting the simulator).
- Phase 7 geological material formation is not present in the engine; the
  showcase demonstrates real brush operations, material painting and a
  composite landmark only.
