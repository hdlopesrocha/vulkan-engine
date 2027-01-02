#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalComponentStyle.hpp"
#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

// Geometric/architectural interpretation of a historical style + regional
// tradition + typology. Derived from HistoricalDatabase records and regional
// presets; consumed by procedural components.
struct ArchitecturalStyleProfile {
    enum class RoofForm { Gable, Hip, CrossGable, FlatTerrace, SteepThatch, GableWithWing };
    enum class ChimneyForm { None, SimpleStone, Alentejo, Algarve, Madeira };
    enum class ShutterForm { None, Wooden, Lattice };
    enum class PlanForm { LinearSingleStorey, TwoStoreyNorthern, Courtyard, RomanDomus, AlentejoWing, AlgarveTerrace, MadeiraAframe, HalfTimberedHall, RenaissanceSymmetric };
    enum class StairForm { None, Interior, ExternalStone };

    std::string styleId;
    std::string regionId;
    std::string typologyId;
    std::string label;
    std::string constructionSummary;
    PlanForm planForm = PlanForm::LinearSingleStorey;
    RoofForm roofForm = RoofForm::Gable;
    ChimneyForm chimneyForm = ChimneyForm::SimpleStone;
    ShutterForm shutterForm = ShutterForm::Wooden;
    StairForm stairForm = StairForm::None;

    ArchitecturalMaterialRole wallRole = ArchitecturalMaterialRole::StoneWall;
    ArchitecturalMaterialRole upperWallRole = ArchitecturalMaterialRole::StoneWall;
    ArchitecturalMaterialRole roofRole = ArchitecturalMaterialRole::RoofTile;
    ArchitecturalMaterialRole floorRole = ArchitecturalMaterialRole::Paving;
    ArchitecturalMaterialRole trimRole = ArchitecturalMaterialRole::StoneTrim;
    ArchitecturalMaterialRole timberRole = ArchitecturalMaterialRole::Timber;
    ArchitecturalMaterialRole accentRole = ArchitecturalMaterialRole::Azulejo;

    bool whitewashed = false;
    bool exposedStone = true;
    bool volcanicStone = false;
    bool halfTimbered = false;
    bool earthWalls = false;
    bool azulejoAccent = false;
    bool balcony = false;
    bool veranda = false;
    bool exteriorStoneStair = false;
    bool hearth = true;
    bool cellar = false;
    bool attic = false;
    bool courtyard = false;
    bool peristyle = false;
    bool gardenHint = false;
    bool cistern = false;
    bool outbuilding = false;
    bool upperFloorOverhang = false;
    bool symmetricFacade = false;
    bool smallWindows = true;

    int defaultFloors = 1;
    float widthMin = 6.5f, widthMax = 10.0f;
    float depthMin = 5.5f, depthMax = 8.0f;
    float storeyHeightMin = 2.7f, storeyHeightMax = 3.2f;
    float wallThicknessMin = 0.45f, wallThicknessMax = 0.75f;
    float roofPitchMinDeg = 20.0f, roofPitchMaxDeg = 35.0f;
    float eaveOverhang = 0.35f;
    float doorWidthMin = 0.9f, doorWidthMax = 1.1f;
    float doorHeightMin = 2.0f, doorHeightMax = 2.15f;
    float windowWidthMin = 0.8f, windowWidthMax = 1.1f;
    float windowHeightMin = 1.1f, windowHeightMax = 1.5f;
    float ornamentDensity = 0.35f;
    float irregularity = 0.15f;

    // Component style parameters derived from this profile by
    // ArchitecturalStyleCatalog (still the single style source of truth).
    ArchitecturalComponentStyle componentStyle;

    std::vector<std::string> historicalMaterialIds;
    std::vector<std::string> compatibilityNotes;
    std::vector<std::string> provenance;
};
