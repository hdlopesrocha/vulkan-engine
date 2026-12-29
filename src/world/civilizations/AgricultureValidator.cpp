#include "src/world/civilizations/AgricultureValidator.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace {
bool hasStruct(const AgriculturalLandscapeDesign& d, AgriculturalStructure::Type t) {
    for (const auto& s : d.structures) if (s.type == t) return true;
    return false;
}
bool hasBuilding(const AgriculturalLandscapeDesign& d, AgriculturalBuilding::Type t) {
    for (const auto& b : d.buildings) if (b.type == t) return true;
    return false;
}
bool hasIrrigationType(const AgriculturalLandscapeDesign& d, IrrigationFeature::Type t) {
    for (const auto& f : d.irrigation) if (f.type == t) return true;
    return false;
}
bool contains(const std::string& s, const char* needle) { return s.find(needle) != std::string::npos; }
}  // namespace

ArchitecturalValidationReport AgricultureValidator::validate(
    const HistoricalDatabase* db, const AgriculturalLandscapeConfig& config,
    const AgriculturalProfile& profile, const AgriculturalLandscapeDesign& design,
    int resolvedYear) {
    ArchitecturalValidationReport report;
    if (design.plan.primitives.empty()) {
        report.addError("empty-landscape", "Agricultural landscape has no SDF primitives", "plan");
        return report;
    }
    for (size_t i = 0; i < design.plan.primitives.size(); ++i)
        if (!design.plan.primitives[i].valid())
            report.addError("invalid-primitive", "Invalid SDF primitive",
                            design.plan.primitives[i].label + "#" + std::to_string(i));
    const glm::vec3 lo = design.plan.boundsMin(), hi = design.plan.boundsMax();
    if (!std::isfinite(lo.x) || !std::isfinite(hi.x) || hi.x <= lo.x ||
        hi.y <= lo.y || hi.z <= lo.z) {
        report.addError("invalid-bounds", "Landscape bounds empty/non-finite", "plan");
        return report;
    }
    const float margin = 2.5f;
    const float minX = std::min(-config.width * 0.5f, lo.x) - margin;
    const float maxX = std::max(config.width * 0.5f, hi.x) + margin;
    const float minZ = std::min(-config.depth * 0.5f, lo.z) - margin;
    const float maxZ = std::max(config.depth * 0.5f, hi.z) + margin;

    if (design.parcels.empty()) {
        report.addError("no-parcels", "Landscape has no field parcels", "fields");
    }
    std::set<std::string> parcelIds;
    float cultivatedArea = 0.0f;
    for (const auto& p : design.parcels) {
        if (!p.valid()) report.addError("invalid-parcel", "Invalid field parcel", p.id);
        if (!parcelIds.insert(p.id).second)
            report.addError("duplicate-parcel", "Duplicate parcel id", p.id);
        if (p.center.x < minX || p.center.x > maxX || p.center.z < minZ || p.center.z > maxZ)
            report.addError("parcel-outside-bounds", "Parcel center outside landscape bounds", p.id);
        if (!p.fallow && !p.pasture) cultivatedArea += p.size.x * p.size.z;
        if (!p.fallow && !p.pasture && p.cropId.empty())
            report.addError("parcel-missing-crop", "Cultivated parcel has no crop", p.id);
        if (!p.fallow && !p.pasture && p.growthStage.empty())
            report.addError("parcel-missing-stage", "Cultivated parcel has no growth stage", p.id);
        if (!config.irrigationEnabled && p.irrigated)
            report.addError("irrigated-without-water", "Parcel marked irrigated while irrigation disabled", p.id);
    }
    if (cultivatedArea <= 0.0f)
        report.addError("no-cultivated-area", "Landscape has no cultivated crop area", "fields");

    // Historical crop/system checks.
    if (!db) {
        report.addWarning("no-database", "Historical database not supplied", "plan");
    } else {
        HistoricalQueryContext ctx;
        ctx.regionId = config.regionId.empty() ? profile.regionId : config.regionId;
        ctx.periodId = config.periodId;
        ctx.year = resolvedYear;
        ctx.cultureIds = config.cultureIds;
        bool systemAccepted = false;
        for (const auto& c : db->agriculturalSystemsFor(ctx)) {
            if (c.id == profile.systemId) {
                if (!c.hardRejected) systemAccepted = true;
                else report.addWarning("system-period", "Agricultural system outside documented region/year",
                                       profile.systemId);
                break;
            }
        }
        if (!systemAccepted)
            report.addWarning("system-unverified", "Agricultural system not verified by database for context",
                              profile.systemId);
        for (const auto& p : design.parcels) {
            if (p.cropId.empty() || p.fallow || p.pasture) continue;
            const Crop* crop = db->findCrop(p.cropId);
            if (!crop) {
                report.addError("unknown-crop", "Crop id not found in historical database", p.cropId);
                continue;
            }
            bool ok = false;
            for (const auto& c : db->cropsFor(ctx)) {
                if (c.id == p.cropId) {
                    if (!c.hardRejected) ok = true;
                    else report.addError("crop-unavailable",
                                         "Crop not historically available for region/year: " + c.reason,
                                         p.cropId);
                    break;
                }
            }
            if (!ok && !db->cropAvailableIn(p.cropId, ctx.regionId, resolvedYear))
                report.addError("crop-anachronism",
                                "Crop unavailable/anachronistic for region/year", p.cropId);
            if ((crop->waterNeeds == "high" || crop->waterNeeds.rfind("high", 0) == 0) && !config.irrigationEnabled)
                report.addError("crop-water-requirement",
                                "High-water crop requires irrigation but irrigation is disabled", p.cropId);
        }
        for (const auto& p : design.plantings) {
            if (!p.valid()) report.addError("invalid-planting", "Invalid agricultural planting", p.id);
            if (p.position.x < lo.x - margin || p.position.x > hi.x + margin ||
                p.position.z < lo.z - margin || p.position.z > hi.z + margin)
                report.addError("planting-outside-bounds", "Planting outside landscape bounds", p.id);
            bool ok = db->cropAvailableIn(p.cropId, ctx.regionId, resolvedYear);
            if (!ok)
                report.addError("planting-crop-unavailable",
                                "Planting crop unavailable for region/year", p.cropId);
        }
    }

    // Spatial systems.
    std::set<std::string> placeIds;
    for (const auto& b : design.buildings) {
        if (!b.valid()) report.addError("invalid-building", "Invalid farm building", b.id);
        if (!placeIds.insert(b.id).second)
            report.addError("duplicate-building", "Duplicate farm building id", b.id);
        if (b.position.x < lo.x - margin || b.position.x > hi.x + margin ||
            b.position.z < lo.z - margin || b.position.z > hi.z + margin)
            report.addError("building-outside-bounds", "Farm building outside landscape bounds", b.id);
        if (!b.connectedToAccessPath)
            report.addWarning("building-disconnected", "Farm building not connected to access path", b.id);
    }
    if (config.includeFarmBuildings) {
        if (design.buildings.empty())
            report.addError("missing-farm-buildings", "Farm buildings requested but none generated", "buildings");
        bool hasHouse = hasBuilding(design, AgriculturalBuilding::Type::Farmhouse) ||
                        hasBuilding(design, AgriculturalBuilding::Type::EstateHouse) ||
                        hasBuilding(design, AgriculturalBuilding::Type::VillaRustica) ||
                        hasBuilding(design, AgriculturalBuilding::Type::Palheiro);
        if (!hasHouse)
            report.addWarning("missing-farmhouse", "No farmhouse/estate house recorded", "buildings");
        bool isCropSystem = !profile.pastureDominant;
        if (isCropSystem) {
            bool hasFunctional = false;
            for (const auto& b : design.buildings) {
                switch (b.type) {
                    case AgriculturalBuilding::Type::Barn:
                    case AgriculturalBuilding::Type::Stable:
                    case AgriculturalBuilding::Type::AnimalShelter:
                    case AgriculturalBuilding::Type::Granary:
                    case AgriculturalBuilding::Type::Espigueiro:
                    case AgriculturalBuilding::Type::Shed:
                    case AgriculturalBuilding::Type::Workshop:
                    case AgriculturalBuilding::Type::WineCellar:
                    case AgriculturalBuilding::Type::OlivePress:
                    case AgriculturalBuilding::Type::Mill:
                    case AgriculturalBuilding::Type::WaterMill:
                    case AgriculturalBuilding::Type::WindMill:
                    case AgriculturalBuilding::Type::DryingFloor:
                    case AgriculturalBuilding::Type::Storage:
                    case AgriculturalBuilding::Type::Eira:
                    case AgriculturalBuilding::Type::Pombal:
                        hasFunctional = true; break;
                    default: break;
                }
            }
            if (!hasFunctional)
                report.addWarning("no-functional-farm-building",
                                  "Crop system lacks barn/granary/cellar/mill/storage building", "buildings");
        }
    }
    if (!hasStruct(design, AgriculturalStructure::Type::Path) &&
        !hasStruct(design, AgriculturalStructure::Type::AccessTrack))
        report.addError("missing-access-path", "Agricultural landscape has no access path/track", "circulation");

    // Rotation/fallow checks for open-field/strip systems.
    if (profile.openField || profile.stripFields) {
        std::set<int> groups;
        bool anyFallow = false;
        int stripCount = 0;
        for (const auto& p : design.parcels) {
            if (p.rotationGroup > 0) groups.insert(p.rotationGroup);
            if (p.fallow) anyFallow = true;
            if (contains(p.layoutStyle, "strip") || contains(p.layoutStyle, "open-field")) ++stripCount;
        }
        if (groups.size() < 2)
            report.addError("open-field-rotation",
                            "Open-field system needs at least two rotation groups", profile.systemId);
        if (!anyFallow && !profile.rotationPatterns.empty())
            report.addWarning("open-field-fallow", "Open-field system has no fallow parcel", profile.systemId);
        if (stripCount < 2)
            report.addError("open-field-strips", "Open-field system needs strip parcels", profile.systemId);
    }

    // Terracing/gradient checks.
    const float slope = config.slopeDeg >= 0.0f ? config.slopeDeg : profile.defaultSlopeDeg;
    if ((profile.terraced || slope > 8.0f) && design.terraceCount < 1)
        report.addError("missing-terraces", "Terraced system has no terraces", "terrain");
    if (slope > 8.0f && design.terraceCount < 2)
        report.addError("slope-needs-terraces", "Steep slope requires multiple terraces", "terrain");
    if (profile.terraced) {
        bool hasTerracedParcel = false;
        for (const auto& p : design.parcels) if (p.terraced || p.terraceLevel > 0) hasTerracedParcel = true;
        if (!hasTerracedParcel && !hasStruct(design, AgriculturalStructure::Type::DryStoneTerrace) &&
            !hasStruct(design, AgriculturalStructure::Type::RetainingWall))
            report.addError("terrace-structures", "Terraced profile lacks terrace parcels/walls", "terrain");
    }

    // Irrigation checks.
    bool anyIrrigatedParcel = false;
    for (const auto& p : design.parcels) if (p.irrigated) anyIrrigatedParcel = true;
    if (anyIrrigatedParcel && design.irrigation.empty())
        report.addError("irrigated-without-features",
                        "Irrigated parcels require irrigation features", "water");
    if (config.irrigationEnabled && (profile.irrigated || profile.addLevadas || profile.addAcequias)) {
        if (design.irrigation.empty())
            report.addError("missing-irrigation", "Irrigated tradition requires water-management features", "water");
        else {
            bool channel = false;
            for (const auto& f : design.irrigation) {
                if (!f.valid()) report.addError("invalid-irrigation", "Invalid irrigation feature", f.id);
                if (!placeIds.insert(f.id).second)
                    report.addError("duplicate-irrigation", "Duplicate irrigation feature id", f.id);
                if (f.position.x < lo.x - margin || f.position.x > lo.x + 0.0f + (hi.x - lo.x) + margin ||
                    f.position.z < lo.z - margin || f.position.z > hi.z + margin)
                    report.addWarning("irrigation-outside-bounds", "Irrigation feature outside bounds", f.id);
                if (f.type == IrrigationFeature::Type::IrrigationChannel ||
                    f.type == IrrigationFeature::Type::Ditch ||
                    f.type == IrrigationFeature::Type::Levada ||
                    f.type == IrrigationFeature::Type::Acequia ||
                    f.type == IrrigationFeature::Type::Aqueduct) channel = true;
                for (const auto& plot : f.connectedPlotIds)
                    if (!parcelIds.count(plot))
                        report.addWarning("irrigation-dangling-plot", "Irrigation connects to unknown parcel", plot);
            }
            if (!channel && profile.irrigated)
                report.addError("missing-water-distribution",
                                "Irrigated tradition lacks channel/ditch/levada/acequia", "water");
        }
    } else if (!config.irrigationEnabled && !design.irrigation.empty()) {
        report.addWarning("irrigation-disabled-features",
                          "Irrigation disabled but irrigation features present", "water");
    }
    if (profile.addLevadas && !hasIrrigationType(design, IrrigationFeature::Type::Levada))
        report.addError("missing-levada", "Madeira irrigation requires levada", "water");
    if (profile.addAcequias && !hasIrrigationType(design, IrrigationFeature::Type::Acequia))
        report.addError("missing-acequia", "Iberian irrigation requires acequia", "water");

    // Livestock checks.
    for (const auto& h : design.livestock) {
        if (!h.valid()) report.addError("invalid-livestock", "Invalid livestock record", h.id);
        if (!placeIds.insert(h.id).second)
            report.addError("duplicate-livestock", "Duplicate livestock id", h.id);
        if (h.pastureCenter.x < minX || h.pastureCenter.x > maxX ||
            h.pastureCenter.z < minZ || h.pastureCenter.z > maxZ)
            report.addWarning("pasture-outside-bounds", "Pasture center near/outside bounds", h.id);
        if (!h.waterSourceId.empty() && !placeIds.count(h.waterSourceId) &&
            !hasIrrigationType(design, IrrigationFeature::Type::Trough) &&
            !hasIrrigationType(design, IrrigationFeature::Type::Well))
            report.addWarning("livestock-water", "Livestock references missing water source", h.waterSourceId);
        if (!h.shelterId.empty() && !placeIds.count(h.shelterId))
            report.addWarning("livestock-shelter", "Livestock references missing shelter", h.shelterId);
    }
    if (config.livestockEnabled && !profile.livestockSpecies.empty() && design.livestock.empty())
        report.addWarning("no-livestock", "Livestock requested/enabled but no herds generated", "livestock");
    if (profile.montado) {
        bool hasMontadoTrees = false;
        for (const auto& p : design.plantings)
            if (p.cropId == "cork-oak" || p.cropId == "holm-oak") hasMontadoTrees = true;
        if (!hasMontadoTrees)
            report.addError("montado-missing-oaks", "Montado landscape requires cork/holm oak plantings", "plantings");
    }
    if (profile.vineyardDominant) {
        bool vines = false;
        for (const auto& p : design.plantings) if (p.cropId == "grapevine") vines = true;
        if (!vines) report.addError("vineyard-missing-vines", "Vineyard system requires grapevine plantings", "plantings");
    }
    if (profile.oliveDominant) {
        bool olives = false;
        for (const auto& p : design.plantings) if (p.cropId == "olive") olives = true;
        if (!olives) report.addWarning("olive-missing-groves", "Olive system has no olive tree plantings", "plantings");
    }
    if (profile.orchardDominant) {
        bool fruit = false;
        for (const auto& p : design.plantings)
            if (p.layer == AgriculturalPlanting::Layer::Tree &&
                (p.cropId == "fig" || p.cropId == "almond" || p.cropId == "carob" ||
                 p.cropId == "apple" || p.cropId == "pear" || p.cropId == "citrus-crop" ||
                 p.cropId == "olive")) fruit = true;
        if (!fruit) report.addWarning("orchard-missing-trees", "Orchard system lacks orchard tree plantings", "plantings");
    }

    // Boundaries/season/provenance.
    if (config.includeBoundaries && profile.terrainType != "plain" &&
        !hasStruct(design, AgriculturalStructure::Type::StoneWall) &&
        !hasStruct(design, AgriculturalStructure::Type::DryStoneTerrace) &&
        !hasStruct(design, AgriculturalStructure::Type::RetainingWall) &&
        !hasStruct(design, AgriculturalStructure::Type::Hedge) &&
        !hasStruct(design, AgriculturalStructure::Type::Fence))
        report.addWarning("missing-boundaries", "Landscape has no field boundary structures", "boundaries");
    if (design.season.empty())
        report.addError("missing-season", "Seasonal state missing", "season");
    if (design.growthMonth < 1 || design.growthMonth > 12)
        report.addError("invalid-growth-month", "Growth month outside 1..12", "season");
    if (design.plan.provenance.empty())
        report.addWarning("no-provenance", "No provenance recorded", "plan");
    report.addInfo("validation-complete", "Agricultural landscape validated", profile.systemId);
    return report;
}
