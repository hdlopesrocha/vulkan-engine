#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/render/passes/wildlife/WildlifeRenderer.hpp"
#include "src/world/wildlife/WildlifeRenderSnapshot.hpp"
#include "src/world/wildlife/WildlifeSpeciesProfile.hpp"
#include "src/world/wildlife/ground/WildlifeGroundProvider.hpp"

class SceneDocument;

// Diagnostic-only capture runtime for the `wildlife-anatomy-baseline` scene.
// It builds an isolated immutable WildlifeRenderSnapshot (one species or the
// complete 13-species catalogue overview) from the real default catalogue and
// feeds it through the unmodified WildlifeRenderer into the shared
// DynamicSdfBodyGpu override. It never mutates WildlifeWorld state, profiles,
// population dynamics or renderer geometry; it exists solely to produce
// reproducible baseline screenshots for the anatomy audit.
class WildlifeBaselineRuntime {
public:
    struct CommandLine {
        bool enabled = false;
        std::string layout = "single";
        std::string speciesId = "red_deer";
        std::string behavior = "idle";
        float scale = 1.0f;
        float speedMps = 0.0f;
        float travelPhase = 0.0f;
        float altitudeMeters = 0.0f;
        int renderQuality = 2;
        float nearLodDistanceMeters = 1000.0f;
        float farLodDistanceMeters = 4000.0f;
        int maxRenderBodies = 2048;
        std::string layoutNote;
        bool terrainPatches = false;
    };

    bool configure(const SceneDocument* document);
    void build(const glm::mat4& viewProj, const glm::vec3& cameraPosition,
               std::vector<DynamicSdfBodyGpu>& outBodies);
    void reset();

    // Diagnostic-only Task 04 capture override: temporarily overrides the
    // behaviour/speed/phase/altitude of the diagnostic snapshot animals for
    // one /render query without touching WildlifeWorld, profiles or renderer
    // geometry. Thread-safe (transport thread sets, render thread reads).
    void setDiagnosticPoseOverride(bool hasBehavior,
                                   const std::string& behaviorKey,
                                   bool hasPhase, float phaseRad,
                                   bool hasSpeed, float speedMps,
                                   bool hasAltitude, float altitudeMeters,
                                   bool hasTerrainPatch = false,
                                   const std::string& terrainPatch = "",
                                   bool hasPosX = false, float posX = 0.0f,
                                   bool hasPosZ = false, float posZ = 0.0f);
    void clearDiagnosticPoseOverride();

    bool configured() const { return configured_; }
    const CommandLine& commandLine() const { return config_; }
    const std::vector<WildlifeRenderAnimal>& animals() const {
        return animals_;
    }
    const WildlifeRenderer::Stats& stats() const { return renderer_.stats(); }
    std::size_t bodyCount() const { return bodyCount_; }
    glm::vec3 boundsMin() const { return boundsMin_; }
    glm::vec3 boundsMax() const { return boundsMax_; }
    const std::string& summary() const { return summary_; }

private:
    static CommandLine parseConfig(const SceneDocument* document);

    struct DiagnosticOverride {
        bool enabled = false;
        bool hasBehavior = false;
        std::uint8_t behavior = 0u;
        bool hasPhase = false;
        float phaseRad = 0.0f;
        bool hasSpeed = false;
        float speedMps = 0.0f;
        bool hasAltitude = false;
        float altitudeMeters = 0.0f;
        bool hasTerrainPatch = false;
        std::string terrainPatch;
        bool hasPosX = false;
        float posX = 0.0f;
        bool hasPosZ = false;
        float posZ = 0.0f;
    };

    std::mutex diagnosticOverrideMutex_;
    DiagnosticOverride diagnosticOverride_;

    const SceneDocument* configuredDocument_ = nullptr;
    bool configured_ = false;
    bool loggedBuild_ = false;
    std::size_t lastLoggedBodies_ = static_cast<std::size_t>(-1);
    CommandLine config_;
    std::vector<WildlifeRenderAnimal> animals_;
    std::vector<const WildlifeSpeciesProfile*> animalProfiles_;
    WildlifeRenderer renderer_;
    std::shared_ptr<const WildlifeGroundProvider> groundProvider_;
    std::vector<WildlifeSpeciesProfile> displayProfiles_;
    float displayProfileScale_ = 0.0f;
    std::uint64_t lastDiagSignature_ = 0u;
    std::size_t bodyCount_ = 0u;
    glm::vec3 boundsMin_{0.0f};
    glm::vec3 boundsMax_{0.0f};
    std::string summary_;
};
