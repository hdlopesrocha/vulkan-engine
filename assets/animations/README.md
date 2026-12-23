# Animation projects (`.vkanim`)

Authoritative library of tracked Animation Studio project documents. The build
stages this directory into `bin/assets/animations/` alongside
`assets/scenes/`. Every project references its `.vkscene` scene document
relative to the repository root in `scene.path` and mirrors the same
`{path, title, contentVersion}` record in
`sceneRecipe.sceneConfiguration.sourceScene`. Scene geometry and GPU payloads
are never stored in `.vkanim` files; the referenced `.vkscene` document and
its scene program reconstruct the scene. Every sequence includes the single
bottom-left 480 px tall green-keyed looping `branding-banner` overlay
(`assets/branding/developed-by-banner.mp4`; proportional width 853.333 px).

| Project | Referenced scene document | Rendered video |
|---|---|---|
| `brick_text_v051.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=brick_text`; v0.5.1 sign) | `assets/scenes/brick-text-cinematic.vkscene` | `output/animations/brick_text_v051_banner.mp4` |
| `brick_text_v050.vkanim` (preserved legacy v0.5.0 asset) | `assets/scenes/brick-text-cinematic.vkscene` | `output/animations/brick_text_v050.mp4` (preserved legacy export) |
| `procedural_biomes.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=procedural_biomes`) | `assets/scenes/procedural-biome-text.vkscene` | `output/animations/procedural_biomes_banner.mp4` |
| `main_grass_forest_4s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=main|main_forest|main_grass_forest|main-forest`) | `assets/scenes/main.vkscene` | `output/animations/main_grass_forest_4s_banner.mp4` (project also copied to `output/animations/main_grass_forest_4s.vkanim`) |
| `brick_wall_destruction.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=wall_destruction`) | `assets/scenes/wall-destruction.vkscene` | `output/animations/brick_wall_destruction_banner.mp4` |
| `real_brick_wall_destruction.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=real_brick_wall`) | `assets/scenes/real-brick-wall-destruction.vkscene` | `output/animations/real_brick_wall_destruction_banner.mp4` |
| `football_stadium_spring_flyby.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=football_stadium`; 8 s main-entrance/tunnel/360°/roof fly-out) | `assets/scenes/football-stadium.vkscene` | `output/animations/football_stadium_spring_flyby_banner.mp4` |
| `football_stadium_night_flyby.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=football_stadium_night`) | `assets/scenes/football-stadium.vkscene` | `output/animations/football_stadium_night_flyby_banner.mp4` |
| `madeira_river_cinematic.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=madeira_river\|madeira-river\|madeira_cinematic\|madeira-cinematic`; 8 s aerial -> Ribeira da Janela valley descent with tropical vegetation) | `assets/scenes/madeira-river-cinematic.vkscene` | `output/animations/madeira_river_cinematic_banner.mp4` |
| `human_walk_4s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=human_walk`, 150 multilayer-anatomy tracks; companion `human_walk_in_place_4s.vkanim`; `VULKAN_ANIMATION_PROJECT_OUTPUT` redirects) | `assets/scenes/human-character.vkscene` | `output/animations/human_walk_4s_banner.mp4` / `human_walk_in_place_4s_banner.mp4` |
| `matrix_sphere.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=matrix_sphere`) | `assets/scenes/matrix-sphere.vkscene` | `output/animations/matrix_sphere_banner.mp4` (project also copied to `output/animations/matrix_sphere.vkanim`) |

Rendered MP4s and render manifests remain under `output/animations/`.
Banner-overlay exports use new `*_banner.mp4` filenames so existing clean
`output/animations/*.mp4` files are never overwritten. The autotest modes
(`brick_text`, `procedural_biomes`, `matrix_sphere`, `main` / `main_forest` /
`main_grass_forest` / `main-forest`, `wall_destruction`, `real_brick_wall`,
`football_stadium`, `football_stadium_night`, `human_walk`,
`human_walk_in_place`, `madeira_river` / `madeira-river` / `madeira_cinematic` /
`madeira-cinematic`) keep `VULKAN_ANIMATION_OUTPUT` as the render output directory
(default `output/animations`) and save their `.vkanim` projects to this directory by
default. The separate `human_anatomy_validation` autotest writes clean inspection
stills (`frame_000.png`..`frame_010.png`), `manifest.json` and
`human_anatomy_validation.vkanim` into `VULKAN_ANIMATION_OUTPUT` (it does not add a
tracked project to this directory). `scripts/render_cinematics.sh` (with no arguments) renders the four
tracked banner MP4s and refreshes their project copies. Set
`VULKAN_ANIMATION_PROJECT_OUTPUT=<dir>` to redirect saved projects (for
example to a scratch log directory). The server and editor APIs still list
and load legacy `output/animations/*.vkanim` projects as a fallback after
this directory.
