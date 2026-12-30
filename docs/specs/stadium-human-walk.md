# Stadium Human-Walk Cinematic (8 s)

## Purpose

An 8-second / 30 FPS / 240-frame Maximum-quality stadium shot combining the
data-driven football stadium with the multilayer-anatomy human walker:

- the camera enters through the open +Z main entrance tunnel,
- follows and orbits the human while he walks out onto the pitch toward the
  west goal,
- peels away and swoops to the west goal mouth,
- then rises through the open central roof and flies out of the stadium while
  looking back at it.

## Files

| File | Role |
|---|---|
| `assets/scenes/football-stadium-human-walk.vkscene` | Built-in scene document (`sceneType = "football-stadium-human-walk"`): the nine `.vkmodel` stadium programs and pitch configuration from `football-stadium.vkscene` plus the `sceneConfiguration.character` definition from `human-character.vkscene` and a `cinematicCharacterWalk` metadata block (`enabled`, `pitchTopY = 0.1`, start `(0, 0.1, 33)`, goal `(-52.5, 0.1, 0)`, `speed = 1.35`, `cycleSeconds = 0.9`). Required features add `dynamic-sdf`, `character`, `human-character`, `character-anatomy` and `stadium-human-walk`; dependency versions add `character-schema = 1`. |
| `src/app/controllers/StadiumHumanWalkProject.hpp/.cpp` | CPU-only Animation Studio project builder (`StadiumHumanWalkProject`): scene-recipe copy (including the character definition), editable Catmull-Rom camera position keys, per-frame human/goal/stadium look-target keys, linear FOV/roll keys, 135 full-anatomy `Character.*` tracks via `HumanWalkAnimation::appendGaitTracks()`, spring daylight environment tracks and deterministic simulation weather. |
| `src/world/characters/HumanWalkAnimation.hpp/.cpp` | Shared `appendGaitTracks(sequence, gait, durationSeconds, rootOffset, rootOrientation, inPlace)` helper refactored out of the 4 s walk project so other cuts can bake the identical 86-bone/skeleton/muscle/soft-tissue gait track set for any duration and root placement. |
| `src/app/MyApp.cpp/.hpp` | `activeSceneHasHumanCharacter()` generalises character configuration/update and dynamic-SDF body upload to any active scene document carrying a `sceneConfiguration.character` block; `VULKAN_ANIMATION_AUTOTEST=stadium_human_walk` branch requests the new scene, builds/saves `stadium_human_walk_8s.vkanim` and starts the offline render. |
| `src/world/scenes/SceneType.hpp` | `kFootballStadiumHumanWalkType = "football-stadium-human-walk"`. |
| `tests/stadium_human_walk_test.cpp`, `scripts/test_stadium_human_walk.sh` | 91-check CPU contract test (scene document, recipe, camera beats, roof clearance, gait/root tracks, banner, render settings, aliases); logs under `logs/stadium-human-walk/`. |
| `scripts/render_cinematics.sh stadium_human_walk` | Final Maximum-quality 1280x720 H.264 render/export target (`logs/stadium-human-walk/human-walk-banner/render/`), copies the project to `assets/animations/` and the MP4/project to `output/animations/`. |

## Human walker

- **Placement and path:** starts at `(0, 0.1, 33)` inside the pitch near the +Z tunnel side and
  walks straight toward the west goal `(-52.5, 0.1, 0)`, covering
  `1.35 m/s x 8 s = 10.8 m` (ends near `(-9.14, 0.1, 27.25)`). Root height is
  fixed at the pitch top `y = 0.1 m` so soles stay on the SDF turf; root yaw
  rotates the gait's local +Z forward axis along the goal direction.
- **Gait:** `CharacterGait` evaluated at every 30 FPS frame (`cycleSeconds =
  0.9 s`, `speed = 1.35 m/s`) drives root sway, pelvis offset, 86 articulated
  bones (spine/chest/neck/head, hips/knees/ankles, shoulders/elbows/wrists,
  vertebral detail, clavicles/scapulae, 28 finger/thumb phalanges and 28 toe
  phalanges), 36 dynamic anatomy channels (toe curl/arch, hand tendons/thumb
  opposition, soft-tissue fat envelope, 24 muscle activations) and 9 constant
  channels. Physiological waves use fixed 0.25 Hz breathing, 0.5 Hz soft
  tissue and 1.25 Hz heartbeat frequencies.
- **Rendering:** the existing `HumanCharacterStudioController` configures the
  character from the scene document's `character` block and uploads its dynamic
  SDF capsule/ellipsoid/rounded-box bodies through the stadium's SDF raymarch
  pass; no octree rebuild is involved.

## Camera beats

`camera.position` is a 27-key time-aware Catmull-Rom (Hermite) path;
`camera.target` is baked every frame from the deterministic human/goal/stadium
target function; FOV and roll are linear keys. World units are metres
(+X east, +Z south).

| Time | Beat | Camera position / target | FOV / roll |
|---|---|---|---|
| 0.0-1.25 s | Glide into the +Z main entrance | `(0, 2.6, 104)` -> `(0, 2.25, 44.5)` inside the open tunnel corridor (`x = 0`, `y 2.25..2.6` within the `x +/-2.7`, `y 0.2..6.2` opening) | 55 -> 51 deg, roll 0 |
| 1.4-4.2 s | Follow and orbit the walking human | 8 keys orbit the walking human at 4.2-4.5 m radius, 1.75-2.05 m height, sweeping 75 deg from the entrance side around behind to his right side; target is the human chest (`root + 1.15 m`) | 48 -> 47 deg; subtle bank -1.6 / +1.4 deg |
| 4.2-5.2 s | Peel away and aim at the goal | target eases with smoothstep from the human chest to the west goal center `(-52.5, 1.3, 0)` while the camera accelerates diagonally across the pitch | 47 -> 50 deg |
| 5.2-6.05 s | Swoop to the goal mouth | camera reaches `(-44.5, 2.6, 2.5)`, about 8.5 m in front of the goal frame, with the goal centered | 53 deg |
| 6.05-6.8 s | Rise through the open roof while looking at the goal | climbs from the goal mouth to `(-15, 26, 10)` (above the ~23.5 m roof height only inside the open central hole bounded by `|x| < 58`, `|z| < 39.5`) | 53-54 deg |
| 6.75-7.65 s | Widen target to the whole stadium | target eases from the goal to stadium center `(0, 4, 0)` as the camera continues up/out | 54 -> 58 deg, exit bank -2.5 / +1.5 deg |
| 7.65-8.0 s | Exterior fly-out looking at the stadium | ends at `(114, 70, 82)` outside the roof footprint with `camera.target = (0, 4, 0)` | 58 deg, roll 0 |

The CPU test checks corridor containment, orbit radius/height/angular sweep,
target matching, goal-mouth distance, roof-slab clearance, per-frame camera
translation/look-rotation smoothness, and the final exterior framing.

## Project and render settings

- One sequence **Entrance Follow Goal Exit**, 8.0 s, 30 FPS, 240 frames, cut,
  default bottom-left 480 px transparent VP9-alpha WebM `branding-banner`
  overlay (`OverlayLayer::brandingDefaults()`).
- `1280x720`, H.264 MP4, CRF 18, audio disabled, `Custom` quality with `-1`
  overrides (caller Maximum graphics preset preserved), `streamingEncode =
  false`; video `stadium_human_walk_8s_banner.mp4`, project
  `stadium_human_walk_8s.vkanim`.
- Project recipe copies the scene document's world size/chunk size/seed,
  `sceneConfiguration` (including the character definition) and all other
  recipe blocks, dynamic layers, object/asset manifests and features;
  `scene.path` and `sceneRecipe.sceneConfiguration.sourceScene.path` point at
  `assets/scenes/football-stadium-human-walk.vkscene`.
- Spring daylight environment tracks (Spring/Afternoon/Partly Cloudy, sun
  225 deg / 35 deg, horizon/zenith colors, cloud coverage 0.58/0.48/0.38,
  exposure 1.05, cloud time-scale and wind-speed drifts) and a matching
  deterministic simulation weather block with snow disabled.

## Running

```bash
# CPU contract (91 checks; no Vulkan device)
bash scripts/test_stadium_human_walk.sh

# Maximum-quality final render (240 frames, 1280x720, H.264 + banner)
bash scripts/render_cinematics.sh stadium_human_walk

# Single-frame preview at reduced resolution
mkdir -p logs/stadium-human-walk/preview
cd bin
VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 VULKAN_GRAPHICS_QUALITY=maximum \
VULKAN_ANIMATION_AUTOTEST=stadium_human_walk \
VULKAN_ANIMATION_PREVIEW_FRAME=90 \
VULKAN_ANIMATION_WIDTH=960 VULKAN_ANIMATION_HEIGHT=540 \
VULKAN_ANIMATION_OUTPUT="$PWD/../logs/stadium-human-walk/preview" \
VULKAN_ANIMATION_PROJECT_OUTPUT="$PWD/../logs/stadium-human-walk/preview" \
./app
```

Autotest aliases: `stadium_human_walk`, `stadium-human-walk`,
`football_stadium_human_walk`, `football-stadium-human-walk`, `stadium_walk`,
`stadium-walk`. The branch requests the registered
`football-stadium-human-walk` scene, waits for content/raymarch/procedural and
pitch-SDF readiness, builds/saves `stadium_human_walk_8s.vkanim` (default
`assets/animations/`, `VULKAN_ANIMATION_PROJECT_OUTPUT` overrides) and renders
`stadium_human_walk_8s_banner.mp4` under `VULKAN_ANIMATION_OUTPUT` (default
`output/animations`). `VULKAN_ANIMATION_WIDTH/HEIGHT` and
`VULKAN_ANIMATION_PREVIEW_FRAME` apply.

## Validation

- `scripts/test_stadium_human_walk.sh` — **91 checks, 0 failures**.
- `scripts/test_scene_documents.sh` — **436 checks, 0 failures** (45 built-in
  scene documents including `football-stadium-human-walk`).
- `scripts/test_human_character.sh` — **1,738 checks, 0 failures** (shared
  `appendGaitTracks` refactor preserves the 4 s 150-track walk project).
- **Delivered render (24 December 2026):** `output/animations/stadium_human_walk_8s_banner.mp4`
  (46,344,606 bytes, H.264 CRF 18, 1280x720, 30/1 FPS, 240 frames, 8.000 s,
  45 MB, audio disabled, bottom-left 480 px branding banner) and matching
  `output/animations/stadium_human_walk_8s.vkanim` /
  `assets/animations/stadium_human_walk_8s.vkanim` (153 tracks, single 8 s
  sequence). Render settings: `VULKAN_ANIMATION_AUTOTEST=stadium_human_walk`,
  `VULKAN_GRAPHICS_QUALITY=maximum`, `VULKAN_ANIMATION_WIDTH=1280`,
  `VULKAN_ANIMATION_HEIGHT=720`, `VULKAN_DISABLE_PROCEDURAL_SHADING=1` (avoids
  the existing RADV procedural solid-shading pipeline crash on this host; all
  Maximum shadow/reflection/refraction/GI/cloud/SDF-pitch-grass paths stay
  enabled), `VULKAN_NO_AUDIO=1`, validation layers enabled (log clean: 0
  validation errors, 0 failed frames, 198 rendered + 42 resumed PNG frames =
  240, 8.000 s encoded). Log: `logs/stadium-human-walk/human-walk-banner/render/run.log`;
  inspection frames 0/30/60/90/120/150/180/210/239 and `contact_sheet.png`
  under `logs/stadium-human-walk/frames/`. The 1080p Maximum path was also
  attempted and hit the AMDGPU GPU-watchdog context loss around frames 56-57
  with the 730 dynamic SDF character bodies; 1280x720 HD completes cleanly.
