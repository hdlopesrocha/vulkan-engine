#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/animation/AnimationSceneHost.hpp"

// Deterministic CPU scene host used by tests, imports and headless tools. Its
// complete state is a canonical logical JSON document: scene/recipe values,
// layers, objects, materials, brush records and immutable brush application
// snapshots, environment blocks, camera/render config and simulation output.
// It never stores octree nodes or generated GPU data.
class AnimationCpuSceneHost : public AnimationSceneHost {
public:
    AnimationCpuSceneHost();

    const char* hostName() const override { return "cpu-logical"; }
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

    const geojson::Value& document() const { return document_; }
    bool equals(const AnimationCpuSceneHost& other) const;
    bool hasBrush(const std::string& brushId) const;
    bool hasLayer(const std::string& layerId) const;
    bool hasObject(const std::string& objectId) const;
    bool readBrushEntry(const std::string& brushId, geojson::Value& out) const;
    size_t brushApplicationCount() const;
    const geojson::Value* brushApplication(size_t index) const;
    std::string serializeState() const;

private:
    geojson::Value document_;
};
