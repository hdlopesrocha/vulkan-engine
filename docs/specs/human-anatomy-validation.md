# Human anatomy walking animation and validation views

This specification covers the integration of the multilayer human anatomy
system (`docs/human_anatomy_multilayer.tex`) and its procedural skin material v2
(`docs/human_procedural_skin_material.tex`) into the walking demo and the
anatomy inspection workflow: the extended four-second Animation Studio project,
the dedicated validation scene and its metadata, the validation stills project,
and the headless/interactive hooks.

## Combined-field rendering and morphology controls

The validation scene renders the character through one 192 B `DynamicSdfBodyGpu`
`kCharacterField = 12` record (body budgets/capacities preserved) plus the
set-2 binding-7 combined-field word buffer (`kCharacterSdfMaxWords = 262144`
vec4 = 4 MiB per slot). `HumanCharacterStudioController` filters the active
visualization mode/layer/region primitives, builds the shared
`CharacterSdfModel` (ordered polynomial smooth union per
`(layer, style, surfaceGroup)` domain, hard minimum across domains,
fixed-order primitive/group BVH with exact conservative sphere/box pruning,
superellipse/cap-scaled swept tubes with the conservative 1-Lipschitz metric
`(k0-1)*min(cap, capZ)`, tetrahedral normals, regularized IQ ellipsoids and
calibrated 1.75 m anthropometric proportions; the solid GPU field uses
nearest-first group BVH plus single-pass ordered primitive traversal with
character-specific precision/shadow budgets and skips combined character
self-bounce in diffuse GI), and packs
the same words used by the CPU parity tests. The 192 B body header stores
counts in `shape`, word offsets in `cutMin` and group BVH/skin-sidecar offset
in `cutMax` (`cutMax.z` = trailing 212-word / 3,392 B v2
`CharacterSkinGpuSidecar` start: version-3 286-word (4,576 B) block whose
legacy-compatible 212-word prefix keeps 8 header words with version 3,
region/nail counts, original global skin parameters, global procedural
controls and compact inspection id 0..11, 36x4 effective region skin
parameters (roughness/pore/wrinkle/SSS; oiliness/legacyMelanin/thicknessMm/CPU
wrinkle driver; pore-frequency/pore-intensity/micro-normal/fine-detail;
macro-colour/follicle/freckle) and 20x3 posed nail digit frames at offset 152;
the appended version-3 extension adds two global pigmentation words at word
212 (`useChromophoreModel` flag + eumelanin/pheomelanin/oxyhaemoglobin then
deoxyhaemoglobin/carotenoid) and 36x2 regional effective chromophore words at
word 214. Legacy sidecar versions 1.5..2.5 decode only the 212-word prefix;
`wall0/wall1/home/carveCenter` hold benign far-away brick parameters so
the frozen water-only dynamic module safely misses character bodies. The trace
material for a combined-field hit packs
`style | (region << 8) | (surfaceSubId << 14) | 0x100000` so solid shading
retrieves the winning primitive's anatomical region and direct nail frame
without an extra SDF query. Skin shading accepts sidecar versions 1.5--2.5 (legacy 212-word prefix,
explicit legacy scalar-melanin palette) and 3.0 (286-word v3, reduced-basis
dermatological optical model in linear light using eumelanin/pheomelanin,
oxy/deoxy haemoglobin and carotenoid with CIE/D65 spectral-to-linear-sRGB
approximation), consuming coherent macro colour variation,
filtered medium/low-noise freckle clusters and restrained regional perfusion,
jittered cellular Worley F1 pores/follicles (domain-warped and rotated) plus
body-local coherent analytic-gradient noise scales 27, 330 and
4300*2^((fineDetailScale-0.5)*1.4) cycles/m with distance fades and
region-independent seeding, melanin/oiliness-aware roughness/specular,
wrapped diffuse plus thin-region backlit transmission SSS with restrained
saturation and an ambient term, smooth face T-zone weights, explicit anatomical
crease families driven by the CPU `wrinkleField()` driver (forehead
horizontal, periorbital, perioral, neck rings, flexure/abdominal folds; neutral
skin stays smooth with zero driver), palm/sole side from the outward
body-space SDF normal with warped dermatoglyphic ridges, and seven unlit skin
inspection outputs selected by `characterVisualizationSkinInspectionMode()`;
eyelids, eyelashes, curved nail plates/folds/cuticles and localized
superficial-muscle skin contours are built as analytic SDF primitives with no
triangle meshes.

`CharacterAnatomyProfile.morphology` (`CharacterMorphologyProfile`) adds
geometry-level controls (`surfaceBlendScale`, `surfaceContinuity`,
`torsoVolume`, `shoulderMorphology`, `limbVolume`, `jointDefinition`,
`facialSoftness`, `handVolume`, `footVolume`) serialized under `morphology`,
validated, and included in the profile content hash; neutral defaults
reproduce baseline proportions. The Studio widget exposes them in the
**Surface & Morphology** section, and **Character Diagnostics** reports
combined-field word/BVH counts and measured CPU mirror candidate/query costs.

`SkinParameters` keeps its original ten global controls, owns a dedicated
`SkinPigmentation` block (chromophore model flag plus eumelanin 0.12,
pheomelanin 0.07, oxyhaemoglobin 0.45, deoxyhaemoglobin 0.25, carotenoid 0.22
normalised [0,1] authoring controls; schema 1..3 documents migrate with the
legacy scalar path pinned), and adds normalized [0,1] defaults
`poreFrequency` 0.50, `poreIntensity` 0.55,
`microNormalStrength` 0.55, `fineDetailScale` 0.50, `macroColourVariation`
0.45, `follicleIntensity` 0.40 and `freckleIntensity` 0.25 with effective
`region*()` getters. `SkinRegionModifiers` appends `thickness`, `poreFrequency`,
`poreIntensity`, `microNormal`, `fineDetail`, `macroColour`, `follicle`,
`freckle` and the Task 04 chromophore multipliers `eumelanin`, `pheomelanin`,
`oxyHaemoglobin`, `deoxyHaemoglobin` and `carotenoid` with anatomically
motivated defaults (mouth/toe follicle defaults 0.20; ears/lips higher
vascular defaults, lips lower melanin) and sanitizes every modifier to
0.2--2.5 (non-finite → 1.0).
`totalThicknessMm()` includes the regional `thickness` scale. All fields
serialize under `skin` / identifier-keyed `skin.regions` (current anatomy
schema `3`, migrated from legacy schema `1`/`2` through
`CharacterAnatomySchema`; schema `3` adds persistent `generation` metadata),
older documents receive the defaults for missing fields, and every field
participates in the versioned canonical `contentHash()`; see
[`human-anatomy-persistence.md`](human-anatomy-persistence.md).
`SkinOpticalModel` (`src/core/character/SkinOpticalModel.*`) evaluates the same
five-band reduced-basis optical response on the CPU for derived appearance
readouts/tests and regression validation; see
`docs/human_dermatological_pigmentation_model.tex` for published extinction
sources, equations, units, artistic normalisations and limitations.

`SkinParameters::wrinkleField()` now uses explicit anatomical crease families
with local masks, coherent value-noise warp/patch modulation and `tension`
scaling, returns zero without physical drivers, and keeps `wrinkleDepthAt()`
semantics (metres into the skin). `CharacterVisualizationMode` appends
`SkinAlbedo`, `SkinPores`, `SkinNormals`, `SkinRoughness`, `SkinPigmentation`,
`SkinSss` and `SkinRegions` with keys `skin-albedo` … `skin-regions`, layer
mask `SkinEpidermis|SkinDermis`, and shader inspection ids 1..7 via
`characterVisualizationSkinInspectionMode()` (0 = normal). Task 04 appends
`SkinEumelanin` (`skin-eumelanin`, id 8), `SkinPheomelanin`
(`skin-pheomelanin`, id 9), `SkinBlood` (`skin-blood`, id 10; R oxy / G deoxy /
B total) and `SkinCarotenoid` (`skin-carotenoid`, id 11); existing ids/keys stay
stable (205 visualization modes total).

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

The same 135 `Character.*` tracks are exposed for arbitrary durations and
root placements through `HumanWalkAnimation::appendGaitTracks(sequence, gait,
durationSeconds, rootOffset, rootOrientation, inPlace)`; the 8 s stadium
human-walk cinematic (`docs/specs/stadium-human-walk.md`) uses it with a
1.35 m/s, 0.9 s-cycle gait rotated toward the west goal. Physiological wave
frequencies stay fixed (0.25 Hz breathing, 0.5 Hz soft tissue, 1.25 Hz
heartbeat) independent of duration.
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
key `(1.0, 0.98, 0.95)` direction `(-0.35, -0.82, -0.45)` intensity 1.30,
directional fill intensity 0.60, point rim intensity 0.95 and point bounce
intensity 0.72; soft `Noon`/`PartlyCloudy` environment with clouds disabled,
low neutral-grey sky gradient (`horizon 0.44,0.46,0.49`, `zenith 0.24,0.27,0.32`)
and light atmosphere haze. Close-up camera targets are calibrated to the
1.75 m rest skeleton (hand y≈0.755, foot y≈0.045/z≈0.065, face y≈1.625,
eye y≈1.634, mouth y≈1.568, finger y≈0.695, shoulder y≈1.385, torso y≈1.12,
leg y≈0.40). The document camera is the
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
- `views`: the 288 catalogue views (121 previous views + 7 integration brain/shoulder views + 21 Task 05 vertebral views + 15 Task 06 thoracic cage views + 15 Task 07 pelvic girdle views + 15 Task 04 shoulder-girdle views + 15 Task 08 upper-limb views + 15 Task 09 lower-limb views + 29 Task 02 craniofacial views + 35 Task 03 deep-validation views) with `key`, `displayName`, `position`,
  `target`, `fovDeg`, `focusRegion` and `closeUp`. The original 17 remain
  first in order (`front`, `back`, `left`, `right`, `three-quarter`, `top`,
  `closeup-face`, `closeup-hand-left`, `closeup-hand-right`,
  `closeup-foot-left`, `closeup-foot-right`, `closeup-eye`, `closeup-mouth`,
  `closeup-finger-left`, `closeup-shoulder-left`, `closeup-torso`,
  `closeup-leg-left`), followed by 19 facial/skin/nail/muscle close-ups:
  `closeup-eye-front`, `closeup-eye-three-quarter`, `closeup-eyelid-margin`,
  `closeup-eyelash`, `closeup-blink`, `closeup-nails-hand-left`,
  `closeup-nail-thumb-left`, `closeup-nail-finger-left`,
  `closeup-nail-side-left`, `closeup-nail-cuticle-left`,
  `closeup-nails-toes-left`, `closeup-skin-forehead`, `closeup-skin-nose`,
  `closeup-skin-cheek`, `closeup-skin-eyelid`, `closeup-skin-finger`,
  `closeup-skin-hand-forearm`, `closeup-muscle-shoulder`,
  `closeup-muscle-thigh`, followed by the 19 facial anatomy views:
  `head-front`, `head-left-profile`, `head-right-profile`,
  `head-three-quarter-left`, `head-three-quarter-right`, `head-side`,
  `head-top`, `head-bottom`, `closeup-forehead-brow`,
  `closeup-eye-socket-eyelids`, `closeup-eyebrows-eyelashes`,
  `closeup-nose-bridge-tip`, `closeup-nostrils-nasal-base`,
  `closeup-lips-upper-lower`, `closeup-philtrum`,
  `closeup-cheeks-nasolabial`, `closeup-jaw-chin`, `closeup-ear-left` and
  `closeup-ear-right`. All 19 facial views are close-up framings
  (`closeUp=true`, 0.17--0.81 m target distance, 12--32 deg FOV) appended
  after the previous 68 views.

`HumanAnatomyValidationProject::validateDocumentViews()` verifies the authored
views match `CharacterAnatomyValidation::cameraViews()` and validate; the
optional `viewSequence` parameter lets batched validation sweeps reuse the
same constant-camera project builder with a per-frame view list. The
walking/validation tests enforce positions/targets/FOV/distance bounds and
look-at orientation. Authored view positions stay inside the 16 m scene and
frame the 1.75 m character; overview/legacy close-ups are within 1.2 m of
their targets, while the appended macro eye/eyelash/nail/skin/muscle views
use narrow 9--20 deg FOVs at 0.14--0.25 m target distance (just outside the
0.1 m near plane) so the subject is actually magnified in the 1280x720 frame.
The validation contract accepts FOV 8--45 deg and target distances
0.12--4.0 m.

## Validation stills project and autotest

`HumanAnatomyValidationProject::buildProject(scenePath, viewKey, renderSettings, viewSequence=nullptr)`
builds a clean (empty `overlayLayers`, no branding banner) PNG `ImageSequence`
project with constant `camera.position`/`camera.target`/`camera.fov` tracks:

- empty `viewKey`: 288 frames (`frame_000000.png`..`frame_000287.png`), one per
  catalogue view in catalogue order, project duration `288/30 s` at 30 FPS;
- one catalogue key: 1 frame, duration `1/30 s`; unknown keys return an empty
  project.

`VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` (aliases
`human-anatomy-validation`, `human_anatomy`) requests the
`human-anatomy-validation` scene, builds/saves the project to
`$VULKAN_ANIMATION_OUTPUT/human_anatomy_validation.vkanim`, renders the PNG
sequence + `manifest.json` through the existing offline renderer, and exits.
`VULKAN_ANIMATION_PREVIEW_FRAME=<n>` restricts the render to frame `n` (view
index `n` for the all-views project; use `0` for a single-view project);
`VULKAN_HUMAN_ANATOMY_VIEW=<key>` selects one view;
`VULKAN_HUMAN_ANATOMY_VIEWS=key1,key2,...` builds a custom multi-view stills
project in one process (used for focused previews); `VULKAN_ANIMATION_WIDTH/HEIGHT`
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

All 288 validation views in one run (clean PNG stills + manifest + saved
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
(closeup-face), `frame_000007.png` (closeup-hand-left), `frame_000008.png`
(closeup-hand-right), `frame_000009.png` (closeup-foot-left), `frame_000010.png`
(closeup-foot-right), `frame_000011.png` (closeup-eye), `frame_000012.png`
(closeup-mouth), `frame_000013.png` (closeup-finger-left), `frame_000014.png`
(closeup-shoulder-left), `frame_000015.png` (closeup-torso), `frame_000016.png`
(closeup-leg-left), plus `manifest.json` and `human_anatomy_validation.vkanim`.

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

`VULKAN_HUMAN_ANATOMY_SWEEP=1` renders a batched validation sweep (the original 185-frame catalogue plus the Task 04 `pig_*` matrix; prefixes such as `facial_`, `biomech_` or `pig_` select subsets; `VULKAN_HUMAN_ANATOMY_BIOMECH_OFF=1` applies a zeroed biomechanics profile for before/after ablation)
project (one process): the original 49 frames first (skin parameter low/high
pairs, nose pore pairs, blink sequence, lash density, toe curl, SDF normals,
tissue modes, muscle modes, poses and key-light directions), then 14 new
skin-detail low/high pairs (`pore_frequency`, `pore_intensity`,
`micro_normal`, `fine_detail`, `macro_colour`, `follicle`, `freckle` at
`closeup-skin-cheek`), then 7 skin inspection frames (`skin_albedo`,
`skin_pores`, `skin_normals_material`, `skin_roughness`, `skin_pigmentation`,
`skin_sss` at `closeup-skin-cheek`; `skin_regions` at `front`), then 2 appended
lighting frames: `keydir_grazing_cheek` at `closeup-skin-cheek` (key dir
`0.95,-0.12,-0.02`) and `keydir_backlight_eyelid` at `closeup-skin-eyelid`
(key dir `0.10,-0.25,0.92`), then 16 eye/nail state frames (squint,
wide-open/frontalis, fold/margin/tearline low/high pairs, four gaze directions,
three eye expression poses and nail grazing), 14 dedicated musculature frames
in `muscles` mode (anterior/posterior/side full-body, chest, abdomen, shoulder
girdle, upper arm, forearm, gluteal, quadriceps, hamstrings, calf, Achilles and
superficial back) and five articulated muscle poses (arms-raised,
elbow-flexion, squatting, forward-bending and head-rotation), then 36 facial
anatomy frames: all 18 `FacialExpression` presets at `head-front` (including
Neutral, Happy, Disgusted, Fearful, Skeptical, Confused, Relaxed and
AsymmetricSmile), seven asymmetric/combined action frames
(`facial_asym_smile_left/right`, `facial_asym_brow_left`,
`facial_asym_blink_left`, `facial_combined_smile_wide`,
`facial_combined_anger_disgust`, `facial_combined_surprise_smile`), two
structural asymmetry frames (`facial_structural_asymmetry_pos/neg`),
`facial_jaw_open_wide`, `facial_lip_round`, `facial_nostril_flare` and six
facial key-light frames (`facial_light_left/right/top/back/profile/nose`).
Each facial frame logs
`[HumanCharacter] validation sweep frame=<i> name=<name> view=<view>` and the
output frames follow the table order in `src/app/MyApp.cpp`. Setting
Task 04 appends 19 neutral parameter-labelled `pig_*` frames: schema-4 default,
legacy schema-3 default, eumelanin low/high, pheomelanin low/high,
oxy-high/deoxy-low, deoxy-high/oxy-low, carotenoid low/high, mixed balanced,
mixed + freckles/pores, SSS + thickness, and regional face/ear/hand/palm/foot/
sole frames. `VULKAN_HUMAN_ANATOMY_SWEEP=facial` filters the sweep to frames whose name
starts with `facial_` (the 36 facial expression/action/lighting frames) while
keeping the same per-frame profile/view machinery. Key-light
overrides are restored to the baseline light direction on sweep frames
without `hasKeyDir`, so grazing/backlight frames cannot leak their lighting
into later states.

The 42 appended `biomech_*` movement frames render shoulder/elbow/forearm/
wrist/hand, hip/knee/ankle/toe, torso bend/extension/lateral/rotation,
relaxed standing/arms extended/deep squat/lunge/kneeling/sitting/one-leg
balance, shoulder/elbow/wrist/hip/knee/ankle/neck joint close-ups,
expression during head turn and four walking/two running gait phases. Select
them with `VULKAN_HUMAN_ANATOMY_SWEEP=biomech_`; `VULKAN_HUMAN_ANATOMY_BIOMECH_OFF=1`
zeroes the biomechanics profile for deterministic before/after ablation, and
`VULKAN_HUMAN_ANATOMY_POSE` accepts all 36 keys. Complete before/after
evidence lives under `logs/human-full-body-biomechanics-upgrade/` and the
report is `docs/human_full_body_biomechanics_upgrade.tex`. Interactive
validation hooks: `VULKAN_HUMAN_ANATOMY_SCENE=1` selects the
validation scene; `VULKAN_HUMAN_ANATOMY_VIEW=<key>` sets the live camera;
`VULKAN_HUMAN_ANATOMY_POSE=<pose-key>` applies a core pose preset once;
`VULKAN_HUMAN_ANATOMY_MODE=<mode-key>` selects a visualization mode
(including the appended `skin-albedo`, `skin-pores`, `skin-normals`,
`skin-roughness`, `skin-pigmentation`, `skin-sss` and `skin-regions` inspection
modes);
`VULKAN_HUMAN_ANATOMY_BLINK_LEFT=<0..1>` / `VULKAN_HUMAN_ANATOMY_BLINK_RIGHT=<0..1>`
/ `VULKAN_HUMAN_ANATOMY_SQUINT=<0..1>` drive blink/expression captures,
`VULKAN_HUMAN_ANATOMY_TOE_CURL=<value>` deforms both feet for nail/foot
articulation captures,
`VULKAN_HUMAN_ANATOMY_MELANIN/ROUGHNESS/PORE/SSS/OILINESS/WRINKLE/PORE_FREQUENCY/PORE_INTENSITY/MICRO_NORMAL/FINE_DETAIL/MACRO_COLOUR/FOLLICLE/FRECKLE=<value>`
override the authored skin profile through `commitAnatomyEdit()` (updating the
GPU sidecar; scalar `MELANIN` alone selects the legacy palette path unless an
explicit chromophore override is present),
`VULKAN_HUMAN_ANATOMY_USE_PIGMENT_MODEL=<0|1|legacy>` and
`VULKAN_HUMAN_ANATOMY_EUMELANIN/PHEOMELANIN/OXY_HAEMOGLOBIN/DEOXY_HAEMOGLOBIN/CAROTENOID=<0..1>`
override the Task 04 chromophore model, and
`VULKAN_HUMAN_ANATOMY_INDIVIDUAL=<neutral|ansur2-male|ansur2-female>:<seed>`
generates a deterministic Task 03 individual before applying manual
pigmentation overrides; `VULKAN_HUMAN_ANATOMY_UPPER_LASH/LOWER_LASH=<0..1>` adjust lash
density, and `VULKAN_HUMAN_ANATOMY_KEY_DIR=x,y,z` overrides the primary
directional key light for illumination-direction skin evidence;
`VULKAN_BENCH_EXIT_AFTER=<frames>` with `VULKAN_HIDE_UI=1` captures a clean
`bin/screenshot.png` if a quick single-view capture is needed.

## Combined-field performance and visual validation

Default profile with the current skin/eye/nail and musculature layout: 1,362
layered primitives (230 muscles, 46 tendons, 64 fascia structures; 1,318
pre-upgrade). The facial-upgrade CPU measurement probe
(`logs/human-facial-anatomy-upgrade/measurement/measure_facial.cpp` and
`measure_facial.json`, seven interleaved runs in this session) measured a
2.31 ms median `buildAll` (Face-region build 1.11 ms, Complete
`CharacterSdfModel` build 0.36 ms, word packing 0.106 ms). The Complete mask
has 581 primitives / 27 domains / 22 surface groups / 1,984 baked swept
segments / 373 primitive and 53 group BVH nodes, packing 13,815 combined-field
words + 286 v3 sidecar words = 14,101 vec4 words = 225,616 B (historical v2 phase total was 14,027 / 224,432 B). The Muscle mask
has 230 primitives / 230 domains / 230 groups / 2,300 baked swept segments /
14,486 packed words (231,776 B) / 230 primitive and 459 group BVH nodes; all
layers total 1,460 primitives / 508 domains / 4,755 swept segments / 39,060
packed words (624,960 B) / 932 primitive and 1,015 group BVH nodes. The
192-probe Complete-mask CPU mirror averaged 33.5 us/probe with 235.6 evaluated
primitives, 284.3 visited primitive nodes, 7.47 evaluated domains and 33.1
visited group nodes; exact counts are deterministic, absolute timings are
host-load sensitive. The full-body biomechanics benchmark
(`scripts/bench_human_biomechanics.sh`, `logs/human-full-body-biomechanics-upgrade/measurement/benchmark.json`,
nine interleaved runs) measured median `buildAll` 2.03 ms, `effectivePose`
0.025 ms, pose solver 0.017 ms, Complete model build+pack 0.355 ms, neutral
deformer update 0.043 ms, pure root-translation update 0.081 ms with zero
regions rebuilt (one root-transform update), left-elbow partial pose update
3.53 ms (15/36 regions), walking/running deformer updates 5.25/5.28 ms (all
36 regions via one shared builder pass), surface self-intersection analysis
4.24 ms, mapped snapshot copy (224,640 B) 0.019 ms, CPU SDF query 19.0
us/probe and peak RSS 19,816 KiB. A headless Maximum-mode 3-frame interactive
benchmark of `human-anatomy-validation` at 1280x720 on the RADV 680M measured
mean GPU frame 1,049.6 ms, median 1,531.9 ms, p95 1,563.6 ms (traversal
372.1 ms, solid 667.5 ms), CPU update 0.955 ms and command recording 6.015 ms
(`logs/human-full-body-biomechanics-upgrade/measurement/gpu_frame.log`);
42-frame offline before/after captures averaged 2.79/2.92 s GPU
completion+readback per frame with clean logs. The previous musculature-phase baseline (Complete 494
primitives / 23 domains / 18 groups / 1,753 segments / 12,018+286 words /
195,680 B; all layers 1,362 primitives / 4,412 segments / 36,562 words) is
recorded in `logs/human-muscle-anatomy-upgrade/`.
Maximum-mode validation captures from the skin-material v2 phase are stored
under `logs/human-procedural-skin-material/after/`: the 36-view Complete suite
(`views/`, 144.7 s warm-cache offline render, mean readback 3.979 s/frame,
max 7.921 s on `closeup-eyelash`, clean log), the 72-frame batched skin sweep
(`sweeps_batch/`, 251.7 s, clean log: skin parameter pairs, nose pores,
blink, lash density, toe curl, SDF normals, tissue/muscle modes, poses,
key-light directions, new detail low/high pairs, inspection modes and grazing/
backlighting) and staged named PNGs under `after/sweeps/<name>/frame_000000.png`
with `after/sweeps/mapping.json` and `after/sweeps/diff_summary.json`. The
previous phase's 54-view and 88-frame Maximum-mode passes remain under
`logs/human-procedural-skin-material/final/` with selected eye/nail frames
mirrored into the eyelid/eyelash and nail task folders; the historical musculature-phase 68-view and 107-frame Maximum-mode passes
are stored under `logs/human-muscle-anatomy-upgrade/before/` and
`logs/human-muscle-anatomy-upgrade/after/`; the facial-upgrade 121-view and
The facial-phase 143-frame Maximum-mode evidence lives under
`logs/human-facial-anatomy-upgrade/`; the full-body biomechanics phase 42-frame before/after Maximum captures (same `biomech_*` frames with the profile on/off) live under `logs/human-full-body-biomechanics-upgrade/after/biomech_sweep/` and `before/biomech_sweep/` with report `docs/human_full_body_biomechanics_upgrade.tex`. The
`VULKAN_HUMAN_ANATOMY_KEY_DIR` override and sweep key-light frames are
applied after `WeatherSystem::update()` so weather sun writes cannot erase
them. Earlier baseline/completed anatomy captures remain under
`logs/human-anatomy-quality-upgrade/`. The current 185-frame sweep (185 = 143 previous frames including the 36 facial expression/asymmetry/combined/lighting frames + 42 appended `biomech_*` articulated movement/joint/gait frames), the 36 pose presets, the seven skin inspection modes and the 194-view catalogue (121 previous views preserved in order + 7 integration views + 21 Task 05 vertebral views + 15 Task 06 thoracic cage views + 15 Task 07 pelvic girdle views) are defined above; Task 04 adds 20 appended shoulder inspection modes (`shoulder-girdle-complete`, `left-shoulder-girdle`, `right-shoulder-girdle`, `clavicles`, `scapulae`, `scapular-anterior`, `scapular-posterior`, `scapular-spine`, `acromion`, `coracoid`, `glenoid`, `sternoclavicular-joints`, `acromioclavicular-joints`, `glenohumeral-joints`, `coracoclavicular-ligaments`, `glenohumeral-ligaments`, `rotator-cuff`, `scapulothoracic`, `shoulder-landmarks`, `shoulder-lod-comparison`; 158 total), capture-only `VULKAN_HUMAN_ANATOMY_SHOULDER_ISOLATE`/`VULKAN_HUMAN_ANATOMY_SHOULDER_SIDE` isolation, `VULKAN_HUMAN_ANATOMY_SHOULDER_CROSS_SECTION` sagittal scapulothoracic cutaway, `VULKAN_HUMAN_ANATOMY_SHOULDER_MOTION` articulation and `VULKAN_HUMAN_ANATOMY_DETAIL` LOD override; Task 07 adds 15 appended pelvic inspection modes (`pelvic-girdle`, `left-hip-bone`, `right-hip-bone`, `ilium`, `ischium`, `pubis`, `acetabula`, `obturator-foramina`, `sacroiliac-joints`, `pubic-symphysis`, `pelvic-ligaments`, `pelvic-floor`, `pelvic-inlet`, `pelvic-outlet`, `pelvic-cross-section`; 158 total), capture-only `VULKAN_HUMAN_ANATOMY_PELVIS_ISOLATE`/`VULKAN_HUMAN_ANATOMY_PELVIC_SIDE` isolation and controller-side sagittal cutaway in `pelvic-cross-section`; Task 06 adds 11 appended thoracic inspection modes (`thoracic-cage`, `ribs`, `true-ribs`, `false-ribs`, `floating-ribs`, `costal-cartilages`, `sternum`, `thoracic-articulations`, `thoracic-ligaments`, `thoracic-cross-section`, `thoracic-context`; 123 total), capture-only `VULKAN_HUMAN_ANATOMY_THORAX_ISOLATE`/`VULKAN_HUMAN_ANATOMY_THORACIC_SIDE` isolation, controller-side sagittal cutaway in `thoracic-cross-section`, and signed respiratory pump/bucket-handle deformation driven by `VULKAN_HUMAN_ANATOMY_RESPIRATORY_PHASE`; Task 05 vertebral reconstruction adds 12 appended vertebral inspection modes (`vertebral-column` .. `vertebral-context`) with capture-only `VULKAN_HUMAN_ANATOMY_VERTEBRA_ISOLATE` single-bone isolation and controller-side sagittal cutaways in the foramina/canal/cross-section modes; current eye/nail evidence lives under `logs/human-eyelid-eyelash-upgrade/` and `logs/human-nail-anatomy-upgrade/`; the musculature upgrade before/after 68-view and 107-frame Maximum-mode passes are stored under `logs/human-muscle-anatomy-upgrade/before/` and `logs/human-muscle-anatomy-upgrade/after/` (see also the musculature upgrade report `docs/human_muscle_anatomy_upgrade.tex`).

## Facial anatomy and structured facial actions (upgrade)

The facial layer is anchored to the coherent `FacialLandmarks` skeleton
(47 midline/paired anchors derived from `FacialParameters` and morphology)
and adds count-bounded procedural geometry: continuous face/cheek/jaw
contours, supraorbital brow bodies with 30 deterministic directional hair
fibres per brow, preserved eye/eyelid/eyelash microanatomy, continuous nasal
dorsum/domal tip/alar wings/columella with paired CSG nostril openings and
mucosal vestibules, Cupid's-bow `LipVermilion` lips with inner mucosal rims,
a genuine CSG oral cavity opening with oral wall/palate, 28 individual teeth
in curved upper/lower arches, gingival arches and a curved tongue, and
external ears with helix/antihelix/crura/tragus/antitragus/lobule plus a CSG
concha bowl and recessed auditory canal with dermis lining. Subtractive CSG
cuts are stored after additive leaves per `(layer, style, surfaceGroup)`
domain; `CharacterSdfGpuGroup.meta.w` packs `(cutStart << 8) | cutCount` and
the GLSL `rmCharEvalGroup` applies the same smooth-max subtraction with a
compact ellipsoid/sphere/rounded-box/capsule cut evaluator and conservative
cut bounding-sphere rejection. All facial cuts (2 nostrils + 2 per ear (concha + auditory canal) + 1 oral cavity = 7) fit the 8-cut GPU budget, and packed GPU
words mirror CPU evaluation on the same probes.

`FacialAction` exposes 46 continuous left/right-explicit action controls
(brow raise/lower/furrow, independent eyelid open/close/blink/squint,
nostril flare/compression/wrinkle, jaw open/close/tension, independent smile/
corner raise/depress/cheek raise, lip protrude/round/compress, upper/lower
lip raise/depress, mouth widen, chin tension, mentalis, platysma, speak and
chew). `FacialExpression` composes all presets from these actions and appends
`Happy`, `Disgusted`, `Fearful`, `Skeptical`, `Confused`, `Relaxed` and
`AsymmetricSmile` while preserving the legacy keys. `FacialParameters` keeps
legacy muscle-group mirrors for backwards compatibility; `setExpression()`,
`blendExpression()`, `setFacialAction()` and `blendFacialAction()` update the
actions and synchronize legacy fields, while geometry ignores mirrored legacy
weights whenever actions are active so unilateral controls stay independent.
Profile JSON persists the action map and new structural controls
(`browProminence`, `eyeDepth`, `noseTipShape`, `chinWidth`, `faceWidth`,
`faceHeight`, `foreheadHeight`, `earProjection`), and old documents without an
`actions` block load with zero actions. The Studio **Face Editor** groups the
facial workflow into Proportions & Symmetry, Eyes & Brows, Eyelids &
Eyelashes, Nose, Lips & Mouth, Cheeks/Jaw/Chin, Ears, 46 Action Unit sliders
and Presets & Reset. `Character.Face.Expression.*` and
`Character.Face.Action.*` animation properties are registered in addition to
the existing jaw/blink/gaze channels, and six missing facial muscles (corrugator supercilii, procerus, levator labii
superioris, levator labii superioris alaeque nasi, levator anguli oris and
depressor labii inferioris; 11 entries with left/right pairs and midline
procerus) were added to the 230-muscle catalogue with curved orbicularis paths.

## Full-body biomechanics, movement and self-intersection diagnostics

The full-body integration adds a persisted `anatomy.biomechanics` block
(`CharacterBiomechanicsProfile`: `poseActivationGain`, `antagonistCoContraction`,
`softTissueCompliance`, `jointFoldStrength`, `skinTensionCoupling`,
`correctiveConstraintStrength`, booleans `automaticActivationEnabled`,
`correctiveConstraintsEnabled`, `articulationCouplingEnabled`), the
deterministic `CharacterMuscleActivationSolver`,
`BiomechanicalPoseSolver` and `CharacterIntersectionDetector`, 22 appended
pose presets (36 total), `CharacterGaitParameters::running()`, 42 appended
`biomech_*` sweep frames, per-region dependency-driven partial deformer
rebuilds with an analytic root-motion fast path, and a Studio
**Biomechanics & Movement** section (19 sections total). Automatic activation
is a deterministic heuristic from route shortening/stretch, resting tone and
same-side antagonist co-contraction; explicit activation overrides always win
and facial/diaphragm pathways are excluded. Coupled articulation covers
scapulothoracic rhythm, distributed lumbar/thoracic/cervical follow-through,
radius/ulna and forearm-surface twist, subtalar tarsal follow and patella
tracking; corrective constraints apply bounded arm-torso and thigh-crossing
offsets. Self-intersection classification uses anatomical region-pair
tolerances and joint-proximity exclusions for adjacent fingers, finger/palm,
arm/torso, thigh/pelvis, opposite-limb knee/thigh, foot/lower-leg, jaw/neck
and facial components; rest and all 36 presets report zero severe issues.
Maximum-mode before/after captures for the 42 movement frames are stored under
`logs/human-full-body-biomechanics-upgrade/{before,after}/biomech_sweep/`
(same cameras/lighting, biomechanics profile off vs on) and performance is
measured by `scripts/bench_human_biomechanics.sh` into
`logs/human-full-body-biomechanics-upgrade/measurement/benchmark.json`.

### Procedural locomotion validation (`human_locomotion_validation`)

The separate opt-in procedural movement system is validated by
`HumanLocomotionValidationProject` and `CharacterLocomotionRuntime`; it
preserves `CharacterGait`/`HumanWalkAnimation` and the 121-view anatomy
validation project unchanged.

- Scene: `assets/scenes/human-locomotion-validation.vkscene` (`sceneType`
  `human-locomotion-validation`, `sceneKind` `human-character`): same human
  character configuration as `human-character.vkscene` with four ground lanes
  matching `CharacterGroundSurface` presets — flat ground, 6-degree incline
  ramp, 6-degree decline ramp and a 0.12 m step at `z = 1.5` (lanes centred
  at `x = -6, -2, 2, 6`, with a narrow centre flat strip at `x = 0` for
  the interactive Studio default pose/ground). Select it with `VULKAN_HUMAN_LOCOMOTION_SCENE=1` or
  `VULKAN_GENERATE_SCENE=human-locomotion-validation`.
- Project: 18 sequences at 30 FPS, each baked from 120 Hz fixed-step
  `CharacterLocomotionRuntime` stepping sampled through
  `samplePose(interpolationAlpha)` into `Character.Root.Position/Rotation`,
  `Character.Pelvis.VerticalOffset`, `Character.Body.Breathing`, all 132
  non-root articulated bone rotations, 24 grouped muscle activation channels,
  10 anatomy constants, tracking `camera.position/target/fov` keys and 12
  daylight environment tracks: `walk_three_quarter`, `walk_side`, `walk_front`,
  `walk_rear`, `run_three_quarter`, `walk_run_walk`, `walk_stop`, `walk_turn`,
  `turn_in_place`, `sit_stand`, `squat_stand`, `kneel_stand`,
  `single_leg_balance`, `balance_recovery`, `gesture_reach_wave`,
  `terrain_incline`, `terrain_decline`, `terrain_step`.
- CPU tests: `scripts/test_human_locomotion.sh` (205 checks),
  `scripts/test_human_character.sh` (1,738 checks including 27 project/track
  checks) and `scripts/bench_human_locomotion.sh`
  (`logs/human-locomotion-animation-upgrade/measurement/benchmark.{json,log}`).
- Maximum-quality visual render command (from `bin/`, the app selects the
  custom validation scene and renders all sequences into one folder per
  sequence slug under the output directory; set
  `VULKAN_HUMAN_LOCOMOTION_SEQUENCE=<key|index>` for a single sequence):

```bash
mkdir -p ../logs/human-locomotion-animation-upgrade/renders/full
VULKAN_GRAPHICS_QUALITY=maximum VULKAN_HIDE_UI=1 VULKAN_NO_VIDEO=1 \
  VULKAN_ANIMATION_AUTOTEST=human_locomotion_validation \
  VULKAN_HUMAN_LOCOMOTION_SCENE=1 \
  VULKAN_ANIMATION_WIDTH=960 VULKAN_ANIMATION_HEIGHT=540 \
  VULKAN_ANIMATION_OUTPUT="$PWD/../logs/human-locomotion-animation-upgrade/renders/full" \
  ./app
```

The project document, per-sequence PNG frames and `manifest.json` files are
written under the task folder; see
`docs/human_locomotion_animation_upgrade.tex` and
`logs/human-locomotion-animation-upgrade/` for the validation evidence.

## CPU tests

- `scripts/test_human_character.sh` (`tests/human_character_test.cpp`,
  **1,738 checks, 0 failures**):
  skeleton/joints/templates/SDF/gait/walking project plus biomechanics
  movement checks (9 added: deep-squat pelvis lowering, hip-abduction knee
  separation, shoulder-abduction wrist displacement, bilateral pinch, opposing
  pronation/supination twist, calibrated limb-proportion scaling, running gait
  validity/flight/stance/IK/finiteness); checks the 150 tracks,
  all 86 gait-bone tracks matching `CharacterGait`, registration/controller
  mapping of every `Character.*` track, dynamic channel ranges, banner paths,
  deterministic round-trip and in-place loop, plus the 18-sequence
  `HumanLocomotionValidationProject` track/range/camera/scenario/determinism/
  JSON-round-trip checks.
- `scripts/test_human_locomotion.sh` (`tests/human_locomotion_test.cpp`,
  **205 checks, 0 failures**): movement profile, analytic ground, walking
  eight-phase gait/contact/IK/slip/roll/COM, running flight, speed/flag
  transitions, stop, turning, standing/weight-shift/single-leg/balance impulse
  recovery, sit/squat/kneel and mixed posture timelines, gestures/release/
  point fingers/wave/object reach, grouped activation response, analytic
  terrain, full-precision uint32 variation seeds, combined-posture normalization,
  single-leg support-side toggle stability, independent object reach without
  a gesture, non-finite interpolation-alpha sanitization, paused seek
  preservation and fixed-step runtime seek/advanceTo/frame-rate/
  interpolation/pause/stepOnce/export sampling.
- `scripts/test_human_anatomy.sh` (`tests/human_anatomy_test.cpp`):
  multilayer anatomy core tests including extended 4 s gait plus facial
  microanatomy, procedural skin v2, advanced eye/nail and facial anatomy
  upgrade checks (1884 total, 0 failures): eyelid margin globe contact/continuity/blink/partial/squint/
  wide/independent closure, canthus/tearline/fold/margin controls and
  eye-adaptation contracts, five-station procedural eyelash curvature/taper/
  root spacing/eye clearance/blink/partial/squint/wide deformation/detail
  scaling and controls, 20 CurvedPlate nails with sampled SDF curvature/
  Lipschitz/CPU-GPU packed parity, beds/folds/cuticles/hyponychium/frames/
  articulation/digit proportions and curvature/thickness/free-edge controls,
  v3 skin sidecar CPU parity (286-word layout with 212-word legacy prefix and
  new global/regional chromophore extension; legacy v1/v2 prefix decode tests)
  plus header words 6-7
  nail roughness/lunula appearance, global/regional texture and thickness
  controls, inspection mode id, wrinkle drivers), range/sanitization/
  default-migration/serialization/content-hash checks, tension-scaled
  localized crease fields, seven skin inspection modes' keys/masks/ids/JSON
  round-trip, shader source contract (Worley pores, anatomical crease families,
  eye-region mucosa/lash/nail branches, inspection modes, accepted versions
  1.5--2.5), explicit 7--11-station per-muscle routes for all 230 muscles with
  no generic sinusoidal fallback, architecture/pennation/attachment-extent/
  tendon-fraction/aponeurosis/profile uniqueness/layer and compartment ordering/
  multi-head distinction contracts, anatomical-route contraction shortening/
  volume/tendon-stiffness, articulated origin/insertion following, outward
  normal skin contour influence controls and serialized global belly-length/
  pennation/skin-influence profile fields.
- `scripts/test_human_anatomy_validation.sh`
  (`tests/human_anatomy_validation_test.cpp`): validation scene and metadata
  validation against the 121-view catalogue (68 previous views preserved in order + 19 facial anatomy/landmark views),
  pose preset reachability through `PosePresetCatalogue`, clean validation
  project/frame/camera-view bounds, single-view and unknown-view behaviour,
  look-at orientation and deterministic round-trip (819 checks, 0 failures).
- `scripts/test_scene_documents.sh`, `scripts/test_weather_documents.sh`,
  `scripts/test_animation_studio.sh --cpu`: built-in scene library (now
  including the validation scene and Tree Lab validation scene) and Animation
  Studio CPU contracts.

### Human-environment interaction validation (`human_environment_interaction_validation`)

- Scene: `assets/scenes/human-environment-interaction-validation.vkscene` (`sceneType`
  `human-environment-interaction-validation`, `sceneKind` `human-character`): static
  table, chair, wall, stop wall and plinths with fine octree tiles plus nine
  dynamic props in `sceneConfiguration.interaction.objects`.
- Project: `HumanEnvironmentInteractionValidationProject` — 12 demonstrations ×
  four views (three-quarter/side/front/rear) = 48 deterministic 30 FPS sequences
  baked from the 120 Hz `CharacterInteractionRuntime`; tracks cover root, all 132
  non-root bones, 24 muscles, pelvis/breathing, camera/environment, playback
  metadata and dynamic object transforms.
- Autotest: `VULKAN_ANIMATION_AUTOTEST=human_environment_interaction_validation`
  (aliases `human-environment-interaction-validation`,
  `human_environment_interaction`, `human_interaction`), optional
  `VULKAN_HUMAN_INTERACTION_SEQUENCE=<key|index>`, `VULKAN_HUMAN_INTERACTION_STILLS=1`
  (representative single PNG per sequence), `VULKAN_ANIMATION_WIDTH/HEIGHT/TIME`
  (`VULKAN_ANIMATION_PREVIEW_FRAME`). Scene selection:
  `VULKAN_HUMAN_INTERACTION_SCENE=1`,
  `VULKAN_GENERATE_SCENE=human-environment-interaction-validation`. Live Studio
  overrides use `VULKAN_HUMAN_INTERACTION_*` (see
  `docs/specs/human-environment-interaction.md`).
- Tests/benchmark: `scripts/test_human_interaction.sh` (251+26 checks),
  `scripts/bench_human_interaction.sh`; report
  `docs/human_environment_interaction_upgrade.tex`.

## Related multi-character validation

The multi-character social interaction validation scene
`assets/scenes/human-social-interaction-validation.vkscene` (`sceneType`
`human-social-interaction-validation`) reuses the same `human-character`
builder/controller and adds four explicitly configured participants, a
discussion plinth, group conversation configuration, relationships and speech
cues. `HumanSocialInteractionValidationProject` bakes 12 demonstrations in four
views (48 sequences) with primary `Character.*` and additional
`Character.Social.Participant.<n>.*` tracks; see
`docs/specs/human-social-interaction.md` and
`docs/human_social_interaction_upgrade.tex`.


## Related voice/speech validation

The dedicated voice/speech validation scene
`assets/scenes/human-voice-speech-validation.vkscene` (`sceneType`
`human-voice-speech-validation`) reuses the same `human-character` builder/
controller and adds four explicitly voiced participants (English and European
Portuguese), pronunciation entries, dialogue and synchronized events.
`HumanVoiceSpeechValidationProject` bakes 12 demonstrations × 4 close-up/medium
views (48 sequences) with baked facial action/speech/tongue tracks; see
`docs/specs/human-voice-and-speech.md` and
`docs/human_voice_and_speech_upgrade.tex`.


## Complete skeletal, dentition, cranial/brain anatomy and male/female profiles

The complete anatomical upgrade adds the persisted `skeletal`
(`SkeletalMorphology`: `custom`/`male`/`female` presets plus centralized
anthropometric modifiers, pelvic/cranial/brain measurements, robusticity,
individual asymmetry and age) and `dental` (`CharacterDentalProfile`) profile
blocks. `CharacterSkeleton` (237 stable bone ids; existing 133 unchanged) is
constructed or rebuilt from the profile together with all bone geometry,
landmarks, muscle/tendon/fascia rest paths, soft-tissue warp, 32-tooth
permanent dentition (optional 20-tooth primary), alveolar/gingival and
brain/cranial structures. See `docs/specs/human-skeletal-cranial-anatomy.md`
and `docs/human_skeleton_cranial_anatomy_upgrade.tex` for the full contract.

Visualization modes appended after the 25 baseline modes (82 total after
Tasks 11--14; the integration task appends `skin-skeleton`, `skin-muscles`
and `muscles-skeleton`):
`dentition`, `dental-enamel`, `dental-dentin`, `dental-pulp`,
`dental-cementum`, `dental-ligament`, `brain`, `skull`, `spine`, `rib-cage`,
`shoulder-girdle`, `pelvis` and `skull-brain`. `characterVisualizationBoneAllowed`
restricts regional skeletal modes to their bone subsets, dental modes restrict
to `Mouth`, `Brain`/`Skull and Brain` select the internal brain/cranial layers,
and the optional single-bone filter (`setInspectedBone`) isolates one bone on
top of the active mode. The Brain layer is excluded from `Complete` external
rendering. The Studio section **Skeletal Profile, Dentition & Brain** exposes
the profile preset selector, morphology sliders with live measurements, dental
and per-tooth visibility controls, and inspection mode/bone buttons.
Task 11 appends five muscular inspection modes after the 41-mode catalogue:
`IntermediateMuscles` (`intermediate-muscles`, depthLayer 1 only),
`MuscleOriginsInsertions` (`muscle-origins-insertions`, posed muscle bodies plus
origin/insertion marker spheres), `MuscleFibers` (`muscle-fibers`, posed
pennation-oriented fibre line overlays), `MuscleLeftRight` (`muscle-left-right`,
left superficial vs right deep comparison) and `MuscleContraction`
(`muscle-contraction`, muscle-only activation/relaxation inspection).

The validation catalogue appends 34 views after the preserved 87-view baseline,
plus 7 integration views (`brain-posterior`, `shoulder-front/back/side/three-quarter`,
`skeleton-shoulder-back/three-quarter`), the 21 Task 05 vertebral views (`vertebral-column-posterior` .. `vertebral-context-posterior`) and the 15 Task 06 thoracic views (`thoracic-cage-anterior/posterior/lateral/oblique`, `thoracic-upper-ribs`, `thoracic-mid-ribs`, `thoracic-lower-ribs`, `thoracic-floating-ribs`, `thoracic-sternum-anterior/lateral`, `thoracic-costochondral`, `thoracic-costovertebral`, `thoracic-costotransverse`, `thoracic-cross-section`, `thoracic-context`) and the 15 Task 07 pelvic views (`pelvic-girdle-anterior/posterior/left-lateral/right-lateral/superior/inferior/oblique`, `pelvic-acetabular-closeup`, `pelvic-sacroiliac-closeup`, `pelvic-pubic-symphysis-closeup`, `pelvic-obturator-foramina-closeup`, `pelvic-inlet`, `pelvic-outlet`, `pelvic-floor-context`, `pelvic-context`) the 15 Task 04 shoulder views (`shoulder-girdle-anterior/posterior/left-lateral/right-lateral/superior/inferior/oblique`, `shoulder-glenoid-closeup`, `shoulder-acromioclavicular-closeup`, `shoulder-sternoclavicular-closeup`, `shoulder-coracoid-closeup`, `shoulder-scapulothoracic-cross-section`, `shoulder-rotator-cuff`, `shoulder-context`, `shoulder-scapular-posterior-closeup`) and the 15 Task 08 upper-limb views (`upper-limbs-anterior/posterior/left-lateral/medial/superior/inferior/oblique`, `upper-limb-elbow-closeup`, `upper-limb-wrist-closeup`, `upper-limb-carpal-tunnel`, `upper-limb-palm`, `upper-limb-dorsal-hand`, `upper-limb-thumb`, `upper-limb-finger-joints`, `upper-limb-context`) and the 15 Task 09 lower-limb views (`lower-limbs-anterior/posterior/left-lateral/medial/superior/inferior/oblique`, `lower-limb-hip-closeup`, `lower-limb-knee-closeup`, `lower-limb-ankle-closeup`, `lower-limb-foot-plantar`, `lower-limb-foot-dorsal`, `lower-limb-foot-arch`, `lower-limb-toes-closeup`, `lower-limb-context`), and the 29 Task 02 craniofacial views + 35 Task 03 deep-validation views (`skull-anterior`, `skull-posterior`, `skull-left/right-lateral`, `skull-left/right-three-quarter`, `skull-superior`, `skull-inferior`, `skull-base-inferior-oblique`, `skull-orbit-left/right`, `skull-nasal-aperture`, `skull-zygomatic-left/right`, `skull-mandible-anterior/left-lateral`, `skull-mandibular-notch-left`, `skull-tmj-condyle-left`, `skull-foramen-magnum`, `skull-occipital-condyles`, `skull-sphenoid-basicranium`, `skull-ethmoid-cribriform`, `skull-hard-palate`, `skull-temporal-left`, `skull-sutures-superior-oblique`, `skull-cervical-context`, `skull-hyoid`, `skull-ossicles-left/right`), for 288 total; the authored validation scenes
(`assets/scenes/human-anatomy-validation.vkscene` and
`assets/scenes/human-character.vkscene`) mirror the complete catalogue:
`skeleton-head-front/side/three-quarter`, `skeleton-spine-front/side`,
`skeleton-ribs-front/side`, `skeleton-shoulder-front/side`,
`skeleton-pelvis-front/side`, `skeleton-hand-left/right`,
`skeleton-foot-left/right`, `dentition-front`, `dentition-upper-arch`,
`dentition-lower-arch`, `dentition-side-occlusion-left/right`,
`dentition-tooth-incisor/molar`, `dentition-internal-enamel/dentin/pulp/
cementum/ligament`, `brain-superior/anterior/lateral-left/right/oblique/
in-cranial` and `brainstem-cerebellum`. Set
`VULKAN_HUMAN_ANATOMY_PROFILE=male|female|custom` with any validation render
command to compare profiles under identical cameras/lighting.
Task 12 appends eight connective inspection modes after the 46-mode catalogue:
`Ligaments`, `Aponeuroses`, `DeepFascia`, `SuperficialFascia`,
`ConnectiveTissue`, `ConnectiveAttachments`, `ConnectiveLeftRight` and
`ConnectiveIsolation` (`VULKAN_HUMAN_ANATOMY_ISOLATE=<structure-id>`).
Task 13 appends eight integumentary/adipose inspection modes to reach 62:
`SuperficialAdipose`, `DeepAdipose`, `DermisLayers`, `EpidermisLayers`,
`SkinAppendages`, `AdiposeOnly`, `SkinOnly` and `SkinCrossSection` (the last
adds controller-side per-layer abdominal cutaway primitives across the
epidermis/dermis strata, superficial/deep fat and septa; the full
muscle/fascia catalogues are intentionally omitted from this close-up mode
to keep it responsive on integrated GPUs).
Task 14 appends twenty cardiopulmonary/vascular inspection modes to reach 82:
`Cardiopulmonary`, `HeartOnly`, `HeartExternal`, `HeartChambers`,
`HeartValves`, `HeartLayers`, `HeartConduction`, `CoronaryArteries`,
`CoronaryVeins`, `CoronaryCirculation`, `PulmonaryCirculation`,
`SystemicArteries`, `SystemicVeins`, `LungsOnly`, `LungLobes`,
`BronchialTree`, `AlveoliInspection`, `PleuraPericardium`,
`CardiopulmonaryCrossSection` (controller-side cutaways through pericardium,
epicardium, myocardium and selected lung lobes) and `Circulation` (vessel
layers plus animated flow markers). `VULKAN_HUMAN_ANATOMY_CARDIAC_PHASE`,
`VULKAN_HUMAN_ANATOMY_RESPIRATORY_PHASE`, `VULKAN_HUMAN_ANATOMY_ALVEOLAR_LOD`,
`VULKAN_HUMAN_ANATOMY_FLOW_SPEED` and `VULKAN_HUMAN_ANATOMY_CARDIO_ISOLATE`
set deterministic phase/LOD/flow/isolation capture controls.
`VULKAN_HUMAN_ANATOMY_MODE=<mode-key>` (or `VULKAN_HUMAN_ANATOMY_SWEEP`) selects
modes for skeletal/dental/brain/connective/integumentary captures, and
`VULKAN_HUMAN_ANATOMY_BODY_TYPE=<preset-key>` applies a deterministic body
composition preset before rendering so regional adipose/skin comparisons use
identical cameras, pose and lighting. The Task 13 CPU suite is
`scripts/test_human_integumentary_system.sh`
(`tests/human_integumentary_system_test.cpp`), covering adipose compartment
and appendage inventories, layer schema, regional thickness, dermal/epidermal
strata, deterministic presets, deformation, SDF/Lipschitz/CPU-GPU parity and
measured performance. The Task 14 CPU suite is
`scripts/test_human_cardiopulmonary_system.sh`
(`tests/human_cardiopulmonary_system_test.cpp`), covering the 216-structure
cardiopulmonary catalogue and flow/airway connectivity, four chambers/walls/
valves/conduction/coronaries, lungs/fissures, bronchial/alveolar hierarchy,
pulmonary/systemic vessels, cardiac/respiratory/flow motion, SDF/Lipschitz/
CPU-GPU parity and measured performance. The dedicated CPU suite is
`scripts/test_human_skeleton_cranial_anatomy.sh`
(`tests/human_skeleton_cranial_anatomy_test.cpp`), covering profile
serialization/migration/presets, complete bone inventory/coverage,
measurements (stature, cranial/external head, brain/cavity containment,
rib/vertebra/disc counts and curvature, shoulder/glenohumeral, pelvic
dimorphism, dental arches/occlusion/tooth layers, jaw motion, muscle
attachment consistency), visualization modes, profile switching, determinism,
CPU/GPU word parity and performance budgets.

### Task 15 digestive system extension
Task 15 appends eighteen digestive/accessory-organ/peritoneum inspection
modes to reach 158 modes (Task 15 `digestive`, `digestive-oral-cavity`,
`digestive-tongue`, `digestive-teeth`, `digestive-salivary-glands`,
`digestive-pharynx-esophagus`, `digestive-stomach`,
`digestive-small-intestine`, `digestive-large-intestine`, `digestive-liver`,
`digestive-biliary`, `digestive-pancreas`,
`digestive-peritoneum-mesentery`, `digestive-tract-only`,
`digestive-accessory-organs`, `digestive-internal-lumens`,
`digestive-process` and `digestive-cross-section`), thirteen layers (62 total)
and ten material styles (64 total). Headless overrides are
`VULKAN_HUMAN_ANATOMY_DIGESTIVE_PHASE`, `_LOD`, `_SPEED`, `_DISTENSION`,
`_STAGE` and `_ISOLATE`; `VULKAN_HUMAN_ANATOMY_EXTRA_LAYERS` is a capture-only
union (`body`, `digestive-all`, `cardiopulmonary-all` or layer keys) for
combined-context evidence and is not serialized. The regression suite
`scripts/test_human_digestive_system.sh` runs
`tests/human_digestive_system_test.cpp` (54 checks) covering the 171-structure
digestive catalogue, tract/duct connectivity, spatial placement, mucosal LOD,
deterministic process stages, SDF/Lipschitz/normals and CPU/GPU packed parity;
captures are stored under `logs/human-digestive-system/`.

### Task 08 upper limb and hand extension
Task 04 appends twenty shoulder modes, Task 07 appends fifteen pelvic modes
and Task 08 appends twenty-two upper-limb modes to reach 180 visualization
modes after Task 08 (201 after Task 09): `upper-limbs-complete`, `left-upper-limb`, `right-upper-limb`,
`humeri`, `radius-ulna`, `elbow-joints`, `radioulnar-joints`, `carpals`,
`wrist-joints`, `metacarpals`, `phalanges`, `thumb`, `finger-joints`,
`forearm-flexors`, `forearm-extensors`, `intrinsic-hand-muscles`,
`hand-tendons-retinacula`, `carpal-tunnel`, `upper-limb-ligaments-fascia`,
`upper-limb-landmarks`, `upper-limb-articulation` and
`upper-limb-lod-comparison` (`characterUpperLimbPrimitiveAllowed` in
`CharacterUpperLimbInspectionFilter.hpp/.cpp`). Capture-only runtime controls
are `VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ISOLATE=<left|right|humerus|radius|ulna|forearm|carpals|wrist|metacarpals|phalanges|elbow|thumb|index|middle|ring|little|bone-key|display-name>`,
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_SIDE=left|right`,
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_DIGIT=<thumb|index|middle|ring|little|1..5>`,
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_ELBOW_CROSS_SECTION=1`,
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_WRIST_CROSS_SECTION=1`,
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_CARPAL_TUNNEL=1`,
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_DETAIL=<0.25|0.5|1.0>` and
`VULKAN_HUMAN_ANATOMY_UPPER_LIMB_MOTION=<comma-separated elbow-flexion|elbow-extension|pronation|supination|wrist-flexion|wrist-extension|radial-deviation|ulnar-deviation|finger-flexion|finger-extension|finger-abduction|finger-adduction|thumb-opposition|thumb-reposition|grasp|combined>`.
The Task 08 dedicated suite is `scripts/test_human_upper_limbs_hands.sh`
(`tests/human_upper_limbs_hands_test.cpp`), and evidence is stored under
`logs/human-upper-limbs-hands/`.

### Task 09 lower limb and foot extension
Task 09 appends twenty-one lower-limb modes to reach 201 visualization modes:
`lower-limbs-complete`, `left-lower-limb`, `right-lower-limb`, `femora`,
`patellae-knees`, `tibiae-fibulae`, `ankle-joints`, `tarsal-bones`,
`metatarsals`, `phalanges-toes`, `hip-joints`, `knee-joints`,
`ankle-articulation`, `foot-arches`, `foot-plantar`, `foot-dorsal`,
`lower-limb-ligaments-fascia`, `lower-limb-muscle-attachments`,
`lower-limb-tendons`, `lower-limb-lod-comparison` and
`lower-limb-cross-section` (`characterLowerLimbPrimitiveAllowed` in
`CharacterLowerLimbInspectionFilter.hpp/.cpp`). Capture-only runtime controls
are `VULKAN_HUMAN_ANATOMY_LOWER_LIMB_ISOLATE=<left|right|femur|patella|tibia|fibula|tarsals|metatarsals|phalanges|foot|hip|knee|ankle|hallux|toe2..toe5|digit-1..5|bone-key|display-name>`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_SIDE=left|right`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_DIGIT=<hallux|toe2|toe3|toe4|toe5|1..5>`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_HIP_CROSS_SECTION=1`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_KNEE_CROSS_SECTION=1`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_ANKLE_CROSS_SECTION=1`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_FOOT_CROSS_SECTION=1`,
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_DETAIL=<0.25|0.5|1.0>` and
`VULKAN_HUMAN_ANATOMY_LOWER_LIMB_MOTION=<comma-separated hip-flexion|hip-extension|hip-abduction|hip-adduction|hip-rotation|knee-flexion|knee-extension|tibial-rotation|ankle-dorsiflexion|ankle-plantarflexion|foot-inversion|foot-eversion|foot-abduction|foot-adduction|toe-flexion|toe-extension|hallux-flexion|standing|walking|squat|sit|toe-off|heel-contact|foot-placement|single-leg|combined>`.
The Task 09 dedicated suite is `scripts/test_human_lower_limbs_feet.sh`
(`tests/human_lower_limbs_feet_test.cpp`), and evidence is stored under
`logs/human-lower-limbs-feet/`.

Task 02 appends 29 craniofacial cameras (224 -> 288 total) covering anterior,
posterior, left/right lateral, left/right three-quarter, superior, inferior,
inferior-oblique base, left/right orbital, nasal aperture, left/right
zygomatic, mandible anterior/left-lateral, left mandibular notch/condyle, left
TMJ condyle, foramen magnum, occipital condyles, sphenoid/basicranium, ethmoid
cribriform, hard palate, left temporal/mastoid, superior-oblique vault
sutures, cervical context, hyoid and left/right auditory ossicles. The
`skull` visualization mode's bone filter excludes cervical vertebrae, so
`skull-cervical-context` shows skull-only geometry in that mode; render the
same camera with the existing `skeleton` mode for upper-cervical-spine context
(evidence under `logs/human-skull-reconstruction/final/cervical_context/`).
Capture-only
`VULKAN_HUMAN_ANATOMY_SKULL_ISOLATE=<vault|face|mandible|hyoid|ossicles|basicranium|bone-key|display-name>`
(optionally with `left`/`right`) filters skull primitives in
`HumanCharacterStudioController`; the dedicated focused suite is
`scripts/test_human_skull_anatomy.sh` (`tests/human_skull_anatomy_test.cpp`)
and evidence is stored under `logs/human-skull-reconstruction/`.

### AIB-02 digestive anatomical validation and corrections
AIB-02 audited the committed Task 15 implementation (baseline commit
`54b67ebb`, Task 15 `79f7b53d`) against anatomical and geometric expectations
and applied narrow corrections with regression coverage: the T10 diaphragmatic
hiatus is thoracic/chest and emitted in `PharynxEsophagus` (visible in
oesophageal mode and intersecting the thoracic oesophagus); the four
physiological oesophageal narrowing cuts are eccentric side notches rather
than through-wall ellipsoids so the thoracic tube remains continuous; the accessory
pancreatic duct branches from the main duct to the minor papilla on the
descending duodenum superior to the ampulla; hepatic/splenic flexure ordering
and transverse colon/mesocolon routing clear the liver, stomach and pancreas;
the gastric cardia bridges GE junction to fundus/body and distension scales
curvatures/incisure/rugae around the gastric body while anchoring curvature
ends; the mesenteric root joins the mesentery proper and sigmoid mesocolon
supports the sigmoid colon. The geometry-layer helper
`characterVisualizationDigestiveMucosaAllowed(mode, surfaceGroup)`
(`src/geometry/character/CharacterDigestiveMucosaFilter.hpp/.cpp`) restricts
the shared `DigestiveMucosa` layer to the selected organ/system in organ-focused
modes. `HumanCharacterStudioController` adds `setCaptureExtraLayerMask()` for
`VULKAN_HUMAN_ANATOMY_EXTRA_LAYERS`. New Maximum evidence, before/after
captures, baseline geometry probe, test logs and the compiled report live
under `logs/human-digestive-validation/` and
`logs/reports/human-digestive-validation/`; original Task 15 evidence is
preserved under `logs/human-digestive-system/`.



## Task 05 hair validation sweeps
`VULKAN_HUMAN_ANATOMY_SWEEP=hair_` (or `all`) runs the appended deterministic
Task 05 hair matrix in the existing `human_anatomy_validation` offline project:
neutral default/profile, dense straight short/long, wavy, curly, cropped/long,
hairline high, temporal recession, crown thinning, long sideburns, sparse/dense/
groomed beard, moustache variation, existing eyebrow/eyelash sparse/dense,
sparse/dense regional body hair (chest/arm/leg), dark/light/red-yellow/grey
pigmentation, high natural variation, head-turn pose, near/medium/far LOD views
(`closeup-face`, `muscle-anterior-full`, `front`) and six appended hair
diagnostics (`hair-density`, `hair-direction`, `hair-roots`, `hair-pigment`,
`hairline-coverage`, `hair-lod`). Hair frames use the existing commit path;
the default scene views/counts (288) are unchanged. The new CPU contract runner
is `scripts/test_human_hair_system.sh` (hair profile/pigmentation/schema-5/
determinism/geometry/GPU packing/BVH/shader contracts); validation is run with
`VULKAN_GRAPHICS_QUALITY=maximum` and captures stored under
`logs/human-hair-system/visual/`. Human/anatomy validation automatically
selects the RADV ACO-safe compact character flat module
(`OctreeRaymarchShadeFlatCharacter.frag.spv`; full dynamic character field,
Task 04 skin sidecar and Task 05 hair block/BVH retained; non-character
dynamic bodies and the full static material graph compiled out); set
`VULKAN_OCTREE_COMPACT_CHARACTER_SHADE=0` to force the standard flat module.
At the default 1280x720 Maximum capture (`VULKAN_ANIMATION_WIDTH=1280`,
`VULKAN_ANIMATION_HEIGHT=720`) the `human_anatomy_validation` autotest and
`VULKAN_HUMAN_ANATOMY_SWEEP=hair_` / `VULKAN_HUMAN_ANATOMY_VIEW(s)` controls
produce the capture set; logs contain no validation errors. Human/anatomy validation automatically
selects the RADV ACO-safe compact character flat module
(`OctreeRaymarchShadeFlatCharacter.frag.spv`; full dynamic character field,
Task 04 skin sidecar and Task 05 hair block/BVH retained, non-character
dynamic bodies and the full static material graph compiled out); set
`VULKAN_OCTREE_COMPACT_CHARACTER_SHADE=0` to force the standard flat module.
At the default 1280x720 Maximum capture (`VULKAN_ANIMATION_WIDTH=1280`,
`VULKAN_ANIMATION_HEIGHT=720`) the same `human_anatomy_validation` autotest
and `VULKAN_HUMAN_ANATOMY_SWEEP=hair_` / `VULKAN_HUMAN_ANATOMY_VIEW(s)`
controls produce the capture set; logs contain no validation errors.
