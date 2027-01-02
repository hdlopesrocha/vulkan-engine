#include "src/world/civilizations/ArchitecturalValidator.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace {
bool overlapsXZ(const ResidentialRoom& a, const ResidentialRoom& b, float tolerance) {
    return a.min.x < b.max.x - tolerance && b.min.x < a.max.x - tolerance &&
           a.min.z < b.max.z - tolerance && b.min.z < a.max.z - tolerance;
}
}  // namespace

ArchitecturalValidationReport ArchitecturalValidator::validate(
    const HistoricalDatabase* db, const ResidentialBuildingConfig& config,
    const ArchitecturalStyleProfile& profile, const ArchitecturalPlan& plan,
    int resolvedYear) {
    ArchitecturalValidationReport report;
    validateGeometry(profile, plan, report);
    validateHistorical(db, config, profile, plan, resolvedYear, report);
    return report;
}

void ArchitecturalValidator::validateGeometry(const ArchitecturalStyleProfile& profile,
                                              const ArchitecturalPlan& plan,
                                              ArchitecturalValidationReport& report) {
    if (plan.primitives.empty()) {
        report.addError("empty-plan", "Plan has no SDF primitives", "plan");
        return;
    }
    for (size_t i = 0; i < plan.primitives.size(); ++i) {
        if (!plan.primitives[i].valid()) {
            report.addError("invalid-primitive",
                            "Primitive has invalid dimensions or center",
                            plan.primitives[i].label + "#" + std::to_string(i));
        }
    }
    const glm::vec3 lo = plan.boundsMin();
    const glm::vec3 hi = plan.boundsMax();
    if (!std::isfinite(lo.x) || !std::isfinite(hi.x) || hi.x <= lo.x ||
        hi.y <= lo.y || hi.z <= lo.z) {
        report.addError("invalid-bounds", "Plan bounds are empty or non-finite", "plan");
        return;
    }
    if (!plan.rooms.empty()) {
        std::set<std::string> roomIds;
        for (const auto& room : plan.rooms) {
            if (!room.valid()) {
                report.addError("invalid-room", "Room has invalid bounds or height", room.id);
            }
            if (!roomIds.insert(room.id).second)
                report.addError("duplicate-room", "Duplicate room id", room.id);
            float rx0 = room.min.x - 0.1f, rx1 = room.max.x + 0.1f;
            float rz0 = room.min.z - 0.1f, rz1 = room.max.z + 0.1f;
            if (rx0 < lo.x - 0.5f || rx1 > hi.x + 0.5f || rz0 < lo.z - 0.5f ||
                rz1 > hi.z + 0.5f) {
                // Outbuilding spaces are allowed outside the main footprint.
                bool inWing = room.id.find("outbuilding") != std::string::npos;
                if (!inWing)
                    report.addError("room-outside-footprint",
                                    "Room extends outside plan bounds", room.id);
            }
            if (!room.openToSky && room.height() < 2.0f)
                report.addWarning("low-room", "Room ceiling below 2.0 m", room.id);
        }
        if (plan.rooms.empty())
            report.addWarning("no-rooms", "Plan has no room metadata", "plan");
        for (size_t i = 0; i < plan.rooms.size(); ++i) {
            for (size_t j = i + 1; j < plan.rooms.size(); ++j) {
                const auto& a = plan.rooms[i];
                const auto& b = plan.rooms[j];
                if (a.floorIndex != b.floorIndex) continue;
                if (a.openToSky || b.openToSky) continue;
                if (overlapsXZ(a, b, 0.35f)) {
                    report.addError("room-overlap",
                                    "Rooms overlap in plan: " + a.id + " / " + b.id,
                                    a.id);
                }
            }
        }
    } else {
        report.addWarning("no-rooms", "Plan has no room metadata", "plan");
    }

    bool hasWalls = false, hasRoof = false, hasFloor = false;
    float roofMinY = 1e9f;
    glm::vec3 wallMin(1e9f), wallMax(-1e9f);
    for (const auto& p : plan.primitives) {
        if (p.operation != ArchitecturalPrimitive::Operation::Add) continue;
        if (p.group == "walls" || p.group == "interior-walls") hasWalls = true;
        if (p.group == "foundation" || p.group == "floors") hasFloor = true;
        if (p.group == "roof") {
            hasRoof = true;
            roofMinY = std::min(roofMinY, p.boundsMin().y);
        }
        if (p.group == "walls") {
            wallMin = glm::min(wallMin, p.boundsMin());
            wallMax = glm::max(wallMax, p.boundsMax());
        }
    }
    if (!hasWalls) report.addError("missing-walls", "Plan has no wall primitives", "plan");
    if (!hasRoof) report.addError("missing-roof", "Plan has no roof primitives", "plan");
    if (!hasFloor) report.addWarning("missing-floor", "Plan has no floor/foundation primitives", "plan");

    // Roof must cover the exterior wall footprint and rest near wall top.
    if (hasWalls && hasRoof) {
        const auto roofBounds = [&]() {
            glm::vec3 rlo(1e9f), rhi(-1e9f);
            for (const auto& p : plan.primitives) {
                if (p.operation != ArchitecturalPrimitive::Operation::Add) continue;
                if (p.group != "roof") continue;
                rlo = glm::min(rlo, p.boundsMin());
                rhi = glm::max(rhi, p.boundsMax());
            }
            return std::pair<glm::vec3, glm::vec3>(rlo, rhi);
        }();
        const glm::vec3 rlo = roofBounds.first, rhi = roofBounds.second;
        if (rlo.x > wallMin.x + 0.05f || rhi.x < wallMax.x - 0.05f ||
            rlo.z > wallMin.z + 0.05f || rhi.z < wallMax.z - 0.05f) {
            report.addError("roof-coverage", "Roof does not cover exterior wall footprint", "roof");
        }
        const float wallTop = wallMax.y;
        if (roofMinY < wallTop - 0.45f || roofMinY > wallTop + 0.8f) {
            report.addError("roof-support",
                            "Roof does not sit on wall top (roofMinY=" +
                                std::to_string(roofMinY) + ", wallTop=" +
                                std::to_string(wallTop) + ")",
                            "roof");
        }
        if (profile.roofForm != ArchitecturalStyleProfile::RoofForm::FlatTerrace &&
            profile.roofForm != ArchitecturalStyleProfile::RoofForm::SteepThatch) {
            const float span = wallMax.z - wallMin.z;
            if (span > 0.1f) {
                const float rise = rhi.y - roofMinY;
                const float pitch = glm::degrees(std::atan2(rise, 0.5f * span));
                if (pitch < std::min(profile.roofPitchMinDeg, profile.roofPitchMaxDeg) - 8.0f ||
                    pitch > std::max(profile.roofPitchMinDeg, profile.roofPitchMaxDeg) + 15.0f) {
                    report.addWarning("roof-pitch", "Roof pitch outside profile range", "roof");
                }
            }
        }
    }

    // Openings: valid, within wall extents, non-overlapping on same wall/floor,
    // and geometrically matched by a real wall cut through the full wall.
    std::map<std::string, std::vector<const ResidentialOpening*>> openingsByWall;
    for (const auto& op : plan.openings) {
        if (!op.valid()) {
            report.addError("invalid-opening", "Opening has invalid dimensions", op.id);
            continue;
        }
        if (op.kind == ResidentialOpening::Kind::Door ||
            op.kind == ResidentialOpening::Kind::ShopFront) {
            if (op.width < 0.72f)
                report.addError("narrow-door", "Door clear width below 0.72 m", op.id);
            if (op.height < 1.85f)
                report.addError("low-door", "Door height below 1.85 m", op.id);
            if (op.sillHeight > 0.35f && op.floorIndex == 0 && op.wall != ResidentialOpening::WallSide::Interior)
                report.addWarning("raised-external-door",
                                  "Ground-floor external door has a raised sill", op.id);
        }
        bool cutFound = false;
        bool mainCutFound = false;
        glm::vec3 mainCutMin(std::numeric_limits<float>::max());
        glm::vec3 mainCutMax(std::numeric_limits<float>::lowest());
        glm::vec3 cutMin(std::numeric_limits<float>::max());
        glm::vec3 cutMax(std::numeric_limits<float>::lowest());
        for (const auto& p : plan.primitives) {
            if (p.operation == ArchitecturalPrimitive::Operation::Cut &&
                p.group == "openings-cut" &&
                (p.label == op.id || p.label == op.id + "-head")) {
                cutFound = true;
                cutMin = glm::min(cutMin, p.boundsMin());
                cutMax = glm::max(cutMax, p.boundsMax());
                if (p.label == op.id) {
                    mainCutFound = true;
                    mainCutMin = glm::min(mainCutMin, p.boundsMin());
                    mainCutMax = glm::max(mainCutMax, p.boundsMax());
                }
            }
        }
        if (!cutFound)
            report.addError("opening-without-cut", "Opening has no wall cut primitive", op.id);
        const bool alongX = op.wall == ResidentialOpening::WallSide::North ||
                            op.wall == ResidentialOpening::WallSide::South;
        const bool cutAlongX = alongX ||
                               (op.wall == ResidentialOpening::WallSide::Interior &&
                                op.interiorAlongX);
        if (cutFound) {
            const float tol = 0.06f;
            if (cutAlongX) {
                if (cutMin.x > op.center.x - 0.5f * op.width + tol ||
                    cutMax.x < op.center.x + 0.5f * op.width - tol)
                    report.addError("opening-cut-mismatch",
                                    "Opening cut width does not match opening width", op.id);
            } else {
                if (cutMin.z > op.center.z - 0.5f * op.width + tol ||
                    cutMax.z < op.center.z + 0.5f * op.width - tol)
                    report.addError("opening-cut-mismatch",
                                    "Opening cut width does not match opening width", op.id);
            }
            if (cutMin.y > op.center.y + tol ||
                cutMax.y < op.center.y + op.height - 0.10f)
                report.addError("opening-cut-mismatch",
                                "Opening cut height does not match opening height", op.id);
            if (!mainCutFound) {
                report.addError("opening-without-cut",
                                "Opening has no main wall cut primitive", op.id);
            } else {
                const bool mainWidth = cutAlongX
                    ? (mainCutMin.x <= op.center.x - 0.5f * op.width + tol &&
                       mainCutMax.x >= op.center.x + 0.5f * op.width - tol)
                    : (mainCutMin.z <= op.center.z - 0.5f * op.width + tol &&
                       mainCutMax.z >= op.center.z + 0.5f * op.width - tol);
                if (!mainWidth || mainCutMin.y > op.center.y + tol ||
                    mainCutMax.y < op.center.y + 0.5f * op.height)
                    report.addError("opening-cut-mismatch",
                                    "Main opening cut does not cover the opening lower pane",
                                    op.id);
            }
            if (op.wall != ResidentialOpening::WallSide::Interior) {
                // Find the wall segment containing the opening; the cut must
                // pass through its entire thickness (no wall blocking a window).
                const ArchitecturalPrimitive* hostWall = nullptr;
                const glm::vec3 probe = {op.center.x, op.center.y + 0.5f * op.height,
                                         op.center.z};
                for (const auto& p : plan.primitives) {
                    if (p.operation != ArchitecturalPrimitive::Operation::Add) continue;
                    const bool wallLike = p.group == "walls" ||
                                          p.group.find("wall") != std::string::npos ||
                                          p.label.find("/wall") != std::string::npos;
                    if (!wallLike) continue;
                    const glm::vec3 lo = p.boundsMin(), hi = p.boundsMax();
                    const float eps = 0.16f;
                    if (probe.x < lo.x - eps || probe.x > hi.x + eps ||
                        probe.y < lo.y - eps || probe.y > hi.y + eps ||
                        probe.z < lo.z - eps || probe.z > hi.z + eps) continue;
                    hostWall = &p;
                    break;
                }
                if (!hostWall) {
                    report.addError("opening-without-wall",
                                    "Opening is not located in a wall primitive", op.id);
                } else {
                    const glm::vec3 wlo = hostWall->boundsMin();
                    const glm::vec3 whi = hostWall->boundsMax();
                    const bool through = cutAlongX
                        ? (cutMin.z <= wlo.z + 0.06f && cutMax.z >= whi.z - 0.06f)
                        : (cutMin.x <= wlo.x + 0.06f && cutMax.x >= whi.x - 0.06f);
                    if (!through)
                        report.addError("opening-cut-not-through-wall",
                                        "Wall remains solid across the opening depth", op.id);
                    if (op.center.y < wlo.y - 0.10f ||
                        op.center.y + op.height > whi.y + 0.10f)
                        report.addError("opening-outside-wall-height",
                                        "Opening extends beyond wall height", op.id);
                }
            }
        }
        if (hasWalls) {
            if (alongX) {
                if (op.center.x - 0.5f * op.width < wallMin.x - 0.05f ||
                    op.center.x + 0.5f * op.width > wallMax.x + 0.05f)
                    report.addError("opening-outside-wall",
                                    "Opening extends beyond wall bounds", op.id);
                if (std::abs(std::abs(op.center.z) - std::max(std::abs(wallMin.z), std::abs(wallMax.z))) > 1.2f &&
                    op.wall != ResidentialOpening::WallSide::Interior)
                    report.addWarning("opening-wall-depth",
                                      "Opening centre is far from exterior wall plane", op.id);
            } else if (op.wall != ResidentialOpening::WallSide::Interior) {
                if (op.center.z - 0.5f * op.width < wallMin.z - 0.05f ||
                    op.center.z + 0.5f * op.width > wallMax.z + 0.05f)
                    report.addError("opening-outside-wall",
                                    "Opening extends beyond wall bounds", op.id);
            }
        }
        const std::string key = std::string(residentialWallSideName(op.wall)) + ":" +
                                std::to_string(op.floorIndex);
        openingsByWall[key].push_back(&op);
    }
    (void)profile;
    for (const auto& [key, list] : openingsByWall) {
        for (size_t i = 0; i < list.size(); ++i) {
            for (size_t j = i + 1; j < list.size(); ++j) {
                const bool alongX = list[i]->wall == ResidentialOpening::WallSide::North ||
                                    list[i]->wall == ResidentialOpening::WallSide::South;
                const float a0 = alongX ? list[i]->center.x - 0.5f * list[i]->width
                                        : list[i]->center.z - 0.5f * list[i]->width;
                const float a1 = alongX ? list[i]->center.x + 0.5f * list[i]->width
                                        : list[i]->center.z + 0.5f * list[i]->width;
                const float b0 = alongX ? list[j]->center.x - 0.5f * list[j]->width
                                        : list[j]->center.z - 0.5f * list[j]->width;
                const float b1 = alongX ? list[j]->center.x + 0.5f * list[j]->width
                                        : list[j]->center.z + 0.5f * list[j]->width;
                if (a0 < b1 - 0.08f && b0 < a1 - 0.08f)
                    report.addWarning("opening-overlap",
                                      "Openings overlap or touch on " + key,
                                      list[i]->id + "/" + list[j]->id);
            }
        }
    }
    // Multi-storey access check: need interior or exterior stair.
    bool hasStair = false;
    for (const auto& p : plan.primitives) {
        if (p.group == "interior-stair" || p.group == "external-stair") { hasStair = true; break; }
    }
    int maxFloor = 0;
    for (const auto& r : plan.rooms) maxFloor = std::max(maxFloor, r.floorIndex);
    if (maxFloor > 0 && !hasStair)
        report.addError("missing-stair", "Multi-storey plan has no staircase", "stairs");

    // Stable component metadata and structural relationship validation.
    for (size_t i = 0; i < plan.primitives.size(); ++i) {
        const auto& p = plan.primitives[i];
        if (p.group.empty() || p.label.empty()) {
            report.addError("missing-primitive-metadata",
                            "Primitive is missing a stable group or label",
                            "#" + std::to_string(i));
        }
    }
    // Column base/shaft/capital continuity and support on a floor/foundation.
    for (const auto& shaft : plan.primitives) {
        const std::string suffix = "/shaft";
        if (shaft.label.size() <= suffix.size() ||
            shaft.label.compare(shaft.label.size() - suffix.size(), suffix.size(), suffix) != 0)
            continue;
        const std::string prefix = shaft.label.substr(0, shaft.label.size() - suffix.size());
        bool hasBase = false, hasCapital = false;
        float baseMaxY = -1.0e9f, capMinY = 1.0e9f, baseMinY = 1.0e9f;
        glm::vec3 baseLo(1.0e9f), baseHi(-1.0e9f);
        for (const auto& p : plan.primitives) {
            const bool isBase = p.label == prefix + "/base" ||
                                p.label.rfind(prefix + "/base/", 0) == 0;
            const bool isCapital = p.label == prefix + "/capital" ||
                                   p.label.rfind(prefix + "/capital/", 0) == 0;
            if (isBase) {
                hasBase = true;
                baseMaxY = std::max(baseMaxY, p.boundsMax().y);
                baseMinY = std::min(baseMinY, p.boundsMin().y);
                baseLo = glm::min(baseLo, p.boundsMin());
                baseHi = glm::max(baseHi, p.boundsMax());
            } else if (isCapital) {
                hasCapital = true;
                capMinY = std::min(capMinY, p.boundsMin().y);
            }
        }
        if (!hasBase || !hasCapital) {
            report.addError("column-incomplete",
                            "Column/pilaster lacks base or capital transition", prefix);
            continue;
        }
        const auto& sLo = shaft.boundsMin();
        const auto& sHi = shaft.boundsMax();
        if (std::abs(baseMaxY - sLo.y) > 0.08f)
            report.addError("column-base-gap", "Column base does not meet shaft", prefix);
        if (std::abs(capMinY - sHi.y) > 0.08f)
            report.addError("column-capital-gap", "Column shaft does not meet capital", prefix);
        const bool isColumnGroup = shaft.group == "columns";
        if (isColumnGroup) {
            bool supported = false;
            for (const auto& p : plan.primitives) {
                if (p.operation != ArchitecturalPrimitive::Operation::Add) continue;
                if (p.label.rfind(prefix, 0) == 0) continue;
                const glm::vec3 lo = p.boundsMin(), hi = p.boundsMax();
                const bool vertical = hi.y >= baseMinY - 0.10f &&
                                      hi.y <= baseMinY + 0.20f;
                const bool overlap = lo.x <= baseHi.x + 0.12f && hi.x >= baseLo.x - 0.12f &&
                                     lo.z <= baseHi.z + 0.12f && hi.z >= baseLo.z - 0.12f;
                if (vertical && overlap) { supported = true; break; }
            }
            if (!supported)
                report.addError("column-unsupported",
                                "Column base is not supported by a floor/foundation", prefix);
        }
    }
    // Stair flights: sequential steps, monotonic elevation and landing match.
    {
        std::map<std::string, std::vector<std::pair<int, const ArchitecturalPrimitive*>>> stairs;
        for (const auto& p : plan.primitives) {
            if (p.group != "interior-stair" && p.group != "external-stair") continue;
            const size_t marker = p.label.rfind("/step-");
            if (marker == std::string::npos) continue;
            const std::string number = p.label.substr(marker + 6);
            if (number.empty() || number.find_first_not_of("0123456789") != std::string::npos)
                continue;
            const int index = std::stoi(number);
            stairs[p.label.substr(0, marker)].push_back({index, &p});
        }
        for (auto& [prefix, steps] : stairs) {
            std::sort(steps.begin(), steps.end(),
                      [](const auto& a, const auto& b) { return a.first < b.first; });
            if (steps.size() < 2) {
                report.addError("stair-too-short", "Stair flight needs individual steps", prefix);
                continue;
            }
            for (size_t i = 0; i < steps.size(); ++i) {
                if (steps[i].first != static_cast<int>(i))
                    report.addError("stair-missing-step", "Stair step sequence has a gap", prefix);
                if (i > 0) {
                    const auto& prev = *steps[i - 1].second;
                    const auto& cur = *steps[i].second;
                    if (cur.boundsMax().y <= prev.boundsMax().y + 0.02f)
                        report.addError("stair-nonmonotonic",
                                        "Stair steps do not ascend in index order", prefix);
                    const float tol = 0.08f;
                    const bool overlapXZ =
                        prev.boundsMin().x <= cur.boundsMax().x + tol &&
                        cur.boundsMin().x <= prev.boundsMax().x + tol &&
                        prev.boundsMin().z <= cur.boundsMax().z + tol &&
                        cur.boundsMin().z <= prev.boundsMax().z + tol;
                    if (!overlapXZ)
                        report.addError("stair-discontinuity",
                                        "Consecutive stair steps are disconnected", prefix);
                }
            }
            const auto& bottom = *steps.front().second;
            const auto& top = *steps.back().second;
            if (top.boundsMax().y - bottom.boundsMin().y < 0.4f)
                report.addError("stair-insufficient-rise",
                                "Stair flight does not connect elevations", prefix);
            for (const auto& p : plan.primitives) {
                if (p.label == prefix + "/landing") {
                    if (std::abs(p.boundsMax().y - top.boundsMax().y) > 0.08f)
                        report.addError("stair-landing-mismatch",
                                        "Stair landing elevation does not match top step",
                                        prefix);
                    const float tol = 0.10f;
                    const bool overlapXZ =
                        p.boundsMin().x <= top.boundsMax().x + tol &&
                        top.boundsMin().x <= p.boundsMax().x + tol &&
                        p.boundsMin().z <= top.boundsMax().z + tol &&
                        top.boundsMin().z <= p.boundsMax().z + tol;
                    if (!overlapXZ)
                        report.addError("stair-landing-detached",
                                        "Stair landing does not meet top step", prefix);
                }
            }
        }
    }
}

void ArchitecturalValidator::validateHistorical(const HistoricalDatabase* db,
                                                const ResidentialBuildingConfig& config,
                                                const ArchitecturalStyleProfile& profile,
                                                const ArchitecturalPlan& plan,
                                                int resolvedYear,
                                                ArchitecturalValidationReport& report) {
    if (config.seed == 0)
        report.addWarning("zero-seed", "Seed 0 produces the default variation stream", "config");
    if (plan.provenance.empty())
        report.addWarning("no-provenance", "Plan has no historical provenance entries", "plan");
    if (!db) {
        report.addWarning("no-database", "No historical database supplied; historical checks skipped", "plan");
        return;
    }
    HistoricalQueryContext ctx;
    ctx.regionId = config.regionId.empty() ? profile.regionId : config.regionId;
    ctx.periodId = config.periodId;
    ctx.year = resolvedYear;
    ctx.cultureIds = config.cultureIds;
    ctx.styleId = profile.styleId;
    ctx.typologyId = config.typologyId;
    bool styleOk = false;
    if (!profile.styleId.empty()) {
        for (const auto& c : db->stylesFor(ctx)) {
            if (c.id == profile.styleId && !c.hardRejected) { styleOk = true; break; }
        }
        if (!styleOk)
            report.addWarning("style-period-mismatch",
                              "Selected style is not documented for the region/year; check period selection",
                              profile.styleId);
    }
    for (const auto& mat : profile.historicalMaterialIds) {
        const HistoricalMaterial* rec = db->findMaterial(mat);
        if (!rec) {
            report.addWarning("unknown-material", "Material id not found in historical database", mat);
            continue;
        }
        if (resolvedYear > -1000000 && !db->materialAvailableIn(mat, ctx.regionId, resolvedYear)) {
            report.addWarning("material-unavailable",
                              "Material is outside its historical availability window for this region/year",
                              mat);
        }
    }
    // Anachronism check: modern materials before industrial era.
    if (resolvedYear > -1000000 && resolvedYear < 1750) {
        for (const auto& p : plan.primitives) {
            if (p.material == ArchitecturalMaterialRole::ModernConcrete) {
                report.addError("anachronistic-material",
                                "Modern material used before the industrial era", p.label);
                break;
            }
        }
    }
    // Typology compatibility.
    const BuildingTypology* typology = db->findTypology(config.typologyId);
    if (typology && !typology->compatibleStyleIds.empty() && !profile.styleId.empty()) {
        if (std::find(typology->compatibleStyleIds.begin(),
                      typology->compatibleStyleIds.end(), profile.styleId) ==
            typology->compatibleStyleIds.end()) {
            report.addWarning("typology-style",
                              "Typology is not explicitly linked to the selected style in the database",
                              config.typologyId);
        }
    }
    // Regional identity checks from the resolved profile.
    if (profile.regionId == "portugal-alentejo") {
        bool chimney = false;
        for (const auto& p : plan.primitives)
            if (p.group == "chimney") { chimney = true; break; }
        if (!chimney)
            report.addWarning("alentejo-chimney-missing",
                              "Alentejo profile expects a decorative chimney", "plan");
    }
    if (profile.regionId == "portugal-algarve") {
        bool parapet = false;
        for (const auto& p : plan.primitives)
            if (p.label.find("parapet") != std::string::npos) { parapet = true; break; }
        if (!parapet)
            report.addError("algarve-parapet-missing",
                            "Algarve açoteia profile requires a roof terrace parapet", "plan");
    }
    if (profile.regionId == "portugal-madeira") {
        bool thatch = false;
        for (const auto& p : plan.primitives)
            if (p.material == ArchitecturalMaterialRole::Thatch) { thatch = true; break; }
        if (!thatch)
            report.addError("madeira-thatch-missing",
                            "Madeira palheiro profile requires a thatched roof", "plan");
    }
    if (profile.regionId == "portugal-minho") {
        bool stair = false;
        for (const auto& p : plan.primitives)
            if (p.group == "external-stair") { stair = true; break; }
        if (!stair)
            report.addError("minho-external-stair-missing",
                            "Minho sobrado profile requires an external stone stair", "plan");
    }
    if (profile.halfTimbered) {
        bool frame = false;
        for (const auto& p : plan.primitives)
            if (p.group == "timber-frame") { frame = true; break; }
        if (!frame)
            report.addError("half-timber-missing",
                            "Half-timbered profile requires exposed timber framing", "plan");
    }
    if (profile.courtyard) {
        bool courtyard = false;
        for (const auto& r : plan.rooms)
            if (r.function == ResidentialRoom::Function::Courtyard) { courtyard = true; break; }
        if (!courtyard)
            report.addWarning("courtyard-room-missing",
                              "Courtyard profile has no marked courtyard space", "plan");
    }
    report.addInfo("validation-complete",
                   "Validated plan against historical database and geometric rules",
                   config.typologyId);
}
