#include "src/app/controllers/VehicleLabController.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <future>
#include <limits>
#include <thread>
#include <set>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/math/geometry/Transformation.hpp"

namespace {

constexpr float kPi = 3.14159265358979323846f;

glm::vec3 normalizedAxis(const glm::vec3& axis) {
    const float length = glm::length(axis);
    return length > 1.0e-6f ? axis / length : glm::vec3(0.0f, 1.0f, 0.0f);
}

glm::vec3 eulerFromQuat(const glm::quat& q) {
    const glm::mat3 m = glm::mat3_cast(glm::normalize(q));
    // Inverse of Transformation::getRotation(): q = qy(yaw) * qx(pitch) * qz(roll).
    const float pitch = std::asin(std::clamp(-m[2][1], -1.0f, 1.0f));
    float yaw = 0.0f;
    float roll = 0.0f;
    if (std::fabs(m[2][1]) < 0.9999f) {
        yaw = std::atan2(m[2][0], m[2][2]);
        roll = std::atan2(m[0][1], m[1][1]);
    } else {
        yaw = std::atan2(-m[0][2], m[0][0]);
    }
    return glm::degrees(glm::vec3(yaw, pitch, roll));
}

bool hasTag(const VehicleComponent& component, const std::string& tag) {
    return std::find(component.tags.begin(), component.tags.end(), tag) !=
           component.tags.end();
}

std::string trim(const std::string& text) {
    size_t begin = 0;
    size_t end = text.size();
    while (begin < end &&
           std::isspace(static_cast<unsigned char>(text[begin])))
        ++begin;
    while (end > begin &&
           std::isspace(static_cast<unsigned char>(text[end - 1])))
        --end;
    return text.substr(begin, end - begin);
}

std::string normalizedName(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char c : text) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

bool parseFloat(const std::string& text, float& out) {
    const std::string value = trim(text);
    if (value.empty()) return false;
    char* end = nullptr;
    const float result = std::strtof(value.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(result)) return false;
    out = result;
    return true;
}

std::vector<std::string> splitChar(const std::string& text, char delimiter) {
    std::vector<std::string> out;
    size_t start = 0;
    while (start <= text.size()) {
        const size_t pos = text.find(delimiter, start);
        out.push_back(text.substr(
            start, pos == std::string::npos ? std::string::npos : pos - start));
        if (pos == std::string::npos) break;
        start = pos + 1;
    }
    return out;
}

bool parseFloatCsv(const std::string& text, std::vector<float>& out) {
    out.clear();
    for (const std::string& token : splitChar(text, ',')) {
        float value = 0.0f;
        if (!parseFloat(token, value)) return false;
        out.push_back(value);
    }
    return !out.empty();
}

bool extractSocket(const geojson::Value& config, const std::string& socket,
                   std::string& parent, glm::vec3& position) {
    const geojson::Value* sockets = VehicleCompatibility::findConfigValue(
        config, "sockets");
    if (!sockets || !sockets->isObject()) return false;
    const geojson::Value* node = documentJsonMember(*sockets, socket.c_str());
    if (!node || !node->isObject()) return false;
    parent.clear();
    documentJsonReadString(*node, "parent", parent);
    position = glm::vec3(0.0f);
    if (const geojson::Value* pos = documentJsonMember(*node, "position")) {
        if (!documentJsonReadVec3(pos, position)) return false;
    }
    return true;
}

} // namespace

VehicleLabController::VehicleLabController() = default;

void VehicleLabController::clear() {
    if (creatorFutureValid_) {
        try { (void)creatorFuture_.get(); } catch (...) {}
        creatorFutureValid_ = false;
    }
    creatorDesiredValid_ = false;
    creatorInFlightToken_ = 0;
    creatorDesiredToken_ = 0;
    creatorInstanceUid_ = 0;
    creatorStatus_ = CreatorStatus{};
    creatorHistoryMode_ = 0;
    instances_.clear();
    activeInstance_ = 0;
    selected_ = -1;
    inspectionMode_ = InspectionMode::Complete;
    configured_ = false;
    error_.clear();
    ++revision_;
}

bool VehicleLabController::reloadLibraries(std::string* error) {
    std::string libraryError;
    const bool vehiclesOk = vehicleLibrary_.loadDefault(&libraryError);
    std::string partError;
    const bool partsOk = partLibrary_.loadDefault(&partError);
    if (!vehiclesOk || !partsOk) {
        if (error)
            *error = !vehiclesOk ? libraryError : partError;
        error_ = !vehiclesOk ? libraryError : partError;
        return false;
    }
    return true;
}

bool VehicleLabController::configure(const geojson::Value& sceneConfiguration) {
    clear();
    if (!sceneConfiguration.isObject()) {
        error_ = "Vehicle Lab scene configuration must be an object";
        return false;
    }
    std::string libraryError;
    std::string partError;
    const bool vehiclesOk = vehicleLibrary_.loadDefault(&libraryError);
    const bool partsOk = partLibrary_.loadDefault(&partError);
    (void)partsOk; // part library is optional for viewing
    const geojson::Value* inlineVehicle =
        documentJsonMember(sceneConfiguration, "vehicle");
    const geojson::Value* libraryConfig =
        documentJsonMember(sceneConfiguration, "vehicleLibrary");
    if (!vehiclesOk && (!inlineVehicle ||
                        !inlineVehicle->isObject())) {
        error_ = libraryError;
        return false;
    }
    if (!inlineVehicle && (!libraryConfig || !libraryConfig->isObject())) {
        error_ = "scene configuration has neither vehicle nor vehicleLibrary";
        return false;
    }
    auto makeInline = [&](const geojson::Value& node,
                          std::shared_ptr<const VehicleDocument>& out) -> bool {
        VehicleDocument doc;
        std::string docError;
        if (!doc.deserialize(documentJsonString(node), &docError)) {
            error_ = "sceneConfiguration.vehicle: " + docError;
            return false;
        }
        doc.builtIn = false;
        out = std::make_shared<const VehicleDocument>(std::move(doc));
        return true;
    };
    if (inlineVehicle && inlineVehicle->isObject()) {
        std::shared_ptr<const VehicleDocument> definition;
        if (!makeInline(*inlineVehicle, definition)) return false;
        installInstance(definition, glm::vec3(0.0f), 0.0f, definition->name);
    } else {
        std::string requestedId;
        if (libraryConfig && libraryConfig->isObject())
            documentJsonReadString(*libraryConfig, "defaultVehicle", requestedId);
        std::shared_ptr<const VehicleDocument> definition;
        if (!requestedId.empty()) definition = vehicleLibrary_.find(requestedId);
        if (!definition) {
            const auto builtins = vehicleLibrary_.builtinDefinitions();
            if (!builtins.empty()) definition = builtins.front();
        }
        if (!definition) {
            error_ = "vehicle library contains no definitions";
            return false;
        }
        installInstance(definition, glm::vec3(0.0f), 0.0f, definition->name);
    }
    configured_ = true;
    error_.clear();
    ++revision_;
    return true;
}

void VehicleLabController::installInstance(
    std::shared_ptr<const VehicleDocument> definition,
    const glm::vec3& position, float yawDeg, const std::string& label) {
    Instance instance;
    instance.definition = std::move(definition);
    instance.assembly = VehicleAssembly(instance.definition);
    instance.placementPosition = position;
    instance.placementYawDeg = yawDeg;
    instance.label = label.empty() ? instance.assembly.name() : label;
    instance.uid = nextUid_++;
    instance.panelOpen.fill(0.0f);
    instance.panelTarget.fill(0.0f);
    instance.dirty = false;
    VehicleParametricRecipe recipe;
    if (VehicleParametricRecipe::fromConfiguration(
            instance.definition->configuration, recipe)) {
        instance.hasRecipe = true;
        instance.recipe = recipe;
        std::shared_ptr<const VehicleDocument> templateDoc;
        if (!instance.definition->baseTemplate.empty())
            templateDoc = vehicleLibrary_.find(instance.definition->baseTemplate);
        if (!templateDoc && instance.definition->builtIn)
            templateDoc = instance.definition;
        if (!templateDoc) templateDoc = instance.definition;
        instance.parametricTemplate = templateDoc;
    }
    captureBaseTransforms(instance);
    // Apply current inspection mode to a newly installed instance.
    if (inspectionMode_ != InspectionMode::Complete &&
        inspectionMode_ != InspectionMode::IsolateSelected) {
        instance.savedVisibility = instance.assembly.captureVisibility();
        instance.savedEnabled = instance.assembly.captureEnabled();
        instance.hasSavedVisibility = true;
        applyInspectionFilter(instance);
    }
    instances_.push_back(std::move(instance));
    if (instances_.size() == 1) activeInstance_ = 0;
    selectFirstLeaf();
}

void VehicleLabController::captureBaseTransforms(Instance& instance) {
    instance.baseTransforms = instance.assembly.components();
}

void VehicleLabController::applyInteraction(Instance& instance) {
    if (instance.baseTransforms.size() != instance.assembly.componentCount()) {
        captureBaseTransforms(instance);
    }
    constexpr float kPanelMaxAngle[] = {
        62.0f, 62.0f, 66.0f, 66.0f, 55.0f, 72.0f};
    const char* panelTags[] = {
        "panel:driver-door", "panel:passenger-door", "panel:rear-left-door",
        "panel:rear-right-door", "panel:bonnet", "panel:boot"};
    for (size_t i = 0; i < instance.baseTransforms.size(); ++i) {
        const VehicleComponent& base = instance.baseTransforms[i];
        VehicleComponent* live = instance.assembly.component(i);
        if (!live) continue;
        glm::mat4 local = glm::translate(glm::mat4(1.0f), base.position);
        local *= glm::mat4_cast(base.localRotation());
        local = glm::scale(local, base.scale);
        const glm::vec3 pivot = base.pivot;
        auto rotateAboutPivot = [&](const glm::vec3& axis, float angleDeg) {
            if (std::fabs(angleDeg) < 1.0e-5f) return;
            glm::mat4 m(1.0f);
            m = glm::translate(m, pivot);
            m = glm::rotate(m, glm::radians(angleDeg), normalizedAxis(axis));
            m = glm::translate(m, -pivot);
            local = local * m;
        };
        for (size_t panel = 0; panel < static_cast<size_t>(OpenablePanel::Count);
             ++panel) {
            if (!hasTag(base, panelTags[panel])) continue;
            rotateAboutPivot(base.pivotAxis,
                             instance.panelOpen[panel] * kPanelMaxAngle[panel]);
        }
        if (hasTag(base, "wheel-spin")) {
            rotateAboutPivot(base.pivotAxis, instance.wheelRotationDeg);
        }
        if (hasTag(base, "steer-corner")) {
            rotateAboutPivot(base.pivotAxis, instance.steerDeg);
        }
        if (hasTag(base, "steering-wheel")) {
            rotateAboutPivot(base.pivotAxis, steeringWheelDeg());
        }
        // Decompose the resulting local matrix back into position/euler/scale.
        live->position = glm::vec3(local[3]);
        glm::vec3 newScale(glm::length(glm::vec3(local[0])),
                           glm::length(glm::vec3(local[1])),
                           glm::length(glm::vec3(local[2])));
        // Preserve the authored scale signs/magnitudes (interactions only
        // rotate). Rotation matrices carry unit columns before scale.
        live->scale = base.scale;
        glm::mat3 rot(local);
        if (newScale.x > 1.0e-6f) rot[0] /= newScale.x;
        if (newScale.y > 1.0e-6f) rot[1] /= newScale.y;
        if (newScale.z > 1.0e-6f) rot[2] /= newScale.z;
        if (glm::determinant(rot) < 0.0f) rot[0] = -rot[0];
        const glm::quat q = glm::normalize(glm::quat_cast(rot));
        live->rotationDeg = eulerFromQuat(q);
    }
    instance.assembly.notifyChanged();
}

const VehicleLabController::Instance* VehicleLabController::instance(
    size_t index) const {
    return index < instances_.size() ? &instances_[index] : nullptr;
}

VehicleLabController::Instance* VehicleLabController::instance(size_t index) {
    return index < instances_.size() ? &instances_[index] : nullptr;
}

const VehicleLabController::Instance* VehicleLabController::activeInstance() const {
    return instance(activeInstance_);
}

VehicleLabController::Instance* VehicleLabController::activeInstance() {
    return instance(activeInstance_);
}

bool VehicleLabController::setActiveInstance(size_t index) {
    if (index >= instances_.size()) return false;
    activeInstance_ = index;
    selectFirstLeaf();
    ++revision_;
    return true;
}

VehicleAssembly* VehicleLabController::activeAssembly() {
    Instance* active = activeInstance();
    return active ? &active->assembly : nullptr;
}

const VehicleAssembly* VehicleLabController::activeAssembly() const {
    const Instance* active = activeInstance();
    return active ? &active->assembly : nullptr;
}

void VehicleLabController::selectFirstLeaf() {
    selected_ = -1;
    Instance* active = activeInstance();
    if (!active) return;
    for (size_t i = 0; i < active->assembly.componentCount(); ++i) {
        const VehicleComponent* component = active->assembly.component(i);
        if (component && !component->isGroup()) {
            selected_ = static_cast<int>(i);
            break;
        }
    }
}

bool VehicleLabController::addInstanceFromLibrary(
    const std::string& vehicleId, const glm::vec3& placementPosition,
    float placementYawDeg, std::string* error) {
    auto definition = vehicleLibrary_.find(vehicleId);
    if (!definition) {
        if (error) *error = "vehicle not found: " + vehicleId;
        return false;
    }
    installInstance(definition, placementPosition, placementYawDeg,
                    definition->name);
    activeInstance_ = instances_.size() - 1;
    ++revision_;
    return true;
}

bool VehicleLabController::loadVehicleIntoActive(const std::string& vehicleId,
                                                 std::string* error) {
    auto definition = vehicleLibrary_.find(vehicleId);
    if (!definition) {
        if (error) *error = "vehicle not found: " + vehicleId;
        return false;
    }
    if (instances_.empty()) {
        installInstance(definition, glm::vec3(0.0f), 0.0f, definition->name);
        activeInstance_ = 0;
    } else {
        Instance& active = instances_[activeInstance_];
        active.definition = definition;
        active.assembly = VehicleAssembly(definition);
        active.label = definition->name;
        active.savedVisibility.clear();
        active.savedEnabled.clear();
        active.hasSavedVisibility = false;
        active.panelOpen.fill(0.0f);
        active.panelTarget.fill(0.0f);
        active.wheelRotationDeg = 0.0f;
        active.steerDeg = 0.0f;
        active.dirty = false;
        active.undoStack.clear();
        active.redoStack.clear();
        active.incompatibilities.clear();
        active.hasRecipe = false;
        active.parametricTemplate.reset();
        VehicleParametricRecipe recipe;
        if (VehicleParametricRecipe::fromConfiguration(
                definition->configuration, recipe)) {
            active.hasRecipe = true;
            active.recipe = recipe;
            std::shared_ptr<const VehicleDocument> templateDoc;
            if (!definition->baseTemplate.empty())
                templateDoc = vehicleLibrary_.find(definition->baseTemplate);
            if (!templateDoc && definition->builtIn) templateDoc = definition;
            if (!templateDoc) templateDoc = definition;
            active.parametricTemplate = templateDoc;
        }
        captureBaseTransforms(active);
        if (inspectionMode_ != InspectionMode::Complete) {
            active.savedVisibility = active.assembly.captureVisibility();
            active.savedEnabled = active.assembly.captureEnabled();
            active.hasSavedVisibility = true;
            applyInspectionFilter(active);
        }
    }
    selectFirstLeaf();
    ++revision_;
    return true;
}

bool VehicleLabController::removeActiveInstance() {
    if (instances_.empty()) return false;
    instances_.erase(instances_.begin() +
                     static_cast<std::ptrdiff_t>(activeInstance_));
    if (instances_.empty())
        activeInstance_ = 0;
    else if (activeInstance_ >= instances_.size())
        activeInstance_ = instances_.size() - 1;
    selectFirstLeaf();
    ++revision_;
    return true;
}

bool VehicleLabController::setActivePlacement(const glm::vec3& position,
                                              float yawDeg) {
    Instance* active = activeInstance();
    if (!active) return false;
    active->placementPosition = position;
    active->placementYawDeg = yawDeg;
    ++revision_;
    return true;
}

void VehicleLabController::select(int componentIndex) {
    Instance* active = activeInstance();
    if (!active || componentIndex < -1 ||
        componentIndex >= static_cast<int>(active->assembly.componentCount()))
        return;
    selected_ = componentIndex;
    ++revision_;
}

bool VehicleLabController::setVisible(size_t index, bool visible) {
    Instance* active = activeInstance();
    if (!active || index >= active->assembly.componentCount()) return false;
    ensureSavedVisibility(*active);
    if (!active->savedVisibility.empty() &&
        index < active->savedVisibility.size())
        active->savedVisibility[index] = visible;
    bool result = active->assembly.setVisible(index, visible);
    if (inspectionMode_ != InspectionMode::Complete) {
        applyInspectionFilter(*active);
    }
    if (result) ++revision_;
    return result;
}

bool VehicleLabController::setEnabled(size_t index, bool enabled) {
    Instance* active = activeInstance();
    if (!active || index >= active->assembly.componentCount()) return false;
    ensureSavedVisibility(*active);
    if (index < active->savedEnabled.size())
        active->savedEnabled[index] = enabled;
    const bool result = active->assembly.setEnabled(index, enabled);
    if (result) ++revision_;
    return result;
}

bool VehicleLabController::setPosition(size_t index, const glm::vec3& position) {
    Instance* active = activeInstance();
    if (!active || index >= active->assembly.componentCount()) return false;
    if (index < active->baseTransforms.size())
        active->baseTransforms[index].position = position;
    applyInteraction(*active);
    ++revision_;
    return true;
}

bool VehicleLabController::setRotationDeg(size_t index,
                                          const glm::vec3& rotationDeg) {
    Instance* active = activeInstance();
    if (!active || index >= active->assembly.componentCount()) return false;
    if (index < active->baseTransforms.size())
        active->baseTransforms[index].rotationDeg = rotationDeg;
    applyInteraction(*active);
    ++revision_;
    return true;
}

bool VehicleLabController::setScale(size_t index, const glm::vec3& scale) {
    Instance* active = activeInstance();
    if (!active || index >= active->assembly.componentCount() ||
        scale.x <= 0.0f || scale.y <= 0.0f || scale.z <= 0.0f)
        return false;
    if (index < active->baseTransforms.size())
        active->baseTransforms[index].scale = scale;
    applyInteraction(*active);
    ++revision_;
    return true;
}

bool VehicleLabController::setMaterial(size_t index,
                                       const std::string& materialName) {
    Instance* active = activeInstance();
    if (!active) return false;
    const bool result = active->assembly.setMaterial(index, materialName);
    if (result) { active->dirty = true; ++revision_; }
    return result;
}

bool VehicleLabController::setPaintHsv(const glm::vec3& hsv) {
    Instance* active = activeInstance();
    if (!active) return false;
    const bool result = active->assembly.setPaintHsv(hsv);
    if (result) { active->dirty = true; ++revision_; }
    return result;
}

bool VehicleLabController::setPaintBase(int base) {
    Instance* active = activeInstance();
    if (!active) return false;
    VehicleMaterial* paint =
        active->assembly.material(active->assembly.paintMaterial());
    if (!paint || base < 0 || base > 112) return false;
    paint->procedural = true;
    paint->base = base;
    active->assembly.notifyChanged();
    ++revision_;
    return true;
}

bool VehicleLabController::setMaterialHsv(const std::string& materialName,
                                          const glm::vec3& hsv) {
    Instance* active = activeInstance();
    if (!active) return false;
    const bool result = active->assembly.setMaterialHsv(materialName, hsv);
    if (result) ++revision_;
    return result;
}

bool VehicleLabController::setPaintColor(const glm::vec3& albedo) {
    Instance* active = activeInstance();
    if (!active) return false;
    VehicleMaterial* paint =
        active->assembly.material(active->assembly.paintMaterial());
    if (!paint) return false;
    const bool result = active->assembly.setMaterialAppearance(
        paint->name, albedo, paint->roughness, paint->metallic,
        paint->clearcoat, paint->clearcoatRoughness, paint->transmission,
        paint->ior, paint->microVariation);
    if (result) {
        active->dirty = true;
        ++revision_;
    }
    return result;
}

bool VehicleLabController::setPaintPbr(float roughness, float metallic,
                                       float clearcoat,
                                       float clearcoatRoughness) {
    Instance* active = activeInstance();
    if (!active) return false;
    VehicleMaterial* paint =
        active->assembly.material(active->assembly.paintMaterial());
    if (!paint) return false;
    const bool result = active->assembly.setMaterialAppearance(
        paint->name, paint->albedo, roughness, metallic, clearcoat,
        clearcoatRoughness, paint->transmission, paint->ior,
        paint->microVariation);
    if (result) {
        active->dirty = true;
        ++revision_;
    }
    return result;
}

bool VehicleLabController::setMaterialAppearance(
    const std::string& materialName, const glm::vec3& albedo, float roughness,
    float metallic, float clearcoat, float clearcoatRoughness,
    float transmission, float ior, float microVariation) {
    Instance* active = activeInstance();
    if (!active) return false;
    const bool result = active->assembly.setMaterialAppearance(
        materialName, albedo, roughness, metallic, clearcoat,
        clearcoatRoughness, transmission, ior, microVariation);
    if (result) {
        active->dirty = true;
        ++revision_;
    }
    return result;
}

bool VehicleLabController::isActiveDirty() const {
    const Instance* active = activeInstance();
    return active && active->dirty;
}

bool VehicleLabController::isActiveBuiltIn() const {
    const Instance* active = activeInstance();
    return active && active->definition && active->definition->builtIn;
}

void VehicleLabController::markActiveDirty() {
    Instance* active = activeInstance();
    if (active) active->dirty = true;
}

bool VehicleLabController::componentBounds(size_t index, glm::vec3& center,
                                           float& radius) const {
    const Instance* active = activeInstance();
    if (!active) return false;
    BoundingSphere sphere;
    if (!active->assembly.componentBounds(index, 0.02f, sphere)) return false;
    center = sphere.center;
    radius = sphere.radius;
    return true;
}

bool VehicleLabController::vehicleBounds(glm::vec3& center,
                                         float& radius) const {
    const Instance* active = activeInstance();
    if (!active) return false;
    std::vector<glm::vec3> centers;
    std::vector<float> radii;
    for (const int root : active->assembly.rootIndices()) {
        BoundingSphere sphere;
        if (!active->assembly.componentBounds(static_cast<size_t>(root), 0.02f,
                                              sphere))
            continue;
        centers.push_back(sphere.center);
        radii.push_back(sphere.radius);
    }
    if (centers.empty()) return false;
    center = glm::vec3(0.0f);
    for (const glm::vec3& p : centers) center += p;
    center /= static_cast<float>(centers.size());
    radius = 0.0f;
    for (size_t i = 0; i < centers.size(); ++i)
        radius = std::max(radius, glm::length(centers[i] - center) + radii[i]);
    return radius > 1.0e-4f;
}

bool VehicleLabController::focusBounds(glm::vec3& center, float& radius) const {
    Instance* active = const_cast<VehicleLabController*>(this)->activeInstance();
    if (active && selected_ >= 0 &&
        selected_ < static_cast<int>(active->assembly.componentCount())) {
        BoundingSphere sphere;
        if (active->assembly.componentBounds(static_cast<size_t>(selected_), 0.02f,
                                             sphere)) {
            center = sphere.center;
            radius = sphere.radius;
            return true;
        }
    }
    return vehicleBounds(center, radius);
}

void VehicleLabController::ensureSavedVisibility(Instance& instance) {
    if (instance.hasSavedVisibility) return;
    instance.savedVisibility = instance.assembly.captureVisibility();
    instance.savedEnabled = instance.assembly.captureEnabled();
    instance.hasSavedVisibility = true;
}

bool VehicleLabController::isInSelectedSubtree(const VehicleAssembly& assembly,
                                               size_t index) const {
    if (selected_ < 0) return false;
    int current = static_cast<int>(index);
    std::set<int> seen;
    while (current >= 0 && current < static_cast<int>(assembly.componentCount())) {
        if (current == selected_) return true;
        if (!seen.insert(current).second) break;
        const VehicleComponent* component =
            assembly.component(static_cast<size_t>(current));
        if (!component || component->parent.empty()) break;
        current = assembly.findComponentIndex(component->parent);
    }
    return false;
}

bool VehicleLabController::categoryAllowed(InspectionMode mode,
                                           VehicleComponentCategory category,
                                           bool isSelectedSubtree) const {
    switch (mode) {
        case InspectionMode::Complete: return true;
        case InspectionMode::Exterior:
            return category == VehicleComponentCategory::Exterior ||
                   category == VehicleComponentCategory::Wheels ||
                   category == VehicleComponentCategory::Braking;
        case InspectionMode::Chassis:
            return category == VehicleComponentCategory::Chassis;
        case InspectionMode::WheelsBrakes:
            return category == VehicleComponentCategory::Wheels ||
                   category == VehicleComponentCategory::Braking ||
                   category == VehicleComponentCategory::Suspension;
        case InspectionMode::Suspension:
            return category == VehicleComponentCategory::Suspension ||
                   category == VehicleComponentCategory::Wheels ||
                   category == VehicleComponentCategory::Braking;
        case InspectionMode::Steering:
            return category == VehicleComponentCategory::Steering ||
                   category == VehicleComponentCategory::Suspension ||
                   category == VehicleComponentCategory::Wheels ||
                   category == VehicleComponentCategory::Braking;
        case InspectionMode::Drivetrain:
            return category == VehicleComponentCategory::Drivetrain ||
                   category == VehicleComponentCategory::Transmission ||
                   category == VehicleComponentCategory::Wheels ||
                   category == VehicleComponentCategory::Braking;
        case InspectionMode::Transmission:
            return category == VehicleComponentCategory::Transmission ||
                   category == VehicleComponentCategory::Drivetrain;
        case InspectionMode::EngineBay:
            return category == VehicleComponentCategory::Engine ||
                   category == VehicleComponentCategory::Cooling ||
                   category == VehicleComponentCategory::FuelAir;
        case InspectionMode::Interior:
            return category == VehicleComponentCategory::Interior ||
                   category == VehicleComponentCategory::Safety;
        case InspectionMode::Exhaust:
            return category == VehicleComponentCategory::Exhaust;
        case InspectionMode::IsolateSelected: return isSelectedSubtree;
        case InspectionMode::Count: return true;
    }
    return true;
}

void VehicleLabController::applyInspectionFilter(Instance& instance) {
    if (!instance.hasSavedVisibility) {
        ensureSavedVisibility(instance);
    }
    instance.assembly.restoreVisibility(instance.savedVisibility);
    instance.assembly.restoreEnabled(instance.savedEnabled);
    if (inspectionMode_ == InspectionMode::Complete) return;
    auto cabinContext = [](const VehicleComponent& component) {
        const std::string& id = component.id;
        if (component.material == "glass.tinted") return true;
        if (id.find("windshield") != std::string::npos ||
            id.find("window") != std::string::npos ||
            id.find("roof") != std::string::npos ||
            (id.find("door.") != std::string::npos &&
             id.find(".skin") != std::string::npos))
            return true;
        return false;
    };
    auto engineContext = [](const VehicleComponent& component) {
        const std::string& id = component.id;
        return id == "exterior.front-bumper" ||
               id == "exterior.grille" ||
               id.find("headlight") != std::string::npos ||
               id.find("grille") != std::string::npos;
    };
    for (size_t i = 0; i < instance.assembly.componentCount(); ++i) {
        VehicleComponent* component = instance.assembly.component(i);
        if (!component || component->isGroup()) continue;
        const bool selectedSubtree =
            inspectionMode_ == InspectionMode::IsolateSelected &&
            isInSelectedSubtree(instance.assembly, i);
        bool allowed = categoryAllowed(inspectionMode_, component->category,
                                       selectedSubtree);
        if (!allowed && inspectionMode_ == InspectionMode::Interior &&
            component->category == VehicleComponentCategory::Exterior &&
            cabinContext(*component))
            allowed = true;
        if (!allowed && inspectionMode_ == InspectionMode::EngineBay &&
            component->category == VehicleComponentCategory::Exterior &&
            engineContext(*component))
            allowed = true;
        if (!allowed) instance.assembly.setVisible(i, false);
    }
    instance.assembly.refreshCaches();
}

void VehicleLabController::setInspectionMode(InspectionMode mode) {
    Instance* active = activeInstance();
    if (!active) {
        inspectionMode_ = mode;
        return;
    }
    ensureSavedVisibility(*active);
    if (inspectionMode_ == InspectionMode::Complete &&
        mode != InspectionMode::Complete) {
        active->savedVisibility = active->assembly.captureVisibility();
        active->savedEnabled = active->assembly.captureEnabled();
        active->hasSavedVisibility = true;
    }
    inspectionMode_ = mode;
    applyInspectionFilter(*active);
    ++revision_;
}

void VehicleLabController::restoreCompleteVehicle() {
    inspectionMode_ = InspectionMode::Complete;
    Instance* active = activeInstance();
    if (active) {
        ensureSavedVisibility(*active);
        active->assembly.restoreVisibility(active->savedVisibility);
        active->assembly.restoreEnabled(active->savedEnabled);
        active->assembly.refreshCaches();
        resetInteractions();
    }
    ++revision_;
}

bool VehicleLabController::resetActiveToDefinition() {
    Instance* active = activeInstance();
    if (!active || !active->assembly.resetToDefinition()) return false;
    active->label = active->assembly.name();
    active->savedVisibility.clear();
    active->savedEnabled.clear();
    active->hasSavedVisibility = false;
    active->panelOpen.fill(0.0f);
    active->panelTarget.fill(0.0f);
    active->wheelRotationDeg = 0.0f;
    active->steerDeg = 0.0f;
    active->dirty = false;
    captureBaseTransforms(*active);
    selectFirstLeaf();
    if (inspectionMode_ != InspectionMode::Complete) {
        ensureSavedVisibility(*active);
        applyInspectionFilter(*active);
    }
    ++revision_;
    return true;
}

const char* VehicleLabController::inspectionModeName(InspectionMode mode) {
    switch (mode) {
        case InspectionMode::Complete: return "Complete Vehicle";
        case InspectionMode::Exterior: return "Exterior";
        case InspectionMode::Chassis: return "Chassis";
        case InspectionMode::WheelsBrakes: return "Wheels & Brakes";
        case InspectionMode::Suspension: return "Suspension";
        case InspectionMode::Steering: return "Steering";
        case InspectionMode::Drivetrain: return "Drivetrain";
        case InspectionMode::Transmission: return "Transmission";
        case InspectionMode::EngineBay: return "Engine Compartment";
        case InspectionMode::Interior: return "Interior";
        case InspectionMode::Exhaust: return "Exhaust";
        case InspectionMode::IsolateSelected: return "Isolate Selected";
        case InspectionMode::Count: break;
    }
    return "Complete Vehicle";
}

bool VehicleLabController::inspectionModeFromName(const std::string& name,
                                                  InspectionMode& out) {
    const std::string key = normalizedName(name);
    if (key.empty()) return false;
    for (int i = 0; i < static_cast<int>(InspectionMode::Count); ++i) {
        const auto mode = static_cast<InspectionMode>(i);
        if (key == normalizedName(inspectionModeName(mode)) ||
            key == std::to_string(i)) {
            out = mode;
            return true;
        }
    }
    if (key == "completevehicle" || key == "all" || key == "full") {
        out = InspectionMode::Complete;
        return true;
    }
    if (key == "engine" || key == "enginecompartment" || key == "enginebay") {
        out = InspectionMode::EngineBay;
        return true;
    }
    if (key == "wheels" || key == "wheelsandbrakes" || key == "brakes") {
        out = InspectionMode::WheelsBrakes;
        return true;
    }
    if (key == "isolate" || key == "isolateselected") {
        out = InspectionMode::IsolateSelected;
        return true;
    }
    return false;
}

bool VehicleLabController::openablePanelFromName(const std::string& name,
                                                 OpenablePanel& out) {
    const std::string key = normalizedName(name);
    if (key.empty()) return false;
    if (key == "driverdoor" || key == "frontleftdoor" || key == "0") {
        out = OpenablePanel::DriverDoor;
        return true;
    }
    if (key == "passengerdoor" || key == "frontrightdoor" || key == "1") {
        out = OpenablePanel::PassengerDoor;
        return true;
    }
    if (key == "rearleftdoor" || key == "2") {
        out = OpenablePanel::RearLeftDoor;
        return true;
    }
    if (key == "rearrightdoor" || key == "3") {
        out = OpenablePanel::RearRightDoor;
        return true;
    }
    if (key == "bonnet" || key == "hood" || key == "4") {
        out = OpenablePanel::Bonnet;
        return true;
    }
    if (key == "boot" || key == "bootlid" || key == "tailgate" ||
        key == "trunk" || key == "5") {
        out = OpenablePanel::BootLid;
        return true;
    }
    return false;
}

bool VehicleLabController::setPanelTarget(OpenablePanel panel, bool open) {
    Instance* active = activeInstance();
    if (!active || panel == OpenablePanel::Count) return false;
    active->panelTarget[static_cast<size_t>(panel)] = open ? 1.0f : 0.0f;
    return true;
}

bool VehicleLabController::togglePanel(OpenablePanel panel) {
    if (panel == OpenablePanel::Count) return false;
    return setPanelTarget(panel, !panelTarget(panel));
}

bool VehicleLabController::setPanelOpenImmediate(OpenablePanel panel,
                                                 float amount) {
    Instance* active = activeInstance();
    if (!active || panel == OpenablePanel::Count) return false;
    const float clamped = std::clamp(amount, 0.0f, 1.0f);
    const size_t index = static_cast<size_t>(panel);
    active->panelOpen[index] = clamped;
    active->panelTarget[index] = clamped >= 0.5f ? 1.0f : 0.0f;
    applyInteraction(*active);
    ++revision_;
    return true;
}

float VehicleLabController::panelOpen(OpenablePanel panel) const {
    const Instance* active = activeInstance();
    if (!active || panel == OpenablePanel::Count) return 0.0f;
    return active->panelOpen[static_cast<size_t>(panel)];
}

bool VehicleLabController::panelTarget(OpenablePanel panel) const {
    const Instance* active = activeInstance();
    if (!active || panel == OpenablePanel::Count) return false;
    return active->panelTarget[static_cast<size_t>(panel)] >= 0.5f;
}

const char* VehicleLabController::panelName(OpenablePanel panel) {
    switch (panel) {
        case OpenablePanel::DriverDoor: return "Driver Door";
        case OpenablePanel::PassengerDoor: return "Passenger Door";
        case OpenablePanel::RearLeftDoor: return "Rear Left Door";
        case OpenablePanel::RearRightDoor: return "Rear Right Door";
        case OpenablePanel::Bonnet: return "Bonnet";
        case OpenablePanel::BootLid: return "Boot Lid";
        case OpenablePanel::Count: break;
    }
    return "Panel";
}

void VehicleLabController::setWheelRotationDeg(float degrees) {
    Instance* active = activeInstance();
    if (!active) return;
    if (!std::isfinite(degrees)) degrees = 0.0f;
    active->wheelRotationDeg = std::fmod(degrees, 360.0f);
    applyInteraction(*active);
    ++revision_;
}

void VehicleLabController::rotateWheels(float deltaDegrees) {
    Instance* active = activeInstance();
    if (!active) return;
    setWheelRotationDeg(active->wheelRotationDeg + deltaDegrees);
}

float VehicleLabController::wheelRotationDeg() const {
    const Instance* active = activeInstance();
    return active ? active->wheelRotationDeg : 0.0f;
}

void VehicleLabController::setSteerDeg(float degrees) {
    Instance* active = activeInstance();
    if (!active) return;
    if (!std::isfinite(degrees)) degrees = 0.0f;
    active->steerDeg = std::clamp(degrees, -35.0f, 35.0f);
    applyInteraction(*active);
    ++revision_;
}

float VehicleLabController::steerDeg() const {
    const Instance* active = activeInstance();
    return active ? active->steerDeg : 0.0f;
}

float VehicleLabController::steeringWheelDeg() const {
    // Steering wheel rotates opposite to the road-wheel steering angle with a
    // 12:1 visual ratio (30 deg road steer -> 360 deg rim rotation).
    return -steerDeg() * 12.0f;
}

bool VehicleLabController::update(float deltaTimeSeconds) {
    Instance* active = activeInstance();
    if (!active) return false;
    const float dt = std::max(deltaTimeSeconds, 0.0f);
    bool changed = false;
    for (size_t i = 0; i < active->panelOpen.size(); ++i) {
        const float current = active->panelOpen[i];
        const float target = active->panelTarget[i];
        if (std::fabs(target - current) < 1.0e-4f) continue;
        const float step = std::max(dt * 1.6f, 1.0e-4f);
        active->panelOpen[i] = current < target
                                   ? std::min(target, current + step)
                                   : std::max(target, current - step);
        changed = true;
    }
    if (changed) {
        applyInteraction(*active);
        ++revision_;
    }
    pollCreatorJob();
    return changed;
}

void VehicleLabController::resetInteractions() {
    Instance* active = activeInstance();
    if (!active) return;
    bool changed = false;
    for (size_t i = 0; i < active->panelOpen.size(); ++i) {
        if (active->panelOpen[i] != 0.0f || active->panelTarget[i] != 0.0f) {
            changed = true;
            active->panelOpen[i] = 0.0f;
            active->panelTarget[i] = 0.0f;
        }
    }
    if (active->wheelRotationDeg != 0.0f || active->steerDeg != 0.0f)
        changed = true;
    active->wheelRotationDeg = 0.0f;
    active->steerDeg = 0.0f;
    if (changed) {
        applyInteraction(*active);
        ++revision_;
    }
}

std::string VehicleLabController::uniqueUserId(const std::string& base) const {
    std::string candidate = base;
    int suffix = 1;
    auto exists = [&](const std::string& id) {
        if (vehicleLibrary_.find(id)) return true;
        for (const Instance& instance : instances_)
            if (instance.assembly.definitionId() == id) return true;
        return false;
    };
    while (exists(candidate)) {
        candidate = base + "." + std::to_string(suffix++);
    }
    return candidate;
}

bool VehicleLabController::beginCustomization(
    const std::string& templateVehicleId, const std::string& newName,
    std::string* error) {
    auto templateDoc = vehicleLibrary_.find(templateVehicleId);
    if (!templateDoc) {
        if (error) *error = "template vehicle not found: " + templateVehicleId;
        return false;
    }
    const std::string newId = uniqueUserId("vehicle.user.custom");
    VehicleDocument copy =
        templateDoc->cloneAsUserCopy(newId, newName.empty() ? templateDoc->name
                                                            : newName);
    copy.variant = "Custom";
    VehicleParametricRecipe recipe;
    if (!VehicleParametricRecipe::fromConfiguration(copy.configuration, recipe)) {
        // Built-in templates always carry dimensions; derive defaults safely.
        recipe = VehicleParametricRecipe{};
    }
    recipe.writeToConfiguration(copy.configuration);
    copy.baseTemplate = templateDoc->id;
    auto definition =
        std::make_shared<const VehicleDocument>(std::move(copy));
    if (instances_.empty()) {
        installInstance(definition, glm::vec3(0.0f), 0.0f, definition->name);
        activeInstance_ = instances_.size() - 1;
    } else {
        // Replace the active instance rather than adding a second vehicle at
        // the same origin; the built-in template remains untouched in the
        // library and can be added independently afterwards.
        Instance& active = instances_[activeInstance_];
        active.definition = definition;
        active.assembly = VehicleAssembly(definition);
        active.label = definition->name;
        active.savedVisibility.clear();
        active.savedEnabled.clear();
        active.hasSavedVisibility = false;
        active.panelOpen.fill(0.0f);
        active.panelTarget.fill(0.0f);
        active.wheelRotationDeg = 0.0f;
        active.steerDeg = 0.0f;
        captureBaseTransforms(active);
        active.hasRecipe = true;
        active.recipe = recipe;
        active.parametricTemplate = templateDoc;
        active.undoStack.clear();
        active.redoStack.clear();
        active.incompatibilities.clear();
        active.dirty = true;
        selectFirstLeaf();
        if (inspectionMode_ != InspectionMode::Complete) {
            ensureSavedVisibility(active);
            applyInspectionFilter(active);
        }
    }
    creatorDesiredValid_ = false;
    creatorStatus_ = CreatorStatus{};
    ++revision_;
    return true;
}

bool VehicleLabController::saveActiveAsNewUser(const std::string& newName,
                                               std::string* error) {
    Instance* active = activeInstance();
    if (!active) {
        if (error) *error = "no active vehicle instance";
        return false;
    }
    VehicleDocument document = active->assembly.toDocument();
    const std::string newId = uniqueUserId("vehicle.user.custom");
    document.id = newId;
    document.name = newName.empty() ? active->assembly.name() : newName;
    document.variant = "Custom";
    document.baseTemplate = active->assembly.baseTemplate().empty()
                                ? active->assembly.definitionId()
                                : active->assembly.baseTemplate();
    document.builtIn = false;
    std::string savedPath;
    if (!vehicleLibrary_.saveUserDocument(std::move(document), &savedPath, error))
        return false;
    auto saved = vehicleLibrary_.find(newId);
    if (!saved) {
        if (error) *error = "saved vehicle could not be reloaded";
        return false;
    }
    active = activeInstance();
    active->definition = saved;
    active->assembly = VehicleAssembly(saved);
    active->label = saved->name;
    active->dirty = false;
    active->panelOpen.fill(0.0f);
    active->panelTarget.fill(0.0f);
    active->wheelRotationDeg = 0.0f;
    active->steerDeg = 0.0f;
    active->savedVisibility.clear();
    active->savedEnabled.clear();
    active->hasSavedVisibility = false;
    captureBaseTransforms(*active);
    selectFirstLeaf();
    ++revision_;
    return true;
}

bool VehicleLabController::saveActiveUser(std::string* error) {
    Instance* active = activeInstance();
    if (!active) {
        if (error) *error = "no active vehicle instance";
        return false;
    }
    if (active->definition && active->definition->builtIn) {
        return saveActiveAsNewUser(active->assembly.name(), error);
    }
    VehicleDocument document = active->assembly.toDocument();
    document.id = active->assembly.definitionId();
    document.name = active->assembly.name();
    document.builtIn = false;
    const std::string savedId = document.id;
    std::string savedPath;
    if (!vehicleLibrary_.saveUserDocument(std::move(document), &savedPath, error))
        return false;
    auto saved = vehicleLibrary_.find(savedId);
    if (saved) {
        active = activeInstance();
        active->definition = saved;
        active->dirty = false;
    }
    ++revision_;
    return true;
}

bool VehicleLabController::deleteUserVehicle(const std::string& vehicleId,
                                             std::string* error) {
    if (vehicleLibrary_.isBuiltIn(vehicleId)) {
        if (error) *error = "built-in vehicle is protected";
        return false;
    }
    if (!vehicleLibrary_.deleteUserDocument(vehicleId, error)) return false;
    for (size_t i = 0; i < instances_.size(); ++i) {
        if (instances_[i].assembly.definitionId() != vehicleId) continue;
        const auto builtins = vehicleLibrary_.builtinDefinitions();
        if (!builtins.empty()) {
            instances_[i].definition = builtins.front();
            instances_[i].assembly = VehicleAssembly(builtins.front());
            instances_[i].label = builtins.front()->name;
            captureBaseTransforms(instances_[i]);
        } else {
            instances_.erase(instances_.begin() +
                             static_cast<std::ptrdiff_t>(i));
            if (activeInstance_ >= instances_.size() && !instances_.empty())
                activeInstance_ = instances_.size() - 1;
            --i;
        }
    }
    selectFirstLeaf();
    ++revision_;
    return true;
}

bool VehicleLabController::renameActive(const std::string& newName) {
    Instance* active = activeInstance();
    if (!active || newName.empty()) return false;
    active->assembly.setName(newName);
    active->label = newName;
    active->dirty = true;
    ++revision_;
    return true;
}

std::vector<std::string> VehicleLabController::socketNames() const {
    const Instance* active = activeInstance();
    if (!active) return {};
    const geojson::Value* sockets = VehicleCompatibility::findConfigValue(
        active->assembly.configuration(), "sockets");
    std::vector<std::string> names;
    if (!sockets || !sockets->isObject()) return names;
    for (const auto& [name, _] : sockets->object) names.push_back(name);
    return names;
}

bool VehicleLabController::socketPosition(const std::string& socket,
                                          std::string& parent,
                                          glm::vec3& position) const {
    const Instance* active = activeInstance();
    if (!active) return false;
    return extractSocket(active->assembly.configuration(), socket, parent,
                         position);
}

VehicleCompatibilityResult VehicleLabController::canApplyPart(
    const std::string& partId, const std::string& socket) const {
    const VehiclePartDefinition* part = partLibrary_.find(partId);
    const Instance* active = activeInstance();
    if (!part) return {false, "part not found: " + partId};
    if (!active) return {false, "no active vehicle instance"};
    if (socket.empty() || !part->supportsSlot(socket))
        return {false, "part does not support socket '" + socket + "'"};
    std::string parent;
    glm::vec3 position(0.0f);
    if (!extractSocket(active->assembly.configuration(), socket, parent,
                       position))
        return {false, "vehicle has no socket '" + socket + "'"};
    VehicleCompatibilityResult check =
        VehicleCompatibility::check(*part, active->assembly);
    if (!check.compatible) return check;
    return {true, ""};
}

bool VehicleLabController::applyPart(const std::string& partId,
                                     const std::string& variant,
                                     const std::string& socket,
                                     std::string* error) {
    const VehiclePartDefinition* part = partLibrary_.find(partId);
    if (!part) {
        if (error) *error = "part not found: " + partId;
        return false;
    }
    const VehicleCompatibilityResult compatibility = canApplyPart(partId, socket);
    if (!compatibility.compatible) {
        if (error) *error = compatibility.reason;
        return false;
    }
    Instance* active = activeInstance();
    std::string parent;
    glm::vec3 position(0.0f);
    extractSocket(active->assembly.configuration(), socket, parent, position);
    std::vector<VehicleMaterial> materials;
    std::vector<VehicleComponent> components;
    const std::string prefix = socket + "." + part->id;
    std::string instantiateError;
    if (!part->instantiate(prefix, socket, parent, position, variant, {},
                           materials, components, &instantiateError)) {
        if (error) *error = instantiateError;
        return false;
    }
    // Restore the un-filtered visibility snapshot before changing component
    // counts so the snapshot stays aligned with the assembly indices.
    if (inspectionMode_ != InspectionMode::Complete &&
        active->hasSavedVisibility) {
        active->assembly.restoreVisibility(active->savedVisibility);
        active->assembly.restoreEnabled(active->savedEnabled);
    }
    active->assembly.removeComponentsInSlot(socket);
    for (const VehicleMaterial& material : materials) {
        if (!active->assembly.material(material.name)) {
            active->assembly.materials().push_back(material);
            active->assembly.notifyChanged();
        }
    }
    active->assembly.appendComponents(std::move(components));
    active->savedVisibility.clear();
    active->savedEnabled.clear();
    active->hasSavedVisibility = false;
    captureBaseTransforms(*active);
    applyInteraction(*active);
    selectFirstLeaf();
    if (inspectionMode_ != InspectionMode::Complete) {
        ensureSavedVisibility(*active);
        applyInspectionFilter(*active);
    }
    active->dirty = true;
    ++revision_;
    return true;
}

bool VehicleLabController::applyPartToMatchingSockets(
    const std::string& partId, const std::string& variant, std::string* error) {
    const VehiclePartDefinition* part = partLibrary_.find(partId);
    if (!part) {
        if (error) *error = "part not found: " + partId;
        return false;
    }
    const std::vector<std::string> sockets = socketNames();
    std::vector<std::string> matched;
    std::string firstCompatibilityError;
    for (const std::string& socket : sockets) {
        if (!part->supportsSlot(socket)) continue;
        const VehicleCompatibilityResult check = canApplyPart(partId, socket);
        if (!check.compatible) {
            if (firstCompatibilityError.empty())
                firstCompatibilityError = check.reason;
            continue;
        }
        matched.push_back(socket);
    }
    if (matched.empty()) {
        if (error) *error = firstCompatibilityError.empty()
                                ? "part matches no socket on the current vehicle"
                                : firstCompatibilityError;
        return false;
    }
    for (const std::string& socket : matched) {
        if (!applyPart(partId, variant, socket, error)) return false;
    }
    return true;
}

bool VehicleLabController::supportsAnySocket(const std::string& partId) const {
    const VehiclePartDefinition* part = partLibrary_.find(partId);
    if (!part) return false;
    for (const std::string& socket : socketNames())
        if (part->supportsSlot(socket)) return true;
    return false;
}

std::string VehicleLabController::partSlotSummary(const std::string& partId) const {
    const VehiclePartDefinition* part = partLibrary_.find(partId);
    if (!part) return {};
    if (part->slots.empty()) return "any";
    std::string summary;
    for (size_t i = 0; i < part->slots.size(); ++i) {
        if (i) summary += ", ";
        summary += part->slots[i];
    }
    return summary;
}

bool VehicleLabController::previewPart(const std::string& partId,
                                       const std::string& variant,
                                       std::string* error) {
    const VehiclePartDefinition* part = partLibrary_.find(partId);
    if (!part) {
        if (error) *error = "part not found: " + partId;
        return false;
    }
    clearPartPreview();
    std::vector<VehicleMaterial> materials;
    std::vector<VehicleComponent> components;
    std::string instantiateError;
    if (!part->instantiate("preview." + part->id, "preview", "", glm::vec3(0.0f),
                           variant, {}, materials, components,
                           &instantiateError)) {
        if (error) *error = instantiateError;
        return false;
    }
    auto document = std::make_shared<VehicleDocument>();
    document->id = "vehicle.preview." + part->id;
    document->name = "Preview: " + part->name;
    document->category = "Preview";
    document->variant = variant.empty() ? "Default" : variant;
    document->boundsMin = glm::vec3(-0.8f, -0.8f, -0.8f);
    document->boundsLength = 1.6f;
    document->paintMaterial = materials.empty() ? "preview" : materials.front().name;
    document->materials = materials;
    document->components = components;
    if (document->paintMaterial.empty() || document->materials.empty()) {
        // Ensure the preview document validates even for geometry-only parts.
        if (document->materials.empty()) {
            VehicleMaterial fallback;
            fallback.name = "preview.default";
            fallback.base = 19;
            fallback.hsv = glm::vec3(0.0f, 0.15f, 0.6f);
            document->materials.push_back(fallback);
            document->paintMaterial = fallback.name;
        }
    }
    std::string validationError;
    if (!document->validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    Instance preview;
    preview.definition = std::make_shared<const VehicleDocument>(*document);
    preview.assembly = VehicleAssembly(preview.definition);
    // Compute preview bounds/support geometry first so the part sits fully
    // above the showroom floor and beside (never intersecting) the vehicle.
    auto assemblyBounds = [](const VehicleAssembly& assembly,
                             glm::vec3& center, float& radius) -> bool {
        const int root = assembly.componentCount() > 0 ? -1 : -1;
        (void)root;
        bool any = false;
        glm::vec3 lo(0.0f), hi(0.0f);
        for (size_t i = 0; i < assembly.componentCount(); ++i) {
            const VehicleComponent* c = assembly.component(i);
            if (!c || c->isGroup()) continue;
            BoundingSphere sphere;
            if (!assembly.componentBounds(i, 0.02f, sphere)) continue;
            const glm::vec3 mn = sphere.center - glm::vec3(sphere.radius);
            const glm::vec3 mx = sphere.center + glm::vec3(sphere.radius);
            if (!any) {
                lo = mn;
                hi = mx;
                any = true;
            } else {
                lo = glm::min(lo, mn);
                hi = glm::max(hi, mx);
            }
        }
        if (!any) return false;
        center = (lo + hi) * 0.5f;
        radius = 0.5f * glm::length(hi - lo);
        return radius > 1.0e-4f;
    };
    glm::vec3 previewCenter(0.0f);
    float previewRadius = 0.8f;
    if (!assemblyBounds(preview.assembly, previewCenter, previewRadius)) {
        previewCenter = glm::vec3(0.0f, 0.4f, 0.0f);
        previewRadius = 0.8f;
    }
    // Sphere-bound support: lift so the lowest conservative bound touches the
    // floor plane with a small clearance; bounds-aware camera uses this too.
    const float previewBottom = previewCenter.y - previewRadius;
    const float floorLift = std::max(0.02f, 0.02f - previewBottom);
    glm::vec3 activeCenter(0.0f);
    float activeRadius = 2.4f;
    glm::vec3 activePlacement(0.0f);
    if (const Instance* active = activeInstance()) {
        activePlacement = active->placementPosition;
        if (!vehicleBounds(activeCenter, activeRadius)) {
            activeCenter = activePlacement;
            activeRadius = 2.4f;
        }
        activeCenter += activePlacement;
    }
    const float previewX = activeCenter.x + activeRadius + previewRadius + 0.6f;
    glm::vec3 previewPlacement(previewX - previewCenter.x, floorLift,
                               0.0f);
    preview.placementPosition = previewPlacement;
    preview.label = "Preview: " + part->name;
    preview.uid = nextUid_++;
    preview.panelOpen.fill(0.0f);
    preview.panelTarget.fill(0.0f);
    preview.preview = true;
    preview.dirty = false;
    captureBaseTransforms(preview);
    instances_.push_back(std::move(preview));
    ++revision_;
    return true;
}

void VehicleLabController::clearPartPreview() {
    bool removed = false;
    size_t oldActive = activeInstance_;
    size_t removedBeforeActive = 0;
    for (size_t i = instances_.size(); i > 0; --i) {
        if (instances_[i - 1].preview) {
            if (i - 1 < oldActive) ++removedBeforeActive;
            instances_.erase(instances_.begin() +
                             static_cast<std::ptrdiff_t>(i - 1));
            removed = true;
        }
    }
    if (removed) {
        if (!instances_.empty()) {
            if (oldActive >= removedBeforeActive)
                activeInstance_ = oldActive - removedBeforeActive;
            else
                activeInstance_ = oldActive;
            if (activeInstance_ >= instances_.size())
                activeInstance_ = instances_.size() - 1;
        } else {
            activeInstance_ = 0;
        }
        ++revision_;
    }
}

bool VehicleLabController::hasPartPreview() const {
    for (const Instance& instance : instances_)
        if (instance.preview) return true;
    return false;
}

bool VehicleLabController::previewBounds(glm::vec3& center, float& radius) const {
    for (const auto& instance : instances_) {
        if (!instance.preview) continue;
        bool any = false;
        glm::vec3 lo(0.0f), hi(0.0f);
        for (size_t i = 0; i < instance.assembly.componentCount(); ++i) {
            const VehicleComponent* c = instance.assembly.component(i);
            if (!c || c->isGroup()) continue;
            BoundingSphere sphere;
            if (!instance.assembly.componentBounds(i, 0.02f, sphere)) continue;
            const glm::vec3 world = sphere.center + instance.placementPosition;
            const glm::vec3 mn = world - glm::vec3(sphere.radius);
            const glm::vec3 mx = world + glm::vec3(sphere.radius);
            if (!any) { lo = mn; hi = mx; any = true; }
            else { lo = glm::min(lo, mn); hi = glm::max(hi, mx); }
        }
        if (!any) continue;
        center = (lo + hi) * 0.5f;
        radius = 0.5f * glm::length(hi - lo);
        if (radius < 0.2f) radius = 0.2f;
        return true;
    }
    return false;
}

const char* VehicleLabController::viewPresetName(ViewPreset preset) {
    switch (preset) {
        case ViewPreset::Front: return "Front";
        case ViewPreset::Rear: return "Rear";
        case ViewPreset::Left: return "Left Side";
        case ViewPreset::Right: return "Right Side";
        case ViewPreset::Top: return "Top";
        case ViewPreset::FrontThreeQuarter: return "Front Three-Quarter";
        case ViewPreset::RearThreeQuarter: return "Rear Three-Quarter";
        case ViewPreset::Interior: return "Interior";
        case ViewPreset::EngineBay: return "Engine Compartment";
        case ViewPreset::Underside: return "Underside";
        case ViewPreset::Preview: return "Component Preview";
        case ViewPreset::Count: break;
    }
    return "Front";
}

bool VehicleLabController::viewPresetFromName(const std::string& name,
                                              ViewPreset& out) {
    const std::string key = normalizedName(name);
    if (key.empty()) return false;
    for (int i = 0; i < static_cast<int>(ViewPreset::Count); ++i) {
        const auto preset = static_cast<ViewPreset>(i);
        if (key == normalizedName(viewPresetName(preset)) ||
            key == std::to_string(i)) {
            out = preset;
            return true;
        }
    }
    if (key == "left") {
        out = ViewPreset::Left;
        return true;
    }
    if (key == "right") {
        out = ViewPreset::Right;
        return true;
    }
    if (key == "front3q" || key == "front3quarter" || key == "3qfront") {
        out = ViewPreset::FrontThreeQuarter;
        return true;
    }
    if (key == "rear3q" || key == "rear3quarter" || key == "3qrear") {
        out = ViewPreset::RearThreeQuarter;
        return true;
    }
    if (key == "engine" || key == "enginecompartment" || key == "enginebay") {
        out = ViewPreset::EngineBay;
        return true;
    }
    if (key == "preview" || key == "componentpreview") {
        out = ViewPreset::Preview;
        return true;
    }
    return false;
}

bool VehicleLabController::viewPresetPose(ViewPreset preset, glm::vec3& position,
                                          glm::vec3& target) const {
    const Instance* active = activeInstance();
    if (!active) return false;
    glm::vec3 center(0.0f);
    float radius = 2.4f;
    if (preset == ViewPreset::Preview && previewBounds(center, radius)) {
        // Bounds-aware preview framing (already in world space).
        const glm::vec3 dir = glm::normalize(glm::vec3(0.55f, 0.30f, 0.78f));
        const float dist = std::max(radius * 2.7f, 1.0f);
        position = center + dir * dist;
        target = center;
        return true;
    }
    if (!vehicleBounds(center, radius)) {
        center = active->placementPosition + glm::vec3(0.0f, 0.65f, 0.0f);
        radius = 2.4f;
    } else {
        center += active->placementPosition;
    }
    const float length = radius * 1.9f;
    const float width = radius * 1.1f;
    const float height = radius * 0.85f;
    glm::vec3 direction(0.0f, 0.18f, 1.0f);
    switch (preset) {
        case ViewPreset::Front:
            direction = glm::vec3(0.0f, 0.16f, 1.0f);
            break;
        case ViewPreset::Rear:
            direction = glm::vec3(0.0f, 0.16f, -1.0f);
            break;
        case ViewPreset::Left:
            direction = glm::vec3(-1.0f, 0.18f, 0.0f);
            break;
        case ViewPreset::Right:
            direction = glm::vec3(1.0f, 0.18f, 0.0f);
            break;
        case ViewPreset::Top:
            direction = glm::vec3(0.0f, 1.0f, -0.20f);
            break;
        case ViewPreset::FrontThreeQuarter:
            direction = glm::vec3(0.62f, 0.27f, 0.74f);
            break;
        case ViewPreset::RearThreeQuarter:
            direction = glm::vec3(0.62f, 0.27f, -0.74f);
            break;
        case ViewPreset::Interior:
            // Cabin-centred inspection camera (inside the vehicle bounds).
            position = center + glm::vec3(0.0f, height * 0.28f,
                                          -std::max(0.35f, length * 0.04f));
            target = center + glm::vec3(0.0f, height * 0.12f,
                                        std::max(0.55f, length * 0.20f));
            return true;
        case ViewPreset::EngineBay:
            position = center + glm::vec3(0.10f * width, height * 0.85f,
                                          length * 0.55f);
            target = center + glm::vec3(0.0f, height * 0.05f,
                                        length * 0.22f);
            return true;
        case ViewPreset::Underside:
            direction = glm::vec3(0.75f, -0.18f, 0.65f);
            break;
        case ViewPreset::Preview:
            break;
        case ViewPreset::Count:
            break;
    }
    const float dist = std::max(radius * 2.65f, 1.2f);
    position = center + glm::normalize(direction) * dist;
    target = center;
    (void)width;
    return true;
}

const std::vector<VehicleLabController::CreatorParameterInfo>&
VehicleLabController::creatorParameterSpecs() {
    static const std::vector<CreatorParameterInfo> kSpecs = {
        {"wheelbase", "Wheelbase", "m", 2.10f, 3.60f},
        {"frontOverhang", "Front Overhang", "m", 0.50f, 1.45f},
        {"rearOverhang", "Rear Overhang", "m", 0.50f, 1.45f},
        {"length", "Overall Length", "m", 3.40f, 5.90f},
        {"width", "Body Width", "m", 1.50f, 2.15f},
        {"height", "Roof Height", "m", 1.05f, 2.05f},
        {"hoodLength", "Hood Length", "m", 0.55f, 1.95f},
        {"cabinPosition", "Cabin Position", "m", -0.42f, 0.42f},
        {"roofCurvature", "Roof / Hood Curvature", "m", 0.0f, 0.14f},
        {"frontSlope", "Front / Windshield Slope", "deg", 15.0f, 68.0f},
        {"rearSlope", "Rear Window / Tailgate Slope", "deg", 10.0f, 82.0f},
        {"fenderShape", "Fender Sculpting", "0..1", 0.0f, 1.0f},
        {"rearBodyArchitecture", "Rear Body Architecture", "0..1", 0.0f, 1.0f},
        {"frontTrack", "Front Track", "m", 1.30f, 1.95f},
        {"rearTrack", "Rear Track", "m", 1.30f, 1.95f},
        {"groundClearance", "Ride / Ground Clearance", "m", 0.08f, 0.38f},
        {"wheelDiameter", "Wheel Diameter", "m", 0.52f, 0.94f},
        {"tireWidth", "Tyre Width", "m", 0.16f, 0.34f},
    };
    return kSpecs;
}

namespace {

bool sameRecipe(const VehicleParametricRecipe& a,
                const VehicleParametricRecipe& b) {
    return a.bodyCategory == b.bodyCategory &&
           std::fabs(a.wheelbase - b.wheelbase) < 1.0e-5f &&
           std::fabs(a.frontOverhang - b.frontOverhang) < 1.0e-5f &&
           std::fabs(a.rearOverhang - b.rearOverhang) < 1.0e-5f &&
           std::fabs(a.width - b.width) < 1.0e-5f &&
           std::fabs(a.height - b.height) < 1.0e-5f &&
           std::fabs(a.frontTrack - b.frontTrack) < 1.0e-5f &&
           std::fabs(a.rearTrack - b.rearTrack) < 1.0e-5f &&
           std::fabs(a.groundClearance - b.groundClearance) < 1.0e-5f &&
           std::fabs(a.wheelRadius - b.wheelRadius) < 1.0e-5f &&
           std::fabs(a.tireWidth - b.tireWidth) < 1.0e-5f &&
           std::fabs(a.hoodLength - b.hoodLength) < 1.0e-5f &&
           std::fabs(a.cabinPosition - b.cabinPosition) < 1.0e-5f &&
           std::fabs(a.roofCurvature - b.roofCurvature) < 1.0e-5f &&
           std::fabs(a.frontSlope - b.frontSlope) < 1.0e-5f &&
           std::fabs(a.rearSlope - b.rearSlope) < 1.0e-5f &&
           std::fabs(a.fenderShape - b.fenderShape) < 1.0e-5f &&
           std::fabs(a.rearBodyArchitecture - b.rearBodyArchitecture) < 1.0e-5f;
}

bool setRecipeParameter(VehicleParametricRecipe& recipe,
                        const std::string& rawKey, float value,
                        std::string* error) {
    const std::string key = normalizedName(rawKey);
    if (!std::isfinite(value)) {
        if (error) *error = "parameter value must be finite";
        return false;
    }
    if (key == "wheelbase") recipe.wheelbase = value;
    else if (key == "frontoverhang") recipe.frontOverhang = value;
    else if (key == "rearoverhang") recipe.rearOverhang = value;
    else if (key == "width") recipe.width = value;
    else if (key == "height") recipe.height = value;
    else if (key == "fronttrack") recipe.frontTrack = value;
    else if (key == "reartrack") recipe.rearTrack = value;
    else if (key == "groundclearance" || key == "rideheight")
        recipe.groundClearance = value;
    else if (key == "wheelradius") recipe.wheelRadius = value;
    else if (key == "wheeldiameter") recipe.wheelRadius = value * 0.5f;
    else if (key == "tirewidth" || key == "tyrewidth") recipe.tireWidth = value;
    else if (key == "hoodlength") recipe.hoodLength = value;
    else if (key == "cabinposition" || key == "cabin") recipe.cabinPosition = value;
    else if (key == "roofcurvature") recipe.roofCurvature = value;
    else if (key == "frontslope" || key == "windshieldslope") recipe.frontSlope = value;
    else if (key == "rearslope" || key == "rearwindowslope") recipe.rearSlope = value;
    else if (key == "fendershape") recipe.fenderShape = value;
    else if (key == "rearbodyarchitecture" || key == "reararchitecture")
        recipe.rearBodyArchitecture = value;
    else if (key == "length") {
        // Overall length is derived from wheelbase + overhangs; editing it
        // adjusts the rear overhang so the dependency stays coherent.
        recipe.rearOverhang = value - recipe.wheelbase - recipe.frontOverhang;
    } else {
        if (error) *error = "unknown creator parameter: " + rawKey;
        return false;
    }
    return true;
}

} // namespace

bool VehicleLabController::beginCreatorRecipe() {
    Instance* active = activeInstance();
    if (!active) return false;
    if (!active->hasRecipe) {
        VehicleParametricRecipe recipe;
        if (VehicleParametricRecipe::fromConfiguration(
                active->assembly.configuration(), recipe)) {
            active->hasRecipe = true;
            active->recipe = recipe;
            if (!active->parametricTemplate) {
                std::shared_ptr<const VehicleDocument> templateDoc;
                if (!active->assembly.baseTemplate().empty())
                    templateDoc = vehicleLibrary_.find(
                        active->assembly.baseTemplate());
                if (!templateDoc) templateDoc = active->definition;
                active->parametricTemplate = templateDoc;
            }
        }
    }
    return active->hasRecipe && active->parametricTemplate;
}

bool VehicleLabController::activeRecipe(VehicleParametricRecipe& out) const {
    const Instance* active = activeInstance();
    if (!active || !active->hasRecipe) return false;
    out = active->recipe;
    return true;
}

bool VehicleLabController::currentCreatorRecipe(
    VehicleParametricRecipe& out) const {
    if (creatorDesiredValid_) {
        out = creatorDesiredRecipe_;
        return true;
    }
    return activeRecipe(out);
}

bool VehicleLabController::setCreatorParameter(const std::string& key,
                                               float value,
                                               std::string* error) {
    return setCreatorParameters({{key, value}}, error);
}

bool VehicleLabController::setCreatorParameters(
    const std::vector<std::pair<std::string, float>>& values,
    std::string* error) {
    Instance* active = activeInstance();
    if (!active || !beginCreatorRecipe()) {
        if (error) *error = "active vehicle has no parametric recipe/template";
        return false;
    }
    if (creatorInstanceUid_ != 0 && creatorInstanceUid_ != active->uid) {
        clearCreatorJob();
    }
    VehicleParametricRecipe recipe =
        creatorDesiredValid_ ? creatorDesiredRecipe_ : active->recipe;
    std::string parameterError;
    for (const auto& [key, value] : values) {
        if (!setRecipeParameter(recipe, key, value, &parameterError)) {
            if (error) *error = parameterError;
            return false;
        }
    }
    if (!VehicleParametricRecipe::validate(recipe, &parameterError)) {
        if (error) *error = parameterError;
        return false;
    }
    creatorDesiredRecipe_ = recipe;
    creatorDesiredToken_ = std::max(creatorDesiredToken_,
                                    creatorInFlightToken_) + 1;
    creatorDesiredValid_ = true;
    creatorInstanceUid_ = active->uid;
    creatorHistoryMode_ = 0;
    creatorStatus_.state = CreatorBuildState::Pending;
    creatorStatus_.requestedToken = creatorDesiredToken_;
    creatorStatus_.message = "Pending parametric rebuild";
    if (!creatorFutureValid_) {
        launchCreatorJob(recipe, creatorDesiredToken_, active->uid);
    }
    return true;
}

void VehicleLabController::launchCreatorJob(
    const VehicleParametricRecipe& recipe, uint64_t token,
    uint64_t instanceUid) {
    std::shared_ptr<const VehicleDocument> templateDoc;
    for (const Instance& instance : instances_) {
        if (instance.uid == instanceUid) {
            templateDoc = instance.parametricTemplate;
            break;
        }
    }
    if (!templateDoc) {
        creatorStatus_.state = CreatorBuildState::Error;
        creatorStatus_.message = "parametric template document is unavailable";
        creatorDesiredValid_ = false;
        return;
    }
    creatorFutureValid_ = true;
    creatorInFlightToken_ = token;
    creatorStatus_.state = CreatorBuildState::Rebuilding;
    creatorStatus_.requestedToken = token;
    creatorStatus_.message = "Rebuilding parametric geometry...";
    creatorFuture_ = std::async(
        std::launch::async,
        [templateDoc, recipe, token, instanceUid]() {
            CreatorRegenOutcome outcome;
            outcome.token = token;
            outcome.instanceUid = instanceUid;
            outcome.recipe = recipe;
            VehicleParametricGenerator::Result result =
                VehicleParametricGenerator::regenerate(*templateDoc, recipe,
                                                       outcome.document);
            outcome.ok = result.ok;
            outcome.error = result.error;
            return outcome;
        });
}

void VehicleLabController::clearCreatorJob() {
    if (creatorFutureValid_) {
        try { (void)creatorFuture_.get(); } catch (...) {}
        creatorFutureValid_ = false;
    }
    creatorDesiredValid_ = false;
    creatorDesiredToken_ = 0;
    creatorInFlightToken_ = 0;
    creatorInstanceUid_ = 0;
    creatorHistoryMode_ = 0;
    creatorStatus_ = CreatorStatus{};
}

void VehicleLabController::preserveMaterialsAndParts(
    VehicleDocument& generated, Instance& active,
    std::vector<std::string>* notes) {
    // Preserve user material edits (paint/glass/trim) by name.
    for (VehicleMaterial& material : generated.materials) {
        const VehicleMaterial* current =
            active.assembly.material(material.name);
        if (current) material = *current;
    }
    auto& components = active.assembly.components();
    const std::vector<VehicleComponent>& snapshot =
        active.baseTransforms.size() == components.size()
            ? active.baseTransforms
            : components;
    std::vector<std::pair<std::string, std::string>> installed;
    auto remember = [&](const std::string& slot, const std::string& partId) {
        if (slot.empty() || partId.empty()) return;
        for (const auto& entry : installed)
            if (entry.first == slot && entry.second == partId) return;
        installed.emplace_back(slot, partId);
    };
    for (const VehicleComponent& component : components)
        remember(component.slot, component.part);

    auto auto_definition =
        std::make_shared<const VehicleDocument>(generated);
    VehicleAssembly compatibilityVehicle(auto_definition);
    for (const auto& [slot, partId] : installed) {
        const VehiclePartDefinition* part = partLibrary_.find(partId);
        std::string incompatibility;
        std::string parent;
        glm::vec3 position(0.0f);
        if (!part) {
            incompatibility = "part definition '" + partId + "' is missing";
        } else if (!extractSocket(generated.configuration, slot, parent,
                                  position)) {
            incompatibility = "socket '" + slot + "' no longer exists";
        } else {
            const VehicleCompatibilityResult check =
                VehicleCompatibility::check(*part, compatibilityVehicle);
            if (!check.compatible) incompatibility = check.reason;
        }
        if (!incompatibility.empty()) {
            if (notes) {
                notes->push_back("installed part '" + partId + "' in '" + slot +
                                 "' is incompatible after rebuild: " +
                                 incompatibility +
                                 " (preserved until you resolve it)");
            }
            // Replace the template factory components with the previous part
            // snapshot: never silently discard user work, and never leave two
            // assemblies in the same socket.
            std::vector<VehicleComponent> kept;
            for (VehicleComponent& component : generated.components) {
                if (component.slot == slot) continue;
                kept.push_back(std::move(component));
            }
            generated.components = std::move(kept);
            for (const VehicleComponent& old : snapshot) {
                if (old.part != partId || old.slot != slot) continue;
                bool duplicate = false;
                for (const VehicleComponent& existing : generated.components)
                    if (existing.id == old.id) duplicate = true;
                if (!duplicate) generated.components.push_back(old);
                if (!old.material.empty() &&
                    !generated.findMaterial(old.material)) {
                    const VehicleMaterial* m =
                        active.assembly.material(old.material);
                    if (m) generated.materials.push_back(*m);
                }
            }
            continue;
        }
        if (!part) continue;
        std::vector<VehicleComponent> kept;
        for (VehicleComponent& component : generated.components) {
            if (component.slot == slot) continue;
            kept.push_back(std::move(component));
        }
        generated.components = std::move(kept);
        std::vector<VehicleMaterial> instantiatedMaterials;
        std::vector<VehicleComponent> instantiatedComponents;
        const std::string prefix = slot + "." + part->id;
        std::string instantiateError;
        if (!part->instantiate(prefix, slot, parent, position, "", {},
                               instantiatedMaterials, instantiatedComponents,
                               &instantiateError)) {
            if (notes) {
                notes->push_back("installed part '" + partId + "' in '" +
                                 slot + "' could not be reinstantiated: " +
                                 instantiateError +
                                 " (preserved previous components)");
            }
            for (const VehicleComponent& old : snapshot) {
                if (old.part != partId || old.slot != slot) continue;
                generated.components.push_back(old);
                if (!old.material.empty() &&
                    !generated.findMaterial(old.material)) {
                    const VehicleMaterial* m =
                        active.assembly.material(old.material);
                    if (m) generated.materials.push_back(*m);
                }
            }
            continue;
        }
        for (const VehicleMaterial& material : instantiatedMaterials)
            if (!generated.findMaterial(material.name))
                generated.materials.push_back(material);
        for (VehicleComponent& component : instantiatedComponents)
            generated.components.push_back(std::move(component));
    }
}

bool VehicleLabController::applyCreatorOutcome(CreatorRegenOutcome& outcome,
                                               std::string* error) {
    Instance* active = activeInstance();
    if (!active || active->uid != outcome.instanceUid) {
        ++creatorStatus_.staleDiscarded;
        if (error) *error = "rebuild result discarded (stale instance)";
        return false;
    }
    if (!outcome.ok) {
        if (error) *error = outcome.error;
        return false;
    }
    VehicleDocument document = std::move(outcome.document);
    document.id = active->assembly.definitionId();
    document.name = active->assembly.name();
    document.description = active->assembly.description();
    document.variant = active->definition ? active->definition->variant
                                          : "Custom";
    document.baseTemplate = active->assembly.baseTemplate().empty()
                                ? active->assembly.definitionId()
                                : active->assembly.baseTemplate();
    document.builtIn = false;
    std::vector<std::string> notes;
    preserveMaterialsAndParts(document, *active, &notes);
    std::string validationError;
    if (!document.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    if (creatorHistoryMode_ == 0 && active->hasRecipe &&
        !sameRecipe(active->recipe, outcome.recipe)) {
        active->undoStack.push_back(active->recipe);
        if (active->undoStack.size() > 16)
            active->undoStack.erase(active->undoStack.begin());
        active->redoStack.clear();
    }
    creatorHistoryMode_ = 0;
    auto definition =
        std::make_shared<const VehicleDocument>(std::move(document));
    active->definition = definition;
    active->assembly = VehicleAssembly(definition);
    active->recipe = outcome.recipe;
    active->hasRecipe = true;
    active->dirty = true;
    active->incompatibilities = std::move(notes);
    active->label = active->assembly.name();
    active->panelOpen.fill(0.0f);
    active->panelTarget.fill(0.0f);
    active->wheelRotationDeg = 0.0f;
    active->steerDeg = 0.0f;
    active->savedVisibility.clear();
    active->savedEnabled.clear();
    active->hasSavedVisibility = false;
    captureBaseTransforms(*active);
    selectFirstLeaf();
    if (inspectionMode_ != InspectionMode::Complete) {
        ensureSavedVisibility(*active);
        applyInspectionFilter(*active);
    }
    ++revision_;
    return true;
}

void VehicleLabController::pollCreatorJob() {
    if (!creatorFutureValid_) return;
    if (creatorFuture_.wait_for(std::chrono::seconds(0)) !=
        std::future_status::ready)
        return;
    CreatorRegenOutcome outcome;
    try {
        outcome = creatorFuture_.get();
    } catch (const std::exception& e) {
        creatorFutureValid_ = false;
        creatorInFlightToken_ = 0;
        creatorDesiredValid_ = false;
        creatorStatus_.state = CreatorBuildState::Error;
        creatorStatus_.message = std::string("rebuild failed: ") + e.what();
        return;
    } catch (...) {
        creatorFutureValid_ = false;
        creatorInFlightToken_ = 0;
        creatorDesiredValid_ = false;
        creatorStatus_.state = CreatorBuildState::Error;
        creatorStatus_.message = "rebuild failed";
        return;
    }
    creatorFutureValid_ = false;
    creatorInFlightToken_ = 0;
    if (outcome.token != creatorDesiredToken_ || !creatorDesiredValid_) {
        ++creatorStatus_.staleDiscarded;
        creatorStatus_.message = "Discarded stale parametric rebuild";
        if (creatorDesiredValid_) {
            launchCreatorJob(creatorDesiredRecipe_, creatorDesiredToken_,
                             creatorInstanceUid_);
        } else {
            creatorStatus_.state = CreatorBuildState::Idle;
        }
        return;
    }
    std::string applyError;
    if (!applyCreatorOutcome(outcome, &applyError)) {
        creatorStatus_.state = CreatorBuildState::Error;
        creatorStatus_.message = applyError.empty()
                                     ? "parametric rebuild failed"
                                     : applyError;
        creatorDesiredValid_ = false;
        return;
    }
    creatorDesiredValid_ = false;
    creatorStatus_.state = CreatorBuildState::Ready;
    creatorStatus_.completedToken = outcome.token;
    creatorStatus_.requestedToken = outcome.token;
    creatorStatus_.message = activeInstance() &&
                                     !activeInstance()->incompatibilities.empty()
                                 ? "Rebuilt with compatibility warnings"
                                 : "Parametric geometry ready";
}

bool VehicleLabController::flushCreatorRebuild(double timeoutSeconds) {
    const auto deadline = std::chrono::steady_clock::now() +
        std::chrono::duration_cast<std::chrono::steady_clock::duration>(
            std::chrono::duration<double>(std::max(timeoutSeconds, 0.0)));
    while (true) {
        pollCreatorJob();
        if (!creatorFutureValid_ &&
            !(creatorStatus_.state == CreatorBuildState::Pending))
            break;
        if (std::chrono::steady_clock::now() >= deadline) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (creatorStatus_.state == CreatorBuildState::Pending &&
        creatorDesiredValid_ && !creatorFutureValid_)
        pollCreatorJob();
    return creatorStatus_.state == CreatorBuildState::Ready ||
           creatorStatus_.state == CreatorBuildState::Idle;
}

bool VehicleLabController::resetCreatorParameters(std::string* error) {
    Instance* active = activeInstance();
    if (!active || !beginCreatorRecipe()) {
        if (error) *error = "active vehicle has no parametric recipe";
        return false;
    }
    VehicleDocument reference;
    if (active->parametricTemplate) {
        reference = *active->parametricTemplate;
    } else {
        reference = *active->definition;
    }
    VehicleParametricRecipe recipe;
    if (!VehicleParametricRecipe::fromConfiguration(reference.configuration,
                                                    recipe)) {
        if (error) *error = "template dimensions are unavailable";
        return false;
    }
    creatorDesiredRecipe_ = recipe;
    creatorDesiredToken_ = std::max(creatorDesiredToken_,
                                    creatorInFlightToken_) + 1;
    creatorDesiredValid_ = true;
    creatorInstanceUid_ = active->uid;
    creatorHistoryMode_ = 0;
    creatorStatus_.state = CreatorBuildState::Pending;
    creatorStatus_.requestedToken = creatorDesiredToken_;
    creatorStatus_.message = "Resetting parametric parameters...";
    if (!creatorFutureValid_)
        launchCreatorJob(recipe, creatorDesiredToken_, active->uid);
    return true;
}

bool VehicleLabController::canUndoCreator() const {
    const Instance* active = activeInstance();
    return active && !active->undoStack.empty();
}

bool VehicleLabController::canRedoCreator() const {
    const Instance* active = activeInstance();
    return active && !active->redoStack.empty();
}

bool VehicleLabController::undoCreator(std::string* error) {
    Instance* active = activeInstance();
    if (!active || active->undoStack.empty()) {
        if (error) *error = "nothing to undo";
        return false;
    }
    VehicleParametricRecipe target = active->undoStack.back();
    active->undoStack.pop_back();
    active->redoStack.push_back(active->recipe);
    creatorDesiredRecipe_ = target;
    creatorDesiredToken_ = std::max(creatorDesiredToken_,
                                    creatorInFlightToken_) + 1;
    creatorDesiredValid_ = true;
    creatorInstanceUid_ = active->uid;
    creatorHistoryMode_ = 1;
    creatorStatus_.state = CreatorBuildState::Pending;
    creatorStatus_.message = "Undoing parametric edit...";
    if (!creatorFutureValid_)
        launchCreatorJob(target, creatorDesiredToken_, active->uid);
    return true;
}

bool VehicleLabController::redoCreator(std::string* error) {
    Instance* active = activeInstance();
    if (!active || active->redoStack.empty()) {
        if (error) *error = "nothing to redo";
        return false;
    }
    VehicleParametricRecipe target = active->redoStack.back();
    active->redoStack.pop_back();
    active->undoStack.push_back(active->recipe);
    creatorDesiredRecipe_ = target;
    creatorDesiredToken_ = std::max(creatorDesiredToken_,
                                    creatorInFlightToken_) + 1;
    creatorDesiredValid_ = true;
    creatorInstanceUid_ = active->uid;
    creatorHistoryMode_ = 2;
    creatorStatus_.state = CreatorBuildState::Pending;
    creatorStatus_.message = "Redoing parametric edit...";
    if (!creatorFutureValid_)
        launchCreatorJob(target, creatorDesiredToken_, active->uid);
    return true;
}

const std::vector<std::string>&
VehicleLabController::activeIncompatibilities() const {
    static const std::vector<std::string> kEmpty;
    const Instance* active = activeInstance();
    return active ? active->incompatibilities : kEmpty;
}

void VehicleLabController::setPartFilter(const std::string& search,
                                         const std::string& category,
                                         bool compatibleOnly) {
    partSearch = search;
    partCategoryFilter = category;
    partCompatibleOnly = compatibleOnly;
}

void VehicleLabController::selectPart(const std::string& partId) {
    selectedPartId = partId;
}

bool VehicleLabController::applyScenario(const std::string& scenario,
                                         std::string* error,
                                         int* widgetSection) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    bool creatorChanged = false;
    for (const std::string& rawItem : splitChar(scenario, ';')) {
        const std::string item = trim(rawItem);
        if (item.empty()) continue;
        const size_t equals = item.find('=');
        const std::string key = normalizedName(item.substr(0, equals));
        const std::string value =
            equals == std::string::npos ? std::string() : trim(item.substr(equals + 1));
        if (key == "widgetsection") {
            float section = 0.0f;
            if (!parseFloat(value, section)) return fail("invalid widget section");
            if (widgetSection)
                *widgetSection = std::clamp(static_cast<int>(std::lround(section)), 0, 8);
            continue;
        }
        if (key == "view") continue; // app shell applies camera presets
        std::string commandError;
        if (key == "vehicle") {
            if (!loadVehicleIntoActive(value, &commandError))
                return fail("vehicle=" + value + ": " + commandError);
        } else if (key == "instance") {
            const size_t at = value.find('@');
            const std::string id = at == std::string::npos ? value : value.substr(0, at);
            glm::vec3 placement(0.0f);
            float yaw = 0.0f;
            if (at != std::string::npos) {
                std::vector<float> numbers;
                if (!parseFloatCsv(value.substr(at + 1), numbers) ||
                    (numbers.size() != 3 && numbers.size() != 4))
                    return fail("instance placement must be x,y,z[,yaw]");
                placement = glm::vec3(numbers[0], numbers[1], numbers[2]);
                if (numbers.size() == 4) yaw = numbers[3];
            }
            if (!addInstanceFromLibrary(id, placement, yaw, &commandError))
                return fail("instance=" + value + ": " + commandError);
        } else if (key == "active") {
            float index = 0.0f;
            if (!parseFloat(value, index) || index < 0.0f ||
                !setActiveInstance(static_cast<size_t>(index)))
                return fail("invalid active instance: " + value);
        } else if (key == "placement") {
            std::vector<float> numbers;
            if (!parseFloatCsv(value, numbers) || numbers.size() != 4)
                return fail("placement must be x,y,z,yaw");
            if (!setActivePlacement(glm::vec3(numbers[0], numbers[1], numbers[2]),
                                    numbers[3]))
                return fail("no active instance for placement");
        } else if (key == "inspection" || key == "mode") {
            InspectionMode mode = InspectionMode::Complete;
            if (!inspectionModeFromName(value, mode))
                return fail("unknown inspection mode: " + value);
            setInspectionMode(mode);
        } else if (key == "select") {
            Instance* active = activeInstance();
            if (!active) return fail("no active instance for select");
            const int index = active->assembly.findComponentIndex(value);
            if (index < 0) return fail("component not found: " + value);
            select(index);
        } else if (key == "panel" || key == "panels") {
            for (const std::string& token : splitChar(value, ',')) {
                const std::string entry = trim(token);
                if (entry.empty()) continue;
                const size_t separator = entry.find('=');
                const std::string panelText = entry.substr(0, separator);
                float amount = 1.0f;
                if (separator != std::string::npos &&
                    !parseFloat(entry.substr(separator + 1), amount))
                    return fail("invalid panel amount: " + entry);
                OpenablePanel panel = OpenablePanel::DriverDoor;
                if (!openablePanelFromName(panelText, panel))
                    return fail("unknown panel: " + panelText);
                if (!setPanelOpenImmediate(panel, amount))
                    return fail("panel failed: " + panelText);
            }
        } else if (key == "wheel") {
            float degrees = 0.0f;
            if (!parseFloat(value, degrees)) return fail("invalid wheel angle");
            setWheelRotationDeg(degrees);
        } else if (key == "steer") {
            float degrees = 0.0f;
            if (!parseFloat(value, degrees)) return fail("invalid steer angle");
            setSteerDeg(degrees);
        } else if (key == "paint") {
            std::vector<float> hsv;
            if (!parseFloatCsv(value, hsv) || hsv.size() != 3)
                return fail("paint must be hue,saturation,value");
            if (!setPaintHsv(glm::vec3(hsv[0], hsv[1], hsv[2])))
                return fail("paint change failed");
        } else if (key == "paintbase") {
            float base = 0.0f;
            if (!parseFloat(value, base)) return fail("invalid paint base");
            if (!setPaintBase(static_cast<int>(std::lround(base))))
                return fail("paint base change failed");
        } else if (key == "part") {
            const size_t at = value.find('@');
            const std::string left = at == std::string::npos ? value : value.substr(0, at);
            const std::string socket = at == std::string::npos ? std::string() : trim(value.substr(at + 1));
            const size_t colon = left.find(':');
            const std::string partId = left.substr(0, colon);
            const std::string variant = colon == std::string::npos ? std::string() : left.substr(colon + 1);
            if (socket.empty() || normalizedName(socket) == "all" ||
                normalizedName(socket) == "matching") {
                if (!applyPartToMatchingSockets(partId, variant, &commandError))
                    return fail("part=" + value + ": " + commandError);
            } else if (!applyPart(partId, variant, socket, &commandError)) {
                return fail("part=" + value + ": " + commandError);
            }
        } else if (key == "preview") {
            const size_t colon = value.find(':');
            const std::string partId = value.substr(0, colon);
            const std::string variant = colon == std::string::npos ? std::string() : value.substr(colon + 1);
            if (!previewPart(partId, variant, &commandError))
                return fail("preview=" + value + ": " + commandError);
        } else if (key == "clearpreview") {
            clearPartPreview();
        } else if (key == "creator") {
            if (!beginCustomization(value, "Captured Custom Vehicle", &commandError))
                return fail("creator=" + value + ": " + commandError);
        } else if (key == "reset") {
            restoreCompleteVehicle();
        } else if (key == "resetdef") {
            if (!resetActiveToDefinition())
                return fail("resetdef failed");
        } else if (key == "creatorparam" || key == "param") {
            const size_t sep = value.find_first_of(":=");
            if (sep == std::string::npos)
                return fail("creatorparam expects key:value");
            float number = 0.0f;
            if (!parseFloat(value.substr(sep + 1), number))
                return fail("invalid creatorparam value");
            if (!setCreatorParameter(value.substr(0, sep), number,
                                     &commandError))
                return fail("creatorparam=" + value + ": " + commandError);
            creatorChanged = true;
        } else if (key == "creatorparams" || key == "params") {
            for (const std::string& token : splitChar(value, ',')) {
                const std::string entry = trim(token);
                if (entry.empty()) continue;
                const size_t sep = entry.find_first_of(":=");
                if (sep == std::string::npos)
                    return fail("creatorparams expects key:value pairs");
                float number = 0.0f;
                if (!parseFloat(entry.substr(sep + 1), number))
                    return fail("invalid creatorparams value");
                if (!setCreatorParameter(entry.substr(0, sep), number,
                                         &commandError))
                    return fail("creatorparam=" + entry + ": " + commandError);
                creatorChanged = true;
            }
        } else if (key == "creatorreset") {
            if (!resetCreatorParameters(&commandError))
                return fail("creatorreset: " + commandError);
            creatorChanged = true;
        } else if (key == "undo") {
            if (!undoCreator(&commandError)) return fail("undo: " + commandError);
            creatorChanged = true;
        } else if (key == "redo") {
            if (!redoCreator(&commandError)) return fail("redo: " + commandError);
            creatorChanged = true;
        } else if (key == "paintpbr") {
            std::vector<float> values;
            if (!parseFloatCsv(value, values) || values.size() != 4)
                return fail("paintpbr must be roughness,metallic,clearcoat,clearcoatRoughness");
            if (!setPaintPbr(values[0], values[1], values[2], values[3]))
                return fail("paintpbr failed");
        } else if (key == "paintcolor") {
            std::vector<float> values;
            if (!parseFloatCsv(value, values) || values.size() != 3)
                return fail("paintcolor must be r,g,b");
            if (!setPaintColor(glm::vec3(values[0], values[1], values[2])))
                return fail("paintcolor failed");
        } else if (key == "adaptivedistance") {
            float distance = 0.0f;
            if (!parseFloat(value, distance) || distance < 0.0f)
                return fail("invalid adaptivedistance");
            adaptiveDistanceOverride_ = distance;
            ++revision_;
        } else if (key == "partsearch") {
            partSearch = value;
        } else if (key == "partcategory") {
            partCategoryFilter = value;
        } else if (key == "partcompatible") {
            if (normalizedName(value) == "0" ||
                normalizedName(value) == "false" ||
                normalizedName(value) == "off")
                partCompatibleOnly = false;
            else
                partCompatibleOnly = true;
        } else if (key == "partselect") {
            selectedPartId = value;
        } else if (key == "saveuser") {
            if (!saveActiveUser(&commandError))
                return fail("saveuser: " + commandError);
        } else if (key == "saveas") {
            if (!saveActiveAsNewUser(value.empty() ? "Captured User Vehicle"
                                                   : value,
                                      &commandError))
                return fail("saveas: " + commandError);
        } else if (key == "deleteuser") {
            if (!deleteUserVehicle(value, &commandError))
                return fail("deleteuser: " + commandError);
        } else {
            return fail("unknown scenario command: " + key);
        }
    }
    if (creatorChanged) {
        if (!flushCreatorRebuild(30.0)) {
            return fail("creator rebuild failed: " + creatorStatus_.message);
        }
    }
    if (error) error->clear();
    return true;
}
