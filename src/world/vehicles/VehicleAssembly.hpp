#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/math/geometry/BoundingSphere.hpp"
#include "src/world/vehicles/VehicleDocument.hpp"

// Mutable runtime instance of one vehicle definition. Owns independent
// component/material state, evaluates the parent-child hierarchy with
// inherited transforms and effective visibility, and exposes the reading and
// editing API used by the Vehicle Lab controller, widget, stamper and tests.
// An instance never mutates its shared immutable definition.
class VehicleAssembly {
public:
    VehicleAssembly();
    explicit VehicleAssembly(std::shared_ptr<const VehicleDocument> definition);
    VehicleAssembly(const VehicleAssembly&) = default;
    VehicleAssembly& operator=(const VehicleAssembly&) = default;

    // Definition identity/configuration copied into the instance.
    const std::string& definitionId() const { return definitionId_; }
    const std::string& name() const { return name_; }
    const std::string& description() const { return description_; }
    const std::string& category() const { return category_; }
    const std::string& variant() const { return variant_; }
    const std::string& baseTemplate() const { return baseTemplate_; }
    const std::string& paintMaterial() const { return paintMaterial_; }
    const geojson::Value& configuration() const { return configuration_; }
    glm::vec3 boundsMin() const { return boundsMin_; }
    float boundsLength() const { return boundsLength_; }
    const std::shared_ptr<const VehicleDocument>& definition() const {
        return definition_;
    }
    bool hasDefinition() const { return static_cast<bool>(definition_); }

    void setName(const std::string& name) { name_ = name; }
    void setDescription(const std::string& description) {
        description_ = description;
    }
    void setVariant(const std::string& variant) { variant_ = variant; }
    void setPaintMaterial(const std::string& material);
    void setConfiguration(const geojson::Value& configuration) {
        configuration_ = configuration;
    }

    std::vector<VehicleComponent>& components() { return components_; }
    const std::vector<VehicleComponent>& components() const {
        return components_;
    }
    std::vector<VehicleMaterial>& materials() { return materials_; }
    const std::vector<VehicleMaterial>& materials() const { return materials_; }

    size_t componentCount() const { return components_.size(); }
    int findComponentIndex(const std::string& componentId) const;
    const VehicleComponent* component(size_t index) const;
    VehicleComponent* component(size_t index);
    const VehicleComponent* componentById(const std::string& id) const;
    const VehicleMaterial* material(const std::string& materialName) const;
    VehicleMaterial* material(const std::string& materialName);
    const VehicleMaterial* materialAt(size_t index) const;

    std::vector<int> childIndices(int parentIndex) const;
    std::vector<int> rootIndices() const;

    // Transform hierarchy. Rotation uses engine yaw/pitch/roll degrees.
    glm::mat4 localMatrix(size_t index) const;
    glm::mat4 worldMatrix(size_t index) const;
    glm::vec3 worldPosition(size_t index) const;
    glm::quat worldRotation(size_t index) const;
    glm::vec3 worldScale(size_t index) const;
    glm::vec3 worldAnchor(size_t index, const std::string& anchor) const;
    bool effectiveVisible(size_t index) const;
    bool effectiveVisible(const std::string& id) const;
    size_t visibleLeafCount() const;

    // Bounds in vehicle-local/world space (bias expands geometry spheres).
    bool componentBounds(size_t index, float bias, BoundingSphere& out) const;
    size_t subtreeLeafCount(size_t index) const;
    std::string componentPath(size_t index) const;

    // Editing API (all bump revision()).
    bool setVisible(size_t index, bool visible);
    bool setEnabled(size_t index, bool enabled);
    bool setPosition(size_t index, const glm::vec3& position);
    bool setRotationDeg(size_t index, const glm::vec3& rotationDeg);
    bool setScale(size_t index, const glm::vec3& scale);
    bool setMaterial(size_t index, const std::string& materialName);
    bool setMaterialHsv(const std::string& materialName, const glm::vec3& hsv);
    bool setMaterialAppearance(const std::string& materialName,
                               const glm::vec3& albedo, float roughness,
                               float metallic, float clearcoat,
                               float clearcoatRoughness, float transmission,
                               float ior, float microVariation);
    bool setPaintHsv(const glm::vec3& hsv);
    void notifyChanged() { ++revision_; cacheValid_ = false; }
    void setRevision(uint64_t revision) { revision_ = revision; }
    void refreshCaches() const;

    // Component library installation: removes every component whose slot
    // matches `slot` (if non-empty) and appends the supplied components,
    // remapping their parent references through `parentRemap`.
    size_t removeComponentsInSlot(const std::string& slot);
    void appendComponents(std::vector<VehicleComponent> extra);
    void removeComponentById(const std::string& id);
    void removeComponentAt(size_t index);

    // Visibility snapshot used by inspection modes to restore state.
    std::vector<bool> captureVisibility() const;
    void restoreVisibility(const std::vector<bool>& visibility);
    std::vector<bool> captureEnabled() const;
    void restoreEnabled(const std::vector<bool>& enabled);

    uint64_t revision() const { return revision_; }

    // Rebuilds components/materials from the shared definition, discarding
    // user instance edits.
    bool resetToDefinition();

    bool validate(std::string* error = nullptr) const;
    VehicleDocument toDocument() const;

private:
    void ensureCache() const;

    std::shared_ptr<const VehicleDocument> definition_;
    std::string definitionId_;
    std::string name_;
    std::string description_;
    std::string category_;
    std::string variant_;
    std::string baseTemplate_;
    std::string paintMaterial_;
    glm::vec3 boundsMin_{-3.0f, -2.0f, -3.0f};
    float boundsLength_ = 6.0f;
    geojson::Value configuration_;
    std::vector<VehicleMaterial> materials_;
    std::vector<VehicleComponent> components_;
    std::map<std::string, size_t> indexById_;
    mutable std::vector<glm::mat4> worldCache_;
    mutable std::vector<bool> visibleCache_;
    mutable bool cacheValid_ = false;
    uint64_t revision_ = 1;
};
