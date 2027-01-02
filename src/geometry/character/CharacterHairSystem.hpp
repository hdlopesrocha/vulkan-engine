#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/HairSystemMetrics.hpp"
#include "src/core/character/SkeletonPose.hpp"
#include "src/geometry/character/CharacterHairStrand.hpp"
#include "src/geometry/character/CharacterPrimitive.hpp"

// Deterministic surface-based hair follicle/strand generator over the actual
// posed anatomy primitives. It samples the real epidermis surfaces using a
// seeded low-discrepancy (R2/Halton-style) sequence, maps roots/frames to the
// owning bone rest frame so placement is stable and L/R consistent under pose
// deformation, and returns bounded compact strand records (maxStrands cap).
// Existing eyebrow/eyelash SDF generators are not duplicated: those domains
// only contribute material/pigment/readout data.
class CharacterHairSystem {
public:
    static std::vector<CharacterHairStrand> generate(
        const std::vector<CharacterPrimitive>& primitives,
        const CharacterAnatomyProfile& profile,
        const CharacterSkeleton& skeleton, const SkeletonPose& basePose,
        float timeSeconds = 0.0f,
        uint32_t maxStrands = 8192u,
        uint32_t* outCandidateCount = nullptr,
        uint32_t* outRejectedCount = nullptr);

    // Deterministic readout estimates for Studio/report (bounded profile-based
    // strand counts and GPU memory estimate for the current metrics).
    static HairSystemMetrics estimateMetrics(const CharacterAnatomyProfile& profile,
                                             uint32_t maxStrands = 8192u);
    // LOD label at a camera distance using the same thresholds uploaded to
    // CharacterHairGpuBuffer (near < 0.90 m, medium < 1.80 m, far >= cap-only
    // fade transition up to 3.20 m). Diagnostic/readout helper only; runtime
    // LOD is evaluated in the existing shader from camera distance.
    static uint32_t lodLevelAtDistance(float cameraDistanceMetres);
    static const char* lodLabel(uint32_t level);

    // Scalp hairline/coverage mask in canonical head-rest coordinates,
    // exposed for CPU geometry tests and diagnostic parity (1 = covered,
    // 0 = forehead/face). `local` is (point - headCenter) / headRadii.
    static float scalpCoverageMask(const HairBiologyProfile& hair,
                                   const glm::vec3& localNormalized,
                                   float* outElevation = nullptr,
                                   float* outAzimuth = nullptr);

    // Surface attachment helpers for tests/validation: evaluate the outward
    // normal of the head cranium skin primitive used by scalp placement.
    static glm::vec3 headCenterRest(const CharacterAnatomyProfile& profile);
    static float headYRadiusRest(const CharacterAnatomyProfile& profile);
};
