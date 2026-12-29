#pragma once

#include <string>
#include <vector>

#include "src/world/weather/WeatherLabCheckpoint.hpp"
#include "src/world/weather/WeatherLabExperiment.hpp"
#include "src/world/weather/WeatherLabSample.hpp"
#include "src/world/weather/WeatherRegion.hpp"

class WeatherEvolution;

// Weather & Climate Laboratory authoring/experiment model. Owns editable
// weather systems/regions and experiment/checkpoint state, applies them as
// external forcing to the shared WeatherEvolution, and provides live
// diagnostics/cross-sections plus versioned scenario persistence.
class WeatherLabModel {
public:
    WeatherLabModel() = default;

    // ── Authored systems (map) ───────────────────────────────────────────
    std::vector<WeatherRegion>& regions() { return regions_; }
    const std::vector<WeatherRegion>& regions() const { return regions_; }
    int selectedIndex() const { return selected_; }
    void select(int index);
    WeatherRegion* selected();
    const WeatherRegion* selected() const;
    int addRegion(WeatherRegionType type, float xKm, float zKm);
    bool removeSelected();
    int duplicateSelected();
    void clearRegions();

    // Applies region forcing to the shared evolution state/settings. Called
    // by WeatherSystem before the fixed-step evolution update.
    void applyForcing(WeatherEvolution& evolution, float dtSeconds);

    // ── Diagnostics ──────────────────────────────────────────────────────
    WeatherLabSample sampleAtmosphere(const WeatherEvolutionState& state,
                                      float xKm, float zKm,
                                      float altitudeM) const;
    std::vector<WeatherLabSample> sampleCrossSection(
        const WeatherEvolutionState& state, float xKm, float zKm,
        float altitudeMaxM, int samples) const;

    // ── Checkpoints and experiments ──────────────────────────────────────
    void captureCheckpoint(const WeatherEvolution& evolution,
                           const std::string& name);
    bool restoreCheckpoint(size_t index, WeatherEvolution& evolution);
    const std::vector<WeatherLabCheckpoint>& checkpoints() const {
        return checkpoints_;
    }
    void clearCheckpoints() { checkpoints_.clear(); }

    void captureExperiment(int slot, const WeatherEvolution& evolution);
    bool applyExperiment(int slot, WeatherEvolution& evolution);
    const WeatherLabExperiment& experiment(int slot) const {
        return experiments_[slot == 1 ? 1 : 0];
    }

    // ── Persistence (versioned JSON `.vkweatherlab`) ─────────────────────
    std::string serialize(const WeatherEvolution& evolution) const;
    bool deserialize(const std::string& json, WeatherEvolution& evolution,
                     std::string* error = nullptr);
    bool saveScenario(const std::string& path,
                      const WeatherEvolution& evolution,
                      std::string* error = nullptr) const;
    bool loadScenario(const std::string& path, WeatherEvolution& evolution,
                      std::string* error = nullptr);

    void resetAll();

private:
    static void sanitizeRegion(WeatherRegion& region) { region.sanitize(); }

    std::vector<WeatherRegion> regions_;
    int selected_ = -1;
    std::vector<WeatherLabCheckpoint> checkpoints_;
    WeatherLabExperiment experiments_[2];
};
