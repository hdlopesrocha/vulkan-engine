# `src/world/characters/` — Character instances, walking gait and project

Vulkan-free per-instance character runtime, multilayer anatomy integration,
deterministic walking-gait solver and native Animation Studio project builder
for the Human Character Studio
([`docs/human_character_studio.tex`](../../../docs/human_character_studio.tex),
[`docs/human_anatomy_multilayer.tex`](../../../docs/human_anatomy_multilayer.tex)).

| File | Role |
|---|---|
| `CharacterInstance.hpp/.cpp` | Binds persistent granular+legacy region template keys into `CharacterGeometryLibrary` with reference counting, independent pose/visibility, legacy combined articulated SDF evaluation and conservative step; owns a `CharacterAnatomyDeformer` configured from `CharacterDefinition::anatomy` with `setAnatomyProfile(profile,error,dirtyRegionMask)`, `setJointConstraint()`, `updateAnatomy(activation,time,breathing,forceAll)`, `evaluateAnatomySdf/Layer/Normal` and `anatomyDeformer()`; supports copy/move and per-region template rebind (COW). |
| `CharacterGait.hpp/.cpp` | Deterministic walking gait: stance foot locking via analytic two-bone leg IK, heel strike/toe-off foot pitch with sole clearance, pelvis bob/sway/yaw/roll, spine/chest counter-rotation, opposing arm swing, wrist compensation and head stabilization; extended with detail vertebral segments, clavicle/scapula stabilization, finger curl, toe flexion/spread, lateral weight transfer and muscle-activation diagnostics while keeping original primary-bone/IK/planting contracts. |
| `GaitSample.hpp` | Per-time gait diagnostics: original stance/contact/plant/clearance/pitch/ankle targets plus `lateralWeightTransfer`, heel-strike/toe-off, toe flexion, finger curl and quadriceps/hamstring/calf/glute/deltoid/core activation estimates. |
| `CharacterDiagnostics.hpp` | Runtime counters shown by the studio widget/tests: legacy character/region/bone/template/body/GUI byte/timing counters plus anatomy primitive/layer counts, muscle/tendon/fascia/landmark counts, rounded-box count and deformer version/rebuild counters. |
| `CharacterPropertyChannels.hpp/.cpp` | Shared stable `Character.<CompactDisplayName>.Rotation` bone-channel mapping (`compactBoneName`, `bonePropertyId`, `boneFromPropertySuffix`) used by the walk/validation builders, tests and `HumanCharacterStudioController` so every articulated skeleton bone has one consistent animation property id. |
| `HumanWalkAnimation.hpp/.cpp` | Builds the native version-2 Animation Studio four-second multilayer-anatomy walking project (30 FPS, 120 frames, 150 tracks) from `CharacterGait::evaluate`: generation-stable `Character.Root.*`, pelvis offset/breathing, all 86 gait-articulated skeleton bones (trunk, detail vertebrae, clavicles/scapulae, hips/knees/ankles, shoulders/elbows/wrists, all 28 finger/thumb phalanges and 28 toe phalanges), 24 gait-sampled/derived muscle-activation channels, toe curl/arch, hand tendon visibility/thumb opposition, subtle soft-tissue fat-envelope modulation, heartbeat/breath rate/postural sway, neutral gaze/jaw/blink tracks, tracking camera, daylight environment and simulation state; supports forward and in-place cycle modes with `human_walk_4s_banner.mp4` / `human_walk_in_place_4s_banner.mp4` paths and the default branding overlay. |
| `HumanAnatomyValidationProject.hpp/.cpp` | CPU-only reader/builder for the dedicated anatomy validation scene: parses/validates `sceneConfiguration.anatomyValidation` views against `CharacterAnatomyValidation::cameraViews()`, exposes default view, pose, visualization mode and available demo poses, provides `lookAtOrientation()`, builds a clean (no overlay) one-frame-per-view PNG inspection `AnimationProject` (all 11 catalogue views in 11 frames or one selected view in one frame; `camera.position`/`camera.target`/`camera.fov` constant tracks) with `defaultRenderSettings()` and `VULKAN_ANIMATION_AUTOTEST=human_anatomy_validation` mode aliases. |

The walking scene is `assets/scenes/human-character.vkscene` (explicit
`character.anatomy` profile plus `anatomyValidation` metadata); the dedicated
validation scene is `assets/scenes/human-anatomy-validation.vkscene`
(`sceneType` `human-anatomy-validation`, same `human-character` builder/controller
with neutral studio lighting and all 11 standard views). Saved walking projects
are `assets/animations/human_walk_4s.vkanim` /
`human_walk_in_place_4s.vkanim`. Application wiring lives in
`src/app/controllers/HumanCharacterStudioController.*`, the widget in
`src/ui/widgets/HumanCharacterStudioWidget.*`, and GPU evaluation extends the
existing dynamic SDF record/shader path. See
[`docs/specs/human-anatomy-validation.md`](../../../docs/specs/human-anatomy-validation.md)
for the validation views, autotest hooks and render commands.
