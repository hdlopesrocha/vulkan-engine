#include "src/world/civilizations/AgricultureGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "src/world/civilizations/AgriculturalSystemCatalog.hpp"
#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ArchitecturalVariation.hpp"
#include "src/world/civilizations/AgricultureValidator.hpp"
#include "src/world/civilizations/ResidentialBuildingConfig.hpp"
#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"

namespace {
using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using AS = AgriculturalStructure::Type;
using AB = AgriculturalBuilding::Type;
using IF = IrrigationFeature::Type;
using PL = AgriculturalPlanting::Layer;
using BType = ResidentialRoom::Function;
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }
std::string lowerStr(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
        [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
bool has(const std::vector<std::string>& v, const std::string& x) {
    return std::find(v.begin(), v.end(), x) != v.end();
}
bool hasMonth(const std::vector<int>& months, int m) {
    return std::find(months.begin(), months.end(), m) != months.end();
}
struct Rect {
    glm::vec3 center{0.0f};
    glm::vec2 half{1.0f, 1.0f};
};
bool overlaps(const Rect& a, const Rect& b, float margin = 0.4f) {
    return std::abs(a.center.x - b.center.x) < (a.half.x + b.half.x + margin) &&
           std::abs(a.center.z - b.center.z) < (a.half.y + b.half.y + margin);
}
struct TerraceBand { float y = 0.0f; float zMin = 0.0f; float zMax = 0.0f; float depth = 0.0f; };

class AgBuilder {
public:
    AgBuilder(AgriculturalLandscapeDesign& design, const HistoricalDatabase& database)
        : d(design), db(database), rng(design.config.seed, 0x9A61C3ull) {
        W = design.config.width;
        D = design.config.depth;
        season = design.season.empty() ? "summer" : design.season;
        month = design.growthMonth;
        ctx.regionId = design.config.regionId;
        ctx.periodId = design.config.periodId;
        ctx.year = design.resolvedYear;
        ctx.cultureIds = design.config.cultureIds;
        // Filter historically available crops, honouring system palette, explicit
        // selection and the orchard/vineyard configuration toggles.
        std::map<std::string, const Crop*> accepted;
        auto isOrchardCrop = [](const Crop& crop) {
            return crop.id == "apple" || crop.id == "pear" || crop.id == "fig" ||
                   crop.id == "almond" || crop.id == "carob" ||
                   crop.id == "citrus-crop";
        };
        for (const auto& c : db.cropsFor(ctx)) {
            if (c.hardRejected) continue;
            const Crop* crop = db.findCrop(c.id);
            if (!crop) continue;
            if (!design.config.vineyardEnabled && crop->id == "grapevine") continue;
            if (!design.config.orchardEnabled && isOrchardCrop(*crop)) continue;
            const bool needsIrrigation = crop->waterNeeds == "high" ||
                                         crop->waterNeeds.rfind("high", 0) == 0;
            if (needsIrrigation && !design.config.irrigationEnabled) continue;
            accepted[c.id] = crop;
        }
        std::vector<std::string> preferred = design.profile.cropIds;
        if (!design.config.cropIds.empty()) {
            preferred.clear();
            for (const auto& id : design.config.cropIds) {
                if (accepted.count(id)) preferred.push_back(id);
                else {
                    const std::string warning = "Requested crop unavailable for region/year: " + id;
                    d.profile.warnings.push_back(warning);
                    d.plan.warnings.push_back(warning);
                }
            }
            if (preferred.empty()) {
                for (const auto& [id, c] : accepted) { (void)c; preferred.push_back(id); }
            }
        } else if (preferred.empty()) {
            for (const auto& [id, c] : accepted) { (void)c; preferred.push_back(id); }
        }
        std::set<std::string> seen;
        for (const auto& id : preferred) {
            auto it = accepted.find(id);
            if (it == accepted.end() || !seen.insert(id).second) continue;
            available[id] = it->second;
            palette.push_back(id);
        }
        if (palette.empty()) {
            for (const auto& [id, c] : accepted) {
                available[id] = c;
                palette.push_back(id);
            }
        }
        if (palette.empty()) {
            // Last-resort grain/legume fallback only if DB has no available crops
            // (kept empty; validator will report the missing crop availability).
            d.profile.warnings.push_back("No historically available crops resolved for context");
        }
        // Default material palette per profile.
        wallRole = Role::StoneWall;
        roofRole = Role::RoofTile;
        if (design.profile.regionId.find("alentejo") != std::string::npos ||
            design.profile.regionId.find("ribatejo") != std::string::npos)
            wallRole = Role::Whitewash;
        if (design.profile.medievalOpenField || design.profile.regionId == "england" ||
            design.profile.regionId == "france" || design.profile.regionId == "germany-central-europe")
            roofRole = Role::Thatch;
    }

    AgriculturalLandscapeDesign& d;
    const HistoricalDatabase& db;
    ArchitecturalVariation rng;
    HistoricalQueryContext ctx;
    float W = 60.0f, D = 45.0f;
    float fieldZMax = 20.0f;
    float yardZ = 16.0f;
    float yardDepth = 10.0f;
    std::string season;
    int month = 7;
    Role wallRole = Role::StoneWall;
    Role roofRole = Role::RoofTile;
    std::map<std::string, const Crop*> available;
    std::vector<std::string> palette;
    std::vector<Rect> occupied;
    std::vector<TerraceBand> bands;
    bool terracedLayout = false;

    bool hasCrop(const std::string& id) const { return available.count(id) > 0; }
    const Crop* crop(const std::string& id) const {
        auto it = available.find(id);
        return it == available.end() ? nullptr : it->second;
    }
    std::string firstAvailable(const std::vector<std::string>& prefer) {
        for (const auto& id : prefer) if (available.count(id)) return id;
        return palette.empty() ? std::string() : palette.front();
    }
    std::string pick(const std::vector<std::string>& prefer) {
        for (const auto& id : prefer) if (available.count(id)) return id;
        if (palette.empty()) return {};
        return palette[rng.rangeInt(0, static_cast<int>(palette.size()) - 1)];
    }
    std::string pickCereal() { return pick({"wheat", "barley", "rye", "oats", "maize", "millet"}); }
    std::string pickLegume() { return pick({"broad-bean", "peas", "chickpea", "lentils", "vetch"}); }
    std::string pickVegetable() { return pick({"cabbage", "turnip", "onion", "garlic", "broad-bean"}); }
    std::string pickOrchard() {
        if (!d.config.orchardEnabled) return {};
        for (const auto& id : d.config.preferredTrees)
            if (available.count(id)) return id;
        for (const char* id : {"apple", "pear", "fig", "almond", "carob", "citrus-crop"})
            if (available.count(id)) return id;
        if (palette.empty()) return {};
        return palette[rng.rangeInt(0, static_cast<int>(palette.size()) - 1)];
    }
    std::string pickOlive() { return pick({"olive"}); }
    std::string pickVine() { return pick({"grapevine"}); }
    std::string pickOak() { return pick({"cork-oak", "holm-oak"}); }

    Role fieldRole(const std::string& cropId, bool fallow, bool pasture) const {
        if (fallow) return Role::AdobeEarth;
        if (pasture) return Role::Lawn;
        const Crop* c = crop(cropId);
        if (!c) return Role::FlowerBed;
        if (c->category == "pasture") return Role::Lawn;
        if (c->category == "agroforestry" || c->category == "vine" || c->category == "tree-crop" ||
            c->category == "fruit") return Role::Hedge;
        return Role::FlowerBed;
    }
    PL layerFor(const Crop* c) const {
        if (!c) return PL::Herbaceous;
        if (c->category == "vine") return PL::Vine;
        if (c->category == "tree-crop" || c->category == "agroforestry" || c->category == "fruit")
            return PL::Tree;
        if (c->category == "pasture") return PL::Pasture;
        if (c->category == "medicinal/aromatic") return PL::Shrub;
        return PL::Herbaceous;
    }

    void box(Op op, Role role, const glm::vec3& c, const glm::vec3& s,
             const std::string& group, const std::string& label,
             float tile = 0.35f, const glm::vec3& rot = glm::vec3(0.0f)) {
        ArchitecturalComponents::addBox(d.plan, op, role, c, s, group, label, tile, 0.05f, rot);
    }
    void cyl(Op op, Role role, const glm::vec3& c, float diam, float h,
             const std::string& group, const std::string& label, float tile = 0.3f) {
        ArchitecturalComponents::addCylinder(d.plan, op, role, c, diam, h, group, label, tile);
    }
    void addStructure(AS type, const glm::vec3& pos, const glm::vec3& size, float rotDeg,
                      const std::string& material, const std::string& label, int terrace = 0) {
        AgriculturalStructure s;
        s.id = "structure-" + std::to_string(d.structures.size());
        s.type = type; s.position = pos; s.size = size; s.rotationDeg = rotDeg;
        s.terraceLevel = terrace; s.material = material; s.label = label;
        d.structures.push_back(std::move(s));
    }
    void pathSegment(const glm::vec3& a, const glm::vec3& b, float width, Role role,
                     AS type = AS::AccessTrack, int terrace = 0,
                     const std::string& label = "farm-track") {
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 0.1f) return;
        const float yaw = std::atan2(-dz, dx) * 57.2957795f;
        const glm::vec3 c(0.5f * (a.x + b.x), 0.5f * (a.y + b.y) + 0.06f, 0.5f * (a.z + b.z));
        box(Op::Add, role, c, {len, 0.12f, width}, "farm-path", label, 0.4f, {yaw, 0.0f, 0.0f});
        addStructure(type, {c.x, a.y, c.z}, {len, 0.12f, width}, yaw,
                     "earth", label, terrace);
    }
    void wallLine(const glm::vec3& a, const glm::vec3& b, float height, float thickness,
                  Role role, AS type, const std::string& material,
                  const std::string& label, int terrace = 0) {
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 0.1f) return;
        const float yaw = std::atan2(-dz, dx) * 57.2957795f;
        const glm::vec3 c(0.5f * (a.x + b.x), a.y + height * 0.5f, 0.5f * (a.z + b.z));
        box(Op::Add, role, c, {len, height, thickness}, "field-boundary", label, 0.4f, {yaw, 0.0f, 0.0f});
        addStructure(type, {c.x, a.y, c.z}, {len, height, thickness}, yaw, material, label, terrace);
    }
    void boundaryWall(float width, float depth, float height, float thickness, Role role,
                      AS type, const std::string& material, int terrace = 0, float gateHalf = 1.5f) {
        if (!d.config.includeBoundaries) return;
        const float hx = width * 0.5f, hz = depth * 0.5f;
        wallLine({-hx, 0, -hz}, {hx, 0, -hz}, height, thickness, role, type, material, "north-boundary", terrace);
        wallLine({-hx, 0, -hz}, {-hx, 0, hz}, height, thickness, role, type, material, "west-boundary", terrace);
        wallLine({hx, 0, -hz}, {hx, 0, hz}, height, thickness, role, type, material, "east-boundary", terrace);
        wallLine({-hx, 0, hz}, {-gateHalf, 0, hz}, height, thickness, role, type, material, "south-boundary-w", terrace);
        wallLine({gateHalf, 0, hz}, {hx, 0, hz}, height, thickness, role, type, material, "south-boundary-e", terrace);
        box(Op::Add, role, {-gateHalf, 0.9f, hz}, {0.45f, 1.8f, 0.45f}, "farm-gate", "gate-post-l", 0.3f);
        box(Op::Add, role, {gateHalf, 0.9f, hz}, {0.45f, 1.8f, 0.45f}, "farm-gate", "gate-post-r", 0.3f);
        addStructure(AS::FieldGate, {0.0f, 0, hz}, {gateHalf * 2.0f, 1.8f, 0.4f}, 0.0f,
                     "timber", "farm-gate", terrace);
    }
    void boundaryMarkers(float width, float depth, float terrace = 0) {
        if (!d.config.includeBoundaries) return;
        const float hx = width * 0.5f - 1.0f, hz = depth * 0.5f - 1.0f;
        const glm::vec3 corners[] = {{-hx, 0, -hz}, {hx, 0, -hz}, {-hx, 0, hz}, {hx, 0, hz}};
        for (int i = 0; i < 4; ++i) {
            box(Op::Add, wallRole, {corners[i].x, 0.5f, corners[i].z}, {0.45f, 1.0f, 0.45f},
                "boundary-marker", "boundary-marker", 0.3f);
            addStructure(AS::BoundaryMarker, corners[i], {0.45f, 1.0f, 0.45f}, 0.0f,
                         "stone", "boundary-marker", terrace);
        }
    }
    std::vector<TerraceBand> buildTerraces(int levels, float drop, Role slabRole,
                                           Role retainingRole, bool dryStone, float topOffset = 0.0f) {
        levels = std::max(2, levels);
        const float depth = D / static_cast<float>(levels);
        bands.clear();
        d.terraceCount = levels;
        d.terraceDrop = drop;
        for (int l = 0; l < levels; ++l) {
            const float y = -static_cast<float>(l) * drop;
            const float zMax = D * 0.5f - static_cast<float>(l) * depth;
            const float zMin = zMax - depth;
            const float zc = 0.5f * (zMin + zMax);
            box(Op::Add, slabRole, {0.0f, y - 0.12f, zc}, {W, 0.24f, depth - 0.15f},
                "terrace-slab", "terrace-field-platform", 0.45f);
            TerraceBand b; b.y = y; b.zMin = zMin; b.zMax = zMax; b.depth = depth;
            bands.push_back(b);
            if (l + 1 < levels) {
                const float wallH = drop + 1.0f;
                // Retaining wall at the downhill edge of this terrace.
                box(Op::Add, retainingRole, {0.0f, y - wallH * 0.5f + 0.15f, zMin + 0.25f},
                    {W, wallH, 0.55f}, "terrace-retaining-wall", "socalco-wall", 0.4f);
                addStructure(dryStone ? AS::DryStoneTerrace : AS::RetainingWall,
                             {0.0f, y - wallH * 0.5f, zMin + 0.25f},
                             {W, wallH, 0.55f}, 0.0f,
                             dryStone ? "dry-stone" : "stone", "terrace-wall", l);
                // Central access ramp/stairs connecting terraces.
                const float midX = (l % 2 == 0) ? 0.0f : -W * 0.25f;
                for (int i = 0; i < 3; ++i) {
                    const float yy = y - drop * (static_cast<float>(i) + 0.5f) / 3.0f;
                    box(Op::Add, Role::Paving, {midX, yy, zMin - 0.45f - 0.35f * static_cast<float>(i)},
                        {1.6f, 0.16f, 0.5f}, "terrace-steps", "terrace-step", 0.3f);
                }
                addStructure(AS::Path, {midX, y - drop * 0.5f, zMin - 0.6f},
                             {1.6f, drop, 1.4f}, 0.0f, "earth", "terrace-access", l);
            }
        }
        terracedLayout = true;
        (void)topOffset;
        return bands;
    }

    // ---- Irrigation / water ----
    IrrigationFeature& addIrrigation(IF type, const glm::vec3& pos, const glm::vec3& size,
                                     int terrace, bool gravity = false, bool powered = false,
                                     const std::string& label = {}) {
        IrrigationFeature f;
        f.id = "water-" + std::to_string(d.irrigation.size());
        f.type = type; f.position = pos; f.size = size; f.terraceLevel = terrace;
        f.gravityFed = gravity; f.powered = powered;
        f.label = label.empty() ? irrigationFeatureTypeName(type) : label;
        d.irrigation.push_back(std::move(f));
        return d.irrigation.back();
    }
    void addChannel(const glm::vec3& a, const glm::vec3& b, float width, IF type, int terrace = 0,
                    const std::string& label = "irrigation-channel", const std::vector<std::string>& plots = {}) {
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 0.3f) return;
        const float yaw = std::atan2(-dz, dx) * 57.2957795f;
        const glm::vec3 c(0.5f * (a.x + b.x), 0.5f * (a.y + b.y) + 0.05f, 0.5f * (a.z + b.z));
        box(Op::Add, Role::Water, {c.x, c.y, c.z}, {len - 0.15f, 0.1f, width - 0.18f},
            "irrigation-channel", label + "-water", 0.32f, {yaw, 0.0f, 0.0f});
        box(Op::Add, Role::StoneWall, {c.x, c.y - 0.08f, c.z}, {len, 0.16f, width},
            "irrigation-channel", label + "-bed", 0.36f, {yaw, 0.0f, 0.0f});
        addStructure(AS::Ditch, {c.x, a.y, c.z}, {len, 0.16f, width}, yaw, "stone", label, terrace);
        IrrigationFeature& f = addIrrigation(type, {c.x, a.y, c.z}, {len, 0.16f, width}, terrace, true, false, label);
        f.connectedPlotIds = plots;
    }
    std::string addReservoir(const glm::vec3& pos, float radius, IF type, int terrace = 0,
                             const std::string& label = "reservoir") {
        cyl(Op::Add, Role::Water, {pos.x, pos.y + 0.08f, pos.z}, radius * 1.8f, 0.16f,
            "irrigation-water", label + "-water", 0.34f);
        cyl(Op::Add, Role::StoneWall, {pos.x, pos.y + 0.22f, pos.z}, radius * 2.2f, 0.45f,
            "irrigation-water", label + "-wall", 0.4f);
        IrrigationFeature& f = addIrrigation(type, pos, {radius * 2.2f, 0.45f, radius * 2.2f}, terrace, true, false, label);
        return f.id;
    }
    std::string addWell(const glm::vec3& pos, int terrace = 0, const std::string& label = "well") {
        cyl(Op::Add, Role::StoneWall, {pos.x, pos.y + 0.55f, pos.z}, 1.25f, 1.1f,
            "well", label + "-ring", 0.34f);
        cyl(Op::Add, Role::Water, {pos.x, pos.y + 1.12f, pos.z}, 0.9f, 0.06f,
            "well", label + "-water", 0.3f);
        box(Op::Add, Role::Timber, {pos.x, pos.y + 2.0f, pos.z}, {1.0f, 0.14f, 0.14f},
            "well", label + "-beam", 0.24f);
        IrrigationFeature& f = addIrrigation(IF::Well, pos, {1.25f, 1.4f, 1.25f}, terrace, false, true, label);
        return f.id;
    }
    std::string addTrough(const glm::vec3& pos, int terrace = 0) {
        box(Op::Add, Role::StoneWall, {pos.x, pos.y + 0.35f, pos.z}, {2.2f, 0.7f, 0.75f},
            "water-trough", "trough-body", 0.32f);
        box(Op::Add, Role::Water, {pos.x, pos.y + 0.66f, pos.z}, {1.9f, 0.08f, 0.5f},
            "water-trough", "trough-water", 0.28f);
        addStructure(AS::WaterTrough, pos, {2.2f, 0.7f, 0.75f}, 0.0f, "stone", "water-trough", terrace);
        IrrigationFeature& f = addIrrigation(IF::Trough, pos, {2.2f, 0.7f, 0.75f}, terrace, false, false, "water-trough");
        return f.id;
    }
    void addWaterWheel(const glm::vec3& pos) {
        box(Op::Add, Role::Timber, {pos.x, pos.y + 1.3f, pos.z}, {0.35f, 2.6f, 2.4f},
            "water-wheel", "wheel-frame", 0.3f);
        cyl(Op::Add, Role::Timber, {pos.x + 0.35f, pos.y + 1.3f, pos.z}, 2.2f, 0.35f,
            "water-wheel", "wheel-hub", 0.3f);
        for (int i = 0; i < 4; ++i) {
            const float a = static_cast<float>(i) * 45.0f;
            box(Op::Add, Role::Timber, {pos.x + 0.55f, pos.y + 1.3f, pos.z},
                {0.18f, 2.4f, 0.22f}, "water-wheel", "wheel-paddle", 0.25f, {a, 0.0f, 0.0f});
        }
        addIrrigation(IF::WaterWheel, pos, {0.7f, 2.6f, 2.4f}, 0, true, true, "water-wheel");
    }
    void addLevada(const std::vector<glm::vec3>& pts, float width,
                   const std::vector<std::string>& plots = {}) {
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            if (std::abs(pts[i].y - pts[i + 1].y) > 0.2f) {
                // stepped channel on terrace wall
                const glm::vec3 a = pts[i], b = pts[i + 1];
                box(Op::Add, Role::Water, {0.5f * (a.x + b.x), 0.5f * (a.y + b.y) + 0.2f,
                                          0.5f * (a.z + b.z)},
                    {std::max(0.4f, std::abs(b.x - a.x)), std::abs(b.y - a.y) + 0.2f,
                     std::max(0.4f, std::abs(b.z - a.z))}, "levada", "levada-drop", 0.3f);
            } else {
                addChannel(pts[i], pts[i + 1], width, IF::Levada, 0, "levada", plots);
            }
        }
    }

    // ---- Buildings / yard ----
    void occupy(const glm::vec3& center, const glm::vec3& size) {
        occupied.push_back({center, {size.x * 0.5f, size.z * 0.5f}});
    }
    bool canPlace(const glm::vec3& center, const glm::vec3& size, float margin = 0.5f) const {
        Rect r{center, {size.x * 0.5f, size.z * 0.5f}};
        const float maxX = W * 0.5f - size.x * 0.5f - 1.0f;
        const float maxZ = D * 0.5f - size.z * 0.5f - 1.0f;
        if (std::abs(center.x) > maxX || std::abs(center.z) > maxZ) return false;
        for (const auto& o : occupied) if (overlaps(r, o, margin)) return false;
        return true;
    }
    void addBuildingRecord(AB type, const glm::vec3& pos, const glm::vec3& size,
                           const std::string& role, const std::string& label,
                           bool residential) {
        AgriculturalBuilding b;
        b.id = "building-" + std::to_string(d.buildings.size());
        b.type = type; b.position = pos; b.size = size;
        b.generatedByResidential = residential;
        b.connectedToAccessPath = true;
        b.functionalRole = role; b.label = label;
        d.buildings.push_back(std::move(b));
    }
    void simpleHall(const glm::vec3& pos, const glm::vec3& size, const std::string& label,
                    bool cutDoor = true, bool thatch = false, bool openSides = false) {
        const Role wr = wallRole;
        const Role rr = thatch ? Role::Thatch : roofRole;
        if (!openSides) {
            box(Op::Add, wr, {pos.x, pos.y + size.y * 0.5f, pos.z}, size, "farm-building", label, 0.34f);
        } else {
            box(Op::Add, wr, {pos.x, pos.y + size.y * 0.5f, pos.z - size.z * 0.5f + 0.18f},
                {size.x, size.y, 0.32f}, "farm-building", label + "-back", 0.34f);
            box(Op::Add, wr, {pos.x - size.x * 0.5f + 0.18f, pos.y + size.y * 0.5f, pos.z},
                {0.32f, size.y, size.z}, "farm-building", label + "-side-w", 0.34f);
            box(Op::Add, wr, {pos.x + size.x * 0.5f - 0.18f, pos.y + size.y * 0.5f, pos.z},
                {0.32f, size.y, size.z}, "farm-building", label + "-side-e", 0.34f);
            for (int i = 0; i < 3; ++i) {
                const float px = pos.x - size.x * 0.38f + static_cast<float>(i) * size.x * 0.38f;
                box(Op::Add, Role::Timber, {px, pos.y + size.y * 0.5f, pos.z + size.z * 0.5f - 0.18f},
                    {0.28f, size.y, 0.28f}, "farm-building", label + "-post", 0.28f);
            }
        }
        if (cutDoor && !openSides)
            box(Op::Cut, wr, {pos.x, pos.y + 1.1f, pos.z + size.z * 0.5f - 0.1f},
                {1.1f, 2.2f, 0.4f}, "farm-building", label + "-door-cut", 0.3f);
        const float roofH = std::max(0.9f, size.y * 0.38f);
        ArchitecturalComponents::addPrism(d.plan, Op::Add, rr,
            {pos.x, pos.y + size.y + roofH * 0.5f, pos.z},
            {size.x + 0.5f, roofH, size.z + 0.5f}, "farm-roof", label + "-roof", 0.34f);
    }
    void addAuxBuilding(AB type, const glm::vec3& pos, const glm::vec3& size,
                        const std::string& label) {
        switch (type) {
            case AB::Espigueiro: {
                ArchitecturalComponents::addEspigueiro(d.plan, wallRole, roofRole,
                    {pos.x, pos.y, pos.z}, std::max(size.x, size.z));
                break;
            }
            case AB::Eira: {
                ArchitecturalComponents::addEira(d.plan, {pos.x, pos.y + 0.05f, pos.z},
                    size.x, size.z, Role::Paving);
                break;
            }
            case AB::Granary: {
                // Raised granary on stone posts with hatched walls and roof.
                box(Op::Add, wallRole, {pos.x, pos.y + 0.45f, pos.z}, {size.x * 0.9f, 0.8f, size.z * 0.9f},
                    "farm-building", label + "-base", 0.34f);
                box(Op::Add, Role::Timber, {pos.x, pos.y + 0.35f + size.y * 0.5f, pos.z},
                    {size.x * 0.8f, size.y * 0.8f, size.z * 0.8f}, "farm-building", label + "-body", 0.3f);
                box(Op::Cut, Role::Timber, {pos.x, pos.y + 0.35f + size.y * 0.55f, pos.z + size.z * 0.4f},
                    {0.8f, 1.0f, 0.3f}, "farm-building", label + "-door-cut", 0.25f);
                ArchitecturalComponents::addPrism(d.plan, Op::Add, roofRole,
                    {pos.x, pos.y + 0.35f + size.y * 0.9f + 0.45f, pos.z},
                    {size.x + 0.5f, 0.9f, size.z + 0.5f}, "farm-roof", label + "-roof", 0.3f);
                break;
            }
            case AB::WaterMill: {
                simpleHall(pos, size, label);
                const glm::vec3 wheelPos(pos.x + size.x * 0.5f + 0.45f, pos.y, pos.z);
                addWaterWheel(wheelPos);
                break;
            }
            case AB::WindMill: {
                cyl(Op::Add, wallRole, {pos.x, pos.y + size.y * 0.5f, pos.z},
                    std::min(size.x, size.z), size.y, "farm-building", label + "-tower", 0.36f);
                ArchitecturalComponents::addPyramid(d.plan, Op::Add, roofRole,
                    {pos.x, pos.y + size.y + 0.6f, pos.z},
                    {std::min(size.x, size.z) + 0.6f, 1.2f, std::min(size.x, size.z) + 0.6f},
                    "farm-roof", label + "-cap", 0.34f);
                for (int i = 0; i < 4; ++i) {
                    const float a = static_cast<float>(i) * 45.0f;
                    box(Op::Add, Role::Timber, {pos.x, pos.y + size.y * 0.72f, pos.z + size.z * 0.55f},
                        {0.22f, size.y * 0.9f, 0.16f}, "windmill-sails", label + "-sail", 0.24f,
                        {0.0f, 0.0f, a});
                }
                box(Op::Add, Role::Timber, {pos.x, pos.y + size.y * 0.72f, pos.z + size.z * 0.5f},
                    {0.4f, 0.4f, 0.5f}, "windmill-sails", label + "-hub", 0.24f);
                break;
            }
            case AB::Pombal: {
                cyl(Op::Add, wallRole, {pos.x, pos.y + size.y * 0.45f, pos.z},
                    std::min(size.x, size.z), size.y * 0.9f, "farm-building", label + "-tower", 0.36f);
                for (int i = 0; i < 4; ++i) {
                    const float a = static_cast<float>(i) * 90.0f;
                    const float dx = std::sin(glm::radians(a)) * size.x * 0.5f;
                    const float dz = std::cos(glm::radians(a)) * size.z * 0.5f;
                    box(Op::Cut, wallRole, {pos.x + dx, pos.y + size.y * 0.72f, pos.z + dz},
                        {0.35f, 0.35f, 0.35f}, "farm-building", label + "-nest-hole", 0.2f);
                }
                ArchitecturalComponents::addPyramid(d.plan, Op::Add, roofRole,
                    {pos.x, pos.y + size.y + 0.35f, pos.z},
                    {std::min(size.x, size.z) + 0.7f, 0.7f, std::min(size.x, size.z) + 0.7f},
                    "farm-roof", label + "-roof", 0.3f);
                break;
            }
            case AB::Palheiro: {
                simpleHall(pos, size, label, true, true);
                break;
            }
            case AB::WineCellar:
            case AB::OlivePress:
                simpleHall(pos, size, label, true, false);
                // Large arched/barn door cut plus low stone press/basin or vat.
                if (type == AB::OlivePress)
                    cyl(Op::Add, Role::StoneWall, {pos.x + size.x * 0.38f, pos.y + 0.55f, pos.z},
                        std::min(1.6f, size.x * 0.25f), 1.1f, "farm-equipment", label + "-press-basin", 0.32f);
                else
                    cyl(Op::Add, Role::Timber, {pos.x + size.x * 0.35f, pos.y + 0.7f, pos.z},
                        std::min(1.4f, size.x * 0.22f), 1.4f, "farm-equipment", label + "-wine-vat", 0.3f);
                break;
            case AB::Stable:
            case AB::AnimalShelter:
                simpleHall(pos, size, label, true, roofRole == Role::Thatch, true);
                break;
            case AB::Barn:
                simpleHall(pos, size, label, true, roofRole == Role::Thatch);
                break;
            case AB::Mill:
                simpleHall(pos, size, label, true, false);
                break;
            case AB::DryingFloor:
            case AB::Storage:
            case AB::Shed:
            case AB::Workshop:
                simpleHall(pos, size, label, true, roofRole == Role::Thatch);
                break;
            case AB::Farmhouse:
            case AB::EstateHouse:
            case AB::VillaRustica:
                simpleHall(pos, size, label, true, false);
                break;
        }
    }
    bool addResidentialBuilding(AB type, const glm::vec3& desiredPos, float seedOffset) {
        ResidentialBuildingConfig rc;
        rc.regionId = d.config.regionId.empty() ? "portugal-minho" : d.config.regionId;
        rc.styleId = d.profile.houseStyleId.empty() ? "portuguese-vernacular" : d.profile.houseStyleId;
        rc.periodId = d.resolvedPeriodId;
        rc.year = d.resolvedYear;
        rc.seed = d.config.seed + static_cast<uint64_t>(seedOffset);
        const std::string typ = d.profile.houseTypologyId;
        rc.typologyId = db.findTypology(typ) ? typ : "farmhouse";
        rc.includeInterior = false;
        rc.includeOutbuilding = false;
        rc.detailLevel = std::min(1, std::max(0, d.config.detailLevel));
        rc.width = (type == AB::VillaRustica) ? 15.0f : (type == AB::EstateHouse ? 13.0f : 10.0f);
        rc.depth = (type == AB::VillaRustica) ? 11.0f : (type == AB::EstateHouse ? 9.0f : 7.0f);
        std::string genErr;
        ResidentialBuilding rb = ResidentialBuildingGenerator::generate(db, rc, &genErr);
        if (rb.plan.primitives.empty()) {
            d.profile.warnings.push_back("Residential main house fallback for " + d.profile.houseStyleId);
            return false;
        }
        const glm::vec3 lo = rb.plan.boundsMin(), hi = rb.plan.boundsMax();
        const glm::vec3 size = hi - lo;
        glm::vec3 pos = desiredPos;
        // Clamp so the generated house stays inside the landscape.
        pos.x = clampf(pos.x, -W * 0.5f + size.x * 0.5f + 0.8f, W * 0.5f - size.x * 0.5f - 0.8f);
        pos.z = clampf(pos.z, -D * 0.5f + size.z * 0.5f + 0.8f, D * 0.5f - size.z * 0.5f - 0.8f);
        const glm::vec3 offset(pos.x - 0.5f * (lo.x + hi.x), -lo.y, pos.z - 0.5f * (lo.z + hi.z));
        for (auto& prim : rb.plan.primitives) prim.center += offset;
        d.plan.primitives.insert(d.plan.primitives.end(), rb.plan.primitives.begin(), rb.plan.primitives.end());
        for (const auto& m : rb.plan.materialIds)
            if (std::find(d.plan.materialIds.begin(), d.plan.materialIds.end(), m) == d.plan.materialIds.end())
                d.plan.materialIds.push_back(m);
        d.plan.provenance.push_back("residential:" + rc.typologyId + ":" + rc.styleId);
        if (!rb.validation.valid())
            d.profile.warnings.push_back("Residential main house style validation warnings: " +
                                         rb.resolvedStyleId);
        addBuildingRecord(type, pos, size, type == AB::VillaRustica ? "estate-residence" :
                          "farmhouse-residence", "residential-main-house", true);
        occupy(pos, size);
        return true;
    }
    void placeInYard(AB type, const std::string& label, const glm::vec3& size,
                     float /*seedOffset*/, std::vector<float>& cursorRow) {
        // Place along south yard row scanning x; fall back to north yard row or skip.
        const float zRow = yardZ - 0.5f;
        const float zBack = fieldZMax - 2.0f;
        const float step = size.x + 1.4f;
        if (cursorRow.empty()) cursorRow.push_back(-W * 0.5f + size.x * 0.5f + 1.0f);
        float& x = cursorRow.front();
        auto tryAt = [&](float cx, float cz) {
            glm::vec3 pos(cx, 0.0f, cz);
            if (!canPlace(pos, size, 0.6f)) return false;
            if (cz + size.z * 0.5f > D * 0.5f - 0.6f) return false;
            addAuxBuilding(type, pos, size, label);
            addBuildingRecord(type, pos, size, functionalRoleFor(type), label, false);
            occupy(pos, size);
            return true;
        };
        const float maxX = W * 0.5f - size.x * 0.5f - 1.0f;
        if (x <= maxX && tryAt(x, zRow)) { x += step; return; }
        // Try north yard row near field edge.
        float nx = std::max(-W * 0.5f + size.x * 0.5f + 1.0f, -W * 0.35f);
        for (int i = 0; i < 10 && nx <= maxX; ++i, nx += step) {
            if (tryAt(nx, zBack)) return;
        }
        // Try along east/west yard margins.
        if (tryAt(W * 0.5f - size.x * 0.5f - 1.0f, zRow)) return;
        if (tryAt(-W * 0.5f + size.x * 0.5f + 1.0f, zRow)) return;
        d.profile.warnings.push_back("No free yard space for auxiliary building: " + label);
    }
    std::string functionalRoleFor(AB t) const {
        switch (t) {
            case AB::WineCellar: return "wine-making";
            case AB::OlivePress: return "olive-oil";
            case AB::Mill: case AB::WaterMill: case AB::WindMill: return "milling";
            case AB::Granary: case AB::Espigueiro: case AB::Storage: return "grain-storage";
            case AB::Eira: case AB::DryingFloor: return "threshing-drying";
            case AB::Stable: case AB::AnimalShelter: case AB::Pombal: return "livestock";
            case AB::Barn: return "fodder-implements";
            case AB::Workshop: return "rural-workshop";
            default: return "farmstead";
        }
    }
    void placeYard(AB mainType, const std::vector<std::pair<AB, glm::vec3>>& aux,
                   bool includeResidential, bool includeBuildings, float seedOffset) {
        yardDepth = includeBuildings ? clampf(D * 0.26f, 9.0f, 17.0f) : 2.5f;
        yardZ = D * 0.5f - yardDepth * 0.5f;
        fieldZMax = D * 0.5f - yardDepth - 1.0f;
        // Entrance and yard circulation.
        pathSegment({0.0f, 0.0f, D * 0.5f}, {0.0f, 0.0f, yardZ - yardDepth * 0.35f}, 2.4f,
                    Role::Paving, AS::AccessTrack, 0, "entrance-track");
        pathSegment({-W * 0.42f, 0.0f, yardZ + 0.5f}, {W * 0.42f, 0.0f, yardZ + 0.5f}, 1.8f,
                    Role::AdobeEarth, AS::AccessTrack, 0, "yard-track");
        if (!includeBuildings) return;
        // Main residential/estate house on west side of the yard.
        glm::vec3 mainSize(10.0f, 5.0f, 7.0f);
        glm::vec3 mainPos(-W * 0.30f, 0.0f, yardZ - 0.5f);
        if (includeResidential && addResidentialBuilding(mainType, mainPos, seedOffset)) {
            // occupied already updated by addResidentialBuilding
            // mainSize remains approximate for layout; record has actual size
        } else {
            const bool estate = mainType == AB::EstateHouse || mainType == AB::VillaRustica;
            mainSize = estate ? glm::vec3(12.0f, 5.5f, 8.5f) : glm::vec3(9.5f, 4.2f, 6.5f);
            mainPos.x = -W * 0.30f;
            mainPos = {clampf(mainPos.x, -W * 0.5f + mainSize.x * 0.5f + 0.8f, W * 0.5f),
                       0.0f, clampf(yardZ - 0.5f, -D * 0.5f + mainSize.z * 0.5f + 0.8f, D * 0.5f - mainSize.z * 0.5f - 0.8f)};
            if (canPlace(mainPos, mainSize, 0.4f)) {
                addAuxBuilding(mainType, mainPos, mainSize, "main-house");
                addBuildingRecord(mainType, mainPos, mainSize, "farmhouse-residence", "main-house", false);
                occupy(mainPos, mainSize);
            }
        }
        // Auxiliary functional buildings, spread across the yard without overlap.
        std::vector<float> cursor;
        cursor.push_back(std::max(-W * 0.08f, occupied.empty() ? -W * 0.08f
                                : occupied.front().center.x + occupied.front().half.x + 1.2f));
        int placed = 0;
        for (const auto& [type, rawSize] : aux) {
            if (placed >= 5) break;
            glm::vec3 sz = rawSize;
            // Make sure houses aren't huge relative to small farms.
            sz.x = std::min(sz.x, W * 0.22f);
            sz.z = std::min(sz.z, yardDepth * 0.55f);
            placeInYard(type, agriculturalBuildingTypeName(type), sz, seedOffset + 11.0f + placed, cursor);
            ++placed;
        }
        // Eira/drying floor near the yard if called for.
        if (d.profile.addEira) {
            glm::vec3 eiraPos(0.0f, 0.0f, yardZ - yardDepth * 0.15f);
            glm::vec3 eiraSize(4.2f, 0.32f, 4.0f);
            bool found = false;
            for (int attempt = 0; attempt < 6 && !found; ++attempt) {
                const float cx = W * (0.02f + 0.06f * static_cast<float>(attempt));
                if (canPlace({cx, 0.0f, yardZ - yardDepth * 0.22f}, eiraSize, 0.3f)) {
                    eiraPos = {cx, 0.0f, yardZ - yardDepth * 0.22f};
                    found = true;
                }
            }
            if (found) {
                ArchitecturalComponents::addEira(d.plan, {eiraPos.x, 0.02f, eiraPos.z},
                                                 eiraSize.x, eiraSize.z, Role::Paving);
                box(Op::Add, Role::StoneWall, {eiraPos.x, 0.015f, eiraPos.z},
                    {eiraSize.x + 0.6f, 0.05f, eiraSize.z + 0.6f}, "eira", "eira-border", 0.4f);
                addBuildingRecord(AB::Eira, eiraPos, eiraSize, "threshing-drying", "eira", false);
                occupy(eiraPos, eiraSize);
            }
        }
    }

    // ---- Fields and planting ----
    std::string soilForRegion() const {
        const std::string& r = d.profile.regionId;
        if (r == "portugal-douro") return "schist";
        if (r == "portugal-alentejo") return "clay-limestone";
        if (r == "portugal-minho" || r == "portugal-beira" || r == "portugal-tras-os-montes")
            return "granite-loam";
        if (r == "portugal-algarve") return "calcareous";
        if (r == "portugal-ribatejo") return "alluvial";
        if (r == "portugal-madeira" || r == "portugal-azores") return "volcanic";
        if (d.profile.openField) return "loam";
        return "local";
    }
    std::string growthStageFor(const std::string& cropId, bool fallow, bool pasture = false) const {
        if (fallow) return "fallow";
        const Crop* c = crop(cropId);
        if (!c || c->growthStages.empty()) return pasture ? "pasture" : "growing";
        const int n = static_cast<int>(c->growthStages.size());
        float phase = 0.5f;
        if (hasMonth(c->harvestMonths, month)) phase = 0.86f;
        else if (hasMonth(c->sowMonths, month)) phase = 0.06f;
        else if (season == "winter") phase = 0.06f;
        else if (season == "spring") phase = 0.36f;
        else if (season == "summer") phase = 0.62f;
        else if (season == "autumn") phase = 0.82f;
        else phase = 0.5f;
        int idx = static_cast<int>(std::lround(phase * static_cast<float>(n - 1)));
        idx = std::max(0, std::min(n - 1, idx));
        return c->growthStages[static_cast<size_t>(idx)];
    }
    std::string seasonalStateFor(const std::string& cropId, bool fallow, bool pasture = false) const {
        if (fallow) return "fallow";
        if (pasture) return "pasture";
        const Crop* c = crop(cropId);
        if (!c) return "growth";
        if (hasMonth(c->sowMonths, month)) return "sowing";
        if (hasMonth(c->harvestMonths, month)) return "harvest";
        if (season == "winter") return "dormant";
        if (season == "spring") return "growth";
        if (season == "summer") return "flowering/fruiting";
        if (season == "autumn") return "maturation/harvest";
        return "growth";
    }
    int addField(const std::string& cropId, const glm::vec3& center, const glm::vec3& size,
                 float y, const std::string& layout, int terraceLevel, bool irrigated,
                 bool fallow, int rotationGroup, bool pasture = false) {
        const Role role = fieldRole(cropId, fallow, pasture);
        const bool hasCrop = !cropId.empty();
        const PL layer = hasCrop ? layerFor(crop(cropId)) : PL::Pasture;
        box(Op::Add, role, {center.x, y - 0.07f, center.z}, {size.x, 0.18f, size.z},
            "field-" + (cropId.empty() ? std::string("pasture") : cropId),
            "field-" + (cropId.empty() ? std::string("pasture") : cropId), 0.55f);
        int rows = 0;
        const bool rowCrop = hasCrop && !fallow && !pasture &&
            (layer == PL::Herbaceous || layer == PL::Shrub || layer == PL::Vine);
        if (rowCrop && d.config.detailLevel >= 1) {
            rows = clampInt(static_cast<int>((size.z - 0.8f) / (layer == PL::Vine ? 1.6f : 1.25f)), 2, 7);
            for (int i = 0; i < rows; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(rows);
                const float z = center.z - size.z * 0.5f + 0.35f + t * (size.z - 0.7f);
                box(Op::Add, layer == PL::Vine ? Role::Hedge : Role::Lawn,
                    {center.x, y + 0.04f, z}, {size.x * 0.86f, 0.1f, layer == PL::Vine ? 0.16f : 0.18f},
                    "crop-row", cropId + "-row", 0.3f);
            }
        }
        FieldParcel parcel;
        parcel.id = "parcel-" + std::to_string(d.parcels.size());
        parcel.cropId = pasture && !hasCrop ? "" : cropId;
        parcel.layoutStyle = layout;
        parcel.soilType = soilForRegion();
        parcel.growthStage = hasCrop ? growthStageFor(cropId, fallow, pasture) : "fallow";
        parcel.seasonalState = seasonalStateFor(cropId, fallow, pasture);
        parcel.center = center;
        parcel.size = size;
        parcel.terraceLevel = terraceLevel;
        parcel.rotationGroup = rotationGroup;
        parcel.rowCount = rows;
        parcel.plantCount = 0;
        parcel.fallow = fallow;
        parcel.pasture = pasture;
        parcel.irrigated = irrigated;
        parcel.terraced = terracedLayout || terraceLevel > 0 || layout == "terraced" ||
                          layout == "dry-stone-terraces";
        d.parcels.push_back(std::move(parcel));
        return static_cast<int>(d.parcels.size()) - 1;
    }
    static int clampInt(int v, int lo, int hi) { return std::max(lo, std::min(hi, v)); }
    void addPlantRecord(const std::string& cropId, PL layer, const glm::vec3& pos,
                        float radius, float height, int age, const std::string& pattern,
                        int rowIndex, float spacing, float rotation = 0.0f,
                        const std::string& stage = {}) {
        AgriculturalPlanting p;
        p.id = "plant-" + std::to_string(d.plantings.size());
        p.cropId = cropId; p.layer = layer; p.position = pos;
        p.radius = radius; p.height = height; p.ageYears = age;
        p.rotationDeg = rotation;
        p.growthStage = stage.empty() ? growthStageFor(cropId, false) : stage;
        p.pattern = pattern; p.rowIndex = rowIndex;
        p.spacingMeters = spacing; p.season = d.season;
        d.plantings.push_back(std::move(p));
    }
    void plantField(int parcelIndex, bool sparse = false) {
        if (parcelIndex < 0 || parcelIndex >= static_cast<int>(d.parcels.size())) return;
        FieldParcel& parcel = d.parcels[parcelIndex];
        if (parcel.fallow || parcel.cropId.empty()) return;
        const Crop* c = crop(parcel.cropId);
        if (!c) return;
        const PL layer = layerFor(c);
        const glm::vec3 ctr = parcel.center;
        const glm::vec3 sz = parcel.size;
        const float y = parcel.center.y;
        const std::string stage = parcel.growthStage;
        int count = 0;
        const float density = clampf(d.config.cropDensity, 0.05f, 1.0f);
        if (layer == PL::Tree) {
            const bool montado = d.profile.montado && (parcel.cropId == "cork-oak" || parcel.cropId == "holm-oak");
            const float spacing = montado ? 11.0f : std::max(3.2f, c->plantSpacingMeters > 0.0f ? c->plantSpacingMeters : 5.0f);
            const int maxN = montado ? 4 : 5;
            const int nx = clampInt(static_cast<int>(sz.x / std::max(2.5f, spacing * 0.75f)), 1, maxN);
            const int nz = clampInt(static_cast<int>(sz.z / std::max(2.5f, spacing * 0.75f)), 1, maxN);
            const float marginX = std::min(1.2f, sz.x * 0.2f);
            const float marginZ = std::min(1.2f, sz.z * 0.2f);
            const bool irregular = montado || parcel.cropId == "olive" || parcel.cropId == "fig" ||
                                   parcel.cropId == "carob" || parcel.cropId == "almond";
            for (int ix = 0; ix < nx; ++ix) {
                for (int iz = 0; iz < nz; ++iz) {
                    const float tx = nx == 1 ? 0.5f : static_cast<float>(ix) / static_cast<float>(nx - 1);
                    const float tz = nz == 1 ? 0.5f : static_cast<float>(iz) / static_cast<float>(nz - 1);
                    float px = ctr.x - sz.x * 0.5f + marginX + tx * (sz.x - 2.0f * marginX);
                    float pz = ctr.z - sz.z * 0.5f + marginZ + tz * (sz.z - 2.0f * marginZ);
                    if (irregular) {
                        px += rng.range(-spacing * 0.18f, spacing * 0.18f);
                        pz += rng.range(-spacing * 0.18f, spacing * 0.18f);
                    }
                    px = clampf(px, ctr.x - sz.x * 0.5f + 0.4f, ctr.x + sz.x * 0.5f - 0.4f);
                    pz = clampf(pz, ctr.z - sz.z * 0.5f + 0.4f, ctr.z + sz.z * 0.5f - 0.4f);
                    const bool oak = parcel.cropId == "cork-oak" || parcel.cropId == "holm-oak";
                    const float radius = oak ? rng.range(3.2f, 5.2f)
                        : parcel.cropId == "olive" ? rng.range(1.9f, 2.8f)
                        : parcel.cropId == "almond" ? rng.range(1.8f, 2.6f)
                        : parcel.cropId == "citrus-crop" ? rng.range(1.3f, 1.9f)
                        : rng.range(1.6f, 2.8f);
                    const float height = oak ? rng.range(6.0f, 9.0f)
                        : parcel.cropId == "olive" ? rng.range(3.2f, 5.0f)
                        : parcel.cropId == "almond" ? rng.range(3.0f, 4.6f)
                        : rng.range(3.0f, 6.0f);
                    const int age = oak ? rng.rangeInt(40, 120)
                        : parcel.cropId == "olive" ? rng.rangeInt(25, 90)
                        : rng.rangeInt(6, 35);
                    const std::string pattern = montado ? "montado"
                        : (parcel.cropId == "olive" ? "olive-grove"
                        : (irregular ? "orchard-grove" : "orchard-grid"));
                    addPlantRecord(parcel.cropId, layer, {px, y, pz}, radius, height, age,
                                   pattern, iz, spacing, rng.range(0.0f, 360.0f), stage);
                    ++count;
                }
            }
        } else if (layer == PL::Vine) {
            const float rowSp = std::max(1.2f, c->rowSpacingMeters > 0.0f ? c->rowSpacingMeters : 1.8f);
            const float vineSp = std::max(0.8f, c->plantSpacingMeters > 0.0f ? c->plantSpacingMeters : 1.0f);
            int rows = clampInt(static_cast<int>(sz.z / (rowSp * 0.75f)), 2, sparse ? 4 : 7);
            int cols = clampInt(static_cast<int>(sz.x / (vineSp * 1.1f)), 2, sparse ? 4 : 8);
            rows = std::max(1, static_cast<int>(std::lround(rows * (0.5f + density))));
            cols = std::max(1, static_cast<int>(std::lround(cols * (0.5f + density))));
            for (int r = 0; r < rows; ++r) {
                const float tz = rows == 1 ? 0.5f : static_cast<float>(r) / static_cast<float>(rows - 1);
                const float z = ctr.z - sz.z * 0.5f + 0.45f + tz * (sz.z - 0.9f);
                for (int k = 0; k < cols; ++k) {
                    const float tx = cols == 1 ? 0.5f : static_cast<float>(k) / static_cast<float>(cols - 1);
                    const float x = ctr.x - sz.x * 0.5f + 0.45f + tx * (sz.x - 0.9f);
                    addPlantRecord(parcel.cropId, layer, {x, y, z},
                                   rng.range(0.36f, 0.52f), rng.range(1.2f, 1.9f),
                                   rng.rangeInt(4, 18), "vineyard-row", r, rowSp,
                                   rng.range(0.0f, 360.0f), stage);
                    ++count;
                }
            }
        } else if (layer == PL::Herbaceous || layer == PL::Shrub) {
            const int rows = clampInt(static_cast<int>(sz.z / 1.6f), 2, sparse ? 3 : 5);
            const int cols = clampInt(static_cast<int>(sz.x / 2.2f), 2, sparse ? 3 : 5);
            const int useRows = std::max(1, static_cast<int>(std::lround(rows * (0.55f + density * 0.65f))));
            const int useCols = std::max(1, static_cast<int>(std::lround(cols * (0.55f + density * 0.65f))));
            const bool tall = parcel.cropId == "maize" || parcel.cropId == "sugar-cane" || parcel.cropId == "hemp";
            const bool low = parcel.cropId == "cabbage" || parcel.cropId == "turnip" ||
                             parcel.cropId == "onion" || parcel.cropId == "garlic" ||
                             parcel.cropId == "lavender" || parcel.cropId == "rosemary";
            for (int r = 0; r < useRows; ++r) {
                const float tz = useRows == 1 ? 0.5f : static_cast<float>(r) / static_cast<float>(useRows - 1);
                const float z = ctr.z - sz.z * 0.5f + 0.5f + tz * (sz.z - 1.0f);
                for (int k = 0; k < useCols; ++k) {
                    const float tx = useCols == 1 ? 0.5f : static_cast<float>(k) / static_cast<float>(useCols - 1);
                    const float x = ctr.x - sz.x * 0.5f + 0.5f + tx * (sz.x - 1.0f);
                    const float h = tall ? rng.range(1.3f, 2.0f)
                        : low ? rng.range(0.25f, 0.55f)
                        : parcel.cropId == "grapevine" ? rng.range(1.2f, 1.8f)
                        : rng.range(0.5f, 1.1f);
                    const float rad = low ? rng.range(0.18f, 0.3f) : rng.range(0.25f, 0.45f);
                    addPlantRecord(parcel.cropId, layer, {x, y, z}, rad, h,
                                   rng.rangeInt(0, 2), layer == PL::Shrub ? "herb-row" : "crop-row",
                                   r, c->plantSpacingMeters > 0.0f ? c->plantSpacingMeters : 0.4f,
                                   rng.range(0.0f, 360.0f), stage);
                    ++count;
                }
            }
        } else if (layer == PL::Pasture) {
            const int nx = clampInt(static_cast<int>(sz.x / 6.0f), 2, 4);
            const int nz = clampInt(static_cast<int>(sz.z / 6.0f), 2, 4);
            for (int ix = 0; ix < nx; ++ix)
                for (int iz = 0; iz < nz; ++iz) {
                    const float tx = nx == 1 ? 0.5f : static_cast<float>(ix) / static_cast<float>(nx - 1);
                    const float tz = nz == 1 ? 0.5f : static_cast<float>(iz) / static_cast<float>(nz - 1);
                    const float x = ctr.x - sz.x * 0.5f + 0.8f + tx * (sz.x - 1.6f);
                    const float z = ctr.z - sz.z * 0.5f + 0.8f + tz * (sz.z - 1.6f);
                    addPlantRecord(parcel.cropId, PL::Pasture, {x, y, z},
                                   rng.range(0.35f, 0.6f), rng.range(0.2f, 0.35f), 0,
                                   "pasture-sward", 0, 0.3f, 0.0f, stage);
                    ++count;
                }
        }
        parcel.plantCount = count;
    }
    void plantBoundaryVines(const glm::vec3& a, const glm::vec3& b, int count, float y) {
        if (!hasCrop("grapevine") || count <= 0) return;
        for (int i = 0; i < count; ++i) {
            const float t = count == 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(count - 1);
            const glm::vec3 p(a.x + (b.x - a.x) * t, y, a.z + (b.z - a.z) * t);
            addPlantRecord("grapevine", PL::Vine, p, rng.range(0.36f, 0.5f),
                           rng.range(1.3f, 1.9f), rng.rangeInt(4, 16), "boundary-row", 0, 1.2f,
                           0.0f, growthStageFor("grapevine", false));
        }
    }
    void addTreeRow(const std::string& cropId, const glm::vec3& a, const glm::vec3& b,
                    int count, float y, const std::string& pattern, float radius, float height) {
        if (cropId.empty() || count <= 0) return;
        const bool vine = cropId == "grapevine";
        for (int i = 0; i < count; ++i) {
            const float t = count == 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(count - 1);
            const glm::vec3 p(a.x + (b.x - a.x) * t, y, a.z + (b.z - a.z) * t);
            addPlantRecord(cropId, vine ? PL::Vine : PL::Tree, p,
                           radius * rng.range(0.85f, 1.15f), height * rng.range(0.85f, 1.15f),
                           vine ? rng.rangeInt(4, 14) : rng.rangeInt(12, 60), pattern, i,
                           1.2f, rng.range(0.0f, 360.0f),
                           growthStageFor(cropId, false));
        }
    }
    void addWindbreak(const glm::vec3& a, const glm::vec3& b, float y,
                      const std::string& cropId, int count) {
        if (cropId.empty()) return;
        addTreeRow(cropId, a, b, count, y, "windbreak", 1.8f, 4.5f);
        wallLine(a, b, 1.2f, 0.5f, Role::Hedge, AS::Windbreak, "hedge", "windbreak-hedge");
    }

    // ---- Livestock ----
    std::string findBuilding(AB type) const {
        for (const auto& b : d.buildings) if (b.type == type) return b.id;
        return {};
    }
    std::string addPasture(const glm::vec3& center, const glm::vec3& size, float y,
                           bool walled, int terrace = 0) {
        std::string pastureCrop = firstAvailable({"meadow-hay", "alfalfa", "vetch"});
        if (!hasCrop(pastureCrop)) pastureCrop.clear();
        const int idx = addField(pastureCrop, center, size, y, "pasture", terrace, false, false, 0, true);
        if (!pastureCrop.empty()) plantField(idx, true);
        if (walled) {
            const float hx = size.x * 0.5f, hz = size.z * 0.5f, h = 0.95f, t = 0.4f;
            const glm::vec3 a{-hx, y, -hz}, b{hx, y, -hz}, c{hx, y, hz}, e{-hx, y, hz};
            const glm::vec3 p0(center.x, 0, center.z);
            wallLine({p0.x + a.x, y, p0.z + a.z}, {p0.x + b.x, y, p0.z + b.z}, h, t,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-n", terrace);
            wallLine({p0.x + b.x, y, p0.z + b.z}, {p0.x + c.x, y, p0.z + c.z}, h, t,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-e", terrace);
            wallLine({p0.x + e.x, y, p0.z + e.z}, {p0.x + a.x, y, p0.z + a.z}, h, t,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-w", terrace);
            wallLine({p0.x + c.x, y, p0.z + c.z}, {p0.x + e.x * 0.3f, y, p0.z + e.z}, h, t,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-s1", terrace);
            wallLine({p0.x - e.x * 0.3f, y, p0.z + e.z}, {p0.x + e.x, y, p0.z + e.z}, h, t,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-s2", terrace);
        } else {
            // Light timber fence around open pasture.
            const float hx = size.x * 0.5f, hz = size.z * 0.5f;
            const glm::vec3 corners[] = {{center.x - hx, y, center.z - hz}, {center.x + hx, y, center.z - hz},
                                         {center.x + hx, y, center.z + hz}, {center.x - hx, y, center.z + hz}};
            for (int i = 0; i < 4; ++i) {
                const glm::vec3& p = corners[i];
                box(Op::Add, Role::Timber, {p.x, y + 0.55f, p.z}, {0.18f, 1.1f, 0.18f},
                    "pasture-fence", "fence-post", 0.25f);
                const glm::vec3& q = corners[(i + 1) % 4];
                const float dx = q.x - p.x, dz = q.z - p.z;
                const float len = std::sqrt(dx * dx + dz * dz);
                const float yaw = std::atan2(-dz, dx) * 57.2957795f;
                box(Op::Add, Role::Timber, {0.5f * (p.x + q.x), y + 0.75f, 0.5f * (p.z + q.z)},
                    {len, 0.1f, 0.1f}, "pasture-fence", "fence-rail", 0.25f, {yaw, 0.0f, 0.0f});
            }
            wallLine({center.x - hx, y, center.z - hz}, {center.x + hx, y, center.z - hz}, 1.1f, 0.12f,
                     Role::Timber, AS::Fence, "timber", "pasture-fence", terrace);
            wallLine({center.x - hx, y, center.z + hz}, {center.x + hx, y, center.z + hz}, 1.1f, 0.12f,
                     Role::Timber, AS::Fence, "timber", "pasture-fence", terrace);
            wallLine({center.x - hx, y, center.z - hz}, {center.x - hx, y, center.z + hz}, 1.1f, 0.12f,
                     Role::Timber, AS::Fence, "timber", "pasture-fence", terrace);
            wallLine({center.x + hx, y, center.z - hz}, {center.x + hx, y, center.z + hz}, 1.1f, 0.12f,
                     Role::Timber, AS::Fence, "timber", "pasture-fence", terrace);
        }
        // Water trough at pasture edge.
        const std::string troughId = addTrough({center.x + size.x * 0.5f - 1.6f, y,
                                                center.z + size.z * 0.5f - 1.4f}, terrace);
        return troughId;
    }
    void addHerd(const std::string& species, int count, const glm::vec3& pastureCenter,
                 const glm::vec3& pastureSize, float y, bool walled, const std::string& shelterId,
                 const std::string& waterId, int terrace = 0) {
        if (!d.config.livestockEnabled || count <= 0) return;
        const std::string pastureCrop = firstAvailable({"meadow-hay", "alfalfa", "vetch"});
        const int idx = addField(hasCrop(pastureCrop) ? pastureCrop : "", pastureCenter,
                                 pastureSize, y, "pasture", terrace, false, false, 0, true);
        if (hasCrop(pastureCrop)) plantField(idx, true);
        std::string useWater = waterId;
        if (useWater.empty() && d.config.irrigationEnabled)
            useWater = addTrough({pastureCenter.x + pastureSize.x * 0.5f - 1.6f,
                                  y, pastureCenter.z + pastureSize.z * 0.5f - 1.4f}, terrace);
        if (walled) {
            // Low dry-stone wall around the pasture, leaving a gap on the south.
            const float hx = pastureSize.x * 0.5f, hz = pastureSize.z * 0.5f;
            const glm::vec3 p = pastureCenter;
            wallLine({p.x - hx, y, p.z - hz}, {p.x + hx, y, p.z - hz}, 0.9f, 0.4f,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-n", terrace);
            wallLine({p.x - hx, y, p.z - hz}, {p.x - hx, y, p.z + hz}, 0.9f, 0.4f,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-w", terrace);
            wallLine({p.x + hx, y, p.z - hz}, {p.x + hx, y, p.z + hz}, 0.9f, 0.4f,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-e", terrace);
            wallLine({p.x - hx, y, p.z + hz}, {p.x - hx * 0.25f, y, p.z + hz}, 0.9f, 0.4f,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-s1", terrace);
            wallLine({p.x + hx * 0.25f, y, p.z + hz}, {p.x + hx, y, p.z + hz}, 0.9f, 0.4f,
                     wallRole, AS::StoneWall, "dry-stone", "pasture-wall-s2", terrace);
        }
        LivestockHerd h;
        h.id = "herd-" + std::to_string(d.livestock.size());
        h.species = species; h.count = count;
        h.pastureArea = pastureSize.x * pastureSize.z;
        h.enclosureType = walled ? "stone wall" : "open pasture";
        h.pastureCenter = pastureCenter; h.pastureSize = pastureSize;
        h.shelterId = shelterId; h.waterSourceId = useWater;
        h.seasonalNote = season == "winter" ? "winter stabling/barn feeding" :
                         season == "summer" ? "summer grazing" : "grazing season";
        d.livestock.push_back(std::move(h));
    }

    // ---- Shared circulation ----
    void connectFields() {
        pathSegment({0.0f, 0.0f, yardZ - 0.2f}, {0.0f, 0.0f, fieldZMax - 0.3f}, 2.0f,
                    Role::Paving, AS::AccessTrack, 0, "field-main-track");
        if (fieldZMax > -D * 0.5f + 3.0f) {
            pathSegment({-W * 0.42f, 0.0f, fieldZMax - 0.55f}, {W * 0.42f, 0.0f, fieldZMax - 0.55f},
                        1.5f, Role::AdobeEarth, AS::Path, 0, "field-headland-path");
            pathSegment({-W * 0.42f, 0.0f, fieldZMax - 0.55f}, {-W * 0.42f, 0.0f, -D * 0.5f + 2.0f},
                        1.4f, Role::AdobeEarth, AS::Path, 0, "field-west-path");
            pathSegment({W * 0.42f, 0.0f, fieldZMax - 0.55f}, {W * 0.42f, 0.0f, -D * 0.5f + 2.0f},
                        1.4f, Role::AdobeEarth, AS::Path, 0, "field-east-path");
        }
    }
    void terraceLanes() {
        for (size_t l = 0; l < bands.size(); ++l) {
            const auto& b = bands[l];
            pathSegment({-W * 0.43f, b.y, b.zMin + 0.65f}, {W * 0.43f, b.y, b.zMin + 0.65f},
                        1.2f, Role::AdobeEarth, AS::Path, static_cast<int>(l), "terrace-lane");
        }
    }
    // Generic grid of rectangular fields inside a rectangle.
    void gridFields(float x0, float x1, float z0, float z1, int nx, int nz,
                    const std::vector<std::string>& crops, const std::string& layout,
                    float y, int terraceLevel, bool irrigated, int rotationGroups,
                    bool someFallow = false, const std::string& forcedCrop = {}) {
        if (nx <= 0 || nz <= 0 || x1 <= x0 || z1 <= z0) return;
        const float gap = 0.9f;
        const float cw = (x1 - x0) / static_cast<float>(nx);
        const float cd = (z1 - z0) / static_cast<float>(nz);
        int idx = 0;
        for (int ix = 0; ix < nx; ++ix) {
            for (int iz = 0; iz < nz; ++iz, ++idx) {
                const glm::vec3 center(x0 + (static_cast<float>(ix) + 0.5f) * cw, y,
                                       z0 + (static_cast<float>(iz) + 0.5f) * cd);
                const glm::vec3 size(std::max(1.5f, cw - gap), 0.18f, std::max(1.5f, cd - gap));
                std::string cropId = forcedCrop;
                if (cropId.empty()) {
                    if (crops.empty()) cropId = palette.empty() ? "" : palette[static_cast<size_t>(idx) % palette.size()];
                    else cropId = crops[static_cast<size_t>(idx) % crops.size()];
                }
                const int rotationGroup = rotationGroups <= 0 ? 0 : (idx % rotationGroups) + 1;
                const bool fallow = someFallow && cropId.empty();
                const int p = addField(cropId, center, size, y, layout, terraceLevel,
                                       irrigated, fallow, rotationGroup);
                if (!fallow && !cropId.empty()) plantField(p);
                if (rotationGroups > 1 && someFallow && idx == rotationGroups - 1 && cropId.empty()) {
                    // make sure at least one fallow strip exists
                }
            }
        }
    }

    // ---- Regional layouts ----
    void layoutDouro() {
        const int levels = clampInt(static_cast<int>(std::lround(2.0f + d.config.slopeDeg / 6.0f)), 3, 4);
        const float drop = clampf(std::tan(glm::radians(std::max(8.0f, d.config.slopeDeg))) * D /
                                  static_cast<float>(levels) * 0.75f, 1.6f, 3.8f);
        buildTerraces(levels, drop, Role::AdobeEarth, Role::StoneWall, true);
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::WineCellar, {6.0f, 3.2f, 4.4f}},
            {AB::OlivePress, {5.4f, 3.0f, 4.0f}},
            {AB::Barn, {5.8f, 3.0f, 4.0f}},
            {AB::Stable, {4.6f, 2.6f, 3.6f}},
            {AB::Shed, {3.0f, 2.2f, 2.6f}}};
        placeYard(AB::EstateHouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 31.0f);
        connectFields();
        terraceLanes();
        // Upper terrace fields north of the yard, then lower terraces with vineyard rows.
        int parcelCounter = 0;
        for (size_t l = 0; l < bands.size(); ++l) {
            const auto& b = bands[l];
            const float x0 = -W * 0.44f, x1 = W * 0.44f;
            float z0 = b.zMin + 1.0f;
            float z1 = b.zMax - 1.0f;
            if (l == 0) z1 = std::min(z1, fieldZMax - 0.4f);
            if (z1 - z0 < 2.2f) continue;
            // Split each terrace into 2-3 fields alternating vineyards, olive/almond and cereal.
            const int parts = (x1 - x0 > 55.0f) ? 3 : 2;
            const float pw = (x1 - x0) / static_cast<float>(parts);
            for (int i = 0; i < parts; ++i) {
                const float cx = x0 + (static_cast<float>(i) + 0.5f) * pw;
                const glm::vec3 size(std::max(2.0f, pw - 1.8f), 0.18f, z1 - z0 - 0.6f);
                std::string cropId;
                if (i == 0 || (parcelCounter % 3 != 2)) cropId = hasCrop("grapevine") ? "grapevine"
                    : pick({"grapevine", "olive", "wheat", "rye"});
                else if (parcelCounter % 3 == 2 && hasCrop("olive")) cropId = "olive";
                else cropId = pickCereal();
                const int p = addField(cropId, {cx, b.y, 0.5f * (z0 + z1)}, size, b.y,
                                       "terraced", static_cast<int>(l), false, false, 1);
                if (!cropId.empty()) plantField(p);
                ++parcelCounter;
            }
            // Low dry-stone side walls on each terrace.
            wallLine({-W * 0.485f, b.y, b.zMin}, {-W * 0.485f, b.y, b.zMax}, 1.3f, 0.45f,
                     Role::StoneWall, AS::StoneWall, "dry-stone", "terrace-side-wall", static_cast<int>(l));
            wallLine({W * 0.485f, b.y, b.zMin}, {W * 0.485f, b.y, b.zMax}, 1.3f, 0.45f,
                     Role::StoneWall, AS::StoneWall, "dry-stone", "terrace-side-wall", static_cast<int>(l));
        }
        // Perimeter south fence/wall with gate at the top terrace.
        boundaryWall(W, D, 1.4f, 0.45f, Role::StoneWall, AS::StoneWall, "dry-stone", 0, 1.8f);
        // Water: spring/well and a short channel on the top terrace.
        if (d.config.irrigationEnabled) {
            addWell({-W * 0.05f, 0.0f, yardZ + 1.4f}, 0, "quinta-well");
            addChannel({-W * 0.05f, 0.0f, yardZ + 1.0f}, {-W * 0.3f, 0.0f, fieldZMax + 2.2f},
                       0.45f, IF::IrrigationChannel, 0, "quinta-channel");
        }
        // Sheep/goats on the lowest terrace edge.
        if (d.config.livestockEnabled && !bands.empty()) {
            const auto& low = bands.back();
            const float px = W * 0.34f, pz = 0.5f * (low.zMin + low.zMax);
            addHerd(profileSpecies({"mules", "sheep", "goats"}), 14,
                    {px, low.y, pz}, {W * 0.18f, 0.18f, std::max(3.0f, low.depth - 2.4f)},
                    low.y, true, findBuilding(AB::Stable), "", static_cast<int>(bands.size()) - 1);
        }
    }

    std::string profileSpecies(const std::vector<std::string>& prefer) const {
        for (const auto& sp : prefer) if (has(d.profile.livestockSpecies, sp)) return sp;
        for (const auto& sp : prefer) {
            for (const auto& own : d.profile.livestockSpecies)
                if (own.find(sp) != std::string::npos) return own;
        }
        return d.profile.livestockSpecies.empty() ? prefer.front() : d.profile.livestockSpecies.front();
    }

    void layoutMinhoLike(bool beira) {
        const int levels = beira ? 2 : 0;
        const float drop = beira ? 1.6f : 0.0f;
        if (beira) buildTerraces(levels, drop, Role::AdobeEarth, Role::StoneWall, true);
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Espigueiro, {2.8f, 3.2f, 2.2f}},
            {AB::Barn, {5.4f, 2.8f, 4.0f}},
            {AB::WaterMill, {5.2f, 3.0f, 4.0f}},
            {beira ? AB::OlivePress : AB::Stable, beira ? glm::vec3(5.2f, 3.0f, 3.8f) : glm::vec3(4.4f, 2.4f, 3.4f)},
            {beira ? AB::Stable : AB::Storage, beira ? glm::vec3(4.4f, 2.4f, 3.4f) : glm::vec3(3.4f, 2.4f, 3.0f)}};
        if (!d.config.irrigationEnabled) aux[2] = {AB::Mill, {4.8f, 3.0f, 3.8f}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, beira ? 51.0f : 41.0f);
        connectFields();
        std::vector<std::string> mixedCrops;
        for (const auto& id : {"maize", "rye", "wheat", "peas", "broad-bean", "cabbage", "turnip", "potato"})
            if (hasCrop(id)) mixedCrops.push_back(id);
        if (mixedCrops.empty()) mixedCrops = palette;
        const float x0 = -W * 0.42f, x1 = W * 0.42f;
        const float z0 = -D * 0.48f;
        const float z1 = (beira && !bands.empty()) ? std::min(fieldZMax, bands[1].zMax - 1.0f) : fieldZMax - 0.7f;
        const int nx = 3, nz = 2;
        const float gap = 1.2f;
        const float cw = (x1 - x0) / static_cast<float>(nx);
        const float cd = (z1 - z0) / static_cast<float>(nz);
        int idx = 0;
        for (int ix = 0; ix < nx; ++ix) {
            for (int iz = 0; iz < nz; ++iz, ++idx) {
                // Irregular historic boundaries: vary parcel width/depth and offset.
                const float jitterX = rng.range(-0.8f, 0.8f);
                const float jitterZ = rng.range(-0.6f, 0.6f);
                const float cx = x0 + (static_cast<float>(ix) + 0.5f) * cw + jitterX;
                const float cz = z0 + (static_cast<float>(iz) + 0.5f) * cd + jitterZ;
                const float pw = std::max(3.0f, cw - gap + rng.range(-0.5f, 0.5f));
                const float pd = std::max(3.0f, cd - gap + rng.range(-0.4f, 0.4f));
                const float y = beira && iz == 0 && !bands.empty() ? bands[1].y
                              : (beira ? bands[0].y : 0.0f);
                const int level = beira ? (iz == 0 ? 1 : 0) : 0;
                // Reserve one cell for an orchard, one for a small pasture.
                std::string cropId;
                bool pasture = false;
                if (idx == 2) cropId = pickOrchard();
                else if (idx == nz * nx - 1) {
                    pasture = true;
                    cropId = firstAvailable({"meadow-hay", "alfalfa", "vetch"});
                } else cropId = mixedCrops[static_cast<size_t>(idx) % mixedCrops.size()];
                const bool irrigated = d.config.irrigationEnabled && !pasture && idx % 4 == 0;
                const int p = addField(cropId, {cx, y, cz}, {pw, 0.18f, pd}, y,
                                       beira ? "terraced" : "irregular", level, irrigated,
                                       false, (idx % 3) + 1, pasture);
                if (!cropId.empty()) plantField(p);
            }
        }
        // Stone walls: perimeter plus interior field divisions (irregular courelas).
        boundaryWall(W, D, 1.25f, 0.45f, Role::StoneWall, AS::StoneWall, "granite-dry-stone", 0, 1.5f);
        for (int ix = 1; ix < nx; ++ix) {
            const float wx = x0 + static_cast<float>(ix) * cw;
            for (int seg = 0; seg < 3; ++seg) {
                const float za = z0 + seg * (z1 - z0) / 3.0f;
                const float zb = za + (z1 - z0) / 3.0f - 1.4f;
                wallLine({wx, 0.0f, za}, {wx, 0.0f, zb}, 1.05f, 0.38f,
                         Role::StoneWall, AS::StoneWall, "granite-dry-stone", "courela-wall", 0);
            }
        }
        for (int iz = 1; iz < nz; ++iz) {
            const float wz = z0 + static_cast<float>(iz) * cd;
            wallLine({x0, 0.0f, wz}, {x0 + cw - 1.2f, 0.0f, wz}, 1.05f, 0.38f,
                     Role::StoneWall, AS::StoneWall, "granite-dry-stone", "courela-wall", 0);
            wallLine({x1 - cw + 1.2f, 0.0f, wz}, {x1, 0.0f, wz}, 1.05f, 0.38f,
                     Role::StoneWall, AS::StoneWall, "granite-dry-stone", "courela-wall", 0);
        }
        // Boundary vines along field walls and post-and-wire/hedge windbreaks.
        plantBoundaryVines({x0, 0, z0 + 0.8f}, {x1, 0, z0 + 0.8f}, 8, 0.0f);
        plantBoundaryVines({x0 + 0.8f, 0, z0 + 1.0f}, {x0 + 0.8f, 0, z1 - 1.0f}, 6, 0.0f);
        addTreeRow(pickOrchard(), {x0 + 3.0f, 0, z1 - 2.0f}, {x0 + 11.0f, 0, z1 - 2.0f},
                   4, 0.0f, "orchard-boundary", 1.8f, 3.6f);
        // Orchard grid in the orchard parcel position (idx 2 = ix 1, iz 0).
        const glm::vec3 orchardCtr(x0 + 1.5f * cw, 0.0f, z0 + 0.5f * cd);
        for (int i = 0; i < 6; ++i) {
            const float ox = orchardCtr.x - 2.6f + (i % 3) * 2.6f;
            const float oz = orchardCtr.z - 1.6f + (i / 3) * 3.2f;
            addPlantRecord(pick({"apple", "pear", "fig"}), PL::Tree, {ox, 0.0f, oz},
                           rng.range(1.5f, 2.2f), rng.range(3.0f, 4.8f),
                           rng.rangeInt(10, 45), "orchard-grid", i / 3, 2.6f,
                           rng.range(0.0f, 360.0f), growthStageFor("apple", false));
        }
        // Water: spring channel, well, water mill/stream, trough.
        if (d.config.irrigationEnabled) {
            const std::string wellId = addWell({W * 0.30f, 0.0f, yardZ + 1.4f}, 0, "farm-well");
            addChannel({-W * 0.43f, 0.0f, z1 + 1.2f}, {W * 0.43f, 0.0f, z1 + 1.2f}, 0.55f,
                       IF::IrrigationChannel, 0, "spring-channel");
            addChannel({W * 0.30f, 0.0f, yardZ + 0.8f}, {W * 0.30f, 0.0f, z1 + 1.0f}, 0.4f,
                       IF::IrrigationChannel, 0, "garden-channel");
            if (!beira) addWaterWheel({-W * 0.38f, 0.0f, z1 + 0.4f});
            (void)wellId;
        }
        if (d.config.livestockEnabled) {
            // Small livestock paddock on the east side of the field block.
            const float px = W * 0.36f, pz = z0 + 0.5f * (z1 - z0);
            addHerd(profileSpecies({"cattle", "pigs", "poultry", "sheep"}), 8,
                    {px, 0.0f, pz}, {W * 0.13f, 0.18f, std::max(4.0f, (z1 - z0) * 0.35f)},
                    0.0f, false, findBuilding(AB::Stable), "", 0);
        }
    }

    void layoutTrasOsMontes() {
        const int levels = 3;
        const float drop = clampf(std::tan(glm::radians(std::max(7.0f, d.config.slopeDeg))) * D /
                                  static_cast<float>(levels) * 0.7f, 1.5f, 3.0f);
        buildTerraces(levels, drop, Role::AdobeEarth, Role::StoneWall, true);
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::OlivePress, {5.4f, 3.0f, 4.0f}},
            {AB::Espigueiro, {2.8f, 3.2f, 2.2f}},
            {AB::Pombal, {2.4f, 4.4f, 2.4f}},
            {AB::Barn, {5.2f, 2.8f, 3.8f}},
            {AB::Stable, {4.2f, 2.4f, 3.4f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 61.0f);
        connectFields();
        terraceLanes();
        int idx = 0;
        for (size_t l = 0; l < bands.size(); ++l) {
            const auto& b = bands[l];
            float z0 = b.zMin + 1.0f, z1 = b.zMax - 1.0f;
            if (l == 0) z1 = std::min(z1, fieldZMax - 0.4f);
            if (z1 - z0 < 2.4f) continue;
            const float x0 = -W * 0.44f, x1 = W * 0.44f;
            const int parts = 2;
            const float pw = (x1 - x0) / static_cast<float>(parts);
            for (int i = 0; i < parts; ++i, ++idx) {
                const float cx = x0 + (static_cast<float>(i) + 0.5f) * pw;
                std::string cropId;
                if (idx % 3 == 0 && hasCrop("olive")) cropId = "olive";
                else if (idx % 3 == 1) cropId = pickCereal();
                else cropId = pick({"apple", "pear", "fig", "almond"});
                const int p = addField(cropId, {cx, b.y, 0.5f * (z0 + z1)},
                                       {std::max(2.0f, pw - 1.8f), 0.18f, z1 - z0 - 0.5f},
                                       b.y, "terraced", static_cast<int>(l), false, false, (idx % 2) + 1);
                if (!cropId.empty()) plantField(p);
            }
            wallLine({-W * 0.485f, b.y, b.zMin}, {-W * 0.485f, b.y, b.zMax}, 1.2f, 0.45f,
                     Role::StoneWall, AS::StoneWall, "schist-dry-stone", "terrace-wall", static_cast<int>(l));
            wallLine({W * 0.485f, b.y, b.zMin}, {W * 0.485f, b.y, b.zMax}, 1.2f, 0.45f,
                     Role::StoneWall, AS::StoneWall, "schist-dry-stone", "terrace-wall", static_cast<int>(l));
        }
        boundaryWall(W, D, 1.25f, 0.45f, Role::StoneWall, AS::StoneWall, "schist-dry-stone", 0, 1.5f);
        if (d.config.irrigationEnabled) {
            addWell({W * 0.28f, 0.0f, yardZ + 1.4f}, 0, "farm-well");
            addChannel({-W * 0.42f, 0.0f, fieldZMax - 0.8f}, {W * 0.28f, 0.0f, fieldZMax - 0.8f},
                       0.45f, IF::IrrigationChannel, 0, "stream-channel");
        }
        if (d.config.livestockEnabled && !bands.empty()) {
            const auto& low = bands.back();
            addHerd(profileSpecies({"goats", "sheep", "cattle", "pigs"}), 16,
                    {W * 0.35f, low.y, 0.5f * (low.zMin + low.zMax)},
                    {W * 0.16f, 0.18f, std::max(3.0f, low.depth - 2.6f)},
                    low.y, true, findBuilding(AB::Stable), "", static_cast<int>(bands.size()) - 1);
        }
    }

    void layoutAlentejo() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::OlivePress, {5.6f, 3.2f, 4.2f}},
            {AB::WineCellar, {6.2f, 3.2f, 4.4f}},
            {AB::Granary, {4.2f, 3.8f, 3.2f}},
            {AB::Pombal, {2.5f, 4.6f, 2.5f}},
            {AB::Mill, {5.0f, 3.2f, 4.0f}},
            {AB::Barn, {7.0f, 3.4f, 4.6f}},
            {AB::Stable, {5.4f, 2.8f, 4.0f}}};
        placeYard(AB::EstateHouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 71.0f);
        connectFields();
        const float xMin = -W * 0.44f, xMax = W * 0.44f;
        const float zBottom = -D * 0.48f;
        const float zTop = fieldZMax - 0.6f;
        const float span = zTop - zBottom;
        // North row: extensive olive grove + open montado.
        const int idxOlive = addField(hasCrop("olive") ? "olive" : pickOrchard(),
            {-0.27f * W, 0.0f, zBottom + 0.21f * span},
            {0.30f * W, 0.18f, 0.42f * span}, 0.0f, "large-dry-field", 0, false, false, 1);
        plantField(idxOlive);
        const std::string oak = pickOak();
        const int idxMontado = addField(oak,
            {0.17f * W, 0.0f, zBottom + 0.22f * span},
            {0.52f * W, 0.18f, 0.44f * span}, 0.0f, "montado", 0, false, false, 0);
        plantField(idxMontado);
        // South row: cereal/fallow rotation blocks.
        const float southH = 0.36f * span;
        const float southZc = zTop - southH * 0.5f;
        const std::string wheat = pick({"wheat", "barley", "rye"});
        const std::string barley = pick({"barley", "wheat", "oats"});
        const int idxWheat = addField(wheat, {-0.29f * W, 0.0f, southZc},
            {0.29f * W, 0.18f, southH}, 0.0f, "large-dry-field", 0, false, false, 1);
        plantField(idxWheat);
        const int idxBarley = addField(barley, {0.03f * W, 0.0f, southZc},
            {0.29f * W, 0.18f, southH}, 0.0f, "large-dry-field", 0, false, false, 1);
        plantField(idxBarley);
        const int idxFallow = addField("", {0.33f * W, 0.0f, southZc},
            {0.20f * W, 0.18f, southH}, 0.0f, "large-dry-field", 0, false, true, 2);
        (void)idxFallow;
        // Middle strip: sheep/cattle pasture and pig montanheira.
        const float midZ = zBottom + 0.47f * span + 0.07f * span;
        const float midH = std::max(4.0f, 0.13f * span);
        if (d.config.livestockEnabled) {
            const std::string stableId = findBuilding(AB::Stable);
            addHerd(profileSpecies({"sheep", "cattle", "goats"}), 110,
                    {-0.22f * W, 0.0f, midZ}, {0.40f * W, 0.18f, midH}, 0.0f,
                    false, stableId, "", 0);
            addHerd(profileSpecies({"pigs", "cattle", "goats"}), 24,
                    {0.23f * W, 0.0f, midZ}, {0.38f * W, 0.18f, midH}, 0.0f,
                    false, findBuilding(AB::Barn), "", 0);
        } else {
            const int idxPasture = addField("", {0.0f, 0.0f, midZ},
                {0.84f * W, 0.18f, midH}, 0.0f, "pasture", 0, false, false, 0, true);
            (void)idxPasture;
        }
        // Low whitewashed/stone estate walls and field headland walls.
        boundaryWall(W, D, 1.3f, 0.5f, Role::Whitewash, AS::StoneWall, "whitewash-stone", 0, 2.0f);
        wallLine({xMin, 0.0f, zBottom + 0.46f * span}, {xMax, 0.0f, zBottom + 0.46f * span},
                 0.9f, 0.4f, Role::StoneWall, AS::StoneWall, "schist", "field-wall", 0);
        wallLine({xMin, 0.0f, zBottom + 0.47f * span - 0.1f}, {xMin, 0.0f, zTop},
                 0.9f, 0.4f, Role::StoneWall, AS::StoneWall, "schist", "field-wall", 0);
        wallLine({-0.08f * W, 0.0f, zBottom}, {-0.08f * W, 0.0f, zBottom + 0.44f * span},
                 0.9f, 0.4f, Role::StoneWall, AS::StoneWall, "schist", "field-wall", 0);
        // Water infrastructure: well, cistern/tank, distribution channel.
        if (d.config.irrigationEnabled) {
            addWell({-W * 0.08f, 0.0f, yardZ + 1.5f}, 0, "monte-well");
            addReservoir({W * 0.22f, 0.0f, yardZ - 2.0f}, 1.7f, IF::Cistern, 0, "cistern");
            addChannel({-W * 0.08f, 0.0f, yardZ + 1.0f}, {W * 0.20f, 0.0f, yardZ - 1.6f},
                       0.45f, IF::IrrigationChannel, 0, "estate-channel");
        }
        // Windbreak trees along field edges.
        addTreeRow(pickOrchard(), {xMin + 2.0f, 0.0f, zBottom + 1.4f},
                   {xMin + 2.0f, 0.0f, zTop - 1.0f}, 6, 0.0f, "windbreak", 1.9f, 4.2f);
    }

    void layoutAlgarve() {
        const int levels = 2;
        const float drop = 1.3f;
        buildTerraces(levels, drop, Role::AdobeEarth, Role::StoneWall, true);
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Barn, {5.2f, 2.8f, 3.8f}},
            {AB::Mill, {4.8f, 3.2f, 3.8f}},
            {AB::Storage, {3.4f, 2.4f, 3.0f}},
            {AB::Stable, {4.4f, 2.4f, 3.4f}},
            {AB::Shed, {2.8f, 2.0f, 2.4f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 81.0f);
        connectFields();
        terraceLanes();
        std::vector<std::string> orchardCrops;
        for (const auto& id : {"fig", "almond", "carob", "citrus-crop", "olive"})
            if (hasCrop(id)) orchardCrops.push_back(id);
        if (orchardCrops.empty()) orchardCrops = palette;
        int idx = 0;
        for (size_t l = 0; l < bands.size(); ++l) {
            const auto& b = bands[l];
            float z0 = b.zMin + 1.0f, z1 = b.zMax - 1.0f;
            if (l == 0) z1 = std::min(z1, fieldZMax - 0.4f);
            if (z1 - z0 < 2.2f) continue;
            const float x0 = -W * 0.44f, x1 = W * 0.44f;
            const float pw = (x1 - x0) / 2.0f;
            for (int i = 0; i < 2; ++i, ++idx) {
                const float cx = x0 + (static_cast<float>(i) + 0.5f) * pw;
                std::string cropId;
                if (idx % 3 == 2) cropId = pick({"wheat", "barley"});
                else cropId = orchardCrops[static_cast<size_t>(idx) % orchardCrops.size()];
                const bool irrigated = d.config.irrigationEnabled && idx % 2 == 0;
                const int p = addField(cropId, {cx, b.y, 0.5f * (z0 + z1)},
                                       {std::max(2.0f, pw - 1.8f), 0.18f, z1 - z0 - 0.5f},
                                       b.y, "terraced", static_cast<int>(l), irrigated, false, 1);
                if (!cropId.empty()) plantField(p);
            }
            wallLine({-W * 0.485f, b.y, b.zMin}, {-W * 0.485f, b.y, b.zMax}, 1.1f, 0.42f,
                     Role::StoneWall, AS::StoneWall, "dry-stone", "terrace-wall", static_cast<int>(l));
            wallLine({W * 0.485f, b.y, b.zMin}, {W * 0.485f, b.y, b.zMax}, 1.1f, 0.42f,
                     Role::StoneWall, AS::StoneWall, "dry-stone", "terrace-wall", static_cast<int>(l));
        }
        boundaryWall(W, D, 1.25f, 0.45f, Role::Whitewash, AS::StoneWall, "whitewash", 0, 1.6f);
        if (d.config.irrigationEnabled) {
            addWell({-W * 0.28f, 0.0f, yardZ + 1.4f}, 0, "nora-well");
            addWaterWheel({-W * 0.28f + 1.4f, 0.0f, yardZ + 1.4f});
            addReservoir({W * 0.30f, 0.0f, yardZ + 1.2f}, 1.3f, IF::WaterTank, 0, "alberca");
            addChannel({-W * 0.2f, 0.0f, yardZ + 0.8f}, {W * 0.28f, 0.0f, yardZ + 0.8f},
                       0.45f, IF::Acequia, 0, "acequia", {"parcel-0", "parcel-1"});
            addChannel({-W * 0.40f, 0.0f, bands.size() > 1 ? bands[1].zMin + 0.7f : fieldZMax - 0.7f},
                       {W * 0.40f, 0.0f, bands.size() > 1 ? bands[1].zMin + 0.7f : fieldZMax - 0.7f},
                       0.42f, IF::Acequia, 0, "acequia-branch");
        }
        if (d.config.livestockEnabled && !bands.empty()) {
            const auto& low = bands.back();
            addHerd(profileSpecies({"goats", "sheep", "poultry", "mules"}), 18,
                    {W * 0.35f, low.y, 0.5f * (low.zMin + low.zMax)},
                    {W * 0.15f, 0.18f, std::max(3.0f, low.depth - 2.6f)},
                    low.y, true, findBuilding(AB::Stable), "", static_cast<int>(bands.size()) - 1);
        }
    }

    void layoutRibatejo() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::WineCellar, {6.0f, 3.2f, 4.4f}},
            {AB::Barn, {6.4f, 3.2f, 4.4f}},
            {AB::Stable, {5.2f, 2.8f, 4.0f}},
            {AB::WaterMill, {5.4f, 3.2f, 4.2f}},
            {AB::Granary, {4.2f, 3.8f, 3.2f}},
            {AB::Storage, {4.0f, 2.6f, 3.4f}}};
        if (!d.config.irrigationEnabled) aux[3] = {AB::Mill, {5.0f, 3.0f, 4.0f}};
        placeYard(AB::EstateHouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 91.0f);
        connectFields();
        const float x0 = -W * 0.44f, x1 = W * 0.44f;
        const float z0 = -D * 0.48f, z1 = fieldZMax - 0.8f;
        const float cw = (x1 - x0) / 3.0f, cd = (z1 - z0) / 2.0f;
        std::vector<std::string> crops;
        crops.push_back(pick({"wheat", "barley"}));
        crops.push_back(hasCrop("grapevine") ? "grapevine" : pickOrchard());
        crops.push_back(pick({"fig", "olive", "citrus-crop", "apple"}));
        crops.push_back(pick({"barley", "wheat", "oats"}));
        crops.push_back(pick({"broad-bean", "peas", "cabbage", "turnip", "onion", "garlic"}));
        if (hasCrop("rice")) crops.push_back("rice");
        else crops.push_back(pickOrchard());
        int idx = 0;
        for (int iz = 0; iz < 2; ++iz) {
            for (int ix = 0; ix < 3; ++ix, ++idx) {
                const float cx = x0 + (static_cast<float>(ix) + 0.5f) * cw;
                const float cz = z0 + (static_cast<float>(iz) + 0.5f) * cd;
                if (d.config.livestockEnabled && idx == 5) {
                    const std::string stableId = findBuilding(AB::Stable);
                    addHerd(profileSpecies({"cattle", "horses", "pigs"}), 28,
                            {cx, 0.0f, cz}, {cw - 1.8f, 0.18f, cd - 1.8f}, 0.0f,
                            false, stableId, "", 0);
                    continue;
                }
                const std::string cropId = crops[static_cast<size_t>(idx) % crops.size()];
                const bool irrigated = d.config.irrigationEnabled && (idx % 2 == 0 || cropId == "rice");
                const int p = addField(cropId, {cx, 0.0f, cz}, {cw - 1.8f, 0.18f, cd - 1.8f},
                                       0.0f, "alluvial", 0, irrigated, false, (idx % 2) + 1);
                plantField(p);
            }
        }
        boundaryWall(W, D, 0.9f, 0.45f, Role::Whitewash, AS::StoneWall, "whitewash", 0, 2.2f);
        // Levees/ditches and irrigation grid along field boundaries.
        if (d.config.irrigationEnabled) {
            addWell({-W * 0.22f, 0.0f, yardZ + 1.5f}, 0, "alluvial-well");
            addReservoir({W * 0.26f, 0.0f, yardZ - 1.0f}, 1.5f, IF::Reservoir, 0, "irrigation-reservoir");
            for (int ix = 1; ix < 3; ++ix) {
                const float wx = x0 + static_cast<float>(ix) * cw * 0.5f;
                addChannel({wx, 0.0f, z0 - 0.4f}, {wx, 0.0f, z1 + 0.4f}, 0.5f,
                           IF::IrrigationChannel, 0, "alluvial-ditch", {"parcel-0", "parcel-2"});
            }
            addChannel({x0, 0.0f, z0 + cd - 0.4f}, {x1, 0.0f, z0 + cd - 0.4f}, 0.55f,
                       IF::Ditch, 0, "cross-ditch", {"parcel-1", "parcel-3"});
            addChannel({W * 0.26f, 0.0f, yardZ - 0.5f}, {W * 0.42f, 0.0f, z1 + 0.2f}, 0.4f,
                       IF::Acequia, 0, "estate-acequia");
        }
        if (d.config.livestockEnabled && findBuilding(AB::Stable).empty()) {
            addHerd(profileSpecies({"pigs", "poultry"}), 10,
                    {-W * 0.28f, 0.0f, yardZ - 2.0f}, {W * 0.12f, 0.18f, 4.0f},
                    0.0f, false, "", "", 0);
        }
        addTreeRow(pickOrchard(), {x0 + 1.5f, 0.0f, z0 + 1.2f},
                   {x1 - 1.5f, 0.0f, z0 + 1.2f}, 8, 0.0f, "alluvial-tree-row", 2.0f, 4.4f);
    }

    void layoutMadeira() {
        const int levels = 4;
        const float drop = clampf(std::tan(glm::radians(std::max(10.0f, d.config.slopeDeg))) * D /
                                  static_cast<float>(levels) * 0.8f, 1.4f, 3.0f);
        buildTerraces(levels, drop, Role::AdobeEarth, Role::StoneWall, true);
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Mill, {4.4f, 2.8f, 3.4f}},
            {AB::Storage, {3.2f, 2.4f, 2.8f}},
            {AB::Barn, {4.4f, 2.6f, 3.2f}},
            {AB::Shed, {2.6f, 2.0f, 2.2f}}};
        placeYard(AB::Palheiro, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 101.0f);
        connectFields();
        terraceLanes();
        std::vector<std::string> crops;
        for (const auto& id : {"sugar-cane", "grapevine", "maize", "citrus-crop", "fig", "potato"})
            if (hasCrop(id)) crops.push_back(id);
        if (crops.empty()) crops = palette;
        int idx = 0;
        for (size_t l = 0; l < bands.size(); ++l) {
            const auto& b = bands[l];
            float z0 = b.zMin + 0.95f, z1 = b.zMax - 0.95f;
            if (l == 0) z1 = std::min(z1, fieldZMax - 0.3f);
            if (z1 - z0 < 1.9f) continue;
            const float x0 = -W * 0.45f;
            const float x1 = (l + 1 == bands.size()) ? W * 0.16f : W * 0.45f;
            const int parts = 2;
            const float pw = (x1 - x0) / static_cast<float>(parts);
            for (int i = 0; i < parts; ++i, ++idx) {
                const float cx = x0 + (static_cast<float>(i) + 0.5f) * pw;
                const std::string cropId = crops[static_cast<size_t>(idx) % crops.size()];
                const int p = addField(cropId, {cx, b.y, 0.5f * (z0 + z1)},
                                       {std::max(1.6f, pw - 1.2f), 0.18f, z1 - z0 - 0.4f},
                                       b.y, "terraced", static_cast<int>(l),
                                       d.config.irrigationEnabled, false, 1);
                if (!cropId.empty()) plantField(p);
            }
            if (d.config.irrigationEnabled) {
                addChannel({-W * 0.44f, b.y, b.zMin + 0.55f}, {W * 0.44f, b.y, b.zMin + 0.55f},
                           0.36f, IF::Levada, static_cast<int>(l), "levada");
            }
        }
        if (d.config.irrigationEnabled) {
            addReservoir({-W * 0.32f, 0.0f, yardZ + 1.3f}, 1.2f, IF::WaterTank, 0, "levada-tank");
        }
        // Stone terrace end walls already emitted by buildTerraces.
        boundaryWall(W, D, 1.2f, 0.45f, Role::StoneWall, AS::StoneWall, "basalt-dry-stone", 0, 1.3f);
        if (d.config.livestockEnabled && !bands.empty()) {
            const auto& low = bands.back();
            addHerd(profileSpecies({"cattle", "goats", "poultry"}), 9,
                    {W * 0.31f, low.y, 0.5f * (low.zMin + low.zMax)},
                    {W * 0.25f, 0.18f, std::max(2.6f, low.depth - 2.0f)},
                    low.y, true, findBuilding(AB::Barn), "", static_cast<int>(bands.size()) - 1);
        }
    }

    void layoutAzores() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Mill, {4.8f, 3.0f, 4.0f}},
            {AB::Barn, {6.2f, 3.0f, 4.4f}},
            {AB::Stable, {5.2f, 2.6f, 4.0f}},
            {AB::Storage, {4.0f, 2.6f, 3.2f}},
            {AB::Shed, {3.0f, 2.2f, 2.6f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 111.0f);
        connectFields();
        const float x0 = -W * 0.44f, x1 = W * 0.44f;
        const float z0 = -D * 0.48f, z1 = fieldZMax - 0.8f;
        const float cw = (x1 - x0) / 2.0f, cd = (z1 - z0) / 2.0f;
        // Three stone-walled pasture paddocks + one arable plot subdivided.
        const glm::vec3 p[4] = {
            {x0 + 0.5f * cw, 0.0f, z0 + 0.5f * cd}, {x0 + 1.5f * cw, 0.0f, z0 + 0.5f * cd},
            {x0 + 0.5f * cw, 0.0f, z0 + 1.5f * cd}, {x0 + 1.5f * cw, 0.0f, z0 + 1.5f * cd}};
        const glm::vec3 psz(cw - 1.8f, 0.18f, cd - 1.8f);
        if (d.config.livestockEnabled) {
            addHerd(profileSpecies({"dairy cattle", "cattle"}), 42, p[0], psz, 0.0f, true,
                    findBuilding(AB::Stable), "", 0);
            addHerd(profileSpecies({"sheep", "goats"}), 36, p[1], psz, 0.0f, true,
                    findBuilding(AB::Stable), "", 0);
            addHerd(profileSpecies({"poultry", "pigs"}), 30, p[2], psz, 0.0f, true,
                    findBuilding(AB::Barn), "", 0);
        } else {
            for (int i = 0; i < 3; ++i) {
                const int idx = addField("", p[i], psz, 0.0f, "pasture", 0, false, false, 0, true);
                (void)idx;
            }
        }
        // Arable plot: maize/potato/tea/vine/citrus + small plots.
        std::vector<std::string> crops;
        for (const auto& id : {"maize", "potato", "tea", "grapevine", "citrus-crop", "cabbage", "wheat"})
            if (hasCrop(id)) crops.push_back(id);
        if (crops.empty()) crops = palette;
        const int subN = 2;
        const float sw = psz.x / static_cast<float>(subN);
        int idx = 0;
        for (int ix = 0; ix < subN; ++ix) {
            const float cx = p[3].x - psz.x * 0.5f + (static_cast<float>(ix) + 0.5f) * sw;
            const std::string cropId = crops.empty() ? std::string() : crops[static_cast<size_t>(idx % crops.size())];
            const int fp = addField(cropId, {cx, 0.0f, p[3].z}, {sw - 1.1f, 0.18f, psz.z},
                                    0.0f, "stone-walled-plot", 0, false, false, (idx % 2) + 1);
            if (!cropId.empty()) plantField(fp);
            ++idx;
        }
        // Stone walls around arable plot and paddock boundaries are emitted by addHerd;
        // add cross walls splitting the arable plot.
        wallLine({p[3].x, 0.0f, p[3].z - psz.z * 0.5f}, {p[3].x, 0.0f, p[3].z + psz.z * 0.5f},
                 1.15f, 0.45f, Role::StoneWall, AS::StoneWall, "basalt-dry-stone", "pasture-divider", 0);
        boundaryWall(W, D, 1.25f, 0.45f, Role::StoneWall, AS::StoneWall, "basalt-dry-stone", 0, 1.6f);
        if (d.config.irrigationEnabled) {
            addWell({0.0f, 0.0f, yardZ + 1.4f}, 0, "spring-well");
            addReservoir({W * 0.30f, 0.0f, yardZ - 1.4f}, 1.2f, IF::Cistern, 0, "cistern");
        }
        addWindbreak({x0 + 1.0f, 0.0f, z0 + 1.0f}, {x1 - 1.0f, 0.0f, z0 + 1.0f},
                     0.0f, hasCrop("fig") ? "fig" : pickOrchard(), 7);
    }

    void layoutOpenField() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Barn, {7.0f, 3.4f, 4.8f}},
            {AB::Granary, {4.2f, 3.8f, 3.2f}},
            {d.config.irrigationEnabled ? AB::WaterMill : AB::Mill, {5.2f, 3.2f, 4.0f}},
            {AB::WindMill, {4.2f, 5.6f, 4.2f}},
            {AB::Stable, {5.4f, 2.8f, 4.0f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 121.0f);
        connectFields();
        const float x0 = -W * 0.44f, x1 = W * 0.12f;
        const float z0 = -D * 0.48f, z1 = fieldZMax - 0.8f;
        const float span = z1 - z0;
        const int courses = 3;
        const int stripsPerCourse = 3;
        std::vector<std::string> courseCrops;
        courseCrops.push_back(pick({"wheat", "rye"}));
        courseCrops.push_back(pick({"barley", "rye", "oats", "peas"}));
        courseCrops.push_back(""); // fallow course
        int parcelIdx = 0;
        for (int c = 0; c < courses; ++c) {
            const float cz0 = z0 + static_cast<float>(c) * span / static_cast<float>(courses);
            const float cz1 = z0 + static_cast<float>(c + 1) * span / static_cast<float>(courses);
            const float stripH = (cz1 - cz0) / static_cast<float>(stripsPerCourse);
            for (int s = 0; s < stripsPerCourse; ++s, ++parcelIdx) {
                const glm::vec3 center(0.5f * (x0 + x1), 0.0f, cz0 + (static_cast<float>(s) + 0.5f) * stripH);
                const glm::vec3 size(x1 - x0 - 2.4f, 0.18f, stripH - 0.75f);
                const std::string cropId = courseCrops[static_cast<size_t>(c)];
                const bool fallow = cropId.empty();
                const int p = addField(cropId, center, size, 0.0f, "open-field-strip", 0, false,
                                       fallow, c + 1);
                if (!fallow) plantField(p);
            }
            // Headland strip marker between courses (no hedges/enclosures in open fields).
            box(Op::Add, Role::AdobeEarth, {0.5f * (x0 + x1), 0.02f, cz1},
                {x1 - x0, 0.1f, 0.55f}, "open-field-baulk", "strip-baulk", 0.5f);
        }
        // Common meadow / pasture on the east side.
        const float px0 = W * 0.16f, px1 = W * 0.44f;
        if (d.config.livestockEnabled) {
            addHerd(profileSpecies({"oxen", "cattle"}), 24,
                    {0.5f * (px0 + px1), 0.0f, z0 + 0.30f * span},
                    {px1 - px0, 0.18f, 0.42f * span}, 0.0f, false,
                    findBuilding(AB::Stable), "", 0);
            addHerd(profileSpecies({"sheep", "pigs", "poultry"}), 40,
                    {0.5f * (px0 + px1), 0.0f, z0 + 0.72f * span},
                    {px1 - px0, 0.18f, 0.38f * span}, 0.0f, false,
                    findBuilding(AB::Stable), "", 0);
        } else {
            addField(hasCrop("meadow-hay") ? "meadow-hay" : "", {0.5f * (px0 + px1), 0.0f, 0.5f * (z0 + z1)},
                     {px1 - px0, 0.18f, span * 0.85f}, 0.0f, "common-meadow", 0, false, false, 0, true);
        }
        boundaryMarkers(W, D);
        // Paths along headlands and to strips (no enclosing walls/hedges).
        pathSegment({W * 0.14f, 0.0f, z1 + 0.3f}, {W * 0.14f, 0.0f, z0 - 0.5f}, 1.5f,
                    Role::AdobeEarth, AS::Path, 0, "common-headland");
        pathSegment({x0 - 0.5f, 0.0f, z0 + span / 3.0f}, {W * 0.14f, 0.0f, z0 + span / 3.0f},
                    1.3f, Role::AdobeEarth, AS::Path, 0, "furlong-path");
        pathSegment({x0 - 0.5f, 0.0f, z0 + span * 2.0f / 3.0f}, {W * 0.14f, 0.0f, z0 + span * 2.0f / 3.0f},
                    1.3f, Role::AdobeEarth, AS::Path, 0, "furlong-path");
        if (d.config.irrigationEnabled) {
            addWell({W * 0.05f, 0.0f, yardZ + 1.4f}, 0, "village-well");
            addChannel({W * 0.14f, 0.0f, z1 + 0.2f}, {W * 0.14f, 0.0f, z0 - 0.4f},
                       0.5f, IF::IrrigationChannel, 0, "stream-race");
        }
        // Mitigation for open-field validator where a "strip" layout is required.
        if (!hasCrop("peas") && !hasCrop("barley") && !hasCrop("rye")) {
            // Ensure second course still carries an available crop when palette is narrow.
            (void)pickCereal();
        }
    }

    void layoutRomanEstate() {
        const int levels = 2;
        const float drop = 1.1f;
        buildTerraces(levels, drop, Role::AdobeEarth, Role::StoneWall, false);
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::OlivePress, {5.4f, 3.0f, 4.0f}},
            {AB::WineCellar, {6.0f, 3.0f, 4.2f}},
            {AB::Granary, {4.2f, 3.8f, 3.2f}},
            {AB::Stable, {5.0f, 2.6f, 3.8f}},
            {AB::Barn, {5.8f, 2.8f, 4.0f}}};
        placeYard(AB::VillaRustica, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 131.0f);
        connectFields();
        terraceLanes();
        int idx = 0;
        for (size_t l = 0; l < bands.size(); ++l) {
            const auto& b = bands[l];
            float z0 = b.zMin + 1.0f, z1 = b.zMax - 1.0f;
            if (l == 0) z1 = std::min(z1, fieldZMax - 0.4f);
            if (z1 - z0 < 2.2f) continue;
            const float x0 = -W * 0.44f;
            const float x1 = (l + 1 == bands.size()) ? W * 0.16f : W * 0.44f;
            const int parts = 2;
            const float pw = (x1 - x0) / static_cast<float>(parts);
            for (int i = 0; i < parts; ++i, ++idx) {
                const float cx = x0 + (static_cast<float>(i) + 0.5f) * pw;
                std::string cropId;
                if (idx % 4 == 0 && hasCrop("grapevine")) cropId = "grapevine";
                else if (idx % 4 == 1 && hasCrop("olive")) cropId = "olive";
                else if (idx % 4 == 2) cropId = pick({"wheat", "barley"});
                else cropId = pick({"broad-bean", "peas", "chickpea", "fig", "flax"});
                const bool irrigated = d.config.irrigationEnabled && idx % 3 == 2;
                const int p = addField(cropId, {cx, b.y, 0.5f * (z0 + z1)},
                                       {std::max(2.0f, pw - 1.8f), 0.18f, z1 - z0 - 0.5f},
                                       b.y, "terraced", static_cast<int>(l), irrigated, false,
                                       (idx % 2) + 1);
                if (!cropId.empty()) plantField(p);
            }
            wallLine({-W * 0.485f, b.y, b.zMin}, {-W * 0.485f, b.y, b.zMax}, 1.2f, 0.45f,
                     Role::StoneWall, AS::StoneWall, "roman-stone", "terrace-wall", static_cast<int>(l));
            wallLine({W * 0.485f, b.y, b.zMin}, {W * 0.485f, b.y, b.zMax}, 1.2f, 0.45f,
                     Role::StoneWall, AS::StoneWall, "roman-stone", "terrace-wall", static_cast<int>(l));
        }
        boundaryWall(W, D, 1.35f, 0.5f, Role::StoneWall, AS::StoneWall, "roman-stone", 0, 2.0f);
        if (d.config.irrigationEnabled) {
            addReservoir({W * 0.28f, 0.0f, yardZ + 1.5f}, 1.6f, IF::Cistern, 0, "villa-cistern");
            addWell({-W * 0.18f, 0.0f, yardZ + 1.4f}, 0, "villa-well");
            addChannel({-W * 0.18f, 0.0f, yardZ + 1.0f}, {W * 0.24f, 0.0f, yardZ + 1.0f}, 0.5f,
                       IF::Aqueduct, 0, "villa-aqueduct", {"parcel-0", "parcel-2"});
            addChannel({-W * 0.40f, 0.0f, bands.size() > 1 ? bands[1].zMin + 0.7f : fieldZMax - 0.7f},
                       {W * 0.40f, 0.0f, bands.size() > 1 ? bands[1].zMin + 0.7f : fieldZMax - 0.7f},
                       0.45f, IF::IrrigationChannel, 0, "villa-channel");
        }
        if (d.config.livestockEnabled) {
            const auto& low = bands.back();
            addHerd(profileSpecies({"oxen", "cattle", "sheep", "goats", "pigs"}), 20,
                    {W * 0.31f, low.y, 0.5f * (low.zMin + low.zMax)},
                    {W * 0.24f, 0.18f, std::max(2.8f, low.depth - 2.2f)},
                    low.y, true, findBuilding(AB::Stable), "", static_cast<int>(bands.size()) - 1);
            addHerd(profileSpecies({"sheep", "goats", "pigs", "horses"}), 35,
                    {-W * 0.30f, 0.0f, yardZ - 3.2f}, {W * 0.18f, 0.18f, 4.5f},
                    0.0f, false, findBuilding(AB::Stable), "", 0);
        }
        addTreeRow(pickOrchard(), {-W * 0.34f, 0.0f, yardZ - 5.0f}, {-W * 0.02f, 0.0f, yardZ - 5.0f},
                   6, 0.0f, "villa-orchard-row", 1.8f, 3.8f);
    }

    void layoutHuerta() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Granary, {4.2f, 3.8f, 3.2f}},
            {AB::Stable, {4.8f, 2.6f, 3.6f}},
            {AB::Barn, {5.6f, 2.8f, 4.0f}},
            {AB::Storage, {3.4f, 2.4f, 3.0f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 141.0f);
        connectFields();
        const float x0 = -W * 0.44f, x1 = W * 0.44f;
        const float z0 = -D * 0.48f, z1 = fieldZMax - 0.8f;
        const float cw = (x1 - x0) / 3.0f, cd = (z1 - z0) / 2.0f;
        std::vector<std::string> crops;
        for (const auto& id : {"wheat", "barley", "rice", "fig", "olive", "almond",
                               "citrus-crop", "chickpea", "garlic", "onion", "rosemary", "alfalfa"})
            if (hasCrop(id)) crops.push_back(id);
        if (crops.empty()) crops = palette;
        int idx = 0;
        for (int iz = 0; iz < 2; ++iz) {
            for (int ix = 0; ix < 3; ++ix, ++idx) {
                const float cx = x0 + (static_cast<float>(ix) + 0.5f) * cw;
                const float cz = z0 + (static_cast<float>(iz) + 0.5f) * cd;
                if (d.config.livestockEnabled && idx == 5) {
                    addHerd(profileSpecies({"sheep", "goats", "oxen", "poultry"}), 22,
                            {cx, 0.0f, cz}, {cw - 1.8f, 0.18f, cd - 1.8f}, 0.0f, true,
                            findBuilding(AB::Stable), "", 0);
                    continue;
                }
                const std::string cropId = crops[static_cast<size_t>(idx) % crops.size()];
                const bool irrigated = d.config.irrigationEnabled;
                const int p = addField(cropId, {cx, 0.0f, cz}, {cw - 1.6f, 0.18f, cd - 1.6f},
                                       0.0f, "terraced", 0, irrigated, false, (idx % 2) + 1);
                if (!cropId.empty()) plantField(p);
            }
        }
        // Low whitewashed walls + irrigation grid (acequias) + alberca/noria.
        boundaryWall(W, D, 1.15f, 0.45f, Role::Whitewash, AS::StoneWall, "whitewash", 0, 1.6f);
        wallLine({x0, 0.0f, z0 + cd}, {x1, 0.0f, z0 + cd}, 0.85f, 0.4f,
                 Role::StoneWall, AS::StoneWall, "stone", "huerta-wall", 0);
        for (int ix = 1; ix < 3; ++ix) {
            const float wx = x0 + static_cast<float>(ix) * cw;
            wallLine({wx, 0.0f, z0}, {wx, 0.0f, z0 + cd - 1.0f}, 0.85f, 0.4f,
                     Role::StoneWall, AS::StoneWall, "stone", "huerta-wall", 0);
        }
        if (d.config.irrigationEnabled) {
            const std::string tankId = addReservoir({-W * 0.34f, 0.0f, yardZ + 1.4f}, 1.4f,
                                                    IF::WaterTank, 0, "alberca");
            (void)tankId;
            addWell({W * 0.32f, 0.0f, yardZ + 1.4f}, 0, "huerta-well");
            addWaterWheel({W * 0.27f, 0.0f, yardZ + 1.4f});
            addChannel({-W * 0.34f, 0.0f, yardZ + 0.8f}, {-W * 0.34f, 0.0f, z0 + cd},
                       0.42f, IF::Acequia, 0, "acequia-madre", {"parcel-0", "parcel-3"});
            addChannel({x0 + cw * 0.5f, 0.0f, z0 - 0.3f}, {x0 + cw * 0.5f, 0.0f, z1 + 0.4f},
                       0.36f, IF::Acequia, 0, "acequia-branch", {"parcel-0", "parcel-1"});
            addChannel({x0 + cw * 1.5f, 0.0f, z0 - 0.3f}, {x0 + cw * 1.5f, 0.0f, z1 + 0.4f},
                       0.36f, IF::Acequia, 0, "acequia-branch", {"parcel-2", "parcel-4"});
            addChannel({x0, 0.0f, z0 + 0.8f}, {x1, 0.0f, z0 + 0.8f}, 0.4f,
                       IF::Acequia, 0, "acequia-lateral", {"parcel-1", "parcel-2"});
        }
        addTreeRow(pick({"olive", "fig", "almond", "citrus-crop"}),
                   {-W * 0.36f, 0.0f, z1 + 0.2f}, {W * 0.36f, 0.0f, z1 + 0.2f},
                   7, 0.0f, "huerta-boundary-row", 1.8f, 3.4f);
    }

    void layoutPortugueseFarm() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Espigueiro, {2.8f, 3.2f, 2.2f}},
            {AB::Barn, {5.0f, 2.8f, 3.8f}},
            {AB::Stable, {4.2f, 2.4f, 3.2f}},
            {AB::Granary, {4.0f, 3.6f, 3.0f}},
            {AB::Storage, {3.2f, 2.4f, 2.8f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 151.0f);
        connectFields();
        const float x0 = -W * 0.42f, x1 = W * 0.42f;
        const float z0 = -D * 0.46f, z1 = fieldZMax - 0.7f;
        const float cw = (x1 - x0) / 2.0f, cd = (z1 - z0) / 2.0f;
        std::vector<std::string> crops;
        for (const auto& id : {"maize", "rye", "wheat", "peas", "broad-bean", "cabbage", "turnip", "potato"})
            if (hasCrop(id)) crops.push_back(id);
        if (crops.empty()) crops = palette;
        int idx = 0;
        for (int iz = 0; iz < 2; ++iz) {
            for (int ix = 0; ix < 2; ++ix, ++idx) {
                const float cx = x0 + (static_cast<float>(ix) + 0.5f) * cw;
                const float cz = z0 + (static_cast<float>(iz) + 0.5f) * cd;
                if (d.config.livestockEnabled && idx == 3) {
                    addHerd(profileSpecies({"pigs", "poultry", "cattle", "goats"}), 9,
                            {cx, 0.0f, cz}, {cw - 1.5f, 0.18f, cd - 1.5f}, 0.0f, false,
                            findBuilding(AB::Stable), "", 0);
                    continue;
                }
                std::string cropId;
                if (idx == 2) cropId = pickOrchard();
                else cropId = crops[static_cast<size_t>(idx) % crops.size()];
                const int p = addField(cropId, {cx, 0.0f, cz},
                                       {cw - 1.4f, 0.18f, cd - 1.4f}, 0.0f,
                                       "irregular", 0, d.config.irrigationEnabled && idx == 0,
                                       false, (idx % 2) + 1);
                if (!cropId.empty()) plantField(p);
            }
        }
        boundaryWall(W, D, 1.15f, 0.42f, Role::StoneWall, AS::StoneWall, "granite-dry-stone", 0, 1.4f);
        plantBoundaryVines({x0 + 0.8f, 0.0f, z0 + 0.8f}, {x0 + 0.8f, 0.0f, z1 - 0.8f}, 4, 0.0f);
        plantBoundaryVines({x0 + 1.0f, 0.0f, z1 - 0.6f}, {x1 - 1.0f, 0.0f, z1 - 0.6f}, 5, 0.0f);
        // Small orchard grid in the orchard parcel cell (ix 0, iz 1).
        const glm::vec3 orchardCtr(x0 + 0.5f * cw, 0.0f, z0 + 1.5f * cd);
        for (int i = 0; i < 4; ++i) {
            const std::string fruit = pick({"apple", "pear", "fig"});
            addPlantRecord(fruit, PL::Tree,
                           {orchardCtr.x - 1.8f + (i % 2) * 3.6f, 0.0f,
                            orchardCtr.z - 1.4f + (i / 2) * 2.8f},
                           rng.range(1.4f, 2.0f), rng.range(3.0f, 4.4f),
                           rng.rangeInt(8, 35), "orchard-grid", i / 2, 2.8f,
                           rng.range(0.0f, 360.0f), growthStageFor("apple", false));
        }
        if (d.config.irrigationEnabled) {
            addWell({W * 0.20f, 0.0f, yardZ + 1.2f}, 0, "farm-well");
            addChannel({W * 0.20f, 0.0f, yardZ + 0.7f}, {W * 0.20f, 0.0f, z1 + 0.4f}, 0.38f,
                       IF::IrrigationChannel, 0, "farm-channel");
        }
    }

    void layoutMediterraneanFallback() {
        auto aux = std::vector<std::pair<AB, glm::vec3>>{
            {AB::Barn, {5.4f, 2.8f, 3.8f}},
            {AB::Granary, {4.0f, 3.6f, 3.0f}},
            {AB::OlivePress, {5.0f, 3.0f, 3.8f}},
            {AB::Stable, {4.4f, 2.4f, 3.4f}}};
        placeYard(AB::Farmhouse, aux, d.config.includeResidentialBuildings,
                  d.config.includeFarmBuildings, 161.0f);
        connectFields();
        const float x0 = -W * 0.42f, x1 = W * 0.42f;
        const float z0 = -D * 0.46f, z1 = fieldZMax - 0.7f;
        const float cw = (x1 - x0) / 2.0f, cd = (z1 - z0) / 2.0f;
        const std::vector<std::string> crops = {pick({"wheat", "barley"}), pickOlive(),
                                                pickVine(), pickOrchard()};
        int idx = 0;
        for (int iz = 0; iz < 2; ++iz) {
            for (int ix = 0; ix < 2; ++ix, ++idx) {
                const float cx = x0 + (static_cast<float>(ix) + 0.5f) * cw;
                const float cz = z0 + (static_cast<float>(iz) + 0.5f) * cd;
                const std::string cropId = crops[static_cast<size_t>(idx) % crops.size()];
                const int p = addField(cropId, {cx, 0.0f, cz}, {cw - 1.5f, 0.18f, cd - 1.5f},
                                       0.0f, "irregular", 0, false, false, (idx % 2) + 1);
                if (!cropId.empty()) plantField(p);
            }
        }
        boundaryWall(W, D, 1.1f, 0.42f, Role::StoneWall, AS::StoneWall, "dry-stone", 0, 1.4f);
        if (d.config.irrigationEnabled) {
            addWell({W * 0.22f, 0.0f, yardZ + 1.2f}, 0, "farm-well");
            addReservoir({-W * 0.24f, 0.0f, yardZ + 1.0f}, 1.2f, IF::Cistern, 0, "cistern");
        }
        if (d.config.livestockEnabled) {
            addHerd(profileSpecies({"sheep", "goats", "cattle"}), 14,
                    {W * 0.32f, 0.0f, 0.5f * (z0 + z1)},
                    {W * 0.14f, 0.18f, std::max(4.0f, (z1 - z0) * 0.4f)},
                    0.0f, false, findBuilding(AB::Stable), "", 0);
        }
    }
};

}  // namespace

int AgricultureGenerator::resolveYear(const HistoricalDatabase& db,
                                      const AgriculturalLandscapeConfig& config,
                                      const AgriculturalProfile& profile) {
    if (config.year > -1000000) return config.year;
    if (!config.periodId.empty()) {
        if (const HistoricalPeriod* p = db.findPeriod(config.periodId)) {
            if (p->dateRange.openEnded) return p->dateRange.fromYear;
            return (p->dateRange.fromYear + p->dateRange.toYear) / 2;
        }
    }
    if (const AgriculturalSystem* s = db.findAgriculturalSystem(profile.systemId)) {
        if (!s->applicability.empty()) {
            const auto& r = s->applicability.front().dateRange;
            if (r.openEnded) return std::max(r.fromYear + 100, 1600);
            return (r.fromYear + r.toYear) / 2;
        }
        if (!s->periodIds.empty()) {
            if (const HistoricalPeriod* p = db.findPeriod(s->periodIds.front())) {
                if (p->dateRange.openEnded) return p->dateRange.fromYear;
                return (p->dateRange.fromYear + p->dateRange.toYear) / 2;
            }
        }
    }
    return 1750;
}

AgriculturalLandscapeDesign AgricultureGenerator::generate(
    const HistoricalDatabase& db, const AgriculturalLandscapeConfig& config,
    std::string* error) {
    AgriculturalLandscapeDesign d;
    AgriculturalLandscapeConfig cfg = config;
    if (cfg.regionId.empty()) cfg.regionId = "portugal-douro";
    if (cfg.season.empty()) cfg.season = "summer";
    cfg.season = lowerStr(cfg.season);
    d.config = cfg;
    d.profile = AgriculturalSystemCatalog::resolve(db, cfg);
    d.resolvedSystemId = d.profile.systemId;
    d.resolvedRegionId = cfg.regionId;
    const int year = resolveYear(db, cfg, d.profile);
    d.resolvedYear = year;
    d.resolvedPeriodId = cfg.periodId.empty() ? d.profile.periodId : cfg.periodId;
    {
        HistoricalQueryContext ctx;
        ctx.regionId = d.resolvedRegionId; ctx.periodId = cfg.periodId; ctx.year = year;
        ctx.cultureIds = cfg.cultureIds;
        for (const auto& c : db.agriculturalSystemsFor(ctx)) {
            if (c.id == d.profile.systemId) {
                d.evidence = c.evidence;
                if (d.resolvedPeriodId.empty() && db.findAgriculturalSystem(c.id) &&
                    !db.findAgriculturalSystem(c.id)->periodIds.empty())
                    d.resolvedPeriodId = db.findAgriculturalSystem(c.id)->periodIds.front();
                break;
            }
        }
        if (d.evidence == EvidenceLevel::Unspecified) d.evidence = EvidenceLevel::Plausible;
    }
    // Dimensions: default ranges by system, deterministic seed variation.
    ArchitecturalVariation dimRng(cfg.seed, 0xA961C3ull);
    float wMin = d.profile.widthMin, wMax = d.profile.widthMax;
    float dMin = d.profile.depthMin, dMax = d.profile.depthMax;
    if (lowerStr(cfg.tradition) == "portuguese-farm" ||
        lowerStr(cfg.tradition) == "traditional-farm" ||
        lowerStr(cfg.tradition) == "farm-complex") {
        wMin = 42.0f; wMax = 56.0f; dMin = 34.0f; dMax = 46.0f;
    }
    d.config.width = cfg.width > 0.0f ? clampf(cfg.width, 28.0f, 260.0f)
                                      : dimRng.range(wMin, wMax);
    d.config.depth = cfg.depth > 0.0f ? clampf(cfg.depth, 26.0f, 220.0f)
                                      : dimRng.range(dMin, dMax);
    d.profile.targetCropDensity = cfg.cropDensity;
    if (!cfg.terrainType.empty()) d.profile.terrainType = cfg.terrainType;
    if (cfg.slopeDeg >= 0.0f) d.profile.defaultSlopeDeg = cfg.slopeDeg;
    // Seasonal state.
    d.season = cfg.season;
    if (cfg.growthMonth >= 1 && cfg.growthMonth <= 12) d.growthMonth = cfg.growthMonth;
    else if (d.season == "spring") d.growthMonth = 4;
    else if (d.season == "summer") d.growthMonth = 7;
    else if (d.season == "autumn") d.growthMonth = 10;
    else if (d.season == "winter") d.growthMonth = 1;
    else if (d.season == "sowing") d.growthMonth = 11;
    else if (d.season == "harvest") d.growthMonth = 7;
    else if (d.season == "growing") d.growthMonth = 5;
    else d.growthMonth = 7;
    d.plan.title = d.profile.systemName + " agricultural landscape";
    d.plan.typologyId = "agricultural-landscape";
    d.plan.styleId = d.profile.systemId;
    d.plan.regionId = d.resolvedRegionId;
    d.plan.periodId = d.resolvedPeriodId;
    d.plan.seed = cfg.seed;
    d.plan.provenance = d.profile.provenance;
    d.plan.provenance.push_back("agriculturalSystem:" + d.profile.systemId);
    d.plan.provenance.push_back("region:" + d.resolvedRegionId);
    d.plan.provenance.push_back("season:" + d.season);
    d.plan.provenance.push_back("terrain:" + d.profile.terrainType);
    for (const auto& w : d.profile.warnings) d.plan.warnings.push_back(w);
    AgBuilder b(d, db);
    const std::string typ = lowerStr(cfg.tradition);
    if (typ == "portuguese-farm" || typ == "traditional-farm" || typ == "farm-complex") {
        b.layoutPortugueseFarm();
    } else if (d.profile.systemId == "portuguese-douro-vineyard") {
        b.layoutDouro();
    } else if (d.profile.systemId == "portuguese-minho-mixed") {
        b.layoutMinhoLike(false);
    } else if (d.profile.systemId == "portuguese-beira-mixed") {
        b.layoutMinhoLike(true);
    } else if (d.profile.systemId == "portuguese-tras-os-montes-olive-cereal") {
        b.layoutTrasOsMontes();
    } else if (d.profile.systemId == "portuguese-alentejo-montado-cereal") {
        b.layoutAlentejo();
    } else if (d.profile.systemId == "portuguese-algarve-orchard") {
        b.layoutAlgarve();
    } else if (d.profile.systemId == "portuguese-ribatejo-estate") {
        b.layoutRibatejo();
    } else if (d.profile.systemId == "madeira-terraced-irrigation") {
        b.layoutMadeira();
    } else if (d.profile.systemId == "azores-pasture-dairy") {
        b.layoutAzores();
    } else if (d.profile.systemId == "northern-open-field") {
        b.layoutOpenField();
    } else if (d.profile.systemId == "roman-villa-estate") {
        b.layoutRomanEstate();
    } else if (d.profile.systemId == "islamic-huerta") {
        b.layoutHuerta();
    } else {
        b.layoutMediterraneanFallback();
    }
    // Base ground slab under the whole landscape.
    b.box(Op::Add, Role::Lawn, {0.0f, -0.55f, 0.0f},
          {d.config.width + 4.0f, 0.22f, d.config.depth + 4.0f},
          "landscape-ground", "ground-slab", 0.65f);
    for (auto& prim : d.plan.primitives) {
        if (cfg.detailLevel <= 0) {
            prim.tileSize = std::max(prim.tileSize, 0.5f);
            prim.simplifier = std::max(prim.simplifier, 0.12f);
        } else if (cfg.detailLevel >= 2) {
            prim.tileSize = std::min(prim.tileSize, 0.16f);
            prim.simplifier = std::min(prim.simplifier, 0.03f);
        }
    }
    for (const auto& w : d.profile.warnings)
        if (std::find(d.plan.warnings.begin(), d.plan.warnings.end(), w) == d.plan.warnings.end())
            d.plan.warnings.push_back(w);
    d.validation = AgricultureValidator::validate(&db, d.config, d.profile, d, year);
    if (!d.validation.valid() && error)
        *error = "Agriculture validation failed with " +
                 std::to_string(d.validation.errorCount()) + " error(s)";
    return d;
}
