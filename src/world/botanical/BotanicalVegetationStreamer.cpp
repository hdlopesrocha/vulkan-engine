#include "src/world/botanical/BotanicalVegetationStreamer.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/botanical/BotanicalLodSelector.hpp"

namespace {

std::uint64_t splitMix(std::uint64_t x) {
    x += 0x9e3779b97f4a7c15ull;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ull;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebull;
    return x ^ (x >> 31);
}

float hash01(std::uint64_t x) {
    return static_cast<float>((splitMix(x) >> 40) & 0xffffffu) / 16777216.0f;
}

} // namespace

BotanicalVegetationStreamer::BotanicalVegetationStreamer(
    BotanicalLodPolicy policy, float regionSize,
    std::size_t maxResidentChunks, std::uint64_t worldSeed)
    : policy_(policy),
      regionSize_(std::max(1.0f, regionSize)),
      maxResidentChunks_(std::max<std::size_t>(1, maxResidentChunks)),
      worldSeed_(worldSeed != 0u ? worldSeed : 1u) {}

std::uint64_t BotanicalVegetationStreamer::contentHashFor(int chunkX,
                                                          int chunkZ) const {
    return splitMix(worldSeed_ ^
                    (static_cast<std::uint64_t>(
                         static_cast<std::uint32_t>(chunkX)) *
                     0x9e3779b97f4a7c15ull) ^
                    (static_cast<std::uint64_t>(
                         static_cast<std::uint32_t>(chunkZ)) *
                     0xbf58476d1ce4e5b9ull));
}

const BotanicalChunkLodState* BotanicalVegetationStreamer::findChunk(
    int chunkX, int chunkZ) const {
    for (const auto& c : chunks_)
        if (c.chunkX == chunkX && c.chunkZ == chunkZ) return &c;
    return nullptr;
}

void BotanicalVegetationStreamer::clear() { chunks_.clear(); }

void BotanicalVegetationStreamer::update(const glm::vec3& cameraPosition,
                                         const glm::vec3& viewDirection,
                                         float verticalFovDeg,
                                         float viewportHeightPixels) {
    ++frame_;
    struct Candidate {
        BotanicalChunkLodState state;
        float distance = 0.0f;
    };
    std::vector<Candidate> candidates;
    const int camX = static_cast<int>(std::floor(cameraPosition.x / regionSize_));
    const int camZ = static_cast<int>(std::floor(cameraPosition.z / regionSize_));
    const int searchRange = std::clamp(
        static_cast<int>(std::ceil(policy_.cullDistance / regionSize_)) + 1,
        1, 8);
    for (int dz = -searchRange; dz <= searchRange; ++dz) {
        for (int dx = -searchRange; dx <= searchRange; ++dx) {
            const int cx = camX + dx;
            const int cz = camZ + dz;
            const glm::vec3 center((static_cast<float>(cx) + 0.5f) * regionSize_,
                                    0.0f,
                                    (static_cast<float>(cz) + 0.5f) * regionSize_);
            const glm::vec3 diff = center - cameraPosition;
            const float distance = glm::length(diff);
            const float projectedHeight = regionSize_ * 0.45f;
            const int previous = [&]() {
                if (const auto* old = findChunk(cx, cz))
                    return static_cast<int>(old->level);
                return -1;
            }();
            const BotanicalLodSelection sel = BotanicalLodSelector::select(
                cameraPosition, viewDirection, verticalFovDeg,
                viewportHeightPixels, center, projectedHeight,
                regionSize_ * 0.55f, policy_, previous);
            if (!sel.visible) continue;
            BotanicalChunkLodState state;
            state.chunkX = cx;
            state.chunkZ = cz;
            state.center = center;
            state.extent = regionSize_;
            state.level = sel.level;
            state.visible = true;
            state.distance = sel.distance;
            state.projectedSize = sel.projectedSize;
            state.crossFade = sel.crossFade;
            state.densityScale = sel.densityScale;
            state.lastSeenFrame = frame_;
            const std::uint64_t baseHash = contentHashFor(cx, cz);
            state.contentHash = baseHash;
            const float localDensity = 0.55f + 0.45f *
                hash01(baseHash + 17u);
            const float area = regionSize_ * regionSize_;
            const float baseDensity = area * 0.018f * localDensity;
            switch (sel.level) {
                case BotanicalLodLevel::Near:
                    state.detailedCount =
                        static_cast<std::uint32_t>(baseDensity);
                    state.intermediateCount =
                        static_cast<std::uint32_t>(baseDensity * 0.5f);
                    state.farCount =
                        static_cast<std::uint32_t>(baseDensity * 0.8f);
                    state.aggregateCount = 1u;
                    state.memoryBytes = static_cast<std::uint64_t>(
                        state.detailedCount * 1024ull +
                        state.intermediateCount * 192ull +
                        state.farCount * 64ull + 512ull);
                    break;
                case BotanicalLodLevel::Intermediate:
                    state.detailedCount = 0u;
                    state.intermediateCount =
                        static_cast<std::uint32_t>(baseDensity * 0.65f);
                    state.farCount =
                        static_cast<std::uint32_t>(baseDensity * 0.9f);
                    state.aggregateCount = 1u;
                    state.memoryBytes = static_cast<std::uint64_t>(
                        state.intermediateCount * 192ull +
                        state.farCount * 64ull + 512ull);
                    break;
                case BotanicalLodLevel::Far:
                    state.farCount =
                        static_cast<std::uint32_t>(baseDensity * 0.55f);
                    state.aggregateCount = 1u;
                    state.memoryBytes = static_cast<std::uint64_t>(
                        state.farCount * 64ull + 512ull);
                    break;
                case BotanicalLodLevel::VeryFar:
                default:
                    state.aggregateCount = 1u +
                        static_cast<std::uint32_t>(baseDensity * 0.05f);
                    state.memoryBytes = static_cast<std::uint64_t>(
                        state.aggregateCount * 128ull);
                    break;
            }
            candidates.push_back({state, distance});
        }
    }
    std::sort(candidates.begin(), candidates.end(),
              [](const Candidate& a, const Candidate& b) {
                  if (a.distance != b.distance)
                      return a.distance < b.distance;
                  if (a.state.chunkX != b.state.chunkX)
                      return a.state.chunkX < b.state.chunkX;
                  return a.state.chunkZ < b.state.chunkZ;
              });
    chunks_.clear();
    std::uint64_t budgetBytes = static_cast<std::uint64_t>(512ull * 1024ull * 32ull);
    std::uint64_t usedBytes = 0u;
    for (const Candidate& c : candidates) {
        if (chunks_.size() >= maxResidentChunks_) break;
        if (usedBytes + c.state.memoryBytes > budgetBytes &&
            !chunks_.empty())
            break;
        usedBytes += c.state.memoryBytes;
        chunks_.push_back(c.state);
    }
}

std::uint64_t BotanicalVegetationStreamer::totalMemoryBytes() const {
    std::uint64_t total = 0u;
    for (const auto& c : chunks_) total += c.memoryBytes;
    return total;
}

std::uint64_t BotanicalVegetationStreamer::detailedInstanceCount() const {
    std::uint64_t n = 0u;
    for (const auto& c : chunks_) n += c.detailedCount;
    return n;
}

std::uint64_t BotanicalVegetationStreamer::intermediateInstanceCount() const {
    std::uint64_t n = 0u;
    for (const auto& c : chunks_) n += c.intermediateCount;
    return n;
}

std::uint64_t BotanicalVegetationStreamer::farInstanceCount() const {
    std::uint64_t n = 0u;
    for (const auto& c : chunks_) n += c.farCount;
    return n;
}

std::uint64_t BotanicalVegetationStreamer::aggregateInstanceCount() const {
    std::uint64_t n = 0u;
    for (const auto& c : chunks_) n += c.aggregateCount;
    return n;
}
