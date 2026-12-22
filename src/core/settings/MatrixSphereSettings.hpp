#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"

class JsonWriter;

// Serializable logical configuration for the Matrix Digital Rain Sphere
// cinematic. Owned per AnimationSequence (and mirrored by the scene document's
// sceneConfiguration.matrixSphere block). Only logical parameters and seeds are
// stored: glyph positions, streams, shadow maps, lens-flare buffers and GPU
// resources are always generated deterministically from these values.
class MatrixSphereSettings {
public:
    // Sphere shell and green interior illumination.
    float sphereRadius = 1.5f;
    float sphereTransparency = 0.72f;
    float sphereEmissionIntensity = 1.15f;
    glm::vec3 sphereEmissionColor = glm::vec3(0.08f, 0.90f, 0.24f);
    float sphereRimIntensity = 0.85f;
    float sphereInternalIllumination = 1.0f;
    glm::vec3 sphereColor = glm::vec3(0.008f, 0.055f, 0.020f);

    // Deterministic three-dimensional glyph rain volume.
    float rainDepthDistribution = 0.5f;
    float rainDensity = 1.0f;
    int rainStreamCount = 260;
    int rainCharsPerStream = 26;
    float rainSpeed = 1.05f;
    float rainSpeedVariation = 0.45f;
    float rainStreamLength = 3.2f;
    float rainChangeInterval = 0.14f;
    float rainGlyphSize = 0.115f;
    float rainBrightness = 1.35f;
    uint32_t rainSeed = 196883u;
    float rainTrailIntensity = 1.0f;

    // Alpha-tested glyph shadows cast from the sphere-local green light.
    bool glyphShadowsEnabled = true;
    float glyphShadowIntensity = 1.0f;
    float glyphShadowSoftness = 0.55f;
    float glyphShadowBias = 0.006f;
    int glyphShadowResolution = 512;
    float glyphShadowOpacity = 0.82f;
    float glyphShadowDistance = 3.5f;
    float glyphShadowReceiverStrength = 1.0f;
    bool glyphShadowOnShell = true;
    bool glyphShadowBetweenSymbols = true;

    // Dedicated sphere-sourced cinematic lens flare (PostProcessRenderer).
    bool lensFlareEnabled = true;
    float lensFlareIntensity = 1.0f;
    float lensFlareThreshold = 0.35f;
    float lensFlareHaloRadius = 0.16f;
    float lensFlareStreakIntensity = 0.55f;
    float lensFlareStreakLength = 0.30f;
    float lensFlareGhostIntensity = 0.25f;
    int lensFlareGhostCount = 4;
    float lensFlareChromaticStrength = 0.20f;
    float lensFlareStarburstIntensity = 0.12f;
    float lensFlareOcclusionStrength = 0.8f;

    // Cinematic camera controls (the project also stores explicit camera
    // position/target/FOV tracks generated from these logical values).
    float cameraDistance = 6.5f;
    float cameraOrbitDegrees = 5.0f;
    float cameraPushIn = 0.7f;
    float cameraFovDegrees = 42.0f;

    void clamp();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, MatrixSphereSettings& out,
                         std::string* error = nullptr);
};
