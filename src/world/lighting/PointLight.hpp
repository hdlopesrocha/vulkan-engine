#pragma once

#include <glm/glm.hpp>

#include "src/world/lighting/Light.hpp"

namespace lighting {

// Positional light with physical inverse-power falloff:
//
//   A(d) = 1 / max(kc + kl*d + kq*d*d, epsilon)
//
// `range` is an optional effective cutoff in world units (0 = unlimited).
// Geometry past the range is neither lit nor allowed to occlude the light.
class PointLight : public Light {
public:
    PointLight(uint32_t id, std::string name,
               const glm::vec3& position = glm::vec3(0.0f),
               const glm::vec3& color = glm::vec3(1.0f),
               float intensity = 1.0f,
               const glm::vec3& attenuation = glm::vec3(1.0f, 0.09f, 0.032f),
               float range = 0.0f);

    glm::vec3 getPosition() const { return position_; }
    glm::vec3 getColor() const { return color_; }
    float getIntensity() const { return intensity_; }
    // x = constant, y = linear, z = quadratic.
    glm::vec3 getAttenuation() const { return attenuation_; }
    float getRange() const { return range_; }

    void setPosition(const glm::vec3& position) { position_ = position; }
    void setColor(const glm::vec3& color) { color_ = glm::max(color, glm::vec3(0.0f)); }
    void setIntensity(float value) { intensity_ = value > 0.0f ? value : 0.0f; }
    void setAttenuation(const glm::vec3& value);
    void setRange(float value) { range_ = value > 0.0f ? value : 0.0f; }

    // CPU mirror of the shader falloff, for the editor readout. Safe at d == 0.
    float attenuationAt(float distance) const;
    // Colour * intensity actually uploaded (range does not scale the colour).
    glm::vec3 radiance() const { return color_ * intensity_; }

    std::unique_ptr<Light> clone(uint32_t id) const override;
    void writeProperties(std::ostream& out) const override;
    bool readProperties(std::istream& in) override;

private:
    glm::vec3 position_{0.0f};
    glm::vec3 color_{1.0f};
    float intensity_ = 1.0f;
    glm::vec3 attenuation_{1.0f, 0.09f, 0.032f};
    float range_ = 0.0f;
};

} // namespace lighting
