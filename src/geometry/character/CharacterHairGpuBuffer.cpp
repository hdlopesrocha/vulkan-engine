#include "src/geometry/character/CharacterHairGpuBuffer.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <limits>
#include <numeric>

namespace {

float bitsToFloat(uint32_t bits) {
    return std::bit_cast<float>(bits);
}

uint32_t floatToBits(float value) {
    return std::bit_cast<uint32_t>(value);
}

struct Aabb {
    glm::vec3 min{std::numeric_limits<float>::max()};
    glm::vec3 max{std::numeric_limits<float>::lowest()};
    void expand(const glm::vec3& p, float r) {
        min = glm::min(min, p - glm::vec3(r));
        max = glm::max(max, p + glm::vec3(r));
    }
    void merge(const Aabb& other) {
        min = glm::min(min, other.min);
        max = glm::max(max, other.max);
    }
};

Aabb strandBounds(const CharacterHairStrand& s) {
    Aabb box;
    const float rootR = std::max(s.rootRadius, 0.0f);
    const float midR = std::max(s.midRadius, 0.0f);
    const float tipR = std::max(s.tipRadius, 0.0f);
    box.expand(s.root, rootR);
    box.expand(s.mid, midR);
    box.expand(s.tip, tipR);
    const float r = std::max({rootR, midR, tipR});
    box.expand(glm::mix(s.root, s.mid, 0.5f), r);
    box.expand(glm::mix(s.mid, s.tip, 0.5f), r);
    return box;
}

struct BvhNode {
    Aabb box;
    float maxRadius = 0.0f;
    bool leaf = false;
    uint32_t start = 0u;
    uint32_t count = 0u;
    uint32_t left = 0u;
    uint32_t right = 0u;
};

struct BvhBuilder {
    const std::vector<CharacterHairStrand>& strands;
    std::vector<Aabb> leafBounds;
    std::vector<BvhNode> built;

    explicit BvhBuilder(const std::vector<CharacterHairStrand>& s)
        : strands(s), leafBounds(s.size()) {}

    uint32_t build(std::vector<uint32_t>& ids, uint32_t begin,
                   uint32_t end) {
        BvhNode node;
        node.box = leafBounds[ids[begin]];
        for (uint32_t i = begin + 1u; i < end; ++i)
            node.box.merge(leafBounds[ids[i]]);
        const uint32_t count = end - begin;
        if (count <= CharacterHairGpuBuffer::kLeafMaxStrands) {
            node.leaf = true;
            node.start = begin;
            node.count = count;
            for (uint32_t i = begin; i < end; ++i) {
                const CharacterHairStrand& s = strands[ids[i]];
                node.maxRadius = std::max(
                    node.maxRadius,
                    std::max({s.rootRadius, s.midRadius, s.tipRadius}));
            }
            const uint32_t index = static_cast<uint32_t>(built.size());
            built.push_back(node);
            return index;
        }
        const glm::vec3 extent = node.box.max - node.box.min;
        int axis = 0;
        if (extent.y > extent.x && extent.y >= extent.z) axis = 1;
        else if (extent.z > extent.x && extent.z > extent.y) axis = 2;
        auto centerAlongAxis = [&](const CharacterHairStrand& s) {
            const auto coord = [&](const glm::vec3& p) {
                return axis == 0 ? p.x : axis == 1 ? p.y : p.z;
            };
            return 0.5f * (coord(s.root) + coord(s.tip));
        };
        std::sort(ids.begin() + begin, ids.begin() + end,
                  [&](uint32_t a, uint32_t b) {
                      const float ca = centerAlongAxis(strands[a]);
                      const float cb = centerAlongAxis(strands[b]);
                      if (ca != cb) return ca < cb;
                      return a < b;
                  });
        const uint32_t mid = begin + count / 2u;
        const uint32_t index = static_cast<uint32_t>(built.size());
        built.push_back(node);
        const uint32_t left = build(ids, begin, mid);
        const uint32_t right = build(ids, mid, end);
        built[index].leaf = false;
        built[index].left = left;
        built[index].right = right;
        for (uint32_t i = begin; i < end; ++i) {
            const CharacterHairStrand& s = strands[ids[i]];
            built[index].maxRadius = std::max(
                built[index].maxRadius,
                std::max({s.rootRadius, s.midRadius, s.tipRadius}));
        }
        return index;
    }
};

void writeStrand(const CharacterHairStrand& s, glm::vec4* out) {
    out[0] = glm::vec4(s.root, s.rootRadius);
    out[1] = glm::vec4(s.mid, s.midRadius);
    out[2] = glm::vec4(s.tip, s.tipRadius);
    out[3] = glm::vec4(
        s.rootNormal,
        bitsToFloat(CharacterHairGpuBuffer::packMetaBits(s)));
    out[4] = glm::vec4(s.eumelanin, s.pheomelanin, s.greyWhite, s.tone);
    out[5] = glm::vec4(s.curlRadiusMm, s.waviness, s.roughness,
                       s.specularStrength);
}

bool validStrandLengths(const glm::vec3& a, const glm::vec3& b,
                        const glm::vec3& c) {
    return glm::length(b - a) > 1.0e-5f && glm::length(c - b) > 1.0e-5f;
}

}  // namespace

uint32_t CharacterHairGpuBuffer::nodeCountForStrands(uint32_t strandCount) {
    if (strandCount == 0u) return 0u;
    // Balanced binary tree with at most kLeafMaxStrands per leaf has at most
    // 2*N - 1 nodes for N >= 1; this upper bound is used for capacity checks.
    return 2u * strandCount - 1u;
}

uint32_t CharacterHairGpuBuffer::wordCountForStrands(uint32_t strandCount,
                                                     uint32_t nodeCount) {
    if (strandCount == 0u) return kHeaderWords;
    if (nodeCount == 0u) nodeCount = nodeCountForStrands(strandCount);
    return kHeaderWords + strandCount * kStrandWords +
           nodeCount * kNodeWords;
}

uint32_t CharacterHairGpuBuffer::maxStrandsForWordBudget(
    uint32_t availableWords) {
    if (availableWords < kHeaderWords) return 0u;
    constexpr uint32_t kWordsPerStrandUpper = kStrandWords +
        2u * kNodeWords;
    const uint32_t usable = availableWords - kHeaderWords;
    const uint32_t byWords = usable / kWordsPerStrandUpper;
    return std::min({kMaxStrands, byWords, usable / kStrandWords});
}

uint32_t CharacterHairGpuBuffer::packMetaBits(
    const CharacterHairStrand& strand) {
    const uint32_t domain = std::min<uint32_t>(
        static_cast<uint32_t>(strand.domain), 31u);
    const uint32_t style = std::min<uint32_t>(
        static_cast<uint32_t>(strand.material), 63u);
    const uint32_t clumpQ = static_cast<uint32_t>(
        std::lround(std::clamp(strand.clumping, 0.0f, 1.0f) * 127.0f));
    const uint32_t asymQ = static_cast<uint32_t>(
        std::lround(std::clamp(strand.asymmetry, 0.0f, 1.0f) * 127.0f));
    const uint32_t rank = std::min<uint32_t>(strand.variantRank, 127u);
    return (domain & 0x1Fu) | ((style & 0x3Fu) << 5u) |
           ((clumpQ & 0x7Fu) << 11u) |
           ((asymQ & 0x7Fu) << 18u) | ((rank & 0x7Fu) << 25u);
}

void CharacterHairGpuBuffer::unpackMetaBits(
    uint32_t bits, HairDomain& domain, CharacterMaterialStyle& material,
    float& clumping, float& asymmetry, uint32_t& variantRank) {
    const uint32_t domainId = bits & 0x1Fu;
    const uint32_t styleId = (bits >> 5u) & 0x3Fu;
    const uint32_t clumpQ = (bits >> 11u) & 0x7Fu;
    const uint32_t asymQ = (bits >> 18u) & 0x7Fu;
    const uint32_t rank = (bits >> 25u) & 0x7Fu;
    domain = domainId < kHairDomainCount
        ? static_cast<HairDomain>(domainId) : HairDomain::ScalpVertex;
    material = styleId < static_cast<uint32_t>(CharacterMaterialStyle::Count)
        ? static_cast<CharacterMaterialStyle>(styleId)
        : CharacterMaterialStyle::Hair;
    clumping = static_cast<float>(clumpQ) / 127.0f;
    asymmetry = static_cast<float>(asymQ) / 127.0f;
    variantRank = rank;
}

bool CharacterHairGpuBuffer::append(
    std::vector<glm::vec4>& words,
    const std::vector<CharacterHairStrand>& strands,
    const HairBiologyProfile& profile, uint32_t diagnosticMode,
    uint32_t wordCapacity, uint32_t& outOffset) {
    const uint32_t startOffset = static_cast<uint32_t>(words.size());
    if (static_cast<uint64_t>(startOffset) + kHeaderWords > wordCapacity)
        return false;
    std::vector<CharacterHairStrand> usable;
    usable.reserve(std::min<size_t>(strands.size(), kMaxStrands));
    for (const CharacterHairStrand& s : strands) {
        if (usable.size() >= kMaxStrands) break;
        if (!s.valid()) continue;
        if (!validStrandLengths(s.root, s.mid, s.tip)) continue;
        usable.push_back(s);
    }
    uint32_t count = static_cast<uint32_t>(usable.size());
    uint32_t nodeUpper = 0u;
    while (count > 0u) {
        nodeUpper = nodeCountForStrands(count);
        if (static_cast<uint64_t>(startOffset) +
                wordCountForStrands(count, nodeUpper) <= wordCapacity)
            break;
        --count;
    }
    usable.resize(count);

    std::vector<BvhNode> built;
    std::vector<glm::vec4> nodeWords;
    std::vector<CharacterHairStrand> ordered;
    uint32_t rootNode = 0u;
    if (count > 0u) {
        BvhBuilder builder(usable);
        for (uint32_t i = 0; i < count; ++i)
            builder.leafBounds[i] = strandBounds(usable[i]);
        std::vector<uint32_t> ids(count);
        std::iota(ids.begin(), ids.end(), 0u);
        rootNode = builder.build(ids, 0u, count);
        built = builder.built;
        ordered.resize(count);
        for (uint32_t i = 0; i < count; ++i) ordered[i] = usable[ids[i]];
    } else {
        ordered.clear();
    }

    const uint32_t nodeCount = static_cast<uint32_t>(built.size());
    const uint32_t totalWords =
        kHeaderWords + count * kStrandWords + nodeCount * kNodeWords;
    if (static_cast<uint64_t>(startOffset) + totalWords > wordCapacity)
        return false;

    const uint32_t strandOffset = startOffset + kHeaderWords;
    const uint32_t nodeOffset = strandOffset + count * kStrandWords;
    const uint32_t headerOffset = startOffset;
    words.resize(static_cast<size_t>(startOffset) + totalWords,
                 glm::vec4(0.0f));

    words[headerOffset + 0u] = glm::vec4(
        static_cast<float>(kVersion), static_cast<float>(kHeaderWords),
        static_cast<float>(kStrandWords), static_cast<float>(kNodeWords));
    words[headerOffset + 1u] = glm::vec4(
        static_cast<float>(totalWords), static_cast<float>(kHeaderWords),
        static_cast<float>(count), static_cast<float>(nodeOffset - startOffset));
    const uint32_t flags = count > 0u ? kFlagVisible : 0u;
    words[headerOffset + 2u] = glm::vec4(
        static_cast<float>(nodeCount), static_cast<float>(rootNode),
        static_cast<float>(flags),
        static_cast<float>(std::min<uint32_t>(diagnosticMode, 6u)));
    words[headerOffset + 3u] = glm::vec4(
        profile.pigmentation.eumelanin, profile.pigmentation.pheomelanin,
        profile.pigmentation.greyWhiteFraction,
        profile.pigmentation.fibreVariation);
    words[headerOffset + 4u] = glm::vec4(
        profile.roughness, profile.specularStrength, profile.clumping,
        profile.asymmetry);
    words[headerOffset + 5u] = glm::vec4(
        profile.curlRadiusMm, profile.waviness, profile.taper,
        profile.inclinationDegrees);
    words[headerOffset + 6u] = glm::vec4(
        kNearLodDistanceM, kMediumLodDistanceM, kFarLodDistanceM,
        profile.scalpDensity);
    words[headerOffset + 7u] = glm::vec4(
        kMinRenderRadiusMicrometres, kCapBlend,
        profile.hairlineHeight, profile.temporalRecession);

    for (uint32_t i = 0; i < count; ++i)
        writeStrand(ordered[i], &words[strandOffset + i * kStrandWords]);

    for (uint32_t i = 0; i < nodeCount; ++i) {
        const BvhNode& n = built[i];
        const uint32_t base = nodeOffset + i * kNodeWords;
        words[base + 0u] = glm::vec4(
            n.box.min, static_cast<float>(n.leaf ? n.start : n.left));
        words[base + 1u] = glm::vec4(
            n.box.max, static_cast<float>(n.leaf ? n.count : n.right));
        words[base + 2u] = glm::vec4(
            n.leaf ? 1.0f : 0.0f, static_cast<float>(n.start),
            static_cast<float>(n.count), n.maxRadius);
        words[base + 3u] = glm::vec4(0.0f);
    }
    outOffset = startOffset;
    return true;
}

bool CharacterHairGpuBuffer::decodeHeader(const std::vector<glm::vec4>& words,
                                          uint32_t offset,
                                          CharacterHairGpuHeader& out) {
    if (static_cast<uint64_t>(offset) + kHeaderWords > words.size())
        return false;
    const glm::vec4 h0 = words[offset + 0u];
    const glm::vec4 h1 = words[offset + 1u];
    const glm::vec4 h2 = words[offset + 2u];
    auto intValue = [](float v, uint32_t& target) {
        if (!std::isfinite(v) || v < 0.0f || v > 1.0e8f ||
            std::floor(v) != v)
            return false;
        target = static_cast<uint32_t>(v);
        return true;
    };
    CharacterHairGpuHeader h;
    if (!intValue(h0.x, h.version) || !intValue(h0.y, h.headerWords) ||
        !intValue(h0.z, h.strandWords) || !intValue(h0.w, h.nodeWords) ||
        !intValue(h1.x, h.totalWords) || !intValue(h1.y, h.strandOffset) ||
        !intValue(h1.z, h.strandCount) || !intValue(h1.w, h.nodeOffset) ||
        !intValue(h2.x, h.nodeCount) || !intValue(h2.y, h.rootNode) ||
        !intValue(h2.z, h.flags) || !intValue(h2.w, h.diagnosticMode))
        return false;
    if (h.strandCount > kMaxStrands || h.nodeCount > 2u * kMaxStrands)
        return false;
    if (h.strandOffset != h.headerWords ||
        h.nodeOffset != h.strandOffset + h.strandCount * h.strandWords ||
        h.totalWords != h.nodeOffset + h.nodeCount * h.nodeWords)
        return false;
    if (static_cast<uint64_t>(offset) + h.totalWords > words.size())
        return false;
    const glm::vec4 h3 = words[offset + 3u];
    const glm::vec4 h4 = words[offset + 4u];
    const glm::vec4 h5 = words[offset + 5u];
    const glm::vec4 h6 = words[offset + 6u];
    const glm::vec4 h7 = words[offset + 7u];
    h.eumelanin = h3.x;
    h.pheomelanin = h3.y;
    h.greyWhiteFraction = h3.z;
    h.fibreVariation = h3.w;
    h.roughness = h4.x;
    h.specularStrength = h4.y;
    h.clumping = h4.z;
    h.asymmetry = h4.w;
    h.curlRadiusMm = h5.x;
    h.waviness = h5.y;
    h.taper = h5.z;
    h.inclinationDegrees = h5.w;
    h.nearDistance = h6.x;
    h.mediumDistance = h6.y;
    h.farDistance = h6.z;
    h.densityScale = h6.w;
    h.minRenderRadiusMicrometres = h7.x;
    h.capBlend = h7.y;
    h.hairlineHeight = h7.z;
    h.temporalRecession = h7.w;
    if (!h.valid()) return false;
    out = h;
    return true;
}

bool CharacterHairGpuBuffer::decodeStrand(
    const std::vector<glm::vec4>& words, uint32_t offset, uint32_t index,
    CharacterHairStrand& out) {
    CharacterHairGpuHeader h;
    if (!decodeHeader(words, offset, h)) return false;
    if (index >= h.strandCount) return false;
    const uint32_t base = static_cast<uint32_t>(offset) + h.strandOffset +
                          index * h.strandWords;
    if (base + 6u > words.size()) return false;
    const glm::vec4 w0 = words[base + 0u];
    const glm::vec4 w1 = words[base + 1u];
    const glm::vec4 w2 = words[base + 2u];
    const glm::vec4 w3 = words[base + 3u];
    const glm::vec4 w4 = words[base + 4u];
    const glm::vec4 w5 = words[base + 5u];
    CharacterHairStrand s;
    s.root = glm::vec3(w0);
    s.rootRadius = w0.w;
    s.mid = glm::vec3(w1);
    s.midRadius = w1.w;
    s.tip = glm::vec3(w2);
    s.tipRadius = w2.w;
    s.rootNormal = glm::vec3(w3);
    const uint32_t metaBits = floatToBits(w3.w);
    unpackMetaBits(metaBits, s.domain, s.material, s.clumping,
                   s.asymmetry, s.variantRank);
    s.region = hairDomainPrimaryRegion(s.domain);
    s.eumelanin = w4.x;
    s.pheomelanin = w4.y;
    s.greyWhite = w4.z;
    s.tone = w4.w;
    s.curlRadiusMm = w5.x;
    s.waviness = w5.y;
    s.roughness = w5.z;
    s.specularStrength = w5.w;
    if (!s.valid()) return false;
    out = s;
    return true;
}

bool CharacterHairGpuBuffer::decodeNode(
    const std::vector<glm::vec4>& words, uint32_t offset, uint32_t nodeIndex,
    glm::vec3& boundsMin, glm::vec3& boundsMax, bool& isLeaf,
    uint32_t& start, uint32_t& count, float& maxRadius) {
    CharacterHairGpuHeader h;
    if (!decodeHeader(words, offset, h)) return false;
    if (nodeIndex >= h.nodeCount) return false;
    const uint32_t base = offset + h.nodeOffset + nodeIndex * h.nodeWords;
    if (base + 4u > words.size()) return false;
    const glm::vec4 n0 = words[base + 0u];
    const glm::vec4 n1 = words[base + 1u];
    const glm::vec4 n2 = words[base + 2u];
    boundsMin = glm::vec3(n0);
    boundsMax = glm::vec3(n1);
    isLeaf = n2.x > 0.5f;
    start = static_cast<uint32_t>(std::max(0.0f, n2.y + 0.5f));
    count = static_cast<uint32_t>(std::max(0.0f, n2.z + 0.5f));
    maxRadius = n2.w;
    if (isLeaf && (start + count > h.strandCount || count == 0u))
        return false;
    return true;
}

bool CharacterHairGpuBuffer::decodeHeaderAfterSkin(
    const std::vector<glm::vec4>& words, uint32_t skinOffset,
    CharacterHairGpuHeader& out) {
    const uint64_t hairOffset =
        static_cast<uint64_t>(skinOffset) + 286u;  // v3 sidecar words
    if (hairOffset + kHeaderWords > words.size()) return false;
    return decodeHeader(words, static_cast<uint32_t>(hairOffset), out);
}
