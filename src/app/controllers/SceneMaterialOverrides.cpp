#include "src/app/controllers/SceneMaterialOverrides.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>

#include "src/core/types/SecondarySdfOperation.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/gpu/resources/MaterialManager.hpp"
#include "src/app/scenes/SceneMaterialController.hpp"

namespace app {

void SceneMaterialOverrides::configurePatterns(bool musicScene) {
    if (sceneMaterials_) sceneMaterials_->configurePatterns(musicScene);
    applyPatternTest();
    applyBlendTest();
}

void SceneMaterialOverrides::applyPatternTest() {
    const size_t count = static_cast<size_t>(secondary_sdf::kCount - 1);
    if (patternBase_ + count > materials_.size()) return;

    auto envFloat = [](const char* name, float fallback) {
        if (const char* v = std::getenv(name))
            return static_cast<float>(std::atof(v));
        return fallback;
    };
    const bool hasScale = std::getenv("VULKAN_PATTERN_SCALE") != nullptr;
    const bool hasRepeat = std::getenv("VULKAN_PATTERN_REPEAT") != nullptr;
    const bool hasIntensity = std::getenv("VULKAN_PATTERN_INTENSITY") != nullptr;
    const bool hasRadius = std::getenv("VULKAN_PATTERN_RADIUS") != nullptr;
    const bool hasHeight = std::getenv("VULKAN_PATTERN_HEIGHT") != nullptr;
    const bool hasTop = std::getenv("VULKAN_PATTERN_TOP_RADIUS") != nullptr;
    const bool hasVariation = std::getenv("VULKAN_PATTERN_VARIATION") != nullptr;
    const char* axisEnv = std::getenv("VULKAN_PATTERN_AXIS");
    const char* opEnv = std::getenv("VULKAN_SECONDARY_SDF_OP");
    const char* blendTargetEnv = std::getenv("VULKAN_PATTERN_BLEND_TARGET");
    const bool hasBlend = std::getenv("VULKAN_PATTERN_BLEND") != nullptr;
    const bool hasBlendEasing =
        std::getenv("VULKAN_PATTERN_BLEND_EASING") != nullptr;
    const bool hasBlendRamp =
        std::getenv("VULKAN_PATTERN_BLEND_RAMP") != nullptr;
    const bool hasBlendRampOffset =
        std::getenv("VULKAN_PATTERN_BLEND_RAMP_OFFSET") != nullptr;
    const bool hasBlendRampLength =
        std::getenv("VULKAN_PATTERN_BLEND_RAMP_LENGTH") != nullptr;
    const bool hasTargetRadius =
        std::getenv("VULKAN_PATTERN_TARGET_RADIUS") != nullptr;
    const bool hasTargetHeight =
        std::getenv("VULKAN_PATTERN_TARGET_HEIGHT") != nullptr;
    const bool hasTargetTop =
        std::getenv("VULKAN_PATTERN_TARGET_TOP_RADIUS") != nullptr;
    const bool disableNewPrimitives =
        std::getenv("VULKAN_PATTERN_DISABLE_NEW") != nullptr;
    const bool disableStar =
        std::getenv("VULKAN_PATTERN_DISABLE_STAR") != nullptr;
    if (!hasScale && !hasRepeat && !hasIntensity && !hasRadius && !hasHeight &&
        !hasTop && !hasVariation && axisEnv == nullptr && opEnv == nullptr &&
        blendTargetEnv == nullptr && !hasBlend && !hasBlendEasing &&
        !hasBlendRamp && !hasBlendRampOffset && !hasBlendRampLength &&
        !hasTargetRadius && !hasTargetHeight && !hasTargetTop &&
        !disableNewPrimitives && !disableStar) {
        return;
    }

    glm::vec3 axis(0.0f, 1.0f, 0.0f);
    bool axisValid = false;
    if (axisEnv) {
        float x = 0.0f, y = 1.0f, z = 0.0f;
        if (std::sscanf(axisEnv, "%f,%f,%f", &x, &y, &z) == 3 &&
            (x * x + y * y + z * z) > 1.0e-8f) {
            axis = glm::normalize(glm::vec3(x, y, z));
            axisValid = true;
        }
    }
    const int operation = opEnv ? std::clamp(std::atoi(opEnv), 0, 3) : -1;
    const int blendTarget = blendTargetEnv
        ? std::clamp(std::atoi(blendTargetEnv), 0, secondary_sdf::kCount - 1)
        : -1;

    for (size_t i = 0; i < count; ++i) {
        const size_t index = patternBase_ + i;
        MaterialProperties& m = materials_[index];
        if (disableNewPrimitives &&
            (secondary_sdf::isPrimitive(m.displacementPattern) ||
             secondary_sdf::isStar(m.displacementPattern))) {
            m.displacementPattern = secondary_sdf::kTexture;
            m.displacementStrength = 0.0f;
        }
        if (disableStar &&
            m.displacementPattern == secondary_sdf::kStarIcosahedron) {
            m.displacementPattern = secondary_sdf::kTexture;
            m.displacementStrength = 0.0f;
        }
        if (hasScale)
            m.displacementPatternDisplacement =
                std::max(0.0f, envFloat("VULKAN_PATTERN_SCALE", 4.0f));
        if (hasRepeat)
            m.displacementPatternRepeat =
                std::max(0.01f, envFloat("VULKAN_PATTERN_REPEAT", 48.0f));
        if (hasIntensity)
            m.displacementSegmentIntensity = std::clamp(
                envFloat("VULKAN_PATTERN_INTENSITY", 1.0f), 0.0f, 1.0f);
        if (secondary_sdf::isPrimitive(m.displacementPattern)) {
            if (hasRadius)
                m.displacementPatternRadius =
                    std::max(0.01f, envFloat("VULKAN_PATTERN_RADIUS", 16.0f));
            if (hasHeight)
                m.displacementPatternHeight =
                    std::max(0.01f, envFloat("VULKAN_PATTERN_HEIGHT", 36.0f));
            if (hasTop)
                m.displacementPatternTopRadius =
                    std::max(0.0f, envFloat("VULKAN_PATTERN_TOP_RADIUS", 0.0f));
            if (hasVariation)
                m.displacementPatternVariation = std::clamp(
                    envFloat("VULKAN_PATTERN_VARIATION", 0.15f), 0.0f, 1.0f);
            if (axisValid) {
                m.displacementPatternAxis = axis;
                m.displacementPatternAxisMode = 1;
            }
        }
        if (blendTarget >= 0 && secondary_sdf::isSolid(m.displacementPattern)) {
            if (secondary_sdf::isSolid(blendTarget)) {
                m.displacementPatternTarget = blendTarget;
                m.displacementPatternBlend = hasBlend
                    ? std::clamp(envFloat("VULKAN_PATTERN_BLEND", 0.5f),
                                 0.0f, 1.0f)
                    : 0.5f;
                if (hasBlendEasing)
                    m.displacementPatternBlendEasing = std::clamp(
                        envFloat("VULKAN_PATTERN_BLEND_EASING", 1.0f),
                        0.0f, 1.0f);
                if (hasBlendRamp)
                    m.displacementPatternBlendRamp = std::clamp(
                        envFloat("VULKAN_PATTERN_BLEND_RAMP", 0.0f),
                        0.0f, 1.0f);
                if (hasBlendRampOffset)
                    m.displacementPatternBlendRampOffset =
                        envFloat("VULKAN_PATTERN_BLEND_RAMP_OFFSET", 0.0f);
                if (hasBlendRampLength)
                    m.displacementPatternBlendRampLength = std::max(
                        envFloat("VULKAN_PATTERN_BLEND_RAMP_LENGTH", 0.0f),
                        0.0f);
                if (secondary_sdf::isPrimitive(blendTarget)) {
                    m.displacementPatternTargetRadius = hasTargetRadius
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_RADIUS",
                                            m.displacementPatternRadius), 0.01f)
                        : m.displacementPatternRadius;
                    m.displacementPatternTargetHeight = hasTargetHeight
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_HEIGHT",
                                            m.displacementPatternHeight), 0.01f)
                        : m.displacementPatternHeight;
                    m.displacementPatternTargetTopRadius = hasTargetTop
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_TOP_RADIUS",
                                            0.0f), 0.0f)
                        : m.displacementPatternTopRadius;
                } else {
                    m.displacementPatternTargetRadius = hasTargetRadius
                        ? std::max(envFloat("VULKAN_PATTERN_TARGET_RADIUS",
                                            m.displacementPatternRadius), 0.01f)
                        : m.displacementPatternRadius;
                    m.displacementPatternTargetHeight = m.displacementPatternHeight;
                    m.displacementPatternTargetTopRadius = 0.0f;
                }
            } else {
                m.displacementPatternTarget = 0;
                m.displacementPatternBlend = 0.0f;
            }
        }
        if (operation >= 0) {
            m.displacementPatternOperation =
                static_cast<SecondarySdfOperation>(operation);
        }
        manager_.update(index, m, app_);
    }
    std::cout << "[MyApp] pattern test overrides applied to " << count
              << " materials\n";
}

void SceneMaterialOverrides::applyBlendTest() {
    if (std::getenv("VULKAN_BLEND_TEST") == nullptr) return;
    const size_t count = 5;
    if (patternBase_ + 8 + count > materials_.size()) return;

    auto envFloat = [](const char* name, float fallback) {
        if (const char* v = std::getenv(name)) return static_cast<float>(std::atof(v));
        return fallback;
    };
    auto envInt = [](const char* name, int fallback) {
        if (const char* v = std::getenv(name)) return std::atoi(v);
        return fallback;
    };

    const int source = std::clamp(envInt("VULKAN_BLEND_TEST_SOURCE",
                                         secondary_sdf::kSphere),
                                  secondary_sdf::kTetrahedron,
                                  secondary_sdf::kCylinder);
    const int target = std::clamp(envInt("VULKAN_BLEND_TEST_TARGET",
                                         secondary_sdf::kCylinder),
                                  0, secondary_sdf::kStarIcosahedron);
    const int operation = std::clamp(envInt("VULKAN_BLEND_TEST_OP", 2), 0, 3);
    const float repeat = std::max(envFloat("VULKAN_BLEND_TEST_REPEAT", 200.0f),
                                  1.0f);
    // The primary acceptance scene is a sphere at the blended envelope. The
    // source sphere can use its full radius; cone/cylinder targets use a
    // radius/height whose corners also sit on that envelope, so Intersection
    // displays the pure finite shape instead of a sphere-clipped version.
    const float sourceRadius = std::max(
        envFloat("VULKAN_BLEND_TEST_SOURCE_RADIUS", 50.0f), 0.01f);
    const float sourceHeight = std::max(
        envFloat("VULKAN_BLEND_TEST_SOURCE_HEIGHT", 60.0f), 0.01f);
    const float targetRadius = std::max(
        envFloat("VULKAN_BLEND_TEST_TARGET_RADIUS", 35.0f), 0.01f);
    const float targetHeight = std::max(
        envFloat("VULKAN_BLEND_TEST_TARGET_HEIGHT", 60.0f), 0.01f);
    const float solidRadius = std::max(
        envFloat("VULKAN_BLEND_TEST_SOLID_RADIUS", 49.5f), 0.01f);
    const float ramp = std::clamp(envFloat("VULKAN_BLEND_TEST_RAMP", 0.0f),
                                  0.0f, 1.0f);
    const float rampLength = std::max(
        envFloat("VULKAN_BLEND_TEST_RAMP_LENGTH", repeat * 2.0f), 0.0f);
    const bool hasBlendValue =
        std::getenv("VULKAN_BLEND_TEST_BLEND") != nullptr;
    const float blendValue = std::clamp(
        envFloat("VULKAN_BLEND_TEST_BLEND", 0.5f), 0.0f, 1.0f);
    glm::vec3 axis(0.0f, 1.0f, 0.0f);
    if (const char* a = std::getenv("VULKAN_BLEND_TEST_AXIS")) {
        float x = 0.0f, y = 1.0f, z = 0.0f;
        if (std::sscanf(a, "%f,%f,%f", &x, &y, &z) == 3 &&
            (x * x + y * y + z * z) > 1.0e-8f) {
            axis = glm::normalize(glm::vec3(x, y, z));
        }
    }

    for (size_t i = 0; i < count; ++i) {
        const size_t index = patternBase_ + 8 + i;
        MaterialProperties& m = materials_[index];
        m.mappingMode = true;
        m.textureIndex = 6;
        m.voronoiGeometric = false;
        m.displacementPattern = source;
        m.displacementPatternTarget = target;
        m.displacementPatternBlend = hasBlendValue
            ? blendValue : static_cast<float>(i) * 0.25f;
        m.displacementPatternBlendEasing = 1.0f;
        m.displacementPatternBlendRamp = ramp;
        m.displacementPatternBlendRampOffset = 0.0f;
        m.displacementPatternBlendRampLength = rampLength;
        m.displacementPatternOperation =
            static_cast<SecondarySdfOperation>(operation);
        m.displacementPatternDisplacement = 4.0f;
        m.displacementPatternRepeat = repeat;
        const bool sourceAxial =
            source == secondary_sdf::kCone ||
            source == secondary_sdf::kCylinder;
        m.displacementPatternRadius = sourceAxial ? targetRadius : sourceRadius;
        m.displacementPatternHeight = sourceAxial ? targetHeight : sourceHeight;
        m.displacementPatternTopRadius = 0.0f;
        m.displacementPatternVariation = 0.0f;
        m.displacementPatternAxis = axis;
        m.displacementPatternAxisMode = 1;
        m.displacementPatternCaps = true;
        m.displacementPatternTargetRadius =
            secondary_sdf::isPrimitive(target) ? targetRadius : solidRadius;
        m.displacementPatternTargetHeight = targetHeight;
        m.displacementPatternTargetTopRadius = 0.0f;
        // Freeze the pattern lattice: age = max(brushPhase - segmentTime, 0)
        // is zero for any realistic application clock, so the five objects
        // sample exactly the same cell phase every frame.
        m.displacementSegmentTime = 1.0e9f;
        m.displacementSegmentVelocity = glm::vec3(0.0f);
        m.displacementSegmentIntensity = 1.0f;
        m.displacementStrength = 1.0f;
        manager_.update(index, m, app_);
    }
    std::cout << "[MyApp] blend test overrides: source="
              << secondary_sdf::name(source) << " target="
              << secondary_sdf::name(target) << " op=" << operation
              << " repeat=" << repeat << "\n";
}


} // namespace app
