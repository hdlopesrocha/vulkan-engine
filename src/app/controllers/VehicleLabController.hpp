#pragma once

#include <array>
#include <cstdint>
#include <future>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/vehicles/VehicleAssembly.hpp"
#include "src/world/vehicles/VehicleLibrary.hpp"
#include "src/world/vehicles/VehiclePartLibrary.hpp"
#include "src/world/vehicles/VehicleParametricGenerator.hpp"
#include "src/world/vehicles/VehicleParametricRecipe.hpp"

// Application-side owner of the Vehicle Lab runtime: loads the vehicle and
// component libraries, maintains one or more independent vehicle instances,
// applies inspection modes, opening/wheel/steering interactions and creator
// operations. It is Vulkan-free and directly CPU-testable; the octree stamping
// and camera application are performed by thin MyApp hooks.
class VehicleLabController {
public:
    enum class InspectionMode {
        Complete = 0,
        Exterior,
        Chassis,
        WheelsBrakes,
        Suspension,
        Steering,
        Drivetrain,
        Transmission,
        EngineBay,
        Interior,
        Exhaust,
        IsolateSelected,
        Count
    };

    enum class OpenablePanel {
        DriverDoor = 0,
        PassengerDoor,
        RearLeftDoor,
        RearRightDoor,
        Bonnet,
        BootLid,
        Count
    };

    enum class ViewPreset {
        Front = 0,
        Rear,
        Left,
        Right,
        Top,
        FrontThreeQuarter,
        RearThreeQuarter,
        Interior,
        EngineBay,
        Underside,
        Preview,
        Count
    };

    enum class CreatorBuildState {
        Idle = 0,
        Pending,
        Rebuilding,
        Ready,
        Error
    };

    struct CreatorStatus {
        CreatorBuildState state = CreatorBuildState::Idle;
        std::string message;
        uint64_t requestedToken = 0;
        uint64_t completedToken = 0;
        uint64_t staleDiscarded = 0;
    };

    struct CreatorParameterInfo {
        const char* key;
        const char* label;
        const char* unit;
        float minValue;
        float maxValue;
    };

    struct CreatorRegenOutcome {
        bool ok = false;
        std::string error;
        uint64_t token = 0;
        uint64_t instanceUid = 0;
        VehicleParametricRecipe recipe;
        VehicleDocument document;
    };

    struct Instance {
        std::shared_ptr<const VehicleDocument> definition;
        VehicleAssembly assembly;
        glm::vec3 placementPosition{0.0f};
        float placementYawDeg = 0.0f;
        std::string label;
        uint64_t uid = 0;
        std::vector<bool> savedVisibility;
        std::vector<bool> savedEnabled;
        bool hasSavedVisibility = false;
        std::vector<VehicleComponent> baseTransforms;
        std::array<float, static_cast<size_t>(OpenablePanel::Count)> panelOpen{};
        std::array<float, static_cast<size_t>(OpenablePanel::Count)> panelTarget{};
        float wheelRotationDeg = 0.0f;
        float steerDeg = 0.0f;
        bool preview = false;

        // Parametric creator state.
        bool hasRecipe = false;
        VehicleParametricRecipe recipe;
        std::shared_ptr<const VehicleDocument> parametricTemplate;
        bool dirty = false;
        std::vector<VehicleParametricRecipe> undoStack;
        std::vector<VehicleParametricRecipe> redoStack;
        std::vector<std::string> incompatibilities;
    };

    VehicleLabController();

    // Scene binding: parses an inline sceneConfiguration.vehicle recipe or
    // loads the default vehicle from sceneConfiguration.vehicleLibrary.
    bool configure(const geojson::Value& sceneConfiguration);
    void clear();
    bool configured() const { return configured_; }
    const std::string& error() const { return error_; }

    VehicleLibrary& vehicleLibrary() { return vehicleLibrary_; }
    const VehicleLibrary& vehicleLibrary() const { return vehicleLibrary_; }
    VehiclePartLibrary& partLibrary() { return partLibrary_; }
    const VehiclePartLibrary& partLibrary() const { return partLibrary_; }
    bool reloadLibraries(std::string* error = nullptr);

    // Instances.
    size_t instanceCount() const { return instances_.size(); }
    const Instance* instance(size_t index) const;
    Instance* instance(size_t index);
    const Instance* activeInstance() const;
    Instance* activeInstance();
    size_t activeInstanceIndex() const { return activeInstance_; }
    bool setActiveInstance(size_t index);
    VehicleAssembly* activeAssembly();
    const VehicleAssembly* activeAssembly() const;
    bool addInstanceFromLibrary(const std::string& vehicleId,
                                const glm::vec3& placementPosition = glm::vec3(0.0f),
                                float placementYawDeg = 0.0f,
                                std::string* error = nullptr);
    bool loadVehicleIntoActive(const std::string& vehicleId,
                               std::string* error = nullptr);
    bool removeActiveInstance();
    bool setActivePlacement(const glm::vec3& position, float yawDeg);

    // Selection / editing.
    int selectedIndex() const { return selected_; }
    void select(int componentIndex);
    bool setVisible(size_t index, bool visible);
    bool setEnabled(size_t index, bool enabled);
    bool setPosition(size_t index, const glm::vec3& position);
    bool setRotationDeg(size_t index, const glm::vec3& rotationDeg);
    bool setScale(size_t index, const glm::vec3& scale);
    bool setMaterial(size_t index, const std::string& materialName);
    bool setPaintHsv(const glm::vec3& hsv);
    bool setPaintBase(int base);
    bool setMaterialHsv(const std::string& materialName, const glm::vec3& hsv);
    bool setPaintColor(const glm::vec3& albedo);
    bool setPaintPbr(float roughness, float metallic, float clearcoat,
                     float clearcoatRoughness);
    bool setMaterialAppearance(const std::string& materialName,
                               const glm::vec3& albedo, float roughness,
                               float metallic, float clearcoat,
                               float clearcoatRoughness, float transmission,
                               float ior, float microVariation);
    bool isActiveDirty() const;
    bool isActiveBuiltIn() const;
    void markActiveDirty();
    bool componentBounds(size_t index, glm::vec3& center, float& radius) const;
    bool vehicleBounds(glm::vec3& center, float& radius) const;
    bool focusBounds(glm::vec3& center, float& radius) const;

    // Inspection modes (reversible visibility/enabled filtering).
    InspectionMode inspectionMode() const { return inspectionMode_; }
    void setInspectionMode(InspectionMode mode);
    static const char* inspectionModeName(InspectionMode mode);
    static bool inspectionModeFromName(const std::string& name,
                                       InspectionMode& out);
    void restoreCompleteVehicle();
    bool resetActiveToDefinition();

    // Interaction: opening panels, wheel spin, front steering.
    bool setPanelTarget(OpenablePanel panel, bool open);
    bool togglePanel(OpenablePanel panel);
    bool setPanelOpenImmediate(OpenablePanel panel, float amount);
    float panelOpen(OpenablePanel panel) const;
    bool panelTarget(OpenablePanel panel) const;
    static const char* panelName(OpenablePanel panel);
    void setWheelRotationDeg(float degrees);
    void rotateWheels(float deltaDegrees);
    float wheelRotationDeg() const;
    void setSteerDeg(float degrees);
    float steerDeg() const;
    float steeringWheelDeg() const;
    bool update(float deltaTimeSeconds);
    void resetInteractions();

    // Creator / library management.
    bool beginCustomization(const std::string& templateVehicleId,
                            const std::string& newName,
                            std::string* error = nullptr);
    bool saveActiveAsNewUser(const std::string& newName, std::string* error = nullptr);
    bool saveActiveUser(std::string* error = nullptr);
    bool deleteUserVehicle(const std::string& vehicleId,
                           std::string* error = nullptr);
    bool renameActive(const std::string& newName);
    std::vector<std::string> socketNames() const;
    bool socketPosition(const std::string& socket, std::string& parent,
                        glm::vec3& position) const;
    VehicleCompatibilityResult canApplyPart(const std::string& partId,
                                            const std::string& socket) const;
    bool applyPart(const std::string& partId, const std::string& variant,
                   const std::string& socket, std::string* error = nullptr);
    bool applyPartToMatchingSockets(const std::string& partId,
                                    const std::string& variant,
                                    std::string* error = nullptr);
    bool supportsAnySocket(const std::string& partId) const;
    std::string partSlotSummary(const std::string& partId) const;
    bool previewPart(const std::string& partId, const std::string& variant,
                     std::string* error = nullptr);
    void clearPartPreview();
    bool hasPartPreview() const;
    bool previewBounds(glm::vec3& center, float& radius) const;

    // Parametric Creator: scoped parameters regenerate real geometry on a
    // background worker with stale-result rejection. UI/controller never block
    // on the regeneration compute; update() polls and publishes atomically.
    static const std::vector<CreatorParameterInfo>& creatorParameterSpecs();
    bool beginCreatorRecipe();
    bool setCreatorParameter(const std::string& key, float value,
                             std::string* error = nullptr);
    bool setCreatorParameters(
        const std::vector<std::pair<std::string, float>>& values,
        std::string* error = nullptr);
    bool resetCreatorParameters(std::string* error = nullptr);
    bool undoCreator(std::string* error = nullptr);
    bool redoCreator(std::string* error = nullptr);
    bool canUndoCreator() const;
    bool canRedoCreator() const;
    bool flushCreatorRebuild(double timeoutSeconds = 30.0);
    CreatorStatus creatorStatus() const { return creatorStatus_; }
    bool creatorBusy() const {
        return creatorStatus_.state == CreatorBuildState::Pending ||
               creatorStatus_.state == CreatorBuildState::Rebuilding;
    }
    bool activeRecipe(VehicleParametricRecipe& out) const;
    bool currentCreatorRecipe(VehicleParametricRecipe& out) const;
    const std::vector<std::string>& activeIncompatibilities() const;
    void setAdaptiveDistanceOverride(float distance) {
        adaptiveDistanceOverride_ = distance;
    }
    float adaptiveDistanceOverride() const { return adaptiveDistanceOverride_; }

    // Headless/user UI state shared with the widget and capture control.
    std::string partSearch;
    std::string partCategoryFilter;
    bool partCompatibleOnly = true;
    std::string selectedPartId;
    void setPartFilter(const std::string& search, const std::string& category,
                       bool compatibleOnly);
    void selectPart(const std::string& partId);

    // Camera view presets in vehicle-local coordinates, transformed by the
    // active instance placement.
    static const char* viewPresetName(ViewPreset preset);
    static bool viewPresetFromName(const std::string& name, ViewPreset& out);
    bool viewPresetPose(ViewPreset preset, glm::vec3& position,
                        glm::vec3& target) const;

    // Headless validation/capture scenario control: semicolon-separated
    // key=value commands (vehicle=, inspection=, panel=, wheel=, steer=,
    // paint=, part=, preview=, creator=, select=, active=, instance=,
    // placement=, reset, resetdef, clearpreview, widgetsection=). Camera view
    // and widget section commands are handled by the app shell; the controller
    // reports a widget section index through widgetSection when present.
    bool applyScenario(const std::string& scenario, std::string* error = nullptr,
                       int* widgetSection = nullptr);
    static bool openablePanelFromName(const std::string& name,
                                      OpenablePanel& out);

    uint64_t revision() const { return revision_; }
    void markChanged() { ++revision_; }

private:
    void installInstance(std::shared_ptr<const VehicleDocument> definition,
                         const glm::vec3& position, float yawDeg,
                         const std::string& label);
    void captureBaseTransforms(Instance& instance);
    void applyInteraction(Instance& instance);
    void applyInspectionFilter(Instance& instance);
    void ensureSavedVisibility(Instance& instance);
    bool categoryAllowed(InspectionMode mode, VehicleComponentCategory category,
                         bool isSelectedSubtree) const;
    bool isInSelectedSubtree(const VehicleAssembly& assembly, size_t index) const;
    std::string uniqueUserId(const std::string& base) const;
    void selectFirstLeaf();
    void clearCreatorJob();
    void launchCreatorJob(const VehicleParametricRecipe& recipe,
                          uint64_t token, uint64_t instanceUid);
    bool applyCreatorOutcome(CreatorRegenOutcome& outcome, std::string* error);
    void preserveMaterialsAndParts(VehicleDocument& generated,
                                   Instance& active,
                                   std::vector<std::string>* notes);
    void pollCreatorJob();

    VehicleLibrary vehicleLibrary_;
    VehiclePartLibrary partLibrary_;
    std::vector<Instance> instances_;
    size_t activeInstance_ = 0;
    int selected_ = -1;
    InspectionMode inspectionMode_ = InspectionMode::Complete;
    bool configured_ = false;
    std::string error_;
    uint64_t nextUid_ = 1;
    uint64_t revision_ = 1;
    float adaptiveDistanceOverride_ = -1.0f;

    CreatorStatus creatorStatus_;
    std::future<CreatorRegenOutcome> creatorFuture_;
    bool creatorFutureValid_ = false;
    uint64_t creatorInFlightToken_ = 0;
    uint64_t creatorDesiredToken_ = 0;
    uint64_t creatorInstanceUid_ = 0;
    VehicleParametricRecipe creatorDesiredRecipe_;
    bool creatorDesiredValid_ = false;
    int creatorHistoryMode_ = 0; // 0 new edit, 1 undo, 2 redo
};
