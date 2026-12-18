#include "src/world/lighting/Light.hpp"

#include <cstring>
#include <utility>

namespace lighting {

Light::Light(LightType type, uint32_t id, std::string name)
    : type_(type), id_(id), name_(std::move(name)) {
    if (name_.empty()) name_ = lightTypeName(type_);
}

void Light::setName(std::string name) {
    if (name.empty()) {
        name_ = lightTypeName(type_);
        return;
    }
    name_ = std::move(name);
}

} // namespace lighting
