# Animation projects (`.vkanim`)

Authoritative library of tracked Animation Studio project documents. The build
stages this directory into `bin/assets/animations/` alongside
`assets/scenes/`. Every project references its `.vkscene` scene document
relative to the repository root in `scene.path` and mirrors the same
`{path, title, contentVersion}` record in
`sceneRecipe.sceneConfiguration.sourceScene`. Scene geometry and GPU payloads
are never stored in `.vkanim` files; the referenced `.vkscene` document and
its scene program reconstruct the scene. Every sequence includes the single
bottom-left 480 px tall transparent looping `branding-banner` overlay
(`assets/branding/developed-by-banner.webm`; `x=0, y=0, width=0` proportional
width 853.333 px at 480 px height, start 0, `chromaKey=false`, `blendMode=screen`), decoded as
VP9 alpha (`yuva420p`) through FFmpeg's forced `libvpx-vp9` decoder. Projects
whose `branding-banner` overlay exactly matches the legacy default green-keyed
MP4 layer (similarity 0.60 / smoothness 0.20) auto-migrate on load to the WebM
and `chromaKey=false`; tracked files are not bulk-rewritten. Banner projects
use new `*_banner.mp4` video paths so old clean MP4 exports stay preserved
under `output/animations/`. The `human_anatomy_validation` stills project is
the deliberate clean exception with empty overlays.

| Project | Referenced scene document | Rendered video |
|---|---|---|
| `brick_text_v051.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=brick_text`; v0.5.1 sign with glyph `1`, 64 cells/128 bodies, finish about 2.79 s) | `assets/scenes/brick-text-cinematic.vkscene` | `output/animations/brick_text_v051_banner.mp4` |
| `brick_text_v050.vkanim` (preserved legacy v0.5.0 asset) | `assets/scenes/brick-text-cinematic.vkscene` | `output/animations/brick_text_v050.mp4` (preserved legacy export) |
| `procedural_biomes.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=procedural_biomes`) | `assets/scenes/procedural-biome-text.vkscene` | `output/animations/procedural_biomes_banner.mp4` |
| `main_grass_forest_4s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=main|main_forest|main_grass_forest|main-forest`) | `assets/scenes/main.vkscene` | `output/animations/main_grass_forest_4s_banner.mp4` (project also copied to `output/animations/main_grass_forest_4s.vkanim`) |
| `brick_wall_destruction.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=wall_destruction`) | `assets/scenes/wall-destruction.vkscene` | `output/animations/brick_wall_destruction_banner.mp4` |
| `real_brick_wall_destruction.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=real_brick_wall`) | `assets/scenes/real-brick-wall-destruction.vkscene` | `output/animations/real_brick_wall_destruction_banner.mp4` |
| `football_stadium_spring_flyby.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=football_stadium`; 8 s main-entrance/tunnel/360°/roof fly-out) | `assets/scenes/football-stadium.vkscene` | `output/animations/football_stadium_spring_flyby_banner.mp4` |
| `football_stadium_night_flyby.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=football_stadium_night`) | `assets/scenes/football-stadium.vkscene` | `output/animations/football_stadium_night_flyby_banner.mp4` |
| `stadium_human_walk_8s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=stadium_human_walk|stadium-human-walk|stadium_walk|stadium-walk|football_stadium_human_walk|football-stadium-human-walk`; 8 s entrance tunnel -> follow/orbit walking human -> west goal swoop -> roof exit aerial, 135 full-anatomy Character tracks, 480 px WebM banner) | `assets/scenes/football-stadium-human-walk.vkscene` | `output/animations/stadium_human_walk_8s_banner.mp4` (project also copied to `output/animations/stadium_human_walk_8s.vkanim`) |
| `madeira_river_cinematic.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=madeira_river\|madeira-river\|madeira_cinematic\|madeira-cinematic`; 8 s aerial -> Ribeira da Janela valley descent with tropical vegetation) | `assets/scenes/madeira-river-cinematic.vkscene` | `output/animations/madeira_river_cinematic_banner.mp4` |
| `human_walk_4s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=human_walk`, 150 multilayer-anatomy tracks: 86 gait-articulated bones incl fingers/toes/vertebrae/clavicles, 24 muscle activations, toe/arch/hand/fat/breath/heartbeat channels, camera/environment, banner; companion `human_walk_in_place_4s.vkanim`; `VULKAN_ANIMATION_PROJECT_OUTPUT` redirects) | `assets/scenes/human-character.vkscene` | `output/animations/human_walk_4s_banner.mp4` / `human_walk_in_place_4s_banner.mp4` |
| `matrix_sphere.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=matrix_sphere`) | `assets/scenes/matrix-sphere.vkscene` | `output/animations/matrix_sphere_banner.mp4` (project also copied to `output/animations/matrix_sphere.vkanim`) |
| `brush_showcase.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=brush_showcase|brush-showcase|brush_showcase_cinematic|brush-showcase-cinematic`; 700 frames / 23.3333 s at 30 FPS, 1920x1080 streaming H.264/AAC, 7 brushes / 23 real `ApplyBrush` strokes, 16 timed caption/title overlays, 7 measured anatomical narration segments under `assets/animations/brush_showcase/voice/`; companion `brush_showcase.srt`) | `assets/scenes/brush-showcase.vkscene` | `output/animations/brush_showcase.mp4` (validated by `scripts/validate_brush_showcase.py`; reproducible via `scripts/render_brush_showcase.sh`) |

The Brush Showcase assets under `brush_showcase/voice/` (seven WAVs, seven
timing JSONs, `narrator.vkvoice` and `narration_manifest.json`) are generated
once by `scripts/generate_brush_showcase_voice.sh` using only the existing
anatomical `BuiltinFormantSpeechProvider`; renders reuse them and never
re-synthesize speech. See `docs/specs/brush-showcase.md`.

Rendered MP4s and render manifests remain under `output/animations/`.
Banner-overlay exports use new `*_banner.mp4` filenames so existing clean
`output/animations/*.mp4` files are never overwritten. The autotest modes
(`brick_text`, `procedural_biomes`, `matrix_sphere`, `main` / `main_forest` /
`main_grass_forest` / `main-forest`, `wall_destruction`, `real_brick_wall`,
`football_stadium`, `football_stadium_night`, `human_walk`,
`human_walk_in_place`, `madeira_river` / `madeira-river` / `madeira_cinematic` /
`madeira-cinematic`, `stadium_human_walk` / `stadium-human-walk` / `stadium_walk` /
`stadium-walk` / `football_stadium_human_walk` / `football-stadium-human-walk`,
`brush_showcase` / `brush-showcase` / `brush_showcase_cinematic` /
`brush-showcase-cinematic`) keep `VULKAN_ANIMATION_OUTPUT` as the render output
directory (default `output/animations`) and save their `.vkanim` projects to
this directory by default. The separate `human_anatomy_validation` autotest writes 36 clean inspection
stills (one per catalogue view), `manifest.json` and
`human_anatomy_validation.vkanim` into `VULKAN_ANIMATION_OUTPUT` (it does not add a
tracked project to this directory). `scripts/render_cinematics.sh` supports targets `brick_text`,
`procedural_biomes`, `matrix_sphere`, `main`, `human_walk`,
`human_walk_in_place`, `football_stadium_spring`, `football_stadium_night`,
`wall_destruction`, `real_brick_wall`, `madeira_river`, `stadium_human_walk` and `all`; with no
arguments it renders the four original 4 s banner MP4s and refreshes their
project copies, verifying resolution/frames/duration/codec with `ffprobe` and
scanning logs for validation errors. Set
`VULKAN_ANIMATION_PROJECT_OUTPUT=<dir>` to redirect saved projects (for
example to a scratch log directory). The server and editor APIs still list
and load legacy `output/animations/*.vkanim` projects as a fallback after
this directory.
