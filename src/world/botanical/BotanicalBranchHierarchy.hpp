#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/botanical/BotanicalBranchEnvironment.hpp"
#include "src/world/botanical/BotanicalBranchLod.hpp"
#include "src/world/botanical/BotanicalBranchNode.hpp"
#include "src/world/botanical/BotanicalBranchProfile.hpp"
#include "src/world/trees/TreeSegment.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"

// Compact deterministic species branch hierarchy generator. It produces the
// trunk/primary/secondary/tertiary/fine hierarchy directly from a profile,
// stable plant seed, life stage and bounded environment; existing
// TreeGenerator remains the active renderer, and this hierarchy can feed SDF
// geometry through toSegments() or map profile rules into TreeParameters.
class BotanicalBranchHierarchy {
public:
    std::vector<BotanicalBranchNode> nodes;

    static BotanicalBranchHierarchy generate(
        const BotanicalBranchProfile& profile, std::uint64_t seed,
        tree::TreeAgeStage ageStage = tree::TreeAgeStage::Mature,
        const BotanicalBranchEnvironment& environment = {});
    std::vector<tree::TreeSegment> toSegments() const;
    std::vector<std::uint32_t> foliageAttachmentNodeIds() const;
    BotanicalBranchHierarchy prunedForLod(BotanicalBranchLod lod) const;
    bool validate(std::string* error = nullptr) const;
};
