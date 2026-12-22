# `src/core/character/` — Human Character Studio data model

Vulkan-free persistent and runtime character definitions for the Human
Character Studio. Long-term architecture and roadmap live in
[`docs/human_character_studio.tex`](../../../docs/human_character_studio.tex);
this folder holds the initial vertical-slice data model.

| File | Role |
|---|---|
| `AnatomicalId.hpp/.cpp` | Stable semantic anatomical identifier with authoritative path and cached FNV hash. |
| `GeometryTemplateKey.hpp/.cpp` | Content-addressed immutable geometry template key (`nameSpace`, `name`, `schemaVersion`, `contentHash`). |
| `CharacterBoneId.hpp/.cpp` | 18 stable semantic bone IDs (`skeleton.pelvis`, `skeleton.arm.left.elbow`, ...) with key parsing. |
| `CharacterRegion.hpp/.cpp` | 17 independently editable anatomical regions mapped to owning bones. |
| `JointType.hpp/.cpp`, `JointConstraint.hpp/.cpp` | Joint taxonomy and local Euler limit/stiffness/damping constraint with `clampRotation`. |
| `SkeletonBone.hpp` | Rest-pose bone record (stable id, parent index, rest translation, joint). |
| `SkeletonPose.hpp/.cpp` | Per-instance root transform, local bone rotations and local offsets. |
| `CharacterSkeleton.hpp/.cpp` | Default humanoid skeleton, pose clamping, world transforms/rotations. |
| `CharacterDefinition.hpp/.cpp` | Persistent character asset (id/name/age/height, skeleton, region template keys, visibility) with deterministic JSON codec and content hash. |
| `CharacterGaitParameters.hpp/.cpp` | Reusable deterministic gait-cycle parameters and validation. |

The animation/geometry/runtime layers build on these types:
[`src/geometry/character/`](../../geometry/character/README.md),
[`src/world/characters/`](../../world/characters/README.md).
