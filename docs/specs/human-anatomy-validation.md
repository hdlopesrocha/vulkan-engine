# Human anatomy walking animation and validation views

This specification covers the integration of the multilayer human anatomy
system (`docs/human_anatomy_multilayer.tex`) into the walking demo and the
anatomy inspection workflow: the extended four-second Animation Studio project,
the dedicated validation scene and its metadata, the validation stills project,
and the headless/interactive hooks.

## Walking animation (`HumanWalkAnimation`)

`HumanWalkAnimation::buildProject()` builds the deterministic 4.0 s / 30 FPS /
120-frame project from `CharacterGait::evaluate()` (forward or in-place). It
references `assets/scenes/human-character.vkscene` and keeps the default
`OverlayLayer::brandingDefaults()` banner overlay and legacy single oblique
camera position `(3.60, 1.50, 0.90)`, target `(0.0, 0.95, 0.0)`, FOV 42 deg,
and daylight environment/simulation tracks.

The generated sequence contains **150 tracks**:

- **86 articulated skeleton rotation tracks** (`Character.<CompactDisplayName>.Rotation`)
  via shared `CharacterPropertyChannels`: the 17 primary trunk/limb bones
  (pelvis, spine, chest, neck, head, hips, knees, ankles, shoulders, elbows,
  wrists), 9 detail vertebral segments (Lumbar1-3, Thoracic1-3, Cervical1-3),
  4 shoulder-girdle bones (clavicles/scapulae), all 28 finger/thumb phalanges
  and all 28 toe phalanges. Every track is sampled from the same gait pose at
  each frame (verified against `CharacterGait::evaluate`).
- **4 base character tracks**: `Character.Root.Position`,
  `Character.Root.Rotation` (identity), `Character.Pelvis.VerticalOffset`
  (pelvis bob) and `Character.Body.Breathing` (one seamless breath per 4 s).
- **36 dynamic anatomy float channels**:
  - 24 muscle activation aliases: quadriceps, hamstrings, gastrocnemius,
    soleus, gluteus, deltoid (left/right) sampled from `GaitSample`; biceps and
    triceps derived from the gait elbow flexion; rectus abdominis and erector
    spinae from `GaitSample::coreActivation`; trapezius, latissimus dorsi and
    pectoralis major from arm-swing/deltoid recruitment; diaphragm from
    breathing; thenar left/right from finger curl.
  - `Character.LeftFoot.ToeCurl` / `RightFoot.ToeCurl` (gait toe flexion during
    toe-off/swing), `LeftFoot.Arch` / `RightFoot.Arch` (stance-phase arch
    loading), `LeftHand.TendonVisibility` / `RightHand.TendonVisibility` and
    `LeftHand.ThumbOpposition` / `RightHand.ThumbOpposition` (finger-curl
    coupling).
  - `Character.Body.Heartbeat` (subtle 1.25 Hz amplitude modulation) and a
    small deterministic 2-cycle soft-tissue envelope modulation on
    `Character.Body.Fat`, `SubcutaneousFat` and `VisceralFat`.
- **9 constant anatomy channels**: `Body.BreathRate`, `Body.PosturalSway`,
  neutral `Face.Jaw.Open`, eye blinks and gaze yaw/pitch, and compatibility
  `Left/RightShoulder.Abduction` equal to `gait.armAbduction`.
- **3 camera tracks** (`camera.position`, `camera.target`, `camera.fov`) and
  **12 daylight environment tracks** (`environment.*`).

All `Character.*` track ids resolve to registered `AnimationPropertyRegistry`
builtins (every articulated skeleton bone now has a
`Character.<CompactDisplayName>.Rotation` descriptor) and are consumed by
`HumanCharacterStudioController::applyAnimationValues()` (bone mapping shared
through `CharacterPropertyChannels`). Forward mode exports
`human_walk_4s_banner.mp4`; in-place mode exports
`human_walk_in_place_4s_banner.mp4` and zeroes root Z translation while
preserving the full cycle and all joint/anatomy tracks.

Honest limitations: muscle/tendon deformation is the anatomy system's
kinematic contraction and trajectory model (not finite-element soft tissue);
skin/fat movement is rigid kinematic attachment plus breathing, micro-sway and
the small deterministic fat-envelope modulation above (no velocity-based
jiggle/soft-body physics); gait remains a deterministic analytic IK cycle.

## Validation scene (`assets/scenes/human-anatomy-validation.vkscene`)

`sceneType: "human-anatomy-validation"`, `sceneConfiguration.sceneKind:
"human-character"`, presentation `Human Anatomy Validation` under `Characters`,
`editable: true`, no forests. It shares the `human-character` builder/controller
with `human-character.vkscene` (ground slab box object, 17 legacy region
templates, explicit `character.anatomy` profile, `anatomyValidation` metadata)
and is rendered through the same dynamic SDF body path.

Lighting/environment is neutral studio inspection lighting: shadowed directional
key `(1.0, 0.98, 0.95)` direction `(-0.35, -0.82, -0.45)` intensity 1.45,
directional fill intensity 0.55, point rim intensity 1.6 and point bounce
intensity 0.7; soft `Noon`/`PartlyCloudy` environment with low cloud coverage,
light atmosphere haze and neutral sky. The document camera is the
`three-quarter` validation view `(2.25, 1.35, 2.3)` looking at `(0, 0.95, 0)`
with far plane 200 m (authored `yawDeg 44.4`, `pitchDeg -7.1`).

`sceneConfiguration.anatomyValidation` (also present in
`human-character.vkscene`) stores:

- `defaultView`: `"three-quarter"`
- `pose`: `"neutral"` and `availablePoses`: all 14 `PosePresetCatalogue` keys
  (`neutral`, `arms-raised`, `elbow-flexion`, `closed-fist`, `open-hand`,
  `squatting`, `sitting`, `forward-bending`, `head-rotation`, `smile`, `frown`,
  `surprise`, `angry`, `sadness`)
- `visualizationMode`: `"complete"`
- `views`: the 11 catalogue views with `key`, `displayName`, `position`,
  `target`, `fovDeg`, `focusRegion` and `closeUp`: `front`, `back`, `left`,
  `right`, `three-quarter`, `top`, `closeup-face`, `closeup-hand-left`,
  `closeup-hand-right`, `closeup-foot-left`, `closeup-foot-right`.

`HumanAnatomyValidationProject::validateDocumentViews()` verifies the authored
views match `CharacterAnatomyValidation::cameraViews()` and validate; the
walking/validation tests enforce positions/targets/FOV/distance bounds and
look-at orientation. Authored view positions stay inside the 16 m scene and
frame the 1.75 m character; close-ups are within 1.2 m of their targets.

## Validation stills project and autotest

`HumanAnatomyValidationProject::buildProject(scenePath, viewKey, renderSettings)`
builds a clean (empty `overlayLayers`, no branding banner) PNG `ImageSequence`
project with constant `camera.position`/`camera.target`/`camera.fov` tracks:

- empty `viewKey`: 11 frames (`frame_000.png`..`frame_010.png`), one per
  catalogue view in catalogue order, project duration `11/30 s` at 30 FPS;
- one catalogue key: 1 frame, duration `1/30 s`; unknown keys return an empty
  project.

`VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` (aliases
`human-anatomy-validation`, `human_anatomy`) requests the
`human-anatomy-validation` scene, builds/saves the project to
`$VULKAN_ANIMATION_OUTPUT/human_anatomy_validation.vkanim`, renders the PNG
sequence + `manifest.json` through the existing offline renderer, and exits.
`VULKAN_ANIMATION_PREVIEW_FRAME=<n>` restricts the render to frame `n` (view
index `n` for the all-views project; use `0` for a single-view project);
`VULKAN_HUMAN_ANATOMY_VIEW=<key>` selects one view; `VULKAN_ANIMATION_WIDTH/HEIGHT`
override resolution. Default render settings are 1280x720 PNG, keep image
sequence, audio off, Custom quality with all overrides `-1` so the caller's
Maximum graphics preset is preserved.

### Commands (Maximum quality; run from the repository root / `bin` CWD)

Walking demo MP4s and tracked projects (new `*_banner.mp4` files; legacy clean
MP4s are untouched):

```bash
cd bin
VULKAN_GRAPHICS_QUALITY=maximum VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
  VULKAN_ANIMATION_AUTOTEST=human_walk \
  VULKAN_HUMAN_WALK_WRITE_IN_PLACE=1 \
  VULKAN_ANIMATION_OUTPUT="$PWD/../output/animations" \
  ./app

# Or render the in-place variant alone:
VULKAN_GRAPHICS_QUALITY=maximum VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
  VULKAN_ANIMATION_AUTOTEST=human_walk_in_place \
  VULKAN_ANIMATION_OUTPUT="$PWD/../output/animations" \
  ./app
```

`VULKAN_ANIMATION_PROJECT_OUTPUT` redirects the saved
`assets/animations/human_walk_4s.vkanim` / `human_walk_in_place_4s.vkanim`
projects; `VULKAN_ANIMATION_PREVIEW_FRAME=<n>` selects one PNG still.

All 11 validation views in one run (clean PNG stills + manifest + saved
validation project under `logs/human-anatomy/validation/`):

```bash
mkdir -p logs/human-anatomy/validation
cd bin
VULKAN_GRAPHICS_QUALITY=maximum VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
  VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation \
  VULKAN_ANIMATION_OUTPUT="$PWD/../logs/human-anatomy/validation" \
  ./app
```

This writes `logs/human-anatomy/validation/frame_000.png` (front),
`frame_001.png` (back), `frame_002.png` (left), `frame_003.png` (right),
`frame_004.png` (three-quarter), `frame_005.png` (top), `frame_006.png`
(closeup-face), `frame_007.png` (closeup-hand-left), `frame_008.png`
(closeup-hand-right), `frame_009.png` (closeup-foot-left), `frame_010.png`
(closeup-foot-right), plus `manifest.json` and `human_anatomy_validation.vkanim`.

Single view or preview frame (example: face close-up to its own log folder):

```bash
mkdir -p logs/human-anatomy/validation/face
cd bin
VULKAN_GRAPHICS_QUALITY=maximum VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
  VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation \
  VULKAN_HUMAN_ANATOMY_VIEW=closeup-face \
  VULKAN_ANIMATION_PREVIEW_FRAME=0 \
  VULKAN_ANIMATION_OUTPUT="$PWD/../logs/human-anatomy/validation/face" \
  ./app
```

Interactive validation hooks: `VULKAN_HUMAN_ANATOMY_SCENE=1` selects the
validation scene; `VULKAN_HUMAN_ANATOMY_VIEW=<key>` sets the live camera;
`VULKAN_HUMAN_ANATOMY_POSE=<pose-key>` applies a core pose preset once;
`VULKAN_HUMAN_ANATOMY_MODE=<mode-key>` selects a visualization mode;
`VULKAN_BENCH_EXIT_AFTER=<frames>` with `VULKAN_HIDE_UI=1` captures a clean
`bin/screenshot.png` if a quick single-view capture is needed.

## CPU tests

- `scripts/test_human_character.sh` (`tests/human_character_test.cpp`):
  skeleton/joints/templates/SDF/gait/walking project; checks the 150 tracks,
  all 86 gait-bone tracks matching `CharacterGait`, registration/controller
  mapping of every `Character.*` track, dynamic channel ranges, banner paths,
  deterministic round-trip and in-place loop.
- `scripts/test_human_anatomy.sh` (`tests/human_anatomy_test.cpp`):
  multilayer anatomy core tests including extended 4 s gait.
- `scripts/test_human_anatomy_validation.sh`
  (`tests/human_anatomy_validation_test.cpp`): validation scene and metadata
  validation against the catalogue, pose preset reachability through
  `PosePresetCatalogue`, clean validation project/frame/camera-view bounds,
  single-view and unknown-view behaviour, look-at orientation and deterministic
  round-trip.
- `scripts/test_scene_documents.sh`, `scripts/test_weather_documents.sh`,
  `scripts/test_animation_studio.sh --cpu`: built-in scene library (now
  including the validation scene and Tree Lab validation scene) and Animation
  Studio CPU contracts.
