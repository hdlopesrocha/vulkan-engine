#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "src/world/botanical/BotanicalAtmosphereSettings.hpp"
#include "src/world/botanical/BotanicalBarkProfile.hpp"
#include "src/world/botanical/BotanicalBranchProfile.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSample.hpp"
#include "src/world/botanical/BotanicalEnvironmentalSettings.hpp"
#include "src/world/botanical/BotanicalGrowthEnvironment.hpp"
#include "src/world/botanical/BotanicalGrowthPlayer.hpp"
#include "src/world/botanical/BotanicalGrowthProfile.hpp"
#include "src/world/botanical/BotanicalGrowthTimeline.hpp"
#include "src/world/botanical/BotanicalHabitatSample.hpp"
#include "src/world/botanical/BotanicalLeafProfile.hpp"
#include "src/world/botanical/BotanicalLodPolicy.hpp"
#include "src/world/botanical/BotanicalReproductiveProfile.hpp"
#include "src/world/botanical/BotanicalRootProfile.hpp"
#include "src/world/botanical/BotanicalRootTerrain.hpp"
#include "src/world/botanical/BotanicalSuccessionState.hpp"
#include "src/world/botanical/BotanicalVegetationStreamer.hpp"
#include "src/world/botanical/BotanicalWindSettings.hpp"
#include "src/world/botanical/BotanicalWoodProfile.hpp"
#include "src/world/trees/TreeParameters.hpp"

// Tree Lab section exposing the botanical engine foundations through the
// existing single TreeWidget (no second editor): species definition presets,
// bark/wood, leaf morphology + close-up preview, branch/root/reproductive
// layers, growth playback, wind, ground cover, ecology, LOD, lighting and
// forest atmosphere controls.
class BotanicalLabPanel {
public:
    void draw(tree::TreeParameters& params, bool& changed);

private:
    void initializeFromSpecies(const tree::TreeParameters& params);
    void drawSpeciesAndLayers(tree::TreeParameters& params, bool& changed);
    void drawBarkAndWood(tree::TreeParameters& params, bool& changed);
    void drawLeafMorphology(tree::TreeParameters& params, bool& changed);
    void drawBranchArchitecture(tree::TreeParameters& params, bool& changed);
    void drawRoots(tree::TreeParameters& params, bool& changed);
    void drawReproductive(tree::TreeParameters& params, bool& changed);
    void drawGrowth(tree::TreeParameters& params, bool& changed);
    void drawWind(tree::TreeParameters& params);
    void drawGroundCover();
    void drawEcology(tree::TreeParameters& params);
    void drawLodAndStreaming();
    void drawLighting(tree::TreeParameters& params);
    void drawAtmosphere();
    void drawEnvironmentAndPlanet();

    bool initialized_ = false;
    int speciesIndex_ = 0;
    int ageStageIndex_ = 2;
    int barkSpeciesIndex_ = 0;
    int leafSpeciesIndex_ = 0;
    int branchSpeciesIndex_ = 0;
    int rootSpeciesIndex_ = 0;
    int reproductiveSpeciesIndex_ = 0;
    int growthSpeciesIndex_ = 0;
    int windSpeciesIndex_ = 0;
    int groundSpeciesIndex_ = 0;
    int opticsSpeciesIndex_ = 0;
    int disturbanceIndex_ = 0;

    BotanicalBarkProfile bark_;
    BotanicalWoodProfile wood_;
    BotanicalLeafProfile leaf_;
    BotanicalBranchProfile branch_;
    BotanicalRootProfile root_;
    BotanicalReproductiveProfile reproductive_;
    BotanicalGrowthProfile growthProfile_;
    BotanicalGrowthTimeline growthTimeline_;
    BotanicalGrowthPlayer growthPlayer_;
    BotanicalGrowthEnvironment growthEnvironment_;
    BotanicalWindSettings wind_;
    BotanicalLodPolicy lodPolicy_;
    BotanicalVegetationStreamer streamer_;
    BotanicalRootTerrain rootTerrain_;
    BotanicalHabitatSample habitat_;
    BotanicalSuccessionState succession_;
    BotanicalEnvironmentalSettings environmentSettings_;
    BotanicalEnvironmentalSample environmentSample_;
    BotanicalEnvironmentalSample baselineEnvironmentSample_;
    bool hasEnvironmentBaseline_ = false;
    float environmentSeasonProgress_ = 0.35f;
    float environmentX_ = 600.0f;
    float environmentZ_ = 400.0f;
    int environmentSoilIndex_ = 2; // BotanicalSoilType::Loam
    BotanicalAtmosphereSettings atmosphere_;
    float seasonalProgress_ = 0.40f;
    float growthTime_ = 0.0f;
    float rootMoisture_ = 0.45f;
    float leafPreviewZoom_ = 1.0f;
    float windTime_ = 1.2f;
    float atmosphericTime_ = 3.0f;
    float streamerCameraZ_ = -20.0f;
    int groundLod_ = 0;
    int groundInstanceCount_ = 0;
    bool surfaceRootsVisible_ = true;
    float planetaryLat_ = 38.7f;
    float planetaryLon_ = -9.1f;
    float planetaryElevation_ = 150.0f;
    std::string statusText_;
};
