#include "src/world/botanical/BotanicalWindSolver.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "src/world/botanical/BotanicalSeed.hpp"

namespace {

float stiffnessFor(const BotanicalWindProfile& p, BotanicalBranchLevel level) {
    switch (level) {
        case BotanicalBranchLevel::Trunk:     return p.trunkStiffness;
        case BotanicalBranchLevel::Primary:   return p.primaryStiffness;
        case BotanicalBranchLevel::Secondary: return p.secondaryStiffness;
        case BotanicalBranchLevel::Tertiary:  return p.twigStiffness;
        case BotanicalBranchLevel::Fine:      return std::min(1.0f, p.twigStiffness * 0.72f);
        default:                              return p.secondaryStiffness;
    }
}

float levelPhase(BotanicalBranchLevel level) {
    return static_cast<float>(static_cast<int>(level)) * 0.83f;
}

bool levelActiveAtLod(BotanicalBranchLevel level, BotanicalBranchLod lod) {
    if (lod == BotanicalBranchLod::Close) return true;
    if (lod == BotanicalBranchLod::Medium)
        return level <= BotanicalBranchLevel::Tertiary;
    return level <= BotanicalBranchLevel::Primary;
}

} // namespace

BotanicalWindDeformation BotanicalWindSolver::evaluate(
    const BotanicalBranchHierarchy& hierarchy,
    const BotanicalWindProfile& profile, const BotanicalWindSample& wind,
    float time, BotanicalBranchLod lod) {
    BotanicalWindDeformation out;
    out.nodes.reserve(hierarchy.nodes.size());
    std::unordered_map<std::uint32_t, std::size_t> indexById;
    indexById.reserve(hierarchy.nodes.size());
    const glm::vec3 windDir = glm::vec3(wind.direction.x, 0.0f,
                                        wind.direction.y);
    const glm::vec3 windVec = wind.velocity;
    const float speed = std::max(0.0f, wind.speed);
    const float damping = std::clamp(1.0f - profile.branchDamping * 0.45f,
                                     0.25f, 1.0f);
    const float shelterAttenuation = std::clamp(1.0f - wind.shelter * 0.55f,
                                                0.25f, 1.0f);
    // Global slow sway shared by all nodes (coherent motion).
    const float globalSway =
        std::sin(time * 0.85f * std::max(0.1f, profile.flutterFrequency * 0.25f) +
                 wind.gustPhase * 0.35f) *
        0.35f + 0.65f;

    for (const BotanicalBranchNode& node : hierarchy.nodes) {
        BotanicalWindNodeDeformation d;
        d.id = node.id;
        d.parentId = node.parentId;
        d.level = node.level;
        glm::vec3 parentOffset(0.0f);
        float parentBend = 0.0f;
        if (node.parentId != 0u) {
            const auto it = indexById.find(node.parentId);
            if (it != indexById.end() && it->second < out.nodes.size()) {
                parentOffset = out.nodes[it->second].offset;
                parentBend = out.nodes[it->second].bendAngle;
            }
        }
        const bool active = levelActiveAtLod(node.level, lod);
        d.detailActive = active;
        const float stiffness = stiffnessFor(profile, node.level);
        const float flexibility = 1.0f - stiffness;
        // Longer/thinner branches bend more; thick short limbs stay stable.
        const float geometryFactor =
            std::clamp(node.length * 2.2f, 0.15f, 2.5f) /
            std::clamp(node.baseRadius * 16.0f, 0.35f, 4.0f);
        const float health = std::clamp(node.health, 0.15f, 1.0f);
        const float leafLoad = 0.65f + 0.35f * node.foliageCapacity;
        const float phase =
            static_cast<float>(BotanicalSeed::toUint32(node.id) % 10000u) *
                0.000628f +
            levelPhase(node.level);
        const float windSway =
            std::sin(time * (0.55f + 0.35f * profile.flutterFrequency) +
                     phase * 0.45f + wind.gustPhase * 0.25f);
        const float localAmplitude = active
            ? speed * profile.branchFlexibility * flexibility *
                  profile.dragCoefficient * health * leafLoad *
                  geometryFactor * damping * shelterAttenuation *
                  (0.55f + 0.45f * std::clamp(wind.exposure, 0.0f, 1.0f))
            : 0.0f;
        glm::vec3 local = windVec * (localAmplitude * (0.65f + 0.35f * windSway));
        // Add a small cross-wind oscillation so motion does not collapse to a
        // single direction; amplitude is proportional and coherent.
        const glm::vec3 side = glm::vec3(-windDir.z, 0.0f, windDir.x);
        local += side * (localAmplitude * 0.22f *
                         std::cos(time * 1.35f + phase) * wind.turbulence);
        local += glm::vec3(0.0f, 1.0f, 0.0f) *
                 (localAmplitude * 0.10f * std::sin(time * 1.7f + phase * 1.3f));
        local *= 0.45f * globalSway;
        d.localOffset = local;
        d.offset = parentOffset + local * (node.level == BotanicalBranchLevel::Trunk ? 0.35f : 1.0f);
        d.bendAngle = parentBend +
                      glm::length(local) *
                          90.0f /
                          std::max(node.length, 0.05f);
        if (node.foliageAttachment) {
            const float leafStiff =
                std::clamp(1.0f - profile.needleStiffness * 0.55f, 0.35f, 1.0f);
            const float leafAmp = active
                ? speed * profile.leafFlexibility * profile.flutterAmplitude *
                      leafStiff * profile.leafMass * health * damping *
                      shelterAttenuation * 0.12f
                : 0.0f;
            d.flutterPhase = time * profile.flutterFrequency * 6.2831853f +
                             phase * 2.7f;
            d.flutterAmplitude = leafAmp;
            d.leafOffset = leafAmp * std::sin(d.flutterPhase);
        }
        indexById[node.id] = out.nodes.size();
        out.nodes.push_back(d);
    }
    return out;
}
