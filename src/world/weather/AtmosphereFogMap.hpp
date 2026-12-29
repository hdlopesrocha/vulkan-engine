#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

class ClimateField;

// Compact CPU-baked terrain + local-fog potential map for Phase 9
// terrain-aware fog. Built from the existing Phase 8 ClimateField (elevation,
// humidity, moisture, wind exposure and temperature); no duplicate climate
// model is introduced. The 64x64 RGBA float map stores:
//   R = terrain elevation (m)
//   G = local fog potential [0,1] (humidity/wetness/valley pooling/cold fog)
//   B = relative humidity [0,1]
//   A = moisture availability [0,1]
//
// The post composite samples this map along the view ray with a bounded
// number of taps (quality-dependent) to add a ground-hugging/valley fog layer
// that follows the terrain instead of only the global altitude profile. An
// invalid map leaves the legacy global fog path unchanged.
class AtmosphereFogMap {
public:
    static constexpr int kDefaultResolution = 64;

    AtmosphereFogMap() = default;

    // Rebuild the map from a valid ClimateField. Returns false when the field
    // is disabled/invalid or its bounds are degenerate.
    bool build(const ClimateField& field, int resolution = kDefaultResolution);

    void clear();

    bool valid() const { return valid_; }
    int width() const { return width_; }
    int height() const { return height_; }
    float originX() const { return originX_; }
    float originZ() const { return originZ_; }
    float sizeX() const { return sizeX_; }
    float sizeZ() const { return sizeZ_; }

    // Bilinear sample at world XZ (clamped to the map bounds). Returns
    // (heightMeters, fogPotential, humidity, moisture).
    glm::vec4 sample(float x, float z) const;

    const std::vector<float>& rgba() const { return rgba_; }
    std::size_t memoryBytes() const { return rgba_.size() * sizeof(float); }

    // CPU mirror of the shader local-fog density at a world point.
    float localDensityAt(const glm::vec3& worldPos, float densityPerMeter,
                         float heightMeters) const;

private:
    bool valid_ = false;
    int width_ = 0;
    int height_ = 0;
    float originX_ = 0.0f;
    float originZ_ = 0.0f;
    float sizeX_ = 1.0f;
    float sizeZ_ = 1.0f;
    std::vector<float> rgba_;
};
