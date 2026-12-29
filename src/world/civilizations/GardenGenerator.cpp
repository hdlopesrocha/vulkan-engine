#include "src/world/civilizations/GardenGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ArchitecturalVariation.hpp"
#include "src/world/civilizations/GardenStyleCatalog.hpp"
#include "src/world/civilizations/GardenValidator.hpp"

namespace {
using Role = ArchitecturalMaterialRole;
using Op = ArchitecturalPrimitive::Operation;
using GT = GardenStructure::Type;
using WT = GardenWaterFeature::Type;
using PL = GardenPlanting::Layer;
float clampf(float v, float lo, float hi) { return std::max(lo, std::min(hi, v)); }

struct GardenBuilder {
    GardenDesign& d;
    ArchitecturalVariation rng;
    std::map<std::string, std::string> acceptedPlants; // id -> category
    std::vector<std::string> treePool, shrubPool, flowerPool, herbPool, climberPool;

    explicit GardenBuilder(GardenDesign& design) : d(design), rng(design.config.seed) {}

    ArchitecturalPlan& plan() { return d.plan; }
    const GardenLayoutProfile& prof() { return d.profile; }

    void box(Op op, Role role, const glm::vec3& c, const glm::vec3& s,
             const std::string& g, const std::string& l, float tile = 0.32f,
             const glm::vec3& rot = glm::vec3(0.0f)) {
        ArchitecturalComponents::addBox(plan(), op, role, c, s, g, l, tile, 0.05f, rot);
    }
    void cyl(Op op, Role role, const glm::vec3& c, float diam, float h,
             const std::string& g, const std::string& l, float tile = 0.28f) {
        ArchitecturalComponents::addCylinder(plan(), op, role, c, diam, h, g, l, tile);
    }
    void structure(GT type, const glm::vec3& pos, const glm::vec3& size,
                   float rotDeg, const std::string& material,
                   const std::string& label, int terrace = 0, bool clipped = false) {
        GardenStructure s;
        s.id = std::string("structure-") + std::to_string(d.structures.size());
        s.type = type; s.position = pos; s.size = size; s.rotationDeg = rotDeg;
        s.material = material; s.label = label; s.terraceLevel = terrace; s.clipped = clipped;
        d.structures.push_back(std::move(s));
    }
    void water(WT type, const glm::vec3& pos, const glm::vec3& size, int terrace,
               bool central, bool ornamental, const std::string& label) {
        GardenWaterFeature w;
        w.id = "water-" + std::to_string(d.waterFeatures.size());
        w.type = type; w.position = pos; w.size = size; w.terraceLevel = terrace;
        w.central = central; w.ornamental = ornamental; w.label = label;
        d.waterFeatures.push_back(std::move(w));
    }
    void plant(const std::string& id, PL layer, const glm::vec3& pos, float radius,
               float height, bool clipped = false, bool potted = false,
               const std::string& pattern = "clump", float rotation = 0.0f) {
        if (id.empty()) return;
        GardenPlanting p;
        p.id = "plant-" + std::to_string(d.plantings.size());
        p.plantId = id; p.layer = layer; p.position = pos;
        p.radius = radius; p.height = height; p.clipped = clipped; p.potted = potted;
        p.pattern = pattern; p.rotationDeg = rotation;
        p.season = d.config.season;
        d.plantings.push_back(std::move(p));
    }
    std::string pick(const std::vector<std::string>& pool, const std::string& avoid = {}) {
        if (pool.empty()) return {};
        for (int tries = 0; tries < 6; ++tries) {
            const std::string& p = pool[rng.rangeInt(0, static_cast<int>(pool.size()) - 1)];
            if (!avoid.empty() && p == avoid && pool.size() > 1) continue;
            return p;
        }
        return pool.front();
    }
    std::string usableTree() {
        return pick(treePool.empty() ? shrubPool : treePool);
    }
    std::string usableFlower() {
        return pick(flowerPool.empty() ? herbPool.empty() ? shrubPool : herbPool : flowerPool);
    }
    std::string usableHerb() {
        return pick(herbPool.empty() ? flowerPool : herbPool);
    }

    void pathSegment(const glm::vec3& a, const glm::vec3& b, float width,
                     Role role, int terrace = 0, const std::string& label = "garden-path") {
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 0.05f) return;
        const float yaw = std::atan2(-dz, dx) * 57.2957795f;
        const glm::vec3 c(0.5f * (a.x + b.x), 0.5f * (a.y + b.y) + 0.06f, 0.5f * (a.z + b.z));
        box(Op::Add, role, c, {len, 0.12f, width}, "garden-path", label, 0.3f, {yaw, 0.0f, 0.0f});
        structure(GT::Path, {c.x, a.y, c.z}, {len, 0.12f, width}, yaw,
                  architecturalMaterialRoleName(role), label, terrace);
    }
    void pathLine(const std::vector<glm::vec3>& pts, float width, Role role, int terrace = 0) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            if (pts[i].y == pts[i + 1].y) pathSegment(pts[i], pts[i + 1], width, role, terrace);
    }
    void boundary(float W, float D, float t, float h, Role role, float y,
                  float gateHalfW = 1.0f, const std::string& material = "stone",
                  int terrace = 0) {
        const float hx = W * 0.5f, hz = D * 0.5f;
        box(Op::Add, role, {-hx + 0.5f * (hx - gateHalfW), y + h * 0.5f, hz - t * 0.5f},
            {hx - gateHalfW, h, t}, "garden-wall", "boundary-wall-south-w", 0.35f);
        box(Op::Add, role, {hx - 0.5f * (hx - gateHalfW), y + h * 0.5f, hz - t * 0.5f},
            {hx - gateHalfW, h, t}, "garden-wall", "boundary-wall-south-e", 0.35f);
        box(Op::Add, role, {0.0f, y + h * 0.5f, -hz + t * 0.5f},
            {W, h, t}, "garden-wall", "boundary-wall-north", 0.35f);
        box(Op::Add, role, {-hx + t * 0.5f, y + h * 0.5f, 0.0f},
            {t, h, D}, "garden-wall", "boundary-wall-west", 0.35f);
        box(Op::Add, role, {hx - t * 0.5f, y + h * 0.5f, 0.0f},
            {t, h, D}, "garden-wall", "boundary-wall-east", 0.35f);
        structure(GT::Wall, {0.0f, y, -hz + t * 0.5f}, {W, h, t}, 0.0f, material, "north-wall", terrace);
        structure(GT::Wall, {-hx + t * 0.5f, y, 0.0f}, {t, h, D}, 0.0f, material, "west-wall", terrace);
        structure(GT::Wall, {hx - t * 0.5f, y, 0.0f}, {t, h, D}, 0.0f, material, "east-wall", terrace);
        // Gate posts + structure.
        box(Op::Add, role, {-gateHalfW, y + 0.9f, hz - 0.2f}, {0.55f, 1.8f, 0.55f},
            "garden-gate", "gate-post-l", 0.25f);
        box(Op::Add, role, {gateHalfW, y + 0.9f, hz - 0.2f}, {0.55f, 1.8f, 0.55f},
            "garden-gate", "gate-post-r", 0.25f);
        structure(GT::Wall, {0.0f, y, hz - t * 0.5f}, {W, h, t}, 0.0f, material, "south-wall", terrace);
        structure(GT::Gate, {0.0f, y, hz - 0.2f}, {gateHalfW * 2.0f, 1.8f, 0.5f}, 0.0f,
                  material, "main-gate", terrace);
    }
    void addFountain(const glm::vec3& pos, float radius, float height, bool azulejo,
                     const std::string& label = "fountain") {
        ArchitecturalComponents::addFountainBasin(plan(), pos, radius, height, Role::StoneTrim);
        water(WT::Fountain, pos, {radius * 2.0f, height, radius * 2.0f}, 0, true, true, label);
        if (azulejo) {
            box(Op::Add, Role::Azulejo, {pos.x, pos.y + 0.42f, pos.z - radius - 0.25f},
                {radius * 2.4f, 0.84f, 0.18f}, "azulejo", "fountain-azulejo-wall", 0.22f);
            structure(GT::AzulejoWall, {pos.x, pos.y, pos.z - radius - 0.25f},
                      {radius * 2.4f, 0.84f, 0.18f}, 0.0f, "azulejo", "azulejo-wall");
        }
        structure(GT::Fountain, pos, {radius * 2.0f, height + 0.5f, radius * 2.0f}, 0.0f, "stone", label);
    }
    void addWaterRect(WT type, const glm::vec3& pos, const glm::vec3& size, bool central,
                      int terrace, const std::string& label, bool coping = true) {
        box(Op::Add, Role::Water, {pos.x, pos.y + 0.04f, pos.z}, {size.x, 0.09f, size.z},
            "garden-water", label, 0.3f);
        water(type, pos, size, terrace, central, true, label);
        if (coping) {
            box(Op::Add, Role::StoneTrim, {pos.x, pos.y + 0.09f, pos.z},
                {size.x + 0.28f, 0.18f, size.z + 0.28f}, "garden-water", label + "-coping", 0.3f);
        }
    }
    void addPoolPond(const glm::vec3& pos, float rx, float rz, int terrace,
                     const std::string& label) {
        ArchitecturalPrimitive p;
        p.shape = ArchitecturalPrimitive::ShapeKind::Ellipsoid;
        p.operation = Op::Add; p.material = Role::Water;
        p.center = {pos.x, pos.y + 0.02f, pos.z};
        p.size = {rx * 2.0f, 0.14f, rz * 2.0f};
        p.tileSize = 0.35f; p.group = "garden-water"; p.label = label;
        plan().primitives.push_back(p);
        water(WT::Pond, pos, {rx * 2.0f, 0.16f, rz * 2.0f}, terrace, true, true, label);
    }
    void parabolaParterre(const glm::vec3& c, float w, float d, float y, int beds,
                          Role border = Role::Hedge) {
        const float h = 0.42f, bh = 0.28f, t = 0.24f;
        // Outer box hedge.
        box(Op::Add, border, {c.x, y + h * 0.5f, c.z + d * 0.5f - t * 0.5f},
            {w, h, t}, "garden-parterre", "parterre-hedge-s", 0.26f);
        box(Op::Add, border, {c.x, y + h * 0.5f, c.z - d * 0.5f + t * 0.5f},
            {w, h, t}, "garden-parterre", "parterre-hedge-n", 0.26f);
        box(Op::Add, border, {c.x - w * 0.5f + t * 0.5f, y + h * 0.5f, c.z},
            {t, h, d}, "garden-parterre", "parterre-hedge-w", 0.26f);
        box(Op::Add, border, {c.x + w * 0.5f - t * 0.5f, y + h * 0.5f, c.z},
            {t, h, d}, "garden-parterre", "parterre-hedge-e", 0.26f);
        // Cross and diagonal hedges.
        box(Op::Add, border, {c.x, y + h * 0.5f, c.z}, {w, h, t * 0.75f},
            "garden-parterre", "parterre-hedge-axis-x", 0.26f);
        box(Op::Add, border, {c.x, y + h * 0.5f, c.z}, {t * 0.75f, h, d},
            "garden-parterre", "parterre-hedge-axis-z", 0.26f);
        const int cols = std::max(1, beds / 2);
        const int rows = std::max(1, beds - cols);
        for (int ix = 0; ix < cols; ++ix) {
            for (int iz = 0; iz < rows; ++iz) {
                const float cx = c.x - w * 0.5f + (static_cast<float>(ix) + 0.5f) * w / static_cast<float>(cols);
                const float cz = c.z - d * 0.5f + (static_cast<float>(iz) + 0.5f) * d / static_cast<float>(rows);
                box(Op::Add, Role::FlowerBed, {cx, y + bh * 0.5f, cz},
                    {w / static_cast<float>(cols) - 0.5f, bh, d / static_cast<float>(rows) - 0.5f},
                    "garden-parterre", "parterre-bed", 0.3f);
                plant(pick(shrubPool, "garden-box"), PL::Shrub, {cx, y, cz}, 0.35f, 0.45f, true, false, "parterre");
                plant(usableFlower(), PL::Flower, {cx + 0.2f, y, cz + 0.2f}, 0.28f, 0.35f, false, false, "bed");
            }
        }
        structure(GT::Parterre, {c.x, y, c.z}, {w, h, d}, 0.0f, "hedge", "parterre");
    }
    int buildTerraces(float W, float D, int levels, Role slabRole, Role wallRole,
                      bool balustrade, float axisX, float dropPerLevel) {
        levels = std::max(1, levels);
        const float depth = D / static_cast<float>(levels);
        d.terraceCount = levels;
        d.terraceDrop = levels > 1 ? dropPerLevel : 0.0f;
        for (int l = 0; l < levels; ++l) {
            const float y = -static_cast<float>(l) * dropPerLevel;
            const float zMax = D * 0.5f - static_cast<float>(l) * depth;
            const float zMin = zMax - depth;
            const float zc = 0.5f * (zMin + zMax);
            box(Op::Add, slabRole, {0.0f, y - 0.08f, zc}, {W - 0.3f, 0.16f, depth - 0.2f},
                "garden-terrace", "terrace-slab", 0.4f);
            structure(GT::Terrace, {0.0f, y, zc}, {W - 0.3f, 0.16f, depth - 0.2f}, 0.0f,
                      architecturalMaterialRoleName(slabRole), "terrace", l);
            if (l + 1 < levels) {
                const float wallH = dropPerLevel + 0.9f;
                box(Op::Add, wallRole, {0.0f, y - wallH * 0.5f + 0.1f, zMin + 0.15f},
                    {W - 0.2f, wallH, 0.35f}, "garden-terrace", "terrace-retaining-wall", 0.35f);
                structure(GT::RetainingWall, {0.0f, y - wallH * 0.5f, zMin + 0.15f},
                          {W - 0.2f, wallH, 0.35f}, 0.0f,
                          architecturalMaterialRoleName(wallRole), "retaining-wall", l);
                if (balustrade) {
                    box(Op::Add, Role::StoneTrim, {0.0f, y + 1.0f, zMin + 0.15f},
                        {W - 0.2f, 0.95f, 0.16f}, "garden-balustrade", "terrace-balustrade", 0.25f);
                    structure(GT::Balustrade, {0.0f, y, zMin + 0.15f},
                              {W - 0.2f, 1.0f, 0.16f}, 0.0f, "stone", "terrace-balustrade", l);
                }
                // Central stair connecting this terrace to the next lower one.
                const int steps = std::max(3, static_cast<int>(std::ceil(dropPerLevel / 0.18f)));
                for (int i = 0; i < steps; ++i) {
                    const float yy = y - dropPerLevel * (static_cast<float>(i) + 0.5f) / static_cast<float>(steps);
                    const float zz = zMin + 0.25f - 0.32f * static_cast<float>(i);
                    box(Op::Add, Role::StoneTrim, {axisX, yy, zz},
                        {1.7f, 0.16f, 0.42f}, "garden-stairs", "terrace-step", 0.24f);
                }
                structure(GT::GardenStairs, {axisX, y - dropPerLevel * 0.5f, zMin - 0.25f},
                          {1.7f, dropPerLevel, 1.2f}, 0.0f, "stone", "terrace-stairs", l);
                pathSegment({axisX, y, zMin + 0.6f}, {axisX, y - dropPerLevel,
                                                     zMin - 0.3f}, 1.5f, Role::Paving, l, "terrace-stair-path");
            }
        }
        return levels;
    }
    void colonnadeRow(const glm::vec3& a, const glm::vec3& b, int count, float height,
                      float y, Role role = Role::StoneTrim, bool pergola = false) {
        ArchitecturalComponents::addColumnRow(plan(), role, {a.x, y, a.z}, {b.x, y, b.z},
                                              count, height, 0.34f);
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        const float yaw = std::atan2(-dz, dx) * 57.2957795f;
        box(Op::Add, pergola ? Role::Timber : role,
            {0.5f * (a.x + b.x), y + height + 0.12f, 0.5f * (a.z + b.z)},
            {len + 0.5f, 0.2f, pergola ? 1.8f : 0.36f}, "garden-arcade",
            pergola ? "pergola-beam" : "arcade-beam", 0.28f, {yaw, 0.0f, 0.0f});
        if (pergola) {
            // Slats across pergola beam.
            const int slats = std::max(4, static_cast<int>(len / 0.55f));
            for (int i = 0; i < slats; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(slats);
                box(Op::Add, Role::Timber,
                    {a.x + dx * t, y + height + 0.2f, a.z + dz * t},
                    {0.12f, 0.1f, 1.9f}, "garden-pergola", "pergola-slat", 0.2f, {yaw, 0.0f, 0.0f});
            }
        }
        structure(pergola ? GT::Pergola : GT::Loggia,
                  {0.5f * (a.x + b.x), y, 0.5f * (a.z + b.z)},
                  {len, height, 1.2f}, yaw, "stone", pergola ? "pergola" : "arcade");
    }
    void pavilion(const glm::vec3& c, float w, float d, float h, bool azulejo,
                  const std::string& label = "pavilion", GT type = GT::Pavilion) {
        const float y = c.y;
        for (int ix = 0; ix < 2; ++ix)
            for (int iz = 0; iz < 2; ++iz) {
                const float sx = ix ? 1.0f : -1.0f, sz = iz ? 1.0f : -1.0f;
                cyl(Op::Add, Role::StoneTrim,
                    {c.x + sx * (w * 0.5f - 0.35f), y + h * 0.5f, c.z + sz * (d * 0.5f - 0.35f)},
                    0.36f, h, "garden-pavilion", label + "-column", 0.24f);
            }
        box(Op::Add, Role::StoneTrim, {c.x, y + h + 0.12f, c.z}, {w + 0.5f, 0.24f, d + 0.5f},
            "garden-pavilion", label + "-entablature", 0.28f);
        ArchitecturalComponents::addPyramid(plan(), Op::Add, Role::RoofTile,
            {c.x, y + h + 0.24f, c.z}, {w + 0.8f, std::max(1.2f, w * 0.34f), d + 0.8f},
            "garden-pavilion", label + "-roof", 0.3f);
        if (azulejo)
            box(Op::Add, Role::Azulejo, {c.x, y + 0.65f, c.z - d * 0.5f + 0.2f},
                {w * 0.8f, 1.3f, 0.14f}, "azulejo", label + "-azulejo-bench", 0.22f);
        structure(type, {c.x, y, c.z}, {w, h + 1.0f, d}, 0.0f,
                  azulejo ? "azulejo" : "stone", label);
    }
    void statue(const glm::vec3& c, float y, bool obelisk = false) {
        box(Op::Add, Role::StoneTrim, {c.x, y + 0.45f, c.z}, {0.7f, 0.9f, 0.7f},
            "garden-statue", "statue-plinth", 0.22f);
        if (obelisk) {
            ArchitecturalComponents::addPyramid(plan(), Op::Add, Role::StoneTrim,
                {c.x, y + 0.9f, c.z}, {0.45f, 2.2f, 0.45f}, "garden-statue", "obelisk", 0.22f);
        } else {
            cyl(Op::Add, Role::StoneTrim, {c.x, y + 1.45f, c.z}, 0.42f, 1.2f,
                "garden-statue", "statue-body", 0.2f);
        }
        structure(GT::Statue, {c.x, y, c.z}, {0.7f, obelisk ? 3.1f : 2.1f, 0.7f}, 0.0f,
                  "stone", obelisk ? "obelisk" : "statue");
    }
    void bench(const glm::vec3& c, float y, bool azulejo = false) {
        box(Op::Add, Role::StoneTrim, {c.x, y + 0.22f, c.z}, {1.6f, 0.2f, 0.45f},
            "garden-bench", "bench-seat", 0.22f);
        box(Op::Add, azulejo ? Role::Azulejo : Role::StoneTrim,
            {c.x, y + 0.65f, c.z - 0.22f}, {1.6f, 0.65f, 0.12f},
            azulejo ? "azulejo" : "garden-bench", azulejo ? "azulejo-bench-back" : "bench-back", 0.22f);
        structure(azulejo ? GT::AzulejoBench : GT::Bench, {c.x, y, c.z},
                  {1.6f, 0.75f, 0.5f}, 0.0f, azulejo ? "azulejo" : "stone", "bench");
    }
    void pot(const glm::vec3& c, float y, const std::string& plantId) {
        cyl(Op::Add, Role::RoofTile, {c.x, y + 0.25f, c.z}, 0.55f, 0.5f,
            "garden-pot", "planter-pot", 0.2f);
        structure(GT::Pot, {c.x, y, c.z}, {0.55f, 0.5f, 0.55f}, 0.0f, "terracotta", "pot");
        plant(plantId, PL::Tree, {c.x, y + 0.5f, c.z}, 0.5f, 1.7f, false, true, "pot");
    }
    void treeRow(const glm::vec3& a, const glm::vec3& b, int count, float y,
                 const std::string& pattern, float radius, float height,
                 const std::string& forcedPlant = {}) {
        if (count <= 0) return;
        for (int i = 0; i < count; ++i) {
            const float t = count == 1 ? 0.5f : static_cast<float>(i) / static_cast<float>(count - 1);
            const glm::vec3 p(a.x + (b.x - a.x) * t, y, a.z + (b.z - a.z) * t);
            const std::string id = forcedPlant.empty() ? usableTree() : forcedPlant;
            plant(id, PL::Tree, p, radius * rng.range(0.85f, 1.15f),
                  height * rng.range(0.85f, 1.15f), false, false, pattern);
        }
    }
    void treeGrid(float x0, float x1, float z0, float z1, int nx, int nz, float y,
                  const std::string& pattern, float radius, float height,
                  const std::string& forced = {}) {
        for (int ix = 0; ix < nx; ++ix)
            for (int iz = 0; iz < nz; ++iz) {
                const float x = nx == 1 ? 0.5f * (x0 + x1) : x0 + (x1 - x0) * static_cast<float>(ix) / static_cast<float>(nx - 1);
                const float z = nz == 1 ? 0.5f * (z0 + z1) : z0 + (z1 - z0) * static_cast<float>(iz) / static_cast<float>(nz - 1);
                const std::string id = forced.empty() ? usableTree() : forced;
                plant(id, PL::Tree, {x, y, z}, radius * rng.range(0.86f, 1.14f),
                      height * rng.range(0.86f, 1.14f), false, false, pattern);
            }
    }
    void hedgeRow(const glm::vec3& a, const glm::vec3& b, float width, float y,
                  bool addPlantings = true) {
        const float dx = b.x - a.x, dz = b.z - a.z;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 0.2f) return;
        const float yaw = std::atan2(-dz, dx) * 57.2957795f;
        box(Op::Add, Role::Hedge, {0.5f * (a.x + b.x), y + 0.45f, 0.5f * (a.z + b.z)},
            {len, 0.9f, width}, "garden-hedge", "clipped-hedge", 0.28f, {yaw, 0.0f, 0.0f});
        structure(GT::Hedge, {0.5f * (a.x + b.x), y, 0.5f * (a.z + b.z)},
                  {len, 0.9f, width}, yaw, "hedge", "hedge", 0, true);
        if (addPlantings) {
            const int n = std::max(2, static_cast<int>(len / 1.0f));
            for (int i = 0; i < n; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
                plant(pick(shrubPool, "garden-box"), PL::Hedge,
                      {a.x + dx * t, y, a.z + dz * t}, width * 0.55f, 0.9f, true, false, "hedge");
            }
        }
    }
    void toolShed(const glm::vec3& c, float y) {
        box(Op::Add, Role::Whitewash, {c.x, y + 1.1f, c.z}, {2.4f, 2.2f, 2.0f},
            "garden-shed", "tool-shed", 0.3f);
        box(Op::Cut, Role::Whitewash, {c.x, y + 0.9f, c.z + 1.0f}, {0.9f, 1.8f, 0.5f},
            "garden-shed", "tool-shed-door-cut", 0.24f);
        box(Op::Add, Role::RoofTile, {c.x, y + 2.32f, c.z}, {2.7f, 0.22f, 2.3f},
            "garden-shed", "tool-shed-roof", 0.3f);
        structure(GT::ToolShed, {c.x, y, c.z}, {2.4f, 2.4f, 2.0f}, 0.0f, "whitewash", "tool-shed");
    }
    void glasshouse(const glm::vec3& c, float y, float w, float d, float h) {
        box(Op::Add, Role::StoneTrim, {c.x, y + 0.3f, c.z}, {w + 0.3f, 0.6f, d + 0.3f},
            "garden-glasshouse", "glasshouse-base", 0.3f);
        box(Op::Add, Role::Glass, {c.x, y + 0.6f + h * 0.5f, c.z}, {w, h, d},
            "garden-glasshouse", "glasshouse-glazing", 0.28f);
        for (int ix = 0; ix < 3; ++ix)
            for (int iz = 0; iz < 2; ++iz) {
                const float sx = (static_cast<float>(ix) - 1.0f) * w * 0.45f;
                const float sz = (iz == 0 ? 1.0f : -1.0f) * d * 0.5f;
                box(Op::Add, Role::StoneTrim, {c.x + sx, y + 0.6f + h * 0.5f, c.z + sz},
                    {0.16f, h, 0.16f}, "garden-glasshouse", "glasshouse-frame", 0.22f);
            }
        ArchitecturalComponents::addPrism(plan(), Op::Add, Role::Glass,
            {c.x, y + 0.6f + h + 0.7f, c.z}, {w + 0.4f, 1.4f, d + 0.4f},
            "garden-glasshouse", "glasshouse-roof", 0.28f);
        structure(GT::Glasshouse, {c.x, y, c.z}, {w, h + 1.4f, d}, 0.0f, "glass", "glasshouse");
    }
};

void addFlowerBed(GardenBuilder& b, float cx, float cz, float w, float d, float y,
                  int flowers = 4) {
    b.box(Op::Add, Role::FlowerBed, {cx, y + 0.14f, cz}, {w, 0.28f, d},
          "garden-bed", "flower-bed", 0.3f);
    for (int i = 0; i < flowers; ++i) {
        const float fx = cx + b.rng.range(-w * 0.4f, w * 0.4f);
        const float fz = cz + b.rng.range(-d * 0.4f, d * 0.4f);
        b.plant(b.usableFlower(), PL::Flower, {fx, y, fz}, 0.24f, 0.38f, false, false, "bed");
    }
}

void layoutCourtyard(GardenBuilder& b, int kind) {
    const auto& p = b.prof();
    const float W = b.d.config.width, D = b.d.config.depth;
    const bool roman = kind == 0, greek = kind == 1, islamic = kind == 2 || kind == 3;
    b.boundary(W, D, 0.36f, 2.4f, Role::Whitewash, 0.0f, 1.1f, "whitewash");
    b.pathSegment({0, 0, D * 0.5f}, {0, 0, 0}, 1.5f, Role::Paving);
    b.pathSegment({-W * 0.42f, 0, 0}, {W * 0.42f, 0, 0}, 1.2f, Role::Paving);
    if (!greek) {
        for (int ix = 0; ix < 2; ++ix)
            for (int iz = 0; iz < 2; ++iz) {
                const float sx = ix ? 1.0f : -1.0f, sz = iz ? 1.0f : -1.0f;
                addFlowerBed(b, sx * W * 0.24f, sz * D * 0.22f, W * 0.2f, D * 0.16f, 0.0f, 5);
            }
    } else {
        addFlowerBed(b, W * 0.24f, D * 0.2f, W * 0.22f, D * 0.2f, 0.0f, 4);
    }
    if (b.d.config.waterEnabled) {
        if (roman) {
            b.addFountain({0, 0, 0}, std::min(W, D) * 0.09f, 0.45f, false, "impluvium-fountain");
        } else if (greek) {
            b.cyl(Op::Add, Role::StoneTrim, {-W * 0.3f, 0.5f, D * 0.3f}, 0.9f, 1.0f,
                  "garden-water", "well-ring", 0.22f);
            b.cyl(Op::Add, Role::Water, {-W * 0.3f, 1.02f, D * 0.3f}, 0.7f, 0.05f,
                  "garden-water", "well-water", 0.2f);
            b.water(WT::Well, {-W * 0.3f, 0, D * 0.3f}, {0.9f, 1.0f, 0.9f}, 0, false, true, "well");
        } else if (islamic) {
            b.addWaterRect(WT::Pool, {0, 0, 0}, {W * 0.13f, 0.25f, D * 0.30f}, true, 0, "central-pool");
            b.addWaterRect(WT::Rill, {0, 0, 0}, {W * 0.58f, 0.14f, 0.34f}, false, 0, "cross-rill-x", false);
            b.addWaterRect(WT::Rill, {0, 0, 0}, {0.34f, 0.14f, D * 0.58f}, false, 0, "cross-rill-z", false);
            b.addFountain({0, 0, 0}, 0.65f, 0.5f, true, "azulejo-fountain");
            b.hedgeRow({-W * 0.28f, 0, 1.1f}, {W * 0.28f, 0, 1.1f}, 0.4f, 0.0f);
            b.hedgeRow({-W * 0.28f, 0, -1.1f}, {W * 0.28f, 0, -1.1f}, 0.4f, 0.0f);
        } else {
            b.addFountain({0, 0, 0}, std::min(W, D) * 0.085f, 0.42f, true, "mudejar-fountain");
            b.addWaterRect(WT::Rill, {0, 0, 0}, {W * 0.4f, 0.12f, 0.3f}, false, 0, "mudejar-rill", false);
        }
    }
    if (roman || islamic) {
        const float inset = 1.15f;
        const float h = std::min(2.9f, p.widthMin * 0.18f);
        const int colsX = std::max(3, static_cast<int>(W / 2.8f));
        const int colsZ = std::max(3, static_cast<int>(D / 2.8f));
        b.colonnadeRow({-W * 0.5f + inset, 0, D * 0.5f - inset},
                       {W * 0.5f - inset, 0, D * 0.5f - inset}, colsX, h, 0.0f);
        if (!roman) {
            b.colonnadeRow({-W * 0.5f + inset, 0, -D * 0.5f + inset},
                           {W * 0.5f - inset, 0, -D * 0.5f + inset}, colsX, h, 0.0f);
        }
        b.colonnadeRow({-W * 0.5f + inset, 0, -D * 0.5f + inset},
                       {-W * 0.5f + inset, 0, D * 0.5f - inset}, colsZ, h, 0.0f);
        b.colonnadeRow({W * 0.5f - inset, 0, -D * 0.5f + inset},
                       {W * 0.5f - inset, 0, D * 0.5f - inset}, colsZ, h, 0.0f);
    }
    b.bench({-W * 0.28f, 0, -D * 0.36f}, 0.0f, false);
    b.statue({W * 0.32f, 0, D * 0.3f}, 0.0f, false);
    if (islamic) {
        b.bench({W * 0.3f, 0, D * 0.38f}, 0.0f, true);
        b.structure(GT::AzulejoWall, {-W * 0.35f, 0, D * 0.45f}, {W * 0.22f, 0.85f, 0.16f},
                    0.0f, "azulejo", "azulejo-wall");
        b.box(Op::Add, Role::Azulejo, {-W * 0.35f, 0.45f, D * 0.45f},
              {W * 0.22f, 0.85f, 0.14f}, "azulejo", "azulejo-wall", 0.22f);
    }
    if (roman || greek) {
        b.colonnadeRow({-W * 0.34f, 0, W * 0.0f}, {-W * 0.34f, 0, D * 0.32f}, 4, 2.5f,
                       0.0f, Role::StoneTrim, true);
    }
    const int trees = std::max(4, static_cast<int>((W * D) / 55.0f));
    if (roman || greek) {
        b.treeGrid(-W * 0.36f, W * 0.36f, -D * 0.38f, -D * 0.38f,
                   std::max(2, trees / 2), 1, 0.0f, "grove", 1.6f, 3.6f);
        b.treeGrid(-W * 0.36f, -W * 0.36f, -D * 0.28f, D * 0.28f, 1, std::max(2, trees / 2),
                   0.0f, "row", 1.5f, 3.2f);
        for (int i = 0; i < 4; ++i) {
            const float sx = (i & 1) ? 1.0f : -1.0f;
            const float sz = (i & 2) ? 1.0f : -1.0f;
            b.plant(b.usableTree(), PL::Tree, {sx * W * 0.3f, 0, sz * D * 0.3f}, 1.3f, 3.4f,
                    false, false, "clump");
        }
    } else {
        const std::string citrus = b.acceptedPlants.count("garden-citrus") ? "garden-citrus" : b.usableTree();
        const std::string myrtle = b.acceptedPlants.count("garden-myrtle") ? "garden-myrtle" : "garden-box";
        b.treeGrid(-W * 0.32f, W * 0.32f, -D * 0.34f, -D * 0.34f, 2, 1, 0.0f, "orchard", 1.1f, 2.8f, citrus);
        b.treeGrid(-W * 0.34f, -W * 0.34f, -D * 0.22f, D * 0.22f, 1, 3, 0.0f, "row", 1.0f, 2.6f,
                   b.usableTree());
        for (int i = 0; i < 4; ++i) {
            const float sx = (i & 1) ? 1.0f : -1.0f;
            const float sz = (i & 2) ? 1.0f : -1.0f;
            b.pot({sx * W * 0.4f, 0, sz * D * 0.4f}, 0.0f, citrus);
        }
        for (int i = 0; i < 10; ++i)
            b.plant(myrtle, PL::Shrub, {b.rng.range(-W * 0.3f, W * 0.3f), 0,
                                        b.rng.range(-D * 0.3f, D * 0.3f)}, 0.36f, 0.8f,
                    true, false, "hedge");
    }
    for (int i = 0; i < 8; ++i)
        b.plant(b.usableFlower(), PL::Flower,
                {b.rng.range(-W * 0.32f, W * 0.32f), 0, b.rng.range(-D * 0.32f, D * 0.32f)},
                0.26f, 0.4f, false, false, "bed");
    for (int i = 0; i < 4; ++i)
        b.plant(b.pick(b.climberPool.empty() ? b.shrubPool : b.climberPool), PL::Vine,
                {b.rng.range(-W * 0.3f, W * 0.3f), 0, b.rng.range(-D * 0.3f, D * 0.3f)},
                0.4f, 1.6f, false, false, "trellis");
}

void layoutCloister(GardenBuilder& b) {
    const float W = b.d.config.width, D = b.d.config.depth;
    b.boundary(W, D, 0.42f, 3.0f, Role::StoneWall, 0.0f, 1.1f, "stone");
    const float G = std::min(W, D) * 0.56f;
    const float gx = -W * 0.08f, gz = -D * 0.04f;
    b.box(Op::Add, Role::Paving, {gx, 0.02f, gz}, {G + 4.2f, 0.1f, G + 4.2f},
          "cloister-walk", "cloister-walkway", 0.35f);
    b.box(Op::Add, Role::Lawn, {gx, 0.07f, gz}, {G, 0.12f, G}, "cloister-garth", "garth-ground", 0.35f);
    b.pathSegment({gx, 0.0f, gz + G * 0.5f}, {gx, 0.0f, gz - G * 0.5f}, 1.2f, Role::Paving);
    b.pathSegment({gx - G * 0.5f, 0.0f, gz}, {gx + G * 0.5f, 0.0f, gz}, 1.2f, Role::Paving);
    b.pathSegment({0, 0, D * 0.5f}, {gx, 0, gz + G * 0.5f + 1.5f}, 1.4f, Role::Paving);
    if (b.d.config.waterEnabled)
        b.addFountain({gx, 0.0f, gz}, 0.75f, 0.55f, false, "cloister-well-fountain");
    const int cols = std::max(3, static_cast<int>(G / 2.6f));
    const float half = G * 0.5f + 0.75f;
    const float h = 3.1f;
    b.colonnadeRow({gx - half, 0, gz + half}, {gx + half, 0, gz + half}, cols, h, 0.0f);
    b.colonnadeRow({gx - half, 0, gz - half}, {gx + half, 0, gz - half}, cols, h, 0.0f);
    b.colonnadeRow({gx - half, 0, gz - half}, {gx - half, 0, gz + half}, cols, h, 0.0f);
    b.colonnadeRow({gx + half, 0, gz - half}, {gx + half, 0, gz + half}, cols, h, 0.0f);
    for (int i = 0; i < 4; ++i) {
        const float sx = (i & 1) ? 1.0f : -1.0f;
        const float sz = (i & 2) ? 1.0f : -1.0f;
        const float cx = gx + sx * G * 0.23f, cz = gz + sz * G * 0.23f;
        b.box(Op::Add, Role::FlowerBed, {cx, 0.18f, cz}, {G * 0.34f, 0.2f, G * 0.34f},
              "cloister-garth", "herb-bed", 0.3f);
        for (int hcount = 0; hcount < 4; ++hcount)
            b.plant(b.usableHerb(), PL::Herb,
                    {cx + b.rng.range(-G * 0.13f, G * 0.13f), 0.1f,
                     cz + b.rng.range(-G * 0.13f, G * 0.13f)}, 0.22f, 0.35f, false, false, "bed");
    }
    const float kx = W * 0.5f - 5.2f, kz = -D * 0.28f;
    b.box(Op::Add, Role::Paving, {kx, 0.05f, kz}, {5.5f, 0.1f, 5.0f}, "garden-path",
          "kitchen-garden-paving", 0.32f);
    for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j) {
            const float bx = kx - 1.2f + (static_cast<float>(i) + 0.5f) * 1.6f;
            const float bz = kz - 1.2f + (static_cast<float>(j) + 0.5f) * 1.7f;
            b.box(Op::Add, Role::FlowerBed, {bx, 0.24f, bz}, {1.25f, 0.25f, 1.35f},
                  "cloister-garden", "kitchen-bed", 0.28f);
            for (int k = 0; k < 3; ++k)
                b.plant(b.usableHerb(), PL::Herb,
                        {bx + b.rng.range(-0.4f, 0.4f), 0.12f, bz + b.rng.range(-0.4f, 0.4f)},
                        0.2f, 0.34f, false, false, "bed");
        }
    b.pathSegment({gx + G * 0.5f + 1.6f, 0, kz + 1.5f}, {kx - 1.5f, 0, kz + 1.5f}, 1.1f, Role::Paving);
    const float ox = -W * 0.5f + 4.4f, oz = -D * 0.24f;
    b.treeGrid(ox - 1.4f, ox + 1.4f, oz - 4.2f, oz + 4.2f, 2, 4, 0.0f, "orchard", 1.2f, 3.0f);
    b.treeGrid(-W * 0.3f, W * 0.28f, -D * 0.5f + 0.9f, -D * 0.5f + 0.9f, 6, 1, 0.0f,
               "espalier", 0.9f, 2.4f);
    b.colonnadeRow({-W * 0.36f, 0, -D * 0.34f}, {-W * 0.36f, 0, -D * 0.1f}, 4, 2.4f,
                   0.0f, Role::StoneTrim, true);
    if (b.d.config.waterEnabled)
        b.addWaterRect(WT::Pond, {W * 0.28f, 0, D * 0.32f}, {4.0f, 0.2f, 2.6f}, false, 0, "fishpond");
    b.toolShed({W * 0.38f, 0, D * 0.38f}, 0.0f);
    b.box(Op::Add, Role::AdobeEarth, {W * 0.45f, 0.35f, D * 0.28f}, {1.2f, 0.7f, 1.2f},
          "garden-compost", "compost-heap", 0.28f);
    b.structure(GT::Compost, {W * 0.45f, 0, D * 0.28f}, {1.2f, 0.7f, 1.2f}, 0.0f, "earth", "compost");
    b.bench({gx - G * 0.5f - 1.1f, 0, gz}, 0.0f, false);
    b.bench({gx + G * 0.5f + 1.1f, 0, gz}, 0.0f, false);
    for (int i = 0; i < 8; ++i)
        b.plant(b.usableFlower(), PL::Flower,
                {b.rng.range(gx - G * 0.6f, gx + G * 0.6f), 0.1f,
                 b.rng.range(gz - G * 0.6f, gz + G * 0.6f)}, 0.24f, 0.38f, false, false, "border");
    for (int i = 0; i < 5; ++i)
        b.plant(b.pick(b.climberPool.empty() ? b.shrubPool : b.climberPool), PL::Vine,
                {-W * 0.36f, 0, -D * 0.34f + static_cast<float>(i) * 0.8f}, 0.4f, 1.5f,
                false, false, "trellis");
}

void layoutFormal(GardenBuilder& b, int family) {
    const auto& p = b.prof();
    const float W = b.d.config.width, D = b.d.config.depth;
    const bool italian = family == 1, french = family == 2;
    const bool portuguese = !italian && !french;
    const int levels = p.terraced ? std::max(portuguese && p.typologyId != "portuguese-renaissance" ? 2 : 1,
                                             p.defaultTerraces) : 1;
    const float drop = levels > 1 ? 1.9f : 0.0f;
    const Role slabRole = french ? Role::Lawn : Role::Paving;
    const Role retainRole = portuguese ? Role::Whitewash : Role::StoneTrim;
    b.buildTerraces(W, D, levels, slabRole, retainRole, !french, 0.0f, drop);
    const float topDepth = D / static_cast<float>(levels);
    const float topZ0 = D * 0.5f - topDepth;
    const float topZc = 0.5f * (topZ0 + D * 0.5f);
    if (french) {
        b.hedgeRow({-W * 0.5f + 1.0f, 0, D * 0.5f - 0.8f}, {-1.2f, 0, D * 0.5f - 0.8f}, 0.5f, 0.0f);
        b.hedgeRow({1.2f, 0, D * 0.5f - 0.8f}, {W * 0.5f - 1.0f, 0, D * 0.5f - 0.8f}, 0.5f, 0.0f);
        b.boundary(W, D, 0.4f, 2.2f, Role::Whitewash, 0.0f, 1.2f, "stone");
    } else {
        b.boundary(W, D, 0.45f, portuguese ? 2.6f : 2.4f,
                   portuguese ? Role::Whitewash : Role::StoneWall, 0.0f, 1.3f,
                   portuguese ? "whitewash" : "stone");
    }
    b.pathSegment({0, 0, D * 0.5f}, {0, 0, topZ0 + 0.6f}, 2.0f, Role::Paving);
    b.pathSegment({-W * 0.4f, 0, topZc}, {W * 0.4f, 0, topZc}, 1.6f, Role::Paving);
    if (b.d.config.waterEnabled) {
        if (french) {
            const int last = levels - 1;
            const float yLast = -static_cast<float>(last) * drop;
            const float zLastCenter = -D * 0.5f + 0.5f * (D / static_cast<float>(levels));
            b.addWaterRect(WT::Canal, {0, yLast, zLastCenter},
                           {W * 0.42f, 0.25f, std::max(3.0f, topDepth * 0.42f)}, true, last, "grand-canal");
            b.addFountain({0, yLast, zLastCenter + topDepth * 0.3f}, 1.1f, 0.7f, false, "canal-fountain");
            b.addFountain({0, 0, topZc}, 1.0f, 0.65f, false, "parterre-fountain");
            for (int l = 0; l < levels - 1; ++l) {
                const float y = -static_cast<float>(l) * drop;
                b.addWaterRect(WT::Cascade, {0, y - drop * 0.5f, D * 0.5f - (static_cast<float>(l) + 1) * topDepth + 0.1f},
                               {1.4f, drop, 0.5f}, false, l, "terrace-cascade", false);
            }
            if (levels == 1) {
                // Flat parterre terrace: fountain cascade spilling toward the grand canal.
                b.addWaterRect(WT::Cascade,
                               {0, 0.0f, zLastCenter + std::max(2.0f, topDepth * 0.34f)},
                               {1.5f, 0.9f, 0.55f}, false, 0, "canal-cascade", false);
            }
        } else if (italian) {
            for (int l = 0; l < levels; ++l) {
                const float y = -static_cast<float>(l) * drop;
                const float zc = D * 0.5f - (static_cast<float>(l) + 0.5f) * topDepth;
                b.addFountain({0, y, zc}, 0.85f, 0.55f, false, "chain-fountain");
                if (l + 1 < levels)
                    b.addWaterRect(WT::Cascade, {0, y - drop * 0.5f, zc - topDepth * 0.5f + 0.1f},
                                   {1.5f, drop, 0.5f}, false, l, "cascade", false);
            }
            const float gz = D * 0.5f - topDepth * 0.25f;
            b.box(Op::Cut, Role::StoneWall, {-W * 0.3f, 1.5f, gz}, {2.2f, 2.8f, 2.5f},
                  "garden-grotto", "grotto-niche", 0.28f);
            b.box(Op::Add, Role::StoneWall, {-W * 0.3f, 1.5f, gz - 1.25f}, {2.6f, 3.0f, 0.5f},
                  "garden-grotto", "grotto-back", 0.3f);
            b.addWaterRect(WT::Basin, {-W * 0.3f, 0, gz}, {1.6f, 0.2f, 1.2f}, false, 0, "grotto-basin");
        } else {
            const float yMid = levels > 1 ? -drop * 0.5f : 0.0f;
            b.addWaterRect(WT::Canal, {0, yMid, -D * 0.06f},
                           {W * 0.08f, 0.22f, topDepth * 0.5f}, true, levels > 1 ? 1 : 0, "stone-canal");
            b.addFountain({0, 0, topZc}, 0.95f, 0.6f, true, "azulejo-fountain");
            if (levels > 1) {
                const float y = -drop * 0.5f;
                b.addWaterRect(WT::Cascade, {0, y, D * 0.5f - topDepth + 0.1f},
                               {1.5f, drop, 0.45f}, false, 0, "water-stair", false);
            }
            b.addWaterRect(WT::Rill, {0, 0, topZc}, {W * 0.3f, 0.12f, 0.35f}, false, 0, "parterre-rill", false);
        }
    }
    if (p.hasParterre) {
        const float pw = W * (french ? 0.46f : 0.36f);
        const float pd = topDepth * (french ? 0.42f : 0.36f);
        b.parabolaParterre({0, 0, topZc}, pw, pd, 0.0f, 8);
        if (french || portuguese) {
            b.parabolaParterre({-W * 0.3f, 0, topZc}, W * 0.16f, pd * 0.8f, 0.0f, 4);
            b.parabolaParterre({W * 0.3f, 0, topZc}, W * 0.16f, pd * 0.8f, 0.0f, 4);
        }
    }
    b.statue({-W * 0.12f, 0, topZc + topDepth * 0.34f}, 0.0f, french || italian);
    b.statue({W * 0.12f, 0, topZc + topDepth * 0.34f}, 0.0f, french || italian);
    b.statue({0, 0, topZ0 + 0.7f}, 0.0f, true);
    b.bench({-W * 0.3f, 0, topZc - 1.5f}, 0.0f, portuguese);
    const int treeRows = french ? 6 : 4;
    b.treeRow({-W * 0.42f, 0, topZc + 2.0f}, {-W * 0.42f, 0, -D * 0.42f}, treeRows, 0.0f,
              "allee", 1.8f, 4.2f);
    b.treeRow({W * 0.42f, 0, topZc + 2.0f}, {W * 0.42f, 0, -D * 0.42f}, treeRows, 0.0f,
              "allee", 1.8f, 4.2f);
    if (french) {
        for (int side = -1; side <= 1; side += 2) {
            const float bx = side * W * 0.32f;
            const float bz = -D * 0.24f;
            b.box(Op::Add, Role::Hedge, {bx, 0.9f, bz + topDepth * 0.18f},
                  {W * 0.13f, 1.8f, 0.45f}, "garden-bosquet", "bosquet-hedge-n", 0.3f);
            b.box(Op::Add, Role::Hedge, {bx, 0.9f, bz - topDepth * 0.18f},
                  {W * 0.13f, 1.8f, 0.45f}, "garden-bosquet", "bosquet-hedge-s", 0.3f);
            b.treeGrid(bx - W * 0.04f, bx + W * 0.04f, bz - topDepth * 0.1f, bz + topDepth * 0.1f,
                       2, 2, 0.0f, "bosquet", 1.4f, 3.8f);
            b.structure(GT::Bosquet, {bx, 0, bz}, {W * 0.14f, 1.8f, topDepth * 0.38f}, 0.0f,
                        "hedge", "bosquet");
        }
        for (int i = 0; i < 5; ++i) {
            const float a = -0.9f + 0.45f * static_cast<float>(i);
            const float x = W * 0.24f + std::sin(a) * 3.5f;
            const float z = -D * 0.38f + std::cos(a) * 2.4f;
            b.hedgeRow({x - 0.7f, 0, z}, {x + 0.7f, 0, z}, 0.35f, 0.0f, false);
        }
        b.structure(GT::Arch, {W * 0.24f, 0, -D * 0.36f}, {4.0f, 2.6f, 1.0f}, 0.0f,
                    "hedge", "theatre-of-greenery");
        // Canal-edge statues, urns and clipped hedges reinforcing the grand axis.
        const float canalZ = -D * 0.5f + 0.5f * topDepth;
        for (int side = -1; side <= 1; side += 2)
            b.hedgeRow({side * W * 0.23f, 0, canalZ - 6.0f},
                       {side * W * 0.23f, 0, canalZ + 6.0f}, 0.45f, 0.0f, false);
        for (int i = 0; i < 4; ++i) {
            const float z = -D * 0.42f + static_cast<float>(i) * D * 0.13f;
            b.statue({-W * 0.26f, 0, z}, 0.0f, i % 2 == 0);
            b.statue({W * 0.26f, 0, z}, 0.0f, i % 2 == 1);
        }
        for (int i = 0; i < 4; ++i) {
            const float x = -W * 0.18f + static_cast<float>(i) * W * 0.12f;
            b.pot({x, 0, D * 0.5f - 1.4f}, 0.0f,
                  b.acceptedPlants.count("garden-citrus") ? "garden-citrus" : b.usableTree());
        }
        b.parabolaParterre({-W * 0.3f, 0, topZc + topDepth * 0.24f}, W * 0.16f, topDepth * 0.16f, 0.0f, 4);
        b.parabolaParterre({W * 0.3f, 0, topZc + topDepth * 0.24f}, W * 0.16f, topDepth * 0.16f, 0.0f, 4);
    }
    if (portuguese || italian) {
        const float oy = levels > 1 ? -drop : 0.0f;
        const float oz = levels > 1 ? D * 0.5f - topDepth - 0.5f * topDepth : topZc - 4.0f;
        const std::string citrus = b.acceptedPlants.count("garden-citrus") ? "garden-citrus" : b.usableTree();
        b.treeGrid(-W * 0.3f, -W * 0.2f, oz - 2.0f, oz + 2.0f, 2, 3, oy, "orchard", 1.2f, 3.0f, citrus);
        b.treeGrid(W * 0.2f, W * 0.3f, oz - 2.0f, oz + 2.0f, 2, 3, oy, "orchard", 1.2f, 3.0f);
        if (italian) {
            b.treeRow({-W * 0.38f, 0, topZ0 + 0.8f}, {-W * 0.38f, 0, -D * 0.42f}, 5, 0.0f,
                      "avenue", 1.4f, 5.0f);
            b.treeRow({W * 0.38f, 0, topZ0 + 0.8f}, {W * 0.38f, 0, -D * 0.42f}, 5, 0.0f,
                      "avenue", 1.4f, 5.0f);
        }
    }
    if (portuguese) {
        b.colonnadeRow({-W * 0.28f, 0, D * 0.5f - 3.0f}, {-W * 0.28f, 0, D * 0.5f - 8.0f},
                       4, 3.0f, 0.0f, Role::StoneTrim, false);
        b.box(Op::Add, Role::RoofTile, {-W * 0.28f, 3.25f, D * 0.5f - 5.5f},
              {2.4f, 0.25f, 6.0f}, "garden-loggia", "loggia-roof", 0.3f);
        b.structure(GT::Loggia, {-W * 0.28f, 0, D * 0.5f - 5.5f}, {2.4f, 3.4f, 6.0f}, 0.0f,
                    "stone", "loggia");
        for (int i = 0; i < 4; ++i)
            b.plant(b.pick(b.climberPool.empty() ? b.shrubPool : b.climberPool), PL::Vine,
                    {-W * 0.28f + 0.2f, 0.0f, D * 0.5f - 3.2f - static_cast<float>(i) * 1.4f},
                    0.42f, 1.7f, false, false, "trellis");
        b.pavilion({W * 0.3f, 0, topZ0 + 2.5f}, 3.6f, 3.2f, 2.8f, true, "casa-de-cha");
        for (int i = 0; i < 4; ++i)
            b.pot({W * 0.24f + (i % 2) * 1.4f, 0, topZ0 + 1.0f + (i / 2) * 1.2f}, 0.0f,
                  b.acceptedPlants.count("garden-citrus") ? "garden-citrus" : b.usableTree());
        b.box(Op::Add, Role::Azulejo, {W * 0.34f, 0.45f, topZc + 1.2f},
              {4.2f, 0.85f, 0.16f}, "azulejo", "azulejo-garden-wall", 0.22f);
        b.structure(GT::AzulejoWall, {W * 0.34f, 0, topZc + 1.2f}, {4.2f, 0.85f, 0.16f}, 0.0f,
                    "azulejo", "azulejo-garden-wall");
        b.bench({W * 0.34f, 0, topZc + 1.35f}, 0.0f, true);
        b.parabolaParterre({-W * 0.26f, 0, topZc - topDepth * 0.12f}, W * 0.16f, topDepth * 0.28f, 0.0f, 4);
    } else if (italian) {
        b.colonnadeRow({-W * 0.3f, 0, D * 0.5f - 2.5f}, {W * 0.3f, 0, D * 0.5f - 2.5f},
                       6, 3.0f, 0.0f, Role::StoneTrim, false);
        b.box(Op::Add, Role::RoofTile, {0, 3.25f, D * 0.5f - 2.5f}, {W * 0.62f, 0.25f, 2.2f},
              "garden-loggia", "loggia-roof", 0.3f);
        b.structure(GT::Loggia, {0, 0, D * 0.5f - 2.5f}, {W * 0.62f, 3.4f, 2.2f}, 0.0f,
                    "stone", "loggia");
        for (int i = 0; i < 4; ++i)
            b.plant(b.pick(b.climberPool.empty() ? b.shrubPool : b.climberPool), PL::Vine,
                    {-W * 0.24f + static_cast<float>(i) * W * 0.16f, 0.0f, D * 0.5f - 3.8f},
                    0.42f, 1.7f, false, false, "trellis");
        b.statue({0, 0, -D * 0.36f}, 0.0f, true);
        for (int i = 0; i < 4; ++i)
            b.pot({-W * 0.1f + (i % 2) * 1.2f, 0, topZc - 2.0f + (i / 2) * 1.1f}, 0.0f,
                  b.acceptedPlants.count("garden-citrus") ? "garden-citrus" : b.usableTree());
    } else {
        b.pavilion({-W * 0.3f, 0, topZ0 + 2.8f}, 4.5f, 3.6f, 3.0f, false, "orangerie", GT::Pavilion);
        for (int i = 0; i < 4; ++i)
            b.pot({W * 0.22f + (i % 2) * 1.4f, 0, topZ0 + 1.2f + (i / 2) * 1.2f}, 0.0f,
                  b.acceptedPlants.count("garden-citrus") ? "garden-citrus" : b.usableTree());
        for (int i = -2; i <= 2; ++i)
            if (i != 0) b.statue({static_cast<float>(i) * W * 0.11f, 0, topZ0 + 0.9f}, 0.0f, false);
    }
    for (int i = 0; i < 14; ++i)
        b.plant(b.usableFlower(), PL::Flower,
                {b.rng.range(-W * 0.38f, W * 0.38f), 0.0f, b.rng.range(topZ0 + 0.8f, D * 0.5f - 1.0f)},
                0.24f, 0.4f, false, false, "bed");
    if (portuguese && p.includesKitchenGarden) {
        const float kx = W * 0.5f - 5.0f, kz = -D * 0.34f;
        b.box(Op::Add, Role::FlowerBed, {kx, 0.25f, kz}, {4.2f, 0.25f, 4.0f},
              "garden-kitchen", "kitchen-plots", 0.3f);
        for (int i = 0; i < 8; ++i)
            b.plant(b.usableHerb(), PL::Herb,
                    {kx + b.rng.range(-1.8f, 1.8f), 0.1f, kz + b.rng.range(-1.7f, 1.7f)},
                    0.22f, 0.36f, false, false, "bed");
        b.toolShed({W * 0.5f - 2.5f, 0, -D * 0.42f}, 0.0f);
        b.pathSegment({kx, 0, kz + 2.0f}, {0, 0, -D * 0.34f}, 1.0f, Role::Paving);
    }
}

void layoutLandscape(GardenBuilder& b, bool romantic) {
    const float W = b.d.config.width, D = b.d.config.depth;
    b.box(Op::Add, Role::Lawn, {0, -0.08f, 0}, {W - 0.4f, 0.16f, D - 0.4f},
          "garden-lawn", "meadow-lawn", 0.5f);
    b.structure(GT::Lawn, {0, 0, 0}, {W - 0.4f, 0.1f, D - 0.4f}, 0.0f, "lawn", "meadow");
    std::vector<glm::vec3> loop;
    const int pts = 12;
    const float rx = W * 0.36f, rz = D * 0.3f;
    for (int i = 0; i < pts; ++i) {
        const float a = 2.0f * 3.14159265f * static_cast<float>(i) / static_cast<float>(pts);
        const float wobble = 0.82f + 0.18f * std::sin(3.0f * a + (romantic ? 1.1f : 0.3f));
        const float x = std::cos(a) * rx * wobble + std::sin(2.0f * a) * 2.0f;
        const float z = std::sin(a) * rz * wobble - D * 0.04f;
        loop.push_back({x, 0.0f, z});
    }
    for (int i = 0; i < pts; ++i)
        b.pathSegment(loop[i], loop[(i + 1) % pts], 1.8f, Role::Paving, 0, "serpentine-path");
    b.pathSegment({0, 0, D * 0.5f}, loop[3], 1.8f, Role::Paving, 0, "entrance-path");
    const float lakeX = romantic ? -W * 0.12f : -W * 0.1f;
    const float lakeZ = romantic ? -D * 0.1f : -D * 0.06f;
    const float lakeRx = W * 0.15f, lakeRz = D * 0.12f;
    if (b.d.config.waterEnabled) {
        b.addPoolPond({lakeX, 0, lakeZ}, lakeRx, lakeRz, 0, "serpentine-lake");
        b.addWaterRect(WT::Channel, {lakeX + lakeRx * 0.9f, 0, lakeZ + lakeRz * 0.9f},
                       {W * 0.2f, 0.12f, 1.2f}, false, 0, "stream-outlet", false);
        b.box(Op::Add, Role::Timber, {lakeX + lakeRx * 0.8f, 0.65f, lakeZ + lakeRz * 0.8f},
              {3.0f, 0.22f, 1.4f}, "garden-bridge", "timber-bridge-deck", 0.25f,
              {35.0f, 0.0f, 0.0f});
        b.box(Op::Add, Role::Timber, {lakeX + lakeRx * 0.8f, 1.15f, lakeZ + lakeRz * 0.8f - 0.65f},
              {3.0f, 0.9f, 0.12f}, "garden-bridge", "bridge-rail", 0.22f);
        b.structure(GT::Bridge, {lakeX + lakeRx * 0.8f, 0.4f, lakeZ + lakeRz * 0.8f},
                    {3.0f, 1.2f, 1.4f}, 35.0f, "timber", "bridge");
    }
    if (!romantic) {
        b.box(Op::Add, Role::StoneTrim, {0, -0.15f, -D * 0.5f + 0.6f},
              {W * 0.9f, 0.7f, 0.4f}, "garden-ha-ha", "ha-ha-wall", 0.35f);
        b.structure(GT::HaHa, {0, -0.4f, -D * 0.5f + 0.6f}, {W * 0.9f, 0.7f, 0.4f}, 0.0f,
                    "stone", "ha-ha");
    } else {
        b.boundary(W, D, 0.4f, 2.4f, Role::Whitewash, 0.0f, 1.4f, "whitewash");
    }
    const glm::vec3 templePos(W * 0.24f, 0.0f, -D * 0.18f);
    b.pavilion(templePos, 3.8f, 3.4f, 3.0f, romantic, romantic ? "folly-pavilion" : "classical-temple");
    if (romantic) {
        b.cyl(Op::Add, Role::StoneWall, {W * 0.3f, 2.6f, D * 0.18f}, 2.2f, 5.2f,
              "garden-folly", "folly-tower", 0.32f);
        ArchitecturalComponents::addPyramid(b.plan(), Op::Add, Role::StoneTrim,
            {W * 0.3f, 5.2f, D * 0.18f}, {2.6f, 1.6f, 2.6f}, "garden-folly", "folly-roof", 0.3f);
        b.structure(GT::Ruin, {W * 0.3f, 0, D * 0.18f}, {2.2f, 6.8f, 2.2f}, 0.0f, "stone", "folly-tower");
        b.bench({-W * 0.24f, 0, D * 0.2f}, 0.0f, true);
        b.box(Op::Add, Role::Azulejo, {-W * 0.24f, 0.45f, D * 0.2f - 0.5f},
              {2.6f, 0.85f, 0.14f}, "azulejo", "azulejo-bench-wall", 0.22f);
        b.structure(GT::AzulejoWall, {-W * 0.24f, 0, D * 0.2f - 0.5f}, {2.6f, 0.85f, 0.14f},
                    0.0f, "azulejo", "azulejo-bench-wall");
        b.box(Op::Add, Role::StoneWall, {W * 0.12f, 0.7f, D * 0.28f}, {4.2f, 1.4f, 2.8f},
              "garden-grotto", "grotto-rock", 0.32f, {0, 0, 0.3f});
        b.structure(GT::Ruin, {W * 0.12f, 0, D * 0.28f}, {4.2f, 1.4f, 2.8f}, 18.0f, "stone", "grotto");
    } else {
        b.statue({0, 0, -D * 0.32f}, 0.0f, true);
        b.box(Op::Add, Role::StoneWall, {W * 0.14f, 0.7f, D * 0.26f}, {3.6f, 1.4f, 2.4f},
              "garden-grotto", "grotto-rock", 0.32f);
        b.structure(GT::Ruin, {W * 0.14f, 0, D * 0.26f}, {3.6f, 1.4f, 2.4f}, 0.0f, "stone", "grotto");
        b.bench({-W * 0.28f, 0, D * 0.1f}, 0.0f, false);
    }
    auto farFromLake = [&](float x, float z) {
        const float dx = (x - lakeX) / (lakeRx + 2.5f);
        const float dz = (z - lakeZ) / (lakeRz + 2.5f);
        return dx * dx + dz * dz > 1.0f;
    };
    int placed = 0;
    for (int clump = 0; clump < 8 && placed < 40; ++clump) {
        float cx = 0.0f, cz = 0.0f;
        bool ok = false;
        for (int tries = 0; tries < 12 && !ok; ++tries) {
            cx = b.rng.range(-W * 0.4f, W * 0.4f);
            cz = b.rng.range(-D * 0.4f, D * 0.4f);
            ok = farFromLake(cx, cz) && std::abs(cx) > 5.0f;
        }
        if (!ok) continue;
        const int n = b.rng.rangeInt(4, 7);
        for (int i = 0; i < n; ++i) {
            const float x = clampf(cx + b.rng.range(-3.2f, 3.2f), -W * 0.46f, W * 0.46f);
            const float z = clampf(cz + b.rng.range(-3.2f, 3.2f), -D * 0.46f, D * 0.46f);
            if (!farFromLake(x, z)) continue;
            b.plant(b.usableTree(), PL::Tree, {x, 0, z}, b.rng.range(1.8f, 2.9f),
                    b.rng.range(4.0f, 8.0f), false, false, "clump");
            ++placed;
        }
    }
    b.treeRow({-W * 0.44f, 0, D * 0.42f}, {W * 0.44f, 0, D * 0.42f}, 7, 0.0f,
              romantic ? "grove" : "belt", 2.0f, 5.5f);
    for (int i = 0; i < 12; ++i) {
        const float a = 2.0f * 3.14159265f * static_cast<float>(i) / 12.0f;
        b.plant(b.pick(b.shrubPool), PL::Shrub,
                {lakeX + std::cos(a) * lakeRx * 1.15f, 0, lakeZ + std::sin(a) * lakeRz * 1.15f},
                0.8f, 1.4f, false, false, "shrubbery");
    }
    for (int i = 0; i < 12; ++i)
        b.plant(b.usableFlower(), PL::Flower,
                {b.rng.range(-W * 0.4f, W * 0.4f), 0, b.rng.range(-D * 0.4f, D * 0.4f)},
                0.34f, 0.55f, false, false, "shrubbery");
    if (romantic) {
        const std::string camellia = b.acceptedPlants.count("garden-camellia")
                                         ? "garden-camellia" : b.usableTree();
        for (int i = 0; i < 8; ++i) {
            float x = b.rng.range(-W * 0.35f, W * 0.35f);
            float z = b.rng.range(-D * 0.35f, D * 0.35f);
            if (farFromLake(x, z))
                b.plant(camellia, PL::Shrub, {x, 0, z}, 1.3f, 2.4f, false, false, "grove");
        }
        b.plant(b.pick(b.climberPool.empty() ? b.shrubPool : b.climberPool), PL::Vine,
                {-W * 0.24f, 0, D * 0.2f}, 0.5f, 1.8f, false, false, "trellis");
    }
    const float kx = -W * 0.36f, kz = -D * 0.34f;
    b.hedgeRow({kx - 3.0f, 0, kz - 2.4f}, {kx + 3.0f, 0, kz - 2.4f}, 0.35f, 0.0f, false);
    b.hedgeRow({kx - 3.0f, 0, kz + 2.4f}, {kx + 3.0f, 0, kz + 2.4f}, 0.35f, 0.0f, false);
    b.hedgeRow({kx - 3.0f, 0, kz - 2.4f}, {kx - 3.0f, 0, kz + 2.4f}, 0.35f, 0.0f, false);
    b.hedgeRow({kx + 3.0f, 0, kz - 2.4f}, {kx + 3.0f, 0, kz + 2.4f}, 0.35f, 0.0f, false);
    b.box(Op::Add, Role::FlowerBed, {kx, 0.2f, kz}, {4.8f, 0.2f, 3.6f},
          "garden-kitchen", "kitchen-plots", 0.3f);
    for (int i = 0; i < 8; ++i)
        b.plant(b.usableHerb(), PL::Herb,
                {kx + b.rng.range(-2.1f, 2.1f), 0.08f, kz + b.rng.range(-1.5f, 1.5f)},
                0.22f, 0.36f, false, false, "bed");
    b.toolShed({kx + 2.0f, 0, kz - 1.5f}, 0.0f);
}

void layoutPublicBotanical(GardenBuilder& b, bool botanical) {
    const float W = b.d.config.width, D = b.d.config.depth;
    b.boundary(W, D, 0.38f, 2.2f, Role::StoneWall, 0.0f, 2.0f, "stone");
    b.pathSegment({0, 0, D * 0.5f}, {0, 0, -D * 0.46f}, 3.0f, Role::Paving, 0, "promenade-axis");
    b.pathSegment({-W * 0.44f, 0, 0}, {W * 0.44f, 0, 0}, 2.6f, Role::Paving, 0, "promenade-cross");
    const float ix = W * 0.44f, iz = D * 0.44f;
    b.pathLine({{-ix, 0, iz}, {0, 0, iz}}, 2.0f, Role::Paving);
    b.pathLine({{0, 0, iz}, {ix, 0, iz}}, 2.0f, Role::Paving);
    b.pathLine({{-ix, 0, -iz}, {ix, 0, -iz}}, 2.0f, Role::Paving);
    b.pathLine({{-ix, 0, iz}, {-ix, 0, -iz}}, 2.0f, Role::Paving);
    b.pathLine({{ix, 0, iz}, {ix, 0, -iz}}, 2.0f, Role::Paving);
    if (b.d.config.waterEnabled) {
        b.addFountain({0, 0, 0}, 1.15f, 0.65f, false, "central-fountain");
        const float lx = botanical ? W * 0.26f : -W * 0.26f;
        const float lz = -D * 0.24f;
        b.addPoolPond({lx, 0, lz}, W * 0.11f, D * 0.1f, 0, botanical ? "aquatic-pond" : "boating-lake");
        b.box(Op::Add, Role::Timber, {lx, 0.55f, lz + D * 0.08f}, {2.6f, 0.18f, 1.2f},
              "garden-bridge", "lake-bridge", 0.24f);
        b.structure(GT::Bridge, {lx, 0, lz + D * 0.08f}, {2.6f, 0.6f, 1.2f}, 0.0f, "timber", "bridge");
    }
    b.glasshouse({W * 0.28f, 0, D * 0.27f}, 0.0f, botanical ? 10.0f : 12.0f,
                 botanical ? 5.5f : 6.5f, 3.4f);
    if (botanical) {
        for (int ixq = 0; ixq < 2; ++ixq)
            for (int izq = 0; izq < 2; ++izq) {
                const float cx = (ixq ? 1.0f : -1.0f) * W * 0.2f;
                const float cz = (izq ? 1.0f : -1.0f) * D * 0.2f;
                for (int i = 0; i < 2; ++i)
                    for (int j = 0; j < 2; ++j) {
                        const float bx = cx + (static_cast<float>(i) - 0.5f) * 3.2f;
                        const float bz = cz + (static_cast<float>(j) - 0.5f) * 2.8f;
                        b.box(Op::Add, Role::FlowerBed, {bx, 0.16f, bz}, {2.5f, 0.22f, 2.1f},
                              "garden-bed", "systematic-bed", 0.28f);
                        b.structure(GT::Label, {bx, 0, bz}, {0.5f, 0.5f, 0.2f}, 0.0f, "label", "plant-label");
                        for (int k = 0; k < 3; ++k)
                            b.plant(k == 0 ? b.usableFlower() : b.usableHerb(), k == 0 ? PL::Flower : PL::Herb,
                                    {bx + b.rng.range(-0.8f, 0.8f), 0.08f, bz + b.rng.range(-0.7f, 0.7f)},
                                    0.24f, 0.42f, false, false, "systematic-bed");
                    }
            }
    } else {
        const glm::vec3 bs(-W * 0.26f, 0.0f, -D * 0.24f);
        for (int i = 0; i < 8; ++i) {
            const float a = 2.0f * 3.14159265f * static_cast<float>(i) / 8.0f;
            b.cyl(Op::Add, Role::StoneTrim,
                  {bs.x + std::cos(a) * 2.0f, 1.5f, bs.z + std::sin(a) * 2.0f},
                  0.28f, 3.0f, "garden-bandstand", "bandstand-column", 0.22f);
        }
        ArchitecturalComponents::addPyramid(b.plan(), Op::Add, Role::RoofTile,
            {bs.x, 3.0f, bs.z}, {5.2f, 1.8f, 5.2f}, "garden-bandstand", "bandstand-roof", 0.28f);
        b.structure(GT::Bandstand, bs, {4.6f, 4.8f, 4.6f}, 0.0f, "iron-stone", "bandstand");
        for (int i = 0; i < 6; ++i) {
            const float x = -W * 0.3f + (i % 3) * W * 0.14f;
            const float z = D * 0.1f + (i / 3) * D * 0.14f;
            b.box(Op::Add, Role::FlowerBed, {x, 0.14f, z}, {W * 0.1f, 0.24f, D * 0.08f},
                  "garden-bed", "bedding-bed", 0.28f);
            for (int k = 0; k < 4; ++k)
                b.plant(b.usableFlower(), PL::Flower,
                        {x + b.rng.range(-1.0f, 1.0f), 0.08f, z + b.rng.range(-0.7f, 0.7f)},
                        0.24f, 0.36f, false, false, "bedding");
            b.structure(GT::Bed, {x, 0, z}, {W * 0.1f, 0.24f, D * 0.08f}, 0.0f, "flowers", "bedding-bed");
        }
    }
    const int rows = botanical ? 6 : 5;
    b.treeRow({-W * 0.4f, 0, -D * 0.4f}, {-W * 0.4f, 0, D * 0.4f}, rows, 0.0f,
              "arboretum-row", 1.8f, 4.5f);
    b.treeRow({W * 0.4f, 0, -D * 0.4f}, {W * 0.4f, 0, D * 0.4f}, rows, 0.0f,
              "specimen-row", 1.8f, 4.5f);
    for (int i = 0; i < 10; ++i)
        b.plant(b.usableTree(), PL::Tree,
                {b.rng.range(-W * 0.34f, W * 0.34f), 0, b.rng.range(-D * 0.34f, D * 0.34f)},
                b.rng.range(1.5f, 2.6f), b.rng.range(3.8f, 6.5f), false, false, "specimen");
    for (int i = 0; i < 12; ++i)
        b.plant(b.usableFlower(), PL::Flower,
                {b.rng.range(-W * 0.35f, W * 0.35f), 0, b.rng.range(-D * 0.35f, D * 0.35f)},
                0.28f, 0.42f, false, false, "bedding");
    for (int i = 0; i < 8; ++i)
        b.plant(b.pick(b.shrubPool), PL::Shrub,
                {b.rng.range(-W * 0.37f, W * 0.37f), 0, b.rng.range(-D * 0.37f, D * 0.37f)},
                0.7f, 1.2f, false, false, "shrubbery");
    b.bench({0, 0, 2.2f}, 0.0f, false);
    b.bench({-2.4f, 0, 0}, 0.0f, false);
    b.bench({2.4f, 0, 0}, 0.0f, false);
    b.statue({0, 0, -D * 0.36f}, 0.0f, botanical);
}

void layoutMediterraneanTerraced(GardenBuilder& b) {
    const float W = b.d.config.width, D = b.d.config.depth;
    const int levels = std::max(2, std::min(4, b.prof().defaultTerraces));
    const float drop = std::max(1.4f, b.d.config.slopeDeg > 0.0f
        ? std::tan(glm::radians(b.d.config.slopeDeg)) * D * 0.25f : 1.6f);
    b.buildTerraces(W, D, levels, Role::Paving, Role::StoneWall, false, 0.0f, drop);
    b.boundary(W, D, 0.42f, 1.6f, Role::StoneWall, 0.0f, 1.4f, "dry-stone");
    for (int l = 0; l < levels; ++l) {
        const float y = -static_cast<float>(l) * drop;
        const float zMin = D * 0.5f - (static_cast<float>(l) + 1) * (D / static_cast<float>(levels));
        const float zMax = zMin + D / static_cast<float>(levels);
        const float zc = 0.5f * (zMin + zMax);
        b.pathSegment({-W * 0.4f, y, zc + 0.8f}, {W * 0.4f, y, zc + 0.8f}, 1.1f, Role::Paving, l, "contour-path");
        const int cols = std::max(3, static_cast<int>(W / 4.0f));
        for (int i = 0; i < cols; ++i) {
            const float x = -W * 0.36f + static_cast<float>(i) * (W * 0.72f / static_cast<float>(std::max(1, cols - 1)));
            const std::string forced =
                l % 3 == 0 ? (b.acceptedPlants.count("garden-olive") ? "garden-olive" : "") :
                l % 3 == 1 ? (b.acceptedPlants.count("garden-fig") ? "garden-fig" : "") :
                             (b.acceptedPlants.count("garden-almond") ? "garden-almond" : "");
            b.plant(forced.empty() ? b.usableTree() : forced, PL::Tree,
                    {x, y, zc - 0.3f}, b.rng.range(1.0f, 1.6f), b.rng.range(2.6f, 4.2f),
                    false, false, "terrace-row");
        }
        for (int i = 0; i < 6; ++i)
            b.plant(b.usableHerb(), PL::Herb,
                    {b.rng.range(-W * 0.38f, W * 0.38f), y, zMin + 0.8f}, 0.34f, 0.55f,
                    false, false, "border");
    }
    if (b.d.config.waterEnabled) {
        b.cyl(Op::Add, Role::Water, {W * 0.34f, 0.05f, D * 0.36f}, 2.4f, 0.22f,
              "garden-water", "cistern-water", 0.3f);
        b.cyl(Op::Add, Role::StoneWall, {W * 0.34f, 0.45f, D * 0.36f}, 3.0f, 0.9f,
              "garden-water", "cistern-wall", 0.3f);
        b.water(WT::Reservoir, {W * 0.34f, 0, D * 0.36f}, {3.0f, 0.9f, 3.0f}, 0, false, true, "cistern");
        b.addWaterRect(WT::IrrigationChannel, {-W * 0.2f, 0, D * 0.36f},
                       {W * 0.5f, 0.12f, 0.35f}, false, 0, "irrigation-channel", false);
        b.water(WT::Well, {-W * 0.38f, 0, D * 0.3f}, {1.0f, 1.0f, 1.0f}, 0, false, true, "well");
        b.cyl(Op::Add, Role::StoneWall, {-W * 0.38f, 0.5f, D * 0.3f}, 1.0f, 1.0f,
              "garden-water", "well-ring", 0.25f);
    }
    b.colonnadeRow({-W * 0.32f, 0, D * 0.45f}, {W * 0.1f, 0, D * 0.45f}, 5, 2.5f,
                   0.0f, Role::StoneTrim, true);
    b.bench({W * 0.2f, 0, D * 0.42f}, 0.0f, false);
    for (int i = 0; i < 8; ++i)
        b.plant(b.usableHerb(), PL::Herb,
                {b.rng.range(-W * 0.38f, W * 0.38f), -drop, b.rng.range(-D * 0.4f, 0.0f)},
                0.32f, 0.5f, false, false, "dry-garden");
}

void layoutKitchen(GardenBuilder& b) {
    const float W = b.d.config.width, D = b.d.config.depth;
    b.boundary(W, D, 0.42f, 2.2f, Role::StoneWall, 0.0f, 1.1f, "stone");
    b.pathSegment({0, 0, D * 0.5f}, {0, 0, -D * 0.46f}, 1.5f, Role::Paving);
    b.pathSegment({-W * 0.44f, 0, 0}, {W * 0.44f, 0, 0}, 1.3f, Role::Paving);
    const int nx = 4, nz = 3;
    for (int ix = 0; ix < nx; ++ix)
        for (int iz = 0; iz < nz; ++iz) {
            const float x = -W * 0.34f + static_cast<float>(ix) * (W * 0.68f / static_cast<float>(nx - 1));
            const float z = -D * 0.34f + static_cast<float>(iz) * (D * 0.68f / static_cast<float>(nz - 1));
            if (std::abs(x) < 1.0f || std::abs(z) < 1.0f) continue;
            b.box(Op::Add, Role::FlowerBed, {x, 0.2f, z}, {2.4f, 0.24f, 2.0f},
                  "garden-bed", "raised-vegetable-bed", 0.28f);
            b.structure(GT::Bed, {x, 0, z}, {2.4f, 0.24f, 2.0f}, 0.0f, "earth", "raised-bed");
            for (int k = 0; k < 5; ++k)
                b.plant(k < 3 ? b.usableHerb() : b.usableFlower(), k < 3 ? PL::Herb : PL::Flower,
                        {x + b.rng.range(-0.85f, 0.85f), 0.1f, z + b.rng.range(-0.65f, 0.65f)},
                        0.22f, 0.36f, false, false, "bed");
        }
    b.treeRow({-W * 0.36f, 0, -D * 0.5f + 1.0f}, {W * 0.2f, 0, -D * 0.5f + 1.0f}, 6,
              0.0f, "espalier", 0.9f, 2.2f);
    b.treeRow({-W * 0.5f + 1.1f, 0, -D * 0.3f}, {-W * 0.5f + 1.1f, 0, D * 0.22f}, 4,
              0.0f, "espalier", 0.85f, 2.1f);
    b.treeGrid(-W * 0.24f, W * 0.24f, -D * 0.4f, -D * 0.24f, 3, 1, 0.0f, "orchard", 1.1f, 2.8f);
    b.toolShed({W * 0.36f, 0, -D * 0.36f}, 0.0f);
    b.box(Op::Add, Role::AdobeEarth, {W * 0.4f, 0.35f, D * 0.32f}, {1.4f, 0.7f, 1.4f},
          "garden-compost", "compost-heap", 0.28f);
    b.structure(GT::Compost, {W * 0.4f, 0, D * 0.32f}, {1.4f, 0.7f, 1.4f}, 0.0f, "earth", "compost");
    if (b.d.config.waterEnabled) {
        b.cyl(Op::Add, Role::StoneTrim, {-W * 0.38f, 0.55f, D * 0.3f}, 1.1f, 1.1f,
              "garden-water", "well-ring", 0.24f);
        b.cyl(Op::Add, Role::Water, {-W * 0.38f, 1.11f, D * 0.3f}, 0.85f, 0.06f,
              "garden-water", "well-water", 0.22f);
        b.water(WT::Well, {-W * 0.38f, 0, D * 0.3f}, {1.1f, 1.1f, 1.1f}, 0, false, true, "well");
    }
    b.bench({0, 0, D * 0.42f}, 0.0f, false);
    for (int i = 0; i < 12; ++i)
        b.plant(i % 3 == 0 ? b.usableFlower() : b.usableHerb(), i % 3 == 0 ? PL::Flower : PL::Herb,
                {b.rng.range(-W * 0.34f, W * 0.34f), 0, b.rng.range(-D * 0.34f, D * 0.34f)},
                0.24f, 0.4f, false, false, "border");
}

void setupPlants(const HistoricalDatabase& db, GardenDesign& d, GardenBuilder& b) {
    HistoricalQueryContext ctx;
    ctx.regionId = d.config.regionId;
    ctx.periodId = d.config.periodId;
    ctx.year = d.resolvedYear;
    ctx.cultureIds = d.config.cultureIds;
    std::map<std::string, std::string> accepted;
    for (const auto& c : db.gardenPlantsFor(ctx)) {
        if (c.hardRejected) continue;
        const GardenPlant* plant = db.findGardenPlant(c.id);
        accepted[c.id] = plant ? plant->category : "shrub";
    }
    std::set<std::string> allowed;
    for (const auto& id : d.profile.allowedPlantIds)
        if (accepted.count(id)) allowed.insert(id);
    auto addPreferred = [&](const std::vector<std::string>& pref) {
        for (const auto& id : pref) {
            if (id.empty()) continue;
            if (accepted.count(id)) allowed.insert(id);
            else d.profile.warnings.push_back("Preferred plant unavailable for region/year: " + id);
        }
    };
    addPreferred(d.config.preferredTrees);
    addPreferred(d.config.preferredShrubs);
    addPreferred(d.config.preferredFlowers);
    if (allowed.empty())
        for (const auto& [id, cat] : accepted) allowed.insert(id);
    for (const auto& id : allowed) {
        auto it = accepted.find(id);
        if (it == accepted.end()) continue;
        b.acceptedPlants[id] = it->second;
        const std::string& cat = it->second;
        if (cat == "tree") b.treePool.push_back(id);
        else if (cat == "flower") b.flowerPool.push_back(id);
        else if (cat == "herb") b.herbPool.push_back(id);
        else if (cat == "climber") b.climberPool.push_back(id);
        else b.shrubPool.push_back(id);
    }
    if (b.treePool.empty() && !b.acceptedPlants.empty())
        b.treePool.push_back(b.acceptedPlants.begin()->first);
}

}  // namespace

int GardenGenerator::resolveYear(const HistoricalDatabase& db,
                                 const GardenConfig& config,
                                 const GardenLayoutProfile& profile) {
    if (config.year > -1000000) return config.year;
    if (!config.periodId.empty()) {
        if (const HistoricalPeriod* p = db.findPeriod(config.periodId)) {
            if (p->dateRange.openEnded) return p->dateRange.fromYear;
            return (p->dateRange.fromYear + p->dateRange.toYear) / 2;
        }
    }
    if (const GardenTradition* t = db.findGardenTradition(profile.traditionId)) {
        if (!t->availability.empty()) {
            const auto& r = t->availability.front().dateRange;
            if (r.openEnded) return std::max(r.fromYear, 1900);
            return (r.fromYear + r.toYear) / 2;
        }
    }
    if (!config.styleId.empty()) {
        if (const HistoricalStyle* s = db.findStyle(config.styleId)) {
            if (!s->applicability.empty()) {
                const auto& r = s->applicability.front().dateRange;
                if (r.openEnded) return std::max(r.fromYear, 1900);
                return (r.fromYear + r.toYear) / 2;
            }
        }
    }
    return 1750;
}

GardenDesign GardenGenerator::generate(const HistoricalDatabase& db,
                                       const GardenConfig& config,
                                       std::string* error) {
    GardenDesign d;
    GardenConfig cfg = config;
    if (cfg.regionId.empty()) cfg.regionId = "portugal-estremadura";
    if (cfg.typologyId.empty()) cfg.typologyId = "portuguese-baroque";
    d.config = cfg;
    d.profile = GardenStyleCatalog::resolve(db, cfg);
    d.resolvedTraditionId = d.profile.traditionId;
    d.resolvedRegionId = d.profile.regionId;
    const int year = resolveYear(db, cfg, d.profile);
    d.resolvedYear = year;
    if (!cfg.periodId.empty()) d.resolvedPeriodId = cfg.periodId;
    else {
        HistoricalQueryContext tmpCtx;
        tmpCtx.regionId = cfg.regionId; tmpCtx.year = year;
        for (const auto& c : db.gardenTraditionsFor(tmpCtx)) {
            if (c.id == d.profile.traditionId) {
                d.evidence = c.evidence;
                if (const GardenTradition* t = db.findGardenTradition(c.id)) {
                    if (!t->periodIds.empty()) d.resolvedPeriodId = t->periodIds.front();
                }
                break;
            }
        }
        if (d.evidence == EvidenceLevel::Unspecified) d.evidence = EvidenceLevel::Plausible;
    }
    ArchitecturalVariation dimRng(cfg.seed, 0x6A2DE7ull);
    if (cfg.width <= 0.0f)
        d.config.width = dimRng.range(d.profile.widthMin, d.profile.widthMax);
    else
        d.config.width = clampf(cfg.width, 4.0f, 300.0f);
    if (cfg.depth <= 0.0f)
        d.config.depth = dimRng.range(d.profile.depthMin, d.profile.depthMax);
    else
        d.config.depth = clampf(cfg.depth, 4.0f, 250.0f);
    d.config.width = clampf(d.config.width, 4.0f, 300.0f);
    d.config.depth = clampf(d.config.depth, 4.0f, 250.0f);
    d.plan.title = d.profile.typologyId + " garden";
    d.plan.typologyId = d.profile.typologyId;
    d.plan.styleId = cfg.styleId.empty() ? d.profile.traditionId : cfg.styleId;
    d.plan.regionId = d.config.regionId;
    d.plan.periodId = d.resolvedPeriodId;
    d.plan.seed = cfg.seed;
    d.plan.provenance = d.profile.provenance;
    d.plan.provenance.push_back("gardenTypology:" + d.profile.typologyId);
    d.plan.provenance.push_back("gardenTradition:" + d.profile.traditionId);
    for (const auto& w : d.profile.warnings) d.plan.warnings.push_back(w);
    {
        HistoricalQueryContext ctx;
        ctx.regionId = d.config.regionId; ctx.periodId = cfg.periodId; ctx.year = year;
        ctx.cultureIds = cfg.cultureIds;
        for (const auto& c : db.gardenTraditionsFor(ctx)) {
            if (c.id == d.profile.traditionId) {
                d.plan.provenance.push_back("tradition-compatibility:" + c.reason);
                if (c.hardRejected)
                    d.plan.warnings.push_back("Garden tradition outside documented region/year window");
                break;
            }
        }
    }
    GardenBuilder b(d);
    setupPlants(db, d, b);
    const std::string& typ = d.profile.typologyId;
    if (typ == "roman-peristyle") layoutCourtyard(b, 0);
    else if (typ == "greek-courtyard") layoutCourtyard(b, 1);
    else if (typ == "islamic-courtyard") layoutCourtyard(b, 2);
    else if (typ == "mudejar-courtyard") layoutCourtyard(b, 3);
    else if (typ == "medieval-cloister") layoutCloister(b);
    else if (typ == "french-formal") layoutFormal(b, 2);
    else if (typ == "italian-renaissance") layoutFormal(b, 1);
    else if (typ == "portuguese-renaissance" || typ == "portuguese-baroque" ||
             typ == "portuguese-estate") layoutFormal(b, 0);
    else if (typ == "english-landscape") layoutLandscape(b, false);
    else if (typ == "romantic-picturesque") layoutLandscape(b, true);
    else if (typ == "victorian-public") layoutPublicBotanical(b, false);
    else if (typ == "botanical") layoutPublicBotanical(b, true);
    else if (typ == "mediterranean-terraced") layoutMediterraneanTerraced(b);
    else if (typ == "kitchen-garden") layoutKitchen(b);
    else layoutFormal(b, 0);
    b.box(Op::Add, Role::Lawn, {0.0f, -0.35f, 0.0f}, {d.config.width + 0.4f, 0.2f, d.config.depth + 0.4f},
          "garden-ground", "ground-slab", 0.5f);
    for (auto& prim : d.plan.primitives) {
        if (cfg.detailLevel <= 0) { prim.tileSize = std::max(prim.tileSize, 0.45f); prim.simplifier = 0.12f; }
        else if (cfg.detailLevel >= 2) { prim.tileSize = std::min(prim.tileSize, 0.14f); prim.simplifier = 0.03f; }
    }
    if (!cfg.includeArchitecture) {
        d.plan.primitives.erase(std::remove_if(d.plan.primitives.begin(), d.plan.primitives.end(),
            [](const ArchitecturalPrimitive& p) {
                return p.group == "garden-pavilion" || p.group == "garden-loggia" ||
                       p.group == "garden-statue" || p.group == "garden-bench" ||
                       p.group == "garden-bandstand" || p.group == "garden-glasshouse" ||
                       p.group == "garden-shed" || p.group == "garden-pot";
            }), d.plan.primitives.end());
    }
    d.validation = GardenValidator::validate(&db, d.config, d.profile, d, year);
    if (!d.validation.valid() && error)
        *error = "Garden validation failed with " + std::to_string(d.validation.errorCount()) + " error(s)";
    return d;
}
