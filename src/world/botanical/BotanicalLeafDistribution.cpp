#include "src/world/botanical/BotanicalLeafDistribution.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/botanical/BotanicalSeed.hpp"

namespace {

float hash01(std::uint64_t seed) {
    return static_cast<float>(BotanicalSeed::toUint32(seed) & 0x00ffffffu) /
           16777216.0f;
}

glm::vec3 safeNormalize(const glm::vec3& v, const glm::vec3& fallback) {
    const float l2 = glm::dot(v, v);
    if (!(l2 > 1e-12f)) return fallback;
    return v / std::sqrt(l2);
}

} // namespace

std::vector<BotanicalLeafPlacement> BotanicalLeafDistribution::sampleClusters(
    const BotanicalLeafProfile& profile,
    const std::vector<tree::FoliageCluster>& clusters, std::uint64_t seed,
    std::size_t maxLeaves, int lod) {
    std::vector<BotanicalLeafPlacement> out;
    if (clusters.empty() || profile.leavesPerCluster <= 0) return out;
    const int lodDiv = lod <= 0 ? 1 : (lod == 1 ? 2 : 4);
    const int baseCount = std::max(1, profile.leavesPerCluster);
    out.reserve(clusters.size() * static_cast<std::size_t>(baseCount));
    for (std::size_t ci = 0; ci < clusters.size(); ++ci) {
        const tree::FoliageCluster& c = clusters[ci];
        const glm::vec3 ax = safeNormalize(c.axisX, {1.0f, 0.0f, 0.0f});
        glm::vec3 ay = safeNormalize(c.axisY, {0.0f, 1.0f, 0.0f});
        ay = safeNormalize(ay - ax * glm::dot(ay, ax), {0.0f, 1.0f, 0.0f});
        const glm::vec3 az = safeNormalize(glm::cross(ax, ay), {0.0f, 0.0f, 1.0f});
        const float halfX = std::max(c.halfX, 0.005f);
        const float halfY = std::max(c.halfY, 0.005f);
        const float halfZ = std::max(c.halfZ, 0.005f);
        const float clusterSeed = static_cast<float>(
            BotanicalSeed::mix(seed, ci * 8191ull + 31ull) % 100000u);

        for (int i = 0; i < baseCount; ++i) {
            const std::uint64_t h =
                BotanicalSeed::mix(seed, ci * 65537ull +
                                             static_cast<std::uint64_t>(i) + 7u);
            const float h0 = hash01(h);
            const float h1 = hash01(h ^ 0x9e3779b97f4a7c15ull);
            const float h2 = hash01(BotanicalSeed::mix(h, 3u));
            const float variant = profile.shapeVariation;
            float angleDeg = 0.0f;
            switch (profile.phyllotaxis) {
                case BotanicalPhyllotaxis::Alternate:
                    angleDeg = static_cast<float>(i) * profile.phyllotaxisAngleDeg;
                    break;
                case BotanicalPhyllotaxis::Opposite:
                    angleDeg = (i / 2) * profile.phyllotaxisAngleDeg +
                               (i % 2) * 180.0f;
                    break;
                case BotanicalPhyllotaxis::Whorled:
                case BotanicalPhyllotaxis::Fascicle: {
                    const int bundle = std::max(1, profile.needleBundleCount);
                    const int inBundle = i % bundle;
                    angleDeg = static_cast<float>(i / bundle) *
                                   profile.phyllotaxisAngleDeg +
                               static_cast<float>(inBundle) *
                                   (360.0f / static_cast<float>(bundle));
                    break;
                }
                case BotanicalPhyllotaxis::ScaleImbricate:
                    angleDeg = static_cast<float>(i) * profile.phyllotaxisAngleDeg;
                    break;
                default:
                    angleDeg = static_cast<float>(i) * 137.5f;
                    break;
            }
            angleDeg += (h0 - 0.5f) * 26.0f * variant;
            const float angle = glm::radians(angleDeg);
            // Spiral/pseudo-phyllotaxis distribution inside the cluster
            // ellipsoid: alternating height and radial shell avoids uniform
            // radial starburst placement.
            const float radial = std::sqrt((static_cast<float>(i) + 0.35f) /
                                           static_cast<float>(baseCount));
            const float vertical = (h1 * 2.0f - 1.0f) * 0.78f;
            const float rxz = std::sqrt(std::max(0.0f, 1.0f - vertical * vertical)) *
                              radial;
            const glm::vec3 localOffset(glm::cos(angle) * rxz * halfX,
                                        vertical * halfY,
                                        glm::sin(angle) * rxz * halfZ);
            const glm::vec3 localPos = c.center + ax * localOffset.x +
                                       ay * localOffset.y + az * localOffset.z;
            // Leaf frame: petiole/outward direction combined with the cluster
            // frame; add droop tilt and local curl but no random frame jumps.
            glm::vec3 lengthDir = safeNormalize(
                ax * (glm::cos(angle) * 0.75f) +
                    az * (glm::sin(angle) * 0.75f) +
                    ay * (0.15f + 0.55f * (h2 - 0.2f) * variant),
                ax);
            const glm::vec3 across = safeNormalize(
                glm::cross(ay, lengthDir), az);
            const glm::vec3 normal = safeNormalize(
                glm::cross(lengthDir, across), ay);
            const float leafAngle = glm::radians(
                profile.leafAngleDeg + (h2 - 0.5f) * 22.0f * variant);
            const glm::vec3 petioleDir =
                safeNormalize(lengthDir * std::cos(leafAngle) +
                                  normal * std::sin(leafAngle),
                              lengthDir);
            const float droopAngle = glm::radians(
                profile.droop * 28.0f * (0.35f + 0.65f * h1));
            glm::vec3 finalLen =
                safeNormalize(petioleDir - ay * std::sin(droopAngle),
                              petioleDir);
            const glm::vec3 finalNormal =
                safeNormalize(glm::cross(finalLen, across), normal);
            const float scale = (0.82f + 0.36f * h1) *
                                (0.90f + 0.20f * (1.0f - radial));
            BotanicalLeafPlacement p;
            p.id = static_cast<std::uint32_t>(h & 0xffffffffu);
            p.clusterIndex = static_cast<std::uint32_t>(ci);
            p.position = localPos;
            p.axisX = finalLen;
            p.axisY = across;
            p.axisZ = finalNormal;
            p.scale = scale;
            p.phase = clusterSeed * 0.01f + static_cast<float>(i) * 0.37f;
            p.droop = profile.droop;
            p.sunExposure = std::clamp(c.sunTint, 0.0f, 1.0f);
            out.push_back(p);
        }
    }
    // LOD reduction filters the full deterministic set; surviving leaves keep
    // their exact identity, position and orientation. Filtering before the
    // maxLeaves cap keeps LOD and cap interactions deterministic.
    if (lod > 0 && lodDiv > 1) {
        std::vector<BotanicalLeafPlacement> filtered;
        filtered.reserve(out.size() / static_cast<std::size_t>(lodDiv) + 1u);
        for (const BotanicalLeafPlacement& p : out) {
            if ((p.id % static_cast<std::uint32_t>(lodDiv)) == 0u)
                filtered.push_back(p);
        }
        if (!filtered.empty()) out.swap(filtered);
    }
    // Deterministic stable cap: keep the earliest generated placements so
    // reducing maxLeaves never rearranges surviving leaves.
    if (maxLeaves > 0 && out.size() > maxLeaves) out.resize(maxLeaves);
    return out;
}
