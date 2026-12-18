#include "src/world/lighting/LightCollection.hpp"

#include <algorithm>
#include <iostream>
#include <istream>
#include <ostream>
#include <utility>

namespace lighting {
namespace {

constexpr uint32_t kLightCollectionFormatVersion = 1;
constexpr uint32_t kMaxSerializedLights = 256;
constexpr uint32_t kMaxLightNameLength = 256;

void writeU8(std::ostream& out, uint8_t value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

void writeU32(std::ostream& out, uint32_t value) {
    out.write(reinterpret_cast<const char*>(&value), sizeof(value));
}

bool readU8(std::istream& in, uint8_t& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(value));
    return static_cast<bool>(in);
}

bool readU32(std::istream& in, uint32_t& value) {
    in.read(reinterpret_cast<char*>(&value), sizeof(value));
    return static_cast<bool>(in);
}

} // namespace

std::string LightCollection::uniqueNameLocked(const std::string& requested,
                                              uint32_t id) const {
    std::string base = requested;
    if (base.empty()) base = "Light " + std::to_string(id);
    bool taken = true;
    uint32_t suffix = 1;
    while (taken) {
        taken = false;
        for (const std::unique_ptr<Light>& light : lights_) {
            if (light && light->name() == base) {
                taken = true;
                break;
            }
        }
        if (taken) {
            base = requested.empty() ? "Light" : requested;
            base += " " + std::to_string(++suffix);
        }
    }
    return base;
}

DirectionalLight* LightCollection::addDirectional(
    const std::string& name, const glm::vec3& direction,
    const glm::vec3& color, float intensity) {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint32_t id = nextId_++;
    const std::string finalName =
        uniqueNameLocked(name.empty() ? "Directional Light " + std::to_string(id)
                                     : name,
                         id);
    auto light = std::make_unique<DirectionalLight>(id, finalName, direction,
                                                    color, intensity);
    DirectionalLight* raw = light.get();
    lights_.push_back(std::move(light));
    return raw;
}

PointLight* LightCollection::addPoint(
    const std::string& name, const glm::vec3& position,
    const glm::vec3& color, float intensity, const glm::vec3& attenuation,
    float range) {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint32_t id = nextId_++;
    const std::string finalName =
        uniqueNameLocked(name.empty() ? "Point Light " + std::to_string(id)
                                     : name,
                         id);
    auto light = std::make_unique<PointLight>(id, finalName, position, color,
                                              intensity, attenuation, range);
    PointLight* raw = light.get();
    lights_.push_back(std::move(light));
    return raw;
}

Light* LightCollection::add(std::unique_ptr<Light> light) {
    if (!light) return nullptr;
    std::lock_guard<std::mutex> lock(mutex_);
    if (light->id() == 0) light->setId(nextId_);
    nextId_ = std::max(nextId_, light->id() + 1);
    Light* raw = light.get();
    lights_.push_back(std::move(light));
    return raw;
}

bool LightCollection::remove(uint32_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto it = lights_.begin(); it != lights_.end(); ++it) {
        if (*it && (*it)->id() == id) {
            lights_.erase(it);
            return true;
        }
    }
    return false;
}

Light* LightCollection::duplicate(uint32_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (!light || light->id() != id) continue;
        const uint32_t newId = nextId_++;
        std::unique_ptr<Light> copy = light->clone(newId);
        if (!copy) return nullptr;
        copy->setName(uniqueNameLocked(light->name() + " Copy", newId));
        Light* raw = copy.get();
        lights_.push_back(std::move(copy));
        return raw;
    }
    return nullptr;
}

void LightCollection::clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    lights_.clear();
    nextId_ = 1;
}

Light* LightCollection::find(uint32_t id) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light && light->id() == id) return light.get();
    }
    return nullptr;
}

const Light* LightCollection::find(uint32_t id) const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light && light->id() == id) return light.get();
    }
    return nullptr;
}

size_t LightCollection::size() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return lights_.size();
}

bool LightCollection::empty() const { return size() == 0; }

uint32_t LightCollection::nextId() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return nextId_;
}

DirectionalLight* LightCollection::firstDirectional() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light && light->type() == LightType::Directional) {
            return static_cast<DirectionalLight*>(light.get());
        }
    }
    return nullptr;
}

const DirectionalLight* LightCollection::firstDirectional() const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light && light->type() == LightType::Directional) {
            return static_cast<const DirectionalLight*>(light.get());
        }
    }
    return nullptr;
}

DirectionalLight* LightCollection::firstEnabledDirectional() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light && light->type() == LightType::Directional && light->enabled()) {
            return static_cast<DirectionalLight*>(light.get());
        }
    }
    return nullptr;
}

const DirectionalLight* LightCollection::firstEnabledDirectional() const {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light && light->type() == LightType::Directional && light->enabled()) {
            return static_cast<const DirectionalLight*>(light.get());
        }
    }
    return nullptr;
}

std::vector<Light*> LightCollection::all() {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<Light*> result;
    result.reserve(lights_.size());
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light) result.push_back(light.get());
    }
    return result;
}

std::vector<const Light*> LightCollection::all() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<const Light*> result;
    result.reserve(lights_.size());
    for (const std::unique_ptr<Light>& light : lights_) {
        if (light) result.push_back(light.get());
    }
    return result;
}

void LightCollection::save(std::ostream& out) const {
    std::lock_guard<std::mutex> lock(mutex_);
    writeU32(out, kLightCollectionFormatVersion);
    writeU32(out, static_cast<uint32_t>(lights_.size()));
    for (const std::unique_ptr<Light>& light : lights_) {
        if (!light) continue;
        writeU8(out, static_cast<uint8_t>(light->type()));
        writeU32(out, light->id());
        const std::string& name = light->name();
        writeU32(out, static_cast<uint32_t>(name.size()));
        if (!name.empty()) out.write(name.data(), name.size());
        writeU8(out, light->enabled() ? 1u : 0u);
        writeU8(out, light->castShadows() ? 1u : 0u);
        light->writeProperties(out);
    }
}

bool LightCollection::load(std::istream& in) {
    uint32_t version = 0;
    uint32_t count = 0;
    if (!readU32(in, version) || version != kLightCollectionFormatVersion) {
        std::cerr << "[LightCollection] unsupported light block version\n";
        return false;
    }
    if (!readU32(in, count) || count > kMaxSerializedLights) {
        std::cerr << "[LightCollection] invalid light count\n";
        return false;
    }

    std::vector<std::unique_ptr<Light>> parsed;
    parsed.reserve(count);
    uint32_t maxId = 0;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t typeValue = 0;
        uint32_t id = 0;
        uint32_t nameLength = 0;
        uint8_t enabled = 1;
        uint8_t castShadows = 1;
        if (!readU8(in, typeValue) || !readU32(in, id) ||
            !readU32(in, nameLength) || nameLength > kMaxLightNameLength) {
            std::cerr << "[LightCollection] truncated light header\n";
            return false;
        }
        std::string name(nameLength, '\0');
        if (nameLength > 0) in.read(name.data(), nameLength);
        if (!in || !readU8(in, enabled) || !readU8(in, castShadows)) {
            std::cerr << "[LightCollection] truncated light fields\n";
            return false;
        }
        if (typeValue >= static_cast<uint8_t>(LightType::Count)) {
            std::cerr << "[LightCollection] unknown light type "
                      << static_cast<uint32_t>(typeValue) << "\n";
            return false;
        }
        if (id == 0) {
            std::cerr << "[LightCollection] light id 0 is invalid\n";
            return false;
        }
        for (const std::unique_ptr<Light>& existing : parsed) {
            if (existing && existing->id() == id) {
                std::cerr << "[LightCollection] duplicate light id " << id
                          << "\n";
                return false;
            }
        }
        const LightType type = static_cast<LightType>(typeValue);
        std::unique_ptr<Light> light;
        switch (type) {
            case LightType::Directional:
                light = std::make_unique<DirectionalLight>(id, name);
                break;
            case LightType::Point:
                light = std::make_unique<PointLight>(id, name);
                break;
            default:
                return false;
        }
        if (!light || !light->readProperties(in)) {
            std::cerr << "[LightCollection] truncated light properties\n";
            return false;
        }
        light->setId(id);
        light->setName(name);
        light->setEnabled(enabled != 0);
        light->setCastShadows(castShadows != 0);
        maxId = std::max(maxId, id);
        parsed.push_back(std::move(light));
    }

    std::lock_guard<std::mutex> lock(mutex_);
    lights_ = std::move(parsed);
    nextId_ = maxId + 1;
    return true;
}

} // namespace lighting
