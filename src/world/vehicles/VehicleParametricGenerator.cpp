#include "src/world/vehicles/VehicleParametricGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/vehicles/VehicleAssembly.hpp"
#include "src/world/vehicles/AutomotiveBodyModel.hpp"
#include "src/world/vehicles/VehicleCompatibility.hpp"

namespace {

struct Curve {
    std::vector<std::pair<float, float>> points;

    void normalize() {
        std::sort(points.begin(), points.end(),
                  [](const auto& a, const auto& b) { return a.first < b.first; });
        std::vector<std::pair<float, float>> unique;
        for (const auto& p : points) {
            if (!unique.empty() && std::fabs(unique.back().first - p.first) < 1.0e-4f) {
                unique.back().second = p.second;
                continue;
            }
            unique.push_back(p);
        }
        points = std::move(unique);
    }

    float map(float x) const {
        if (points.empty()) return x;
        if (points.size() == 1) return points[0].second;
        if (x <= points.front().first) {
            const auto& a = points[0];
            const auto& b = points[1];
            const float slope = (b.second - a.second) /
                                std::max(b.first - a.first, 1.0e-5f);
            return a.second + slope * (x - a.first);
        }
        for (size_t i = 1; i < points.size(); ++i) {
            const auto& a = points[i - 1];
            const auto& b = points[i];
            if (x <= b.first || i + 1 == points.size()) {
                const float slope = (b.second - a.second) /
                                    std::max(b.first - a.first, 1.0e-5f);
                return a.second + slope * (x - a.first);
            }
        }
        return x;
    }

    float slopeAt(float x) const {
        if (points.size() < 2) return 1.0f;
        size_t seg = 0;
        for (size_t i = 1; i < points.size(); ++i) {
            seg = i - 1;
            if (x <= points[i].first) break;
            seg = i - 1;
        }
        const auto& a = points[seg];
        const auto& b = points[seg + 1];
        return std::clamp((b.second - a.second) /
                              std::max(b.first - a.first, 1.0e-5f),
                          0.25f, 4.0f);
    }
};

enum class Zone { Body, Suspension, Wheel, Brake };

bool startsWith(const std::string& text, const std::string& prefix) {
    return text.size() >= prefix.size() &&
           text.compare(0, prefix.size(), prefix) == 0;
}

bool idIndicatesFront(const VehicleComponent& c, float oldZ) {
    auto has = [&](const char* token) {
        return c.id.find(token) != std::string::npos;
    };
    if (has(".fl") || has(".fr") || has("front") || has("Front")) return true;
    if (has(".rl") || has(".rr") || has("rear") || has("Rear")) return false;
    // Installed part identifiers still carry the corner code in their prefix;
    // otherwise fall back to the vehicle-local axle sign.
    if (oldZ > 0.05f) return true;
    return false;
}

Zone zoneFor(const VehicleComponent& c) {
    if (c.category == VehicleComponentCategory::Braking ||
        startsWith(c.id, "brake."))
        return Zone::Brake;
    if (c.category == VehicleComponentCategory::Wheels ||
        startsWith(c.id, "wheel."))
        return Zone::Wheel;
    if (c.category == VehicleComponentCategory::Suspension ||
        c.category == VehicleComponentCategory::Steering ||
        startsWith(c.id, "suspension.") || startsWith(c.id, "steering."))
        return Zone::Suspension;
    return Zone::Body;
}

void transformGeometryNode(VehicleGeometry::Node& node,
                           const glm::vec3& localCenter,
                           const glm::vec3& newCenterLocal,
                           const glm::vec3& scale) {
    // Wrap the original recipe once: new = newCenterLocal + S * (old - center).
    VehicleGeometry::Node original = std::move(node);
    VehicleGeometry::Node inner;
    inner.type = VehicleGeometry::Type::Transform;
    inner.position = -localCenter;
    inner.scale = glm::vec3(1.0f);
    inner.children.push_back(std::move(original));
    VehicleGeometry::Node outer;
    outer.type = VehicleGeometry::Type::Transform;
    outer.position = newCenterLocal;
    outer.scale = scale;
    outer.children.push_back(std::move(inner));
    node = std::move(outer);
}

} // namespace

namespace {

// Fast approximate local centre of a geometry recipe (used only to choose the
// pivot for local scale wrapping). Avoids compiling an SDF per component during
// parametric regeneration.
glm::vec3 approximateGeometryCenter(const VehicleGeometry::Node& node) {
    if (node.type == VehicleGeometry::Type::Transform && !node.children.empty())
        return node.position + node.scale * approximateGeometryCenter(node.children[0]);
    if (node.children.empty()) return node.position;
    if (node.type == VehicleGeometry::Type::Subtraction ||
        node.type == VehicleGeometry::Type::SmoothSubtraction)
        return approximateGeometryCenter(node.children[0]);
    glm::vec3 sum(0.0f);
    for (const VehicleGeometry::Node& child : node.children)
        sum += approximateGeometryCenter(child);
    return sum / static_cast<float>(node.children.size());
}

} // namespace

VehicleParametricGenerator::Result VehicleParametricGenerator::regenerate(
    const VehicleDocument& referenceTemplate,
    const VehicleParametricRecipe& recipe, VehicleDocument& out) {
    Result result;
    std::string recipeError;
    if (!VehicleParametricRecipe::validate(recipe, &recipeError)) {
        result.error = recipeError;
        return result;
    }
    float oldLength = 0.0f, oldWidth = 0.0f, oldHeight = 0.0f;
    float oldWheelbase = 0.0f, oldTrackF = 0.0f, oldTrackR = 0.0f;
    float oldClearance = 0.0f, oldWheelRadius = 0.0f, oldTireWidth = 0.0f;
    const geojson::Value& cfg = referenceTemplate.configuration;
    if (!VehicleCompatibility::configNumber(cfg, "length", oldLength) ||
        !VehicleCompatibility::configNumber(cfg, "width", oldWidth) ||
        !VehicleCompatibility::configNumber(cfg, "height", oldHeight) ||
        !VehicleCompatibility::configNumber(cfg, "wheelbase", oldWheelbase) ||
        !VehicleCompatibility::configNumber(cfg, "groundClearance", oldClearance) ||
        !VehicleCompatibility::configNumber(cfg, "wheelRadius", oldWheelRadius) ||
        !VehicleCompatibility::configNumber(cfg, "tireWidth", oldTireWidth)) {
        result.error = "reference template configuration is missing dimensions";
        return result;
    }
    if (!VehicleCompatibility::configNumber(cfg, "frontTrack", oldTrackF)) {
        if (!VehicleCompatibility::configNumber(cfg, "trackWidth", oldTrackF))
            oldTrackF = 1.56f;
    }
    if (!VehicleCompatibility::configNumber(cfg, "rearTrack", oldTrackR))
        oldTrackR = oldTrackF;
    const float oldTrackUniform = oldTrackF;
    (void)oldTrackUniform;

    auto safeRatio = [](float newValue, float oldValue) {
        return (std::isfinite(newValue) && std::isfinite(oldValue) &&
                std::fabs(oldValue) > 1.0e-5f)
                   ? newValue / oldValue
                   : 1.0f;
    };
    const float widthRatio = safeRatio(recipe.width, oldWidth);
    const float frontTrackRatio = safeRatio(recipe.frontTrack, oldTrackF);
    const float rearTrackRatio = safeRatio(recipe.rearTrack, oldTrackR);
    const float radiusRatio = safeRatio(recipe.wheelRadius, oldWheelRadius);
    const float tireWidthRatio = safeRatio(recipe.tireWidth, oldTireWidth);

    // Reference overhangs: legacy documents store symmetric overhangs.
    float oldFrontOverhang = std::max(0.55f, (oldLength - oldWheelbase) * 0.5f);
    float oldRearOverhang = oldFrontOverhang;
    (void)VehicleCompatibility::configNumber(cfg, "frontOverhang", oldFrontOverhang);
    (void)VehicleCompatibility::configNumber(cfg, "rearOverhang", oldRearOverhang);
    const float oldAxleFront = oldLength * 0.5f - oldFrontOverhang;
    const float oldAxleRear = -oldLength * 0.5f + oldRearOverhang;
    const float newAxleFront = recipe.frontAxleZ();
    const float newAxleRear = recipe.rearAxleZ();

    Curve zCurve;
    zCurve.points = {
        {-oldLength * 0.5f, -recipe.length() * 0.5f},
        {oldAxleRear, newAxleRear},
        {oldAxleFront, newAxleFront},
        {oldLength * 0.5f, recipe.length() * 0.5f},
    };
    zCurve.normalize();
    Curve yCurve;
    yCurve.points = {
        {0.0f, 0.0f},
        {oldClearance, recipe.groundClearance},
        {oldWheelRadius, recipe.wheelRadius},
        {oldClearance + 0.74f, recipe.groundClearance + 0.74f},
        {oldHeight, recipe.height},
    };
    yCurve.normalize();

    auto mapWorld = [&](const glm::vec3& p, Zone zone, bool front) {
        float xScale = widthRatio;
        if (zone != Zone::Body)
            xScale = front ? frontTrackRatio : rearTrackRatio;
        return glm::vec3(p.x * xScale, yCurve.map(p.y), zCurve.map(p.z));
    };

    auto definition = std::make_shared<const VehicleDocument>(referenceTemplate);
    VehicleAssembly refAssembly(definition);
    const size_t count = refAssembly.componentCount();
    std::vector<glm::vec3> oldWorld(count, glm::vec3(0.0f));
    std::vector<glm::vec3> newWorld(count, glm::vec3(0.0f));
    std::vector<Zone> zones(count, Zone::Body);
    std::vector<bool> fronts(count, false);
    std::map<std::string, size_t> indexById;
    for (size_t i = 0; i < count; ++i) {
        const VehicleComponent* c = refAssembly.component(i);
        if (!c) continue;
        indexById[c->id] = i;
        oldWorld[i] = refAssembly.worldPosition(i);
        zones[i] = zoneFor(*c);
        fronts[i] = idIndicatesFront(*c, oldWorld[i].z);
        newWorld[i] = mapWorld(oldWorld[i], zones[i], fronts[i]);
    }

    VehicleDocument generated = referenceTemplate;
    generated.configuration = referenceTemplate.configuration;
    std::vector<VehicleComponent> newComponents = referenceTemplate.components;
    const AutomotiveBodyDesign newBodyDesign = recipe.bodyDesign();
    const AutomotiveBodyModel newBodyModel(newBodyDesign);

    for (size_t i = 0; i < newComponents.size(); ++i) {
        VehicleComponent& comp = newComponents[i];
        const bool analyticBody =
            !comp.isGroup() && comp.geometry.present() &&
            comp.geometry.root.type == VehicleGeometry::Type::AutomotiveBody;
        if (analyticBody) {
            // Analytic body components are regenerated directly from the new
            // design instead of wrapping their previous SDF in scale maps.
            comp.geometry.root.automotiveDesign = newBodyDesign;
            comp.geometry.syncSourceFromRoot();
            if (!comp.geometry.validate(&result.error)) {
                result.error = "component '" + comp.id + "': " + result.error;
                return result;
            }
        } else if (!comp.isGroup() && comp.geometry.present()) {
            const VehicleComponent* templateComp = refAssembly.component(i);
            (void)templateComp;
            const glm::vec3 localCenter =
                approximateGeometryCenter(comp.geometry.root);
            const glm::vec3 oldCenterWorld = oldWorld[i] + localCenter;
            const glm::vec3 newCenterWorld =
                mapWorld(oldCenterWorld, zones[i], fronts[i]);
            const glm::vec3 newCenterLocal = newCenterWorld - newWorld[i];
            glm::vec3 scale(1.0f);
            switch (zones[i]) {
                case Zone::Body:
                    scale = glm::vec3(widthRatio,
                                      yCurve.slopeAt(oldCenterWorld.y),
                                      zCurve.slopeAt(oldCenterWorld.z));
                    break;
                case Zone::Suspension:
                    scale = glm::vec3(
                        fronts[i] ? frontTrackRatio : rearTrackRatio,
                        yCurve.slopeAt(oldCenterWorld.y),
                        zCurve.slopeAt(oldCenterWorld.z));
                    break;
                case Zone::Wheel:
                    scale = glm::vec3(tireWidthRatio, radiusRatio, radiusRatio);
                    break;
                case Zone::Brake:
                    scale = glm::vec3(1.0f + (tireWidthRatio - 1.0f) * 0.3f,
                                      1.0f + (radiusRatio - 1.0f) * 0.5f,
                                      1.0f + (radiusRatio - 1.0f) * 0.5f);
                    break;
            }
            transformGeometryNode(comp.geometry.root, localCenter,
                                  newCenterLocal, scale);
            comp.geometry.syncSourceFromRoot();
            if (!comp.geometry.validate(&result.error)) {
                result.error = "component '" + comp.id + "': " + result.error;
                return result;
            }
        }

        // Placement: preserve hierarchy rotations/scales; map world origin and
        // express relative to the mapped parent.
        const glm::vec3 parentWorld =
            comp.parent.empty()
                ? glm::vec3(0.0f)
                : (indexById.count(comp.parent)
                       ? newWorld[indexById[comp.parent]]
                       : glm::vec3(0.0f));
        comp.position = newWorld[i] - parentWorld;
        comp.scale = glm::vec3(1.0f);
        if (analyticBody) {
            // Re-centre analytic components on their new region bounds while
            // keeping the design in vehicle coordinates: node.position is the
            // component origin offset used by the SDF adapter.
            const AutomotiveBodyRegion region =
                comp.geometry.root.automotiveRegion;
            const AutomotiveBodyModel::RegionBounds bounds =
                newBodyModel.regionBounds(region);
            glm::vec3 target = bounds.center;
            glm::vec3 mappedPivotWorld(0.0f);
            if (region == AutomotiveBodyRegion::HoodPanel) {
                mappedPivotWorld = glm::vec3(0.0f, newBodyModel.hoodRearY(),
                                             newBodyModel.cowlZ());
            } else if (region == AutomotiveBodyRegion::TailgatePanel) {
                mappedPivotWorld = glm::vec3(0.0f,
                                             newBodyModel.beltRearY(),
                                             newBodyModel.glassBaseZ());
            }
            comp.geometry.root.position = target;
            comp.position = target - parentWorld;
            comp.rotationDeg = glm::vec3(0.0f);
            if (region == AutomotiveBodyRegion::HoodPanel ||
                region == AutomotiveBodyRegion::TailgatePanel) {
                comp.hasPivot = true;
                comp.pivot = mappedPivotWorld - target;
                comp.pivotAxis = glm::vec3(1.0f, 0.0f, 0.0f);
                comp.anchors.clear();
                comp.anchors["hinge"] = comp.pivot;
            }
            comp.geometry.syncSourceFromRoot();
            continue;
        }
        // Anchor/pivot local points follow the same dependency map.
        auto mapLocalPoint = [&](const glm::vec3& local) {
            return mapWorld(oldWorld[i] + local, zones[i], fronts[i]) -
                   newWorld[i];
        };
        for (auto& [name, anchor] : comp.anchors) {
            (void)name;
            anchor = mapLocalPoint(anchor);
        }
        if (comp.hasPivot) comp.pivot = mapLocalPoint(comp.pivot);
    }
    generated.components = std::move(newComponents);

    // Sockets: recompute positions against mapped parent worlds.
    recipe.writeToConfiguration(generated.configuration);
    if (geojson::Value* sockets = [] (geojson::Value& config)
                                      -> geojson::Value* {
            for (auto& [name, child] : config.object)
                if (name == "sockets" && child.isObject()) return &child;
            return nullptr;
        }(generated.configuration)) {
        for (auto& [socketName, socketNode] : sockets->object) {
            if (!socketNode.isObject()) continue;
            std::string parent;
            glm::vec3 position(0.0f);
            documentJsonReadString(socketNode, "parent", parent);
            documentJsonReadVec3(documentJsonMember(socketNode, "position"),
                                 position);
            auto pit = indexById.find(parent);
            if (pit == indexById.end()) continue;
            const glm::vec3 oldParentWorld = oldWorld[pit->second];
            const bool front = idIndicatesFront(*refAssembly.component(pit->second),
                                                oldParentWorld.z);
            const Zone zone = socketName.rfind("wheel.", 0) == 0 ||
                                      socketName.rfind("brake.", 0) == 0
                                  ? Zone::Wheel
                                  : zoneFor(*refAssembly.component(pit->second));
            const glm::vec3 oldSocketWorld = oldParentWorld + position;
            const glm::vec3 newSocketWorld =
                mapWorld(oldSocketWorld, zone, front);
            const glm::vec3 newLocal = newSocketWorld - newWorld[pit->second];
            glm::vec3 rounded(std::round(newLocal.x * 100000.0f) / 100000.0f,
                              std::round(newLocal.y * 100000.0f) / 100000.0f,
                              std::round(newLocal.z * 100000.0f) / 100000.0f);
            geojson::Value arr;
            arr.type = geojson::Value::Type::Array;
            for (int k = 0; k < 3; ++k) {
                geojson::Value n;
                n.type = geojson::Value::Type::Number;
                n.number = rounded[k];
                arr.array.push_back(std::move(n));
            }
            socketNode.object.erase(
                std::remove_if(socketNode.object.begin(),
                               socketNode.object.end(),
                               [](const auto& e) { return e.first == "position"; }),
                socketNode.object.end());
            socketNode.object.emplace_back("position", std::move(arr));
        }
    }

    // Tight but door-opening-safe root bounds (bounds-aware camera/octree).
    const float halfL = recipe.length() * 0.5f + 1.4f;
    const float halfW = recipe.width * 0.5f + 1.2f;
    const float halfSize = std::max(halfL, halfW);
    generated.boundsMin = glm::vec3(-halfSize, -0.35f, -halfSize);
    generated.boundsLength = std::max(2.0f * halfSize,
                                      recipe.height + 0.8f);

    if (!generated.validate(&result.error)) return result;
    out = std::move(generated);
    result.ok = true;
    return result;
}

uint64_t VehicleParametricGenerator::assemblyFingerprint(
    const VehicleDocument& document) {
    uint64_t hash = 1469598103934665603ull;
    auto mix = [&](uint64_t value) {
        hash ^= value + 0x9e3779b97f4a7c15ull + (hash << 6u) + (hash >> 2u);
    };
    auto mixFloat = [&](float value) {
        uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        mix(bits);
    };
    auto mixString = [&](const std::string& text) {
        for (unsigned char c : text) {
            hash ^= c;
            hash *= 1099511628211ull;
        }
        mix(0xffu);
    };
    auto definition = std::make_shared<const VehicleDocument>(document);
    VehicleAssembly assembly(definition);
    for (size_t i = 0; i < assembly.componentCount(); ++i) {
        const VehicleComponent* c = assembly.component(i);
        if (!c) continue;
        mixString(c->id);
        mixString(c->parent);
        mixString(c->material);
        mix(c->isGroup() ? 1u : 0u);
        for (int k = 0; k < 3; ++k) {
            mixFloat(c->position[k]);
            mixFloat(c->rotationDeg[k]);
            mixFloat(c->scale[k]);
        }
        mixFloat(c->tile);
        if (!c->isGroup()) mix(c->geometry.contentHash());
    }
    for (const VehicleMaterial& m : assembly.materials()) {
        mixString(m.name);
        for (int k = 0; k < 3; ++k) mixFloat(m.albedo[k]);
        mixFloat(m.roughness);
        mixFloat(m.metallic);
    }
    return hash;
}
