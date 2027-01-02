#include "src/world/civilizations/ArchitecturalStyleCatalog.hpp"

#include <algorithm>

namespace {
ArchitecturalComponentStyle componentStyleForProfile(
    const ArchitecturalStyleProfile& p) {
    ArchitecturalComponentStyle s;
    s.ornamentDensity = std::clamp(p.ornamentDensity, 0.0f, 1.5f);
    s.deepReveals = true;
    s.framedWindows = true;
    s.revealDepth = std::clamp(0.08f + 0.10f * p.ornamentDensity, 0.08f, 0.18f);
    if (p.styleId == "roman-classical") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Semicircular;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Tuscan;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Classical;
        s.pilasters = true;
        s.stringCourses = true;
        s.doubleDoors = true;
    } else if (p.styleId == "ancient-greek") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Flat;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Doric;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Classical;
        s.pilasters = true;
        s.stringCourses = true;
    } else if (p.styleId == "islamic-iberian" || p.styleId == "mudejar") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Horseshoe;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Islamic;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Islamic;
        s.pilasters = true;
        s.stringCourses = true;
        s.azulejoPanels = true;
    } else if (p.styleId == "portuguese-gothic" || p.styleId == "gothic" ||
               p.styleId == "cistercian-gothic" || p.styleId == "gothic-revival") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Pointed;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Gothic;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Gothic;
        s.pilasters = true;
        s.quoins = true;
        s.stringCourses = true;
    } else if (p.styleId == "portuguese-manueline") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Pointed;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Manueline;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Manueline;
        s.pilasters = true;
        s.quoins = true;
        s.stringCourses = true;
        s.azulejoPanels = p.azulejoAccent;
        s.doubleDoors = true;
    } else if (p.styleId == "portuguese-romanesque" ||
               p.styleId == "european-romanesque") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Semicircular;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Romanesque;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Romanesque;
        s.pilasters = true;
        s.quoins = true;
        s.stringCourses = true;
    } else if (p.styleId == "baroque" || p.styleId == "rococo" ||
               p.styleId == "portuguese-baroque" || p.styleId == "pombaline") {
        s.arch = p.styleId == "rococo"
                     ? ArchitecturalComponentStyle::ArchKind::Segmental
                     : ArchitecturalComponentStyle::ArchKind::Semicircular;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Baroque;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Baroque;
        s.pilasters = true;
        s.stringCourses = true;
        s.azulejoPanels = p.azulejoAccent;
        s.doubleDoors = true;
    } else if (p.styleId == "italian-renaissance" ||
               p.styleId == "french-renaissance" || p.styleId == "palladian" ||
               p.styleId == "portuguese-mannerist" ||
               p.styleId == "portuguese-neoclassical" ||
               p.styleId == "neoclassical" ||
               p.styleId == "northern-renaissance") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Semicircular;
        s.column = p.styleId == "italian-renaissance"
                       ? ArchitecturalComponentStyle::ColumnOrder::Corinthian
                       : (p.styleId == "palladian"
                              ? ArchitecturalComponentStyle::ColumnOrder::Ionic
                              : ArchitecturalComponentStyle::ColumnOrder::Composite);
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Classical;
        s.pilasters = true;
        s.stringCourses = true;
        s.doubleDoors = p.symmetricFacade;
    } else if (p.styleId == "modernism" ||
               p.styleId == "contemporary-european" ||
               p.styleId == "postmodern" || p.styleId == "brutalism" ||
               p.styleId == "art-deco" || p.styleId == "art-nouveau" ||
               p.styleId == "portuguese-modernism") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Flat;
        s.column = ArchitecturalComponentStyle::ColumnOrder::None;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Modern;
        s.pilasters = false;
        s.quoins = false;
        s.stringCourses = false;
    } else if (p.halfTimbered || p.styleId == "medieval") {
        s.arch = ArchitecturalComponentStyle::ArchKind::Flat;
        s.column = ArchitecturalComponentStyle::ColumnOrder::TimberFrame;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Plain;
        s.quoins = false;
        s.pilasters = false;
    } else {
        // Regional vernacular and remaining historical styles: flat lintelled
        // openings with stone/whitewash quoin and trim details.
        s.arch = ArchitecturalComponentStyle::ArchKind::Flat;
        s.column = ArchitecturalComponentStyle::ColumnOrder::Tuscan;
        s.cornice = ArchitecturalComponentStyle::CorniceStyle::Plain;
        s.quoins = (p.exposedStone && p.wallRole == ArchitecturalMaterialRole::StoneWall &&
                    !p.whitewashed) ||
                   p.regionId == "portugal-azores" ||
                   p.regionId == "portugal-beira";
        s.stringCourses = false;
        s.pilasters = false;
        const bool azulejoRegion =
            p.regionId == "portugal-alentejo" ||
            p.regionId == "portugal-algarve" ||
            p.regionId == "portugal-estremadura" ||
            p.regionId == "portugal-ribatejo";
        s.azulejoPanels =
            (p.accentRole == ArchitecturalMaterialRole::Azulejo && azulejoRegion) ||
            (p.styleId != "portuguese-vernacular" && p.azulejoAccent);
        if (p.regionId == "portugal-estremadura" ||
            p.regionId == "portugal-ribatejo") {
            s.cornice = ArchitecturalComponentStyle::CorniceStyle::Classical;
        }
    }
    return s;
}

void setMaterials(ArchitecturalStyleProfile& p, ArchitecturalMaterialRole wall,
                  ArchitecturalMaterialRole upper, ArchitecturalMaterialRole roof,
                  ArchitecturalMaterialRole floor, ArchitecturalMaterialRole trim) {
    p.wallRole = wall; p.upperWallRole = upper; p.roofRole = roof;
    p.floorRole = floor; p.trimRole = trim;
}
}  // namespace

std::vector<std::string> ArchitecturalStyleCatalog::regionalVariants() {
    return {"portugal-minho", "portugal-tras-os-montes", "portugal-douro",
            "portugal-beira", "portugal-estremadura", "portugal-ribatejo",
            "portugal-alentejo", "portugal-algarve", "portugal-madeira",
            "portugal-azores", "iberia", "france", "england",
            "germany-central-europe", "italy", "greece", "scandinavia",
            "balkans", "eastern-europe"};
}

std::vector<std::string> ArchitecturalStyleCatalog::supportedStyles() {
    return {"portuguese-vernacular", "portuguese-romanesque",
            "portuguese-gothic", "portuguese-manueline",
            "portuguese-mannerist", "portuguese-baroque", "pombaline",
            "portuguese-neoclassical", "portuguese-modernism",
            "roman-classical", "gothic", "medieval", "european-romanesque",
            "cistercian-gothic", "northern-renaissance", "french-renaissance",
            "italian-renaissance", "baroque", "rococo", "palladian",
            "neoclassical", "romantic-historicism", "art-nouveau",
            "art-deco", "modernism", "brutalism", "postmodern",
            "contemporary-european", "byzantine", "islamic-iberian",
            "mudejar", "ancient-greek", "gothic-revival", "industrial"};
}

void ArchitecturalStyleCatalog::applyStylePreset(
    ArchitecturalStyleProfile& p, const HistoricalStyle& style) {
    bool explicitRoof = false;
    p.constructionSummary = style.characteristics.wallConstruction.empty()
                                ? "traditional masonry"
                                : style.characteristics.wallConstruction.front();
    if (style.id == "roman-classical") {
        explicitRoof = true;
        p.planForm = ArchitecturalStyleProfile::PlanForm::RomanDomus;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
        p.exteriorStoneStair = false;
        p.courtyard = true; p.peristyle = true; p.gardenHint = true;
        p.defaultFloors = 1; p.widthMin = 11.0f; p.widthMax = 16.0f;
        p.depthMin = 10.0f; p.depthMax = 15.0f;
        p.storeyHeightMin = 3.2f; p.storeyHeightMax = 4.0f;
        p.wallThicknessMin = 0.5f; p.wallThicknessMax = 0.8f;
        p.roofPitchMinDeg = 18.0f; p.roofPitchMaxDeg = 25.0f;
        p.eaveOverhang = 0.45f; p.ornamentDensity = 0.55f;
        p.symmetricFacade = true; p.smallWindows = false;
        setMaterials(p, ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.accentRole = ArchitecturalMaterialRole::Azulejo;
    } else if (style.id == "medieval" || style.id == "gothic" ||
               style.id == "northern-renaissance") {
        explicitRoof = true;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.halfTimbered = (style.id == "medieval" || style.id == "northern-renaissance");
        p.hearth = true; p.attic = true; p.defaultFloors = 2;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.planForm = ArchitecturalStyleProfile::PlanForm::HalfTimberedHall;
        p.widthMin = 7.0f; p.widthMax = 10.5f;
        p.depthMin = 6.0f; p.depthMax = 8.5f;
        p.storeyHeightMin = 2.5f; p.storeyHeightMax = 3.0f;
        p.roofPitchMinDeg = 45.0f; p.roofPitchMaxDeg = 60.0f;
        p.eaveOverhang = 0.25f; p.wallThicknessMin = 0.35f; p.wallThicknessMax = 0.55f;
        p.ornamentDensity = 0.3f;
        setMaterials(p, ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::Timber,
                     ArchitecturalMaterialRole::RoofSlate,
                     ArchitecturalMaterialRole::TimberFloor,
                     ArchitecturalMaterialRole::Timber);
        p.exposedStone = false; p.halfTimbered = true;
    } else if (style.id == "italian-renaissance" || style.id == "french-renaissance" ||
               style.id == "palladian" || style.id == "portuguese-mannerist" ||
               style.id == "portuguese-neoclassical" || style.id == "neoclassical") {
        explicitRoof = true;
        p.planForm = ArchitecturalStyleProfile::PlanForm::RenaissanceSymmetric;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.symmetricFacade = true; p.smallWindows = false;
        p.defaultFloors = 2; p.courtyard = true; p.gardenHint = true;
        p.veranda = false; p.balcony = true; p.exteriorStoneStair = false;
        p.widthMin = 10.0f; p.widthMax = 15.0f;
        p.depthMin = 8.0f; p.depthMax = 12.0f;
        p.storeyHeightMin = 3.4f; p.storeyHeightMax = 4.2f;
        p.roofPitchMinDeg = 22.0f; p.roofPitchMaxDeg = 32.0f;
        p.eaveOverhang = 0.5f; p.ornamentDensity = 0.55f;
        p.windowWidthMin = 1.0f; p.windowWidthMax = 1.4f;
        p.windowHeightMin = 1.5f; p.windowHeightMax = 2.1f;
        setMaterials(p, ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.whitewashed = true; p.exposedStone = false;
    } else if (style.id == "baroque" || style.id == "rococo" ||
               style.id == "portuguese-baroque" || style.id == "pombaline") {
        explicitRoof = true;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.symmetricFacade = true; p.balcony = true; p.smallWindows = false;
        p.defaultFloors = 2; p.ornamentDensity = style.id == "pombaline" ? 0.35f : 0.7f;
        p.roofForm = style.id == "pombaline" ? ArchitecturalStyleProfile::RoofForm::Hip
                                              : ArchitecturalStyleProfile::RoofForm::Gable;
        p.widthMin = 8.0f; p.widthMax = 13.0f;
        p.depthMin = 7.0f; p.depthMax = 11.0f;
        p.storeyHeightMin = 3.2f; p.storeyHeightMax = 4.0f;
        p.roofPitchMinDeg = 20.0f; p.roofPitchMaxDeg = 32.0f;
        p.eaveOverhang = 0.45f;
        setMaterials(p, ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::Plaster,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.whitewashed = style.id == "portuguese-baroque" || style.id == "pombaline";
        p.exposedStone = false; p.azulejoAccent = true;
        p.accentRole = ArchitecturalMaterialRole::Azulejo;
        if (style.id == "pombaline") p.courtyard = false;
    } else if (style.id == "modernism" || style.id == "contemporary-european" ||
               style.id == "postmodern" || style.id == "brutalism" ||
               style.id == "art-deco" || style.id == "art-nouveau" ||
               style.id == "portuguese-modernism") {
        explicitRoof = true;
        p.planForm = ArchitecturalStyleProfile::PlanForm::RenaissanceSymmetric;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::FlatTerrace;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::None;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
        p.smallWindows = false; p.exposedStone = false; p.whitewashed = true;
        p.defaultFloors = 2; p.widthMin = 12.0f; p.widthMax = 18.0f;
        p.depthMin = 8.0f; p.depthMax = 12.0f;
        p.storeyHeightMin = 3.0f; p.storeyHeightMax = 3.6f;
        p.wallThicknessMin = 0.25f; p.wallThicknessMax = 0.4f;
        p.eaveOverhang = 0.0f; p.ornamentDensity = 0.15f;
        p.windowWidthMin = 1.6f; p.windowWidthMax = 3.0f;
        p.windowHeightMin = 1.5f; p.windowHeightMax = 2.4f;
        setMaterials(p, ArchitecturalMaterialRole::ModernConcrete,
                     ArchitecturalMaterialRole::ModernConcrete,
                     ArchitecturalMaterialRole::ModernConcrete,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::Glass);
        p.balcony = true; p.hearth = false; p.attic = false;
        p.roofPitchMinDeg = 0.0f; p.roofPitchMaxDeg = 0.0f;
    } else if (style.id == "islamic-iberian" || style.id == "mudejar") {
        explicitRoof = true;
        p.planForm = ArchitecturalStyleProfile::PlanForm::Courtyard;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.courtyard = true; p.gardenHint = true; p.cistern = true;
        p.azulejoAccent = true; p.whitewashed = true;
        p.smallWindows = true; p.eaveOverhang = 0.4f;
        p.roofPitchMinDeg = 18.0f; p.roofPitchMaxDeg = 28.0f;
        p.widthMin = 10.0f; p.widthMax = 14.0f;
        p.depthMin = 9.0f; p.depthMax = 13.0f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.accentRole = ArchitecturalMaterialRole::Azulejo;
    } else if (style.id == "byzantine") {
        explicitRoof = true;
        p.wallRole = ArchitecturalMaterialRole::Plaster;
        p.roofRole = ArchitecturalMaterialRole::RoofTile;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.courtyard = true; p.azulejoAccent = false;
    } else if (style.id == "romantic-historicism" || style.id == "gothic-revival") {
        explicitRoof = true;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::CrossGable;
        p.roofPitchMinDeg = 35.0f; p.roofPitchMaxDeg = 55.0f;
        p.ornamentDensity = 0.65f; p.balcony = true;
        p.defaultFloors = 2; p.widthMin = 10.0f; p.widthMax = 16.0f;
        p.depthMin = 8.0f; p.depthMax = 12.0f;
    } else {
        // Fallback from historical style characteristics (e.g. Portuguese
        // Romanesque/Gothic/Manueline where the profile is region-adjusted).
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.roofPitchMinDeg = 22.0f; p.roofPitchMaxDeg = 38.0f;
        if (style.id == "portuguese-gothic" || style.id == "portuguese-romanesque" ||
            style.id == "portuguese-manueline" || style.id == "european-romanesque" ||
            style.id == "cistercian-gothic") {
            p.wallThicknessMin = 0.6f; p.wallThicknessMax = 1.0f;
            p.defaultFloors = 1; p.smallWindows = true;
            p.widthMin = 7.0f; p.widthMax = 11.0f;
            p.depthMin = 6.0f; p.depthMax = 9.0f;
            p.ornamentDensity = style.id == "portuguese-manueline" ? 0.75f : 0.4f;
        }
    }
    if (!style.characteristics.proportionRanges.empty()) {
        for (const auto& entry : style.characteristics.proportionRanges) {
            if (entry.first == "roofPitchDegrees") {
                p.roofPitchMinDeg = entry.second.first;
                p.roofPitchMaxDeg = entry.second.second;
            } else if (entry.first == "storeyHeightMeters") {
                p.storeyHeightMin = entry.second.first;
                p.storeyHeightMax = entry.second.second;
            } else if (entry.first == "wallThicknessMeters") {
                p.wallThicknessMin = entry.second.first;
                p.wallThicknessMax = entry.second.second;
            } else if (entry.first == "windowWidthMeters") {
                p.windowWidthMin = entry.second.first;
                p.windowWidthMax = entry.second.second;
            } else if (entry.first == "doorHeightMeters") {
                p.doorHeightMin = entry.second.first;
                p.doorHeightMax = entry.second.second;
            }
        }
    }
    if (!explicitRoof && !style.characteristics.roofForms.empty()) {
        bool flat = false, thatch = false, hip = false;
        for (const auto& r : style.characteristics.roofForms) {
            if (r.find("flat") != std::string::npos || r.find("terrace") != std::string::npos) flat = true;
            if (r.find("thatched roof") != std::string::npos || r.find("steep thatch") != std::string::npos) thatch = true;
            if (r.find("hipped") != std::string::npos) hip = true;
        }
        if (thatch) p.roofForm = ArchitecturalStyleProfile::RoofForm::SteepThatch;
        else if (flat) p.roofForm = ArchitecturalStyleProfile::RoofForm::FlatTerrace;
        else if (hip && p.roofForm == ArchitecturalStyleProfile::RoofForm::Gable)
            p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
    }
    for (const auto& m : style.characteristics.materialIds) {
        if (m == "azulejo") p.azulejoAccent = true;
        if (m == "whitewash" || m == "lime-plaster") {}
        if (m == "thatch") p.roofRole = ArchitecturalMaterialRole::Thatch;
        if (m == "slate") p.roofRole = ArchitecturalMaterialRole::RoofSlate;
        if (m == "basalt-volcanic") { p.volcanicStone = true; p.wallRole = ArchitecturalMaterialRole::DarkStone; }
        if (m == "adobe" || m == "rammed-earth") p.earthWalls = true;
        if (m == "timber" && p.timberRole != ArchitecturalMaterialRole::Timber) p.timberRole = ArchitecturalMaterialRole::Timber;
    }
}

void ArchitecturalStyleCatalog::applyRegionPreset(ArchitecturalStyleProfile& p,
                                                  const std::string& regionId) {
    if (regionId == "portugal-minho") {
        p.regionId = regionId; p.label = "Minho";
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::SimpleStone;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.stairForm = ArchitecturalStyleProfile::StairForm::ExternalStone;
        p.exposedStone = true; p.whitewashed = false; p.volcanicStone = false;
        p.balcony = true; p.veranda = true; p.exteriorStoneStair = true;
        p.hearth = true; p.attic = true; p.outbuilding = true; p.cistern = true;
        p.defaultFloors = 2;
        p.widthMin = 7.2f; p.widthMax = 10.2f; p.depthMin = 5.6f; p.depthMax = 8.0f;
        p.storeyHeightMin = 2.6f; p.storeyHeightMax = 3.05f;
        p.wallThicknessMin = 0.5f; p.wallThicknessMax = 0.72f;
        p.roofPitchMinDeg = 25.0f; p.roofPitchMaxDeg = 38.0f; p.eaveOverhang = 0.45f;
        p.windowWidthMin = 0.75f; p.windowWidthMax = 1.0f;
        p.windowHeightMin = 1.05f; p.windowHeightMax = 1.35f;
        p.ornamentDensity = 0.3f; p.irregularity = 0.25f;
        setMaterials(p, ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.historicalMaterialIds = {"granite", "schist", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Exposed granite masonry, external stone stair, timber balcony and tiled gable roof";
    } else if (regionId == "portugal-tras-os-montes") {
        p.regionId = regionId; p.label = "Trás-os-Montes";
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::SimpleStone;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.stairForm = ArchitecturalStyleProfile::StairForm::ExternalStone;
        p.exposedStone = true; p.exteriorStoneStair = true; p.balcony = true;
        p.veranda = true; p.attic = true; p.cellar = true; p.outbuilding = true;
        p.cistern = true; p.courtyard = true;
        p.defaultFloors = 2;
        p.widthMin = 7.5f; p.widthMax = 10.8f; p.depthMin = 5.8f; p.depthMax = 8.5f;
        p.storeyHeightMin = 2.5f; p.storeyHeightMax = 3.0f;
        p.wallThicknessMin = 0.55f; p.wallThicknessMax = 0.85f;
        p.roofPitchMinDeg = 22.0f; p.roofPitchMaxDeg = 35.0f; p.eaveOverhang = 0.4f;
        p.windowWidthMin = 0.7f; p.windowWidthMax = 0.95f;
        p.windowHeightMin = 1.0f; p.windowHeightMax = 1.3f;
        p.ornamentDensity = 0.25f; p.irregularity = 0.3f;
        setMaterials(p, ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::RoofSlate,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.historicalMaterialIds = {"granite", "schist", "slate", "timber", "terracotta-tile"};
        p.constructionSummary = "Granite/schist masonry, external stair, slate/tile roof, smoke-blackened timber";
    } else if (regionId == "portugal-douro") {
        p.regionId = regionId; p.label = "Douro";
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::SimpleStone;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.stairForm = ArchitecturalStyleProfile::StairForm::ExternalStone;
        p.exposedStone = true; p.exteriorStoneStair = true; p.balcony = true;
        p.cellar = true; p.outbuilding = true; p.gardenHint = true;
        p.defaultFloors = 2;
        p.widthMin = 8.0f; p.widthMax = 11.5f; p.depthMin = 6.0f; p.depthMax = 8.8f;
        p.storeyHeightMin = 2.7f; p.storeyHeightMax = 3.1f;
        p.wallThicknessMin = 0.5f; p.wallThicknessMax = 0.72f;
        p.roofPitchMinDeg = 22.0f; p.roofPitchMaxDeg = 32.0f;
        p.ornamentDensity = 0.35f;
        setMaterials(p, ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.historicalMaterialIds = {"schist", "granite", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Schist/granite stone house with cellar and timber balcony, tile roof";
    } else if (regionId == "portugal-beira") {
        p.regionId = regionId; p.label = "Beira";
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::SimpleStone;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.exposedStone = true; p.whitewashed = true; p.balcony = true;
        p.exteriorStoneStair = true; p.stairForm = ArchitecturalStyleProfile::StairForm::ExternalStone;
        p.hearth = true; p.cellar = true; p.attic = true; p.outbuilding = true;
        p.defaultFloors = 2;
        p.widthMin = 7.0f; p.widthMax = 10.0f; p.depthMin = 5.6f; p.depthMax = 8.0f;
        p.storeyHeightMin = 2.6f; p.storeyHeightMax = 3.0f;
        p.wallThicknessMin = 0.5f; p.wallThicknessMax = 0.75f;
        p.roofPitchMinDeg = 24.0f; p.roofPitchMaxDeg = 36.0f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::StoneWall,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.historicalMaterialIds = {"granite", "schist", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Whitewashed granite/stone Beira house with stone surrounds and tiled roof";
    } else if (regionId == "portugal-estremadura") {
        p.regionId = regionId; p.label = "Estremadura";
        p.planForm = ArchitecturalStyleProfile::PlanForm::LinearSingleStorey;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::SimpleStone;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.whitewashed = true; p.exposedStone = false; p.hearth = true;
        p.cellar = true; p.gardenHint = true; p.cistern = true;
        p.defaultFloors = 1;
        p.widthMin = 7.5f; p.widthMax = 11.0f; p.depthMin = 5.5f; p.depthMax = 8.0f;
        p.storeyHeightMin = 2.8f; p.storeyHeightMax = 3.2f;
        p.wallThicknessMin = 0.45f; p.wallThicknessMax = 0.7f;
        p.roofPitchMinDeg = 20.0f; p.roofPitchMaxDeg = 30.0f;
        p.windowWidthMin = 0.85f; p.windowWidthMax = 1.15f;
        p.windowHeightMin = 1.15f; p.windowHeightMax = 1.5f;
        p.ornamentDensity = 0.35f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.historicalMaterialIds = {"limestone", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Casa saloia: low whitewashed limestone/adobe house with stone trim and tiled hip roof";
    } else if (regionId == "portugal-ribatejo") {
        p.regionId = regionId; p.label = "Ribatejo";
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlentejoWing;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::Alentejo;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.whitewashed = true; p.exposedStone = false; p.earthWalls = true;
        p.hearth = true; p.cellar = true; p.outbuilding = true; p.courtyard = true;
        p.defaultFloors = 1;
        p.widthMin = 8.5f; p.widthMax = 12.5f; p.depthMin = 6.0f; p.depthMax = 8.5f;
        p.storeyHeightMin = 2.9f; p.storeyHeightMax = 3.3f;
        p.wallThicknessMin = 0.5f; p.wallThicknessMax = 0.8f;
        p.roofPitchMinDeg = 16.0f; p.roofPitchMaxDeg = 24.0f;
        p.ornamentDensity = 0.3f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.historicalMaterialIds = {"adobe", "brick", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Low Ribatejo house with whitewash, brick/adobe walls, courtyard and palheiro wing";
    } else if (regionId == "portugal-alentejo") {
        p.regionId = regionId; p.label = "Alentejo";
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlentejoWing;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::Alentejo;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.whitewashed = true; p.exposedStone = false; p.earthWalls = true;
        p.smallWindows = true; p.hearth = true; p.cellar = true;
        p.outbuilding = true; p.courtyard = true; p.attic = false;
        p.defaultFloors = 1;
        p.widthMin = 8.5f; p.widthMax = 13.0f; p.depthMin = 5.5f; p.depthMax = 8.5f;
        p.storeyHeightMin = 2.9f; p.storeyHeightMax = 3.35f;
        p.wallThicknessMin = 0.6f; p.wallThicknessMax = 0.95f;
        p.roofPitchMinDeg = 14.0f; p.roofPitchMaxDeg = 22.0f; p.eaveOverhang = 0.55f;
        p.windowWidthMin = 0.6f; p.windowWidthMax = 0.85f;
        p.windowHeightMin = 0.95f; p.windowHeightMax = 1.25f;
        p.ornamentDensity = 0.3f; p.irregularity = 0.2f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.accentRole = ArchitecturalMaterialRole::Azulejo;
        p.historicalMaterialIds = {"granite", "schist", "adobe", "rammed-earth", "lime-plaster", "terracotta-tile"};
        p.constructionSummary = "Single-storey whitewashed Alentejo house with thick masonry, small windows, low tile roof and decorative chimney";
    } else if (regionId == "portugal-algarve") {
        p.regionId = regionId; p.label = "Algarve";
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlgarveTerrace;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::FlatTerrace;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::Algarve;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Lattice;
        p.whitewashed = true; p.exposedStone = false; p.hearth = true;
        p.cistern = true; p.gardenHint = true; p.courtyard = true;
        p.defaultFloors = 1;
        p.widthMin = 8.0f; p.widthMax = 12.0f; p.depthMin = 5.5f; p.depthMax = 8.0f;
        p.storeyHeightMin = 2.8f; p.storeyHeightMax = 3.2f;
        p.wallThicknessMin = 0.45f; p.wallThicknessMax = 0.72f;
        p.roofPitchMinDeg = 0.0f; p.roofPitchMaxDeg = 0.0f;
        p.windowWidthMin = 0.75f; p.windowWidthMax = 1.05f;
        p.windowHeightMin = 1.1f; p.windowHeightMax = 1.45f;
        p.ornamentDensity = 0.35f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::StoneTrim);
        p.accentRole = ArchitecturalMaterialRole::Azulejo;
        p.historicalMaterialIds = {"limestone", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Whitewashed Algarve house with açoteia roof terrace/platibanda, lattice shutters and openwork chimney";
    } else if (regionId == "portugal-madeira") {
        p.regionId = regionId; p.label = "Madeira";
        p.planForm = ArchitecturalStyleProfile::PlanForm::MadeiraAframe;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::SteepThatch;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::Madeira;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.volcanicStone = true; p.exposedStone = true; p.whitewashed = false;
        p.roofRole = ArchitecturalMaterialRole::Thatch;
        p.hearth = true; p.attic = true; p.outbuilding = true;
        p.defaultFloors = 1;
        p.widthMin = 5.5f; p.widthMax = 8.0f; p.depthMin = 4.8f; p.depthMax = 6.5f;
        p.storeyHeightMin = 2.5f; p.storeyHeightMax = 3.0f;
        p.wallThicknessMin = 0.55f; p.wallThicknessMax = 0.85f;
        p.roofPitchMinDeg = 55.0f; p.roofPitchMaxDeg = 68.0f; p.eaveOverhang = 0.4f;
        p.windowWidthMin = 0.65f; p.windowWidthMax = 0.9f;
        p.windowHeightMin = 0.95f; p.windowHeightMax = 1.2f;
        p.ornamentDensity = 0.22f;
        setMaterials(p, ArchitecturalMaterialRole::DarkStone,
                     ArchitecturalMaterialRole::DarkStone,
                     ArchitecturalMaterialRole::Thatch,
                     ArchitecturalMaterialRole::TimberFloor,
                     ArchitecturalMaterialRole::Timber);
        p.historicalMaterialIds = {"basalt-volcanic", "thatch", "timber", "lime-plaster"};
        p.constructionSummary = "Madeira palheiro: steep thatched A-frame roof, basalt/whitewashed lower walls, timber loft";
    } else if (regionId == "portugal-azores") {
        p.regionId = regionId; p.label = "Azores";
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Gable;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::Madeira;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        p.volcanicStone = true; p.exposedStone = true; p.whitewashed = true;
        p.veranda = true; p.balcony = true; p.cistern = true; p.hearth = true;
        p.defaultFloors = 1;
        p.widthMin = 7.0f; p.widthMax = 10.5f; p.depthMin = 5.8f; p.depthMax = 8.0f;
        p.storeyHeightMin = 2.7f; p.storeyHeightMax = 3.1f;
        p.wallThicknessMin = 0.55f; p.wallThicknessMax = 0.85f;
        p.roofPitchMinDeg = 26.0f; p.roofPitchMaxDeg = 38.0f;
        setMaterials(p, ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::Whitewash,
                     ArchitecturalMaterialRole::RoofTile,
                     ArchitecturalMaterialRole::Paving,
                     ArchitecturalMaterialRole::DarkStone);
        p.historicalMaterialIds = {"basalt-volcanic", "lime-plaster", "timber", "terracotta-tile"};
        p.constructionSummary = "Casa açoriana: whitewashed gabled house with dark volcanic stone trim, veranda and colourful shutters";
    } else if (regionId == "iberia" || regionId == "portugal") {
        p.regionId = regionId;
        if (p.label.empty()) p.label = regionId == "portugal" ? "Portugal" : "Iberia";
    } else if (regionId == "france") {
        p.regionId = regionId; p.label = "France";
        if (p.planForm == ArchitecturalStyleProfile::PlanForm::LinearSingleStorey)
            p.planForm = ArchitecturalStyleProfile::PlanForm::HalfTimberedHall;
        p.exposedStone = true; p.halfTimbered = p.halfTimbered || p.styleId == "medieval";
        p.eaveOverhang = 0.35f; p.gardenHint = true;
        if (p.historicalMaterialIds.empty()) p.historicalMaterialIds = {"limestone", "timber", "terracotta-tile", "slate"};
    } else if (regionId == "england") {
        p.regionId = regionId; p.label = "England";
        if (p.styleId == "medieval" || p.styleId == "northern-renaissance") {
            p.planForm = ArchitecturalStyleProfile::PlanForm::HalfTimberedHall;
            p.halfTimbered = true; p.exposedStone = false;
            p.upperFloorOverhang = true;
            p.roofPitchMinDeg = 50.0f; p.roofPitchMaxDeg = 60.0f;
            p.wallRole = ArchitecturalMaterialRole::Plaster;
            p.upperWallRole = ArchitecturalMaterialRole::Timber;
            p.timberRole = ArchitecturalMaterialRole::Timber;
            p.roofRole = ArchitecturalMaterialRole::RoofSlate;
        }
        p.gardenHint = true;
        if (p.historicalMaterialIds.empty()) p.historicalMaterialIds = {"timber", "limestone", "brick", "slate", "glass"};
    } else if (regionId == "germany-central-europe") {
        p.regionId = regionId; p.label = "German and Central Europe";
        if (p.styleId == "medieval" || p.styleId == "northern-renaissance")
            p.halfTimbered = true;
        p.roofPitchMinDeg = std::max(p.roofPitchMinDeg, 40.0f);
        p.gardenHint = true;
        if (p.historicalMaterialIds.empty()) p.historicalMaterialIds = {"timber", "sandstone", "brick", "slate", "terracotta-tile"};
    } else if (regionId == "italy") {
        p.regionId = regionId; p.label = "Italy";
        if (p.styleId == "roman-classical" || p.styleId == "italian-renaissance" ||
            p.styleId == "baroque" || p.styleId == "palladian") {
            p.courtyard = true; p.peristyle = p.peristyle || p.styleId == "roman-classical";
            p.gardenHint = true; p.exposedStone = false; p.whitewashed = false;
            p.wallRole = ArchitecturalMaterialRole::Plaster;
            p.upperWallRole = ArchitecturalMaterialRole::Plaster;
            p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        }
        if (p.historicalMaterialIds.empty()) p.historicalMaterialIds = {"limestone", "marble", "terracotta-tile", "timber"};
    } else if (regionId == "greece") {
        p.regionId = regionId; p.label = "Greece";
        if (p.styleId == "ancient-greek") {
            p.planForm = ArchitecturalStyleProfile::PlanForm::Courtyard;
            p.courtyard = true; p.peristyle = true; p.gardenHint = true;
            p.whitewashed = true; p.exposedStone = false;
            p.wallRole = ArchitecturalMaterialRole::Whitewash;
            p.upperWallRole = ArchitecturalMaterialRole::Whitewash;
            p.trimRole = ArchitecturalMaterialRole::StoneTrim;
            p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
            p.roofPitchMinDeg = 12.0f; p.roofPitchMaxDeg = 20.0f;
            p.defaultFloors = 1; p.hearth = false; p.shutterForm = ArchitecturalStyleProfile::ShutterForm::Wooden;
        }
        if (p.historicalMaterialIds.empty()) p.historicalMaterialIds = {"limestone", "marble", "timber", "terracotta-tile", "lime-plaster"};
    } else if (regionId == "scandinavia" || regionId == "balkans" || regionId == "eastern-europe") {
        p.regionId = regionId;
        p.label = regionId == "scandinavia" ? "Scandinavia" :
                  regionId == "balkans" ? "Balkans" : "Eastern Europe";
        p.exposedStone = regionId != "scandinavia";
        p.roofPitchMinDeg = std::max(p.roofPitchMinDeg, 35.0f);
        if (p.historicalMaterialIds.empty())
            p.historicalMaterialIds = regionId == "scandinavia"
                ? std::vector<std::string>{"timber", "stone", "slate", "thatch"}
                : std::vector<std::string>{"timber", "stone", "brick", "lime-plaster", "terracotta-tile"};
    }
    // Typology-driven plan-form overrides only (region presets are applied
    // once by resolve() so this function never recurses).
    if (p.typologyId == "casa-alentejana" || p.typologyId == "monte") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlentejoWing;
    } else if (p.typologyId == "casa-algarvia") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlgarveTerrace;
    } else if (p.typologyId == "palheiro") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::MadeiraAframe;
    } else if (p.typologyId == "casa-acoriana" || p.typologyId == "casa-de-sobrado") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
    } else if (p.typologyId == "domus" || p.typologyId == "villa-rustica") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::RomanDomus;
        p.peristyle = true; p.courtyard = true; p.gardenHint = true;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
        p.wallRole = ArchitecturalMaterialRole::Plaster;
        p.upperWallRole = ArchitecturalMaterialRole::Plaster;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.exposedStone = false;
        p.defaultFloors = 1;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::None;
    } else if (p.typologyId == "courtyard-house") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::Courtyard;
        p.courtyard = true; p.gardenHint = true; p.cistern = true;
    }
}

ArchitecturalStyleProfile ArchitecturalStyleCatalog::resolve(
    const HistoricalDatabase& db, const std::string& styleId,
    const std::string& regionId, const std::string& typologyId,
    const std::string& periodId) {
    ArchitecturalStyleProfile p;
    p.styleId = styleId.empty() ? "portuguese-vernacular" : styleId;
    p.regionId = regionId.empty() ? "portugal" : regionId;
    p.typologyId = typologyId.empty() ? "house" : typologyId;
    p.label = p.regionId;
    const HistoricalStyle* style = db.findStyle(p.styleId);
    const bool vernacular = p.styleId == "portuguese-vernacular";
    // If typology implies a specific regional tradition and the requested
    // region is generic (or empty), apply that regional preset instead.
    std::string region = p.regionId;
    if (p.typologyId == "casa-alentejana" || p.typologyId == "monte") {
        if (region == "portugal" || region.empty()) region = "portugal-alentejo";
    } else if (p.typologyId == "casa-algarvia") {
        if (region == "portugal" || region.empty()) region = "portugal-algarve";
    } else if (p.typologyId == "palheiro") {
        if (region == "portugal" || region.empty()) region = "portugal-madeira";
    } else if (p.typologyId == "casa-acoriana") {
        if (region == "portugal" || region.empty()) region = "portugal-azores";
    } else if (p.typologyId == "casa-de-sobrado") {
        if (region == "portugal" || region.empty()) region = "portugal-minho";
    }
    if (style && !vernacular) {
        // Non-vernacular styles: regional adaptation establishes climate/
        // material base, then the historical style preset defines the formal
        // language; finally the requested region re-applies only its label.
        applyRegionPreset(p, region);
        applyStylePreset(p, *style);
        p.regionId = region;
        p.provenance.push_back("style:" + style->id);
        for (const auto& tag : style->characteristics.regionalVariationNotes)
            p.compatibilityNotes.push_back(tag);
        if (region == "england" &&
            (p.styleId == "medieval" || p.styleId == "northern-renaissance")) {
            p.halfTimbered = true; p.upperFloorOverhang = true;
            p.planForm = ArchitecturalStyleProfile::PlanForm::HalfTimberedHall;
            p.roofRole = ArchitecturalMaterialRole::RoofSlate;
            p.wallRole = ArchitecturalMaterialRole::Plaster;
            p.upperWallRole = ArchitecturalMaterialRole::Plaster;
            p.timberRole = ArchitecturalMaterialRole::Timber;
        }
        if ((p.styleId == "medieval" || p.styleId == "northern-renaissance") &&
            (region == "france" || region == "germany-central-europe")) {
            p.halfTimbered = true;
        }
    } else {
        if (style) {
            applyStylePreset(p, *style);
            p.provenance.push_back("style:" + style->id);
            for (const auto& tag : style->characteristics.regionalVariationNotes)
                p.compatibilityNotes.push_back(tag);
        } else {
            p.provenance.push_back("style:fallback:" + p.styleId);
        }
        applyRegionPreset(p, region);
    }
    // Re-apply typology plan-form override after regional preset.
    if (p.typologyId == "casa-alentejana" || p.typologyId == "monte")
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlentejoWing;
    else if (p.typologyId == "casa-algarvia")
        p.planForm = ArchitecturalStyleProfile::PlanForm::AlgarveTerrace;
    else if (p.typologyId == "palheiro")
        p.planForm = ArchitecturalStyleProfile::PlanForm::MadeiraAframe;
    else if (p.typologyId == "casa-acoriana" || p.typologyId == "casa-de-sobrado")
        p.planForm = ArchitecturalStyleProfile::PlanForm::TwoStoreyNorthern;
    if (p.typologyId == "domus" || p.typologyId == "villa-rustica") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::RomanDomus;
        p.peristyle = true; p.courtyard = true; p.gardenHint = true;
        p.roofForm = ArchitecturalStyleProfile::RoofForm::Hip;
        p.shutterForm = ArchitecturalStyleProfile::ShutterForm::None;
        p.wallRole = ArchitecturalMaterialRole::Plaster;
        p.upperWallRole = ArchitecturalMaterialRole::Plaster;
        p.trimRole = ArchitecturalMaterialRole::StoneTrim;
        p.exposedStone = false;
        p.defaultFloors = 1;
        p.chimneyForm = ArchitecturalStyleProfile::ChimneyForm::None;
    } else if (p.typologyId == "courtyard-house") {
        p.planForm = ArchitecturalStyleProfile::PlanForm::Courtyard;
        p.courtyard = true; p.gardenHint = true; p.cistern = true;
    }
    if (style && !vernacular && !style->characteristics.materialIds.empty()) {
        p.historicalMaterialIds = style->characteristics.materialIds;
    } else if (p.historicalMaterialIds.empty()) {
        if (style && !style->characteristics.materialIds.empty())
            p.historicalMaterialIds = style->characteristics.materialIds;
        else
            p.historicalMaterialIds = {"granite", "timber", "terracotta-tile", "lime-plaster"};
    }
    // Keep only historically available materials for the selected period/region
    // when the database knows better; record notes for review.
    if (db.findRegion(p.regionId)) {
        std::vector<std::string> filtered;
        for (const auto& m : p.historicalMaterialIds) {
            if (db.findMaterial(m) == nullptr) continue;
            filtered.push_back(m);
        }
        if (!filtered.empty()) p.historicalMaterialIds = filtered;
    }
    if (periodId.empty() && style && !style->periodIds.empty())
        p.provenance.push_back("period:" + style->periodIds.front());
    else if (!periodId.empty())
        p.provenance.push_back("period:" + periodId);
    p.componentStyle = componentStyleForProfile(p);
    return p;
}
