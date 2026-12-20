#pragma once

#include <cstdint>
#include <string>

#include "src/core/animation/AnimationSceneRecipe.hpp"
#include "src/core/animation/AnimationSimulationConfig.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Execution backend for animation commands. The registry/runtime invoke this
// interface; implementations are the deterministic CPU host used by tests and
// the MyApp adapter used by Animation Studio/offline rendering. No octree or
// GPU state crosses this interface.
class AnimationSceneHost {
public:
    virtual ~AnimationSceneHost() = default;

    virtual const char* hostName() const = 0;
    virtual bool hostReset(const AnimationSceneRecipe& recipe, std::string* error) = 0;

    virtual bool hostConfigureScene(const std::string& domain,
                                    const geojson::Value& parameters,
                                    std::string* error) = 0;
    virtual bool hostLayerOperation(const std::string& operation,
                                    const std::string& layerId,
                                    const geojson::Value& parameters,
                                    std::string* error) = 0;
    virtual bool hostObjectOperation(const std::string& operation,
                                     const std::string& objectId,
                                     const geojson::Value& parameters,
                                     std::string* error) = 0;
    virtual bool hostMaterialOperation(const std::string& operation,
                                       const std::string& materialId,
                                       const geojson::Value& parameters,
                                       std::string* error) = 0;
    virtual bool hostBrushOperation(const std::string& operation,
                                    const std::string& brushId,
                                    const geojson::Value& parameters,
                                    std::string* error) = 0;
    virtual bool hostEnvironmentOperation(const std::string& operation,
                                          const std::string& target,
                                          const geojson::Value& parameters,
                                          std::string* error) = 0;
    virtual bool hostCameraOperation(const std::string& operation,
                                     const geojson::Value& parameters,
                                     std::string* error) = 0;
    virtual bool hostRenderOperation(const std::string& operation,
                                     const geojson::Value& parameters,
                                     std::string* error) = 0;
    virtual bool hostPropertyOperation(const std::string& operation,
                                       const std::string& target,
                                       const geojson::Value& parameters,
                                       std::string* error) = 0;
    virtual bool hostApplySimulation(const geojson::Value& simulationState,
                                     const AnimationSimulationConfig& config,
                                     std::string* error) = 0;

    // Optional read-back of a live brush record (used by command builders).
    virtual bool hostReadBrush(const std::string& brushId,
                               geojson::Value& entryOut) const {
        (void)brushId; (void)entryOut;
        return false;
    }
    // Stable hash of logical host state (never includes GPU/octree payload).
    virtual uint64_t hostLogicalStateHash() const { return 0; }
};
