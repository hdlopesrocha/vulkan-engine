#include "src/world/civilizations/ReligiousArchitectureValidator.hpp"

#include <algorithm>
#include <cmath>
#include <set>

namespace {
bool hasGroup(const ArchitecturalPlan& plan, const std::string& group) {
    for (const auto& p : plan.primitives) if (p.group == group) return true;
    return false;
}
bool hasLabel(const ArchitecturalPlan& plan, const std::string& text) {
    for (const auto& p : plan.primitives) if (p.label.find(text) != std::string::npos) return true;
    return false;
}
bool hasRoom(const ArchitecturalPlan& plan, ResidentialRoom::Function fn) {
    for (const auto& r : plan.rooms) if (r.function == fn) return true;
    return false;
}
bool overlapXZ(const ResidentialRoom& a, const ResidentialRoom& b, float tol) {
    return a.min.x < b.max.x - tol && b.min.x < a.max.x - tol &&
           a.min.z < b.max.z - tol && b.min.z < a.max.z - tol;
}
}  // namespace

ArchitecturalValidationReport ReligiousArchitectureValidator::validate(
    const HistoricalDatabase* db, const ReligiousBuildingConfig& config,
    const ReligiousArchitectureProfile& profile, const ArchitecturalPlan& plan,
    int resolvedYear) {
    ArchitecturalValidationReport report;
    if (plan.primitives.empty()) {
        report.addError("empty-plan", "Religious plan has no primitives", "plan");
        return report;
    }
    for (size_t i = 0; i < plan.primitives.size(); ++i) {
        if (!plan.primitives[i].valid())
            report.addError("invalid-primitive", "Invalid primitive dimensions",
                            plan.primitives[i].label + "#" + std::to_string(i));
    }
    const glm::vec3 lo = plan.boundsMin(), hi = plan.boundsMax();
    if (!std::isfinite(lo.x) || !std::isfinite(hi.x) || hi.x <= lo.x ||
        hi.y <= lo.y || hi.z <= lo.z) {
        report.addError("invalid-bounds", "Plan bounds empty/non-finite", "plan");
        return report;
    }
    if (!hasGroup(plan, "foundation") && !hasGroup(plan, "floors"))
        report.addWarning("missing-floor", "No foundation/floor primitives", "plan");
    if (!hasGroup(plan, "walls") && !hasGroup(plan, "navy-walls"))
        report.addError("missing-walls", "No main wall primitives", "plan");
    if (!hasGroup(plan, "roof"))
        report.addError("missing-roof", "No main nave roof primitives", "plan");
    if (!hasRoom(plan, ResidentialRoom::Function::Nave) &&
        profile.planKind != ReligiousArchitectureProfile::PlanKind::MosqueHypostyle)
        report.addError("missing-nave", "No nave room metadata", "plan");
    if (!hasRoom(plan, ResidentialRoom::Function::Sanctuary) &&
        profile.planKind != ReligiousArchitectureProfile::PlanKind::SynagogueHall &&
        profile.planKind != ReligiousArchitectureProfile::PlanKind::MosqueHypostyle &&
        !(profile.planKind == ReligiousArchitectureProfile::PlanKind::Chapel))
        report.addWarning("missing-sanctuary", "No sanctuary/choir room metadata", "plan");
    if (!hasGroup(plan, "altar") &&
        profile.planKind != ReligiousArchitectureProfile::PlanKind::MosqueHypostyle &&
        profile.planKind != ReligiousArchitectureProfile::PlanKind::SynagogueHall &&
        profile.planKind != ReligiousArchitectureProfile::PlanKind::OrthodoxCrossInSquare &&
        profile.traditionId != "jewish" && profile.traditionId != "islamic" &&
        profile.traditionId != "orthodox")
        report.addError("missing-altar", "Christian plan lacks altar/retable", "plan");

    // Main roof support/coverage against nave room.
    if (hasGroup(plan, "roof")) {
        glm::vec3 rlo(1e9f), rhi(-1e9f);
        for (const auto& p : plan.primitives) {
            if (p.group != "roof" || p.operation != ArchitecturalPrimitive::Operation::Add) continue;
            rlo = glm::min(rlo, p.boundsMin()); rhi = glm::max(rhi, p.boundsMax());
        }
        const ResidentialRoom* nave = nullptr;
        for (const auto& r : plan.rooms)
            if (r.function == ResidentialRoom::Function::Nave) { nave = &r; break; }
        if (nave) {
            if (rlo.x > nave->min.x + 0.1f || rhi.x < nave->max.x - 0.1f ||
                rlo.z > nave->min.z + 0.1f || rhi.z < nave->max.z - 0.1f)
                report.addError("roof-coverage", "Main roof does not cover nave footprint", "roof");
            const float wallTop = nave->max.y;
            if (rlo.y < wallTop - 1.0f || rlo.y > wallTop + 1.2f)
                report.addWarning("roof-support", "Main roof height does not sit near nave wall top", "roof");
        }
    }
    // Openings valid + cuts.
    std::set<std::string> cutIds;
    for (const auto& p : plan.primitives)
        if (p.operation == ArchitecturalPrimitive::Operation::Cut &&
            p.group == "openings-cut") cutIds.insert(p.label);
    for (const auto& op : plan.openings) {
        if (!op.valid())
            report.addError("invalid-opening", "Opening invalid dimensions", op.id);
        if (cutIds.find(op.id) == cutIds.end())
            report.addError("opening-without-cut", "Opening has no wall cut", op.id);
    }
    // Rooms validity and overlaps (skip tower/cloister gardens vs nave?).
    std::set<std::string> ids;
    for (const auto& r : plan.rooms) {
        if (!r.valid())
            report.addError("invalid-room", "Room invalid bounds/height", r.id);
        if (!ids.insert(r.id).second)
            report.addError("duplicate-room", "Duplicate room id", r.id);
    }
    for (size_t i = 0; i < plan.rooms.size(); ++i) {
        for (size_t j = i + 1; j < plan.rooms.size(); ++j) {
            const auto& a = plan.rooms[i]; const auto& b = plan.rooms[j];
            if (a.floorIndex != b.floorIndex) continue;
            if (a.openToSky || b.openToSky) continue;
            if (a.function == ResidentialRoom::Function::BellTower ||
                b.function == ResidentialRoom::Function::BellTower) continue;
            if (overlapXZ(a, b, 0.45f))
                report.addError("room-overlap", "Rooms overlap: " + a.id + " / " + b.id, a.id);
        }
    }
    // Profile feature requirements.
    if (profile.dome && !hasGroup(plan, "dome"))
        report.addError("missing-dome", "Profile requires a dome", "plan");
    if (profile.flyingButtresses && !hasGroup(plan, "flying-buttresses"))
        report.addError("missing-flying-buttresses", "Profile requires flying buttresses", "plan");
    if (profile.buttresses && !hasGroup(plan, "buttresses") &&
        !hasGroup(plan, "flying-buttresses"))
        report.addWarning("missing-buttresses", "Profile expects buttresses", "plan");
    if (profile.roseWindow && !hasGroup(plan, "rose-window"))
        report.addError("missing-rose-window", "Profile requires a rose window", "plan");
    if (profile.stainedGlass && !hasGroup(plan, "glazing"))
        report.addWarning("missing-glazing", "Profile expects glazed windows", "plan");
    if (profile.cloister && !hasGroup(plan, "cloister"))
        report.addError("missing-cloister", "Monastic/configured cloister missing", "plan");
    if (profile.monastic && !hasGroup(plan, "monastery"))
        report.addError("missing-monastery-ranges", "Monastic ranges missing", "plan");
    if (profile.iconostasis && !hasGroup(plan, "iconostasis"))
        report.addError("missing-iconostasis", "Orthodox church requires iconostasis", "plan");
    if (profile.minaret && !hasLabel(plan, "minaret"))
        report.addError("missing-minaret", "Islamic plan requires a minaret", "plan");
    if (profile.bimah && !hasGroup(plan, "bimah"))
        report.addError("missing-bimah", "Synagogue requires bimah", "plan");
    if (profile.pointedArches && !hasGroup(plan, "pointed-arches"))
        report.addWarning("missing-pointed-arches", "Gothic profile expects pointed arch details", "plan");
    if (profile.horseshoeArches && !hasGroup(plan, "horseshoe-arches"))
        report.addWarning("missing-horseshoe-arches", "Mudéjar/Islamic profile expects horseshoe arches", "plan");
    if (profile.towerKind != ReligiousArchitectureProfile::TowerKind::None) {
        const bool tower = hasGroup(plan, "tower") || hasLabel(plan, "minaret") ||
                           hasGroup(plan, "dome") || hasLabel(plan, "bell-gable");
        if (!tower) report.addError("missing-tower", "Expected tower/dome/bell gable missing", "plan");
    }
    if (profile.styleId == "portuguese-manueline" && !hasGroup(plan, "portal"))
        report.addError("missing-manueline-portal", "Manueline plan requires ornate portal", "plan");

    // Historical checks.
    if (plan.provenance.empty())
        report.addWarning("no-provenance", "No historical provenance recorded", "plan");
    if (!db) {
        report.addWarning("no-database", "Historical database not supplied", "plan");
        return report;
    }
    HistoricalQueryContext ctx;
    ctx.regionId = config.regionId.empty() ? profile.regionId : config.regionId;
    ctx.periodId = config.periodId;
    ctx.year = resolvedYear;
    ctx.cultureIds = config.cultureIds;
    ctx.styleId = profile.styleId;
    ctx.typologyId = config.typologyId;
    bool styleOk = false;
    for (const auto& c : db->stylesFor(ctx))
        if (c.id == profile.styleId && !c.hardRejected) { styleOk = true; break; }
    if (!styleOk)
        report.addWarning("style-period-mismatch",
                          "Style not documented for region/year; verify period", profile.styleId);
    for (const auto& m : profile.historicalMaterialIds) {
        if (!db->findMaterial(m)) {
            report.addWarning("unknown-material", "Material id not found", m);
            continue;
        }
        if (resolvedYear > -1000000 && !db->materialAvailableIn(m, ctx.regionId, resolvedYear))
            report.addWarning("material-unavailable", "Material outside availability window", m);
    }
    if (resolvedYear > -1000000 && resolvedYear < 1750) {
        for (const auto& p : plan.primitives) {
            // Modern concrete not used in religious plans; check nonetheless.
            if (p.material == ArchitecturalMaterialRole::ModernConcrete &&
                !(profile.styleId == "modernism" || profile.styleId == "contemporary-european")) {
                report.addError("anachronistic-material", "Modern material before industrial era", p.label);
                break;
            }
        }
    }
    if (const BuildingTypology* typo = db->findTypology(config.typologyId)) {
        if (!typo->compatibleStyleIds.empty() &&
            std::find(typo->compatibleStyleIds.begin(), typo->compatibleStyleIds.end(),
                      profile.styleId) == typo->compatibleStyleIds.end()) {
            report.addWarning("typology-style", "Typology not explicitly linked to style",
                              config.typologyId);
        }
    }
    // Tradition-specific consistency.
    if (config.tradition == ReligiousTradition::Orthodox && !profile.dome)
        report.addError("orthodox-dome", "Orthodox church must have a dome", "plan");
    if (config.tradition == ReligiousTradition::Islamic && !hasLabel(plan, "minaret"))
        report.addError("islamic-minaret", "Islamic building must have a minaret", "plan");
    report.addInfo("validation-complete", "Religious plan validated", config.typologyId);
    return report;
}
