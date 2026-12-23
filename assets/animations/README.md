# Animation projects (`.vkanim`)

Authoritative library of tracked Animation Studio project documents. The build
stages this directory into `bin/assets/animations/` alongside
`assets/scenes/`. Every project references its `.vkscene` scene document
relative to the repository root in `scene.path` and mirrors the same
`{path, title, contentVersion}` record in
`sceneRecipe.sceneConfiguration.sourceScene`. Scene geometry and GPU payloads
are never stored in `.vkanim` files; the referenced `.vkscene` document and
its scene program reconstruct the scene.

| Project | Referenced scene document | Rendered video |
|---|---|---|
| `brick_text_v050.vkanim` | `assets/scenes/brick-text-cinematic.vkscene` | `output/animations/brick_text_v050.mp4` |
| `procedural_biomes.vkanim` | `assets/scenes/procedural-biome-text.vkscene` | `output/animations/procedural_biomes.mp4` |
| `main_grass_forest_4s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=main|main_forest|main_grass_forest|main-forest`) | `assets/scenes/main.vkscene` | `output/animations/main_grass_forest_4s.mp4` (project also copied to `output/animations/main_grass_forest_4s.vkanim`) |
| `brick_wall_destruction.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=wall_destruction`) | `assets/scenes/wall-destruction.vkscene` | `output/animations/brick_wall_destruction.mp4` |
| `real_brick_wall_destruction.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=real_brick_wall`) | `assets/scenes/real-brick-wall-destruction.vkscene` | `output/animations/real_brick_wall_destruction.mp4` |
| `football_stadium_spring_flyby.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=football_stadium`) | `assets/scenes/football-stadium.vkscene` | `output/animations/football_stadium_spring_flyby.mp4` |
| `football_stadium_night_flyby.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=football_stadium_night`) | `assets/scenes/football-stadium.vkscene` | `output/animations/football_stadium_night_flyby.mp4` |
| `human_walk_4s.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=human_walk`; companion `human_walk_in_place_4s.vkanim`) | `assets/scenes/human-character.vkscene` | `output/animations/human_walk_4s.mp4` |
| `matrix_sphere.vkanim` (written by `VULKAN_ANIMATION_AUTOTEST=matrix_sphere`) | `assets/scenes/matrix-sphere.vkscene` | `output/animations/matrix_sphere.mp4` (project also copied to `output/animations/matrix_sphere.vkanim`) |

Rendered MP4s and render manifests remain under `output/animations/`. The
autotest modes (`brick_text`, `procedural_biomes`, `matrix_sphere`, `main` /
`main_forest` / `main_grass_forest` / `main-forest`, `wall_destruction`,
`real_brick_wall`,
`football_stadium`, `football_stadium_night`, `human_walk`) keep
`VULKAN_ANIMATION_OUTPUT` as the render output
directory (default `output/animations`) and save their `.vkanim` projects to
this directory by default. `scripts/render_cinematics.sh` (with no arguments)
renders the four tracked MP4s and refreshes their project copies. Set `VULKAN_ANIMATION_PROJECT_OUTPUT=<dir>` to
redirect saved projects (for example to a scratch log directory). The server
and editor APIs still list and load legacy `output/animations/*.vkanim`
projects as a fallback after this directory.

