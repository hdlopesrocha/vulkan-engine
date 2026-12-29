#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/world/hydrology/HydrologyEvolutionConfig.hpp"
#include "src/world/hydrology/HydrologyEvolutionInput.hpp"
#include "src/world/hydrology/HydrologyEvolutionProgress.hpp"
#include "src/world/hydrology/HydrologyEvolutionResult.hpp"

// Deterministic CPU dynamic hydrological landscape simulator. Extends existing
// HydrologyField (drainage/river/lake analysis) and ErosionField (hydraulic/
// thermal/weathering/transport step) with meander migration/cutoff/oxbows,
// floodplain/flood/levee/soil evolution, grain-sorted sediment provenance,
// river incision/waterfall retreat, lake evolution, groundwater/wetlands and
// delta/coastal growth. Supports configurable long time periods via bounded
// effective steps, regional update bounds, pause/resume, cancellation,
// deterministic replay and named checkpoints.
class HydrologyEvolutionSimulator {
public:
    HydrologyEvolutionSimulator();
    ~HydrologyEvolutionSimulator();
    HydrologyEvolutionSimulator(HydrologyEvolutionSimulator&&) noexcept;
    HydrologyEvolutionSimulator& operator=(HydrologyEvolutionSimulator&&) noexcept;
    HydrologyEvolutionSimulator(const HydrologyEvolutionSimulator&) = delete;
    HydrologyEvolutionSimulator& operator=(const HydrologyEvolutionSimulator&) = delete;

    bool initialize(const HydrologyEvolutionConfig& config,
                    std::shared_ptr<const HeightFunction> initialTerrain,
                    const BoundingBox& bounds,
                    const HydrologyEvolutionInput& inputs = {});
    bool initialized() const;
    bool simulate(
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const HydrologyEvolutionProgress&)>&
            progress = {});
    bool step();
    bool simulateToStep(
        int stepIndex, const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const HydrologyEvolutionProgress&)>&
            progress = {});
    void pause();
    void resume();
    bool paused() const;
    bool complete() const;
    bool cancelled() const;
    int currentStep() const;
    int totalSteps() const;
    double effectiveTimeStepYears() const;
    const std::string& lastError() const;

    bool reset();
    bool replay(
        const std::atomic<bool>* cancel = nullptr,
        const std::function<void(const HydrologyEvolutionProgress&)>&
            progress = {});
    bool createCheckpoint(const std::string& name = "manual");
    bool restoreCheckpoint(const std::string& name);
    bool removeCheckpoint(const std::string& name);
    std::vector<std::string> checkpointNames() const;

    HydrologyEvolutionResult result() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
