#include "src/world/civilizations/ReligiousStyleCatalog.hpp"

#include <algorithm>

namespace {
ArchitecturalComponentStyle religiousComponentStyleForProfile(
    const ReligiousArchitectureProfile& p) {
    ArchitecturalComponentStyle s;
    s.ornamentDensity = std::clamp(p.decorationDensity, 0.0f, 1.5f);
    s.deepReveals = true;
    s.framedWindows = true;
    s.revealDepth = std::clamp(0.10f + 0.12f * s.ornamentDensity, 0.10f, 0.22f);
    if (p.pointedArches) s.arch = ArchitecturalComponentStyle::ArchKind::Pointed;
    else if (p.horseshoeArches) s.arch = ArchitecturalComponentStyle::ArchKind::Horseshoe;
    else if (p.roundArches) s.arch = ArchitecturalComponentStyle::ArchKind::Semicircular;
    else s.arch = ArchitecturalComponentStyle::ArchKind::Flat;

    if (p.styleId == "portuguese-romanesque" ||
        p.styleId == "european-romanesque") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Romanesque;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Romanesque;
        s.pilasters = true; s.quoins = true; s.stringCourses = true;
        s.doubleDoors = false;
    } else if (p.styleId == "portuguese-gothic" || p.styleId == "gothic" ||
               p.styleId == "cistercian-gothic") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Gothic;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Gothic;
        s.pilasters = true; s.quoins = true; s.stringCourses = true;
        s.doubleDoors = true;
    } else if (p.styleId == "portuguese-manueline") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Manueline;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Manueline;
        s.pilasters = true; s.quoins = true; s.stringCourses = true;
        s.azulejoPanels = p.azulejoInterior;
        s.doubleDoors = true;
    } else if (p.styleId == "portuguese-baroque" || p.styleId == "baroque" ||
               p.styleId == "rococo" || p.styleId == "pombaline" ||
               p.styleId == "portuguese-mannerist") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Baroque;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Baroque;
        s.pilasters = true; s.quoins = false;
        s.stringCourses = true;
        s.azulejoPanels = p.azulejoInterior;
        s.doubleDoors = true;
    } else if (p.styleId == "italian-renaissance") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Corinthian;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Classical;
        s.pilasters = true; s.quoins = false; s.stringCourses = true;
        s.doubleDoors = true;
    } else if (p.styleId == "byzantine") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Composite;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Classical;
        s.pilasters = true; s.quoins = false; s.stringCourses = true;
        s.doubleDoors = true;
    } else if (p.styleId == "islamic-iberian" || p.styleId == "mudejar") {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Islamic;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Islamic;
        s.pilasters = true; s.quoins = false; s.stringCourses = true;
        s.azulejoPanels = true;
        s.doubleDoors = false;
    } else {
        s.column = ArchitecturalComponentStyle::ColumnOrder::Romanesque;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Plain;
        s.pilasters = true;
        s.stringCourses = false;
    }
    if (!p.exposedStone && !p.brickMasonry) s.quoins = false;
    return s;
}
}  // namespace

std::vector<std::string> ReligiousStyleCatalog::supportedConfigurations() {
    return {"portuguese-romanesque-rural", "portuguese-gothic", "portuguese-manueline",
            "portuguese-baroque", "french-gothic-cathedral", "byzantine-church",
            "spanish-mudejar-church", "italian-renaissance-church", "medieval-monastery"};
}

ReligiousArchitectureProfile ReligiousStyleCatalog::resolve(
    const HistoricalDatabase& db, const ReligiousBuildingConfig& cfg) {
    ReligiousArchitectureProfile p;
    p.styleId = cfg.styleId.empty() ? "portuguese-romanesque" : cfg.styleId;
    p.regionId = cfg.regionId.empty() ? "portugal-minho" : cfg.regionId;
    p.typologyId = cfg.typologyId.empty() ? "parish-church" : cfg.typologyId;
    p.traditionId = religiousTraditionName(cfg.tradition);
    p.label = p.regionId;
    const ReligiousArchitectureProfile defaults;
    p.historicalMaterialIds = defaults.historicalMaterialIds;

    const HistoricalStyle* style = db.findStyle(p.styleId);
    if (style) {
        p.provenance.push_back("style:" + style->id);
        p.decorationDensity = style->evidence.confidence * 0.5f;
        p.historicalMaterialIds = style->characteristics.materialIds;
    } else {
        p.provenance.push_back("style:fallback:" + p.styleId);
    }
    const bool isCathedralLike = p.typologyId == "cathedral" || p.typologyId == "basilica";
    const bool isMonastery = p.typologyId == "monastery" || p.typologyId == "abbey" ||
                             p.typologyId == "convent" || cfg.monastery || cfg.cloister;
    const bool isChapel = p.typologyId == "rural-chapel" || p.typologyId == "chapel" ||
                          p.typologyId == "hermitage" || p.typologyId == "shrine";
    const bool isParish = p.typologyId == "parish-church" || p.typologyId == "collegiate-church";

    if (p.styleId == "portuguese-romanesque" || p.styleId == "european-romanesque" ||
        p.styleId == "cistercian-gothic") {
        p.planKind = isChapel ? ReligiousArchitectureProfile::PlanKind::Chapel
                              : ReligiousArchitectureProfile::PlanKind::RomanesqueParish;
        p.vaultKind = isMonastery ? ReligiousArchitectureProfile::VaultKind::Barrel
                                  : ReligiousArchitectureProfile::VaultKind::TimberRoof;
        p.towerKind = isChapel ? ReligiousArchitectureProfile::TowerKind::BellGable
                               : (isCathedralLike ? ReligiousArchitectureProfile::TowerKind::TwinTower
                                                  : ReligiousArchitectureProfile::TowerKind::SingleTower);
        p.apseKind = ReligiousArchitectureProfile::ApseKind::Semicircular;
        p.wallRole = (p.regionId == "portugal-estremadura" || p.regionId == "portugal-beira") &&
                             (p.styleId == "portuguese-romanesque")
                         ? ArchitecturalMaterialRole::StoneWall
                         : ArchitecturalMaterialRole::StoneWall;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.exposedStone = true; p.whitewashed = false;
        p.wallThicknessMin = 0.75f; p.wallThicknessMax = 1.25f;
        p.naveWidthMin = isChapel ? 5.0f : 7.0f;
        p.naveWidthMax = isChapel ? 6.5f : 9.5f;
        p.naveHeightMin = isChapel ? 4.8f : 6.5f;
        p.naveHeightMax = isChapel ? 6.2f : 9.0f;
        p.bayLengthMin = 3.8f; p.bayLengthMax = 5.0f;
        p.defaultBays = isCathedralLike ? 6 : (isMonastery ? 5 : 4);
        p.defaultAisles = isCathedralLike ? 2 : (isMonastery ? 2 : (isParish ? 1 : 0));
        p.transept = isCathedralLike || isMonastery || isParish;
        p.buttresses = true; p.roseWindow = isCathedralLike || !isChapel;
        p.sideChapels = !isChapel; p.bellGable = isChapel;
        p.defaultTowers = p.towerKind == ReligiousArchitectureProfile::TowerKind::TwinTower ? 2 :
                          (p.towerKind == ReligiousArchitectureProfile::TowerKind::SingleTower ? 1 : 0);
        p.towerHeightMin = 12.0f; p.towerHeightMax = 22.0f;
        p.roofPitchMinDeg = 24.0f; p.roofPitchMaxDeg = 38.0f;
        p.decorationDensity = isChapel ? 0.25f : 0.45f;
        if (p.styleId == "portuguese-romanesque") {
            p.label = "Portuguese Romanesque";
            p.provenance.push_back("regional-tradition:granite-or-limestone fortress church, carved portal, rose window");
        }
    } else if (p.styleId == "portuguese-gothic" ||
               (p.styleId == "gothic" && (p.regionId == "portugal" || p.regionId.rfind("portugal", 0) == 0))) {
        p.planKind = isCathedralLike ? ReligiousArchitectureProfile::PlanKind::GothicCathedral
                                     : ReligiousArchitectureProfile::PlanKind::ManuelineChurch;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::RibVault;
        p.towerKind = isCathedralLike ? ReligiousArchitectureProfile::TowerKind::TwinTower
                                      : ReligiousArchitectureProfile::TowerKind::SingleTower;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::PolygonalAmbulatory;
        p.wallRole = ArchitecturalMaterialRole::StoneWall;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.vaultRole = ArchitecturalMaterialRole::StoneWall;
        p.pointedArches = true; p.roundArches = false;
        p.buttresses = true; p.flyingButtresses = isCathedralLike || isMonastery;
        p.stainedGlass = true; p.roseWindow = true; p.sideChapels = true;
        p.transept = true; p.ambulatory = isCathedralLike;
        p.naveWidthMin = 8.0f; p.naveWidthMax = 12.0f;
        p.naveHeightMin = 12.0f; p.naveHeightMax = 18.0f;
        p.bayLengthMin = 5.0f; p.bayLengthMax = 6.5f;
        p.defaultBays = isCathedralLike ? 7 : 5;
        p.defaultAisles = isCathedralLike ? 2 : 1;
        p.defaultTowers = p.towerKind == ReligiousArchitectureProfile::TowerKind::TwinTower ? 2 : 1;
        p.towerHeightMin = 22.0f; p.towerHeightMax = 40.0f;
        p.wallThicknessMin = 0.8f; p.wallThicknessMax = 1.3f;
        p.roofPitchMinDeg = 32.0f; p.roofPitchMaxDeg = 45.0f;
        p.decorationDensity = 0.55f;
        p.label = "Portuguese Gothic";
        p.provenance.push_back("regional-tradition:Cistercian sobriety, fortress-like granite, Manueline transition");
    } else if (p.styleId == "portuguese-manueline") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::ManuelineChurch;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::StarVault;
        p.towerKind = isCathedralLike ? ReligiousArchitectureProfile::TowerKind::TwinTower
                                      : ReligiousArchitectureProfile::TowerKind::SingleTower;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::PolygonalAmbulatory;
        p.wallRole = (p.regionId == "portugal-estremadura" || p.regionId == "portugal-beira")
                         ? ArchitecturalMaterialRole::StoneWall
                         : ArchitecturalMaterialRole::StoneWall;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.pointedArches = true; p.roundArches = true;
        p.buttresses = true; p.flyingButtresses = isCathedralLike;
        p.roseWindow = true; p.stainedGlass = true; p.sideChapels = true;
        p.transept = true; p.ambulatory = true; p.manualineOrnament = true;
        p.azulejoInterior = true; p.gildedRetable = true; p.cloister = true;
        p.naveWidthMin = 9.0f; p.naveWidthMax = 13.0f;
        p.naveHeightMin = 14.0f; p.naveHeightMax = 21.0f;
        p.bayLengthMin = 5.5f; p.bayLengthMax = 7.0f;
        p.defaultBays = 6; p.defaultAisles = 2;
        p.defaultTowers = p.towerKind == ReligiousArchitectureProfile::TowerKind::TwinTower ? 2 : 1;
        p.towerHeightMin = 24.0f; p.towerHeightMax = 42.0f;
        p.wallThicknessMin = 0.9f; p.wallThicknessMax = 1.4f;
        p.roofPitchMinDeg = 30.0f; p.roofPitchMaxDeg = 42.0f;
        p.decorationDensity = 0.9f;
        p.historicalMaterialIds = {"limestone", "granite", "lime-plaster", "terracotta-tile",
                                   "azulejo", "glass", "timber", "wrought-iron"};
        p.label = "Manueline";
        p.provenance.push_back("regional-tradition:naturalistic/maritime carving, composite rib vaults, Renaissance cloister");
    } else if (p.styleId == "portuguese-mannerist" || p.styleId == "portuguese-baroque" ||
               p.styleId == "baroque" || p.styleId == "rococo" || p.styleId == "pombaline") {
        p.planKind = (p.regionId == "portugal" || p.regionId.rfind("portugal", 0) == 0)
                         ? ReligiousArchitectureProfile::PlanKind::BaroqueChurch
                         : ReligiousArchitectureProfile::PlanKind::BaroqueChurch;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::Barrel;
        p.towerKind = isChapel ? ReligiousArchitectureProfile::TowerKind::BellGable
                               : ReligiousArchitectureProfile::TowerKind::TwinTower;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::Semicircular;
        p.wallRole = ArchitecturalMaterialRole::Whitewash;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.azulejoInterior = true; p.gildedRetable = true;
        p.whitewashed = true; p.exposedStone = false;
        p.buttresses = true; p.roseWindow = false; p.stainedGlass = true;
        p.sideChapels = true; p.transept = !isParish || isCathedralLike;
        p.dome = isCathedralLike || isMonastery || cfg.dome;
        p.naveWidthMin = 8.0f; p.naveWidthMax = 12.0f;
        p.naveHeightMin = 10.0f; p.naveHeightMax = 16.0f;
        p.bayLengthMin = 4.8f; p.bayLengthMax = 6.2f;
        p.defaultBays = isCathedralLike ? 6 : 4;
        p.defaultAisles = isCathedralLike ? 2 : (isParish ? 1 : 0);
        p.defaultTowers = isChapel ? 0 : 2;
        p.towerHeightMin = 18.0f; p.towerHeightMax = 32.0f;
        p.roofPitchMinDeg = 22.0f; p.roofPitchMaxDeg = 34.0f;
        p.decorationDensity = p.styleId == "rococo" ? 0.85f : 0.7f;
        p.historicalMaterialIds = {"granite", "limestone", "marble", "lime-plaster",
                                   "terracotta-tile", "azulejo", "timber", "wrought-iron", "glass"};
        p.label = "Portuguese Baroque";
        p.provenance.push_back("regional-tradition:granite/limestone facade, gilded talha, azulejo, twin towers");
        if (p.regionId == "portugal-minho" || p.regionId == "portugal-douro") {
            p.wallRole = ArchitecturalMaterialRole::StoneWall;
            p.whitewashed = false; p.exposedStone = true;
        }
    } else if (p.styleId == "byzantine") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::OrthodoxCrossInSquare;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::PendentiveDome;
        p.towerKind = ReligiousArchitectureProfile::TowerKind::Dome;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::Semicircular;
        p.wallRole = ArchitecturalMaterialRole::Plaster;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.vaultRole = ArchitecturalMaterialRole::Plaster;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.dome = true; p.roundArches = true; p.pointedArches = false;
        p.iconostasis = true; p.sideChapels = false; p.transept = false;
        p.interiorFrescoes = true; p.roseWindow = false; p.stainedGlass = false;
        p.azulejoInterior = false; p.gildedRetable = false;
        p.naveWidthMin = 8.0f; p.naveWidthMax = 11.0f;
        p.naveHeightMin = 9.0f; p.naveHeightMax = 14.0f;
        p.bayLengthMin = 4.0f; p.bayLengthMax = 5.2f;
        p.defaultBays = 3; p.defaultAisles = 0; p.defaultTowers = 0;
        p.transept = false; p.bellGable = false;
        p.wallThicknessMin = 0.7f; p.wallThicknessMax = 1.1f;
        p.decorationDensity = 0.8f;
        p.historicalMaterialIds = {"brick", "limestone", "marble", "lime-plaster",
                                   "timber", "glass", "terracotta-tile"};
        p.label = "Byzantine / Orthodox";
        p.provenance.push_back("regional-tradition:cross-in-square, pendentive dome, brick/stone banding, iconostasis");
    } else if (p.styleId == "islamic-iberian" || p.styleId == "mudejar") {
        p.planKind = cfg.tradition == ReligiousTradition::Islamic
                         ? ReligiousArchitectureProfile::PlanKind::MosqueHypostyle
                         : (p.typologyId == "synagogue" ? ReligiousArchitectureProfile::PlanKind::SynagogueHall
                                                        : ReligiousArchitectureProfile::PlanKind::MudejarChurch);
        p.vaultKind = p.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle
                          ? ReligiousArchitectureProfile::VaultKind::TimberRoof
                          : (p.styleId == "mudejar" ? ReligiousArchitectureProfile::VaultKind::Artesonado
                                                    : ReligiousArchitectureProfile::VaultKind::Groin);
        p.towerKind = p.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle
                          ? ReligiousArchitectureProfile::TowerKind::Minaret
                          : ReligiousArchitectureProfile::TowerKind::SingleTower;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::ArchedNiche;
        p.wallRole = ArchitecturalMaterialRole::Whitewash;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.brickMasonry = true; p.horseshoeArches = true; p.roundArches = true;
        p.whitewashed = true; p.exposedStone = false;
        p.azulejoInterior = true; p.gildedRetable = false;
        p.sideChapels = false; p.transept = false; p.roseWindow = false;
        p.stainedGlass = false; p.minaret = p.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle;
        p.bimah = p.planKind == ReligiousArchitectureProfile::PlanKind::SynagogueHall;
        p.naveWidthMin = 9.0f; p.naveWidthMax = 14.0f;
        p.naveHeightMin = 6.0f; p.naveHeightMax = 10.0f;
        p.bayLengthMin = 4.0f; p.bayLengthMax = 5.5f;
        p.defaultBays = p.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle ? 6 : 4;
        p.defaultAisles = p.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle ? 3 : 1;
        p.defaultTowers = p.planKind == ReligiousArchitectureProfile::PlanKind::MosqueHypostyle ? 1 :
                          (p.planKind == ReligiousArchitectureProfile::PlanKind::MudejarChurch ? 1 : 0);
        p.towerHeightMin = 16.0f; p.towerHeightMax = 28.0f;
        p.roofPitchMinDeg = 18.0f; p.roofPitchMaxDeg = 28.0f;
        p.wallThicknessMin = 0.6f; p.wallThicknessMax = 1.0f;
        p.decorationDensity = 0.7f;
        p.historicalMaterialIds = {"brick", "limestone", "lime-plaster", "timber",
                                   "azulejo", "terracotta-tile"};
        p.label = p.styleId == "mudejar" ? "Mudéjar" : "Islamic Iberian";
        p.provenance.push_back("regional-tradition:brick piers/arches, artesonado, azulejo, courtyard");
    } else if (p.styleId == "italian-renaissance") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::ItalianRenaissanceChurch;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::DomeOnPendentiive;
        p.towerKind = ReligiousArchitectureProfile::TowerKind::Dome;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::Semicircular;
        p.wallRole = ArchitecturalMaterialRole::Plaster;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.vaultRole = ArchitecturalMaterialRole::Plaster;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.dome = true; p.roundArches = true; p.sideChapels = true;
        p.transept = false; p.exposedStone = false; p.whitewashed = false;
        p.naveWidthMin = 10.0f; p.naveWidthMax = 14.0f;
        p.naveHeightMin = 12.0f; p.naveHeightMax = 18.0f;
        p.bayLengthMin = 5.0f; p.bayLengthMax = 6.5f;
        p.defaultBays = 4; p.defaultAisles = 2; p.defaultTowers = 0;
        p.towerHeightMin = 18.0f; p.towerHeightMax = 30.0f;
        p.roofPitchMinDeg = 20.0f; p.roofPitchMaxDeg = 28.0f;
        p.decorationDensity = 0.6f;
        p.historicalMaterialIds = {"limestone", "marble", "sandstone", "brick",
                                   "lime-plaster", "terracotta-tile", "timber", "glass"};
        p.label = "Italian Renaissance";
        p.provenance.push_back("regional-tradition:classical orders, centralized dome, marble/stone");
    } else if (p.styleId == "gothic" && p.regionId == "france") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::GothicCathedral;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::RibVault;
        p.towerKind = ReligiousArchitectureProfile::TowerKind::TwinTower;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::PolygonalAmbulatory;
        p.wallRole = ArchitecturalMaterialRole::StoneWall;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.roofRole = ArchitecturalMaterialRole::RoofSlate;
        p.pointedArches = true; p.roundArches = false;
        p.buttresses = true; p.flyingButtresses = true; p.stainedGlass = true;
        p.roseWindow = true; p.sideChapels = true; p.transept = true; p.ambulatory = true;
        p.naveWidthMin = 10.0f; p.naveWidthMax = 14.0f;
        p.naveHeightMin = 20.0f; p.naveHeightMax = 33.0f;
        p.bayLengthMin = 6.0f; p.bayLengthMax = 8.0f;
        p.defaultBays = 8; p.defaultAisles = 2; p.defaultTowers = 2;
        p.towerHeightMin = 38.0f; p.towerHeightMax = 60.0f;
        p.wallThicknessMin = 0.8f; p.wallThicknessMax = 1.4f;
        p.roofPitchMinDeg = 45.0f; p.roofPitchMaxDeg = 55.0f;
        p.decorationDensity = 0.8f;
        p.historicalMaterialIds = {"limestone", "sandstone", "timber", "glass",
                                   "wrought-iron", "terracotta-tile", "slate"};
        p.label = "French Gothic";
        p.provenance.push_back("regional-tradition:high Gothic chevet, flying buttresses, stained glass, rose windows");
    } else if (p.styleId == "gothic") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::GothicCathedral;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::RibVault;
        p.towerKind = ReligiousArchitectureProfile::TowerKind::SingleTower;
        p.pointedArches = true; p.roundArches = false;
        p.buttresses = true; p.flyingButtresses = isCathedralLike;
        p.stainedGlass = true; p.roseWindow = true;
        p.naveHeightMin = 14.0f; p.naveHeightMax = 24.0f;
        p.defaultBays = 6; p.defaultAisles = 2; p.defaultTowers = 1;
        p.towerHeightMin = 28.0f; p.towerHeightMax = 48.0f;
        p.roofPitchMinDeg = 35.0f; p.roofPitchMaxDeg = 50.0f;
        p.historicalMaterialIds = {"limestone", "sandstone", "brick", "glass", "slate", "timber"};
        p.label = "Gothic";
        p.provenance.push_back("regional-tradition:Gothic cathedral/church");
    } else {
        p.planKind = isChapel ? ReligiousArchitectureProfile::PlanKind::Chapel
                              : ReligiousArchitectureProfile::PlanKind::RomanesqueParish;
    }

    // Typology overrides.
    if (isChapel) {
        p.planKind = ReligiousArchitectureProfile::PlanKind::Chapel;
        p.defaultBays = 1;
        p.defaultAisles = 0;
        p.sideChapels = false;
        p.transept = false;
        p.ambulatory = false;
        p.flyingButtresses = false;
        p.towerKind = p.styleId == "portuguese-baroque" || p.styleId == "baroque"
                          ? ReligiousArchitectureProfile::TowerKind::TwinTower
                          : ReligiousArchitectureProfile::TowerKind::BellGable;
        p.defaultTowers = p.towerKind == ReligiousArchitectureProfile::TowerKind::TwinTower ? 2 : 0;
        p.bellGable = p.defaultTowers == 0;
        p.naveWidthMin = 5.0f; p.naveWidthMax = 6.8f;
        p.naveHeightMin = 4.8f; p.naveHeightMax = 6.8f;
        p.towerHeightMin = 10.0f; p.towerHeightMax = 16.0f;
        p.roseWindow = false;
        p.decorationDensity = std::min(p.decorationDensity, 0.45f);
    }
    if (isCathedralLike) {
        if (p.defaultAisles < 2) p.defaultAisles = 2;
        if (p.defaultBays < 5) p.defaultBays = 6;
        p.sideChapels = true; p.transept = true;
    }
    if (p.typologyId == "pilgrimage-church") {
        p.ambulatory = true; p.sideChapels = true; p.transept = true;
        p.defaultAisles = 2; p.defaultBays = 5;
    }
    if (p.typologyId == "orthodox-church") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::OrthodoxCrossInSquare;
        p.vaultKind = ReligiousArchitectureProfile::VaultKind::PendentiveDome;
        p.dome = true; p.defaultBays = 3; p.defaultAisles = 0;
        p.defaultTowers = 0; p.transept = false; p.towerKind = ReligiousArchitectureProfile::TowerKind::Dome;
    }
    if (p.typologyId == "mosque") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::MosqueHypostyle;
        p.defaultAisles = 3; p.defaultBays = 6; p.defaultTowers = 1; p.minaret = true;
        p.apseKind = ReligiousArchitectureProfile::ApseKind::ArchedNiche;
        p.sideChapels = false; p.transept = false; p.towerKind = ReligiousArchitectureProfile::TowerKind::Minaret;
    }
    if (p.typologyId == "synagogue") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::SynagogueHall;
        p.defaultAisles = 1; p.defaultBays = 3; p.defaultTowers = 0; p.bimah = true;
        p.towerKind = ReligiousArchitectureProfile::TowerKind::None;
    }
    if (isMonastery) {
        p.monastic = true; p.cloister = true;
        if (p.defaultBays < 4) p.defaultBays = 5;
        if (p.defaultAisles < 1) p.defaultAisles = 1;
        p.transept = true;
        p.cloisterSize = p.planKind == ReligiousArchitectureProfile::PlanKind::MonasteryComplex ? 16.0f : 15.0f;
        if (p.planKind != ReligiousArchitectureProfile::PlanKind::GothicCathedral &&
            p.planKind != ReligiousArchitectureProfile::PlanKind::OrthodoxCrossInSquare) {
            p.planKind = p.styleId == "gothic" || p.styleId == "portuguese-gothic"
                             ? ReligiousArchitectureProfile::PlanKind::GothicCathedral
                             : ReligiousArchitectureProfile::PlanKind::MonasteryComplex;
        }
    }
    if (cfg.dome) p.dome = true;
    if (cfg.aisles >= 0) p.defaultAisles = std::min(3, cfg.aisles);
    if (cfg.towers >= 0) p.defaultTowers = std::min(4, cfg.towers);
    if (cfg.naveBays > 0) p.defaultBays = std::clamp(cfg.naveBays, 1, 14);
    if (!cfg.transept) p.transept = false;
    if (cfg.crypt) p.crypt = true;
    if (cfg.cloister) p.cloister = true;
    if (cfg.monastery) { p.monastic = true; p.cloister = true; }

    // Region markers.
    if (p.regionId.rfind("portugal", 0) == 0) {
        p.provenance.push_back("region:" + p.regionId);
        if (p.regionId == "portugal-alentejo" || p.regionId == "portugal-algarve") {
            p.wallRole = p.styleId == "portuguese-romanesque" || p.styleId == "portuguese-gothic"
                             ? ArchitecturalMaterialRole::StoneWall
                             : ArchitecturalMaterialRole::Whitewash;
        }
        if (p.regionId == "portugal-minho" || p.regionId == "portugal-douro") {
            if (p.styleId == "portuguese-romanesque" || p.styleId == "portuguese-gothic" ||
                p.styleId == "portuguese-baroque") {
                p.wallRole = ArchitecturalMaterialRole::StoneWall;
                p.exposedStone = true; p.whitewashed = false;
            }
        }
    } else if (p.regionId == "spain" || p.regionId == "castile" || p.regionId == "andalusia" ||
               p.regionId == "iberia") {
        if (p.styleId == "mudejar" &&
            p.planKind != ReligiousArchitectureProfile::PlanKind::SynagogueHall &&
            p.planKind != ReligiousArchitectureProfile::PlanKind::MosqueHypostyle) {
            p.planKind = ReligiousArchitectureProfile::PlanKind::MudejarChurch;
            p.towerKind = ReligiousArchitectureProfile::TowerKind::SingleTower;
            p.apseKind = ReligiousArchitectureProfile::ApseKind::ArchedNiche;
            p.defaultTowers = 1; p.brickMasonry = true; p.horseshoeArches = true;
        }
    }
    if (p.regionId == "france" && p.styleId == "gothic") {
        p.planKind = ReligiousArchitectureProfile::PlanKind::GothicCathedral;
        p.defaultBays = 8; p.defaultTowers = 2; p.towerKind = ReligiousArchitectureProfile::TowerKind::TwinTower;
        p.flyingButtresses = true; p.ambulatory = true;
    }
    if (p.styleId == "portuguese-romanesque" && p.regionId == "portugal") {
        // Generic Portugal defaults to Minho-like granite church; region-specific
        // profiles are normally selected by the caller.
    }
    if (style && !style->characteristics.materialIds.empty() &&
        (p.styleId == "portuguese-romanesque" || p.styleId == "portuguese-gothic" ||
         p.styleId == "portuguese-manueline" || p.styleId == "portuguese-baroque" ||
         p.styleId == "gothic" || p.styleId == "byzantine" || p.styleId == "mudejar" ||
         p.styleId == "italian-renaissance")) {
        // Keep curated region-aware material list if set, otherwise style list.
        if (p.styleId != "portuguese-baroque" && p.styleId != "portuguese-manueline")
            p.historicalMaterialIds = style->characteristics.materialIds;
    }
    if (cfg.decorationDensity >= 0.0f)
        p.decorationDensity = std::clamp(cfg.decorationDensity, 0.0f, 1.5f);
    p.componentStyle = religiousComponentStyleForProfile(p);
    return p;
}
