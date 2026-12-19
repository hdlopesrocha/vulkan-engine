#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/terrain/FibonacciTerrainCurve.hpp"
#include "src/world/terrain/FibonacciTerrainParameters.hpp"

// Deterministic Golden Angle / Fibonacci hierarchical curve network and its
// 2D uniform-bin spatial acceleration structure. The network is immutable
// after construction, so height queries are const and safe for concurrent CPU
// sampling. This class evaluates the raw curve-driven terrain height
// (including base elevation, bounded ridge composition and valley carve)
// before optional open-field biome flattening, which belongs to the surface.
class FibonacciCurveNetwork {
public:
    explicit FibonacciCurveNetwork(
        const FibonacciTerrainParameters& parameters = {},
        glm::vec2 mapCenter = glm::vec2(0.0f));

    // ── Mathematical helpers (exposed for tests and documentation) ─────
    static float goldenAngle();
    static float goldenAngleFraction();
    // Normalized Fibonacci hierarchy scale S_level for a level in [0, 8).
    static float fibonacciScale(int fibonacciLevels,
                                float scaleNormalization,
                                int level);
    // Golden Angle primary anchors inside the map rectangle.
    static std::vector<glm::vec2> goldenAnchors(
        const FibonacciTerrainParameters& parameters,
        glm::vec2 mapCenter = glm::vec2(0.0f));

    const FibonacciTerrainParameters& parameters() const { return params_; }
    const std::vector<FibonacciTerrainCurve>& curves() const { return curves_; }

    // Raw structural terrain height at (x, z) before open-field flattening.
    float heightAt(float x, float z) const;

    // Spatial index queries. candidatesAt returns the bin's immutable curve
    // index list (empty outside the map).
    const std::vector<std::uint32_t>& candidatesAt(float x, float z) const;
    std::size_t candidateCount(float x, float z) const;
    std::size_t spatialEntryCount() const;
    std::size_t curvePointCount() const;
    std::size_t memoryBytes() const;

    float spatialCellSize() const { return binSize_; }
    int spatialBinsX() const { return binsX_; }
    int spatialBinsZ() const { return binsZ_; }
    glm::vec2 spatialOrigin() const { return mapOrigin_; }
    glm::vec2 spatialMax() const { return mapOrigin_ + mapSize_; }
    glm::vec2 mapCenter() const { return mapCenter_; }

private:
    void buildSpatialIndex();
    void finalizeCurve(FibonacciTerrainCurve& curve) const;

    FibonacciTerrainParameters params_;
    glm::vec2 mapCenter_{0.0f};
    glm::vec2 mapSize_{0.0f};
    glm::vec2 mapOrigin_{0.0f};
    std::vector<FibonacciTerrainCurve> curves_;
    std::vector<std::vector<std::uint32_t>> bins_;
    std::vector<std::uint32_t> emptyCandidates_;
    int binsX_ = 0;
    int binsZ_ = 0;
    float binSize_ = 256.0f;
};
