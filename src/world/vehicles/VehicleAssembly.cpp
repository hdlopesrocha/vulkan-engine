#include "src/world/vehicles/VehicleAssembly.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

namespace {

glm::mat4 composeLocal(const VehicleComponent& component) {
    glm::mat4 matrix(1.0f);
    matrix = glm::translate(matrix, component.position);
    matrix *= glm::mat4_cast(component.localRotation());
    matrix = glm::scale(matrix, component.scale);
    return matrix;
}

void rebuildIndexMap(const std::vector<VehicleComponent>& components,
                     std::map<std::string, size_t>& indexById) {
    indexById.clear();
    for (size_t i = 0; i < components.size(); ++i)
        indexById.emplace(components[i].id, i);
}

} // namespace

VehicleAssembly::VehicleAssembly() {
    configuration_.type = geojson::Value::Type::Object;
}

VehicleAssembly::VehicleAssembly(std::shared_ptr<const VehicleDocument> definition) {
    definition_ = std::move(definition);
    configuration_.type = geojson::Value::Type::Object;
    if (definition_) {
        definitionId_ = definition_->id;
        name_ = definition_->name;
        description_ = definition_->description;
        category_ = definition_->category;
        variant_ = definition_->variant;
        baseTemplate_ = definition_->baseTemplate;
        paintMaterial_ = definition_->paintMaterial;
        boundsMin_ = definition_->boundsMin;
        boundsLength_ = definition_->boundsLength;
        configuration_ = definition_->configuration;
        materials_ = definition_->materials;
        components_ = definition_->components;
    }
    rebuildIndexMap(components_, indexById_);
    cacheValid_ = false;
}

int VehicleAssembly::findComponentIndex(const std::string& componentId) const {
    auto it = indexById_.find(componentId);
    return it == indexById_.end() ? -1 : static_cast<int>(it->second);
}

const VehicleComponent* VehicleAssembly::component(size_t index) const {
    return index < components_.size() ? &components_[index] : nullptr;
}

VehicleComponent* VehicleAssembly::component(size_t index) {
    return index < components_.size() ? &components_[index] : nullptr;
}

const VehicleComponent* VehicleAssembly::componentById(
    const std::string& id) const {
    const int index = findComponentIndex(id);
    return index >= 0 ? component(static_cast<size_t>(index)) : nullptr;
}

const VehicleMaterial* VehicleAssembly::material(
    const std::string& materialName) const {
    for (const VehicleMaterial& entry : materials_)
        if (entry.name == materialName) return &entry;
    return nullptr;
}

VehicleMaterial* VehicleAssembly::material(const std::string& materialName) {
    for (VehicleMaterial& entry : materials_)
        if (entry.name == materialName) return &entry;
    return nullptr;
}

const VehicleMaterial* VehicleAssembly::materialAt(size_t index) const {
    return index < materials_.size() ? &materials_[index] : nullptr;
}

std::vector<int> VehicleAssembly::childIndices(int parentIndex) const {
    std::vector<int> result;
    const VehicleComponent* parentComponent =
        parentIndex >= 0 ? component(static_cast<size_t>(parentIndex)) : nullptr;
    const std::string parentId =
        parentIndex < 0 ? std::string()
                        : (parentComponent ? parentComponent->id : std::string());
    if (parentIndex >= 0 && !parentComponent) return result;
    for (size_t i = 0; i < components_.size(); ++i) {
        if (components_[i].parent == parentId)
            result.push_back(static_cast<int>(i));
    }
    return result;
}

std::vector<int> VehicleAssembly::rootIndices() const {
    return childIndices(-1);
}

void VehicleAssembly::ensureCache() const {
    if (cacheValid_ && worldCache_.size() == components_.size() &&
        visibleCache_.size() == components_.size())
        return;
    worldCache_.assign(components_.size(), glm::mat4(1.0f));
    visibleCache_.assign(components_.size(), false);
    std::vector<bool> resolved(components_.size(), false);
    auto resolveWorld = [&](auto&& self, size_t index) -> glm::mat4 {
        if (index >= components_.size()) return glm::mat4(1.0f);
        if (resolved[index]) return worldCache_[index];
        const VehicleComponent& c = components_[index];
        glm::mat4 parentWorld(1.0f);
        if (!c.parent.empty()) {
            auto it = indexById_.find(c.parent);
            if (it != indexById_.end() && it->second != index)
                parentWorld = self(self, it->second);
        }
        resolved[index] = true;
        worldCache_[index] = parentWorld * composeLocal(c);
        return worldCache_[index];
    };
    for (size_t i = 0; i < components_.size(); ++i)
        resolveWorld(resolveWorld, i);
    std::vector<bool> visibleResolved(components_.size(), false);
    auto resolveVisible = [&](auto&& self, size_t index) -> bool {
        if (index >= components_.size()) return false;
        if (visibleResolved[index]) return visibleCache_[index];
        const VehicleComponent& c = components_[index];
        bool parentVisible = true;
        if (!c.parent.empty()) {
            auto it = indexById_.find(c.parent);
            if (it != indexById_.end() && it->second != index)
                parentVisible = self(self, it->second);
        }
        visibleResolved[index] = true;
        visibleCache_[index] = c.visible && c.enabled && parentVisible;
        return visibleCache_[index];
    };
    for (size_t i = 0; i < components_.size(); ++i)
        resolveVisible(resolveVisible, i);
    cacheValid_ = true;
}

void VehicleAssembly::refreshCaches() const { ensureCache(); }

glm::mat4 VehicleAssembly::localMatrix(size_t index) const {
    if (index >= components_.size()) return glm::mat4(1.0f);
    return composeLocal(components_[index]);
}

glm::mat4 VehicleAssembly::worldMatrix(size_t index) const {
    ensureCache();
    if (index >= worldCache_.size()) return glm::mat4(1.0f);
    return worldCache_[index];
}

glm::vec3 VehicleAssembly::worldPosition(size_t index) const {
    return glm::vec3(worldMatrix(index)[3]);
}

glm::quat VehicleAssembly::worldRotation(size_t index) const {
    const glm::mat4 world = worldMatrix(index);
    glm::mat3 basis(world);
    const glm::vec3 scale = worldScale(index);
    basis[0] /= std::max(scale.x, 1.0e-6f);
    basis[1] /= std::max(scale.y, 1.0e-6f);
    basis[2] /= std::max(scale.z, 1.0e-6f);
    return glm::normalize(glm::quat_cast(basis));
}

glm::vec3 VehicleAssembly::worldScale(size_t index) const {
    const glm::mat4 world = worldMatrix(index);
    return glm::vec3(glm::length(glm::vec3(world[0])),
                     glm::length(glm::vec3(world[1])),
                     glm::length(glm::vec3(world[2])));
}

glm::vec3 VehicleAssembly::worldAnchor(size_t index,
                                      const std::string& anchor) const {
    if (index >= components_.size()) return glm::vec3(0.0f);
    const auto it = components_[index].anchors.find(anchor);
    const glm::vec3 local =
        it == components_[index].anchors.end() ? glm::vec3(0.0f) : it->second;
    return glm::vec3(worldMatrix(index) * glm::vec4(local, 1.0f));
}

bool VehicleAssembly::effectiveVisible(size_t index) const {
    ensureCache();
    return index < visibleCache_.size() ? visibleCache_[index] : false;
}

bool VehicleAssembly::effectiveVisible(const std::string& id) const {
    const int index = findComponentIndex(id);
    return index >= 0 && effectiveVisible(static_cast<size_t>(index));
}

size_t VehicleAssembly::visibleLeafCount() const {
    size_t count = 0;
    for (size_t i = 0; i < components_.size(); ++i)
        if (!components_[i].isGroup() && effectiveVisible(i)) ++count;
    return count;
}

bool VehicleAssembly::componentBounds(size_t index, float bias,
                                      BoundingSphere& out) const {
    if (index >= components_.size()) return false;
    const VehicleComponent& c = components_[index];
    if (c.isGroup()) {
        bool any = false;
        std::vector<glm::vec3> centers;
        std::vector<float> radii;
        for (int child : childIndices(static_cast<int>(index))) {
            BoundingSphere childSphere;
            if (!componentBounds(static_cast<size_t>(child), bias, childSphere))
                continue;
            centers.push_back(childSphere.center);
            radii.push_back(childSphere.radius);
            any = true;
        }
        if (!any) return false;
        glm::vec3 center(0.0f);
        for (const glm::vec3& p : centers) center += p;
        center /= static_cast<float>(centers.size());
        float radius = 0.0f;
        for (size_t i = 0; i < centers.size(); ++i)
            radius = std::max(radius,
                              glm::length(centers[i] - center) + radii[i]);
        out = BoundingSphere(center, radius);
        return true;
    }
    BoundingSphere localSphere;
    std::string error;
    if (!c.geometry.computeBounds(bias, localSphere, &error)) return false;
    const glm::mat4 world = worldMatrix(index);
    const glm::vec3 center = glm::vec3(world * glm::vec4(localSphere.center, 1.0f));
    const float maxScale =
        std::max(glm::length(glm::vec3(world[0])),
                 std::max(glm::length(glm::vec3(world[1])),
                          glm::length(glm::vec3(world[2]))));
    out = BoundingSphere(center, localSphere.radius * maxScale + bias);
    return true;
}

size_t VehicleAssembly::subtreeLeafCount(size_t index) const {
    if (index >= components_.size()) return 0;
    const VehicleComponent& c = components_[index];
    if (!c.isGroup()) return 1;
    size_t count = 0;
    for (int child : childIndices(static_cast<int>(index)))
        count += subtreeLeafCount(static_cast<size_t>(child));
    return count;
}

std::string VehicleAssembly::componentPath(size_t index) const {
    if (index >= components_.size()) return {};
    std::vector<std::string> names;
    size_t current = index;
    std::set<size_t> seen;
    while (current < components_.size() && seen.insert(current).second) {
        names.push_back(components_[current].name);
        const std::string& parentId = components_[current].parent;
        if (parentId.empty()) break;
        const int parent = findComponentIndex(parentId);
        if (parent < 0) break;
        current = static_cast<size_t>(parent);
    }
    std::reverse(names.begin(), names.end());
    std::string path;
    for (size_t i = 0; i < names.size(); ++i) {
        if (i) path += " / ";
        path += names[i];
    }
    return path;
}

bool VehicleAssembly::setVisible(size_t index, bool visible) {
    if (index >= components_.size()) return false;
    if (components_[index].visible == visible) return true;
    components_[index].visible = visible;
    ++revision_;
    cacheValid_ = false;
    return true;
}

bool VehicleAssembly::setEnabled(size_t index, bool enabled) {
    if (index >= components_.size()) return false;
    if (components_[index].enabled == enabled) return true;
    components_[index].enabled = enabled;
    ++revision_;
    cacheValid_ = false;
    return true;
}

bool VehicleAssembly::setPosition(size_t index, const glm::vec3& position) {
    if (index >= components_.size() ||
        !(std::isfinite(position.x) && std::isfinite(position.y) &&
          std::isfinite(position.z)))
        return false;
    components_[index].position = position;
    ++revision_;
    cacheValid_ = false;
    return true;
}

bool VehicleAssembly::setRotationDeg(size_t index,
                                     const glm::vec3& rotationDeg) {
    if (index >= components_.size() ||
        !(std::isfinite(rotationDeg.x) && std::isfinite(rotationDeg.y) &&
          std::isfinite(rotationDeg.z)))
        return false;
    components_[index].rotationDeg = rotationDeg;
    ++revision_;
    cacheValid_ = false;
    return true;
}

bool VehicleAssembly::setScale(size_t index, const glm::vec3& scale) {
    if (index >= components_.size() || scale.x <= 0.0f || scale.y <= 0.0f ||
        scale.z <= 0.0f ||
        !(std::isfinite(scale.x) && std::isfinite(scale.y) &&
          std::isfinite(scale.z)))
        return false;
    components_[index].scale = scale;
    ++revision_;
    cacheValid_ = false;
    return true;
}

bool VehicleAssembly::setMaterial(size_t index, const std::string& materialName) {
    if (index >= components_.size() || material(materialName) == nullptr)
        return false;
    components_[index].material = materialName;
    ++revision_;
    return true;
}

bool VehicleAssembly::setMaterialHsv(const std::string& materialName,
                                     const glm::vec3& hsv) {
    VehicleMaterial* entry = material(materialName);
    if (!entry || !(std::isfinite(hsv.x) && std::isfinite(hsv.y) &&
                    std::isfinite(hsv.z)))
        return false;
    entry->hsv = hsv;
    entry->albedo = vehicleHsvToLinearRgb(hsv);
    ++revision_;
    return true;
}

bool VehicleAssembly::setMaterialAppearance(
    const std::string& materialName, const glm::vec3& albedo, float roughness,
    float metallic, float clearcoat, float clearcoatRoughness,
    float transmission, float ior, float microVariation) {
    VehicleMaterial* entry = material(materialName);
    if (!entry) return false;
    auto finite = [](const glm::vec3& v) {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    };
    if (!finite(albedo) || albedo.x < 0.0f || albedo.x > 1.0f ||
        albedo.y < 0.0f || albedo.y > 1.0f || albedo.z < 0.0f ||
        albedo.z > 1.0f)
        return false;
    auto inRange = [](float v, float lo, float hi) {
        return std::isfinite(v) && v >= lo && v <= hi;
    };
    if (!inRange(roughness, 0.0f, 1.0f) || !inRange(metallic, 0.0f, 1.0f) ||
        !inRange(clearcoat, 0.0f, 1.0f) ||
        !inRange(clearcoatRoughness, 0.0f, 1.0f) ||
        !inRange(transmission, 0.0f, 1.0f) || !inRange(ior, 1.0f, 2.5f) ||
        !inRange(microVariation, 0.0f, 1.0f))
        return false;
    entry->albedo = albedo;
    entry->roughness = roughness;
    entry->metallic = metallic;
    entry->clearcoat = clearcoat;
    entry->clearcoatRoughness = clearcoatRoughness;
    entry->transmission = transmission;
    entry->ior = ior;
    entry->microVariation = microVariation;
    ++revision_;
    return true;
}

bool VehicleAssembly::setPaintHsv(const glm::vec3& hsv) {
    return setMaterialHsv(paintMaterial_, hsv);
}

void VehicleAssembly::setPaintMaterial(const std::string& materialName) {
    if (material(materialName) == nullptr) return;
    paintMaterial_ = materialName;
    ++revision_;
}

size_t VehicleAssembly::removeComponentsInSlot(const std::string& slot) {
    if (slot.empty()) return 0;
    size_t removed = 0;
    for (size_t i = components_.size(); i > 0; --i) {
        if (components_[i - 1].slot == slot) {
            components_.erase(components_.begin() +
                              static_cast<std::ptrdiff_t>(i - 1));
            ++removed;
        }
    }
    if (removed > 0) {
        rebuildIndexMap(components_, indexById_);
        ++revision_;
        cacheValid_ = false;
    }
    return removed;
}

void VehicleAssembly::appendComponents(std::vector<VehicleComponent> extra) {
    if (extra.empty()) return;
    for (VehicleComponent& component : extra)
        components_.push_back(std::move(component));
    rebuildIndexMap(components_, indexById_);
    ++revision_;
    cacheValid_ = false;
}

void VehicleAssembly::removeComponentById(const std::string& id) {
    const int index = findComponentIndex(id);
    if (index >= 0) removeComponentAt(static_cast<size_t>(index));
}

void VehicleAssembly::removeComponentAt(size_t index) {
    if (index >= components_.size()) return;
    const std::string removedId = components_[index].id;
    components_.erase(components_.begin() + static_cast<std::ptrdiff_t>(index));
    // Reparent children to the removed component's parent so subtrees keep a
    // coherent hierarchy.
    for (VehicleComponent& component : components_)
        if (component.parent == removedId)
            component.parent = "";
    rebuildIndexMap(components_, indexById_);
    ++revision_;
    cacheValid_ = false;
}

std::vector<bool> VehicleAssembly::captureVisibility() const {
    std::vector<bool> flags;
    flags.reserve(components_.size());
    for (const VehicleComponent& c : components_) flags.push_back(c.visible);
    return flags;
}

void VehicleAssembly::restoreVisibility(const std::vector<bool>& visibility) {
    if (visibility.size() != components_.size()) return;
    bool changed = false;
    for (size_t i = 0; i < components_.size(); ++i) {
        if (components_[i].visible != visibility[i]) {
            components_[i].visible = visibility[i];
            changed = true;
        }
    }
    if (changed) {
        ++revision_;
        cacheValid_ = false;
    }
}

std::vector<bool> VehicleAssembly::captureEnabled() const {
    std::vector<bool> flags;
    flags.reserve(components_.size());
    for (const VehicleComponent& c : components_) flags.push_back(c.enabled);
    return flags;
}

void VehicleAssembly::restoreEnabled(const std::vector<bool>& enabled) {
    if (enabled.size() != components_.size()) return;
    bool changed = false;
    for (size_t i = 0; i < components_.size(); ++i) {
        if (components_[i].enabled != enabled[i]) {
            components_[i].enabled = enabled[i];
            changed = true;
        }
    }
    if (changed) {
        ++revision_;
        cacheValid_ = false;
    }
}

bool VehicleAssembly::resetToDefinition() {
    if (!definition_) return false;
    *this = VehicleAssembly(definition_);
    ++revision_;
    return true;
}

bool VehicleAssembly::validate(std::string* error) const {
    VehicleDocument document = toDocument();
    return document.validate(error);
}

VehicleDocument VehicleAssembly::toDocument() const {
    VehicleDocument document;
    document.id = definitionId_;
    document.name = name_;
    document.description = description_;
    document.category = category_;
    document.variant = variant_;
    document.baseTemplate = baseTemplate_;
    document.boundsMin = boundsMin_;
    document.boundsLength = boundsLength_;
    document.paintMaterial = paintMaterial_;
    document.configuration = configuration_;
    document.materials = materials_;
    document.components = components_;
    document.sourcePath = definition_ ? definition_->sourcePath : std::string();
    document.builtIn = false;
    return document;
}
