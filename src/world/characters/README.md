# `src/world/characters/` — Character instances, walking gait and project

Vulkan-free per-instance character runtime, deterministic walking-gait solver
and native Animation Studio project builder for the initial Human Character
Studio vertical slice
([`docs/human_character_studio.tex`](../../../docs/human_character_studio.tex)).

| File | Role |
|---|---|
| `CharacterInstance.hpp/.cpp` | Binds persistent region template keys into `CharacterGeometryLibrary` with reference counting, independent pose/visibility, combined articulated SDF/normal evaluation and conservative step helper; supports copy/move and per-region template rebind (COW). |
| `CharacterGait.hpp/.cpp` | Deterministic walking gait: stance foot locking via analytic two-bone leg IK, heel strike/toe-off foot pitch with sole clearance, pelvis bob/sway/yaw/roll, spine/chest counter-rotation, opposing arm swing, wrist compensation and head stabilization. |
| `GaitSample.hpp` | Per-time gait diagnostics (stance/contact flags, plant positions, ankle targets, sole clearance, foot pitch). |
| `CharacterDiagnostics.hpp` | Runtime counters shown by the studio widget and used by tests/diagnostics. |
| `HumanWalkAnimation.hpp/.cpp` | Builds the native version-2 Animation Studio four-second walking project (30 FPS, 120 frames) with stable `Character.*` property tracks, tracking camera, daylight environment and simulation state, and the default green-keyed bottom-left branding banner overlay; supports forward and in-place cycle modes. Forward/in-place exports render `human_walk_4s_banner.mp4` / `human_walk_in_place_4s_banner.mp4`. |

The scene is `assets/scenes/human-character.vkscene`; the saved forward project
is `assets/animations/human_walk_4s.vkanim`. Application wiring lives in
`src/app/controllers/HumanCharacterStudioController.*`, the widget in
`src/ui/widgets/HumanCharacterStudioWidget.*`, and GPU evaluation extends the
existing dynamic SDF record/shader path.
