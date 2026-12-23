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
| `HumanWalkAnimation.hpp/.cpp` | Builds the native version-2 Animation Studio four-second walking project (30 FPS, 120 frames) with stable `Character.*` property tracks, tracking camera, daylight environment and simulation state; supports forward and in-place cycle modes. Main integration pass owns final scene/project wiring for extended channels. |

The scene is `assets/scenes/human-character.vkscene`; the saved forward project
is `assets/animations/human_walk_4s.vkanim`. Application wiring lives in
`src/app/controllers/HumanCharacterStudioController.*`, the widget in
`src/ui/widgets/HumanCharacterStudioWidget.*`, and GPU evaluation extends the
existing dynamic SDF record/shader path.
