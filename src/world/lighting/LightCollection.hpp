#pragma once

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/lighting/DirectionalLight.hpp"
#include "src/world/lighting/Light.hpp"
#include "src/world/lighting/LightType.hpp"
#include "src/world/lighting/PointLight.hpp"

namespace lighting {

// Per-scene light ownership. A LightCollection is a member of exactly one
// Scene; there is deliberately no global/app-level collection. The collection
// owns every Light instance, assigns stable ids and serializes the whole set.
//
// Threading: the widget/renderer run on the main thread; a scene file load runs
// on the content thread. Accessors that expose the live vector therefore guard
// it with a mutex, and load() swaps a fully parsed set in one step so a
// half-loaded configuration never reaches the renderer.
class LightCollection {
public:
    LightCollection() = default;
    ~LightCollection() = default;

    LightCollection(const LightCollection&) = delete;
    LightCollection& operator=(const LightCollection&) = delete;

    // Factory helpers. Ids/names are assigned by the collection.
    DirectionalLight* addDirectional(
        const std::string& name, const glm::vec3& direction,
        const glm::vec3& color = glm::vec3(1.0f), float intensity = 1.0f);
    PointLight* addPoint(
        const std::string& name, const glm::vec3& position,
        const glm::vec3& color = glm::vec3(1.0f), float intensity = 1.0f,
        const glm::vec3& attenuation = glm::vec3(1.0f, 0.09f, 0.032f),
        float range = 0.0f);

    // Adopts an already-built light (used by deserialization). A zero id gets
    // the next free one.
    Light* add(std::unique_ptr<Light> light);

    // Removes by id. Returns false when not found.
    bool remove(uint32_t id);
    // Deep-copies an existing light inside the same collection, with a fresh id
    // and a " Copy" name suffix. Returns nullptr when not found.
    Light* duplicate(uint32_t id);
    void clear();

    Light* find(uint32_t id);
    const Light* find(uint32_t id) const;

    size_t size() const;
    bool empty() const;
    uint32_t nextId() const;

    // First directional light regardless of enabled state (the weather target);
    // null when the scene has no directional light.
    DirectionalLight* firstDirectional();
    const DirectionalLight* firstDirectional() const;
    // First enabled directional (the primary used by sky/raster paths).
    DirectionalLight* firstEnabledDirectional();
    const DirectionalLight* firstEnabledDirectional() const;

    // Live pointers for the widget. The vector itself is copied; the Light
    // objects stay owned by this collection and are stable for their lifetime.
    std::vector<Light*> all();
    std::vector<const Light*> all() const;

    // Visits every light under the collection lock (renderer GPU packing).
    template <typename Fn>
    void forEach(Fn&& fn) const {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const std::unique_ptr<Light>& light : lights_) {
            if (light) fn(*light);
        }
    }

    // Resolves the first directional light while holding the collection lock,
    // so a concurrent scene-file load cannot destroy it between lookup and use.
    template <typename Fn>
    void withFirstDirectional(Fn&& fn) const {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const std::unique_ptr<Light>& light : lights_) {
            if (light && light->type() == LightType::Directional) {
                fn(*static_cast<const DirectionalLight*>(light.get()));
                return;
            }
        }
    }

    template <typename Fn>
    void withFirstDirectional(Fn&& fn) {
        std::lock_guard<std::mutex> lock(mutex_);
        for (const std::unique_ptr<Light>& light : lights_) {
            if (light && light->type() == LightType::Directional) {
                fn(*static_cast<DirectionalLight*>(light.get()));
                return;
            }
        }
    }

    // Binary persistence, used by LocalScene's scene bundle. The format is
    // self-describing (type + common fields + type properties) so unknown
    // future types are rejected without corrupting the current collection.
    void save(std::ostream& out) const;
    bool load(std::istream& in);

private:
    std::string uniqueNameLocked(const std::string& requested,
                                 uint32_t id) const;

    mutable std::mutex mutex_;
    std::vector<std::unique_ptr<Light>> lights_;
    uint32_t nextId_ = 1;
};

} // namespace lighting
