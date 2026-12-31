#pragma once

#include <glm/glm.hpp>

#include "src/world/lighting/Light.hpp"

namespace lighting {

// Infinite-distance light (sun/moon/key light).
//
// Direction convention (unchanged from the original src/world/weather/Light): the stored
// vector points FROM the light TOWARD the scene. A sun above the horizon
// therefore has a negative Y direction-space elevation. The weather system and
// the Light widget author elevation above the horizon and negate at the
// boundary.
class DirectionalLight : public Light {
public:
    DirectionalLight(uint32_t id, std::string name,
                     const glm::vec3& direction = glm::vec3(0.0f, -1.0f, 0.0f),
                     const glm::vec3& color = glm::vec3(1.0f),
                     float intensity = 1.0f);

    glm::vec3 getDirection() const { return glm::normalize(direction_); }
    glm::vec3 getColor() const { return color_; }
    float getIntensity() const { return intensity_; }

    void setDirection(const glm::vec3& dir);
    void setColor(const glm::vec3& col) { color_ = glm::max(col, glm::vec3(0.0f)); }
    void setIntensity(float value) { intensity_ = value > 0.0f ? value : 0.0f; }

    // Direction-space spherical coordinates (inverted elevation convention
    // documented on the class).
    void setFromSpherical(float azimuthDeg, float elevationDeg);
    void getSpherical(float& azimuthDeg, float& elevationDeg) const;
    // Author-facing helpers: elevation above the horizon (+90 = zenith).
    void setFromHorizonSpherical(float azimuthDeg, float elevationAboveHorizonDeg);
    void getHorizonSpherical(float& azimuthDeg,
                             float& elevationAboveHorizonDeg) const;

    // Optional stadium floodlight beam approximation: a directional light can
    // carry a finite fixture position and an angular cone (outer half-angle
    // with a soft inner falloff). Packed into the existing reserved fields of
    // DirectionalLightUniform without changing the 48-byte GPU record.
    void setSpot(const glm::vec3& position, float beamAngleDeg,
                 float softness = 0.35f);
    void clearSpot() { isSpot_ = false; }
    bool isSpot() const { return isSpot_; }
    glm::vec3 getSpotPosition() const { return spotPosition_; }
    float getSpotBeamAngleDeg() const { return spotBeamAngleDeg_; }
    float getSpotSoftness() const { return spotSoftness_; }

    std::unique_ptr<Light> clone(uint32_t id) const override;
    void writeProperties(std::ostream& out) const override;
    bool readProperties(std::istream& in) override;

private:
    glm::vec3 direction_{0.0f, -1.0f, 0.0f};
    glm::vec3 color_{1.0f};
    float intensity_ = 1.0f;
    bool isSpot_ = false;
    glm::vec3 spotPosition_{0.0f};
    float spotBeamAngleDeg_ = 20.0f;
    float spotSoftness_ = 0.35f;
};

} // namespace lighting
