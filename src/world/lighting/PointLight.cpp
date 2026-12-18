#include "src/world/lighting/PointLight.hpp"

#include <cmath>
#include <istream>
#include <ostream>

#include <glm/gtc/type_ptr.hpp>

namespace lighting {
namespace {

float readFloat(std::istream& in) {
    float value = 0.0f;
    in.read(reinterpret_cast<char*>(&value), sizeof(value));
    return value;
}

} // namespace

PointLight::PointLight(uint32_t id, std::string name,
                       const glm::vec3& position, const glm::vec3& color,
                       float intensity, const glm::vec3& attenuation,
                       float range)
    : Light(LightType::Point, id, std::move(name)),
      position_(position),
      color_(glm::max(color, glm::vec3(0.0f))),
      intensity_(intensity > 0.0f ? intensity : 0.0f),
      range_(range > 0.0f ? range : 0.0f) {
    setAttenuation(attenuation);
}

void PointLight::setAttenuation(const glm::vec3& value) {
    attenuation_ = glm::max(value, glm::vec3(0.0f));
    if (!std::isfinite(attenuation_.x) || !std::isfinite(attenuation_.y) ||
        !std::isfinite(attenuation_.z)) {
        attenuation_ = glm::vec3(1.0f, 0.09f, 0.032f);
    }
}

float PointLight::attenuationAt(float distance) const {
    const float d = std::max(distance, 0.0f);
    const float denominator = attenuation_.x + attenuation_.y * d +
                              attenuation_.z * d * d;
    return 1.0f / std::max(denominator, 1.0e-4f);
}

std::unique_ptr<Light> PointLight::clone(uint32_t id) const {
    auto copy = std::make_unique<PointLight>(*this);
    copy->setId(id);
    return copy;
}

void PointLight::writeProperties(std::ostream& out) const {
    out.write(reinterpret_cast<const char*>(glm::value_ptr(position_)),
              sizeof(glm::vec3));
    out.write(reinterpret_cast<const char*>(glm::value_ptr(color_)),
              sizeof(glm::vec3));
    out.write(reinterpret_cast<const char*>(&intensity_), sizeof(intensity_));
    out.write(reinterpret_cast<const char*>(glm::value_ptr(attenuation_)),
              sizeof(glm::vec3));
    out.write(reinterpret_cast<const char*>(&range_), sizeof(range_));
}

bool PointLight::readProperties(std::istream& in) {
    glm::vec3 position(0.0f);
    glm::vec3 color(1.0f);
    glm::vec3 attenuation(1.0f, 0.09f, 0.032f);
    in.read(reinterpret_cast<char*>(glm::value_ptr(position)),
            sizeof(glm::vec3));
    in.read(reinterpret_cast<char*>(glm::value_ptr(color)), sizeof(glm::vec3));
    const float intensity = readFloat(in);
    in.read(reinterpret_cast<char*>(glm::value_ptr(attenuation)),
            sizeof(glm::vec3));
    const float range = readFloat(in);
    if (!in) return false;
    position_ = position;
    color_ = glm::max(color, glm::vec3(0.0f));
    intensity_ = std::isfinite(intensity) && intensity > 0.0f ? intensity : 0.0f;
    setAttenuation(attenuation);
    range_ = std::isfinite(range) && range > 0.0f ? range : 0.0f;
    return true;
}

} // namespace lighting
