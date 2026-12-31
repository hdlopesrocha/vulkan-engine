#include "src/app/controllers/VehicleLabController.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <limits>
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
    if (result) ++revision_;
    return result;
}

bool VehicleLabController::setPaintHsv(const glm::vec3& hsv) {
    Instance* active = activeInstance();
    if (!active) return false;
    const bool result = active->assembly.setPaintHsv(hsv);
    if (result) ++revision_;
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
    for (size_t i = 0; i < instance.assembly.componentCount(); ++i) {
        VehicleComponent* component = instance.assembly.component(i);
        if (!component || component->isGroup()) continue;
        const bool selectedSubtree =
            inspectionMode_ == InspectionMode::IsolateSelected &&
            isInSelectedSubtree(instance.assembly, i);
        if (!categoryAllowed(inspectionMode_, component->category,
                             selectedSubtree)) {
            instance.assembly.setVisible(i, false);
        }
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
        selectFirstLeaf();
        if (inspectionMode_ != InspectionMode::Complete) {
            ensureSavedVisibility(active);
            applyInspectionFilter(active);
        }
    }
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
    glm::vec3 previewPlacement(3.2f, 0.0f, 0.0f);
    if (const Instance* active = activeInstance())
        previewPlacement += active->placementPosition;
    Instance preview;
    preview.definition = std::make_shared<const VehicleDocument>(*document);
    preview.assembly = VehicleAssembly(preview.definition);
    preview.placementPosition = previewPlacement;
    preview.label = "Preview: " + part->name;
    preview.uid = nextUid_++;
    preview.panelOpen.fill(0.0f);
    preview.panelTarget.fill(0.0f);
    preview.preview = true;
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
    return false;
}

bool VehicleLabController::viewPresetPose(ViewPreset preset, glm::vec3& position,
                                          glm::vec3& target) const {
    const Instance* active = activeInstance();
    if (!active) return false;
    float length = 4.6f;
    float width = 1.8f;
    float height = 1.5f;
    (void)VehicleCompatibility::configNumber(active->assembly.configuration(),
                                             "length", length);
    (void)VehicleCompatibility::configNumber(active->assembly.configuration(),
                                             "width", width);
    (void)VehicleCompatibility::configNumber(active->assembly.configuration(),
                                             "height", height);
    if (!(length > 0.5f)) length = 4.6f;
    if (!(width > 0.5f)) width = 1.8f;
    if (!(height > 0.5f)) height = 1.5f;
    const glm::vec3 center(0.0f, height * 0.45f, 0.0f);
    glm::vec3 localPosition = center;
    glm::vec3 localTarget = center;
    switch (preset) {
        case ViewPreset::Front:
            localPosition = center + glm::vec3(0.0f, height * 0.12f,
                                               length * 0.95f);
            break;
        case ViewPreset::Rear:
            localPosition = center + glm::vec3(0.0f, height * 0.12f,
                                               -length * 0.95f);
            break;
        case ViewPreset::Left:
            localPosition = center + glm::vec3(-length * 1.0f,
                                               height * 0.12f, 0.0f);
            break;
        case ViewPreset::Right:
            localPosition = center + glm::vec3(length * 1.0f,
                                               height * 0.12f, 0.0f);
            break;
        case ViewPreset::Top:
            localPosition = glm::vec3(0.0f, height * 4.8f, -length * 0.55f);
            localTarget = glm::vec3(0.0f, height * 0.22f, length * 0.12f);
            break;
        case ViewPreset::FrontThreeQuarter:
            localPosition = center +
                glm::vec3(width * 1.65f, height * 0.72f, length * 0.86f);
            break;
        case ViewPreset::RearThreeQuarter:
            localPosition = center +
                glm::vec3(width * 1.65f, height * 0.72f, -length * 0.86f);
            break;
        case ViewPreset::Interior:
            localPosition = glm::vec3(0.0f, height * 0.78f, -0.42f);
            localTarget = glm::vec3(0.0f, height * 0.62f, 1.05f);
            break;
        case ViewPreset::EngineBay:
            localPosition = glm::vec3(0.35f, height * 1.35f, length * 0.52f);
            localTarget = glm::vec3(0.0f, height * 0.42f, length * 0.18f);
            break;
        case ViewPreset::Underside:
            localPosition = glm::vec3(width * 0.9f, 0.17f, length * 0.45f);
            localTarget = glm::vec3(0.0f, height * 0.22f, 0.0f);
            break;
        case ViewPreset::Count:
            break;
    }
    const float yawRad = glm::radians(active->placementYawDeg);
    const glm::mat4 placement =
        glm::translate(glm::mat4(1.0f), active->placementPosition) *
        glm::rotate(glm::mat4(1.0f), yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
    position = glm::vec3(placement * glm::vec4(localPosition, 1.0f));
    target = glm::vec3(placement * glm::vec4(localTarget, 1.0f));
    return true;
}

bool VehicleLabController::applyScenario(const std::string& scenario,
                                         std::string* error,
                                         int* widgetSection) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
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
        } else {
            return fail("unknown scenario command: " + key);
        }
    }
    if (error) error->clear();
    return true;
}
