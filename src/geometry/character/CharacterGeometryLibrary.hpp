#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/geometry/character/CharacterGeometryTemplate.hpp"

// Global reusable character geometry library: immutable content-hashed SDF
// templates, stable keys, reference counts, duplicate detection and
// copy-on-write derived variants. The library is owned by the application
// service and passed explicitly; no mutable global state is used.
class CharacterGeometryLibrary {
public:
    CharacterGeometryLibrary() = default;
    CharacterGeometryLibrary(const CharacterGeometryLibrary&) = delete;
    CharacterGeometryLibrary& operator=(const CharacterGeometryLibrary&) = delete;

    void clear();
    void createDefaultHumanTemplates();

    // Builds and registers a content-hashed rest-pose template containing the
    // full multilayer anatomy built by CharacterAnatomyBuilder.
    GeometryTemplateKey createAnatomyTemplate(
        const CharacterSkeleton& skeleton,
        const CharacterAnatomyProfile& profile,
        const std::string& name = "anatomy", uint32_t schemaVersion = 1);

    GeometryTemplateKey createTemplate(
        const std::string& nameSpace, const std::string& name,
        uint32_t schemaVersion, std::vector<CharacterPrimitive> primitives);
    bool registerTemplate(CharacterGeometryTemplate geometry);

    const CharacterGeometryTemplate* find(const GeometryTemplateKey& key) const;
    bool resolveKey(const GeometryTemplateKey& requested,
                    GeometryTemplateKey& resolved) const;

    bool acquire(const GeometryTemplateKey& key);
    bool release(const GeometryTemplateKey& key);
    uint32_t referenceCount(const GeometryTemplateKey& key) const;

    GeometryTemplateKey cloneForEdit(
        const GeometryTemplateKey& source,
        std::vector<CharacterPrimitive> editedPrimitives,
        const std::string& newName = {});

    size_t uniqueTemplateCount() const { return entries_.size(); }
    size_t totalReferences() const;
    double reuseRatio(size_t regionInstances) const;
    std::vector<GeometryTemplateKey> keys() const;

    float evaluateWorld(const GeometryTemplateKey& key,
                        const glm::vec3& worldPoint,
                        const glm::vec3& position,
                        const glm::quat& rotation,
                        const glm::vec3& scale,
                        float* localDistance = nullptr) const;
    float evaluateLayerWorld(const GeometryTemplateKey& key,
                             const glm::vec3& worldPoint,
                             const glm::vec3& position,
                             const glm::quat& rotation,
                             const glm::vec3& scale,
                             AnatomicalLayer layer) const;
    bool normalWorld(const GeometryTemplateKey& key,
                     const glm::vec3& worldPoint,
                     const glm::vec3& position,
                     const glm::quat& rotation,
                     const glm::vec3& scale,
                     glm::vec3& outNormal,
                     float* localDistance = nullptr) const;
    static float conservativeWorldDistance(float localDistance,
                                           const glm::vec3& scale);
    static float conservativeStep(float approximateDistance, float errorBound,
                                  float lipschitzBound);

private:
    struct Entry {
        std::shared_ptr<const CharacterGeometryTemplate> geometry;
        uint32_t references = 0;
    };

    static glm::vec3 safeInverseScale(const glm::vec3& scale);
    static float minScale(const glm::vec3& scale);

    std::map<std::string, Entry> entries_;
};
