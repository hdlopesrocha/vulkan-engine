#include "src/world/civilizations/GardenValidator.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace {
bool hasStructure(const GardenDesign& d, GardenStructure::Type t) {
    for (const auto& s : d.structures) if (s.type == t) return true;
    return false;
}
int countPlantLayer(const GardenDesign& d, GardenPlanting::Layer l) {
    int n = 0; for (const auto& p : d.plantings) if (p.layer == l) ++n; return n;
}
}  // namespace

ArchitecturalValidationReport GardenValidator::validate(
    const HistoricalDatabase* db, const GardenConfig& config,
    const GardenLayoutProfile& profile, const GardenDesign& design, int resolvedYear) {
    ArchitecturalValidationReport report;
    if (design.plan.primitives.empty()) {
        report.addError("empty-garden", "Garden has no SDF primitives", "plan");
        return report;
    }
    for (size_t i = 0; i < design.plan.primitives.size(); ++i)
        if (!design.plan.primitives[i].valid())
            report.addError("invalid-primitive", "Invalid SDF primitive",
                            design.plan.primitives[i].label + "#" + std::to_string(i));
    const glm::vec3 lo = design.plan.boundsMin(), hi = design.plan.boundsMax();
    if (!std::isfinite(lo.x) || !std::isfinite(hi.x) || hi.x <= lo.x ||
        hi.y <= lo.y || hi.z <= lo.z) {
        report.addError("invalid-bounds", "Garden bounds empty/non-finite", "plan");
        return report;
    }
    const float margin = 1.5f;
    std::set<std::string> ids;
    for (const auto& p : design.plantings) {
        if (!p.valid()) report.addError("invalid-planting", "Invalid planting record", p.id);
        if (!ids.insert(p.id).second) report.addError("duplicate-planting", "Duplicate planting id", p.id);
        if (p.position.x < lo.x - margin || p.position.x > hi.x + margin ||
            p.position.z < lo.z - margin || p.position.z > hi.z + margin)
            report.addError("planting-outside-bounds", "Planting outside garden bounds", p.id);
    }
    std::set<std::string> sids, wids;
    for (const auto& s : design.structures) {
        if (!s.valid()) report.addError("invalid-structure", "Invalid garden structure", s.id);
        if (!sids.insert(s.id).second) report.addError("duplicate-structure", "Duplicate structure id", s.id);
        if (s.position.x < lo.x - margin || s.position.x > hi.x + margin ||
            s.position.z < lo.z - margin || s.position.z > hi.z + margin)
            report.addWarning("structure-outside-bounds", "Structure near/outside bounds", s.id);
    }
    for (const auto& w : design.waterFeatures) {
        if (!w.valid()) report.addError("invalid-water", "Invalid water feature", w.id);
        if (!wids.insert(w.id).second) report.addError("duplicate-water", "Duplicate water feature id", w.id);
        if (w.position.x < lo.x - margin || w.position.x > hi.x + margin ||
            w.position.z < lo.z - margin || w.position.z > hi.z + margin)
            report.addWarning("water-outside-bounds", "Water feature near/outside bounds", w.id);
    }
    bool hasPath = hasStructure(design, GardenStructure::Type::Path) ||
                   hasStructure(design, GardenStructure::Type::GardenStairs);
    if (!hasPath)
        report.addError("missing-paths", "Garden has no path/stairs records", "plan");
    bool needsEnclosure = profile.courtyard || profile.cloister || profile.formal ||
                          profile.publicPark || profile.typologyId == "kitchen-garden" ||
                          profile.typologyId == "mediterranean-terraced";
    bool hasEnclosure = hasStructure(design, GardenStructure::Type::Wall) ||
                        hasStructure(design, GardenStructure::Type::Hedge) ||
                        hasStructure(design, GardenStructure::Type::Fence) ||
                        hasStructure(design, GardenStructure::Type::HaHa) ||
                        hasStructure(design, GardenStructure::Type::RetainingWall) ||
                        hasStructure(design, GardenStructure::Type::Balustrade) ||
                        hasStructure(design, GardenStructure::Type::AzulejoWall);
    if (needsEnclosure && !hasEnclosure)
        report.addError("missing-enclosure", "Typology requires walls/hedges/boundary", "plan");
    if (design.plantings.empty())
        report.addError("no-plantings", "Garden has no plantings", "plan");
    const int trees = countPlantLayer(design, GardenPlanting::Layer::Tree);
    const int flowers = countPlantLayer(design, GardenPlanting::Layer::Flower);
    const int herbs = countPlantLayer(design, GardenPlanting::Layer::Herb);
    if (profile.cloister && herbs < 4)
        report.addError("cloister-herbs", "Monastic cloister garden needs herb plantings", "plantings");
    if ((profile.typologyId == "kitchen-garden" || profile.includesKitchenGarden) && herbs < 2)
        report.addWarning("kitchen-herbs", "Kitchen garden should include herbs/vegetables", "plantings");
    if ((profile.formal || profile.courtyard || profile.organic) && trees < 3)
        report.addWarning("few-trees", "Garden has fewer than three trees", "plantings");
    if (profile.organic && trees < 6)
        report.addError("landscape-trees", "Landscape garden needs groves/clumps of trees", "plantings");
    if ((profile.formal || profile.botanical || profile.publicPark) && flowers < 2)
        report.addWarning("few-flowers", "Ornamental garden has few flower beds/plantings", "plantings");
    if (profile.hasWaterCentre && config.waterEnabled) {
        if (design.waterFeatures.empty())
            report.addError("missing-water", "Tradition requires water features", "water");
        else {
            bool central = false;
            for (const auto& w : design.waterFeatures)
                if (w.central || w.type == GardenWaterFeature::Type::Fountain ||
                    w.type == GardenWaterFeature::Type::Pond ||
                    w.type == GardenWaterFeature::Type::Canal ||
                    w.type == GardenWaterFeature::Type::Pool) { central = true; break; }
            if (!central)
                report.addError("missing-central-water", "Tradition requires central/focal water", "water");
        }
    }
    if (config.slopeDeg > 8.0f && design.terraceCount < 2)
        report.addError("missing-terraces", "Steep slope requires terraced garden", "terrain");
    if (profile.terraced && !hasStructure(design, GardenStructure::Type::Terrace) &&
        !hasStructure(design, GardenStructure::Type::RetainingWall))
        report.addError("missing-terrace-structures", "Terraced profile lacks terrace/retaining structures", "terrain");
    if (profile.hasParterre && !hasStructure(design, GardenStructure::Type::Parterre) &&
        !hasStructure(design, GardenStructure::Type::Hedge))
        report.addWarning("missing-parterre", "Formal profile lacks parterre/hedge geometry", "plan");
    if (profile.cloister && !hasStructure(design, GardenStructure::Type::Loggia) &&
        !hasStructure(design, GardenStructure::Type::Arch))
        report.addWarning("cloister-arcade", "Cloister lacks arcade/loggia records", "plan");

    // Historical checks.
    if (!db) {
        report.addWarning("no-database", "Historical database not supplied", "plan");
        return report;
    }
    HistoricalQueryContext ctx;
    ctx.regionId = config.regionId.empty() ? profile.regionId : config.regionId;
    ctx.periodId = config.periodId;
    ctx.year = resolvedYear;
    ctx.cultureIds = config.cultureIds;
    bool traditionAccepted = false;
    for (const auto& c : db->gardenTraditionsFor(ctx)) {
        if (c.id == profile.traditionId) {
            if (!c.hardRejected) traditionAccepted = true;
            else report.addWarning("garden-tradition-period",
                                   "Garden tradition outside documented region/year", profile.traditionId);
            break;
        }
    }
    if (!traditionAccepted)
        report.addWarning("garden-tradition-unverified",
                          "Garden tradition not verified by database for context", profile.traditionId);
    // Every selected plant must be historically available at region/year.
    for (const auto& p : design.plantings) {
        if (!db->findGardenPlant(p.plantId)) {
            report.addWarning("unknown-plant", "Plant id not found in historical database", p.plantId);
            continue;
        }
        bool ok = false;
        for (const auto& c : db->gardenPlantsFor(ctx))
            if (c.id == p.plantId && !c.hardRejected) { ok = true; break; }
        if (!ok)
            report.addError("plant-unavailable",
                            "Plant is not historically available for region/year", p.plantId);
    }
    if (design.plan.provenance.empty())
        report.addWarning("no-provenance", "No provenance recorded", "plan");
    report.addInfo("validation-complete", "Garden validated", profile.typologyId);
    return report;
}
