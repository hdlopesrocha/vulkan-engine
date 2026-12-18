#pragma once

#include <cstdint>
#include <iosfwd>
#include <memory>
#include <string>

#include "src/world/lighting/LightType.hpp"

namespace lighting {

// Common identity/state shared by every scene-owned light. A Light instance is
// owned by exactly one LightCollection (and therefore one scene); renderers and
// the Light widget borrow it and never copy the live object.
//
// Type-specific state lives in the derived class (DirectionalLight,
// PointLight). Adding a type means deriving here, adding a LightType id and
// teaching the widget/GPU packing about it; scene ownership and the collection
// do not change.
class Light {
public:
    Light(LightType type, uint32_t id, std::string name);
    virtual ~Light() = default;

    LightType type() const { return type_; }
    uint32_t id() const { return id_; }
    // Ids are assigned by the owning collection and never reused.
    void setId(uint32_t id) { id_ = id; }

    const std::string& name() const { return name_; }
    void setName(std::string name);

    bool enabled() const { return enabled_; }
    void setEnabled(bool value) { enabled_ = value; }

    // Per-light shadow opt-in. The global Settings::enableShadows gate remains
    // the master switch; this only lets an individual light skip its rays.
    bool castShadows() const { return castShadows_; }
    void setCastShadows(bool value) { castShadows_ = value; }

    // Deep copy with a new id. The name is copied unchanged; the collection's
    // duplicate() appends a copy suffix.
    virtual std::unique_ptr<Light> clone(uint32_t id) const = 0;

    // Serialization hooks called by LightCollection after the common header
    // (type, id, name, enabled, castShadows) has been written/read.
    virtual void writeProperties(std::ostream& out) const = 0;
    virtual bool readProperties(std::istream& in) = 0;

protected:
    Light(const Light&) = default;
    Light& operator=(const Light&) = default;

private:
    LightType type_;
    uint32_t id_ = 0;
    std::string name_;
    bool enabled_ = true;
    bool castShadows_ = true;
};

} // namespace lighting
