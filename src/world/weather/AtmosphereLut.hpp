#pragma once

#include <cstddef>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/weather/AtmosphereQuality.hpp"

struct AtmosphereSettings;

// CPU-baked compact atmospheric lookup tables for Phase 9.
//
// Two tables are produced deterministically from AtmosphereSettings:
//   1. Transmittance LUT (64x32 RGBA32F resident): view-zenith/altitude
//      transmittance of Rayleigh + Mie + ozone absorption through a spherical
//      atmosphere (planet radius 6360 km, top 100 km).
//   2. Sky-view LUT (32x24x24 RGBA32F resident, 3D): relative sun azimuth x
//      view elevation x sun elevation radiance from single scattering plus a
//      multiple-scattering approximation.
//
// AtmosphereQuality selects the effective bake resolution and integration step
// count; the resident table capacity stays fixed so GPU image views and
// descriptors are immutable across quality edits. The shader twin is
// shaders/includes/weather/AtmosphereLut.glsl. This class owns no GPU
// resources and is safe to test without Vulkan.
class AtmosphereLut {
public:
    static constexpr int kTransmittanceStorageWidth = 64;
    static constexpr int kTransmittanceStorageHeight = 32;
    static constexpr int kSkyStorageWidth = 32;
    static constexpr int kSkyStorageHeight = 24;
    static constexpr int kSkyStorageDepth = 24;

    // Default physical shell constants (metres). The active values are
    // configurable per bake from AtmosphereSettings::planetRadiusKm and
    // atmosphereThicknessKm; the shader twin reads the packed SkyUniform
    // atmospherePlanet.y/z values.
    static constexpr float kPlanetRadius = 6360000.0f;
    static constexpr float kTopAltitude = 100000.0f;

    AtmosphereLut() = default;

    // Bake both tables in place. Deterministic for one settings/quality pair.
    void bake(const AtmosphereSettings& settings, AtmosphereQuality quality);

    bool valid() const { return valid_; }

    int transmittanceWidth() const { return kTransmittanceStorageWidth; }
    int transmittanceHeight() const { return kTransmittanceStorageHeight; }
    int skyWidth() const { return kSkyStorageWidth; }
    int skyHeight() const { return kSkyStorageHeight; }
    int skyDepth() const { return kSkyStorageDepth; }

    int effectiveTransmittanceWidth() const { return effTransmittanceWidth_; }
    int effectiveTransmittanceHeight() const { return effTransmittanceHeight_; }
    int effectiveSkyWidth() const { return effSkyWidth_; }
    int effectiveSkyHeight() const { return effSkyHeight_; }
    int effectiveSkyDepth() const { return effSkyDepth_; }
    int integrationSteps() const { return integrationSteps_; }
    float planetRadiusMeters() const { return planetRadius_; }
    float topAltitudeMeters() const { return topAltitude_; }

    // RGBA float storage arrays, row-major (sky: x fastest, then y, then z).
    const std::vector<float>& transmittanceRGBA() const { return transmittance_; }
    const std::vector<float>& skyRGBA() const { return sky_; }

    // CPU mirrors of the GLSL lookup formulas (used by tests and diagnostics).
    glm::vec3 sampleTransmittance(float altitudeMeters, float cosZenith) const;
    glm::vec3 sunTransmittance(float altitudeMeters, const glm::vec3& sunDir) const;
    glm::vec3 sampleSkyRaw(const glm::vec3& dir, const glm::vec3& sunDir) const;
    glm::vec3 sampleSky(const glm::vec3& dir, const glm::vec3& sunDir,
                        float cameraAltitudeMeters) const;

    std::size_t memoryBytes() const;

private:
    void bakeTransmittance();
    void bakeSky();
    glm::vec3 transmittanceAlongRay(const glm::vec3& origin,
                                    const glm::vec3& dir) const;
    glm::vec3 sampleTransmittanceStorage(float altitudeMeters,
                                         float cosZenith) const;

    bool valid_ = false;
    float planetRadius_ = kPlanetRadius;
    float topAltitude_ = kTopAltitude;
    int integrationSteps_ = 8;
    int effTransmittanceWidth_ = 32;
    int effTransmittanceHeight_ = 16;
    int effSkyWidth_ = 12;
    int effSkyHeight_ = 8;
    int effSkyDepth_ = 8;

    glm::vec3 betaR_{0.0f};
    glm::vec3 betaM_{0.0f};
    glm::vec3 betaO_{0.0f};
    float scaleHR_ = 8000.0f;
    float scaleHM_ = 1200.0f;
    float mieG_ = 0.76f;
    float multiScatter_ = 0.35f;
    float skyExposure_ = 1.0f;
    float ozoneCenter_ = 25000.0f;
    float ozoneHalfWidth_ = 15000.0f;

    // Resident fixed-capacity tables (RGBA float32).
    std::vector<float> transmittance_;
    std::vector<float> sky_;
};
