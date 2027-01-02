#include "src/world/civilizations/ArchitecturalComponents.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {
using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using Kind = ArchitecturalComponentStyle::ArchKind;
using Order = ArchitecturalComponentStyle::ColumnOrder;
using ArchParams = ArchitecturalComponents::ArchParams;
using OpeningParams = ArchitecturalComponents::OpeningParams;

constexpr float kPi = 3.14159265358979323846f;

bool isFinite(float v) { return std::isfinite(v); }
bool isFinite(const glm::vec3& v) {
    return isFinite(v.x) && isFinite(v.y) && isFinite(v.z);
}
std::string twoDigits(int index) {
    char buffer[16];
    std::snprintf(buffer, sizeof(buffer), "%02d", index);
    return buffer;
}
float autoRiseFor(Kind kind, float width) {
    switch (kind) {
        case Kind::Semicircular: return 0.5f * width;
        case Kind::Pointed: return 0.62f * width;
        case Kind::Segmental: return 0.22f * width;
        case Kind::Horseshoe: {
            const float r = 0.5f * width;
            const float depth = 0.25f * r;
            return std::sqrt(r * r + depth * depth) - depth;
        }
        case Kind::Flat: return 0.0f;
    }
    return 0.0f;
}

struct Writer {
    ArchitecturalPlan& plan;
    ArchitecturalComponents::Emission emission;

    explicit Writer(ArchitecturalPlan& p) : plan(p) {
        emission.firstIndex = p.primitives.size();
    }
    void warn(const std::string& component, const std::string& message) {
        ArchitecturalComponents::addComponentWarning(plan, component, message);
        ++emission.warningCount;
    }
    ArchitecturalComponents::Emission finish() {
        emission.primitiveCount =
            static_cast<int>(plan.primitives.size() - emission.firstIndex);
        return emission;
    }
    void push(const ArchitecturalPrimitive& primitive) {
        ArchitecturalPrimitive copy = primitive;
        copy.tileSize = std::clamp(copy.tileSize, 0.05f, 4.0f);
        if (!isFinite(copy.simplifier) || copy.simplifier <= 0.0f)
            copy.simplifier = 0.05f;
        plan.primitives.push_back(std::move(copy));
    }
    void box(Op op, Role role, const glm::vec3& center, const glm::vec3& size,
             const std::string& group, const std::string& label, float tile,
             const glm::vec3& rotationDeg = glm::vec3(0.0f),
             float simplifier = 0.05f) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Box;
        p.operation = op;
        p.material = role;
        p.center = center;
        p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
        p.tileSize = tile;
        p.simplifier = simplifier;
        p.rotationDeg = rotationDeg;
        p.group = group;
        p.label = label;
        push(p);
    }
    void prism(Op op, Role role, const glm::vec3& center, const glm::vec3& size,
               const std::string& group, const std::string& label, float tile,
               const glm::vec3& rotationDeg = glm::vec3(0.0f)) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Prism;
        p.operation = op;
        p.material = role;
        p.center = center;
        p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
        p.tileSize = tile;
        p.rotationDeg = rotationDeg;
        p.group = group;
        p.label = label;
        push(p);
    }
    void pyramid(Op op, Role role, const glm::vec3& baseCenter, const glm::vec3& size,
                 const std::string& group, const std::string& label, float tile,
                 const glm::vec3& rotationDeg = glm::vec3(0.0f)) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Pyramid;
        p.operation = op;
        p.material = role;
        p.center = baseCenter;
        p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
        p.tileSize = tile;
        p.rotationDeg = rotationDeg;
        p.group = group;
        p.label = label;
        push(p);
    }
    void cylinder(Op op, Role role, const glm::vec3& center, float diameter,
                  float height, const std::string& group, const std::string& label,
                  float tile, const glm::vec3& rotationDeg = glm::vec3(0.0f)) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Cylinder;
        p.operation = op;
        p.material = role;
        p.center = center;
        p.size = glm::vec3(std::max(diameter, 0.02f), std::max(height, 0.02f),
                           std::max(diameter, 0.02f));
        p.tileSize = tile;
        p.rotationDeg = rotationDeg;
        p.group = group;
        p.label = label;
        push(p);
    }
    void ellipsoid(Op op, Role role, const glm::vec3& center, const glm::vec3& size,
                   const std::string& group, const std::string& label, float tile,
                   const glm::vec3& rotationDeg = glm::vec3(0.0f)) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Ellipsoid;
        p.operation = op;
        p.material = role;
        p.center = center;
        p.size = glm::max(glm::abs(size), glm::vec3(0.02f));
        p.tileSize = tile;
        p.rotationDeg = rotationDeg;
        p.group = group;
        p.label = label;
        push(p);
    }
};

struct ArcInfo {
    bool valid = false;
    bool pointed = false;
    float radius = 0.0f;     // circle radius and pointed arc radius
    float centerV = 0.0f;    // circle centre offset relative to spring line
    float cu = 0.0f;         // pointed arc horizontal centre offset
    float rise = 0.0f;
    float springHeight = 0.0f;
    float startAngle = 0.0f;
    float endAngle = 0.0f;
    float apexAngleRight = 0.0f;
    float apexAngleLeft = 0.0f;
};

bool computeArc(Kind kind, float width, float height, float springOverride,
                float riseOverride, ArcInfo& info, std::string& error) {
    info = ArcInfo{};
    if (kind == Kind::Flat) {
        info.valid = height > 0.0f;
        if (!info.valid) error = "flat opening height must be positive";
        info.springHeight = height;
        return info.valid;
    }
    if (!isFinite(width) || !isFinite(height) || !isFinite(springOverride) ||
        !isFinite(riseOverride)) {
        error = "arch dimensions must be finite";
        return false;
    }
    if (width <= 0.0f) {
        error = "arch width must be positive";
        return false;
    }
    const float r = 0.5f * width;
    float rise = autoRiseFor(kind, width);
    if (kind == Kind::Semicircular) {
        rise = r;
    } else if (kind == Kind::Horseshoe) {
        // Fixed by the circular geometry through the springing points.
    } else if (riseOverride > 0.0f) {
        if (!isFinite(riseOverride) || riseOverride <= 0.0f) {
            error = "arch rise must be finite and positive";
            return false;
        }
        rise = riseOverride;
        if (kind == Kind::Segmental && rise > 0.5f * width + 1.0e-4f) {
            error = "segmental arch rise cannot exceed half the span";
            return false;
        }
    } else if (height > 0.0f) {
        // Pointed/segmental arches may use a flatter automatic head when the
        // requested opening is short, keeping the elliptical head cut inside
        // the wall above the opening base.
        rise = std::min(rise, 0.40f * height);
    }
    float spring = 0.0f;
    if (springOverride > 0.0f) {
        if (!isFinite(springOverride)) {
            error = "arch spring height must be finite";
            return false;
        }
        spring = springOverride;
        if (height <= 0.0f) height = spring + rise;
    } else {
        if (height <= 0.0f) {
            error = "arch height must be positive";
            return false;
        }
        if (height <= rise + 0.05f) {
            error = "arch height too low for head rise";
            return false;
        }
        spring = height - rise;
    }
    if (spring <= 0.05f) {
        error = "arch spring height must be positive";
        return false;
    }
    info.rise = rise;
    info.springHeight = spring;
    switch (kind) {
        case Kind::Semicircular: {
            info.radius = r;
            info.centerV = 0.0f;
            info.startAngle = 0.0f;
            info.endAngle = kPi;
            if (spring + 1.0e-3f < info.radius) {
                error = "semicircular arch spring must be at least the radius";
                return false;
            }
            break;
        }
        case Kind::Segmental: {
            info.radius = (r * r + rise * rise) / (2.0f * rise);
            info.centerV = rise - info.radius;
            const float springAngle = std::atan2(-info.centerV, r);
            info.startAngle = springAngle;
            info.endAngle = kPi - springAngle;
            if (spring + 1.0e-3f < rise) {
                error = "segmental arch height too low for elliptical head cut";
                return false;
            }
            break;
        }
        case Kind::Pointed: {
            if (rise <= 0.02f * width) {
                error = "pointed arch rise too small";
                return false;
            }
            info.pointed = true;
            info.radius = (r * r + rise * rise) / (2.0f * r);
            info.cu = info.radius - r;
            info.apexAngleRight = std::atan2(rise, info.cu);
            info.apexAngleLeft = std::atan2(rise, -info.cu);
            if (spring + 1.0e-3f < rise) {
                error = "pointed arch height too low for head cut";
                return false;
            }
            break;
        }
        case Kind::Horseshoe: {
            const float depth = 0.25f * r;
            info.radius = std::sqrt(r * r + depth * depth);
            info.centerV = -depth;
            const float springAngle = std::atan2(depth, r);
            info.startAngle = springAngle - 0.5f;
            info.endAngle = kPi - springAngle + 0.5f;
            if (std::abs(info.centerV + info.radius - rise) > 0.02f) {
                info.rise = info.centerV + info.radius;
                // Recompute spring from the circular geometry.
                if (height > 0.0f && springOverride <= 0.0f) {
                    spring = height - info.rise;
                    if (spring <= 0.05f) {
                        error = "horseshoe arch height too low for head rise";
                        return false;
                    }
                    info.springHeight = spring;
                }
            }
            if (spring + 1.0e-3f < depth + info.radius) {
                error = "horseshoe arch spring too low for circular head cut";
                return false;
            }
            break;
        }
        case Kind::Flat: break;
    }
    info.valid = true;
    return true;
}

void emitVoussoirs(Writer& w, const ArchParams& p, const ArcInfo& arc) {
    const int layers = arc.pointed ? 1 : std::max(1, std::min(2, p.ringLayers));
    for (int layer = 0; layer < layers; ++layer) {
        const float radial = layer == 0 ? p.ringThickness : p.ringThickness * 0.72f;
        const float midR = layer == 0 ? arc.radius + 0.5f * radial
                                      : arc.radius + p.ringThickness + 0.5f * radial;
        const float depth = p.depth + 2.0f * p.ringProjection +
                            (layer == 0 ? 0.0f : 0.04f);
        auto emitOne = [&](float arcCenterU, float angle, float stepAngle) {
            const float chord =
                2.0f * midR * std::sin(0.5f * std::max(stepAngle, 0.04f)) * 1.08f;
            const float u = arcCenterU + midR * std::cos(angle);
            const float v = arc.centerV + midR * std::sin(angle);
            const float thetaDeg = angle * 180.0f / kPi;
            if (p.alongX) {
                w.box(Op::Add, p.trimRole,
                      {p.center.x + u, p.center.y + arc.springHeight + v, p.center.z},
                      {std::max(radial, 0.04f), std::max(chord, 0.05f), depth},
                      p.group,
                      p.id + (layer == 0 ? "/voussoir-" : "/archivolt-") +
                          twoDigits(static_cast<int>(
                              std::lround(thetaDeg * 10.0f))),
                      p.tile, {0.0f, 0.0f, thetaDeg});
            } else {
                w.box(Op::Add, p.trimRole,
                      {p.center.x, p.center.y + arc.springHeight + v, p.center.z + u},
                      {depth, std::max(radial, 0.04f), std::max(chord, 0.05f)},
                      p.group,
                      p.id + (layer == 0 ? "/voussoir-" : "/archivolt-") +
                          twoDigits(static_cast<int>(
                              std::lround(thetaDeg * 10.0f))),
                      p.tile, {0.0f, 90.0f - thetaDeg, 0.0f});
            }
        };
        if (arc.pointed) {
            const int total = p.voussoirs > 0 ? std::clamp(p.voussoirs, 6, 24)
                                              : 10;
            const int perSide = std::max(3, total / 2);
            const float stepLeft =
                (kPi - arc.apexAngleLeft) / static_cast<float>(perSide);
            for (int i = 0; i < perSide; ++i) {
                const float angle =
                    kPi - (static_cast<float>(i) + 0.5f) * stepLeft;
                emitOne(arc.cu, angle, stepLeft);
            }
            const float stepRight = arc.apexAngleRight / static_cast<float>(perSide);
            for (int i = 0; i < perSide; ++i) {
                const float angle =
                    (static_cast<float>(i) + 0.5f) * stepRight;
                emitOne(-arc.cu, angle, stepRight);
            }
        } else {
            const float span = arc.endAngle - arc.startAngle;
            const int autoCount = static_cast<int>(
                std::ceil(span * midR / 0.38f));
            const int count = p.voussoirs > 0 ? std::clamp(p.voussoirs, 5, 24)
                                              : std::clamp(autoCount, 5, 13);
            const float step = span / static_cast<float>(count);
            for (int i = 0; i < count; ++i) {
                const float angle =
                    arc.startAngle + (static_cast<float>(i) + 0.5f) * step;
                emitOne(0.0f, angle, step);
            }
        }
    }
}

void emitArchCut(Writer& w, const ArchParams& p, const ArcInfo& arc,
                 const std::string& cutLabel) {
    const float cutDepth = p.depth + 0.40f;
    if (p.kind == Kind::Flat) {
        const float height = arc.springHeight;
        w.box(Op::Cut, p.wallRole,
              {p.center.x, p.center.y + 0.5f * height, p.center.z},
              p.alongX ? glm::vec3(p.width, height, cutDepth)
                       : glm::vec3(cutDepth, height, p.width),
              "openings-cut", cutLabel, p.tile);
        return;
    }
    // Rectangular lower portion up to the springing line.
    w.box(Op::Cut, p.wallRole,
          {p.center.x, p.center.y + 0.5f * arc.springHeight, p.center.z},
          p.alongX ? glm::vec3(p.width, arc.springHeight, cutDepth)
                   : glm::vec3(cutDepth, arc.springHeight, p.width),
          "openings-cut", cutLabel, p.tile);
    const std::string headLabel = cutLabel + "-head";
    const float headCenterY = p.center.y + arc.springHeight + arc.centerV;
    if (p.kind == Kind::Semicircular || p.kind == Kind::Horseshoe) {
        const float diameter = 2.0f * arc.radius;
        if (p.alongX) {
            w.cylinder(Op::Cut, p.wallRole,
                       {p.center.x, headCenterY, p.center.z}, diameter, cutDepth,
                       "openings-cut", headLabel, p.tile, {0.0f, 90.0f, 0.0f});
        } else {
            w.cylinder(Op::Cut, p.wallRole,
                       {p.center.x, headCenterY, p.center.z}, diameter, cutDepth,
                       "openings-cut", headLabel, p.tile, {0.0f, 0.0f, 90.0f});
        }
    } else {
        const float width = p.width;
        const float height = 2.0f * arc.rise;
        if (p.alongX) {
            w.ellipsoid(Op::Cut, p.wallRole,
                        {p.center.x, p.center.y + arc.springHeight, p.center.z},
                        {width, height, cutDepth}, "openings-cut", headLabel,
                        p.tile);
        } else {
            w.ellipsoid(Op::Cut, p.wallRole,
                        {p.center.x, p.center.y + arc.springHeight, p.center.z},
                        {cutDepth, height, width}, "openings-cut", headLabel,
                        p.tile);
        }
    }
}

void emitFlatArchTrim(Writer& w, const ArchParams& p, const ArcInfo& arc) {
    const float frameWidth = std::max(0.16f, 0.8f * p.ringThickness);
    const float depth = p.depth + 2.0f * p.ringProjection;
    const float height = arc.springHeight;
    const float sideOffset = 0.5f * p.width + 0.5f * frameWidth;
    if (p.alongX) {
        w.box(Op::Add, p.trimRole,
              {p.center.x - sideOffset, p.center.y + 0.5f * height, p.center.z},
              {frameWidth, height, depth}, p.group, p.id + "/jamb-left", p.tile);
        w.box(Op::Add, p.trimRole,
              {p.center.x + sideOffset, p.center.y + 0.5f * height, p.center.z},
              {frameWidth, height, depth}, p.group, p.id + "/jamb-right", p.tile);
        w.box(Op::Add, p.trimRole,
              {p.center.x, p.center.y + height + 0.5f * frameWidth, p.center.z},
              {p.width + 2.0f * frameWidth, frameWidth, depth * 1.05f},
              p.group, p.id + "/lintel", p.tile);
    } else {
        w.box(Op::Add, p.trimRole,
              {p.center.x, p.center.y + 0.5f * height, p.center.z - sideOffset},
              {depth, height, frameWidth}, p.group, p.id + "/jamb-left", p.tile);
        w.box(Op::Add, p.trimRole,
              {p.center.x, p.center.y + 0.5f * height, p.center.z + sideOffset},
              {depth, height, frameWidth}, p.group, p.id + "/jamb-right", p.tile);
        w.box(Op::Add, p.trimRole,
              {p.center.x, p.center.y + height + 0.5f * frameWidth, p.center.z},
              {depth * 1.05f, frameWidth, p.width + 2.0f * frameWidth},
              p.group, p.id + "/lintel", p.tile);
    }
}

void emitArchDecoration(Writer& w, const ArchParams& p, const ArcInfo& arc) {
    const float depth = p.depth + 2.0f * p.ringProjection;
    if (p.ring) {
        ArchParams ringParams = p;
        if (p.archivolt && ringParams.ringLayers < 2) ringParams.ringLayers = 2;
        emitVoussoirs(w, ringParams, arc);
    }
    if (p.imposts && p.kind != Kind::Flat) {
        const float height = std::max(0.10f, 0.55f * p.ringThickness);
        const float offset = 0.5f * p.width + 0.5f * p.ringThickness;
        const float y = p.center.y + arc.springHeight - 0.5f * height;
        if (p.alongX) {
            w.box(Op::Add, p.trimRole,
                  {p.center.x - offset, y, p.center.z},
                  {p.ringThickness, height, depth}, p.group,
                  p.id + "/impost-left", p.tile);
            w.box(Op::Add, p.trimRole,
                  {p.center.x + offset, y, p.center.z},
                  {p.ringThickness, height, depth}, p.group,
                  p.id + "/impost-right", p.tile);
        } else {
            w.box(Op::Add, p.trimRole,
                  {p.center.x, y, p.center.z - offset},
                  {depth, height, p.ringThickness}, p.group,
                  p.id + "/impost-left", p.tile);
            w.box(Op::Add, p.trimRole,
                  {p.center.x, y, p.center.z + offset},
                  {depth, height, p.ringThickness}, p.group,
                  p.id + "/impost-right", p.tile);
        }
    }
    if (p.keystone && p.kind != Kind::Flat) {
        const float top = p.center.y + arc.springHeight + arc.centerV + arc.radius +
                          (p.ring ? p.ringThickness : 0.0f);
        const float kw = std::max(0.18f, 0.9f * p.ringThickness);
        const float kh = std::max(0.18f, 1.15f * p.ringThickness);
        if (p.alongX) {
            w.box(Op::Add, p.trimRole,
                  {p.center.x, top + 0.25f * kh, p.center.z},
                  {kw, kh, depth * 1.06f}, p.group, p.id + "/keystone", p.tile);
        } else {
            w.box(Op::Add, p.trimRole,
                  {p.center.x, top + 0.25f * kh, p.center.z},
                  {depth * 1.06f, kh, kw}, p.group, p.id + "/keystone", p.tile);
        }
    }
    if (p.archivolt && p.kind != Kind::Flat) {
        const float top = p.center.y + arc.springHeight + arc.centerV + arc.radius +
                          p.ringThickness;
        w.box(Op::Add, p.trimRole,
              p.alongX ? glm::vec3(p.center.x, top + 0.09f, p.center.z)
                       : glm::vec3(p.center.x, top + 0.09f, p.center.z),
              p.alongX ? glm::vec3(p.width * 0.34f, 0.14f, depth * 1.08f)
                       : glm::vec3(depth * 1.08f, 0.14f, p.width * 0.34f),
              p.group, p.id + "/archivolt-keystone", p.tile);
    }
}

}  // namespace

void ArchitecturalComponents::addComponentWarning(ArchitecturalPlan& plan,
                                                  const std::string& component,
                                                  const std::string& message) {
    plan.warnings.push_back("component-warning:" + component + ": " + message);
}

bool ArchitecturalComponents::archFits(ArchitecturalComponentStyle::ArchKind kind,
                                       float width, float height) {
    if (kind == ArchitecturalComponentStyle::ArchKind::Flat)
        return isFinite(width) && isFinite(height) && width > 0.0f && height > 0.0f;
    ArcInfo arc;
    std::string error;
    return computeArc(kind, width, height, 0.0f, 0.0f, arc, error);
}

ArchitecturalComponents::Emission ArchitecturalComponents::addFoundation(
    ArchitecturalPlan& plan, const FoundationParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.width) ||
        !isFinite(params.depth) || !isFinite(params.floorY) ||
        !isFinite(params.footingThickness) || !isFinite(params.floorThickness) ||
        !isFinite(params.wallThickness) || !isFinite(params.footingOverhang) ||
        !isFinite(params.plinthOverhang)) {
        w.warn(id, "non-finite foundation parameters");
        return w.finish();
    }
    if (params.width <= 0.0f || params.depth <= 0.0f) {
        w.warn(id, "footprint width and depth must be positive");
        return w.finish();
    }
    if (params.footingThickness <= 0.0f || params.floorThickness <= 0.0f) {
        w.warn(id, "footing and floor thickness must be positive");
        return w.finish();
    }
    if (params.wallThickness < 0.0f ||
        params.width <= 2.0f * params.wallThickness + 0.1f ||
        params.depth <= 2.0f * params.wallThickness + 0.1f) {
        w.warn(id, "foundation footprint must be wider than twice the wall thickness");
        return w.finish();
    }
    if (params.footingOverhang < 0.0f || params.plinthOverhang < 0.0f ||
        params.plinthCourses < 0) {
        w.warn(id, "negative overhang or plinth course count");
        return w.finish();
    }
    const float baseY = params.center.y;
    if (params.floorY <= baseY + params.footingThickness + 0.01f) {
        w.warn(id, "floor elevation must be above footing thickness");
        return w.finish();
    }
    const float footingTop = baseY + params.footingThickness;
    const float fw = params.width + 2.0f * params.footingOverhang;
    const float fd = params.depth + 2.0f * params.footingOverhang;
    if (params.steppedFooting) {
        const float lowerH = params.footingThickness * 0.55f;
        const float upperH = params.footingThickness - lowerH;
        w.box(Op::Add, params.footingRole,
              {params.center.x, baseY + 0.5f * lowerH, params.center.z},
              {fw, lowerH, fd}, params.group, id + "/footing-lower", params.tile);
        w.box(Op::Add, params.footingRole,
              {params.center.x, baseY + lowerH + 0.5f * upperH, params.center.z},
              {params.width + 2.0f * params.plinthOverhang + 0.12f, upperH,
               params.depth + 2.0f * params.plinthOverhang + 0.12f},
              params.group, id + "/footing-upper", params.tile);
    } else {
        w.box(Op::Add, params.footingRole,
              {params.center.x, baseY + 0.5f * params.footingThickness, params.center.z},
              {fw, params.footingThickness, fd}, params.group,
              id + "/footing", params.tile);
    }
    const float plinthHeight = params.floorY - footingTop;
    const int courses = std::max(1, std::min(params.plinthCourses, 8));
    const float courseH = plinthHeight / static_cast<float>(courses);
    for (int i = 0; i < courses; ++i) {
        const float inset = 0.02f * static_cast<float>(i);
        const float cw = params.width + 2.0f * std::max(0.0f, params.plinthOverhang - inset);
        const float cd = params.depth + 2.0f * std::max(0.0f, params.plinthOverhang - inset);
        w.box(Op::Add, params.plinthRole,
              {params.center.x, footingTop + (static_cast<float>(i) + 0.5f) * courseH,
               params.center.z},
              {cw, courseH, cd}, params.group,
              id + "/plinth-" + twoDigits(i), params.tile);
    }
    if (params.floorSlab) {
        const float innerW = params.width - 2.0f * params.wallThickness;
        const float innerD = params.depth - 2.0f * params.wallThickness;
        w.box(Op::Add, params.floorRole,
              {params.center.x, params.floorY - 0.5f * params.floorThickness,
               params.center.z},
              {innerW, params.floorThickness, innerD}, "floors",
              id + "/floor-slab", 0.3f);
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addFloorSlab(
    ArchitecturalPlan& plan, const FloorParams& params) {
    Writer w(plan);
    if (!isFinite(params.center) || !isFinite(params.width) ||
        !isFinite(params.depth) || !isFinite(params.thickness) ||
        params.width <= 0.0f || params.depth <= 0.0f || params.thickness <= 0.0f) {
        w.warn(params.id, "floor slab dimensions must be finite and positive");
        return w.finish();
    }
    w.box(Op::Add, params.role, params.center,
          {params.width, params.thickness, params.depth}, params.group,
          params.id + "/slab", params.tile);
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addThreshold(
    ArchitecturalPlan& plan, const ThresholdParams& params) {
    Writer w(plan);
    if (!isFinite(params.center) || !isFinite(params.width) ||
        !isFinite(params.depth) || !isFinite(params.height) ||
        params.width <= 0.0f || params.depth <= 0.0f || params.height <= 0.0f) {
        w.warn(params.id, "threshold dimensions must be finite and positive");
        return w.finish();
    }
    w.box(Op::Add, params.role,
          {params.center.x, params.center.y + 0.5f * params.height, params.center.z},
          params.alongX ? glm::vec3(params.width, params.height, params.depth)
                        : glm::vec3(params.depth, params.height, params.width),
          params.group, params.id + "/threshold", params.tile);
    w.box(Op::Add, params.role,
          {params.center.x, params.center.y + 0.5f * params.height - 0.015f,
           params.center.z},
          params.alongX ? glm::vec3(params.width + 0.08f, 0.04f, 0.06f)
                        : glm::vec3(0.06f, 0.04f, params.width + 0.08f),
          params.group, params.id + "/threshold-nosing", params.tile);
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addWall(
    ArchitecturalPlan& plan, const WallParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.length) ||
        !isFinite(params.height) || !isFinite(params.thickness) ||
        !isFinite(params.baseProjection) || !isFinite(params.capProjection)) {
        w.warn(id, "non-finite wall parameters");
        return w.finish();
    }
    if (params.length <= 0.0f || params.height <= 0.0f || params.thickness <= 0.0f) {
        w.warn(id, "wall length, height and thickness must be positive");
        return w.finish();
    }
    const float baseY = params.center.y;
    const glm::vec3 bodySize = params.alongX
        ? glm::vec3(params.length, params.height, params.thickness)
        : glm::vec3(params.thickness, params.height, params.length);
    w.box(Op::Add, params.wallRole,
          {params.center.x, baseY + 0.5f * params.height, params.center.z},
          bodySize, params.group, id + "/wall", params.tile);

    float baseH = 0.0f;
    if (params.baseCourse) {
        baseH = params.baseHeight > 0.0f ? params.baseHeight
                                         : std::min(0.35f, 0.18f * params.height);
        if (params.baseProjection < 0.0f || baseH <= 0.0f || baseH >= params.height) {
            w.warn(id, "invalid wall base course height or projection");
            return w.finish();
        }
        const float proj = params.baseProjection;
        w.box(Op::Add, params.baseRole,
              {params.center.x, baseY + 0.5f * baseH, params.center.z},
              params.alongX
                  ? glm::vec3(params.length + 2.0f * proj, baseH,
                              params.thickness + 2.0f * proj)
                  : glm::vec3(params.thickness + 2.0f * proj, baseH,
                              params.length + 2.0f * proj),
              "wall-trim", id + "/base-course", std::min(params.tile, 0.28f));
    }
    if (params.capCourse) {
        const float capH = params.capHeight > 0.0f ? params.capHeight
                                                   : std::min(0.16f, 0.08f * params.height);
        if (params.capProjection < 0.0f || capH <= 0.0f || capH >= params.height) {
            w.warn(id, "invalid wall cap course height or projection");
            return w.finish();
        }
        const float proj = params.capProjection;
        w.box(Op::Add, params.capRole,
              {params.center.x, baseY + params.height - 0.5f * capH, params.center.z},
              params.alongX
                  ? glm::vec3(params.length + 2.0f * proj, capH,
                              params.thickness + 2.0f * proj)
                  : glm::vec3(params.thickness + 2.0f * proj, capH,
                              params.length + 2.0f * proj),
              "wall-trim", id + "/cap-course", std::min(params.tile, 0.26f));
    }
    if (params.pilasters > 0) {
        if (params.pilasters > 64 || params.pilasterWidth <= 0.0f ||
            params.pilasterDepth <= 0.0f) {
            w.warn(id, "invalid pilaster count or size");
            return w.finish();
        }
        const int count = params.pilasters;
        const float usable = params.length - 2.0f * std::max(0.1f, 0.5f * params.pilasterWidth);
        const float start = -0.5f * params.length + 0.5f * std::max(0.1f, 0.5f * params.pilasterWidth);
        const float step = count == 1 ? 0.0f : usable / static_cast<float>(count - 1);
        for (int i = 0; i < count; ++i) {
            const float u = start + step * static_cast<float>(i);
            const float px = params.alongX ? params.center.x + u : params.center.x;
            const float pz = params.alongX ? params.center.z : params.center.z + u;
            const float off = 0.5f * params.thickness + 0.5f * params.pilasterDepth;
            for (int side = -1; side <= 1; side += 2) {
                const float sx = params.alongX ? px : px + static_cast<float>(side) * off;
                const float sz = params.alongX ? pz + static_cast<float>(side) * off : pz;
                const glm::vec3 shaftSize = params.alongX
                    ? glm::vec3(params.pilasterWidth, params.height, params.pilasterDepth)
                    : glm::vec3(params.pilasterDepth, params.height, params.pilasterWidth);
                w.box(Op::Add, params.pilasterRole,
                      {sx, baseY + 0.5f * params.height, sz}, shaftSize,
                      "pilasters",
                      id + "/pilaster-" + twoDigits(i) +
                          (side < 0 ? "/shaft-left" : "/shaft-right"),
                      std::min(params.tile, 0.24f));
                if (params.pilasterOrder != Order::None) {
                    const float baseBlock = std::max(0.18f, params.pilasterWidth * 0.55f);
                    const float capBlock = std::max(0.14f, params.pilasterWidth * 0.45f);
                    const glm::vec3 baseSize = params.alongX
                        ? glm::vec3(params.pilasterWidth * 1.2f, baseBlock,
                                    params.pilasterDepth + 0.04f)
                        : glm::vec3(params.pilasterDepth + 0.04f, baseBlock,
                                    params.pilasterWidth * 1.2f);
                    const glm::vec3 capSize = params.alongX
                        ? glm::vec3(params.pilasterWidth * 1.3f, capBlock,
                                    params.pilasterDepth + 0.06f)
                        : glm::vec3(params.pilasterDepth + 0.06f, capBlock,
                                    params.pilasterWidth * 1.3f);
                    w.box(Op::Add, params.pilasterRole,
                          {sx, baseY + 0.5f * baseBlock, sz}, baseSize,
                          "pilasters",
                          id + "/pilaster-" + twoDigits(i) + "/base",
                          std::min(params.tile, 0.22f));
                    w.box(Op::Add, params.pilasterRole,
                          {sx, baseY + params.height - 0.5f * capBlock, sz},
                          capSize, "pilasters",
                          id + "/pilaster-" + twoDigits(i) + "/capital",
                          std::min(params.tile, 0.22f));
                }
            }
        }
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addWallCorner(
    ArchitecturalPlan& plan, const WallCornerParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.wallThickness) ||
        !isFinite(params.height) || !isFinite(params.quoinLength) ||
        !isFinite(params.quoinHeight)) {
        w.warn(id, "non-finite wall corner parameters");
        return w.finish();
    }
    if (params.wallThickness <= 0.0f || params.height <= 0.0f ||
        params.quoinLength < params.wallThickness * 0.5f ||
        (params.signX != 1 && params.signX != -1) ||
        (params.signZ != 1 && params.signZ != -1)) {
        w.warn(id, "invalid wall corner thickness/height/quoin or sign");
        return w.finish();
    }
    const int courses = params.courses > 0
                            ? std::min(params.courses, 64)
                            : std::max(3, static_cast<int>(params.height / 0.34f));
    const float courseH = params.height / static_cast<float>(courses);
    const float joint = std::min(0.01f, courseH * 0.05f);
    const float h = courseH - joint;
    const float sx = static_cast<float>(params.signX);
    const float sz = static_cast<float>(params.signZ);
    for (int i = 0; i < courses; ++i) {
        const float y = params.center.y + (static_cast<float>(i) + 0.5f) * courseH;
        const bool longX = (i % 2 == 0);
        const float lenX = longX ? params.quoinLength : params.wallThickness;
        const float lenZ = longX ? params.wallThickness : params.quoinLength;
        w.box(Op::Add, params.role,
              {params.center.x - sx * 0.5f * lenX, y,
               params.center.z - sz * 0.5f * params.wallThickness},
              {lenX, h, params.wallThickness}, params.group,
              id + "/quoin-" + twoDigits(i) + "/x", params.tile);
        w.box(Op::Add, params.role,
              {params.center.x - sx * 0.5f * params.wallThickness, y,
               params.center.z - sz * 0.5f * lenZ},
              {params.wallThickness, h, lenZ}, params.group,
              id + "/quoin-" + twoDigits(i) + "/z", params.tile);
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addWallIntersection(
    ArchitecturalPlan& plan, const WallCornerParams& params) {
    Writer w(plan);
    if (!isFinite(params.center) || !isFinite(params.wallThickness) ||
        !isFinite(params.height) || params.wallThickness <= 0.0f ||
        params.height <= 0.0f) {
        w.warn(params.id, "wall intersection parameters must be finite and positive");
        return w.finish();
    }
    const float span = params.wallThickness * 1.35f;
    w.box(Op::Add, params.role,
          {params.center.x, params.center.y + 0.5f * params.height, params.center.z},
          {span, params.height, span}, "wall-trim",
          params.id + "/junction", params.tile);
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addWallEnd(
    ArchitecturalPlan& plan, const WallCornerParams& params) {
    Writer w(plan);
    if (!isFinite(params.center) || !isFinite(params.wallThickness) ||
        !isFinite(params.height) || params.wallThickness <= 0.0f ||
        params.height <= 0.0f) {
        w.warn(params.id, "wall end parameters must be finite and positive");
        return w.finish();
    }
    w.box(Op::Add, params.role,
          {params.center.x, params.center.y + 0.5f * params.height, params.center.z},
          {params.wallThickness, params.height, params.wallThickness}, "wall-trim",
          params.id + "/end-pier", params.tile);
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addOpeningCut(
    ArchitecturalPlan& plan, const ResidentialOpening& opening,
    const ArchitecturalComponentStyle& style) {
    Writer w(plan);
    if (!opening.valid() || !isFinite(opening.width) || !isFinite(opening.height) ||
        !isFinite(opening.wallThickness) || !isFinite(opening.center) ||
        opening.wallThickness <= 0.0f) {
        w.warn(opening.id.empty() ? "opening" : opening.id,
               "invalid opening dimensions or center");
        return w.finish();
    }
    const bool alongX = opening.wall == ResidentialOpening::WallSide::North ||
                        opening.wall == ResidentialOpening::WallSide::South ||
                        (opening.wall == ResidentialOpening::WallSide::Interior &&
                         opening.interiorAlongX);
    if (opening.arched && style.arch != Kind::Flat) {
        ArcInfo arc;
        std::string error;
        if (computeArc(style.arch, opening.width, opening.height, 0.0f, 0.0f,
                       arc, error)) {
            ArchParams arch;
            arch.center = opening.center;
            arch.width = opening.width;
            arch.height = opening.height;
            arch.depth = opening.wallThickness;
            arch.alongX = alongX;
            arch.kind = style.arch;
            arch.trimRole = ArchitecturalMaterialRole::StoneTrim;
            arch.cutOpening = true;
            arch.ring = false;
            arch.keystone = false;
            arch.imposts = false;
            arch.archivolt = false;
            arch.id = opening.id + "/arch";
            arch.cutLabel = opening.id;
            arch.tile = 0.14f;
            return addArch(plan, arch);
        }
        w.warn(opening.id,
               "arched opening height too low; using rectangular wall cut (" +
                   error + ")");
    }
    const float depth = opening.wallThickness + 0.24f;
    w.box(Op::Cut, ArchitecturalMaterialRole::StoneWall,
          {opening.center.x, opening.center.y + 0.5f * opening.height,
           opening.center.z},
          alongX ? glm::vec3(opening.width, opening.height, depth)
                 : glm::vec3(depth, opening.height, opening.width),
          "openings-cut", opening.id, 0.12f, glm::vec3(0.0f), 0.03f);
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addOpeningDetailsEx(
    ArchitecturalPlan& plan, const ResidentialOpening& opening,
    const ArchitecturalStyleProfile& profile, const OpeningParams& params) {
    Writer w(plan);
    const std::string& id = opening.id;
    if (!opening.valid() || !isFinite(opening.width) || !isFinite(opening.height) ||
        !isFinite(opening.wallThickness) || !isFinite(opening.center) ||
        opening.wallThickness <= 0.0f) {
        w.warn(id.empty() ? "opening" : id,
               "invalid opening dimensions or center");
        return w.finish();
    }
    const bool alongX = opening.wall == ResidentialOpening::WallSide::North ||
                        opening.wall == ResidentialOpening::WallSide::South ||
                        (opening.wall == ResidentialOpening::WallSide::Interior &&
                         opening.interiorAlongX);
    const auto style = profile.componentStyle;
    const float halfT = 0.5f * opening.wallThickness;
    const float bottom = opening.center.y;
    const float top = bottom + opening.height;
    const float cx = opening.center.x;
    const float cz = opening.center.z;
    const float outward = (opening.wall == ResidentialOpening::WallSide::South ||
                           opening.wall == ResidentialOpening::WallSide::East ||
                           opening.wall == ResidentialOpening::WallSide::Interior)
                              ? 1.0f
                              : -1.0f;
    Kind archKind = params.archKind;
    if (archKind == Kind::Flat && opening.arched) archKind = style.arch;
    ArcInfo arc;
    bool hasArc = false;
    float springHeight = opening.height;
    if (archKind != Kind::Flat) {
        std::string error;
        if (computeArc(archKind, opening.width, opening.height, 0.0f, 0.0f,
                       arc, error)) {
            hasArc = true;
            springHeight = arc.springHeight;
        } else {
            w.warn(id, "opening arch head could not be built: " + error);
            archKind = Kind::Flat;
        }
    }
    const bool isDoor = opening.kind == ResidentialOpening::Kind::Door ||
                        opening.kind == ResidentialOpening::Kind::ShopFront ||
                        opening.kind == ResidentialOpening::Kind::Archway;
    const float proj = std::max(0.0f, params.surroundProjection);
    const float surroundW = std::max(0.06f, params.surroundWidth);
    const float trimDepth = opening.wallThickness + 2.0f * proj;
    const auto archGroup = [&]() -> std::string {
        if (archKind == Kind::Pointed) return "pointed-arches";
        if (archKind == Kind::Horseshoe) return "horseshoe-arches";
        return "arches";
    };
    if (hasArc) {
        ArchParams ap;
        ap.center = {cx, bottom, cz};
        ap.width = opening.width;
        ap.height = opening.height;
        ap.springHeight = arc.springHeight;
        ap.rise = arc.rise;
        ap.depth = opening.wallThickness;
        ap.alongX = alongX;
        ap.kind = archKind;
        ap.trimRole = profile.trimRole;
        ap.cutOpening = false;
        ap.ring = true;
        ap.keystone = true;
        ap.imposts = true;
        // Doorways receive a two-layer archivolt; windows keep one ring to
        // bound octree/primitive cost.
        ap.archivolt = isDoor &&
                       style.cornice != ArchitecturalComponentStyle::CorniceStyle::Plain;
        ap.ringThickness = std::clamp(0.14f * opening.width, 0.11f, 0.26f);
        ap.id = id + "/arch";
        ap.group = archGroup();
        ap.tile = 0.18f;
        const Emission archEmission = addArch(plan, ap);
        w.emission.warningCount += archEmission.warningCount;
    }
    // Deep-set reveal lining around the cut through the wall thickness.
    if (params.deepReveal) {
        const float rw = 0.05f;
        const float rDepth = opening.wallThickness + 0.02f;
        const float revealH = hasArc ? springHeight : opening.height;
        if (alongX) {
            w.box(Op::Add, profile.trimRole,
                  {cx - 0.5f * opening.width + 0.5f * rw,
                   bottom + 0.5f * revealH, cz},
                  {rw, revealH, rDepth}, "stone-trim", id + "/reveal-left", 0.18f);
            w.box(Op::Add, profile.trimRole,
                  {cx + 0.5f * opening.width - 0.5f * rw,
                   bottom + 0.5f * revealH, cz},
                  {rw, revealH, rDepth}, "stone-trim", id + "/reveal-right", 0.18f);
            if (!hasArc) {
                w.box(Op::Add, profile.trimRole,
                      {cx, top - 0.5f * rw, cz},
                      {opening.width, rw, rDepth}, "stone-trim",
                      id + "/reveal-top", 0.18f);
            }
        } else {
            w.box(Op::Add, profile.trimRole,
                  {cx, bottom + 0.5f * revealH,
                   cz - 0.5f * opening.width + 0.5f * rw},
                  {rDepth, revealH, rw}, "stone-trim", id + "/reveal-left", 0.18f);
            w.box(Op::Add, profile.trimRole,
                  {cx, bottom + 0.5f * revealH,
                   cz + 0.5f * opening.width - 0.5f * rw},
                  {rDepth, revealH, rw}, "stone-trim", id + "/reveal-right", 0.18f);
            if (!hasArc) {
                w.box(Op::Add, profile.trimRole,
                      {cx, top - 0.5f * rw, cz},
                      {rDepth, rw, opening.width}, "stone-trim",
                      id + "/reveal-top", 0.18f);
            }
        }
    }
    const float inset = halfT - 0.04f;
    const float normalOffset = -outward * std::max(0.0f, inset); // near inner face
    if (isDoor) {
        const float doorTop = hasArc ? bottom + springHeight : top;
        const float leafHeight = std::max(0.4f, doorTop - bottom - (params.threshold ? 0.04f : 0.02f));
        const float leafBottom = bottom + (params.threshold ? 0.03f : 0.01f);
        const float leafWidthAvail = std::max(0.3f, opening.width - 0.10f);
        const bool doubleLeaf = (params.doubleDoor || style.doubleDoors) &&
                                opening.width >= 1.05f;
        const float leafZ = alongX ? cz + normalOffset : cx;
        const float leafX = alongX ? cx : cx + normalOffset;
        auto emitLeaf = [&](float alongCenter, const std::string& label) {
            if (alongX) {
                w.box(Op::Add, profile.timberRole,
                      {alongCenter, leafBottom + 0.5f * leafHeight, leafZ},
                      {doubleLeaf ? 0.5f * (leafWidthAvail - 0.03f) : leafWidthAvail,
                       leafHeight, params.leafThickness},
                      "doors", label, 0.16f);
            } else {
                w.box(Op::Add, profile.timberRole,
                      {leafX, leafBottom + 0.5f * leafHeight, alongCenter},
                      {params.leafThickness, leafHeight,
                       doubleLeaf ? 0.5f * (leafWidthAvail - 0.03f) : leafWidthAvail},
                      "doors", label, 0.16f);
            }
        };
        if (doubleLeaf) {
            const float leafW = 0.5f * (leafWidthAvail - 0.03f);
            const float left = (alongX ? cx : cz) - 0.5f * leafW - 0.015f;
            const float right = (alongX ? cx : cz) + 0.5f * leafW + 0.015f;
            emitLeaf(left, id + "/leaf-left");
            emitLeaf(right, id + "/leaf-right");
            if (params.ornament) {
                // Two horizontal battens on each leaf.
                for (int i = 0; i < 2; ++i) {
                    const float y = leafBottom + leafHeight * (0.28f + 0.42f * static_cast<float>(i));
                    for (int side = 0; side < 2; ++side) {
                        const float c = side == 0 ? left : right;
                        const std::string suffix = side == 0 ? "left" : "right";
                        if (alongX)
                            w.box(Op::Add, profile.timberRole,
                                  {c, y, leafZ + outward * (0.5f * params.leafThickness + 0.015f)},
                                  {leafW * 0.9f, 0.06f, 0.03f}, "doors",
                                  id + "/leaf-" + suffix + "/batten-" + twoDigits(i), 0.15f);
                        else
                            w.box(Op::Add, profile.timberRole,
                                  {leafX + outward * (0.5f * params.leafThickness + 0.015f), y, c},
                                  {0.03f, 0.06f, leafW * 0.9f}, "doors",
                                  id + "/leaf-" + suffix + "/batten-" + twoDigits(i), 0.15f);
                    }
                }
            }
            // Central astragal cover strip.
            if (alongX)
                w.box(Op::Add, profile.timberRole,
                      {cx, leafBottom + 0.5f * leafHeight,
                       leafZ + outward * (0.5f * params.leafThickness + 0.02f)},
                      {0.04f, leafHeight, 0.035f}, "doors", id + "/astragal", 0.15f);
            else
                w.box(Op::Add, profile.timberRole,
                      {leafX + outward * (0.5f * params.leafThickness + 0.02f),
                       leafBottom + 0.5f * leafHeight, cz},
                      {0.035f, leafHeight, 0.04f}, "doors", id + "/astragal", 0.15f);
        } else {
            emitLeaf(alongX ? cx : cz, id + "/leaf");
        }
        if (params.threshold) {
            ThresholdParams tp;
            tp.center = {cx, bottom, cz};
            tp.width = opening.width + 0.12f;
            tp.depth = opening.wallThickness + 0.06f;
            tp.height = 0.07f;
            tp.alongX = alongX;
            tp.role = profile.trimRole;
            tp.id = id;
            tp.tile = 0.22f;
            const Emission e = addThreshold(plan, tp);
            w.emission.warningCount += e.warningCount;
        }
        if (params.balconyTransition) {
            const float out = outward;
            const glm::vec3 slabC = alongX ? glm::vec3(cx, bottom - 0.05f, cz + out * (halfT + 0.25f))
                                           : glm::vec3(cx + out * (halfT + 0.25f), bottom - 0.05f, cz);
            const glm::vec3 slabS = alongX ? glm::vec3(opening.width + 0.55f, 0.12f, 0.62f)
                                           : glm::vec3(0.62f, 0.12f, opening.width + 0.55f);
            w.box(Op::Add, profile.trimRole, slabC, slabS, "balcony",
                  id + "/balcony/slab", 0.22f);
            const float railH = 0.95f;
            const glm::vec3 railC = alongX ? glm::vec3(cx, bottom + railH, cz + out * (halfT + 0.52f))
                                           : glm::vec3(cx + out * (halfT + 0.52f), bottom + railH, cz);
            const glm::vec3 railS = alongX ? glm::vec3(opening.width + 0.55f, 0.07f, 0.07f)
                                           : glm::vec3(0.07f, 0.07f, opening.width + 0.55f);
            w.box(Op::Add, profile.timberRole, railC, railS, "balcony",
                  id + "/balcony/rail-top", 0.16f);
            const int poles = std::max(3, static_cast<int>((opening.width + 0.55f) / 0.35f));
            for (int i = 0; i <= poles; ++i) {
                const float f = -0.5f * (opening.width + 0.55f) +
                                (opening.width + 0.55f) * static_cast<float>(i) /
                                    static_cast<float>(poles);
                const glm::vec3 pc = alongX ? glm::vec3(cx + f, bottom + 0.5f * railH, cz + out * (halfT + 0.52f))
                                            : glm::vec3(cx + out * (halfT + 0.52f), bottom + 0.5f * railH, cz + f);
                w.box(Op::Add, profile.timberRole, pc, {0.05f, railH, 0.05f}, "balcony",
                      id + "/balcony/baluster-" + twoDigits(i), 0.15f);
            }
        }
        // Stone surround jambs and lintel/arch.
        const float jambHeight = hasArc ? springHeight : opening.height;
        const float side = 0.5f * opening.width + 0.5f * surroundW;
        if (params.surround) {
            if (alongX) {
                w.box(Op::Add, profile.trimRole,
                      {cx - side, bottom + 0.5f * jambHeight, cz},
                      {surroundW, jambHeight, trimDepth}, "stone-trim",
                      id + "/jamb-left", 0.2f);
                w.box(Op::Add, profile.trimRole,
                      {cx + side, bottom + 0.5f * jambHeight, cz},
                      {surroundW, jambHeight, trimDepth}, "stone-trim",
                      id + "/jamb-right", 0.2f);
                if (!hasArc) {
                    w.box(Op::Add, profile.trimRole,
                          {cx, top + 0.11f, cz},
                          {opening.width + 2.0f * surroundW + 0.12f, 0.22f,
                           trimDepth + 0.04f},
                          "stone-trim", id + "/lintel", 0.2f);
                }
            } else {
                w.box(Op::Add, profile.trimRole,
                      {cx, bottom + 0.5f * jambHeight, cz - side},
                      {trimDepth, jambHeight, surroundW}, "stone-trim",
                      id + "/jamb-left", 0.2f);
                w.box(Op::Add, profile.trimRole,
                      {cx, bottom + 0.5f * jambHeight, cz + side},
                      {trimDepth, jambHeight, surroundW}, "stone-trim",
                      id + "/jamb-right", 0.2f);
                if (!hasArc) {
                    w.box(Op::Add, profile.trimRole,
                          {cx, top + 0.11f, cz},
                          {trimDepth + 0.04f, 0.22f,
                           opening.width + 2.0f * surroundW + 0.12f},
                          "stone-trim", id + "/lintel", 0.2f);
                }
            }
        } else if (!hasArc) {
            w.box(Op::Add, profile.trimRole,
                  alongX ? glm::vec3(cx, top + 0.12f, cz)
                         : glm::vec3(cx, top + 0.12f, cz),
                  alongX ? glm::vec3(opening.width + 0.35f, 0.22f,
                                     opening.wallThickness + 0.12f)
                         : glm::vec3(opening.wallThickness + 0.12f, 0.22f,
                                     opening.width + 0.35f),
                  "stone-trim", id + "/lintel", 0.2f);
        }
        return w.finish();
    }

    // Windows: glass, frame, mullions, sill, lintel/arch surround, shutters.
    const float glassW = std::max(0.2f, opening.width - 0.12f);
    const float glassBottom = bottom + 0.06f;
    const float glassTop = hasArc ? bottom + springHeight - 0.02f : top - 0.06f;
    const float glassH = std::max(0.15f, glassTop - glassBottom);
    const float glassOffset = -outward * (halfT - 0.025f);
    const glm::vec3 glassC = alongX
        ? glm::vec3(cx, glassBottom + 0.5f * glassH, cz + glassOffset)
        : glm::vec3(cx + glassOffset, glassBottom + 0.5f * glassH, cz);
    const glm::vec3 glassS = alongX ? glm::vec3(glassW, glassH, 0.035f)
                                    : glm::vec3(0.035f, glassH, glassW);
    w.box(Op::Add, ArchitecturalMaterialRole::Glass, glassC, glassS, "glazing",
          id + "/glass", 0.10f);
    if (hasArc) {
        const float hr = std::max(0.05f, 0.5f * opening.width - 0.06f);
        const float headCenterY = bottom + arc.springHeight + arc.centerV;
        if (archKind == Kind::Semicircular || archKind == Kind::Horseshoe) {
            const glm::vec3 hc = alongX ? glm::vec3(cx, headCenterY, cz + glassOffset)
                                        : glm::vec3(cx + glassOffset, headCenterY, cz);
            w.cylinder(Op::Add, ArchitecturalMaterialRole::Glass, hc, 2.0f * hr,
                       0.035f, "glazing", id + "/glass-head", 0.10f,
                       alongX ? glm::vec3(0.0f, 90.0f, 0.0f)
                              : glm::vec3(0.0f, 0.0f, 90.0f));
        } else {
            const float headH = std::max(0.05f, 1.8f * arc.rise);
            const glm::vec3 hc = alongX ? glm::vec3(cx, bottom + arc.springHeight, cz + glassOffset)
                                        : glm::vec3(cx + glassOffset, bottom + arc.springHeight, cz);
            w.ellipsoid(Op::Add, ArchitecturalMaterialRole::Glass, hc,
                        alongX ? glm::vec3(glassW, headH, 0.035f)
                               : glm::vec3(0.035f, headH, glassW),
                        "glazing", id + "/glass-head", 0.10f);
        }
    }
    if (params.frame && style.framedWindows) {
        const float frame = 0.05f;
        const float frameDepth = 0.07f;
        const float zOff = alongX ? cz + glassOffset : cx + glassOffset;
        if (alongX) {
            w.box(Op::Add, profile.timberRole,
                  {cx, glassBottom + 0.5f * glassH, zOff},
                  {frame, glassH, frameDepth}, "window-frames", id + "/frame-left", 0.14f);
            w.box(Op::Add, profile.timberRole,
                  {cx + glassW - frame, glassBottom + 0.5f * glassH, zOff},
                  {frame, glassH, frameDepth}, "window-frames", id + "/frame-right", 0.14f);
            w.box(Op::Add, profile.timberRole,
                  {cx + 0.5f * glassW - 0.5f * frame, glassBottom, zOff},
                  {glassW, frame, frameDepth}, "window-frames", id + "/frame-bottom", 0.14f);
            w.box(Op::Add, profile.timberRole,
                  {cx + 0.5f * glassW - 0.5f * frame, glassTop, zOff},
                  {glassW, frame, frameDepth}, "window-frames", id + "/frame-top", 0.14f);
        } else {
            w.box(Op::Add, profile.timberRole,
                  {zOff, glassBottom + 0.5f * glassH, cz},
                  {frameDepth, glassH, frame}, "window-frames", id + "/frame-left", 0.14f);
            w.box(Op::Add, profile.timberRole,
                  {zOff, glassBottom + 0.5f * glassH, cz + glassW - frame},
                  {frameDepth, glassH, frame}, "window-frames", id + "/frame-right", 0.14f);
            w.box(Op::Add, profile.timberRole,
                  {zOff, glassBottom, cz + 0.5f * glassW - 0.5f * frame},
                  {frameDepth, frame, glassW}, "window-frames", id + "/frame-bottom", 0.14f);
            w.box(Op::Add, profile.timberRole,
                  {zOff, glassTop, cz + 0.5f * glassW - 0.5f * frame},
                  {frameDepth, frame, glassW}, "window-frames", id + "/frame-top", 0.14f);
        }
    }
    if (params.mullions) {
        const float mw = params.mullionWidth;
        if (alongX) {
            w.box(Op::Add, profile.timberRole,
                  {cx, glassBottom + 0.5f * glassH, cz + glassOffset},
                  {mw, glassH - 0.02f, 0.075f}, "window-frames",
                  id + "/mullion", 0.15f);
            if (opening.height >= 1.15f) {
                w.box(Op::Add, profile.timberRole,
                      {cx, glassBottom + 0.52f * glassH, cz + glassOffset},
                      {glassW - 0.02f, mw, 0.065f}, "window-frames",
                      id + "/transom", 0.15f);
            }
        } else {
            w.box(Op::Add, profile.timberRole,
                  {cx + glassOffset, glassBottom + 0.5f * glassH, cz},
                  {0.075f, glassH - 0.02f, mw}, "window-frames",
                  id + "/mullion", 0.15f);
            if (opening.height >= 1.15f) {
                w.box(Op::Add, profile.timberRole,
                      {cx + glassOffset, glassBottom + 0.52f * glassH, cz},
                      {0.065f, mw, glassW - 0.02f}, "window-frames",
                      id + "/transom", 0.15f);
            }
        }
    }
    // Sill and lintel / arch surround.
    const float side = 0.5f * opening.width + 0.5f * surroundW;
    const float jambHeight = hasArc ? springHeight : opening.height;
    if (params.surround) {
        if (alongX) {
            w.box(Op::Add, profile.trimRole,
                  {cx - side, bottom + 0.5f * jambHeight, cz},
                  {surroundW, jambHeight, trimDepth}, "stone-trim",
                  id + "/jamb-left", 0.2f);
            w.box(Op::Add, profile.trimRole,
                  {cx + side, bottom + 0.5f * jambHeight, cz},
                  {surroundW, jambHeight, trimDepth}, "stone-trim",
                  id + "/jamb-right", 0.2f);
        } else {
            w.box(Op::Add, profile.trimRole,
                  {cx, bottom + 0.5f * jambHeight, cz - side},
                  {trimDepth, jambHeight, surroundW}, "stone-trim",
                  id + "/jamb-left", 0.2f);
            w.box(Op::Add, profile.trimRole,
                  {cx, bottom + 0.5f * jambHeight, cz + side},
                  {trimDepth, jambHeight, surroundW}, "stone-trim",
                  id + "/jamb-right", 0.2f);
        }
    }
    const float sillDepth = opening.wallThickness + 2.0f * std::max(0.04f, params.sillProjection);
    if (alongX) {
        w.box(Op::Add, profile.trimRole,
              {cx, bottom - 0.06f, cz + outward * 0.06f},
              {opening.width + 0.28f, 0.12f, sillDepth}, "stone-trim",
              id + "/sill", 0.2f);
        if (!hasArc)
            w.box(Op::Add, profile.trimRole, {cx, top + 0.09f, cz + outward * 0.04f},
                  {opening.width + 0.3f, 0.18f, opening.wallThickness + 0.12f},
                  "stone-trim", id + "/lintel", 0.2f);
    } else {
        w.box(Op::Add, profile.trimRole,
              {cx + outward * 0.06f, bottom - 0.06f, cz},
              {sillDepth, 0.12f, opening.width + 0.28f}, "stone-trim",
              id + "/sill", 0.2f);
        if (!hasArc)
            w.box(Op::Add, profile.trimRole, {cx + outward * 0.04f, top + 0.09f, cz},
                  {opening.wallThickness + 0.12f, 0.18f, opening.width + 0.3f},
                  "stone-trim", id + "/lintel", 0.2f);
    }
    if (opening.hasShutters && params.shuttersFollowOpening) {
        const float sw = opening.width * 0.5f;
        const float shOffset = halfT + 0.04f;
        const float shutterH = std::max(0.25f, opening.height - 0.06f);
        const auto shutterRole = profile.timberRole;
        if (alongX) {
            const float zSh = cz + outward * shOffset;
            const float xl = cx - 0.5f * opening.width - 0.03f - 0.5f * sw;
            const float xr = cx + 0.5f * opening.width + 0.03f + 0.5f * sw;
            w.box(Op::Add, shutterRole, {xl, bottom + 0.5f * shutterH, zSh},
                  {sw, shutterH, 0.045f}, "shutters", id + "/shutter-left", 0.18f);
            w.box(Op::Add, shutterRole, {xr, bottom + 0.5f * shutterH, zSh},
                  {sw, shutterH, 0.045f}, "shutters", id + "/shutter-right", 0.18f);
            if (opening.latticeShutters) {
                for (int i = 0; i < 3; ++i) {
                    const float yy = bottom + shutterH * (0.25f + 0.25f * static_cast<float>(i));
                    w.box(Op::Add, shutterRole,
                          {xl, yy, zSh + outward * 0.035f},
                          {sw * 0.92f, 0.035f, 0.025f}, "shutters",
                          id + "/lattice-left-" + twoDigits(i), 0.16f);
                    w.box(Op::Add, shutterRole,
                          {xr, yy, zSh + outward * 0.035f},
                          {sw * 0.92f, 0.035f, 0.025f}, "shutters",
                          id + "/lattice-right-" + twoDigits(i), 0.16f);
                }
            }
        } else {
            const float xSh = cx + outward * shOffset;
            const float zl = cz - 0.5f * opening.width - 0.03f - 0.5f * sw;
            const float zr = cz + 0.5f * opening.width + 0.03f + 0.5f * sw;
            w.box(Op::Add, shutterRole, {xSh, bottom + 0.5f * shutterH, zl},
                  {0.045f, shutterH, sw}, "shutters", id + "/shutter-left", 0.18f);
            w.box(Op::Add, shutterRole, {xSh, bottom + 0.5f * shutterH, zr},
                  {0.045f, shutterH, sw}, "shutters", id + "/shutter-right", 0.18f);
            if (opening.latticeShutters) {
                for (int i = 0; i < 3; ++i) {
                    const float yy = bottom + shutterH * (0.25f + 0.25f * static_cast<float>(i));
                    w.box(Op::Add, shutterRole,
                          {xSh + outward * 0.035f, yy, zl},
                          {0.025f, 0.035f, sw * 0.92f}, "shutters",
                          id + "/lattice-left-" + twoDigits(i), 0.16f);
                    w.box(Op::Add, shutterRole,
                          {xSh + outward * 0.035f, yy, zr},
                          {0.025f, 0.035f, sw * 0.92f}, "shutters",
                          id + "/lattice-right-" + twoDigits(i), 0.16f);
                }
            }
        }
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addOpeningDetailsEx(
    ArchitecturalPlan& plan, const ResidentialOpening& opening,
    const ArchitecturalStyleProfile& profile) {
    return addOpeningDetailsEx(plan, opening, profile, OpeningParams{});
}

ArchitecturalComponents::Emission ArchitecturalComponents::addOpeningAssembly(
    ArchitecturalPlan& plan, const ResidentialOpening& opening,
    const ArchitecturalStyleProfile& profile, const OpeningParams& params) {
    const size_t start = plan.primitives.size();
    const Emission cut = addOpeningCut(plan, opening, profile.componentStyle);
    const Emission details = addOpeningDetailsEx(plan, opening, profile, params);
    Emission result;
    result.firstIndex = start;
    result.primitiveCount = static_cast<int>(plan.primitives.size() - start);
    result.warningCount = cut.warningCount + details.warningCount;
    return result;
}

ArchitecturalComponents::Emission ArchitecturalComponents::addOpeningAssembly(
    ArchitecturalPlan& plan, const ResidentialOpening& opening,
    const ArchitecturalStyleProfile& profile) {
    return addOpeningAssembly(plan, opening, profile, OpeningParams{});
}

ArchitecturalComponents::Emission ArchitecturalComponents::addArch(
    ArchitecturalPlan& plan, const ArchParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.width) ||
        !isFinite(params.height) || !isFinite(params.depth) ||
        !isFinite(params.springHeight) || !isFinite(params.rise) ||
        !isFinite(params.ringThickness) || !isFinite(params.ringProjection) ||
        params.width <= 0.0f || params.depth <= 0.0f || params.ringThickness <= 0.0f ||
        params.ringProjection < 0.0f || params.ringLayers < 0 ||
        params.ringLayers > 4 || params.voussoirs < 0) {
        w.warn(id, "invalid arch dimensions or parameters");
        return w.finish();
    }
    ArcInfo arc;
    std::string error;
    if (!computeArc(params.kind, params.width, params.height, params.springHeight,
                    params.rise, arc, error)) {
        w.warn(id, "invalid arch parameters: " + error);
        return w.finish();
    }
    const std::string cutLabel =
        params.cutLabel.empty() ? id + "/cut" : params.cutLabel;
    if (params.cutOpening) emitArchCut(w, params, arc, cutLabel);
    if (params.kind == Kind::Flat) {
        if (params.ring) emitFlatArchTrim(w, params, arc);
    } else {
        ArchParams effective = params;
        if (params.archivolt && effective.ringLayers < 2) effective.ringLayers = 2;
        emitArchDecoration(w, effective, arc);
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addPortal(
    ArchitecturalPlan& plan, const PortalParams& params) {
    const size_t start = plan.primitives.size();
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.width) ||
        !isFinite(params.height) || !isFinite(params.wallThickness) ||
        !isFinite(params.stepDepth) || params.width <= 0.3f ||
        params.height <= 0.6f || params.wallThickness <= 0.05f ||
        params.steps < 0 || (params.steps > 0 && params.stepDepth <= 0.05f)) {
        w.warn(id, "invalid portal dimensions or steps");
        return w.finish();
    }
    ArcInfo arc;
    std::string error;
    if (!computeArc(params.style.arch, params.width, params.height, 0.0f, 0.0f,
                    arc, error)) {
        w.warn(id, "invalid portal arch: " + error);
        return w.finish();
    }
    const float outward = params.westFacing ? -1.0f : 1.0f; // -Z for west facade
    if (params.addOpeningRecord) {
        ResidentialOpening op;
        op.id = params.cutLabel;
        op.kind = ResidentialOpening::Kind::Door;
        op.wall = params.westFacing ? ResidentialOpening::WallSide::North
                                    : ResidentialOpening::WallSide::South;
        op.center = params.center;
        op.width = params.width;
        op.height = params.height;
        op.wallThickness = params.wallThickness;
        op.arched = params.style.arch != Kind::Flat;
        op.floorIndex = 0;
        op.sillHeight = 0.0f;
        plan.openings.push_back(op);
    }
    ArchParams ap;
    ap.center = params.center;
    ap.width = params.width;
    ap.height = params.height;
    ap.depth = params.wallThickness;
    ap.alongX = true;
    ap.kind = params.style.arch;
    ap.wallRole = ArchitecturalMaterialRole::StoneWall;
    ap.trimRole = params.trimRole;
    ap.cutOpening = false; // emitted first below for exact ordering
    ap.ring = params.style.arch != Kind::Flat;
    ap.ringThickness = std::clamp(0.12f * params.width, 0.16f, 0.32f);
    ap.ringProjection = 0.06f;
    ap.keystone = true;
    ap.imposts = true;
    ap.archivolt = params.style.cornice != ArchitecturalComponentStyle::CorniceStyle::Plain;
    ap.id = id;
    ap.group = params.group;
    ap.cutLabel = params.cutLabel;
    ap.tile = 0.2f;
    if (params.style.arch == Kind::Flat) ap.ring = false;
    // Cut first, then decorative arch and portal assembly (so later adds are
    // never subtracted by the cut).
    emitArchCut(w, ap, arc, params.cutLabel);
    if (ap.ring) emitArchDecoration(w, ap, arc);
    const float spring = arc.springHeight;
    const float jambW = std::clamp(0.10f * params.width, 0.18f, 0.36f);
    const float jambDepth = params.wallThickness + 0.18f;
    const float jambH = params.style.arch == Kind::Flat ? params.height : spring;
    const float jambSide = 0.5f * params.width + 0.5f * jambW;
    w.box(Op::Add, params.trimRole,
          {params.center.x - jambSide, params.center.y + 0.5f * jambH, params.center.z},
          {jambW, jambH, jambDepth}, params.group, id + "/jamb-left", 0.2f);
    w.box(Op::Add, params.trimRole,
          {params.center.x + jambSide, params.center.y + 0.5f * jambH, params.center.z},
          {jambW, jambH, jambDepth}, params.group, id + "/jamb-right", 0.2f);
    if (params.style.arch == Kind::Flat) {
        w.box(Op::Add, params.trimRole,
              {params.center.x, params.center.y + params.height + 0.5f * jambW,
               params.center.z},
              {params.width + 2.0f * jambW + 0.1f, jambW * 1.15f, jambDepth + 0.04f},
              params.group, id + "/lintel", 0.2f);
    }
    if (params.tympanum) {
        if (params.style.arch == Kind::Flat) {
            w.box(Op::Add, params.trimRole,
                  {params.center.x, params.center.y + params.height + 0.55f,
                   params.center.z + outward * 0.06f},
                  {params.width * 0.86f, 0.50f, 0.18f}, params.group,
                  id + "/tympanum", 0.18f);
        } else {
            w.box(Op::Add, params.trimRole,
                  {params.center.x, params.center.y + spring + 0.45f * arc.rise,
                   params.center.z + outward * 0.02f},
                  {params.width * 0.82f, std::max(0.18f, 0.82f * arc.rise),
                   params.wallThickness * 0.45f},
                  params.group, id + "/tympanum", 0.18f);
        }
    }
    if (params.withDoor) {
        const float doorTop = params.style.arch == Kind::Flat ? params.height : spring;
        const float leafH = std::max(0.4f, doorTop - 0.08f);
        const float leafBottom = params.center.y + 0.02f;
        const float leafWAvail = std::max(0.3f, params.width - 0.14f);
        const float leafZ = params.center.z + outward * (params.wallThickness * 0.12f);
        const float leafT = 0.09f;
        if (params.doubleDoor && params.width >= 1.05f) {
            const float lw = 0.5f * (leafWAvail - 0.04f);
            const float lx = params.center.x - 0.5f * lw - 0.02f;
            const float rx = params.center.x + 0.5f * lw + 0.02f;
            w.box(Op::Add, params.timberRole,
                  {lx, leafBottom + 0.5f * leafH, leafZ},
                  {lw, leafH, leafT}, "doors", id + "/door-leaf-left", 0.18f);
            w.box(Op::Add, params.timberRole,
                  {rx, leafBottom + 0.5f * leafH, leafZ},
                  {lw, leafH, leafT}, "doors", id + "/door-leaf-right", 0.18f);
            w.box(Op::Add, params.timberRole,
                  {params.center.x, leafBottom + 0.5f * leafH,
                   leafZ + outward * (0.5f * leafT + 0.015f)},
                  {0.05f, leafH, 0.04f}, "doors", id + "/astragal", 0.16f);
            if (params.ornament) {
                for (int i = 0; i < 3; ++i) {
                    const float y = leafBottom + leafH * (0.2f + 0.3f * static_cast<float>(i));
                    for (int side = 0; side < 2; ++side) {
                        const float c = side == 0 ? lx : rx;
                        const std::string suffix = side == 0 ? "left" : "right";
                        w.box(Op::Add, params.timberRole,
                              {c, y, leafZ + outward * (0.5f * leafT + 0.015f)},
                              {lw * 0.88f, 0.06f, 0.035f}, "doors",
                              id + "/door-panel-" + suffix + "-" + twoDigits(i), 0.16f);
                    }
                }
            }
        } else {
            w.box(Op::Add, params.timberRole,
                  {params.center.x, leafBottom + 0.5f * leafH, leafZ},
                  {leafWAvail, leafH, leafT}, "doors", id + "/door-leaf", 0.18f);
        }
    }
    for (int i = 0; i < params.steps; ++i) {
        const float topY = params.center.y - 0.16f * static_cast<float>(i);
        const float depth = params.stepDepth;
        const float outwardDistance =
            params.wallThickness * 0.5f + depth * (static_cast<float>(i) + 0.5f);
        w.box(Op::Add, params.stepRole,
              {params.center.x, topY - 0.08f, params.center.z + outward * outwardDistance},
              {params.width + 1.0f, 0.16f, depth}, "steps",
              id + "/step-" + twoDigits(i), 0.25f);
    }
    if (params.ornament && params.ornamentDensity > 0.05f) {
        OrnamentParams op;
        op.kind = OrnamentParams::Kind::PortalOrnament;
        op.center = {params.center.x, params.center.y + params.height + 0.30f,
                     params.center.z};
        op.length = params.width + 0.7f;
        op.height = std::max(0.35f, 0.35f + 0.5f * params.ornamentDensity);
        op.depth = 0.16f;
        op.alongX = true;
        op.primaryRole = params.trimRole;
        op.secondaryRole = params.trimRole;
        op.motifs = 0;
        op.density = params.ornamentDensity;
        op.id = id + "/portal-ornament";
        op.group = params.group;
        op.tile = 0.18f;
        const Emission ornament = addOrnament(plan, op);
        w.emission.warningCount += ornament.warningCount;
    }
    Emission result = w.finish();
    // primitiveCount covers the whole portal from `start` (including those
    // emitted through nested public calls).
    result.firstIndex = start;
    result.primitiveCount = static_cast<int>(plan.primitives.size() - start);
    return result;
}

ArchitecturalComponents::Emission ArchitecturalComponents::addColumn(
    ArchitecturalPlan& plan, const ColumnParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    const float depth = params.depth > 0.0f ? params.depth : params.diameter;
    if (!isFinite(params.base) || !isFinite(params.height) ||
        !isFinite(params.diameter) || !isFinite(params.depth) ||
        params.height <= 0.2f || params.diameter <= 0.03f || depth <= 0.03f) {
        w.warn(id, "invalid column base/height/diameter");
        return w.finish();
    }
    float baseFrac = 0.24f;
    float capFrac = 0.28f;
    switch (params.order) {
        case Order::None: baseFrac = 0.22f; capFrac = 0.22f; break;
        case Order::Tuscan: baseFrac = 0.28f; capFrac = 0.28f; break;
        case Order::Doric: baseFrac = 0.26f; capFrac = 0.30f; break;
        case Order::Ionic: baseFrac = 0.30f; capFrac = 0.38f; break;
        case Order::Corinthian: baseFrac = 0.32f; capFrac = 0.52f; break;
        case Order::Composite: baseFrac = 0.32f; capFrac = 0.56f; break;
        case Order::Romanesque: baseFrac = 0.30f; capFrac = 0.42f; break;
        case Order::Gothic: baseFrac = 0.20f; capFrac = 0.32f; break;
        case Order::Manueline: baseFrac = 0.26f; capFrac = 0.44f; break;
        case Order::Baroque: baseFrac = 0.28f; capFrac = 0.46f; break;
        case Order::Islamic: baseFrac = 0.24f; capFrac = 0.38f; break;
        case Order::TimberFrame: baseFrac = 0.10f; capFrac = 0.12f; break;
    }
    float baseH = params.baseHeight > 0.0f ? params.baseHeight
                                           : std::max(0.06f, params.diameter * baseFrac);
    float capH = params.capitalHeight > 0.0f ? params.capitalHeight
                                             : std::max(0.06f, params.diameter * capFrac);
    if (baseH + capH >= params.height - 0.05f) {
        w.warn(id, "column height too small for base and capital proportions");
        return w.finish();
    }
    const float shaftH = params.height - baseH - capH;
    const float baseY = params.base.y;
    const bool square = params.square || params.order == Order::TimberFrame;
    const float halfD = 0.5f * params.diameter;
    const float halfDepth = 0.5f * depth;
    // Base.
    const float plinthH = baseH * (params.order == Order::TimberFrame ? 1.0f : 0.48f);
    w.box(Op::Add, params.baseRole,
          {params.base.x, baseY + 0.5f * plinthH, params.base.z},
          {params.diameter * 1.42f, plinthH, depth * 1.42f}, params.group,
          id + "/base/plinth", params.tile);
    if (plinthH < baseH - 1.0e-4f) {
        const float mouldH = baseH - plinthH;
        if (square) {
            w.box(Op::Add, params.baseRole,
                  {params.base.x, baseY + plinthH + 0.5f * mouldH, params.base.z},
                  {params.diameter * 1.22f, mouldH, depth * 1.22f}, params.group,
                  id + "/base/moulding", params.tile);
        } else {
            w.cylinder(Op::Add, params.baseRole,
                       {params.base.x, baseY + plinthH + 0.5f * mouldH, params.base.z},
                       params.diameter * 1.20f, mouldH, params.group,
                       id + "/base/moulding", params.tile);
        }
    }
    // Shaft.
    const float shaftCenterY = baseY + baseH + 0.5f * shaftH;
    if (square) {
        w.box(Op::Add, params.shaftRole, {params.base.x, shaftCenterY, params.base.z},
              {params.diameter, shaftH, depth}, params.group, id + "/shaft",
              params.tile);
    } else {
        w.cylinder(Op::Add, params.shaftRole,
                   {params.base.x, shaftCenterY, params.base.z}, params.diameter,
                   shaftH, params.group, id + "/shaft", params.tile);
    }
    // Order-specific shaft details.
    if (params.order == Order::Manueline && !square) {
        for (int i = 0; i < 3; ++i) {
            const float y = baseY + baseH + shaftH * (0.25f + 0.25f * static_cast<float>(i));
            w.cylinder(Op::Add, params.capitalRole,
                       {params.base.x, y, params.base.z}, params.diameter * 1.10f,
                       std::min(0.08f, shaftH * 0.08f), params.group,
                       id + "/shaft/rope-ring-" + twoDigits(i), params.tile);
        }
    } else if (params.order == Order::Gothic && !square) {
        for (int i = 0; i < 2; ++i) {
            const float sign = i == 0 ? -1.0f : 1.0f;
            const float r = 0.32f * params.diameter;
            w.cylinder(Op::Add, params.shaftRole,
                       {params.base.x + sign * params.diameter * 0.42f, shaftCenterY,
                        params.base.z + params.diameter * 0.28f},
                       r * 2.0f, shaftH * 0.94f, params.group,
                       id + "/shaft/colonnette-" + twoDigits(i), params.tile);
        }
    } else if (params.order == Order::Baroque && !square) {
        for (int i = 0; i < 2; ++i) {
            const float y = baseY + baseH + shaftH * (0.33f + 0.34f * static_cast<float>(i));
            w.cylinder(Op::Add, params.capitalRole,
                       {params.base.x, y, params.base.z}, params.diameter * 1.08f,
                       0.07f, params.group, id + "/shaft/band-" + twoDigits(i),
                       params.tile);
        }
    }
    // Capital stack from yCapBottom to baseY + height.
    const float capBottom = baseY + baseH + shaftH;
    const auto boxCap = [&](Role role, float cx, float y, float width, float h, float d,
                            const std::string& label) {
        w.box(Op::Add, role, {cx, y, params.base.z}, {width, h, d}, params.group,
              id + "/capital/" + label, params.tile);
    };
    const auto roundCap = [&](Role role, float y, float h, float diameter,
                              const std::string& label) {
        w.cylinder(Op::Add, role, {params.base.x, y, params.base.z}, diameter, h,
                   params.group, id + "/capital/" + label, params.tile);
    };
    switch (params.order) {
        case Order::Ionic: {
            const float echH = capH * 0.45f;
            boxCap(params.capitalRole, params.base.x, capBottom + 0.5f * echH,
                   params.diameter * 1.06f, echH, depth * 1.06f, "echinus");
            const float abH = capH * 0.30f;
            boxCap(params.capitalRole, params.base.x,
                   capBottom + capH - 0.5f * abH, params.diameter * 1.42f, abH,
                   depth * 1.42f, "abacus");
            for (int side = 0; side < 2; ++side) {
                const float sign = side == 0 ? -1.0f : 1.0f;
                w.cylinder(Op::Add, params.capitalRole,
                           {params.base.x + sign * params.diameter * 0.56f,
                            capBottom + echH + 0.25f * (capH - echH), params.base.z},
                           params.diameter * 0.34f, std::max(0.08f, capH * 0.46f),
                           params.group,
                           id + "/capital/volute-" + (side == 0 ? "left" : "right"),
                           params.tile);
            }
            break;
        }
        case Order::Corinthian:
        case Order::Composite: {
            const bool composite = params.order == Order::Composite;
            const float tier1H = capH * 0.30f;
            const float tier2H = capH * 0.32f;
            const float abH = capH * 0.28f;
            boxCap(params.capitalRole, params.base.x, capBottom + 0.5f * tier1H,
                   params.diameter * 1.04f, tier1H, depth * 1.04f, "tier-1");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + tier1H + 0.5f * tier2H,
                   params.diameter * (composite ? 1.24f : 1.18f), tier2H,
                   depth * (composite ? 1.24f : 1.18f), "tier-2");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + tier1H + tier2H + 0.5f * abH,
                   params.diameter * 1.50f, abH, depth * 1.50f, "abacus");
            for (int i = 0; i < 4; ++i) {
                const float sx = (i & 1) ? 1.0f : -1.0f;
                const float sz = (i & 2) ? 1.0f : -1.0f;
                w.cylinder(Op::Add, params.capitalRole,
                           {params.base.x + sx * params.diameter * 0.44f,
                            capBottom + tier1H + 0.5f * tier2H,
                            params.base.z + sz * depth * 0.44f},
                           params.diameter * 0.22f, tier2H * 0.75f, params.group,
                           id + "/capital/leaf-" + twoDigits(i), params.tile);
            }
            break;
        }
        case Order::Romanesque: {
            const float cushionH = capH * 0.55f;
            boxCap(params.capitalRole, params.base.x, capBottom + 0.5f * cushionH,
                   params.diameter * 1.28f, cushionH, depth * 1.28f, "cushion");
            const float abH = capH * 0.30f;
            boxCap(params.capitalRole, params.base.x,
                   capBottom + cushionH + 0.5f * abH, params.diameter * 1.48f,
                   abH, depth * 1.48f, "abacus");
            break;
        }
        case Order::Gothic: {
            const float ringH = capH * 0.28f;
            if (square) {
                boxCap(params.capitalRole, params.base.x, capBottom + 0.5f * ringH,
                       params.diameter * 1.12f, ringH, depth * 1.12f, "ring");
            } else {
                roundCap(params.capitalRole, capBottom + 0.5f * ringH, ringH,
                         params.diameter * 1.18f, "ring");
            }
            const float folH = capH * 0.40f;
            boxCap(params.capitalRole, params.base.x, capBottom + ringH + 0.5f * folH,
                   params.diameter * 1.26f, folH, depth * 1.26f, "foliate");
            const float abH = capH * 0.26f;
            boxCap(params.capitalRole, params.base.x,
                   capBottom + capH - 0.5f * abH, params.diameter * 1.44f, abH,
                   depth * 1.44f, "abacus");
            break;
        }
        case Order::Manueline:
        case Order::Baroque: {
            const float t1 = capH * 0.32f;
            const float t2 = capH * 0.34f;
            const float abH = capH * 0.28f;
            boxCap(params.capitalRole, params.base.x, capBottom + 0.5f * t1,
                   params.diameter * 1.08f, t1, depth * 1.08f, "tier-1");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + t1 + 0.5f * t2,
                   params.diameter * (params.order == Order::Baroque ? 1.30f : 1.22f),
                   t2, depth * (params.order == Order::Baroque ? 1.30f : 1.22f),
                   "tier-2");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + capH - 0.5f * abH, params.diameter * 1.52f, abH,
                   depth * 1.52f, "abacus");
            for (int i = 0; i < 4; ++i) {
                const float sx = (i & 1) ? 1.0f : -1.0f;
                const float sz = (i & 2) ? 1.0f : -1.0f;
                w.box(Op::Add, params.capitalRole,
                      {params.base.x + sx * params.diameter * 0.50f,
                       capBottom + t1 + 0.5f * t2,
                       params.base.z + sz * depth * 0.50f},
                      {params.diameter * 0.24f, t2 * 0.8f, depth * 0.24f},
                      params.group, id + "/capital/scroll-" + twoDigits(i),
                      params.tile);
            }
            break;
        }
        case Order::Islamic: {
            const float t1 = capH * 0.26f;
            const float t2 = capH * 0.26f;
            const float t3 = capH * 0.26f;
            const float abH = capH * 0.22f;
            boxCap(params.capitalRole, params.base.x, capBottom + 0.5f * t1,
                   params.diameter * 1.06f, t1, depth * 1.06f, "tier-1");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + t1 + 0.5f * t2, params.diameter * 1.18f, t2,
                   depth * 1.18f, "tier-2");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + t1 + t2 + 0.5f * t3, params.diameter * 1.32f, t3,
                   depth * 1.32f, "tier-3");
            boxCap(params.capitalRole, params.base.x,
                   capBottom + capH - 0.5f * abH, params.diameter * 1.46f, abH,
                   depth * 1.46f, "abacus");
            break;
        }
        case Order::TimberFrame:
        case Order::None: {
            boxCap(params.capitalRole, params.base.x,
                   capBottom + 0.5f * capH, params.diameter * 1.14f, capH,
                   depth * 1.14f, "abacus");
            break;
        }
        case Order::Tuscan:
        case Order::Doric:
        default: {
            const float echH = capH * 0.52f;
            if (square) {
                boxCap(params.capitalRole, params.base.x,
                       capBottom + 0.5f * echH, params.diameter * 1.12f, echH,
                       depth * 1.12f, "echinus");
            } else {
                roundCap(params.capitalRole, capBottom + 0.5f * echH, echH,
                         params.diameter * 1.10f, "echinus");
            }
            const float abH = capH - echH;
            boxCap(params.capitalRole, params.base.x,
                   capBottom + echH + 0.5f * abH, params.diameter * 1.45f, abH,
                   depth * 1.45f, "abacus");
            break;
        }
    }
    (void)halfD;
    (void)halfDepth;
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addPilaster(
    ArchitecturalPlan& plan, const ColumnParams& params) {
    ColumnParams cp = params;
    cp.square = true;
    if (cp.depth <= 0.0f) cp.depth = cp.diameter * 0.62f;
    if (cp.group == "columns") cp.group = "pilasters";
    return addColumn(plan, cp);
}

ArchitecturalComponents::Emission ArchitecturalComponents::addPier(
    ArchitecturalPlan& plan, const ColumnParams& params) {
    ColumnParams cp = params;
    cp.square = true;
    if (cp.depth <= 0.0f) cp.depth = cp.diameter;
    if (cp.group == "columns") cp.group = "piers";
    if (cp.order == Order::None) cp.order = Order::Tuscan;
    return addColumn(plan, cp);
}

ArchitecturalComponents::Emission ArchitecturalComponents::addArcade(
    ArchitecturalPlan& plan, const ArcadeParams& params) {
    const size_t start = plan.primitives.size();
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.start) || !isFinite(params.end) ||
        !isFinite(params.columnHeight) || !isFinite(params.columnDiameter) ||
        !isFinite(params.depth) || !isFinite(params.entablatureHeight)) {
        w.warn(id, "non-finite arcade parameters");
        return w.finish();
    }
    const glm::vec3 delta = params.end - params.start;
    const float dx = delta.x;
    const float dz = delta.z;
    if (std::abs(delta.y) > 0.02f) {
        w.warn(id, "arcade must be horizontal (start.y == end.y)");
        return w.finish();
    }
    const bool alongX = std::abs(dz) <= 1.0e-4f && std::abs(dx) > 1.0e-4f;
    const bool alongZ = std::abs(dx) <= 1.0e-4f && std::abs(dz) > 1.0e-4f;
    if (!alongX && !alongZ) {
        w.warn(id, "arcade must be axis-aligned along X or Z");
        return w.finish();
    }
    const float length = alongX ? std::abs(dx) : std::abs(dz);
    if (params.bays < 1 || params.bays > 64 || length <= 0.1f ||
        params.columnHeight <= 0.3f || params.columnDiameter <= 0.05f ||
        params.depth <= 0.05f || params.entablatureHeight < 0.0f) {
        w.warn(id, "invalid arcade bays/height/diameter/depth");
        return w.finish();
    }
    const float sign = alongX ? (dx > 0.0f ? 1.0f : -1.0f)
                              : (dz > 0.0f ? 1.0f : -1.0f);
    const float spacing = length / static_cast<float>(params.bays);
    if (spacing <= params.columnDiameter * 0.6f) {
        w.warn(id, "arcade bay spacing smaller than column diameter");
        return w.finish();
    }
    const glm::vec3 step = alongX ? glm::vec3(sign * spacing, 0.0f, 0.0f)
                                  : glm::vec3(0.0f, 0.0f, sign * spacing);
    for (int i = 0; i <= params.bays; ++i) {
        ColumnParams cp;
        cp.base = params.start + step * static_cast<float>(i);
        cp.height = params.columnHeight;
        cp.diameter = params.columnDiameter;
        cp.depth = params.columnDiameter;
        cp.order = params.columnOrder;
        cp.shaftRole = params.columnRole;
        cp.baseRole = params.columnRole;
        cp.capitalRole = params.capitalRole;
        cp.id = id + "/bay-" + twoDigits(i) + "/column";
        cp.group = "columns";
        cp.tile = params.tile;
        const Emission column = addColumn(plan, cp);
        w.emission.warningCount += column.warningCount;
    }
    const float clearSpan = std::max(0.2f, spacing - 0.94f * params.columnDiameter);
    const float rise = autoRiseFor(params.archKind, clearSpan);
    for (int i = 0; i < params.bays; ++i) {
        const glm::vec3 a = params.start + step * static_cast<float>(i);
        const glm::vec3 b = params.start + step * static_cast<float>(i + 1);
        const glm::vec3 mid = 0.5f * (a + b);
        ArchParams ap;
        ap.center = {mid.x, params.start.y, mid.z};
        ap.width = clearSpan;
        ap.height = params.columnHeight + rise;
        ap.springHeight = params.columnHeight;
        ap.rise = rise;
        ap.depth = params.depth;
        ap.alongX = alongX;
        ap.kind = params.archKind;
        ap.trimRole = params.archRole;
        ap.cutOpening = false;
        ap.ring = true;
        ap.ringThickness = std::clamp(0.45f * params.columnDiameter, 0.12f, 0.30f);
        ap.ringProjection = 0.04f;
        ap.keystone = false;
        ap.imposts = true;
        ap.archivolt = false;
        ap.id = id + "/bay-" + twoDigits(i + 1) + "/arch";
        ap.group = params.archGroup;
        ap.tile = params.tile;
        const Emission arch = addArch(plan, ap);
        w.emission.warningCount += arch.warningCount;
    }
    if (params.entablature && params.entablatureHeight > 0.02f) {
        const float apex = params.start.y + params.columnHeight + rise +
                           std::clamp(0.45f * params.columnDiameter, 0.12f, 0.30f);
        const glm::vec3 mid = 0.5f * (params.start + params.end);
        const float entabLength = length + params.columnDiameter;
        const float entabDepth = params.depth + 0.14f;
        w.box(Op::Add, params.entablatureRole,
              {mid.x, apex + 0.5f * params.entablatureHeight, mid.z},
              alongX ? glm::vec3(entabLength, params.entablatureHeight, entabDepth)
                     : glm::vec3(entabDepth, params.entablatureHeight, entabLength),
              "arcade-trim", id + "/entablature", params.tile);
    }
    Emission result = w.finish();
    result.firstIndex = start;
    result.primitiveCount = static_cast<int>(plan.primitives.size() - start);
    return result;
}

ArchitecturalComponents::Emission ArchitecturalComponents::addRoofAssembly(
    ArchitecturalPlan& plan, const RoofParams& params, float* outRise) {
    Writer w(plan);
    if (outRise) *outRise = 0.0f;
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.span) || !isFinite(params.length) ||
        !isFinite(params.pitchDeg) || !isFinite(params.eaveOverhang) ||
        !isFinite(params.parapetHeight) || !isFinite(params.parapetThickness) ||
        !isFinite(params.crossWingLength) || !isFinite(params.crossWingSpan) ||
        !isFinite(params.crossWingOffset) || !isFinite(params.transitionOverlap)) {
        w.warn(id, "non-finite roof parameters");
        return w.finish();
    }
    if (params.span <= 0.1f || params.length <= 0.1f || params.eaveOverhang < 0.0f ||
        params.transitionOverlap < 0.0f) {
        w.warn(id, "invalid roof span/length/overhang");
        return w.finish();
    }
    const auto form = params.form;
    const bool flat = form == ArchitecturalStyleProfile::RoofForm::FlatTerrace;
    if (!flat && (params.pitchDeg < 5.0f || params.pitchDeg > 80.0f)) {
        w.warn(id, "roof pitch must be between 5 and 80 degrees");
        return w.finish();
    }
    const float cx = params.center.x;
    const float cz = params.center.z;
    const float wallTop = params.center.y;
    float rise = 0.0f;
    if (flat) {
        if (params.parapetHeight <= 0.0f || params.parapetThickness <= 0.0f ||
            params.parapetThickness > 0.5f * params.span ||
            params.parapetThickness > 0.5f * params.length) {
            w.warn(id, "invalid flat-roof parapet height/thickness");
            return w.finish();
        }
        const Role slabRole = params.wallRole == ArchitecturalMaterialRole::ModernConcrete
                                  ? ArchitecturalMaterialRole::ModernConcrete
                                  : params.trimRole;
        w.box(Op::Add, slabRole, {cx, wallTop + 0.12f, cz},
              {params.length + 0.35f, 0.24f, params.span + 0.35f}, params.group,
              id + "/flat-roof-slab", params.tile);
        w.box(Op::Add, params.terraceRole, {cx, wallTop + 0.26f, cz},
              {params.length - 0.1f, 0.06f, params.span - 0.1f}, params.group,
              id + "/roof-terrace-paving", params.tile);
        const float ph = params.parapetHeight;
        const float pt = params.parapetThickness;
        const float py = wallTop + 0.27f + 0.5f * ph;
        w.box(Op::Add, params.wallRole,
              {cx, py, cz + 0.5f * params.span - 0.5f * pt},
              {params.length + 0.3f, ph, pt}, params.group,
              id + "/parapet-south", std::min(params.tile, 0.25f));
        w.box(Op::Add, params.wallRole,
              {cx, py, cz - 0.5f * params.span + 0.5f * pt},
              {params.length + 0.3f, ph, pt}, params.group,
              id + "/parapet-north", std::min(params.tile, 0.25f));
        w.box(Op::Add, params.wallRole,
              {cx - 0.5f * params.length + 0.5f * pt, py, cz},
              {pt, ph, params.span + 0.3f}, params.group,
              id + "/parapet-west", std::min(params.tile, 0.25f));
        w.box(Op::Add, params.wallRole,
              {cx + 0.5f * params.length - 0.5f * pt, py, cz},
              {pt, ph, params.span + 0.3f}, params.group,
              id + "/parapet-east", std::min(params.tile, 0.25f));
        const float cy = wallTop + 0.27f + ph + 0.06f;
        w.box(Op::Add, params.roofRole,
              {cx, cy, cz + 0.5f * params.span - 0.5f * pt},
              {params.length + 0.5f, 0.12f, pt + 0.12f}, params.group,
              id + "/coping-south", 0.25f);
        w.box(Op::Add, params.roofRole,
              {cx, cy, cz - 0.5f * params.span + 0.5f * pt},
              {params.length + 0.5f, 0.12f, pt + 0.12f}, params.group,
              id + "/coping-north", 0.25f);
        w.box(Op::Add, params.roofRole,
              {cx - 0.5f * params.length + 0.5f * pt, cy, cz},
              {pt + 0.12f, 0.12f, params.span + 0.5f}, params.group,
              id + "/coping-west", 0.25f);
        w.box(Op::Add, params.roofRole,
              {cx + 0.5f * params.length - 0.5f * pt, cy, cz},
              {pt + 0.12f, 0.12f, params.span + 0.5f}, params.group,
              id + "/coping-east", 0.25f);
        rise = 0.4f;
        if (outRise) *outRise = rise;
        return w.finish();
    }
    const float pitchTan = std::tan(glm::radians(params.pitchDeg));
    if (form == ArchitecturalStyleProfile::RoofForm::Hip) {
        rise = std::max(0.4f, pitchTan * 0.5f * std::min(params.span, params.length));
        const float hw = params.length + 2.0f * params.eaveOverhang;
        const float hd = params.span + 2.0f * params.eaveOverhang;
        w.pyramid(Op::Add, params.roofRole, {cx, wallTop, cz},
                  {hw, rise, hd}, params.group, id + "/hip-roof", params.tile);
        w.box(Op::Add, params.trimRole, {cx, wallTop + 0.06f, cz},
              {hw + 0.12f, 0.12f, hd + 0.12f}, params.group,
              id + "/eave-cornice", params.tile);
        if (params.ridgeCap) {
            w.box(Op::Add, params.trimRole, {cx, wallTop + rise + 0.04f, cz},
                  {0.26f, 0.09f, 0.26f}, params.group, id + "/hip-apex-cap",
                  0.22f);
        }
        if (outRise) *outRise = rise;
        return w.finish();
    }
    // Gable, steep thatch, cross-gable and gable-with-wing share the same
    // exact wall-top gable prism; cross-gable adds a real perpendicular wing.
    const float spanWithEave = params.span + 2.0f * params.eaveOverhang;
    rise = 0.5f * spanWithEave * pitchTan;
    if (!isFinite(rise) || rise <= 0.05f) {
        w.warn(id, "roof rise is not finite/positive");
        return w.finish();
    }
    const std::string roofLabel =
        form == ArchitecturalStyleProfile::RoofForm::SteepThatch
            ? id + "/thatched-roof"
            : id + "/gable-roof";
    const glm::vec3 prismSize(params.length + 2.0f * params.eaveOverhang, rise,
                              spanWithEave);
    const glm::vec3 prismCenter(cx, wallTop + 0.5f * rise, cz);
    if (params.ridgeAlongX) {
        w.prism(Op::Add, params.roofRole, prismCenter, prismSize, params.group,
                roofLabel, params.tile);
    } else {
        w.prism(Op::Add, params.roofRole, prismCenter, prismSize, params.group,
                roofLabel, params.tile, {90.0f, 0.0f, 0.0f});
    }
    if (params.eaveFascia) {
        const glm::vec3 fasciaSize = params.ridgeAlongX
            ? glm::vec3(params.length + 2.0f * params.eaveOverhang + 0.1f, 0.1f,
                        spanWithEave + 0.1f)
            : glm::vec3(spanWithEave + 0.1f, 0.1f,
                        params.length + 2.0f * params.eaveOverhang + 0.1f);
        w.box(Op::Add, params.trimRole, {cx, wallTop + 0.05f, cz}, fasciaSize,
              params.group, id + "/eave-fascia", params.tile);
    }
    if (params.ridgeCap) {
        const glm::vec3 ridgeSize = params.ridgeAlongX
            ? glm::vec3(params.length + 2.0f * params.eaveOverhang + 0.05f, 0.12f,
                        0.22f)
            : glm::vec3(0.22f, 0.12f,
                        params.length + 2.0f * params.eaveOverhang + 0.05f);
        w.box(Op::Add, params.roofRole, {cx, wallTop + rise + 0.05f, cz},
              ridgeSize, params.group, id + "/ridge-cap", std::min(params.tile, 0.24f));
    }
    if (params.gableVerge) {
        const float halfSpan = 0.5f * spanWithEave;
        const float slopeLen = std::sqrt(halfSpan * halfSpan + rise * rise);
        const float alpha = glm::degrees(std::atan2(rise, halfSpan));
        const float midY = wallTop + 0.5f * rise;
        const float midH = 0.5f * halfSpan;
        if (params.ridgeAlongX) {
            const float xEnd = 0.5f * params.length + params.eaveOverhang + 0.03f;
            for (int ix = 0; ix < 2; ++ix) {
                const float xs = ix == 0 ? -1.0f : 1.0f;
                for (int iz = 0; iz < 2; ++iz) {
                    const float zs = iz == 0 ? -1.0f : 1.0f;
                    w.box(Op::Add, params.trimRole,
                          {cx + xs * xEnd, midY, cz + zs * midH},
                          {0.12f, 0.14f, slopeLen}, params.group,
                          id + "/gable-verge-" + (xs < 0 ? "xneg" : "xpos") + "-" +
                              (zs < 0 ? "zneg" : "zpos"),
                          0.22f, {0.0f, zs * alpha, 0.0f});
                }
            }
        } else {
            const float zEnd = 0.5f * params.length + params.eaveOverhang + 0.03f;
            for (int iz = 0; iz < 2; ++iz) {
                const float zs = iz == 0 ? -1.0f : 1.0f;
                for (int ix = 0; ix < 2; ++ix) {
                    const float xs = ix == 0 ? -1.0f : 1.0f;
                    w.box(Op::Add, params.trimRole,
                          {cx + xs * midH, midY, cz + zs * zEnd},
                          {slopeLen, 0.14f, 0.12f}, params.group,
                          id + "/gable-verge-" + (zs < 0 ? "zneg" : "zpos") + "-" +
                              (xs < 0 ? "xneg" : "xpos"),
                          0.22f, {0.0f, 0.0f, -xs * alpha});
                }
            }
        }
    }
    const bool wantCross = params.crossGable ||
                           (form == ArchitecturalStyleProfile::RoofForm::CrossGable &&
                            params.length > 8.0f);
    if (wantCross) {
        const float wingSpan = params.crossWingSpan > 0.0f
                                   ? params.crossWingSpan
                                   : 0.42f * params.length;
        const float wingLength = params.crossWingLength > 0.0f
                                     ? params.crossWingLength
                                     : 0.45f * params.span;
        if (wingSpan <= 0.2f || wingLength <= 0.2f) {
            w.warn(id, "invalid cross-gable wing dimensions");
            return w.finish();
        }
        const float wingEave = 0.6f * params.eaveOverhang;
        const float wingSpanWithEave = wingSpan + 2.0f * wingEave;
        const float wingRise = 0.5f * wingSpanWithEave * pitchTan;
        const float wingOffsetX = params.ridgeAlongX ? params.crossWingOffset : 0.0f;
        const float wingOffsetZ = params.ridgeAlongX ? 0.0f : params.crossWingOffset;
        const glm::vec3 wingCenter(cx + wingOffsetX, wallTop + 0.5f * wingRise,
                                   cz + wingOffsetZ);
        const glm::vec3 wingSize(wingLength + 2.0f * wingEave, wingRise,
                                 wingSpanWithEave);
        if (params.ridgeAlongX) {
            // Main ridge along X -> wing ridge along Z (yaw 90).
            w.prism(Op::Add, params.roofRole, wingCenter, wingSize, params.group,
                    id + "/cross-gable", params.tile, {90.0f, 0.0f, 0.0f});
        } else {
            w.prism(Op::Add, params.roofRole, wingCenter, wingSize, params.group,
                    id + "/cross-gable", params.tile);
        }
        if (params.transitionOverlap > 0.01f) {
            const float flashLen = wingSpanWithEave * 0.72f;
            const glm::vec3 flashSize = params.ridgeAlongX
                ? glm::vec3(flashLen, 0.10f, 0.28f)
                : glm::vec3(0.28f, 0.10f, flashLen);
            w.box(Op::Add, params.trimRole,
                  {wingCenter.x, wallTop + wingRise * 0.82f, wingCenter.z},
                  flashSize, params.group, id + "/roof-transition",
                  std::min(params.tile, 0.24f));
        }
        if (wingRise > rise) rise = wingRise;
    }
    if (outRise) *outRise = rise;
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addStair(
    ArchitecturalPlan& plan, const StairParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.start) || !isFinite(params.direction) ||
        !isFinite(params.width) || !isFinite(params.floorRise) ||
        !isFinite(params.run) || !isFinite(params.maxRiser) ||
        !isFinite(params.treadDepth) || !isFinite(params.landingLength) ||
        !isFinite(params.landingThickness) || !isFinite(params.railHeight)) {
        w.warn(id, "non-finite stair parameters");
        return w.finish();
    }
    const float horizLen = std::sqrt(params.direction.x * params.direction.x +
                                     params.direction.z * params.direction.z);
    if (params.width <= 0.05f || params.floorRise <= 0.01f || horizLen <= 1.0e-4f ||
        std::abs(params.direction.y) > 1.0e-3f || params.maxRiser <= 0.0f ||
        params.treadDepth <= 0.0f || params.steps < 0 || params.steps > 256 ||
        params.run < 0.0f ||
        (params.landing && (params.landingLength <= 0.02f ||
                            params.landingThickness <= 0.02f)) ||
        (params.railings && params.railHeight <= 0.1f)) {
        w.warn(id, "invalid stair dimensions, direction or landing");
        return w.finish();
    }
    const int steps = params.steps > 0
                          ? params.steps
                          : std::max(1, static_cast<int>(
                                             std::ceil(params.floorRise / params.maxRiser)));
    const float riser = params.floorRise / static_cast<float>(steps);
    const float run = params.run > 0.0f ? params.run
                                        : static_cast<float>(steps) * params.treadDepth;
    const float tread = run / static_cast<float>(steps);
    if (!isFinite(tread) || tread <= 0.02f || !isFinite(run)) {
        w.warn(id, "stair run too short for computed steps");
        return w.finish();
    }
    const glm::vec3 dir = glm::normalize(glm::vec3(params.direction.x, 0.0f,
                                                   params.direction.z));
    const glm::vec3 perp(-dir.z, 0.0f, dir.x);
    const float yawDeg = glm::degrees(std::atan2(-dir.z, dir.x));
    for (int i = 0; i < steps; ++i) {
        const float h = riser * static_cast<float>(i + 1);
        const glm::vec3 c = params.start + dir * (tread * (static_cast<float>(i) + 0.5f)) +
                            glm::vec3(0.0f, 0.5f * h, 0.0f);
        w.box(Op::Add, params.stepRole, c, {tread, h, params.width}, params.group,
              id + "/step-" + twoDigits(i), params.tile, {yawDeg, 0.0f, 0.0f});
    }
    if (params.landing) {
        const glm::vec3 c = params.start + dir * (run + 0.5f * params.landingLength) +
                            glm::vec3(0.0f, params.floorRise - 0.5f * params.landingThickness, 0.0f);
        w.box(Op::Add, params.stepRole, c,
              {params.landingLength, params.landingThickness, params.width},
              params.group, id + "/landing", params.tile, {yawDeg, 0.0f, 0.0f});
    }
    if (params.railings) {
        const float slopeLen = std::sqrt(run * run + params.floorRise * params.floorRise);
        const float slopeDeg = glm::degrees(std::atan2(params.floorRise, run));
        for (int side = 0; side < 2; ++side) {
            const float s = side == 0 ? -1.0f : 1.0f;
            const glm::vec3 offset = perp * (s * (0.5f * params.width - 0.04f));
            const glm::vec3 railCenter =
                params.start + dir * (0.5f * run) +
                glm::vec3(0.0f, 0.5f * params.floorRise + params.railHeight, 0.0f) +
                offset;
            w.box(Op::Add, params.railRole, railCenter,
                  {slopeLen, 0.07f, 0.07f}, params.group,
                  id + "/railing-" + (s < 0 ? "left" : "right") + "/handrail",
                  std::min(params.tile, 0.18f), {yawDeg, 0.0f, slopeDeg});
            for (int k = 0; k < 3; ++k) {
                const float f = 0.08f + 0.42f * static_cast<float>(k);
                const float heightAt = params.floorRise * f;
                const glm::vec3 postC =
                    params.start + dir * (run * f) +
                    glm::vec3(0.0f, heightAt + 0.5f * (params.railHeight + 0.06f), 0.0f) +
                    offset;
                w.box(Op::Add, params.railRole, postC,
                      {0.06f, params.railHeight + 0.06f, 0.06f}, params.group,
                      id + "/railing-" + (s < 0 ? "left" : "right") + "/post-" +
                          twoDigits(k),
                      std::min(params.tile, 0.16f));
            }
        }
    }
    return w.finish();
}

namespace {
bool intervalBlocked(const std::vector<std::pair<float, float>>& intervals,
                     float a, float b) {
    for (const auto& iv : intervals) {
        if (a < iv.second && iv.first < b) return true;
    }
    return false;
}
std::vector<std::pair<float, float>> facadeOpeningIntervals(
    const ArchitecturalPlan& plan, ResidentialOpening::WallSide side, bool alongX,
    float yMin, float yMax) {
    std::vector<std::pair<float, float>> result;
    for (const auto& op : plan.openings) {
        if (op.wall != side) continue;
        if (op.wall == ResidentialOpening::WallSide::Interior) continue;
        const float top = op.center.y + op.height;
        if (op.center.y > yMax + 0.05f || top < yMin - 0.05f) continue;
        const float u = alongX ? op.center.x : op.center.z;
        result.push_back({u - 0.5f * op.width - 0.16f,
                          u + 0.5f * op.width + 0.16f});
    }
    std::sort(result.begin(), result.end());
    return result;
}
}  // namespace

ArchitecturalComponents::Emission ArchitecturalComponents::addFacadeComposition(
    ArchitecturalPlan& plan, const FacadeParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.origin) || !isFinite(params.width) ||
        !isFinite(params.height) || !isFinite(params.thickness) ||
        !isFinite(params.corniceHeight) || !isFinite(params.corniceProjection) ||
        !isFinite(params.friezeHeight) || !isFinite(params.pilasterWidth) ||
        !isFinite(params.pilasterProjection) || !isFinite(params.ornamentDensity)) {
        w.warn(id, "non-finite facade parameters");
        return w.finish();
    }
    if (params.width <= 0.2f || params.height <= 0.2f || params.thickness <= 0.05f ||
        params.bays < 1 || params.bays > 32 || params.pilastersCount < 0 ||
        params.stringCourses < 0 || params.stringCourses > 8 ||
        params.corniceProjection < 0.0f || params.pilasterProjection <= 0.0f ||
        params.pilasterWidth <= 0.0f || params.ornamentDensity < 0.0f ||
        params.side == ResidentialOpening::WallSide::Interior) {
        w.warn(id, "invalid facade dimensions/side/bay parameters");
        return w.finish();
    }
    const bool alongX = params.side == ResidentialOpening::WallSide::South ||
                        params.side == ResidentialOpening::WallSide::North;
    const float normalSign =
        (params.side == ResidentialOpening::WallSide::South ||
         params.side == ResidentialOpening::WallSide::East)
            ? 1.0f
            : -1.0f;
    const glm::vec3 outward = alongX ? glm::vec3(0.0f, 0.0f, normalSign)
                                     : glm::vec3(normalSign, 0.0f, 0.0f);
    const float baseY = params.origin.y;
    if (params.upperTransition) {
        if (params.transitionHeight <= baseY + 0.1f ||
            params.transitionHeight >= baseY + params.height - 0.1f) {
            w.warn(id, "facade material transition height outside wall");
            return w.finish();
        }
    }
    if (params.emitWall) {
        WallParams wp;
        wp.center = params.origin;
        wp.length = params.width;
        wp.height = params.height;
        wp.thickness = params.thickness;
        wp.alongX = alongX;
        wp.wallRole = params.wallRole;
        wp.id = id + "/wall";
        wp.group = "walls";
        wp.tile = params.tile;
        const Emission wall = addWall(plan, wp);
        w.emission.warningCount += wall.warningCount;
    }
    if (params.upperTransition && params.upperWallRole != params.wallRole) {
        const float upperH = baseY + params.height - params.transitionHeight;
        const glm::vec3 c = params.origin +
                            outward * (0.5f * params.thickness + 0.02f) +
                            glm::vec3(0.0f, params.transitionHeight + 0.5f * upperH - baseY, 0.0f);
        w.box(Op::Add, params.upperWallRole, c,
              alongX ? glm::vec3(params.width - 0.02f, upperH, 0.04f)
                     : glm::vec3(0.04f, upperH, params.width - 0.02f),
              "facade-bands", id + "/upper-material-transition", params.tile);
    }
    // Pilasters at bay divisions / requested count.
    if (params.pilasters) {
        const int count = params.pilastersCount > 0
                              ? std::min(params.pilastersCount, 24)
                              : std::min(params.bays + 1, 24);
        if (count > 0) {
            const float usable = params.width - params.pilasterWidth;
            const float baseBlockH = std::min(0.30f, 0.14f * params.height);
            const float capBlockH = std::min(0.28f, 0.12f * params.height);
            if (baseBlockH + capBlockH >= params.height - 0.1f) {
                w.warn(id, "facade height too low for pilaster base/capital");
                return w.finish();
            }
            const float shaftH = params.height - baseBlockH - capBlockH;
            for (int i = 0; i < count; ++i) {
                const float u = count == 1 ? 0.0f
                    : -0.5f * usable + usable * static_cast<float>(i) /
                                           static_cast<float>(count - 1);
                const glm::vec3 basePos =
                    params.origin + (alongX ? glm::vec3(u, 0.0f, 0.0f)
                                            : glm::vec3(0.0f, 0.0f, u)) +
                    outward * (0.5f * params.thickness +
                               0.5f * params.pilasterProjection - 0.01f);
                const std::string prefix = id + "/pilaster-" + twoDigits(i);
                w.box(Op::Add, params.trimRole,
                      {basePos.x, baseY + 0.5f * baseBlockH, basePos.z},
                      alongX ? glm::vec3(params.pilasterWidth * 1.16f, baseBlockH,
                                         params.pilasterProjection + 0.04f)
                             : glm::vec3(params.pilasterProjection + 0.04f,
                                         baseBlockH, params.pilasterWidth * 1.16f),
                      "pilasters", prefix + "/base", 0.22f);
                w.box(Op::Add, params.trimRole,
                      {basePos.x, baseY + baseBlockH + 0.5f * shaftH, basePos.z},
                      alongX ? glm::vec3(params.pilasterWidth, shaftH,
                                         params.pilasterProjection)
                             : glm::vec3(params.pilasterProjection, shaftH,
                                         params.pilasterWidth),
                      "pilasters", prefix + "/shaft", 0.24f);
                w.box(Op::Add, params.trimRole,
                      {basePos.x, baseY + params.height - 0.5f * capBlockH,
                       basePos.z},
                      alongX ? glm::vec3(params.pilasterWidth * 1.28f, capBlockH,
                                         params.pilasterProjection + 0.06f)
                             : glm::vec3(params.pilasterProjection + 0.06f,
                                         capBlockH, params.pilasterWidth * 1.28f),
                      "pilasters", prefix + "/capital", 0.22f);
            }
        }
    }
    // String courses (split around opening records so they never cover one).
    for (int i = 0; i < params.stringCourses; ++i) {
        const float frac = static_cast<float>(i + 1) / static_cast<float>(params.stringCourses + 1);
        const float y = baseY + params.height * frac;
        const float bandH = 0.14f;
        const float bandD = params.thickness + 0.12f;
        std::vector<std::pair<float, float>> blocked =
            facadeOpeningIntervals(plan, params.side, alongX,
                                   y - 0.5f * bandH, y + 0.5f * bandH);
        std::vector<std::pair<float, float>> segments;
        float cursor = -0.5f * params.width;
        for (const auto& iv : blocked) {
            const float a = std::max(-0.5f * params.width, iv.first);
            const float b = std::min(0.5f * params.width, iv.second);
            if (a > cursor + 0.06f) segments.push_back({cursor, a});
            cursor = std::max(cursor, b);
        }
        if (cursor < 0.5f * params.width - 0.06f)
            segments.push_back({cursor, 0.5f * params.width});
        if (segments.empty()) continue;
        int segIndex = 0;
        for (const auto& seg : segments) {
            const float length = seg.second - seg.first;
            const float mid = 0.5f * (seg.first + seg.second);
            OrnamentParams op;
            op.kind = OrnamentParams::Kind::StringCourse;
            op.center = params.origin +
                        (alongX ? glm::vec3(mid, 0.0f, 0.0f)
                                : glm::vec3(0.0f, 0.0f, mid)) +
                        glm::vec3(0.0f, y - baseY, 0.0f);
            op.length = length;
            op.height = bandH;
            op.depth = bandD;
            op.alongX = alongX;
            op.primaryRole = params.trimRole;
            op.secondaryRole = params.trimRole;
            op.id = id + "/string-course-" + twoDigits(i) + "/segment-" +
                    twoDigits(segIndex++);
            op.group = "string-courses";
            op.tile = 0.22f;
            const Emission e = addOrnament(plan, op);
            w.emission.warningCount += e.warningCount;
        }
    }
    // Frieze just below the cornice.
    if (params.frieze && params.friezeHeight > 0.02f) {
        const float corniceH = params.cornice ? params.corniceHeight : 0.0f;
        if (params.friezeHeight + corniceH >= params.height * 0.7f) {
            w.warn(id, "frieze/cornice too tall for facade");
            return w.finish();
        }
        OrnamentParams op;
        op.kind = OrnamentParams::Kind::Frieze;
        op.center = params.origin +
                    glm::vec3(0.0f, params.height - corniceH - 0.5f * params.friezeHeight,
                              0.0f);
        op.length = params.width - 0.08f;
        op.height = params.friezeHeight;
        op.depth = params.thickness + 0.08f;
        op.alongX = alongX;
        op.primaryRole = params.trimRole;
        op.secondaryRole = params.trimRole;
        op.density = params.ornamentDensity;
        op.id = id + "/frieze";
        op.group = "friezes";
        op.tile = 0.20f;
        const Emission e = addOrnament(plan, op);
        w.emission.warningCount += e.warningCount;
    }
    if (params.cornice && params.corniceHeight > 0.03f) {
        OrnamentParams op;
        op.kind = OrnamentParams::Kind::Cornice;
        op.center = params.origin +
                    glm::vec3(0.0f, params.height - 0.5f * params.corniceHeight, 0.0f);
        op.length = params.width + 0.12f;
        op.height = params.corniceHeight;
        op.depth = params.thickness + 2.0f * params.corniceProjection;
        op.alongX = alongX;
        op.primaryRole = params.trimRole;
        op.secondaryRole = params.trimRole;
        op.density = params.ornamentDensity;
        op.id = id + "/cornice";
        op.group = "cornices";
        op.tile = 0.22f;
        const Emission e = addOrnament(plan, op);
        w.emission.warningCount += e.warningCount;
    }
    if (params.azulejoPanels && params.style.azulejoPanels) {
        const int panels = std::min(params.bays, 12);
        const float panelW = std::min(1.1f, (params.width / static_cast<float>(panels)) * 0.55f);
        const float panelH = std::min(1.2f, params.height * 0.35f);
        const float panelY = baseY + std::min(1.35f, params.height * 0.40f);
        for (int i = 0; i < panels; ++i) {
            const float u = -0.5f * params.width +
                            params.width * (static_cast<float>(i) + 0.5f) /
                                static_cast<float>(panels);
            std::vector<std::pair<float, float>> blocked =
                facadeOpeningIntervals(plan, params.side, alongX,
                                       panelY - 0.5f * panelH, panelY + 0.5f * panelH);
            if (intervalBlocked(blocked, u - 0.5f * panelW, u + 0.5f * panelW))
                continue;
            OrnamentParams op;
            op.kind = OrnamentParams::Kind::AzulejoPanel;
            op.center = params.origin +
                        (alongX ? glm::vec3(u, 0.0f, 0.0f)
                                : glm::vec3(0.0f, 0.0f, u)) +
                        glm::vec3(0.0f, panelY - baseY, 0.0f) +
                        outward * (0.5f * params.thickness + 0.03f);
            op.length = panelW;
            op.height = panelH;
            op.depth = 0.05f;
            op.alongX = alongX;
            op.primaryRole = params.accentRole;
            op.secondaryRole = params.trimRole;
            op.density = params.ornamentDensity;
            op.id = id + "/azulejo-panel-" + twoDigits(i);
            op.group = "azulejo-panels";
            op.tile = 0.18f;
            const Emission e = addOrnament(plan, op);
            w.emission.warningCount += e.warningCount;
        }
    }
    if (params.quoins && params.style.quoins) {
        const int courses = std::max(2, static_cast<int>(params.height / 0.34f));
        const float courseH = params.height / static_cast<float>(courses);
        for (int end = 0; end < 2; ++end) {
            const float sign = end == 0 ? -1.0f : 1.0f;
            for (int i = 0; i < courses; ++i) {
                const float len = (i % 2 == 0)
                                      ? std::min(0.42f, params.width * 0.16f)
                                      : std::min(0.24f, params.width * 0.10f);
                const float u = sign * (0.5f * params.width - 0.5f * len);
                const float y = baseY + (static_cast<float>(i) + 0.5f) * courseH;
                const glm::vec3 c = params.origin +
                                    (alongX ? glm::vec3(u, 0.0f, 0.0f)
                                            : glm::vec3(0.0f, 0.0f, u)) +
                                    outward * (0.5f * params.thickness + 0.03f) +
                                    glm::vec3(0.0f, y - baseY, 0.0f);
                w.box(Op::Add, params.trimRole, c,
                      alongX ? glm::vec3(len, courseH - 0.01f, 0.07f)
                             : glm::vec3(0.07f, courseH - 0.01f, len),
                      "quoins", id + "/quoin-" + (sign < 0 ? "left-" : "right-") +
                          twoDigits(i), 0.24f);
            }
        }
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addOrnament(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    Writer w(plan);
    const std::string& id = params.id;
    if (!isFinite(params.center) || !isFinite(params.length) ||
        !isFinite(params.height) || !isFinite(params.depth) ||
        !isFinite(params.density) || params.motifs < 0 || params.layers < 0 ||
        params.density < 0.0f) {
        w.warn(id, "non-finite or negative ornament parameters");
        return w.finish();
    }
    auto defaultGroup = [&](OrnamentParams::Kind kind) -> const char* {
        switch (kind) {
            case OrnamentParams::Kind::Cornice: return "cornices";
            case OrnamentParams::Kind::StringCourse: return "string-courses";
            case OrnamentParams::Kind::Moulding: return "mouldings";
            case OrnamentParams::Kind::Frieze: return "friezes";
            case OrnamentParams::Kind::StoneBand: return "stone-bands";
            case OrnamentParams::Kind::AzulejoPanel: return "azulejo-panels";
            case OrnamentParams::Kind::Finial: return "finials";
            case OrnamentParams::Kind::RoofEdge: return "roof-edge";
            case OrnamentParams::Kind::PortalOrnament: return "portal-ornament";
        }
        return "ornament";
    };
    const std::string group =
        params.group.empty() ? std::string(defaultGroup(params.kind)) : params.group;
    const float length = params.length;
    const float height = params.height;
    const float depth = params.depth;
    auto requireLinear = [&](bool allowFlatDepth) -> bool {
        if (length <= 0.02f || height <= 0.01f || depth <= 0.01f) {
            w.warn(id, "ornament length/height/depth must be positive");
            return false;
        }
        (void)allowFlatDepth;
        return true;
    };
    auto boxAt = [&](const glm::vec3& center, float lenY, float dU, float dOut,
                     Role role, const std::string& label, const glm::vec3& rot) {
        w.box(Op::Add, role, center,
              params.alongX ? glm::vec3(dU, lenY, dOut)
                            : glm::vec3(dOut, lenY, dU),
              group, label, params.tile, rot);
    };
    switch (params.kind) {
        case OrnamentParams::Kind::Cornice:
        case OrnamentParams::Kind::Moulding: {
            if (!requireLinear(false)) break;
            const int layers = params.layers > 0 ? std::clamp(params.layers, 1, 5)
                                                 : (params.kind == OrnamentParams::Kind::Cornice ? 3 : 3);
            const float layerH = height / static_cast<float>(layers);
            for (int i = 0; i < layers; ++i) {
                const float f = layers == 1 ? 1.0f
                                            : static_cast<float>(i) /
                                                  static_cast<float>(layers - 1);
                const float d = depth * (0.72f + 0.28f * f);
                const float u = params.kind == OrnamentParams::Kind::Cornice
                                    ? length
                                    : length * (0.94f + 0.06f * f);
                const float y = params.center.y - 0.5f * height +
                                (static_cast<float>(i) + 0.5f) * layerH;
                boxAt({params.center.x, y, params.center.z}, layerH, u, d,
                      i == 0 ? params.secondaryRole : params.primaryRole,
                      id + "/layer-" + twoDigits(i), glm::vec3(0.0f));
            }
            if (params.kind == OrnamentParams::Kind::Cornice &&
                params.density >= 0.45f && length > 0.6f) {
                const int count = params.motifs > 0
                                      ? std::clamp(params.motifs, 1, 16)
                                      : std::clamp(static_cast<int>(length / 0.42f *
                                                                    params.density),
                                                   2, 12);
                const float spacing = length / static_cast<float>(count);
                const float blockW = std::min(0.11f, spacing * 0.42f);
                const float y = params.center.y - 0.28f * height;
                for (int i = 0; i < count; ++i) {
                    const float u = -0.5f * length +
                                    (static_cast<float>(i) + 0.5f) * spacing;
                    const glm::vec3 c = params.center +
                                        (params.alongX ? glm::vec3(u, 0.0f, 0.0f)
                                                       : glm::vec3(0.0f, 0.0f, u));
                    boxAt({c.x, y, c.z}, 0.18f * height, blockW, depth * 1.03f,
                          params.primaryRole, id + "/dentil-" + twoDigits(i),
                          glm::vec3(0.0f));
                }
            }
            break;
        }
        case OrnamentParams::Kind::StringCourse: {
            if (!requireLinear(false)) break;
            boxAt(params.center, height, length, depth, params.primaryRole,
                  id + "/band", glm::vec3(0.0f));
            boxAt({params.center.x, params.center.y - 0.5f * height + 0.02f,
                   params.center.z}, std::min(0.05f, 0.3f * height), length * 1.01f,
                  depth * 1.12f, params.secondaryRole, id + "/fillet",
                  glm::vec3(0.0f));
            break;
        }
        case OrnamentParams::Kind::StoneBand: {
            if (!requireLinear(false)) break;
            boxAt(params.center, height, length, depth, params.primaryRole,
                  id + "/band", glm::vec3(0.0f));
            boxAt({params.center.x, params.center.y + 0.5f * height - 0.02f,
                   params.center.z}, std::min(0.04f, 0.25f * height), length,
                  depth * 1.06f, params.secondaryRole, id + "/bevel",
                  glm::vec3(0.0f));
            break;
        }
        case OrnamentParams::Kind::Frieze: {
            if (!requireLinear(false)) break;
            boxAt(params.center, height, length, depth, params.primaryRole,
                  id + "/field", glm::vec3(0.0f));
            const int count = params.motifs > 0
                                  ? std::clamp(params.motifs, 1, 20)
                                  : std::clamp(static_cast<int>(length * 1.35f *
                                                                params.density),
                                               2, 12);
            const float spacing = length / static_cast<float>(count);
            const float motifW = std::min(0.16f, spacing * 0.52f);
            for (int i = 0; i < count; ++i) {
                const float u = -0.5f * length +
                                (static_cast<float>(i) + 0.5f) * spacing;
                const glm::vec3 c = params.center +
                                    (params.alongX ? glm::vec3(u, 0.0f, 0.0f)
                                                   : glm::vec3(0.0f, 0.0f, u));
                boxAt({c.x, params.center.y, c.z}, height * 0.62f, motifW,
                      depth * 1.06f, params.secondaryRole,
                      id + "/motif-" + twoDigits(i), glm::vec3(0.0f));
            }
            break;
        }
        case OrnamentParams::Kind::AzulejoPanel: {
            if (!requireLinear(false)) break;
            boxAt(params.center, height, length, depth, params.primaryRole,
                  id + "/field", glm::vec3(0.0f));
            const float bw = std::min(0.10f, std::min(length, height) * 0.14f);
            boxAt({params.center.x, params.center.y + 0.5f * height - 0.5f * bw,
                   params.center.z}, bw, length, depth * 1.28f,
                  params.secondaryRole, id + "/border-top", glm::vec3(0.0f));
            boxAt({params.center.x, params.center.y - 0.5f * height + 0.5f * bw,
                   params.center.z}, bw, length, depth * 1.28f,
                  params.secondaryRole, id + "/border-bottom", glm::vec3(0.0f));
            if (params.alongX) {
                w.box(Op::Add, params.secondaryRole,
                      {params.center.x - 0.5f * length + 0.5f * bw,
                       params.center.y, params.center.z},
                      {bw, height, depth * 1.28f}, group, id + "/border-left",
                      params.tile);
                w.box(Op::Add, params.secondaryRole,
                      {params.center.x + 0.5f * length - 0.5f * bw,
                       params.center.y, params.center.z},
                      {bw, height, depth * 1.28f}, group, id + "/border-right",
                      params.tile);
            } else {
                w.box(Op::Add, params.secondaryRole,
                      {params.center.x, params.center.y,
                       params.center.z - 0.5f * length + 0.5f * bw},
                      {depth * 1.28f, height, bw}, group, id + "/border-left",
                      params.tile);
                w.box(Op::Add, params.secondaryRole,
                      {params.center.x, params.center.y,
                       params.center.z + 0.5f * length - 0.5f * bw},
                      {depth * 1.28f, height, bw}, group, id + "/border-right",
                      params.tile);
            }
            if (params.density >= 0.5f || params.motifs > 0) {
                const int tileCount = params.motifs > 0
                                          ? std::clamp(params.motifs, 1, 16)
                                          : std::clamp(static_cast<int>(length / 0.28f *
                                                                        params.density),
                                                       1, 10);
                for (int i = 0; i < tileCount; ++i) {
                    const float u = tileCount == 1
                                        ? 0.0f
                                        : -0.5f * length + 0.2f * length +
                                              (0.6f * length) * static_cast<float>(i) /
                                                  static_cast<float>(tileCount - 1);
                    const glm::vec3 c = params.center +
                                        (params.alongX ? glm::vec3(u, 0.0f, 0.0f)
                                                       : glm::vec3(0.0f, 0.0f, u));
                    boxAt({c.x, params.center.y, c.z}, height * 0.24f,
                          std::min(0.16f, length * 0.12f), depth * 1.16f,
                          params.secondaryRole, id + "/motif-" + twoDigits(i),
                          glm::vec3(0.0f));
                }
            }
            break;
        }
        case OrnamentParams::Kind::Finial: {
            if (length <= 0.02f || depth <= 0.02f || height <= 0.05f) {
                w.warn(id, "finial footprint/height must be positive");
                break;
            }
            const float baseH = 0.12f * height;
            w.box(Op::Add, params.primaryRole,
                  {params.center.x, params.center.y + 0.5f * baseH, params.center.z},
                  {length * 1.1f, baseH, depth * 1.1f}, group, id + "/base",
                  std::min(params.tile, 0.20f));
            w.box(Op::Add, params.primaryRole,
                  {params.center.x, params.center.y + baseH + 0.25f * height,
                   params.center.z},
                  {length * 0.58f, 0.50f * height, depth * 0.58f}, group,
                  id + "/stem", std::min(params.tile, 0.20f));
            w.ellipsoid(Op::Add, params.secondaryRole,
                        {params.center.x, params.center.y + 0.70f * height,
                         params.center.z},
                        {length * 0.82f, 0.20f * height, depth * 0.82f}, group,
                        id + "/orb", std::min(params.tile, 0.18f));
            w.pyramid(Op::Add, params.secondaryRole,
                      {params.center.x, params.center.y + 0.80f * height,
                       params.center.z},
                      {length * 0.52f, 0.20f * height, depth * 0.52f}, group,
                      id + "/tip", std::min(params.tile, 0.18f));
            break;
        }
        case OrnamentParams::Kind::RoofEdge: {
            if (!requireLinear(false)) break;
            boxAt({params.center.x, params.center.y + 0.5f * height,
                   params.center.z}, height, length, depth, params.primaryRole,
                  id + "/edge", glm::vec3(0.0f));
            const int count = params.motifs > 0
                                  ? std::clamp(params.motifs, 1, 16)
                                  : std::clamp(static_cast<int>(length * 1.5f *
                                                                params.density),
                                               0, 12);
            const float spacing = count > 0 ? length / static_cast<float>(count)
                                            : 0.0f;
            for (int i = 0; i < count; ++i) {
                const float u = -0.5f * length +
                                (static_cast<float>(i) + 0.5f) * spacing;
                const glm::vec3 c = params.center +
                                    (params.alongX ? glm::vec3(u, 0.0f, 0.0f)
                                                   : glm::vec3(0.0f, 0.0f, u));
                boxAt({c.x, params.center.y + height + 0.05f, c.z}, 0.10f,
                      std::min(0.12f, spacing * 0.5f), depth * 1.1f,
                      params.secondaryRole, id + "/crocket-" + twoDigits(i),
                      glm::vec3(0.0f));
            }
            break;
        }
        case OrnamentParams::Kind::PortalOrnament: {
            if (!requireLinear(false)) break;
            const int count = params.motifs > 0
                                  ? std::clamp(params.motifs, 1, 12)
                                  : std::clamp(static_cast<int>(length * 0.9f *
                                                                std::max(params.density, 0.2f)),
                                               1, 7);
            const float pinW = std::min(0.18f, (length / static_cast<float>(count)) * 0.55f);
            const float baseH = 0.16f * height;
            for (int i = 0; i < count; ++i) {
                const float u = count == 1
                                    ? 0.0f
                                    : -0.46f * length +
                                          (0.92f * length) * static_cast<float>(i) /
                                              static_cast<float>(count - 1);
                const glm::vec3 c = params.center +
                                    (params.alongX ? glm::vec3(u, 0.0f, 0.0f)
                                                   : glm::vec3(0.0f, 0.0f, u));
                const std::string prefix = id + "/pinnacle-" + twoDigits(i);
                w.box(Op::Add, params.primaryRole,
                      {c.x, c.y + 0.5f * baseH, c.z},
                      params.alongX ? glm::vec3(pinW * 1.15f, baseH, depth)
                                    : glm::vec3(depth, baseH, pinW * 1.15f),
                      group, prefix + "/base", std::min(params.tile, 0.18f));
                w.box(Op::Add, params.primaryRole,
                      {c.x, c.y + baseH + 0.30f * height, c.z},
                      params.alongX ? glm::vec3(pinW * 0.62f, 0.60f * height, depth * 0.62f)
                                    : glm::vec3(depth * 0.62f, 0.60f * height, pinW * 0.62f),
                      group, prefix + "/stem", std::min(params.tile, 0.18f));
                w.pyramid(Op::Add, params.secondaryRole,
                          {c.x, c.y + baseH + 0.60f * height, c.z},
                          params.alongX
                              ? glm::vec3(pinW * 0.70f, height - baseH - 0.60f * height, depth)
                              : glm::vec3(depth, height - baseH - 0.60f * height, pinW * 0.70f),
                          group, prefix + "/tip", std::min(params.tile, 0.18f));
            }
            break;
        }
    }
    return w.finish();
}

ArchitecturalComponents::Emission ArchitecturalComponents::addCornice(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::Cornice;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addStringCourse(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::StringCourse;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addMoulding(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::Moulding;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addFrieze(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::Frieze;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addStoneBand(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::StoneBand;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addAzulejoPanel(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::AzulejoPanel;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addFinial(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::Finial;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addRoofEdge(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::RoofEdge;
    return addOrnament(plan, p);
}
ArchitecturalComponents::Emission ArchitecturalComponents::addPortalOrnament(
    ArchitecturalPlan& plan, const OrnamentParams& params) {
    OrnamentParams p = params;
    p.kind = OrnamentParams::Kind::PortalOrnament;
    return addOrnament(plan, p);
}



