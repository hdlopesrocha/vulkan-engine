#pragma once

#include <cstdint>
#include <string>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/materials/SurfaceEffectBlendMode.hpp"
#include "src/geometry/materials/SurfaceEffectChannels.hpp"
#include "src/geometry/materials/SurfaceEffectGeometryOperation.hpp"
#include "src/geometry/materials/SurfaceEffectMaskType.hpp"
#include "src/geometry/materials/SurfaceEffectMode.hpp"
#include "src/geometry/materials/SurfaceEffectSpace.hpp"
#include "src/geometry/materials/SurfaceEffectType.hpp"

class JsonWriter;

// One ordered surface-effect layer owned by a SurfaceEffectStack. Visual
// layers modify PBR channels after the hit; geometric layers modify the
// combined SDF field through the shared octree field evaluator.
struct SurfaceEffectLayer {
    uint32_t id = 0;
    std::string name = "Effect";
    SurfaceEffectType type = SurfaceEffectType::Scratches;
    bool enabled = true;
    SurfaceEffectMode mode = SurfaceEffectMode::Visual;
    float intensity = 1.0f;
    // Pattern coordinate scale in metres per pattern unit (x/y/z) and a
    // multiplicative frequency. Effective coordinate is coord / scale * frequency.
    glm::vec3 spatialScale = glm::vec3(0.25f);
    float frequency = 1.0f;
    float threshold = 0.45f;
    float edgeWidth = 0.08f;
    glm::vec3 orientation = glm::vec3(0.0f, 1.0f, 0.0f);
    glm::vec3 direction = glm::vec3(0.0f, 0.0f, 1.0f);
    uint32_t seed = 1337u;
    SurfaceEffectSpace space = SurfaceEffectSpace::Surface;
    SurfaceEffectBlendMode blendMode = SurfaceEffectBlendMode::Normal;
    float blendAmount = 1.0f;

    SurfaceEffectMaskType maskType = SurfaceEffectMaskType::None;
    float maskRadius = 0.25f;
    float maskLength = 1.0f;
    float maskWidth = 0.25f;
    float maskHeight = 0.5f;
    float maskRepeat = 1.0f;
    float maskDensity = 1.0f;
    float maskThreshold = 0.5f;
    float maskEdge = 0.1f;
    glm::vec3 maskDirection = glm::vec3(0.0f, 0.0f, 1.0f);
    glm::vec3 maskOrientation = glm::vec3(0.0f, 1.0f, 0.0f);
    float maskVariation = 0.3f;
    float maskWarp = 0.0f;
    int maskGraphIndex = -1;
    int graphIndex = -1;
    bool graphEntryTable = false;
    int materialIndex = -1;

    SurfaceEffectChannels channels;

    // Geometric settings (metres / conservative bounds).
    SurfaceEffectGeometryOperation geometryOperation =
        SurfaceEffectGeometryOperation::Displace;
    float depth = 0.012f;       // signed: + recesses, - protrudes (Displace)
    float maxBound = 0.02f;     // conservative |delta| bound
    float wavelength = 0.08f;   // smallest geometric feature
    float lipschitz = 2.0f;     // conservative offset-field Lipschitz bound
    float smoothness = 0.01f;   // smooth CSG transition width
    float heightScale = 0.004f; // visual height amplitude (metres of appearance)

    // Distance/pixel-footprint LOD: feature pixels threshold and frequency bias.
    float lodScale = 1.0f;
    float lodBias = 0.0f;

    glm::vec3 tint = glm::vec3(1.0f);
    glm::vec3 emissiveColor = glm::vec3(0.0f);

    bool isGeometric() const {
        return mode == SurfaceEffectMode::Geometric ||
               type == SurfaceEffectType::SmoothSdf;
    }
    bool isSmoothCsg() const {
        return isGeometric() &&
               (geometryOperation == SurfaceEffectGeometryOperation::SmoothUnion ||
                geometryOperation == SurfaceEffectGeometryOperation::SmoothIntersection ||
                geometryOperation == SurfaceEffectGeometryOperation::SmoothSubtraction ||
                geometryOperation == SurfaceEffectGeometryOperation::SmoothCarve ||
                geometryOperation == SurfaceEffectGeometryOperation::SmoothProtrude);
    }
    bool usesPrimitiveMaskSdf() const;
    bool requiresGraph() const;
    bool requiresMaterial() const;

    void setTypeDefaults();
    void clamp();
    bool validate(std::string* error = nullptr) const;
    uint64_t contentHash() const;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SurfaceEffectLayer& out,
                         std::string* error = nullptr);
};

const char* surfaceEffectChannelName(int channel);
