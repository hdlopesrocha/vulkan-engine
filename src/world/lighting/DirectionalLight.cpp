#include "src/world/lighting/DirectionalLight.hpp"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

#include <glm/gtc/type_ptr.hpp>

namespace lighting {
namespace {

glm::vec3 safeNormalize(const glm::vec3& value,
                        const glm::vec3& fallback = glm::vec3(0.0f, -1.0f, 0.0f)) {
    const float lengthSquared = glm::dot(value, value);
    if (!std::isfinite(lengthSquared) || lengthSquared < 1.0e-12f) {
        return fallback;
    }
    return value * (1.0f / std::sqrt(lengthSquared));
}

float readFloat(std::istream& in) {
    float value = 0.0f;
    in.read(reinterpret_cast<char*>(&value), sizeof(value));
    return value;
}

} // namespace

DirectionalLight::DirectionalLight(uint32_t id, std::string name,
                                   const glm::vec3& direction,
                                   const glm::vec3& color, float intensity)
    : Light(LightType::Directional, id, std::move(name)),
      direction_(safeNormalize(direction)),
      color_(glm::max(color, glm::vec3(0.0f))),
      intensity_(intensity > 0.0f ? intensity : 0.0f) {}

void DirectionalLight::setDirection(const glm::vec3& dir) {
    direction_ = safeNormalize(dir);
}

void DirectionalLight::setFromSpherical(float azimuthDeg, float elevationDeg) {
    const float azimuth = glm::radians(azimuthDeg);
    const float elevation = glm::radians(elevationDeg);
    const glm::vec3 dir(std::cos(elevation) * std::sin(azimuth),
                        std::sin(elevation),
                        std::cos(elevation) * std::cos(azimuth));
    direction_ = safeNormalize(dir);
}

void DirectionalLight::getSpherical(float& azimuthDeg, float& elevationDeg) const {
    const glm::vec3 dir = safeNormalize(direction_);
    elevationDeg = glm::degrees(std::asin(glm::clamp(dir.y, -1.0f, 1.0f)));
    azimuthDeg = glm::degrees(std::atan2(dir.x, dir.z));
}

void DirectionalLight::setFromHorizonSpherical(
    float azimuthDeg, float elevationAboveHorizonDeg) {
    setFromSpherical(azimuthDeg, -elevationAboveHorizonDeg);
}

void DirectionalLight::getHorizonSpherical(
    float& azimuthDeg, float& elevationAboveHorizonDeg) const {
    getSpherical(azimuthDeg, elevationAboveHorizonDeg);
    elevationAboveHorizonDeg = -elevationAboveHorizonDeg;
}

void DirectionalLight::setSpot(const glm::vec3& position, float beamAngleDeg,
                              float softness) {
    isSpot_ = std::isfinite(position.x) && std::isfinite(position.y) &&
              std::isfinite(position.z) && std::isfinite(beamAngleDeg) &&
              beamAngleDeg > 0.0f && beamAngleDeg < 180.0f;
    spotPosition_ = isSpot_ ? position : glm::vec3(0.0f);
    spotBeamAngleDeg_ = isSpot_
        ? std::clamp(beamAngleDeg, 1.0f, 179.0f) : 20.0f;
    spotSoftness_ = std::isfinite(softness)
        ? std::clamp(softness, 0.01f, 1.0f) : 0.35f;
}

std::unique_ptr<Light> DirectionalLight::clone(uint32_t id) const {
    auto copy = std::make_unique<DirectionalLight>(*this);
    copy->setId(id);
    return copy;
}

void DirectionalLight::writeProperties(std::ostream& out) const {
    out.write(reinterpret_cast<const char*>(glm::value_ptr(direction_)),
              sizeof(glm::vec3));
    out.write(reinterpret_cast<const char*>(glm::value_ptr(color_)),
              sizeof(glm::vec3));
    out.write(reinterpret_cast<const char*>(&intensity_), sizeof(intensity_));
    // Optional trailing spot block (older streams end before it and decode as
    // non-spot lights).
    const uint8_t spot = isSpot_ ? 1u : 0u;
    out.write(reinterpret_cast<const char*>(&spot), sizeof(spot));
    out.write(reinterpret_cast<const char*>(glm::value_ptr(spotPosition_)),
              sizeof(glm::vec3));
    out.write(reinterpret_cast<const char*>(&spotBeamAngleDeg_),
              sizeof(spotBeamAngleDeg_));
    out.write(reinterpret_cast<const char*>(&spotSoftness_),
              sizeof(spotSoftness_));
}

bool DirectionalLight::readProperties(std::istream& in) {
    glm::vec3 direction(0.0f, -1.0f, 0.0f);
    glm::vec3 color(1.0f);
    in.read(reinterpret_cast<char*>(glm::value_ptr(direction)),
            sizeof(glm::vec3));
    in.read(reinterpret_cast<char*>(glm::value_ptr(color)), sizeof(glm::vec3));
    const float intensity = readFloat(in);
    if (!in) return false;
    direction_ = safeNormalize(direction);
    color_ = glm::max(color, glm::vec3(0.0f));
    intensity_ = std::isfinite(intensity) && intensity > 0.0f ? intensity : 0.0f;
    isSpot_ = false;
    uint8_t spot = 0u;
    glm::vec3 position(0.0f);
    float beam = 20.0f, softness = 0.35f;
    in.read(reinterpret_cast<char*>(&spot), sizeof(spot));
    if (in && spot != 0u) {
        in.read(reinterpret_cast<char*>(glm::value_ptr(position)),
                sizeof(glm::vec3));
        in.read(reinterpret_cast<char*>(&beam), sizeof(beam));
        in.read(reinterpret_cast<char*>(&softness), sizeof(softness));
        if (in) {
            setSpot(position, beam, softness);
        } else {
            isSpot_ = false;
            in.clear();
        }
    } else if (in) {
        // New-format non-spot record still carries the 20-byte zero block;
        // legacy records end here, in which case the reads fail and are
        // cleared without consuming any following light.
        in.read(reinterpret_cast<char*>(glm::value_ptr(position)),
                sizeof(glm::vec3));
        in.read(reinterpret_cast<char*>(&beam), sizeof(beam));
        in.read(reinterpret_cast<char*>(&softness), sizeof(softness));
        if (!in) in.clear();
    } else {
        in.clear();
    }
    return true;
}

} // namespace lighting
