# `src/core/character/` API

- `class AnatomicalId`: `AnatomicalId()`, `explicit AnatomicalId(std::string)`, `path()`, `cachedHash()`, `empty()`, `operator==/!=/<`, `static hashPath()`.
- `struct GeometryTemplateKey`: `nameSpace`, `name`, `schemaVersion`, `contentHash`; `valid()`, `canonicalString()`, `operator==/!=/<`.
- `enum class CharacterBoneId : uint32_t { Root=0, Pelvis, Spine, Chest, Neck, Head, LeftShoulder, LeftElbow, LeftWrist, RightShoulder, RightElbow, RightWrist, LeftHip, LeftKnee, LeftAnkle, RightHip, RightKnee, RightAnkle, Count }`; `kCharacterBoneCount`; `characterBoneKey()`, `characterBoneDisplayName()`, `characterBoneFromKey()`.
- `enum class CharacterRegion : uint32_t { Head=0, Neck, Thorax, Abdomen, Pelvis, LeftUpperArm, LeftForearm, LeftHand, RightUpperArm, RightForearm, RightHand, LeftThigh, LeftLowerLeg, LeftFoot, RightThigh, RightLowerLeg, RightFoot, Count }`; `kCharacterRegionCount`; `characterRegionId()`, `characterRegionDisplayName()`, `characterRegionFromId()`, `characterRegionBone()`, `characterRegionIsLeft()`.
- `enum class JointType { BallAndSocket=0, Hinge, Pivot, Condyloid, Saddle, Gliding, Vertebral, Count }`; `jointTypeName()`.
- `struct JointConstraint`: `type`, `constrained`, `limitMinDeg`, `limitMaxDeg`, `stiffness`, `damping`; `sanitize()`, `clampRotation(quat)`.
- `struct SkeletonBone`: `id`, `parent`, `restLocalTranslation`, `joint`.
- `struct SkeletonPose`: `rootPosition`, `rootRotation`, `localRotations[18]`, `localOffsets[18]`.
- `class CharacterSkeleton`: `bones()`, `bone(id)`, `boneAt(index)`, `indexOf(id)`, `boneCount()`, `clampPose(pose)`, `evaluateWorld(pose)`, `evaluateWorldRotations(pose)`, `boneWorldPosition(world,id)`.
- `class CharacterDefinition`: `id`, `name`, `ageProfile`, `heightScale`, `skeleton`, `regionTemplates[17]`, `regionVisible[17]`; `static defaultHuman()`, `validate(error)`, `toJson()`, `fromJson(node,error)`, `contentHash()`.
- `struct CharacterGaitParameters`: walking gait fields (defaults in header); `valid()`. Implemented by reports in `src/world/characters/README.md`.

Proposed future types from the architecture report (`MuscleDefinition`, `FacialDefinition`, `BodyProportions`, `SkinDefinition`, `HairDefinition`, etc.) are documented there but not yet implemented in this initial slice.
