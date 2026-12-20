#include "src/geometry/physics/SdfBrickWallSdf.hpp"

#include <algorithm>
#include <cmath>

namespace {

float sdBox(const glm::vec3& p, const glm::vec3& half) {
    const glm::vec3 q = glm::abs(p) - half;
    const glm::vec3 qmax = glm::max(q, glm::vec3(0.0f));
    return glm::length(qmax) + std::min(std::max(q.x, std::max(q.y, q.z)), 0.0f);
}

float sdRoundBox(const glm::vec3& p, const glm::vec3& half, float radius) {
    const float r = std::max(0.0f, std::min(radius,
        std::min(half.x, std::min(half.y, half.z)) * 0.45f));
    return sdBox(p, glm::max(half - glm::vec3(r), glm::vec3(1e-4f))) - r;
}

}  // namespace

SdfBrickWallSdf::SdfBrickWallSdf(const SdfWallDestructionSettings::Wall& settings)
    : settings_(settings) {
    settings_.width = std::max(0.5f, settings_.width);
    settings_.height = std::max(0.4f, settings_.height);
    settings_.thickness = std::max(0.1f, settings_.thickness);
    settings_.brickWidth = std::max(0.05f, settings_.brickWidth);
    settings_.brickHeight = std::max(0.04f, settings_.brickHeight);
    settings_.mortar = std::max(0.001f, settings_.mortar);
    settings_.mortarRecess = std::clamp(settings_.mortarRecess, 0.0f,
                                        settings_.thickness * 0.25f);
    settings_.irregularity = std::clamp(settings_.irregularity, 0.0f, 1.0f);
}

uint32_t SdfBrickWallSdf::hashCell(int col, int row, uint32_t seed) {
    uint32_t h = seed;
    h ^= static_cast<uint32_t>(col) * 374761393u;
    h ^= static_cast<uint32_t>(row) * 668265263u;
    h ^= h >> 13u;
    h *= 1274126177u;
    h ^= h >> 16u;
    h *= 2246822519u;
    h ^= h >> 13u;
    return h;
}

float SdfBrickWallSdf::unitHash(uint32_t h) {
    return static_cast<float>(h & 0x00FFFFFFu) / 16777215.0f;
}

glm::vec3 SdfBrickWallSdf::halfExtents() const {
    return glm::vec3(settings_.width * 0.5f, settings_.height * 0.5f,
                     settings_.thickness * 0.5f);
}

float SdfBrickWallSdf::brickDistance(const glm::vec3& p, float* variation,
                                     uint32_t* outRow, uint32_t* outCol) const {
    const float cellW = settings_.brickWidth + settings_.mortar;
    const float cellH = settings_.brickHeight + settings_.mortar;
    const float yRel = p.y + settings_.height * 0.5f;
    const float rowF = std::floor(yRel / cellH);
    const int row = static_cast<int>(rowF);
    const bool odd = (row & 1) != 0;
    const float rowShift = odd ? cellW * 0.5f : 0.0f;
    const float xRel = p.x + settings_.width * 0.5f - rowShift;
    const float colF = std::floor(xRel / cellW);
    const int col = static_cast<int>(colF);

    const uint32_t h0 = hashCell(col, row, settings_.seed);
    const uint32_t h1 = hashCell(col + 17, row - 31, settings_.seed ^ 0x9e3779b9u);
    const uint32_t h2 = hashCell(col - 11, row + 23, settings_.seed ^ 0x85ebca6bu);
    const uint32_t h3 = hashCell(col + 5, row + 7, settings_.seed ^ 0xc2b2ae35u);
    const float u0 = unitHash(h0);
    const float u1 = unitHash(h1);
    const float u2 = unitHash(h2);
    const float u3 = unitHash(h3);

    const float halfX = std::max(0.005f,
        0.5f * (cellW - settings_.mortar) *
            (1.0f + (u1 - 0.5f) * 0.16f * settings_.irregularity));
    const float halfY = std::max(0.005f,
        0.5f * (cellH - settings_.mortar) *
            (1.0f + (u2 - 0.5f) * 0.12f * settings_.irregularity));
    const float halfZ = std::max(0.01f,
        settings_.thickness * 0.5f * (1.0f - 0.02f * u3 * settings_.irregularity));

    const glm::vec3 center(
        (static_cast<float>(col) + 0.5f) * cellW + rowShift -
            settings_.width * 0.5f,
        (static_cast<float>(row) + 0.5f) * cellH -
            settings_.height * 0.5f,
        0.0f);
    const glm::vec3 q = p - center;
    float d = sdRoundBox(q, glm::vec3(halfX, halfY, halfZ),
                         std::min(0.008f, settings_.brickHeight * 0.08f));

    // Deterministic corner chips and shallow surface wear. Conservative SDF
    // operations keep the field usable for sphere tracing.
    if (settings_.irregularity > 0.001f) {
        const float chipR = 0.008f + 0.022f * settings_.irregularity * (0.35f + u0);
        const glm::vec3 cornerSign((u1 > 0.5f) ? 1.0f : -1.0f,
                                   (u2 > 0.5f) ? 1.0f : -1.0f,
                                   (u3 > 0.5f) ? 1.0f : -1.0f);
        const glm::vec3 corner = cornerSign * glm::vec3(halfX, halfY, halfZ) -
                                 cornerSign * (chipR * 0.25f);
        const float chip = glm::length(q - corner) - chipR;
        d = std::max(d, -chip);
        // Small deterministic face pitting keeps highlights from looking
        // perfectly planar without breaking the 1-Lipschitz bound.
        const float bump = 0.0012f * settings_.irregularity *
            std::sin(q.x * 47.0f + u0 * 13.0f) *
            std::sin(q.y * 53.0f + u1 * 17.0f) *
            std::sin(q.z * 41.0f + u2 * 19.0f);
        d += bump;
    }

    if (variation) *variation = u0;
    if (outRow) *outRow = static_cast<uint32_t>(row);
    if (outCol) *outCol = static_cast<uint32_t>(col);
    return d;
}

SdfBrickWallSdf::Sample SdfBrickWallSdf::sample(const glm::vec3& p) const {
    Sample out;
    float variation = 0.0f;
    uint32_t row = 0u, col = 0u;
    const float brick = brickDistance(p, &variation, &row, &col);
    const glm::vec3 half = halfExtents();
    const float mortarHalfZ = std::max(0.02f,
        half.z - settings_.mortarRecess);
    const float mortar = sdRoundBox(p, glm::vec3(half.x, half.y, mortarHalfZ),
                                    std::min(0.003f, settings_.mortar * 0.2f));
    const float outer = sdRoundBox(p, half + glm::vec3(0.002f), 0.001f) - 0.001f;
    const float solid = std::max(std::min(brick, mortar), outer);
    out.distance = solid;
    out.brickVariation = variation;
    out.brickRow = row;
    out.brickCol = col;
    if (solid > 0.05f && brick > 0.02f && mortar > 0.02f) {
        out.material = Material::None;
    } else if (brick <= 0.0f || brick < mortar) {
        out.material = Material::Brick;
    } else {
        out.material = Material::Mortar;
    }
    return out;
}

float SdfBrickWallSdf::distance(const glm::vec3& p) const {
    return sample(p).distance;
}

glm::vec3 SdfBrickWallSdf::gradient(const glm::vec3& p, float eps) const {
    const float e = std::max(eps, 1e-4f);
    const float dx = distance(p + glm::vec3(e, 0.0f, 0.0f)) -
                     distance(p - glm::vec3(e, 0.0f, 0.0f));
    const float dy = distance(p + glm::vec3(0.0f, e, 0.0f)) -
                     distance(p - glm::vec3(0.0f, e, 0.0f));
    const float dz = distance(p + glm::vec3(0.0f, 0.0f, e)) -
                     distance(p - glm::vec3(0.0f, 0.0f, e));
    const glm::vec3 g(dx, dy, dz);
    const float len = glm::length(g);
    return (len > 1e-8f) ? g / len : glm::vec3(0.0f, 1.0f, 0.0f);
}
