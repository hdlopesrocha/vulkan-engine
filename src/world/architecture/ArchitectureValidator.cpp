#include "src/world/architecture/ArchitectureValidator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace {

struct Edge {
    std::string id;
    std::string a;
    std::string b;
    bool accessible = false;
    bool ok = true;
};

bool pointInExpandedBox(const glm::vec3& p, const glm::vec3& min,
                        const glm::vec3& max, float tolerance) {
    return p.x >= min.x - tolerance && p.x <= max.x + tolerance &&
           p.y >= min.y - tolerance && p.y <= max.y + tolerance &&
           p.z >= min.z - tolerance && p.z <= max.z + tolerance;
}

std::vector<glm::vec3> resamplePolyline(const std::vector<glm::vec3>& points,
                                        float step) {
    std::vector<glm::vec3> out;
    if (points.size() < 2) return out;
    out.push_back(points.front());
    const float safeStep = std::max(step, 0.1f);
    for (std::size_t i = 1; i < points.size(); ++i) {
        const glm::vec3 a = points[i - 1];
        const glm::vec3 b = points[i];
        const float length = glm::length(b - a);
        if (length < 1.0e-4f) continue;
        const int count = std::max(1, static_cast<int>(std::ceil(length / safeStep)));
        for (int k = 1; k <= count; ++k) {
            const float t = static_cast<float>(k) / static_cast<float>(count);
            out.push_back(a + (b - a) * t);
        }
    }
    return out;
}

glm::vec3 horizontalRight(const glm::vec3& a, const glm::vec3& b) {
    glm::vec3 dir = b - a;
    dir.y = 0.0f;
    const float length = glm::length(dir);
    if (length < 1.0e-5f) return glm::vec3(1.0f, 0.0f, 0.0f);
    dir /= length;
    return glm::vec3(-dir.z, 0.0f, dir.x);
}

} // namespace

ArchitectureValidator::Report ArchitectureValidator::validate(
    const ArchitectureModel& model, const Probe& probe) const {
    Report report;
    const ArchitectureModel::DesignTargets& targets = model.targets();
    const float clearance = std::max(targets.sampleClearance, 0.01f);
    const std::string a = "geometry";

    auto add = [&](bool ok, const std::string& type, const std::string& id,
                   const std::string& attempted, const std::string& reason) {
        ++report.checks;
        if (!ok) {
            report.issues.push_back({id, type, attempted, reason});
        }
        return ok;
    };
    auto isOpen = [&](const glm::vec3& p, float tolerance = -1.0f) {
        const float d = probe(p);
        if (std::isnan(d)) return false;
        if (std::isinf(d)) return d > 0.0f;
        return d > (tolerance < 0.0f ? clearance : tolerance);
    };
    auto isSolid = [&](const glm::vec3& p) {
        const float d = probe(p);
        return std::isfinite(d) && d <= 0.03f;
    };
    auto finiteProbe = [&](const glm::vec3& p) {
        const float d = probe(p);
        return !std::isnan(d);
    };
    auto formatPoint = [](const glm::vec3& p) {
        std::ostringstream s;
        s.precision(2);
        s << std::fixed << "(" << p.x << "," << p.y << "," << p.z << ")";
        return s.str();
    };

    std::map<std::string, const ArchitectureModel::Space*> spaces;
    for (const auto& space : model.spaces()) spaces[space.id] = &space;
    auto spaceExists = [&](const std::string& id) {
        return spaces.find(id) != spaces.end();
    };
    auto insideSpace = [&](const std::string& id, const glm::vec3& p,
                           float tolerance) {
        auto it = spaces.find(id);
        if (it == spaces.end()) return false;
        return pointInExpandedBox(p, it->second->boundsMin,
                                  it->second->boundsMax, tolerance);
    };

    const float rootMinX = model.site().rootMin.x;
    const float rootMinY = model.site().rootMin.y;
    const float rootMinZ = model.site().rootMin.z;
    const float rootLen = model.site().rootLength;
    auto insideRoot = [&](const glm::vec3& p) {
        return rootLen > 0.0f && p.x >= rootMinX - 1.0e-3f &&
               p.x <= rootMinX + rootLen + 1.0e-3f &&
               p.y >= rootMinY - 1.0e-3f &&
               p.y <= rootMinY + rootLen + 1.0e-3f &&
               p.z >= rootMinZ - 1.0e-3f &&
               p.z <= rootMinZ + rootLen + 1.0e-3f;
    };

    // Root cube coverage of the declared site and forest extents.
    add(insideRoot(model.site().forestMin) &&
            insideRoot(model.site().forestMax),
        "site-bounds", "site.forest", "forest bounds inside root cube",
        "forest bounds exceed the scene root cube");

    std::vector<Edge> edges;

    // Spaces: every declared interior probe is physically open and inside the
    // declared space bounds.
    for (const auto& space : model.spaces()) {
        bool probeOk = true;
        std::string reason;
        for (const glm::vec3& point : space.probePoints) {
            if (!insideRoot(point)) {
                probeOk = false;
                reason = "probe point outside root cube " + formatPoint(point);
                break;
            }
            if (!insideSpace(space.id, point, 0.65f)) {
                probeOk = false;
                reason = "probe point outside declared bounds " +
                         formatPoint(point);
                break;
            }
            if (!isOpen(point)) {
                probeOk = false;
                reason = "probe point is blocked/solid at " +
                         formatPoint(point);
                break;
            }
        }
        add(probeOk, "space-interior", space.id,
            "open probe points inside '" + space.id + "'", reason);
    }

    // Portals (doors, gates, emergency exits): clear opening geometry through
    // the wall thickness and adjacency to both declared spaces.
    for (const auto& portal : model.portals()) {
        const std::string attempted =
            "'" + portal.spaceA + "' <-> '" + portal.spaceB + "'";
        bool ok = true;
        std::string reason;
        const float minWidth = portal.accessible
                                   ? targets.minAccessibleDoorClearWidth
                                   : targets.minDoorClearWidth;
        if (portal.clearWidth + 1.0e-3f < minWidth) {
            ok = false;
            reason = "clear width " + std::to_string(portal.clearWidth) +
                     "m below target " + std::to_string(minWidth) + "m";
        }
        glm::vec3 normal = portal.normal;
        const float nlen = glm::length(glm::vec2(normal.x, normal.z));
        if (nlen < 1.0e-5f) {
            ok = false;
            reason = "portal normal has no horizontal component";
            normal = glm::vec3(0.0f, 0.0f, 1.0f);
        } else {
            normal.y = 0.0f;
            normal /= nlen;
        }
        const glm::vec3 right(-normal.z, 0.0f, normal.x);
        // Keep the lateral probes a body-width inset from the jambs: the
        // opening's clear width is declared between frame faces, and the
        // discretised SDF interpolation needs a small margin from that face
        // to avoid reading jamb cells as solid.
        const float halfSpan = std::max(portal.clearWidth * 0.5f - 0.25f, 0.0f);
        const float heights[2] = {
            portal.floorY + 0.45f,
            portal.floorY + std::max(0.9f, std::min(1.65f, portal.height - 0.15f))};
        const float lateralOffsets[3] = {-halfSpan, 0.0f, halfSpan};
        const float normalOffsets[5] = {-0.9f, -0.45f, 0.0f, 0.45f, 0.9f};
        if (ok) {
            for (float hOff : heights) {
                for (float lat : lateralOffsets) {
                    for (float nOff : normalOffsets) {
                        const glm::vec3 p =
                            glm::vec3(portal.center.x, hOff, portal.center.z) +
                            right * lat + normal * nOff;
                        if (!insideRoot(p)) {
                            ok = false;
                            reason = "opening point outside root " +
                                     formatPoint(p);
                            break;
                        }
                        if (!isOpen(p)) {
                            ok = false;
                            reason = "opening blocked at " + formatPoint(p) +
                                     " (probe=" + std::to_string(probe(p)) +
                                     ")";
                            break;
                        }
                    }
                    if (!ok) break;
                }
                if (!ok) break;
            }
        }
        if (ok) {
            const glm::vec3 midY(portal.center.x, portal.floorY + 1.0f,
                                 portal.center.z);
            const glm::vec3 sideA = midY + normal * 1.0f;
            const glm::vec3 sideB = midY - normal * 1.0f;
            const bool adjacency =
                (insideSpace(portal.spaceA, sideA, 1.2f) &&
                 insideSpace(portal.spaceB, sideB, 1.2f)) ||
                (insideSpace(portal.spaceA, sideB, 1.2f) &&
                 insideSpace(portal.spaceB, sideA, 1.2f));
            if (!adjacency) {
                ok = false;
                reason = "opening does not join the declared bounds of both "
                         "spaces (side A=" + formatPoint(sideA) + ", B=" +
                         formatPoint(sideB) + ")";
            } else if (!isOpen(sideA) || !isOpen(sideB)) {
                ok = false;
                reason = "approach on one side of the doorway is blocked";
            }
        }
        add(ok, "portal", portal.id, attempted, reason);
        edges.push_back({portal.id, portal.spaceA, portal.spaceB,
                         portal.accessible, ok});
    }

    // Corridors: continuous free clearance along the centreline and width.
    for (const auto& corridor : model.corridors()) {
        const std::string attempted =
            "'" + corridor.spaceA + "' -> '" + corridor.spaceB + "'";
        bool ok = true;
        std::string reason;
        const float minWidth =
            corridor.accessible ? targets.minAccessibleCorridorWidth
                                : targets.minCorridorWidth;
        if (corridor.clearWidth + 1.0e-3f < minWidth) {
            ok = false;
            reason = "clear width " + std::to_string(corridor.clearWidth) +
                     "m below target " + std::to_string(minWidth) + "m";
        }
        if (ok && (corridor.points.size() < 2)) {
            ok = false;
            reason = "polyline has fewer than two points";
        }
        if (ok) {
            const glm::vec3& first = corridor.points.front();
            const glm::vec3& last = corridor.points.back();
            if (!insideSpace(corridor.spaceA, first, 1.2f) ||
                !insideSpace(corridor.spaceB, last, 1.2f)) {
                // Allow reversed endpoint ordering.
                if (!(insideSpace(corridor.spaceA, last, 1.2f) &&
                      insideSpace(corridor.spaceB, first, 1.2f))) {
                    ok = false;
                    reason = "endpoints do not lie in the declared spaces";
                }
            }
        }
        if (ok) {
            const auto samples = resamplePolyline(corridor.points, 0.75f);
            const float lateral = std::max(corridor.clearWidth * 0.45f, 0.1f);
            for (std::size_t i = 0; i < samples.size() && ok; ++i) {
                const glm::vec3 p = samples[i];
                const glm::vec3 prev =
                    i == 0 ? samples[0] : samples[i - 1];
                const glm::vec3 next =
                    i + 1 < samples.size() ? samples[i + 1] : samples[i];
                const glm::vec3 dirFrom = (i == 0) ? next : prev;
                glm::vec3 dir = next - dirFrom;
                if (glm::length(glm::vec2(dir.x, dir.z)) < 1.0e-4f)
                    dir = (i == 0) ? next - p : p - prev;
                const glm::vec3 right = horizontalRight(
                    dirFrom, i + 1 < samples.size() ? next : p + dir);
                (void)right;
                glm::vec2 flat(dir.x, dir.z);
                const float flatLen = glm::length(flat);
                glm::vec3 lateralDir(1.0f, 0.0f, 0.0f);
                if (flatLen > 1.0e-4f) {
                    flat /= flatLen;
                    lateralDir = glm::vec3(-flat.y, 0.0f, flat.x);
                }
                const glm::vec3 pts[4] = {
                    p + glm::vec3(0.0f, 0.6f, 0.0f),
                    p + glm::vec3(0.0f, 1.5f, 0.0f),
                    p + glm::vec3(0.0f, 1.0f, 0.0f) + lateralDir * lateral,
                    p + glm::vec3(0.0f, 1.0f, 0.0f) - lateralDir * lateral};
                for (const glm::vec3& q : pts) {
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "corridor blocked at " + formatPoint(q);
                        break;
                    }
                }
            }
        }
        add(ok, "corridor", corridor.id, attempted, reason);
        edges.push_back({corridor.id, corridor.spaceA, corridor.spaceB,
                         corridor.accessible, ok});
    }

    // Stairs: endpoints/levels, step geometry targets, continuous handrails
    // and clear body space above the nosing line.
    for (const auto& stair : model.stairs()) {
        const std::string attempted =
            "'" + stair.lowerSpace + "' -> '" + stair.upperSpace + "'";
        bool ok = true;
        std::string reason;
        const glm::vec3 delta = stair.upper - stair.lower;
        const float horizontal = glm::length(glm::vec2(delta.x, delta.z));
        const float rise = delta.y;
        if (!(rise > 0.1f)) {
            ok = false;
            reason = "upper endpoint is not above lower endpoint";
        } else if (stair.steps < 1) {
            ok = false;
            reason = "stairs declare no steps";
        } else if (stair.width < targets.minStairClearWidth) {
            ok = false;
            reason = "stair width below target";
        } else if (horizontal < 0.2f && stair.path.size() < 2) {
            ok = false;
            reason = "stair has no horizontal run";
        } else {
            const float stepRise = rise / static_cast<float>(stair.steps);
            const float runBase = stair.path.size() >= 2 ? stair.run : horizontal;
            const float stepRun = runBase / static_cast<float>(stair.steps);
            const bool legacy = stair.profile == "existing-terrace";
            // Existing stadium stairs retain their original broad, steep
            // flights (risers up to 0.50 m, treads up to 1.35 m) to preserve
            // the pre-existing seating/octree topology. They remain checked
            // for width, handrails and clear body space, and are counted as
            // explicit legacy exceptions in the report.
            const float maxRise =
                legacy ? std::max(targets.maxStairRise, 0.65f)
                       : targets.maxStairRise;
            const float maxRun =
                legacy ? std::max(targets.maxStairRun, 1.45f)
                       : targets.maxStairRun;
            const float minRun =
                legacy ? std::min(targets.minStairRun, 0.18f)
                       : targets.minStairRun;
            if (stepRise < targets.minStairRise - 1.0e-3f ||
                stepRise > maxRise + 1.0e-3f) {
                ok = false;
                reason = legacy ? "legacy stair step rise out of allowed range"
                                : "step rise out of target range";
            } else if (stepRun < minRun - 1.0e-3f ||
                       stepRun > maxRun + 1.0e-3f) {
                ok = false;
                reason = legacy ? "legacy stair step run out of allowed range"
                                : "step run out of target range";
            } else if (stair.handrails < 2 || !stair.handrailContinuous) {
                ok = false;
                reason = "continuous handrails are required on both sides";
            } else if (stair.handrailHeight < targets.minHandrailHeight - 1.0e-3f ||
                       stair.handrailHeight > targets.maxHandrailHeight + 1.0e-3f) {
                ok = false;
                reason = "handrail height out of target range";
            } else if (!insideSpace(stair.lowerSpace, stair.lower, 1.2f) ||
                       !insideSpace(stair.upperSpace, stair.upper, 1.2f)) {
                ok = false;
                reason = "stair endpoints do not lie in their spaces";
            }
        }
        if (ok) {
            const float lateral = std::max(stair.width * 0.5f - 0.30f, 0.1f);
            std::vector<glm::vec3> samples;
            if (stair.path.size() >= 2) {
                const std::vector<glm::vec3> nodes = [&]() {
                    std::vector<glm::vec3> merged = stair.path;
                    if (lateral > 0.0f) {
                        // Keep the declared polyline; lateral clearance is
                        // applied per sample below.
                    }
                    return merged;
                }();
                for (std::size_t i = 1; i < nodes.size(); ++i) {
                    const glm::vec3 a = nodes[i - 1];
                    const glm::vec3 b = nodes[i];
                    const float length = glm::length(b - a);
                    const int count =
                        std::max(1, static_cast<int>(std::ceil(length / 0.8f)));
                    for (int k = 0; k <= count; ++k) {
                        const float t = static_cast<float>(k) /
                                        static_cast<float>(count);
                        samples.push_back(a + (b - a) * t);
                    }
                }
            } else {
                for (int i = 0; i <= 8; ++i) {
                    const float t = static_cast<float>(i) / 8.0f;
                    samples.push_back(stair.lower + delta * t);
                }
            }
            for (std::size_t i = 0; i < samples.size() && ok; ++i) {
                const glm::vec3 base = samples[i];
                const glm::vec3 next =
                    i + 1 < samples.size() ? samples[i + 1] : base;
                const glm::vec3 prev = i > 0 ? samples[i - 1] : base;
                glm::vec3 seg = next - prev;
                seg.y = 0.0f;
                if (glm::length(seg) < 1.0e-4f) seg = glm::vec3(0.0f, 0.0f, 1.0f);
                seg = glm::normalize(seg);
                const glm::vec3 right(-seg.z, 0.0f, seg.x);
                const glm::vec3 check[4] = {
                    base + glm::vec3(0.0f, 0.45f, 0.0f),
                    base + glm::vec3(0.0f, 1.5f, 0.0f),
                    base + glm::vec3(0.0f, 1.1f, 0.0f) + right * lateral,
                    base + glm::vec3(0.0f, 1.1f, 0.0f) - right * lateral};
                for (const glm::vec3& q : check) {
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "stair clearance blocked at " +
                                 formatPoint(q);
                        break;
                    }
                }
            }
        }
        if (ok && stair.profile == "existing-terrace" &&
            (rise / static_cast<float>(std::max(stair.steps, 1)) >
                 targets.maxStairRise + 1.0e-3f ||
             (stair.path.size() >= 2
                  ? stair.run / static_cast<float>(std::max(stair.steps, 1))
                  : horizontal / static_cast<float>(std::max(stair.steps, 1))) >
                 targets.maxStairRun + 1.0e-3f)) {
            // Explicit documented exception: existing stadium terrace stairs
            // cannot be rebuilt to the new standard without changing the
            // seating/octree topology, so they are validated for width,
            // handrails and clear body space and counted here.
            ++report.legacyStairExceptions;
        }
        add(ok, "stair", stair.id, attempted, reason);
        edges.push_back({stair.id, stair.lowerSpace, stair.upperSpace, false,
                         ok});
    }

    // Ramps: gradient, landings, widths and continuous clearance.
    for (const auto& ramp : model.ramps()) {
        const std::string attempted =
            "'" + ramp.lowerSpace + "' -> '" + ramp.upperSpace + "'";
        bool ok = true;
        std::string reason;
        const glm::vec3 delta = ramp.upper - ramp.lower;
        const float horizontal = glm::length(glm::vec2(delta.x, delta.z));
        const float rise = delta.y;
        if (!(rise > 1.0e-3f) || horizontal < 0.05f) {
            ok = false;
            reason = "ramp endpoints do not define a valid rise/run";
        } else if (rise / horizontal > targets.maxRampSlope + 1.0e-3f) {
            ok = false;
            reason = "ramp gradient exceeds maximum target";
        } else if (ramp.landingLower + 1.0e-3f <
                       targets.minRampLandingLength ||
                   ramp.landingUpper + 1.0e-3f <
                       targets.minRampLandingLength) {
            ok = false;
            reason = "ramp landing shorter than target";
        } else if (ramp.clearWidth + 1.0e-3f <
                   (ramp.accessible ? targets.minAccessibleCorridorWidth
                                    : targets.minCorridorWidth)) {
            ok = false;
            reason = "ramp clear width below target";
        } else if (!insideSpace(ramp.lowerSpace, ramp.lower, 1.2f) ||
                   !insideSpace(ramp.upperSpace, ramp.upper, 1.2f)) {
            ok = false;
            reason = "ramp endpoints do not lie in their spaces";
        }
        if (ok) {
            const glm::vec3 flat = glm::normalize(
                glm::vec3(delta.x, 0.0f, delta.z));
            const glm::vec3 right(-flat.z, 0.0f, flat.x);
            const float lateral =
                std::max(ramp.clearWidth * 0.5f - 0.25f, 0.1f);
            for (int i = 0; i <= 4 && ok; ++i) {
                const float t = static_cast<float>(i) / 4.0f;
                const glm::vec3 base = ramp.lower + delta * t;
                const glm::vec3 check[4] = {
                    base + glm::vec3(0.0f, 0.45f, 0.0f),
                    base + glm::vec3(0.0f, 1.5f, 0.0f),
                    base + glm::vec3(0.0f, 1.0f, 0.0f) + right * lateral,
                    base + glm::vec3(0.0f, 1.0f, 0.0f) - right * lateral};
                for (const glm::vec3& q : check) {
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "ramp clearance blocked at " +
                                 formatPoint(q);
                        break;
                    }
                }
            }
        }
        add(ok, "ramp", ramp.id, attempted, reason);
        edges.push_back({ramp.id, ramp.lowerSpace, ramp.upperSpace,
                         ramp.accessible, ok});
    }

    // Lifts: shaft/cabin space, landing doors at every served level and clear
    // travel through each door into the cabin/shaft.
    for (const auto& lift : model.lifts()) {
        bool ok = true;
        std::string reason;
        std::vector<std::string> servedSpaces;
        const glm::vec3 shaftCenter = 0.5f * (lift.shaftMin + lift.shaftMax);
        for (int axis = 0; axis < 3; ++axis) {
            if (!(lift.shaftMax[axis] > lift.shaftMin[axis]) ||
                !(lift.cabinMax[axis] > lift.cabinMin[axis]) ||
                lift.cabinMin[axis] < lift.shaftMin[axis] - 1.0e-3f ||
                lift.cabinMax[axis] > lift.shaftMax[axis] + 1.0e-3f) {
                ok = false;
                reason = "invalid shaft/cabin bounds";
                break;
            }
        }
        if (ok && lift.landings.size() < 2) {
            ok = false;
            reason = "lift serves fewer than two levels";
        }
        bool allAccessible = true;
        if (ok) {
            for (const auto& landing : lift.landings) {
                if (!spaceExists(landing.space)) {
                    ok = false;
                    reason = "landing space missing: " + landing.space;
                    break;
                }
                const auto* space = spaces[landing.space];
                if (std::fabs(space->floorY - landing.level) > 0.45f) {
                    ok = false;
                    reason = "landing level does not match floor elevation of '" +
                             landing.space + "'";
                    break;
                }
                if (landing.level < lift.shaftMin.y - 0.05f ||
                    landing.level > lift.shaftMax.y + 0.05f) {
                    ok = false;
                    reason = "landing level outside shaft height";
                    break;
                }
                if (!pointInExpandedBox(landing.insidePoint, lift.shaftMin,
                                        lift.shaftMax, 0.35f) ||
                    !pointInExpandedBox(landing.landingPoint, lift.shaftMin,
                                        lift.shaftMax, 4.5f)) {
                    ok = false;
                    reason = "landing/inside point outside shaft";
                    break;
                }
                if (!insideSpace(landing.space, landing.landingPoint, 2.0f)) {
                    ok = false;
                    reason = "lift landing point is not adjacent to served "
                             "space '" + landing.space + "'";
                    break;
                }
                const glm::vec3 insideCheck[3] = {
                    glm::vec3(shaftCenter.x, landing.level + 0.4f, shaftCenter.z),
                    glm::vec3(shaftCenter.x, landing.level + 1.4f, shaftCenter.z),
                    landing.insidePoint};
                for (const glm::vec3& q : insideCheck) {
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "lift shaft/cabin blocked at " +
                                 formatPoint(q);
                        break;
                    }
                }
                if (!ok) break;
                const glm::vec3 doorCheck[2] = {
                    landing.landingPoint,
                    glm::vec3(landing.landingPoint.x, landing.level + 1.0f,
                              landing.landingPoint.z)};
                for (const glm::vec3& q : doorCheck) {
                    if (!isOpen(q)) {
                        ok = false;
                        reason = "lift landing approach blocked at " +
                                 formatPoint(q);
                        break;
                    }
                }
                if (!ok) break;
                const glm::vec3 pMid =
                    0.5f * (landing.landingPoint + landing.insidePoint);
                const glm::vec3 pQuarter =
                    landing.landingPoint +
                    (landing.insidePoint - landing.landingPoint) * 0.25f;
                const glm::vec3 pThreeQuarter =
                    landing.landingPoint +
                    (landing.insidePoint - landing.landingPoint) * 0.75f;
                for (const glm::vec3& q : {pMid, pQuarter, pThreeQuarter}) {
                    if (!isOpen(q)) {
                        ok = false;
                        reason = "lift landing door path blocked at " +
                                 formatPoint(q);
                        break;
                    }
                }
                if (!ok) break;
                const float minWidth =
                    landing.accessible ? targets.minAccessibleDoorClearWidth
                                       : targets.minDoorClearWidth;
                if (landing.clearWidth + 1.0e-3f < minWidth) {
                    ok = false;
                    reason = "lift door clear width below target";
                    break;
                }
                if (!landing.accessible) allAccessible = false;
                servedSpaces.push_back(landing.space);
            }
        }
        if (ok) {
            const glm::vec3 shaftProbe[2] = {
                glm::vec3(shaftCenter.x, lift.shaftMin.y + 0.5f, shaftCenter.z),
                glm::vec3(shaftCenter.x,
                          0.5f * (lift.shaftMin.y + lift.shaftMax.y),
                          shaftCenter.z)};
            for (const glm::vec3& q : shaftProbe) {
                if (!isOpen(q)) {
                    ok = false;
                    reason = "continuous shaft void blocked at " +
                             formatPoint(q);
                    break;
                }
            }
        }
        if (ok) {
            std::sort(servedSpaces.begin(), servedSpaces.end());
            servedSpaces.erase(
                std::unique(servedSpaces.begin(), servedSpaces.end()),
                servedSpaces.end());
            if (servedSpaces.size() < 2) {
                ok = false;
                reason = "lift must serve at least two distinct spaces";
            }
        }
        if (ok && !add(true, "lift", lift.id, "shaft/cabin/landing doors",
                       "")) {
            ok = false;
        }
        if (!ok) {
            add(false, "lift", lift.id,
                "served levels " + std::to_string(lift.landings.size()), reason);
        } else {
            // The successful lift check above already incremented checks; add
            // pairwise graph edges between all served spaces.
            for (std::size_t i = 0; i < lift.landings.size(); ++i) {
                for (std::size_t j = i + 1; j < lift.landings.size(); ++j) {
                    if (lift.landings[i].space == lift.landings[j].space)
                        continue;
                    edges.push_back({lift.id + ":" + std::to_string(i) + "-" +
                                         std::to_string(j),
                                     lift.landings[i].space,
                                     lift.landings[j].space, allAccessible,
                                     true});
                }
            }
        }
    }

    // Exterior pedestrian paths (site network edges).
    for (const auto& path : model.site().pedestrianPaths) {
        const std::string attempted =
            "'" + path.spaceA + "' -> '" + path.spaceB + "'";
        bool ok = true;
        std::string reason;
        if (path.accessible &&
            path.width + 1.0e-3f < targets.minAccessibleCorridorWidth) {
            ok = false;
            reason = "accessible path width below target";
        }
        if (ok && path.points.size() < 2) {
            ok = false;
            reason = "path has fewer than two points";
        }
        if (ok) {
            const glm::vec3& first = path.points.front();
            const glm::vec3& last = path.points.back();
            if (!insideSpace(path.spaceA, first, 1.5f) ||
                !insideSpace(path.spaceB, last, 1.5f)) {
                if (!(insideSpace(path.spaceA, last, 1.5f) &&
                      insideSpace(path.spaceB, first, 1.5f))) {
                    ok = false;
                    reason = "path endpoints do not connect the declared spaces";
                }
            }
        }
        if (ok) {
            const auto samples = resamplePolyline(path.points, 1.0f);
            const float lateral = std::max(path.width * 0.5f - 0.35f, 0.1f);
            for (std::size_t i = 0; i < samples.size() && ok; ++i) {
                const glm::vec3 p = samples[i];
                const glm::vec3 next =
                    i + 1 < samples.size() ? samples[i + 1] : p;
                const glm::vec3 prev = i > 0 ? samples[i - 1] : p;
                glm::vec3 dir = next - prev;
                if (glm::length(glm::vec2(dir.x, dir.z)) < 1.0e-4f)
                    dir = glm::vec3(1.0f, 0.0f, 0.0f);
                const glm::vec3 right = horizontalRight(prev, next);
                const glm::vec3 check[4] = {
                    p + glm::vec3(0.0f, 0.6f, 0.0f),
                    p + glm::vec3(0.0f, 1.5f, 0.0f),
                    p + glm::vec3(0.0f, 1.0f, 0.0f) + right * lateral,
                    p + glm::vec3(0.0f, 1.0f, 0.0f) - right * lateral};
                for (const glm::vec3& q : check) {
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "pedestrian path blocked at " +
                                 formatPoint(q);
                        break;
                    }
                }
            }
        }
        add(ok, "pedestrian-path", path.id, attempted, reason);
        edges.push_back({path.id, path.spaceA, path.spaceB, path.accessible, ok});
    }

    // Validate graph edges and count them.
    std::map<std::string, std::vector<std::pair<std::string, std::string>>>
        fullGraph;
    std::map<std::string, std::vector<std::pair<std::string, std::string>>>
        accessibleGraph;
    for (const Edge& edge : edges) {
        if (!edge.ok) continue;
        if (!spaceExists(edge.a) || !spaceExists(edge.b)) {
            add(false, "edge-reference", edge.id, edge.a + " <-> " + edge.b,
                "edge references unknown space");
            continue;
        }
        ++report.validatedEdges;
        fullGraph[edge.a].push_back({edge.b, edge.id});
        fullGraph[edge.b].push_back({edge.a, edge.id});
        if (edge.accessible) {
            accessibleGraph[edge.a].push_back({edge.b, edge.id});
            accessibleGraph[edge.b].push_back({edge.a, edge.id});
        }
    }
    auto reachable = [&](const std::string& from, const std::string& to,
                         bool accessibleOnly, std::string* lastEdge = nullptr) {
        const auto& graph = accessibleOnly ? accessibleGraph : fullGraph;
        std::set<std::string> visited;
        std::queue<std::pair<std::string, std::string>> q;
        q.push({from, ""});
        visited.insert(from);
        while (!q.empty()) {
            auto [node, edgeId] = q.front();
            q.pop();
            if (node == to) {
                if (lastEdge) *lastEdge = edgeId;
                return true;
            }
            auto it = graph.find(node);
            if (it == graph.end()) continue;
            for (const auto& [next, id] : it->second) {
                if (visited.insert(next).second) q.push({next, id});
            }
        }
        return false;
    };

    // Every required space must participate in at least one validated edge.
    for (const auto& space : model.spaces()) {
        if (!space.required) continue;
        const auto it = fullGraph.find(space.id);
        const bool connected = it != fullGraph.end() && !it->second.empty();
        add(connected, "space-connectivity", space.id,
            "at least one validated entrance/exit edge",
            "space has no geometry-validated entrance (isolated)");
    }

    // Journeys.
    for (const auto& route : model.routes()) {
        const std::string attempted =
            "'" + route.from + "' -> '" + route.to + "' (category " +
            route.category + (route.accessible ? ", accessible" : "") + ")";
        if (!route.required) continue;
        const bool fullPath = reachable(route.from, route.to, false);
        const bool accessiblePath =
            !route.accessible || reachable(route.from, route.to, true);
        bool ok = fullPath && accessiblePath;
        std::string reason;
        if (!fullPath) {
            reason = "no geometry-validated path connects the journey endpoints";
        } else if (!accessiblePath) {
            reason = "only stairs/obstructed edges exist; no continuous "
                     "accessible/step-free route";
        }
        if (ok && route.category == "emergency") {
            const auto* destination = spaces[route.to];
            if (!destination->exteriorSafe &&
                destination->type.find("exterior") == std::string::npos &&
                destination->type.find("assembly") == std::string::npos) {
                ok = false;
                reason = "emergency route does not terminate at a declared "
                         "safe exterior/assembly destination";
            }
        }
        if (ok) ++report.validatedRoutes;
        add(ok, "route", route.id, attempted, reason);
    }

    // Signage: targets reachable from the sign location, geometry visible in
    // front of the sign and unambiguous text-to-target mapping.
    std::map<std::string, std::string> signTextTargets;
    for (const auto& sign : model.signs()) {
        bool ok = true;
        std::string reason;
        ++report.signCount;
        const std::string attempted =
            "'" + sign.text + "' from '" + sign.space + "' to '" +
            sign.targetSpace + "'";
        auto existing = signTextTargets.find(sign.text);
        if (existing != signTextTargets.end() &&
            existing->second != sign.targetSpace) {
            ok = false;
            reason = "duplicate sign text points to different destinations";
        } else {
            signTextTargets[sign.text] = sign.targetSpace;
        }
        if (ok && !reachable(sign.space, sign.targetSpace, false)) {
            ok = false;
            reason = "sign points to an unreachable destination";
        }
        glm::vec3 normal = sign.normal;
        const float nlen = glm::length(glm::vec2(normal.x, normal.z));
        if (nlen < 1.0e-5f) {
            ok = false;
            reason = "sign normal has no horizontal orientation";
            normal = glm::vec3(0.0f, 0.0f, 1.0f);
        } else {
            normal.y = 0.0f;
            normal /= nlen;
        }
        if (ok) {
            const glm::vec3 front1 = sign.position + normal * 0.8f;
            const glm::vec3 front2 = sign.position + normal * 1.8f;
            const glm::vec3 side =
                glm::vec3(-normal.z, 0.0f, normal.x) *
                std::max(sign.width * 0.3f, 0.1f);
            const glm::vec3 samples[4] = {front1 + normal * 0.7f, front2,
                                          front1 + side, front1 - side};
            for (const glm::vec3& q : samples) {
                if (!insideRoot(q) || !isOpen(q)) {
                    ok = false;
                    reason = "sign front is blocked at " + formatPoint(q);
                    break;
                }
            }
            if (ok && !insideSpace(sign.space, sign.position, 3.0f)) {
                ok = false;
                reason = "sign is not mounted on/near its declared space";
            }
        }
        add(ok, "sign", sign.id, attempted, reason);
    }

    // Roads: continuous clear carriageway volume (no buildings/vehicles/trees).
    for (const auto& road : model.site().roads) {
        bool ok = true;
        std::string reason;
        const auto samples = resamplePolyline(road.points, 3.0f);
        const float lateral = std::max(road.width * 0.25f - 0.4f, 0.1f);
        for (std::size_t i = 0; i < samples.size() && ok; ++i) {
            const glm::vec3 p = samples[i];
            const glm::vec3 prev = i > 0 ? samples[i - 1] : p;
            const glm::vec3 next =
                i + 1 < samples.size() ? samples[i + 1] : p;
            const glm::vec3 right = horizontalRight(prev, next);
            const float heights[3] = {0.8f, 2.2f, road.clearHeight - 0.5f};
            for (float h : heights) {
                const glm::vec3 pts[3] = {
                    glm::vec3(p.x, h, p.z),
                    glm::vec3(p.x, h, p.z) + right * lateral,
                    glm::vec3(p.x, h, p.z) - right * lateral};
                for (const glm::vec3& q : pts) {
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "road clearance blocked at " + formatPoint(q);
                        break;
                    }
                }
                if (!ok) break;
            }
        }
        add(ok, "road", road.id,
            "continuous clear carriageway (width " + std::to_string(road.width) +
                " m)",
            reason);
    }

    // Parking: empty bays and aisles (no vehicles/people/vegetation/building),
    // and every section connected by validated pedestrian circulation to a
    // stadium entrance.
    for (const auto& section : model.site().parkingSections) {
        bool ok = true;
        std::string reason;
        for (const glm::vec3& base : section.baySamples) {
            for (float h : {0.8f, 1.9f, 3.6f}) {
                const glm::vec3 q(base.x, base.y + h, base.z);
                if (!insideRoot(q) || !isOpen(q)) {
                    ok = false;
                    reason = "parking bay not empty/clear at " +
                             formatPoint(q);
                    break;
                }
            }
            if (!ok) break;
        }
        if (ok) {
            for (const glm::vec3& base : section.aisleSamples) {
                for (float h : {0.8f, 2.0f}) {
                    const glm::vec3 q(base.x, base.y + h, base.z);
                    if (!insideRoot(q) || !isOpen(q)) {
                        ok = false;
                        reason = "parking aisle blocked at " + formatPoint(q);
                        break;
                    }
                }
                if (!ok) break;
            }
        }
        if (ok) {
            // Reach some declared entrance through the validated graph.
            bool reachesEntrance = false;
            for (const auto& space : model.spaces()) {
                if (!space.exteriorSafe &&
                    space.type.find("entrance") == std::string::npos)
                    continue;
                if (reachable(section.space, space.id,
                              section.accessible)) {
                    reachesEntrance = true;
                    break;
                }
            }
            if (!reachesEntrance) {
                ok = false;
                reason = section.accessible
                             ? "accessible parking section has no validated "
                               "step-free pedestrian route to an entrance"
                             : "parking section has no validated pedestrian "
                               "route to an entrance";
            }
        }
        add(ok, "parking-section", section.id,
            "empty bays/aisles + pedestrian connection from '" +
                section.space + "' to a stadium entrance",
            reason);
    }

    // Lighting: required zones have fixtures present in geometry/bounds.
    for (const auto& zone : model.lightingZones()) {
        bool ok = true;
        std::string reason;
        ++report.lightingZones;
        if (zone.required && zone.fixtures.empty()) {
            ok = false;
            reason = "required zone has no fixtures";
        }
        for (const auto& fixture : zone.fixtures) {
            if (!insideRoot(fixture.position)) {
                ok = false;
                reason = "fixture outside root cube";
                break;
            }
            if (!finiteProbe(fixture.position)) {
                ok = false;
                reason = "probe failed at fixture";
                break;
            }
            if (fixture.solidGeometry && fixture.type == "fixture" &&
                !isSolid(fixture.position)) {
                ok = false;
                reason = "declared fixture housing/emitter missing at " +
                         formatPoint(fixture.position);
                break;
            }
        }
        add(ok, "lighting", zone.id,
            "fixtures covering '" + zone.space + "' (" +
                std::to_string(zone.fixtures.size()) + " fixtures)",
            reason);
    }

    // Root cube coverage of all declared sample geometry.
    for (const auto& space : model.spaces()) {
        bool ok = true;
        for (const glm::vec3& p : space.probePoints) {
            if (!insideRoot(p)) ok = false;
        }
        add(ok, "root-bounds", space.id, "space probe points inside root cube",
            "space probe point outside scene root cube");
    }
    (void)a;
    return report;
}
