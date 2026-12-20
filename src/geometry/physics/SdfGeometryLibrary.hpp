#pragma once

#include <cstdint>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/settings/SdfWallDestructionSettings.hpp"
#include "src/geometry/physics/SdfLocalGeometry.hpp"

class SdfGeometryLibrary {
public:
    struct MassProperties {
        float volume = 0.0f;
        float mass = 0.0f;
        glm::vec3 centerOfMass = glm::vec3(0.0f);
        glm::mat3 inertia = glm::mat3(0.0f);
        glm::mat3 inverseInertia = glm::mat3(0.0f);
    };

    SdfGeometryLibrary();

    void clear();
    const std::vector<SdfLocalGeometry>& geometries() const { return geometries_; }
    size_t size() const { return geometries_.size(); }
    const SdfLocalGeometry& get(uint32_t id) const;
    SdfLocalGeometry* mutableGeometry(uint32_t id);
    bool contains(uint32_t id) const;

    uint32_t addGeometry(SdfLocalGeometry geometry);
    uint32_t addSphere(float radius);
    uint32_t addBox(const glm::vec3& halfExtents);
    uint32_t addBrickWall(const SdfWallDestructionSettings::Wall& wall,
                          bool cut = false, const glm::vec3& cutMin = glm::vec3(0.0f),
                          const glm::vec3& cutMax = glm::vec3(0.0f));
    uint32_t addBrickWallFragment(const SdfWallDestructionSettings::Wall& wall,
                                  const glm::vec3& homeCenter,
                                  std::vector<glm::vec4> localPlanes,
                                  const glm::vec3& localMin,
                                  const glm::vec3& localMax,
                                  bool carveEnabled = false,
                                  const glm::vec3& carveCenterWall = glm::vec3(0.0f),
                                  float carveRadius = 0.0f);

    void rebuildSurfaceSamples(uint32_t geometryId, int requestedSamples = 36);
    void rebuildAllSurfaceSamples(int requestedSamples = 36);

    float evaluateLocal(uint32_t geometryId, const glm::vec3& local) const;
    float evaluateWorld(uint32_t geometryId, const glm::vec3& position,
                        const glm::quat& orientation,
                        const glm::vec3& worldPoint) const;
    glm::vec3 gradientWorld(uint32_t geometryId, const glm::vec3& position,
                            const glm::quat& orientation,
                            const glm::vec3& worldPoint) const;

    glm::mat3 worldInertia(uint32_t geometryId, const glm::quat& orientation,
                           const MassProperties& massProps) const;
    glm::mat3 inverseWorldInertia(uint32_t geometryId, const glm::quat& orientation,
                                  const MassProperties& massProps) const;

    // Numerical SDF volume/mass/COM/inertia integration. resolution is the
    // number of sample cells along the longest local bound axis (4..64).
    MassProperties computeMassProperties(uint32_t geometryId, float density,
                                         int resolution = 20) const;

    // Replace the library contents for deterministic checkpoint restore.
    void restoreRaw(std::vector<SdfLocalGeometry> geometries);

private:
    std::vector<SdfLocalGeometry> geometries_;
    uint32_t nextId_ = 1u;
};
