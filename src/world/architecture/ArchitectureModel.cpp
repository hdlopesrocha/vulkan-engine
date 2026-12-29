#include "src/world/architecture/ArchitectureModel.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <utility>

#include "src/core/io/DocumentJson.hpp"

namespace {

using geojson::Value;

bool readVec3Array(const Value& object, const char* key, glm::vec3& out,
                   std::string& error) {
    const Value* node = documentJsonMember(object, key);
    if (!node) {
        error = std::string("missing '") + key + "'";
        return false;
    }
    if (!documentJsonReadVec3(node, out)) {
        error = std::string("'") + key + "' must be an array of 3 numbers";
        return false;
    }
    return true;
}

bool readVec3List(const Value& object, const char* key,
                  std::vector<glm::vec3>& out, std::string& error,
                  bool required = true) {
    const Value* node = documentJsonMember(object, key);
    if (!node) {
        if (required) error = std::string("missing '") + key + "'";
        return !required;
    }
    if (!node->isArray()) {
        error = std::string("'") + key + "' must be an array";
        return false;
    }
    out.clear();
    for (const Value& item : node->array) {
        glm::vec3 v(0.0f);
        if (!documentJsonReadVec3(&item, v)) {
            error = std::string("'") + key + "' entries must be 3-number arrays";
            return false;
        }
        out.push_back(v);
    }
    return true;
}

bool readNumberOr(const Value& object, const char* key, float fallback,
                  float& out, std::string& error) {
    const Value* node = documentJsonMember(object, key);
    if (!node) {
        out = fallback;
        return true;
    }
    if (!documentJsonIsFiniteNumber(*node)) {
        error = std::string("'") + key + "' must be a finite number";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}

bool readBoolOr(const Value& object, const char* key, bool fallback, bool& out,
                std::string& error) {
    const Value* node = documentJsonMember(object, key);
    if (!node) {
        out = fallback;
        return true;
    }
    if (node->type != Value::Type::Bool) {
        error = std::string("'") + key + "' must be a bool";
        return false;
    }
    out = node->boolean;
    return true;
}

bool readStringRequired(const Value& object, const char* key, std::string& out,
                        std::string& error) {
    if (!documentJsonReadString(object, key, out) || out.empty()) {
        error = std::string("missing or empty string '") + key + "'";
        return false;
    }
    return true;
}

bool readStringOr(const Value& object, const char* key, const std::string& fallback,
                  std::string& out, std::string& error) {
    const Value* node = documentJsonMember(object, key);
    if (!node) {
        out = fallback;
        return true;
    }
    if (node->type != Value::Type::String) {
        error = std::string("'") + key + "' must be a string";
        return false;
    }
    out = node->string;
    return true;
}

bool readArray(const Value& object, const char* key, const Value*& out,
               std::string& error, bool required = true) {
    const Value* node = documentJsonMember(object, key);
    if (!node) {
        if (required) error = std::string("missing array '") + key + "'";
        return !required;
    }
    if (!node->isArray()) {
        error = std::string("'") + key + "' must be an array";
        return false;
    }
    out = node;
    return true;
}

} // namespace

bool ArchitectureModel::loadFromFile(const std::string& path,
                                     std::string* error) {
    Value value;
    std::string parseError;
    if (!geojson::parseFile(path, value, parseError)) {
        if (error) *error = "architecture model parse failed: " + parseError;
        return false;
    }
    return fromJson(value, error);
}

bool ArchitectureModel::fromJson(const Value& root, std::string* error) {
    std::string localError;
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    *this = ArchitectureModel{};
    if (!root.isObject()) return fail("architecture document must be an object");
    if (!readStringRequired(root, "format", format_, localError) ||
        format_ != "architecture-connectivity") {
        return fail("architecture document format must be "
                    "'architecture-connectivity'");
    }
    double version = 0.0;
    if (!documentJsonReadNumber(root, "version", version) || version != 1.0) {
        return fail("architecture document version must be 1");
    }
    version_ = 1;

    if (const Value* targets = documentJsonMember(root, "designTargets")) {
        if (!targets->isObject()) return fail("designTargets must be an object");
        auto t = [&](const char* key, float& out) {
            std::string e;
            if (!readNumberOr(*targets, key, out, out, e)) {
                localError = "designTargets." + e;
                return false;
            }
            return true;
        };
        if (!t("minCorridorWidth", targets_.minCorridorWidth) ||
            !t("minAccessibleCorridorWidth",
               targets_.minAccessibleCorridorWidth) ||
            !t("minDoorClearWidth", targets_.minDoorClearWidth) ||
            !t("minAccessibleDoorClearWidth",
               targets_.minAccessibleDoorClearWidth) ||
            !t("minRampLandingLength", targets_.minRampLandingLength) ||
            !t("maxRampSlope", targets_.maxRampSlope) ||
            !t("minStairClearWidth", targets_.minStairClearWidth) ||
            !t("minStairRise", targets_.minStairRise) ||
            !t("maxStairRise", targets_.maxStairRise) ||
            !t("minStairRun", targets_.minStairRun) ||
            !t("maxStairRun", targets_.maxStairRun) ||
            !t("minHandrailHeight", targets_.minHandrailHeight) ||
            !t("maxHandrailHeight", targets_.maxHandrailHeight) ||
            !t("minGuardrailHeight", targets_.minGuardrailHeight) ||
            !t("accessibleWcTurningDiameter",
               targets_.accessibleWcTurningDiameter) ||
            !t("sampleClearance", targets_.sampleClearance)) {
            return fail(localError);
        }
    }

    const Value* spaces = nullptr;
    if (!readArray(root, "spaces", spaces, localError)) return fail(localError);
    for (std::size_t i = 0; i < spaces->array.size(); ++i) {
        const Value& node = spaces->array[i];
        const std::string context = "spaces[" + std::to_string(i) + "]";
        if (!node.isObject()) return fail(context + " must be an object");
        Space space;
        if (!readStringRequired(node, "id", space.id, localError) ||
            !readStringRequired(node, "type", space.type, localError) ||
            !readStringOr(node, "zone", "public", space.zone, localError) ||
            !readStringOr(node, "access", "public", space.access, localError) ||
            !readVec3Array(node, "boundsMin", space.boundsMin, localError) ||
            !readVec3Array(node, "boundsMax", space.boundsMax, localError) ||
            !readNumberOr(node, "floorY", space.boundsMin.y, space.floorY,
                          localError) ||
            !readNumberOr(node, "height",
                          space.boundsMax.y - space.boundsMin.y, space.height,
                          localError) ||
            !readBoolOr(node, "accessible", false, space.accessible,
                        localError) ||
            !readBoolOr(node, "required", true, space.required, localError) ||
            !readBoolOr(node, "exteriorSafe", false, space.exteriorSafe,
                        localError) ||
            !readVec3List(node, "probePoints", space.probePoints, localError,
                          true)) {
            return fail(context + ": " + localError);
        }
        spaces_.push_back(std::move(space));
    }

    const Value* portals = nullptr;
    if (!readArray(root, "portals", portals, localError, false))
        return fail(localError);
    if (portals) {
        for (std::size_t i = 0; i < portals->array.size(); ++i) {
            const Value& node = portals->array[i];
            const std::string context = "portals[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Portal p;
            if (!readStringRequired(node, "id", p.id, localError) ||
                !readStringOr(node, "type", "door", p.type, localError) ||
                !readStringRequired(node, "spaceA", p.spaceA, localError) ||
                !readStringRequired(node, "spaceB", p.spaceB, localError) ||
                !readVec3Array(node, "center", p.center, localError) ||
                !readVec3Array(node, "normal", p.normal, localError) ||
                !readNumberOr(node, "width", p.clearWidth, p.width, localError) ||
                !readNumberOr(node, "clearWidth", p.width, p.clearWidth,
                              localError) ||
                !readNumberOr(node, "height", 2.2f, p.height, localError) ||
                !readNumberOr(node, "floorY", p.center.y - 1.0f, p.floorY,
                              localError) ||
                !readBoolOr(node, "accessible", false, p.accessible,
                            localError)) {
                return fail(context + ": " + localError);
            }
            portals_.push_back(std::move(p));
        }
    }

    const Value* corridors = nullptr;
    if (!readArray(root, "corridors", corridors, localError, false))
        return fail(localError);
    if (corridors) {
        for (std::size_t i = 0; i < corridors->array.size(); ++i) {
            const Value& node = corridors->array[i];
            const std::string context = "corridors[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Corridor c;
            if (!readStringRequired(node, "id", c.id, localError) ||
                !readStringRequired(node, "spaceA", c.spaceA, localError) ||
                !readStringRequired(node, "spaceB", c.spaceB, localError) ||
                !readVec3List(node, "points", c.points, localError, true) ||
                !readNumberOr(node, "width", 2.0f, c.width, localError) ||
                !readNumberOr(node, "clearWidth", c.width, c.clearWidth,
                              localError) ||
                !readBoolOr(node, "accessible", false, c.accessible,
                            localError)) {
                return fail(context + ": " + localError);
            }
            corridors_.push_back(std::move(c));
        }
    }

    const Value* stairs = nullptr;
    if (!readArray(root, "stairs", stairs, localError, false))
        return fail(localError);
    if (stairs) {
        for (std::size_t i = 0; i < stairs->array.size(); ++i) {
            const Value& node = stairs->array[i];
            const std::string context = "stairs[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Stair s;
            int steps = 1;
            int handrails = 2;
            if (!readStringRequired(node, "id", s.id, localError) ||
                !readStringRequired(node, "lowerSpace", s.lowerSpace,
                                    localError) ||
                !readStringRequired(node, "upperSpace", s.upperSpace,
                                    localError) ||
                !readVec3Array(node, "lower", s.lower, localError) ||
                !readVec3Array(node, "upper", s.upper, localError) ||
                !readNumberOr(node, "width", 1.6f, s.width, localError) ||
                !readNumberOr(node, "rise", s.upper.y - s.lower.y, s.rise,
                              localError) ||
                !readNumberOr(node, "run", 1.0f, s.run, localError) ||
                !readNumberOr(node, "handrailHeight", 0.95f, s.handrailHeight,
                              localError) ||
                !readBoolOr(node, "handrailContinuous", true,
                            s.handrailContinuous, localError)) {
                return fail(context + ": " + localError);
            }
            if (!readVec3List(node, "path", s.path, localError, false)) {
                return fail(context + ": " + localError);
            }
            if (!readStringOr(node, "profile", "standard", s.profile,
                              localError)) {
                return fail(context + ": " + localError);
            }
            double stepsValue = 1.0;
            double handrailsValue = 2.0;
            if (!documentJsonReadNumber(node, "steps", stepsValue) ||
                !documentJsonReadNumber(node, "handrails", handrailsValue)) {
                return fail(context + ": steps/handrails must be numbers");
            }
            steps = static_cast<int>(std::lround(stepsValue));
            handrails = static_cast<int>(std::lround(handrailsValue));
            s.steps = steps;
            s.handrails = handrails;
            stairs_.push_back(std::move(s));
        }
    }

    const Value* ramps = nullptr;
    if (!readArray(root, "ramps", ramps, localError, false))
        return fail(localError);
    if (ramps) {
        for (std::size_t i = 0; i < ramps->array.size(); ++i) {
            const Value& node = ramps->array[i];
            const std::string context = "ramps[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Ramp r;
            if (!readStringRequired(node, "id", r.id, localError) ||
                !readStringRequired(node, "lowerSpace", r.lowerSpace,
                                    localError) ||
                !readStringRequired(node, "upperSpace", r.upperSpace,
                                    localError) ||
                !readVec3Array(node, "lower", r.lower, localError) ||
                !readVec3Array(node, "upper", r.upper, localError) ||
                !readNumberOr(node, "width", 1.6f, r.width, localError) ||
                !readNumberOr(node, "clearWidth", r.width, r.clearWidth,
                              localError) ||
                !readNumberOr(node, "landingLower", 1.5f, r.landingLower,
                              localError) ||
                !readNumberOr(node, "landingUpper", 1.5f, r.landingUpper,
                              localError) ||
                !readBoolOr(node, "accessible", true, r.accessible,
                            localError)) {
                return fail(context + ": " + localError);
            }
            ramps_.push_back(std::move(r));
        }
    }

    const Value* lifts = nullptr;
    if (!readArray(root, "lifts", lifts, localError, false))
        return fail(localError);
    if (lifts) {
        for (std::size_t i = 0; i < lifts->array.size(); ++i) {
            const Value& node = lifts->array[i];
            const std::string context = "lifts[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Lift lift;
            if (!readStringRequired(node, "id", lift.id, localError) ||
                !readVec3Array(node, "shaftMin", lift.shaftMin, localError) ||
                !readVec3Array(node, "shaftMax", lift.shaftMax, localError) ||
                !readVec3Array(node, "cabinMin", lift.cabinMin, localError) ||
                !readVec3Array(node, "cabinMax", lift.cabinMax, localError)) {
                return fail(context + ": " + localError);
            }
            const Value* serves = nullptr;
            if (!readArray(node, "serves", serves, localError)) {
                return fail(context + ": " + localError);
            }
            for (std::size_t j = 0; j < serves->array.size(); ++j) {
                const Value& s = serves->array[j];
                const std::string sc = context + ".serves[" +
                                       std::to_string(j) + "]";
                if (!s.isObject()) return fail(sc + " must be an object");
                LiftLanding landing;
                if (!readStringRequired(s, "space", landing.space, localError) ||
                    !readNumberOr(s, "level", 0.0f, landing.level, localError) ||
                    !readVec3Array(s, "doorCenter", landing.doorCenter,
                                   localError) ||
                    !readVec3Array(s, "doorNormal", landing.doorNormal,
                                   localError) ||
                    !readVec3Array(s, "landingPoint", landing.landingPoint,
                                   localError) ||
                    !readVec3Array(s, "insidePoint", landing.insidePoint,
                                   localError) ||
                    !readNumberOr(s, "clearWidth", 1.0f, landing.clearWidth,
                                  localError) ||
                    !readBoolOr(s, "accessible", true, landing.accessible,
                                localError)) {
                    return fail(sc + ": " + localError);
                }
                lift.landings.push_back(std::move(landing));
            }
            lifts_.push_back(std::move(lift));
        }
    }

    const Value* signs = nullptr;
    if (!readArray(root, "signs", signs, localError, false))
        return fail(localError);
    if (signs) {
        for (std::size_t i = 0; i < signs->array.size(); ++i) {
            const Value& node = signs->array[i];
            const std::string context = "signs[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Sign s;
            if (!readStringRequired(node, "id", s.id, localError) ||
                !readStringRequired(node, "text", s.text, localError) ||
                !readStringRequired(node, "space", s.space, localError) ||
                !readStringRequired(node, "targetSpace", s.targetSpace,
                                    localError) ||
                !readVec3Array(node, "position", s.position, localError) ||
                !readVec3Array(node, "normal", s.normal, localError) ||
                !readNumberOr(node, "width", 2.0f, s.width, localError) ||
                !readNumberOr(node, "height", 0.5f, s.height, localError) ||
                !readBoolOr(node, "accessible", false, s.accessible,
                            localError) ||
                !readBoolOr(node, "emergency", false, s.emergency,
                            localError)) {
                return fail(context + ": " + localError);
            }
            signs_.push_back(std::move(s));
        }
    }

    const Value* routes = nullptr;
    if (!readArray(root, "routes", routes, localError, false))
        return fail(localError);
    if (routes) {
        for (std::size_t i = 0; i < routes->array.size(); ++i) {
            const Value& node = routes->array[i];
            const std::string context = "routes[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Route r;
            if (!readStringRequired(node, "id", r.id, localError) ||
                !readStringRequired(node, "category", r.category, localError) ||
                !readStringRequired(node, "from", r.from, localError) ||
                !readStringRequired(node, "to", r.to, localError) ||
                !readBoolOr(node, "accessible", false, r.accessible,
                            localError) ||
                !readBoolOr(node, "required", true, r.required, localError)) {
                return fail(context + ": " + localError);
            }
            routes_.push_back(std::move(r));
        }
    }

    const Value* site = documentJsonMember(root, "site");
    if (!site || !site->isObject()) return fail("missing 'site' object");
    if (!readVec3Array(*site, "forestMin", site_.forestMin, localError) ||
        !readVec3Array(*site, "forestMax", site_.forestMax, localError) ||
        !readVec3Array(*site, "rootMin", site_.rootMin, localError)) {
        return fail("site: " + localError);
    }
    float rootLength = 0.0f;
    if (!readNumberOr(*site, "rootLength", 0.0f, rootLength, localError) ||
        !(rootLength > 0.0f)) {
        return fail("site.rootLength must be positive");
    }
    site_.rootLength = rootLength;

    const Value* roads = nullptr;
    if (!readArray(*site, "roads", roads, localError, false))
        return fail(localError);
    if (roads) {
        for (std::size_t i = 0; i < roads->array.size(); ++i) {
            const Value& node = roads->array[i];
            const std::string context = "site.roads[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            Road road;
            if (!readStringRequired(node, "id", road.id, localError) ||
                !readVec3List(node, "points", road.points, localError, true) ||
                !readNumberOr(node, "width", 8.0f, road.width, localError) ||
                !readNumberOr(node, "clearHeight", 4.5f, road.clearHeight,
                              localError)) {
                return fail(context + ": " + localError);
            }
            site_.roads.push_back(std::move(road));
        }
    }

    const Value* parking = nullptr;
    if (!readArray(*site, "parkingSections", parking, localError, false))
        return fail(localError);
    if (parking) {
        for (std::size_t i = 0; i < parking->array.size(); ++i) {
            const Value& node = parking->array[i];
            const std::string context =
                "site.parkingSections[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            ParkingSection section;
            if (!readStringRequired(node, "id", section.id, localError) ||
                !readStringRequired(node, "space", section.space, localError) ||
                !readBoolOr(node, "accessible", false, section.accessible,
                            localError) ||
                !readVec3List(node, "baySamples", section.baySamples,
                              localError, true) ||
                !readVec3List(node, "aisleSamples", section.aisleSamples,
                              localError, true)) {
                return fail(context + ": " + localError);
            }
            site_.parkingSections.push_back(std::move(section));
        }
    }

    const Value* paths = nullptr;
    if (!readArray(*site, "pedestrianPaths", paths, localError, false))
        return fail(localError);
    if (paths) {
        for (std::size_t i = 0; i < paths->array.size(); ++i) {
            const Value& node = paths->array[i];
            const std::string context =
                "site.pedestrianPaths[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            PedestrianPath path;
            if (!readStringRequired(node, "id", path.id, localError) ||
                !readStringRequired(node, "spaceA", path.spaceA, localError) ||
                !readStringRequired(node, "spaceB", path.spaceB, localError) ||
                !readVec3List(node, "points", path.points, localError, true) ||
                !readNumberOr(node, "width", 2.0f, path.width, localError) ||
                !readBoolOr(node, "accessible", true, path.accessible,
                            localError)) {
                return fail(context + ": " + localError);
            }
            site_.pedestrianPaths.push_back(std::move(path));
        }
    }

    const Value* lighting = nullptr;
    if (!readArray(root, "lighting", lighting, localError, false))
        return fail(localError);
    if (lighting) {
        for (std::size_t i = 0; i < lighting->array.size(); ++i) {
            const Value& node = lighting->array[i];
            const std::string context = "lighting[" + std::to_string(i) + "]";
            if (!node.isObject()) return fail(context + " must be an object");
            LightingZone zone;
            if (!readStringRequired(node, "id", zone.id, localError) ||
                !readStringRequired(node, "space", zone.space, localError) ||
                !readBoolOr(node, "required", true, zone.required,
                            localError) ||
                !readBoolOr(node, "nightReadable", true, zone.nightReadable,
                            localError)) {
                return fail(context + ": " + localError);
            }
            const Value* fixtures = nullptr;
            if (!readArray(node, "fixtures", fixtures, localError)) {
                return fail(context + ": " + localError);
            }
            for (std::size_t j = 0; j < fixtures->array.size(); ++j) {
                const Value& f = fixtures->array[j];
                if (!f.isObject()) {
                    return fail(context + ".fixtures[" + std::to_string(j) +
                                "] must be an object");
                }
                LightingFixture fixture;
                if (!readVec3Array(f, "position", fixture.position, localError) ||
                    !readStringOr(f, "type", "fixture", fixture.type,
                                  localError) ||
                    !readBoolOr(f, "solidGeometry", true,
                                fixture.solidGeometry, localError)) {
                    return fail(context + ".fixtures: " + localError);
                }
                zone.fixtures.push_back(std::move(fixture));
            }
            lighting_.push_back(std::move(zone));
        }
    }

    if (!validate(&localError)) return fail(localError);
    return true;
}

bool ArchitectureModel::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (spaces_.empty()) return fail("architecture model has no spaces");
    std::set<std::string> allIds;
    auto addId = [&](const std::string& id, const char* kind) -> bool {
        if (id.empty()) return false;
        if (!allIds.insert(id).second) {
            if (error) *error = std::string("duplicate id '") + id + "' in " + kind;
            return false;
        }
        return true;
    };
    std::set<std::string> spaceIds;
    for (const Space& space : spaces_) {
        if (!addId(space.id, "spaces")) return false;
        spaceIds.insert(space.id);
        for (int axis = 0; axis < 3; ++axis) {
            if (!(space.boundsMax[axis] > space.boundsMin[axis])) {
                return fail("space '" + space.id + "' has an empty bounds box");
            }
        }
        if (space.probePoints.empty()) {
            return fail("space '" + space.id + "' has no probe points");
        }
    }
    auto requireSpace = [&](const std::string& id, const std::string& what) {
        if (!spaceIds.count(id)) {
            if (error) *error = what + " references unknown space '" + id + "'";
            return false;
        }
        return true;
    };
    for (const Portal& p : portals_) {
        if (!addId(p.id, "portals")) return false;
        if (!requireSpace(p.spaceA, "portal " + p.id) ||
            !requireSpace(p.spaceB, "portal " + p.id))
            return false;
        if (p.spaceA == p.spaceB) {
            return fail("portal '" + p.id + "' connects a space to itself");
        }
    }
    for (const Corridor& c : corridors_) {
        if (!addId(c.id, "corridors")) return false;
        if (!requireSpace(c.spaceA, "corridor " + c.id) ||
            !requireSpace(c.spaceB, "corridor " + c.id))
            return false;
        if (c.points.size() < 2) {
            return fail("corridor '" + c.id + "' needs at least two points");
        }
    }
    for (const Stair& s : stairs_) {
        if (!addId(s.id, "stairs")) return false;
        if (!requireSpace(s.lowerSpace, "stair " + s.id) ||
            !requireSpace(s.upperSpace, "stair " + s.id))
            return false;
        if (s.handrailHeight < targets_.minHandrailHeight - 1.0e-3f ||
            s.handrailHeight > targets_.maxHandrailHeight + 1.0e-3f) {
            return fail("stair '" + s.id + "' handrail height out of targets");
        }
        if (s.profile != "standard" && s.profile != "existing-terrace") {
            return fail("stair '" + s.id + "' has unknown profile '" +
                        s.profile + "'");
        }
    }
    for (const Ramp& r : ramps_) {
        if (!addId(r.id, "ramps")) return false;
        if (!requireSpace(r.lowerSpace, "ramp " + r.id) ||
            !requireSpace(r.upperSpace, "ramp " + r.id))
            return false;
    }
    for (const Lift& l : lifts_) {
        if (!addId(l.id, "lifts")) return false;
        if (l.landings.size() < 2) {
            return fail("lift '" + l.id + "' serves fewer than two levels");
        }
        for (int axis = 0; axis < 3; ++axis) {
            if (!(l.shaftMax[axis] > l.shaftMin[axis]) ||
                l.cabinMin[axis] < l.shaftMin[axis] - 1.0e-4f ||
                l.cabinMax[axis] > l.shaftMax[axis] + 1.0e-4f) {
                return fail("lift '" + l.id + "' shaft/cabin bounds invalid");
            }
        }
        for (const LiftLanding& landing : l.landings) {
            if (!requireSpace(landing.space, "lift " + l.id)) return false;
        }
    }
    for (const Sign& s : signs_) {
        if (!addId(s.id, "signs")) return false;
        if (!requireSpace(s.space, "sign " + s.id) ||
            !requireSpace(s.targetSpace, "sign " + s.id))
            return false;
    }
    for (const Route& r : routes_) {
        if (!addId(r.id, "routes")) return false;
        if (!requireSpace(r.from, "route " + r.id) ||
            !requireSpace(r.to, "route " + r.id))
            return false;
        if (r.category == "emergency" && !r.required) continue;
    }
    for (const Road& road : site_.roads) {
        if (!addId(road.id, "roads")) return false;
        if (road.points.size() < 2) {
            return fail("road '" + road.id + "' needs at least two points");
        }
    }
    for (const ParkingSection& section : site_.parkingSections) {
        if (!addId(section.id, "parkingSections")) return false;
        if (!requireSpace(section.space, "parking section " + section.id))
            return false;
        if (section.baySamples.empty() || section.aisleSamples.empty()) {
            return fail("parking section '" + section.id +
                        "' has no sample points");
        }
    }
    for (const PedestrianPath& path : site_.pedestrianPaths) {
        if (!addId(path.id, "pedestrianPaths")) return false;
        if (!requireSpace(path.spaceA, "pedestrian path " + path.id) ||
            !requireSpace(path.spaceB, "pedestrian path " + path.id))
            return false;
        if (path.points.size() < 2) {
            return fail("pedestrian path '" + path.id +
                        "' needs at least two points");
        }
    }
    for (const LightingZone& zone : lighting_) {
        if (!addId(zone.id, "lighting")) return false;
        if (!requireSpace(zone.space, "lighting zone " + zone.id)) return false;
        if (zone.required && zone.fixtures.empty()) {
            return fail("lighting zone '" + zone.id +
                        "' is required but has no fixtures");
        }
    }
    if (!(site_.forestMax.x > site_.forestMin.x) ||
        !(site_.forestMax.y > site_.forestMin.y) ||
        !(site_.forestMax.z > site_.forestMin.z)) {
        return fail("site.forest bounds are empty");
    }
    return true;
}
