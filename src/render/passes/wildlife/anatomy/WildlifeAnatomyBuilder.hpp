#pragma once

#include <cstdint>
#include <span>
#include <vector>

#include "src/render/passes/octree/DynamicSdfRecord.hpp"
#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuildContext.hpp"
#include "src/render/passes/wildlife/anatomy/WildlifeAnatomyBuildStats.hpp"
#include "src/world/wildlife/anatomy/WildlifeAntennaSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeAntlerSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeBeakSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeEarSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeJawSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeEllipsoidPart.hpp"
#include "src/world/wildlife/anatomy/WildlifeEyeSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeFootSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeLimbPairSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeMuzzleSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpeciesAnatomy.hpp"
#include "src/world/wildlife/anatomy/WildlifeSpineSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeTailSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeTaperedChain.hpp"
#include "src/world/wildlife/anatomy/WildlifeTuskSpec.hpp"
#include "src/world/wildlife/anatomy/WildlifeWingSpec.hpp"
#include "src/world/wildlife/pose/WildlifeFootPose.hpp"

// Reusable CPU analytic SDF construction layer for wildlife anatomy. Every
// operation emits the existing unchanged 192 B DynamicSdfBodyGpu capsule or
// ellipsoid records (wildlife palette marker/slot/style semantics preserved),
// with deterministic ordering, finite positive dimensions clamped only by the
// 1e-4 m numerical SDF floor, and conservative world-space AABBs. The builder
// is data-driven from WildlifeSpeciesAnatomy; there is no per-species switch.
class WildlifeAnatomyBuilder {
public:
    static void build(const WildlifeSpeciesAnatomy& anatomy,
                      const WildlifeAnatomyBuildContext& context,
                      std::vector<DynamicSdfBodyGpu>& out,
                      WildlifeAnatomyBuildStats* stats = nullptr);

    static void addEllipsoid(const WildlifeAnatomyBuildContext& context,
                             const glm::vec3& localCenterMeters,
                             const glm::vec3& radiiMeters,
                             const glm::quat& localRotation,
                             std::uint32_t seed,
                             std::uint32_t paletteSlot,
                             std::vector<DynamicSdfBodyGpu>& out,
                             WildlifeAnatomyBuildStats* stats = nullptr);
    static void addTaperedCapsule(const WildlifeAnatomyBuildContext& context,
                                  const glm::vec3& aMeters,
                                  const glm::vec3& bMeters,
                                  float radiusA, float radiusB,
                                  std::uint32_t seed,
                                  std::uint32_t paletteSlot,
                                  std::vector<DynamicSdfBodyGpu>& out,
                                  WildlifeAnatomyBuildStats* stats = nullptr);

    static void buildEllipsoidParts(
        std::span<const WildlifeEllipsoidPart> parts,
        const WildlifeAnatomyBuildContext& context,
        std::vector<DynamicSdfBodyGpu>& out,
        WildlifeAnatomyBuildStats* stats = nullptr,
        std::uint32_t* categoryCounter = nullptr);
    static void buildTaperedChain(const WildlifeTaperedChain& chain,
                                  bool mirroredPair,
                                  const WildlifeAnatomyBuildContext& context,
                                  std::vector<DynamicSdfBodyGpu>& out,
                                  WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildMuzzle(const WildlifeMuzzleSpec& spec,
                            const WildlifeAnatomyBuildContext& context,
                            std::vector<DynamicSdfBodyGpu>& out,
                            WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildBeak(const WildlifeBeakSpec& spec,
                          const WildlifeAnatomyBuildContext& context,
                          std::vector<DynamicSdfBodyGpu>& out,
                          WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildEyes(const WildlifeEyeSpec& spec,
                          const WildlifeAnatomyBuildContext& context,
                          std::vector<DynamicSdfBodyGpu>& out,
                          WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildEars(const WildlifeEarSpec& spec,
                          const WildlifeAnatomyBuildContext& context,
                          std::vector<DynamicSdfBodyGpu>& out,
                          WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildJaw(const WildlifeJawSpec& spec,
                         const WildlifeAnatomyBuildContext& context,
                         std::vector<DynamicSdfBodyGpu>& out,
                         WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildAntennae(const WildlifeAntennaSpec& spec,
                              const WildlifeAnatomyBuildContext& context,
                              std::vector<DynamicSdfBodyGpu>& out,
                              WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildTusks(const WildlifeTuskSpec& spec,
                           const WildlifeAnatomyBuildContext& context,
                           std::vector<DynamicSdfBodyGpu>& out,
                           WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildLimbPair(const WildlifeLimbPairSpec& spec,
                              const WildlifeAnatomyBuildContext& context,
                              std::vector<DynamicSdfBodyGpu>& out,
                              WildlifeAnatomyBuildStats* stats = nullptr,
                              std::uint8_t limbPairIndex = 0u);
    static void buildFoot(const WildlifeFootSpec& spec,
                          const glm::vec3& localFootMeters, float sideSign,
                          const WildlifeAnatomyBuildContext& context,
                          std::vector<DynamicSdfBodyGpu>& out,
                          WildlifeAnatomyBuildStats* stats = nullptr,
                          const WildlifeFootPose* footPose = nullptr);
    static void buildAntlers(const WildlifeAntlerSpec& spec,
                             const WildlifeAnatomyBuildContext& context,
                             std::vector<DynamicSdfBodyGpu>& out,
                             WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildHorns(const WildlifeHornSpec& spec,
                           const WildlifeAnatomyBuildContext& context,
                           std::vector<DynamicSdfBodyGpu>& out,
                           WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildWingPair(const WildlifeWingSpec& spec,
                              const WildlifeAnatomyBuildContext& context,
                              std::vector<DynamicSdfBodyGpu>& out,
                              WildlifeAnatomyBuildStats* stats = nullptr,
                              std::uint8_t wingPairIndex = 0u);
    static void buildTail(const WildlifeTailSpec& spec,
                          const WildlifeAnatomyBuildContext& context,
                          std::vector<DynamicSdfBodyGpu>& out,
                          WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildSpines(const WildlifeSpineSpec& spec,
                            const WildlifeAnatomyBuildContext& context,
                            std::vector<DynamicSdfBodyGpu>& out,
                            WildlifeAnatomyBuildStats* stats = nullptr);
    static void buildInsectBody(const WildlifeInsectBodySpec& spec,
                                const WildlifeAnatomyBuildContext& context,
                                std::vector<DynamicSdfBodyGpu>& out,
                                WildlifeAnatomyBuildStats* stats = nullptr);
};
