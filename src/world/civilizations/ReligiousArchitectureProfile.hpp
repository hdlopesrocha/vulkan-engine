#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalComponentStyle.hpp"
#include "src/world/civilizations/ArchitecturalMaterialRole.hpp"

// Geometric/architectural interpretation of a historical religious typology,
// tradition, style and region.
struct ReligiousArchitectureProfile {
    enum class PlanKind {
        Chapel, RomanesqueParish, GothicCathedral, ManuelineChurch,
        BaroqueChurch, OrthodoxCrossInSquare, MudejarChurch,
        ItalianRenaissanceChurch, MonasteryComplex, MosqueHypostyle,
        SynagogueHall
    };
    enum class VaultKind { TimberRoof, Barrel, Groin, RibVault, StarVault, DomeOnPendentiive, PendentiveDome, Artesonado };
    enum class TowerKind { None, BellGable, SingleTower, TwinTower, FacadeTowers, Minaret, Dome };
    enum class ApseKind { Rectangular, Semicircular, PolygonalAmbulatory, ArchedNiche };

    std::string styleId, regionId, typologyId, traditionId, label;
    PlanKind planKind = PlanKind::RomanesqueParish;
    VaultKind vaultKind = VaultKind::TimberRoof;
    TowerKind towerKind = TowerKind::BellGable;
    ApseKind apseKind = ApseKind::Semicircular;

    ArchitecturalMaterialRole wallRole = ArchitecturalMaterialRole::StoneWall;
    ArchitecturalMaterialRole roofRole = ArchitecturalMaterialRole::RoofTile;
    ArchitecturalMaterialRole floorRole = ArchitecturalMaterialRole::Paving;
    ArchitecturalMaterialRole trimRole = ArchitecturalMaterialRole::StoneTrim;
    ArchitecturalMaterialRole vaultRole = ArchitecturalMaterialRole::StoneWall;
    ArchitecturalMaterialRole glassRole = ArchitecturalMaterialRole::Glass;
    ArchitecturalMaterialRole accentRole = ArchitecturalMaterialRole::Azulejo;
    ArchitecturalMaterialRole goldRole = ArchitecturalMaterialRole::Timber;

    bool whitewashed = false;
    bool exposedStone = true;
    bool brickMasonry = false;
    bool buttresses = false;
    bool flyingButtresses = false;
    bool roseWindow = false;
    bool twinTowers = false;
    bool dome = false;
    bool pointedArches = false;
    bool roundArches = true;
    bool horseshoeArches = false;
    bool azulejoInterior = false;
    bool gildedRetable = false;
    bool manualineOrnament = false;
    bool transept = true;
    bool ambulatory = false;
    bool sideChapels = true;
    bool crypt = false;
    bool cloister = false;
    bool monastic = false;
    bool bellGable = false;
    bool westwork = false;
    bool iconostasis = false;
    bool minaret = false;
    bool bimah = false;
    bool stainedGlass = false;
    bool interiorFrescoes = false;
    bool statueNiches = true;

    int defaultTowers = 0;
    int defaultBays = 4;
    int defaultAisles = 0;
    float naveWidthMin = 6.5f, naveWidthMax = 9.5f;
    float bayLengthMin = 3.8f, bayLengthMax = 5.0f;
    float naveHeightMin = 6.0f, naveHeightMax = 9.0f;
    float wallThicknessMin = 0.7f, wallThicknessMax = 1.2f;
    float towerHeightMin = 14.0f, towerHeightMax = 22.0f;
    float roofPitchMinDeg = 25.0f, roofPitchMaxDeg = 40.0f;
    float decorationDensity = 0.4f;
    float apseDepth = 4.0f;
    float cloisterSize = 14.0f;

    // Component style parameters derived from this profile by
    // ReligiousStyleCatalog (still the single style source of truth).
    ArchitecturalComponentStyle componentStyle;

    std::vector<std::string> historicalMaterialIds;
    std::vector<std::string> provenance;
};
