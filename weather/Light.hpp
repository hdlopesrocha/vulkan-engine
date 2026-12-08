#pragma once

// Must be defined before GLM to use Vulkan's [0,1] depth range in projection matrices
#ifndef GLM_FORCE_DEPTH_ZERO_TO_ONE
#define GLM_FORCE_DEPTH_ZERO_TO_ONE
#endif

#include <glm/glm.hpp>

class Light {
public:
    Light(const glm::vec3 &dir, const glm::vec3 &col = glm::vec3(1.0f, 1.0f, 1.0f), float intensity_ = 1.0f);

    // Getters
    glm::vec3 getDirection() const { return glm::normalize(direction); }
    glm::vec3 getColor() const { return color; }
    float getIntensity() const { return intensity; }
    
    // Setters
    void setDirection(const glm::vec3 &dir);
    void setColor(const glm::vec3 &col) { color = col; }
    void setIntensity(float i) { intensity = i; }
    
    // Set direction from spherical coordinates (useful for UI control)
    // NOTE: this authors the light DIRECTION (from the light toward the
    // scene). A sun above the horizon therefore has a NEGATIVE elevation
    // here; the Light widget and weather/ expose elevation above the horizon
    // and negate at the boundary.
    void setFromSpherical(float azimuthDeg, float elevationDeg);
    
    // Get spherical coordinates from current direction (same inverted-sign
    // direction-space convention as setFromSpherical).
    void getSpherical(float &azimuthDeg, float &elevationDeg) const;
    
private:
    glm::vec3 direction;
    glm::vec3 color;
    float intensity;
};
