#pragma once

#include <map>
#include <string>
#include <vector>

#include "src/core/animation/AnimationSceneHost.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

class MyApp;

// MyApp adapter for the animation command runtime. It translates logical
// recipe/command operations to the live scene, weather/lighting/camera/render
// state and the existing octree brush apply helper. Brush records are keyed by
// stable string ids and never read the selected UI brush entry at replay time.
class AnimationAppSceneHost : public AnimationSceneHost {
public:
    explicit AnimationAppSceneHost(MyApp* app) : app_(app) {}

    const char* hostName() const override { return "myapp-live"; }
    bool hostReset(const AnimationSceneRecipe& recipe, std::string* error) override;
    bool hostConfigureScene(const std::string& domain,
                            const geojson::Value& parameters,
                            std::string* error) override;
    bool hostLayerOperation(const std::string& operation,
                            const std::string& layerId,
                            const geojson::Value& parameters,
                            std::string* error) override;
    bool hostObjectOperation(const std::string& operation,
                             const std::string& objectId,
                             const geojson::Value& parameters,
                             std::string* error) override;
    bool hostMaterialOperation(const std::string& operation,
                               const std::string& materialId,
                               const geojson::Value& parameters,
                               std::string* error) override;
    bool hostBrushOperation(const std::string& operation,
                            const std::string& brushId,
                            const geojson::Value& parameters,
                            std::string* error) override;
    bool hostEnvironmentOperation(const std::string& operation,
                                  const std::string& target,
                                  const geojson::Value& parameters,
                                  std::string* error) override;
    bool hostCameraOperation(const std::string& operation,
                             const geojson::Value& parameters,
                             std::string* error) override;
    bool hostRenderOperation(const std::string& operation,
                             const geojson::Value& parameters,
                             std::string* error) override;
    bool hostPropertyOperation(const std::string& operation,
                               const std::string& target,
                               const geojson::Value& parameters,
                               std::string* error) override;
    bool hostApplySimulation(const geojson::Value& simulationState,
                             const AnimationSimulationConfig& config,
                             std::string* error) override;
    bool hostReadBrush(const std::string& brushId,
                       geojson::Value& entryOut) const override;
    uint64_t hostLogicalStateHash() const override;

    const BrushEntry* findBrush(const std::string& brushId) const;
    const geojson::Value& renderSettingsOverrides() const { return renderSettings_; }
    const geojson::Value& simulationState() const { return simulationState_; }
    size_t appliedBrushCount() const { return brushApplications_.size(); }

private:
    bool applyEnvironment(const std::string& operation, const std::string& target,
                          const geojson::Value& parameters, std::string* error);
    bool applySimulationState(const geojson::Value& stateJson, std::string* error);
    void rebuildLogicalSidecar();
    int resolveLayer(const std::string& layerId) const;

    MyApp* app_ = nullptr;
    std::map<std::string, BrushEntry> brushes_;
    std::map<std::string, int> layers_;
    geojson::Value objects_;
    geojson::Value materials_;
    geojson::Value properties_;
    geojson::Value renderSettings_;
    geojson::Value simulationState_;
    std::vector<geojson::Value> brushApplications_;
    std::string sceneDomain_;
};
